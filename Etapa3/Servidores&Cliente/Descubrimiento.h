#ifndef DESCUBRIMIENTO_H
#define DESCUBRIMIENTO_H

#include <string>
#include <functional>

#include "Bitacora.h"

//descubrimiento por broadcast (80 al 83), por UDP porque no se conoce la direccion del otro
//cada lado tiene un hilo esperando solicitudes, la respuesta va directo a quien pregunto

//intermediario: hilo que contesta cada 80 con un 81
void escucharServidores(int puertoRegistro, Bitacora* bitacora);

//intermediario: manda un 82 para que los servidores que ya corren se registren
void llamarServidores(const std::string& ipBroadcast, int puertoRegistro, Bitacora* bitacora);

//servidor: manda el 80 y espera el 81, deja en ip a quien contesto
bool buscarIntermediario(const std::string& miId, const std::string& ipBroadcast, int intentos,
                         std::string& ip, int& puertoRegistro, Bitacora* bitacora);

//servidor: hilo que espera el 82, contesta 83 y llama a alSolicitar
void escucharIntermediario(const std::string& miId, int puerto, Bitacora* bitacora,
                           std::function<void(const std::string&, int)> alSolicitar);

//broadcast de la red de esa ip (172.16.123.67 - 172.16.123.79), "" si no se encuentra
std::string broadcastDe(const std::string& ip);

#endif
