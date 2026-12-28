/*--------------------------------------------------------------------------*/
/*----------------------- File SMSFactoryId-macos.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSpp_build_id() where the executable files are Mach-O
 * files, whose header in memory dladdr() tells [see SMSFactoryId.h].
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*---------------------------- IMPLEMENTATION ------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "SMSFactoryId.h"

#include <dlfcn.h>
#include <mach-o/loader.h>

#include <cstdint>
#include <cstring>

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_build_id( const void * address )
{
 Dl_info info;
 if( ( ! dladdr( address , & info ) ) || ( ! info.dli_fbase ) )
  return( "" );
 const auto base = static_cast< const unsigned char * >( info.dli_fbase );

 // the header of 64 bits, or of 32, followed by the load commands
 std::uint32_t magic;
 std::memcpy( & magic , base , sizeof( magic ) );
 std::size_t at;
 std::uint32_t ncmds;
 if( magic == MH_MAGIC_64 ) {
  mach_header_64 h;
  std::memcpy( & h , base , sizeof( h ) );
  at = sizeof( h );
  ncmds = h.ncmds;
  }
 else if( magic == MH_MAGIC ) {
  mach_header h;
  std::memcpy( & h , base , sizeof( h ) );
  at = sizeof( h );
  ncmds = h.ncmds;
  }
 else
  return( "" );

 static const char hex[] = "0123456789abcdef";
 for( std::uint32_t i = 0 ; i < ncmds ; ++i ) {
  load_command lc;
  std::memcpy( & lc , base + at , sizeof( lc ) );
  if( lc.cmd == LC_UUID ) {
   uuid_command u;
   std::memcpy( & u , base + at , sizeof( u ) );
   std::string id;
   for( const unsigned char c : u.uuid ) {
    id += hex[ c >> 4 ];
    id += hex[ c & 15 ];
    }
   return( id );
   }
  if( lc.cmdsize < sizeof( lc ) )
   break;
  at += lc.cmdsize;
  }
 return( "" );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File SMSFactoryId-macos.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
