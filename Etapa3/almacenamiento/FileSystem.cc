#include "FileSystem.h"

#include <cstdio>
#include <cstring>
#include <ctime>
#include <stdexcept>

static uint32_t ahora() {
    return (uint32_t)std::time(nullptr);
}

// ---------------------------------------------------------------------------
// Formateo y apertura
// ---------------------------------------------------------------------------

void FileSystem::formatear(const std::string& ruta, uint8_t isla, uint8_t servidor, const std::string& nombre) {
    const uint16_t numBloques = NUM_BLOQUES_DISCO;
    const uint16_t numInodos = NUM_INODOS_DISCO;
    if (isla > 99) throw std::runtime_error("la isla va de 0 a 99");
    if (servidor < 1 || servidor > 9) throw std::runtime_error("el servidor va de 1 a 9");

    uint16_t bloquesBitmap = (numBloques + BITS_POR_BLOQUE - 1) / BITS_POR_BLOQUE;
    uint16_t bloquesInodos = (numInodos + INODOS_POR_BLOQUE - 1) / INODOS_POR_BLOQUE;
    uint32_t inicioDatos = 1 + bloquesBitmap + bloquesInodos;
    if (inicioDatos + 2 > numBloques) {
        throw std::runtime_error("el disco es muy pequeno para esa cantidad de i-nodos");
    }

    Superbloque sb{};
    std::memcpy(sb.firma, FIRMA_FS, sizeof(sb.firma));
    sb.version = VERSION_FS;
    sb.isla = isla;
    sb.servidor = servidor;
    sb.tamBloque = TAM_BLOQUE;
    sb.numBloques = numBloques;
    sb.inicioBitmap = 1;
    sb.bloquesBitmap = bloquesBitmap;
    sb.inicioInodos = 1 + bloquesBitmap;
    sb.bloquesInodos = bloquesInodos;
    sb.numInodos = numInodos;
    sb.inicioDatos = (uint16_t)inicioDatos;
    sb.bloquesLibres = (uint16_t)(numBloques - inicioDatos);
    sb.inodosLibres = numInodos - 1;   // el 0 es la raiz
    sb.siguienteBodega = 1;
    sb.creado = ahora();
    std::strncpy(sb.nombre, nombre.c_str(), sizeof(sb.nombre) - 1);

    std::ofstream nuevo(ruta, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!nuevo) throw std::runtime_error("no se pudo crear " + ruta);

    nuevo.write(reinterpret_cast<const char*>(&sb), TAM_BLOQUE);

    // bitmap: superbloque, bitmap e i-nodos quedan ocupados desde el inicio
    for (uint16_t b = 0; b < bloquesBitmap; b++) {
        uint8_t mapa[TAM_BLOQUE] = {0};
        for (int i = 0; i < BITS_POR_BLOQUE; i++) {
            uint32_t numero = (uint32_t)b * BITS_POR_BLOQUE + i;
            if (numero < inicioDatos) mapa[i / 8] |= (uint8_t)(1 << (7 - (i % 8)));
        }
        nuevo.write(reinterpret_cast<const char*>(mapa), TAM_BLOQUE);
    }

    // tabla de i-nodos: todos libres menos la raiz
    for (uint16_t b = 0; b < bloquesInodos; b++) {
        Inodo inodos[INODOS_POR_BLOQUE] = {};
        for (int i = 0; i < INODOS_POR_BLOQUE; i++) {
            inodos[i].numero = (uint16_t)(b * INODOS_POR_BLOQUE + i);
        }
        if (b == 0) {
            inodos[0].tipo = INODO_DIRECTORIO;
            inodos[0].creado = inodos[0].modificado = sb.creado;
        }
        nuevo.write(reinterpret_cast<const char*>(inodos), TAM_BLOQUE);
    }

    char vacio[TAM_BLOQUE] = {0};
    for (uint32_t b = inicioDatos; b < numBloques; b++) {
        nuevo.write(vacio, TAM_BLOQUE);
    }

    nuevo.close();
    if (!nuevo) throw std::runtime_error("fallo escribiendo " + ruta);
}

FileSystem::FileSystem(const std::string& ruta) : ruta_(ruta) {
    archivo_.open(ruta_, std::ios::in | std::ios::out | std::ios::binary);
    if (!archivo_.is_open()) {
        throw std::runtime_error("\"" + ruta_ + "\" no existe (formatealo primero con mkfs)");
    }

    archivo_.read(reinterpret_cast<char*>(&sb_), sizeof(sb_));
    if (!archivo_ || std::memcmp(sb_.firma, FIRMA_FS, sizeof(sb_.firma)) != 0) {
        throw std::runtime_error("\"" + ruta_ + "\" no es un disco CI0123F (firma incorrecta)");
    }
    if (sb_.version != VERSION_FS || sb_.tamBloque != TAM_BLOQUE) {
        throw std::runtime_error("\"" + ruta_ + "\" tiene una version o tamano de bloque distinto");
    }

    archivo_.seekg(0, std::ios::end);
    std::streamoff tamano = archivo_.tellg();
    if (tamano < (std::streamoff)sb_.numBloques * TAM_BLOQUE) {
        throw std::runtime_error("\"" + ruta_ + "\" esta truncado: mide menos de lo que dice el superbloque");
    }
}

// ---------------------------------------------------------------------------
// Bloques
// ---------------------------------------------------------------------------

void FileSystem::leerBloque(uint16_t numero, void* destino) {
    if (numero >= sb_.numBloques) {
        throw std::runtime_error("bloque " + std::to_string(numero) + " fuera del disco");
    }
    archivo_.clear();
    archivo_.seekg((std::streamoff)numero * TAM_BLOQUE);
    archivo_.read(reinterpret_cast<char*>(destino), TAM_BLOQUE);
    if (!archivo_) {
        archivo_.clear();
        throw std::runtime_error("no se pudo leer el bloque " + std::to_string(numero));
    }
}

void FileSystem::escribirBloque(uint16_t numero, const void* origen) {
    if (numero >= sb_.numBloques) {
        throw std::runtime_error("bloque " + std::to_string(numero) + " fuera del disco");
    }
    archivo_.clear();
    archivo_.seekp((std::streamoff)numero * TAM_BLOQUE);
    archivo_.write(reinterpret_cast<const char*>(origen), TAM_BLOQUE);
    archivo_.flush();
    if (!archivo_) {
        archivo_.clear();
        throw std::runtime_error("no se pudo escribir el bloque " + std::to_string(numero));
    }
}

// otro proceso (una herramienta o el servidor) pudo haber cambiado los contadores
void FileSystem::cargarSuperbloque() {
    Superbloque leido;
    leerBloque(0, &leido);
    if (std::memcmp(leido.firma, FIRMA_FS, sizeof(leido.firma)) != 0) {
        throw std::runtime_error("\"" + ruta_ + "\" ya no tiene la firma del disco (lo reformatearon o se dano)");
    }
    sb_ = leido;
}

void FileSystem::guardarSuperbloque() {
    escribirBloque(0, &sb_);
}

// ---------------------------------------------------------------------------
// Bitmap
// ---------------------------------------------------------------------------

bool FileSystem::ocupado(uint16_t numero) {
    uint8_t mapa[TAM_BLOQUE];
    leerBloque(sb_.inicioBitmap + numero / BITS_POR_BLOQUE, mapa);
    int bit = numero % BITS_POR_BLOQUE;
    return (mapa[bit / 8] & (1 << (7 - (bit % 8)))) != 0;
}

// busca el primer bloque libre, lo marca, lo deja en ceros y devuelve su numero
uint16_t FileSystem::pedirBloque() {
    for (uint16_t b = 0; b < sb_.bloquesBitmap; b++) {
        uint8_t mapa[TAM_BLOQUE];
        leerBloque(sb_.inicioBitmap + b, mapa);
        for (int i = 0; i < BITS_POR_BLOQUE; i++) {
            uint32_t numero = (uint32_t)b * BITS_POR_BLOQUE + i;
            if (numero >= sb_.numBloques) break;
            if (mapa[i / 8] & (1 << (7 - (i % 8)))) continue;

            mapa[i / 8] |= (uint8_t)(1 << (7 - (i % 8)));
            escribirBloque(sb_.inicioBitmap + b, mapa);

            char vacio[TAM_BLOQUE] = {0};
            escribirBloque((uint16_t)numero, vacio);

            sb_.bloquesLibres--;
            guardarSuperbloque();
            return (uint16_t)numero;
        }
    }
    throw std::runtime_error("disco lleno: no quedan bloques libres");
}

void FileSystem::liberarBloque(uint16_t numero) {
    if (numero < sb_.inicioDatos || numero >= sb_.numBloques) {
        throw std::runtime_error("se intento liberar el bloque reservado " + std::to_string(numero));
    }
    uint8_t mapa[TAM_BLOQUE];
    uint16_t bloqueMapa = sb_.inicioBitmap + numero / BITS_POR_BLOQUE;
    leerBloque(bloqueMapa, mapa);
    int bit = numero % BITS_POR_BLOQUE;
    if (!(mapa[bit / 8] & (1 << (7 - (bit % 8))))) return;   // ya estaba libre
    mapa[bit / 8] &= (uint8_t)~(1 << (7 - (bit % 8)));
    escribirBloque(bloqueMapa, mapa);
    sb_.bloquesLibres++;
    guardarSuperbloque();
}

// ---------------------------------------------------------------------------
// Operaciones publicas
// ---------------------------------------------------------------------------

Superbloque FileSystem::superbloque() {
    cargarSuperbloque();
    return sb_;
}

void FileSystem::bloque(uint16_t numero, void* destino) {
    leerBloque(numero, destino);
}

bool FileSystem::bloqueOcupado(uint16_t numero) {
    return ocupado(numero);
}
