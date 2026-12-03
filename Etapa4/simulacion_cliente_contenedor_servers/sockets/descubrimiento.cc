#include "descubrimiento.h"
#include "protocolo.h"
#include "Socket.h"
#include "bitacora.h"

#include <iostream>
#include <arpa/inet.h>

static std::string ipDe(const struct sockaddr_in& a) {
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &a.sin_addr, ip, sizeof(ip));
    return ip;
}

void escucharServidores(const std::string& miId, int puertoRegistro, std::atomic<bool>& seguir) {
    try {
        Socket udp('d');
        udp.Bind(PUERTO_UDP_INTERM);
        udp.TiempoEspera(1); //para revisar "seguir" cada segundo

        while (seguir) {
            char buffer[512];
            struct sockaddr_in origen;
            size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
            if (n == 0) continue;
            buffer[n] = '\0';

            MensajeV2 msg = parsearMensaje(buffer);
            if (msg.tipo != "80") continue; //solo atiende "busco intermediario"

            std::string resp = construirMensaje(miId, msg.origen, "81", {std::to_string(puertoRegistro)});
            udp.sendTo(resp.c_str(), resp.size(), &origen);
            std::cout << "[Descubrimiento] " << msg.origen << " (" << ipDe(origen) << ") me busco, le conteste" << std::endl;
            bitacoraRegistrar("DESCUBRIMIENTO", msg.origen + " (" + ipDe(origen) + ") me busco por broadcast, le conteste");
        }
    } catch (const std::exception& e) {
        std::cerr << "[Descubrimiento] hilo del intermediario: " << e.what() << std::endl;
    }
}

void llamarServidores(const std::string& miId, const std::string& ipBroadcast, int puertoRegistro) {
    if (!broadcastPermitido(ipBroadcast)) {
        std::cerr << "[Descubrimiento] broadcast no permitido: " << ipBroadcast << std::endl;
        return;
    }
    try {
        Socket udp('d');
        udp.HabilitarBroadcast();
        struct sockaddr_in destino;
        VSocket::ArmarDireccion(ipBroadcast.c_str(), PUERTO_UDP_SERVER, &destino);
        std::string peticion = construirMensaje(miId, "BROADCAST", "82", {std::to_string(puertoRegistro)});
        udp.sendTo(peticion.c_str(), peticion.size(), &destino);
        std::cout << "[Descubrimiento] busco servidores en " << ipBroadcast << std::endl;
        bitacoraRegistrar("DESCUBRIMIENTO", "busque servidores por broadcast en " + ipBroadcast);
    } catch (const std::exception& e) {
        std::cerr << "[Descubrimiento] no se pudo mandar el broadcast: " << e.what() << std::endl;
    }
}

bool hayOtroIntermediario(const std::string& miId, const std::string& ipBroadcast, std::string& ip) {
    if (!broadcastPermitido(ipBroadcast)) return false;
    try {
        Socket udp('d');
        udp.HabilitarBroadcast();
        udp.TiempoEspera(1);
        struct sockaddr_in destino;
        VSocket::ArmarDireccion(ipBroadcast.c_str(), PUERTO_UDP_INTERM, &destino);

        for (int intento = 1; intento <= 2; ++intento) {
            std::string peticion = construirMensaje(miId, "BROADCAST", "80");
            udp.sendTo(peticion.c_str(), peticion.size(), &destino);

            char buffer[512];
            struct sockaddr_in origen;
            size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
            if (n == 0) continue; //nadie contesto, se reintenta
            buffer[n] = '\0';

            MensajeV2 msg = parsearMensaje(buffer);
            if (msg.tipo == "81") { //solo un intermediario contesta 81
                ip = ipDe(origen);
                return true;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[Descubrimiento] error buscando otro intermediario: " << e.what() << std::endl;
    }
    return false;
}

bool buscarIntermediario(const std::string& miId, const std::string& ipBroadcast, int segundosPorIntento,
                         int intentos, std::string& ip, int& puertoRegistro) {
    if (!broadcastPermitido(ipBroadcast)) {
        std::cerr << "[Descubrimiento] broadcast no permitido: " << ipBroadcast << std::endl;
        return false;
    }
    try {
        Socket udp('d');
        udp.HabilitarBroadcast();
        udp.TiempoEspera(segundosPorIntento);
        struct sockaddr_in destino;
        VSocket::ArmarDireccion(ipBroadcast.c_str(), PUERTO_UDP_INTERM, &destino);

        for (int intento = 1; intento <= intentos; ++intento) {
            std::string peticion = construirMensaje(miId, "BROADCAST", "80");
            udp.sendTo(peticion.c_str(), peticion.size(), &destino);
            std::cout << "[Descubrimiento] intento " << intento << ": busco al intermediario en " << ipBroadcast << std::endl;

            char buffer[512];
            struct sockaddr_in origen;
            size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
            if (n == 0) continue; //sin respuesta, se reintenta
            buffer[n] = '\0';

            MensajeV2 msg = parsearMensaje(buffer);
            if (msg.tipo == "81" && !msg.campos.empty()) {
                ip = ipDe(origen);
                puertoRegistro = std::stoi(msg.campos[0]);
                return true;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[Descubrimiento] error buscando al intermediario: " << e.what() << std::endl;
    }
    return false;
}

void escucharIntermediario(const std::string& miId, int puertoTCP, std::atomic<bool>& seguir,
                           std::function<void(const std::string&, int)> alSolicitar) {
    try {
        Socket udp('d');
        udp.Bind(PUERTO_UDP_SERVER);
        udp.TiempoEspera(1);

        while (seguir) {
            char buffer[512];
            struct sockaddr_in origen;
            size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
            if (n == 0) continue;
            buffer[n] = '\0';

            MensajeV2 msg = parsearMensaje(buffer);
            if (msg.tipo != "82") continue; //solo atiende "busco servidores"

            std::string resp = construirMensaje(miId, msg.origen, "83", {std::to_string(puertoTCP)});
            udp.sendTo(resp.c_str(), resp.size(), &origen);

            //si el 82 trae el puerto de registro, el servidor se registra de nuevo
            if (!msg.campos.empty()) alSolicitar(ipDe(origen), std::stoi(msg.campos[0]));
        }
    } catch (const std::exception& e) {
        std::cerr << "[Descubrimiento] hilo del servidor: " << e.what() << std::endl;
    }
}