#ifndef TABLARUTAS_H
#define TABLARUTAS_H

#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <ctime>

//servidor que se registro (70)
struct ServidorRegistrado {
    std::string id; //SERV_NN
    std::string nombre;
    std::string ip;
    int puerto;
    std::vector<std::string> categorias; //lo que publico en su ultimo registro
    bool activo;//false si fallo al consultarlo y no se ha registrado de nuevo
    time_t ultimoRegistro;
    std::string estado; //activo, sin-respuesta o vencido (se calcula al consultar)
};

//fila de la tabla de rutas: que servidor atiende cada categoria
struct Ruta {
    std::string categoria;
    std::string servidor;
    std::string direccion; //ip:puerto
    std::string estado;
};

//servidores registrados, tabla de rutas y en que servidor se vio cada producto
//todo ordenado por SERV_NN, lo usan varios hilos por eso va con mutex_
class TablaRutas {
public:
    //segundos sin registrarse para quedar vencido y fuera de las rutas
    explicit TablaRutas(int segundosVigencia = 30);

    //agrega o reemplaza el servidor, true si es nuevo
    //cambio queda en true si es nuevo o cambio algo 
    bool registrar(const std::string& id, const std::string& nombre, const std::string& ip, int puerto,
                   const std::vector<std::string>& categorias, bool& cambio);

    //el servidor avisa que se cierra (72)
    bool quitar(const std::string& id);

    //fallo al consultarlo, queda fuera de las rutas hasta que se registre otra vez
    void deshabilitar(const std::string& id);

    bool buscar(const std::string& id, ServidorRegistrado& resultado);

    std::vector<ServidorRegistrado> servidores();
    std::vector<ServidorRegistrado> activos();

    //servidores activos que publicaron la categoria (sin importar mayusculas)
    std::vector<ServidorRegistrado> servidoresDe(const std::string& categoria);

    std::vector<Ruta> rutas();

    //servidor donde se vio un producto en un 22 
    void recordarProducto(const std::string& producto, const std::string& servidor);
    std::string servidorDeProducto(const std::string& producto);

private:
    std::mutex mutex_;
    int segundosVigencia_;
    std::vector<ServidorRegistrado> servidores_; //ordenados por SERV_NN
    std::map<std::string, std::string> productos_; //producto en minusculas -> SERV_NN

    std::string estado(const ServidorRegistrado& s);
};

#endif
