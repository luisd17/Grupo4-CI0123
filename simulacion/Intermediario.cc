#include <sstream>

#include "Intermediario.h"
#include "Bitacora.h"
#include "Validaciones.h"

Intermediario::Intermediario( Buzon & buzon ) : buzon_( buzon ), idBodega_( -1 ) {
}

// Recibe el HOLA de la bodega y aprende su id, nombre y categorías.
// Formato esperado: HOLA <id> <nombre> <cat1,cat2,...>
void Intermediario::registrarBodega() {
    struct { long mtype; char texto[ TAM_MAX_MENSAJE ]; } msg;
    buzon_.Recibir( &msg, sizeof( msg.texto ), CANAL_REGISTRO );
    std::string linea( msg.texto );

    std::istringstream iss( linea );
    std::string verbo, idTexto, categoriasTexto;
    iss >> verbo >> idTexto >> nombreBodega_ >> categoriasTexto;

    idBodega_ = std::stoi( idTexto );

    // Partir "cat1,cat2,cat3" por comas
    std::istringstream cats( categoriasTexto );
    std::string categoria;
    while ( std::getline( cats, categoria, ',' ) ) {
        categoriasAtendidas_.insert( categoria );
    }

    rotular( idBodega_, ID_INTERMEDIARIO, linea, "bodega registrada" );
}