#!/bin/sh
# ============================================================================
# INF-325 - Sistemas Operativos
# Trabajo práctico: MiniLS
# Archivo: ejecutar_pruebas.sh
#
# DESCRIPCIÓN Y USO EN LINUX:
#   Este script complementa a 'preparar_pruebas.sh' según lo solicitado en la
#   Sección 8 del enunciado ("El script suministrado prepara el escenario; el
#   equipo debe agregar la ejecución y comprobación de su programa").
#
#   Cómo ejecutarlo en tu máquina Linux (como usuario normal, NO root):
#       chmod +x preparar_pruebas.sh ejecutar_pruebas.sh
#       sh ejecutar_pruebas.sh
#
#   ¿Qué hace automáticamente este script?
#     1. Compila minils.c con el comando oficial del enunciado.
#     2. Ejecuta 'sh preparar_pruebas.sh' para crear el escenario de prueba.
#     3. Ejecuta y verifica automáticamente todos los casos de prueba exigidos
#        (listado básico, metadatos contra 'stat', recursividad, filtros,
#        ordenación, enlaces simbólicos/ciclos, enlaces duros, manejo de
#        errores, FIFO 'o' y entradas particulares).
#     4. Muestra el resumen de pruebas aprobadas/fallidas, restaura permisos
#        de 'sin_acceso' y limpia el directorio temporal creado.
# ============================================================================

set -u

# Colores ANSI opcionales si la salida es una terminal interactiva
if [ -t 1 ]; then
    VERDE='\033[0;32m'
    ROJO='\033[0;31m'
    AZUL='\033[0;34m'
    AMARILLO='\033[1;33m'
    RESET='\033[0m'
else
    VERDE=''
    ROJO=''
    AZUL=''
    AMARILLO=''
    RESET=''
fi

TOTAL=0
PASADAS=0
FALLADAS=0
LAB_DIR=""
TMP_ROOT=""
BIN_MINILS="$(pwd)/minils"

# Función de limpieza automática al salir (restaura chmod 700 y elimina temporales)
limpiar() {
    if [ -n "$LAB_DIR" ] && [ -d "$LAB_DIR" ]; then
        chmod 700 "$LAB_DIR/sin_acceso" 2>/dev/null || true
        rm -rf "$LAB_DIR"
    fi
    if [ -n "$TMP_ROOT" ] && [ -d "$TMP_ROOT" ]; then
        chmod -R 700 "$TMP_ROOT" 2>/dev/null || true
        rm -rf "$TMP_ROOT"
    fi
    rm -f "$TMP_OUT" "$TMP_ERR" "$FIFO_TMP"
}

TMP_OUT=$(mktemp "/tmp/minils_out.XXXXXX")
TMP_ERR=$(mktemp "/tmp/minils_err.XXXXXX")
FIFO_TMP="/tmp/minils_fifo_$$"
trap limpiar EXIT INT TERM

registrar_ok() {
    TOTAL=$((TOTAL + 1))
    PASADAS=$((PASADAS + 1))
    printf "${VERDE}[CORRECTA]${RESET} Caso %02d: %s\n" "$TOTAL" "$1"
}

registrar_fallo() {
    TOTAL=$((TOTAL + 1))
    FALLADAS=$((FALLADAS + 1))
    printf "${ROJO}[FALLO]${RESET}    Caso %02d: %s\n" "$TOTAL" "$1"
    printf "           Detalle: %s\n" "$2"
}

printf "${AZUL}======================================================================${RESET}\n"
printf "${AZUL}  MiniLS - Batería Automatizada de Compilación y Comprobación (Linux) ${RESET}\n"
printf "${AZUL}======================================================================${RESET}\n\n"

# Advertencia si se ejecuta como root (root ignora chmod 000 en sin_acceso)
if [ "$(id -u)" -eq 0 ]; then
    printf "${AMARILLO}[AVISO] Estás ejecutando como root (UID 0). En Linux, root puede leer${RESET}\n"
    printf "${AMARILLO}        directorios con permisos 000; ejecuta como usuario normal para${RESET}\n"
    printf "${AMARILLO}        evaluar la prueba de acceso denegado en 'sin_acceso'.${RESET}\n\n"
fi

# ----------------------------------------------------------------------------
# 1. Compilación estricta según Sección 6.2
# ----------------------------------------------------------------------------
printf "1) Compilando minils.c...\n"
if gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -pedantic minils.c -o minils; then
    registrar_ok "Compilación limpia con gcc -std=c11 -D_POSIX_C_SOURCE=200809L"
else
    registrar_fallo "Compilación de minils.c" "gcc devolvió código de error"
    exit 1
fi

# ----------------------------------------------------------------------------
# 2. Preparación del escenario usando el script suministrado
# ----------------------------------------------------------------------------
printf "\n2) Preparando escenario con 'sh preparar_pruebas.sh'...\n"
SCRIPT_PREP="$(pwd)/preparar_pruebas.sh"
LAB_DIR=$(sh "$SCRIPT_PREP" 2>/dev/null || true)

# Si el directorio actual está en una partición NTFS/FAT (ej. /mnt/c en WSL)
# donde chmod 000 o ln no aplican permisos POSIX reales, recreamos en /tmp (ext4/tmpfs).
if [ -z "$LAB_DIR" ] || [ ! -d "$LAB_DIR" ] || [ "$(stat -c '%a' "$LAB_DIR/sin_acceso" 2>/dev/null)" != "0" ]; then
    if [ -n "$LAB_DIR" ] && [ -d "$LAB_DIR" ]; then
        chmod 700 "$LAB_DIR/sin_acceso" 2>/dev/null || true
        rm -rf "$LAB_DIR"
    fi
    printf "   [Nota] El sistema de archivos actual no aplica chmod 000 POSIX; ejecutando escenario en /tmp...\n"
    TMP_ROOT=$(mktemp -d "/tmp/minils_suite.XXXXXX")
    cp "$BIN_MINILS" "$TMP_ROOT/minils"
    cp "$SCRIPT_PREP" "$TMP_ROOT/preparar_pruebas.sh"
    cd "$TMP_ROOT" || exit 1
    LAB_DIR=$(sh ./preparar_pruebas.sh 2>/dev/null)
fi

if [ -n "$LAB_DIR" ] && [ -d "$LAB_DIR" ]; then
    printf "   Escenario creado en: %s\n\n" "$LAB_DIR"
else
    printf "${ROJO}Error: No se pudo crear el escenario con preparar_pruebas.sh${RESET}\n" >&2
    exit 1
fi

printf "3) Ejecutando casos de prueba...\n"

# Caso 02: Opción --ayuda
./minils --ayuda >"$TMP_OUT" 2>"$TMP_ERR"
RC=$?
if [ "$RC" -eq 0 ] && grep -q -- "--recursivo" "$TMP_OUT" && [ ! -s "$TMP_ERR" ]; then
    registrar_ok "Opción --ayuda muestra uso y retorna 0"
else
    registrar_fallo "Opción --ayuda" "Código=$RC o salida inesperada"
fi

# Caso 03: Listado básico inmediato (incluye ocultos y espacios; omite . y ..)
# En preparar_pruebas.sh existen 13 entradas inmediatas: 3 dir + 6 reg + 4 sym = 13
./minils "$LAB_DIR" >"$TMP_OUT" 2>"$TMP_ERR"
RC=$?
if [ "$RC" -eq 0 ] \
   && grep -q "$LAB_DIR/.oculto" "$TMP_OUT" \
   && grep -q "$LAB_DIR/nombre con espacios.txt" "$TMP_OUT" \
   && ! grep -q "$LAB_DIR/\.\$" "$TMP_OUT" \
   && ! grep -q "$LAB_DIR/\.\.\$" "$TMP_OUT" \
   && ! grep -q "sub/nota.txt" "$TMP_OUT" \
   && grep -q "Entradas mostradas: 13" "$TMP_OUT"; then
    registrar_ok "Listado básico: incluye ocultos y espacios, omite '.' y '..', 13 entradas inmediatas"
else
    registrar_fallo "Listado básico" "Código=$RC o conteo distinto de 13 entradas"
fi

# Caso 04: Verificación de metadatos contra 'stat' nativo de Linux
STAT_ESP=$(stat -c '%u %g %i %h %s' "$LAB_DIR/pequeno.txt")
./minils "$LAB_DIR/pequeno.txt" >"$TMP_OUT" 2>"$TMP_ERR"
RC=$?
LINEA_OBT=$(awk '$1=="f" {print $3, $4, $5, $6, $7}' "$TMP_OUT")
PERM_OBT=$(awk '$1=="f" {print $2}' "$TMP_OUT")
PERM_ESP=$(stat -c '%A' "$LAB_DIR/pequeno.txt" | cut -c2-10)
if [ "$RC" -eq 0 ] && [ "$LINEA_OBT" = "$STAT_ESP" ] && [ "$PERM_OBT" = "$PERM_ESP" ]; then
    registrar_ok "Metadatos (permisos, UID, GID, i-nodo, enlaces, bytes) coinciden con 'stat'"
else
    registrar_fallo "Metadatos contra stat" "Esperado='$PERM_ESP $STAT_ESP', Obtenido='$PERM_OBT $LINEA_OBT'"
fi

# Caso 05: Recursividad y manejo de directorio inaccesible (sin_acceso)
# 13 entradas inmediatas + 1 en sub/nota.txt = 14 entradas mostradas (sin_acceso falla por permisos)
./minils --recursivo "$LAB_DIR" >"$TMP_OUT" 2>"$TMP_ERR"
RC=$?
if [ "$(id -u)" -ne 0 ]; then
    if [ "$RC" -ne 0 ] \
       && [ -s "$TMP_ERR" ] \
       && grep -q "sin_acceso" "$TMP_ERR" \
       && grep -q "$LAB_DIR/sub/nota.txt" "$TMP_OUT" \
       && grep -q "Entradas mostradas: 14" "$TMP_OUT"; then
        registrar_ok "Recursividad y error en 'sin_acceso': muestra sub/nota.txt (14 entradas), diagnostica en stderr y retorna != 0"
    else
        registrar_fallo "Recursividad con sin_acceso" "Código=$RC, stderr o conteo inesperado"
    fi
else
    if grep -q "$LAB_DIR/sub/nota.txt" "$TMP_OUT"; then
        registrar_ok "Recursividad (ejecutado como root): encuentra sub/nota.txt"
    else
        registrar_fallo "Recursividad" "No apareció sub/nota.txt"
    fi
fi

# Caso 06: Filtros combinados (--tipo f --min-tamano 1024)
./minils --tipo f --min-tamano 1024 "$LAB_DIR" >"$TMP_OUT" 2>"$TMP_ERR"
RC=$?
if [ "$RC" -eq 0 ] \
   && grep -q "$LAB_DIR/grande.bin" "$TMP_OUT" \
   && grep -q "Entradas mostradas: 1" "$TMP_OUT" \
   && grep -q "Bytes de archivos regulares: 4096" "$TMP_OUT"; then
    registrar_ok "Filtros combinados (--tipo f --min-tamano 1024): filtra exactamente grande.bin"
else
    registrar_fallo "Filtros combinados" "Código=$RC o resumen incorrecto"
fi

# Caso 07: Recursividad combinada con filtro --tipo f (debe descender a sub aunque sub sea 'd')
./minils --recursivo --tipo f "$LAB_DIR/sub" >"$TMP_OUT" 2>"$TMP_ERR"
RC=$?
if [ "$RC" -eq 0 ] \
   && grep -q "$LAB_DIR/sub/nota.txt" "$TMP_OUT" \
   && grep -q "Entradas mostradas: 1" "$TMP_OUT"; then
    registrar_ok "Filtro --tipo f no impide descenso recursivo a subdirectorios reales"
else
    registrar_fallo "Recursividad + --tipo f en sub" "Código=$RC o no halló sub/nota.txt"
fi

# Caso 08: Orden ascendente por nombre (strcmp / LC_ALL=C)
./minils --orden nombre "$LAB_DIR" >"$TMP_OUT" 2>"$TMP_ERR"
RUTAS_NOM=$(awk 'NR>1 && NF==0 {exit} NR>1 {sub(/^.*:[0-9][0-9] /, ""); sub(/ -> .*$/, ""); print}' "$TMP_OUT")
ORDENADAS_NOM=$(printf '%s\n' "$RUTAS_NOM" | LC_ALL=C sort)
if [ "$RUTAS_NOM" = "$ORDENADAS_NOM" ]; then
    registrar_ok "Orden por nombre (--orden nombre): rutas en orden lexicográfico strcmp exacto"
else
    registrar_fallo "Orden por nombre" "El orden obtenido no coincide con LC_ALL=C sort"
fi

# Caso 09: Orden descendente por tamaño con desempate por ruta ascendente
./minils --tipo f --orden tamano "$LAB_DIR" >"$TMP_OUT" 2>"$TMP_ERR"
RC=$?
PRIMERO_TAM=$(awk '$1=="f" {sub(/^.*[0-9][0-9]:[0-9][0-9]:[0-9][0-9] /, ""); print; exit}' "$TMP_OUT")
ULTIMO_TAM=$(awk '$1=="f" {sub(/^.*[0-9][0-9]:[0-9][0-9]:[0-9][0-9] /, ""); linea=$0} END {print linea}' "$TMP_OUT")
POS_COPIA=$(awk '$1=="f" && $0 ~ /\/copia_dura\.txt$/ {print NR}' "$TMP_OUT")
POS_PEQ=$(awk '$1=="f" && $0 ~ /\/pequeno\.txt$/ {print NR}' "$TMP_OUT")
if [ "$RC" -eq 0 ] \
   && [ "$PRIMERO_TAM" = "$LAB_DIR/grande.bin" ] \
   && [ "$ULTIMO_TAM" = "$LAB_DIR/vacio.txt" ] \
   && [ "$POS_COPIA" -lt "$POS_PEQ" ]; then
    registrar_ok "Orden por tamaño (--orden tamano): descendente y desempate ascendente (copia_dura antes que pequeno)"
else
    registrar_fallo "Orden por tamaño" "Primero=$PRIMERO_TAM, Último=$ULTIMO_TAM, pos=$POS_COPIA/$POS_PEQ"
fi

# Caso 10: Enlaces simbólicos (enlace.txt, roto, ciclo, dir_enlazado) y ausencia de ciclos
./minils --tipo l "$LAB_DIR" >"$TMP_OUT" 2>"$TMP_ERR"
RC=$?
DUP_SUB=$(./minils --recursivo "$LAB_DIR" 2>/dev/null | grep -c "nota.txt" || true)
if [ "$RC" -eq 0 ] \
   && grep -q "$LAB_DIR/enlace.txt -> pequeno.txt" "$TMP_OUT" \
   && grep -q "$LAB_DIR/roto -> no_existe" "$TMP_OUT" \
   && grep -q "$LAB_DIR/ciclo -> \." "$TMP_OUT" \
   && grep -q "$LAB_DIR/dir_enlazado -> sub" "$TMP_OUT" \
   && grep -q "Enlaces simbolicos: 4" "$TMP_OUT" \
   && [ "$DUP_SUB" -eq 1 ]; then
    registrar_ok "Enlaces simbólicos: muestra destinos con readlink, sin ciclos ni duplicados en recursión"
else
    registrar_fallo "Enlaces simbólicos" "Código=$RC o duplicados=$DUP_SUB"
fi

# Caso 11: Ruta inicial que apunta directamente a un enlace simbólico a directorio
./minils "$LAB_DIR/dir_enlazado" >"$TMP_OUT" 2>"$TMP_ERR"
RC=$?
if [ "$RC" -eq 0 ] \
   && grep -q "$LAB_DIR/dir_enlazado -> sub" "$TMP_OUT" \
   && grep -q "Entradas mostradas: 1" "$TMP_OUT" \
   && grep -q "Enlaces simbolicos: 1" "$TMP_OUT"; then
    registrar_ok "Ruta inicial enlace simbólico: inspecciona el propio enlace sin seguir su destino"
else
    registrar_fallo "Ruta inicial enlace simbólico" "Código=$RC o siguió el destino"
fi

# Caso 12: Enlaces duros (pequeno.txt y copia_dura.txt comparten i-nodo y cuentan doble en resumen)
./minils "$LAB_DIR" >"$TMP_OUT" 2>"$TMP_ERR"
INO_PEQ=$(awk '$0 ~ /\/pequeno\.txt$/ {print $5}' "$TMP_OUT")
NLINK_PEQ=$(awk '$0 ~ /\/pequeno\.txt$/ {print $6}' "$TMP_OUT")
INO_COP=$(awk '$0 ~ /\/copia_dura\.txt$/ {print $5}' "$TMP_OUT")
NLINK_COP=$(awk '$0 ~ /\/copia_dura\.txt$/ {print $6}' "$TMP_OUT")
# Bytes regulares en raíz: grande(4096)+pequeno(7)+copia_dura(7)+.oculto(6)+espacios(8)+vacio(0) = 4124
if [ "$INO_PEQ" = "$INO_COP" ] && [ "$NLINK_PEQ" = "2" ] && [ "$NLINK_COP" = "2" ] \
   && grep -q "Bytes de archivos regulares: 4124" "$TMP_OUT"; then
    registrar_ok "Enlaces duros: mismo i-nodo, contador 2 y ambos contabilizados en resumen (4124 bytes)"
else
    registrar_fallo "Enlaces duros" "Inodos=$INO_PEQ/$INO_COP, enlaces=$NLINK_PEQ/$NLINK_COP"
fi

# Caso 13: Entradas particulares (directorio vacío, archivo con espacios, sin coincidencias y tipo 'o')
rm -f "$FIFO_TMP"
mkfifo "$FIFO_TMP"
./minils "$LAB_DIR/vacio_dir" >"$TMP_OUT" 2>"$TMP_ERR"
RC_VACIO=$?
VACIO_OK=$(grep -c "Entradas mostradas: 0" "$TMP_OUT" || true)

./minils --min-tamano 9999999 "$LAB_DIR" >"$TMP_OUT" 2>"$TMP_ERR"
RC_SIN=$?
SIN_OK=$(grep -c "Entradas mostradas: 0" "$TMP_OUT" || true)

./minils "$LAB_DIR/nombre con espacios.txt" >"$TMP_OUT" 2>"$TMP_ERR"
RC_ESP=$?
ESP_OK=$(grep -c "Bytes de archivos regulares: 8" "$TMP_OUT" || true)

./minils "$FIFO_TMP" >"$TMP_OUT" 2>"$TMP_ERR"
RC_FIFO=$?
FIFO_OK=$(grep -c "Otros:              1" "$TMP_OUT" || true)

if [ "$RC_VACIO" -eq 0 ] && [ "$VACIO_OK" -eq 1 ] \
   && [ "$RC_SIN" -eq 0 ] && [ "$SIN_OK" -eq 1 ] \
   && [ "$RC_ESP" -eq 0 ] && [ "$ESP_OK" -eq 1 ] \
   && [ "$RC_FIFO" -eq 0 ] && [ "$FIFO_OK" -eq 1 ]; then
    registrar_ok "Entradas particulares: dir vacío, sin coincidencias, nombre con espacios y FIFO ('o')"
else
    registrar_fallo "Entradas particulares" "vacio=$RC_VACIO, sin=$RC_SIN, esp=$RC_ESP, fifo=$RC_FIFO"
fi

# Caso 14: Rechazo de opciones desconocidas, tamaños inválidos y rutas inexistentes
./minils --opcion-falsa "$LAB_DIR" >/dev/null 2>"$TMP_ERR"; RC1=$?
./minils --min-tamano -10 "$LAB_DIR" >/dev/null 2>"$TMP_ERR"; RC2=$?
./minils --min-tamano 12abc "$LAB_DIR" >/dev/null 2>"$TMP_ERR"; RC3=$?
./minils --tipo x "$LAB_DIR" >/dev/null 2>"$TMP_ERR"; RC4=$?
./minils "$LAB_DIR/no_existe_jamás" >/dev/null 2>"$TMP_ERR"; RC5=$?

if [ "$RC1" -ne 0 ] && [ "$RC2" -ne 0 ] && [ "$RC3" -ne 0 ] && [ "$RC4" -ne 0 ] && [ "$RC5" -ne 0 ] && [ -s "$TMP_ERR" ]; then
    registrar_ok "Validación de errores: rechaza opciones desconocidas, tamaños negativos/inválidos y rutas inexistentes"
else
    registrar_fallo "Validación de argumentos inválidos" "Códigos: $RC1, $RC2, $RC3, $RC4, $RC5"
fi

printf "\n${AZUL}======================================================================${RESET}\n"
printf "Resultado final: ${VERDE}%d aprobadas${RESET}, ${ROJO}%d falladas${RESET} (Total: %d)\n" "$PASADAS" "$FALLADAS" "$TOTAL"
printf "${AZUL}======================================================================${RESET}\n"

if [ "$FALLADAS" -ne 0 ]; then
    exit 1
fi
exit 0
