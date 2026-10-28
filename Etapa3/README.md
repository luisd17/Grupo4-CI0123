# TicAmazon — Tercera etapa


---

| Rubro | Dónde está |
|---|---|
| Servidor de productos como programa independiente, con su propio disco | `Etapa3/Servidores&Cliente/` — `ServidorProductos.cc`, `AtencionBodega.*`, `CanalInterno.*` |
| Servidor intermediario que atiende a los clientes y enruta a los servidores de productos | `Etapa3/Servidores&Cliente/` — `Intermediario.cc`, `AtencionCliente.*`, `AtencionProtocolo.*`, `AtencionRegistro.*`, `Enrutador.*`, `TablaRutas.*`, `ConexionBodega.*`, `Carritos.*` |
| Cliente que solo habla con el intermediario | `Etapa3/Servidores&Cliente/Cliente.cc` |
| Sistema de archivos con i-nodos y dos bodegas por disco | `Etapa3/almacenamiento/` — `FileSystem.*`, `Inventario.*`, `Formatos.h` y las herramientas |
| Cifrado de las conexiones (TLS) | `Etapa3/Servidores&Cliente/` — `SSLSocket.*`, `Certificado.h` |
| Descubrimiento por broadcast (UDP) | `Etapa3/Servidores&Cliente/` — `Descubrimiento.*` |
| Bitácora y consultas de servidores, rutas y bitácora | `Etapa3/Servidores&Cliente/` — `Bitacora.*`, `ConsultaIntermediario.cc` |
| Protocolo interno de la isla y protocolo mancomunado | `Etapa3/Protocolos/` — `Protocolo_interno_Isla4.pdf`, `ProtocoloMancomunadoG02.pdf.pdf` |
| Adecuación de la simulación al protocolo y al almacenamiento | `Etapa3/simulacion/` |

---

## Estructura general

| Carpeta | Contenido |
|---|---|
| `Etapa3/almacenamiento/` | Sistema de archivos con i-nodos, capa de productos (`Inventario`), herramientas para manejar los discos y bodegas de ejemplo |
| `Etapa3/Servidores&Cliente/` | `servidorProductos`, `intermediario`, `cliente` y `consultaIntermediario`, cada uno es un programa aparte |
| `Etapa3/simulacion/` | Hilos y buzón System V: cliente, intermediario y dos servidores de productos usando los discos del almacenamiento |
| `Etapa3/Protocolos/` | Protocolo interno de la isla 4 y protocolo mancomunado en PDF |

```
cliente / navegador --HTTPS--> intermediario --TLS--> servidorProductos --> fsN.dat.ci0123
                                     ^                (uno por disco)
                                     '---- broadcast UDP (80-83) ----'
```

---

## 1. Almacenamiento (`Etapa3/almacenamiento/`)

Cada servidor de productos tiene **un solo archivo** que hace de disco (`fs1.dat.ci0123`, `fs2.dat.ci0123`). Adentro hay varias bodegas y cada bodega es un archivo de texto con una línea por producto.

- **Bloques**: 1024 bloques de 256 bytes.
- **Superbloque** (bloque 0): firma `CI0123F`, isla, servidor, bloques e i-nodos libres y el contador de ids de bodega.
- **Bitmap** (bloque 1): un bit por bloque.
- **Tabla de i-nodos** (bloques 2 a 17): 64 i-nodos de 64 bytes.
- **I-nodo**: tamaño, **10 punteros directos, 1 indirecto y 1 doble indirecto**. Con el indirecto doble una bodega puede crecer hasta llenar el disco.
- **Directorio**: es el i-nodo 0, entradas de 32 bytes con nombre, id de bodega e i-nodo.
- **Bodega**: una línea por producto, `<id bodega>,<categoria>,<producto>,<cantidad>,<precio en centavos>`, por ejemplo `I04-S1-B01,postres,Flan-caramelo,20,320`.

### Archivos

| Archivo | Qué hace |
|---|---|
| `Formatos.h` | Constantes y structs empaquetados (`Superbloque`, `Inodo`, `EntradaDir`) |
| `FileSystem.*` | Formatear, abrir, `crear`, `leer`, `escribir`, `anexar`, `borrar`, `listar`. Usa `flock` para que el servidor y las herramientas puedan usar el mismo disco a la vez |
| `Inventario.*` | Categorías, productos, `reservar` (puede ser parcial), `devolver`, importar y exportar bodegas |
| `mkfs.cc` | Formatea un disco |
| `agregar_bodega.cc` / `extraer_bodega.cc` / `borrar_bodega.cc` | Meten, sacan o borran una bodega del disco |
| `listar_fs.cc` | Bodegas y productos por categoría |
| `dump_fs.cc` | Superbloque, bitmap, i-nodos y bloques en hexadecimal |
| `crear_discos.sh` | Crea `fs1` (bodegas 1 y 2) y `fs2` (bodegas 3 y 4) |

### Cómo compilar y correr

```bash
cd Etapa3/almacenamiento
make
make discos
./listar_fs fs1.dat.ci0123
./dump_fs fs1.dat.ci0123
```

---

## 2. Servidores & Cliente (`Etapa3/Servidores&Cliente/`)

El **intermediario** atiende a los clientes por HTTPS y reparte las peticiones entre los **servidores de productos**, que son los únicos que abren el disco. Cada uno es un programa aparte y pueden correr en computadoras distintas de la isla.

### 2.1 Jerarquía de sockets

| Capa | Archivo | Qué hace |
|---|---|---|
| Base abstracta | `VSocket.h` / `VSocket.cc` | `Bind`, `MarkPassive`, `WaitForConnection`, `sendTo`/`recvFrom`, `HabilitarBroadcast`, `Close` |
| TCP plano | `Socket.h` / `Socket.cc` | `connect` + `read`/`write` |
| SSL/TLS | `SSLSocket.h` / `SSLSocket.cc` | Envuelve la conexión en OpenSSL. El saludo se hace en el hilo de cada conexión con `CompletarConexion` |

### 2.2 Programas

| Programa | Archivos | Qué hace |
|---|---|---|
| `servidorProductos` | `ServidorProductos.cc`, `AtencionBodega.*`, `CanalInterno.*` | Atiende 10, 20, 50 y 52 con un hilo por conexión. Se registra en el intermediario (70) y lo repite cada 10 s; al cerrarse avisa con el 72 |
| `intermediario` | `Intermediario.cc`, `Atencion*.*`, `Enrutador.*`, `TablaRutas.*`, `ConexionBodega.*`, `Carritos.*`, `PaginaWeb.*`, `HttpUtil.*`, `Vistas.h` | Atiende POST con mensajes del protocolo y GET con páginas para el navegador. Junta categorías y productos de todos los servidores, guarda el carrito por sesión y arma la factura |
| `cliente` | `Cliente.cc` | Menú de terminal: `CATEGORIAS`, `<categoria>`, `AGREGAR <producto> <cantidad>`, `FACTURA`, `SERVIDORES`, `RUTAS`, `BITACORA`, `salir` |
| `consultaIntermediario` | `ConsultaIntermediario.cc` | Consultas 73, 75 y 77, y mandar cualquier mensaje al intermediario o directo a un servidor de productos |

Archivos compartidos: `Protocolo.*`, `Validaciones.*`, `Opciones.*`, `Bitacora.*`, `Certificado.h` y `Descubrimiento.*`.

### 2.3 Cifrado

Todas las conexiones TCP van por TLS:

| Tramo | Puerto |
|---|---|
| cliente / navegador → intermediario (HTTPS) | 8080 |
| servidor de productos → intermediario (registro 70/72) | 9040 |
| intermediario → servidor de productos | 9050 + NN |

`make certificado` crea `certificados/ci0123.pem`, que se genera en cada computadora y no se sube al repositorio. Una conexión sin TLS se rechaza y queda en la bitácora.

### 2.4 Descubrimiento por broadcast

| Mensaje | Puerto UDP | Qué hace |
|---|---|---|
| `SERV_01\|BROADCAST/80` | 9091 | El servidor de productos busca al intermediario |
| `INT_04\|SERV_01/81/<puerto de registro>` | al que preguntó | El intermediario contesta |
| `INT_04\|BROADCAST/82/<puerto de registro>` | 9092 | El intermediario, al arrancar, llama a los servidores que ya estaban corriendo |
| `SERV_01\|INT_04/83/<puerto>` | al que preguntó | El servidor contesta y se registra |

Así no importa qué se levante primero. Con `--intermediario IP` el servidor se registra en esa dirección sin buscar.

### 2.5 Protocolo propio

Formato de mensaje: `ORIGEN|DESTINO/TIPO/campo1/campo2/...`, una línea por mensaje.

| Tipo | Nombre | Sentido |
|---|---|---|
| 10 / 11 | `REQUEST_CATEGORIES` / `CATEGORY_LIST` | Cliente - Intermediario - Servidor |
| 20 / 22 / 23 | `REQUEST_PRODUCTS` / `PRODUCT_LIST` / `PRODUCT_LIST_EMPTY` | Cliente - Intermediario - Servidor |
| 30 / 32 | `ADD_TO_CART` / `CART_UPDATED` | Cliente - Intermediario |
| 40 / 41 / 42 | `REQUEST_FACTURA` / `FACTURA` / `CART_EMPTY` | Cliente - Intermediario |
| 50 / 51 | `RESERVE_STOCK` / `RESERVED` | Intermediario - Servidor |
| 52 / 53 | `RELEASE_STOCK` / `RELEASED` | Intermediario - Servidor |
| 70 / 71 / 72 | `REGISTER_SERVER` / `REGISTER_ACK` / `UNREGISTER_SERVER` | Servidor - Intermediario |
| 73 / 74 | `REQUEST_SERVERS` / `SERVER_LIST` | Cliente - Intermediario |
| 75 / 76 | `REQUEST_ROUTES` / `ROUTE_TABLE` | Cliente - Intermediario |
| 77 / 78 | `REQUEST_LOG` / `LOG_LIST` | Cliente - Intermediario |
| 80 - 83 | Descubrimiento | Servidor - Intermediario (UDP) |
| 90 / 91 / 92 | `ERR_FORMAT` / `ERR_SIZE` / `ERR_COMM` | Cualquiera |

### 2.6 Compilación y ejecución

Desde la carpeta `Etapa3/Servidores&Cliente/`, todo en una sola computadora:

```bash
./iniciar.sh            # o ./iniciar.sh 18081 si el 8080 esta ocupado
./cliente
./detener.sh
```

O a mano, en computadoras distintas:

**Terminal 1 — Intermediario:**

```bash
./intermediario --ip-publica 10.1.35.20 --ip-privada 172.16.123.67
```

**Terminal 2 — Servidores de productos:**

```bash
./servidorProductos fs1.dat.ci0123
./servidorProductos fs2.dat.ci0123
```

**Terminal 3 — Cliente:**

```bash
./cliente --intermediario 10.1.35.20
```

Desde el navegador: `https://<ip>:8080/`. Los programas no aceptan `127.0.0.1`, se usa la ip de la máquina.

## Pruebas

`test_fs.sh` (en `almacenamiento/`) prueba el sistema de archivos: ids, listados, extraer y volver a agregar, borrar, discos dañados, disco lleno, una bodega que usa el indirecto doble y varios procesos usando el mismo disco.

`test_flujo.sh` compila todo, crea el certificado y los discos, levanta el intermediario y dos servidores de productos, y corre 57 casos: broadcast, TLS, registro, mensajes del protocolo, el cliente, sesiones abandonadas y servidores caídos. Al final reporta cuántos pasaron y cuántos fallaron.

```bash
cd Etapa3/almacenamiento && ./test_fs.sh
cd "../Servidores&Cliente" && ./test_flujo.sh
```

---

## 3. Simulación (`Etapa3/simulacion/`)

Programa con hilos (`Cliente`, `Intermediario` y dos `Bodega`) que se comunican por un `Buzon` (cola de mensajes System V). Cada `Bodega` es un servidor de productos que lee y reserva en su disco del almacenamiento (`fs1.dat.ci0123` y `fs2.dat.ci0123`). `SERV_02` se registra con el sistema ya en marcha.

| Archivo | Qué hace |
|---|---|
| `Buzon.*` | Cola de mensajes System V |
| `Protocolo.h` / `Validaciones.*` | Tipos de mensaje y validación de campos |
| `Bitacora.*` | Impresión de los rótulos `[Origen -> Destino]` |
| `Bodega.*` | Servidor de productos sobre el disco |
| `Intermediario.*` | Registro de servidores, enrutamiento y carrito |
| `Cliente.*` | Guion de pruebas del protocolo |
| `simulacion.cc` | `main()`: crea los hilos |

### Cómo compilar y correr

```bash
cd Etapa3/simulacion
make discos
make
./simulacion
```

---

## Fechas

| Fecha | Qué |
|---|---|
| miércoles 28 de octubre | **Code freeze** (tercera etapa) |
| viernes 30 de octubre | Presentación de la tercera etapa |
