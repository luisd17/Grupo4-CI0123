#ifndef VISTAS_H
#define VISTAS_H

#include <string>
#include <vector>

//copia temporal de lo que se muestra
//se arma en cada peticion
struct ProductoVista {
    std::string nombre;
    std::string precio;
    std::string stock;
};

struct CategoriaVista {
    std::string id;
    std::string nombre;
    std::vector<ProductoVista> productos;
};

struct BodegaVista {
    std::string id;
    std::string nombre;
    std::vector<CategoriaVista> categorias;
};

#endif