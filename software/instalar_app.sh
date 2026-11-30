#!/usr/bin/env bash
# ==============================================================================
# La Trinidad - Carga Electrónica Programable (STM32 SCPI)
# Instalador de la Aplicación de Escritorio para Linux
# ==============================================================================

set -e

# Colores para la terminal
COLOR_RESET="\033[0m"
COLOR_TITLE="\033[1;36m"
COLOR_SUCCESS="\033[1;32m"
COLOR_WARN="\033[1;33m"
COLOR_ERROR="\033[1;31m"
COLOR_INFO="\033[1;34m"

echo -e "${COLOR_TITLE}"
echo "╔════════════════════════════════════════════════════════════════════════╗"
echo "║              ⚡ LA TRINIDAD — CARGA ELECTRÓNICA PROGRAMABLE             ║"
echo "║             Instalador de Aplicación de Escritorio en Linux            ║"
echo "╚════════════════════════════════════════════════════════════════════════╝"
echo -e "${COLOR_RESET}"

# 1. Resolver rutas del repositorio
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [ -f "${SCRIPT_DIR}/interfaz/main.py" ]; then
    REPO_DIR="${SCRIPT_DIR}"
    INTERFAZ_DIR="${SCRIPT_DIR}/interfaz"
elif [ -f "${SCRIPT_DIR}/main.py" ]; then
    REPO_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
    INTERFAZ_DIR="${SCRIPT_DIR}"
else
    echo -e "${COLOR_ERROR}Error: No se encontró la carpeta 'interfaz' ni 'main.py'.${COLOR_RESET}"
    exit 1
fi

echo -e "${COLOR_INFO}[1/6] Verificando dependencias del sistema...${COLOR_RESET}"

# Verificar Python 3
if ! command -v python3 >/dev/null 2>&1; then
    echo -e "${COLOR_ERROR}Error: Python 3 no está instalado en el sistema.${COLOR_RESET}"
    echo "Instalalo con: sudo apt install python3 (o el gestor de tu distro)."
    exit 1
fi

PY_VERSION=$(python3 -c 'import sys; print(f"{sys.version_info.major}.{sys.version_info.minor}")')
echo "  • Python 3 detectado: versión ${PY_VERSION}"

# Verificar si las dependencias ya están disponibles en el Python del sistema
HAVE_SYSTEM_DEPS=false
if python3 -c "import PyQt5, pyqtgraph, serial, numpy" >/dev/null 2>&1; then
    HAVE_SYSTEM_DEPS=true
    echo "  • Todas las dependencias (PyQt5, pyqtgraph, pyserial, numpy) ya están instaladas en el sistema."
fi

# 2. Configurar entorno virtual o intérprete
VENV_DIR="${INTERFAZ_DIR}/.venv"
USE_VENV=false

echo -e "${COLOR_INFO}[2/6] Preparando entorno de ejecución de Python...${COLOR_RESET}"

# Intentar crear venv si no existe o si faltan dependencias del sistema
if [ "$HAVE_SYSTEM_DEPS" = false ] || [ -d "${VENV_DIR}" ]; then
    if python3 -m venv "${VENV_DIR}" 2>/dev/null; then
        USE_VENV=true
        echo "  • Entorno virtual configurado en: ${VENV_DIR}"
    else
        rm -rf "${VENV_DIR}" 2>/dev/null || true
        if [ "$HAVE_SYSTEM_DEPS" = true ]; then
            echo "  • venv no disponible (ensurepip ausente), pero las dependencias del sistema están completas."
            echo "  • Se utilizará el intérprete de Python del sistema."
        else
            echo -e "${COLOR_ERROR}Error: Faltan dependencias de Python y no se pudo crear el entorno virtual.${COLOR_RESET}"
            echo "Para solucionarlo en Ubuntu/Debian, ejecutá:"
            echo "  sudo apt update && sudo apt install python3-venv python3-pip"
            echo "O bien instalá los paquetes del sistema:"
            echo "  sudo apt install python3-pyqt5 python3-pyqtgraph python3-serial python3-numpy"
            exit 1
        fi
    fi
else
    echo "  • Utilizando el entorno de Python del sistema."
fi

# 3. Instalar librerías de Python si usamos venv
echo -e "${COLOR_INFO}[3/6] Verificando paquetes de la aplicación...${COLOR_RESET}"
if [ "$USE_VENV" = true ] && [ -x "${VENV_DIR}/bin/pip" ]; then
    "${VENV_DIR}/bin/pip" install --quiet --upgrade pip
    if [ -f "${INTERFAZ_DIR}/requirements.txt" ]; then
        "${VENV_DIR}/bin/pip" install --quiet -r "${INTERFAZ_DIR}/requirements.txt"
        echo "  • Dependencias de requirements.txt instaladas en el entorno virtual."
    fi
else
    echo "  • Paquetes listos para ejecutar."
fi

# 4. Asegurar permisos de ejecución en lanzadores
echo -e "${COLOR_INFO}[4/6] Configurando lanzador ejecutable...${COLOR_RESET}"
LAUNCHER_SCRIPT="${INTERFAZ_DIR}/latrinidad-launcher.sh"
chmod +x "${LAUNCHER_SCRIPT}"

# Crear symlink en ~/.local/bin para ejecución directa desde consola si se desea
mkdir -p "${HOME}/.local/bin"
ln -sf "${LAUNCHER_SCRIPT}" "${HOME}/.local/bin/latrinidad"
echo "  • Enlace directo creado en: ~/.local/bin/latrinidad"

# 5. Instalar iconos en el sistema
echo -e "${COLOR_INFO}[5/6] Instalando iconos de la aplicación...${COLOR_RESET}"
ICON_DIR_256="${HOME}/.local/share/icons/hicolor/256x256/apps"
ICON_DIR_SCALABLE="${HOME}/.local/share/icons/hicolor/scalable/apps"
PIXMAPS_DIR="${HOME}/.local/share/pixmaps"

mkdir -p "${ICON_DIR_256}" "${ICON_DIR_SCALABLE}" "${PIXMAPS_DIR}"

if [ -f "${INTERFAZ_DIR}/gui/assets/icon_256.png" ]; then
    cp "${INTERFAZ_DIR}/gui/assets/icon_256.png" "${ICON_DIR_256}/latrinidad-carga.png"
    cp "${INTERFAZ_DIR}/gui/assets/icon_256.png" "${PIXMAPS_DIR}/latrinidad-carga.png"
fi

if [ -f "${INTERFAZ_DIR}/gui/assets/latrinidad-carga.svg" ]; then
    cp "${INTERFAZ_DIR}/gui/assets/latrinidad-carga.svg" "${ICON_DIR_SCALABLE}/latrinidad-carga.svg"
elif [ -f "${INTERFAZ_DIR}/gui/assets/logo_trinidad.svg" ]; then
    cp "${INTERFAZ_DIR}/gui/assets/logo_trinidad.svg" "${ICON_DIR_SCALABLE}/latrinidad-carga.svg"
fi
echo "  • Iconos instalados en el tema hicolor del usuario."

# 6. Crear archivo .desktop en ~/.local/share/applications/
echo -e "${COLOR_INFO}[6/6] Creando acceso directo (.desktop) en el menú de aplicaciones...${COLOR_RESET}"
APPS_DIR="${HOME}/.local/share/applications"
mkdir -p "${APPS_DIR}"

DESKTOP_FILE="${APPS_DIR}/latrinidad-carga.desktop"
cat > "${DESKTOP_FILE}" <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=La Trinidad - Carga Electrónica
GenericName=Carga Electrónica Programable
Comment=Control, telemetría y ensayo de baterías SCPI sobre STM32 Blue Pill
Exec=${LAUNCHER_SCRIPT}
Icon=latrinidad-carga
Terminal=false
Categories=Development;Engineering;
StartupWMClass=latrinidad-carga.desktop
Keywords=scpi;instrumental;carga;electronica;stm32;bluepill;bateria;power;
EOF

chmod +x "${DESKTOP_FILE}"

# Copiar también al Escritorio si existe la carpeta Desktop
DESKTOP_DIR=""
if command -v xdg-user-dir >/dev/null 2>&1; then
    DESKTOP_DIR="$(xdg-user-dir DESKTOP 2>/dev/null || echo "")"
fi
if [ -z "${DESKTOP_DIR}" ] || [ ! -d "${DESKTOP_DIR}" ]; then
    if [ -d "${HOME}/Desktop" ]; then
        DESKTOP_DIR="${HOME}/Desktop"
    elif [ -d "${HOME}/Escritorio" ]; then
        DESKTOP_DIR="${HOME}/Escritorio"
    fi
fi

if [ -n "${DESKTOP_DIR}" ] && [ -d "${DESKTOP_DIR}" ]; then
    cp "${DESKTOP_FILE}" "${DESKTOP_DIR}/latrinidad-carga.desktop"
    chmod +x "${DESKTOP_DIR}/latrinidad-carga.desktop"
    # En GNOME, marcar como de confianza para permitir lanzar con doble clic
    if command -v gio >/dev/null 2>&1; then
        gio set "${DESKTOP_DIR}/latrinidad-carga.desktop" metadata::trusted true 2>/dev/null || true
    fi
    echo "  • Acceso directo añadido en el Escritorio: ${DESKTOP_DIR}/latrinidad-carga.desktop"
fi

# Actualizar base de datos de escritorio y caché de iconos
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${APPS_DIR}" 2>/dev/null || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "${HOME}/.local/share/icons/hicolor" 2>/dev/null || true
fi

echo ""
echo -e "${COLOR_SUCCESS}✔ ¡Instalación completada con éxito!${COLOR_RESET}"
echo "La aplicación ya está disponible en tu menú de aplicaciones de Linux."
echo "Podés buscarla presionando la tecla Super (Windows) y escribiendo: 'La Trinidad'"
echo ""

# Verificación de permisos de puerto serie (grupo dialout / uucp)
if ! id -nG "$USER" | grep -qw -E "dialout|uucp"; then
    echo -e "${COLOR_WARN}⚠️  Aviso sobre permisos de puerto serie:${COLOR_RESET}"
    echo "   Tu usuario '$USER' aún no pertenece al grupo 'dialout'."
    echo "   Para comunicarte con la Blue Pill por USB sin usar permisos de administrador, ejecutá:"
    echo "       sudo usermod -a -G dialout $USER"
    echo "   (y luego cerrá sesión y volvé a iniciarla para que tome efecto)."
    echo ""
fi
