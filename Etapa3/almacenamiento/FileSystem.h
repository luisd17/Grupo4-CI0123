#ifndef FILESYSTEM_H
#define FILESYSTEM_H

#include <fstream>
#include <string>
#include "Formatos.h"

// Sistema de archivos con i-nodos guardado en un solo archivo de Linux.
// No sabe nada de productos: solo crea, lee, escribe y borra archivos por
// nombre. La capa de productos (Inventario) trabaja encima de esta.
//
// Todos los errores (disco lleno, archivo que no existe, archivo corrupto,
// fallo de lectura) se reportan con std::runtime_error.
class FileSystem {
public:
    // crea un disco nuevo de NUM_BLOQUES_DISCO bloques, borrando lo que hubiera en esa ruta
    static void formatear(const std::string& ruta, uint8_t isla, uint8_t servidor, const std::string& nombre);

    // abre un disco existente; falla si no existe o si la firma no calza
    explicit FileSystem(const std::string& ruta);

    // para las herramientas que muestran la estructura del disco
    Superbloque superbloque();
    void bloque(uint16_t numero, void* destino);
    bool bloqueOcupado(uint16_t numero);

private:
    std::string ruta_;
    std::fstream archivo_;
    Superbloque sb_;

    // acceso crudo a bloques
    void leerBloque(uint16_t numero, void* destino);
    void escribirBloque(uint16_t numero, const void* origen);
    void cargarSuperbloque();
    void guardarSuperbloque();

    // bitmap
    uint16_t pedirBloque();
    void liberarBloque(uint16_t numero);
    bool ocupado(uint16_t numero);
};

#endif
