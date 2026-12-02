## 1. Cliente

El cliente ya no sabe dónde están los servidores de productos. Todo se lo pide al intermediario.

Habla con el intermediario por HTTP con SSL, puerto 8080, en la red pública.

Puede ser el cliente de consola o un navegador o curl.

Lo que puede hacer:

- GET / para ver el catálogo
- GET /panel para ver el panel con servidores, rutas, catálogo y carrito
- POST / para mandar un mensaje del protocolo

Lo que pide:

- 10 para pedir categorías
- 20 <categoria> para pedir productos de esa categoría
- 30 <producto> <cantidad> para agregar al carrito
- 40 para pedir la factura

Si algo sale mal:

- 200 quiere decir que todo bien
- 400 quiere decir que mandó algo inválido, y el mensaje 90 dice qué campo falló
- 502 quiere decir que no se pudo hablar con ningún servidor de productos

---

## 2. Servidor de productos

Al arrancar busca al intermediario de su isla por broadcast UDP. Manda 80 y el intermediario contesta 81. Si le pasan la IP, la usa directo.

Si el intermediario todavía no existe, el servidor no se cierra. Se queda esperando y lo vuelve a buscar cada 10 segundos. Cuando el intermediario arranca, manda un 82 por broadcast y el servidor se registra solo. Así funciona en los dos órdenes: servidor primero o intermediario primero.

Se registra con 84 (id SERV_NN, puerto, categorías) y recibe 86.

Si quiere registrar una categoría que ya es de otro servidor de la isla, el intermediario le contesta 90 y no lo deja. Cada categoría es de un solo servidor.

Responde por SSL lo que le pregunte el intermediario:

- 10 para categorías, contesta 11
- 20 para productos de una categoría, contesta 22
- 50 para reservar stock, contesta 51

Al cerrarse con Ctrl+C manda 85 de baja para que el intermediario lo saque. No hay heartbeat.

---

## 3. Intermediario

Tiene dos interfaces: una pública para los clientes y una privada para los servidores y las otras islas.

Se arranca con: <puerto_cliente> <puerto_registro> [ip_publica|-] [ip_privada|-] [ip_broadcast].

Solo puede haber uno por isla. Antes de abrir su UDP manda un 80; si alguien contesta 81, avisa y se cierra.

Descubre servidores que ya estaban levantados, los llama con 82. También descubre los que se levantan después, porque le responden el 80 y se registran con 84.

Guarda una tabla de rutas. Por cada servidor tiene id, IP, puerto, categorías y estado, que puede ser activo o inhabilitado.

Si al consultar un servidor hay error, lo inhabilita y sus categorías salen de las rutas. Se reactiva cuando se vuelve a registrar con 84. También se entera si el servidor avisa su baja con 85.

Con otras islas usa el protocolo mancomunado definitivo (ver sección 8). Anuncia 60 por broadcast a cada isla y aprende los 60 de las demás. Atiende por TCP 10, 20, 50 y 40, con respuestas 01, 02/codigo y 03/valor. A sus clientes les suma categorías y productos de otras islas, y puede reservar y comprar allá.

El broadcast solo se acepta si es 172.16.123.x. 255.255.255.255 se rechaza.

---

## 4. Hilos

| Hilo | Qué hace |
|---|---|
| principal | acepta clientes HTTP/SSL, un hilo por conexión |
| registro | recibe 84 y 85 de los servidores por SSL |
| descubrimiento UDP 9091 | responde 80 con 81 y manda 82 al arrancar |
| islas UDP 9090 | recibe 60 y 61 de otras islas y llena la tabla |
| islas TCP 9090 | atiende 10, 20, 50 y 40 de otras islas, un hilo por conexión |
| una por cada otra isla (6) | repite el anuncio al broadcast de esa isla hasta conocer su intermediario |
| señales | con Ctrl+C manda 61 de baja a las islas |

En el servidor de productos: un hilo para el descubrimiento, que espera el 82, y uno por cada consulta del intermediario.

---

## 5. ¿TCP o UDP?

UDP y broadcast se usa para el descubrimiento (80 a 83) y para los anuncios entre islas (60 y 61). Es la única forma de encontrar a alguien sin saber su IP, y si se pierde un mensaje se repite.

TCP con SSL dentro de la isla se usa para todo lo demás: cliente con intermediario, intermediario con servidor y datos entre islas. Ahí hace falta respuesta confiable y completa.

---

## 6. Tabla de rutas

Es categoría a destinos, que pueden ser un servidor de la isla o el intermediario de otra isla, con su estado. Ejemplo:

| Categoría | Destino | Estado |
|---|---|---|
| postres | SERV_00 (172.16.123.67:9000) | activo |
| frutas | INT_03 (172.16.123.51:9090) | activa |

Se actualiza cuando un servidor se registra con 84, se da de baja con 85 o falla, y cuando una isla se anuncia con 60, se da de baja con 61 o falla. Se puede ver en el panel (/panel) o con el comando rutas del cliente.


---

## 7. Evidencia de la prueba en el laboratorio (10 y 17 de noviembre)

Isla 4. El intermediario corre en 10.1.35.13 (pública) y 172.16.123.69 (privada). El servidor de productos corre en 172.16.123.67.

### Descubrimiento entre el intermediario y su servidor de productos

El intermediario arranca, manda el broadcast a 172.16.123.79 (el de la isla 4) y SERV_00 le contesta. Después se registra con sus 4 categorías.

![Intermediario INT_04 arrancando](evidencia/01_intermediario_arranque.jpg)

### Descubrimiento entre islas

Mi intermediario encuentra a INT_05 y a INT_03, y les pide las categorías con el mensaje 10. INT_05 contesta con las suyas.

En las otras islas pasa lo mismo al revés: INT_05 registra a INT_04 y INT_03 lo descubre.

![Log del intermediario de la isla 5](evidencia/02_intermediario_isla5.jpg)

![Log del intermediario de la isla 3](evidencia/03_intermediario_isla3.jpg)

### Panel y tabla de rutas

El panel (/panel) muestra el servidor de la isla, las dos islas conectadas y las 13 rutas. La tabla mezcla categorías de SERV_00, INT_03 e INT_05.

![Panel del intermediario](evidencia/04_panel.jpg)

![Comandos servidores y rutas del cliente](evidencia/05_servidores_y_rutas.jpg)

### Compra con productos de otra isla

El cliente pide los productos de una categoría que no es de mi isla, agrega un producto al carrito (30) y pide la factura (40). El intermediario compra en la isla que lo tiene.

![Compra y factura](evidencia/06_compra_y_factura.jpg)

### Conectividad entre islas (ping desde el switch L2 de la isla 4)

Hacia la isla 5 (172.16.123.83, .84 y .85) responde el 100% de los paquetes.

![Ping hacia la isla 5](evidencia/07_ping_l2_isla5.jpg)

Hacia la isla 3 (172.16.123.51 y .52) responde 4 de 5. Es normal que el primer ping se pierda.

![Ping hacia la isla 3](evidencia/08_ping_l2_isla3.jpg)

### Pings desde el PC WS-14 (17 de noviembre)

Desde WS-14 hice ping a tres equipos de la isla 3 y respondieron todos sin pérdida. El 172.16.123.49 es el L3 (ttl 255), el .50 es el L2 (ttl 254) y el .52 es un PC de esa isla (ttl 63, pasa por un router).

![Pings desde WS-14 hacia la isla 3](evidencia/09_ping_ws14_isla3.jpg)


---

## 8. Protocolo mancomunado definitivo (entre islas)

Es el protocolo que usamos todos los grupos. El formato es `TIPO/campo1/campo2/...`, con el tipo de dos dígitos primero. Los caracteres `/`, `,` y `;` no pueden ir dentro de un valor.

Usa el puerto 9090 en los dos protocolos: UDP para los anuncios y TCP para los datos. Son espacios de puertos distintos, por eso no choca.

| Código | Nombre | Transporte | Formato | Lo manda |
|---|---|---|---|---|
| 60 | ANNOUNCE | UDP broadcast | `60/ID_MSG/id_isla/ip/puerto` | la isla |
| 61 | ANNOUNCE_BYE | UDP broadcast | `61/id_isla` | la isla |
| 10 | GET_CATEGORIES | TCP | `10` | intermediario |
| 20 | GET_PRODUCTS | TCP | `20/categoria` | intermediario |
| 50 | RESERVE | TCP | `50/producto/cantidad` | intermediario |
| 40 | BUY | TCP | `40/n/producto,cantidad;...` | intermediario |
| 01 | ACK | TCP | `01` más los datos pedidos | la isla |
| 02 | ERROR | TCP | `02/codigo` | la isla |
| 03 | NOT_FOUND | TCP | `03/valor` | la isla |

Ejemplos:

- `60/0001/INT_04/172.16.123.68/9090`
- `10` contesta `01/ropa,calzado`
- `20/reposteria` contesta `01/2/pastel_choco,8.50,5;flan,3.20,10`
- `20/libros` contesta `03/libros` si no existe
- `50/pastel_choco/1` contesta `01`
- `40/1/pastel_choco,1` contesta `01/8.50/1/pastel_choco,1,8.50`

Códigos de error del 02: 100 mensaje mal formado, 101 tipo no soportado, 102 valor inválido, 103 stock insuficiente y 104 sin reserva vigente.

Reglas que seguimos:

- Una conexión TCP por solicitud y una respuesta, por la misma conexión. Por eso los mensajes TCP no llevan origen ni ID.
- El ID_MSG solo está en el 60. Sirve para descartar duplicados y ecos del broadcast.
- Los anuncios van al broadcast dirigido de cada isla (.15, .31, .47, .63, .79, .95 y .111).
- Antes de procesar un mensaje se revisa con las expresiones regulares del protocolo. Si el tipo no se conoce, se rechaza de una vez.
- Las categorías y productos que piden otras islas se pasan a minúsculas antes de buscar.
- La reserva (50) dura 60 segundos. Si pasan y no se compró, el stock se devuelve al servidor. El 40 solo cobra lo que está reservado, y si no hay reserva contesta `02/104`.
- Timeout de 5 s y hasta 3 intentos. No hay heartbeat.

Una nota: en la tabla del documento del protocolo el 61 aparece como TCP, pero en la sección de formatos y en la de puertos dice UDP broadcast. Nosotros lo mandamos por UDP broadcast.

Los mensajes 80 a 90 de las secciones 1 a 3 son solo de mi isla (cliente, intermediario y servidor de productos). No salen a otras islas.

---

## 9. Flujo de la información: cómo un cliente consigue una categoría

1. El cliente manda `20 <categoria>` por HTTP con SSL al intermediario, puerto 8080.
2. El intermediario revisa que el mensaje esté bien formado y busca la categoría en su tabla de rutas.
3. Si la categoría es de un servidor de mi isla, le manda `20` por TCP con SSL y el servidor contesta `22` con los productos.
4. Si la categoría es de otra isla, el intermediario abre una conexión TCP al puerto 9090 de ese intermediario, manda `20/categoria` y recibe `01/cantidad/producto,precio,stock;...`.
5. Si en ningún lado existe, el cliente recibe el error (502 si no se pudo hablar con nadie).
6. El intermediario arma la respuesta y se la devuelve al cliente en la misma conexión.

Para saber qué categorías hay, primero el cliente pide `10`. El intermediario le pregunta a cada servidor de su isla y a cada isla que conoce (con `10` por TCP 9090), junta todo y se lo manda.

Cómo se conocen las islas: cada intermediario manda su `60` al broadcast de las demás y escucha los de ellas. Con eso llena su tabla de rutas.

Si el cliente quiere comprar, el flujo sigue con `30` (agregar al carrito, que reserva con `50`) y `40` (factura, que compra lo reservado).

---

## 10. Cómo el servidor de productos obtiene los productos de su filesystem

Cada servidor tiene su propio archivo `.dat`, que es el filesystem de `almacenamiento/` (hecho por Juan) dentro de un solo archivo. Está dividido en bloques de 256 bytes:

- bloque 0: superbloque (firma `CI0123F`, isla, servidor, bloques libres)
- bloque 1: bitmap de bloques libres
- bloques 2 y 3: reservados
- bloque 4: el directorio, que es en sí un i-nodo: 126 punteros directos de 2 bytes + 1 indirecto + 1 doble indirecto. Cada puntero lleva al primer bloque de un archivo (una bodega)
- bloques 5 en adelante: datos. Todos los bloques pueden ser i-nodos con un `.txt`

Cada bloque de datos se divide en 8 trozos de 32 bytes: 30 bytes de datos + 2 bytes de puntero al siguiente trozo (`bloque*8 + trozo`, 0 = fin). Así un archivo es una cadena de trozos.

Cada bodega es un archivo de texto dentro de ese filesystem. La primera línea es un encabezado `# nombre id` y luego una línea por producto: `id_bodega,categoria,producto,cantidad,precio_en_centavos`.

Las clases son `FileSystem` (formatear, crear, leer, escribir, anexar, borrar, listar), `Directorio` (el bloque 4) e `Inventario` (bodegas, categorías, productos, buscar, reservar, devolver). La clase `Bodega` usa `Inventario`.

Al arrancar, `Bodega` le pide al inventario las categorías (en orden de aparición) y esas son las que el servidor publica con el 84.

Cuando llega un `20/<categoria>`:

1. Si la categoría no existe se responde vacío.
2. `Inventario::productos(categoria)` lee los archivos del directorio, siguiendo la cadena de trozos de cada uno.
3. Se arma la respuesta `22/<n>/<nombre,precio,cantidad;...>`.

Para reservar (50), `Bodega` busca el producto con `buscar`; si hay stock suficiente llama a `reservar`, que reescribe la cantidad en el archivo (con flock, para que dos procesos no se pisen). Una cantidad negativa llama a `devolver`.

El intermediario nunca abre el archivo: le pide los datos al servidor de productos con los mensajes 10/20/50.

---

## 11. Etapa 4

### Códigos HTTP de error

Si una solicitud no se puede completar, el intermediario contesta con un código HTTP de error además del mensaje del protocolo:

| Situación | HTTP | Mensaje |
|---|---|---|
| Mensaje inválido (campo mal escrito) | 400 | `90/<tipo>/<campo>/<valor>` |
| Producto o categoría que no existe | 404 | `90/30/inexistente/<producto>` o `23` |
| Producto sin inventario suficiente | 409 | `90/30/inventario/<producto>` |
| Carrito vacío o no se pudo facturar | 409 | `42` |
| Ninguna bodega contestó | 502 | `90/30/comunicacion/<producto>` |
| La bodega de esa categoría está desconectada | 503 | `90/20/desconectado/<categoria>` |

Una bodega que se da de baja con Ctrl+C (85) deja de publicar sus categorías, entonces esas categorías pasan a dar 404. Una bodega que se cae sin avisar queda inhabilitada y da 503.

### Propagación de cambios

Cuando un servidor de productos se registra (84), se da de baja (85) o se inhabilita porque dejó de contestar, el intermediario manda un `60` nuevo (con otro ID_MSG) al broadcast de todas las islas. Es el mismo mensaje del protocolo mancomunado, así que no hace falta un mensaje nuevo. Los intermediarios que lo reciben lo anotan en su bitácora y vuelven a pedir las categorías (`10`) en la siguiente consulta de un cliente. No guardan las categorías de otras islas en caché.

### Bitácora de los servidores de productos

Cada servidor de productos tiene su propia bitácora en `datos/bitacora_SERV_NN.log` (arranque, registro, consultas, errores, baja y parada). Se consulta desde el cliente con `bitacora [n] [id_servidor]`. El cliente le manda `87` al intermediario y este se lo pasa al servidor, que contesta `88` con las últimas líneas. Sin id se ve la bitácora del intermediario.

### Agente y cliente administrativo

Para iniciar, apagar y reiniciar nodos de forma remota hay un programa nuevo, `./bin/agente`, que corre en cada PC. Lee `agente.conf` (los comandos con que se levanta el intermediario y/o el servidor de esa PC y una clave) y escucha por SSL en el puerto 9100.

Mensaje: `ADM_04|AGENTE/70/<clave>/<accion>/<nodo>` con acción `iniciar`, `apagar`, `reiniciar` o `estado`, y nodo `intermediario` o `servidor`. Contesta `71/<texto>`, o `90` si la clave, la acción o el nodo están mal.

- **Iniciar:** el agente levanta el programa con `fork` y `exec`, y su salida queda en `datos/<nodo>.out`.
- **Apagar:** manda SIGTERM, así el nodo se da de baja solo (el servidor manda 85 y el intermediario manda 61 a las islas). Si no se apaga en 6 segundos, usa SIGKILL.
- **Reiniciar:** apagar y después iniciar.
- El agente encuentra el proceso por su nombre en `/proc`, así que también puede apagar nodos que alguien levantó a mano.

Comandos nuevos del cliente (que es el cliente administrativo, trae también todo lo de la etapa 3):

```
agente <ip> [puerto] [clave]    a cual PC se le mandan las ordenes
iniciar|apagar|reiniciar <intermediario|servidor>
estado [nodo]
bitacora [n] [id_servidor]
```

### Puertos de la red pública

El enunciado pide el puerto 80 o 443 para los clientes. El puerto del cliente es el primer argumento del intermediario, así que se usa `sudo ./bin/intermediario 443 8081 ...` y `./bin/cliente <ip> 443`. Los 8080 de los ejemplos son para probar sin ser root.

### Pruebas

`pruebas/test_etapa4.sh` prueba en una sola PC los códigos HTTP, la notificación de cambios, la bitácora del servidor y el agente (23 chequeos). `pruebas/test_flujo.sh` sigue pasando completo (107).
