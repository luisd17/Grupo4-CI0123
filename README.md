# Grupo4-CI0123

PROYECTO INTEGRADOR DE SISTEMAS OPERATIVOS Y REDES DE COMUNICACIÓN DE DATOS

**TicAmazon — primera etapa.** Grupo 2, Equipo 4 · Isla 4 · VLAN 240, puertos 13–24.

## Dónde está cada entregable

| Rubro | % | Carpeta |
|---|---|---|
| Elaboración del cliente con jerarquía de clases provista | 50 | `socketClass` |
| Producto propio, su listado y casos de prueba | 5 | `docs/` y `socketClass/`|
| Diseño lógico Packet Tracer del switch | 5 | `packettracer/` |
| Propuesta de modelo de almacenamiento | 10 | `almacenamiento/` |
| Protocolo propio y registro de eventos en bitácoras | 10 | `docs/`|
| Simulación de componentes del sistema | 20 | `simulacion/` |
| Utilización de SSL | 5 | `socketClass/` |

## Estructura

| Carpeta | Contenido |
|---|---|
| `socketClass/` | Cliente HTTP: categorías, limpieza HTML, factura proforma & jerarquía Socket / VSocket / SSL & Script casos prueba|
| `simulacion/` | Hilos y buzón: cliente, intermediario, bodega |
| `almacenamiento/` | File System de la cafetería |
| `packettracer/` | Switch 2960 de la isla 4 y sus capturas |
| `docs/` | Protocolo, casos de prueba |
| `entrega/` | Documento de entrega y presentación |

## Cliente (`socketClass/`)

### `Socket.h` / `Socket.cc`

Hereda de `VSocket` e implementa la conexión **en claro**. Su gemela es
`SSLSocket`, que hace lo mismo pero cifrado.

`VSocket` ya crea el socket y lo conecta; `Socket` solo completa los métodos
que dependen de cómo se mueven los bytes:

| Método | Llamada Unix |
|---|---|
| `Connect(host, puerto)` y `Connect(host, servicio)` | `connect` |
| `Read(buffer, n)` | `read` — devuelve 0 cuando el servidor cierra |
| `Write(buffer, n)` y `Write(texto)` | `write` |

Como el cliente usa un puntero `VSocket*`, puede sostener un `Socket` o un
`SSLSocket` sin cambiar nada más del código.

## Simulación (`simulacion/`)

Programa con hilos que simula la interacción entre el intermediario y la bodega usando el protocolo propio del equipo, sin sockets ni red. Tres hilos (`Cliente`, `Intermediario`, `Bodega`) se comunican a través de un único `Buzon` (cola de mensajes System V, `msgget`/`msgsnd`/`msgrcv`), usando el campo `mtype` como "canal" para saber quién le habla a quién. El programa despliega en terminal un rótulo por cada mensaje intercambiado (`[Origen -> Destino] mensaje  explicación`), cubriendo los casos del protocolo: listado de categoría, categoría sin formato válido, categoría que la bodega no atiende, detalle de producto, producto no encontrado, y falla de comunicación (`ERR_COMM`).


**Archivos:**

| Capa | Archivo | Qué hace |
|---|---|---|
| Base (IPC y protocolo) | `Buzon.h` / `Buzon.cc` | Cola de mensajes System V (provista por el profesor, completada por el equipo) |
| | `protocolo.h` | IDs de componentes, `canal()`, `CANAL_REGISTRO`, struct `Producto` |
| | `validaciones.h` / `validaciones.cc` | Validación de campos según las regex del protocolo |
| | `Bitacora.h` / `Bitacora.cc` | Impresión de los rótulos de interacción |
| Componentes | `Bodega.h` / `Bodega.cc` | Servidor de productos |
| | `Intermediario.h` / `Intermediario.cc` | Registro de la bodega y manejo de peticiones del cliente |
| | `Cliente.h` / `Cliente.cc` | Guion de pruebas de los casos del protocolo |
| Punto de entrada | `simulacion.cc` | `main()`: arma los objetos y lanza los hilos |
| | `Makefile` | Compila todos los `.cc` de la carpeta |

### Cómo compilar y correr

Requiere Linux 

```bash
cd simulacion
make
./simulacion
```

`make clean` borra el ejecutable y cualquier cola de mensajes que haya quedado huérfana en el kernel si el programa se interrumpió a la mitad (`Ctrl+C`) antes de poder liberarla.




## Fechas

| Fecha | Qué |
|---|---|
| miércoles 26 de agosto | **Code freeze** |
| viernes 28 de agosto | Presentación de la primera etapa |
