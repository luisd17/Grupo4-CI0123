#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>
#include "FileSystem.h"

// Muestra la estructura interna del disco: superbloque, bitmap, directorio (el
// i-nodo del bloque 4) y la cadena de bloques de cada archivo. Con "bloque N"
// muestra ese bloque en hexadecimal y con "trozos <archivo>" sigue los punteros
// de sus trozos.
// Uso: dump_fs <disco> [bloque N | trozos <archivo> [bloques]]

// "19-26, 30, 41-43" en lugar de la lista completa
// junta los numeros de bloque consecutivos en rangos; si la lista esta vacia devuelve "-"
static std::string rangos(const std::vector<uint16_t>& bloques) {
    std::string texto;
    size_t i = 0;
    while (i < bloques.size()) {
        size_t j = i;
        // j avanza mientras el siguiente bloque sea el numero que sigue
        while (j + 1 < bloques.size() && bloques[j + 1] == bloques[j] + 1) j++;
        if (!texto.empty()) texto += ", ";
        texto += std::to_string(bloques[i]);
        if (j > i) texto += "-" + std::to_string(bloques[j]);
        i = j + 1;
    }
    return texto.empty() ? "-" : texto;
}

// convierte segundos desde 1970 en fecha y hora local
static std::string fecha(uint32_t segundos) {
    time_t t = segundos;
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", localtime(&t));
    return buf;
}

// muestra un bloque en hexadecimal: 16 bytes por fila con su direccion, y a la derecha
// los mismos bytes como texto, con un punto en los que no se pueden imprimir
static void volcarBloque(FileSystem& fs, uint16_t numero) {
    unsigned char buf[TAM_BLOQUE];
    fs.bloque(numero, buf);
    std::cout << "Bloque " << numero << " (offset 0x" << std::hex << numero * TAM_BLOQUE << std::dec
              << ", " << (fs.bloqueOcupado(numero) ? "ocupado" : "libre") << ")\n";
    for (int fila = 0; fila < TAM_BLOQUE; fila += 16) {
        printf("%08x  ", numero * TAM_BLOQUE + fila);
        for (int i = 0; i < 16; i++) printf("%02x%s", buf[fila + i], i == 7 ? "  " : " ");
        printf(" |");
        for (int i = 0; i < 16; i++) putchar(isprint(buf[fila + i]) ? buf[fila + i] : '.');
        printf("|\n");
    }
}

// sigue la cadena de un archivo trozo por trozo: de cada uno muestra donde esta (bloque.trozo),
// los 30 bytes de datos y el puntero donde sigue; solo se muestran los primeros bloques
static void volcarTrozos(FileSystem& fs, const std::string& nombre, size_t maxBloques) {
    std::vector<uint16_t> bloques = fs.bloquesDeArchivo(nombre);
    std::cout << "Archivo " << nombre << " (" << fs.idDe(nombre) << "): " << bloques.size() << " bloques, cadena "
              << rangos(bloques) << "\n"
              << "  trozo   datos (30 bytes)                        siguiente\n";
    for (size_t i = 0; i < bloques.size() && i < maxBloques; i++) {
        Trozo trozos[TROZOS_POR_BLOQUE];
        fs.bloque(bloques[i], trozos);
        for (int t = 0; t < TROZOS_POR_BLOQUE; t++) {
            // los saltos de linea se muestran como \n para que el trozo quepa en una sola fila
            std::string texto;
            for (int k = 0; k < DATOS_TROZO; k++) {
                char c = trozos[t].datos[k];
                if (c == '\n') texto += "\\n";
                else if (isprint((unsigned char)c)) texto += c;
                else if (c == '\0') texto += '.';
                else texto += '?';
            }
            std::string siguiente = trozos[t].sig == SIN_TROZO ? "fin"
                : std::to_string(trozos[t].sig >> BITS_TROZO) + "." + std::to_string(trozos[t].sig & (TROZOS_POR_BLOQUE - 1));
            std::cout << "  " << std::left << std::setw(7) << (std::to_string(bloques[i]) + "." + std::to_string(t))
                      << " |" << std::setw(34) << texto << "| " << siguiente << "\n";
        }
    }
    if (bloques.size() > maxBloques) std::cout << "  ... (" << bloques.size() - maxBloques << " bloques mas)\n";
}

int main(int argc, char** argv) {
    // se acepta solo el disco, o el disco seguido de "bloque" y un numero, o de "trozos" y un archivo
    bool pideBloque = argc == 4 && std::string(argv[2]) == "bloque";
    bool pideTrozos = (argc == 4 || argc == 5) && std::string(argv[2]) == "trozos";
    if (argc != 2 && !pideBloque && !pideTrozos) {
        std::cerr << "Uso: " << argv[0] << " <disco> [bloque N | trozos <archivo> [bloques]]\n";
        return 1;
    }

    try {
        FileSystem fs(argv[1]);

        // con "bloque N" solo se muestra ese bloque y termina
        if (pideBloque) {
            volcarBloque(fs, (uint16_t)std::stoi(argv[3]));
            return 0;
        }

        // con "trozos archivo" se sigue la cadena del archivo y termina
        if (pideTrozos) {
            volcarTrozos(fs, argv[3], argc == 5 ? (size_t)std::stoi(argv[4]) : 2);
            return 0;
        }

        // datos del superbloque: distribucion del disco, contadores y el id que tendra la proxima bodega
        Superbloque sb = fs.superbloque();
        std::cout << "== Superbloque (bloque 0) ==\n"
                  << "  firma " << std::string(sb.firma, strnlen(sb.firma, sizeof(sb.firma)))
                  << " v" << (int)sb.version << ", disco " << fs.idDisco()
                  << ", \"" << std::string(sb.nombre, strnlen(sb.nombre, sizeof(sb.nombre))) << "\"\n"
                  << "  creado " << fecha(sb.creado) << "\n"
                  << "  " << sb.numBloques << " bloques x " << sb.tamBloque << " B, libres " << sb.bloquesLibres << "\n"
                  << "  bitmap en bloque(s) " << sb.inicioBitmap << "-" << sb.inicioBitmap + sb.bloquesBitmap - 1 << "\n"
                  << "  bloques " << sb.inicioBitmap + sb.bloquesBitmap << "-" << sb.bloqueDirectorio - 1 << " reservados\n"
                  << "  directorio (i-nodo) en el bloque " << sb.bloqueDirectorio << "\n"
                  << "  archivos desde el bloque " << sb.inicioDatos << "\n"
                  << "  siguiente id de bodega: "
                  << FileSystem::armarIdBodega(sb.isla, sb.servidor, sb.siguienteBodega) << "\n";

        // se recorren todos los bloques y se guardan los ocupados segun el bitmap
        std::vector<uint16_t> ocupados;
        for (uint16_t b = 0; b < sb.numBloques; b++) if (fs.bloqueOcupado(b)) ocupados.push_back(b);
        std::cout << "\n== Bitmap ==\n  ocupados (" << ocupados.size() << "): " << rangos(ocupados) << "\n";

        // el directorio es un solo i-nodo: se muestra el bloque 4 y los bloques de punteros que use
        std::cout << "\n== Directorio (i-nodo en el bloque " << sb.bloqueDirectorio << ") ==\n"
                  << "  " << DIRECTOS << " punteros directos + indirecto + doble indirecto; bloques: "
                  << rangos(fs.bloquesDirectorio()) << "\n"
                  << "  " << std::left << std::setw(6) << "pos" << std::setw(18) << "nombre" << std::setw(12) << "id"
                  << "primer bloque\n";
        std::vector<EntradaDir> archivos = fs.listar();
        for (auto& e : archivos) {
            std::cout << "  " << std::setw(6) << e.indice << std::setw(18) << std::string(e.nombre, strnlen(e.nombre, sizeof(e.nombre)))
                      << std::setw(12) << std::string(e.id, strnlen(e.id, sizeof(e.id))) << e.bloque << "\n";
        }

        // de cada archivo el tamano del contenido, cuantos bloques usa y por cuales pasa su cadena
        std::cout << "\n== Archivos ==\n";
        for (auto& e : archivos) {
            std::string nombre(e.nombre, strnlen(e.nombre, sizeof(e.nombre)));
            std::vector<uint16_t> bloques = fs.bloquesDeArchivo(nombre);
            std::cout << "  " << std::left << std::setw(18) << nombre << std::right << std::setw(6) << fs.tamano(nombre) << " B  "
                      << std::setw(3) << bloques.size() << " bloques\n"
                      << "      cadena: " << rangos(bloques) << "\n";
        }
    // cualquier error del sistema de archivos se muestra y el programa termina con 1
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}