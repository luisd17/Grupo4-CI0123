#include <sstream>
#include <algorithm>

#include "Bodega.h"
#include "Bitacora.h"

Bodega::Bodega( Buzon & buzon, int miId, const std::string & nombre,
                 std::vector<std::string> categorias, std::vector<Producto> productos )
    : buzon_( buzon ), miId_( miId ), nombre_( nombre ),
      categorias_( std::move( categorias ) ), productos_( std::move( productos ) ) {
}