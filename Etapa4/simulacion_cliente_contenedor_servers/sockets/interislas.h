#pragma once
#include <string>
#include <vector>
#include <atomic>
#include "VSocket.h"

//protocolo mancomunado: anuncios por UDP (60, 61) y datos por TCP (10, 20, 50, 40), los dos en el 9090
const int PUERTO_ISLAS = 9090;

//otra isla que se anuncio
struct IslaConocida { std::string id; std::string ip; int puerto; bool activa; };

//ip de este equipo en la red privada de la isla ("" si no se pudo saber)
std::string ipPropia();

//manda un 60 a la direccion broadcast de cada isla
void anunciarse(const std::string& miId, const std::string& miIp, int miPuertoTCP);

//cambio en mi isla (un servidor de productos se registro, se dio de baja o se cayo): lo notifico con un 60 nuevo a las otras islas
void notificarCambio(const std::string& miId, const std::string& miIp, int miPuertoTCP, const std::string& motivo);

//un hilo por cada otra isla: mientras no se conozca su intermediario le repite mi anuncio a su broadcast
void vigilarIslas(const std::string& miId, const std::string& miIp, int miPuertoTCP, std::atomic<bool>& seguir);

//manda un 61 a todas las islas, para que me saquen de su tabla
void anunciarBaja(const std::string& miId);

//hilo: espera 60 y 61 por UDP, llena la tabla de islas y contesta con mi 60 a la que no conocia
void escucharIslas(const std::string& miId, const std::string& miIp, int miPuertoTCP, std::atomic<bool>& seguir);

//todas las islas que se anunciaron, tambien las inhabilitadas
std::vector<IslaConocida> todasLasIslas();

//islas que se anunciaron y no han fallado
std::vector<IslaConocida> islasActivas();

//false si la isla ya no esta (baja o fallo)
bool islaActiva(const std::string& id);

//lee un mensaje de otra isla: hasta el \n, hasta que cierre, o hasta que se venza la espera (lo leido hasta ahi vale)
std::string leerMensajeIsla(VSocket* conexion);

//una conexion TCP, una linea, una respuesta. si falla, la isla queda inactiva y devuelve ""
std::string consultarIsla(const IslaConocida& isla, const std::string& mensaje);
