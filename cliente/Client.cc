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
static const char* HOST_SSL        = "os.ecci.ucr.ac.cr"; 
static const char* HOST_PLANO_CASA = "163.178.104.62"; 
static const int   PUERTO_PLANO    = 80;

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
    int         cantidad = 0;
    double      precio = 0.0;
};

struct ItemFactura {
    std::string nombre;
    int         cant;
    double      precioCU;
};
static std::vector<ItemFactura> shoppingCart;


int main() {
    std::cout << "---TicAmazon---" << std::endl;
    std::cout << "---Isla 4 en Funcionamiento---" << std::endl;

    pruebaListCat(CAT_EQUIPO, false);
    pruebaCatEmpty();
    pruebaCatNoExiste();
    pruebaErrorComm();
   
    std::cout << "\n---Fin de pruebas---" << std::endl;
    return 0;
}
