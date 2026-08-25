/**
  *   C++ class to encapsulate Unix message passing intrinsic structures and system calls
  *
  *   UCR-ECCI
  *
  *   CI0122 Sistemas Operativos 2026-ii
  *
  *   Class implementation
  *
 **/

#include <stdexcept>

#include "Buzon.h"


/**
  *  Class constructor
  *
 **/
Buzon::Buzon() {
   int st = -1;

   // Use msgget to create a new mailbox
   // st = msgget( KEY, IPC_CREAT | 0x0 );

   if ( -1 == st ) {
      throw std::runtime_error( "Buzon::Buzon( int )" );
   }

}


/**
  * Class destructor
  *
 **/
Buzon::~Buzon() {
   int st = -1;

   // Use msgctl to destroy mailbox

   if ( -1 == st ) {
      throw std::runtime_error( "Buzon::~Buzon( int )" );
   }

}


/**
  *  Send method
  *
  *  @param     const char * mensaje: arreglo de caracteres a enviar
  *
 **/
int Buzon::Enviar( const char * mensaje, long tipo ) {
   int st = -1;

   // Use msgsnd to send the message

   if ( -1 == st ) {
      throw std::runtime_error( "Buzon::Enviar( const char * )" );
   }

   return st;

}


/**
  *  Send method
  *
  *  @param     const void * mensaje: estructura con el mensaje a enviar
  *  @param	int cantidad: cantidad de bytes a enviar
  *
  *
 **/
int Buzon::Enviar( const void * mensaje, int cantidad, long tipo ) {
   int st = -1;

   // Use msgsnd to send the message

   if ( -1 == st ) {
      throw std::runtime_error( "Buzon::Enviar( const void *, int, long )" );
   }

   return st;

}


/**
  *  Receive method
  *
  *  @param     const void * mensaje: estructura con el mensaje a enviar
  *  @param	int cantidad: cantidad de bytes a enviar
  *
  *
 **/
int Buzon::Recibir( void * mensaje, int cantidad, long tipo ) {
   int st = -1;

   // Use msgrcv to send the message

   if ( -1 == st ) {
      throw std::runtime_error( "Buzon::Recibir( void *, int, long )" );
   }

   return st;

}

