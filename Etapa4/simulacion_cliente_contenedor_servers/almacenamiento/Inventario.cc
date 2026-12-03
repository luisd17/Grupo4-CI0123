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

// productos de un texto de bodega; las lineas invalidas se saltan
static std::vector<Producto> productosDeTexto(const std::string& texto) {
    std::vector<Producto> productos;
    std::istringstream contenido(texto);
    std::string linea;
    while (std::getline(contenido, linea)) {
        Producto p;
        if (Inventario::parsearLinea(linea, p)) productos.push_back(p);
    }
    return productos;
}

// el texto de una bodega con una linea por producto
static std::string textoDe(const std::vector<Producto>& productos) {
    std::string texto;
    for (auto& p : productos) texto += Inventario::armarLinea(p);
    return texto;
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
    return productosDeTexto(fs_.leer(archivo));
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
// y reescribe solo el archivo de esa bodega. Todo con el disco tomado de principio a fin, asi
// ni otro hilo ni otra herramienta (admin_bodega) pueden cambiar la bodega entre leer y escribir
bool Inventario::modificarCantidad(const std::string& producto, int delta, int& aplicado, Producto* encontrado) {
    std::string buscado = aMinusculas(producto);
    aplicado = 0;
    bool hallado = false;
    fs_.transaccion([&](FileSystem::Transaccion& t) {
        for (auto& archivo : t.nombres()) {
            std::vector<Producto> lista = productosDeTexto(t.leer(archivo));
            for (auto& p : lista) {
                if (aMinusculas(p.nombre) != buscado) continue;

                // se aplica lo que se pueda: no se reserva mas de lo que hay ni se pasa del maximo de stock
                if (delta < 0) aplicado = std::min(-delta, p.cantidad);      // reserva parcial
                else aplicado = std::min(delta, MAX_STOCK - p.cantidad);
                p.cantidad += (delta < 0) ? -aplicado : aplicado;
                if (encontrado) *encontrado = p;
                hallado = true;
                // si no cambio nada no hace falta reescribir el archivo
                if (aplicado != 0) t.escribir(archivo, textoDe(lista));
                return;
            }
        }
    });
    return hallado;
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

// ---------------------------------------------------------------------------
// Cambios sobre bodegas que ya estan en el disco
// ---------------------------------------------------------------------------

static void revisarCantidad(int cantidad) {
    if (cantidad < 0 || cantidad > MAX_STOCK) throw std::runtime_error("cantidad invalida (0-99999)");
}

std::string Inventario::agregarProducto(const std::string& bodega, const std::string& categoria, const std::string& producto,
                                        int cantidad, uint32_t precioCentavos, bool& categoriaNueva) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!categoriaValida(categoria)) throw std::runtime_error("categoria invalida \"" + categoria + "\" (3-20 letras)");
    if (!productoValido(producto)) throw std::runtime_error("producto invalido \"" + producto + "\" (1-50 letras, numeros o -)");
    revisarCantidad(cantidad);
    if (precioCentavos > 999999999u) throw std::runtime_error("precio invalido (en centavos, hasta 9 digitos)");

    std::string categoriaFinal = categoria;
    categoriaNueva = true;
    fs_.transaccion([&](FileSystem::Transaccion& t) {
        auto nombres = t.nombres();
        if (std::find(nombres.begin(), nombres.end(), bodega) == nombres.end()) {
            throw std::runtime_error("no hay una bodega llamada " + bodega + " en el disco");
        }
        // el nombre del producto no se repite en el disco (el mensaje 50 solo trae el nombre);
        // y si la categoria ya existe se usa como esta escrita
        std::string buscado = aMinusculas(producto), buscadaCat = aMinusculas(categoria);
        for (auto& n : nombres) {
            for (auto& p : productosDeTexto(t.leer(n))) {
                if (aMinusculas(p.nombre) == buscado) {
                    throw std::runtime_error("el producto \"" + producto + "\" ya existe en el disco (bodega " + n + ")");
                }
                if (aMinusculas(p.categoria) == buscadaCat) { categoriaFinal = p.categoria; categoriaNueva = false; }
            }
        }

        std::vector<Producto> lista = productosDeTexto(t.leer(bodega));
        Producto nuevo;
        nuevo.bodega = t.id(bodega);
        nuevo.categoria = categoriaFinal;
        nuevo.nombre = producto;
        nuevo.cantidad = cantidad;
        nuevo.precioCentavos = precioCentavos;
        // va despues del ultimo producto de su categoria en esta bodega, o al final si no hay ninguno
        size_t posicion = lista.size();
        for (size_t i = 0; i < lista.size(); ++i) {
            if (aMinusculas(lista[i].categoria) == buscadaCat) posicion = i + 1;
        }
        lista.insert(lista.begin() + posicion, nuevo);
        t.escribir(bodega, textoDe(lista));
    });
    return categoriaFinal;
}

bool Inventario::quitarProducto(const std::string& producto, Producto& quitado, std::string& archivo, bool& categoriaAgotada) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::string buscado = aMinusculas(producto);
    bool hallado = false;
    fs_.transaccion([&](FileSystem::Transaccion& t) {
        for (auto& nombre : t.nombres()) {
            std::vector<Producto> lista = productosDeTexto(t.leer(nombre));
            for (size_t i = 0; i < lista.size(); ++i) {
                if (aMinusculas(lista[i].nombre) != buscado) continue;
                quitado = lista[i];
                archivo = nombre;
                lista.erase(lista.begin() + i);
                t.escribir(nombre, textoDe(lista));
                hallado = true;
                // ya no se puede saber con lo leido antes si quedan de esa categoria en otras bodegas
                categoriaAgotada = true;
                std::string cat = aMinusculas(quitado.categoria);
                for (auto& otra : t.nombres()) {
                    for (auto& p : productosDeTexto(t.leer(otra))) {
                        if (aMinusculas(p.categoria) == cat) categoriaAgotada = false;
                    }
                }
                return;
            }
        }
    });
    return hallado;
}

bool Inventario::editarProducto(const std::string& producto, const std::function<void(Producto&)>& cambio,
                                Producto& antes, Producto& despues) {
    std::string buscado = aMinusculas(producto);
    bool hallado = false;
    fs_.transaccion([&](FileSystem::Transaccion& t) {
        for (auto& nombre : t.nombres()) {
            std::vector<Producto> lista = productosDeTexto(t.leer(nombre));
            for (auto& p : lista) {
                if (aMinusculas(p.nombre) != buscado) continue;
                antes = p;
                cambio(p);
                despues = p;
                t.escribir(nombre, textoDe(lista));
                hallado = true;
                return;
            }
        }
    });
    return hallado;
}

bool Inventario::fijarCantidad(const std::string& producto, int cantidad, Producto& antes, Producto& despues) {
    std::lock_guard<std::mutex> lock(mtx_);
    revisarCantidad(cantidad);
    return editarProducto(producto, [cantidad](Producto& p) { p.cantidad = cantidad; }, antes, despues);
}

bool Inventario::fijarPrecio(const std::string& producto, uint32_t precioCentavos, Producto& antes, Producto& despues) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (precioCentavos > 999999999u) throw std::runtime_error("precio invalido (en centavos, hasta 9 digitos)");
    return editarProducto(producto, [precioCentavos](Producto& p) { p.precioCentavos = precioCentavos; }, antes, despues);
}

int Inventario::quitarCategoria(const std::string& categoria, std::vector<std::string>& bodegasVacias) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::string buscada = aMinusculas(categoria);
    int quitados = 0;
    bodegasVacias.clear();
    fs_.transaccion([&](FileSystem::Transaccion& t) {
        for (auto& nombre : t.nombres()) {
            std::vector<Producto> lista = productosDeTexto(t.leer(nombre));
            std::vector<Producto> quedan;
            for (auto& p : lista) {
                if (aMinusculas(p.categoria) == buscada) quitados++;
                else quedan.push_back(p);
            }
            if (quedan.size() == lista.size()) continue;
            t.escribir(nombre, textoDe(quedan));
            if (quedan.empty()) bodegasVacias.push_back(nombre);
        }
    });
    return quitados;
}
