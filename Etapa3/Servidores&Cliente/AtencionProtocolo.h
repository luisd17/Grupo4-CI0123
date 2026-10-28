#ifndef ATENCIONPROTOCOLO_H
#define ATENCIONPROTOCOLO_H

#include <string>
#include "Protocolo.h"
#include "Enrutador.h"

//mensajes del protocolo que llegan por POST: 10, 20, 30, 40, 73, 75 y 77
//el carrito se guarda con la clave origen@ip
class AtencionProtocolo {
public:
    AtencionProtocolo(TablaRutas& tabla, Carritos& carritos, Bitacora& bitacora, const std::string& ipCliente);

    std::string responder(const std::string& linea);

private:
    TablaRutas& tabla_;
    Carritos& carritos_;
    Bitacora& bitacora_;
    Enrutador enrutador_;
    std::string ipCliente_;

    std::string procesar(const Mensaje& msg);
    std::string categorias(const Mensaje& msg);
    std::string productos(const Mensaje& msg);
    std::string agregar(const Mensaje& msg);
    std::string factura(const Mensaje& msg);
    std::string servidores(const Mensaje& msg);
    std::string rutas(const Mensaje& msg);
    std::string bitacora(const Mensaje& msg);

    std::string error90(const Mensaje& msg, const std::string& campo, const std::string& valor);
    std::string error92(const Mensaje& msg, const FallaServidor& falla);
};

#endif
