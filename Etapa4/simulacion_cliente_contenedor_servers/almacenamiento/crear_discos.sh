#!/bin/bash
# Crea los discos de la isla 4, uno por servidor de productos.
# Cada disco tiene una bodega de 50 productos y 4 categorias, distintas
# entre servidores (asi el intermediario sabe a quien preguntar):
#   disco 1 (fs1): bodega-1 con postres, caramelos, snacks, chocolates
#   disco 2 (fs2): bodega-2 con reposteria, bebidas, pan, frutas
#
# Por defecto usa los programas y deja los discos en esta carpeta. Para usarlo desde
# el makefile de la raiz (bin/ y datos/):  BIN=/ruta/bin OUT=/ruta/datos ./crear_discos.sh

set -e
cd "$(dirname "$0")"
BIN="${BIN:-.}"
OUT="${OUT:-.}"
mkdir -p "$OUT"

"$BIN/mkfs" "$OUT/fs1.dat.ci0123" 4 1
"$BIN/agregar_bodega" "$OUT/fs1.dat.ci0123" bodegas/bodega-1.txt

"$BIN/mkfs" "$OUT/fs2.dat.ci0123" 4 2
"$BIN/agregar_bodega" "$OUT/fs2.dat.ci0123" bodegas/bodega-2.txt
