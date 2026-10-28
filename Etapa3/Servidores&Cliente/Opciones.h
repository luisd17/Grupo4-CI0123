#ifndef OPCIONES_H
#define OPCIONES_H

#include <string>

//opciones  ./programa --intermediario 10.1.35.20 --puerto 8080

//valor de "--nombre valor", porDefecto si no viene
std::string opcion(int argc, char* argv[], const std::string& nombre, const std::string& porDefecto);

bool tieneOpcion(int argc, char* argv[], const std::string& nombre);

//primer arg que no es opcion ni valor de opcion
std::string argumentoSuelto(int argc, char* argv[], int cual = 0);

//primera IPv4 que no es 127.x, para probar sin escribirla
std::string ipLocal();

#endif
