"""
High-contrast Digital Telemetry Display Card for Laboratory Bench Instrumentation.
Features bold digits, units, title badge, and Min/Max peak trackers.
"""

from PyQt5.QtWidgets import QFrame, QVBoxLayout, QHBoxLayout, QLabel
from PyQt5.QtCore import Qt, pyqtSlot

class TelemetryDisplayCard(QFrame):
    """
    Standard digital readout card with high visibility from a distance.
    """
    def __init__(self, title: str, unit: str, color_hex: str, decimals: int = 2, parent=None):
        super().__init__(parent)
        self.title = title
        self.unit = unit
        self.color_hex = color_hex
        self.decimals = decimals

        self.min_val = float('inf')
        self.max_val = float('-inf')

        self.setObjectName("telemetry_card")
        self.setProperty("class", "telemetry_card card")
        self.init_ui()

    def init_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(8, 6, 8, 6)
        layout.setSpacing(2)

        # Header Row: Title & Unit
        header = QHBoxLayout()
        header.setSpacing(6)

        dot = QLabel("●")
        dot.setStyleSheet(f"color: {self.color_hex}; font-size: 9px;")
        header.addWidget(dot)

        lbl_title = QLabel(self.title.upper())
        lbl_title.setProperty("class", "telemetry_title")
        lbl_title.setStyleSheet(f"color: {self.color_hex}; font-weight: 700; font-size: 11px; letter-spacing: 0.5px;")
        header.addWidget(lbl_title)
        header.addStretch()

        lbl_unit = QLabel(self.unit)
        lbl_unit.setStyleSheet("color: #8A99B5; font-weight: 800; font-size: 13px;")
        header.addWidget(lbl_unit)

        layout.addLayout(header)

        # Main Large Digital Readout
        self.lbl_value = QLabel(f"{0.0:.{self.decimals}f}")
        self.lbl_value.setProperty("class", "telemetry_value")
        self.lbl_value.setAlignment(Qt.AlignCenter)
        self.lbl_value.setStyleSheet(
            f"color: {self.color_hex}; "
            f"font-family: 'Consolas', 'Courier New', monospace; "
            f"font-size: 24px; font-weight: 800;"
        )
        layout.addWidget(self.lbl_value)

        # Peak Min / Max Sub-row
        peaks_layout = QHBoxLayout()
        peaks_layout.setContentsMargins(0, 0, 0, 0)

        self.lbl_min = QLabel("MIN: --")
        self.lbl_min.setStyleSheet("color: #5D6B82; font-size: 10px; font-family: monospace;")

        self.lbl_max = QLabel("MAX: --")
        self.lbl_max.setStyleSheet("color: #5D6B82; font-size: 10px; font-family: monospace;")

        peaks_layout.addWidget(self.lbl_min)
        peaks_layout.addStretch()
        peaks_layout.addWidget(self.lbl_max)

        layout.addLayout(peaks_layout)

    @pyqtSlot(float)
    def update_value(self, val: float):
        """Updates numeric value and tracks peaks."""
        self.lbl_value.setText(f"{val:.{self.decimals}f}")

        if val < self.min_val:
            self.min_val = val
            self.lbl_min.setText(f"MIN: {val:.{self.decimals}f}")

        if val > self.max_val:
            self.max_val = val
            self.lbl_max.setText(f"MAX: {val:.{self.decimals}f}")

    def reset_peaks(self):
        """Resets tracked min/max peaks."""
        self.min_val = float('inf')
        self.max_val = float('-inf')
        self.lbl_min.setText("MIN: --")
        self.lbl_max.setText("MAX: --")
