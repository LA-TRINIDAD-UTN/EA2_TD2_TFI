# Guía Técnica de Operación de la Interfaz de Usuario
## Carga Electrónica Programable — Proyecto La Trinidad

### 1. Resumen Funcional del Panel Principal y Conexión SCPI

La interfaz de usuario para la Carga Electrónica Programable está desarrollada sobre el entorno Python 3 y el framework gráfico PyQt5, comunicándose con la unidad de control (STM32F103C8T6) mediante comandos estandarizados según la norma IEEE 488.2 (SCPI) a través de una interfaz serie asíncrona (USART).

El panel principal organiza los controles operativos y las métricas del instrumental en una arquitectura de panel dividido:
* **Cabezal de Conectividad y Salida (`SerialPanelWidget`):** Administra la enumeración de puertos serie disponibles (`/dev/ttyUSB*`, `/dev/ttyACM*`), la selección de velocidad en baudios y el estado de la conexión mediante un hilo dedicado (`SerialWorkerThread`). Incluye el conmutador de potencia maestro (`btn_load`), encargado del despacho seguro de los comandos `OUTP:STAT ON` y `OUTP:STAT OFF`, reflejando visualmente el estado del relé de desconexión y la etapa de potencia.
* **Displays de Instrumental Digital (`DisplayCardWidget`):** Grilla permanente de cuatro tarjetas digitales de alta legibilidad dispuestas en formato $2 \times 2$ para Tensión ($V$), Corriente ($A$), Potencia ($W$) y Temperatura ($^\circ\text{C}$), equipadas con detectores de pico máximo y mínimo rearmables en tiempo real.
* **Control de Consignas y Modos de Operación (`ControlPanelWidget`):** Selector de modos estándar: Corriente Constante (CC), Resistencia Constante (CR) y Potencia Constante (CP). Cada modo gestiona un registro de consigna independiente, evitando condiciones de sobrecarga al alternar modos; en particular, el modo de Resistencia Constante inicializa con una consigna de $10.0\ \Omega$ para garantizar que la potencia disipada inicial se mantenga dentro del área de operación segura (SOA, $P \le 60.0\text{ W}$, $I \le 5.0\text{ A}$).

---

### 2. Modos de Visualización Gráfica en Tiempo Real

El subsistema gráfico (`RealtimePlotsWidget`) está implementado mediante `PyQtGraph` sobre un lienzo optimizado con buffer circular en memoria (FIFO de 3600 muestras a $10\text{ Hz}$).

* **Arquitectura de Gráficos Desacoplados:** Cada magnitud física cuenta con un widget de gráfico (`PlotWidget`) independiente, eliminando ejes secundarios superpuestos. El eje vertical $Y$ de cada gráfico posee un ancho uniforme de 68 píxeles fijos, asegurando la alineación vertical exacta de las retículas y divisiones.
* **Conmutación Dinámica de Vistas (2 a 4 Gráficos):** La visualización se gestiona dinámicamente mediante los casilleros de selección de canal ($V$, $I$, $P$, $T^\circ$), diseñados como tarjetas con bordes coloreados y fondos contrastantes:
  - **Vista Estándar (2 Gráficos):** Por defecto, se visualizan verticalmente Tensión ($V$) y Corriente ($I$).
  - **Vista Extendida (4 Gráficos o configurable):** La habilitación de los casilleros de Potencia ($P$) y Temperatura ($T^\circ$) expande automáticamente el layout vertical, distribuyendo equitativamente los factores de estiramiento (`stretch factors`).
* **Sincronización de Eje Temporal:** Todos los subplots activos se encuentran sincronizados bidireccionalmente en el eje horizontal $X$ (`setXLink`). La escala y etiqueta temporal (*"Tiempo transcurrido [s]"*) se reasignan dinámicamente al último gráfico visible inferior, garantizando un layout limpio y ordenado.

---

### 3. Procedimiento y Parámetros del Ensayo de Baterías

El módulo de ensayo de acumuladores electroquímicos (`BatteryTestDialog`) opera en una ventana modal desacoplada del flujo principal, permitiendo caracterizar la curva de descarga de celdas bajo corriente constante.

#### Parámetros de Ensayo
1. **Tensión de Corte ($V_{\text{cutoff}}$):** Umbral mínimo admisible ($0.50\text{ V}$ a $30.00\text{ V}$) para prevenir la degradación por sobredescarga del acumulador.
2. **Corriente de Descarga ($I_{\text{dis}}$):** Tasa de drenaje constante configurada ($0.050\text{ A}$ a $5.000\text{ A}$).
3. **Capacidad Nominal de Referencia ($C_{\text{nom}}$):** Valor nominal en miliamperios-hora ($\text{mAh}$) utilizado para el cálculo y seguimiento del Estado de Carga (SOC).

#### Algoritmo de Integración y Parada Automática
* **Integración Trapezoidal Numérica:** Durante la activación de la carga ($I > 0.05\text{ A}$), se integra en tiempo real la capacidad acumulada $Q$ y la energía extraída $E$:
  $$Q(t) = \int_{0}^{t} I(\tau)\, d\tau \quad [\text{Ah}]$$
  $$E(t) = \int_{0}^{t} V(\tau)\cdot I(\tau)\, d\tau \quad [\text{Wh}]$$
* **Detección de Umbral y Disparo de Seguridad:** Si la tensión medida desciende por debajo de $V_{\text{cutoff}}$ (con condición de validez $V > 0.40\text{ V}$ para discriminar desconexiones de cableado), el software emite la señal `cutoff_tripped`, ejecutando automáticamente la orden `OUTP:STAT OFF` en la carga electrónica, deteniendo el cronómetro de duración y notificando la finalización del ensayo.
* **Exportación de Registros:** Los datos temporales integrados pueden ser exportados directamente a formato CSV delimitado por comas.

---

### 4. Panel de Ajustes del Sistema y Diagnóstico

El diálogo de configuración (`SettingsDialog`) centraliza las opciones globales de comunicaciones, pruebas en banco y documentación del instrumental:

* **Conexión Serie y Modo de Operación:**
  - Permite seleccionar la velocidad de transmisión (9600 a 921600 bps; por defecto $115200\text{ bps}$, 8N1).
  - Selector de entorno de ejecución: **Hardware Real** (comunicación directa con el microcontrolador vía puerto serie) o **Simulador Físico** (modelo matemático que emula regulación de carga, masa térmica y protecciones).
* **Pruebas de Diagnóstico y Disparo de Protecciones:**
  - Emulación en banco de eventos críticos, tales como falla de ventilador (*Fan Stall*), desconexión de sensor de temperatura y verificación de corte inmediato para protección del transistor MOSFET de potencia IXTX90N25L2.
  - Comando de rearme de enclavamiento (`OUTP:PROT:CLE`).
* **Exportación y Grabación Continua (Auto-Logging):**
  - Registro continuo a intervalos configurables ($100\text{ ms}$ a $5\text{ s}$) para ensayos de estabilidad de larga duración.
* **Información Instrumental e Isotipo Institucional:**
  - Presenta las especificaciones técnicas completas de la etapa analógica y digital.
  - Incorpora centrado en la sección superior el isotipo vectorial institucional (`logo_trinidad.svg`), adaptado a la paleta visual oscura y renderizado con gráficos vectoriales escalables.
* **Diseño Visual sin Marco Nativo:**
  - Implementado mediante ventana sin marco (`Qt.FramelessWindowHint`), con paleta oscura estricta (`#0F141C`, bordes `#232738`), barra de título integrada y soporte de arrastre posicional suave.
