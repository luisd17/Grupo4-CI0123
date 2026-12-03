//uso:
//./prueba_broadcast recibir [puerto]
//./prueba_broadcast enviar <ip_broadcast> [puerto] [mensaje]
// ej en la isla 4: ./prueba_broadcast enviar 172.16.123.79 9090

#include <iostream>
#include <string>
#include <cstring>
#include <arpa/inet.h>
#include "Socket.h"
#include "broadcast_isla.h"

void uso(const char* prog) {
    std::cerr << "Uso:\n"
              << "  " << prog << " recibir [puerto]\n"
              << "  " << prog << " enviar <ip_broadcast> [puerto] [mensaje]\n";
}

int main(int argc, char** argv) {
    if (argc < 2) { uso(argv[0]); return 1; }
    std::string modo = argv[1];

    try {
        Socket udp('d');         

        if (modo == "recibir") {
            int puerto = (argc >= 3) ? std::stoi(argv[2]) : 9090;
            udp.Bind(puerto); // todas las interfaces, para ver el broadcast
            udp.TiempoEspera(30); // si en 30 s no llega nada finish
            std::cout << "escuchando en el puerto " << puerto << " (30 s)...\n";

            char buffer[512];
            struct sockaddr_in origen;
            size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
            if (n == 0) {
                std::cout << "no llego nada\n";
                return 1;
            }
            buffer[n] = '\0';
            char ip[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &origen.sin_addr, ip, sizeof(ip));
            std::cout << "recibido de " << ip << ": " << buffer << std::endl;
            return 0;
        }

        if (modo == "enviar") {
            if (argc < 3) { uso(argv[0]); return 1; }
            int puerto = (argc >= 4) ? std::stoi(argv[3]) : 9090;
            std::string mensaje = (argc >= 5) ? argv[4] : "60/1/4/10.1.35.4/9090";

            //nada de 255.255.255.255, solo la red de la isla
            if (!broadcastPermitido(argv[2])) {
                std::cerr << "ip_broadcast no permitida: " << argv[2] << " (tiene que empezar con 172.16.123.)" << std::endl;
                return 1;
            }

            udp.HabilitarBroadcast(); // sin esto sendto falla con broadcast
            struct sockaddr_in destino;
            VSocket::ArmarDireccion(argv[2], puerto, &destino);
            udp.sendTo(mensaje.c_str(), mensaje.size(), &destino);
            std::cout << "enviado a " << argv[2] << ":" << puerto << " -> " << mensaje << std::endl;
            return 0;
        }
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << std::endl;
        return 1;
    }

    uso(argv[0]);
    return 1;
}
