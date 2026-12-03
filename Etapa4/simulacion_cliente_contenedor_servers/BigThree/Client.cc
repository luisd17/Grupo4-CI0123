#include <iostream>
#include <algorithm>
#include <string>
#include <sstream>
#include <vector>
#include <iomanip>
#include <cstring>
#include <cstdlib>
#include <cctype>

#include "VSocket.h"
#include "Socket.h"
#include "SSLSocket.h"
#include "protocolo.h"

//a quien le habla este cliente
static std::string INTERMEDIO_HOST = "127.0.0.1"; //./cliente <ip> [puerto] lo cambia
static int INTERMEDIO_PORT = 8080;
static const std::string MI_ID = "CLI_04"; //id de cliente
static const std::string DESTINO_INT = "INT_04"; //intermediario de la isla

//carrito
struct ItemLocal { std::string nombre; int cantidad; };
static std::vector<ItemLocal> carritoLocal;

//funciones auxiliares

bool esNum(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) if (!isdigit((unsigned char)c)) return false;
    return true;
}

std::string aMinusculas(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = (char)tolower((unsigned char)c);
    return r;
}


//filtra HTML para mostrar solo el texto de la pagina
std::string quitarEtiquetasHTML(const std::string& html) {
    std::string out;
    std::string bajo = aMinusculas(html); //para busca cierres sin importar mayusculas
    bool espacioPendiente = false;
    bool filaConCelda = false;

    auto saltoLinea = [&]() {
        while (!out.empty() && out.back() == ' ') out.pop_back();
        if (!out.empty() && out.back() != '\n') out += '\n';
        espacioPendiente = false;
    };
    auto lineaEnBlanco = [&]() {
        saltoLinea();
        if (out.size() >= 2 && out.compare(out.size() - 2, 2, "\n\n") != 0) out += '\n';
    };
    auto agregarTexto = [&](const std::string& t) {
        for (char c : t) {
            if (isspace((unsigned char)c)) { espacioPendiente = true; continue; }
            if (espacioPendiente && !out.empty() && out.back() != '\n') out += ' ';
            espacioPendiente = false;
            out += c;
        }
    };

    size_t i = 0;
    while (i < html.size()) {
        char c = html[i];

        if (c == '<') {
            //comentario <!-- ... -->
            if (html.compare(i, 4, "<!--") == 0) {
                size_t fin = html.find("-->", i + 4);
                i = (fin == std::string::npos) ? html.size() : fin + 3;
                continue;
            }
            size_t fin = html.find('>', i);
            if (fin == std::string::npos) { agregarTexto(html.substr(i)); break; } //'<' suelto
            std::string interior = html.substr(i + 1, fin - i - 1);
            i = fin + 1;

            bool cierre = !interior.empty() && interior[0] == '/';
            std::string nombre;
            for (size_t k = cierre ? 1 : 0; k < interior.size(); ++k) {
                if (!isalnum((unsigned char)interior[k]) && interior[k] != '!') break;
                nombre += (char)tolower((unsigned char)interior[k]);
            }

            //lo que esta adentro de head/style/script no es texto de la pagina
            if (!cierre && (nombre == "head" || nombre == "style" || nombre == "script")) {
                size_t pc = bajo.find("</" + nombre, i);
                size_t gt = (pc == std::string::npos) ? std::string::npos : bajo.find('>', pc);
                i = (gt == std::string::npos) ? html.size() : gt + 1;
                continue;
            }

            if (nombre == "br") saltoLinea();
            else if (nombre == "h1" || nombre == "h2" || nombre == "h3") { cierre ? saltoLinea() : lineaEnBlanco(); }
            else if (nombre == "tr") { saltoLinea(); filaConCelda = false; }
            else if ((nombre == "td" || nombre == "th") && !cierre) {
                if (filaConCelda) {
                    while (!out.empty() && out.back() == ' ') out.pop_back();
                    out += " | ";
                    espacioPendiente = false;
                }
                filaConCelda = true;
            }
            else if (nombre == "p" || nombre == "div" || nombre == "table" || nombre == "footer" ||
                     nombre == "ul" || nombre == "ol" || nombre == "li" || nombre == "body" ||
                     nombre == "html" || nombre == "section" || nombre == "header") saltoLinea();
            //cualquier otra etiqueta simplemente se descarta

        } else if (c == '&') {
            size_t pv = html.find(';', i);
            if (pv != std::string::npos && pv - i <= 8) {
                std::string ent = html.substr(i + 1, pv - i - 1);
                std::string rep;
                bool conocida = true;
                if (ent == "amp") rep = "&";
                else if (ent == "lt") rep = "<";
                else if (ent == "gt") rep = ">";
                else if (ent == "quot") rep = "\"";
                else if (ent == "apos") rep = "'";
                else if (ent == "nbsp") rep = " ";
                else if (ent == "mdash" || ent == "ndash") rep = "-";
                else if (ent.size() > 1 && ent[0] == '#') {
                    long n = (ent[1] == 'x' || ent[1] == 'X') ? strtol(ent.c_str() + 2, nullptr, 16)
                                                              : strtol(ent.c_str() + 1, nullptr, 10);
                    rep = (n > 0 && n < 128) ? std::string(1, (char)n) : "?";
                }
                else conocida = false;
                if (conocida) { agregarTexto(rep); i = pv + 1; continue; }
            }
            agregarTexto("&");
            ++i;

        } else {
            agregarTexto(std::string(1, c));
            ++i;
        }
    }
    saltoLinea();
    return out;
}

//lee toda la respuesta HTTP hasta que el servidor cierre la conexion
std::string leerRespuestaCompleta(VSocket* socket) {
    char buffer[4096];
    std::string acumulado;
    try {
        size_t leidos;
        while ((leidos = socket->Read(buffer, sizeof(buffer) - 1)) > 0) {
            acumulado.append(buffer, leidos);
        }
    } catch (const std::exception&) {
        //lo acumulado hasta aqui es lo que hay
    }
    return acumulado;
}

struct RespuestaIntermediario {
    bool exito = false;
    int codigoHTTP = -1;
    std::string mensajeProtocolo; // cuerpo ya extraido (ORIGEN|DESTINO/TIPO/... o la pagina, ya sin etiquetas HTML)
};

/**
 * enviarPeticionHTTP - abre una conexion SSL al intermediario, manda la
 * peticion HTTP ya armada (POST o GET) y devuelve la respuesta separada en
 * codigo HTTP + cuerpo. Si la respuesta es HTML, le quita las etiquetas
 * antes de devolverla, asi lo que se despliega siempre es texto limpio.
 */
RespuestaIntermediario enviarPeticionHTTP(const std::string& peticion) {
    RespuestaIntermediario resultado;
    VSocket* client = nullptr;
    try {
        client = new SSLSocket(false);

        if (client->Connect(INTERMEDIO_HOST.c_str(), INTERMEDIO_PORT) != 0) {
            throw std::runtime_error("Connect fallo");
        }
        client->Write(peticion.c_str());

        std::string respuestaCompleta = leerRespuestaCompleta(client);
        delete client;
        client = nullptr;

        resultado.exito = true;
        resultado.codigoHTTP = extraerCodigoRespuesta(respuestaCompleta);
        if (resultado.codigoHTTP != 200) std::cout << "  (HTTP " << resultado.codigoHTTP << ")\n";
        resultado.mensajeProtocolo = extraerCuerpoRespuesta(respuestaCompleta);

        //el tipo de contenido viene en las cabeceras, antes de la linea en blanco
        std::string cabeceras = aMinusculas(respuestaCompleta.substr(0, respuestaCompleta.find("\r\n\r\n")));
        if (cabeceras.find("content-type: text/html") != std::string::npos) {
            resultado.mensajeProtocolo = quitarEtiquetasHTML(resultado.mensajeProtocolo);
        }
    } catch (const std::exception& e) {
        std::cerr << "  (no se pudo hablar con el intermediario: " << e.what() << ")\n";
        if (client) delete client;
        resultado.exito = false;
    }
    return resultado;
}

//manda un mensaje del protocolo en el cuerpo de un POST /mensaje
RespuestaIntermediario enviarAlIntermediario(const std::string& mensajeProtocolo) {
    return enviarPeticionHTTP(construirPeticionHTTP("/mensaje", INTERMEDIO_HOST, mensajeProtocolo));
}

//convierte "nombre,precio,stock;nombre,precio,stock;..." en filas para imprimir
void imprimirListaProductos(const std::string& lista) {
    auto items = splitV2(lista, ';');
    for (auto& item : items) {
        if (item.empty()) continue;
        auto campos = splitV2(item, ',');
        std::cout << "  - " << (campos.size() > 0 ? campos[0] : "?")
                   << " | precio: " << (campos.size() > 1 ? campos[1] : "?")
                   << " | stock: " << (campos.size() > 2 ? campos[2] : "?") << "\n";
    }
}

//pruebas

void pruebaCategorias() {
    std::string peticion = construirMensaje(MI_ID, DESTINO_INT, "10", {});
    std::cout << "\n[Cliente -> Intermediario] " << peticion << "\n";

    auto r = enviarAlIntermediario(peticion);
    if (!r.exito) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (no se pudo conectar)\n";
        return;
    }
    std::cout << "  (HTTP " << r.codigoHTTP << ")\n";
    std::cout << "[Intermediario -> Cliente] " << r.mensajeProtocolo << "\n";

    MensajeV2 resp = parsearMensaje(r.mensajeProtocolo);
    if (resp.tipo == "11" && !resp.campos.empty()) {
        std::cout << "  Categorias disponibles: " << resp.campos[0] << "\n";
    }
}

void pruebaListCat(const std::string& categoria) {
    std::string peticion = construirMensaje(MI_ID, DESTINO_INT, "20", {categoria});
    std::cout << "\n[Cliente -> Intermediario] " << peticion << "\n";

    auto r = enviarAlIntermediario(peticion);
    if (!r.exito) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (no se pudo conectar)\n";
        return;
    }
    std::cout << "  (HTTP " << r.codigoHTTP << ")\n";
    std::cout << "[Intermediario -> Cliente] " << r.mensajeProtocolo << "\n";

    MensajeV2 resp = parsearMensaje(r.mensajeProtocolo);
    if (resp.tipo == "22" && resp.campos.size() >= 2) {
        std::cout << "  " << resp.campos[0] << " producto(s):\n";
        imprimirListaProductos(resp.campos[1]);
    } else if (resp.tipo == "23" && !resp.campos.empty()) {
        std::cout << "  " << resp.campos[0] << "\n";
    }
}

void pruebaAgregarCarrito(const std::string& args) {
    size_t espacio = args.find_last_of(' ');
    if (espacio == std::string::npos || espacio == 0) {
        std::cout << "[Cliente] Uso: AGREGAR <nombre_producto> <cantidad>\n";
        return;
    }
    std::string nombre = args.substr(0, espacio);
    std::string cantidadStr = args.substr(espacio + 1);
    if (!esNum(cantidadStr)) {
        std::cout << "[Cliente] Cantidad invalida: '" << cantidadStr << "'\n";
        return;
    }

    std::string peticion = construirMensaje(MI_ID, DESTINO_INT, "30", {nombre, cantidadStr});
    std::cout << "\n[Cliente -> Intermediario] " << peticion << "\n";

    auto r = enviarAlIntermediario(peticion);
    if (!r.exito) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (no se pudo conectar)\n";
        return;
    }
    std::cout << "[Intermediario -> Cliente] " << r.mensajeProtocolo << "\n";

    MensajeV2 resp = parsearMensaje(r.mensajeProtocolo);
    if (resp.tipo == "90" && resp.campos.size() >= 2) {
        const std::string& motivo = resp.campos[1];
        if (motivo == "inexistente") std::cout << "  No se pudo agregar: el producto no existe en ninguna bodega.\n";
        else if (motivo == "inventario") std::cout << "  No se pudo agregar: no hay inventario suficiente.\n";
        else if (motivo == "comunicacion") std::cout << "  No se pudo agregar: no hay comunicacion con las bodegas.\n";
        else std::cout << "  No se pudo agregar (" << motivo << ").\n";
    } else if (resp.tipo == "32" && resp.campos.size() >= 3) {
        int cantidadPedida = std::stoi(cantidadStr);
        int cantidadConfirmada = std::stoi(resp.campos[2]);
        if (cantidadConfirmada <= 0) {
            std::cout << "  No se pudo agregar (sin stock o producto no encontrado).\n";
        } else if (cantidadConfirmada < cantidadPedida) {
            carritoLocal.push_back({nombre, cantidadConfirmada});
            std::cout << "  Agregado al carrito, pero solo " << cantidadConfirmada
                       << " de " << cantidadPedida << " pedidas (stock insuficiente).\n";
        } else {
            carritoLocal.push_back({nombre, cantidadConfirmada});
            std::cout << "  Agregado al carrito.\n";
        }
    }
}

void pruebaFactura() {
    int count = (int)carritoLocal.size();
    std::string peticion;
    if (count == 0) {
        peticion = construirMensaje(MI_ID, DESTINO_INT, "40", {"0"});
    } else {
        std::ostringstream detalle;
        for (size_t i = 0; i < carritoLocal.size(); ++i) {
            detalle << carritoLocal[i].nombre << "," << carritoLocal[i].cantidad;
            if (i + 1 < carritoLocal.size()) detalle << ";";
        }
        peticion = construirMensaje(MI_ID, DESTINO_INT, "40", {std::to_string(count), detalle.str()});
    }
    std::cout << "\n[Cliente -> Intermediario] " << peticion << "\n";

    auto r = enviarAlIntermediario(peticion);
    if (!r.exito) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (no se pudo conectar)\n";
        return;
    }
    std::cout << "[Intermediario -> Cliente] " << r.mensajeProtocolo << "\n";

    MensajeV2 resp = parsearMensaje(r.mensajeProtocolo);
    if (resp.tipo == "41" && resp.campos.size() >= 3) {
        std::cout << "\n--- Factura TicAmazon ---\n";
        std::cout << "Total: " << resp.campos[0] << "\n";
        auto items = splitV2(resp.campos[2], ';');
        for (auto& item : items) {
            auto campos = splitV2(item, ',');
            if (campos.size() < 3) continue;
            std::cout << "  " << campos[0] << " x" << campos[1] << " = " << campos[2] << "\n";
        }
        carritoLocal.clear(); // el pedido ya quedo cerrado en el intermediario
    } else if (resp.tipo == "42") {
        std::cout << "  " << (resp.campos.empty() ? "" : resp.campos[0]) << "\n";
    }
}

//pide la pagina del catalogo con un GET y la muestra sin las etiquetas HTML
void pruebaHTML() {
    std::cout << "\n[Cliente -> Intermediario] GET /\n";

    auto r = enviarPeticionHTTP(construirPeticionGET("/", INTERMEDIO_HOST));
    if (!r.exito) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (no se pudo conectar)\n";
        return;
    }
    std::cout << "  (HTTP " << r.codigoHTTP << ")\n\n";
    std::cout << r.mensajeProtocolo;
}

//87: pide las ultimas n lineas de la bitacora del intermediario
void pruebaBitacora(const std::string& args) {
    //bitacora [n] [id_servidor]: con un id se pide la bitacora de ese servidor de productos
    std::istringstream as(args);
    std::string cantidad = "20", servidor;
    as >> cantidad >> servidor;
    if (cantidad.empty()) cantidad = "20";
    std::vector<std::string> camposPeticion = {cantidad};
    if (!servidor.empty()) camposPeticion.push_back(servidor);
    std::string peticion = construirMensaje(MI_ID, DESTINO_INT, "87", camposPeticion);
    std::cout << "\n[Cliente -> Intermediario] " << peticion << "\n";

    auto r = enviarAlIntermediario(peticion);
    if (!r.exito) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (no se pudo conectar)\n";
        return;
    }
    MensajeV2 resp = parsearMensaje(r.mensajeProtocolo);
    if (resp.tipo == "88" && !resp.campos.empty()) {
        std::cout << "--- Bitacora (ultimas " << resp.campos[0] << " lineas) ---\n";
        for (size_t i = 1; i < resp.campos.size(); ++i) std::cout << "  " << resp.campos[i] << "\n";
    } else {
        std::cout << "[Intermediario -> Cliente] " << r.mensajeProtocolo << "\n";
    }
}

//93: servidores de productos registrados en el intermediario
void pruebaServidores() {
    std::string peticion = construirMensaje(MI_ID, DESTINO_INT, "93", {});
    std::cout << "\n[Cliente -> Intermediario] " << peticion << "\n";

    auto r = enviarAlIntermediario(peticion);
    if (!r.exito) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (no se pudo conectar)\n";
        return;
    }
    MensajeV2 resp = parsearMensaje(r.mensajeProtocolo);
    if (resp.tipo != "94" || resp.campos.size() < 2) {
        std::cout << "[Intermediario -> Cliente] " << r.mensajeProtocolo << "\n";
        return;
    }
    std::cout << "--- Servidores de productos registrados (" << resp.campos[0] << ") ---\n";
    for (auto& item : splitV2(resp.campos[1], ';')) {
        auto campos = splitV2(item, ',');
        if (campos.size() < 4) continue;
        std::string cats = campos[3];
        std::replace(cats.begin(), cats.end(), '+', ' ');
        std::cout << "  " << campos[0] << "  " << campos[1] << ":" << campos[2] << "  categorias: " << cats
                  << (campos.size() > 4 ? "  (inhabilitado)" : "") << "\n";
    }
}

//95: tabla de rutas, en cual servidor esta cada categoria
void pruebaRutas() {
    std::string peticion = construirMensaje(MI_ID, DESTINO_INT, "95", {});
    std::cout << "\n[Cliente -> Intermediario] " << peticion << "\n";

    auto r = enviarAlIntermediario(peticion);
    if (!r.exito) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (no se pudo conectar)\n";
        return;
    }
    MensajeV2 resp = parsearMensaje(r.mensajeProtocolo);
    if (resp.tipo != "96" || resp.campos.size() < 2) {
        std::cout << "[Intermediario -> Cliente] " << r.mensajeProtocolo << "\n";
        return;
    }
    std::cout << "--- Tabla de rutas (" << resp.campos[0] << " categorias) ---\n";
    for (auto& item : splitV2(resp.campos[1], ';')) {
        auto campos = splitV2(item, ',');
        if (campos.size() < 2) continue;
        std::string servidores = campos[1];
        std::replace(servidores.begin(), servidores.end(), '+', ' ');
        std::cout << "  " << campos[0] << " -> " << servidores << "\n";
    }
}

//97: analisis de la bitacora
void pruebaResumen() {
    std::string peticion = construirMensaje(MI_ID, DESTINO_INT, "97", {});
    std::cout << "\n[Cliente -> Intermediario] " << peticion << "\n";

    auto r = enviarAlIntermediario(peticion);
    if (!r.exito) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (no se pudo conectar)\n";
        return;
    }
    MensajeV2 resp = parsearMensaje(r.mensajeProtocolo);
    if (resp.tipo != "98" || resp.campos.size() < 5) {
        std::cout << "[Intermediario -> Cliente] " << r.mensajeProtocolo << "\n";
        return;
    }
    std::cout << "--- Resumen de la bitacora ---\n"
              << "  eventos: " << resp.campos[0] << " (de " << resp.campos[1] << " a " << resp.campos[2] << ")\n"
              << "  por tipo:\n";
    for (auto& item : splitV2(resp.campos[3], ';')) {
        auto campos = splitV2(item, ',');
        if (campos.size() >= 2) std::cout << "    " << campos[0] << ": " << campos[1] << "\n";
    }
    std::cout << "  uso de cada servidor de productos:\n";
    auto usos = splitV2(resp.campos[4], ';');
    if (usos.empty() || usos[0].empty()) std::cout << "    (ninguno todavia)\n";
    for (auto& item : usos) {
        auto campos = splitV2(item, ',');
        if (campos.size() >= 3) std::cout << "    " << campos[0] << ": " << campos[1] << " busqueda(s), " << campos[2] << " unidad(es) reservada(s)\n";
    }
}

void pruebaErrComm() {
    std::cout << "\n[Cliente -> Intermediario] (forzando error de conexion, puerto de prueba)\n";
    VSocket* client = nullptr;
    try {
        client = new Socket('s');
        int r = client->Connect("127.0.0.1", 9); // puerto discard: normalmente nadie escucha ahi
        if (r != 0) throw std::runtime_error("Connect fallo");
        delete client;
        std::cout << "[Intermediario -> Cliente] (el puerto de prueba si contesto)\n";
    } catch (const std::exception& e) {
        std::cout << "[Intermediario -> Cliente] ERR_COMM (" << e.what() << ")\n";
        delete client;
    }
}

//cliente administrativo: ordenes a un agente (./bin/agente) que corre en la PC del nodo
static std::string AGENTE_HOST;  //vacio = la misma IP del intermediario
static int AGENTE_PORT = 9100;
static std::string AGENTE_CLAVE = "isla4";

//manda una orden al agente por SSL: ADM|AGENTE/70/clave/accion/nodo
void ordenAgente(const std::string& accion, const std::string& nodo) {
    std::string host = AGENTE_HOST.empty() ? INTERMEDIO_HOST : AGENTE_HOST;
    std::vector<std::string> campos = {AGENTE_CLAVE, accion};
    if (!nodo.empty()) campos.push_back(nodo);
    std::string peticion = construirMensaje("ADM_04", "AGENTE", "70", campos);
    std::cout << "\n[Admin -> Agente " << host << ":" << AGENTE_PORT << "] " << accion << (nodo.empty() ? "" : " " + nodo) << "\n";
    VSocket* sock = nullptr;
    try {
        sock = new SSLSocket(false);
        if (sock->Connect(host.c_str(), AGENTE_PORT) != 0) throw std::runtime_error("Connect fallo");
        std::string linea = peticion + "\n";
        sock->Write(linea.c_str());
        std::string resp = leerLineaProtocolo([sock](void* buf, size_t n) -> size_t { return sock->Read(buf, n); });
        delete sock;
        sock = nullptr;
        MensajeV2 m = parsearMensaje(resp);
        if (m.tipo == "71" && !m.campos.empty()) std::cout << "  " << m.campos[0] << "\n";
        else if (m.tipo == "90" && m.campos.size() >= 2) std::cout << "  el agente rechazo la orden (" << m.campos[1] << ")\n";
        else std::cout << "  respuesta inesperada: " << resp << "\n";
    } catch (const std::exception& e) {
        std::cout << "  no se pudo hablar con el agente (" << e.what() << "). Esta corriendo ./bin/agente en esa PC?\n";
        if (sock) delete sock;
    }
}

//agente <ip> [puerto] [clave]: a cual agente se le mandan las ordenes
void elegirAgente(const std::string& args) {
    std::istringstream as(args);
    std::string ip, puerto, clave;
    as >> ip >> puerto >> clave;
    if (ip.empty()) { std::cout << "  Uso: agente <ip> [puerto] [clave]\n"; return; }
    AGENTE_HOST = ip;
    if (!puerto.empty() && esNum(puerto)) AGENTE_PORT = std::atoi(puerto.c_str());
    if (!clave.empty()) AGENTE_CLAVE = clave;
    std::cout << "  Ordenes al agente en " << AGENTE_HOST << ":" << AGENTE_PORT << "\n";
}


int main(int argc, char** argv) {
    //./cliente [ip_intermediario] [puerto]
    if (argc > 3) {
        std::cerr << "Uso: " << argv[0] << " [ip_intermediario] [puerto]\n";
        return 1;
    }
    if (argc >= 2) INTERMEDIO_HOST = argv[1];
    if (argc == 3) INTERMEDIO_PORT = std::atoi(argv[2]);

    std::cout << "--- TicAmazon - Isla 4 ---" << std::endl;
    std::cout << "Conectando a intermediario en " << INTERMEDIO_HOST << ":" << INTERMEDIO_PORT << std::endl;
    std::cout << "Comandos:\n"
                 "  10                       - pedir categorias\n"
                 "  20 <categoria>           - pedir productos de una categoria\n"
                 "  30 <producto> <cantidad> - agregar al carrito\n"
                 "  40                       - pedir factura\n"
                 "  html                     - ver el catalogo\n"
                 "  bitacora [n]             - ver las ultimas n lineas de la bitacora (20 por defecto)\n"
                 "  servidores               - ver los servidores de productos registrados\n"
                 "  rutas                    - ver en cual servidor esta cada categoria\n"
                 "  resumen                  - ver el analisis de la bitacora\n"
                 "  agente <ip> [puerto] [clave] - elegir el agente (PC) al que van las ordenes\n"
                 "  iniciar|apagar|reiniciar <intermediario|servidor> - control remoto de un nodo\n"
                 "  estado [nodo]            - ver si el nodo esta corriendo\n"
                 "  bitacora [n] [id_servidor] - con un id se ve la bitacora de ese servidor\n"
                 "  error                    - forzar un fallo de conexion\n"
                 "  salir\n";

    std::string linea;
    while (std::cout << "\n> " && std::getline(std::cin, linea)) {
        std::string comando = aMinusculas(linea);

        if (comando == "salir") break;
        if (comando == "error") { pruebaErrComm(); continue; }
        if (comando == "html") { pruebaHTML(); continue; }

        std::istringstream iss(linea);
        std::string codigo;
        iss >> codigo;
        std::string args;
        std::getline(iss, args);
        if (!args.empty() && args[0] == ' ') args.erase(0, 1);

        if (codigo == "10") { pruebaCategorias(); continue; }
        if (codigo == "20") { pruebaListCat(args); continue; }
        if (codigo == "30") { pruebaAgregarCarrito(args); continue; }
        if (codigo == "40") { pruebaFactura(); continue; }
        if (aMinusculas(codigo) == "bitacora") { pruebaBitacora(args); continue; }
        if (aMinusculas(codigo) == "servidores") { pruebaServidores(); continue; }
        if (aMinusculas(codigo) == "rutas") { pruebaRutas(); continue; }
        if (aMinusculas(codigo) == "resumen") { pruebaResumen(); continue; }
        if (aMinusculas(codigo) == "agente") { elegirAgente(args); continue; }
        {
            std::string c = aMinusculas(codigo);
            if (c == "iniciar" || c == "apagar" || c == "reiniciar") {
                if (args != "intermediario" && args != "servidor") { std::cout << "  Uso: " << c << " <intermediario|servidor>\n"; continue; }
                ordenAgente(c, args);
                continue;
            }
            if (c == "estado") { ordenAgente("estado", args); continue; }
        }

        std::cout << "  Codigo desconocido: '" << codigo << "'\n";
    }

    std::cout << "\n--- Fin ---" << std::endl;
    return 0;
}