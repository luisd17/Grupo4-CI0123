#include <iostream>
#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <thread>
#include <regex>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <sstream>
#include <atomic>
#include <chrono>
#include <sys/stat.h>
#include <unistd.h>
#include <csignal>
#include <ctime>

#include "Socket.h"
#include "protocolo.h"
#include "SSLSocket.h"
#include "descubrimiento.h"
#include "interislas.h"
#include "pagina_panel.h"
#include "bitacora.h"
#include "certificado.h"

//intermediario atiende http al cliente, le habla al server por tcp

static const char* CERT_FILE = "certificados/ci0123.pem";
static const char* KEY_FILE  = "certificados/ci0123.pem";

static const std::string MI_ID = "INT_04"; //identidad de la isla frente al cliente
static const char* ARCHIVO_BITACORA = "datos/bitacora.log";

//mi ip en la red privada, para avisarle a las otras islas cuando cambia mi lista de servidores
static std::string MI_IP_ISLAS;
static void propagarCambio(const std::string& motivo) {
    if (!MI_IP_ISLAS.empty()) notificarCambio(MI_ID, MI_IP_ISLAS, PUERTO_ISLAS, motivo);
}

//servidores de productos registrados y las categorias que publicaron
struct ServidorRegistrado { std::string id; std::string host; int puerto; std::vector<std::string> categorias; bool activo = true; };
static std::vector<ServidorRegistrado> servidores;
static std::mutex mtxServidores;

//regex de validacion
//categorias y productos con la misma regex del protocolo mancomunado (para poder pedir los de otras islas)
static const std::regex RE_CATEGORIA("^[a-zA-Z0-9_\\-]{1,50}$");
static const std::regex RE_PRODUCTO("^[a-zA-Z0-9_\\-]{1,50}$");
static const std::regex RE_COUNT("^[0-9]{1,3}$");
static const std::regex RE_COUNT_PUERTO("^[0-9]{2,5}$");

//carrito por cliente
struct ItemCarrito { std::string nombre; double precio; int cantidad; std::string isla; }; //isla vacia = producto de esta isla
static std::map<std::string, std::vector<ItemCarrito>> carritos;
static std::mutex mtxCarritos;

//copia de la lista de servidores, para recorrerla sin tener el mutex tomado mientras se consulta por red
static std::vector<ServidorRegistrado> copiaServidores() {
    std::lock_guard<std::mutex> lock(mtxServidores);
    return servidores;
}

//deja la ruta de ese server inhabilitada, no se borra: si se registra otra vez se reactiva
static void inhabilitarServidor(const std::string& id) {
    bool cambio = false;
    {
        std::lock_guard<std::mutex> lock(mtxServidores);
        for (auto& sv : servidores) {
            if (sv.id == id && sv.activo) {
                sv.activo = false;
                cambio = true;
                std::cout << "[Ruta] " << id << " inhabilitado" << std::endl;
                bitacoraRegistrar("RUTA", id + " inhabilitado por error en la consulta");
            }
        }
    }
    if (cambio) propagarCambio(id + " desconectado");
}

//abre conexion SSL a ese server, manda una linea, lee linea de respuesta y cierra
static std::string consultarServidorProductos(const ServidorRegistrado& sv, const std::string& mensaje) {
    VSocket* sock = nullptr;
    try {
        sock = new SSLSocket(false);
        if (sock->Connect(sv.host.c_str(), sv.puerto) != 0) {
            throw std::runtime_error("Connect fallo");
        }
        std::string linea = mensaje + "\n";
        sock->Write(linea.c_str());

        std::string respuesta = leerLineaProtocolo([sock](void* buf, size_t n) -> size_t {
            return sock->Read(buf, n);
        });

        delete sock;
        return respuesta;
    } catch (const std::exception& e) {
        std::cerr << "[Intermediario] no se pudo hablar con " << sv.id << " (" << sv.host << ":" << sv.puerto << "): " << e.what() << "\n";
        bitacoraRegistrar("ERROR", "no se pudo hablar con " + sv.id + " en " + sv.host + ":" + std::to_string(sv.puerto));
        inhabilitarServidor(sv.id);
        if (sock) delete sock;
        return ""; //vacio = lo mismo que "no hubo respuesta" en el resto del codigo
    }
}

//registro de servidores de productos

//84 REGISTER: id, puerto, categorias separadas por coma. si el id ya estaba, se reemplaza
static std::string manejar84Registro(const MensajeV2& msg, const std::string& ipOrigen) {
    static const std::regex RE_ID("^[a-zA-Z0-9_]{1,20}$");
    if (msg.campos.size() < 3 || !std::regex_match(msg.campos[0], RE_ID) || !std::regex_match(msg.campos[1], RE_COUNT_PUERTO)) {
        return construirMensaje(MI_ID, msg.origen, "90", {"84", "registro", "malformado"});
    }

    ServidorRegistrado nuevo;
    nuevo.id = msg.campos[0];
    nuevo.host = ipOrigen;
    nuevo.puerto = std::stoi(msg.campos[1]);
    for (auto& c : splitV2(msg.campos[2], ',')) {
        if (std::regex_match(c, RE_CATEGORIA)) nuevo.categorias.push_back(c);
    }

    {
        std::lock_guard<std::mutex> lock(mtxServidores);
        //en una isla cada categoria es de un solo servidor
        for (auto& sv : servidores) {
            if (sv.id == nuevo.id) continue;
            for (auto& c : nuevo.categorias) {
                if (std::find(sv.categorias.begin(), sv.categorias.end(), c) != sv.categorias.end()) {
                    std::cout << "[Registro] " << nuevo.id << " rechazado, la categoria " << c << " ya es de " << sv.id << std::endl;
                    bitacoraRegistrar("ERROR", nuevo.id + " rechazado, la categoria " + c + " ya es de " + sv.id);
                    return construirMensaje(MI_ID, msg.origen, "90", {"84", "categoria", c});
                }
            }
        }
        bool reemplazado = false;
        for (auto& sv : servidores) {
            if (sv.id == nuevo.id) { sv = nuevo; reemplazado = true; break; }
        }
        if (!reemplazado) servidores.push_back(nuevo);
    }
    std::cout << "[Registro] " << nuevo.id << " en " << nuevo.host << ":" << nuevo.puerto
              << " con " << nuevo.categorias.size() << " categoria(s)" << std::endl;
    bitacoraRegistrar("REGISTRO", nuevo.id + " en " + nuevo.host + ":" + std::to_string(nuevo.puerto) + " categorias " + msg.campos[2]);
    propagarCambio(nuevo.id + " registrado");
    return construirMensaje(MI_ID, nuevo.id, "86", {nuevo.id});
}

//85 UNREGISTER: el servidor avisa que se va
static std::string manejar85Baja(const MensajeV2& msg) {
    if (msg.campos.empty()) return construirMensaje(MI_ID, msg.origen, "90", {"85", "id", ""});
    std::string id = msg.campos[0];
    {
        std::lock_guard<std::mutex> lock(mtxServidores);
        for (size_t i = 0; i < servidores.size(); ++i) {
            if (servidores[i].id == id) { servidores.erase(servidores.begin() + i); break; }
        }
    }
    std::cout << "[Registro] baja de " << id << std::endl;
    bitacoraRegistrar("BAJA", id);
    propagarCambio(id + " dado de baja");
    return construirMensaje(MI_ID, id, "86", {id});
}

//atiende una conexion de un servidor de productos que se registra o se da de baja
static void atenderRegistro(VSocket* conexion) {
    try {
        std::string ip = conexion->IpRemota();
        std::string linea = leerLineaProtocolo([conexion](void* buf, size_t n) -> size_t {
            return conexion->Read(buf, n);
        });
        MensajeV2 msg = parsearMensaje(linea);
        std::string resp;
        if (msg.tipo == "84") resp = manejar84Registro(msg, ip);
        else if (msg.tipo == "85") resp = manejar85Baja(msg);
        else resp = construirMensaje(MI_ID, msg.origen, "90", {msg.tipo, "tipo_mensaje", msg.tipo});
        resp += "\n";
        conexion->Write(resp.c_str());
    } catch (const std::exception& e) {
        std::cerr << "[Registro] error: " << e.what() << "\n";
    }
    conexion->Close();
    delete conexion;
}

//hilo que espera registros en su propio puerto, por SSL
static void escucharRegistros(int puertoRegistro, const char* ipPrivada) {
    VSocket* s = new SSLSocket((char*)CERT_FILE, (char*)KEY_FILE, false);
    s->Bind(puertoRegistro, ipPrivada);
    s->MarkPassive(10);
    std::cout << "Registro de servidores de productos (SSL) en " << (ipPrivada ? ipPrivada : "todas las interfaces")
              << ":" << puertoRegistro << std::endl;
    for (;;) {
        int rawFd = s->WaitForConnection(); //solo aceptar la conexion, el saludo TLS va en el hilo
        if (rawFd == -1) continue;
        std::thread([rawFd, s]() {
            try {
                VSocket* conexion = s->CompletarConexion(rawFd);
                if (conexion == nullptr) {
                    std::cerr << "[Registro] SSL fallido con un servidor\n";
                    return;
                }
                atenderRegistro(conexion);
            } catch (const std::exception& e) {
                std::cerr << "[Registro] conexion fallo: " << e.what() << "\n";
            }
        }).detach();
    }
}

//consultas repartidas entre los servidores registrados

static std::string minusculas(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

//categorias que publica otra isla (10 -> 01/cat1,cat2)
static std::vector<std::string> categoriasDeIsla(const IslaConocida& isla) {
    std::vector<std::string> cats;
    auto campos = splitV2(consultarIsla(isla, "10"), '/');
    if (campos.size() < 2 || campos[0] != "01") return cats;
    for (auto& c : splitV2(campos[1], ',')) {
        if (std::regex_match(c, RE_CATEGORIA)) cats.push_back(c);
    }
    return cats;
}

//productos de una categoria en otra isla (20 -> 01/cantidad/producto,precio,stock;...)
static bool productosDeIsla(const IslaConocida& isla, const std::string& categoria, int& total, std::string& lista) {
    auto campos = splitV2(consultarIsla(isla, "20/" + minusculas(categoria)), '/');
    if (campos.size() < 3 || campos[0] != "01") return false;
    total = std::atoi(campos[1].c_str());
    lista = campos[2];
    return total > 0;
}

//todas las categorias que publicaron los servidores, sin repetir. con conIslas se suman las de otras islas
static std::vector<std::string> categoriasDisponibles(bool conIslas = false) {
    std::vector<std::string> todas;
    for (auto& sv : copiaServidores()) {
        if (!sv.activo) continue; //inhabilitado
        for (auto& c : sv.categorias) {
            if (std::find(todas.begin(), todas.end(), c) == todas.end()) todas.push_back(c);
        }
    }
    if (conIslas) {
        for (auto& isla : islasActivas()) {
            for (auto& c : categoriasDeIsla(isla)) {
                if (std::find(todas.begin(), todas.end(), c) == todas.end()) todas.push_back(c);
            }
        }
    }
    return todas;
}

//pide los productos de una categoria a cada servidor que la publico y junta las respuestas
static void productosDeCategoria(const std::string& categoria, int& total, std::string& lista, bool conIslas = false) {
    total = 0;
    lista = "";
    for (auto& sv : copiaServidores()) {
        if (!sv.activo) continue; //inhabilitado
        if (std::find(sv.categorias.begin(), sv.categorias.end(), categoria) == sv.categorias.end()) continue;

        MensajeV2 r = parsearMensaje(consultarServidorProductos(sv, construirMensaje(MI_ID, sv.id, "20", {categoria})));
        if (r.tipo != "22" || r.campos.size() < 2 || r.campos[0] == "0") continue;
        total += std::stoi(r.campos[0]);
        if (!lista.empty()) lista += ";";
        lista += r.campos[1];
    }

    //y lo que tengan las otras islas
    if (conIslas) {
        for (auto& isla : islasActivas()) {
            int totalIsla;
            std::string listaIsla;
            if (!productosDeIsla(isla, categoria, totalIsla, listaIsla)) continue;
            total += totalIsla;
            if (!lista.empty()) lista += ";";
            lista += listaIsla;
        }
    }
}

//otras islas (protocolo mancomunado)

//productos que otra isla me reservo con 50, valen 60 s hasta que compra con 40
struct ReservaIsla { std::string nombre; int cantidad; double precio; ServidorRegistrado sv; time_t vence; };
static std::vector<ReservaIsla> reservasIslas;
static std::mutex mtxReservasIslas;

//las reservas vencidas se devuelven al servidor de productos (50 con cantidad negativa suma al stock)
static void devolverReservasVencidas() {
    std::vector<ReservaIsla> vencidas;
    {
        std::lock_guard<std::mutex> lock(mtxReservasIslas);
        time_t ahora = time(nullptr);
        for (size_t i = 0; i < reservasIslas.size();) {
            if (reservasIslas[i].vence <= ahora) { vencidas.push_back(reservasIslas[i]); reservasIslas.erase(reservasIslas.begin() + i); }
            else ++i;
        }
    }
    for (auto& r : vencidas) {
        consultarServidorProductos(r.sv, construirMensaje(MI_ID, r.sv.id, "50", {r.nombre, std::to_string(-r.cantidad)}));
        bitacoraRegistrar("ISLA", "reserva vencida de " + r.nombre + ", devueltas " + std::to_string(r.cantidad));
    }
}

//busca un producto (sin importar mayusculas) en los servidores de esta isla
static bool localizarProducto(const std::string& minuscula, ServidorRegistrado& svOut, std::string& nombre, double& precio, int& stock) {
    for (auto& sv : copiaServidores()) {
        if (!sv.activo) continue;
        for (auto& categoria : sv.categorias) {
            MensajeV2 r = parsearMensaje(consultarServidorProductos(sv, construirMensaje(MI_ID, sv.id, "20", {categoria})));
            if (r.tipo != "22" || r.campos.size() < 2) continue;
            for (auto& item : splitV2(r.campos[1], ';')) {
                auto c = splitV2(item, ',');
                if (c.size() < 3 || minusculas(c[0]) != minuscula) continue;
                svOut = sv; nombre = c[0]; precio = std::atof(c[1].c_str()); stock = std::atoi(c[2].c_str());
                return true;
            }
        }
    }
    return false;
}

//responde un mensaje de otra isla: 01 ok, 02/codigo error, 03/valor no existe
static std::string responderIsla(const std::string& linea) {
    static const std::regex RE_TIPO("^[0-9]{2}$");
    static const std::regex RE_CANTIDAD("^[0-9]{1,5}$");
    auto campos = splitV2(linea, '/');
    if (campos.empty() || !std::regex_match(campos[0], RE_TIPO)) return "02/100";
    const std::string tipo = campos[0];

    //10 GET_CATEGORIES
    if (tipo == "10") {
        std::string lista;
        for (auto& c : categoriasDisponibles(false)) lista += (lista.empty() ? "" : ",") + c;
        return "01/" + lista;
    }

    //20 GET_PRODUCTS, solo los de esta isla (si no, dos islas se pasarian la pregunta una a la otra)
    if (tipo == "20") {
        if (campos.size() != 2) return "02/100";
        if (!std::regex_match(campos[1], RE_CATEGORIA)) return "02/102";
        std::string pedida = minusculas(campos[1]), categoria;
        for (auto& c : categoriasDisponibles(false)) if (minusculas(c) == pedida) categoria = c;
        if (categoria.empty()) return "03/" + pedida;
        int total;
        std::string lista;
        productosDeCategoria(categoria, total, lista, false);
        if (total == 0) return "03/" + pedida;
        return "01/" + std::to_string(total) + "/" + lista;
    }

    //50 RESERVE
    if (tipo == "50") {
        if (campos.size() != 3) return "02/100";
        if (!std::regex_match(campos[1], RE_PRODUCTO) || !std::regex_match(campos[2], RE_CANTIDAD)) return "02/102";
        int cantidad = std::stoi(campos[2]);
        if (cantidad <= 0) return "02/102";
        devolverReservasVencidas();

        ServidorRegistrado sv;
        std::string nombre;
        double precio;
        int stock;
        if (!localizarProducto(minusculas(campos[1]), sv, nombre, precio, stock)) return "03/" + minusculas(campos[1]);
        if (stock < cantidad) return "02/103";

        MensajeV2 r = parsearMensaje(consultarServidorProductos(sv, construirMensaje(MI_ID, sv.id, "50", {nombre, std::to_string(cantidad)})));
        if (r.tipo != "51" || r.campos.size() < 3 || std::atoi(r.campos[2].c_str()) != cantidad) return "02/103";

        std::lock_guard<std::mutex> lock(mtxReservasIslas);
        reservasIslas.push_back({nombre, cantidad, precio, sv, time(nullptr) + 60});
        return "01";
    }

    //40 BUY: 40/n/producto,cantidad;... se paga con lo reservado antes
    if (tipo == "40") {
        if (campos.size() != 3) return "02/100";
        static const std::regex RE_N("^[0-9]{1,3}$");
        if (!std::regex_match(campos[1], RE_N)) return "02/102";
        std::vector<std::pair<std::string, int>> pedidos;
        for (auto& item : splitV2(campos[2], ';')) {
            if (item.empty()) continue;
            auto c = splitV2(item, ',');
            if (c.size() != 2 || !std::regex_match(c[0], RE_PRODUCTO) || !std::regex_match(c[1], RE_CANTIDAD)) return "02/102";
            pedidos.push_back({minusculas(c[0]), std::stoi(c[1])});
        }
        if (pedidos.empty() || (int)pedidos.size() != std::stoi(campos[1])) return "02/100";
        devolverReservasVencidas();

        std::lock_guard<std::mutex> lock(mtxReservasIslas);
        //primero se revisa todo sobre una copia, para no gastar reservas si algo falla
        auto copia = reservasIslas;
        double total = 0;
        std::string detalle;
        for (auto& p : pedidos) {
            int falta = p.second;
            double precio = 0;
            std::string nombre;
            for (auto& r : copia) {
                if (falta == 0) break;
                if (minusculas(r.nombre) != p.first || r.cantidad == 0) continue;
                int usa = std::min(falta, r.cantidad);
                r.cantidad -= usa; falta -= usa; precio = r.precio; nombre = r.nombre;
            }
            if (falta > 0) return "02/104"; //sin reserva vigente
            char sub[16]; snprintf(sub, sizeof(sub), "%.2f", precio * p.second);
            total += precio * p.second;
            detalle += (detalle.empty() ? "" : ";") + nombre + "," + std::to_string(p.second) + "," + sub;
        }
        copia.erase(std::remove_if(copia.begin(), copia.end(), [](const ReservaIsla& r) { return r.cantidad == 0; }), copia.end());
        reservasIslas = copia;
        char totalBuf[16]; snprintf(totalBuf, sizeof(totalBuf), "%.2f", total);
        return std::string("01/") + totalBuf + "/" + std::to_string(pedidos.size()) + "/" + detalle;
    }

    return "02/101"; //tipo no soportado
}

//una conexion de otra isla: llega una linea, sale una linea
static void atenderIsla(VSocket* conexion) {
    try {
        conexion->TiempoEspera(2);
        std::string ip = conexion->IpRemota();
        std::string linea = leerMensajeIsla(conexion);
        if (linea.empty()) { conexion->Close(); delete conexion; return; } //conecto y no mando nada
        std::string resp = responderIsla(linea);
        std::cout << ">> [Isla " << ip << "] " << linea << "\n<< " << resp << std::endl;
        bitacoraRegistrar("ISLA", ip + " pide " + linea + " -> " + resp);
        resp += "\n";
        conexion->Write(resp.c_str());
    } catch (const std::exception& e) {
        std::cerr << "[Isla] error: " << e.what() << "\n";
    }
    conexion->Close();
    delete conexion;
}

//hilo que espera a las otras islas por TCP (el mismo 9090 de los anuncios)
static void escucharIslasTCP(const char* ip) {
    try {
        VSocket* s = new Socket('s');
        s->Bind(PUERTO_ISLAS, ip);
        s->MarkPassive(10);
        std::cout << "Otras islas (TCP) en " << (ip ? ip : "todas las interfaces") << ":" << PUERTO_ISLAS << std::endl;
        for (;;) {
            int rawFd = s->WaitForConnection();
            if (rawFd == -1) continue;
            std::thread([rawFd, s]() {
                try {
                    VSocket* conexion = s->CompletarConexion(rawFd);
                    if (conexion != nullptr) atenderIsla(conexion);
                } catch (const std::exception& e) {
                    std::cerr << "[Isla] conexion fallo: " << e.what() << "\n";
                }
            }).detach();
        }
    } catch (const std::exception& e) {
        std::cerr << "[Isla] no se pudo abrir el TCP " << PUERTO_ISLAS << ": " << e.what() << std::endl;
    }
}

//busca el producto en las otras islas (10, 20 de cada categoria) y si alcanza el stock lo reserva con 50
static bool reservarEnIslas(const std::string& producto, int cantidad, double& precio, std::string& islaId) {
    for (auto& isla : islasActivas()) {
        for (auto& categoria : categoriasDeIsla(isla)) {
            if (!islaActiva(isla.id)) break; //se cayo a media busqueda
            int total;
            std::string lista;
            if (!productosDeIsla(isla, categoria, total, lista)) continue;
            for (auto& item : splitV2(lista, ';')) {
                auto c = splitV2(item, ',');
                if (c.size() < 3 || minusculas(c[0]) != minusculas(producto)) continue;
                if (std::atoi(c[2].c_str()) < cantidad) continue;
                auto r = splitV2(consultarIsla(isla, "50/" + minusculas(producto) + "/" + std::to_string(cantidad)), '/');
                if (r.empty() || r[0] != "01") continue;
                precio = std::atof(c[1].c_str());
                islaId = isla.id;
                return true;
            }
        }
    }
    return false;
}

//msgs del cliente

static std::string manejar10ListarCategorias(const MensajeV2& msg) {
    std::ostringstream lista;
    auto categorias = categoriasDisponibles(true); //y las de otras islas
    for (size_t i = 0; i < categorias.size(); ++i) {
        lista << categorias[i];
        if (i + 1 < categorias.size()) lista << ",";
    }
    return construirMensaje(MI_ID, msg.origen, "11", {lista.str()});
}

static std::string manejar20ListarProductos(const MensajeV2& msg) {
    std::string categoria = msg.campos.empty() ? "" : msg.campos[0];

    if (!std::regex_match(categoria, RE_CATEGORIA)) {
        return construirMensaje(MI_ID, msg.origen, "90", {"20", "categoria", categoria});
    }

    int total;
    std::string lista;
    productosDeCategoria(categoria, total, lista, true);
    if (total == 0) {
        //si la categoria era de un servidor que se cayo, no es que no haya productos: la bodega no esta
        for (auto& sv : copiaServidores()) {
            if (!sv.activo && std::find(sv.categorias.begin(), sv.categorias.end(), categoria) != sv.categorias.end())
                return construirMensaje(MI_ID, msg.origen, "90", {"20", "desconectado", categoria});
        }
        return construirMensaje(MI_ID, msg.origen, "23",
            {"No hay productos disponibles en la categoria \"" + categoria + "\""});
    }
    return construirMensaje(MI_ID, msg.origen, "22", {std::to_string(total), lista});
}

static std::string manejar30AgregarCarrito(const MensajeV2& msg) {
    if (msg.campos.size() < 2) return construirMensaje(MI_ID, msg.origen, "90", {"30", "count", ""});
    std::string producto = msg.campos[0];
    std::string countStr = msg.campos[1];

    if (!std::regex_match(producto, RE_PRODUCTO))
        return construirMensaje(MI_ID, msg.origen, "90", {"30", "producto", producto});
    if (!std::regex_match(countStr, RE_COUNT))
        return construirMensaje(MI_ID, msg.origen, "90", {"30", "count", countStr});

    if (std::stoi(countStr) == 0) return construirMensaje(MI_ID, msg.origen, "90", {"30", "count", countStr});

    //se pregunta servidor por servidor hasta localizar el producto
    //precio 0 en el 51 = ese servidor no lo tiene, se sigue con el siguiente
    //si lo tiene pero sin stock suficiente tambien se sigue, por si otro lo tiene
    bool huboRespuesta = false;
    bool encontrado = false;
    double precio = 0;
    int cantidadReservada = 0;
    for (auto& sv : copiaServidores()) {
        if (!sv.activo) continue; //inhabilitado
        std::string reserva = construirMensaje(MI_ID, sv.id, "50", {producto, countStr});
        MensajeV2 r = parsearMensaje(consultarServidorProductos(sv, reserva));
        if (r.tipo != "51" || r.campos.size() < 3) continue;
        huboRespuesta = true;

        double precioSv = std::stod(r.campos[1]);
        int reservadaSv = std::stoi(r.campos[2]);
        if (precioSv <= 0) continue; //no lo tiene

        encontrado = true;
        precio = precioSv;
        cantidadReservada = reservadaSv;
        std::cout << "[Ruta] " << producto << " en " << sv.id << " (reservadas " << reservadaSv << ")" << std::endl;
        bitacoraRegistrar("RUTA", producto + " en " + sv.id + ", reservadas " + std::to_string(reservadaSv) + " de " + countStr);
        if (reservadaSv > 0) break;
    }

    //si en esta isla no se pudo reservar nada, se prueba en las otras islas
    std::string islaRemota;
    int pedido = std::stoi(countStr);
    if (cantidadReservada == 0 && pedido > 0) {
        double precioRemoto;
        if (reservarEnIslas(producto, pedido, precioRemoto, islaRemota)) {
            huboRespuesta = true;
            encontrado = true;
            precio = precioRemoto;
            cantidadReservada = pedido;
            std::cout << "[Ruta] " << producto << " en la isla " << islaRemota << " (reservadas " << pedido << ")" << std::endl;
            bitacoraRegistrar("RUTA", producto + " en la isla " + islaRemota + ", reservadas " + std::to_string(pedido) + " de " + countStr);
        }
    }

    //nadie contesto: error de comunicacion con los servidores
    if (!huboRespuesta) {
        return construirMensaje(MI_ID, msg.origen, "90", {"30", "comunicacion", producto});
    }
    //ninguno lo tiene: 32 con cantidad 0, el cliente avisa que no se puede procesar
    if (!encontrado) {
        std::cout << "[Ruta] " << producto << " no esta en ningun servidor" << std::endl;
        bitacoraRegistrar("RUTA", producto + " no esta en ningun servidor");
    }

    //nada reservado: 90 con el motivo (inexistente o inventario), el HTTP lo convierte en 404 o 409
    if (cantidadReservada == 0) {
        return construirMensaje(MI_ID, msg.origen, "90", {"30", encontrado ? "inventario" : "inexistente", producto});
    }

    //32 lleva la cantidad que pudo reservar
    if (cantidadReservada > 0) {
        std::lock_guard<std::mutex> lock(mtxCarritos);
        carritos[msg.origen].push_back({producto, precio, cantidadReservada, islaRemota});
    }

    char precioBuf[16];
    snprintf(precioBuf, sizeof(precioBuf), "%.2f", precio);
    return construirMensaje(MI_ID, msg.origen, "32", {producto, precioBuf, std::to_string(cantidadReservada)});
}

static std::string manejar40Factura(const MensajeV2& msg) {
    std::string countStr = msg.campos.empty() ? "0" : msg.campos[0];

    //se saca el carrito y se suelta el mutex, porque comprar en otra isla es una consulta por red
    std::vector<ItemCarrito> carrito;
    {
        std::lock_guard<std::mutex> lock(mtxCarritos);
        carrito = carritos[msg.origen];
        if (countStr != "0") carritos[msg.origen].clear(); //el pedido queda cerrado
    }

    if (countStr == "0" || carrito.empty()) {
        return construirMensaje(MI_ID, msg.origen, "42", {"El carrito esta vacio"});
    }

    //la factura se arma con lo que ya se confirmo en ADD_TO_CART (30)
    std::string detalle;
    double total = 0;
    int lineas = 0;
    std::map<std::string, std::vector<ItemCarrito>> deOtrasIslas;
    for (auto& item : carrito) {
        if (!item.isla.empty()) { deOtrasIslas[item.isla].push_back(item); continue; }
        double subtotal = item.precio * item.cantidad;
        total += subtotal;
        char sub[16]; snprintf(sub, sizeof(sub), "%.2f", subtotal);
        detalle += (detalle.empty() ? "" : ";") + item.nombre + "," + std::to_string(item.cantidad) + "," + sub;
        ++lineas;
    }

    //lo de otras islas se compra con un 40 por isla (40/n/producto,cantidad;...)
    for (auto& par : deOtrasIslas) {
        std::string pedido;
        for (auto& item : par.second) pedido += (pedido.empty() ? "" : ";") + item.nombre + "," + std::to_string(item.cantidad);
        std::string respuesta;
        for (auto& isla : islasActivas()) {
            if (isla.id == par.first) respuesta = consultarIsla(isla, "40/" + std::to_string(par.second.size()) + "/" + pedido);
        }
        auto r = splitV2(respuesta, '/');
        if (r.size() < 4 || r[0] != "01") {
            std::cout << "[Ruta] no se pudo comprar en la isla " << par.first << std::endl;
            bitacoraRegistrar("ERROR", "no se pudo comprar en la isla " + par.first + ": " + respuesta);
            continue;
        }
        total += std::atof(r[1].c_str());
        lineas += std::atoi(r[2].c_str());
        detalle += (detalle.empty() ? "" : ";") + r[3];
        bitacoraRegistrar("RUTA", "compra en la isla " + par.first + " por " + r[1]);
    }

    if (lineas == 0) return construirMensaje(MI_ID, msg.origen, "42", {"No se pudo facturar"});
    char totalBuf[16]; snprintf(totalBuf, sizeof(totalBuf), "%.2f", total);
    return construirMensaje(MI_ID, msg.origen, "41", {totalBuf, std::to_string(lineas), detalle});
}

//93 REQUEST_SERVERS: 94 devuelve la cantidad y "id,host,puerto,cat1+cat2;..."
static std::string manejar93Servidores(const MensajeV2& msg) {
    auto lista = copiaServidores();
    std::string items;
    for (size_t i = 0; i < lista.size(); ++i) {
        std::string cats;
        for (size_t j = 0; j < lista[i].categorias.size(); ++j) cats += (j ? "+" : "") + lista[i].categorias[j];
        items += lista[i].id + "," + lista[i].host + "," + std::to_string(lista[i].puerto) + "," + cats + (lista[i].activo ? "" : ",inhabilitado");
        if (i + 1 < lista.size()) items += ";";
    }
    return construirMensaje(MI_ID, msg.origen, "94", {std::to_string(lista.size()), items});
}

//95 REQUEST_ROUTES: 96 devuelve la tabla de rutas, cuantas categorias y "categoria,id1+id2;..."
static std::string manejar95Rutas(const MensajeV2& msg) {
    std::map<std::string, std::vector<std::string>> rutas; //categoria -> servidores que la publicaron
    for (auto& sv : copiaServidores()) {
        if (!sv.activo) continue; //inhabilitado
        for (auto& c : sv.categorias) rutas[c].push_back(sv.id);
    }
    //las categorias de otras islas se ven con el id de la isla
    for (auto& isla : islasActivas()) {
        for (auto& c : categoriasDeIsla(isla)) rutas[c].push_back(isla.id);
    }
    std::string items;
    for (auto& par : rutas) {
        if (!items.empty()) items += ";";
        items += par.first + ",";
        for (size_t j = 0; j < par.second.size(); ++j) items += (j ? "+" : "") + par.second[j];
    }
    return construirMensaje(MI_ID, msg.origen, "96", {std::to_string(rutas.size()), items});
}

//97 REQUEST_SUMMARY: 98 devuelve el analisis de la bitacora
//total / primero / ultimo / "TIPO,cantidad;..." / "servidor,busquedas,unidades;..."
static std::string manejar97Resumen(const MensajeV2& msg) {
    ResumenBitacora r = analizarBitacora(ARCHIVO_BITACORA);
    std::string tipos, usos;
    for (size_t i = 0; i < r.porTipo.size(); ++i) {
        tipos += r.porTipo[i].first + "," + std::to_string(r.porTipo[i].second);
        if (i + 1 < r.porTipo.size()) tipos += ";";
    }
    for (size_t i = 0; i < r.usoServidores.size(); ++i) {
        usos += r.usoServidores[i].servidor + "," + std::to_string(r.usoServidores[i].rutas) + "," + std::to_string(r.usoServidores[i].unidades);
        if (i + 1 < r.usoServidores.size()) usos += ";";
    }
    return construirMensaje(MI_ID, msg.origen, "98", {std::to_string(r.total), r.primero, r.ultimo, tipos, usos});
}

//87 REQUEST_LOG: las ultimas n lineas de la bitacora, 88 las devuelve una por campo
static std::string manejar87Bitacora(const MensajeV2& msg) {
    int n = 20;
    if (!msg.campos.empty()) {
        if (!std::regex_match(msg.campos[0], RE_COUNT)) return construirMensaje(MI_ID, msg.origen, "90", {"87", "count", msg.campos[0]});
        n = std::stoi(msg.campos[0]);
    }
    //con un segundo campo (id del servidor) se pide la bitacora de ese servidor de productos
    if (msg.campos.size() >= 2 && msg.campos[1] != MI_ID && msg.campos[1] != "-") {
        for (auto& sv : copiaServidores()) {
            if (sv.id != msg.campos[1]) continue;
            std::string r = consultarServidorProductos(sv, construirMensaje(MI_ID, sv.id, "87", {std::to_string(n)}));
            if (r.empty()) return construirMensaje(MI_ID, msg.origen, "90", {"87", "comunicacion", sv.id});
            return r;
        }
        return construirMensaje(MI_ID, msg.origen, "90", {"87", "servidor", msg.campos[1]});
    }
    auto lineas = bitacoraUltimas(n);
    std::vector<std::string> campos = {std::to_string(lineas.size())};
    campos.insert(campos.end(), lineas.begin(), lineas.end());
    return construirMensaje(MI_ID, msg.origen, "88", campos);
}

static std::string despachar(const std::string& lineaProtocolo) {
    MensajeV2 msg = parsearMensaje(lineaProtocolo);
    if (msg.tipo.empty()) {
        bitacoraRegistrar("ERROR", "mensaje malformado de un cliente");
        return construirMensaje(MI_ID, "CLI_00", "90", {"?", "mensaje", "malformado"});
    }

    //las consultas de administracion (bitacora, servidores, rutas, resumen) no se anotan, si no cada consulta llenaria la bitacora
    if (msg.tipo == "87") return manejar87Bitacora(msg);
    if (msg.tipo == "93") return manejar93Servidores(msg);
    if (msg.tipo == "95") return manejar95Rutas(msg);
    if (msg.tipo == "97") return manejar97Resumen(msg);

    std::string detalle = msg.origen + " pide " + msg.tipo;
    for (auto& c : msg.campos) detalle += " " + c;
    bitacoraRegistrar("PETICION", detalle);

    std::string respuesta;
    if (msg.tipo == "10") respuesta = manejar10ListarCategorias(msg);
    else if (msg.tipo == "20") respuesta = manejar20ListarProductos(msg);
    else if (msg.tipo == "30") respuesta = manejar30AgregarCarrito(msg);
    else if (msg.tipo == "40") respuesta = manejar40Factura(msg);
    else respuesta = construirMensaje(MI_ID, msg.origen, "90", {msg.tipo, "tipo_mensaje", msg.tipo});

    //los errores (90) quedan anotados aparte
    if (parsearMensaje(respuesta).tipo == "90") bitacoraRegistrar("ERROR", "respuesta 90 a " + msg.origen + " por " + msg.tipo);
    return respuesta;
}

//arma la pagina HTML preguntandole al Server por el protocolo
static std::string generarPaginaHTML() {
    std::vector<std::string> categorias = categoriasDisponibles(true);

    std::ostringstream html;
    html << "<!DOCTYPE html>\n<html lang=\"es\">\n<head>\n"
         << "<meta charset=\"utf-8\">\n"
         << "<title>TicAmazon - Servidor de productos</title>\n"
         << "<style>\n"
         << "body{font-family:sans-serif;max-width:700px;margin:2rem auto;padding:0 1rem;color:#222}\n"
         << "h1{color:#b34700}\n"
         << "h2{border-bottom:2px solid #eee;padding-bottom:.3rem;margin-top:2rem}\n"
         << "table{width:100%;border-collapse:collapse;margin-top:.5rem}\n"
         << "th,td{text-align:left;padding:.4rem .6rem;border-bottom:1px solid #eee}\n"
         << "th{background:#f7f7f7}\n"
         << ".vacio{color:#888;font-style:italic}\n"
         << "footer{margin-top:2rem;color:#888;font-size:.85rem}\n"
         << "</style>\n</head>\n<body>\n"
         << "<h1>Servidor de productos &mdash; " << MI_ID << "</h1>\n"
         << "<p><a href=\"/panel\">Ver el panel con servidores, rutas e islas</a></p>\n"
         << "<p>Categorias disponibles en esta isla: ";
    for (size_t i = 0; i < categorias.size(); ++i) {
        html << categorias[i];
        if (i + 1 < categorias.size()) html << ", ";
    }
    html << "</p>\n";

    for (auto& categoria : categorias) {
        html << "<h2>" << categoria << "</h2>\n";
        int total;
        std::string lista;
        productosDeCategoria(categoria, total, lista, true);
        if (total == 0) {
            html << "<p class=\"vacio\">(sin productos)</p>\n";
            continue;
        }
        html << "<table>\n<tr><th>Producto</th><th>Precio</th><th>Stock</th></tr>\n";
        auto items = splitV2(lista, ';');
        for (auto& item : items) {
            if (item.empty()) continue;
            auto campos = splitV2(item, ',');
            if (campos.size() < 3) continue;
            html << "<tr><td>" << campos[0] << "</td><td>$" << campos[1]
                 << "</td><td>" << campos[2] << "</td></tr>\n";
        }
        html << "</table>\n";
    }

    html << "<footer>Generado por " << MI_ID
         << " &mdash; Isla 4 :)</footer>\n</body>\n</html>\n";
    return html.str();
}

//datos para el panel (/api/estado)
static std::string IP_PRIVADA_TXT = "-", IP_PUBLICA_TXT = "-";

static std::string jsonEsc(const std::string& s) {
    std::string r;
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { r += '\\'; r += c; }
        else if (c == '\n') r += "\\n";
        else if (c < 0x20) r += ' ';
        else r += c;
    }
    return r;
}

static std::string jsonLista(const std::vector<std::string>& v) {
    std::string r = "[";
    for (size_t i = 0; i < v.size(); ++i) r += std::string(i ? "," : "") + "\"" + jsonEsc(v[i]) + "\"";
    return r + "]";
}

//las categorias de otra isla se guardan 10 s, para que el panel no la consulte en cada refresco
static std::vector<std::string> categoriasDeIslaConCache(const IslaConocida& isla) {
    static std::map<std::string, std::pair<time_t, std::vector<std::string>>> cache;
    static std::mutex mtxCache;
    {
        std::lock_guard<std::mutex> lock(mtxCache);
        auto it = cache.find(isla.id);
        if (it != cache.end() && time(nullptr) - it->second.first < 10) return it->second.second;
    }
    auto cats = categoriasDeIsla(isla);
    std::lock_guard<std::mutex> lock(mtxCache);
    cache[isla.id] = {time(nullptr), cats};
    return cats;
}

static std::string generarJsonEstado() {
    std::map<std::string, std::vector<std::string>> rutas; //categoria -> quien la tiene
    std::vector<std::string> todas;
    auto agregarCat = [&](const std::string& c) { if (std::find(todas.begin(), todas.end(), c) == todas.end()) todas.push_back(c); };

    std::string servidoresJson = "[";
    bool primero = true;
    for (auto& sv : copiaServidores()) {
        servidoresJson += std::string(primero ? "" : ",") + "{\"id\":\"" + jsonEsc(sv.id) + "\",\"host\":\"" + jsonEsc(sv.host) + "\",\"puerto\":"
                        + std::to_string(sv.puerto) + ",\"activo\":" + (sv.activo ? "true" : "false") + ",\"categorias\":" + jsonLista(sv.categorias) + "}";
        primero = false;
        if (!sv.activo) continue;
        for (auto& c : sv.categorias) { rutas[c].push_back(sv.id); agregarCat(c); }
    }
    servidoresJson += "]";

    std::string islasJson = "[";
    primero = true;
    for (auto& isla : todasLasIslas()) {
        std::vector<std::string> cats;
        if (isla.activa) cats = categoriasDeIslaConCache(isla);
        bool activa = islaActiva(isla.id); //puede haberse inhabilitado al preguntarle
        islasJson += std::string(primero ? "" : ",") + "{\"id\":\"" + jsonEsc(isla.id) + "\",\"ip\":\"" + jsonEsc(isla.ip) + "\",\"puerto\":"
                   + std::to_string(isla.puerto) + ",\"activa\":" + (activa ? "true" : "false") + ",\"categorias\":" + jsonLista(cats) + "}";
        primero = false;
        if (!activa) continue;
        for (auto& c : cats) { rutas[c].push_back(isla.id); agregarCat(c); }
    }
    islasJson += "]";

    std::string rutasJson = "[";
    primero = true;
    for (auto& par : rutas) {
        rutasJson += std::string(primero ? "" : ",") + "{\"categoria\":\"" + jsonEsc(par.first) + "\",\"destinos\":" + jsonLista(par.second) + "}";
        primero = false;
    }
    rutasJson += "]";

    return "{\"id\":\"" + MI_ID + "\",\"ip_privada\":\"" + jsonEsc(IP_PRIVADA_TXT) + "\",\"ip_publica\":\"" + jsonEsc(IP_PUBLICA_TXT)
         + "\",\"servidores\":" + servidoresJson + ",\"islas\":" + islasJson + ",\"rutas\":" + rutasJson
         + ",\"categorias\":" + jsonLista(todas) + ",\"bitacora\":" + jsonLista(bitacoraUltimas(60)) + "}";
}

//atencion HTTP de cada cliente, un hilo por conexion
//GET devuelve el catalogo en HTML para navegador/curl sin cuerpo
//POST habla el protocolo
static void atenderCliente(VSocket* cliente) {
    auto leer = [cliente](void* buf, size_t n) -> size_t {
        return cliente->Read(buf, n);
    };

    PeticionHTTP req = leerPeticionHTTP(leer);
    if (!req.valida) { cliente->Close(); delete cliente; return; }

    std::string respuesta, http;
    if (req.metodo == "GET" && req.ruta.rfind("/api/estado", 0) == 0) {
        respuesta = generarJsonEstado();
        http = construirRespuestaHTTP(200, respuesta, "application/json; charset=utf-8");
    } else if (req.metodo == "GET" && (req.ruta.rfind("/panel", 0) == 0 || req.ruta.rfind("/rutas", 0) == 0)) {
        respuesta = PAGINA_PANEL;
        http = construirRespuestaHTTP(200, respuesta, "text/html; charset=utf-8");
        std::cout << "[GET] panel servido" << std::endl;
        bitacoraRegistrar("PETICION", "GET panel en HTML");
    } else if (req.metodo == "GET") {
        respuesta = generarPaginaHTML();
        http = construirRespuestaHTTP(200, respuesta, "text/html; charset=utf-8");
        std::cout << "[GET] pagina de catalogo servida" << std::endl;
        bitacoraRegistrar("PETICION", "GET catalogo en HTML");
    } else {
        std::cout << ">> " << req.metodo << " " << req.ruta << " | cuerpo: " << req.cuerpo << std::endl;
        respuesta = despachar(req.cuerpo);
        std::cout << "<< " << respuesta << std::endl;
        //400 mensaje invalido, 404 no existe, 409 sin inventario, 502 no hubo comunicacion, 503 bodega desconectada
        MensajeV2 r = parsearMensaje(respuesta);
        int codigo = 200;
        if (r.tipo == "90") {
            std::string motivo = r.campos.size() >= 2 ? r.campos[1] : "";
            codigo = motivo == "comunicacion" ? 502
                   : motivo == "desconectado" ? 503
                   : motivo == "inexistente" ? 404
                   : motivo == "inventario" ? 409
                   : 400;
        } else if (r.tipo == "23") {
            codigo = 404; //categoria sin productos
        } else if (r.tipo == "42") {
            codigo = 409; //carrito vacio o no se pudo facturar
        }
        http = construirRespuestaHTTP(codigo, respuesta);
    }

    cliente->Write(http.c_str(), http.size());
    cliente->Close();
    delete cliente;
}

//"-" en un argumento opcional = no se pasa
static const char* opcional(const char* arg) {
    return std::string(arg) == "-" ? nullptr : arg;
}

int main(int argc, char** argv) {
    if (argc < 3 || argc > 6) {
        std::cerr << "Uso: " << argv[0] << " <puerto_cliente> <puerto_registro> [ip_red_publica|-] [ip_red_privada|-] [ip_broadcast]\n";
        return 1;
    }

    //las senales se bloquean antes de crear hilos, y un hilo las espera para avisar la baja a las otras islas
    sigset_t senales;
    sigemptyset(&senales);
    sigaddset(&senales, SIGINT);
    sigaddset(&senales, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &senales, nullptr);

    int puertoHTTP = std::atoi(argv[1]);
    int puertoRegistro = std::atoi(argv[2]);
    //ip de la publica (10.1.35) y si se pasa, a los clientes solo se les atiende por ahi, si no, se escucha en todas
    const char* ipPublica = (argc >= 4) ? opcional(argv[3]) : nullptr;
    //ip de la privada: por ahi se registran los servidores de productos
    const char* ipPrivada = (argc >= 5) ? opcional(argv[4]) : nullptr;
    //direccion de broadcast de la isla (ej. 172.16.123.79), si se pasa los servidores pueden encontrarnos
    const char* ipBroadcast = (argc == 6) ? opcional(argv[5]) : nullptr;

    //nada de 255.255.255.255, solo la red de la isla
    if (ipBroadcast != nullptr && !broadcastPermitido(ipBroadcast)) {
        std::cerr << "ip_broadcast no permitida: " << ipBroadcast << " (tiene que empezar con 172.16.123.)\n";
        return 1;
    }

    //solo un intermediario por isla: si alguien contesta el 80, no arranco
    if (ipBroadcast != nullptr) {
        std::string ipOtro;
        if (hayOtroIntermediario(MI_ID, ipBroadcast, ipOtro)) {
            std::cerr << "Ya hay un intermediario en la isla (" << ipOtro << "), no se inicia otro\n";
            return 1;
        }
    }

    exigirCertificado(CERT_FILE);
    bitacoraAbrir(ARCHIVO_BITACORA);
    bitacoraRegistrar("ARRANQUE", MI_ID + " atendiendo clientes en el puerto " + std::to_string(puertoHTTP) + " y registros en el " + std::to_string(puertoRegistro));

    VSocket* s1 = new SSLSocket((char*)CERT_FILE, (char*)KEY_FILE, false);
    s1->Bind(puertoHTTP, ipPublica);
    s1->MarkPassive(10);

    std::cout << "-- Intermediario " << MI_ID << " --" << std::endl;
    std::cout << "Listening HTTP en " << (ipPublica ? ipPublica : "todas las interfaces") << ":" << puertoHTTP << std::endl;
    std::thread(escucharRegistros, puertoRegistro, ipPrivada).detach();

    //descubrimiento: contesta a los servidores que nos buscan y llama a los que ya estaban levantados
    static std::atomic<bool> seguirDescubriendo(true);
    if (ipBroadcast != nullptr) {
        std::thread(escucharServidores, MI_ID, puertoRegistro, std::ref(seguirDescubriendo)).detach();
        std::this_thread::sleep_for(std::chrono::milliseconds(300)); //para que ya este escuchando el registro
        llamarServidores(MI_ID, ipBroadcast, puertoRegistro);
    }

    //otras islas: anuncios por UDP y datos por TCP en el 9090
    static std::atomic<bool> seguirIslas(true);
    IP_PRIVADA_TXT = ipPrivada ? ipPrivada : "-";
    IP_PUBLICA_TXT = ipPublica ? ipPublica : "-";
    std::string miIp = ipPrivada ? ipPrivada : ipPropia();
    MI_IP_ISLAS = miIp;
    if (miIp.empty()) std::cout << "[Islas] no se pudo saber mi ip, pasa la ip_red_privada para anunciarme" << std::endl;
    std::thread(escucharIslasTCP, ipPrivada).detach();
    std::thread(escucharIslas, MI_ID, miIp, PUERTO_ISLAS, std::ref(seguirIslas)).detach();
    std::this_thread::sleep_for(std::chrono::milliseconds(300)); //para que ya este escuchando
    if (!miIp.empty()) anunciarse(MI_ID, miIp, PUERTO_ISLAS);
    vigilarIslas(MI_ID, miIp, PUERTO_ISLAS, seguirIslas); //un hilo por cada otra isla
    std::thread([senales]() {
        int recibida;
        sigwait(&senales, &recibida);
        anunciarBaja(MI_ID);
        bitacoraRegistrar("PARADA", MI_ID + " se detuvo");
        std::cout << "\nBaja anunciada a las otras islas, adios" << std::endl;
        _exit(0);
    }).detach();

    for (;;) {
        int rawFd = s1->WaitForConnection(); // solo aceptar la conexion
        if (rawFd == -1) continue;

        std::thread([rawFd, s1]() {

            VSocket* cliente = nullptr;
            try {
                cliente = s1->CompletarConexion(rawFd);
                if (cliente == nullptr) {
                    std::cerr << "[Intermediario] SSL fallido con un cliente\n";
                    return;
                }
                atenderCliente(cliente);
            } catch (const std::exception& e) {

                std::cerr << "[Intermediario] conexion con un cliente fallo (" << e.what()
                           << "), se descarta esa conexion, el servidor se mantiene\n";
                delete cliente; // por si atenderCliente no alcanzo a limpiarlo
            }
        }).detach();
    }
}