#include "interislas.h"
#include "protocolo.h"
#include "Socket.h"
#include "bitacora.h"
#include "broadcast_isla.h"

#include <iostream>
#include <mutex>
#include <set>
#include <regex>
#include <ctime>
#include <thread>
#include <chrono>
#include <cstring>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

//broadcast de cada isla (la 4 es la nuestra)
static const char* BROADCAST_ISLAS[] = {"172.16.123.15", "172.16.123.31", "172.16.123.47", "172.16.123.63",
                                        "172.16.123.79", "172.16.123.95", "172.16.123.111"};

static std::vector<IslaConocida> islas;
static std::mutex mtxIslas;

static std::string ipDe(const struct sockaddr_in& a) {
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &a.sin_addr, ip, sizeof(ip));
    return ip;
}

//id de 4 digitos distinto para cada mensaje
static std::string nuevoIdMsg() {
    static std::atomic<int> contador((int)(std::time(nullptr) % 10000));
    char buf[8];
    snprintf(buf, sizeof(buf), "%04d", contador++ % 10000);
    return buf;
}

std::string ipPropia() {
    //connect en UDP no manda nada, solo deja que el sistema escoja la interfaz hacia la red de las islas
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return "";
    struct sockaddr_in destino;
    VSocket::ArmarDireccion("172.16.123.1", PUERTO_ISLAS, &destino);
    std::string ip;
    if (connect(fd, (struct sockaddr*)&destino, sizeof(destino)) == 0) {
        struct sockaddr_in mia;
        socklen_t largo = sizeof(mia);
        if (getsockname(fd, (struct sockaddr*)&mia, &largo) == 0) ip = ipDe(mia);
    }
    close(fd);
    return ip;
}

static std::string mensaje60(const std::string& miId, const std::string& miIp, int miPuertoTCP) {
    return "60/" + nuevoIdMsg() + "/" + miId + "/" + miIp + "/" + std::to_string(miPuertoTCP);
}

static void mandarABroadcast(const std::string& bc, const std::string& mensaje) {
    if (!broadcastPermitido(bc)) return;
    try {
        Socket udp('d');
        udp.HabilitarBroadcast();
        struct sockaddr_in destino;
        VSocket::ArmarDireccion(bc.c_str(), PUERTO_ISLAS, &destino);
        udp.sendTo(mensaje.c_str(), mensaje.size(), &destino);
    } catch (const std::exception& e) {
        std::cerr << "[Islas] no se pudo mandar a " << bc << ": " << e.what() << std::endl;
    }
}

static void mandarABroadcastIslas(const std::string& mensaje) {
    try {
        Socket udp('d');
        udp.HabilitarBroadcast();
        for (const char* bc : BROADCAST_ISLAS) {
            if (!broadcastPermitido(bc)) continue;
            try {
                struct sockaddr_in destino;
                VSocket::ArmarDireccion(bc, PUERTO_ISLAS, &destino);
                udp.sendTo(mensaje.c_str(), mensaje.size(), &destino);
            } catch (const std::exception& e) {
                std::cerr << "[Islas] no se pudo mandar a " << bc << ": " << e.what() << std::endl;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[Islas] no se pudo abrir el socket UDP: " << e.what() << std::endl;
    }
}

void anunciarse(const std::string& miId, const std::string& miIp, int miPuertoTCP) {
    mandarABroadcastIslas(mensaje60(miId, miIp, miPuertoTCP));
    std::cout << "[Islas] anuncio mandado a los broadcast de las islas (" << miIp << ":" << miPuertoTCP << ")" << std::endl;
    bitacoraRegistrar("ISLA", "me anuncie (60) como " + miId + " en " + miIp + ":" + std::to_string(miPuertoTCP));
}

void notificarCambio(const std::string& miId, const std::string& miIp, int miPuertoTCP, const std::string& motivo) {
    if (miIp.empty()) return;
    mandarABroadcastIslas(mensaje60(miId, miIp, miPuertoTCP)); //el ID_MSG es nuevo, asi que no lo descartan como repetido
    size_t activas = islasActivas().size();
    std::cout << "[Islas] cambio en la isla (" << motivo << "), notifique con un 60 a las otras islas (" << activas << " activa(s))" << std::endl;
    bitacoraRegistrar("ISLA", "cambio en la isla (" + motivo + "), notificado con 60, islas activas " + std::to_string(activas));
}

//isla N: su red es 172.16.123.(16*N)/28 y su broadcast el .(16*N+15)
static void hiloDeIsla(const std::string& miId, const std::string& miIp, int miPuertoTCP, int numero, std::atomic<bool>& seguir) {
    char id[8];
    snprintf(id, sizeof(id), "INT_%02d", numero);
    std::string bc = "172.16.123." + std::to_string(16 * numero + 15);
    while (seguir) {
        //si ya la conozco no hace falta insistir, ella me conoce por mi anuncio o por mi respuesta
        if (!islaActiva(id)) mandarABroadcast(bc, mensaje60(miId, miIp, miPuertoTCP));
        for (int i = 0; i < 10 && seguir; ++i) std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}

void vigilarIslas(const std::string& miId, const std::string& miIp, int miPuertoTCP, std::atomic<bool>& seguir) {
    if (miIp.empty() || miId.size() < 6) return;
    int mia = std::atoi(miId.c_str() + 4); //INT_04 -> 4
    for (int n = 0; n <= 6; ++n) {
        if (n == mia) continue;
        std::thread(hiloDeIsla, miId, miIp, miPuertoTCP, n, std::ref(seguir)).detach();
    }
}

void anunciarBaja(const std::string& miId) {
    mandarABroadcastIslas("61/" + miId);
}

std::vector<IslaConocida> islasActivas() {
    std::lock_guard<std::mutex> lock(mtxIslas);
    std::vector<IslaConocida> activas;
    for (auto& i : islas) if (i.activa) activas.push_back(i);
    return activas;
}

std::vector<IslaConocida> todasLasIslas() {
    std::lock_guard<std::mutex> lock(mtxIslas);
    return islas;
}

bool islaActiva(const std::string& id) {
    std::lock_guard<std::mutex> lock(mtxIslas);
    for (auto& i : islas) if (i.id == id) return i.activa;
    return false;
}

//true si la isla era nueva (o estaba inactiva)
static bool registrarIsla(const std::string& id, const std::string& ip, int puerto) {
    std::lock_guard<std::mutex> lock(mtxIslas);
    for (auto& i : islas) {
        if (i.id == id) {
            bool eraNueva = !i.activa || i.ip != ip || i.puerto != puerto;
            i.ip = ip; i.puerto = puerto; i.activa = true;
            return eraNueva;
        }
    }
    islas.push_back({id, ip, puerto, true});
    return true;
}

static void quitarIsla(const std::string& id) {
    std::lock_guard<std::mutex> lock(mtxIslas);
    for (size_t i = 0; i < islas.size(); ++i) {
        if (islas[i].id == id) { islas.erase(islas.begin() + i); return; }
    }
}

static void marcarInactiva(const std::string& id) {
    std::lock_guard<std::mutex> lock(mtxIslas);
    for (auto& i : islas) {
        if (i.id == id && i.activa) {
            i.activa = false;
            std::cout << "[Islas] " << id << " inhabilitada" << std::endl;
            bitacoraRegistrar("ISLA", id + " inhabilitada por error en la consulta");
        }
    }
}

void escucharIslas(const std::string& miId, const std::string& miIp, int miPuertoTCP, std::atomic<bool>& seguir) {
    static const std::regex RE_ID_MSG("^[0-9]{4}$");
    static const std::regex RE_ID_ISLA("^INT_[0-9]{2}$");
    static const std::regex RE_IP("^([0-9]{1,3}\\.){3}[0-9]{1,3}$");
    static const std::regex RE_PUERTO("^[0-9]{1,5}$");

    try {
        Socket udp('d');
        udp.Bind(PUERTO_ISLAS);
        udp.TiempoEspera(1); //para revisar "seguir" cada segundo
        std::set<std::string> vistos; //id_isla + id_msg, para descartar ecos y repetidos

        while (seguir) {
            char buffer[512];
            struct sockaddr_in origen;
            size_t n = udp.recvFrom(buffer, sizeof(buffer) - 1, &origen);
            if (n == 0) continue;
            buffer[n] = '\0';

            auto campos = splitV2(buffer, '/');
            if (campos.empty()) continue;

            if (campos[0] == "61" && campos.size() == 2 && std::regex_match(campos[1], RE_ID_ISLA)) {
                if (campos[1] == miId) continue;
                quitarIsla(campos[1]);
                std::cout << "[Islas] baja de " << campos[1] << std::endl;
                bitacoraRegistrar("ISLA", "baja (61) de " + campos[1]);
                continue;
            }

            if (campos[0] != "60") continue; //solo ANNOUNCE
            if (campos.size() != 5 || !std::regex_match(campos[1], RE_ID_MSG) || !std::regex_match(campos[2], RE_ID_ISLA)
                || !std::regex_match(campos[3], RE_IP) || !std::regex_match(campos[4], RE_PUERTO)) {
                bitacoraRegistrar("ERROR", std::string("60 malformado desde ") + ipDe(origen));
                continue;
            }
            if (campos[2] == miId) continue; //mi propio broadcast
            if (vistos.size() > 1000) vistos.clear();
            if (!vistos.insert(campos[2] + campos[1]).second) continue; //ya lo vi

            int puerto = std::stoi(campos[4]);
            if (registrarIsla(campos[2], campos[3], puerto)) {
                std::cout << "[Islas] " << campos[2] << " en " << campos[3] << ":" << puerto << std::endl;
                bitacoraRegistrar("ISLA", "descubri a " + campos[2] + " en " + campos[3] + ":" + std::to_string(puerto));
                //a la isla nueva le contesto con mi anuncio para que tambien me conozca (unicast)
                if (!miIp.empty()) {
                    try {
                        struct sockaddr_in destino;
                        VSocket::ArmarDireccion(campos[3].c_str(), PUERTO_ISLAS, &destino);
                        std::string resp = mensaje60(miId, miIp, miPuertoTCP);
                        udp.sendTo(resp.c_str(), resp.size(), &destino);
                    } catch (const std::exception& e) {
                        std::cerr << "[Islas] no pude contestarle a " << campos[2] << ": " << e.what() << std::endl;
                    }
                }
            } else {
                //isla que ya conocia: el 60 es aviso de que algo cambio, sus categorias se vuelven a pedir (10) en la proxima consulta
                std::cout << "[Islas] aviso de cambio de " << campos[2] << ", se vuelven a pedir sus categorias" << std::endl;
                bitacoraRegistrar("ISLA", "aviso de cambio (60) de " + campos[2] + ", sus categorias se leen de nuevo");
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[Islas] hilo de anuncios: " << e.what() << std::endl;
    }
}

std::string leerMensajeIsla(VSocket* conexion) {
    std::string msg;
    char c;
    try {
        for (;;) {
            size_t n = conexion->Read(&c, 1);
            if (n == 0 || c == '\n') break;
            msg += c;
        }
    } catch (const std::exception&) {
        //se vencio la espera: hay isla que manda el mensaje sin \n y espera la respuesta
    }
    while (!msg.empty() && msg.back() == '\r') msg.pop_back();
    return msg;
}

std::string consultarIsla(const IslaConocida& isla, const std::string& mensaje) {
    try {
        Socket tcp('s');
        tcp.TiempoEspera(5); //timeout recomendado por el protocolo
        if (tcp.Connect(isla.ip.c_str(), isla.puerto) != 0) throw std::runtime_error("Connect fallo");
        std::string linea = mensaje + "\n";
        tcp.Write(linea.c_str());
        std::string resp = leerMensajeIsla(&tcp);
        if (resp.empty()) throw std::runtime_error("sin respuesta");
        return resp;
    } catch (const std::exception& e) {
        std::cerr << "[Islas] no se pudo hablar con " << isla.id << " (" << isla.ip << ":" << isla.puerto << "): " << e.what() << "\n";
        bitacoraRegistrar("ERROR", "no se pudo hablar con la isla " + isla.id + " en " + isla.ip + ":" + std::to_string(isla.puerto));
        marcarInactiva(isla.id);
        return "";
    }
}
