#include "FileSystem.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <stdexcept>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

// fecha y hora actual en segundos, para el superbloque
static uint32_t ahora() {
    return (uint32_t)std::time(nullptr);
}

// los nombres de archivo van en el encabezado y en mensajes de las herramientas,
// asi que se limitan a letras, numeros, punto, guion y guion bajo
static bool nombreValido(const std::string& nombre) {
    if (nombre.empty() || nombre.size() >= sizeof(EntradaDir::nombre)) return false;
    for (char c : nombre) {
        if (!(isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_')) return false;
    }
    return true;
}

// arma el id de una bodega con la isla, el servidor y el numero de bodega;
// falla si el texto no cabe en el campo id del encabezado
std::string FileSystem::armarIdBodega(uint8_t isla, uint8_t servidor, uint16_t numero) {
    char id[32];
    int largo = snprintf(id, sizeof(id), "I%02u-S%u-B%02u", (unsigned)isla, (unsigned)servidor, (unsigned)numero);
    if (largo >= (int)sizeof(EntradaDir::id)) {
        throw std::runtime_error(std::string("el id ") + id + " no cabe en el encabezado");
    }
    return id;
}

// ---------------------------------------------------------------------------
// Formateo y apertura
// ---------------------------------------------------------------------------

// crea un disco nuevo: superbloque, bitmap, bloques reservados, directorio vacio y el resto de bloques en ceros
void FileSystem::formatear(const std::string& ruta, uint8_t isla, uint8_t servidor, const std::string& nombre) {
    const uint16_t numBloques = NUM_BLOQUES_DISCO;
    if (isla > 99) throw std::runtime_error("la isla va de 0 a 99");
    if (servidor < 1 || servidor > 9) throw std::runtime_error("el servidor va de 1 a 9");

    // superbloque con la distribucion del disco y los contadores iniciales
    Superbloque sb{};
    std::memcpy(sb.firma, FIRMA_FS, sizeof(sb.firma));
    sb.version = VERSION_FS;
    sb.isla = isla;
    sb.servidor = servidor;
    sb.tamBloque = TAM_BLOQUE;
    sb.numBloques = numBloques;
    sb.inicioBitmap = BLOQUE_BITMAP;
    sb.bloquesBitmap = 1;
    sb.bloqueDirectorio = BLOQUE_DIRECTORIO;
    sb.inicioDatos = INICIO_DATOS;
    sb.bloquesLibres = (uint16_t)(numBloques - INICIO_DATOS);
    sb.siguienteBodega = 1;
    sb.creado = ahora();
    std::strncpy(sb.nombre, nombre.c_str(), sizeof(sb.nombre) - 1);

    // trunc borra lo que hubiera antes en esa ruta
    std::ofstream nuevo(ruta, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!nuevo) throw std::runtime_error("no se pudo crear " + ruta);

    nuevo.write(reinterpret_cast<const char*>(&sb), TAM_BLOQUE);

    // bitmap: del bloque 0 al 4 (superbloque, bitmap, reservados y directorio) quedan ocupados
    uint8_t mapa[TAM_BLOQUE] = {0};
    for (uint16_t b = 0; b < INICIO_DATOS; b++) mapa[b / 8] |= (uint8_t)(1 << (7 - (b % 8)));
    nuevo.write(reinterpret_cast<const char*>(mapa), TAM_BLOQUE);

    // bloques 2 y 3 reservados, bloque 4 directorio vacio y el resto de datos, todo en ceros
    char vacio[TAM_BLOQUE] = {0};
    for (uint32_t b = BLOQUE_BITMAP + 1; b < numBloques; b++) {
        nuevo.write(vacio, TAM_BLOQUE);
    }

    // close termina de escribir el buffer, por eso el error se revisa despues de cerrar
    nuevo.close();
    if (!nuevo) throw std::runtime_error("fallo escribiendo " + ruta);
}

// abre un disco existente y revisa que sea valido antes de usarlo
FileSystem::FileSystem(const std::string& ruta) : ruta_(ruta), fdCandado_(-1), dir_(*this) {
    archivo_.open(ruta_, std::ios::in | std::ios::out | std::ios::binary);
    if (!archivo_.is_open()) {
        throw std::runtime_error("\"" + ruta_ + "\" no existe (formatealo primero con mkfs)");
    }

    archivo_.read(reinterpret_cast<char*>(&sb_), sizeof(sb_));
    if (!archivo_ || std::memcmp(sb_.firma, FIRMA_FS, sizeof(sb_.firma)) != 0) {
        throw std::runtime_error("\"" + ruta_ + "\" no es un disco CI0123F (firma incorrecta)");
    }
    if (sb_.version != VERSION_FS) {
        throw std::runtime_error("\"" + ruta_ + "\" tiene el formato version " + std::to_string(sb_.version) +
                                 " y este programa usa la " + std::to_string(VERSION_FS) +
                                 " (recrealo con make discos)");
    }
    if (sb_.tamBloque != TAM_BLOQUE) {
        throw std::runtime_error("\"" + ruta_ + "\" tiene un tamano de bloque distinto");
    }

    // el archivo debe medir al menos lo que dice el superbloque
    archivo_.seekg(0, std::ios::end);
    std::streamoff tamano = archivo_.tellg();
    if (tamano < (std::streamoff)sb_.numBloques * TAM_BLOQUE) {
        throw std::runtime_error("\"" + ruta_ + "\" esta truncado: mide menos de lo que dice el superbloque");
    }

    // descriptor aparte porque flock trabaja con descriptores y no con fstream
    fdCandado_ = ::open(ruta_.c_str(), O_RDWR);
    if (fdCandado_ == -1) throw std::runtime_error("no se pudo abrir \"" + ruta_ + "\" para el candado");
}

FileSystem::~FileSystem() {
    if (fdCandado_ != -1) ::close(fdCandado_);
}

// acceso exclusivo al disco: el mutex detiene a los otros hilos de este proceso
// y flock a los otros procesos que tengan el mismo disco abierto
FileSystem::Acceso::Acceso(FileSystem& fs) : fs_(fs), lock_(fs.mtx_) {
    if (flock(fs_.fdCandado_, LOCK_EX) == -1) {
        throw std::runtime_error("no se pudo tomar el candado del disco");
    }
    try {
        fs_.cargarSuperbloque();
    } catch (...) {
        flock(fs_.fdCandado_, LOCK_UN);   // el destructor no corre si el constructor falla
        throw;
    }
}

// al terminar la operacion se suelta el candado; el mutex lo suelta el lock_guard
FileSystem::Acceso::~Acceso() {
    flock(fs_.fdCandado_, LOCK_UN);
}

// ---------------------------------------------------------------------------
// Bloques
// ---------------------------------------------------------------------------

// lee un bloque completo en destino
void FileSystem::leerBloque(uint16_t numero, void* destino) {
    if (numero >= sb_.numBloques) {
        throw std::runtime_error("bloque " + std::to_string(numero) + " fuera del disco");
    }
    // clear limpia errores de una lectura anterior para que seekg funcione
    archivo_.clear();
    archivo_.seekg((std::streamoff)numero * TAM_BLOQUE);
    archivo_.read(reinterpret_cast<char*>(destino), TAM_BLOQUE);
    if (!archivo_) {
        archivo_.clear();
        throw std::runtime_error("no se pudo leer el bloque " + std::to_string(numero));
    }
}

// escribe un bloque completo y lo manda al archivo de una vez con flush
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
    leerBloque(BLOQUE_SUPER, &leido);
    if (std::memcmp(leido.firma, FIRMA_FS, sizeof(leido.firma)) != 0) {
        throw std::runtime_error("\"" + ruta_ + "\" ya no tiene la firma del disco (lo reformatearon o se dano)");
    }
    sb_ = leido;
}

// guarda en el bloque 0 los contadores que estan en memoria
void FileSystem::guardarSuperbloque() {
    escribirBloque(BLOQUE_SUPER, &sb_);
}

// ---------------------------------------------------------------------------
// Bitmap
// ---------------------------------------------------------------------------

// revisa en el bitmap si un bloque esta ocupado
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

// marca un bloque como libre en el bitmap; los bloques reservados (0 al 4) nunca se liberan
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
// Consultas para las herramientas
// ---------------------------------------------------------------------------

// id del disco con la isla y el servidor del superbloque
std::string FileSystem::idDisco() {
    Acceso acceso(*this);
    char id[16];
    snprintf(id, sizeof(id), "I%02u-S%u", (unsigned)sb_.isla, (unsigned)sb_.servidor);
    return id;
}

// las funciones de aqui en adelante son para las herramientas que muestran el disco por dentro
Superbloque FileSystem::superbloque() {
    Acceso acceso(*this);
    return sb_;
}

void FileSystem::bloque(uint16_t numero, void* destino) {
    Acceso acceso(*this);
    leerBloque(numero, destino);
}

bool FileSystem::bloqueOcupado(uint16_t numero) {
    Acceso acceso(*this);
    return ocupado(numero);
}

// ---------------------------------------------------------------------------
// Cadenas de trozos: el contenido de un archivo
// ---------------------------------------------------------------------------
//
// Un archivo ocupa uno o mas bloques. Cada bloque son 8 trozos; cada trozo
// lleva 30 bytes del archivo y un puntero al trozo donde sigue. Dentro de un
// bloque los trozos se llenan en orden, y el ultimo trozo del bloque apunta al
// primero del siguiente bloque del archivo. El puntero 0 es el final. Los bytes
// de datos que sobran en el ultimo trozo se rellenan con 0, por eso el
// contenido no puede tener bytes nulos.

// el archivo vacio tambien usa un trozo, para tener donde anotar su principio
uint32_t FileSystem::trozosNecesarios(uint32_t bytes) {
    uint32_t trozos = (bytes + DATOS_TROZO - 1) / DATOS_TROZO;
    return trozos == 0 ? 1 : trozos;
}

uint32_t FileSystem::bloquesNecesarios(uint32_t bytes) {
    return (trozosNecesarios(bytes) + TROZOS_POR_BLOQUE - 1) / TROZOS_POR_BLOQUE;
}

uint16_t FileSystem::punteroTrozo(uint16_t bloque, int trozo) {
    return (uint16_t)((bloque << BITS_TROZO) | trozo);
}

// guarda el contenido en bloques nuevos y devuelve el primero
uint16_t FileSystem::escribirCadena(const std::string& contenido) {
    if (contenido.find('\0') != std::string::npos) {
        throw std::runtime_error("el contenido tiene bytes nulos, el sistema de archivos solo guarda texto");
    }
    uint32_t tamano = (uint32_t)contenido.size();
    uint32_t bloquesNecesitados = bloquesNecesarios(tamano);
    uint32_t trozos = trozosNecesarios(tamano);
    if (bloquesNecesitados > sb_.bloquesLibres) {
        throw std::runtime_error("disco lleno: hacen falta " + std::to_string(bloquesNecesitados) +
                                 " bloques y quedan " + std::to_string(sb_.bloquesLibres));
    }

    std::vector<uint16_t> bloques;
    try {
        for (uint32_t i = 0; i < bloquesNecesitados; i++) bloques.push_back(pedirBloque());
    } catch (...) {
        for (uint16_t b : bloques) liberarBloque(b);
        throw;
    }

    for (uint32_t i = 0; i < bloquesNecesitados; i++) {
        Trozo bloque[TROZOS_POR_BLOQUE] = {};
        for (int j = 0; j < TROZOS_POR_BLOQUE; j++) {
            uint32_t k = i * TROZOS_POR_BLOQUE + j;   // numero de trozo dentro del archivo
            if (k >= trozos) break;
            uint32_t desde = k * DATOS_TROZO;
            if (desde < tamano) {
                std::memcpy(bloque[j].datos, contenido.data() + desde, std::min<uint32_t>(DATOS_TROZO, tamano - desde));
            }
            bloque[j].sig = (k + 1 < trozos)
                          ? punteroTrozo(bloques[(k + 1) / TROZOS_POR_BLOQUE], (int)((k + 1) % TROZOS_POR_BLOQUE))
                          : SIN_TROZO;
        }
        escribirBloque(bloques[i], bloque);
    }
    return bloques[0];
}

// sigue la cadena desde el primer trozo del bloque dado; con soloPrimerRenglon
// se detiene en cuanto ya leyo un salto de linea (para leer solo el encabezado)
std::string FileSystem::leerCadena(uint16_t primerBloque, bool soloPrimerRenglon) {
    std::string contenido;
    uint16_t p = punteroTrozo(primerBloque, 0);
    uint32_t pasos = 0;
    const uint32_t maximo = (uint32_t)sb_.numBloques * TROZOS_POR_BLOQUE;
    Trozo bloque[TROZOS_POR_BLOQUE];
    int cargado = -1;

    while (p != SIN_TROZO) {
        uint16_t b = p >> BITS_TROZO;
        int t = p & (TROZOS_POR_BLOQUE - 1);
        if (++pasos > maximo) {
            throw std::runtime_error("archivo corrupto: la cadena que empieza en el bloque " +
                                     std::to_string(primerBloque) + " da vueltas");
        }
        if (b < sb_.inicioDatos || b >= sb_.numBloques) {
            throw std::runtime_error("archivo corrupto: la cadena que empieza en el bloque " +
                                     std::to_string(primerBloque) + " apunta al bloque " + std::to_string(b));
        }
        if (b != cargado) {
            leerBloque(b, bloque);
            cargado = b;
        }
        size_t util = strnlen(bloque[t].datos, DATOS_TROZO);
        contenido.append(bloque[t].datos, util);
        if (util < (size_t)DATOS_TROZO) break;     // el relleno de ceros marca el final
        if (soloPrimerRenglon && contenido.find('\n') != std::string::npos) break;
        p = bloque[t].sig;
    }
    return contenido;
}

// los bloques por donde pasa la cadena, en orden y sin repetir seguidos
std::vector<uint16_t> FileSystem::bloquesDeCadena(uint16_t primerBloque) {
    std::vector<uint16_t> bloques;
    uint16_t p = punteroTrozo(primerBloque, 0);
    uint32_t pasos = 0;
    const uint32_t maximo = (uint32_t)sb_.numBloques * TROZOS_POR_BLOQUE;
    Trozo bloque[TROZOS_POR_BLOQUE];
    int cargado = -1;

    while (p != SIN_TROZO) {
        uint16_t b = p >> BITS_TROZO;
        int t = p & (TROZOS_POR_BLOQUE - 1);
        if (++pasos > maximo) {
            throw std::runtime_error("archivo corrupto: la cadena que empieza en el bloque " +
                                     std::to_string(primerBloque) + " da vueltas");
        }
        if (b < sb_.inicioDatos || b >= sb_.numBloques) {
            throw std::runtime_error("archivo corrupto: la cadena que empieza en el bloque " +
                                     std::to_string(primerBloque) + " apunta al bloque " + std::to_string(b));
        }
        if (b != cargado) {
            leerBloque(b, bloque);
            cargado = b;
        }
        if (bloques.empty() || bloques.back() != b) bloques.push_back(b);
        p = bloque[t].sig;
    }
    return bloques;
}

// devuelve todos los bloques de la cadena al bitmap
void FileSystem::liberarCadena(uint16_t primerBloque) {
    for (uint16_t b : bloquesDeCadena(primerBloque)) liberarBloque(b);
}

// ---------------------------------------------------------------------------
// Directorio: el bloque 4 es un i-nodo
// ---------------------------------------------------------------------------
//
// Ver la clase en FileSystem.h. Es amigo de FileSystem: usa sus bloques, su
// bitmap y el superbloque, y quien lo llama ya tiene el acceso exclusivo al disco.

Directorio::Directorio(FileSystem& fs) : fs_(fs) {}

static bool todoCero(const uint16_t* punteros) {
    for (int i = 0; i < PUNTEROS_POR_BLOQUE; i++) if (punteros[i] != 0) return false;
    return true;
}

uint16_t Directorio::obtener(uint32_t indice) {
    uint16_t dir[PUNTEROS_POR_BLOQUE];
    fs_.leerBloque(fs_.sb_.bloqueDirectorio, dir);
    if (indice < (uint32_t)DIRECTOS) return dir[indice];

    indice -= DIRECTOS;
    if (indice < (uint32_t)PUNTEROS_POR_BLOQUE) {
        if (dir[IDX_INDIRECTO] == SIN_BLOQUE) return SIN_BLOQUE;
        uint16_t indirecto[PUNTEROS_POR_BLOQUE];
        fs_.leerBloque(dir[IDX_INDIRECTO], indirecto);
        return indirecto[indice];
    }

    indice -= PUNTEROS_POR_BLOQUE;
    if (indice < (uint32_t)(PUNTEROS_POR_BLOQUE * PUNTEROS_POR_BLOQUE)) {
        if (dir[IDX_DOBLE] == SIN_BLOQUE) return SIN_BLOQUE;
        uint16_t nivel1[PUNTEROS_POR_BLOQUE];
        fs_.leerBloque(dir[IDX_DOBLE], nivel1);
        uint16_t bloque2 = nivel1[indice / PUNTEROS_POR_BLOQUE];
        if (bloque2 == SIN_BLOQUE) return SIN_BLOQUE;
        uint16_t nivel2[PUNTEROS_POR_BLOQUE];
        fs_.leerBloque(bloque2, nivel2);
        return nivel2[indice % PUNTEROS_POR_BLOQUE];
    }
    throw std::runtime_error("la posicion " + std::to_string(indice) + " no existe en el directorio");
}

// pone el puntero (0 lo borra); crea los bloques de punteros que hagan falta y
// libera los que quedan vacios
void Directorio::poner(uint32_t indice, uint16_t primerBloque) {
    uint16_t dir[PUNTEROS_POR_BLOQUE];
    fs_.leerBloque(fs_.sb_.bloqueDirectorio, dir);

    if (indice < (uint32_t)DIRECTOS) {
        dir[indice] = primerBloque;
        fs_.escribirBloque(fs_.sb_.bloqueDirectorio, dir);
        return;
    }

    indice -= DIRECTOS;
    if (indice < (uint32_t)PUNTEROS_POR_BLOQUE) {
        if (dir[IDX_INDIRECTO] == SIN_BLOQUE) {
            if (primerBloque == SIN_BLOQUE) return;
            dir[IDX_INDIRECTO] = fs_.pedirBloque();
            fs_.escribirBloque(fs_.sb_.bloqueDirectorio, dir);
        }
        uint16_t indirecto[PUNTEROS_POR_BLOQUE];
        fs_.leerBloque(dir[IDX_INDIRECTO], indirecto);
        indirecto[indice] = primerBloque;
        fs_.escribirBloque(dir[IDX_INDIRECTO], indirecto);
        if (primerBloque == SIN_BLOQUE && todoCero(indirecto)) {
            fs_.liberarBloque(dir[IDX_INDIRECTO]);
            dir[IDX_INDIRECTO] = SIN_BLOQUE;
            fs_.escribirBloque(fs_.sb_.bloqueDirectorio, dir);
        }
        return;
    }

    indice -= PUNTEROS_POR_BLOQUE;
    if (indice < (uint32_t)(PUNTEROS_POR_BLOQUE * PUNTEROS_POR_BLOQUE)) {
        if (dir[IDX_DOBLE] == SIN_BLOQUE) {
            if (primerBloque == SIN_BLOQUE) return;
            dir[IDX_DOBLE] = fs_.pedirBloque();
            fs_.escribirBloque(fs_.sb_.bloqueDirectorio, dir);
        }
        uint16_t nivel1[PUNTEROS_POR_BLOQUE];
        fs_.leerBloque(dir[IDX_DOBLE], nivel1);
        uint32_t i1 = indice / PUNTEROS_POR_BLOQUE;
        uint32_t i2 = indice % PUNTEROS_POR_BLOQUE;
        if (nivel1[i1] == SIN_BLOQUE) {
            if (primerBloque == SIN_BLOQUE) return;
            nivel1[i1] = fs_.pedirBloque();
            fs_.escribirBloque(dir[IDX_DOBLE], nivel1);
        }
        uint16_t nivel2[PUNTEROS_POR_BLOQUE];
        fs_.leerBloque(nivel1[i1], nivel2);
        nivel2[i2] = primerBloque;
        fs_.escribirBloque(nivel1[i1], nivel2);
        if (primerBloque == SIN_BLOQUE && todoCero(nivel2)) {
            fs_.liberarBloque(nivel1[i1]);
            nivel1[i1] = SIN_BLOQUE;
            fs_.escribirBloque(dir[IDX_DOBLE], nivel1);
            if (todoCero(nivel1)) {
                fs_.liberarBloque(dir[IDX_DOBLE]);
                dir[IDX_DOBLE] = SIN_BLOQUE;
                fs_.escribirBloque(fs_.sb_.bloqueDirectorio, dir);
            }
        }
        return;
    }
    throw std::runtime_error("la posicion " + std::to_string(indice) + " no existe en el directorio");
}

// primera posicion libre, la mas baja
uint32_t Directorio::indiceLibre() {
    for (uint32_t i = 0; i < MAX_ENTRADAS_DIR; i++) {
        if (obtener(i) == SIN_BLOQUE) return i;
    }
    throw std::runtime_error("el directorio esta lleno");
}

// todas las posiciones ocupadas como (posicion, primer bloque), en orden
std::vector<std::pair<uint32_t, uint16_t>> Directorio::entradas() {
    std::vector<std::pair<uint32_t, uint16_t>> entradas;
    uint16_t dir[PUNTEROS_POR_BLOQUE];
    fs_.leerBloque(fs_.sb_.bloqueDirectorio, dir);

    for (int i = 0; i < DIRECTOS; i++) {
        if (dir[i] != SIN_BLOQUE) entradas.push_back({(uint32_t)i, dir[i]});
    }

    if (dir[IDX_INDIRECTO] != SIN_BLOQUE) {
        uint16_t indirecto[PUNTEROS_POR_BLOQUE];
        fs_.leerBloque(dir[IDX_INDIRECTO], indirecto);
        for (int i = 0; i < PUNTEROS_POR_BLOQUE; i++) {
            if (indirecto[i] != SIN_BLOQUE) entradas.push_back({(uint32_t)(DIRECTOS + i), indirecto[i]});
        }
    }

    if (dir[IDX_DOBLE] != SIN_BLOQUE) {
        uint16_t nivel1[PUNTEROS_POR_BLOQUE];
        fs_.leerBloque(dir[IDX_DOBLE], nivel1);
        for (int i1 = 0; i1 < PUNTEROS_POR_BLOQUE; i1++) {
            if (nivel1[i1] == SIN_BLOQUE) continue;
            uint16_t nivel2[PUNTEROS_POR_BLOQUE];
            fs_.leerBloque(nivel1[i1], nivel2);
            for (int i2 = 0; i2 < PUNTEROS_POR_BLOQUE; i2++) {
                if (nivel2[i2] == SIN_BLOQUE) continue;
                entradas.push_back({(uint32_t)(DIRECTOS + PUNTEROS_POR_BLOQUE + i1 * PUNTEROS_POR_BLOQUE + i2), nivel2[i2]});
            }
        }
    }
    return entradas;
}

// el bloque del directorio y los bloques de punteros que cuelgan de el:
// el indirecto, el doble indirecto y los indirectos que cuelgan del doble
std::vector<uint16_t> Directorio::bloques() {
    std::vector<uint16_t> bloques = {fs_.sb_.bloqueDirectorio};
    uint16_t dir[PUNTEROS_POR_BLOQUE];
    fs_.leerBloque(fs_.sb_.bloqueDirectorio, dir);
    if (dir[IDX_INDIRECTO] != SIN_BLOQUE) bloques.push_back(dir[IDX_INDIRECTO]);
    if (dir[IDX_DOBLE] != SIN_BLOQUE) {
        bloques.push_back(dir[IDX_DOBLE]);
        uint16_t nivel1[PUNTEROS_POR_BLOQUE];
        fs_.leerBloque(dir[IDX_DOBLE], nivel1);
        for (uint16_t p : nivel1) if (p != SIN_BLOQUE) bloques.push_back(p);
    }
    return bloques;
}

// ---------------------------------------------------------------------------
// Archivos por nombre
// ---------------------------------------------------------------------------
//
// El directorio no guarda nombres: cada archivo empieza con un encabezado
//     # <nombre> <id>
// y el contenido (los productos) sigue en los renglones de abajo. leer() y
// escribir() trabajan solo con el contenido; el encabezado lo pone y lo quita
// FileSystem, asi Inventario y las herramientas no lo ven.

// el renglon de encabezado de un archivo
static std::string armarEncabezado(const std::string& nombre, const std::string& id) {
    return "# " + nombre + " " + id + "\n";
}

// separa un texto en nombre, id y el resto; devuelve false si no empieza con un encabezado valido
static bool partirEncabezado(const std::string& texto, std::string& nombre, std::string& id, std::string& cuerpo) {
    if (texto.compare(0, 2, "# ") != 0) return false;
    size_t fin = texto.find('\n');
    if (fin == std::string::npos) return false;
    std::string renglon = texto.substr(2, fin - 2);
    size_t espacio = renglon.find(' ');
    if (espacio == std::string::npos) return false;
    nombre = renglon.substr(0, espacio);
    id = renglon.substr(espacio + 1);
    cuerpo = texto.substr(fin + 1);
    return !nombre.empty() && !id.empty();
}

// recorre el directorio leyendo solo el encabezado de cada archivo; con completo
// tambien lee el contenido del que se encontro. los archivos sin encabezado
// valido (disco danado) se saltan
bool FileSystem::buscarArchivo(const std::string& nombre, Archivo& encontrado, bool completo) {
    for (auto& entrada : dir_.entradas()) {
        std::string otroNombre, id, resto;
        if (!partirEncabezado(leerCadena(entrada.second, true), otroNombre, id, resto)) continue;
        if (otroNombre != nombre) continue;

        encontrado.indice = entrada.first;
        encontrado.bloque = entrada.second;
        encontrado.nombre = otroNombre;
        encontrado.id = id;
        if (completo) {
            std::string nombre2, id2;
            partirEncabezado(leerCadena(entrada.second), nombre2, id2, encontrado.cuerpo);
        }
        return true;
    }
    return false;
}

// cambia el contenido de un archivo que ya existe, conservando su nombre e id.
// se revisa todo antes de borrar nada, asi un contenido que no cabe no destruye el que habia
void FileSystem::reemplazar(const Archivo& archivo, const std::string& cuerpo) {
    if (cuerpo.find('\0') != std::string::npos) {
        throw std::runtime_error("el contenido tiene bytes nulos, el sistema de archivos solo guarda texto");
    }
    std::string completo = armarEncabezado(archivo.nombre, archivo.id) + cuerpo;
    uint32_t actuales = (uint32_t)bloquesDeCadena(archivo.bloque).size();
    uint32_t necesarios = bloquesNecesarios((uint32_t)completo.size());
    if (necesarios > actuales + sb_.bloquesLibres) {
        throw std::runtime_error("disco lleno: hacen falta " + std::to_string(necesarios) +
                                 " bloques y hay " + std::to_string(actuales + sb_.bloquesLibres));
    }
    // primero se devuelven los bloques viejos, despues se escribe la cadena nueva y se apunta a ella
    liberarCadena(archivo.bloque);
    uint16_t nuevo = escribirCadena(completo);
    dir_.poner(archivo.indice, nuevo);
}

// ---------------------------------------------------------------------------
// Operaciones publicas
// ---------------------------------------------------------------------------

bool FileSystem::existe(const std::string& nombre) {
    Acceso acceso(*this);
    Archivo a;
    return buscarArchivo(nombre, a, false);
}

// crea un archivo con solo el encabezado: se le asigna la primera posicion libre
// del directorio y un id hecho con el contador del superbloque
std::string FileSystem::crear(const std::string& nombre) {
    Acceso acceso(*this);
    if (!nombreValido(nombre)) {
        throw std::runtime_error("nombre de archivo invalido: \"" + nombre + "\" (1-17 caracteres: letras, numeros, . - _)");
    }
    Archivo existente;
    if (buscarArchivo(nombre, existente, false)) {
        throw std::runtime_error("ya existe un archivo llamado " + nombre);
    }

    std::string id = armarIdBodega(sb_.isla, sb_.servidor, sb_.siguienteBodega);
    uint32_t indice = dir_.indiceLibre();
    uint16_t bloque = escribirCadena(armarEncabezado(nombre, id));
    // si no se puede anotar en el directorio se devuelven los bloques que se habian pedido
    try {
        dir_.poner(indice, bloque);
    } catch (...) {
        liberarCadena(bloque);
        throw;
    }

    // el contador solo avanza si el archivo se creo, asi no se saltan ids
    sb_.siguienteBodega++;
    guardarSuperbloque();
    return id;
}

// libera la posicion del directorio y todos los bloques del archivo
void FileSystem::borrar(const std::string& nombre) {
    Acceso acceso(*this);
    Archivo a;
    if (!buscarArchivo(nombre, a, false)) throw std::runtime_error("no existe el archivo " + nombre);
    dir_.poner(a.indice, SIN_BLOQUE);     // primero el directorio, para no dejar un puntero a bloques libres
    liberarCadena(a.bloque);
}

// devuelve el contenido del archivo sin el encabezado
std::string FileSystem::leer(const std::string& nombre) {
    Acceso acceso(*this);
    Archivo a;
    if (!buscarArchivo(nombre, a, true)) throw std::runtime_error("no existe el archivo " + nombre);
    return a.cuerpo;
}

// reemplaza el contenido del archivo
void FileSystem::escribir(const std::string& nombre, const std::string& contenido) {
    Acceso acceso(*this);
    Archivo a;
    if (!buscarArchivo(nombre, a, false)) throw std::runtime_error("no existe el archivo " + nombre);
    reemplazar(a, contenido);
}

// agrega texto al final del archivo
void FileSystem::anexar(const std::string& nombre, const std::string& texto) {
    Acceso acceso(*this);
    Archivo a;
    if (!buscarArchivo(nombre, a, true)) throw std::runtime_error("no existe el archivo " + nombre);
    reemplazar(a, a.cuerpo + texto);
}

// los archivos del directorio, en el orden de sus posiciones
std::vector<EntradaDir> FileSystem::listar() {
    Acceso acceso(*this);
    return listarSinCandado();
}

// lo mismo, para quien ya tiene el candado tomado (la transaccion)
std::vector<EntradaDir> FileSystem::listarSinCandado() {
    std::vector<EntradaDir> archivos;
    for (auto& entrada : dir_.entradas()) {
        std::string nombre, id, resto;
        if (!partirEncabezado(leerCadena(entrada.second, true), nombre, id, resto)) continue;
        EntradaDir e{};
        std::strncpy(e.nombre, nombre.c_str(), sizeof(e.nombre) - 1);
        std::strncpy(e.id, id.c_str(), sizeof(e.id) - 1);
        e.indice = (uint16_t)entrada.first;
        e.bloque = entrada.second;
        archivos.push_back(e);
    }
    return archivos;
}

// id de la bodega guardado en el encabezado de su archivo
std::string FileSystem::idDe(const std::string& nombre) {
    Acceso acceso(*this);
    Archivo a;
    if (!buscarArchivo(nombre, a, false)) throw std::runtime_error("no existe el archivo " + nombre);
    return a.id;
}

// bytes de contenido del archivo, sin contar el encabezado
uint32_t FileSystem::tamano(const std::string& nombre) {
    Acceso acceso(*this);
    Archivo a;
    if (!buscarArchivo(nombre, a, true)) throw std::runtime_error("no existe el archivo " + nombre);
    return (uint32_t)a.cuerpo.size();
}

// bloques por los que pasa la cadena del archivo, en orden
std::vector<uint16_t> FileSystem::bloquesDeArchivo(const std::string& nombre) {
    Acceso acceso(*this);
    Archivo a;
    if (!buscarArchivo(nombre, a, false)) throw std::runtime_error("no existe el archivo " + nombre);
    return bloquesDeCadena(a.bloque);
}

// el bloque del directorio y los bloques de punteros que cuelgan de el
std::vector<uint16_t> FileSystem::bloquesDirectorio() {
    Acceso acceso(*this);
    return dir_.bloques();
}

// ---------------------------------------------------------------------------
// Transacciones: varias operaciones con un solo candado
// ---------------------------------------------------------------------------

void FileSystem::transaccion(const std::function<void(Transaccion&)>& operacion) {
    Acceso acceso(*this);
    Transaccion t(*this);
    operacion(t);
}

std::vector<std::string> FileSystem::Transaccion::nombres() {
    std::vector<std::string> nombres;
    for (auto& e : fs_.listarSinCandado()) nombres.push_back(std::string(e.nombre, strnlen(e.nombre, sizeof(e.nombre))));
    return nombres;
}

std::string FileSystem::Transaccion::id(const std::string& nombre) {
    Archivo a;
    if (!fs_.buscarArchivo(nombre, a, false)) throw std::runtime_error("no existe el archivo " + nombre);
    return a.id;
}

std::string FileSystem::Transaccion::leer(const std::string& nombre) {
    Archivo a;
    if (!fs_.buscarArchivo(nombre, a, true)) throw std::runtime_error("no existe el archivo " + nombre);
    return a.cuerpo;
}

void FileSystem::Transaccion::escribir(const std::string& nombre, const std::string& contenido) {
    Archivo a;
    if (!fs_.buscarArchivo(nombre, a, false)) throw std::runtime_error("no existe el archivo " + nombre);
    fs_.reemplazar(a, contenido);
}
