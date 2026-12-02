#pragma once
#include <string>
#include <vector>


void bitacoraAbrir(const std::string& archivo);

//anota un evento
void bitacoraRegistrar(const std::string& tipo, const std::string& detalle);

//las ultimas n lineas, de la mas vieja a la mas nueva
std::vector<std::string> bitacoraUltimas(int n);

//analisis del archivo de bitacora
struct ResumenBitacora {
    int total = 0;
    std::string primero, ultimo; //fecha y hora del primer y del ultimo evento
    std::vector<std::pair<std::string, int>> porTipo; //cuantos eventos hay de cada tipo
    //por cada servidor: cuantas veces se fue a buscar un producto ahi y cuantas unidades se reservaron
    struct Uso { std::string servidor; int rutas; int unidades; };
    std::vector<Uso> usoServidores;
};
ResumenBitacora analizarBitacora(const std::string& archivo);