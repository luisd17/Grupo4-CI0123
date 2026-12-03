CXX = g++
CXXFLAGS = -std=c++17 -Wall -pthread -Isockets -Ialmacenamiento -Iprotocolo -Ibitacora -IBigThree
SSLFLAGS = -lssl -lcrypto

#los ejecutables salen en bin/
BIN = bin
$(shell mkdir -p $(BIN))
TARGETS = $(addprefix $(BIN)/, mkfs agregar_bodega extraer_bodega borrar_bodega listar_fs dump_fs simulacion simulacion_grupal intermediario servidor_productos cliente agente prueba_broadcast find_interm find_server analizar_bitacora)

#cualquier cambio en un .h recompila todo
HEADERS = $(wildcard *.h */*.h)

#fuentes de cada carpeta
SOCKETS = sockets/VSocket.cc sockets/Socket.cc
SOCKETS_SSL = $(SOCKETS) sockets/SSLSocket.cc
DESCUBRIMIENTO = sockets/descubrimiento.cc
INTERISLAS = sockets/interislas.cc
FILESYS = almacenamiento/FileSystem.cc almacenamiento/Inventario.cc
PROTOCOLO = protocolo/protocolo.cc
BODEGA = protocolo/bodega.cc
BITACORA = bitacora/bitacora.cc

all: $(TARGETS) certificados/ci0123.pem

#sistema de archivos (carpeta almacenamiento, el de Juan) y sus herramientas
$(addprefix $(BIN)/, mkfs agregar_bodega extraer_bodega borrar_bodega listar_fs dump_fs): $(BIN)/%: almacenamiento/%.cc $(FILESYS) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ $< $(FILESYS)

#los tres programas del sistema (carpeta BigThree)
$(BIN)/intermediario: BigThree/intermediario.cc $(SOCKETS_SSL) $(PROTOCOLO) $(DESCUBRIMIENTO) $(INTERISLAS) $(BITACORA) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ BigThree/intermediario.cc $(SOCKETS_SSL) $(PROTOCOLO) $(DESCUBRIMIENTO) $(INTERISLAS) $(BITACORA) $(SSLFLAGS)

$(BIN)/servidor_productos: BigThree/Server.cc $(SOCKETS_SSL) $(BODEGA) $(FILESYS) $(PROTOCOLO) $(DESCUBRIMIENTO) $(BITACORA) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ BigThree/Server.cc $(SOCKETS_SSL) $(BODEGA) $(FILESYS) $(PROTOCOLO) $(DESCUBRIMIENTO) $(BITACORA) $(SSLFLAGS)

$(BIN)/cliente: BigThree/Client.cc $(SOCKETS_SSL) $(PROTOCOLO) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ BigThree/Client.cc $(SOCKETS_SSL) $(PROTOCOLO) $(SSLFLAGS)

$(BIN)/agente: BigThree/Agente.cc $(SOCKETS_SSL) $(PROTOCOLO) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ BigThree/Agente.cc $(SOCKETS_SSL) $(PROTOCOLO) $(SSLFLAGS)

#simulaciones
$(BIN)/simulacion: simulaciones/simulacion.cc $(PROTOCOLO) $(FILESYS) $(BITACORA) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ simulaciones/simulacion.cc $(PROTOCOLO) $(FILESYS) $(BITACORA)

$(BIN)/simulacion_grupal: simulaciones/simulacion_grupal.cc $(PROTOCOLO) $(FILESYS) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ simulaciones/simulacion_grupal.cc $(PROTOCOLO) $(FILESYS)

#broadcast y descubrimiento
$(BIN)/prueba_broadcast: sockets/prueba_broadcast.cc $(SOCKETS) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ sockets/prueba_broadcast.cc $(SOCKETS)

$(BIN)/find_interm: sockets/find_interm.cc $(SOCKETS) $(PROTOCOLO) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ sockets/find_interm.cc $(SOCKETS) $(PROTOCOLO)

$(BIN)/find_server: sockets/find_server.cc $(SOCKETS) $(PROTOCOLO) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ sockets/find_server.cc $(SOCKETS) $(PROTOCOLO)

#bitacora
$(BIN)/analizar_bitacora: bitacora/analizar_bitacora.cc $(BITACORA) $(HEADERS)
	$(CXX) $(CXXFLAGS) -o $@ bitacora/analizar_bitacora.cc $(BITACORA)

clean:
	rm -rf $(BIN)

distclean: clean
	rm -rf datos

.PHONY: all clean distclean

# crea el disco de demostracion datos/bodega.dat (bodegas 1 y 2) con el file system de almacenamiento/
discos: all
	@mkdir -p datos
	./bin/mkfs datos/bodega.dat 4 1
	./bin/agregar_bodega datos/bodega.dat pruebas/bodegas_prueba/bodega-1.txt Bodega1
	./bin/agregar_bodega datos/bodega.dat pruebas/bodegas_prueba/bodega-2.txt Bodega2
.PHONY: discos

# certificado SSL del intermediario y del servidor
certificados/ci0123.pem:
	mkdir -p certificados
	openssl req -x509 -newkey rsa:2048 -keyout certificados/key.pem -out certificados/cert.pem -days 365 -nodes -subj "/C=CR/O=UCR/CN=ci0123"
	cat certificados/key.pem certificados/cert.pem > certificados/ci0123.pem

certificados: certificados/ci0123.pem

# borra el certificado para crear uno nuevo con make certificados
borrar_certificados:
	rm -rf certificados

.PHONY: certificados borrar_certificados