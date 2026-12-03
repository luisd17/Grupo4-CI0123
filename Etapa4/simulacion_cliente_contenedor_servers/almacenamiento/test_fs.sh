#!/bin/bash
# Uso: ./test_fs.sh
#
# compila las herramientas, crea los dos discos y prueba el sistema de
# archivos: ids, listados, extraer/agregar, borrar, errores, disco lleno,
# archivos grandes (cadenas de cientos de bloques) y un directorio con mas de
# 126 bodegas, que usa el puntero indirecto.

set -u
cd "$(dirname "$0")"

PASARON=0
FALLARON=0
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

verde() { printf "\033[32m%s\033[0m\n" "$1"; }
rojo()  { printf "\033[31m%s\033[0m\n" "$1"; }

verificar() {
    # verifica "nombre del caso" "texto que debe aparecer" "$salida"
    local nombre="$1" esperado="$2" salida="$3"
    if echo "$salida" | grep -qF -- "$esperado"; then
        verde "  OK   $nombre"
        PASARON=$((PASARON+1))
    else
        rojo  "  FAIL $nombre  (no se encontro: \"$esperado\")"
        echo "$salida" | head -5 | sed 's/^/         /'
        FALLARON=$((FALLARON+1))
    fi
}

libres() { ./dump_fs "$1" | grep -o "libres [0-9]*" | head -1 | cut -d' ' -f2; }

echo "--- 1. Compilando ---"
make clean > /dev/null
if ! make > "$TMP/build.log" 2>&1; then
    rojo "FALLO LA COMPILACION"; cat "$TMP/build.log"; exit 1
fi
grep -qi warning "$TMP/build.log" && { rojo "hay warnings:"; grep -i warning "$TMP/build.log"; }
verde "compilo"

echo ""
echo "--- 2. Discos de la isla 4 ---"
rm -f fs1.dat.ci0123 fs2.dat.ci0123
SALIDA=$(./crear_discos.sh 2>&1)
verificar "bodega-1 entra al disco 1 con id I04-S1-B01" "bodega I04-S1-B01 (50 productos)" "$SALIDA"
verificar "bodega-2 entra al disco 2 con id I04-S2-B01" "bodega I04-S2-B01 (50 productos)" "$SALIDA"

SALIDA=$(./listar_fs fs1.dat.ci0123)
verificar "disco 1: 1 bodega, 4 categorias, 50 productos" "1 bodega(s), 4 categoria(s), 50 producto(s)" "$SALIDA"
SALIDA=$(./listar_fs fs2.dat.ci0123)
verificar "disco 2: 1 bodega, 4 categorias, 50 productos" "1 bodega(s), 4 categoria(s), 50 producto(s)" "$SALIDA"

SALIDA=$(./listar_fs fs1.dat.ci0123 POSTRES)
verificar "extraer una categoria (sin importar mayusculas)" "POSTRES en I04-S1: 13 producto(s)" "$SALIDA"

SALIDA=$(./dump_fs fs1.dat.ci0123 bloque 0)
verificar "el superbloque tiene la firma CI0123F" "|CI0123F" "$SALIDA"

echo ""
echo "--- 3. Extraer y volver a agregar con programas independientes ---"
./extraer_bodega fs1.dat.ci0123 bodega-1.txt "$TMP/b1.txt" > /dev/null
./mkfs "$TMP/otro.dat" 4 3 > /dev/null
SALIDA=$(./agregar_bodega "$TMP/otro.dat" "$TMP/b1.txt" 2>&1)
verificar "la bodega extraida entra en otro disco con id nuevo" "bodega I04-S3-B01" "$SALIDA"
./extraer_bodega "$TMP/otro.dat" b1.txt "$TMP/b1-otra.txt" > /dev/null
if diff <(cut -d, -f2- "$TMP/b1.txt") <(cut -d, -f2- "$TMP/b1-otra.txt") > /dev/null; then
    verificar "el contenido sale igual (solo cambia el id)" "igual" "igual"
else
    verificar "el contenido sale igual (solo cambia el id)" "igual" "distinto"
fi

ANTES=$(libres "$TMP/otro.dat")
./mkfs "$TMP/vacio.dat" 4 3 > /dev/null
VACIO=$(libres "$TMP/vacio.dat")
SALIDA=$(./borrar_bodega "$TMP/otro.dat" b1.txt)
DESPUES=$(libres "$TMP/otro.dat")
verificar "borrar devuelve todos los bloques ($ANTES -> $DESPUES de $VACIO)" "$VACIO" "$DESPUES"

echo ""
echo "--- 4. Errores ---"
SALIDA=$(timeout 5 ./listar_fs no-existe.dat 2>&1); CODIGO=$?
verificar "disco inexistente: error claro, sin colgarse" "no existe" "$SALIDA (codigo $CODIGO)"
SALIDA=$(timeout 5 ./listar_fs bodegas/bodega-1.txt 2>&1)
verificar "archivo que no es un disco: firma incorrecta" "firma incorrecta" "$SALIDA"
SALIDA=$(./agregar_bodega fs1.dat.ci0123 bodegas/bodega-1.txt copia.txt 2>&1)
verificar "producto repetido en el disco: se rechaza" "ya existe en el disco" "$SALIDA"
printf "postres,Flan,10,300\npostres,Mal nombre,1,100\n" > "$TMP/mala.txt"
SALIDA=$(./agregar_bodega "$TMP/vacio.dat" "$TMP/mala.txt" 2>&1)
verificar "linea invalida: se rechaza indicando la linea" "linea 2: producto invalido" "$SALIDA"
SALIDA=$(./agregar_bodega fs1.dat.ci0123 bodegas/bodega-1.txt bodega-1.txt 2>&1)
verificar "nombre de bodega repetido: se rechaza" "ya hay una bodega llamada bodega-1.txt" "$SALIDA"

echo ""
echo "--- 5. Capacidad maxima (1024 bloques) ---"
for i in $(seq 1 10000); do echo "pruebas,Producto-$i,10,100"; done > "$TMP/enorme.txt"
./mkfs "$TMP/lleno.dat" 4 4 > /dev/null
ANTES=$(libres "$TMP/lleno.dat")
SALIDA=$(./agregar_bodega "$TMP/lleno.dat" "$TMP/enorme.txt" 2>&1)
verificar "bodega mas grande que el disco: disco lleno" "disco lleno" "$SALIDA"
DESPUES=$(libres "$TMP/lleno.dat")
verificar "despues del error no queda espacio perdido ($ANTES -> $DESPUES)" "$ANTES" "$DESPUES"
SALIDA=$(./listar_fs "$TMP/lleno.dat")
verificar "el disco sigue sano despues del error" "0 bodega(s)" "$SALIDA"

head -3000 "$TMP/enorme.txt" > "$TMP/grande.txt"
./mkfs "$TMP/grande.dat" 4 5 > /dev/null
INICIAL=$(libres "$TMP/grande.dat")
SALIDA=$(./agregar_bodega "$TMP/grande.dat" "$TMP/grande.txt" 2>&1)
verificar "3000 productos en una bodega (cadena de cientos de bloques)" "(3000 productos)" "$SALIDA"
SALIDA=$(./dump_fs "$TMP/grande.dat" trozos grande.txt 1)
verificar "los trozos de la bodega grande se enlazan uno con otro" "| 5.1" "$SALIDA"
SALIDA=$(./dump_fs "$TMP/grande.dat")
verificar "la cadena de la bodega grande ocupa un rango de bloques" "cadena: 5-" "$SALIDA"
SALIDA=$(./listar_fs "$TMP/grande.dat" pruebas | head -1)
verificar "se leen los 3000 de vuelta" "3000 producto(s)" "$SALIDA"
./borrar_bodega "$TMP/grande.dat" grande.txt > /dev/null
verificar "borrar la bodega grande devuelve todo ($INICIAL)" "$INICIAL" "$(libres "$TMP/grande.dat")"

echo ""
echo "--- 6. Varios procesos sobre el mismo disco (candado) ---"
./mkfs "$TMP/compartido.dat" 4 6 > /dev/null
for n in 1 2 3 4 5 6; do
    for i in $(seq 1 40); do echo "proceso,P$n-$i,5,100"; done > "$TMP/p$n.txt"
done
for n in 1 2 3 4 5 6; do ./agregar_bodega "$TMP/compartido.dat" "$TMP/p$n.txt" > /dev/null 2>&1 & done
wait
SALIDA=$(./listar_fs "$TMP/compartido.dat")
verificar "6 procesos agregando a la vez: no se pierde ninguna bodega" "6 bodega(s), 1 categoria(s), 240 producto(s)" "$SALIDA"
SALIDA=$(./dump_fs "$TMP/compartido.dat")
verificar "los ids siguen siendo unicos (B01..B06)" "siguiente id de bodega: I04-S6-B07" "$SALIDA"

echo ""
echo "--- 7. Directorio con mas de 126 bodegas (puntero indirecto) ---"
./mkfs "$TMP/muchas.dat" 4 7 > /dev/null
VACIO=$(libres "$TMP/muchas.dat")
for i in $(seq 1 130); do
    echo "pruebas,Prod-$i,5,100" > "$TMP/m$i.txt"
    ./agregar_bodega "$TMP/muchas.dat" "$TMP/m$i.txt" > /dev/null 2>&1
done
SALIDA=$(./listar_fs "$TMP/muchas.dat")
verificar "130 bodegas en un disco: ninguna se pierde" "130 bodega(s), 1 categoria(s), 130 producto(s)" "$SALIDA"
SALIDA=$(./dump_fs "$TMP/muchas.dat")
verificar "la bodega 130 esta en la posicion 129 (ya paso a los indirectos)" "129   m130.txt" "$SALIDA"
verificar "el directorio usa un bloque de punteros indirecto" "bloques: 4," "$SALIDA"
for i in $(seq 1 130); do ./borrar_bodega "$TMP/muchas.dat" "m$i.txt" > /dev/null 2>&1; done
DESPUES=$(libres "$TMP/muchas.dat")
verificar "borrar las 130 devuelve todos los bloques, tambien el indirecto ($VACIO)" "$VACIO" "$DESPUES"
SALIDA=$(./dump_fs "$TMP/muchas.dat")
verificar "el directorio vuelve a usar solo el bloque 4" "bloques: 4" "$SALIDA"

echo ""
echo "--- 8. admin_bodega: cambios con el disco ya armado ---"
./mkfs "$TMP/admin.dat" 4 8 > /dev/null
./agregar_bodega "$TMP/admin.dat" bodegas/bodega-1.txt > /dev/null
ADM="./admin_bodega $TMP/admin.dat"
SALIDA=$($ADM producto agregar bodega-1.txt snacks Papitas-nuevas 50 150 2>&1)
verificar "producto agregar: entra en una categoria que ya existe" "OK: Papitas-nuevas agregado a bodega-1.txt en snacks" "$SALIDA"
SALIDA=$($ADM producto agregar bodega-1.txt helados Helado-vainilla 20 300 2>&1)
verificar "producto agregar: una categoria nueva se crea con su primer producto" "Categoria nueva: helados" "$SALIDA"
SALIDA=$(./listar_fs "$TMP/admin.dat")
verificar "el disco ahora tiene 5 categorias y 52 productos" "1 bodega(s), 5 categoria(s), 52 producto(s)" "$SALIDA"
SALIDA=$($ADM producto agregar bodega-1.txt snacks papitas-nuevas 5 5 2>&1)
verificar "producto repetido (sin importar mayusculas): se rechaza" "ya existe en el disco" "$SALIDA"
SALIDA=$($ADM producto agregar bodega-9.txt snacks Otro 5 5 2>&1)
verificar "bodega que no existe: se rechaza" "no hay una bodega llamada bodega-9.txt" "$SALIDA"
SALIDA=$($ADM producto agregar bodega-1.txt snacks Otro 5 1.5 2>&1)
verificar "precio con punto: se rechaza (va en centavos)" "precio invalido" "$SALIDA"
SALIDA=$($ADM producto agregar bodega-1.txt snacks Otro 100000 5 2>&1)
verificar "cantidad mayor a 99999: se rechaza" "cantidad invalida" "$SALIDA"
SALIDA=$($ADM producto stock papitas-nuevas 80 2>&1)
verificar "producto stock: cambia la cantidad" "stock 50 -> 80" "$SALIDA"
SALIDA=$($ADM producto precio Papitas-nuevas 175 2>&1)
verificar "producto precio: cambia el precio" "precio 1.50 -> 1.75" "$SALIDA"
SALIDA=$(./listar_fs "$TMP/admin.dat" snacks)
verificar "el cambio quedo en el disco (80 unidades a 1.75)" "cantidad=80     precio=1.75      [I04-S8-B01]" "$SALIDA"
SALIDA=$($ADM producto quitar Helado-vainilla 2>&1)
verificar "producto quitar: avisa que la categoria se quedo sin productos" "La categoria helados ya no tiene productos" "$SALIDA"
SALIDA=$($ADM producto quitar Helado-vainilla 2>&1)
verificar "quitar un producto que ya no esta: error" "no existe el producto" "$SALIDA"
SALIDA=$($ADM categoria quitar caramelos 2>&1)
verificar "categoria quitar: quita todos sus productos" "categoria caramelos quitada (13 productos)" "$SALIDA"
SALIDA=$(./listar_fs "$TMP/admin.dat")
verificar "quedan 3 categorias y 38 productos" "1 bodega(s), 3 categoria(s), 38 producto(s)" "$SALIDA"
echo "pan,Pan-baguette,60,180" > "$TMP/extra.txt"
SALIDA=$($ADM bodega agregar "$TMP/extra.txt" 2>&1)
verificar "bodega agregar: guarda una bodega nueva" "extra.txt guardada como bodega" "$SALIDA"
SALIDA=$($ADM bodega borrar extra.txt 2>&1)
verificar "bodega borrar: la quita del disco" "bodega extra.txt borrada" "$SALIDA"

./mkfs "$TMP/paralelo.dat" 4 9 > /dev/null
./agregar_bodega "$TMP/paralelo.dat" bodegas/bodega-1.txt > /dev/null
for i in $(seq 1 15); do
    ./admin_bodega "$TMP/paralelo.dat" producto agregar bodega-1.txt snacks Par-s-$i 5 100 > /dev/null 2>&1 &
    ./admin_bodega "$TMP/paralelo.dat" producto agregar bodega-1.txt chocolates Par-c-$i 5 100 > /dev/null 2>&1 &
done
wait
SALIDA=$(./listar_fs "$TMP/paralelo.dat")
verificar "30 agregados a la vez desde procesos distintos: no se pierde ninguno" "1 bodega(s), 4 categoria(s), 80 producto(s)" "$SALIDA"

echo ""
echo "------------------------------------"
echo "  Pasaron: $PASARON   Fallaron: $FALLARON"
echo "------------------------------------"
[ $FALLARON -eq 0 ]
