set -u
cd "$(dirname "$0")/.." #el script vive en pruebas/, todo corre desde la carpeta principal
mkdir -p datos certificados

#si no hay certificado se crea uno (el intermediario y el servidor de productos lo necesitan)
if [ ! -f certificados/ci0123.pem ]; then
    openssl req -x509 -newkey rsa:2048 -keyout certificados/key.pem -out certificados/cert.pem -days 365 -nodes -subj "/C=CR/O=UCR/CN=ci0123" > /dev/null 2>&1
    cat certificados/key.pem certificados/cert.pem > certificados/ci0123.pem
fi

IP_PUBLICA="${1:-}"
PUERTO_CLIENTE=8080
PUERTO_SP=9000
PUERTO_SP_B=9001
PUERTO_REGISTRO=8081
if [ -n "$IP_PUBLICA" ]; then
    HOST_CLIENTE="$IP_PUBLICA" #el cliente entra por la red publica
    IP_PRIVADA="127.0.0.1" #el servidor de productos solo por la red interna
else
    HOST_CLIENTE="127.0.0.1"
    IP_PRIVADA=""
fi

PASARON=0
FALLARON=0
verde() { printf "\033[32m%s\033[0m\n" "$1"; }
rojo()  { printf "\033[31m%s\033[0m\n" "$1"; }

chequear() {
    local nombre="$1" esperado="$2" salida="$3"
    if echo "$salida" | grep -qF -- "$esperado"; then
        verde "  OK   $nombre"; PASARON=$((PASARON+1))
    else
        rojo  "  FAIL $nombre  (no se encontro: \"$esperado\")"; FALLARON=$((FALLARON+1))
    fi
}

echo "1. Compilando "
make clean > /dev/null
if ! make > datos/build.log 2>&1; then
    rojo "FALLO LA COMPILACION -- revisa datos/build.log"; cat datos/build.log; exit 1
fi
verde "compilo sin errores"
grep -qi "warning" datos/build.log && echo "  (hay warnings, revisa datos/build.log)"

echo ""
echo "2. datos/bodega.dat (Bodega1 + Bodega2)"
rm -f datos/bodega.dat
./bin/mkfs datos/bodega.dat 4 1 > /dev/null
./bin/agregar_bodega datos/bodega.dat pruebas/bodegas_prueba/bodega-1.txt Bodega1 > /dev/null
./bin/agregar_bodega datos/bodega.dat pruebas/bodegas_prueba/bodega-2.txt Bodega2 > /dev/null
[ -f datos/bodega.dat ] && verde "datos/bodega.dat creado" || { rojo "no se creo datos/bodega.dat"; exit 1; }

echo ""
echo "3. Levantando intermediario y dos servidores de productos "
#el segundo servidor usa una copia sin Bodega1 ni Bodega2 y con una Bodega3 de snacks, que solo existe ahi
./bin/mkfs datos/bodega_b.dat 4 2 > /dev/null
./bin/agregar_bodega datos/bodega_b.dat pruebas/bodegas_prueba/bodega-3.txt Bodega3 > /dev/null

rm -f datos/bitacora.log
#"-" = no se pasa. el broadcast es el de loopback para poder probar en una sola computadora
BCAST=127.255.255.255
export PREFIJO_BROADCAST=127. #sin esto solo se acepta 172.16.123.x
if [ -n "$IP_PUBLICA" ]; then ARGS_INT="$IP_PUBLICA 127.0.0.1 $BCAST"; else ARGS_INT="- - $BCAST"; fi
IP_PRIV_SP="${IP_PRIVADA:--}"
./bin/intermediario $PUERTO_CLIENTE $PUERTO_REGISTRO $ARGS_INT > datos/intermediario.log 2>&1 &
INT_PID=$!
sleep 1
#servidor A: se le dice donde esta el intermediario. servidor B: lo busca por broadcast ("auto")
./bin/servidor_productos $PUERTO_SP datos/bodega.dat 127.0.0.1 $PUERTO_REGISTRO $IP_PRIV_SP $BCAST > datos/servidor_productos.log 2>&1 &
SP_PID=$!
./bin/servidor_productos $PUERTO_SP_B datos/bodega_b.dat auto - $IP_PRIV_SP $BCAST > datos/servidor_productos_b.log 2>&1 &
SP_B_PID=$!
sleep 3
trap 'kill -9 $SP_PID $SP_B_PID $INT_PID 2>/dev/null' EXIT
for p in "servidor_productos:$SP_PID" "servidor_productos_b:$SP_B_PID" "intermediario:$INT_PID"; do
    if ! kill -0 "${p#*:}" 2>/dev/null; then
        rojo "${p%:*} no arranco -- revisa datos/${p%:*}.log"; cat "datos/${p%:*}.log"; exit 1
    fi
done
verde "los tres procesos corriendo"
chequear "el intermediario registro al servidor A" "[Registro] SERV_00" "$(cat datos/intermediario.log)"
chequear "el intermediario registro al servidor B" "[Registro] SERV_01" "$(cat datos/intermediario.log)"
chequear "el servidor B encontro al intermediario por broadcast" "Intermediario encontrado en" "$(cat datos/servidor_productos_b.log)"
chequear "el intermediario contesto el broadcast de B" "[Descubrimiento] SERV_01" "$(cat datos/intermediario.log)"
#solo un intermediario por isla, y el broadcast tiene que ser de la isla
./bin/intermediario 8090 8091 - - $BCAST > datos/intermediario_otro.log 2>&1
chequear "un segundo intermediario en la isla no arranca" "Ya hay un intermediario en la isla" "$(cat datos/intermediario_otro.log)"
chequear "255.255.255.255 no se acepta" "ip_broadcast no permitida" "$(PREFIJO_BROADCAST= ./bin/intermediario 8090 8091 - - 255.255.255.255 2>&1)"
chequear "una broadcast fuera de 172.16.123.x no se acepta" "ip_broadcast no permitida" "$(PREFIJO_BROADCAST= ./bin/servidor_productos 9005 datos/bodega.dat auto - - 10.1.35.255 2>&1)"
#una categoria no puede estar en dos servidores de la misma isla (bodega.dat repite postres de A)
./bin/servidor_productos 9005 datos/bodega.dat 127.0.0.1 $PUERTO_REGISTRO - > datos/servidor_repetido.log 2>&1
chequear "categoria repetida -- el intermediario rechaza el registro" "rechazado, la categoria" "$(cat datos/intermediario.log)"
chequear "categoria repetida -- el servidor no queda registrado" "No se pudo registrar" "$(cat datos/servidor_repetido.log)"
grep -h "Listening\|Registro de servidores" datos/servidor_productos.log datos/intermediario.log | sed 's/^/  /'

echo ""
echo "4. Casos con ./bin/cliente (host: $HOST_CLIENTE)"
cli() { printf "$1" | ./bin/cliente $HOST_CLIENTE 2>&1; }

chequear "10 -- lista las categorias de las DOS bodegas" "postres,caramelos,reposteria,bebidas" "$(cli '10\nsalir\n')"
chequear "20 postres (Bodega1) -- lista sus productos"   "Flan-caramelo" "$(cli '20 postres\nsalir\n')"
chequear "20 reposteria (Bodega2) -- lista sus productos" "Croissant"     "$(cli '20 reposteria\nsalir\n')"
chequear "20 zzz -- categoria que no existe"              "No hay productos disponibles" "$(cli '20 zzz\nsalir\n')"
chequear "30 -- se agrega al carrito"                     "Agregado al carrito" "$(cli '30 Flan-caramelo 2\nsalir\n')"
chequear "30 con cantidad mayor al stock -- no se agrega" "No se pudo agregar"  "$(cli '30 Flan-caramelo 999\nsalir\n')"
chequear "30 luego 40 -- la factura sale con un total"    "Total:" "$(cli '30 Croissant 1\n40\nsalir\n')"
chequear "40 con el carrito vacio"                        "carrito esta vacio"  "$(cli '40\nsalir\n')"
chequear "error -- ERR_COMM al forzar un fallo"           "ERR_COMM" "$(cli 'error\nsalir\n')"

echo ""
echo "4a. Los tramos internos van cifrados (SSL)"
chequear "el servidor de productos responde el saludo TLS (openssl s_client)" "BEGIN CERTIFICATE" "$(echo | openssl s_client -connect 127.0.0.1:$PUERTO_SP 2>/dev/null)"
chequear "el registro tambien responde el saludo TLS" "BEGIN CERTIFICATE" "$(echo | openssl s_client -connect 127.0.0.1:$PUERTO_REGISTRO 2>/dev/null)"
#un mensaje del protocolo en texto plano no recibe respuesta: el servidor espera TLS
PLANO=$(python3 -c "
import socket
s = socket.create_connection(('127.0.0.1', $PUERTO_SP), timeout=3)
s.sendall(b'INT_04|SERV/10\\n')
s.settimeout(3)
try:
    print(s.recv(200).decode('latin1'))
except Exception:
    pass
" 2>/dev/null)
if echo "$PLANO" | grep -q "SERV/11"; then
    rojo "  FAIL el servidor de productos contesto un mensaje en texto plano"; FALLARON=$((FALLARON+1))
else
    verde "  OK   un mensaje en texto plano no recibe respuesta (el canal exige TLS)"; PASARON=$((PASARON+1))
fi
chequear "el servidor de productos rechazo el texto plano (saludo TLS fallido)" "SSL fallido" "$(cat datos/servidor_productos.log)"

echo ""
echo "4b. Varios servidores: busqueda en cadena, y baja de un servidor"
chequear "10 -- incluye la categoria del servidor B (snacks)"  "snacks" "$(cli '10\nsalir\n')"
chequear "20 snacks -- los productos vienen del servidor B"    "Papitas" "$(cli '20 snacks\nsalir\n')"
chequear "30 Papitas -- A no lo tiene, lo reserva B"           "Agregado al carrito" "$(cli '30 Papitas 2\nsalir\n')"
chequear "el intermediario anoto la ruta hacia B"              "[Ruta] Papitas en SERV_01" "$(cat datos/intermediario.log)"
chequear "30 ProductoInexistente -- ningun servidor lo tiene"  "No se pudo agregar" "$(cli '30 ProductoInexistente 1\nsalir\n')"
chequear "el intermediario anoto que no esta en ningun servidor" "no esta en ningun servidor" "$(cat datos/intermediario.log)"
chequear "servidores -- lista al servidor A"                   "SERV_00  127.0.0.1:$PUERTO_SP" "$(cli 'servidores\nsalir\n')"
chequear "servidores -- lista al servidor B"                   "SERV_01  127.0.0.1:$PUERTO_SP_B  categorias: snacks" "$(cli 'servidores\nsalir\n')"
chequear "rutas -- postres esta en el servidor A"              "postres -> SERV_00" "$(cli 'rutas\nsalir\n')"
chequear "rutas -- snacks esta en el servidor B"               "snacks -> SERV_01" "$(cli 'rutas\nsalir\n')"
kill -TERM $SP_B_PID 2>/dev/null
sleep 1
chequear "rutas -- despues de la baja quedan solo 4 categorias" "(4 categorias)" "$(cli 'rutas\nsalir\n')"
chequear "la baja del servidor B quedo en el intermediario"    "baja de SERV_01" "$(cat datos/intermediario.log)"
if cli '10\nsalir\n' | grep -q "snacks"; then
    rojo "  FAIL despues de la baja siguen apareciendo las categorias de B"; FALLARON=$((FALLARON+1))
else
    verde "  OK   despues de la baja ya no aparecen las categorias de B"; PASARON=$((PASARON+1))
fi

echo ""
echo "4b2. Bitacora de eventos (comando bitacora del cliente y archivo datos/bitacora.log)"
BIT=$(cli 'bitacora 100\nsalir\n')
chequear "bitacora -- anota el registro del servidor A"         "REGISTRO|SERV_00 en" "$BIT"
chequear "bitacora -- anota la peticion del cliente"            "PETICION|CLI_04 pide 30 Papitas 2" "$BIT"
chequear "bitacora -- anota la ruta hacia el servidor B"        "RUTA|Papitas en SERV_01" "$BIT"
chequear "bitacora -- anota el producto que no esta en ningun servidor" "RUTA|ProductoInexistente no esta en ningun servidor" "$BIT"
chequear "bitacora -- anota la baja del servidor B"             "BAJA|SERV_01" "$BIT"
chequear "bitacora n -- solo devuelve las n lineas pedidas"     "ultimas 3 lineas" "$(cli 'bitacora 3\nsalir\n')"
chequear "bitacora abc -- cantidad invalida da error 90"        "90/87/count/abc" "$(cli 'bitacora abc\nsalir\n')"
RES=$(cli 'resumen\nsalir\n')
chequear "resumen -- cuenta los eventos"                        "eventos:" "$RES"
chequear "resumen -- cuenta por tipo"                           "PETICION:" "$RES"
chequear "resumen -- uso del servidor B (Papitas x2)"           "SERV_01: 1 busqueda(s), 2 unidad(es)" "$RES"
chequear "analizar_bitacora lee el archivo sin el sistema"      "SERV_01: 1 busqueda(s), 2 unidad(es)" "$(./bin/analizar_bitacora datos/bitacora.log)"
chequear "el archivo datos/bitacora.log tiene los eventos"            "RUTA|Papitas en SERV_01" "$(cat datos/bitacora.log)"

echo ""
echo "4c. Reinicio del intermediario: los servidores se registran de nuevo"
kill -9 $INT_PID 2>/dev/null
wait $INT_PID 2>/dev/null
sleep 1
./bin/intermediario $PUERTO_CLIENTE $PUERTO_REGISTRO $ARGS_INT > datos/intermediario_2.log 2>&1 &
INT_PID=$!
sleep 3
chequear "el intermediario llamo a los servidores por broadcast" "busco servidores" "$(cat datos/intermediario_2.log)"
chequear "el servidor A se registro de nuevo solo" "[Registro] SERV_00" "$(cat datos/intermediario_2.log)"
chequear "el cliente vuelve a ver las categorias" "postres,caramelos,reposteria,bebidas" "$(cli '10\nsalir\n')"
chequear "datos/bitacora.log sigue entre reinicios (dos ARRANQUE)" "2" "$(grep -c '|ARRANQUE|' datos/bitacora.log)"

echo ""
echo "4d. Un servidor que falla queda inhabilitado y al volver se reactiva"
./bin/mkfs datos/bodega_c.dat 4 3 > /dev/null
./bin/agregar_bodega datos/bodega_c.dat pruebas/bodegas_prueba/bodega-4.txt Bodega4 > /dev/null
./bin/servidor_productos 9002 datos/bodega_c.dat 127.0.0.1 $PUERTO_REGISTRO - > datos/servidor_c.log 2>&1 &
SP_C_PID=$!
sleep 2
chequear "frutas aparece al registrarse el servidor C" "frutas" "$(cli '10\nsalir\n')"
kill -9 $SP_C_PID 2>/dev/null
wait $SP_C_PID 2>/dev/null
cli '20 frutas\nsalir\n' > /dev/null #la consulta falla y el intermediario inhabilita la ruta
chequear "el intermediario inhabilita al servidor C" "[Ruta] SERV_02 inhabilitado" "$(cat datos/intermediario_2.log)"
if cli '10\nsalir\n' | grep -q "frutas"; then rojo "  FAIL frutas sigue en las categorias"; FALLARON=$((FALLARON+1))
else verde "  OK   frutas ya no aparece en las categorias"; PASARON=$((PASARON+1)); fi
chequear "servidores -- C sale como inhabilitado" "(inhabilitado)" "$(cli 'servidores\nsalir\n')"
./bin/servidor_productos 9002 datos/bodega_c.dat 127.0.0.1 $PUERTO_REGISTRO - > datos/servidor_c.log 2>&1 &
SP_C_PID=$!
sleep 2
chequear "al registrarse otra vez se reactiva (frutas vuelve)" "frutas" "$(cli '10\nsalir\n')"
kill -TERM $SP_C_PID 2>/dev/null
wait $SP_C_PID 2>/dev/null

echo ""
echo "4e. Otras islas (protocolo mancomunado: anuncios UDP 9090, datos TCP 9090)"
#una isla falsa: contesta 10, 20, 50 y 40 por TCP en el 9191 y se anuncia (60) por UDP
python3 -c "
import socket, threading, time
srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind(('127.0.0.1', 9191)); srv.listen(5); srv.settimeout(25)
resp = {'10': '01/frutas', '20/frutas': '01/1/manzana,1.50,10', '50/manzana/2': '01', '40/1/manzana,2': '01/3.00/1/manzana,2,3.00'}
def servir():
    try:
        while True:
            c, _ = srv.accept(); l = c.makefile().readline().strip(); c.sendall((resp.get(l, '03/' + l) + '\\n').encode()); c.close()
    except Exception: pass
threading.Thread(target=servir, daemon=True).start()
socket.socket(socket.AF_INET, socket.SOCK_DGRAM).sendto(b'60/0001/INT_02/127.0.0.1/9191', ('127.0.0.1', 9090))
time.sleep(24)
" > /dev/null 2>&1 &
ISLA_PID=$!
sleep 2
chequear "el intermediario descubre a otra isla por su 60" "[Islas] INT_02 en 127.0.0.1:9191" "$(cat datos/intermediario_2.log)"
chequear "10 -- incluye las categorias de la otra isla" "frutas" "$(cli '10\nsalir\n')"
chequear "20 frutas -- los productos vienen de la otra isla" "manzana" "$(cli '20 frutas\nsalir\n')"
chequear "rutas -- frutas esta en INT_02" "frutas -> INT_02" "$(cli 'rutas\nsalir\n')"
chequear "30 manzana -- se reserva en la otra isla" "Agregado al carrito" "$(cli '30 manzana 2\n40\nsalir\n')"
chequear "40 -- la factura trae la compra de la otra isla" "Total:" "$(cli '30 manzana 2\n40\nsalir\n')"
#nuestra isla vista desde otra: TCP 9090 con 10, 20, 50 y 40
isla() { python3 -c "
import socket
s = socket.create_connection(('127.0.0.1', 9090), timeout=5); s.sendall(b'$1\\n'); print(s.makefile().readline().strip())"; }
chequear "otra isla pide 10 -- 01 con nuestras categorias" "01/postres" "$(isla '10')"
chequear "otra isla pide 20 (mayusculas) -- 01 con los productos" "01/3/Flan-caramelo" "$(isla '20/POSTRES')"
chequear "otra isla pide una categoria que no existe -- 03" "03/libros" "$(isla '20/libros')"
chequear "otra isla reserva con 50 -- 01" "01" "$(isla '50/flan-caramelo/1')"
chequear "otra isla compra con 40 lo reservado -- 01 con la factura" "01/3.20/1/Flan-caramelo,1,3.20" "$(isla '40/1/flan-caramelo,1')"
chequear "40 sin reserva vigente -- 02/104" "02/104" "$(isla '40/1/flan-caramelo,1')"
chequear "50 con stock de mas -- 02/103" "02/103" "$(isla '50/flan-caramelo/9999')"
chequear "mensaje con tipo que no existe -- 02/101" "02/101" "$(isla '99')"
chequear "mensaje mal formado -- 02/100" "02/100" "$(isla 'xx')"
kill $ISLA_PID 2>/dev/null
wait $ISLA_PID 2>/dev/null

echo ""
echo " 5. cliente filtra las etiquetas "
PAGINA=$(cli 'html\nsalir\n' | sed -n '/(HTTP 200)/,/^--- Fin/p')
chequear "html -- muestra el catalogo (HTTP 200)"          "(HTTP 200)" "$PAGINA"
chequear "html -- aparecen productos de la Bodega1"        "Flan-caramelo | " "$PAGINA"
chequear "html -- aparecen productos de la Bodega2"        "Croissant | " "$PAGINA"
CON_ETIQUETAS=$(echo "$PAGINA" | grep -cE '<|&[a-z#0-9]+;')
if [ "$CON_ETIQUETAS" -eq 0 ]; then verde "  OK   html -- no quedo ninguna etiqueta ni entidad HTML"; PASARON=$((PASARON+1))
else rojo "  FAIL html -- quedaron $CON_ETIQUETAS lineas con etiquetas/entidades"; FALLARON=$((FALLARON+1)); fi

echo ""
echo "6. Acceso externo con curl (HTTP sobre SSL, sin el cliente propio) "
chequear "GET / por curl devuelve el catalogo en HTML" "<h1>Servidor de productos" "$(curl -sk --max-time 5 https://$HOST_CLIENTE:$PUERTO_CLIENTE/)"
chequear "GET /panel por curl devuelve el panel" "Panel del intermediario" "$(curl -sk --max-time 5 https://$HOST_CLIENTE:$PUERTO_CLIENTE/panel)"
ESTADO=$(curl -sk --max-time 5 https://$HOST_CLIENTE:$PUERTO_CLIENTE/api/estado)
chequear "GET /api/estado trae los servidores registrados" '"id":"SERV_00"' "$ESTADO"
chequear "GET /api/estado trae la tabla de rutas" '"rutas":[' "$ESTADO"
CODIGO=$(curl -sk --max-time 5 -o /dev/null -w "%{http_code}" https://$HOST_CLIENTE:$PUERTO_CLIENTE/)
chequear "GET / por curl responde HTTP 200" "200" "$CODIGO"

if [ -n "$IP_PUBLICA" ]; then
    echo ""
    echo "7. publica / privada "
    CODIGO=$(curl -sk --max-time 5 -o /dev/null -w "%{http_code}" https://127.0.0.1:$PUERTO_CLIENTE/)
    chequear "el intermediario NO atiende por 127.0.0.1 (solo por $IP_PUBLICA)" "000" "$CODIGO"
    if python3 -c "import socket,sys; socket.create_connection(('$IP_PUBLICA', $PUERTO_SP), timeout=2)" 2>/dev/null; then
        rojo "  FAIL el servidor de productos esta expuesto en $IP_PUBLICA:$PUERTO_SP"; FALLARON=$((FALLARON+1))
    else
        verde "  OK   el servidor de productos NO esta expuesto en la red publica"; PASARON=$((PASARON+1))
    fi
fi

echo ""
echo " 8. sistema de archivos (almacenamiento/): varias bodegas, agregar y borrar sin tocar las otras "
chequear "listar_fs muestra Bodega1" "Bodega1" "$(./bin/listar_fs datos/bodega.dat)"
chequear "listar_fs muestra Bodega2" "Bodega2" "$(./bin/listar_fs datos/bodega.dat)"
./bin/extraer_bodega datos/bodega.dat Bodega1 > datos/bodega1_texto.txt
chequear "extraer_bodega -- una linea de texto por producto"  "I04-S1-B01,postres,Flan-caramelo," "$(cat datos/bodega1_texto.txt)"
chequear "extraer_bodega -- los 6 productos de Bodega1"       "6" "$(grep -vc '^#' datos/bodega1_texto.txt)"
chequear "dump_fs -- el bloque 4 es el directorio"            "bloques: 4" "$(./bin/dump_fs datos/bodega.dat)"
./bin/agregar_bodega datos/bodega.dat pruebas/bodegas_prueba/bodega-3.txt Bodega3 > /dev/null
chequear "Bodega3 se agrego y siguen Bodega1 y Bodega2" "Bodega3" "$(./bin/listar_fs datos/bodega.dat)"
chequear "las dos bodegas originales siguen ahi" "Bodega2" "$(./bin/listar_fs datos/bodega.dat)"
./bin/borrar_bodega datos/bodega.dat Bodega3 > /dev/null
if ./bin/listar_fs datos/bodega.dat | grep -qF "Bodega3"; then
    rojo  "  FAIL borrar_bodega no quito Bodega3"; FALLARON=$((FALLARON+1))
else
    verde "  OK   borrar_bodega quito Bodega3"; PASARON=$((PASARON+1))
fi
chequear "al borrar Bodega3 siguen Bodega1 y Bodega2" "Bodega2" "$(./bin/listar_fs datos/bodega.dat)"
make -C almacenamiento > /dev/null 2>&1
chequear "test_fs.sh del almacenamiento: todas las pruebas pasan" "Fallaron: 0" "$(cd almacenamiento && ./test_fs.sh 2>&1 | tail -3)"

echo ""
echo " 9. Simulacion  "
SALIDA_SIM=$(./bin/simulacion)
chequear "simulacion: los dos servidores se registran (84)"      "SERV_01|INT_04/84/SERV_01/9001/snacks" "$SALIDA_SIM"
chequear "simulacion: el intermediario confirma el registro (86)" "INT_04|SERV_01/86/SERV_01" "$SALIDA_SIM"
chequear "simulacion: categorias de los dos servidores"           "11/postres,caramelos,bebidas,snacks" "$SALIDA_SIM"
chequear "simulacion: productos del servidor B (snacks)"          "22/2/Papitas,1.50,50" "$SALIDA_SIM"
chequear "simulacion: Papitas se pide primero a A..."             "INT_04|SERV_00/50/Papitas/3" "$SALIDA_SIM"
chequear "simulacion: ...y como A no lo tiene, lo reserva B"      "SERV_01|INT_04/51/Papitas/1.50/3" "$SALIDA_SIM"
chequear "simulacion: producto que ningun servidor tiene"         "32/Zzz/0.00/0" "$SALIDA_SIM"
chequear "simulacion: factura con productos de los dos servidores" "41/24.40/3" "$SALIDA_SIM"
chequear "simulacion: consulta de servidores (93/94)"             "94/2/SERV_00" "$SALIDA_SIM"
chequear "simulacion: tabla de rutas (95/96)"                     "snacks,SERV_01" "$SALIDA_SIM"
chequear "simulacion: la bitacora (87/88) trae las rutas"         "RUTA|Papitas en SERV_01" "$SALIDA_SIM"
chequear "simulacion: los servidores se dan de baja (85)"         "SERV_00|INT_04/85/SERV_00" "$SALIDA_SIM"
chequear "simulacion: cada reserva rebajo el archivo correcto"    "-> OK" "$SALIDA_SIM"

echo ""
echo "9b. Siguen vivos los procesos? "
if kill -0 $SP_PID 2>/dev/null && kill -0 $INT_PID 2>/dev/null; then
    verde "  OK   ninguno se cayo durante las pruebas"; PASARON=$((PASARON+1))
else
    rojo  "  FAIL alguno se murio -- revisa los .log"; FALLARON=$((FALLARON+1))
fi

#se apagan los procesos reales: las pruebas de broadcast de abajo usan los mismos puertos UDP
kill -TERM $SP_PID $INT_PID 2>/dev/null
sleep 1

echo ""
echo "10. Broadcast con las clases de sockets (UDP) "
./bin/prueba_broadcast recibir 9095 > datos/broadcast.log 2>&1 &
RX_PID=$!
sleep 1
./bin/prueba_broadcast enviar 127.255.255.255 9095 "60/1/4/10.1.35.4/9090" > /dev/null 2>&1
wait $RX_PID 2>/dev/null
chequear "el receptor recibio el datagrama broadcast" "60/1/4/10.1.35.4/9090" "$(cat datos/broadcast.log)"

echo ""
echo " 11. find_interm / find_server "
./bin/find_server 127.255.255.255 8080 2 5 > datos/find_server.log 2>&1 &
FS_PID=$!
sleep 1
./bin/find_interm 127.255.255.255 9000 2 5 > datos/find_interm.log 2>&1
wait $FS_PID 2>/dev/null
chequear "find_interm (servidor) encontro al intermediario" "intermediario encontrado en 127.0.0.1:8080" "$(cat datos/find_interm.log)"
chequear "find_server (intermediario) encontro al servidor de productos" "servidor de productos encontrado en 127.0.0.1:9000" "$(cat datos/find_server.log)"
./bin/find_interm 127.255.255.255 9000 1 1 > /dev/null 2>&1
if [ $? -ne 0 ]; then verde "  OK   find_interm sin contraparte termina con error tras sus intentos"; PASARON=$((PASARON+1))
else rojo "  FAIL find_interm sin contraparte deberia fallar"; FALLARON=$((FALLARON+1)); fi

echo ""
echo "--------------------------------------"
echo "  Pasaron: $PASARON   Fallaron: $FALLARON"
echo "--------------------------------------"
[ $FALLARON -eq 0 ] && exit 0 || exit 1