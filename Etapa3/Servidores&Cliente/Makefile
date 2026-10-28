CXX = g++
FS_DIR = ../almacenamiento
CXXFLAGS = -std=c++17 -Wall -pthread -I$(FS_DIR)
SSLFLAGS = -lssl -lcrypto

#todo tcp va por tls, el broadcast es udp
RED = VSocket.cc Socket.cc SSLSocket.cc Opciones.cc
INTERNO = Protocolo.cc Validaciones.cc CanalInterno.cc Bitacora.cc
FS = $(FS_DIR)/FileSystem.cc $(FS_DIR)/Inventario.cc

all: servidorProductos intermediario cliente consultaIntermediario

#el unico que abre el disco
servidorProductos: ServidorProductos.cc AtencionBodega.cc Descubrimiento.cc $(INTERNO) $(RED) $(FS)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(SSLFLAGS)

intermediario: Intermediario.cc AtencionCliente.cc AtencionProtocolo.cc AtencionRegistro.cc Enrutador.cc TablaRutas.cc ConexionBodega.cc Carritos.cc PaginaWeb.cc HttpUtil.cc Descubrimiento.cc $(INTERNO) $(RED)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(SSLFLAGS)

cliente: Cliente.cc HttpUtil.cc $(RED)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(SSLFLAGS)

consultaIntermediario: ConsultaIntermediario.cc HttpUtil.cc $(INTERNO) $(RED)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(SSLFLAGS)

#certificado autofirmado, no se sube
certificado: certificados/ci0123.pem

certificados/ci0123.pem:
	mkdir -p certificados
	openssl req -x509 -newkey rsa:2048 -keyout certificados/key.pem -out certificados/cert.pem \
		-days 365 -nodes -subj "/C=CR/O=UCR/CN=ci0123" 2> /dev/null
	cat certificados/key.pem certificados/cert.pem > certificados/ci0123.pem

#discos fs1 y fs2, uno por servidor
discos:
	$(MAKE) -C $(FS_DIR) discos

clean:
	rm -f servidorProductos intermediario cliente consultaIntermediario

.PHONY: all certificado discos clean
