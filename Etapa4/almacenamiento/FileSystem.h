#ifndef FILESYSTEM_H
#define FILESYSTEM_H

#include <fstream>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include "Formatos.h"

// Sistema de archivos guardado en un solo archivo de Linux. Sin tabla de
// i-nodos: el directorio (bloque 4) es un i-nodo con punteros a los archivos, y
// cada archivo es una cadena de trozos de 30 bytes + 2 de puntero (ver
// Formatos.h). No sabe nada de productos: solo crea, lee, escribe y borra
// archivos por nombre. La capa de productos (Inventario) trabaja encima.
//
// Todos los errores (disco lleno, archivo que no existe, archivo corrupto,
// fallo de lectura) se reportan con std::runtime_error.
//
// Cada operacion publica toma el disco completo con un candado de archivo
// (flock), asi el servidor de productos y las herramientas (agregar_bodega,
// borrar_bodega...) pueden usar el mismo disco al mismo tiempo sin pisarse.
class FileSystem {
public:
    // crea un disco nuevo de NUM_BLOQUES_DISCO bloques, borrando lo que hubiera en esa ruta
    static void formatear(const std::string& ruta, uint8_t isla, uint8_t servidor, const std::string& nombre);

    // abre un disco existente; falla si no existe o si la firma no calza
    explicit FileSystem(const std::string& ruta);
    ~FileSystem();

    bool existe(const std::string& nombre);
    std::string crear(const std::string& nombre);   // devuelve el id asignado (I04-S1-B01)
    void borrar(const std::string& nombre);
    std::string leer(const std::string& nombre);    // el contenido sin el encabezado
    void escribir(const std::string& nombre, const std::string& contenido);
    void anexar(const std::string& nombre, const std::string& texto);
    std::vector<EntradaDir> listar();
    std::string idDe(const std::string& nombre);
    uint32_t tamano(const std::string& nombre);     // bytes de contenido, sin el encabezado

    // "I04-S1": isla y servidor duenos de este disco
    std::string idDisco();

    // para las herramientas que muestran la estructura del disco
    Superbloque superbloque();
    void bloque(uint16_t numero, void* destino);
    bool bloqueOcupado(uint16_t numero);
    std::vector<uint16_t> bloquesDeArchivo(const std::string& nombre);   // en el orden de la cadena
    std::vector<uint16_t> bloquesDirectorio();                           // bloque 4 y sus bloques de punteros

    static std::string armarIdBodega(uint8_t isla, uint8_t servidor, uint16_t numero);

private:
    std::string ruta_;
    std::fstream archivo_;
    int fdCandado_;     // descriptor aparte, solo para flock
    Superbloque sb_;
    std::mutex mtx_;

    // acceso exclusivo mientras dura el objeto: mutex entre hilos, flock entre
    // procesos, y relee el superbloque porque otro proceso pudo cambiarlo
    class Acceso {
    public:
        explicit Acceso(FileSystem& fs);
        ~Acceso();
    private:
        FileSystem& fs_;
        std::lock_guard<std::mutex> lock_;
    };

    // acceso crudo a bloques
    void leerBloque(uint16_t numero, void* destino);
    void escribirBloque(uint16_t numero, const void* origen);
    void cargarSuperbloque();
    void guardarSuperbloque();

    // bitmap
    uint16_t pedirBloque();
    void liberarBloque(uint16_t numero);
    bool ocupado(uint16_t numero);

    // cadenas de trozos: el contenido de un archivo
    static uint32_t trozosNecesarios(uint32_t bytes);
    static uint32_t bloquesNecesarios(uint32_t bytes);
    static uint16_t punteroTrozo(uint16_t bloque, int trozo);
    uint16_t escribirCadena(const std::string& contenido);                 // devuelve el primer bloque
    std::string leerCadena(uint16_t primerBloque, bool soloPrimerRenglon = false);
    std::vector<uint16_t> bloquesDeCadena(uint16_t primerBloque);
    void liberarCadena(uint16_t primerBloque);

    // directorio (bloque 4): indice -> primer bloque del archivo, 0 si esta libre
    uint16_t dirObtener(uint32_t indice);
    void dirPoner(uint32_t indice, uint16_t primerBloque);
    uint32_t dirIndiceLibre();
    std::vector<std::pair<uint32_t, uint16_t>> dirEntradas();

    // archivos por nombre
    struct Archivo {
        uint32_t indice = 0;
        uint16_t bloque = SIN_BLOQUE;
        std::string nombre;
        std::string id;
        std::string cuerpo;     // contenido sin encabezado (solo si se pidio completo)
    };
    bool buscarArchivo(const std::string& nombre, Archivo& encontrado, bool completo);
    void reemplazar(const Archivo& archivo, const std::string& cuerpo);
};

#endif
