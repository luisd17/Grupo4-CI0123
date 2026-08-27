#!/bin/bash
#
# pruebas.sh - Casos de prueba del cliente TicAmazon
# CI-0123 Proyecto integrador - Grupo 2, Equipo 4
#
# Uso:  ./pruebas.sh
# Deja el detalle de cada caso en resultados.txt
#
# Los casos van en dos grupos: primero las consultas que deben funcionar,
# despues el manejo de errores, que es donde la asignacion pone el enfasis.


CLIENTE=./Client
SALIDA=resultados.txt

numero=0
pasaron=0
fallaron=0

# -v / --detalle : muestra tambien los productos en pantalla.
# Sin la bandera solo se ve el intercambio; el detalle queda en resultados.txt
detallado=0
if [ "$1" = "-v" ] || [ "$1" = "--detalle" ]; then
    detallado=1
fi

if [ ! -x "$CLIENTE" ]; then
    echo "No se encuentra $CLIENTE. Compile primero:"
    echo "  g++ -std=c++17 -o Client Client.cc Socket.cc VSocket.cc SSLSocket.cc -lssl -lcrypto"
    exit 1
fi






# ----- encabezado del archivo de evidencia -----
{
    echo "################################################################"
    echo "  CASOS DE PRUEBA - CLIENTE TICAMAZON"
    echo "  CI-0123 Proyecto integrador - Grupo 2, Equipo 4"
    echo "  Servidor: os.ecci.ucr.ac.cr        Fecha: $( date '+%Y-%m-%d %H:%M' )"
    echo "################################################################"
    echo
} > "$SALIDA"





# grupo <titulo>   -> separa los casos por tipo, en pantalla y en el archivo
grupo() {
    echo
    echo "  $1"
    echo "  ------------------------------------------------------------------"
    printf "   %-2s  %-7s %-32s %s\n" "#" "" "CASO" "ENTRADA"
    {
        echo
        echo "=================================================================="
        echo "  $1"
        echo "=================================================================="
        echo
    } >> "$SALIDA"
}


# probar <descripcion> <entrada> <esperado>
probar() {


    desc="$1"; entrada="$2"; esperado="$3"
    numero=$(( numero + 1 ))

    salida=$( printf '%s\nsalir\n' "$entrada" | $CLIENTE 2>/dev/null )

    # Se recorta el banner de arranque y el prompt: en la evidencia solo
    # interesa el intercambio, desde la peticion en adelante.
    limpia=$( echo "$salida" | sed -n '/\[Cliente/,$p' | sed 's/^> *//' | grep -v '^=== Fin ===$' )

    if echo "$salida" | grep -q "$esperado"; then
        veredicto="PASA"
        pasaron=$(( pasaron + 1 ))
    else
        veredicto="FALLA"
        fallaron=$(( fallaron + 1 ))
    fi




    printf "   %-2s  %-7s %-32s %s\n" "$numero" "$veredicto" "$desc" "$entrada"


    # Se muestra lo que realmente respondio el cliente, no solo el veredicto.
    # Sin -v se filtran las lineas de producto (empiezan con "  - ").
    if [ "$detallado" -eq 1 ]; then
        echo "$limpia" | sed 's/^/          /'
    else
        echo "$limpia" | grep -E '^\[|^  \(' | sed 's/^/          /'
    fi
    echo

    {
        echo "------------------------------------------------------------------"
        echo " CASO $numero - $desc"
        echo "------------------------------------------------------------------"
        echo "   Entrada  : $entrada"
        echo "   Esperado : la respuesta contiene \"$esperado\""
        echo "   Veredicto: $veredicto"
        echo
        echo "   Salida del cliente:"
        echo "$limpia" | sed 's/^/      /'
        echo
    } >> "$SALIDA"
}





# ==================================================================
echo "=================================================================="
echo "  Casos de prueba - Cliente TicAmazon - Equipo 4"
echo "=================================================================="


grupo "CONSULTAS CORRECTAS"
probar "Categoria del equipo"        "Isla 4"                    "PROD_LIST [0-9]"
probar "Categoria con productos"     "Alimentos y bebidas"       "PROD_LIST [0-9]"
probar "Respuesta grande, 14 items"  "Salud y belleza"           "PROD_LIST [0-9]"
probar "Conexion cifrada con SSL"    "Isla 4"                    "SSL/HTTPS"

grupo "MANEJO DE ERRORES"
probar "Categoria valida pero vacia" "Maquinaria"                "PROD_LIST_EMPT"
probar "Tildes y espacios en la URL" "Hogar y decoración"        "PROD_LIST_EMPT"
probar "Categoria inexistente"       "Cafeteria"                 "PROD_LIST_EMPT"
probar "Producto que no existe"      "PRODUCTO xyz"              "PROD_NOT_AVAIL"
probar "Servidor no responde"        "FALLA"                     "ERR_COMM Servidor"

# ----- resumen -----
echo
echo "=================================================================="
printf "   Total: %s      Pasaron: %s      Fallaron: %s\n" "$numero" "$pasaron" "$fallaron"
echo "   Detalle de cada caso en: $SALIDA"
echo "=================================================================="

{
    echo
    echo "=================================================================="
    echo "  RESUMEN"
    echo "=================================================================="
    echo "   Total de casos : $numero"
    echo "   Pasaron        : $pasaron"
    echo "   Fallaron       : $fallaron"
    echo
} >> "$SALIDA"

[ "$fallaron" -eq 0 ]
