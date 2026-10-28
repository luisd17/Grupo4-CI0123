#ifndef BITACORA_H
#define BITACORA_H

#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <fstream>

//registro de eventos, cada uno queda en archivo, terminal y memoria 
class Bitacora {
public:
    Bitacora(const std::string& ruta, const std::string& componente);

    //evento interno, tipo es una palabra corta (INICIO, SESION, FACTURA, ERROR)
    void registrar(const std::string& tipo, const std::string& detalle);

    //mensaje del protocolo, el estado sale del tipo (90, 91, 92 u OK)
    void mensaje(const std::string& texto, const std::string& detalle = "");

    //mensaje que no se pudo entregar, estado 92
    void falloComunicacion(const std::string& origen, const std::string& destino, int tipo, const std::string& detalle);

    //los n mensajes mas recientes, del mas nuevo al mas viejo
    std::vector<std::string> ultimos(int n);

    //lineas con numero >= desde, siguiente queda con el que sigue
    std::vector<std::string> desde(long desde, long& siguiente);

private:
    static const size_t MAX_EN_MEMORIA = 1000;
    std::mutex mutex_;
    std::ofstream archivo_;
    std::string componente_;
    std::deque<std::string> lineas_;
    std::deque<std::string> eventos_;//formato del 78
    long siguiente_ = 1;

    void anotar(const std::string& tipo, const std::string& detalle);
    void evento(const std::string& origen, const std::string& destino, int tipo, const std::string& estado,
                const std::string& detalle);
};

#endif
