"""
SCPI Electronic Load & Power Supply Testing Simulator.
Emulates the exact behavior and SCPI parser of the STM32 BluePill firmware (scpi-parser)
with thermal dynamics, load regulation, and protection tripping for offline bench testing.
"""

import time
import math
import random
import logging
from typing import Optional
from comms.protocol import ScpiProtocol

logger = logging.getLogger(__name__)

class ElectronicLoadSimulator:
    """
    Simulates the Programmable Electronic Load hardware and firmware:
    - OPA2170 analog CC loop + DAC MCP4725
    - STM32 BluePill SCPI parser (IEEE 488.2 + scpi-parser)
    - AMD Wraith Stealth 65W heatsink thermal dissipation model
    - Power supply under test with realistic load regulation (line resistance)
    """

    def __init__(self):
        # Operational State
        self.output_active: bool = False
        self.mode: str = "CC"
        self.curr_setpoint: float = 1.000   # Amperes (0 to 5.0 A)
        self.res_setpoint: float = 1000.0   # Ohms (1.0 to 1000.0 Ω), por defecto la R más alta
        self.pow_setpoint: float = 10.00    # Watts (0 to 60.0 W)

        # Protection latches
        self.protection_tripped: str = "NONE"
        self.remote_mode: bool = False
        self.error_queue: list = []

        # Firmware 0.5: modo ante un DUT limitado y calibración (en "flash" y en uso)
        self.lim_mode: str = "TRACK"
        self.vcut: float = 0.0
        self.vcut_since: Optional[float] = None
        self.cal_default = {"volt": [1.019618, 0.039199], "curr": [0.999297, -0.003771],
                            "dac": [1.001645, 0.005491], "temp": [0.0]}
        self.cal = {k: list(v) for k, v in self.cal_default.items()}
        self.cal_flash = None

        # Simulated Bench Power Supply under test
        self.v_source_nominal: float = 12.00       # Volts (e.g., 12V bench supply)
        self.r_source_internal: float = 0.035      # Ohms (line & output impedance -> load regulation)

        # Thermal Simulation Model (AMD Wraith Stealth 65W TDP cooler)
        self.ambient_temp: float = 24.0            # °C
        self.heatsink_temp: float = 24.5           # °C
        self.thermal_resistance: float = 0.45      # °C / W (heatsink to ambient)
        self.thermal_mass: float = 30.0            # J / °C

        # Telemetry Cache
        self.last_voltage: float = self.v_source_nominal
        self.last_current: float = 0.0
        self.last_power: float = 0.0
        self.last_step_time: float = time.time()

    def process_command(self, cmd_line: str) -> Optional[str]:
        """
        Receives an SCPI command line and returns the response string (terminated in '\\n')
        if the command is a query ('?'), or None if it's a write action.
        """
        raw = cmd_line.strip()
        if not raw:
            return None

        upper = raw.upper()

        # --- 1. IEEE 488.2 Common Commands ---
        if upper == "*IDN?":
            return "La Trinidad,CEP,0000,0.5+sim 2026-12-10\n"

        if upper == "*RST":
            self.output_active = False
            self.mode = "CC"
            self.curr_setpoint = 0.0
            self.res_setpoint = 1000.0
            self.pow_setpoint = 0.0
            self.vcut = 0.0
            return None

        if upper == "*CLS":
            self.error_queue.clear()
            return None

        # --- 2. OUTPut Subsystem ---
        if upper.startswith("OUTP:STAT"):
            if "?" in upper:
                return "1\n" if self.output_active else "0\n"
            parts = upper.split()
            if len(parts) >= 2:
                arg = parts[1].strip()
                if arg in ("ON", "1"):
                    # Cannot turn on if protection is active or voltage > OVP
                    if self.protection_tripped == "NONE":
                        self.output_active = True
                    else:
                        logger.warning(f"Sim: Cannot enable output while {self.protection_tripped} is tripped")
                elif arg in ("OFF", "0"):
                    self.output_active = False
            return None

        if upper == "OUTP:PROT:TRIP?":
            return f"{self.protection_tripped}\n"

        if upper == "OUTP:PROT:CLE":
            # Clear protection latch if conditions are safe
            if self.heatsink_temp < ScpiProtocol.LIMITS["T_TRIP_OTP"] - 3.0:
                self.protection_tripped = "NONE"
            return None

        if upper in ("DIAG:FAN:STALL", "SIM:FAN:STALL"):
            self.trigger_fan_stall()
            return None

        if upper.startswith("SOUR:VOLT:CUT"):
            if "?" in upper:
                return f"{self.vcut:.3f}\n"
            try:
                self.vcut = max(0.0, min(31.0, float(upper.split()[1])))
            except (IndexError, ValueError):
                self.error_queue.append((-224, "Illegal parameter value"))
            return None

        if upper == "OUTP:LIM?":
            return "0\n"

        if upper.startswith("OUTP:LIM:MODE"):
            if "?" in upper:
                return f"{self.lim_mode}\n"
            parts = upper.split()
            if len(parts) >= 2 and parts[1] in ScpiProtocol.LIM_MODES:
                self.lim_mode = parts[1]
            else:
                self.error_queue.append((-224, "Illegal parameter value"))
            return None

        # --- CALibration (firmware 0.5) ---
        if upper.startswith("CAL:"):
            return self._process_cal(upper)

        # --- 3. SOURce Subsystem ---
        if upper.startswith("SOUR:FUNC"):
            if "?" in upper:
                return f"{self.mode}\n"
            parts = upper.split()
            if len(parts) >= 2:
                new_mode = parts[1].strip()
                if new_mode in ScpiProtocol.MODES:
                    self.mode = new_mode
                else:
                    self.error_queue.append((-220, "Parameter error"))
            return None

        # Setpoint Levels
        if upper.startswith("SOUR:CURR:LEV"):
            if "?" in upper:
                return f"{self.curr_setpoint:.3f}\n"
            try:
                val = float(upper.split()[1])
                self.curr_setpoint = max(0.0, min(ScpiProtocol.LIMITS["I_MAX"], val))
            except (IndexError, ValueError):
                self.error_queue.append((-222, "Data out of range"))
            return None

        if upper.startswith("SOUR:RES:LEV"):
            if "?" in upper:
                return f"{self.res_setpoint:.2f}\n"
            try:
                val = float(upper.split()[1])
                self.res_setpoint = max(ScpiProtocol.LIMITS["R_MIN"], min(ScpiProtocol.LIMITS["R_MAX"], val))
            except (IndexError, ValueError):
                self.error_queue.append((-222, "Data out of range"))
            return None

        if upper.startswith("SOUR:POW:LEV"):
            if "?" in upper:
                return f"{self.pow_setpoint:.2f}\n"
            try:
                val = float(upper.split()[1])
                self.pow_setpoint = max(0.0, min(ScpiProtocol.LIMITS["P_MAX"], val))
            except (IndexError, ValueError):
                self.error_queue.append((-222, "Data out of range"))
            return None

        # --- 4. MEASure Subsystem ---
        if upper == "MEAS:ALL?":
            self.step_physics()
            return f"{self.last_voltage:.3f}, {self.last_current:.3f}, {self.last_power:.2f}, {self.heatsink_temp:.1f}\n"

        if upper == "MEAS:VOLT?":
            self.step_physics()
            return f"{self.last_voltage:.3f}\n"

        if upper == "MEAS:CURR?":
            self.step_physics()
            return f"{self.last_current:.3f}\n"

        if upper == "MEAS:POW?":
            self.step_physics()
            return f"{self.last_power:.2f}\n"

        if upper == "MEAS:TEMP?":
            self.step_physics()
            return f"{self.heatsink_temp:.1f}\n"

        # --- 5. SYSTem Subsystem ---
        if upper == "SYST:ERR?":
            if self.error_queue:
                code, msg = self.error_queue.pop(0)
                return f'{code}, "{msg}"\n'
            return '0, "No error"\n'

        if upper == "SYST:REM":
            self.remote_mode = True
            return None

        if upper == "SYST:LOC":
            self.remote_mode = False
            return None

        # Unrecognized SCPI command
        logger.warning(f"Sim: Undefined header '{raw}'")
        self.error_queue.append((-113, "Undefined header"))
        return None

    def _process_cal(self, upper: str) -> Optional[str]:
        if upper == "CAL:STAT?":
            dirty = self.cal != (self.cal_flash or self.cal_default)
            return f"{'FLASH' if self.cal_flash else 'DEFAULT'},{1 if dirty else 0}\n"
        if upper == "CAL:SAVE":
            if self.output_active:
                self.error_queue.append((-200, "Execution error"))
            else:
                self.cal_flash = {k: list(v) for k, v in self.cal.items()}
            return None
        if upper == "CAL:DEF":
            self.cal = {k: list(v) for k, v in self.cal_default.items()}
            return None
        for key, cmd, n in ScpiProtocol.CAL_CHANNELS:
            if upper == cmd + "?":
                return ",".join(f"{v:.6f}" for v in self.cal[key]) + "\n"
            if upper.startswith(cmd + " "):
                vals = ScpiProtocol.parse_float_list(upper[len(cmd) + 1:])
                if not vals or len(vals) != n or ScpiProtocol.cal_range_errors(key, vals):
                    self.error_queue.append((-224, "Illegal parameter value"))
                else:
                    self.cal[key] = vals
                return None
        self.error_queue.append((-113, "Undefined header"))
        return None

    def step_physics(self):
        """Simulates power supply load regulation and thermal physics."""
        now = time.time()
        dt = max(0.005, min(0.5, now - self.last_step_time))
        self.last_step_time = now

        v_oc = self.v_source_nominal

        # Check OVP on source voltage even if load is OFF
        if v_oc > ScpiProtocol.LIMITS["V_TRIP_OVP"]:
            self.protection_tripped = "OVP"
            self.output_active = False

        current = 0.0
        voltage = v_oc

        # Active load regulation
        if self.output_active and self.protection_tripped == "NONE":
            if self.mode == "CC":
                target_i = self.curr_setpoint
                voltage = max(0.0, v_oc - target_i * self.r_source_internal)
                current = target_i if voltage > 0.3 else 0.0

            elif self.mode == "CR":
                target_r = max(ScpiProtocol.LIMITS["R_MIN"], self.res_setpoint)
                current = v_oc / (target_r + self.r_source_internal)
                voltage = current * target_r

            elif self.mode == "CP":
                target_p = self.pow_setpoint
                a = self.r_source_internal
                b = -v_oc
                c = target_p
                disc = b * b - 4 * a * c
                if disc >= 0:
                    current = (-b - math.sqrt(disc)) / (2 * a)
                    voltage = v_oc - current * a
                else:
                    current = v_oc / (2 * a)
                    voltage = v_oc / 2.0

            # Subtle ADC noise
            noise_v = random.gauss(0, 0.002)
            noise_i = random.gauss(0, 0.001)
            voltage = max(0.0, voltage + noise_v)
            current = max(0.0, current + noise_i)

        else:
            # Output OFF: Open circuit with minor ADC ripple
            voltage = v_oc + random.gauss(0, 0.001)
            current = 0.0

        power = voltage * current

        # Protection Trip Evaluation
        if current > ScpiProtocol.LIMITS["I_TRIP_OCP"]:
            self.protection_tripped = "OCP"
            self.output_active = False

        if power > ScpiProtocol.LIMITS["P_TRIP_OPP"]:
            self.protection_tripped = "OPP"
            self.output_active = False

        # Thermal Simulation (AMD Wraith Stealth heatsink)
        power_heat = power
        delta_t = self.heatsink_temp - self.ambient_temp
        
        fan_mult = 1.0
        if self.heatsink_temp > 40.0:
            fan_mult = 1.0 + (self.heatsink_temp - 40.0) * 0.08

        power_dissipated = (delta_t / self.thermal_resistance) * fan_mult
        net_heat_flow = power_heat - power_dissipated
        self.heatsink_temp += (net_heat_flow * dt) / self.thermal_mass

        if self.heatsink_temp < self.ambient_temp:
            self.heatsink_temp = self.ambient_temp

        if self.heatsink_temp > ScpiProtocol.LIMITS["T_TRIP_OTP"]:
            self.protection_tripped = "OTP"
            self.output_active = False

        self.last_voltage = voltage
        self.last_current = current
        self.last_power = power

        # Corte por tensión mínima, como el firmware: 0,5 s por debajo
        if self.output_active and self.vcut > 0 and voltage < self.vcut:
            if self.vcut_since is None:
                self.vcut_since = now
            elif now - self.vcut_since >= 0.5 and self.protection_tripped == "NONE":
                self.protection_tripped = "VCUT"
                self.output_active = False
        else:
            self.vcut_since = None

    def trigger_fan_stall(self):
        """Simulates cooler fan stall or tachometer disconnection."""
        self.protection_tripped = "FAN_STALL"
        self.output_active = False
