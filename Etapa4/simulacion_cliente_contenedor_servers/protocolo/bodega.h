#pragma once
#include <string>
#include <vector>
#include <mutex>

#include "FileSystem.h"
#include "Inventario.h"

//bodega es el servidor de productos y usa el protocolo y el sistema de archivos del grupo
//(FileSystem + Inventario, carpeta almacenamiento/).
//bodega traduce protocolo y hace llamadas a Inventario.
//el disco puede tener varias bodegas (archivos de texto) adentro, y las categorias
//de todas se publican juntas al arrancar
class Bodega {
public:
    explicit Bodega(const std::string& archivo);

    //procesa una linea de protocolo ya recibida completa
    std::string procesarMensaje(const std::string& lineaRecibida);

    //arma una pagina HTML legible con el catalogo completo
    std::string generarPaginaHTML();

    bool tieneCategoria(const std::string& categoria) const;
    const std::vector<std::string>& categorias() const { return categorias_; }

private:
    FileSystem fs_;
    Inventario inv_;
    std::vector<std::string> categorias_; //todas, de todas las bodegas, leidas al arrancar
    std::mutex mtx_;
    static constexpr const char* MI_ID = "SERV";
};
