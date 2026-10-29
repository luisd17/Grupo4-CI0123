#include "Inventario.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>

static const int MAX_STOCK = 99999;   // 5 digitos, igual que la regex de stock del protocolo

// copia del texto en minuscula, para comparar sin distinguir mayusculas
static std::string aMinusculas(const std::string& s) {
    std::string r = s;
    for (char& c : r) c = (char)tolower((unsigned char)c);
    return r;
}

// parte el texto por el separador; si termina en separador se agrega un campo vacio al final,
// porque getline no lo devuelve
static std::vector<std::string> separar(const std::string& s, char delim) {
    std::vector<std::string> partes;
    std::stringstream ss(s);
    std::string parte;
    while (std::getline(ss, parte, delim)) partes.push_back(parte);
    if (!s.empty() && s.back() == delim) partes.push_back("");
    return partes;
}

// true si el texto no esta vacio, tiene a lo sumo maximo caracteres y todos son digitos
static bool soloDigitos(const std::string& s, size_t maximo) {
    if (s.empty() || s.size() > maximo) return false;
    for (char c : s) if (!isdigit((unsigned char)c)) return false;
    return true;
}

// la categoria y el producto se validan con las mismas regex del protocolo
bool Inventario::categoriaValida(const std::string& categoria) {
    static const std::regex patron("^[a-zA-Z]{3,20}$");
    return std::regex_match(categoria, patron);
}

bool Inventario::productoValido(const std::string& producto) {
    static const std::regex patron("^[a-zA-Z0-9\\-]{1,50}$");
    return std::regex_match(producto, patron);
}

// convierte una linea de la bodega en un producto: id de bodega, categoria, producto, cantidad
// y precio en centavos. devuelve false si la linea no tiene ese formato
bool Inventario::parsearLinea(const std::string& linea, Producto& p) {
    auto campos = separar(linea, ',');
    if (campos.size() != 5) return false;
    if (!categoriaValida(campos[1]) || !productoValido(campos[2])) return false;
    if (!soloDigitos(campos[3], 5) || !soloDigitos(campos[4], 9)) return false;
    p.bodega = campos[0];
    p.categoria = campos[1];
    p.nombre = campos[2];
    p.cantidad = std::stoi(campos[3]);
    p.precioCentavos = (uint32_t)std::stoul(campos[4]);
    return true;
}

// arma la linea de texto de un producto con el mismo formato que lee parsearLinea
std::string Inventario::armarLinea(const Producto& p) {
    return p.bodega + "," + p.categoria + "," + p.nombre + "," +
           std::to_string(p.cantidad) + "," + std::to_string(p.precioCentavos) + "\n";
}

Inventario::Inventario(FileSystem& fs) : fs_(fs) {}

// nombres de archivo de todas las bodegas del disco
std::vector<std::string> Inventario::bodegas() {
    std::vector<std::string> nombres;
    for (auto& e : fs_.listar()) nombres.push_back(std::string(e.nombre, strnlen(e.nombre, sizeof(e.nombre))));
    return nombres;
}

// lee el archivo de una bodega y devuelve sus productos; las lineas invalidas se saltan
std::vector<Producto> Inventario::productosDeBodega(const std::string& archivo) {
    std::vector<Producto> productos;
    std::istringstream contenido(fs_.leer(archivo));
    std::string linea;
    while (std::getline(contenido, linea)) {
        Producto p;
        if (parsearLinea(linea, p)) productos.push_back(p);
    }
    return productos;
}

// categorias de todas las bodegas sin repetir, en orden de aparicion.
// el set guarda las ya vistas en minuscula y el vector conserva como estaban escritas
std::vector<std::string> Inventario::categorias() {
    std::vector<std::string> categorias;
    std::set<std::string> vistas;
    for (auto& archivo : bodegas()) {
        for (auto& p : productosDeBodega(archivo)) {
            if (vistas.insert(aMinusculas(p.categoria)).second) categorias.push_back(p.categoria);
        }
    }
    return categorias;
}

// productos de esa categoria en todas las bodegas, sin distinguir mayusculas
std::vector<Producto> Inventario::productos(const std::string& categoria) {
    std::vector<Producto> resultado;
    std::string buscada = aMinusculas(categoria);
    for (auto& archivo : bodegas()) {
        for (auto& p : productosDeBodega(archivo)) {
            if (aMinusculas(p.categoria) == buscada) resultado.push_back(p);
        }
    }
    return resultado;
}

// busca un producto por nombre en todas las bodegas, sin distinguir mayusculas
bool Inventario::buscar(const std::string& producto, Producto& resultado) {
    std::string buscado = aMinusculas(producto);
    for (auto& archivo : bodegas()) {
        for (auto& p : productosDeBodega(archivo)) {
            if (aMinusculas(p.nombre) == buscado) { resultado = p; return true; }
        }
    }
    return false;
}

// busca el producto en todas las bodegas, le suma "delta" (negativo para reservar)
// y reescribe solo el archivo de esa bodega
bool Inventario::modificarCantidad(const std::string& producto, int delta, int& aplicado, Producto* encontrado) {
    std::string buscado = aMinusculas(producto);
    for (auto& archivo : bodegas()) {
        std::vector<Producto> lista = productosDeBodega(archivo);
        for (auto& p : lista) {
            if (aMinusculas(p.nombre) != buscado) continue;

            // se aplica lo que se pueda: no se reserva mas de lo que hay ni se pasa del maximo de stock
            if (delta < 0) aplicado = std::min(-delta, p.cantidad);      // reserva parcial
            else aplicado = std::min(delta, MAX_STOCK - p.cantidad);
            p.cantidad += (delta < 0) ? -aplicado : aplicado;
            if (encontrado) *encontrado = p;
            // si no cambio nada no hace falta reescribir el archivo
            if (aplicado == 0) return true;

            // se reescribe la bodega completa con la cantidad ya cambiada
            std::string contenido;
            for (auto& q : lista) contenido += armarLinea(q);
            fs_.escribir(archivo, contenido);
            return true;
        }
    }
    // ninguna bodega tiene el producto
    aplicado = 0;
    return false;
}

// reserva hasta cantidad unidades y devuelve cuantas se reservaron; el mutex evita que dos hilos
// lean la misma cantidad y la reescriban al mismo tiempo
int Inventario::reservar(const std::string& producto, int cantidad, Producto* encontrado) {
    std::lock_guard<std::mutex> lock(mtx_);
    // con cantidad 0 o negativa no se reserva nada, solo se buscan los datos del producto
    if (cantidad <= 0) {
        if (encontrado) buscar(producto, *encontrado);
        return 0;
    }
    int reservado = 0;
    modificarCantidad(producto, -cantidad, reservado, encontrado);
    return reservado;
}

// regresa al stock unidades reservadas; devuelve false si la cantidad no es valida o el producto no existe
bool Inventario::devolver(const std::string& producto, int cantidad) {
    if (cantidad <= 0) return false;
    std::lock_guard<std::mutex> lock(mtx_);
    int devuelto = 0;
    return modificarCantidad(producto, cantidad, devuelto, nullptr);
}

// crea una bodega nueva en el disco a partir de un texto con una linea por producto.
// valida todas las lineas antes de crear el archivo, asi una linea mala no deja la bodega a medias
std::string Inventario::importarBodega(const std::string& archivo, const std::string& texto, int& cantidadProductos) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (fs_.existe(archivo)) throw std::runtime_error("ya hay una bodega llamada " + archivo + " en el disco");

    // los nombres de producto no se pueden repetir en el disco, porque el
    // mensaje 50 (RESERVE_STOCK) solo trae el nombre
    std::set<std::string> usados;
    for (auto& otra : bodegas()) {
        for (auto& p : productosDeBodega(otra)) usados.insert(aMinusculas(p.nombre));
    }

    std::vector<Producto> productos;
    std::istringstream entrada(texto);
    std::string linea;
    int numeroLinea = 0;
    while (std::getline(entrada, linea)) {
        numeroLinea++;
        if (!linea.empty() && linea.back() == '\r') linea.pop_back();
        // se saltan las lineas vacias y los comentarios que empiezan con #
        if (linea.empty() || linea[0] == '#') continue;

        auto campos = separar(linea, ',');
        if (campos.size() == 5) campos.erase(campos.begin());   // traia el id de otra bodega
        // se revisa cada campo en orden y se guarda el primer error que aparezca
        std::string error;
        if (campos.size() != 4) error = "se esperaban 4 campos: categoria,producto,cantidad,precio";
        else if (!categoriaValida(campos[0])) error = "categoria invalida \"" + campos[0] + "\" (3-20 letras)";
        else if (!productoValido(campos[1])) error = "producto invalido \"" + campos[1] + "\" (1-50 letras, numeros o -)";
        else if (!soloDigitos(campos[2], 5)) error = "cantidad invalida \"" + campos[2] + "\" (0-99999)";
        else if (!soloDigitos(campos[3], 9)) error = "precio invalido \"" + campos[3] + "\" (en centavos, sin punto)";
        else if (!usados.insert(aMinusculas(campos[1])).second) error = "el producto \"" + campos[1] + "\" ya existe en el disco";
        if (!error.empty()) {
            throw std::runtime_error("linea " + std::to_string(numeroLinea) + ": " + error);
        }

        Producto p;
        p.categoria = campos[0];
        p.nombre = campos[1];
        p.cantidad = std::stoi(campos[2]);
        p.precioCentavos = (uint32_t)std::stoul(campos[3]);
        productos.push_back(p);
    }
    if (productos.empty()) throw std::runtime_error("el archivo no tiene productos");

    // el sistema de archivos crea el archivo y asigna el id, que se pone al inicio de cada linea
    std::string id = fs_.crear(archivo);
    std::string contenido;
    for (auto& p : productos) {
        p.bodega = id;
        contenido += armarLinea(p);
    }
    try {
        fs_.escribir(archivo, contenido);
    } catch (...) {
        fs_.borrar(archivo);   // no dejar una bodega vacia si el disco se lleno
        throw;
    }
    cantidadProductos = (int)productos.size();
    return id;
}

// devuelve el texto de la bodega tal como esta guardado en el disco
std::string Inventario::exportarBodega(const std::string& archivo) {
    return fs_.leer(archivo);
}