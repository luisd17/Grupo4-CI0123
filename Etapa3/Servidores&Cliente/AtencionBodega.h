#ifndef ATENCIONBODEGA_H
#define ATENCIONBODEGA_H

#include <string>
#include "Protocolo.h"
#include "Inventario.h"

//procesa un mensaje del intermediario y arma la respuesta
class AtencionBodega {
public:
    //miId es el SERV_NN 
    AtencionBodega(Inventario& inventario, const std::string& miId);

    std::string responder(const std::string& texto);

private:
    Inventario& inventario_;
    std::string miId_;

    std::string listaCategorias(const std::string& destino);
    std::string listaProductos(const Mensaje& msg, const std::string& destino);
    std::string reservar(const Mensaje& msg, const std::string& destino);
    std::string devolver(const Mensaje& msg, const std::string& destino);
    std::string errorFormato(const std::string& destino, const std::string& tipoOriginal,
                             const std::string& campo, const std::string& valor);
};

#endif
