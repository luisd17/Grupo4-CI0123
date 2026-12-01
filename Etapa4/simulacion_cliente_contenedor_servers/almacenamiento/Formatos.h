#ifndef FORMATOS_H
#define FORMATOS_H

#include <cstdint>

// Disco del servidor de productos: un solo archivo en Linux (por ejemplo
// fs1.dat.ci0123) de 1024 bloques de 256 bytes.
//
//   bloque 0        superbloque
//   bloque 1        bitmap de bloques (1 bit por bloque)
//   bloques 2 y 3   reservados (sin uso por ahora)
//   bloque 4        directorio: es en si un i-nodo (somos la isla 4)
//   bloques 5..1023 bloques de archivo y bloques de punteros
//
// El directorio mide un bloque y son 128 punteros de 2 bytes:
//   126 directos + 1 indirecto + 1 doble indirecto = 256 bytes.
// Cada puntero util apunta al primer bloque de un archivo (una bodega). Si el
// indice no cabe en los directos, se sigue por el bloque indirecto (128
// punteros) o por el doble indirecto (128 bloques de 128 punteros).
//
// Todos los bloques de archivo son potencialmente i-nodos: cada uno se parte en
// 8 trozos de 32 bytes, con 30 bytes de datos y 2 bytes de puntero al trozo
// donde sigue el archivo. El puntero guarda (bloque << 3) | numero de trozo,
// asi que 10 bits de bloque y 3 de trozo caben en 16 bits. Un puntero en 0
// significa "aqui termina". Los bytes de datos que sobran se rellenan con 0.
//
// El primer renglon de cada archivo es un encabezado: "# <nombre> <id>". Luego
// van los productos: <id bodega>,<categoria>,<producto>,<cantidad>,<precio en centavos>

const int TAM_BLOQUE = 256;
const uint16_t NUM_BLOQUES_DISCO = 1024;
const int BITS_POR_BLOQUE = TAM_BLOQUE * 8;                     // 2048 bloques por bloque de bitmap

// ubicacion de las estructuras fijas
const uint16_t BLOQUE_SUPER = 0;
const uint16_t BLOQUE_BITMAP = 1;
const uint16_t BLOQUE_DIRECTORIO = 4;                           // igual al numero de nuestra isla
const uint16_t INICIO_DATOS = 5;                                // del 0 al 4 es todo reservado

// directorio: 128 punteros de 16 bits
const int PUNTEROS_POR_BLOQUE = TAM_BLOQUE / 2;                 // 128
const int DIRECTOS = 126;
const int IDX_INDIRECTO = 126;
const int IDX_DOBLE = 127;
const uint32_t MAX_ENTRADAS_DIR = DIRECTOS + PUNTEROS_POR_BLOQUE + PUNTEROS_POR_BLOQUE * PUNTEROS_POR_BLOQUE;

// trozos: 30 bytes de datos + 2 de puntero (si se quiere 28 + 4 solo se cambia DATOS_TROZO)
const int TAM_TROZO = 32;
const int DATOS_TROZO = 30;
const int TROZOS_POR_BLOQUE = TAM_BLOQUE / TAM_TROZO;           // 8
const int BITS_TROZO = 3;                                       // 2^3 = 8 trozos por bloque
const int DATOS_POR_BLOQUE = DATOS_TROZO * TROZOS_POR_BLOQUE;   // 240

// el bloque 0 es el superbloque y nunca es de archivo, asi que 0 sirve como "sin bloque" y "sin trozo"
const uint16_t SIN_BLOQUE = 0;
const uint16_t SIN_TROZO = 0;

const char FIRMA_FS[8] = "CI0123F";
const uint8_t VERSION_FS = 4;

static_assert(NUM_BLOQUES_DISCO <= BITS_POR_BLOQUE, "el bitmap debe caber en un solo bloque");
static_assert(NUM_BLOQUES_DISCO <= (1 << (16 - BITS_TROZO)), "el numero de bloque y de trozo deben caber en 16 bits");
static_assert(TAM_TROZO == DATOS_TROZO + 2, "un trozo son los datos mas un puntero de 2 bytes");
static_assert(TROZOS_POR_BLOQUE == (1 << BITS_TROZO), "los bits de trozo deben cubrir los trozos de un bloque");
static_assert(DIRECTOS + 2 == PUNTEROS_POR_BLOQUE, "el directorio son 126 directos + indirecto + doble");

#pragma pack(push, 1)

// bloque 0
struct Superbloque {
    char firma[8];             // "CI0123F"
    uint8_t version;
    uint8_t isla;              // isla duena del disco, 4 para nosotros
    uint8_t servidor;          // numero de servidor de productos dentro de la isla (1-9)
    uint8_t relleno0;
    uint16_t tamBloque;
    uint16_t numBloques;
    uint16_t inicioBitmap;
    uint16_t bloquesBitmap;
    uint16_t bloqueDirectorio;
    uint16_t inicioDatos;
    uint16_t bloquesLibres;
    uint16_t siguienteBodega;  // contador para los ids I04-S1-B01, B02, ...
    uint32_t creado;
    char nombre[32];           // descripcion del disco
    char relleno[192];
};

// un trozo: 30 bytes del archivo y donde sigue
struct Trozo {
    char datos[DATOS_TROZO];
    uint16_t sig;              // (bloque << 3) | trozo, 0 si el archivo termina aqui
};

// bloque 4 (el directorio) y los bloques de punteros que cuelgan de el:
// 126 directos, indirecto, doble indirecto
struct BloquePunteros {
    uint16_t punteros[PUNTEROS_POR_BLOQUE];
};

#pragma pack(pop)

// vista de un archivo para los que listan el disco (no se guarda asi en el disco:
// nombre e id salen del encabezado del archivo)
struct EntradaDir {
    char nombre[18];           // "bodega-1.txt"
    char id[12];               // "I04-S1-B01": isla 04, servidor 1, bodega 01
    uint16_t indice;           // posicion en el directorio
    uint16_t bloque;           // primer bloque del archivo
};

static_assert(sizeof(Superbloque) == TAM_BLOQUE, "el superbloque debe medir un bloque");
static_assert(sizeof(Trozo) == TAM_TROZO, "el trozo debe medir 32 bytes");
static_assert(sizeof(BloquePunteros) == TAM_BLOQUE, "el directorio y sus bloques de punteros miden un bloque");

#endif
