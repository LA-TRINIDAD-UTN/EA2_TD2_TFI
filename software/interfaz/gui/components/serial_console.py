"""
Collapsible SCPI Serial Console & Diagnostic Terminal Widget.
Displays real-time TX/RX traffic with timestamping and manual SCPI command injection.
"""

from datetime import datetime
from PyQt5.QtWidgets import (
    QFrame, QVBoxLayout, QHBoxLayout, QLabel, QTextEdit, QLineEdit, QPushButton
)
from PyQt5.QtCore import pyqtSlot
from PyQt5.QtGui import QTextCursor

class SerialConsoleWidget(QFrame):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("serial_console")
        self.setProperty("class", "card")
        self.is_collapsed = True
        self.command_callback = None
        self.init_ui()

    def init_ui(self):
        self.main_layout = QVBoxLayout(self)
        self.main_layout.setContentsMargins(12, 6, 12, 6)
        self.main_layout.setSpacing(6)

        # Header Bar
        header = QHBoxLayout()
        self.btn_toggle = QPushButton("▼ CONSOLA SCPI / DIAGNÓSTICO (EXPANDIR)")
        self.btn_toggle.setStyleSheet("font-size: 11px; font-weight: 700; text-align: left; padding: 4px 8px;")
        self.btn_toggle.clicked.connect(self._toggle_collapse)
        header.addWidget(self.btn_toggle, stretch=1)

        self.btn_clear = QPushButton("🗑 Limpiar")
        self.btn_clear.setStyleSheet("font-size: 10px; padding: 2px 8px;")
        self.btn_clear.clicked.connect(self.clear_console)
        header.addWidget(self.btn_clear)

        self.main_layout.addLayout(header)

        # Body Container (Collapsible)
        self.body_container = QFrame()
        body_layout = QVBoxLayout(self.body_container)
        body_layout.setContentsMargins(0, 0, 0, 0)
        body_layout.setSpacing(6)

        self.txt_console = QTextEdit()
        self.txt_console.setReadOnly(True)
        self.txt_console.setMaximumHeight(100)
        self.txt_console.setStyleSheet(
            "background-color: #080A0F; color: #30D158; "
            "font-family: 'Consolas', 'Courier New', monospace; "
            "font-size: 11px; border: 1px solid #232738; border-radius: 4px;"
        )
        body_layout.addWidget(self.txt_console)

        # Command Input Line
        cmd_layout = QHBoxLayout()
        self.line_cmd = QLineEdit()
        self.line_cmd.setPlaceholderText("Comando SCPI manual (ej: *IDN?, MEAS:ALL?, OUTP:STAT ON, SYST:ERR?)...")
        self.line_cmd.returnPressed.connect(self._send_command)
        cmd_layout.addWidget(self.line_cmd)

        self.btn_send = QPushButton("Enviar")
        self.btn_send.setStyleSheet("font-size: 11px; font-weight: bold; padding: 5px 12px;")
        self.btn_send.clicked.connect(self._send_command)
        cmd_layout.addWidget(self.btn_send)

        body_layout.addLayout(cmd_layout)
        self.main_layout.addWidget(self.body_container)

        # Start collapsed
        self.body_container.setVisible(False)

    def _toggle_collapse(self):
        self.is_collapsed = not self.is_collapsed
        self.body_container.setVisible(not self.is_collapsed)
        arrow = "▲" if not self.is_collapsed else "▼"
        state = "COLAPSAR" if not self.is_collapsed else "EXPANDIR"
        self.btn_toggle.setText(f"{arrow} CONSOLA SCPI / DIAGNÓSTICO ({state})")

    def set_send_callback(self, callback):
        self.command_callback = callback

    def _send_command(self):
        cmd = self.line_cmd.text().strip()
        if cmd and self.command_callback:
            self.command_callback(cmd)
            self.line_cmd.clear()

    @pyqtSlot(str, bool)
    def append_log(self, text: str, is_tx: bool):
        """Appends formatted timestamped SCPI command to terminal."""
        ts = datetime.now().strftime("%H:%M:%S.%f")[:12]
        prefix = "TX >> " if is_tx else "RX << "
        color = "#00D2FF" if is_tx else "#CBD5E1"
        html = f"<span style='color: #5D6B82;'>[{ts}]</span> <span style='color: {color}; font-weight: bold;'>{prefix}{text}</span><br>"

        self.txt_console.moveCursor(QTextCursor.End)
        self.txt_console.insertHtml(html)
        self.txt_console.moveCursor(QTextCursor.End)

    def clear_console(self):
        self.txt_console.clear()
