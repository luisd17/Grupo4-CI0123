set -u
cd "$(dirname "$0")/.."
#pruebas de la etapa 4 en una sola PC: codigos HTTP, propagacion, bitacora del servidor y agente remoto
export PREFIJO_BROADCAST=127.
mkdir -p datos
if [ ! -f datos/bodega.dat ]; then
    ./bin/mkfs datos/bodega.dat 4 1 > /dev/null
    ./bin/agregar_bodega datos/bodega.dat pruebas/bodegas_prueba/bodega-1.txt Bodega1 > /dev/null
    ./bin/agregar_bodega datos/bodega.dat pruebas/bodegas_prueba/bodega-2.txt Bodega2 > /dev/null
fi
rm -f datos/bitacora.log datos/bitacora_SERV_*.log
PASARON=0; FALLARON=0
verde() { printf "\033[32m%s\033[0m\n" "$1"; }
rojo()  { printf "\033[31m%s\033[0m\n" "$1"; }
chequear() { if echo "$3" | grep -qF -- "$2"; then verde "  OK   $1"; PASARON=$((PASARON+1)); else rojo "  FAIL $1 (no se encontro \"$2\")"; FALLARON=$((FALLARON+1)); fi; }
http() { curl -sk -o /dev/null -w '%{http_code}' -X POST https://127.0.0.1:8080/mensaje -d "$1"; }
cli() { printf "$1" | ./bin/cliente 127.0.0.1 8080 2>&1; }
limpiar() { pkill -f bin/intermediario; pkill -f bin/servidor_productos; pkill -f bin/agente; }
limpiar 2>/dev/null; sleep 1

echo "1. Levantando intermediario y servidor"
./bin/intermediario 8080 8081 - 127.0.0.1 127.255.255.255 > datos/e4_int.log 2>&1 &
sleep 1
./bin/servidor_productos 9000 datos/bodega.dat auto - 127.0.0.1 127.255.255.255 > datos/e4_srv.log 2>&1 &
sleep 4
CAT=$(./bin/cliente 127.0.0.1 8080 <<< $'10\nsalir' 2>&1 | grep -o '11/[^ ]*' | head -1 | cut -d/ -f2 | cut -d, -f1)
PROD=$(printf "20 $CAT\nsalir\n" | ./bin/cliente 127.0.0.1 8080 2>&1 | grep -o '22/[0-9]*/[^ ]*' | head -1 | cut -d/ -f3 | cut -d';' -f1 | cut -d, -f1)
echo "   categoria=$CAT producto=$PROD"

echo "2. Codigos HTTP"
chequear "producto que existe -> 200" "200" "$(http "CLI_04|INT_04/30/$PROD/1")"
chequear "producto inexistente -> 404" "404" "$(http "CLI_04|INT_04/30/NoExisteEste/1")"
chequear "mas unidades de las que hay -> 409" "409" "$(http "CLI_04|INT_04/30/$PROD/999")"
chequear "mensaje invalido -> 400" "400" "$(http "CLI_04|INT_04/30/$PROD/abc")"
chequear "categoria sin productos -> 404" "404" "$(http "CLI_04|INT_04/20/categoriaInexistente")"
chequear "carrito vacio -> 409" "409" "$(http "CLI_09|INT_04/40/0")"

echo "3. Propagacion de cambios a las otras islas"
chequear "el registro del servidor se notifico con un 60" "registrado" "$(grep 'cambio en la isla' datos/bitacora.log)"

echo "4. Bitacora del servidor de productos"
chequear "archivo datos/bitacora_SERV_00.log" "ARRANQUE" "$(cat datos/bitacora_SERV_00.log 2>/dev/null)"
chequear "el servidor anota las consultas" "CONSULTA" "$(cat datos/bitacora_SERV_00.log 2>/dev/null)"
chequear "cliente: bitacora 5 SERV_00 (87 por el intermediario)" "Bitacora" "$(cli 'bitacora 5 SERV_00\nsalir\n')"

echo "4b. Bodega desconectada de golpe (kill -9, sin baja)"
pkill -9 -f bin/servidor_productos; sleep 1
chequear "30 sin comunicacion con las bodegas -> 502" "502" "$(http "CLI_04|INT_04/30/$PROD/1")"
chequear "categoria de la bodega caida -> 503" "503" "$(http "CLI_04|INT_04/20/$CAT")"

echo "5. Agente remoto"
cat > datos/agente_test.conf <<EOC
clave=prueba
intermediario=./bin/intermediario 8080 8081 - 127.0.0.1 127.255.255.255
servidor=./bin/servidor_productos 9000 datos/bodega.dat auto - 127.0.0.1 127.255.255.255
EOC
./bin/agente 9199 datos/agente_test.conf 127.0.0.1 > datos/e4_agente.log 2>&1 &
sleep 1
ADM() { printf "agente 127.0.0.1 9199 prueba\n$1\nsalir\n" | ./bin/cliente 127.0.0.1 8080 2>&1; }
chequear "estado: servidor apagado" "servidor: apagado" "$(ADM 'estado servidor')"
chequear "iniciar servidor" "servidor iniciado" "$(ADM 'iniciar servidor')"
sleep 6
chequear "el servidor se registro solo otra vez" "200" "$(http "CLI_04|INT_04/20/$CAT")"
chequear "estado: servidor corriendo" "servidor: corriendo" "$(ADM 'estado servidor')"
chequear "reiniciar servidor" "reiniciado" "$(ADM 'reiniciar servidor')"
chequear "apagar servidor" "servidor apagado" "$(ADM 'apagar servidor')"
chequear "clave incorrecta" "rechazo la orden" "$(printf 'agente 127.0.0.1 9199 mala\nestado\nsalir\n' | ./bin/cliente 127.0.0.1 8080 2>&1)"
chequear "apagar intermediario" "intermediario apagado" "$(ADM 'apagar intermediario')"
sleep 1
chequear "sin intermediario el cliente no conecta" "no se pudo hablar" "$(cli '10\nsalir\n')"
chequear "iniciar intermediario" "intermediario iniciado" "$(ADM 'iniciar intermediario')"
chequear "estado: los dos corriendo" "intermediario: corriendo" "$(ADM 'estado')"
limpiar 2>/dev/null
echo ""; echo "Pasaron: $PASARON   Fallaron: $FALLARON"
