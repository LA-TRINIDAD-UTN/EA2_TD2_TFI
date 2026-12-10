"""
Settings, Communications & Diagnostics Modal Dialog.
Configures:
- Baudrate & Serial parameters (moved from main window per design)
- Simulation / Demo mode toggle (moved from main window per design)
- Diagnostics & Test Triggers (Simulate Fan Stall, Protections, Rearm)
- CSV Exporting & Background Continuous Auto-Logging
- Instrument & System Specifications
"""

import os
import re
import csv
from datetime import datetime
from PyQt5.QtWidgets import (
    QDialog, QVBoxLayout, QHBoxLayout, QLabel, QPushButton, QTabWidget,
    QWidget, QCheckBox, QComboBox, QFileDialog, QMessageBox, QFrame,
    QRadioButton, QButtonGroup, QGroupBox
)
from PyQt5.QtGui import QPixmap, QColor, QPalette
from PyQt5.QtCore import Qt, pyqtSignal, QPoint

from comms.protocol import ScpiProtocol
from gui.components.calibration_tab import CalibrationTab

class SettingsDialog(QDialog):
    # Emitted when settings are saved/applied
    settings_applied = pyqtSignal(int, bool)          # (baudrate, is_simulation)
    trigger_command = pyqtSignal(str)                 # SCPI diagnostic command to send

    def __init__(self, current_baud: int = 115200, is_simulation: bool = False, plots_widget=None, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Ajustes del Sistema y Diagnóstico")
        self.setMinimumWidth(820)
        self.setMinimumHeight(680)
        self.resize(840, 710)

        # 1. Dark Mode Window Decorations and Frameless Setup
        self.setWindowFlags(Qt.FramelessWindowHint | Qt.Dialog)
        self.setAttribute(Qt.WA_TranslucentBackground, True)

        palette = self.palette()
        palette.setColor(QPalette.Window, QColor("#0F141C"))
        palette.setColor(QPalette.WindowText, QColor("#E2E8F0"))
        palette.setColor(QPalette.Base, QColor("#0C0E14"))
        palette.setColor(QPalette.Text, QColor("#E2E8F0"))
        palette.setColor(QPalette.Button, QColor("#1E2333"))
        palette.setColor(QPalette.ButtonText, QColor("#E2E8F0"))
        self.setPalette(palette)

        self.setStyleSheet("QDialog { background: transparent; }")

        self._drag_pos = None
        self.current_baud = current_baud
        self.is_simulation = is_simulation
        self.plots_widget = plots_widget

        # Auto-log parameters
        self.auto_log_enabled = False
        self.auto_log_path = ""
        self.auto_log_interval = 1.0

        self.init_ui()

    def mousePressEvent(self, event):
        if event.button() == Qt.LeftButton and event.pos().y() <= 46:
            self._drag_pos = event.globalPos() - self.frameGeometry().topLeft()
            event.accept()
        else:
            super().mousePressEvent(event)

    def mouseMoveEvent(self, event):
        if event.buttons() == Qt.LeftButton and self._drag_pos is not None:
            self.move(event.globalPos() - self._drag_pos)
            event.accept()
        else:
            super().mouseMoveEvent(event)

    def mouseReleaseEvent(self, event):
        self._drag_pos = None
        super().mouseReleaseEvent(event)

    def select_tab(self, index: int):
        """Switches current active tab safely."""
        if hasattr(self, 'tabs') and 0 <= index < self.tabs.count():
            self.tabs.setCurrentIndex(index)

    def init_ui(self):
        root_layout = QVBoxLayout(self)
        root_layout.setContentsMargins(0, 0, 0, 0)

        # Outer dark container with dark border (#232738) and dark background (#0F141C)
        self.container = QFrame(self)
        self.container.setObjectName("settings_container")
        self.container.setStyleSheet("""
            QFrame#settings_container {
                background-color: #0F141C;
                border: 1px solid #232738;
                border-radius: 10px;
            }
        """)

        container_layout = QVBoxLayout(self.container)
        container_layout.setContentsMargins(16, 12, 16, 16)
        container_layout.setSpacing(12)

        # 1. Custom Integrated Dark Title Bar
        title_bar = QHBoxLayout()
        title_bar.setContentsMargins(2, 2, 2, 2)

        title_lbl = QLabel("⚙️ Ajustes del Sistema y Diagnóstico")
        title_lbl.setStyleSheet("color: #00D2FF; font-weight: 800; font-size: 13px; letter-spacing: 0.5px;")
        title_bar.addWidget(title_lbl)

        title_bar.addStretch()

        self.btn_close_header = QPushButton("✕")
        self.btn_close_header.setObjectName("btn_close_settings")
        self.btn_close_header.setFixedSize(26, 26)
        self.btn_close_header.setCursor(Qt.PointingHandCursor)
        self.btn_close_header.setToolTip("Cerrar")
        self.btn_close_header.setStyleSheet("""
            QPushButton#btn_close_settings {
                background-color: #1A1E2C;
                border: 1px solid #282E42;
                border-radius: 6px;
                color: #8A99B5;
                font-weight: 800;
                font-size: 11px;
            }
            QPushButton#btn_close_settings:hover {
                background-color: #DC2626;
                border-color: #EF4444;
                color: #FFFFFF;
            }
        """)
        self.btn_close_header.clicked.connect(self.reject)
        title_bar.addWidget(self.btn_close_header)

        container_layout.addLayout(title_bar)

        # 2. Tab Widget
        self.tabs = QTabWidget()
        self.tabs.setObjectName("settings_tabs")
        self.tabs.setUsesScrollButtons(False)
        self.tabs.setStyleSheet("""
            QTabWidget::pane {
                border: 1px solid #232738;
                border-radius: 8px;
                background-color: #141722;
            }
            QTabBar::tab {
                background-color: #1A1E2C;
                color: #8A99B5;
                padding: 8px 14px;
                font-weight: 700;
                font-size: 11px;
                border-top-left-radius: 6px;
                border-top-right-radius: 6px;
                margin-right: 3px;
                border: 1px solid #232738;
                border-bottom: none;
            }
            QTabBar::tab:selected {
                background-color: #0066FF;
                color: #FFFFFF;
                border-color: #0066FF;
            }
            QTabBar::tab:hover:!selected {
                background-color: #242A3E;
                color: #CBD5E1;
                border-color: #31384E;
            }
        """)

        self.tabs.addTab(self._create_comms_tab(), "⚡ Conexión")
        self.tabs.addTab(self._create_diagnostic_tab(), "🛡️ Diagnóstico")
        self.cal_tab = CalibrationTab()
        self.cal_tab.send_command.connect(self.trigger_command)
        self.tabs.addTab(self.cal_tab, "🎯 Calibración y límite")
        self.tabs.addTab(self._create_export_tab(), "💾 Exportar CSV")
        self.tabs.addTab(self._create_about_tab(), "ℹ️ Info")

        container_layout.addWidget(self.tabs)

        # 3. Bottom Buttons (Aplicar y Cerrar)
        btn_layout = QHBoxLayout()
        btn_layout.addStretch()

        btn_cancel = QPushButton("Cancelar")
        btn_cancel.setStyleSheet("padding: 6px 14px; font-weight: 600; font-size: 11px;")
        btn_cancel.clicked.connect(self.reject)
        btn_layout.addWidget(btn_cancel)

        btn_apply = QPushButton("Aplicar y Guardar")
        btn_apply.setProperty("class", "btn_primary")
        btn_apply.setStyleSheet("padding: 6px 18px; font-weight: 800; font-size: 11px;")
        btn_apply.clicked.connect(self._on_apply_clicked)
        btn_layout.addWidget(btn_apply)

        container_layout.addLayout(btn_layout)

        root_layout.addWidget(self.container)

    # ==========================================
    # TAB 1: COMMS & SERIAL SETTINGS (BAUDS + DEMO)
    # ==========================================
    def _create_comms_tab(self) -> QWidget:
        w = QWidget()
        layout = QVBoxLayout(w)
        layout.setContentsMargins(16, 14, 16, 14)
        layout.setSpacing(14)

        # 1. Baudrate Selector
        group_baud = QGroupBox("VELOCIDAD DE COMUNICACIÓN (BAUDRATE)")
        group_baud.setStyleSheet("""
            QGroupBox {
                color: #00D2FF;
                font-weight: 800;
                font-size: 11px;
                border: 1px solid #232738;
                border-radius: 6px;
                margin-top: 10px;
                padding-top: 14px;
            }
            QGroupBox::title {
                subcontrol-origin: margin;
                left: 10px;
                padding: 0 4px;
            }
        """)
        baud_layout = QVBoxLayout(group_baud)

        lbl_baud_desc = QLabel("Velocidad de transmisión por USART1 para la comunicación SCPI con el STM32:")
        lbl_baud_desc.setStyleSheet("color: #8A99B5; font-size: 11px;")
        baud_layout.addWidget(lbl_baud_desc)

        row_baud = QHBoxLayout()
        lbl_baud = QLabel("Baudrate:")
        lbl_baud.setStyleSheet("color: #CBD5E1; font-weight: 700; font-size: 11px;")
        row_baud.addWidget(lbl_baud)

        self.combo_baud = QComboBox()
        self.combo_baud.addItems(["115200 (Firmware UTN)", "57600", "38400", "19200", "9600"])
        # Set current selection
        str_baud = str(self.current_baud)
        found = False
        for i in range(self.combo_baud.count()):
            if str_baud in self.combo_baud.itemText(i):
                self.combo_baud.setCurrentIndex(i)
                found = True
                break
        if not found:
            self.combo_baud.setCurrentIndex(0)
        self.combo_baud.setFixedWidth(180)
        row_baud.addWidget(self.combo_baud)
        row_baud.addStretch()
        baud_layout.addLayout(row_baud)

        layout.addWidget(group_baud)

        # 2. Operating Mode (Hardware vs Simulation / Demo)
        group_mode = QGroupBox("MODO DE OPERACIÓN DE LA INTERFAZ")
        group_mode.setStyleSheet("""
            QGroupBox {
                color: #30D158;
                font-weight: 800;
                font-size: 11px;
                border: 1px solid #232738;
                border-radius: 6px;
                margin-top: 10px;
                padding-top: 14px;
            }
            QGroupBox::title {
                subcontrol-origin: margin;
                left: 10px;
                padding: 0 4px;
            }
        """)
        mode_layout = QVBoxLayout(group_mode)

        self.rb_hardware = QRadioButton("Hardware Real (STM32 conectado por puerto Serie / USB-UART)")
        self.rb_hardware.setStyleSheet("color: #CBD5E1; font-weight: 700; font-size: 11px;")

        self.rb_sim = QRadioButton("Modo Simulación / Demo (Emulador de banco sin hardware físico)")
        self.rb_sim.setStyleSheet("color: #CBD5E1; font-weight: 700; font-size: 11px;")

        self.btn_group_mode = QButtonGroup(self)
        self.btn_group_mode.addButton(self.rb_hardware)
        self.btn_group_mode.addButton(self.rb_sim)

        if self.is_simulation:
            self.rb_sim.setChecked(True)
        else:
            self.rb_hardware.setChecked(True)

        mode_layout.addWidget(self.rb_hardware)
        mode_layout.addWidget(self.rb_sim)

        lbl_sim_desc = QLabel(
            "El modo simulación replica el comportamiento físico del circuito analógico, la caída de tensión "
            "por resistencia de fuente (load regulation), el calentamiento del disipador AMD Wraith Stealth y las protecciones."
        )
        lbl_sim_desc.setWordWrap(True)
        lbl_sim_desc.setStyleSheet("color: #8A99B5; font-size: 10px; padding-left: 20px;")
        mode_layout.addWidget(lbl_sim_desc)

        layout.addWidget(group_mode)

        # 3. SCPI Comms Policy
        self.chk_auto_rem = QCheckBox("Enviar SYST:REM al conectar (Bloquear panel físico local)")
        self.chk_auto_rem.setChecked(True)
        self.chk_auto_rem.setStyleSheet("color: #CBD5E1; font-size: 11px;")
        layout.addWidget(self.chk_auto_rem)

        layout.addStretch()
        return w

    # ==========================================
    # TAB 2: DIAGNOSTICS & FAULT SIMULATION (FAN STALL)
    # ==========================================
    def _create_diagnostic_tab(self) -> QWidget:
        w = QWidget()
        layout = QVBoxLayout(w)
        layout.setContentsMargins(16, 14, 16, 14)
        layout.setSpacing(14)

        lbl_diag_title = QLabel("PRUEBAS DE PROTECCIÓN Y DIAGNÓSTICO EN BANCO")
        lbl_diag_title.setStyleSheet("color: #EF4444; font-weight: 800; font-size: 12px;")
        layout.addWidget(lbl_diag_title)

        lbl_desc = QLabel(
            "Permite verificar el disparo de los mecanismos de seguridad de la carga electrónica. "
            "Al dispararse una falla, la carga se desconecta inmediatamente y se activa el cartel de advertencia."
        )
        lbl_desc.setWordWrap(True)
        lbl_desc.setStyleSheet("color: #8A99B5; font-size: 11px;")
        layout.addWidget(lbl_desc)

        # Fan Stall Test Card
        fan_box = QGroupBox("FALLA DE VENTILADOR (FAN STALL)")
        fan_box.setStyleSheet("""
            QGroupBox {
                color: #F87171;
                font-weight: 800;
                font-size: 11px;
                border: 1px solid #7F1D1D;
                border-radius: 6px;
                margin-top: 10px;
                padding-top: 14px;
                background-color: #1A0D10;
            }
            QGroupBox::title {
                subcontrol-origin: margin;
                left: 10px;
                padding: 0 4px;
            }
        """)
        f_layout = QVBoxLayout(fan_box)

        lbl_fan_info = QLabel(
            "El microcontrolador monitorea la señal tacométrica (FAN TAC) del cooler AMD Wraith Stealth. "
            "Si el ventilador se traba o se detiene (0 RPM), el firmware corta la carga para evitar "
            "la rotura del MOSFET IXTX90N25L2 por embalamiento térmico."
        )
        lbl_fan_info.setWordWrap(True)
        lbl_fan_info.setStyleSheet("color: #E2E8F0; font-size: 11px;")
        f_layout.addWidget(lbl_fan_info)

        btn_row = QHBoxLayout()
        btn_fan_stall = QPushButton("🚨 Simular Falla: Ventilador Parado")
        btn_fan_stall.setStyleSheet("""
            QPushButton {
                background-color: #DC2626;
                color: #FFFFFF;
                font-weight: 800;
                font-size: 11px;
                padding: 8px 14px;
                border-radius: 6px;
            }
            QPushButton:hover {
                background-color: #EF4444;
            }
        """)
        btn_fan_stall.clicked.connect(self._trigger_fan_stall)
        btn_row.addWidget(btn_fan_stall)

        btn_rearm = QPushButton("🔄 Enviar Rearme (OUTP:PROT:CLE)")
        btn_rearm.setStyleSheet("padding: 8px 14px; font-weight: 700; font-size: 11px;")
        btn_rearm.clicked.connect(self._trigger_rearm)
        btn_row.addWidget(btn_rearm)
        btn_row.addStretch()

        f_layout.addLayout(btn_row)
        layout.addWidget(fan_box)

        # Limits Summary Card
        limits_box = QGroupBox("LÍMITES DE PROTECCIÓN PROGRAMADOS EN FIRMWARE")
        limits_box.setStyleSheet("""
            QGroupBox {
                color: #38BDF8;
                font-weight: 800;
                font-size: 11px;
                border: 1px solid #232738;
                border-radius: 6px;
                margin-top: 10px;
                padding-top: 14px;
            }
            QGroupBox::title {
                subcontrol-origin: margin;
                left: 10px;
                padding: 0 4px;
            }
        """)
        l_layout = QVBoxLayout(limits_box)
        lbl_limits = QLabel(
            "• OVP (Sobretensión): 31.0 V (Disparo inmediato por comparador/ADC)\n"
            "• OCP (Sobrecorriente): 5.30 A; OCP_FAST 6.00 A (watchdog analógico del ADC)\n"
            "• OPP (Sobrepotencia): 65.0 W (Capacidad térmica cooler)\n"
            "• OTP (Sobretemperatura): 70.0 °C en el encapsulado del MOSFET (LM35)\n"
            "• FAN_STALL: < 300 RPM durante 2 s, con más de 5 W o 45 °C\n"
            "• LIMIT: el DUT no entrega lo pedido y el modo es TRIP"
        )
        lbl_limits.setStyleSheet("color: #CBD5E1; font-size: 11px; font-family: monospace; line-height: 1.5;")
        l_layout.addWidget(lbl_limits)
        layout.addWidget(limits_box)

        layout.addStretch()
        return w

    def _trigger_fan_stall(self):
        """Dispatches fan stall diagnostic command to the simulator/worker."""
        self.trigger_command.emit("DIAG:FAN:STALL\n")
        QMessageBox.warning(
            self,
            "Falla Simulada Enviada",
            "Se ha enviado el comando de simulación de falla:\n'DIAG:FAN:STALL'\n\n"
            "El sistema registrará FAN_STALL, apagará la carga y mostrará el cartel de ventilador parado."
        )

    def _trigger_rearm(self):
        """Dispatches rearm command."""
        self.trigger_command.emit(ScpiProtocol.CMD_PROT_CLEAR)
        self.trigger_command.emit(ScpiProtocol.CMD_PROT_TRIP_QUERY)

    # ==========================================
    # TAB 3: CSV EXPORT & AUTO-LOGGING
    # ==========================================
    def _create_export_tab(self) -> QWidget:
        w = QWidget()
        layout = QVBoxLayout(w)
        layout.setContentsMargins(16, 14, 16, 14)
        layout.setSpacing(12)

        # Section 1: Manual Buffer Export
        lbl_manual = QLabel("EXPORTACIÓN MANUAL DE DATOS (HISTORIAL)")
        lbl_manual.setStyleSheet("font-weight: 800; color: #00D2FF; font-size: 11px;")
        layout.addWidget(lbl_manual)

        lbl_desc = QLabel(
            "Exporta a un archivo CSV todos los puntos temporales actualmente almacenados en la gráfica "
            "(Tiempo transcurrido, Tensión, Corriente, Potencia y Temperatura)."
        )
        lbl_desc.setWordWrap(True)
        lbl_desc.setStyleSheet("color: #8A99B5; font-size: 11px;")
        layout.addWidget(lbl_desc)

        btn_export = QPushButton("💾 Guardar Historial en CSV...")
        btn_export.setProperty("class", "btn_primary")
        btn_export.clicked.connect(self._export_csv_file)
        layout.addWidget(btn_export)

        layout.addSpacing(8)

        # Section 2: Continuous Auto-Logging
        lbl_auto = QLabel("GRABACIÓN CONTINUA AUTOMÁTICA (AUTO-LOGGING)")
        lbl_auto.setStyleSheet("font-weight: 800; color: #30D158; font-size: 11px;")
        layout.addWidget(lbl_auto)

        self.chk_auto_log = QCheckBox("Habilitar guardado continuo a disco en segundo plano")
        self.chk_auto_log.setStyleSheet("font-weight: 700; color: #CBD5E1;")
        layout.addWidget(self.chk_auto_log)

        # File path selector
        path_layout = QHBoxLayout()
        self.lbl_path = QLabel("Archivo no seleccionado")
        self.lbl_path.setStyleSheet("color: #5D6B82; font-family: monospace; font-size: 11px;")
        btn_select_file = QPushButton("Seleccionar Destino...")
        btn_select_file.clicked.connect(self._select_auto_log_path)

        path_layout.addWidget(self.lbl_path, stretch=1)
        path_layout.addWidget(btn_select_file)
        layout.addLayout(path_layout)

        # Interval selector
        int_layout = QHBoxLayout()
        lbl_int = QLabel("Intervalo de muestra:")
        lbl_int.setStyleSheet("color: #8A99B5; font-size: 11px;")
        self.combo_interval = QComboBox()
        self.combo_interval.addItems(["100 ms (10 Hz)", "500 ms (2 Hz)", "1 s", "2 s", "5 s"])
        self.combo_interval.setCurrentText("1 s")

        int_layout.addWidget(lbl_int)
        int_layout.addWidget(self.combo_interval)
        int_layout.addStretch()
        layout.addLayout(int_layout)

        layout.addStretch()
        return w

    def _export_csv_file(self):
        """Exports currently held plot memory buffer to CSV file."""
        t_arr, v_arr, i_arr, p_arr, temp_arr = self.plots_widget.get_data_history()
        if not t_arr:
            QMessageBox.information(self, "Sin datos", "No hay datos registrados en memoria para exportar.")
            return

        now_str = datetime.now().strftime("%Y%m%d_%H%M%S")
        default_name = f"ensayo_carga_{now_str}.csv"

        path, _ = QFileDialog.getSaveFileName(
            self, "Exportar Telemetría a CSV", default_name, "Archivos CSV (*.csv)"
        )
        if not path:
            return

        try:
            with open(path, mode='w', newline='', encoding='utf-8') as f:
                writer = csv.writer(f)
                writer.writerow(["Tiempo_s", "Tension_V", "Corriente_A", "Potencia_W", "Temperatura_C"])
                for row in zip(t_arr, v_arr, i_arr, p_arr, temp_arr):
                    writer.writerow([f"{row[0]:.2f}", f"{row[1]:.4f}", f"{row[2]:.4f}", f"{row[3]:.3f}", f"{row[4]:.2f}"])

            QMessageBox.information(self, "Exportación Exitosa", f"Se exportaron {len(t_arr)} muestras a:\n{path}")
        except Exception as e:
            QMessageBox.critical(self, "Error de Exportación", f"No se pudo guardar el archivo:\n{e}")

    def _select_auto_log_path(self):
        now_str = datetime.now().strftime("%Y%m%d_%H%M%S")
        path, _ = QFileDialog.getSaveFileName(
            self, "Seleccionar Archivo de Auto-Logging", f"autolog_{now_str}.csv", "Archivos CSV (*.csv)"
        )
        if path:
            self.auto_log_path = path
            self.lbl_path.setText(os.path.basename(path))

    # ==========================================
    # TAB 4: ABOUT HARDWARE & INSTRUMENT INFO
    # ==========================================
    def _load_trinidad_logo(self, target_size: int = 112) -> QPixmap:
        """
        Loads the Trinidad vector logo from dibujo-transparente.svg,
        cropping to the upper monochromatic variant and removing the lower variant/text.
        Adapts stroke color to the dark palette and scales preserving aspect ratio.
        """
        candidate_paths = [
            os.path.abspath(os.path.join(os.path.dirname(__file__), "../assets/logo_trinidad.svg")),
        ]

        svg_path = next((p for p in candidate_paths if os.path.exists(p)), None)
        if not svg_path:
            return QPixmap()

        try:
            with open(svg_path, 'r', encoding='utf-8') as f:
                content = f.read()

            # If reading the full-page SVG containing both variants and text:
            if 'grupo-inferior' in content or 'viewBox="0 0 210 297"' in content:
                # 1. Crop viewBox to the upper monochromatic variant
                content = re.sub(r'viewBox="[^"]+"', 'viewBox="55 67 96 99"', content)
                content = re.sub(r'width="[^"]+"', 'width="96mm"', content)
                content = re.sub(r'height="[^"]+"', 'height="99mm"', content)

                # 2. Remove added text header ("TRINIDAD")
                content = re.sub(r'<text[\s\S]*?</text>', '', content)

                # 3. Remove inferior group, colored points, and bottom mask
                content = re.sub(r'<g\s+id="grupo-inferior"[\s\S]*?</g>', '', content)
                content = re.sub(r'<g\s+id="puntos-inferior"[\s\S]*?</g>', '', content)
                content = re.sub(r'<mask\s+id="mask-corte-bottom"[\s\S]*?</mask>', '', content)

                # 4. Colorize visible strokes in layer1 to light silver (#E2E8F0) to ensure high visibility on dark background
                if '<g id="layer1">' in content:
                    parts = content.split('<g id="layer1">')
                    layer1_colored = parts[1].replace('stroke:#000000', 'stroke:#E2E8F0')
                    content = parts[0] + '<g id="layer1">' + layer1_colored

            pm = QPixmap()
            if pm.loadFromData(content.encode('utf-8')):
                return pm.scaled(target_size, target_size, Qt.KeepAspectRatio, Qt.SmoothTransformation)
        except Exception:
            pass

        return QPixmap()

    def _create_about_tab(self) -> QWidget:
        w = QWidget()
        layout = QVBoxLayout(w)
        layout.setContentsMargins(16, 12, 16, 12)
        layout.setSpacing(8)

        # Centered vector logo at the top
        logo_pm = self._load_trinidad_logo(target_size=112)
        if not logo_pm.isNull():
            lbl_logo = QLabel()
            lbl_logo.setPixmap(logo_pm)
            lbl_logo.setAlignment(Qt.AlignCenter)
            lbl_logo.setStyleSheet("background: transparent; margin-bottom: 2px;")
            layout.addWidget(lbl_logo, alignment=Qt.AlignCenter)

        lbl = QLabel("CARGA ELECTRÓNICA PROGRAMABLE — LA TRINIDAD")
        lbl.setStyleSheet("font-weight: 800; color: #00D2FF; font-size: 13px;")
        lbl.setAlignment(Qt.AlignCenter)
        layout.addWidget(lbl)

        info = QLabel(
            "• Materias: Electrónica Aplicada II + Técnicas Digitales II (UTN FRC 2026)\n"
            "• Microcontrolador: STM32F103C8T6 (ARM Cortex-M3 @ 72 MHz) con FreeRTOS\n"
            "• Etapa Analógica: OPA2170 (Loop de corriente) + MCP4725 (DAC I2C 12-bit)\n"
            "• Elemento de Potencia: MOSFET de Potencia IXYS IXTX90N25L2 (Linear Power)\n"
            "• Sistema Térmico: Disipador AMD Wraith Stealth 65W TDP + Cooler Tacométrico + Sensor LM35\n"
            "• Rango de Trabajo: 0 a 30 V | 0 a 5 A | 60 W Máx continuo\n"
            "• Protocolo: SCPI (IEEE 488.2) por USB CDC o por USART1 a 115200 bps 8N1\n"
            "• Protecciones: OVP (31 V), OCP (5.3 A; 6.0 A por watchdog del ADC), OPP (65 W), OTP (70 °C), "
            "sensor LM35, FAN_STALL, LIMIT (DUT que no entrega lo pedido, en modo TRIP)"
        )
        info.setStyleSheet("color: #CBD5E1; font-size: 11px; line-height: 1.6; padding-left: 20px;")
        info.setWordWrap(True)
        layout.addWidget(info)

        layout.addStretch()
        return w

    def _on_apply_clicked(self):
        """Applies configuration changes and closes dialog."""
        # Parse selected baudrate
        baud_text = self.combo_baud.currentText().split()[0]
        try:
            new_baud = int(baud_text)
        except ValueError:
            new_baud = 115200

        new_is_sim = self.rb_sim.isChecked()

        self.settings_applied.emit(new_baud, new_is_sim)
        self.accept()
