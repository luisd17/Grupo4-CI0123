#include "bitacora.h"

#include <deque>
#include <fstream>
#include <mutex>
#include <ctime>
#include <algorithm>
#include <map>
#include <cstdlib>
#include <filesystem>

static std::ofstream archivoBitacora;
static std::deque<std::string> recientes; //las ultimas lineas, para consultarlas sin leer el archivo
static std::mutex mtxBitacora;
static const size_t MAX_EN_MEMORIA = 1000;

void bitacoraAbrir(const std::string& archivo) {
    std::lock_guard<std::mutex> lock(mtxBitacora);
    std::filesystem::create_directories(std::filesystem::path(archivo).parent_path()); //crea datos/ si no existe
    archivoBitacora.open(archivo, std::ios::app); //se agrega al final, no se borra lo anterior
}

void bitacoraRegistrar(const std::string& tipo, const std::string& detalle) {
    char fecha[24];
    std::time_t ahora = std::time(nullptr);
    std::tm local;
    localtime_r(&ahora, &local);
    std::strftime(fecha, sizeof(fecha), "%Y-%m-%d %H:%M:%S", &local);

    std::string limpio = detalle;
    std::replace(limpio.begin(), limpio.end(), '/', ' ');
    std::replace(limpio.begin(), limpio.end(), '\n', ' ');
    std::replace(limpio.begin(), limpio.end(), '\r', ' ');
    std::string linea = std::string(fecha) + "|" + tipo + "|" + limpio;

    std::lock_guard<std::mutex> lock(mtxBitacora);
    if (archivoBitacora.is_open()) archivoBitacora << linea << std::endl; //endl hace flush: se puede leer con tail -f
    recientes.push_back(linea);
    if (recientes.size() > MAX_EN_MEMORIA) recientes.pop_front();
}

std::vector<std::string> bitacoraUltimas(int n) {
    std::lock_guard<std::mutex> lock(mtxBitacora);
    size_t cuantas = std::min((size_t)std::max(n, 0), recientes.size());
    return std::vector<std::string>(recientes.end() - cuantas, recientes.end());
}

ResumenBitacora analizarBitacora(const std::string& archivo) {
    ResumenBitacora res;
    std::ifstream in(archivo);
    std::map<std::string, int> porTipo;
    std::map<std::string, ResumenBitacora::Uso> uso;

    std::string linea;
    while (std::getline(in, linea)) {
        size_t p1 = linea.find('|');
        if (p1 == std::string::npos) continue;
        size_t p2 = linea.find('|', p1 + 1);
        if (p2 == std::string::npos) continue;

        std::string fecha = linea.substr(0, p1);
        std::string tipo = linea.substr(p1 + 1, p2 - p1 - 1);
        std::string detalle = linea.substr(p2 + 1);

        res.total++;
        if (res.primero.empty()) res.primero = fecha;
        res.ultimo = fecha;
        porTipo[tipo]++;

        //ruta: "<producto> en <servidor>, reservadas <n> de <m>"
        if (tipo == "RUTA") {
            size_t en = detalle.find(" en ");
            size_t coma = detalle.find(", reservadas ");
            if (en != std::string::npos && coma != std::string::npos && coma > en) {
                std::string servidor = detalle.substr(en + 4, coma - en - 4);
                int unidades = std::atoi(detalle.c_str() + coma + 13);
                auto& u = uso[servidor];
                u.servidor = servidor;
                u.rutas++;
                u.unidades += unidades;
            }
        }
    }
    for (auto& par : porTipo) res.porTipo.push_back(par);
    for (auto& par : uso) res.usoServidores.push_back(par.second);
    return res;
}