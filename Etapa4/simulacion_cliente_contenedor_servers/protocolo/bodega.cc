#include "bodega.h"
#include "protocolo.h"

#include <string>
#include <vector>
#include <sstream>
#include <iostream>
#include <cstring>
#include <cstdio>

Bodega::Bodega(const std::string& archivo) : fs_(archivo), inv_(fs_) {
    //las categorias de todas las bodegas del disco, sin repetir
    categorias_ = inv_.categorias();
}

bool Bodega::tieneCategoria(const std::string& categoria) const {
    for (auto& c : categorias_) if (c == categoria) return true;
    return false;
}

static std::string formatearPrecio(uint32_t centavos) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%.2f", centavos / 100.0);
    return buf;
}

//arma una pagina HTML con el catalogo
std::string Bodega::generarPaginaHTML() {
    std::lock_guard<std::mutex> lock(mtx_);

    std::ostringstream html;
    html << "<!DOCTYPE html>\n<html lang=\"es\">\n<head>\n"
         << "<meta charset=\"utf-8\">\n"
         << "<title>TicAmazon - Servidor de productos</title>\n"
         << "<style>\n"
         << "body{font-family:sans-serif;max-width:700px;margin:2rem auto;padding:0 1rem;color:#222}\n"
         << "h1{color:#b34700}\n"
         << "h2{border-bottom:2px solid #eee;padding-bottom:.3rem;margin-top:2rem}\n"
         << "table{width:100%;border-collapse:collapse;margin-top:.5rem}\n"
         << "th,td{text-align:left;padding:.4rem .6rem;border-bottom:1px solid #eee}\n"
         << "th{background:#f7f7f7}\n"
         << ".vacio{color:#888;font-style:italic}\n"
         << "footer{margin-top:2rem;color:#888;font-size:.85rem}\n"
         << "</style>\n</head>\n<body>\n"
         << "<h1>Servidor de productos &mdash; " << MI_ID << "</h1>\n"
         << "<p>Categorias que maneja esta bodega: ";
    for (size_t i = 0; i < categorias_.size(); ++i) {
        html << categorias_[i];
        if (i + 1 < categorias_.size()) html << ", ";
    }
    html << "</p>\n";

    for (auto& categoria : categorias_) {
        html << "<h2>" << categoria << "</h2>\n";
        auto productos = inv_.productos(categoria);
        if (productos.empty()) {
            html << "<p class=\"vacio\">(sin productos)</p>\n";
            continue;
        }
        html << "<table>\n<tr><th>Producto</th><th>Precio</th><th>Stock</th></tr>\n";
        for (auto& p : productos) {
            char precioBuf[16];
            snprintf(precioBuf, sizeof(precioBuf), "%.2f", p.precioCentavos / 100.0);
            html << "<tr><td>" << p.nombre << "</td><td>$" << precioBuf
                 << "</td><td>" << p.cantidad << "</td></tr>\n";
        }
        html << "</table>\n";
    }

    html << "<footer>Generado por " << MI_ID
         << " &mdash; Isla 4 :)</footer>\n</body>\n</html>\n";
    return html.str();
}

//procesa una linea de protocolo ya recibida completa
std::string Bodega::procesarMensaje(const std::string& lineaRecibida) {
    std::lock_guard<std::mutex> lock(mtx_);

    MensajeV2 msg = parsearMensaje(lineaRecibida);
    if (msg.tipo.empty()) return ""; // mensaje mal formado, no respondemos

    //10 - REQUEST_CATEGORIES (de todas las bodegas juntas)
    if (msg.tipo == "10") {
        std::ostringstream lista;
        for (size_t i = 0; i < categorias_.size(); ++i) {
            lista << categorias_[i];
            if (i + 1 < categorias_.size()) lista << ",";
        }
        return construirMensaje(MI_ID, msg.origen, "11", {lista.str()});
    }

    //20 - REQUEST_PRODUCTS
    if (msg.tipo == "20") {
        std::string categoria = msg.campos.empty() ? "" : msg.campos[0];
        if (!tieneCategoria(categoria)) return ""; //ninguna bodega maneja esa categoria

        auto productos = inv_.productos(categoria);
        std::ostringstream lista;
        for (size_t i = 0; i < productos.size(); ++i) {
            auto& p = productos[i];
            lista << p.nombre << "," << formatearPrecio(p.precioCentavos) << "," << p.cantidad;
            if (i + 1 < productos.size()) lista << ";";
        }
        return construirMensaje(MI_ID, msg.origen, "22",
                                 {std::to_string(productos.size()), lista.str()});
    }

    //50 - RESERVE_STOCK - responde con 51 y la cantidad que se pudo reservar
    //una cantidad negativa devuelve unidades al stock (reservas vencidas)
    if (msg.tipo == "50") {
        if (msg.campos.size() < 2) return "";
        std::string nombre = msg.campos[0];
        int cantidad;
        try { cantidad = std::stoi(msg.campos[1]); } catch (...) { return ""; }

        //ubicar el producto (y su precio) en cualquiera de las bodegas del disco
        double precio = 0;
        Producto p;
        bool existe = inv_.buscar(nombre, p);
        if (existe) precio = p.precioCentavos / 100.0;

        int cantidadReservada = 0;
        if (existe && cantidad < 0) {
            if (inv_.devolver(p.nombre, -cantidad)) cantidadReservada = cantidad;
        } else if (existe && cantidad > 0 && p.cantidad >= cantidad) {
            //se reserva todo o nada: si no alcanza el stock no se toca nada
            if (inv_.reservar(p.nombre, cantidad) == cantidad) cantidadReservada = cantidad;
        }

        char precioBuf[16];
        snprintf(precioBuf, sizeof(precioBuf), "%.2f", precio);
        return construirMensaje(MI_ID, msg.origen, "51",
                                 {nombre, precioBuf, std::to_string(cantidadReservada)});
    }
    return "";
}