"""
Aesthetically polished Dark and Light Theme stylesheets for the Electronic Load Interface.
Inspired by modern laboratory instrumentation and sleek dark-mode UI dashboards.
"""

COLOR_VOLTAGE = "#FF9F0A"       # Amber Orange
COLOR_CURRENT = "#00D2FF"       # Electric Cyan
COLOR_POWER = "#A855F7"         # Neon Violet
COLOR_TEMPERATURE = "#FF453A"   # Coral Red
COLOR_CAPACITY = "#30D158"      # Mint Green
COLOR_ENERGY = "#64D2FF"        # Sky Blue
COLOR_BG_CARD = "#151823"
COLOR_BORDER = "#242838"

DARK_STYLESHEET = """
/* Global Window & Typography */
QMainWindow, QDialog {
    background-color: #0C0E14;
    color: #E2E8F0;
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif;
}

QWidget {
    color: #CBD5E1;
    font-size: 13px;
}

/* GroupBoxes */
QGroupBox {
    color: #00D2FF;
    font-weight: 800;
    font-size: 11px;
    border: 1px solid #232738;
    border-radius: 8px;
    margin-top: 10px;
    padding-top: 14px;
}

QGroupBox::title {
    subcontrol-origin: margin;
    left: 10px;
    padding: 0 4px;
}

/* Card Containers */
QFrame.card {
    background-color: #141722;
    border: 1px solid #232738;
    border-radius: 12px;
}

QFrame.card:hover {
    border-color: #31384E;
}

/* Header Top Bar */
QFrame#header_bar {
    background-color: #11131C;
    border-bottom: 1px solid #202434;
    border-radius: 0px;
}

QLabel#app_title {
    font-size: 17px;
    font-weight: 800;
    color: #F8FAFC;
    letter-spacing: 0.8px;
}

QLabel#app_subtitle {
    font-size: 11px;
    font-weight: 600;
    color: #00D2FF;
}

/* Segmented Mode Control Tabs */
QPushButton.mode_tab {
    background-color: #1A1E2C;
    border: 1px solid #282E42;
    border-radius: 8px;
    color: #8A99B5;
    font-weight: 700;
    font-size: 13px;
    padding: 8px 14px;
}

QPushButton.mode_tab:hover {
    background-color: #242B3E;
    color: #FFFFFF;
}

QPushButton.mode_tab:checked {
    background-color: #0066FF;
    border-color: #3B82F6;
    color: #FFFFFF;
}

/* Giant Master Load Button */
QPushButton#btn_master_load {
    font-size: 20px;
    font-weight: 900;
    letter-spacing: 1.5px;
    border-radius: 12px;
    padding: 16px 20px;
}

QPushButton#btn_master_load[load_active="false"] {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #1E222D, stop:1 #141720);
    border: 2px solid #EF4444;
    color: #EF4444;
}

QPushButton#btn_master_load[load_active="false"]:hover {
    background-color: #2B1D24;
    border-color: #F87171;
    color: #FCA5A5;
}

QPushButton#btn_master_load[load_active="true"] {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #22C55E, stop:1 #16A34A);
    border: 2px solid #4ADE80;
    color: #052E16;
}

QPushButton#btn_master_load[load_active="true"]:hover {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #4ADE80, stop:1 #22C55E);
}

/* Digital Readout Cards */
QFrame.telemetry_card {
    background-color: #151824;
    border: 1px solid #23273A;
    border-radius: 10px;
    padding: 6px;
}

QLabel.telemetry_title {
    font-size: 11px;
    font-weight: 700;
    letter-spacing: 0.8px;
}

QLabel.telemetry_value {
    font-family: "Consolas", "Roboto Mono", "Courier New", monospace;
    font-size: 32px;
    font-weight: 800;
}

/* Buttons */
QPushButton {
    background-color: #1E2333;
    border: 1px solid #232738;
    border-radius: 8px;
    color: #E2E8F0;
    padding: 8px 14px;
    font-weight: 600;
}

QPushButton:hover {
    background-color: #283045;
    border-color: #31384E;
    color: #FFFFFF;
}

QPushButton:pressed {
    background-color: #161A26;
}

QPushButton.btn_primary {
    background-color: #0284C7;
    border: 1px solid #38BDF8;
    color: #FFFFFF;
}

QPushButton.btn_primary:hover {
    background-color: #0369A1;
}

QPushButton.btn_success {
    background-color: #15803D;
    border: 1px solid #22C55E;
    color: #FFFFFF;
}

QPushButton.btn_danger {
    background-color: #B91C1C;
    border: 1px solid #EF4444;
    color: #FFFFFF;
}

/* SpinBoxes & Inputs */
QDoubleSpinBox, QSpinBox, QLineEdit {
    background-color: #0E1119;
    border: 1px solid #232738;
    border-radius: 6px;
    color: #F8FAFC;
    padding: 6px 10px;
    font-family: "Consolas", monospace;
    font-size: 14px;
    font-weight: bold;
}

QDoubleSpinBox:focus, QSpinBox:focus, QLineEdit:focus {
    border: 1px solid #0066FF;
}

/* ComboBox */
QComboBox {
    background-color: #141722;
    border: 1px solid #232738;
    border-radius: 6px;
    color: #E2E8F0;
    padding: 6px 12px;
    font-weight: 600;
}

QComboBox:hover {
    border-color: #31384E;
}

QComboBox::drop-down {
    border: none;
    width: 20px;
}

QComboBox QAbstractItemView {
    background-color: #141722;
    border: 1px solid #232738;
    selection-background-color: #0066FF;
    selection-color: #FFFFFF;
    color: #E2E8F0;
}

/* Sliders */
QSlider::groove:horizontal {
    height: 6px;
    background: #1E2333;
    border-radius: 3px;
}

QSlider::sub-page:horizontal {
    background: #00D2FF;
    border-radius: 3px;
}

QSlider::handle:horizontal {
    background: #00D2FF;
    border: 1px solid #00A3C4;
    width: 16px;
    margin-top: -5px;
    margin-bottom: -5px;
    border-radius: 8px;
}

QSlider::handle:horizontal:hover {
    background: #38BDF8;
}

/* Progress Bar (Battery SOC) */
QProgressBar {
    background-color: #0E1119;
    border: 1px solid #232738;
    border-radius: 6px;
    text-align: center;
    color: #FFFFFF;
    font-weight: bold;
    font-size: 11px;
}

QProgressBar::chunk {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #10B981, stop:1 #34D399);
    border-radius: 5px;
}

/* Badges */
QLabel.badge_ok {
    background-color: #052E16;
    color: #22C55E;
    border: 1px solid #16A34A;
    border-radius: 4px;
    padding: 3px 8px;
    font-size: 11px;
    font-weight: 700;
}

QLabel.badge_alarm {
    background-color: #450A0A;
    color: #EF4444;
    border: 1px solid #DC2626;
    border-radius: 4px;
    padding: 3px 8px;
    font-size: 11px;
    font-weight: 700;
}

/* Status Bar */
QStatusBar {
    background-color: #0C0E14;
    color: #8A99B5;
    border-top: 1px solid #1A1D2B;
    font-size: 12px;
}

/* ToolTip */
QToolTip {
    background-color: #1A1D2B;
    color: #F8FAFC;
    border: 1px solid #33394E;
    border-radius: 4px;
    padding: 4px;
}
"""

from PyQt5.QtGui import QPalette, QColor

def get_dark_palette() -> QPalette:
    """Returns a full dark QPalette for native OS window frame & widget decoration."""
    palette = QPalette()
    dark_bg = QColor("#0C0E14")
    dark_card = QColor("#141722")
    text_light = QColor("#E2E8F0")
    text_dim = QColor("#8A99B5")
    accent_blue = QColor("#0066FF")
    accent_cyan = QColor("#00D2FF")

    palette.setColor(QPalette.Window, dark_bg)
    palette.setColor(QPalette.WindowText, text_light)
    palette.setColor(QPalette.Base, dark_bg)
    palette.setColor(QPalette.AlternateBase, dark_card)
    palette.setColor(QPalette.ToolTipBase, dark_card)
    palette.setColor(QPalette.ToolTipText, text_light)
    palette.setColor(QPalette.Text, text_light)
    palette.setColor(QPalette.Button, QColor("#161B28"))
    palette.setColor(QPalette.ButtonText, text_light)
    palette.setColor(QPalette.BrightText, accent_cyan)
    palette.setColor(QPalette.Highlight, accent_blue)
    palette.setColor(QPalette.HighlightedText, QColor("#FFFFFF"))

    # Inactive state (when window is in background)
    palette.setColor(QPalette.Inactive, QPalette.Window, dark_bg)
    palette.setColor(QPalette.Inactive, QPalette.WindowText, text_dim)

    # Disabled state
    palette.setColor(QPalette.Disabled, QPalette.WindowText, QColor("#475569"))
    palette.setColor(QPalette.Disabled, QPalette.Text, QColor("#475569"))
    palette.setColor(QPalette.Disabled, QPalette.ButtonText, QColor("#475569"))
    return palette

def get_stylesheet(is_dark: bool = True) -> str:
    """Returns application stylesheet."""
    return DARK_STYLESHEET
