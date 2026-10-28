#ifndef ENRUTADOR_H
#define ENRUTADOR_H

#include <string>
#include <vector>
#include "Protocolo.h"
#include "TablaRutas.h"
#include "Carritos.h"
#include "Bitacora.h"

//servidor que no contesto, para armar el 92
struct FallaServidor {
    std::string servidor;
    int tipo = 0;
    int intentos = 0;
};

struct ProductoRuta {
    std::string nombre;
    std::string precio;
    std::string stock;
    std::string servidor;
};

struct Reserva {
    std::string nombre; 
    std::string precio;
    int reservado = 0;
    std::string servidor;
};

//las usan los mensajes por POST y las paginas por GET
class Enrutador {
public:
    Enrutador(TablaRutas& tabla, Bitacora& bitacora);

    //10: junta las categorias de todos los servidores sin repetir, false si ninguno contesto
    bool categorias(std::vector<std::string>& lista, FallaServidor& falla);

    //20: junta los productos de los servidores que atienden la categoria
    //atendida queda en false si nadie la publico (23), false si ninguno contesto
    bool productos(const std::string& categoria, std::vector<ProductoRuta>& lista, bool& atendida,
                   FallaServidor& falla);

    //30: manda el 50 al servidor donde se vio el producto y luego a los demas, hasta que uno reserve
    //false si ninguno contesto (92), reservado 0 si ninguno lo tenia
    bool reservar(const std::string& producto, const std::string& cantidad, Reserva& reserva, FallaServidor& falla);

    //52: devuelve a cada servidor lo reservado que no se facturo
    void devolver(const std::vector<ItemReservado>& items);

    //manda un mensaje a un servidor, si no contesta lo deshabilita en la tabla
    bool consultar(const ServidorRegistrado& servidor, int tipo, const std::vector<std::string>& campos,
                   Mensaje& respuesta, FallaServidor& falla);

private:
    TablaRutas& tabla_;
    Bitacora& bitacora_;
};

#endif
