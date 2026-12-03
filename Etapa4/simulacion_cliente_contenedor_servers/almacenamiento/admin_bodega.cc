#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include "FileSystem.h"
#include "Inventario.h"

// Modifica un disco ya armado, sin apagar el servidor de productos que lo use: el disco tiene
// candado (flock) y cada cambio se hace con el disco tomado de principio a fin.
//
// El servidor lee el disco en cada peticion, asi que los productos, precios y stock nuevos se ven
// de inmediato. Las categorias nuevas o quitadas el servidor las conoce solo al arrancar.

static void uso(const char* programa) {
    std::cerr <<
        "Uso: " << programa << " <disco> <comando>\n"
        "\n"
        "  producto agregar <bodega> <categoria> <producto> <cantidad> <precio_en_centavos>\n"
        "  producto quitar  <producto>\n"
        "  producto stock   <producto> <cantidad>\n"
        "  producto precio  <producto> <precio_en_centavos>\n"
        "  categoria quitar <categoria>\n"
        "  bodega agregar   <archivo.txt> [nombre dentro del disco]\n"
        "  bodega borrar    <nombre>\n"
        "\n"
        "<bodega> es el nombre del archivo dentro del disco (se ve con listar_fs), por ejemplo bodega-1.txt.\n"
        "Una categoria nueva se crea agregando su primer producto.\n"
        "Ejemplo: " << programa << " datos/fs1.dat.ci0123 producto agregar bodega-1.txt snacks Papitas 50 150\n";
}

// numero sin signo, solo digitos, hasta "maximo"
static bool numero(const std::string& texto, unsigned long long maximo, unsigned long long& valor) {
    if (texto.empty() || texto.size() > 12) return false;
    for (char c : texto) if (c < '0' || c > '9') return false;
    valor = std::stoull(texto);
    return valor <= maximo;
}

static std::string precio(uint32_t centavos) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%.2f", centavos / 100.0);
    return buf;
}

static std::string sinRuta(const std::string& ruta) {
    size_t barra = ruta.find_last_of('/');
    return barra == std::string::npos ? ruta : ruta.substr(barra + 1);
}

int main(int argc, char** argv) {
    if (argc < 4) { uso(argv[0]); return 1; }
    std::vector<std::string> a(argv + 1, argv + argc);   // a[0] disco, a[1] objeto, a[2] accion, ...

    try {
        FileSystem fs(a[0]);
        Inventario inv(fs);
        const std::string& objeto = a[1];
        const std::string& accion = a[2];
        size_t n = a.size() - 3;   // argumentos despues de la accion
        auto faltan = [&](size_t esperados) {
            if (n != esperados) throw std::runtime_error("cantidad de argumentos incorrecta para \"" + objeto + " " + accion + "\" (ver el uso sin argumentos)");
        };

        if (objeto == "producto" && accion == "agregar") {
            faltan(5);
            unsigned long long cantidad, centavos;
            if (!numero(a[6], 99999, cantidad)) throw std::runtime_error("cantidad invalida \"" + a[6] + "\" (0-99999)");
            if (!numero(a[7], 999999999ULL, centavos)) throw std::runtime_error("precio invalido \"" + a[7] + "\" (en centavos, sin punto)");
            bool nueva = false;
            std::string categoria = inv.agregarProducto(a[3], a[4], a[5], (int)cantidad, (uint32_t)centavos, nueva);
            std::cout << "OK: " << a[5] << " agregado a " << a[3] << " en " << categoria
                      << " (cantidad " << cantidad << ", precio " << precio((uint32_t)centavos) << ")\n";
            if (nueva) std::cout << "Categoria nueva: " << categoria << "\n";
        } else if (objeto == "producto" && accion == "quitar") {
            faltan(1);
            Producto quitado; std::string archivo; bool agotada = false;
            if (!inv.quitarProducto(a[3], quitado, archivo, agotada)) throw std::runtime_error("no existe el producto " + a[3]);
            std::cout << "OK: " << quitado.nombre << " quitado de " << archivo << " (categoria " << quitado.categoria << ")\n";
            if (agotada) std::cout << "La categoria " << quitado.categoria << " ya no tiene productos en el disco\n";
        } else if (objeto == "producto" && accion == "stock") {
            faltan(2);
            unsigned long long cantidad;
            if (!numero(a[4], 99999, cantidad)) throw std::runtime_error("cantidad invalida \"" + a[4] + "\" (0-99999)");
            Producto antes, despues;
            if (!inv.fijarCantidad(a[3], (int)cantidad, antes, despues)) throw std::runtime_error("no existe el producto " + a[3]);
            std::cout << "OK: " << despues.nombre << " stock " << antes.cantidad << " -> " << despues.cantidad << "\n";
        } else if (objeto == "producto" && accion == "precio") {
            faltan(2);
            unsigned long long centavos;
            if (!numero(a[4], 999999999ULL, centavos)) throw std::runtime_error("precio invalido \"" + a[4] + "\" (en centavos, sin punto)");
            Producto antes, despues;
            if (!inv.fijarPrecio(a[3], (uint32_t)centavos, antes, despues)) throw std::runtime_error("no existe el producto " + a[3]);
            std::cout << "OK: " << despues.nombre << " precio " << precio(antes.precioCentavos) << " -> " << precio(despues.precioCentavos) << "\n";
        } else if (objeto == "categoria" && accion == "quitar") {
            faltan(1);
            std::vector<std::string> vacias;
            int quitados = inv.quitarCategoria(a[3], vacias);
            if (quitados == 0) throw std::runtime_error("no existe la categoria " + a[3]);
            std::cout << "OK: categoria " << a[3] << " quitada (" << quitados << " productos)\n";
            for (auto& v : vacias) std::cout << "La bodega " << v << " se quedo sin productos (se puede borrar con: bodega borrar " << v << ")\n";
        } else if (objeto == "bodega" && accion == "agregar") {
            if (n < 1 || n > 2) throw std::runtime_error("uso: bodega agregar <archivo.txt> [nombre dentro del disco]");
            std::ifstream entrada(a[3]);
            if (!entrada) throw std::runtime_error("no se pudo abrir " + a[3]);
            std::stringstream texto;
            texto << entrada.rdbuf();
            std::string nombre = n == 2 ? a[4] : sinRuta(a[3]);
            int productos = 0;
            std::string id = inv.importarBodega(nombre, texto.str(), productos);
            std::cout << "OK: " << nombre << " guardada como bodega " << id << " (" << productos << " productos)\n";
        } else if (objeto == "bodega" && accion == "borrar") {
            faltan(1);
            fs.borrar(a[3]);
            std::cout << "OK: bodega " << a[3] << " borrada\n";
        } else {
            uso(argv[0]);
            return 1;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
