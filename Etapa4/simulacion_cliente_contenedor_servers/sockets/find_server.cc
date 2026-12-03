//./find_server [ip_broadcast] [puerto_tcp_propio] [segundos_espera] [segundos_activo]
//ejemplo en la isla 4: ./find_server 172.16.123.79 8080

#include <iostream>
#include <string>
#include <thread>
#include <atomic>
#include <chrono>
#include <arpa/inet.h>
#include "Socket.h"
#include "protocolo.h"
#include "broadcast_isla.h"

const int PUERTO_UDP_INTERM = 9091;    
const int PUERTO_UDP_SERVER = 9092;   
const int INTENTOS = 3;

const std::string SERVIDOR = "SERV_00";
const std::string INTERMEDIARIO = "INT_04";

std::atomic<bool> seguir(true);

//hilo que con recvFrom la solicitud del servidor y le contesta por unicast
void escucharServidor(int puertoTCP) {
    Socket udp('d');
    udp.Bind(PUERTO_UDP_INTERM);
    udp.TiempoEspera(1); //revisar "seguir" cada segundo

    while (seguir) {
        char buffer[512];
        struct sockaddr_in origen;
        size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
        if (n == 0) continue;//se vencio el segundo, no llego nada
        buffer[n] = '\0';

        MensajeV2 msg = parsearMensaje(buffer);
        if (msg.tipo != "80") continue; //solo atiende "busco intermediario"

        logProtocolo(buffer);
        std::string resp = construirMensaje(INTERMEDIARIO, SERVIDOR, "81", {std::to_string(puertoTCP)});
        udp.sendTo(resp.c_str(), resp.size(), &origen);
        logProtocolo(resp);
    }
}

int main(int argc, char** argv) {
    std::string ipBroadcast = (argc >= 2) ? argv[1] : "172.16.123.79";
    int puertoTCP = (argc >= 3) ? std::stoi(argv[2]) : 8080;
    int espera = (argc >= 4) ? std::stoi(argv[3]) : 5; //segundos por intento
    int activo = (argc >= 5) ? std::stoi(argv[4]) : 10; //segundos que sigue atendiendo despues

    //nada de 255.255.255.255, solo la red de la isla
    if (!broadcastPermitido(ipBroadcast)) {
        std::cerr << "ip_broadcast no permitida: " << ipBroadcast << " (tiene que empezar con 172.16.123.)" << std::endl;
        return 1;
    }

    try {
        std::thread hilo(escucharServidor, puertoTCP);

        Socket udp('d');
        udp.HabilitarBroadcast();
        udp.TiempoEspera(espera);
        struct sockaddr_in destino;
        VSocket::ArmarDireccion(ipBroadcast.c_str(), PUERTO_UDP_SERVER, &destino);

        bool encontrado = false;
        for (int intento = 1; intento <= INTENTOS && !encontrado; ++intento) {
            std::string peticion = construirMensaje(INTERMEDIARIO, "BROADCAST", "82");
            udp.sendTo(peticion.c_str(), peticion.size(), &destino);
            std::cout << "intento " << intento << ": " << peticion << " -> " << ipBroadcast << std::endl;

            char buffer[512];
            struct sockaddr_in origen;
            size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
            if (n == 0) continue;       // sin respuesta, se reintenta
            buffer[n] = '\0';

            MensajeV2 msg = parsearMensaje(buffer);
            if (msg.tipo == "83" && !msg.campos.empty()) {
                char ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &origen.sin_addr, ip, sizeof(ip));
                std::cout << "servidor de productos encontrado en " << ip << ":" << msg.campos[0] << std::endl;
                encontrado = true;
            }
        }
        if (!encontrado) std::cout << "no se encontro al servidor de productos" << std::endl;

        //sigue atendiendo un rato para que el servidor de productos tambien pueda encontrar al intermediario
        std::this_thread::sleep_for(std::chrono::seconds(activo));
        seguir = false;
        hilo.join();
        return encontrado ? 0 : 1;
    } catch (const std::exception& e) {
        seguir = false;
        std::cerr << "error: " << e.what() << std::endl;
        return 1;
    }
}
