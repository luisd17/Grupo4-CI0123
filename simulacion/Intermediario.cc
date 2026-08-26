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

void Intermediario::manejarReCat( const std::string & categoria ) {
    if ( !validarCategoria( categoria ) ) {
        std::ostringstream err;
        err << "ERR_FORMAT RE_CAT categoria " << categoria;
        buzon_.Enviar( err.str().c_str(), canal( ID_INTERMEDIARIO, ID_CLIENTE ) );
        rotular( ID_INTERMEDIARIO, ID_CLIENTE, err.str(), "categoria no cumple regex" );
        return;
    }

    if ( categoriasAtendidas_.find( categoria ) == categoriasAtendidas_.end() ) {
        // Caso en donde la categoria no está en la bodega
        std::ostringstream vacio;
        vacio << "PROD_LIST_EMPT No hay productos disponibles en la categoria \"" << categoria << "\"";
        buzon_.Enviar( vacio.str().c_str(), canal( ID_INTERMEDIARIO, ID_CLIENTE ) );
        rotular( ID_INTERMEDIARIO, ID_CLIENTE, vacio.str(), "la bodega no atiende esa categoria" );
        return;
    }

    std::ostringstream fwd;
    fwd << "LIST_PROD " << categoria;
    buzon_.Enviar( fwd.str().c_str(), canal( ID_INTERMEDIARIO, idBodega_ ) );
    rotular( ID_INTERMEDIARIO, idBodega_, fwd.str(), "reenviando a " + nombreBodega_ );

    struct { long mtype; char texto[ TAM_MAX_MENSAJE ]; } resp;
    buzon_.Recibir( &resp, sizeof( resp.texto ), canal( idBodega_, ID_INTERMEDIARIO ) );
    std::string respuesta( resp.texto );

    if ( respuesta == "PROD_LIST 0" ) {
        std::ostringstream vacio;
        vacio << "PROD_LIST_EMPT No hay productos disponibles en la categoria \"" << categoria << "\"";
        buzon_.Enviar( vacio.str().c_str(), canal( ID_INTERMEDIARIO, ID_CLIENTE ) );
        rotular( ID_INTERMEDIARIO, ID_CLIENTE, vacio.str(), "categoria vacia" );
    } else {
        buzon_.Enviar( respuesta.c_str(), canal( ID_INTERMEDIARIO, ID_CLIENTE ) );
        rotular( ID_INTERMEDIARIO, ID_CLIENTE, respuesta, "listado reenviado al cliente" );
    }
}