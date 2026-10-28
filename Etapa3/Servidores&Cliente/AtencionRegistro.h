#ifndef ATENCIONREGISTRO_H
#define ATENCIONREGISTRO_H

#include <string>
#include "Protocolo.h"
#include "TablaRutas.h"
#include "Bitacora.h"

//mensajes que los servidores mandan al puerto de registro: 70 (registro) y 72 (baja)
//responde 71, no usa sockets
class AtencionRegistro {
public:
    AtencionRegistro(TablaRutas& tabla, Bitacora& bitacora);

    std::string responder(const std::string& texto);

private:
    TablaRutas& tabla_;
    Bitacora& bitacora_;

    std::string procesar(const Mensaje& msg);
    std::string errorFormato(const Mensaje& msg, const std::string& campo, const std::string& valor);
};

#endif
