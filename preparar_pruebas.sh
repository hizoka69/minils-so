#!/bin/sh
# Crea una carpeta unica dentro del directorio actual de ejecucion.
# No modifica archivos preexistentes.
set -eu
LAB_DIR=$(mktemp -d "./minils_pruebas.XXXXXX")
mkdir "$LAB_DIR/sub" "$LAB_DIR/sin_acceso" "$LAB_DIR/vacio_dir"
: > "$LAB_DIR/vacio.txt"
printf 'Linux!\n' > "$LAB_DIR/pequeno.txt"
printf 'oculto' > "$LAB_DIR/.oculto"
printf 'espacios' > "$LAB_DIR/nombre con espacios.txt"
printf 'archivo interior\n' > "$LAB_DIR/sub/nota.txt"
printf 'contenido privado\n' > "$LAB_DIR/sin_acceso/privado.txt"
dd if=/dev/zero of="$LAB_DIR/grande.bin" bs=4096 count=1 2>/dev/null
ln "$LAB_DIR/pequeno.txt" "$LAB_DIR/copia_dura.txt"
ln -s pequeno.txt "$LAB_DIR/enlace.txt"
ln -s no_existe "$LAB_DIR/roto"
ln -s . "$LAB_DIR/ciclo"
ln -s sub "$LAB_DIR/dir_enlazado"
chmod 000 "$LAB_DIR/sin_acceso"
printf '%s\n' "$LAB_DIR"
printf 'Directorio creado. Ejecute las pruebas como usuario normal.\n' >&2
printf 'Para recuperar acceso al finalizar: chmod 700 "%s/sin_acceso"\n' "$LAB_DIR" >&2
