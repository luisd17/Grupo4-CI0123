// uso: ./analizar_bitacora [bitacora.log]

#include <iostream>
#include "bitacora.h"

int main(int argc, char** argv) {
    std::string archivo = (argc >= 2) ? argv[1] : "datos/bitacora.log";
    ResumenBitacora r = analizarBitacora(archivo);

    if (r.total == 0) {
        std::cout << "No hay eventos en " << archivo << " (esta vacio o no existe)" << std::endl;
        return 1;
    }
    std::cout << "--- Resumen de " << archivo << " ---\n"
              << "  eventos: " << r.total << " (de " << r.primero << " a " << r.ultimo << ")\n"
              << "  por tipo:\n";
    for (auto& t : r.porTipo) std::cout << "    " << t.first << ": " << t.second << "\n";
    std::cout << "  uso de cada servidor de productos:\n";
    if (r.usoServidores.empty()) std::cout << "    (ninguno todavia)\n";
    for (auto& u : r.usoServidores)
        std::cout << "    " << u.servidor << ": " << u.rutas << " busqueda(s), " << u.unidades << " unidad(es) reservada(s)\n";
    return 0;
}
