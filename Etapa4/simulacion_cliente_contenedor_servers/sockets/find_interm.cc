//./find_interm [ip_broadcast] [puerto_tcp_propio] [seg_espera] [seg_activo]
//ejemplo en la isla 4: ./find_interm 172.16.123.79 9000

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

const std::string SERVIDOR = "SERV_00"; //id con dos digitos como en las otras islas
const std::string INTERMEDIARIO = "INT_04";

std::atomic<bool> seguir(true);

//hilo espera con recvFrom la request del intermediario y contesta por unicast
void escucharIntermediario(int puertoTCP) {
    Socket udp('d');
    udp.Bind(PUERTO_UDP_SERVER);
    udp.TiempoEspera(1); //revisar "seguir" cada segundo

    while (seguir) {
        char buffer[512];
        struct sockaddr_in origen;
        size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
        if (n == 0) continue; //se vencio el segundo no llego nada
        buffer[n] = '\0';

        MensajeV2 msg = parsearMensaje(buffer);
        if (msg.tipo != "82") continue; //solo atiende busco servidor

        logProtocolo(buffer);
        std::string resp = construirMensaje(SERVIDOR, INTERMEDIARIO, "83", {std::to_string(puertoTCP)});
        udp.sendTo(resp.c_str(), resp.size(), &origen);
        logProtocolo(resp);
    }
}

int main(int argc, char** argv) {
    std::string ipBroadcast = (argc >= 2) ? argv[1] : "172.16.123.79";
    int puertoTCP = (argc >= 3) ? std::stoi(argv[2]) : 9000;
    int espera = (argc >= 4) ? std::stoi(argv[3]) : 5; //segundos por intento
    int activo = (argc >= 5) ? std::stoi(argv[4]) : 10; //segundos que sigue atendiendo despues

    //nada de 255.255.255.255, solo la red de la isla
    if (!broadcastPermitido(ipBroadcast)) {
        std::cerr << "ip_broadcast no permitida: " << ipBroadcast << " (tiene que empezar con 172.16.123.)" << std::endl;
        return 1;
    }

    try {
        std::thread hilo(escucharIntermediario, puertoTCP);

        Socket udp('d');
        udp.HabilitarBroadcast();
        udp.TiempoEspera(espera);
        struct sockaddr_in destino;
        VSocket::ArmarDireccion(ipBroadcast.c_str(), PUERTO_UDP_INTERM, &destino);

        bool encontrado = false;
        for (int intento = 1; intento <= INTENTOS && !encontrado; ++intento) {
            std::string peticion = construirMensaje(SERVIDOR, "BROADCAST", "80");
            udp.sendTo(peticion.c_str(), peticion.size(), &destino);
            std::cout << "intento " << intento << ": " << peticion << " -> " << ipBroadcast << std::endl;

            char buffer[512];
            struct sockaddr_in origen;
            size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
            if (n == 0) continue;       // sin respuesta, se reintenta
            buffer[n] = '\0';

            MensajeV2 msg = parsearMensaje(buffer);
            if (msg.tipo == "81" && !msg.campos.empty()) {
                char ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &origen.sin_addr, ip, sizeof(ip));
                std::cout << "intermediario encontrado en " << ip << ":" << msg.campos[0] << std::endl;
                encontrado = true;
            }
        }
        if (!encontrado) std::cout << "no se encontro al intermediario" << std::endl;

        // sigue atendiendo un rato para que el intermediario tambien pueda encontrar al servidor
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
