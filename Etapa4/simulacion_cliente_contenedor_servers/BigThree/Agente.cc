#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <thread>
#include <mutex>
#include <chrono>
#include <cstdlib>
#include <csignal>
#include <filesystem>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>

#include "Socket.h"
#include "protocolo.h"
#include "SSLSocket.h"
#include "certificado.h"

//agente: corre en cada PC y recibe ordenes del cliente administrativo (iniciar, apagar, reiniciar, estado)
//por SSL. Mensaje: ADM|AGENTE/70/<clave>/<accion>/<nodo>, respuesta: AGENTE|ADM/71/<texto> o 90

static const char* CERT_FILE = "certificados/ci0123.pem";
static const char* KEY_FILE  = "certificados/ci0123.pem";

//lo que dice agente.conf
struct Nodo { std::string comando; std::vector<std::string> args; std::string programa; };
static std::map<std::string, Nodo> nodos; //"intermediario" o "servidor"
static std::string clave = "isla4";
static std::mutex mtxAgente; //una orden a la vez

//agente.conf: clave=xxx y una linea nodo=comando por cada nodo
static bool leerConfiguracion(const std::string& archivo) {
    std::ifstream in(archivo);
    if (!in) return false;
    std::string linea;
    while (std::getline(in, linea)) {
        if (linea.empty() || linea[0] == '#') continue;
        auto igual = linea.find('=');
        if (igual == std::string::npos) continue;
        std::string k = linea.substr(0, igual), v = linea.substr(igual + 1);
        if (k == "clave") { clave = v; continue; }
        if (k != "intermediario" && k != "servidor") continue;
        Nodo n;
        n.comando = v;
        std::istringstream iss(v);
        std::string t;
        while (iss >> t) n.args.push_back(t);
        if (n.args.empty()) continue;
        n.programa = std::filesystem::path(n.args[0]).filename().string();
        nodos[k] = n;
    }
    return !nodos.empty();
}

//busca el pid de un programa corriendo (lo haya levantado el agente o alguien a mano)
static pid_t buscarPid(const std::string& programa) {
    pid_t yo = getpid();
    for (auto& e : std::filesystem::directory_iterator("/proc")) {
        std::string nombre = e.path().filename().string();
        if (nombre.empty() || !std::all_of(nombre.begin(), nombre.end(), ::isdigit)) continue;
        pid_t pid = std::stoi(nombre);
        if (pid == yo) continue;
        std::ifstream cmd(e.path() / "cmdline", std::ios::binary);
        std::string arg0;
        std::getline(cmd, arg0, '\0');
        if (!arg0.empty() && std::filesystem::path(arg0).filename().string() == programa) return pid;
    }
    return 0;
}

static std::string iniciar(const std::string& nombre) {
    Nodo& n = nodos[nombre];
    pid_t existente = buscarPid(n.programa);
    if (existente) return nombre + " ya estaba corriendo (pid " + std::to_string(existente) + ")";

    std::filesystem::create_directories("datos");
    pid_t hijo = fork();
    if (hijo < 0) return "no se pudo crear el proceso";
    if (hijo == 0) {
        setsid(); //que no se muera si se cierra el agente
        signal(SIGCHLD, SIG_DFL);
        int fd = open(("datos/" + nombre + ".out").c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); close(fd); }
        int nulo = open("/dev/null", O_RDONLY);
        if (nulo >= 0) { dup2(nulo, 0); close(nulo); }
        std::vector<char*> argv;
        for (auto& a : n.args) argv.push_back((char*)a.c_str());
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    pid_t pid = buscarPid(n.programa);
    if (!pid) return nombre + " no quedo corriendo (revisar datos/" + nombre + ".out)";
    std::cout << "[Agente] inicie " << nombre << " (pid " << pid << ")" << std::endl;
    return nombre + " iniciado (pid " + std::to_string(pid) + ")";
}

static std::string apagar(const std::string& nombre) {
    Nodo& n = nodos[nombre];
    pid_t pid = buscarPid(n.programa);
    if (!pid) return nombre + " ya estaba apagado";
    kill(pid, SIGTERM); //el nodo se da de baja solo al recibir SIGTERM
    for (int i = 0; i < 30; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        if (!buscarPid(n.programa)) break;
    }
    pid_t resto = buscarPid(n.programa);
    if (resto) { kill(resto, SIGKILL); std::this_thread::sleep_for(std::chrono::milliseconds(300)); }
    std::cout << "[Agente] apague " << nombre << (resto ? " (a la fuerza)" : "") << std::endl;
    return nombre + (resto ? " apagado a la fuerza" : " apagado");
}

static std::string estado(const std::string& nombre) {
    pid_t pid = buscarPid(nodos[nombre].programa);
    return nombre + (pid ? ": corriendo (pid " + std::to_string(pid) + ")" : ": apagado");
}

//procesa una orden y arma la respuesta
static std::string procesar(const std::string& linea) {
    MensajeV2 m = parsearMensaje(linea);
    std::string origen = m.origen.empty() ? "ADM" : m.origen;
    if (m.tipo != "70" || m.campos.size() < 2) return construirMensaje("AGENTE", origen, "90", {"70", "mensaje", "malformado"});
    if (m.campos[0] != clave) {
        std::cout << "[Agente] orden con clave incorrecta de " << origen << std::endl;
        return construirMensaje("AGENTE", origen, "90", {"70", "clave", "incorrecta"});
    }
    std::string accion = m.campos[1];
    std::string nombre = m.campos.size() >= 3 ? m.campos[2] : "";
    if (accion != "iniciar" && accion != "apagar" && accion != "reiniciar" && accion != "estado")
        return construirMensaje("AGENTE", origen, "90", {"70", "accion", accion});

    std::lock_guard<std::mutex> lock(mtxAgente);
    std::vector<std::string> lista;
    if (nombre.empty() && accion == "estado") { for (auto& p : nodos) lista.push_back(p.first); }
    else if (nodos.count(nombre)) lista.push_back(nombre);
    else return construirMensaje("AGENTE", origen, "90", {"70", "nodo", nombre});

    std::string salida;
    for (auto& nodo : lista) {
        std::string r;
        if (accion == "iniciar") r = iniciar(nodo);
        else if (accion == "apagar") r = apagar(nodo);
        else if (accion == "reiniciar") { apagar(nodo); r = iniciar(nodo); r = "reiniciado: " + r; }
        else r = estado(nodo);
        salida += (salida.empty() ? "" : ", ") + r;
    }
    std::string limpio = salida;
    std::replace(limpio.begin(), limpio.end(), '/', ' ');
    return construirMensaje("AGENTE", origen, "71", {limpio});
}

int main(int argc, char** argv) {
    //./agente [puerto] [agente.conf] [ip_a_escuchar|-]
    int puerto = (argc >= 2) ? std::atoi(argv[1]) : 9100;
    std::string conf = (argc >= 3) ? argv[2] : "agente.conf";
    const char* ip = (argc >= 4 && std::string(argv[3]) != "-") ? argv[3] : nullptr;

    if (!leerConfiguracion(conf)) {
        std::cerr << "No se pudo leer " << conf << " (tiene que tener intermediario=... y/o servidor=...)\n";
        return 1;
    }
    exigirCertificado(CERT_FILE);
    signal(SIGCHLD, SIG_IGN); //los nodos que levanto no quedan zombies
    signal(SIGPIPE, SIG_IGN);

    VSocket* s = new SSLSocket((char*)CERT_FILE, (char*)KEY_FILE, false);
    s->Bind(puerto, ip);
    s->MarkPassive(5);
    std::cout << "-- Agente -- escuchando en " << (ip ? ip : "todas las interfaces") << ":" << puerto << std::endl;
    for (auto& p : nodos) std::cout << "  " << p.first << " = " << p.second.comando << std::endl;

    for (;;) {
        int rawFd = s->WaitForConnection();
        if (rawFd == -1) continue;
        std::thread([rawFd, s]() {
            try {
                VSocket* c = s->CompletarConexion(rawFd);
                if (c == nullptr) return;
                std::string linea = leerLineaProtocolo([c](void* buf, size_t n) -> size_t { return c->Read(buf, n); });
                std::string resp = procesar(linea) + "\n";
                c->Write(resp.c_str());
                c->Close();
                delete c;
            } catch (const std::exception& e) {
                std::cerr << "[Agente] conexion fallo: " << e.what() << "\n";
            }
        }).detach();
    }
}
