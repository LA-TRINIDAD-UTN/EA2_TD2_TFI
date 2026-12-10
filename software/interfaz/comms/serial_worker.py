"""
Multi-threaded SCPI Communication Worker for Programmable Electronic Load.
Implements non-blocking Request-Response communication over physical Serial (PySerial)
and virtual hardware simulation with QThread and Qt Signals.
"""

import os
import time
import logging
from typing import Optional, List
from PyQt5.QtCore import QThread, pyqtSignal, QMutex, QMutexLocker
import serial
import serial.tools.list_ports

from comms.protocol import ScpiProtocol
from comms.simulator import ElectronicLoadSimulator

logger = logging.getLogger(__name__)

class SerialWorker(QThread):
    """
    QThread worker that handles SCPI serial transactions.
    Ensures that only ONE query is in flight at any given time (request-response).
    """

    # Qt Signals to Main GUI Thread
    telemetry_signal = pyqtSignal(dict)           # V, I, P, T, timestamp
    status_signal = pyqtSignal(dict)              # Output active, trip, mode, setpoints
    connection_status_signal = pyqtSignal(bool, str) # is_connected, message
    raw_data_signal = pyqtSignal(str, bool)       # text, is_tx
    error_signal = pyqtSignal(str)                # error message
    calib_signal = pyqtSignal(dict)               # {'volt': [g, o]} | {'state': 'FLASH', 'dirty': bool}

    def __init__(self):
        super().__init__()
        self.mutex = QMutex()
        self.running: bool = False

        # Connection parameters
        self.port_name: str = ""
        self.baudrate: int = 115200
        self.is_simulation: bool = True
        self.ser: Optional[serial.Serial] = None
        # Solo el hilo del worker abre/cierra self.ser; la GUI pide vía estos flags
        self.active: bool = False
        self.close_requested: bool = False

        # Virtual hardware simulator
        self.simulator = ElectronicLoadSimulator()

        # Outgoing command queue (priority over routine polling)
        self.outgoing_queue: List[str] = []

        # Internal state tracking
        self.last_telemetry_poll = 0.0
        self.last_status_poll = 0.0
        self.poll_telemetry_interval = 0.100  # 100 ms (10 Hz)
        self.poll_status_interval = 1.000     # 1000 ms (1 Hz)

    # USB CDC de la carga (firmware 0.5): pid.codes 1209:0001
    CEP_USB_VID_PID = (0x1209, 0x0001)

    @classmethod
    def get_available_ports(cls) -> List[tuple]:
        """Puertos detectados como (ruta, etiqueta), con el USB de la carga primero.

        Para el USB de la carga se usa el enlace de /dev/serial/by-id, que no cambia
        si al reiniciarla vuelve como ttyACM1 en vez de ttyACM0."""
        cep, others = [], []
        try:
            for p in serial.tools.list_ports.comports():
                if (p.vid, p.pid) == cls.CEP_USB_VID_PID:
                    path = p.device
                    by_id = "/dev/serial/by-id"
                    if os.path.isdir(by_id):
                        for name in sorted(os.listdir(by_id)):
                            full = os.path.join(by_id, name)
                            if os.path.realpath(full) == os.path.realpath(p.device):
                                path = full
                                break
                    cep.append((path, f"CEP USB ({os.path.basename(p.device)})"))
                elif p.vid is None and os.path.basename(p.device).startswith("ttyS"):
                    continue    # UART de la placa madre (ttyS0..31), casi nunca existen
                else:
                    desc = p.product or (p.description if p.description != "n/a" else "")
                    label = os.path.basename(p.device) + (f" — {desc}" if desc else "")
                    others.append((p.device, label))
        except Exception as e:
            logger.error(f"Error enumerating serial ports: {e}")
        return cep + sorted(others)

    def connect_target(self, port: str, baud: int = 115200, simulation: bool = False):
        """Requests connection to physical serial port or virtual simulator."""
        with QMutexLocker(self.mutex):
            self.port_name = port
            self.baudrate = baud
            self.is_simulation = simulation
            self.active = True
            # Si quedó abierto otro puerto/baud, el worker lo cierra antes de reabrir
            self.close_requested = True
            self.outgoing_queue.clear()
            # Queue initial setup commands
            self.outgoing_queue.append(ScpiProtocol.CMD_IDN)
            self.outgoing_queue.append(ScpiProtocol.CMD_SYST_REM)
            self.outgoing_queue.append(ScpiProtocol.CMD_FUNC_QUERY)
            self.outgoing_queue.append(ScpiProtocol.CMD_CURR_QUERY)
            self.outgoing_queue.append(ScpiProtocol.CMD_OUTP_QUERY)

    def disconnect_target(self):
        """Requests disconnection; the worker thread closes the port on its next cycle."""
        with QMutexLocker(self.mutex):
            self.active = False
            self.close_requested = True
            self.outgoing_queue.clear()
        self.connection_status_signal.emit(False, "Desconectado")

    def _close_port(self):
        """Returns panel to local control and closes the port. Worker thread only."""
        if self.ser and self.ser.is_open:
            try:
                self.ser.write(ScpiProtocol.CMD_SYST_LOC.encode('utf-8'))
                self.ser.flush()
            except Exception:
                pass
            try:
                self.ser.close()
            except Exception:
                pass
            logger.info(f"Closed physical serial port {self.ser.port}")
        self.ser = None

    def send_command(self, cmd_str: str):
        """Queues an SCPI command string to be executed."""
        if not cmd_str.endswith('\n'):
            cmd_str += '\n'
        with QMutexLocker(self.mutex):
            self.outgoing_queue.append(cmd_str)

    def run(self):
        self.running = True
        logger.info("Serial Worker thread started.")

        while self.running:
            with QMutexLocker(self.mutex):
                is_sim = self.is_simulation
                port = self.port_name
                baud = self.baudrate
                active = self.active
                close_requested = self.close_requested
                self.close_requested = False
                pending_cmd = self.outgoing_queue.pop(0) if (active and self.outgoing_queue) else None

            if close_requested:
                self._close_port()

            if not active:
                self.msleep(50)
                continue

            now = time.time()

            if is_sim:
                # ==========================================
                # SIMULATION BACKEND
                # ==========================================
                self._handle_simulation_step(pending_cmd, now)
                self.msleep(20)

            else:
                # ==========================================
                # PHYSICAL SERIAL PORT BACKEND
                # ==========================================
                self._handle_physical_serial_step(port, baud, pending_cmd, now)
                self.msleep(10)

        self._close_port()

    def _handle_simulation_step(self, pending_cmd: Optional[str], now: float):
        """Processes simulation commands and updates."""
        # 1. Process pending command if any
        if pending_cmd:
            self.raw_data_signal.emit(pending_cmd.strip(), True)
            resp = self.simulator.process_command(pending_cmd)
            if resp:
                self.raw_data_signal.emit(resp.strip(), False)
                self._dispatch_scpi_response(pending_cmd, resp)

        # 2. Routine periodic telemetry polling (10 Hz)
        if now - self.last_telemetry_poll >= self.poll_telemetry_interval:
            self.last_telemetry_poll = now
            resp = self.simulator.process_command(ScpiProtocol.CMD_MEAS_ALL)
            if resp:
                parsed = ScpiProtocol.parse_measure_all(resp)
                if parsed:
                    parsed['timestamp'] = now
                    self.telemetry_signal.emit(parsed)

        # 3. Routine periodic status/protection polling (1 Hz)
        if now - self.last_status_poll >= self.poll_status_interval:
            self.last_status_poll = now
            resp_prot = self.simulator.process_command(ScpiProtocol.CMD_PROT_TRIP_QUERY)
            resp_outp = self.simulator.process_command(ScpiProtocol.CMD_OUTP_QUERY)
            resp_func = self.simulator.process_command(ScpiProtocol.CMD_FUNC_QUERY)
            resp_curr = self.simulator.process_command(ScpiProtocol.CMD_CURR_QUERY)
            resp_lim = self.simulator.process_command(ScpiProtocol.CMD_LIM_QUERY)

            status_dict = {
                'protection_trip': ScpiProtocol.parse_protection_trip(resp_prot or "NONE"),
                'output_active': ScpiProtocol.parse_output_state(resp_outp or "0"),
                'mode': (resp_func or "CC").strip(),
                'setpoint': float((resp_curr or "0.0").strip()) if resp_curr else 0.0
            }
            status_dict.update(self._parse_limited(resp_lim))
            self.status_signal.emit(status_dict)

    def _handle_physical_serial_step(self, port: str, baud: int, pending_cmd: Optional[str], now: float):
        """Manages physical serial port with synchronous request-response queries."""
        if not port:
            self.msleep(100)
            return

        # Ensure serial port is connected
        if not self.ser or not self.ser.is_open:
            try:
                self.ser = serial.Serial(port=port, baudrate=baud, timeout=0.25)
                self.connection_status_signal.emit(True, f"Conectado: {port}")
                logger.info(f"Opened physical serial port {port} @ {baud}")
            except Exception as e:
                self.connection_status_signal.emit(False, f"Error: {str(e)}")
                self.msleep(1000)
                return

        # 1. Execute Priority User Command
        if pending_cmd:
            is_query = "?" in pending_cmd
            resp = self._execute_serial_transaction(pending_cmd, expect_response=is_query)
            if resp and is_query:
                self._dispatch_scpi_response(pending_cmd, resp)

        # 2. Telemetry Polling (10 Hz)
        elif now - self.last_telemetry_poll >= self.poll_telemetry_interval:
            self.last_telemetry_poll = now
            resp = self._execute_serial_transaction(ScpiProtocol.CMD_MEAS_ALL, expect_response=True)
            if resp:
                parsed = ScpiProtocol.parse_measure_all(resp)
                if parsed:
                    parsed['timestamp'] = now
                    self.telemetry_signal.emit(parsed)

        # 3. Status Polling (1 Hz)
        elif now - self.last_status_poll >= self.poll_status_interval:
            self.last_status_poll = now
            resp_prot = self._execute_serial_transaction(ScpiProtocol.CMD_PROT_TRIP_QUERY, expect_response=True)
            resp_outp = self._execute_serial_transaction(ScpiProtocol.CMD_OUTP_QUERY, expect_response=True)
            resp_lim = self._execute_serial_transaction(ScpiProtocol.CMD_LIM_QUERY, expect_response=True)

            trip = ScpiProtocol.parse_protection_trip(resp_prot or "NONE")
            outp = ScpiProtocol.parse_output_state(resp_outp or "0")
            status = {'protection_trip': trip, 'output_active': outp}
            status.update(self._parse_limited(resp_lim))
            self.status_signal.emit(status)

    def _execute_serial_transaction(self, cmd: str, expect_response: bool) -> Optional[str]:
        """Sends command to physical serial port and optionally waits for one line of response."""
        if not self.ser or not self.ser.is_open:
            return None
        try:
            self.ser.write(cmd.encode('utf-8'))
            self.raw_data_signal.emit(cmd.strip(), True)

            if expect_response:
                line = self.ser.readline().decode('utf-8', errors='ignore').strip()
                if line:
                    self.raw_data_signal.emit(line, False)
                    return line
            return None
        except Exception as e:
            logger.error(f"Serial communication error: {e}")
            self.connection_status_signal.emit(False, f"Error de comunicación: {e}")
            if self.ser:
                try:
                    self.ser.close()
                except Exception:
                    pass
            self.ser = None
            return None

    @staticmethod
    def _parse_limited(response: Optional[str]) -> dict:
        """OUTP:LIM? -> '0' | '1,<techo A>'. Firmware viejo: sin respuesta, no informa nada."""
        if not response:
            return {}
        vals = ScpiProtocol.parse_float_list(response)
        if not vals:
            return {}
        out = {'limited': vals[0] == 1}
        if len(vals) > 1:
            out['lim_ceiling'] = vals[1]
        return out

    def _dispatch_scpi_response(self, query_cmd: str, response: str):
        """Dispatches query response to appropriate signals."""
        cmd_upper = query_cmd.strip().upper()
        if cmd_upper.startswith("*IDN?"):
            self.status_signal.emit({'idn': ScpiProtocol.parse_idn(response)})
            return
        if cmd_upper.startswith("CAL:STAT?"):
            parts = response.strip().split(",")
            self.calib_signal.emit({'state': parts[0].strip(),
                                    'dirty': len(parts) > 1 and parts[1].strip() == "1"})
            return
        if cmd_upper.startswith("CAL:"):
            for key, cmd, _n in ScpiProtocol.CAL_CHANNELS:
                if cmd_upper.startswith(cmd + "?"):
                    vals = ScpiProtocol.parse_float_list(response)
                    if vals:
                        self.calib_signal.emit({key: vals})
            return
        if cmd_upper.startswith("OUTP:LIM:MODE?"):
            self.status_signal.emit({'lim_mode': response.strip().upper()})
            return
        if cmd_upper.startswith("OUTP:LIM?"):
            self.status_signal.emit(self._parse_limited(response))
            return
        if "MEAS:ALL?" in cmd_upper:
            parsed = ScpiProtocol.parse_measure_all(response)
            if parsed:
                parsed['timestamp'] = time.time()
                self.telemetry_signal.emit(parsed)
        elif "OUTP:PROT:TRIP?" in cmd_upper:
            trip = ScpiProtocol.parse_protection_trip(response)
            self.status_signal.emit({'protection_trip': trip})
        elif "OUTP:STAT?" in cmd_upper:
            state = ScpiProtocol.parse_output_state(response)
            self.status_signal.emit({'output_active': state})
        elif cmd_upper.startswith(("SOUR:CURR:LEV?", "SOUR:RES:LEV?", "SOUR:POW:LEV?")):
            mode = {"CURR": "CC", "RES": "CR", "POW": "CP"}[cmd_upper.split(":")[1]]
            try:
                self.status_signal.emit({'level': (mode, float(response.strip()))})
            except ValueError:
                pass
        elif "SOUR:FUNC?" in cmd_upper:
            mode = response.strip().upper()
            self.status_signal.emit({'mode': mode})
        elif "SYST:ERR?" in cmd_upper:
            code, msg = ScpiProtocol.parse_system_error(response)
            if code != 0:
                self.error_signal.emit(f"SCPI Error {code}: {msg}")
            self.calib_signal.emit({'last_error': (code, msg)})

    def stop(self):
        """Stops the worker thread cleanly."""
        self.running = False
        self.disconnect_target()
        self.wait(1000)
