"""
Main Workbench Window for Programmable Electronic Load (STM32 BluePill Control).
Tailored for testing bench power supplies with high ergonomics:
- Top: Compact Connection, LOAD ON/OFF Switch, Status & Settings
- Left/Center: Dual-Axis Realtime Plotting + Read-only Protection Badges + Collapsible SCPI Console
- Right: 4 Big Digital Display Cards (2x2) + Spacious Setpoint Controls with Quick Step Presets
"""

import os
import csv
import time
from PyQt5.QtWidgets import (
    QMainWindow, QWidget, QVBoxLayout, QHBoxLayout, QGridLayout,
    QStatusBar, QMessageBox, QFrame, QLabel, QPushButton, QSizePolicy, QDialog,
    QScrollArea
)
from PyQt5.QtGui import QIcon
from PyQt5.QtCore import QSettings, Qt, pyqtSlot

from gui.styles import (
    get_stylesheet, get_dark_palette, COLOR_VOLTAGE, COLOR_CURRENT, COLOR_POWER, COLOR_TEMPERATURE
)
from gui.components.display_card import TelemetryDisplayCard
from gui.components.control_panel import ControlPanelWidget
from gui.components.protection_panel import ProtectionPanelWidget
from gui.components.serial_panel import SerialPanelWidget
from gui.components.plots_widget import RealtimePlotsWidget
from gui.components.serial_console import SerialConsoleWidget
from gui.components.settings_dialog import SettingsDialog
from gui.components.battery_panel import BatteryTestDialog

from comms.serial_worker import SerialWorker
from comms.protocol import ScpiProtocol

class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        # Clean title without multibyte encoding artifacts
        self.setWindowTitle("La Trinidad - Carga Electronica Programable (STM32 SCPI)")

        # Application / Window Icon
        base_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        icon_path = os.path.join(base_dir, "gui", "assets", "icon_256.png")
        if not os.path.exists(icon_path):
            icon_path = os.path.join(base_dir, "gui", "assets", "logo_trinidad.svg")
        if os.path.exists(icon_path):
            self.setWindowIcon(QIcon(icon_path))

        # Enable window maximize button natively in OS / GNOME
        self.setWindowFlags(Qt.Window | Qt.WindowMinMaxButtonsHint | Qt.WindowCloseButtonHint)
        self.setMinimumSize(960, 560)
        self.resize(1240, 680)

        # Apply dark theme and native palette
        self.setPalette(get_dark_palette())
        self.setStyleSheet(get_stylesheet(True))

        # Communication thread
        self.serial_worker = SerialWorker()
        self.serial_worker.telemetry_signal.connect(self._on_telemetry_received)
        self.serial_worker.status_signal.connect(self._on_status_received)
        self.serial_worker.connection_status_signal.connect(self._on_connection_status_changed)
        self.serial_worker.raw_data_signal.connect(self._on_raw_data_received)
        self.serial_worker.error_signal.connect(self._on_scpi_error_received)

        # Auto-logging state
        self.auto_log_enabled = False
        self.auto_log_file = None
        self.auto_log_writer = None
        self.auto_log_last_write = 0.0
        self.auto_log_interval = 1.0
        self.auto_log_interval_str = "1 s"
        self.auto_log_path = ""

        # Battery test dialog instance (on-demand modal)
        self.battery_dialog = None

        self.telemetry_count = 0
        self.init_ui()

        # Start communication thread (idle until the user presses CONECTAR)
        self.serial_worker.start()

    def init_ui(self):
        central_widget = QWidget()
        central_widget.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)
        self.setCentralWidget(central_widget)

        root_layout = QVBoxLayout(central_widget)
        root_layout.setContentsMargins(10, 8, 10, 8)
        root_layout.setSpacing(8)

        # ==========================================
        # 1. TOP HEADER BAR: SERIAL, LOAD ON/OFF & SETTINGS
        # ==========================================
        self.serial_panel = SerialPanelWidget()
        self.serial_panel.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        self.serial_panel.connect_requested.connect(self._on_connect_requested)
        self.serial_panel.disconnect_requested.connect(self._on_disconnect_requested)
        self.serial_panel.open_settings_requested.connect(self._open_settings_dialog)
        root_layout.addWidget(self.serial_panel, stretch=0)

        # Main horizontal split: [Left: Graphs & Alarms] vs [Right: Readouts & Controls]
        main_split = QHBoxLayout()
        main_split.setSpacing(10)

        # ==========================================
        # 2. LEFT / CENTER COLUMN: CHARTS & LOGS
        # ==========================================
        left_column = QVBoxLayout()
        left_column.setSpacing(8)

        # 2.1 Live Dual-Axis Plots (PyQtGraph)
        self.plots_widget = RealtimePlotsWidget()
        self.plots_widget.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)
        left_column.addWidget(self.plots_widget, stretch=6)

        # 2.2 Protection Status Badges & Rearm Action
        self.protection_panel = ProtectionPanelWidget()
        self.protection_panel.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        self.protection_panel.rearm_requested.connect(self._on_rearm_requested)
        left_column.addWidget(self.protection_panel, stretch=0)

        # 2.3 Collapsible SCPI Console & Diagnostic Drawer
        self.serial_console = SerialConsoleWidget()
        self.serial_console.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        self.serial_console.set_send_callback(self._on_manual_scpi_sent)
        left_column.addWidget(self.serial_console, stretch=0)

        main_split.addLayout(left_column, stretch=5)

        # ==========================================
        # 3. RIGHT COLUMN: READOUTS & CONTROLS (With responsive ScrollArea for lower screen resolutions)
        # ==========================================
        right_container = QWidget()
        right_layout = QVBoxLayout(right_container)
        right_layout.setContentsMargins(0, 0, 4, 0)
        right_layout.setSpacing(8)

        # 3.1 Digital Display Readout Grid
        readout_frame = QFrame()
        readout_frame.setProperty("class", "card")
        readout_frame.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        readout_layout = QVBoxLayout(readout_frame)
        readout_layout.setContentsMargins(10, 8, 10, 8)
        readout_layout.setSpacing(6)

        readout_header = QHBoxLayout()
        lbl_readouts = QLabel("MEDICIONES EN TIEMPO REAL")
        lbl_readouts.setStyleSheet("font-size: 11px; font-weight: 800; color: #8A99B5; letter-spacing: 0.8px;")
        readout_header.addWidget(lbl_readouts)
        readout_header.addStretch()

        btn_reset_peaks = QPushButton("⟲ Picos")
        btn_reset_peaks.setStyleSheet("font-size: 10px; font-weight: 700; padding: 2px 8px;")
        btn_reset_peaks.setToolTip("Reiniciar seguimiento de picos Mín/Máx")
        btn_reset_peaks.clicked.connect(self._reset_all_peaks)
        readout_header.addWidget(btn_reset_peaks)

        # Battery Test Activation Button (On-demand modal dialog)
        self.btn_battery_test = QPushButton("🔋 Ensayo Batería")
        self.btn_battery_test.setStyleSheet("font-size: 10px; font-weight: 700; padding: 2px 8px; color: #38BDF8;")
        self.btn_battery_test.setToolTip("Abrir ventana modal para Ensayo de Descarga de Baterías")
        self.btn_battery_test.clicked.connect(self._open_battery_test_dialog)
        readout_header.addWidget(self.btn_battery_test)

        readout_layout.addLayout(readout_header)

        self.grid_readouts = QGridLayout()
        self.grid_readouts.setSpacing(6)

        self.card_voltage = TelemetryDisplayCard("Tensión", "V", COLOR_VOLTAGE, decimals=2)
        self.card_current = TelemetryDisplayCard("Corriente", "A", COLOR_CURRENT, decimals=3)
        self.card_power = TelemetryDisplayCard("Potencia", "W", COLOR_POWER, decimals=2)
        self.card_temp = TelemetryDisplayCard("Temperatura", "°C", COLOR_TEMPERATURE, decimals=1)

        self.card_voltage.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        self.card_current.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        self.card_power.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        self.card_temp.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)

        self.grid_readouts.addWidget(self.card_voltage, 0, 0)
        self.grid_readouts.addWidget(self.card_current, 0, 1)
        self.grid_readouts.addWidget(self.card_power, 1, 0)
        self.grid_readouts.addWidget(self.card_temp, 1, 1)

        self.grid_readouts.setColumnStretch(0, 1)
        self.grid_readouts.setColumnStretch(1, 1)

        readout_layout.addLayout(self.grid_readouts)
        right_layout.addWidget(readout_frame, stretch=0)

        # 3.2 Operating Mode & Setpoint Controls (Spacious & Clear)
        self.control_panel = ControlPanelWidget()
        self.control_panel.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        self.control_panel.mode_changed.connect(self._on_mode_changed)
        self.control_panel.setpoint_changed.connect(self._on_setpoint_changed)
        self.control_panel.load_toggled.connect(self._on_output_toggled)
        right_layout.addWidget(self.control_panel, stretch=0)

        right_layout.addStretch(1)

        # Responsive Scroll Area for right column
        self.right_scroll = QScrollArea()
        self.right_scroll.setWidget(right_container)
        self.right_scroll.setWidgetResizable(True)
        self.right_scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarAlwaysOff)
        self.right_scroll.setFrameShape(QFrame.NoFrame)
        self.right_scroll.setStyleSheet("""
            QScrollArea {
                background: transparent;
                border: none;
            }
            QScrollBar:vertical {
                background: #0C0E14;
                width: 6px;
                margin: 0px;
                border-radius: 3px;
            }
            QScrollBar::handle:vertical {
                background: #232738;
                min-height: 20px;
                border-radius: 3px;
            }
            QScrollBar::handle:vertical:hover {
                background: #00D2FF;
            }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
                height: 0px;
            }
        """)

        main_split.addWidget(self.right_scroll, stretch=3)
        root_layout.addLayout(main_split, stretch=1)

        # ==========================================
        # 4. BOTTOM STATUS BAR
        # ==========================================
        self.status_bar = QStatusBar()
        self.setStatusBar(self.status_bar)
        self.status_bar.showMessage("Listo. Presioná CONECTAR para iniciar la comunicación.")

    def _reset_all_peaks(self):
        self.card_voltage.reset_peaks()
        self.card_current.reset_peaks()
        self.card_power.reset_peaks()
        self.card_temp.reset_peaks()
        self.status_bar.showMessage("Picos de medición reseteados.", 2500)

    # --- Battery Test Modal Dialog Handlers ---
    def _open_battery_test_dialog(self):
        """Opens dedicated battery discharge test modal dialog on-demand."""
        if self.battery_dialog is None:
            self.battery_dialog = BatteryTestDialog(self)
            self.battery_dialog.load_toggle_requested.connect(self._on_battery_load_toggle_requested)
            self.battery_dialog.panel.cutoff_tripped.connect(self._on_battery_cutoff_tripped)
            self.battery_dialog.panel.setpoint_changed.connect(self._on_battery_current_changed)
            self.battery_dialog.panel.cutoff_changed.connect(
                lambda v: self.serial_worker.send_command(ScpiProtocol.format_set_vcut(v))
                if self.control_panel.is_load_on else None)

        is_load_on = self.control_panel.is_load_on
        self.battery_dialog.update_load_state(is_load_on)
        self.battery_dialog.exec_()
        # Fuera del ensayo el corte por tensión no tiene sentido: apagarlo
        self.serial_worker.send_command(ScpiProtocol.format_set_vcut(0.0))

    def _on_battery_load_toggle_requested(self, is_active: bool):
        if is_active:
            # Set to CC mode and set discharge current
            self.control_panel.set_mode("CC")
            i_dis = self.battery_dialog.panel.discharge_current
            self.control_panel.spin_setpoint.setValue(i_dis)
            # El corte lo hace la carga (sigue andando si la PC se cuelga)
            self.serial_worker.send_command(
                ScpiProtocol.format_set_vcut(self.battery_dialog.panel.cutoff_voltage))
        self._on_output_toggled(is_active)
        self.control_panel.set_load_status(is_active)
        if self.battery_dialog:
            self.battery_dialog.update_load_state(is_active)

    def _on_battery_cutoff_tripped(self, stats: dict):
        # Automatically disable load on cut-off threshold trip
        self._on_output_toggled(False)
        self.control_panel.set_load_status(False)
        if self.battery_dialog:
            self.battery_dialog.update_load_state(False)

        v = stats.get('voltage', 0.0)
        v_cut = stats.get('cutoff', 0.0)
        mah = stats.get('mah', 0.0)
        wh = stats.get('wh', 0.0)
        time_str = stats.get('time_str', '')
        quien = "por la carga" if stats.get('by_load') else "por la interfaz (respaldo)"
        msg = (
            f"🔋 CORTE DE BATERÍA ALCANZADO (V={v:.2f}V <= {v_cut:.2f}V).\n"
            f"Carga DESCONECTADA {quien}.\n"
            f"Capacidad entregada: {mah:.1f} mAh ({wh:.3f} Wh) en {time_str}."
        )
        self.status_bar.showMessage(msg, 8000)
        QMessageBox.information(self, "Ensayo de Batería Finalizado", msg)

    def _on_battery_current_changed(self, i_val: float):
        self.control_panel.set_mode("CC")
        self.control_panel.spin_setpoint.setValue(i_val)

    # --- Communication Slot Handlers ---
    def _on_connect_requested(self, port: str, baud: int, is_sim: bool):
        self.serial_worker.connect_target(port, baud, is_sim)
        # La carga no guarda el modo ante un DUT limitado (arranca en TRACK)
        lim_mode = QSettings("LaTrinidad", "interfaz").value("lim_mode", "TRACK")
        if lim_mode in ScpiProtocol.LIM_MODES:
            self.serial_worker.send_command(ScpiProtocol.format_set_lim_mode(lim_mode))

    def _on_disconnect_requested(self):
        self.control_panel.set_load_status(False)
        self.serial_worker.disconnect_target()

    def _on_mode_changed(self, mode: str):
        cmd = ScpiProtocol.format_set_mode(mode)
        self.serial_worker.send_command(cmd)
        # La carga elige la consigna del modo nuevo sin salto: pedirla para mostrarla
        self.serial_worker.send_command(ScpiProtocol.format_query_level(mode))

    def _on_setpoint_changed(self, val: float):
        mode = self.control_panel.current_mode
        cmd = ScpiProtocol.format_set_level(mode, val)
        self.serial_worker.send_command(cmd)

    def _on_output_toggled(self, is_active: bool):
        cmd = ScpiProtocol.format_set_output(is_active)
        self.serial_worker.send_command(cmd)
        if self.battery_dialog is not None:
            self.battery_dialog.update_load_state(is_active)

    def _on_rearm_requested(self):
        self.serial_worker.send_command(ScpiProtocol.CMD_PROT_CLEAR)
        self.serial_worker.send_command(ScpiProtocol.CMD_PROT_TRIP_QUERY)

    def _on_manual_scpi_sent(self, cmd_str: str):
        self.serial_worker.send_command(cmd_str)

    # --- Telemetry & Status Callbacks ---
    @pyqtSlot(dict)
    def _on_telemetry_received(self, data: dict):
        self.telemetry_count += 1
        v = data.get('voltage', 0.0)
        i = data.get('current', 0.0)
        p = data.get('power', 0.0)
        t = data.get('temp', 25.0)
        ts = data.get('timestamp', time.time())

        # 1. Update Display Cards
        self.card_voltage.update_value(v)
        self.card_current.update_value(i)
        self.card_power.update_value(p)
        self.card_temp.update_value(t)

        # 2. Update voltage feedback for power dissipation calculation
        self.control_panel.update_voltage_feedback(v)

        # 3. Add point to Live Charts
        self.plots_widget.add_telemetry_point(data)

        # 4. Update Battery Test if active
        # Sólo con la ventana del ensayo abierta: cerrada, el panel no integra ni
        # corta (antes su corte de respaldo seguía vigilando y apagaba la carga)
        if self.battery_dialog is not None and self.battery_dialog.isVisible():
            self.battery_dialog.panel.process_telemetry(v, i, p, ts, self.control_panel.is_load_on)

        # 5. Continuous Auto-Logging to CSV if enabled
        if self.auto_log_enabled and self.auto_log_writer:
            if ts - self.auto_log_last_write >= self.auto_log_interval:
                self.auto_log_last_write = ts
                try:
                    self.auto_log_writer.writerow([f"{ts:.2f}", f"{v:.4f}", f"{i:.4f}", f"{p:.3f}", f"{t:.2f}"])
                    self.auto_log_file.flush()
                except Exception:
                    pass

        # Update status bar message
        mode = self.control_panel.current_mode
        out_state = "ENCENDIDA" if self.control_panel.is_load_on else "APAGADA"
        self.status_bar.showMessage(f"Modo: {mode} | Carga: {out_state} | Muestras RX: {self.telemetry_count}")

    @pyqtSlot(dict)
    def _on_status_received(self, data: dict):
        if 'output_active' in data:
            out_act = data['output_active']
            if self.control_panel.is_load_on != out_act:
               self.control_panel.set_load_status(out_act)
            if self.battery_dialog is not None:
               self.battery_dialog.update_load_state(out_act)
        if 'idn' in data:
            idn = data['idn']
            self.serial_panel.set_firmware(idn['firmware'])
            if idn['version'] < (0, 5):
                self.status_bar.showMessage(
                    f"⚠️ Firmware {idn['firmware'] or '?'}: sin calibración por SCPI, TRACK/TRIP ni "
                    "corte por tensión (requieren 0.5)", 10000)

        if data.get('protection_trip') == "VCUT":
            # Fin de descarga: no es una falla. Cerrar el ensayo y reconocer.
            if self.battery_dialog is not None and not self.battery_dialog.panel.cutoff_reached:
                self.battery_dialog.panel.finish(self.battery_dialog.panel.cutoff_voltage, by_load=True)
            self.serial_worker.send_command(ScpiProtocol.CMD_PROT_CLEAR)
            self.serial_worker.send_command(ScpiProtocol.CMD_PROT_TRIP_QUERY)

        if 'protection_trip' in data:
            trip = data['protection_trip']
            self.protection_panel.update_protection_status(trip)
            if trip not in ("NONE", "OK", ""):
                self.status_bar.showMessage(f"⚠️ PROTECCIÓN DISPARADA: {trip}", 4000)

        if 'mode' in data:
            mode = data['mode'].upper()
            if mode in ScpiProtocol.MODES and mode != self.control_panel.current_mode:
                self.control_panel.set_mode(mode)

        if 'level' in data:
            mode, val = data['level']
            self.control_panel.set_load_setpoint(mode, val)

        if 'limited' in data:
            self.protection_panel.set_limited(data['limited'], data.get('lim_ceiling'))

    @pyqtSlot(bool, str)
    def _on_connection_status_changed(self, is_connected: bool, message: str):
        self.serial_panel.update_connection_status(is_connected, message)
        if not is_connected:
            self.control_panel.set_load_status(False)
            if self.battery_dialog is not None:
                self.battery_dialog.update_load_state(False)

    @pyqtSlot(str, bool)
    def _on_raw_data_received(self, text: str, is_tx: bool):
        self.serial_console.append_log(text, is_tx)

    @pyqtSlot(str)
    def _on_scpi_error_received(self, err_msg: str):
        self.status_bar.showMessage(f"⚠️ {err_msg}", 5000)

    def _disconnect_settings(self, dlg):
        for sig, slot in ((self.serial_worker.calib_signal, dlg.cal_tab.on_calib_data),
                          (self.serial_worker.status_signal, dlg.cal_tab.on_status)):
            try:
                sig.disconnect(slot)
            except TypeError:
                pass

    # --- Settings Dialog Handler ---
    def _open_settings_dialog(self, tab_index: int = 0):
        baud = getattr(self.serial_panel, 'baudrate', 115200)
        is_sim = getattr(self.serial_panel, 'is_simulation', False)
        dlg = SettingsDialog(baud, is_sim, self.plots_widget, self)
        dlg.settings_applied.connect(self._on_settings_applied)
        dlg.trigger_command.connect(self.serial_worker.send_command)
        self.serial_worker.calib_signal.connect(dlg.cal_tab.on_calib_data)
        self.serial_worker.status_signal.connect(dlg.cal_tab.on_status)
        dlg.finished.connect(lambda _r: self._disconnect_settings(dlg))
        dlg.cal_tab.read_from_load()

        if tab_index > 0:
            dlg.select_tab(tab_index)

        # Pre-cargar el estado actual del auto-log para no perderlo al reabrir
        if self.auto_log_enabled:
            dlg.chk_auto_log.setChecked(True)
            dlg.auto_log_path = self.auto_log_path
            dlg.lbl_path.setText(os.path.basename(self.auto_log_path))
            dlg.combo_interval.setCurrentText(self.auto_log_interval_str)

        if dlg.exec_() != QDialog.Accepted:
            return

        # Update auto-log settings from dialog
        if dlg.chk_auto_log.isChecked() and dlg.auto_log_path:
            if (not self.auto_log_enabled or self.auto_log_path != dlg.auto_log_path
                    or self.auto_log_interval_str != dlg.combo_interval.currentText()):
                self._start_auto_logging(dlg.auto_log_path, dlg.combo_interval.currentText())
        else:
            self._stop_auto_logging()

    def _on_settings_applied(self, baud: int, is_sim: bool):
        self.serial_panel.set_baudrate(baud)
        self.serial_panel.set_simulation_mode(is_sim)
        self.status_bar.showMessage(f"Ajustes aplicados: {baud} bps, {'simulador' if is_sim else 'puerto real'}", 3000)

    def _start_auto_logging(self, path: str, interval_str: str):
        self._stop_auto_logging()
        try:
            self.auto_log_file = open(path, mode='a', newline='', encoding='utf-8')
            self.auto_log_writer = csv.writer(self.auto_log_file)
            if os.path.getsize(path) == 0:
                self.auto_log_writer.writerow(["Timestamp", "Tension_V", "Corriente_A", "Potencia_W", "Temperatura_C"])
            self.auto_log_enabled = True
            self.auto_log_path = path

            int_map = {
                "100 ms (10 Hz)": 0.1,
                "500 ms (2 Hz)": 0.5,
                "1 s": 1.0,
                "2 s": 2.0,
                "5 s": 5.0
            }
            self.auto_log_interval = int_map.get(interval_str, 1.0)
            self.auto_log_interval_str = interval_str
            self.status_bar.showMessage(f"Auto-logging iniciado en: {os.path.basename(path)}", 3000)
        except Exception as e:
            QMessageBox.critical(self, "Error de Logging", f"No se pudo iniciar la grabación:\n{e}")

    def _stop_auto_logging(self):
        self.auto_log_enabled = False
        if self.auto_log_file:
            try:
                self.auto_log_file.close()
            except Exception:
                pass
            self.auto_log_file = None
            self.auto_log_writer = None

    def showEvent(self, event):
        super().showEvent(event)
        self._apply_native_dark_titlebar()

    def _apply_native_dark_titlebar(self):
        """Enforces dark window frame decorations across X11, XWayland and GNOME."""
        try:
            win_id = int(self.winId())
            if win_id:
                import subprocess
                subprocess.run(
                    ["xprop", "-id", str(win_id), "-f", "_GTK_THEME_VARIANT", "8u", "-set", "_GTK_THEME_VARIANT", "dark"],
                    check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
                )
        except Exception:
            pass

    def closeEvent(self, event):
        """Clean shutdown of worker threads and open files."""
        self._stop_auto_logging()
        self.serial_worker.stop()
        event.accept()
