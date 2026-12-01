/**
  *  Universidad de Costa Rica
  *  ECCI
  *  CI0123 Proyecto integrador de redes y sistemas operativos
  *  2026-ii
  *  Grupos: 2 y 5
  *
  ****** VSocket base class implementation
  *
  * (Fedora version)
  *
 **/

#include <sys/socket.h>
#include <netinet/in.h>		// sockaddr_in6, in6addr_any (IPv6)
#include <arpa/inet.h>		// ntohs, htons
#include <stdexcept>            // runtime_error
#include <cstring>		// memset
#include <netdb.h>		// getaddrinfo, freeaddrinfo
#include <unistd.h>		// close
#include <iostream>
#include <cerrno>		// errno, EAGAIN
#include <sys/time.h>		// timeval
/*
#include <cstddef>
#include <cstdio>

//#include <sys/types.h>
*/
#include "VSocket.h"


/**
  *  Class creator (constructor)
  *     use Unix socket system call
  *
  *  @param     char t: socket type to define
  *     's' for stream
  *     'd' for datagram
  *  @param     bool ipv6: if we need a IPv6 socket
  *
 **/
void VSocket::Init( char t, bool IPv6 ){
   //guardar en el objeto que type de socket es y si es IPv6
   this->IPv6 = IPv6;
   this->port = 0; //sin puerto asociado

   //dominio para socket ipv4 o ipv6
   int domain = this->IPv6 ? AF_INET6 : AF_INET;

   //tipo de socket : stream/datagram
   int type = ( 's' == t ) ? SOCK_STREAM : SOCK_DGRAM;

   //socket para crear el descriptor que el SO va a manejar como archivo
   int st = socket( domain, type, 0 );

   if ( -1 == st ) {
      throw std::runtime_error( "VSocket::Init, socket" );
   }

   this->sockId = st;

}

void VSocket::Init(int id) {
   this->sockId = id;
}



/**
  * Class destructor
  *
 **/
VSocket::~VSocket() {

   this->Close();

}


/**
  * Close method
  *    use Unix close system call (once opened a socket is managed like a file in Unix)
  *
 **/
void VSocket::Close(){

   if ( -1 == this->sockId ) return;
   int st = -1;

   st = close( this->sockId );
   this->sockId = -1;

   if ( -1 == st ) {
      throw std::runtime_error( "VSocket::Close()" );
   }


}

/**
  * TryToConnect method
  *   use "connect" Unix system call
  *
  * @param      char * host: host address in dot notation, example "10.84.166.62"
  * @param      int port: process address, example 80
  *
 **/
int VSocket::TryToConnect( const char * hostip, int port ) {

   int st;

   std::cerr << "Trying to connect to: " << hostip << " on port " << port << std::endl;

   if (IPv6) {
      //para IPv6
      struct sockaddr_in6  host6;
      struct sockaddr * ha;

      memset( &host6, 0, sizeof( host6 ) );
      host6.sin6_family = AF_INET6;
      st = inet_pton( AF_INET6, hostip, &host6.sin6_addr );
      if ( st <= 0 ) {	// 0 = direc. invalida, -1 = error en direc.
         throw std::runtime_error( "Socket::Connect( const char *, int ) [inet_pton]" );
      }
      host6.sin6_port = htons( port );
      ha = (struct sockaddr *) &host6;
      st = connect( this->sockId, ha, sizeof( host6 ) );
      if ( -1 == st ) {
         throw std::runtime_error( "Socket::Connect( const char *, int ) [connect]" );
      }

   } else {
      //para IPv4
      struct sockaddr_in  host4;
      memset( (char *) &host4, 0, sizeof( host4 ) );
      host4.sin_family = AF_INET;
      st = inet_pton( AF_INET, hostip, &host4.sin_addr );
      if ( st <= 0 ) {
         throw std::runtime_error( "VSocket::DoConnect, inet_pton" );
      }
      host4.sin_port = htons( port );
      st = connect( this->sockId, (sockaddr *) &host4, sizeof( host4 ) );
      if ( -1 == st ) {
         throw std::runtime_error( "VSocket::DoConnect, connect" );
      }
   }

   return 0;
}


/**
  * TryToConnect method
  *   use "connect" Unix system call
  *
  * @param      char * host: host address in dns notation, example "os.ecci.ucr.ac.cr"
  * @param      char * service: process address, example "http"
  *
 **/
int VSocket::TryToConnect( const char *host, const char *service ) {
   int st;

   struct addrinfo hints, * result;

   //le dice a getaddrinfo que adress type busca
   memset( &hints, 0, sizeof( hints ) );
   hints.ai_family = this->IPv6 ? AF_INET6 : AF_INET;
   hints.ai_socktype = ( 's' == this->type ) ? SOCK_STREAM : SOCK_DGRAM;

   //getaddrinfo para resolver host name y el servicio
   //en una direccion usable
   st = getaddrinfo( host, service, &hints, &result );
   if ( 0 != st ) {
      throw std::runtime_error( "VSocket::TryToConnect, getaddrinfo" );
   }

   //connect usando la direccion que nos devolvio getaddrinfo
   st = connect( this->sockId, result->ai_addr, result->ai_addrlen );

   //freeaddrinfo para liberar la memoria que reservo getaddrinfo
   freeaddrinfo( result );

   if ( -1 == st ) {
      throw std::runtime_error( "VSocket::TryToConnect, connect" );
   }  
   
   return st;

}


/**
  * Bind method
  *    use "bind" Unix system call (man 3 bind) (server mode)
  *
  * @param      int port: bind a unamed socket to a port defined in sockaddr structure
  *
  *  Links the calling process to a service at port
  *
 **/
int VSocket::Bind( int port, const char * ip ) {
   this->port = port;

   // Permite reusar el puerto de inmediato al reiniciar el servidor,
   // sin esperar a que termine el estado TIME_WAIT de la conexion anterior.
   int reuse = 1;
   setsockopt( this->sockId, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof( reuse ) );

   if ( this->IPv6 ) {
      struct sockaddr_in6 host6;
      memset( &host6, 0, sizeof( host6 ) );
      host6.sin6_family = AF_INET6;
      host6.sin6_addr = in6addr_any;      // equivalente a INADDR_ANY pero IPv6
      if ( ip != nullptr && inet_pton( AF_INET6, ip, &host6.sin6_addr ) != 1 ) {
         throw std::runtime_error( "VSocket::Bind (IPv6), ip invalida" );
      }
      host6.sin6_port = htons( port );

      if ( -1 == bind( this->sockId, (struct sockaddr *) &host6, sizeof( host6 ) ) ) {
         throw std::runtime_error( "VSocket::Bind (IPv6)" );
      }
      return 0;
   }

   struct sockaddr_in host4; //crear estructura sockaddr_in para IPv4
   host4.sin_family = AF_INET; //dominio de direcciones
   host4.sin_addr.s_addr = htonl( INADDR_ANY ); //htonl turns el valor al orden de bytes de red
   //si se paso una ip, solo se escucha por esa interfaz (ej. la red publica 10.1.35.x)
   if ( ip != nullptr && inet_pton( AF_INET, ip, &host4.sin_addr ) != 1 ) {
      throw std::runtime_error( "VSocket::Bind, ip invalida" );
   }
   host4.sin_port = htons(port); //establecer # de puerto y convertirlo a orden de bytes de red

   memset(host4.sin_zero, '\0', sizeof (host4.sin_zero)); //rellenar con ceros 

   // size-host4 le dice a bind el size del address structure
   if ( -1 == bind(this->sockId, (struct sockaddr *) &host4, sizeof( host4 ) ) ) {
      //if bind returns -1 = error
      throw std::runtime_error( "VSocket::Bind" );
   }

   return 0;
}

/**
  * MarkPassive method
  *    use "listen" Unix system call (man listen) (server mode)
  *
  * @param      int backlog: defines the maximum length to which the queue of pending connections for this socket may grow
  *
  *  Establish socket queue length
  *
 **/
int VSocket::MarkPassive( int backlog ) {
   return listen(sockId, backlog);
}


/**
  * WaitForConnection method
  *    use "accept" Unix system call (man 3 accept) (server mode)
  *
  *
  *  Waits for a peer connections, return a sockfd of the connecting peer
  *
 **/
int VSocket::WaitForConnection( void ) {

   struct sockaddr_storage clientAddr;
   socklen_t clientLen = sizeof(clientAddr);

   return accept(sockId, (struct sockaddr*)&clientAddr, &clientLen);


}


/**
  * Shutdown method
  *    use "shutdown" Unix system call (man 3 shutdown) (server mode)
  *
  *
  *  cause all or part of a full-duplex connection on the socket associated with the file descriptor socket to be shut down
  *
 **/
int VSocket::Shutdown( int mode ) {
   return shutdown(sockId, mode);
}

/**
  *  sendTo method
  *
  *  @param	const void * buffer: data to send
  *  @param	size_t size data size to send
  *  @param	void * addr address to send data
  *
  *  Send data to another network point (addr) without connection (Datagram)
  *
 **/
size_t VSocket::sendTo( const void * buffer, size_t size, void * addr ) {
   struct sockaddr_in *dest = (struct sockaddr_in *)addr; //turn addr generico a sockaddr_in para IPv4
   socklen_t dest_len = sizeof(struct sockaddr_in); //get struct size 

   ssize_t sent_bytes = sendto(this->sockId, buffer, size, 0, (struct sockaddr*)dest, dest_len);
   if (sent_bytes == -1) { //if sendto returns -1 = error
      perror("sendTo error");
      throw std::runtime_error("VSocket::sendTo");
   }

   return static_cast<size_t>(sent_bytes); //turn y return el # de bytes enviados

}


/**
  *  recvFrom method
  *
  *  @param	const void * buffer: data to send
  *  @param	size_t size data size to send
  *  @param	void * addr address to receive from data
  *
  *  @return	size_t bytes received
  *
  *  Receive data from another network point (addr) without connection (Datagram)
  *
 **/
size_t VSocket::recvFrom( void * buffer, size_t size, void * addr ) {
   struct sockaddr_in *source = (struct sockaddr_in *)addr; //turn addr generico a sockaddr_in para IPv4
   socklen_t len = sizeof(struct sockaddr_in); //get struct size
   //recvfrom recibe datos de un socket 
   ssize_t received_bytes = recvfrom(this->sockId, buffer, size, 0, (struct sockaddr*)source, &len);
   //si hay timeout y se vence, no es error se devuelve 0
   if (received_bytes == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return 0;
   }
   if (received_bytes == -1) { //if recvfrom returns -1 = error
      perror("RecvFrom error");
      throw std::runtime_error("VSocket::recvFrom"); 
   }

   return static_cast<size_t>(received_bytes); //turn y return el # de bytes enviados

}


/**
  *  HabilitarBroadcast method
  *
  *  Permite que este socket UDP mande datagramas a una direccion broadcast sin este sendto da permission denied
  *
 **/
int VSocket::HabilitarBroadcast() {
   int activar = 1;
   if ( -1 == setsockopt( this->sockId, SOL_SOCKET, SO_BROADCAST, &activar, sizeof( activar ) ) ) {
      throw std::runtime_error( "VSocket::HabilitarBroadcast" );
   }
   return 0;
}


/**
  *  TiempoEspera method
  *
  *  @param	int segundos: tiempo maximo que recvFrom espera un datagrama
  *
  *  Si se vence, recvFrom devuelve 0 
  *
 **/
int VSocket::TiempoEspera( int segundos ) {
   struct timeval tv;
   tv.tv_sec = segundos;
   tv.tv_usec = 0;
   if ( -1 == setsockopt( this->sockId, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof( tv ) ) ) {
      throw std::runtime_error( "VSocket::TiempoEspera" );
   }
   //en TCP tambien limita el connect y los write, para no quedar colgado con una isla caida
   setsockopt( this->sockId, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof( tv ) );
   return 0;
}


/**
  *  ArmarDireccion method
  *
  *  @param	const char * ip: direccion en notacion de puntos
  *  @param	int puerto
  *  @param	void * addr: sockaddr_in donde se deja la direccion, para usar en sendTo
  *
 **/
void VSocket::ArmarDireccion( const char * ip, int puerto, void * addr ) {
   struct sockaddr_in * dest = (struct sockaddr_in *) addr;
   memset( dest, 0, sizeof( struct sockaddr_in ) );
   dest->sin_family = AF_INET;
   dest->sin_port = htons( puerto );
   if ( inet_pton( AF_INET, ip, &dest->sin_addr ) != 1 ) {
      throw std::runtime_error( "VSocket::ArmarDireccion, ip invalida" );
   }
}


/**
  *  IpRemota method
  *
  *  Devuelve la ip del otro extremo de la conexion, vacio si no se pudo saber
  *
 **/
std::string VSocket::IpRemota() {
   struct sockaddr_storage addr;
   socklen_t len = sizeof( addr );
   if ( getpeername( this->sockId, (struct sockaddr *) &addr, &len ) == -1 ) {
      return "";
   }
   char ip[INET6_ADDRSTRLEN];
   if ( addr.ss_family == AF_INET ) {
      inet_ntop( AF_INET, &((struct sockaddr_in *) &addr)->sin_addr, ip, sizeof( ip ) );
   } else {
      inet_ntop( AF_INET6, &((struct sockaddr_in6 *) &addr)->sin6_addr, ip, sizeof( ip ) );
   }
   return ip;
}