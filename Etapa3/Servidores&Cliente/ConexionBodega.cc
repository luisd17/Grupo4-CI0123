#include "ConexionBodega.h"
#include "SSLSocket.h"
#include "Protocolo.h"
#include "CanalInterno.h"
#include <chrono>
#include <thread>
#include <stdexcept>

static const int REINTENTOS = 2;           //intentos extra
static const int SEGUNDOS_ESPERA = 3;      //espera maxima de connect y read
static const int MILISEGUNDOS_ENTRE_INTENTOS = 500;

ConexionBodega::ConexionBodega(const std::string& ip, int puerto) : ip_(ip), puerto_(puerto) {}

bool ConexionBodega::enviar(const std::string& mensaje, std::string& respuesta, int& reintentos) {
    for (reintentos = 0; reintentos <= REINTENTOS; reintentos++) {
        if (reintentos > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(MILISEGUNDOS_ENTRE_INTENTOS));
        }
        if (intentarUnaVez(mensaje, respuesta)) return true;
    }
    reintentos = REINTENTOS;
    return false;
}

bool ConexionBodega::intentarUnaVez(const std::string& mensaje, std::string& respuesta) {
    try {
        SSLSocket conexion;
        conexion.SetTimeout(SEGUNDOS_ESPERA);
        conexion.Connect(ip_.c_str(), puerto_);

        //va por tls, una linea por mensaje
        enviarMensaje(&conexion, mensaje);
        std::string error;
        return recibirMensaje(&conexion, respuesta, error);

    } catch (const std::exception&) {
        //no conecto, se acabo el tiempo o se corto, cuenta como fallo
        return false;
    }
}