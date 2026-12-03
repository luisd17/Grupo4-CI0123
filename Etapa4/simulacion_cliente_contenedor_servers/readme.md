## Compilar

```bash
make 
make discos           # crea datos/fs1.dat.ci0123 y datos/fs2.dat.ci0123 (2 bodegas y 100 productos cada uno, de almacenamiento/bodegas/) y levanta los dos servidores (puertos 9000 y 9001) a la vez; make parar los detiene. make discos-local solo crea los discos
```

# Crear el certificado
 
El intermediario atiende al cliente por SSL y necesita `certificados/ci0123.pem`. `make` lo crea solo si falta. También se puede crear aparte:
 
```bash
make certificados
```
Para hacer uno nuevo: `make borrar_certificados && make certificados`. Para verlo: `openssl x509 -in certificados/ci0123.pem -noout -text`.

## Correr
Cada uno en su terminal. Primero el intermediario, los servidores de productos se registran solos al arrancar:

```bash
./bin/intermediario 8080 8081                                   # terminal 1
./bin/servidor_productos 9000 datos/bodega.dat 127.0.0.1 8081         # terminal 2
./bin/servidor_productos 9001 datos/bodega_b.dat 127.0.0.1 8081       # terminal 3 (otro servidor, opcional)
./bin/cliente                                                   # terminal 4
```

`./bin/intermediario` recibe `<puerto_cliente> <puerto_registro> [ip_red_publica] [ip_red_privada] [ip_broadcast]`.

Los dos necesitan `certificados/ci0123.pem`.

`./bin/servidor_productos` recibe `<puerto> <archivo.dat> <host_intermediario|auto> <puerto_registro|-> [ip_red_privada] [ip_broadcast]`. Su id es `SERV_NN` (NN = los dos últimos dígitos del puerto, ej. puerto 9000 = `SERV_00`). Cada categoría tiene que ser de un solo servidor de la isla: si otro la publica, el intermediario lo rechaza con un `90`.

En los argumentos opcionales, `-` significa "no se pasa" (para poder poner uno que viene después).

`./bin/cliente` recibe opcionalmente `[ip_intermediario] [puerto]` (por defecto `127.0.0.1` y `8080`).

Comandos del cliente: `10` (categorías), `20 <categoria>` (productos), `30 <producto> <cantidad>` (agregar al carrito), `40` (factura), `html` (ver el catálogo como página HTML, el cliente le quita las etiquetas), `bitacora [n]` (las últimas n líneas de la bitácora del intermediario, 20 por defecto), `servidores`, `rutas`, `resumen` (ver abajo), `error` (fuerza un fallo de conexión), `salir`.

### Varios servidores de productos

- Al arrancar, cada servidor se registra con el intermediario (`84`: id, puerto y categorías) y el intermediario le contesta `86`. Si el intermediario aún no está, reintenta 5 veces. Al cerrarlo con `Ctrl+C` se da de baja (`85`).
- `10` junta las categorías de todos los servidores registrados. `20` junta los productos de todos los que tengan esa categoría.
- `30` pregunta servidor por servidor (`50`) hasta localizar el producto. Si ninguno lo tiene o no hay stock, el cliente avisa que no se pudo agregar.
- Cada servidor usa su propio archivo `.dat`. Para armar uno distinto: `cp datos/bodega.dat datos/bodega_b.dat` y armarlo con `mkfs` y `agregar_bodega` (ver abajo).

### Bitácora de eventos

El intermediario anota cada evento en `datos/bitacora.log` (se agrega al final, no se borra al reiniciar) con este formato: `fecha hora|TIPO|detalle`.

| Tipo | Cuándo |
|---|---|
| `ARRANQUE` | el intermediario arranca |
| `REGISTRO` / `BAJA` | un servidor de productos se registra o se da de baja |
| `DESCUBRIMIENTO` | contestó un broadcast de un servidor, o llamó a los servidores |
| `PETICION` | cada petición de un cliente (`10`, `20`, `30`, `40`, `GET`) |
| `RUTA` | a qué servidor se fue a buscar un producto, o que no está en ninguno |
| `ERROR` | un servidor no contestó, mensaje mal formado o respuesta `90` |

Se consulta en tiempo real de dos formas:
- Desde el cliente: `bitacora 30` (mensaje `87`, el intermediario responde `88` con las líneas). Las consultas a la bitácora no se anotan.
- En la máquina del intermediario: `tail -f datos/bitacora.log`.

Las "/" del detalle se cambian por espacio, porque "/" separa los campos del protocolo.

### Consultas al intermediario (servidores, rutas y resumen)

Comandos del cliente que le preguntan al intermediario por su estado. Ninguno se anota en la bitácora.

| Comando | Mensajes | Muestra |
|---|---|---|
| `servidores` | `93` / `94` | los servidores de productos registrados, con su IP, puerto y categorías |
| `rutas` | `95` / `96` | la tabla de rutas: en cuál servidor está cada categoría |
| `resumen` | `97` / `98` | el análisis de la bitácora: eventos por tipo y cuánto se usó cada servidor |
| `bitacora [n]` | `87` / `88` | las últimas n líneas de la bitácora |

```
> rutas
--- Tabla de rutas (5 categorias) ---
  bebidas -> SERV_00
  postres -> SERV_00
  snacks -> SERV_01
```
Las categorías no se repiten entre servidores de la isla (el segundo se rechaza). Si un servidor falla al consultarlo, el intermediario lo deja **inhabilitado**: sus categorías salen de la tabla y de las búsquedas, y `servidores` lo marca `(inhabilitado)`. Cuando el servidor se registra otra vez (`84`) se reactiva.

El análisis también se puede hacer sin el sistema corriendo, directo sobre el archivo:

```bash
./bin/analizar_bitacora datos/bitacora.log
```
Cuenta los eventos por tipo (todo el historial, incluso de ejecuciones anteriores) y, por cada servidor, cuántas veces se fue a buscar un producto ahí y cuántas unidades se reservaron.

### Los servidores encuentran al intermediario (broadcast)

Con la `ip_broadcast` de la isla (`172.16.123.79`) los dos lados se encuentran sin pasarse direcciones:

```bash
./bin/intermediario 8080 8081 - - 172.16.123.79
./bin/servidor_productos 9000 datos/bodega.dat auto - - 172.16.123.79
```
- Con `auto`, el servidor manda un `80` por broadcast, el intermediario contesta `81` con su puerto de registro, y con eso el servidor se registra (`84`).
- Si el servidor arranca primero y no encuentra al intermediario, no se cierra: sigue esperando y lo vuelve a buscar cada 10 s. Cuando el intermediario arranca, manda un `82` por broadcast y el servidor se registra solo.
- Al arrancar, el intermediario manda un `82` por broadcast con su puerto de registro. Los servidores que ya estaban corriendo se registran de nuevo solos, así que si el intermediario se reinicia no hay que reiniciar los servidores.
- Solo se aceptan direcciones `172.16.123.x`; `255.255.255.255` (y cualquier otra red) se rechaza en el intermediario, el servidor, `find_interm`, `find_server` y `prueba_broadcast`.
- Solo hay un intermediario por isla: antes de arrancar manda un `80` por broadcast y, si alguien contesta `81`, imprime que ya hay uno y termina.
- Si no se pasa `ip_broadcast` no se usa el descubrimiento, y el servidor necesita la IP y el puerto del intermediario.
- Puertos UDP: `9091` (escucha el intermediario) y `9092` (escuchan los servidores). El código está en `descubrimiento.h/.cc`, y `find_interm`/`find_server` (sección de abajo) son la versión suelta de lo mismo.

## Cifrado de las comunicaciones

Todos los tramos TCP van cifrados con TLS (`SSLSocket`, OpenSSL):

| Tramo | Puerto | Quién escucha |
|---|---|---|
| cliente - intermediario (HTTP sobre SSL) | 8080 | intermediario |
| servidor de productos - intermediario, registro (`84`/`85`) | 8081 | intermediario |
| intermediario - servidor de productos, consultas (`10`, `20`, `50`) | 9000, 9001... | servidor de productos |

Códigos HTTP que devuelve el intermediario: `200` ok, `400` el cliente mandó algo inválido (mensaje `90`), `502` no se pudo hablar con ningún servidor de productos.

- Cada proceso que escucha por SSL usa su `certificados/ci0123.pem` (certificado y llave, ver "Crear el certificado"). Si falta, el programa termina y muestra cómo crearlo.
- El saludo TLS se hace en el hilo de cada conexión, así que una conexión que nunca lo completa no bloquea a las demás (se descarta a los 10 s).
- El descubrimiento por broadcast (UDP) no se cifra: solo anuncia direcciones y puertos, no viaja ningún dato de productos ni de clientes.
- El certificado es autofirmado: el canal va cifrado, pero los clientes SSL no validan la identidad del otro extremo.

Para comprobar que el canal es TLS:

```bash
echo | openssl s_client -connect 127.0.0.1:9000     # el servidor de productos responde con su certificado
sudo tcpdump -i lo -A port 9000                      # (en otra terminal) el trafico se ve ilegible
```

## Red pública del laboratorio (10.1.35.x)

El intermediario atiende a los clientes por la red pública, y los servidores de productos solo se hablan con el intermediario por la red interna. Cada uno recibe como argumento opcional la IP de la interfaz por la que debe escuchar:

```bash
./bin/intermediario 8080 8081 10.1.35.X 127.0.0.1                    # terminal 1: clientes solo por la IP publica, registros solo por la interna
./bin/servidor_productos 9000 datos/bodega.dat 127.0.0.1 8081 127.0.0.1    # terminal 2: solo red interna
./bin/cliente 10.1.35.X                                              # en otra computadora de la red publica
```

Si no se pasa la IP, escuchan en todas las interfaces. Con la IP puesta, el intermediario no atiende por `127.0.0.1` y el puerto 9000 del servidor de productos no queda expuesto en la red pública. Cambiar `10.1.35.X` por la IP real de la máquina del intermediario (se ve con `ip a`). Si el servidor de productos corre en otra computadora, `host_intermediario` es la IP interna del intermediario, y el intermediario tiene que escuchar el registro en una IP a la que ese servidor llegue.

## Cómo probar

### Flujo normal

```
./bin/cliente
> 10
> 20 postres
> 30 Flan-caramelo 2
> 40
```
La factura debería salir en `6.40`

### Confirmar que hay dos bodegas de verdad

```bash
./bin/listar_fs datos/bodega.dat
```
Muestra `Bodega1` y `Bodega2`, y las categorías con sus productos, todo dentro del mismo archivo.

### Agregar una bodega nueva, sin borrar las que ya hay

Una bodega es un `.txt` con una línea por producto: `categoria,producto,cantidad,precio_en_centavos`. (Ver `pruebas/bodegas_prueba/`).

```bash
./bin/agregar_bodega datos/bodega.dat pruebas/bodegas_prueba/bodega-3.txt Bodega3
```
Después de esto hay que **reiniciar** `./bin/servidor_productos` (`Ctrl+C` y volver a correrlo) para que la vea, el servidor de productos solo lee las bodegas al arrancar.

### Eliminar una bodega completa

```bash
./bin/borrar_bodega datos/bodega.dat Bodega3
```
Libera sus bloques para reusarlos. Igual que al agregar, hay que reiniciar `./bin/servidor_productos`.

### Cambiar productos y categorías con `admin_bodega`

`./bin/admin_bodega` modifica un disco ya armado y se puede usar **con el servidor corriendo**: el disco tiene candado (`flock`) y cada cambio se hace con el disco tomado de principio a fin, así no se pierde nada aunque el servidor esté reservando stock a la vez.

```bash
./bin/admin_bodega datos/fs1.dat.ci0123 producto agregar bodega-1.txt snacks Papitas-nuevas 50 150   # bodega, categoria, producto, cantidad, precio en centavos
./bin/admin_bodega datos/fs1.dat.ci0123 producto stock Papitas-nuevas 80      # deja el stock en 80
./bin/admin_bodega datos/fs1.dat.ci0123 producto precio Papitas-nuevas 175    # 1.75
./bin/admin_bodega datos/fs1.dat.ci0123 producto quitar Papitas-nuevas
./bin/admin_bodega datos/fs1.dat.ci0123 categoria quitar snacks               # quita todos sus productos
./bin/admin_bodega datos/fs1.dat.ci0123 bodega agregar otra.txt               # igual que agregar_bodega
./bin/admin_bodega datos/fs1.dat.ci0123 bodega borrar otra.txt                # igual que borrar_bodega
```
- `<bodega>` es el nombre del archivo dentro del disco (se ve con `listar_fs`). Una categoría nueva se crea agregando su primer producto.
- Las reglas son las del protocolo: categoría de 3 a 20 letras, producto de hasta 50 letras, números o `-`, cantidad de 0 a 99999, precio en centavos sin punto, y el nombre de un producto no se repite en el disco.
- El servidor lee los productos del disco en cada petición, así que productos, stock y precios nuevos se ven **de inmediato**. Las categorías nuevas o quitadas el servidor las conoce solo al arrancar: hay que reiniciarlo (y el intermediario las conoce solo desde el registro).
- Los cambios se prueban en `almacenamiento/test_fs.sh` (sección 8).

### Ver el texto de una bodega

```bash
./bin/extraer_bodega datos/bodega.dat Bodega1            # lo muestra
./bin/extraer_bodega datos/bodega.dat Bodega1 salida.txt # lo guarda en un archivo (no borra nada)
./bin/dump_fs datos/bodega.dat                           # bloques del disco
```
Muestra el texto tal cual está guardado en el `.dat`: una línea por producto, `bodega,categoria,producto,stock,precio`.

```
Bodega1,postres,,,
Bodega1,postres,Flan-caramelo,20,3.20
Bodega1,caramelos,,,
Bodega1,caramelos,Caramelo-menta,300,0.25
```
Una línea con producto, stock y precio vacíos (`Bodega1,postres,,,`) marca una categoría, así una categoría sin productos no se pierde. Los nombres no pueden llevar coma.

### Probar sin el cliente propio (curl o navegador)

```bash
curl -sk https://127.0.0.1:8080/
```
Devuelve el catálogo completo en HTML. El `-k` es porque el certificado es autofirmado.

### Simulación Interna

```bash
./bin/simulacion
```
Simula todo el sistema con cuatro hilos: un **cliente**, el **intermediario** y **dos servidores de productos**, cada uno con su propio `FileSystem` + `Inventario` (cargados desde texto en memoria). Habla el mismo protocolo interno (`ORIGEN|DESTINO/TIPO/campos`) que los programas reales, y los hilos se comunican con buzones en memoria en vez de sockets.

Lo que se ve en la salida, en orden:
- los dos servidores se registran con el intermediario (`84`) y este confirma (`86`);
- el cliente pide categorías (`10`), productos de `postres` (servidor A) y de `snacks` (solo en el servidor B) (`20`);
- agrega al carrito (`30`): `Flan-caramelo` y `Latte` están en A; `Papitas` se le pide primero a A, que no lo tiene (precio `0.00`), y lo reserva B (`50`/`51`); `Zzz` no está en ninguno y el cliente recibe cantidad `0`;
- pide la factura (`40`), los servidores registrados (`93`/`94`), la tabla de rutas (`95`/`96`) y la bitácora (`87`/`88`);
- al final los servidores se dan de baja (`85`).

La última línea (`[verificacion]`) revisa en los archivos que cada reserva rebajó el servidor correcto, que `Zzz` fue rechazado y que no queda ningún servidor registrado. El programa termina con código 0 si todo salió bien.

### Simulación Grupal

```bash
make simulacion_grupal
./bin/simulacion_grupal
```

### Panel web (`/panel`)

Desde un navegador (`https://<ip_del_intermediario>:8080/panel`) hay una página con todo lo que pasa en la isla, se actualiza sola cada 4 segundos y funciona sin internet:

- servidores de productos registrados (con su estado: activo o inhabilitado) y las categorías de cada uno
- otras islas que se anunciaron, con sus categorías y su estado
- mapa de la red (intermediario al centro, servidores a la izquierda, islas a la derecha) y tabla de rutas
- catálogo: se elige una categoría, se ven los productos (también los de otras islas), se agregan al carrito y se factura
- bitácora con filtro

Los datos salen de `GET /api/estado` (JSON). `GET /` sigue siendo el catálogo simple y `GET /rutas` abre el mismo panel.

### Otras islas (protocolo mancomunado)

El intermediario habla con los intermediarios de las otras islas con el protocolo mancomunado (puerto `9090`, UDP para anuncios y TCP para datos):

- Al arrancar manda un `60/ID_MSG/INT_04/<ip_privada>/9090` por UDP a la broadcast de cada isla (`172.16.123.15`, `.31`, `.47`, `.63`, `.79`, `.95`, `.111`). Con `ip_red_privada` se anuncia esa ip, si no la busca sola.
- Cuando recibe un `60` de una isla que no conocía, la guarda en su tabla y le contesta con su propio `60` por unicast, así las dos se conocen sin importar quién arrancó primero. Los `ID_MSG` repetidos y el eco propio se descartan.
- Al hacer Ctrl+C manda un `61/INT_04` y las demás islas lo sacan de su tabla.
- Por TCP `9090` atiende `10`, `20`, `50` y `40` de otras islas y responde `01`, `02/código` o `03/valor`. Solo contesta con lo de su isla. Las reservas (`50`) valen 60 s: si vencen, el stock se devuelve al servidor de productos.
- Para sus clientes, `10`, `20`, la tabla de rutas y el catálogo HTML incluyen lo de las otras islas. Si un producto no se puede reservar en la isla, `30` lo busca (con `10` y `20`) y lo reserva (`50`) en otra, y `40` compra (`40`) en cada isla que corresponda.
- Hay un hilo por cada otra isla (0 a 6, menos la propia) que, mientras no conozca a su intermediario, le repite el anuncio a su broadcast cada 10 s.
- Si una isla falla al consultarla queda inhabilitada hasta que se anuncie otra vez.

Para probar con una isla falsa en una sola computadora: `./bin/intermediario 8080 8081 - 127.0.0.1` y mandarle por UDP a `127.0.0.1:9090` un `60/0001/INT_02/127.0.0.1/9191` con algo escuchando TCP en el 9191 (lo hace `pruebas/test_flujo.sh`, sección 4e).

### Broadcast (sockets UDP)

```bash
./bin/prueba_broadcast recibir 9090                          # terminal 1
./bin/prueba_broadcast enviar 172.16.123.79 9090             # terminal 2 (broadcast dirigido de la Isla 4)
# 255.255.255.255 ya no se permite: solo 172.16.123.x
```
- Para mandar a una dirección broadcast el socket UDP necesita `HabilitarBroadcast()` (`SO_BROADCAST`), si no `sendto` falla con "Permission denied".
- El receptor hace `Bind(puerto)` sin ip, para escuchar por todas las interfaces.
- `TiempoEspera(segundos)` pone un timeout a `recvFrom`; si se vence devuelve 0.
- `VSocket::ArmarDireccion(ip, puerto, &addr)` deja listo el `sockaddr_in` para `sendTo`.
- Broadcast dirigido = la dirección de broadcast de una red concreta (la Isla 4 usa `172.16.123.79`), limitado = `255.255.255.255`, que en el lab está prohibido.

### Descubrimiento por broadcast

```bash
./bin/find_server 172.16.123.79 8080     # lo corre el intermediario: busca al servidor de productos
./bin/find_interm 172.16.123.79 9000     # lo corre el servidor de productos: busca al intermediario
```
Argumentos opcionales: `[ip_broadcast] [puerto_tcp_propio] [segundos_por_intento] [segundos_activo]`. Para probar en una sola computadora: `./bin/find_server 127.255.255.255 8080` y `./bin/find_interm 127.255.255.255 9000`.

- Sin TCP, solo UDP: cada programa manda un broadcast con `sendTo` y espera la respuesta (3 intentos).
- Cada programa tiene un hilo con `recvFrom` esperando la solicitud de su contraparte, y le contesta directo a quien preguntó.
- Mensajes: `80` busco intermediario, `81` soy el intermediario, `82` busco servidor, `83` soy el servidor. La respuesta lleva el puerto TCP; la IP sale de quien mandó el datagrama.
- Puertos UDP: `9091` (escucha el intermediario) y `9092` (escucha el servidor de productos).
- Direcciones de broadcast: Isla 1 `.31`, Isla 2 `.47`, Isla 3 `.63`, Isla 4 `.79`, Isla 5 `.95`, Isla 6 `.111` (todas `172.16.123.x`).

### Pruebas automáticas

```bash
chmod +x test_flujo.sh
./pruebas/test_flujo.sh                 # prueba local
./pruebas/test_flujo.sh 10.1.35.X       # prueba por la red pública (la misma IP pública de la sección anterior)
```
Compila todo, levanta el intermediario y dos servidores de productos como procesos aparte, y comprueba: el los tramos internos por SSL (el saludo TLS responde y el texto plano se rechaza), registro de los dos servidores (uno de ellos encuentra al intermediario por broadcast), reinicio del intermediario, listar categorías, productos, carrito y factura, la búsqueda en cadena (un producto que solo tiene el segundo servidor), la baja de un servidor, la bitácora (comando `bitacora` y archivo), los comandos `servidores`, `rutas` y `resumen`, el análisis con `analizar_bitacora`, el comando `html` sin etiquetas, acceso con `curl` por HTTP sobre SSL, agregar, ver el texto y eliminar una bodega, las pruebas del FileSystem (`test_fs.sh`), la simulación con cliente, intermediario y dos servidores, un solo intermediario por isla, broadcast prohibido fuera de `172.16.123.x`, categoría repetida rechazada, servidor caído inhabilitado y reactivado, el broadcast, el descubrimiento con `find_interm`/`find_server` y, con IP pública, que no se atiende por `127.0.0.1`. Si no existe `certificados/ci0123.pem`, el script lo crea.

## Verificación del FileSystem

El `.dat` es un solo archivo de 1024 bloques de 256 bytes. Cada bodega es un archivo de texto dentro de él, con una línea por producto.

| Bloque | Qué guarda |
|---|---|
| 0 | Superbloque (firma `CI0123F`, isla, servidor, bloques libres) |
| 1 | Mapa de bits: 1 bit por bloque |
| 2-3 | Reservados |
| 4 | Directorio: es un i-nodo con 126 punteros directos de 2 bytes + indirecto + doble indirecto, cada uno al primer bloque de un archivo |
| 5... | Datos: cada bloque son 8 trozos de 32 bytes = 30 de datos + 2 de puntero al siguiente trozo |

- **Clases:** `FileSystem` (formatear, crear, leer, escribir, anexar, borrar, listar), `Directorio` e `Inventario` (productos por categoría, buscar, reservar, devolver).
- **Varias bodegas:** `agregar_bodega` agrega otra al mismo archivo sin tocar las demás.

Para comprobarlo:

```bash
make discos
./bin/listar_fs datos/bodega.dat
./bin/dump_fs datos/bodega.dat
cd almacenamiento && ./test_fs.sh && ./verificar_requisitos.sh   # pruebas del file system y de los requisitos del profe
```

## Carpetas

```
.                    makefile, readme.md
BigThree/            los tres programas: Client.cc, Server.cc, intermediario.cc, certificado.h
sockets/             VSocket, Socket, SSLSocket, descubrimiento por broadcast (find_interm, find_server, prueba_broadcast)
almacenamiento/      FileSystem, Directorio e Inventario, y sus herramientas (mkfs, agregar_bodega, extraer_bodega, borrar_bodega, listar_fs, dump_fs)
protocolo/           formato de mensajes (protocolo) y la logica de bodega
bitacora/            bitacora de eventos y analizar_bitacora
simulaciones/        simulacion y simulacion_grupal
pruebas/             test_flujo.sh
bin/                 los ejecutables que genera make (no se sube a git)
datos/               lo que generan los programas al correr: .dat, bitacora.log, logs de las pruebas (no se sube a git)
certificados/        ci0123.pem, se crea a mano (no se sube a git)
```
`make` deja los ejecutables en la carpeta principal, así que todos los comandos de este README siguen igual (`./bin/intermediario`, `./bin/cliente`...). Las pruebas se corren con `./pruebas/test_flujo.sh`.

## Qué hace cada archivo

| Archivo | Función |
|---|---|
| `sockets/VSocket.h/.cc` | Clase base abstracta de sockets. Incluye los métodos UDP (`sendTo`, `recvFrom`), los de broadcast (`HabilitarBroadcast`, `TiempoEspera`, `ArmarDireccion`) y `IpRemota` (de dónde viene una conexión) |
| `sockets/Socket.h/.cc` | Socket TCP normal, hereda de `VSocket` |
| `sockets/SSLSocket.h/.cc` | Socket TLS/SSL, el saludo TLS corre en el hilo de cada conexión, no en el principal, para que un cliente colgado no bloquee a los demás |
| `protocolo/protocolo.h/.cc` | Formato de mensajes (`ORIGEN\|DESTINO/TIPO/campos`), framing HTTP para el cliente y framing de una línea por mensaje para la conexión interna |
| `almacenamiento/FileSystem.h/.cc`, `Inventario.h/.cc` | Almacenamiento: un único archivo `.dat` con directorio-i-nodo (bloque 4); cada bodega es un archivo de texto (una línea por producto). `Inventario` da productos por categoría, buscar, reservar y devolver |
| `protocolo/bodega.h/.cc` | Entiende el protocolo; sabe en cuál bodega vive cada categoría y llama a `Inventario` para resolver cada pedido. Solo la usa `servidor_productos` |
| `BigThree/Server.cc` | Servidor de productos: proceso aparte, el único que abre su `.dat`. Se registra con el intermediario al arrancar (`84`), se da de baja al cerrar (`85`) y escucha por SSL sus consultas |
| `BigThree/intermediario.cc` | Intermediario: HTTP por SSL con el cliente, un hilo por conexión, usa el certificado `certificados/ci0123.pem` que se crea a mano. Lleva la lista de servidores registrados, reparte las consultas entre ellos y busca el producto en cadena. No toca ningún `.dat` |
| `BigThree/Client.cc` | Cliente de terminal, habla HTTP(S) con el intermediario |
| `almacenamiento/mkfs.cc` | Formatea un disco vacío (`mkfs <disco> <isla> <servidor>`) |
| `almacenamiento/agregar_bodega.cc`, `extraer_bodega.cc`, `borrar_bodega.cc` | Agregan, sacan como texto o borran una bodega completa del disco |
| `almacenamiento/listar_fs.cc`, `dump_fs.cc` | Listan bodegas/categorías/productos y muestran los bloques del disco |
| `almacenamiento/test_fs.sh`, `verificar_requisitos.sh` | Pruebas del file system y de los requisitos del profe |
| `BigThree/certificado.h` | Revisa que exista `certificados/ci0123.pem`; si no, muestra cómo crearlo (lo usan `intermediario` y `servidor_productos`) |
| `bitacora/bitacora.h/.cc` | Bitácora de eventos del intermediario: archivo `datos/bitacora.log` más las últimas líneas en memoria para consultarlas, y el análisis del archivo |
| `bitacora/analizar_bitacora.cc` | Resumen de `datos/bitacora.log` desde la terminal, sin necesitar el sistema corriendo |
| `sockets/descubrimiento.h/.cc` | Descubrimiento por broadcast que usan `intermediario` y `servidor_productos` (mensajes `80`-`83`, un hilo de `recvFrom` en cada uno) |
| `sockets/find_interm.cc` / `find_server.cc` | Descubrimiento por broadcast: el servidor de productos encuentra al intermediario y al revés, cada uno con un hilo de `recvFrom` |
| `sockets/interislas.h/.cc` | Protocolo mancomunado: anuncios 60/61 por UDP, tabla de islas y consultas TCP a otras islas |
| `sockets/broadcast_isla.h` | Valida que el broadcast sea `172.16.123.x` (nunca `255.255.255.255`) |
| `sockets/prueba_broadcast.cc` | Emisor y receptor UDP para probar broadcast con las clases de sockets |
| `simulaciones/simulacion.cc` | Simula cliente, intermediario y dos servidores de productos con hilos, cada servidor con su propio `FileSys`, con el protocolo interno completo (registro, búsqueda en cadena, consultas y baja) |
| `simulaciones/simulacion_grupal.cc` | Mini simulación del protocolo grupal entre dos islas, con hilos y un `FileSys` real |
| `pruebas/test_flujo.sh` | Pruebas automáticas de punta a punta (ver arriba) |
| `pruebas/test_etapa4.sh` | Pruebas de la etapa 4 (HTTP, propagación, bitácora de servidores, agente) |
| `BigThree/Agente.cc`, `agente.conf` | Agente remoto para iniciar, apagar y reiniciar nodos |

## Limpiar

```bash
make clean # borra la carpeta bin/
make distclean # borra los .dat y la datos/bitacora.log
```

## Etapa 4

- **Códigos HTTP:** 400 mensaje inválido, 404 no existe, 409 sin inventario, 502 sin comunicación con las bodegas y 503 bodega desconectada (ver `explicacionProyecto.md`, sección 11).
- **Propagación:** cada registro, baja o caída de un servidor de productos se avisa a las otras islas con un `60`.
- **Bitácora del servidor:** `datos/bitacora_SERV_NN.log`, se consulta con `bitacora [n] [id_servidor]` en el cliente.
- **Agente remoto:** en cada PC, desde esta carpeta, `./bin/agente [puerto=9100] [agente.conf] [ip|-]`. Hay que editar `agente.conf` con los comandos de esa PC. Desde el cliente: `agente <ip>`, y después `iniciar|apagar|reiniciar|estado <intermediario|servidor>`. La clave por defecto es `isla4` (cambiarla en `agente.conf`).
- **Puerto 80/443:** `sudo ./bin/intermediario 443 8081 <ip_publica> <ip_privada> <broadcast>` y `./bin/cliente <ip> 443`.
- **Pruebas:** `bash pruebas/test_etapa4.sh`.
