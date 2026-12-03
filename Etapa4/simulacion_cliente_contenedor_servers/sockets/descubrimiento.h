#pragma once
#include <string>
#include <atomic>
#include <functional>
#include "broadcast_isla.h"

const int PUERTO_UDP_INTERM = 9091; 
const int PUERTO_UDP_SERVER = 9092; 

//intermediario: hilo que contesta 80 con 81 (cuerpo del hilo, termina cuando seguir pasa a false)
void escucharServidores(const std::string& miId, int puertoRegistro, std::atomic<bool>& seguir);

//intermediario: manda un 82 a la direccion broadcast para que los servidores ya levantados se registren
void llamarServidores(const std::string& miId, const std::string& ipBroadcast, int puertoRegistro);

//intermediario: manda un 80 por broadcast antes de abrir su escucha, si alguien contesta 81 ya hay un intermediario en la isla
bool hayOtroIntermediario(const std::string& miId, const std::string& ipBroadcast, std::string& ip);

//servidor: manda 80 y espera el 81, devuelve la ip (de quien contesto) y el puerto de registro
bool buscarIntermediario(const std::string& miId, const std::string& ipBroadcast, int segundosPorIntento,
                         int intentos, std::string& ip, int& puertoRegistro);

//servidor: hilo que espera el 82 del intermediario, le contesta 83 y avisa con alSolicitar(ip, puertoRegistro)
void escucharIntermediario(const std::string& miId, int puertoTCP, std::atomic<bool>& seguir,
                           std::function<void(const std::string&, int)> alSolicitar);
