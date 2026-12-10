"""
Pestaña de Ajustes: calibración guardada en la carga y qué hacer con un DUT que
no entrega lo pedido (firmware 0.5).

La calibración vive en la última página de flash de la carga. Desde acá se lee,
se edita, se aplica (vale en el acto, se pierde al reiniciar) y se graba
(CAL:SAVE, sólo con la salida apagada). También se puede guardar y cargar como
archivo JSON, por ejemplo para pasar los coeficientes de una calibración hecha
con el multímetro.
"""

import json
from datetime import datetime
from PyQt5.QtWidgets import (
    QScrollArea, QFrame, QWidget, QVBoxLayout, QHBoxLayout, QGridLayout, QLabel, QPushButton,
    QDoubleSpinBox, QGroupBox, QRadioButton, QButtonGroup, QFileDialog, QMessageBox
)
from PyQt5.QtCore import pyqtSignal, QSettings

from comms.protocol import ScpiProtocol

GROUP_STYLE = """
    QGroupBox {
        color: %s;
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
"""

# (clave, nombre, unidad del offset, rango del offset en CAL_RANGES)
ROWS = (
    ("volt", "Tensión medida", "V", "volt_offset"),
    ("curr", "Corriente medida", "A", "curr_offset"),
    ("dac", "Consigna de corriente (DAC)", "A", "dac_offset"),
    ("temp", "Temperatura (LM35)", "°C", "temp_offset"),
)


class CalibrationTab(QWidget):
    send_command = pyqtSignal(str)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.spins = {}             # clave -> (spin_ganancia | None, spin_offset)
        self._pending_action = None  # 'apply' | 'save' mientras se espera el SYST:ERR?
        self.settings = QSettings("LaTrinidad", "interfaz")
        self._build()

    # ------------------------------------------------------------------ UI
    def _build(self):
        # El contenido va en un área con scroll: si no entra en el diálogo, Qt
        # aplastaba las casillas en vez de achicar otra cosa
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.NoFrame)
        scroll.setStyleSheet("QScrollArea { background: transparent; }")
        body = QWidget()
        body.setStyleSheet("background: transparent;")
        scroll.setWidget(body)
        outer.addWidget(scroll)

        layout = QVBoxLayout(body)
        layout.setContentsMargins(16, 10, 16, 10)
        layout.setSpacing(8)

        # --- DUT que no entrega lo pedido ---
        lim_box = QGroupBox("DUT QUE NO ENTREGA LO PEDIDO")
        lim_box.setStyleSheet(GROUP_STYLE % "#F59E0B")
        lim_layout = QVBoxLayout(lim_box)
        self.rb_track = QRadioButton("Seguir (TRACK): la carga le toma al DUT su máximo sin hacerlo colapsar")
        self.rb_trip = QRadioButton("Cortar (TRIP): consigna a cero, salida apagada y protección LIMIT")
        for rb in (self.rb_track, self.rb_trip):
            rb.setStyleSheet("color: #CBD5E1; font-weight: 700; font-size: 11px;")
            lim_layout.addWidget(rb)
        self.lim_group = QButtonGroup(self)
        self.lim_group.addButton(self.rb_track)
        self.lim_group.addButton(self.rb_trip)
        if self.settings.value("lim_mode", "TRACK") == "TRIP":
            self.rb_trip.setChecked(True)
        else:
            self.rb_track.setChecked(True)
        self.rb_track.toggled.connect(self._on_lim_mode_changed)
        lbl = QLabel("Se aplica en el acto. La carga arranca siempre en TRACK: la interfaz lo recuerda "
                     "y lo vuelve a mandar al conectar.")
        lbl.setWordWrap(True)
        lbl.setStyleSheet("color: #8A99B5; font-size: 10px; padding-left: 20px;")
        lim_layout.addWidget(lbl)
        layout.addWidget(lim_box)

        # --- Calibración ---
        cal_box = QGroupBox("CALIBRACIÓN GUARDADA EN LA CARGA")
        cal_box.setStyleSheet(GROUP_STYLE % "#38BDF8")
        cal_layout = QVBoxLayout(cal_box)

        self.lbl_state = QLabel("Estado: sin leer")
        self.lbl_state.setStyleSheet("color: #E2E8F0; font-weight: 700; font-size: 11px;")
        cal_layout.addWidget(self.lbl_state)

        grid = QGridLayout()
        grid.setHorizontalSpacing(12)
        grid.setVerticalSpacing(6)
        grid.setColumnStretch(0, 1)
        for col, text in enumerate(("", "Ganancia", "Offset")):
            h = QLabel(text)
            h.setStyleSheet("color: #8A99B5; font-weight: 800; font-size: 10px;")
            grid.addWidget(h, 0, col)
        r = ScpiProtocol.CAL_RANGES
        for row, (key, name, unit, off_key) in enumerate(ROWS, start=1):
            lbl_name = QLabel(name)
            lbl_name.setStyleSheet("color: #CBD5E1; font-size: 11px;")
            grid.addWidget(lbl_name, row, 0)
            gain = None
            if key != "temp":
                gain = self._spin(*r["gain"], 1.0, "")
                grid.addWidget(gain, row, 1)
            off = self._spin(*r[off_key], 0.0, f" {unit}")
            grid.addWidget(off, row, 2)
            self.spins[key] = (gain, off)
        cal_layout.addLayout(grid)

        lbl_help = QLabel("corregido = crudo × ganancia + offset. \"Aplicar\" se pierde al reiniciar la "
                          "carga, \"Grabar\" lo deja en su flash (con la salida apagada).")
        lbl_help.setWordWrap(True)
        lbl_help.setStyleSheet("color: #8A99B5; font-size: 10px;")
        cal_layout.addWidget(lbl_help)

        row1 = QHBoxLayout()
        for text, slot, bold in (("Leer", self._read_clicked, True),
                                 ("Aplicar", self._apply, True),
                                 ("Grabar en flash", self._save_flash, True),
                                 ("De fábrica", self._defaults, False),
                                 ("Abrir archivo…", self._load_file, False),
                                 ("Guardar archivo…", self._save_file, False)):
            b = QPushButton(text)
            b.setStyleSheet("padding: 5px 8px; font-size: 11px;" + (" font-weight: 700;" if bold else ""))
            b.clicked.connect(slot)
            row1.addWidget(b)
        cal_layout.addLayout(row1)

        self.lbl_result = QLabel("")
        self.lbl_result.setWordWrap(True)
        self.lbl_result.setStyleSheet("color: #8A99B5; font-size: 11px;")
        cal_layout.addWidget(self.lbl_result)

        layout.addWidget(cal_box)
        layout.addStretch()

    @staticmethod
    def _spin(lo, hi, value, suffix):
        s = QDoubleSpinBox()
        s.setDecimals(6)
        s.setRange(lo, hi)
        s.setSingleStep(0.0001)
        s.setValue(value)
        s.setSuffix(suffix)
        s.setMinimumWidth(150)
        s.setMinimumHeight(32)
        return s

    # ------------------------------------------------------------ valores
    def _values(self, key):
        gain, off = self.spins[key]
        return (off.value(),) if gain is None else (gain.value(), off.value())

    def _set_values(self, key, vals):
        gain, off = self.spins[key]
        if gain is None:
            off.setValue(vals[0])
        elif len(vals) >= 2:
            gain.setValue(vals[0])
            off.setValue(vals[1])

    # ------------------------------------------------------------ acciones
    def read_from_load(self):
        for _key, cmd, _n in ScpiProtocol.CAL_CHANNELS:
            self.send_command.emit(cmd + "?\n")
        self.send_command.emit(ScpiProtocol.CMD_CAL_STATE_QUERY)
        self.send_command.emit(ScpiProtocol.CMD_LIM_MODE_QUERY)

    def _read_clicked(self):
        self._reading = True
        self.lbl_result.setText("Leyendo…")
        self.read_from_load()

    def _apply(self):
        errs = []
        for key, _cmd, _n in ScpiProtocol.CAL_CHANNELS:
            errs += ScpiProtocol.cal_range_errors(key, self._values(key))
        if errs:
            QMessageBox.warning(self, "Fuera de rango", "\n".join(errs))
            return
        for key, _cmd, _n in ScpiProtocol.CAL_CHANNELS:
            self.send_command.emit(ScpiProtocol.format_set_cal(key, self._values(key)))
        self._pending_action = "apply"
        self.send_command.emit(ScpiProtocol.CMD_SYST_ERR)
        self.send_command.emit(ScpiProtocol.CMD_CAL_STATE_QUERY)
        self.lbl_result.setText("Aplicando…")

    def _save_flash(self):
        ok = QMessageBox.question(
            self, "Grabar calibración",
            "Se graban en la flash de la carga los coeficientes que está usando ahora (los últimos "
            "aplicados). La salida tiene que estar apagada.\n\n¿Grabar?")
        if ok != QMessageBox.Yes:
            return
        self._pending_action = "save"
        self.send_command.emit(ScpiProtocol.CMD_CAL_SAVE)
        self.send_command.emit(ScpiProtocol.CMD_SYST_ERR)
        self.send_command.emit(ScpiProtocol.CMD_CAL_STATE_QUERY)
        self.lbl_result.setText("Grabando…")

    def _defaults(self):
        self.send_command.emit(ScpiProtocol.CMD_CAL_DEFAULT)
        self.read_from_load()
        self.lbl_result.setText("Valores de fábrica aplicados (sin grabar).")

    def _load_file(self):
        path, _ = QFileDialog.getOpenFileName(self, "Cargar calibración", "", "Calibración (*.json)")
        if not path:
            return
        try:
            with open(path) as f:
                data = json.load(f)
            for key, _cmd, n in ScpiProtocol.CAL_CHANNELS:
                vals = data[key]
                if len(vals) != n:
                    raise ValueError(f"'{key}' tiene que tener {n} valores")
                self._set_values(key, [float(v) for v in vals])
        except (OSError, KeyError, ValueError, TypeError) as e:
            QMessageBox.warning(self, "Archivo inválido", f"No se pudo leer {path}:\n{e}")
            return
        self.lbl_result.setText("Archivo cargado en la tabla. Falta Aplicar y, si sirve, Grabar.")

    def _save_file(self):
        path, _ = QFileDialog.getSaveFileName(
            self, "Guardar calibración", f"calibracion_{datetime.now():%Y-%m-%d}.json",
            "Calibración (*.json)")
        if not path:
            return
        data = {key: list(self._values(key)) for key, _c, _n in ScpiProtocol.CAL_CHANNELS}
        data["fecha"] = datetime.now().isoformat(timespec="seconds")
        with open(path, "w") as f:
            json.dump(data, f, indent=2)
        self.lbl_result.setText(f"Guardado en {path}")

    def _on_lim_mode_changed(self):
        mode = "TRACK" if self.rb_track.isChecked() else "TRIP"
        self.settings.setValue("lim_mode", mode)
        self.send_command.emit(ScpiProtocol.format_set_lim_mode(mode))

    # ------------------------------------------------- respuestas de la carga
    def on_calib_data(self, data: dict):
        for key, _cmd, _n in ScpiProtocol.CAL_CHANNELS:
            if key in data:
                self._set_values(key, data[key])
        if "state" in data:
            origen = "flash de la carga" if data["state"] == "FLASH" else "valores de fábrica"
            cambios = "con cambios sin grabar" if data["dirty"] else "sin cambios sin grabar"
            self.lbl_state.setText(f"Estado: {origen}, {cambios}")
            if getattr(self, "_reading", False):
                self._reading = False
                self.lbl_result.setText(f"Leído de la carga a las {datetime.now():%H:%M:%S}.")
        if "last_error" in data and self._pending_action:
            code, msg = data["last_error"]
            accion, self._pending_action = self._pending_action, None
            if code == 0:
                self.lbl_result.setText("Aplicado." if accion == "apply" else "Grabado en la flash de la carga.")
            elif code == -200 and accion == "save":
                self.lbl_result.setText("No se grabó: la salida tiene que estar apagada.")
            else:
                self.lbl_result.setText(f"La carga respondió {code}: {msg}")

    def on_status(self, data: dict):
        if "lim_mode" in data and data["lim_mode"] in ScpiProtocol.LIM_MODES:
            rb = self.rb_trip if data["lim_mode"] == "TRIP" else self.rb_track
            if not rb.isChecked():
                for r in (self.rb_track, self.rb_trip):
                    r.blockSignals(True)
                rb.setChecked(True)
                for r in (self.rb_track, self.rb_trip):
                    r.blockSignals(False)
