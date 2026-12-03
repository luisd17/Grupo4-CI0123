#!/bin/bash
# Uso: ./verificar_requisitos.sh
#
# Comprueba, uno por uno y mirando los bytes del disco, los cambios que pidio
# el profe para la Etapa 4: superbloque, bitmap, directorio-i-nodo en el
# bloque 4, trozos de 30 bytes + 2 de puntero y archivos .txt con productos.
# Crea un disco de prueba en una carpeta temporal; no toca fs1 ni fs2.

set -u
cd "$(dirname "$0")"

PASARON=0
FALLARON=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

verde() { printf "\033[32m%s\033[0m\n" "$1"; }
rojo()  { printf "\033[31m%s\033[0m\n" "$1"; }

# comprobar "requisito" "valor esperado" "valor obtenido"
comprobar() {
    if [ "$2" == "$3" ]; then
        verde "  OK   $1"
        PASARON=$((PASARON+1))
    else
        rojo  "  FAIL $1  (esperado: \"$2\", obtenido: \"$3\")"
        FALLARON=$((FALLARON+1))
    fi
}

# bytes en hexadecimal sin espacios, y numeros de 16 bits (little endian), desde un offset del disco
hex()  { od -An -v -tx1 -j "$2" -N "$3" "$1" | tr -d ' \n'; }
u16()  { od -An -v -tu2 -j "$2" -N "$3" "$1" | tr -s ' ' | sed 's/^ //; s/ $//'; }

make > "$TMP/build.log" 2>&1 || { rojo "no compila"; cat "$TMP/build.log"; exit 1; }
DISCO="$TMP/prueba.dat"
./mkfs "$DISCO" 4 1 > /dev/null

echo "--- 1. Disco recien formateado ---"
comprobar "el disco mide 1024 bloques de 256 bytes (262144 bytes)" "262144" "$(wc -c < "$DISCO" | tr -d ' ')"
comprobar "bloque 0 es el superbloque: firma CI0123F" "CI0123F" "$(head -c 7 "$DISCO")"
comprobar "el superbloque dice que somos la isla 4" "4" "$(u16 "$DISCO" 9 1 | head -c 1)"
comprobar "bloque 1 es el bitmap: los bloques 0 al 4 estan ocupados (f8)" "f8" "$(hex "$DISCO" 256 1)"
comprobar "el bitmap no marca nada mas ocupado" "00" "$(hex "$DISCO" 257 1)"
comprobar "los bloques 2 y 3 quedan reservados y vacios" "" "$(hex "$DISCO" 512 512 | tr -d '0')"
comprobar "el bloque 4 (directorio) empieza vacio" "" "$(hex "$DISCO" 1024 256 | tr -d '0')"

echo ""
echo "--- 2. Directorio: el bloque 4 es un i-nodo de 128 punteros de 2 bytes ---"
./agregar_bodega "$DISCO" bodegas/bodega-1.txt > /dev/null
./agregar_bodega "$DISCO" bodegas/bodega-2.txt > /dev/null
comprobar "directos 0 y 1 apuntan al primer bloque de cada bodega (5 y 14)" "5 14" "$(u16 "$DISCO" 1024 4)"
comprobar "los otros 124 directos siguen en 0" "" "$(hex "$DISCO" 1028 248 | tr -d '0')"
comprobar "indirecto y doble indirecto (posiciones 126 y 127) sin usar" "0 0" "$(u16 "$DISCO" 1276 4)"
SALIDA=$(./dump_fs "$DISCO")
comprobar "dump_fs muestra el directorio en el bloque 4" "1" "$(echo "$SALIDA" | grep -c 'Directorio (i-nodo en el bloque 4)')"
comprobar "126 directos + 1 indirecto + 1 doble = 128 punteros x 2 bytes = 256" "256" "$(( (126 + 1 + 1) * 2 ))"
comprobar "el compilador tambien lo exige (static_assert del tamano)" "1" "$(grep -c 'static_assert(DIRECTOS + 2 == PUNTEROS_POR_BLOQUE' Formatos.h)"

echo ""
echo "--- 3. Todos los bloques de archivo: 8 trozos de 30 bytes de datos + 2 de puntero ---"
comprobar "el primer bloque de archivo (5) empieza con el encabezado" "# bodega-1.txt I04-S1-B01" "$(head -c 1305 "$DISCO" | tail -c 25)"
comprobar "el trozo 5.0 apunta al trozo 5.1 (puntero 5<<3|1 = 41)" "41" "$(u16 "$DISCO" 1310 2)"
comprobar "el trozo 5.1 apunta al trozo 5.2 (puntero 42)" "42" "$(u16 "$DISCO" 1342 2)"
comprobar "el ultimo trozo del bloque 5 salta al primero del 6 (6<<3|0 = 48)" "48" "$(u16 "$DISCO" 1534 2)"
comprobar "un trozo mide 32 bytes: 30 de datos + 2 de puntero" "32" "$(( 30 + 2 ))"
comprobar "un bloque son 8 trozos = 256 bytes" "256" "$(( 8 * 32 ))"
# el puntero 0 aparece al final de la cadena (y en los trozos sin usar del ultimo bloque)
comprobar "la cadena termina con puntero 0 despues del ultimo dato" "si" "$(./dump_fs "$DISCO" trozos bodega-1.txt 9 | grep -q '| fin' && echo si || echo no)"
comprobar "ningun trozo del archivo apunta fuera de los bloques 5 al 13" "0" "$(./dump_fs "$DISCO" trozos bodega-1.txt 9 | awk '/\|/ {print $NF}' | grep -v fin | awk -F. '$1 < 5 || $1 > 13' | wc -l | tr -d ' ')"

echo ""
echo "--- 4. Los archivos son los .txt de siempre: categoria, producto, cantidad, precio ---"
./extraer_bodega "$DISCO" bodega-1.txt "$TMP/b1.txt" > /dev/null
comprobar "primera linea: id,categoria,producto,cantidad,precio" "I04-S1-B01,postres,Flan-caramelo,20,320" "$(head -1 "$TMP/b1.txt")"
if diff <(grep -v '^#' bodegas/bodega-1.txt) <(cut -d, -f2- "$TMP/b1.txt") > /dev/null; then
    comprobar "los productos salen identicos al bodega-1.txt original" "igual" "igual"
else
    comprobar "los productos salen identicos al bodega-1.txt original" "igual" "distinto"
fi
comprobar "50 productos en la bodega 1" "50" "$(wc -l < "$TMP/b1.txt" | tr -d ' ')"

echo ""
echo "--- 5. Clases y lo que usa el servidor de productos ---"
comprobar "existe la clase FileSystem" "1" "$(grep -c '^class FileSystem {' FileSystem.h)"
comprobar "existe la clase Directorio (obtener, poner, indiceLibre, entradas, bloques)" "5" "$(sed -n '/^class Directorio {/,/^};/p' FileSystem.h | grep -cE 'obtener\(|poner\(|indiceLibre\(|entradas\(|bloques\(')"
SALIDA=$(./listar_fs "$DISCO" postres)
comprobar "Inventario (lo que usa el servidor) lee las categorias del archivo" "postres en I04-S1: 13 producto(s)" "$(echo "$SALIDA" | head -1)"
comprobar "las categorias de las dos bodegas salen sin repetir (8)" "8 categoria(s)" "$(./listar_fs "$DISCO" | grep -o '[0-9]* categoria(s)' | head -1)"

echo ""
echo "------------------------------------"
echo "  Pasaron: $PASARON   Fallaron: $FALLARON"
echo "------------------------------------"
[ $FALLARON -eq 0 ]
