#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <cstdlib>
#include <csignal>
#include <chrono>
#include <mutex>
#include <atomic>

#include "Socket.h"
#include "protocolo.h"
#include "bodega.h"
#include "descubrimiento.h"
#include "SSLSocket.h"
#include "certificado.h"
#include "bitacora.h"

//servidor de productos, se comunica con Bodega y le contesta a Intermediario por SSL

static const char* CERT_FILE = "certificados/ci0123.pem";
static const char* KEY_FILE  = "certificados/ci0123.pem";
static const std::string INTERMEDIARIO = "INT_04";
static std::string MI_ID = "SERV";

//donde esta el intermediario ahora
static std::string hostIntermediario;
static int puertoRegistro = 0;
static bool registrado = false;
static std::mutex mtxRegistro;

//manda una linea al intermediario por SSL y devuelve su respuesta (vacia si no se pudo)
static std::string hablarConIntermediario(const std::string& host, int puerto, const std::string& mensaje) {
    VSocket* sock = nullptr;
    try {
        sock = new SSLSocket(false);
        if (sock->Connect(host.c_str(), puerto) != 0) throw std::runtime_error("Connect fallo");
        std::string linea = mensaje + "\n";
        sock->Write(linea.c_str());
        std::string respuesta = leerLineaProtocolo([sock](void* buf, size_t n) -> size_t {
            return sock->Read(buf, n);
        });
        delete sock;
        return respuesta;
    } catch (const std::exception&) {
        if (sock) delete sock;
        return "";
    }
}

//84 REGISTER: publica el id, el puerto y las categorias; reintenta por si el intermediario aun no esta
static bool registrarse(const std::string& host, int puertoRegistro, int miPuerto, const std::vector<std::string>& categorias) {
    std::string lista;
    for (size_t i = 0; i < categorias.size(); ++i) {
        lista += categorias[i];
        if (i + 1 < categorias.size()) lista += ",";
    }
    std::string msg = construirMensaje(MI_ID, INTERMEDIARIO, "84", {MI_ID, std::to_string(miPuerto), lista});

    for (int intento = 1; intento <= 5; ++intento) {
        MensajeV2 r = parsearMensaje(hablarConIntermediario(host, puertoRegistro, msg));
        if (r.tipo == "86") { bitacoraRegistrar("REGISTRO", "registrado en " + host + ":" + std::to_string(puertoRegistro)); return true; }
        if (r.tipo == "90") { //el intermediario lo rechazo, reintentar no sirve
            std::cerr << "[ServidorProductos] el intermediario rechazo el registro (categoria repetida en la isla)\n";
            bitacoraRegistrar("ERROR", "registro rechazado por " + host + " (categoria repetida)");
            return false;
        }
        std::cerr << "[ServidorProductos] registro sin respuesta (intento " << intento << "), reintentando...\n";
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
    return false;
}

//atiende una conexion del intermediario, linea entra y linea sale
static void atenderIntermediario(VSocket* conexion, Bodega* bodega) {
    try {
        std::string linea = leerLineaProtocolo([conexion](void* buf, size_t n) -> size_t {
            return conexion->Read(buf, n);
        });

        if (!linea.empty()) {
            MensajeV2 m = parsearMensaje(linea);
            std::string respuesta;
            if (m.tipo == "87") {
                //87: el intermediario (o el cliente administrativo) pide las ultimas n lineas de mi bitacora, 88 las devuelve
                int n = (!m.campos.empty() && std::all_of(m.campos[0].begin(), m.campos[0].end(), ::isdigit) && !m.campos[0].empty()) ? std::stoi(m.campos[0]) : 20;
                auto lineas = bitacoraUltimas(n);
                std::vector<std::string> campos = {std::to_string(lineas.size())};
                campos.insert(campos.end(), lineas.begin(), lineas.end());
                respuesta = construirMensaje(MI_ID, m.origen, "88", campos);
            } else {
                std::string detalle = m.origen + " pide " + m.tipo;
                for (auto& c : m.campos) detalle += " " + c;
                bitacoraRegistrar("CONSULTA", detalle);
                respuesta = bodega->procesarMensaje(linea);
                if (parsearMensaje(respuesta).tipo == "90") bitacoraRegistrar("ERROR", "respuesta 90 a " + m.origen + " por " + m.tipo);
            }
            std::string salida = respuesta + "\n";
            conexion->Write(salida.c_str());
        }
    } catch (const std::exception& e) {
        //si el intermediario cierra de la nada, no se cae
        std::cerr << "[ServidorProductos] error atendiendo al intermediario: " << e.what() << "\n";
    }
    conexion->Close();
    delete conexion;
}

//"-" en un argumento opcional = no se pasa
static const char* opcional(const char* arg) {
    return std::string(arg) == "-" ? nullptr : arg;
}

int main(int argc, char** argv) {
    if (argc < 5 || argc > 7) {
        std::cerr << "Uso: " << argv[0] << " <puerto> <archivo_bodega.dat> <host_intermediario|auto> <puerto_registro|-> [ip_red_privada|-] [ip_broadcast]\n"
                     "  con \"auto\" el intermediario se busca por broadcast (hay que pasar ip_broadcast)\n";
        return 1;
    }

    int puerto = std::atoi(argv[1]);
    std::string archivo = argv[2];
    std::string host = argv[3];
    //ip de la privada
    const char* ipPrivada = (argc >= 6) ? opcional(argv[5]) : nullptr;
    //direccion de broadcast de la isla (ej. 172.16.123.79)
    const char* ipBroadcast = (argc == 7) ? opcional(argv[6]) : nullptr;
    //id con dos digitos (SERV_NN) como en las otras islas, sale de los dos ultimos digitos del puerto
    char nn[8]; snprintf(nn, sizeof(nn), "%02d", puerto % 100);
    MI_ID = std::string("SERV_") + nn;
    bitacoraAbrir("datos/bitacora_" + MI_ID + ".log"); //cada servidor tiene su bitacora

    //nada de 255.255.255.255, solo la red de la isla
    if (ipBroadcast != nullptr && !broadcastPermitido(ipBroadcast)) {
        std::cerr << "ip_broadcast no permitida: " << ipBroadcast << " (tiene que empezar con 172.16.123.)\n";
        return 1;
    }

    if (host == "auto" && ipBroadcast == nullptr) {
        std::cerr << "Con \"auto\" hay que pasar la ip_broadcast\n";
        return 1;
    }

    exigirCertificado(CERT_FILE);
    Bodega bodega(archivo);

    //las senales se bloquean antes de crear hilos, y un hilo las espera para darse de baja
    sigset_t senales;
    sigemptyset(&senales);
    sigaddset(&senales, SIGINT);
    sigaddset(&senales, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &senales, nullptr);
    std::thread([senales]() {
        int recibida;
        sigwait(&senales, &recibida);
        std::lock_guard<std::mutex> lock(mtxRegistro);
        if (registrado) {
            std::string baja = construirMensaje(MI_ID, INTERMEDIARIO, "85", {MI_ID});
            hablarConIntermediario(hostIntermediario, puertoRegistro, baja);
            std::cout << "\nBaja enviada al intermediario, cerrando" << std::endl;
            bitacoraRegistrar("BAJA", "baja enviada al intermediario " + hostIntermediario);
        }
        bitacoraRegistrar("PARADA", MI_ID + " se detuvo");
        std::_Exit(0);
    }).detach();

    //socket de listen con SSL: el intermediario consulta por un canal cifrado
    VSocket* s1 = new SSLSocket((char*)CERT_FILE, (char*)KEY_FILE, false);
    s1->Bind(puerto, ipPrivada);
    s1->MarkPassive(10);

    bitacoraRegistrar("ARRANQUE", MI_ID + " en el puerto " + std::to_string(puerto) + " con " + archivo);
    std::cout << "-- Servidor de productos " << MI_ID << " --" << std::endl;
    std::cout << "Listening en " << (ipPrivada ? ipPrivada : "todas las interfaces") << ":" << puerto << std::endl;
    std::cout << "Archivo: " << archivo << std::endl;
    std::cout << "Categorias: ";
    for (auto& c : bodega.categorias()) std::cout << c << " ";
    std::cout << std::endl;

    //hilo que espera al intermediario por broadcast. Arranca desde el principio: si el intermediario
    //se levanta despues (o se reinicia), nos llama con un 82 y nos registramos
    static std::atomic<bool> seguir(true);
    if (ipBroadcast != nullptr) {
        std::thread(escucharIntermediario, MI_ID, puerto, std::ref(seguir),
            [&bodega, puerto](const std::string& ip, int puertoReg) {
                if (registrarse(ip, puertoReg, puerto, bodega.categorias())) {
                    std::lock_guard<std::mutex> lock(mtxRegistro);
                    hostIntermediario = ip;
                    puertoRegistro = puertoReg;
                    registrado = true;
                    std::cout << "Intermediario me llamo, registrado de nuevo en " << ip << ":" << puertoReg << std::endl;
                }
            }).detach();
    }

    if (host == "auto") {
        //con "auto" se busca al intermediario por broadcast
        std::string ip;
        int puertoEncontrado = 0;
        if (buscarIntermediario(MI_ID, ipBroadcast, 2, 3, ip, puertoEncontrado)) {
            std::cout << "Intermediario encontrado en " << ip << ":" << puertoEncontrado << std::endl;
            if (registrarse(ip, puertoEncontrado, puerto, bodega.categorias())) {
                std::lock_guard<std::mutex> lock(mtxRegistro);
                hostIntermediario = ip;
                puertoRegistro = puertoEncontrado;
                registrado = true;
                std::cout << "Registrado en el intermediario " << ip << ":" << puertoEncontrado << std::endl;
            }
        } else {
            //si el intermediario todavia no existe no se cierra: sigue buscando y, si el intermediario
            //arranca despues, el 82 que manda al arrancar lo registra
            std::cout << "No se encontro al intermediario por broadcast, sigo esperando (cada 10 s lo vuelvo a buscar)" << std::endl;
            std::string bc = ipBroadcast;
            std::thread([bc, puerto, &bodega]() {
                for (;;) {
                    std::this_thread::sleep_for(std::chrono::seconds(10));
                    {
                        std::lock_guard<std::mutex> lock(mtxRegistro);
                        if (registrado) return; //ya me registro por otro lado (el 82 del intermediario)
                    }
                    std::string ipEncontrada;
                    int puertoEncontrado = 0;
                    if (!buscarIntermediario(MI_ID, bc, 2, 3, ipEncontrada, puertoEncontrado)) continue;
                    std::cout << "Intermediario encontrado en " << ipEncontrada << ":" << puertoEncontrado << std::endl;
                    if (registrarse(ipEncontrada, puertoEncontrado, puerto, bodega.categorias())) {
                        std::lock_guard<std::mutex> lock(mtxRegistro);
                        hostIntermediario = ipEncontrada;
                        puertoRegistro = puertoEncontrado;
                        registrado = true;
                        std::cout << "Registrado en el intermediario " << ipEncontrada << ":" << puertoEncontrado << std::endl;
                        return;
                    }
                }
            }).detach();
        }
    } else {
        //con host fijo se registra directo y si no se puede, no tiene sentido seguir
        hostIntermediario = host;
        puertoRegistro = std::atoi(argv[4]);
        if (registrarse(hostIntermediario, puertoRegistro, puerto, bodega.categorias())) {
            std::lock_guard<std::mutex> lock(mtxRegistro);
            registrado = true;
            std::cout << "Registrado en el intermediario " << hostIntermediario << ":" << puertoRegistro << std::endl;
        } else {
            std::cerr << "No se pudo registrar en el intermediario " << hostIntermediario << ":" << puertoRegistro << std::endl;
            return 1;
        }
    }

    for (;;) {

        int rawFd = s1->WaitForConnection(); //solo aceptar la conexion, el saludo TLS va en el hilo
        if (rawFd == -1) continue;
        std::thread([rawFd, s1, &bodega]() {
            try {
                VSocket* conexion = s1->CompletarConexion(rawFd);
                if (conexion == nullptr) {
                    std::cerr << "[ServidorProductos] SSL fallido con una conexion\n";
                    return;
                }
                atenderIntermediario(conexion, &bodega);
            } catch (const std::exception& e) {
                std::cerr << "[ServidorProductos] conexion fallo: " << e.what() << "\n";
            }
        }).detach();
    }
}