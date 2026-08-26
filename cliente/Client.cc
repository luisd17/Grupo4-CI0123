#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include <iomanip>
#include <cstring>

#include "VSocket.h"
#include "Socket.h"
#include "SSLSocket.h"

//server
static const char* HOST_SSL = "os.ecci.ucr.ac.cr";
static const char* HOST_PLANO_CASA = "163.178.104.62";
static const int PUERTO_PLANO    = 80;

static const char* BASE_PATH  = "/TicAmazon/list.php";
static const char* PARAM_CAT  = "category";

//cat que espera el server
static const std::string CAT_EQUIPO = "Isla 4";

static const int MAXLINE = 4096;

//structs
struct Producto {
    std::string intermediario;
    std::string bodega;
    std::string categoria;
    std::string descripcion;
    int cantidad = 0;
    double precio = 0.0;
};

struct ItemFactura {
    std::string nombre;
    int cant;
    double precioCU;
};
static std::vector<ItemFactura> shoppingCart;

//auxiliares
std::string urlEncode(const std::string& s) {
    std::ostringstream enc; //para armar el string encodead
    for (unsigned char c : s) { //recorremos cada char del string og
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            enc << c;
        } else if (c == ' ') {
            enc << "%20"; //turn a su codif URL
        } else { //otro char
            enc << '%' << std::uppercase << std::hex << std::setw(2)
                << std::setfill('0') << (int)c << std::nouppercase << std::dec; //codigo hex de 2 dig con cero a la izquierda si falta
        }
    }
    return enc.str();
}


int main() {
    std::cout << ""---TicAmazon---"" << std::endl;
    std::cout << ""---Isla 4 en Funcionamiento---""<< std::endl;

    std::string linea;
    while (std::cout << "\n> " && std::getline(std::cin, linea)) {
        if (linea == "salir") break;
        if (linea == "FALLA") {
            pruebaErrComm();
            continue;
        }
        if (linea.rfind("PRODUCTO ", 0) == 0) {
            pruebaFindProd(linea.substr(9));
            continue;
        }
        pruebaListCat(linea, /*agregarACarrito=*/false);
    }

    std::cout << "\n---Fin de pruebas---" << std::endl;
    return 0;
}