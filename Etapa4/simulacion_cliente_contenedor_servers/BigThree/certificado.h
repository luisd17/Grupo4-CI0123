#pragma once
#include <string>
#include <iostream>
#include <cstdlib>
#include <sys/stat.h>

//el certificado se crea manualmente si no esta no se puede atender por SSL
inline void exigirCertificado(const std::string& archivo) {
    struct stat buffer;
    if (stat(archivo.c_str(), &buffer) == 0) return;

    std::cerr << "No se encontro " << archivo << ". Crear con:\n"
                 "  mkdir -p certificados\n"
                 "  openssl req -x509 -newkey rsa:2048 -keyout certificados/key.pem -out certificados/cert.pem -days 365 -nodes "
                 "-subj \"/C=CR/O=UCR/CN=ci0123\"\n"
                 "  cat certificados/key.pem certificados/cert.pem > " << archivo << "\n";
    std::exit(1);
}
