#!/usr/bin/env python3
"""
Launcher script for the Programmable Electronic Load Interface (Carga Electrónica Programable).
Designed for control & telemetry with STM32 BluePill via USB/Serial (SCPI).
"""

import sys
import os
import logging
from PyQt5.QtWidgets import QApplication
from PyQt5.QtGui import QIcon
from PyQt5.QtCore import Qt

# Add project root directory to sys.path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from gui.main_window import MainWindow
from gui.styles import get_dark_palette

def main():
    # Setup logging format
    logging.basicConfig(
        level=logging.INFO,
        format='%(asctime)s [%(levelname)s] %(name)s: %(message)s'
    )

    # Enable High DPI scaling
    QApplication.setAttribute(Qt.AA_EnableHighDpiScaling, True)
    QApplication.setAttribute(Qt.AA_UseHighDpiPixmaps, True)

    app = QApplication(sys.argv)
    app.setStyle("Fusion")
    app.setPalette(get_dark_palette())
    app.setApplicationName("Carga Electronica Programable - STM32 BluePill")
    app.setOrganizationName("UTN FRC - EA2 TD2")
    app.setDesktopFileName("latrinidad-carga.desktop")

    # Set application icon (used in taskbar, GNOME/KDE dock and Alt+Tab)
    base_dir = os.path.dirname(os.path.abspath(__file__))
    icon_path = os.path.join(base_dir, "gui", "assets", "icon_256.png")
    if not os.path.exists(icon_path):
        icon_path = os.path.join(base_dir, "gui", "assets", "logo_trinidad.svg")
    if os.path.exists(icon_path):
        app.setWindowIcon(QIcon(icon_path))

    window = MainWindow()
    window.show()

    sys.exit(app.exec_())

if __name__ == "__main__":
    main()
