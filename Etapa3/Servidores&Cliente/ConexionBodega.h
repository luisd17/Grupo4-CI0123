#ifndef CONEXIONBODEGA_H
#define CONEXIONBODEGA_H

#include <string>

//manda mensajes al servidor de productos, una conexion por mensaje
class ConexionBodega {
public:
    ConexionBodega(const std::string& ip, int puerto);

    //false si nunca contesto, reintentos dice cuantas veces se reintento
    bool enviar(const std::string& mensaje, std::string& respuesta, int& reintentos);

private:
    std::string ip_;
    int puerto_;

    bool intentarUnaVez(const std::string& mensaje, std::string& respuesta);
};

#endif