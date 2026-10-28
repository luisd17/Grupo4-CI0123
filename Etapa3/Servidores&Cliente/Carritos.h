#ifndef CARRITOS_H
#define CARRITOS_H

#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <ctime>
#include <cstdint>

//producto reservado, con el precio que confirmo el servidor
struct ItemReservado {
    std::string producto;
    int cantidad;
    uint32_t precioCentavos;
    std::string servidor;//servidor donde quedo reservado
};

//carrito de cada sesion, en memoria
//lo usan varios hilos, por eso todo pasa por mutex_
class Carritos {
public:
    //sesion nueva con carrito vacio
    int nuevaSesion();

    //sesion de un cliente que usa mensajes del protocolo, se identifica con "origen@ip"
    //si no tenia o ya vencio, se crea una
    int sesionDe(const std::string& clave);

    //revisa la sesion y la marca como usada
    bool existe(int sesion);

    //si el producto ya estaba con el mismo precio se suman las cantidades
    bool agregar(int sesion, const ItemReservado& item);

    //entrega el carrito y lo deja vacio
    bool vaciar(int sesion, std::vector<ItemReservado>& items);

    //borra la sesion y entrega lo reservado
    bool cerrar(int sesion, std::vector<ItemReservado>& items);

    //borra las sesiones sin uso por mas de "segundos" y entrega lo reservado
    std::vector<ItemReservado> cerrarVencidas(int segundos, std::vector<int>& cerradas);

private:
    struct Sesion {
        std::vector<ItemReservado> items;
        time_t ultimoUso;
    };

    std::mutex mutex_;
    std::map<int, Sesion> carritos_;
    std::map<std::string, int> claves_;
    int siguienteSesion_ = 1;
};

#endif
