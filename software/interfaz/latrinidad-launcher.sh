#!/usr/bin/env bash
# ==============================================================================
# La Trinidad - Carga Electrónica Programable
# Lanzador de la aplicación de escritorio
# ==============================================================================

set -e

# Directorio del script y del proyecto
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
INTERFAZ_DIR="${SCRIPT_DIR}"

# Seleccionar intérprete de Python (entorno virtual si existe, o el del sistema)
if [ -d "${INTERFAZ_DIR}/.venv" ] && [ -x "${INTERFAZ_DIR}/.venv/bin/python3" ]; then
    PYTHON_EXEC="${INTERFAZ_DIR}/.venv/bin/python3"
elif [ -d "${INTERFAZ_DIR}/venv" ] && [ -x "${INTERFAZ_DIR}/venv/bin/python3" ]; then
    PYTHON_EXEC="${INTERFAZ_DIR}/venv/bin/python3"
else
    PYTHON_EXEC="$(command -v python3 || echo "")"
fi

if [ -z "${PYTHON_EXEC}" ]; then
    if command -v zenity >/dev/null 2>&1; then
        zenity --error --title="La Trinidad - Error" --text="No se encontró Python 3 instalado en el sistema."
    elif command -v notify-send >/dev/null 2>&1; then
        notify-send "La Trinidad - Error" "No se encontró Python 3 instalado." -i error
    fi
    echo "Error: Python 3 no encontrado." >&2
    exit 1
fi

# Forzar tema oscuro y estilo consistente en Qt/Wayland/X11
export QT_STYLE_OVERRIDE="Fusion"

cd "${INTERFAZ_DIR}"
exec "${PYTHON_EXEC}" "${INTERFAZ_DIR}/main.py" "$@"
