# Carga Electrónica Programable — Interfaz de Control (STM32 SCPI)

> **Proyecto Integrador EA2 + TD2 · UTN FRC · Ciclo 2026**  
> Interfaz gráfica de escritorio en Python (**PyQt5 + PyQtGraph + PySerial**) para control, ensayo y telemetría de la carga electrónica programable basada en **STM32F103 (Blue Pill)**.

---

## 🌟 Características Principales

1. **Arquitectura y Ergonomía de Banco de Trabajo Unificada**:
   - Visualización y control integral en una única pantalla de alta visibilidad (sin pestañas ocultas).
   - Estilo contemporáneo oscuro (*Dark Mode*) con tarjetas redondeadas, tipografía de instrumentación y acentos luminiscentes en verde neón, cian eléctrico, ámbar y púrpura.

2. **Protocolo Estándar SCPI (IEEE 488.2 + `scpi-parser`)**:
   - Comunicación sobre **USART1 a 115200 bps 8N1** (esquema petición-respuesta sincrónico).
   - Comandos estándar: `*IDN?`, `*RST`, `*CLS`, `OUTP:STAT`, `SOUR:FUNC`, `SOUR:CURR:LEV`, `MEAS:ALL?`, `OUTP:PROT:TRIP?`, `OUTP:PROT:CLE`, `SYST:REM`, `SYST:LOC`.

3. **Control de Modos y Seguridad**:
   - **Modos soportados:**
     - **CC (Corriente Constante):** 0.000 a 5.000 A (resolución 10 mA).
     - **CR (Resistencia Constante):** 1.0 a 1000.0 Ω.
     - **CP (Potencia Constante):** 0.0 a 60.0 W.
     - *(Modo CV descartado por diseño analógico).*
   - **Límites Físicos:** 30 V / 5 A / 60 W máx continuo.
   - **Botón Maestro de Potencia (`LOAD ON / LOAD OFF`):** Con confirmación visual inequívoca de seguridad en banco.

4. **Ensayo Automatizado de Baterías**:
   - Corte programable por tensión mínima (**Cut-off Voltage**) para evitar sobredescarga destructiva de celdas.
   - Medición e integración numérica en tiempo real de capacidad (**mAh / Ah**) y energía acumulada (**Wh**).
   - Estimación y barra de progreso de estado de carga restante (**SOC %**).

5. **Gráficos en Tiempo Real de Doble Eje (PyQtGraph Dual-Axis)**:
   - **Gráfico Principal:** Tensión (V, eje izquierdo naranja) y Corriente (A, eje derecho cian) sincronizados temporalmente.
   - **Gráfico Secundario:** Potencia instantánea (W, púrpura) y Temperatura del disipador (°C, coral).
   - Selector de ventana temporal (15s a 5min), pausa/reanudación y auto-escala.

6. **Ventana de Configuración y Exportación de Datos (`⚙️ Ajustes`)**:
   - **Exportación manual a CSV:** Guarda la serie temporal completa con encabezados.
   - **Auto-Logging continuo:** Registro directo a disco con intervalo configurable.
   - **Presets de Baterías:** 1-clic para Li-Ion (1S a 4S), LiFePO4 y Plomo-Ácido.
   - Configuración de polling y control remoto `SYST:REM`.
   - **Ensayo de batería:** el corte por tensión mínima lo hace la carga (`SOUR:VOLT:CUT`), así sigue
     andando si la PC se cuelga. La interfaz corta igual como respaldo si la tensión queda 1 s abajo.
   - **Calibración y límite:** lee los coeficientes de la carga (`CAL:*`), los edita, los aplica
     y los graba en su flash (con la salida apagada). También los guarda y carga como JSON. Elige
     qué hace la carga si el DUT no entrega lo pedido: seguirlo (TRACK) o cortar (TRIP).

7. **Modo Simulación / Demo Completo**:
   - Emulación de hardware virtual sin necesidad de conectar la Blue Pill física.
   - Simula respuesta de fuentes/baterías con resistencia interna, calentamiento del disipador AMD Wraith Stealth y disparo realista de protecciones.

---

## 🚀 Instalación y Ejecución

### Opción 1: Instalar como Aplicación de Escritorio en Linux (Recomendado)
Al descargar el repositorio, podés instalar la aplicación directamente en tu sistema para abrirla desde el menú de aplicaciones o con su icono en el escritorio:

```bash
# Desde la carpeta software/
./instalar_app.sh
```

El instalador:
- Verifica e instala las dependencias necesarias.
- Registra el icono de **La Trinidad** en el sistema.
- Crea el acceso directo en el menú de aplicaciones (`~/.local/share/applications/latrinidad-carga.desktop`) y en tu Escritorio.
- Crea el comando `latrinidad` en `~/.local/bin/`.

Para desinstalar los accesos directos:
```bash
./desinstalar_app.sh
```

---

### Opción 2: Ejecución Manual desde Terminal
Requisitos:
- Python 3.8+
- `PyQt5 >= 5.15.0`
- `pyqtgraph >= 0.13.0`
- `pyserial >= 3.5`
- `numpy >= 1.20.0`

Instalación manual en un entorno virtual:
```bash
cd interfaz
python3 -m venv .venv && source .venv/bin/activate
pip install -r requirements.txt
python3 main.py
```

---

## 📡 Tabla de Comandos SCPI del Firmware

| Comando SCPI | Acción / Función |
| :--- | :--- |
| `*IDN?` | Identificación: `La Trinidad,CEP,0000,<versión>+<hash> <fecha>` |
| `*RST` | Reset seguro (salida OFF, modo CC, setpoints a 0) |
| `OUTP:STAT <ON\|OFF>` | Enciende / apaga el relé de potencia y MOSFET |
| `OUTP:STAT?` | Consulta estado de salida (`1` o `0`) |
| `OUTP:PROT:TRIP?` | Consulta alarma latcheada (`NONE`, `OVP`, `OCP`, `OPP`, `OTP`, etc.) |
| `OUTP:PROT:CLE` | Rearma el instrumento tras un disparo de protección |
| `SOUR:VOLT:CUT <V>` | Corte por tensión mínima en la carga (0 apaga): V < corte 0,5 s → `VCUT`. Lo usa el ensayo de batería |
| `OUTP:LIM?` | `0`, o `1,<techo A>` si el DUT no entrega lo pedido |
| `OUTP:LIM:MODE <TRACK\|TRIP>` | Seguir al DUT limitado o cortar con `LIMIT` (no se guarda, arranca en TRACK) |
| `SOUR:FUNC <CC\|CR\|CP>` | Configura el modo de trabajo (la consigna del modo nuevo sigue a lo que pasaba, sin salto) |
| `SOUR:CURR:LEV <num>` | Fija corriente en Amperios (0.000 a 5.000 A) |
| `SOUR:RES:LEV <num>` | Fija resistencia en Ohmios (1.0 a 1000.0 Ω) |
| `SOUR:POW:LEV <num>` | Fija potencia en Watts (0.0 a 60.0 W) |
| `MEAS:ALL?` | Telemetría rápida: `<V>, <I>, <P>, <T>` |
| `CAL:VOLT\|CURR\|DAC <g>,<o>` / `CAL:TEMP <o>` | Coeficientes de calibración (en uso, sin grabar) |
| `CAL:SAVE` / `CAL:DEF` / `CAL:STAT?` | Graba en flash (salida OFF) / valores de fábrica / `FLASH\|DEFAULT,<sin grabar>` |
| `SYST:ERR?` | Consulta último código de error |
| `SYST:REM` / `SYST:LOC` | Toma / libera control remoto de perilla y botones físicos |
