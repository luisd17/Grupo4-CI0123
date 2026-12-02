#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <cstdio>
#include <cctype>

#include "protocolo.h"
#include "FileSystem.h"
#include "Inventario.h"

//mini simulacion del protocolo grupal entre islas (TIPO/campo1/campo2/...)
//dos hilos: el Intermediario de la isla 4 pide, la isla 2 contesta con su
//propio archivo (FileSys). sin red, la comunicacion es por buzones en memoria

//buzon thread-safe
class Buzon {
public:
    void enviar(const std::string& m) {
        std::lock_guard<std::mutex> lock(mtx_);
        cola_.push(m);
        cv_.notify_one();
    }
    std::string recibir() {
        std::unique_lock<std::mutex> lock(mtx_);
        cv_.wait(lock, [this] { return !cola_.empty(); });
        std::string m = cola_.front();
        cola_.pop();
        return m;
    }
private:
    std::queue<std::string> cola_;
    std::mutex mtx_;
    std::condition_variable cv_;
};

static std::string aMinusculas(std::string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

static std::string dinero(double v) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.2f", v);
    return buf;
}

//isla remota: contesta los mensajes TCP del protocolo grupal
static std::string responder(Inventario& inv, std::map<std::string, int>& reservas,
                              const std::string& msg) {
    std::vector<std::string> p = splitV2(msg, '/');
    if (p.empty()) return "02/100";
    auto categorias = inv.categorias();

    //10 GET_CATEGORIES
    if (p[0] == "10") {
        std::string lista;
        for (size_t i = 0; i < categorias.size(); ++i) lista += (i ? "," : "") + categorias[i];
        return "01/" + lista;
    }

    //20 GET_PRODUCTS: la categoria se busca en minusculas
    if (p[0] == "20") {
        if (p.size() != 2) return "02/100";
        std::string cat = aMinusculas(p[1]);
        if (std::find(categorias.begin(), categorias.end(), cat) == categorias.end()) return "03/" + cat;
        auto productos = inv.productos(cat);
        std::string lista;
        for (size_t i = 0; i < productos.size(); ++i) {
            auto& pr = productos[i];
            lista += (i ? ";" : "") + pr.nombre + "," + dinero(pr.precioCentavos / 100.0)
                     + "," + std::to_string(pr.cantidad);
        }
        return "01/" + std::to_string(productos.size()) + "/" + lista;
    }

    //50 RESERVE y 40 BUY necesitan ubicar un producto y su precio en cualquier categoria
    auto buscar = [&](const std::string& nombre, std::string& cat, Producto& out) {
        if (!inv.buscar(nombre, out)) return false;
        cat = out.categoria;
        return true;
    };

    if (p[0] == "50") {
        if (p.size() != 3) return "02/100";
        std::string nombre = aMinusculas(p[1]);
        int cantidad = 0;
        try { cantidad = std::stoi(p[2]); } catch (...) { return "02/102"; }
        std::string cat; Producto pr;
        if (!buscar(nombre, cat, pr)) return "03/" + nombre;
        if (pr.cantidad < cantidad) return "02/103"; //stock insuficiente
        inv.reservar(pr.nombre, cantidad); //el stock vive en el archivo
        reservas[nombre] += cantidad;
        return "01";
    }

    if (p[0] == "40") {
        if (p.size() != 3) return "02/100";
        auto items = splitV2(p[2], ';');
        if ((int)items.size() != std::atoi(p[1].c_str())) return "02/100";

        //primero se revisa que todo tenga reserva, despues se cierra la compra
        std::vector<std::pair<std::string, int>> pedido;
        for (auto& it : items) {
            auto campos = splitV2(it, ',');
            if (campos.size() != 2) return "02/100";
            std::string nombre = aMinusculas(campos[0]);
            int cantidad = std::atoi(campos[1].c_str());
            if (reservas[nombre] < cantidad) return "02/104"; //sin reserva vigente
            pedido.push_back({nombre, cantidad});
        }
        double total = 0;
        std::string lista;
        for (size_t i = 0; i < pedido.size(); ++i) {
            std::string cat; Producto pr;
            buscar(pedido[i].first, cat, pr);
            double subtotal = pr.precioCentavos / 100.0 * pedido[i].second;
            total += subtotal;
            reservas[pedido[i].first] -= pedido[i].second;
            lista += (i ? ";" : "") + pedido[i].first + "," + std::to_string(pedido[i].second) + "," + dinero(subtotal);
        }
        return "01/" + dinero(total) + "/" + std::to_string(pedido.size()) + "/" + lista;
    }

    return "02/101"; //tipo no soportado
}

//hilo de la isla 2 anuncia, contesta TCP hasta recibir fin
static void hiloIsla2(Inventario* inv, Buzon* tcpEntrada, Buzon* tcpSalida, Buzon* udp) {
    std::map<std::string, int> reservas;
    udp->enviar("60/0001/INT_02/172.16.123.35/9090"); //ANNOUNCE (UDP)
    for (;;) {
        std::string msg = tcpEntrada->recibir();
        if (msg == "FIN") break;
        tcpSalida->enviar(responder(*inv, reservas, msg));
    }
    udp->enviar("61/INT_02"); //ANNOUNCE_BYE
}

int main() {
    //la isla 2 tiene su propio archivo
    FileSystem::formatear("datos/isla2_simulacion.dat", 2, 1, "simulacion isla 2");
    FileSystem fs("datos/isla2_simulacion.dat");
    Inventario inv(fs);
    int n = 0;
    inv.importarBodega("bodega-1.txt",
        "reposteria,pastel-choco,5,850\n"
        "reposteria,flan,10,320\n"
        "jugos,limonada,20,250\n", n);

    Buzon tcpIda, tcpVuelta, udp;
    std::thread isla2(hiloIsla2, &inv, &tcpIda, &tcpVuelta, &udp);

    //intermediario de la isla 4: tabla de islas conocidas (se llena con 60/61)
    std::map<std::string, std::string> islas;
    auto procesarUDP = [&](const std::string& m) {
        std::cout << "[Isla2 -> Isla4 UDP] " << m << std::endl;
        auto p = splitV2(m, '/');
        if (p[0] == "60" && p.size() == 5) islas[p[2]] = p[3] + ":" + p[4];
        if (p[0] == "61" && p.size() == 2) islas.erase(p[1]);
    };

    int ok = 0, fallos = 0;
    auto chequear = [&](const std::string& caso, bool bien) {
        std::cout << "  " << (bien ? "OK   " : "FAIL ") << caso << std::endl;
        (bien ? ok : fallos)++;
    };
    //manda un mensaje TCP a la isla 2 y compara la respuesta con la esperada
    auto pedir = [&](const std::string& caso, const std::string& msg, const std::string& esperado) {
        std::cout << "[Isla4 -> Isla2] " << msg << std::endl;
        tcpIda.enviar(msg);
        std::string r = tcpVuelta.recibir();
        std::cout << "[Isla2 -> Isla4] " << r << std::endl;
        chequear(caso, r == esperado);
    };

    procesarUDP(udp.recibir());
    chequear("60 ANNOUNCE: la isla 2 queda registrada", islas.count("INT_02") == 1);

    pedir("10 categorias de la isla", "10", "01/reposteria,jugos");
    pedir("20 productos de una categoria", "20/reposteria", "01/2/pastel-choco,8.50,5;flan,3.20,10");
    pedir("20 con mayusculas (la isla pasa a minusculas)", "20/REPOSTERIA", "01/2/pastel-choco,8.50,5;flan,3.20,10");
    pedir("20 categoria inexistente", "20/libros", "03/libros");
    pedir("50 reserva", "50/pastel-choco/1", "01");
    pedir("50 sin stock suficiente", "50/pastel-choco/999", "02/103");
    pedir("40 compra con reserva", "40/1/pastel-choco,1", "01/8.50/1/pastel-choco,1,8.50");
    pedir("40 sin reserva vigente", "40/1/flan,1", "02/104");

    tcpIda.enviar("FIN");
    procesarUDP(udp.recibir());
    chequear("61 ANNOUNCE_BYE: la isla 2 sale de la tabla", islas.empty());
    isla2.join();

    std::cout << "\nPasaron: " << ok << "  Fallaron: " << fallos << std::endl;
    return fallos == 0 ? 0 : 1;
}