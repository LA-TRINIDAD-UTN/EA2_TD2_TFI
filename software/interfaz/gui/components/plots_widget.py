"""
High-Performance Real-time PyQtGraph Plotting Widget for Power Supply Testing.
Provides independent PlotItems for Voltage (V), Current (I), Power (P), and Temperature (T).
Supports:
- Dynamic individual subplot toggling via colored channel checkboxes
- Synchronized X-axis timeline across all visible subplots
"""

import time
from collections import deque
from PyQt5.QtWidgets import (
    QFrame, QVBoxLayout, QHBoxLayout, QLabel, QPushButton, QComboBox, QCheckBox, QSizePolicy
)
from PyQt5.QtCore import pyqtSlot, Qt
import pyqtgraph as pg

from gui.styles import COLOR_VOLTAGE, COLOR_CURRENT, COLOR_POWER, COLOR_TEMPERATURE

# Setup PyQtGraph global visual configuration
pg.setConfigOption('background', '#121520')
pg.setConfigOption('foreground', '#8A99B5')
pg.setConfigOptions(antialias=True)


class TimeAxis(pg.AxisItem):
    """Eje de tiempo transcurrido en m:ss (h:mm:ss pasada la hora), con marcas
    en pasos de reloj. Sin esto pyqtgraph pasa a "ks" después de 1000 s."""

    PASOS = (0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200, 14400)

    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.enableAutoSIPrefix(False)

    def tickSpacing(self, minVal, maxVal, size):
        rango = maxVal - minVal
        if rango <= 0:
            return [(1.0, 0)]
        objetivo = rango / max(2.0, size / 90.0)    # una marca cada ~90 px
        mayor = next((p for p in self.PASOS if p >= objetivo), self.PASOS[-1])
        menor = next((p for p in reversed(self.PASOS) if p <= mayor / 4), mayor / 5)
        return [(mayor, 0), (menor, 0)]

    def tickStrings(self, values, scale, spacing):
        out = []
        for v in values:
            if v < 0:
                out.append("")
                continue
            t = int(round(v)) if spacing >= 1 else v
            h, resto = divmod(int(t), 3600)
            m, sec = divmod(resto, 60)
            frac = f"{v % 1:.1f}"[1:] if spacing < 1 else ""
            out.append(f"{h}:{m:02d}:{sec:02d}{frac}" if h else f"{m}:{sec:02d}{frac}")
        return out

def _make_chip_style(color: str, bg_tint: str, bg_checked: str, border_dim: str) -> str:
    """Generates styled badge/box CSS for channel checkboxes."""
    return f"""
        QCheckBox {{
            background-color: {bg_tint};
            color: {color};
            border: 1px solid {border_dim};
            border-radius: 6px;
            padding: 4px 10px 4px 8px;
            font-size: 12px;
            font-weight: 700;
        }}
        QCheckBox:hover {{
            background-color: {bg_checked};
            border-color: {color};
        }}
        QCheckBox:checked {{
            background-color: {bg_checked};
            border: 1.5px solid {color};
            font-weight: 800;
        }}
        QCheckBox::indicator {{
            width: 15px;
            height: 15px;
            margin-right: 4px;
        }}
    """

class RealtimePlotsWidget(QFrame):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("plots_widget")
        self.setProperty("class", "card")

        self.max_samples = 3600  # Up to 3600 points (6 minutes @ 10 Hz)
        self.history_seconds = 60.0
        self.is_paused = False

        # Ring buffers for time-series data
        self.time_buffer = deque(maxlen=self.max_samples)
        self.v_buffer = deque(maxlen=self.max_samples)
        self.i_buffer = deque(maxlen=self.max_samples)
        self.p_buffer = deque(maxlen=self.max_samples)
        self.t_buffer = deque(maxlen=self.max_samples)

        self.start_timestamp = time.time()
        self.init_ui()

    def init_ui(self):
        layout = QVBoxLayout(self)
        layout.setContentsMargins(10, 8, 10, 8)
        layout.setSpacing(6)

        # Compact Toolbar Header
        toolbar = QHBoxLayout()
        toolbar.setSpacing(8)

        title_lbl = QLabel("GRÁFICAS:")
        title_lbl.setStyleSheet("font-size: 12px; font-weight: 800; color: #00D2FF; letter-spacing: 0.5px;")
        toolbar.addWidget(title_lbl)

        # Channel visibility toggle boxes (larger colored cards/chips)
        self.chk_v = QCheckBox("V (Volt)")
        self.chk_v.setChecked(True)
        self.chk_v.setCursor(Qt.PointingHandCursor)
        self.chk_v.setToolTip("Mostrar/Ocultar gráfica de Tensión (V)")
        self.chk_v.setStyleSheet(_make_chip_style(
            COLOR_VOLTAGE, 'rgba(255, 159, 10, 0.08)', 'rgba(255, 159, 10, 0.22)', 'rgba(255, 159, 10, 0.35)'
        ))
        self.chk_v.toggled.connect(self._update_visibility)
        toolbar.addWidget(self.chk_v)

        self.chk_i = QCheckBox("I (Amp)")
        self.chk_i.setChecked(True)
        self.chk_i.setCursor(Qt.PointingHandCursor)
        self.chk_i.setToolTip("Mostrar/Ocultar gráfica de Corriente (I)")
        self.chk_i.setStyleSheet(_make_chip_style(
            COLOR_CURRENT, 'rgba(0, 210, 255, 0.08)', 'rgba(0, 210, 255, 0.22)', 'rgba(0, 210, 255, 0.35)'
        ))
        self.chk_i.toggled.connect(self._update_visibility)
        toolbar.addWidget(self.chk_i)

        self.chk_p = QCheckBox("P (Watt)")
        self.chk_p.setChecked(False)
        self.chk_p.setCursor(Qt.PointingHandCursor)
        self.chk_p.setToolTip("Mostrar/Ocultar gráfica de Potencia (P)")
        self.chk_p.setStyleSheet(_make_chip_style(
            COLOR_POWER, 'rgba(168, 85, 247, 0.08)', 'rgba(168, 85, 247, 0.22)', 'rgba(168, 85, 247, 0.35)'
        ))
        self.chk_p.toggled.connect(self._update_visibility)
        toolbar.addWidget(self.chk_p)

        self.chk_t = QCheckBox("T (°C)")
        self.chk_t.setChecked(False)
        self.chk_t.setCursor(Qt.PointingHandCursor)
        self.chk_t.setToolTip("Mostrar/Ocultar gráfica de Temperatura (T°)")
        self.chk_t.setStyleSheet(_make_chip_style(
            COLOR_TEMPERATURE, 'rgba(255, 69, 58, 0.08)', 'rgba(255, 69, 58, 0.22)', 'rgba(255, 69, 58, 0.35)'
        ))
        self.chk_t.toggled.connect(self._update_visibility)
        toolbar.addWidget(self.chk_t)

        toolbar.addStretch()

        # Time window selector
        lbl_win = QLabel("Ventana:")
        lbl_win.setStyleSheet("color: #8A99B5; font-size: 11px;")
        toolbar.addWidget(lbl_win)

        self.combo_window = QComboBox()
        self.combo_window.addItems(["15 s", "30 s", "60 s", "2 min", "5 min", "Todo"])
        self.combo_window.setCurrentText("60 s")
        self.combo_window.setFixedWidth(75)
        self.combo_window.currentTextChanged.connect(self._on_window_changed)
        toolbar.addWidget(self.combo_window)

        # Action Buttons
        self.btn_pause = QPushButton("⏸ Pausa")
        self.btn_pause.setFixedHeight(26)
        self.btn_pause.setStyleSheet("padding: 2px 8px; font-size: 11px;")
        self.btn_pause.clicked.connect(self._toggle_pause)
        toolbar.addWidget(self.btn_pause)

        self.btn_autorange = QPushButton("⊡ Escala")
        self.btn_autorange.setFixedHeight(26)
        self.btn_autorange.setStyleSheet("padding: 2px 8px; font-size: 11px;")
        self.btn_autorange.clicked.connect(self._auto_range_all)
        toolbar.addWidget(self.btn_autorange)

        self.btn_clear = QPushButton("🗑 Limpiar")
        self.btn_clear.setFixedHeight(26)
        self.btn_clear.setStyleSheet("padding: 2px 8px; font-size: 11px;")
        self.btn_clear.clicked.connect(self.clear_plots)
        toolbar.addWidget(self.btn_clear)

        layout.addLayout(toolbar)

        # ==========================================
        # INDEPENDENT SUBPLOTS (NO DUAL OVERLAY AXIS)
        # ==========================================
        self.plots_layout = QVBoxLayout()
        self.plots_layout.setContentsMargins(0, 0, 0, 0)
        self.plots_layout.setSpacing(4)

        # 1. Voltage Subplot (V)
        self.plot_v = pg.PlotWidget(axisItems={'bottom': TimeAxis(orientation='bottom')})
        self.plot_v.showGrid(x=True, y=True, alpha=0.18)
        self.plot_v.setLabel('left', 'Tensión', units='V', color=COLOR_VOLTAGE)
        self.plot_v.plotItem.vb.setLimits(minYRange=0.5)
        self.plot_v.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)
        self.curve_v = self.plot_v.plot(pen=pg.mkPen(color=COLOR_VOLTAGE, width=2.0), name="Tensión [V]")
        self.plots_layout.addWidget(self.plot_v, stretch=1)

        # 2. Current Subplot (I) - Synchronized with V
        self.plot_i = pg.PlotWidget(axisItems={'bottom': TimeAxis(orientation='bottom')})
        self.plot_i.showGrid(x=True, y=True, alpha=0.18)
        self.plot_i.setLabel('left', 'Corriente', units='A', color=COLOR_CURRENT)
        self.plot_i.plotItem.vb.setLimits(minYRange=0.2)
        self.plot_i.setXLink(self.plot_v)
        self.plot_i.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)
        self.curve_i = self.plot_i.plot(pen=pg.mkPen(color=COLOR_CURRENT, width=2.0), name="Corriente [A]")
        self.plots_layout.addWidget(self.plot_i, stretch=1)

        # 3. Power Subplot (P) - Synchronized with V (Hidden by default in 2-plot mode)
        self.plot_p = pg.PlotWidget(axisItems={'bottom': TimeAxis(orientation='bottom')})
        self.plot_p.showGrid(x=True, y=True, alpha=0.18)
        self.plot_p.setLabel('left', 'Potencia', units='W', color=COLOR_POWER)
        self.plot_p.plotItem.vb.setLimits(minYRange=2.0)
        self.plot_p.setXLink(self.plot_v)
        self.plot_p.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)
        self.curve_p = self.plot_p.plot(pen=pg.mkPen(color=COLOR_POWER, width=2.0), name="Potencia [W]")
        self.plot_p.setVisible(False)
        self.plots_layout.addWidget(self.plot_p, stretch=0)

        # 4. Temperature Subplot (T) - Synchronized with V (Hidden by default in 2-plot mode)
        self.plot_t = pg.PlotWidget(axisItems={'bottom': TimeAxis(orientation='bottom')})
        self.plot_t.showGrid(x=True, y=True, alpha=0.18)
        self.plot_t.setLabel('left', 'Temperatura', units='°C', color=COLOR_TEMPERATURE)
        self.plot_t.plotItem.vb.setLimits(minYRange=5.0)
        self.plot_t.setXLink(self.plot_v)
        self.plot_t.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)
        self.curve_t = self.plot_t.plot(pen=pg.mkPen(color=COLOR_TEMPERATURE, width=2.0), name="Temperatura [°C]")
        self.plot_t.setVisible(False)
        self.plots_layout.addWidget(self.plot_t, stretch=0)

        # Force identical left axis width across all plots to guarantee pixel-perfect vertical alignment
        AXIS_LABEL_WIDTH = 68
        for p in (self.plot_v, self.plot_i, self.plot_p, self.plot_t):
            p.getAxis('left').setWidth(AXIS_LABEL_WIDTH)
            # Sin tiempo negativo al alejar con la rueda o arrastrar
            p.plotItem.vb.setLimits(xMin=0.0)
            # Zoom o arrastre horizontal del usuario: dejar de seguir al último punto
            p.plotItem.vb.sigRangeChangedManually.connect(self._on_manual_range)
        # V, I y P no son negativas: piso en 0 (el offset de calibración puede dar
        # -0,00x A con la salida apagada, que queda pegado al borde)
        for p in (self.plot_v, self.plot_i, self.plot_p):
            p.plotItem.vb.setLimits(yMin=0.0)
        self.follow_x = True

        layout.addLayout(self.plots_layout, stretch=1)

        # Configure initial axis labels and stretches (Default: 2 subplots)
        self._update_time_labels()

    def _update_visibility(self):
        """Updates individual plot curve and subplot visibility directly from checkboxes."""
        channels = [
            (self.chk_v, self.plot_v, self.curve_v, self.v_buffer, 0),
            (self.chk_i, self.plot_i, self.curve_i, self.i_buffer, 1),
            (self.chk_p, self.plot_p, self.curve_p, self.p_buffer, 2),
            (self.chk_t, self.plot_t, self.curve_t, self.t_buffer, 3),
        ]

        t_list = list(self.time_buffer)
        for chk, plot, curve, buf, idx in channels:
            is_active = chk.isChecked()
            curve.setVisible(is_active)
            plot.setVisible(is_active)
            self.plots_layout.setStretch(idx, 1 if is_active else 0)
            if is_active and t_list:
                curve.setData(t_list, list(buf))

        self._update_time_labels()
        self._auto_range_all()

    def _update_time_labels(self):
        """Sets the horizontal time label on the bottom-most visible subplot."""
        all_plots = [
            (self.plot_v, not self.plot_v.isHidden()),
            (self.plot_i, not self.plot_i.isHidden()),
            (self.plot_p, not self.plot_p.isHidden()),
            (self.plot_t, not self.plot_t.isHidden()),
        ]
        visible_plots = [p for p, vis in all_plots if vis]
        for p, vis in all_plots:
            if not vis:
                continue
            is_bottom = (p == visible_plots[-1]) if visible_plots else False
            if is_bottom:
                p.setLabel('bottom', 'Tiempo transcurrido [m:ss]', color='#8A99B5')
                p.showAxis('bottom', True)
            else:
                p.setLabel('bottom', '')
                p.showAxis('bottom', True)

    def _toggle_pause(self):
        self.is_paused = not self.is_paused
        self.btn_pause.setText("▶ Sigue" if self.is_paused else "⏸ Pausa")

    def _on_window_changed(self, text: str):
        mapping = {
            "15 s": 15.0,
            "30 s": 30.0,
            "60 s": 60.0,
            "2 min": 120.0,
            "5 min": 300.0,
            "Todo": 0.0
        }
        self.history_seconds = mapping.get(text, 60.0)
        self._auto_range_all()

    def _on_manual_range(self, mask):
        if mask[0] and self.follow_x:
            self.follow_x = False
            self.btn_autorange.setText("⊡ Escala (seguir)")

    def _auto_range_all(self):
        self.follow_x = True
        self.btn_autorange.setText("⊡ Escala")
        for plot in (self.plot_v, self.plot_i, self.plot_p, self.plot_t):
            if not plot.isHidden():
                plot.enableAutoRange()

    @pyqtSlot(dict)
    def add_telemetry_point(self, data: dict):
        """Adds a new data point from the communication thread."""
        if self.is_paused:
            return

        t_rel = data.get('timestamp', time.time()) - self.start_timestamp
        v = data.get('voltage', 0.0)
        i = data.get('current', 0.0)
        p = data.get('power', 0.0)
        temp = data.get('temp', 25.0)

        self.time_buffer.append(t_rel)
        self.v_buffer.append(v)
        self.i_buffer.append(i)
        self.p_buffer.append(p)
        self.t_buffer.append(temp)

        # Update curves
        t_list = list(self.time_buffer)
        if self.chk_v.isChecked():
            self.curve_v.setData(t_list, list(self.v_buffer))
        if self.chk_i.isChecked():
            self.curve_i.setData(t_list, list(self.i_buffer))
        if self.chk_p.isChecked():
            self.curve_p.setData(t_list, list(self.p_buffer))
        if self.chk_t.isChecked():
            self.curve_t.setData(t_list, list(self.t_buffer))

        # Scroll X-axis synchronously via plot_v linked view
        if t_list and self.history_seconds > 0 and self.follow_x:
            latest_t = t_list[-1]
            min_t = max(0.0, latest_t - self.history_seconds)
            self.plot_v.setXRange(min_t, max(latest_t, min_t + 1.0), padding=0)

    def clear_plots(self):
        """Clears memory buffers and resets plot curves."""
        self.time_buffer.clear()
        self.v_buffer.clear()
        self.i_buffer.clear()
        self.p_buffer.clear()
        self.t_buffer.clear()
        self.start_timestamp = time.time()

        self.curve_v.setData([], [])
        self.curve_i.setData([], [])
        self.curve_p.setData([], [])
        self.curve_t.setData([], [])

    def set_theme(self, is_dark: bool = True):
        """Dynamically applies dark/light theme to plots."""
        bg = '#121520' if is_dark else '#F8FAFC'
        fg = '#8A99B5' if is_dark else '#475569'
        for plot in (self.plot_v, self.plot_i, self.plot_p, self.plot_t):
            plot.setBackground(bg)
            plot.getAxis('bottom').setTextPen(fg)
            plot.getAxis('left').setTextPen(fg)

    def get_data_history(self):
        """Returns tuple of all recorded telemetry for CSV export."""
        return (
            list(self.time_buffer),
            list(self.v_buffer),
            list(self.i_buffer),
            list(self.p_buffer),
            list(self.t_buffer)
        )
