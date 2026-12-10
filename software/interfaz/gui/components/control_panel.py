"""
Control Panel Widget for Programmable Electronic Load (Bench Power Supply Testing).
Contains:
- Clean, highly legible Operating Mode selector tabs (CC, CR, CP)
- Spacious, high-contrast Setpoint adjustment (SpinBox + Slider)
- 1-Click quick step presets tailored for power supply load testing
- Live power dissipation safety estimator badge (60W max)
"""

from PyQt5.QtWidgets import (
    QFrame, QVBoxLayout, QHBoxLayout, QLabel, QPushButton,
    QDoubleSpinBox, QSlider, QButtonGroup, QSizePolicy
)
from PyQt5.QtCore import Qt, pyqtSignal, QTimer

from comms.protocol import ScpiProtocol
from gui.styles import COLOR_CURRENT, COLOR_POWER

class ControlPanelWidget(QFrame):
    mode_changed = pyqtSignal(str)          # "CC", "CR", "CP"
    setpoint_changed = pyqtSignal(float)    # New target value
    load_toggled = pyqtSignal(bool)         # True = ON, False = OFF

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("control_panel")
        self.setProperty("class", "card")

        # Mismos valores seguros que el firmware al arrancar: 0 A, R máxima, 0 W
        self.mode_setpoints = {
            "CC": 0.0,
            "CR": ScpiProtocol.LIMITS["R_MAX"],
            "CP": 0.0
        }
        self.current_mode = "CC"
        self.current_setpoint = self.mode_setpoints["CC"]
        self.last_voltage = 12.0
        self.is_load_on = False

        # Debounce timer for slider to avoid bus flooding
        self.slider_debounce_timer = QTimer()
        self.slider_debounce_timer.setSingleShot(True)
        self.slider_debounce_timer.setInterval(120)
        self.slider_debounce_timer.timeout.connect(self._on_slider_debounced)

        self.init_ui()

    def init_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(12, 8, 12, 8)
        layout.setSpacing(6)

        # ==========================================
        # 1. OPERATING MODE SELECTOR (CC, CR, CP)
        # ==========================================
        lbl_mode_title = QLabel("MODO DE OPERACIÓN:")
        lbl_mode_title.setStyleSheet("font-size: 11px; font-weight: 800; color: #8A99B5; letter-spacing: 0.8px;")
        layout.addWidget(lbl_mode_title)

        mode_btn_layout = QHBoxLayout()
        mode_btn_layout.setSpacing(6)
        self.btn_group_mode = QButtonGroup(self)

        self.modes = [
            ("CC", "Corriente Constante"),
            ("CR", "Resistencia Constante"),
            ("CP", "Potencia Constante")
        ]

        self.mode_buttons = {}
        for idx, (code, full_name) in enumerate(self.modes):
            btn = QPushButton(f"{code}\n{full_name}")
            btn.setCheckable(True)
            btn.setProperty("class", "mode_tab")
            btn.setFixedHeight(36)
            btn.setCursor(Qt.PointingHandCursor)
            btn.setStyleSheet("""
                QPushButton {
                    background-color: #161B28;
                    border: 1px solid #232738;
                    border-radius: 6px;
                    color: #CBD5E1;
                    font-size: 10px;
                    font-weight: bold;
                    padding: 2px 4px;
                }
                QPushButton:hover {
                    background-color: #222B3F;
                    color: #FFFFFF;
                }
                QPushButton:checked {
                    background-color: #0284C7;
                    border: 1px solid #38BDF8;
                    color: #FFFFFF;
                }
            """)
            if idx == 0:
                btn.setChecked(True)

            self.btn_group_mode.addButton(btn, idx)
            self.mode_buttons[code] = btn
            mode_btn_layout.addWidget(btn)

        self.btn_group_mode.buttonClicked[int].connect(self._on_mode_clicked)
        layout.addLayout(mode_btn_layout)

        # ==========================================
        # 2. SETPOINT ADJUSTMENT SECTION (SPACIOUS & LEGIBLE)
        # ==========================================
        self.setpoint_card = QFrame()
        self.setpoint_card.setStyleSheet(
            "background-color: #0D1019; border: 1px solid #232738; border-radius: 8px;"
        )
        self.setpoint_card.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        sp_layout = QVBoxLayout(self.setpoint_card)
        sp_layout.setContentsMargins(10, 8, 10, 8)
        sp_layout.setSpacing(5)

        # Row 1: Target label + Numeric SpinBox
        sp_row1 = QHBoxLayout()
        self.lbl_setpoint_title = QLabel("Corriente a drenar (I):")
        self.lbl_setpoint_title.setStyleSheet(
            f"font-weight: 800; color: {COLOR_CURRENT}; font-size: 12px;"
        )
        sp_row1.addWidget(self.lbl_setpoint_title)
        sp_row1.addStretch()

        self.spin_setpoint = QDoubleSpinBox()
        self.spin_setpoint.setDecimals(2)
        self.spin_setpoint.setRange(0.000, ScpiProtocol.LIMITS["I_MAX"])
        self.spin_setpoint.setSingleStep(0.050)
        self.spin_setpoint.setSuffix(" A")
        self.spin_setpoint.setValue(1.000)
        self.spin_setpoint.setMinimumWidth(120)
        self.spin_setpoint.setMinimumHeight(28)
        self.spin_setpoint.setStyleSheet(
            "background-color: #141926; color: #FFFFFF; font-size: 14px; "
            "font-weight: 800; border: 1px solid #232738; border-radius: 6px; padding: 2px 8px;"
        )
        self.spin_setpoint.valueChanged.connect(self._on_spin_changed)
        sp_row1.addWidget(self.spin_setpoint)

        sp_layout.addLayout(sp_row1)

        # Row 2: Slider
        self.slider = QSlider(Qt.Horizontal)
        self.slider.setRange(0, 5000)  # 0 to 5.000 A (x1000)
        self.slider.setValue(1000)
        self.slider.setMinimumHeight(20)
        self.slider.valueChanged.connect(self._on_slider_moved)
        sp_layout.addWidget(self.slider)

        # Row 3: Slider Range Boundaries
        slider_labels = QHBoxLayout()
        self.lbl_slider_min = QLabel("0.00 A")
        self.lbl_slider_min.setStyleSheet("font-size: 10px; color: #64748B; font-family: monospace;")
        self.lbl_slider_max = QLabel("5.00 A")
        self.lbl_slider_max.setStyleSheet("font-size: 10px; color: #64748B; font-family: monospace;")
        slider_labels.addWidget(self.lbl_slider_min)
        slider_labels.addStretch()
        slider_labels.addWidget(self.lbl_slider_max)
        sp_layout.addLayout(slider_labels)

        # Row 4: Quick Presets for Bench Power Supply Testing
        lbl_presets = QLabel("ESCALONES RÁPIDOS DE ENSAYO:")
        lbl_presets.setStyleSheet("font-size: 10px; font-weight: 800; color: #8A99B5; letter-spacing: 0.5px;")
        sp_layout.addWidget(lbl_presets)

        self.preset_layout = QHBoxLayout()
        self.preset_layout.setSpacing(5)
        self.preset_buttons = []
        self._build_preset_buttons()
        sp_layout.addLayout(self.preset_layout)

        # Row 5: Power dissipation safety estimator badge
        self.lbl_power_est = QLabel("Potencia estimada: 12.0 W (Máx 60.0 W)")
        self.lbl_power_est.setFixedHeight(28)
        self.lbl_power_est.setSizePolicy(QSizePolicy.Preferred, QSizePolicy.Fixed)
        self.lbl_power_est.setAlignment(Qt.AlignCenter)
        self.lbl_power_est.setStyleSheet(
            "background-color: #141926; color: #94A3B8; border: 1px solid #232738; "
            "border-radius: 6px; padding: 3px 8px; font-size: 11px; font-weight: bold;"
        )
        sp_layout.addWidget(self.lbl_power_est)

        layout.addWidget(self.setpoint_card)

        # ==========================================
        # 3. LOAD OUTPUT ON/OFF (estado + acción por separado)
        # ==========================================
        out_row = QHBoxLayout()
        lbl_out_title = QLabel("SALIDA DE LA CARGA:")
        lbl_out_title.setStyleSheet("font-size: 11px; font-weight: 800; color: #8A99B5; letter-spacing: 0.8px;")
        out_row.addWidget(lbl_out_title)
        out_row.addStretch()
        self.lbl_load_state = QLabel()
        self.lbl_load_state.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
        self.lbl_load_state.setMinimumWidth(110)
        out_row.addWidget(self.lbl_load_state)
        layout.addLayout(out_row)

        self.btn_load = QPushButton()
        self.btn_load.setMinimumHeight(38)
        self.btn_load.setCursor(Qt.PointingHandCursor)
        self.btn_load.clicked.connect(self._toggle_load)
        layout.addWidget(self.btn_load)
        self._apply_load_style(False)

    def _toggle_load(self):
        new_state = not self.is_load_on
        self.set_load_status(new_state)
        self.load_toggled.emit(new_state)

    def set_load_status(self, is_active: bool):
        """Updates load output state and button appearance."""
        self.is_load_on = is_active
        self._apply_load_style(is_active)

    def _apply_load_style(self, is_active: bool):
        if is_active:
            self.lbl_load_state.setText("● ENCENDIDA")
            self.lbl_load_state.setStyleSheet("color: #30D158; font-weight: 800; font-size: 11px;")
            self.btn_load.setText("■  APAGAR CARGA")
            self.btn_load.setToolTip("Desactiva la salida (OUTP OFF)")
            self.btn_load.setStyleSheet(
                "QPushButton { background-color: #B91C1C; color: #FFFFFF; font-weight: 900; font-size: 14px; "
                "border: 1px solid #EF4444; border-radius: 8px; letter-spacing: 1px; }"
                "QPushButton:hover { background-color: #991B1B; }"
            )
        else:
            self.lbl_load_state.setText("○ APAGADA")
            self.lbl_load_state.setStyleSheet("color: #64748B; font-weight: 800; font-size: 11px;")
            self.btn_load.setText("▶  ENCENDER CARGA")
            self.btn_load.setToolTip("Activa la salida con el setpoint actual (OUTP ON)")
            self.btn_load.setStyleSheet(
                "QPushButton { background-color: #15803D; color: #FFFFFF; font-weight: 900; font-size: 14px; "
                "border: 1px solid #22C55E; border-radius: 8px; letter-spacing: 1px; }"
                "QPushButton:hover { background-color: #166534; }"
            )

    def _build_preset_buttons(self):
        """Builds 1-click step buttons tailored for testing bench power supplies."""
        for btn in self.preset_buttons:
            self.preset_layout.removeWidget(btn)
            btn.deleteLater()
        self.preset_buttons.clear()

        if self.current_mode == "CC":
            presets = [0.5, 1.0, 2.0, 3.0, 5.0]
            unit = "A"
        elif self.current_mode == "CR":
            presets = [5.0, 10.0, 25.0, 50.0, 100.0]
            unit = "Ω"
        else:  # CP
            presets = [10.0, 20.0, 30.0, 45.0, 60.0]
            unit = "W"

        for val in presets:
            label = f"{val:.1f} {unit}" if val < 10 and self.current_mode != "CR" else f"{int(val)} {unit}"
            btn = QPushButton(label)
            btn.setFixedHeight(28)
            btn.setStyleSheet("""
                QPushButton {
                    background-color: #182030;
                    border: 1px solid #232738;
                    color: #E2E8F0;
                    font-size: 11px;
                    font-weight: 800;
                    border-radius: 6px;
                    padding: 2px 6px;
                }
                QPushButton:hover {
                    background-color: #24324D;
                    color: #38BDF8;
                }
            """)
            btn.setCursor(Qt.PointingHandCursor)
            btn.clicked.connect(lambda _, v=val: self._apply_preset_value(v))
            self.preset_layout.addWidget(btn)
            self.preset_buttons.append(btn)

    def _apply_preset_value(self, val: float):
        """Applies a preset step immediately."""
        self.spin_setpoint.setValue(val)

    def _on_mode_clicked(self, idx: int):
        code = self.modes[idx][0]
        self.set_mode(code)
        # Sólo el modo: desde el firmware 0.5 la carga elige la consigna del modo
        # nuevo sin salto (la que coincide con lo que estaba pasando, o la segura)
        # y la ventana principal la pide y la muestra con set_load_setpoint().
        self.mode_changed.emit(code)

    def set_load_setpoint(self, mode: str, val: float):
        """Consigna informada por la carga (SOUR:<x>:LEV?): se muestra sin reenviarla."""
        self.mode_setpoints[mode] = val
        if mode == self.current_mode:
            self.set_mode(mode)     # recarga spin y slider con las señales bloqueadas

    def set_mode(self, mode: str):
        """Updates UI according to selected mode."""
        self.current_mode = mode
        if mode in self.mode_buttons:
            self.mode_buttons[mode].setChecked(True)

        self.spin_setpoint.blockSignals(True)
        self.slider.blockSignals(True)

        if mode == "CC":
            self.lbl_setpoint_title.setText("Corriente a drenar (I):")
            self.lbl_setpoint_title.setStyleSheet(f"font-weight: 800; color: {COLOR_CURRENT};")
            self.spin_setpoint.setDecimals(2)
            self.spin_setpoint.setRange(0.000, ScpiProtocol.LIMITS["I_MAX"])
            self.spin_setpoint.setSingleStep(0.050)
            self.spin_setpoint.setSuffix(" A")
            val = max(0.0, min(self.mode_setpoints.get("CC", 1.000), ScpiProtocol.LIMITS["I_MAX"]))
            self.current_setpoint = val
            self.spin_setpoint.setValue(val)
            self.slider.setRange(0, int(ScpiProtocol.LIMITS["I_MAX"] * 1000))
            self.slider.setValue(int(val * 1000))
            self.lbl_slider_min.setText("0.00 A")
            self.lbl_slider_max.setText(f"{ScpiProtocol.LIMITS['I_MAX']:.2f} A")

        elif mode == "CR":
            self.lbl_setpoint_title.setText("Resistencia emulada (R):")
            self.lbl_setpoint_title.setStyleSheet("font-weight: 800; color: #EAB308;")
            self.spin_setpoint.setDecimals(1)
            self.spin_setpoint.setRange(ScpiProtocol.LIMITS["R_MIN"], ScpiProtocol.LIMITS["R_MAX"])
            self.spin_setpoint.setSingleStep(1.0)
            self.spin_setpoint.setSuffix(" Ω")
            val = max(ScpiProtocol.LIMITS["R_MIN"], min(self.mode_setpoints.get("CR", 10.0), ScpiProtocol.LIMITS["R_MAX"]))
            self.current_setpoint = val
            self.spin_setpoint.setValue(val)
            self.slider.setRange(int(ScpiProtocol.LIMITS["R_MIN"]), int(ScpiProtocol.LIMITS["R_MAX"]))
            self.slider.setValue(int(val))
            self.lbl_slider_min.setText(f"{ScpiProtocol.LIMITS['R_MIN']:.0f} Ω")
            self.lbl_slider_max.setText(f"{ScpiProtocol.LIMITS['R_MAX']:.0f} Ω")

        elif mode == "CP":
            self.lbl_setpoint_title.setText("Potencia a drenar (P):")
            self.lbl_setpoint_title.setStyleSheet(f"font-weight: 800; color: {COLOR_POWER};")
            self.spin_setpoint.setDecimals(1)
            self.spin_setpoint.setRange(0.0, ScpiProtocol.LIMITS["P_MAX"])
            self.spin_setpoint.setSingleStep(0.5)
            self.spin_setpoint.setSuffix(" W")
            val = max(0.0, min(self.mode_setpoints.get("CP", 10.0), ScpiProtocol.LIMITS["P_MAX"]))
            self.current_setpoint = val
            self.spin_setpoint.setValue(val)
            self.slider.setRange(0, int(ScpiProtocol.LIMITS["P_MAX"] * 10))
            self.slider.setValue(int(val * 10))
            self.lbl_slider_min.setText("0.0 W")
            self.lbl_slider_max.setText(f"{ScpiProtocol.LIMITS['P_MAX']:.1f} W")

        self._build_preset_buttons()
        self._update_power_estimate()

        self.spin_setpoint.blockSignals(False)
        self.slider.blockSignals(False)

    def _on_spin_changed(self, val: float):
        self.current_setpoint = val
        self.mode_setpoints[self.current_mode] = val
        self.slider.blockSignals(True)
        if self.current_mode == "CC":
            self.slider.setValue(int(val * 1000))
        elif self.current_mode == "CR":
            self.slider.setValue(int(val))
        elif self.current_mode == "CP":
            self.slider.setValue(int(val * 10))
        self.slider.blockSignals(False)

        self._update_power_estimate()
        self.setpoint_changed.emit(val)

    def _on_slider_moved(self, slider_val: int):
        self.spin_setpoint.blockSignals(True)
        if self.current_mode == "CC":
            v = slider_val / 1000.0
        elif self.current_mode == "CR":
            v = float(slider_val)
        elif self.current_mode == "CP":
            v = slider_val / 10.0
        else:
            v = float(slider_val)
        self.spin_setpoint.setValue(v)
        self.spin_setpoint.blockSignals(False)
        self.current_setpoint = v
        self.mode_setpoints[self.current_mode] = v

        self._update_power_estimate()
        self.slider_debounce_timer.start()

    def _on_slider_debounced(self):
        self.setpoint_changed.emit(self.current_setpoint)

    def update_voltage_feedback(self, v_meas: float):
        """Updates voltage reading to calculate live power dissipation."""
        self.last_voltage = max(0.0, v_meas)
        self._update_power_estimate()

    def _update_power_estimate(self):
        """Calculates power dissipation and warns if exceeding 60W."""
        if self.current_mode == "CC":
            p_est = self.last_voltage * self.current_setpoint
        elif self.current_mode == "CR":
            p_est = (self.last_voltage ** 2) / max(1.0, self.current_setpoint)
        else:  # CP
            p_est = self.current_setpoint

        if p_est > ScpiProtocol.LIMITS["P_MAX"]:
            self.lbl_power_est.setText(f"⚠️ Potencia estimada: {p_est:.1f} W (¡EXCEDE 60 W MÁX!)")
            self.lbl_power_est.setStyleSheet(
                "background-color: #450A0A; color: #EF4444; border: 1px solid #DC2626; "
                "border-radius: 6px; padding: 3px 8px; font-size: 11px; font-weight: 900;"
            )
        else:
            self.lbl_power_est.setText(f"Potencia estimada en la carga: {p_est:.1f} W / 60.0 W máx")
            self.lbl_power_est.setStyleSheet(
                "background-color: #141926; color: #94A3B8; border: 1px solid #232738; "
                "border-radius: 6px; padding: 3px 8px; font-size: 11px; font-weight: bold;"
            )
