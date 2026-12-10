"""
Compact Serial & Instrument Control Header Bar for Workbench.
Features:
- Port selection and clearly labeled Refresh button (↻ Refrescar)
- Connect/Disconnect button
- Hardware / Simulator status badge
- Settings launcher button
(Baudrate and Demo/Simulation mode are configured in Settings per requirements)
"""

import os
from PyQt5.QtWidgets import (
    QFrame, QHBoxLayout, QLabel, QComboBox, QPushButton
)
from PyQt5.QtCore import pyqtSignal, pyqtSlot, Qt, QSettings

from comms.serial_worker import SerialWorker

class SerialPanelWidget(QFrame):
    connect_requested = pyqtSignal(str, int, bool) # (port, baud, is_simulation)
    disconnect_requested = pyqtSignal()
    open_settings_requested = pyqtSignal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("serial_panel")
        self.setProperty("class", "card")
        self.is_connected = False

        # Config persistente (~/.config/LaTrinidad/interfaz.conf); baud y simulador
        # se cambian desde SettingsDialog, el puerto al conectar
        self.settings = QSettings("LaTrinidad", "interfaz")
        self.preferred_port: str = self.settings.value("serial/port", "", type=str)
        self._first_scan = True
        self.firmware = ""
        self.baudrate: int = self.settings.value("serial/baudrate", 115200, type=int)
        self.is_simulation: bool = self.settings.value("serial/simulation", False, type=bool)

        self.init_ui()

    def init_ui(self):
        layout = QHBoxLayout(self)
        layout.setContentsMargins(12, 6, 12, 6)
        layout.setSpacing(10)

        # App Identity
        lbl_logo = QLabel("⚡ LA TRINIDAD")
        lbl_logo.setStyleSheet("font-size: 13px; font-weight: 900; color: #00D2FF; letter-spacing: 0.8px;")
        layout.addWidget(lbl_logo)

        layout.addSpacing(6)

        # Port Selector
        lbl_port = QLabel("Puerto:")
        lbl_port.setStyleSheet("color: #8A99B5; font-size: 11px;")
        layout.addWidget(lbl_port)

        self.combo_port = QComboBox()
        self.combo_port.setMinimumWidth(170)
        layout.addWidget(self.combo_port)

        # Clearly Labeled Refresh Button
        self.btn_refresh = QPushButton("↻ Refrescar")
        self.btn_refresh.setFixedHeight(28)
        self.btn_refresh.setMinimumWidth(85)
        self.btn_refresh.setStyleSheet("font-size: 11px; font-weight: 700; padding: 2px 8px;")
        self.btn_refresh.setToolTip("Actualizar lista de puertos serie disponibles")
        self.btn_refresh.clicked.connect(self.refresh_ports)
        layout.addWidget(self.btn_refresh)

        # Connect / Disconnect Button
        self.btn_connect = QPushButton("CONECTAR")
        self.btn_connect.setProperty("class", "btn_primary")
        self.btn_connect.setFixedHeight(28)
        self.btn_connect.setMinimumWidth(85)
        self.btn_connect.clicked.connect(self._toggle_connection)
        layout.addWidget(self.btn_connect)

        layout.addStretch()

        # Connection Status Indicator
        self.lbl_status = QLabel("○ DESCONECTADO")
        self.lbl_status.setStyleSheet("color: #8A99B5; font-weight: 800; font-size: 11px;")
        layout.addWidget(self.lbl_status)

        layout.addSpacing(8)

        # Settings Button
        self.btn_settings = QPushButton("⚙️ Ajustes")
        self.btn_settings.setFixedHeight(28)
        self.btn_settings.setStyleSheet("font-weight: 700; font-size: 11px; padding: 4px 10px;")
        self.btn_settings.clicked.connect(lambda: self.open_settings_requested.emit())
        layout.addWidget(self.btn_settings)

        self.refresh_ports()
        self.set_simulation_mode(self.is_simulation)

    def current_port(self) -> str:
        return self.combo_port.currentData() or self.combo_port.currentText()

    def refresh_ports(self):
        """Scans detected serial ports.

        Al abrir la interfaz se elige el USB de la carga si está enchufado (va
        primero en la lista); si no, el último puerto usado. Al refrescar se
        mantiene lo que esté elegido."""
        ports = SerialWorker.get_available_ports()
        cep_present = any(label.startswith("CEP USB") for _p, label in ports)
        if self._first_scan and cep_present:
            current = ports[0][0]
        else:
            current = (self.current_port() if self.combo_port.count() else "") or self.preferred_port
        self._first_scan = False
        # El puerto preferido se ofrece aunque no esté enchufado: el worker reintenta
        # abrirlo cada 1 s, así que se puede conectar y después enchufar el USB
        paths = [p for p, _l in ports]
        if self.preferred_port and self.preferred_port not in paths:
            ports.append((self.preferred_port, os.path.basename(self.preferred_port) + " (no detectado)"))
        self.combo_port.clear()
        for path, label in ports:
            self.combo_port.addItem(label, path)
            self.combo_port.setItemData(self.combo_port.count() - 1, path, Qt.ToolTipRole)
        idx = self.combo_port.findData(current)
        self.combo_port.setCurrentIndex(idx if idx >= 0 else 0)

    def set_firmware(self, fw: str):
        self.firmware = fw
        self._update_status_display()

    def set_baudrate(self, baud: int):
        """Sets communication baudrate from SettingsDialog."""
        self.baudrate = baud
        self.settings.setValue("serial/baudrate", baud)

    def set_simulation_mode(self, is_sim: bool):
        """Sets simulation / demo mode from SettingsDialog."""
        self.is_simulation = is_sim
        self.settings.setValue("serial/simulation", is_sim)
        self.combo_port.setEnabled(not is_sim)
        self.btn_refresh.setEnabled(not is_sim)
        self._update_status_display()

    def _update_status_display(self):
        if self.is_connected:
            port = self.combo_port.currentText()   # etiqueta corta
            if self.is_simulation:
                self.lbl_status.setText("● SIMULADOR ACTIVO")
                self.lbl_status.setStyleSheet("color: #30D158; font-weight: 800; font-size: 11px;")
            else:
                fw = f"  ·  fw {self.firmware}" if self.firmware else ""
                self.lbl_status.setText(f"● CONECTADO: {port}{fw}")
                self.lbl_status.setStyleSheet("color: #30D158; font-weight: 800; font-size: 11px;")
        else:
            if self.is_simulation:
                self.lbl_status.setText("● SIMULADOR (STANDBY)")
                self.lbl_status.setStyleSheet("color: #EAB308; font-weight: 800; font-size: 11px;")
            else:
                self.lbl_status.setText("○ DESCONECTADO")
                self.lbl_status.setStyleSheet("color: #8A99B5; font-weight: 800; font-size: 11px;")

    def _toggle_connection(self):
        if not self.is_connected:
            port = self.current_port()
            if not self.is_simulation:
                self.preferred_port = port
                self.settings.setValue("serial/port", port)
            self.connect_requested.emit(port, self.baudrate, self.is_simulation)
            self.is_connected = True
            self.btn_connect.setText("DESCONECTAR")
            self.btn_connect.setProperty("class", "btn_danger")
            self.btn_connect.style().unpolish(self.btn_connect)
            self.btn_connect.style().polish(self.btn_connect)
            self._update_status_display()
        else:
            self.disconnect_requested.emit()
            self.is_connected = False
            self.firmware = ""
            self.btn_connect.setText("CONECTAR")
            self.btn_connect.setProperty("class", "btn_primary")
            self.btn_connect.style().unpolish(self.btn_connect)
            self.btn_connect.style().polish(self.btn_connect)
            self._update_status_display()

    @pyqtSlot(bool, str)
    def update_connection_status(self, is_conn: bool, message: str):
        self.is_connected = is_conn
        if is_conn:
            self.lbl_status.setText(f"● {message.upper()}")
            self.lbl_status.setStyleSheet("color: #30D158; font-weight: 800; font-size: 11px;")
            self.btn_connect.setText("DESCONECTAR")
            self.btn_connect.setProperty("class", "btn_danger")
        else:
            self.lbl_status.setText(f"○ {message.upper()}")
            self.lbl_status.setStyleSheet("color: #EF4444; font-weight: 800; font-size: 11px;")
            self.btn_connect.setText("CONECTAR")
            self.btn_connect.setProperty("class", "btn_primary")
        self.btn_connect.style().unpolish(self.btn_connect)
        self.btn_connect.style().polish(self.btn_connect)
