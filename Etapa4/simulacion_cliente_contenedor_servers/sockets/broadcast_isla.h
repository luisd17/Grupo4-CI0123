#pragma once
#include <string>
#include <cstdlib>

inline bool broadcastPermitido(const std::string& ip) {
    if (ip == "255.255.255.255") return false;
    //solo para las pruebas en una sola compu: PREFIJO_BROADCAST=127. permite el broadcast de loopback
    const char* prueba = std::getenv("PREFIJO_BROADCAST");
    if (prueba && !*prueba) prueba = nullptr; //vacio = como si no estuviera
    std::string prefijo = prueba ? prueba : "172.16.123.";
    return ip.rfind(prefijo, 0) == 0; //tiene que empezar con 172.16.123.
}
