
#ifndef CANALINTERNO_H
#define CANALINTERNO_H

#include <string>
#include "VSocket.h"

//leer y escribir mensajes del protocolo interno, una linea por mensaje
//el cifrado lo hace el SSLSocket de abajo

//false si se cerro sin mensaje o la linea es muy larga, error dice por que
bool recibirMensaje(VSocket* conexion, std::string& mensaje, std::string& error);

void enviarMensaje(VSocket* conexion, const std::string& mensaje);

#endif
