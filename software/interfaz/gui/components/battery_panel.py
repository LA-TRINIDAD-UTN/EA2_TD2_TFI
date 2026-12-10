"""
Dedicated Battery Discharge Testing Panel Widget (Ensayo de Baterías).
Provides automated constant-current battery capacity and energy testing:
- Cut-off voltage protection (Cut-off Voltage)
- Numerical integration of Capacity (mAh / Ah) and Energy (Wh)
- Chemistry presets (Li-Ion 1S-4S, LiFePO4, Lead-Acid)
- Live test timer, State of Charge (SOC %) gauge, and CSV export
"""

import os
import csv
from datetime import datetime
from PyQt5.QtWidgets import (
    QFrame, QVBoxLayout, QHBoxLayout, QGridLayout, QLabel, QPushButton,
    QDoubleSpinBox, QSpinBox, QProgressBar, QFileDialog, QMessageBox, QDialog
)
from PyQt5.QtCore import Qt, pyqtSignal, pyqtSlot

from comms.protocol import ScpiProtocol
from gui.styles import COLOR_CURRENT, COLOR_CAPACITY, COLOR_ENERGY, COLOR_VOLTAGE

class BatteryPanelWidget(QFrame):
    # Signals to MainWindow
    cutoff_tripped = pyqtSignal(dict)       # Emitted when cut-off voltage is reached
    cutoff_changed = pyqtSignal(float)      # Nuevo umbral: se reenvía a la carga (SOUR:VOLT:CUT)
    setpoint_changed = pyqtSignal(float)    # Updates CC discharge current
    load_toggle_requested = pyqtSignal(bool)# Requests load state change

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("battery_panel")
        self.setProperty("class", "card")

        # Test parameters
        self.discharge_current: float = 1.000
        self.cutoff_voltage: float = 9.600
        self.nominal_mah: int = 2200

        # Accumulated metrics
        self.accumulated_mah: float = 0.0
        self.accumulated_wh: float = 0.0
        self.elapsed_seconds: float = 0.0
        self.last_ts: float = 0.0
        self.is_running: bool = False
        self.is_load_active: bool = False
        self.cutoff_reached: bool = False
        self._below_since = None

        # Internal test data log for CSV export
        self.test_log_data = []

        self.init_ui()

    def init_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(14, 12, 14, 12)
        layout.setSpacing(10)

        # Header Title
        lbl_title = QLabel("ENSAYO DE DESCARGA DE BATERÍAS")
        lbl_title.setStyleSheet("font-size: 11px; font-weight: 800; color: #30D158; letter-spacing: 0.8px;")
        layout.addWidget(lbl_title)

        # ==========================================
        # 1. CHEMISTRY PRESETS (1-CLICK)
        # ==========================================
        lbl_presets = QLabel("PRESETS DE QUÍMICA:")
        lbl_presets.setStyleSheet("font-size: 10px; font-weight: 800; color: #8A99B5; letter-spacing: 0.5px;")
        layout.addWidget(lbl_presets)

        grid_presets = QGridLayout()
        grid_presets.setSpacing(6)

        presets = [
            ("Li-Ion 1S (3.0V)", 3.00, 2500),
            ("Li-Ion 2S (6.0V)", 6.00, 2200),
            ("Li-Ion 3S (9.0V)", 9.00, 2200),
            ("Li-Ion 4S (12.0V)", 12.00, 2200),
            ("LiFePO4 4S (10V)", 10.00, 3000),
            ("Plomo 12V (10.5V)", 10.50, 7000),
        ]

        for idx, (label, v_cut, cap) in enumerate(presets):
            btn = QPushButton(label)
            btn.setFixedHeight(28)
            btn.setStyleSheet("""
                QPushButton {
                    background-color: #161D2B;
                    border: 1px solid #232738;
                    color: #CBD5E1;
                    font-size: 10px;
                    font-weight: 700;
                    border-radius: 5px;
                }
                QPushButton:hover {
                    background-color: #202A3E;
                    color: #38BDF8;
                }
            """)
            btn.setCursor(Qt.PointingHandCursor)
            btn.clicked.connect(lambda _, v=v_cut, c=cap: self.apply_preset(v, c))
            grid_presets.addWidget(btn, idx // 3, idx % 3)

        layout.addLayout(grid_presets)

        # ==========================================
        # 2. TEST PARAMETERS CARD
        # ==========================================
        param_card = QFrame()
        param_card.setStyleSheet("background-color: #0D1019; border: 1px solid #232738; border-radius: 8px;")
        p_layout = QVBoxLayout(param_card)
        p_layout.setContentsMargins(10, 8, 10, 8)
        p_layout.setSpacing(6)

        # Row 1: Discharge Current
        row1 = QHBoxLayout()
        lbl_i = QLabel("Corriente de Descarga:")
        lbl_i.setStyleSheet(f"font-size: 11px; font-weight: 700; color: {COLOR_CURRENT};")
        row1.addWidget(lbl_i)
        row1.addStretch()

        self.spin_curr = QDoubleSpinBox()
        self.spin_curr.setDecimals(3)
        self.spin_curr.setRange(0.050, ScpiProtocol.LIMITS["I_MAX"])
        self.spin_curr.setSingleStep(0.100)
        self.spin_curr.setSuffix(" A")
        self.spin_curr.setValue(1.000)
        self.spin_curr.setFixedWidth(110)
        self.spin_curr.valueChanged.connect(self._on_curr_changed)
        row1.addWidget(self.spin_curr)
        p_layout.addLayout(row1)

        # Row 2: Cut-off Voltage
        row2 = QHBoxLayout()
        lbl_v = QLabel("Tensión de Corte (V_mín):")
        lbl_v.setStyleSheet(f"font-size: 11px; font-weight: 700; color: {COLOR_VOLTAGE};")
        row2.addWidget(lbl_v)
        row2.addStretch()

        self.spin_v_cut = QDoubleSpinBox()
        self.spin_v_cut.setDecimals(3)
        self.spin_v_cut.setRange(0.500, 30.000)
        self.spin_v_cut.setSingleStep(0.100)
        self.spin_v_cut.setSuffix(" V")
        self.spin_v_cut.setValue(9.600)
        self.spin_v_cut.setFixedWidth(110)
        self.spin_v_cut.valueChanged.connect(self._on_vcut_changed)
        row2.addWidget(self.spin_v_cut)
        p_layout.addLayout(row2)

        # Row 3: Nominal Capacity
        row3 = QHBoxLayout()
        lbl_c = QLabel("Capacidad Nominal:")
        lbl_c.setStyleSheet("font-size: 11px; font-weight: 700; color: #8A99B5;")
        row3.addWidget(lbl_c)
        row3.addStretch()

        self.spin_nom_cap = QSpinBox()
        self.spin_nom_cap.setRange(50, 100000)
        self.spin_nom_cap.setSingleStep(100)
        self.spin_nom_cap.setSuffix(" mAh")
        self.spin_nom_cap.setValue(2200)
        self.spin_nom_cap.setFixedWidth(110)
        self.spin_nom_cap.valueChanged.connect(lambda c: setattr(self, 'nominal_mah', c))
        row3.addWidget(self.spin_nom_cap)
        p_layout.addLayout(row3)

        layout.addWidget(param_card)

        # ==========================================
        # 3. LIVE TEST READOUTS & SOC PROGRESS
        # ==========================================
        readout_card = QFrame()
        readout_card.setStyleSheet("background-color: #0E1422; border: 1px solid #232738; border-radius: 8px;")
        r_layout = QVBoxLayout(readout_card)
        r_layout.setContentsMargins(10, 8, 10, 8)
        r_layout.setSpacing(6)

        # Timer & Status Row
        time_row = QHBoxLayout()
        self.lbl_timer = QLabel("⏱ Tiempo: 00:00:00")
        self.lbl_timer.setStyleSheet("font-family: monospace; font-size: 12px; font-weight: 800; color: #F8FAFC;")
        time_row.addWidget(self.lbl_timer)
        time_row.addStretch()

        self.lbl_test_state = QLabel("STANDBY")
        self.lbl_test_state.setStyleSheet(
            "background-color: #1E293B; color: #94A3B8; font-size: 10px; font-weight: 800; "
            "padding: 2px 6px; border-radius: 4px;"
        )
        time_row.addWidget(self.lbl_test_state)
        r_layout.addLayout(time_row)

        # Capacity & Energy Readouts
        readouts_grid = QGridLayout()
        readouts_grid.setSpacing(6)

        self.lbl_cap_val = QLabel("0.0 mAh")
        self.lbl_cap_val.setStyleSheet(f"font-family: monospace; font-size: 18px; font-weight: 800; color: {COLOR_CAPACITY};")
        lbl_cap_title = QLabel("Capacidad:")
        lbl_cap_title.setStyleSheet("font-size: 10px; color: #8A99B5; font-weight: 700;")
        readouts_grid.addWidget(lbl_cap_title, 0, 0)
        readouts_grid.addWidget(self.lbl_cap_val, 1, 0)

        self.lbl_wh_val = QLabel("0.000 Wh")
        self.lbl_wh_val.setStyleSheet(f"font-family: monospace; font-size: 18px; font-weight: 800; color: {COLOR_ENERGY};")
        lbl_wh_title = QLabel("Energía:")
        lbl_wh_title.setStyleSheet("font-size: 10px; color: #8A99B5; font-weight: 700;")
        readouts_grid.addWidget(lbl_wh_title, 0, 1)
        readouts_grid.addWidget(self.lbl_wh_val, 1, 1)

        r_layout.addLayout(readouts_grid)

        # Battery Remaining State of Charge (SOC) Progress Bar
        self.bar_soc = QProgressBar()
        self.bar_soc.setRange(0, 100)
        self.bar_soc.setValue(100)
        self.bar_soc.setFixedHeight(14)
        self.bar_soc.setFormat("Restante: %p %")
        r_layout.addWidget(self.bar_soc)

        layout.addWidget(readout_card)

        # ==========================================
        # 4. ACTION BUTTONS
        # ==========================================
        act_row = QHBoxLayout()
        self.btn_reset = QPushButton("⟲ Reiniciar Ensayo")
        self.btn_reset.setFixedHeight(28)
        self.btn_reset.setStyleSheet("font-size: 11px; font-weight: 700; padding: 2px 8px;")
        self.btn_reset.clicked.connect(self.reset_test)
        act_row.addWidget(self.btn_reset)

        self.btn_export = QPushButton("💾 Guardar CSV...")
        self.btn_export.setFixedHeight(28)
        self.btn_export.setStyleSheet("font-size: 11px; font-weight: 700; padding: 2px 8px;")
        self.btn_export.clicked.connect(self.export_test_csv)
        act_row.addWidget(self.btn_export)

        layout.addLayout(act_row)
        layout.addStretch()

    def _on_vcut_changed(self, v: float):
        self.cutoff_voltage = v
        self.cutoff_changed.emit(v)

    def finish(self, v: float, by_load: bool):
        """Fin del ensayo por tensión mínima. by_load: lo cortó la carga (VCUT)."""
        if self.cutoff_reached:
            return
        self.cutoff_reached = True
        self.lbl_test_state.setText("FINALIZADO (V_MIN)")
        self.lbl_test_state.setStyleSheet(
            "background-color: #172554; color: #38BDF8; font-size: 10px; font-weight: 800; "
            "padding: 2px 6px; border-radius: 4px; border: 1px solid #0284C7;"
        )
        total_s = int(self.elapsed_seconds)
        self.cutoff_tripped.emit({
            'voltage': v,
            'mah': self.accumulated_mah,
            'wh': self.accumulated_wh,
            'time_str': f"{total_s // 3600:02d}:{(total_s % 3600) // 60:02d}:{total_s % 60:02d}",
            'cutoff': self.cutoff_voltage,
            'by_load': by_load,
        })

    def _on_curr_changed(self, val: float):
        self.discharge_current = val
        self.setpoint_changed.emit(val)

    def apply_preset(self, v_cut: float, cap: int):
        """Applies a battery chemistry preset."""
        self.spin_v_cut.setValue(v_cut)
        self.spin_nom_cap.setValue(cap)

    def reset_test(self):
        """Resets elapsed test time and integration metrics."""
        self.accumulated_mah = 0.0
        self.accumulated_wh = 0.0
        self.elapsed_seconds = 0.0
        self.last_ts = 0.0
        self.cutoff_reached = False
        self._below_since = None
        self.test_log_data.clear()

        self.lbl_timer.setText("⏱ Tiempo: 00:00:00")
        self.lbl_cap_val.setText("0.0 mAh")
        self.lbl_wh_val.setText("0.000 Wh")
        self.bar_soc.setValue(100)
        self.lbl_test_state.setText("STANDBY")
        self.lbl_test_state.setStyleSheet(
            "background-color: #1E293B; color: #94A3B8; font-size: 10px; font-weight: 800; "
            "padding: 2px 6px; border-radius: 4px;"
        )

    def process_telemetry(self, v: float, i: float, p: float, ts: float, is_load_active: bool):
        """
        Integrates discharge current and energy while load is active,
        and verifies if cut-off voltage has been reached.
        """
        self.is_load_active = is_load_active
        if is_load_active:
            if not self.cutoff_reached:
                self.lbl_test_state.setText("EN PROGRESO")
                self.lbl_test_state.setStyleSheet(
                    "background-color: #052E16; color: #22C55E; font-size: 10px; font-weight: 800; "
                    "padding: 2px 6px; border-radius: 4px; border: 1px solid #16A34A;"
                )

            if self.last_ts > 0.0 and not self.cutoff_reached:
                dt_sec = max(0.0, ts - self.last_ts)
                self.elapsed_seconds += dt_sec
                dt_hr = dt_sec / 3600.0

                self.accumulated_mah += (i * 1000.0) * dt_hr
                self.accumulated_wh += p * dt_hr

                # Format timer hh:mm:ss
                total_s = int(self.elapsed_seconds)
                h = total_s // 3600
                m = (total_s % 3600) // 60
                s = total_s % 60
                self.lbl_timer.setText(f"⏱ Tiempo: {h:02d}:{m:02d}:{s:02d}")

                # Update readouts
                if self.accumulated_mah >= 1000.0:
                    self.lbl_cap_val.setText(f"{self.accumulated_mah/1000.0:.3f} Ah")
                else:
                    self.lbl_cap_val.setText(f"{self.accumulated_mah:.1f} mAh")

                self.lbl_wh_val.setText(f"{self.accumulated_wh:.3f} Wh")

                # Update SOC %
                if self.nominal_mah > 0:
                    pct = max(0, int(100.0 * (1.0 - self.accumulated_mah / self.nominal_mah)))
                    self.bar_soc.setValue(pct)

                # Append data point for battery curve export
                self.test_log_data.append((self.elapsed_seconds, v, i, p, self.accumulated_mah, self.accumulated_wh))

                # Respaldo del corte de la carga (SOUR:VOLT:CUT, 0,5 s): si en 1 s
                # la carga no cortó (firmware viejo o comando perdido), corta la PC.
                # v > 0.4 para no cortar con el DUT desconectado.
                if v <= self.cutoff_voltage and v > 0.4:
                    if self._below_since is None:
                        self._below_since = ts
                    elif ts - self._below_since >= 1.0:
                        self.finish(v, by_load=False)
                else:
                    self._below_since = None

            self.last_ts = ts
        else:
            self.last_ts = 0.0
            if self.elapsed_seconds > 0 and not self.cutoff_reached:
                self.lbl_test_state.setText("PAUSADO")
                self.lbl_test_state.setStyleSheet(
                    "background-color: #312E81; color: #A5B4FC; font-size: 10px; font-weight: 800; "
                    "padding: 2px 6px; border-radius: 4px;"
                )

    def export_test_csv(self):
        """Exports recorded discharge test data points to CSV."""
        if not self.test_log_data:
            QMessageBox.information(self, "Sin datos", "No hay datos de ensayo de batería registrados para exportar.")
            return

        now_str = datetime.now().strftime("%Y%m%d_%H%M%S")
        default_name = f"ensayo_bateria_{now_str}.csv"

        path, _ = QFileDialog.getSaveFileName(
            self, "Guardar Curva de Descarga de Batería", default_name, "Archivos CSV (*.csv)"
        )
        if not path:
            return

        try:
            with open(path, mode='w', newline='', encoding='utf-8') as f:
                writer = csv.writer(f)
                writer.writerow(["Tiempo_s", "Tension_V", "Corriente_A", "Potencia_W", "Capacidad_mAh", "Energia_Wh"])
                for row in self.test_log_data:
                    writer.writerow([f"{row[0]:.2f}", f"{row[1]:.4f}", f"{row[2]:.4f}", f"{row[3]:.3f}", f"{row[4]:.2f}", f"{row[5]:.4f}"])

            QMessageBox.information(self, "Exportación Exitosa", f"Se exportó el ensayo con {len(self.test_log_data)} muestras a:\n{path}")
        except Exception as e:
            QMessageBox.critical(self, "Error", f"No se pudo guardar el archivo:\n{e}")


class BatteryTestDialog(QDialog):
    """
    Dedicated modal dialog for battery discharge capacity and energy testing.
    Decoupled from main workbench layout, invoked on-demand.
    """
    load_toggle_requested = pyqtSignal(bool)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Ensayo de Descarga de Baterías")
        self.setMinimumWidth(440)
        self.setWindowFlags(self.windowFlags() & ~Qt.WindowContextHelpButtonHint)

        layout = QVBoxLayout(self)
        layout.setContentsMargins(12, 12, 12, 12)
        layout.setSpacing(10)

        self.panel = BatteryPanelWidget(self)
        layout.addWidget(self.panel)

        # Dialog footer controls
        ctrl_layout = QHBoxLayout()
        self.btn_toggle_load = QPushButton("⚡ INICIAR DESCARGA")
        self.btn_toggle_load.setFixedHeight(32)
        self.btn_toggle_load.setStyleSheet(
            "background-color: #15803D; color: #FFFFFF; font-weight: 800; font-size: 11px; border-radius: 6px; padding: 4px 12px;"
        )
        self.btn_toggle_load.clicked.connect(self._on_toggle_clicked)
        ctrl_layout.addWidget(self.btn_toggle_load)

        ctrl_layout.addStretch()

        btn_close = QPushButton("Cerrar")
        btn_close.setFixedHeight(32)
        btn_close.setStyleSheet("font-weight: 700; font-size: 11px; padding: 4px 16px;")
        btn_close.clicked.connect(self.accept)
        ctrl_layout.addWidget(btn_close)

        layout.addLayout(ctrl_layout)

    def _on_toggle_clicked(self):
        new_state = not self.panel.is_load_active
        if new_state and self.panel.cutoff_reached:
            self.panel.cutoff_reached = False
        self.load_toggle_requested.emit(new_state)

    def update_load_state(self, is_active: bool):
        """Synchronizes action button with master load state."""
        self.panel.is_load_active = is_active
        if is_active:
            self.btn_toggle_load.setText("⏹ DETENER DESCARGA")
            self.btn_toggle_load.setStyleSheet(
                "background-color: #991B1B; color: #FFFFFF; font-weight: 800; font-size: 11px; border-radius: 6px; padding: 4px 12px;"
            )
        else:
            self.btn_toggle_load.setText("⚡ INICIAR DESCARGA")
            self.btn_toggle_load.setStyleSheet(
                "background-color: #15803D; color: #FFFFFF; font-weight: 800; font-size: 11px; border-radius: 6px; padding: 4px 12px;"
            )
