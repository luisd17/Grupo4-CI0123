#include <sstream>

#include "Intermediario.h"
#include "Bitacora.h"
#include "Validaciones.h"

Intermediario::Intermediario( Buzon & buzon ) : buzon_( buzon ), idBodega_( -1 ) {
}

// Recibe el HOLA de la bodega y aprende su id, nombre y categorías.

void Intermediario::registrarBodega() {
    struct { long mtype; char texto[ TAM_MAX_MENSAJE ]; } msg;
    buzon_.Recibir( &msg, sizeof( msg.texto ), CANAL_REGISTRO );
    std::string linea( msg.texto );

    std::istringstream iss( linea );
    std::string verbo, idBodegaTexto, categoriasTexto;
    iss >> verbo >> idBodegaTexto >> nombreBodega_ >> categoriasTexto;

    idBodega_ = std::stoi( idBodegaTexto );

    // Partir "cat1,cat2,cat3" por comas
    std::istringstream cats( categoriasTexto );
    std::string categoria;
    while ( std::getline( cats, categoria, ',' ) ) {
        categoriasAtendidas_.insert( categoria );
    }

    rotular( idBodega_, ID_INTERMEDIARIO, linea, "bodega registrada" );
}

// REQUEST_CATEGORIES (10): no lleva campos. Se le pide la lista a la
// bodega y se reenvia tal cual al cliente como CATEGORY_LIST (11).
void Intermediario::manejarRequestCategories() {
    std::string mensaje = armarMensaje( idTextoIntermediario(), idTextoBodega(), REQUEST_CATEGORIES );
    buzon_.Enviar( mensaje.c_str(), canal( ID_INTERMEDIARIO, idBodega_ ) );
    rotular( ID_INTERMEDIARIO, idBodega_, mensaje, "pidiendo categorias a " + nombreBodega_ );

    struct { long mtype; char texto[ TAM_MAX_MENSAJE ]; } resp;
    buzon_.Recibir( &resp, sizeof( resp.texto ), canal( idBodega_, ID_INTERMEDIARIO ) );
    std::string respuesta( resp.texto );
    MensajeProtocolo msgResp = parsearMensaje( respuesta );

    std::string salida = armarMensaje( idTextoIntermediario(), idTextoCliente(), CATEGORY_LIST, msgResp.campos );
    buzon_.Enviar( salida.c_str(), canal( ID_INTERMEDIARIO, ID_CLIENTE ) );
    rotular( ID_INTERMEDIARIO, ID_CLIENTE, salida, "categorias reenviadas al cliente" );
}

// REQUEST_PRODUCTS (20): un campo, la categoria.
void Intermediario::manejarRequestProducts( const std::string & categoria ) {
    if ( !validarCategoria( categoria ) ) {
        std::string err = armarMensaje( idTextoIntermediario(), idTextoCliente(), ERR_FORMAT,
                                         { std::to_string( REQUEST_PRODUCTS ), "categoria", categoria } );
        buzon_.Enviar( err.c_str(), canal( ID_INTERMEDIARIO, ID_CLIENTE ) );
        rotular( ID_INTERMEDIARIO, ID_CLIENTE, err, "categoria no cumple regex" );
        return;
    }

    if ( categoriasAtendidas_.find( categoria ) == categoriasAtendidas_.end() ) {
        // Ya sabemos (desde el registro) que ninguna bodega atiende esta
        // categoria; no hace falta ni preguntarle.
        std::ostringstream texto;
        texto << "No hay productos disponibles en la categoria \"" << categoria << "\"";
        std::string vacio = armarMensaje( idTextoIntermediario(), idTextoCliente(), PRODUCT_LIST_EMPTY, { texto.str() } );
        buzon_.Enviar( vacio.c_str(), canal( ID_INTERMEDIARIO, ID_CLIENTE ) );
        rotular( ID_INTERMEDIARIO, ID_CLIENTE, vacio, "la bodega no atiende esa categoria" );
        return;
    }

    std::string fwd = armarMensaje( idTextoIntermediario(), idTextoBodega(), REQUEST_PRODUCTS, { categoria } );
    buzon_.Enviar( fwd.c_str(), canal( ID_INTERMEDIARIO, idBodega_ ) );
    rotular( ID_INTERMEDIARIO, idBodega_, fwd, "reenviando a " + nombreBodega_ );

    struct { long mtype; char texto[ TAM_MAX_MENSAJE ]; } resp;
    buzon_.Recibir( &resp, sizeof( resp.texto ), canal( idBodega_, ID_INTERMEDIARIO ) );
    std::string respuesta( resp.texto );
    MensajeProtocolo msgResp = parsearMensaje( respuesta );

    bool vacio = msgResp.campos.empty() || msgResp.campos[ 0 ] == "0";
    if ( vacio ) {
        std::ostringstream texto;
        texto << "No hay productos disponibles en la categoria \"" << categoria << "\"";
        std::string salidaVacia = armarMensaje( idTextoIntermediario(), idTextoCliente(), PRODUCT_LIST_EMPTY, { texto.str() } );
        buzon_.Enviar( salidaVacia.c_str(), canal( ID_INTERMEDIARIO, ID_CLIENTE ) );
        rotular( ID_INTERMEDIARIO, ID_CLIENTE, salidaVacia, "categoria vacia" );
    } else {
        std::string salida = armarMensaje( idTextoIntermediario(), idTextoCliente(), PRODUCT_LIST, msgResp.campos );
        buzon_.Enviar( salida.c_str(), canal( ID_INTERMEDIARIO, ID_CLIENTE ) );
        rotular( ID_INTERMEDIARIO, ID_CLIENTE, salida, "listado reenviado al cliente" );
    }
}

void Intermediario::ejecutar() {
    registrarBodega();

    while ( true ) {
        struct { long mtype; char texto[ TAM_MAX_MENSAJE ]; } msg;

        try {
            buzon_.Recibir( &msg, sizeof( msg.texto ), canal( ID_CLIENTE, ID_INTERMEDIARIO ) );
        } catch ( const std::runtime_error & ) {
            return; // el buzon fue destruido: salida de respaldo
        }

        std::string linea( msg.texto );
        rotular( ID_CLIENTE, ID_INTERMEDIARIO, linea, "peticion recibida" );

        if ( linea == "EXIT" ) {
            rotular( ID_CLIENTE, ID_INTERMEDIARIO, linea, "orden de cierre recibida del cliente" );
            buzon_.Enviar( "EXIT", canal( ID_INTERMEDIARIO, idBodega_ ) );
            return;
        }

        MensajeProtocolo mensaje = parsearMensaje( linea );

        switch ( mensaje.tipoMensaje ) {
            case REQUEST_CATEGORIES:
                manejarRequestCategories();
                break;
            case REQUEST_PRODUCTS:
                if ( !mensaje.campos.empty() ) {
                    manejarRequestProducts( mensaje.campos[ 0 ] );
                }
                break;
            default:
                // Tipo desconocido o mensaje mal formado. ADD_TO_CART y
                // REQUEST_FACTURA se agregan cuando actualicemos Bodega.cc
                // para que soporte RESERVE_STOCK.
                rotular( ID_CLIENTE, ID_INTERMEDIARIO, linea, "tipo de mensaje no reconocido (todavia)" );
                break;
        }
    }
}