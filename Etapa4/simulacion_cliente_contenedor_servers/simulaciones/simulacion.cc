#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <cstring>
#include <algorithm>
#include <map>
#include <sstream>

#include "protocolo.h"
#include "FileSystem.h"
#include "Inventario.h"
#include "bitacora.h"


//buzon thread-safe
class Buzon {
public:
    void enviar(const std::string& linea) {
        std::lock_guard<std::mutex> lock(mtx_);
        cola_.push(linea);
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

const std::string CLIENTE = "CLI_04";
const std::string INTERMEDIARIO = "INT_04";

static std::string formatearPrecio(uint32_t centavos) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%.2f", centavos / 100.0);
    return buf;
}


//un servidor de productos: su archivo propio y sus dos buzones
struct ServidorSim {
    std::string id;
    int puerto;
    Inventario* inv;
    std::vector<std::string> categorias;
    Buzon entrada; //lo que le manda el intermediario
    Buzon salida;  //lo que le contesta al intermediario
};

std::map<std::string, ServidorSim*> red; //para encontrar a un servidor por su id
Buzon buzonRegistro;    //servidores -> intermediario (84 y 85)
Buzon buzonPeticiones;  //cliente -> intermediario
Buzon buzonCliente;     //intermediario -> cliente

//hilo de un servidor de productos
void servidorProductos(ServidorSim* sv) {
    // 84 REGISTER: publica su id, puerto y categorias
    std::string lista;
    for (size_t j = 0; j < sv->categorias.size(); ++j) {
        lista += sv->categorias[j];
        if (j + 1 < sv->categorias.size()) lista += ",";
    }
    std::string registro = construirMensaje(sv->id, INTERMEDIARIO, "84", {sv->id, std::to_string(sv->puerto), lista});
    logProtocolo(registro);
    buzonRegistro.enviar(registro);
    sv->entrada.recibir(); // 86 confirmacion

    for (;;) {
        std::string lineaRecibida = sv->entrada.recibir();

        // el programa principal avisa que se cierra (como un Ctrl+C): se da de baja
        if (lineaRecibida == "STOP") {
            std::string baja = construirMensaje(sv->id, INTERMEDIARIO, "85", {sv->id});
            logProtocolo(baja);
            buzonRegistro.enviar(baja);
            sv->entrada.recibir(); // 86 confirmacion
            return;
        }

        MensajeV2 msg = parsearMensaje(lineaRecibida);

        if (msg.tipo == "10") { // 10 REQUEST_CATEGORIES
            std::string resp = construirMensaje(sv->id, INTERMEDIARIO, "11", {lista});
            logProtocolo(resp);
            sv->salida.enviar(resp);

        } else if (msg.tipo == "20") { // 20 REQUEST_PRODUCTS
            std::string categoria = msg.campos.empty() ? "" : msg.campos[0];

            // el disco busca la categoria en todas sus bodegas
            std::vector<Producto> productos;
            if (std::find(sv->categorias.begin(), sv->categorias.end(), categoria) != sv->categorias.end())
                productos = sv->inv->productos(categoria);
            std::ostringstream items;
            for (size_t j = 0; j < productos.size(); ++j) {
                auto& p = productos[j];
                items << p.nombre << "," << formatearPrecio(p.precioCentavos) << "," << p.cantidad;
                if (j + 1 < productos.size()) items << ";";
            }
            std::string resp = construirMensaje(sv->id, INTERMEDIARIO, "22",
                                                 {std::to_string(productos.size()), items.str()});
            logProtocolo(resp);
            sv->salida.enviar(resp);

        } else if (msg.tipo == "50") { // 50 RESERVE_STOCK
            std::string nombre = msg.campos.empty() ? "" : msg.campos[0];
            int cantidadPedida = msg.campos.size() > 1 ? std::stoi(msg.campos[1]) : 0;

            // ubicar el producto en cualquiera de las bodegas de este servidor
            double precio = 0;
            Producto p;
            bool encontrado = sv->inv->buscar(nombre, p);
            if (encontrado) precio = p.precioCentavos / 100.0;

            // 51 RESERVED siempre responde con la cantidad que de verdad se pudo reservar, precio 0 = no lo tiene
            int cantidadReservada = 0;
            if (encontrado && cantidadPedida > 0 && p.cantidad >= cantidadPedida
                && sv->inv->reservar(p.nombre, cantidadPedida) == cantidadPedida) {
                cantidadReservada = cantidadPedida;
            }

            char precioBuf[16]; snprintf(precioBuf, sizeof(precioBuf), "%.2f", precio);
            std::string resp = construirMensaje(sv->id, INTERMEDIARIO, "51",
                {nombre, precioBuf, std::to_string(cantidadReservada)});
            logProtocolo(resp);
            sv->salida.enviar(resp);
        }
    }
}

//servidores registrados en el intermediario
struct Registrado { std::string id; ServidorSim* sv; std::vector<std::string> categorias; };
std::vector<Registrado> registrados;

//84 registra (o reemplaza) y 85 da de baja, los dos se contestan con 86
void atenderRegistro(const std::string& linea) {
    MensajeV2 msg = parsearMensaje(linea);

    if (msg.tipo == "84" && msg.campos.size() >= 3) {
        Registrado nuevo{msg.campos[0], red[msg.campos[0]], splitV2(msg.campos[2], ',')};
        bool reemplazado = false;
        for (auto& r : registrados) if (r.id == nuevo.id) { r = nuevo; reemplazado = true; }
        if (!reemplazado) registrados.push_back(nuevo);
        // el orden de llegada depende de los hilos, por id la salida siempre es la misma
        std::sort(registrados.begin(), registrados.end(), [](const Registrado& a, const Registrado& b) { return a.id < b.id; });
        bitacoraRegistrar("REGISTRO", nuevo.id + " en puerto " + msg.campos[1] + " categorias " + msg.campos[2]);

    } else if (msg.tipo == "85" && !msg.campos.empty()) {
        for (size_t i = 0; i < registrados.size(); ++i) {
            if (registrados[i].id == msg.campos[0]) { registrados.erase(registrados.begin() + i); break; }
        }
        bitacoraRegistrar("BAJA", msg.campos[0]);

    } else {
        return;
    }

    std::string confirmacion = construirMensaje(INTERMEDIARIO, msg.campos[0], "86", {msg.campos[0]});
    logProtocolo(confirmacion);
    red[msg.campos[0]]->entrada.enviar(confirmacion);
}

//manda un mensaje a un servidor y espera su respuesta
MensajeV2 consultarServidor(Registrado& r, const std::string& tipo, const std::vector<std::string>& campos) {
    std::string peticion = construirMensaje(INTERMEDIARIO, r.id, tipo, campos);
    logProtocolo(peticion);
    r.sv->entrada.enviar(peticion);
    return parsearMensaje(r.sv->salida.recibir());
}

struct ItemCarrito { std::string nombre; double precio; int cantidad; };
std::vector<ItemCarrito> carrito;

//lo que el intermediario le contesta al cliente
std::string despachar(const MensajeV2& msg) {
    bool consultaAdmin = (msg.tipo == "87" || msg.tipo == "93" || msg.tipo == "95");
    if (!consultaAdmin) {
        std::string detalle = msg.origen + " pide " + msg.tipo;
        for (auto& c : msg.campos) detalle += " " + c;
        bitacoraRegistrar("PETICION", detalle);
    }

    if (msg.tipo == "10") { // las categorias de todos los servidores registrados
        std::vector<std::string> todas;
        for (auto& r : registrados)
            for (auto& c : r.categorias) if (std::find(todas.begin(), todas.end(), c) == todas.end()) todas.push_back(c);
        std::string lista;
        for (size_t i = 0; i < todas.size(); ++i) lista += todas[i] + (i + 1 < todas.size() ? "," : "");
        return construirMensaje(INTERMEDIARIO, msg.origen, "11", {lista});
    }

    if (msg.tipo == "20") { // los productos de la categoria, de cada servidor que la publico
        std::string categoria = msg.campos.empty() ? "" : msg.campos[0];
        int total = 0;
        std::string lista;
        for (auto& r : registrados) {
            if (std::find(r.categorias.begin(), r.categorias.end(), categoria) == r.categorias.end()) continue;
            MensajeV2 resp = consultarServidor(r, "20", {categoria});
            if (resp.tipo != "22" || resp.campos.size() < 2 || resp.campos[0] == "0") continue;
            total += std::stoi(resp.campos[0]);
            if (!lista.empty()) lista += ";";
            lista += resp.campos[1];
        }
        if (total == 0) return construirMensaje(INTERMEDIARIO, msg.origen, "23", {"No hay productos disponibles en la categoria \"" + categoria + "\""});
        return construirMensaje(INTERMEDIARIO, msg.origen, "22", {std::to_string(total), lista});
    }

    if (msg.tipo == "30" && msg.campos.size() >= 2) { // busqueda en cadena, servidor por servidor
        std::string producto = msg.campos[0];
        double precio = 0;
        int cantidadReservada = 0;
        for (auto& r : registrados) {
            MensajeV2 resp = consultarServidor(r, "50", {producto, msg.campos[1]});
            if (resp.tipo != "51" || resp.campos.size() < 3) continue;
            double precioSv = std::stod(resp.campos[1]);
            if (precioSv <= 0) continue; // este servidor no lo tiene, se sigue con el siguiente
            precio = precioSv;
            cantidadReservada = std::stoi(resp.campos[2]);
            bitacoraRegistrar("RUTA", producto + " en " + r.id + ", reservadas " + resp.campos[2] + " de " + msg.campos[1]);
            if (cantidadReservada > 0) break;
        }
        if (precio <= 0) bitacoraRegistrar("RUTA", producto + " no esta en ningun servidor");
        if (cantidadReservada > 0) carrito.push_back({producto, precio, cantidadReservada});
        char precioBuf[16]; snprintf(precioBuf, sizeof(precioBuf), "%.2f", precio);
        return construirMensaje(INTERMEDIARIO, msg.origen, "32", {producto, precioBuf, std::to_string(cantidadReservada)});
    }

    if (msg.tipo == "40") { // factura con lo que ya se confirmo en el carrito
        if (carrito.empty()) return construirMensaje(INTERMEDIARIO, msg.origen, "42", {"El carrito esta vacio"});
        std::ostringstream detalle;
        double total = 0;
        for (size_t i = 0; i < carrito.size(); ++i) {
            double subtotal = carrito[i].precio * carrito[i].cantidad;
            total += subtotal;
            char sub[16]; snprintf(sub, sizeof(sub), "%.2f", subtotal);
            detalle << carrito[i].nombre << "," << carrito[i].cantidad << "," << sub;
            if (i + 1 < carrito.size()) detalle << ";";
        }
        char totalBuf[16]; snprintf(totalBuf, sizeof(totalBuf), "%.2f", total);
        std::string resp = construirMensaje(INTERMEDIARIO, msg.origen, "41", {totalBuf, std::to_string(carrito.size()), detalle.str()});
        carrito.clear();
        return resp;
    }

    if (msg.tipo == "87") { // 88 las ultimas n lineas de la bitacora
        auto lineas = bitacoraUltimas(msg.campos.empty() ? 20 : std::stoi(msg.campos[0]));
        std::vector<std::string> campos = {std::to_string(lineas.size())};
        campos.insert(campos.end(), lineas.begin(), lineas.end());
        return construirMensaje(INTERMEDIARIO, msg.origen, "88", campos);
    }

    if (msg.tipo == "93") { // 94 servidores registrados
        std::string items;
        for (size_t i = 0; i < registrados.size(); ++i) {
            std::string cats;
            for (size_t j = 0; j < registrados[i].categorias.size(); ++j) cats += (j ? "+" : "") + registrados[i].categorias[j];
            items += registrados[i].id + "," + std::to_string(registrados[i].sv->puerto) + "," + cats + (i + 1 < registrados.size() ? ";" : "");
        }
        return construirMensaje(INTERMEDIARIO, msg.origen, "94", {std::to_string(registrados.size()), items});
    }

    if (msg.tipo == "95") { // 96 tabla de rutas: categoria - servidores
        std::map<std::string, std::vector<std::string>> rutas;
        for (auto& r : registrados) for (auto& c : r.categorias) rutas[c].push_back(r.id);
        std::string items;
        for (auto& par : rutas) {
            if (!items.empty()) items += ";";
            items += par.first + ",";
            for (size_t j = 0; j < par.second.size(); ++j) items += (j ? "+" : "") + par.second[j];
        }
        return construirMensaje(INTERMEDIARIO, msg.origen, "96", {std::to_string(rutas.size()), items});
    }

    return construirMensaje(INTERMEDIARIO, msg.origen, "90", {msg.tipo, "tipo_mensaje", msg.tipo});
}

//hilo del intermediario: primero los registros, despues las peticiones del cliente, al final las bajas
void intermediario(int cantidadServidores) {
    for (int i = 0; i < cantidadServidores; ++i) atenderRegistro(buzonRegistro.recibir());

    for (;;) {
        std::string linea = buzonPeticiones.recibir();
        if (linea == "FIN") break;
        logProtocolo(linea);
        std::string resp = despachar(parsearMensaje(linea));
        logProtocolo(resp);
        buzonCliente.enviar(resp);
    }

    // se cierran los servidores y cada uno se da de baja
    for (auto& par : red) par.second->entrada.enviar("STOP");
    for (int i = 0; i < cantidadServidores; ++i) atenderRegistro(buzonRegistro.recibir());
}

//lo que contesto el intermediario a cada peticion del cliente, para revisarlo al final
std::vector<MensajeV2> respuestas;

MensajeV2 pedir(const std::string& tipo, const std::vector<std::string>& campos = {}) {
    buzonPeticiones.enviar(construirMensaje(CLIENTE, INTERMEDIARIO, tipo, campos));
    MensajeV2 resp = parsearMensaje(buzonCliente.recibir());
    respuestas.push_back(resp);
    return resp;
}

//hilo del cliente: pide categorias, productos, agrega al carrito, factura y consulta al intermediario
void cliente() {
    pedir("10");
    pedir("20", {"postres"});   // Bodega1 del servidor A
    pedir("20", {"snacks"});    // solo lo tiene el servidor B
    pedir("30", {"Flan-caramelo", "2"});  // servidor A
    pedir("30", {"Latte", "3"});          // servidor A, otra bodega
    pedir("30", {"Papitas", "3"});        // A no lo tiene, lo reserva B
    pedir("30", {"Zzz", "1"});            // ningun servidor lo tiene
    pedir("40", {"3"});
    pedir("93");
    pedir("95");
    pedir("87", {"6"});
    buzonPeticiones.enviar("FIN");
}

//cantidad que queda de un producto en el archivo (-1 si no esta)
static int cantidadEnArchivo(Inventario& inv, const std::string& nombre) {
    Producto p;
    return inv.buscar(nombre, p) ? p.cantidad : -1;
}

int main() {
    //un disco para cada servidor, formateados de cero (isla 4, servidores 1 y 2)
    FileSystem::formatear("datos/fileSys_simulacion.dat", 4, 1, "simulacion servidor A");
    FileSystem::formatear("datos/fileSys_simulacion_b.dat", 4, 2, "simulacion servidor B");
    FileSystem fsA("datos/fileSys_simulacion.dat");
    FileSystem fsB("datos/fileSys_simulacion_b.dat");
    Inventario invA(fsA);
    Inventario invB(fsB);

    //servidor A: dos bodegas
    int n = 0;
    invA.importarBodega("bodega-1.txt",
        "postres,Flan-caramelo,20,320\n"
        "postres,Tres-leches,15,380\n"
        "caramelos,Caramelo-menta,300,25\n", n);
    invA.importarBodega("bodega-2.txt",
        "bebidas,Latte,10,450\n"
        "bebidas,Te-helado,25,300\n", n);

    //servidor B: una bodega con una categoria que A no tiene
    invB.importarBodega("bodega-3.txt",
        "snacks,Papitas,50,150\n"
        "snacks,Galletas,30,200\n", n);

    ServidorSim servidorA{"SERV_00", 9000, &invA, invA.categorias()};
    ServidorSim servidorB{"SERV_01", 9001, &invB, invB.categorias()};
    red[servidorA.id] = &servidorA;
    red[servidorB.id] = &servidorB;

    std::thread hiloA(servidorProductos, &servidorA);
    std::thread hiloB(servidorProductos, &servidorB);
    std::thread hiloIntermediario(intermediario, 2);
    std::thread hiloCliente(cliente);

    hiloCliente.join();
    hiloIntermediario.join();
    hiloA.join();
    hiloB.join();

    //revisar que cada reserva rebajo el archivo del servidor correcto y que las bajas se hicieron
    int flan = cantidadEnArchivo(invA, "Flan-caramelo");
    int latte = cantidadEnArchivo(invA, "Latte");
    int tresLeches = cantidadEnArchivo(invA, "Tres-leches");
    int papitas = cantidadEnArchivo(invB, "Papitas");
    bool zzzRechazado = respuestas.size() > 6 && respuestas[6].tipo == "32" && respuestas[6].campos.size() >= 3 && respuestas[6].campos[2] == "0";
    bool ok = (flan == 18 && latte == 7 && tresLeches == 15 && papitas == 47 && zzzRechazado && registrados.empty());
    std::cout << "\n[verificacion] Flan-caramelo (A)=" << flan << " esperado 18, Latte (A)=" << latte << " esperado 7, "
              << "Tres-leches sin tocar=" << tresLeches << " esperado 15, Papitas (B)=" << papitas << " esperado 47, "
              << "Zzz rechazado=" << (zzzRechazado ? "si" : "no") << ", servidores aun registrados=" << registrados.size()
              << " esperado 0 -> " << (ok ? "OK" : "FALLO") << std::endl;

    return ok ? 0 : 1;
}