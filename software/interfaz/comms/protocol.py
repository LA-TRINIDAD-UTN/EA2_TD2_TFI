"""
SCPI Protocol Engine for STM32 BluePill Electronic Load (EA2 + TD2 Integrador).
Compliant with IEEE 488.2 and scpi-parser firmware implementation.
"""

import logging
from typing import Optional, Tuple, Dict, Any

logger = logging.getLogger(__name__)

class ScpiProtocol:
    """
    Standard SCPI commands and parsers for the Programmable Electronic Load.
    All commands sent to firmware MUST be terminated with '\\n'.
    """

    # --- Common IEEE 488.2 Commands ---
    CMD_IDN = "*IDN?\n"
    CMD_RST = "*RST\n"
    CMD_CLS = "*CLS\n"

    # --- Output Subsystem (OUTPut) ---
    CMD_OUTP_ON = "OUTP:STAT ON\n"
    CMD_OUTP_OFF = "OUTP:STAT OFF\n"
    CMD_OUTP_QUERY = "OUTP:STAT?\n"
    CMD_PROT_TRIP_QUERY = "OUTP:PROT:TRIP?\n"
    CMD_PROT_CLEAR = "OUTP:PROT:CLE\n"

    # --- Source Subsystem (SOURce) ---
    CMD_FUNC_QUERY = "SOUR:FUNC?\n"
    CMD_CURR_QUERY = "SOUR:CURR:LEV?\n"
    CMD_RES_QUERY = "SOUR:RES:LEV?\n"
    CMD_POW_QUERY = "SOUR:POW:LEV?\n"

    # --- Measure Subsystem (MEASure) ---
    CMD_MEAS_ALL = "MEAS:ALL?\n"
    CMD_MEAS_VOLT = "MEAS:VOLT?\n"
    CMD_MEAS_CURR = "MEAS:CURR?\n"
    CMD_MEAS_POW = "MEAS:POW?\n"
    CMD_MEAS_TEMP = "MEAS:TEMP?\n"

    # --- System Subsystem (SYSTem) ---
    CMD_SYST_ERR = "SYST:ERR?\n"
    CMD_SYST_REM = "SYST:REM\n"
    CMD_SYST_LOC = "SYST:LOC\n"

    # Supported Operating Modes (CV is excluded by design)
    MODES = ("CC", "CR", "CP")

    # Hardware & Firmware Protection Limits
    LIMITS = {
        "V_MAX": 30.0,      # Max input voltage
        "V_TRIP_OVP": 31.0, # Firmware OVP trip point
        "I_MAX": 5.0,       # Max rated current
        "I_TRIP_OCP": 5.3,  # Firmware absolute OCP trip point
        "P_MAX": 60.0,      # Max continuous power
        "P_TRIP_OPP": 65.0, # Firmware OPP trip point
        "R_MIN": 1.0,       # Min resistance in CR mode
        "R_MAX": 1000.0,    # Max resistance in CR mode
        "T_TRIP_OTP": 60.0, # Firmware OTP trip point (current lab threshold)
    }

    # Known trip status strings from OUTP:PROT:TRIP?
    PROTECTION_TRIPS = (
        "NONE", "OVP", "OCP", "OPP", "OTP", "SENSOR_FAULT", "FAN_STALL", "WDG_RESET"
    )

    @classmethod
    def format_set_output(cls, enable: bool) -> str:
        """Enables or disables power MOSFET and relay output."""
        return cls.CMD_OUTP_ON if enable else cls.CMD_OUTP_OFF

    @classmethod
    def format_set_mode(cls, mode: str) -> str:
        """Sets operating mode (CC, CR, CP)."""
        mode_u = mode.upper().strip()
        if mode_u not in cls.MODES:
            raise ValueError(f"Invalid mode '{mode}'. Supported modes: {cls.MODES}")
        return f"SOUR:FUNC {mode_u}\n"

    @classmethod
    def format_set_level(cls, mode: str, value: float) -> str:
        """
        Sets target setpoint level based on active mode.
        Mandatory syntax uses ':LEV'.
        """
        mode_u = mode.upper().strip()
        if mode_u == "CC":
            v = max(0.0, min(cls.LIMITS["I_MAX"], float(value)))
            return f"SOUR:CURR:LEV {v:.3f}\n"
        elif mode_u == "CR":
            v = max(cls.LIMITS["R_MIN"], min(cls.LIMITS["R_MAX"], float(value)))
            return f"SOUR:RES:LEV {v:.2f}\n"
        elif mode_u == "CP":
            v = max(0.0, min(cls.LIMITS["P_MAX"], float(value)))
            return f"SOUR:POW:LEV {v:.2f}\n"
        else:
            raise ValueError(f"Unsupported mode: {mode}")

    @classmethod
    def format_query_level(cls, mode: str) -> str:
        """Returns query command for active setpoint level."""
        mode_u = mode.upper().strip()
        if mode_u == "CC":
            return cls.CMD_CURR_QUERY
        elif mode_u == "CR":
            return cls.CMD_RES_QUERY
        elif mode_u == "CP":
            return cls.CMD_POW_QUERY
        return cls.CMD_CURR_QUERY

    # --- Parsers for Incoming SCPI Responses ---

    @staticmethod
    def parse_measure_all(response: str) -> Optional[Dict[str, float]]:
        """
        Parses response of 'MEAS:ALL?'.
        Expected format: '<V>, <I>, <P>, <T>'
        Example: '12.05, 2.49, 30.01, 45.2'
        """
        line = response.strip()
        if not line:
            return None
        parts = [p.strip() for p in line.split(',')]
        if len(parts) < 4:
            return None
        try:
            v = float(parts[0])
            i = float(parts[1])
            p = float(parts[2])
            t = float(parts[3])
            return {
                'voltage': v,
                'current': i,
                'power': p,
                'temp': t
            }
        except ValueError as err:
            logger.warning(f"Error parsing MEAS:ALL? response '{line}': {err}")
            return None

    @staticmethod
    def parse_protection_trip(response: str) -> str:
        """
        Parses response of 'OUTP:PROT:TRIP?'.
        Returns normalized status: 'NONE', 'OVP', 'OCP', 'OPP', 'OTP', etc.
        """
        raw = response.strip().upper()
        # Clean potential quotes or trailing text
        cleaned = raw.replace('"', '').replace("'", "")
        return cleaned if cleaned else "NONE"

    @staticmethod
    def parse_output_state(response: str) -> bool:
        """
        Parses response of 'OUTP:STAT?'.
        Returns True for '1' or 'ON', False otherwise.
        """
        raw = response.strip().upper()
        return raw in ("1", "ON", "TRUE")

    @staticmethod
    def parse_system_error(response: str) -> Tuple[int, str]:
        """
        Parses response of 'SYST:ERR?'.
        Example: '0, "No error"' or '-113, "Undefined header"'
        """
        line = response.strip()
        if not line:
            return 0, "No error"
        parts = line.split(',', 1)
        try:
            code = int(parts[0].strip())
            msg = parts[1].strip().strip('"') if len(parts) > 1 else ""
            return code, msg
        except ValueError:
            return 0, line
