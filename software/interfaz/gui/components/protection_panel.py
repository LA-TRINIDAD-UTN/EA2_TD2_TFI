"""
Read-Only Protection Status & Rearm Panel for STM32 BluePill Electronic Load.
Compact single-row layout displaying firmware hardware protections
and providing the single-click Rearm/Clear action (OUTP:PROT:CLE).
"""

from PyQt5.QtWidgets import QFrame, QHBoxLayout, QLabel, QPushButton
from PyQt5.QtCore import pyqtSignal, pyqtSlot

class ProtectionPanelWidget(QFrame):
    rearm_requested = pyqtSignal()  # Emits to send OUTP:PROT:CLE

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("protection_panel")
        self.setProperty("class", "card")
        self.init_ui()

    def init_ui(self):
        layout = QHBoxLayout(self)
        layout.setContentsMargins(10, 6, 10, 6)
        layout.setSpacing(8)

        # Header Title
        lbl_title = QLabel("PROTECCIONES:")
        lbl_title.setStyleSheet("font-size: 11px; font-weight: 800; color: #8A99B5; letter-spacing: 0.5px;")
        layout.addWidget(lbl_title)

        # Fixed limit badges
        self.badges = {}
        limits = [
            ("OVP", "31V"),
            ("OCP", "5.3A"),
            ("OPP", "65W"),
            ("OTP", "70°C"),
            ("SENSOR", "LM35"),
            ("FAN", "TAC")
        ]

        for code, val in limits:
            badge = QLabel(f"{code} {val}")
            badge.setStyleSheet(
                "background-color: #0E141E; color: #64748B; border: 1px solid #1E293B; "
                "border-radius: 4px; padding: 2px 6px; font-size: 10px; font-weight: bold;"
            )
            self.badges[code] = badge
            layout.addWidget(badge)

        layout.addStretch()

        # Alarm trip status badge
        self.lbl_status = QLabel("NORMAL")
        self.lbl_status.setStyleSheet(
            "background-color: #052E16; color: #22C55E; border: 1px solid #16A34A; "
            "border-radius: 5px; padding: 3px 8px; font-size: 11px; font-weight: 800;"
        )
        layout.addWidget(self.lbl_status)

        # Rearm Button
        self.btn_rearm = QPushButton("🔄 Rearmar")
        self.btn_rearm.setFixedHeight(26)
        self.btn_rearm.setStyleSheet("padding: 2px 10px; font-size: 11px; font-weight: bold;")
        self.btn_rearm.setEnabled(False)
        self.btn_rearm.clicked.connect(self._on_rearm_clicked)
        layout.addWidget(self.btn_rearm)

    def _on_rearm_clicked(self):
        self.rearm_requested.emit()

    @pyqtSlot(str)
    def set_limited(self, limited: bool, ceiling=None):
        """OUTP:LIM?: aviso (no protección) de que el DUT no entrega lo pedido."""
        if self.btn_rearm.isEnabled():
            return      # hay una protección disparada: ese cartel manda
        if limited:
            txt = "LIMITADO: EL DUT NO ENTREGA LO PEDIDO"
            if ceiling is not None:
                txt += f" ({ceiling:.3f} A)"
            self.lbl_status.setText(txt)
            self.lbl_status.setStyleSheet(
                "background-color: #422006; color: #F59E0B; border: 1px solid #D97706; "
                "border-radius: 5px; padding: 3px 8px; font-size: 11px; font-weight: 800;"
            )
        else:
            self.update_protection_status("NONE")

    def update_protection_status(self, trip_reason: str):
        """Updates alarm display and badge highlights based on OUTP:PROT:TRIP? query."""
        reason = trip_reason.strip().upper()
        if reason in ("NONE", "OK", ""):
            self.lbl_status.setText("NORMAL")
            self.lbl_status.setStyleSheet(
                "background-color: #052E16; color: #22C55E; border: 1px solid #16A34A; "
                "border-radius: 5px; padding: 3px 8px; font-size: 11px; font-weight: 800;"
            )
            self.btn_rearm.setEnabled(False)
            self.btn_rearm.setStyleSheet("padding: 2px 10px; font-size: 11px; font-weight: bold;")

            for code, badge in self.badges.items():
                val = "31V" if code == "OVP" else "5.3A" if code == "OCP" else "65W" if code == "OPP" else "70°C" if code == "OTP" else "LM35" if code == "SENSOR" else "TAC"
                badge.setText(f"{code} {val}")
                badge.setStyleSheet(
                    "background-color: #0E141E; color: #64748B; border: 1px solid #1E293B; "
                    "border-radius: 4px; padding: 2px 6px; font-size: 10px; font-weight: bold;"
                )
        else:
            if "FAN" in reason:
                self.lbl_status.setText("VENTILADOR PARADO (FAN STALL)")
            elif reason == "LIMIT":
                self.lbl_status.setText("CORTE: EL DUT NO ENTREGA LO PEDIDO")
            elif reason == "VCUT":
                self.lbl_status.setText("CORTE: TENSIÓN MÍNIMA ALCANZADA")
            else:
                self.lbl_status.setText(f"ALERTA: {reason}")

            self.lbl_status.setStyleSheet(
                "background-color: #450A0A; color: #EF4444; border: 2px solid #DC2626; "
                "border-radius: 5px; padding: 3px 8px; font-size: 11px; font-weight: 900;"
            )
            self.btn_rearm.setEnabled(True)
            self.btn_rearm.setStyleSheet(
                "background-color: #EF4444; color: #FFFFFF; font-weight: bold; border-radius: 5px;"
            )

            for code, badge in self.badges.items():
                if code in reason or (code == "FAN" and "FAN" in reason):
                    if code == "FAN":
                        badge.setText("FAN PARADO")
                    badge.setStyleSheet(
                        "background-color: #7F1D1D; color: #FCA5A5; border: 1px solid #EF4444; "
                        "border-radius: 4px; padding: 2px 6px; font-size: 10px; font-weight: 900;"
                    )
