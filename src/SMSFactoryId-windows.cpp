/*--------------------------------------------------------------------------*/
/*---------------------- File SMSFactoryId-windows.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSpp_build_id() where the executable files are PE
 * files, whose image in memory GetModuleHandleExW() tells [see
 * SMSFactoryId.h].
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

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>

#include <cstring>

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_build_id( const void * address )
{
 HMODULE module = nullptr;
 if( ! GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
			   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT ,
			   static_cast< LPCWSTR >( address ) , & module ) )
  return( "" );
 const auto base = reinterpret_cast< const unsigned char * >( module );

 IMAGE_DOS_HEADER dos;
 std::memcpy( & dos , base , sizeof( dos ) );
 if( dos.e_magic != IMAGE_DOS_SIGNATURE )
  return( "" );
 IMAGE_NT_HEADERS nt;
 std::memcpy( & nt , base + dos.e_lfanew , sizeof( nt ) );
 if( ( nt.Signature != IMAGE_NT_SIGNATURE ) ||
     ( nt.OptionalHeader.NumberOfRvaAndSizes <=
       IMAGE_DIRECTORY_ENTRY_DEBUG ) )
  return( "" );
 const auto & dir =
  nt.OptionalHeader.DataDirectory[ IMAGE_DIRECTORY_ENTRY_DEBUG ];

 // the record of CodeView 7.0: "RSDS", the GUID, the age, the PDB
 static const char hex[] = "0123456789abcdef";
 for( DWORD at = 0 ; at + sizeof( IMAGE_DEBUG_DIRECTORY ) <= dir.Size ;
      at += sizeof( IMAGE_DEBUG_DIRECTORY ) ) {
  IMAGE_DEBUG_DIRECTORY d;
  std::memcpy( & d , base + dir.VirtualAddress + at , sizeof( d ) );
  if( ( d.Type != IMAGE_DEBUG_TYPE_CODEVIEW ) || ( ! d.AddressOfRawData ) ||
      ( d.SizeOfData < 24 ) ||
      ( std::memcmp( base + d.AddressOfRawData , "RSDS" , 4 ) ) )
   continue;
  std::string id;
  for( DWORD i = 4 ; i < 24 ; ++i ) {
   const unsigned char c = base[ d.AddressOfRawData + i ];
   id += hex[ c >> 4 ];
   id += hex[ c & 15 ];
   }
  return( id );
  }
 return( "" );
 }

/*--------------------------------------------------------------------------*/
/*------------------- End File SMSFactoryId-windows.cpp --------------------*/
/*--------------------------------------------------------------------------*/
