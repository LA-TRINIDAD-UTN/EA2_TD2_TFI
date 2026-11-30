#!/usr/bin/env bash
# ==============================================================================
# La Trinidad - Carga Electrónica Programable (STM32 SCPI)
# Desinstalador de la Aplicación de Escritorio
# ==============================================================================

set -e

COLOR_RESET="\033[0m"
COLOR_TITLE="\033[1;36m"
COLOR_SUCCESS="\033[1;32m"
COLOR_INFO="\033[1;34m"

echo -e "${COLOR_TITLE}"
echo "Desinstalando acceso de escritorio de La Trinidad..."
echo -e "${COLOR_RESET}"

# 1. Eliminar acceso de aplicaciones
rm -f "${HOME}/.local/share/applications/latrinidad-carga.desktop"
echo "  • Acceso del menú de aplicaciones eliminado."

# 2. Eliminar acceso directo del escritorio si existe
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
if [ -n "${DESKTOP_DIR}" ] && [ -f "${DESKTOP_DIR}/latrinidad-carga.desktop" ]; then
    rm -f "${DESKTOP_DIR}/latrinidad-carga.desktop"
    echo "  • Acceso del escritorio eliminado."
fi

# 3. Eliminar iconos instalados
rm -f "${HOME}/.local/share/icons/hicolor/256x256/apps/latrinidad-carga.png"
rm -f "${HOME}/.local/share/icons/hicolor/scalable/apps/latrinidad-carga.svg"
rm -f "${HOME}/.local/share/pixmaps/latrinidad-carga.png"
echo "  • Iconos del sistema eliminados."

# 4. Eliminar symlink de comando
rm -f "${HOME}/.local/bin/latrinidad"
echo "  • Enlace en ~/.local/bin/latrinidad eliminado."

# 5. Actualizar base de datos de escritorio
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${HOME}/.local/share/applications" 2>/dev/null || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "${HOME}/.local/share/icons/hicolor" 2>/dev/null || true
fi

echo ""
echo -e "${COLOR_SUCCESS}✔ Accesos directos e iconos desinstalados correctamente.${COLOR_RESET}"
echo "Nota: El código del proyecto y su entorno virtual en 'interfaz/.venv' se conservaron intactos."
