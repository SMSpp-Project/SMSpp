/*--------------------------------------------------------------------------*/
/*------------------------ File SMSFactoryId-elf.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSpp_build_id() where the executable files are ELF
 * files, whose loaded segments the dynamic linker tells by
 * dl_iterate_phdr() [see SMSFactoryId.h].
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

#include <link.h>

#include <cstdint>
#include <cstring>

/*--------------------------------------------------------------------------*/
/*----------------------------- LOCAL TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace
{

/// the address looked for, and the identifier of the file that holds it
struct Search {
 std::uintptr_t address;
 std::string id;
 bool found = false;
 };

/// the type of the note of the GNU build-id, in elf.h of the C libraries
/// that have it (NT_GNU_BUILD_ID), and in none of the others
constexpr ElfW(Word) gnu_build_id = 3;

/// the identifier in the notes of the segment of n bytes at begin, if any,
/// each note being its header, its name and its descriptor, the two padded
/// to 4 bytes (as the GNU and LLVM linkers write them, also in ELF64)
std::string build_id_in( const unsigned char * begin , std::size_t n ) {
 static const char hex[] = "0123456789abcdef";
 std::size_t pos = 0;
 while( pos + sizeof( ElfW(Nhdr) ) <= n ) {
  ElfW(Nhdr) h;
  std::memcpy( & h , begin + pos , sizeof( h ) );
  pos += sizeof( h );
  const std::size_t name = ( h.n_namesz + 3 ) & ~std::size_t( 3 );
  const std::size_t desc = ( h.n_descsz + 3 ) & ~std::size_t( 3 );
  if( ( name > n - pos ) || ( desc > n - pos - name ) )
   break;
  if( ( h.n_type == gnu_build_id ) && ( h.n_namesz == 4 ) &&
      ( std::memcmp( begin + pos , "GNU" , 4 ) == 0 ) && h.n_descsz ) {
   std::string id;
   for( std::size_t i = 0 ; i < h.n_descsz ; ++i ) {
    const unsigned char c = begin[ pos + name + i ];
    id += hex[ c >> 4 ];
    id += hex[ c & 15 ];
    }
   return( id );
   }
  pos += name + desc;
  }
 return( "" );
 }

/// called by dl_iterate_phdr() for each loaded file: if a loaded segment
/// of the file holds the address, the identifier in its notes, and the
/// iteration stops
int look_at( struct dl_phdr_info * info , std::size_t , void * data ) {
 auto & s = * static_cast< Search * >( data );
 bool holds = false;
 for( ElfW(Half) i = 0 ; i < info->dlpi_phnum ; ++i ) {
  const auto & ph = info->dlpi_phdr[ i ];
  const std::uintptr_t start = info->dlpi_addr + ph.p_vaddr;
  if( ( ph.p_type == PT_LOAD ) && ( s.address >= start ) &&
      ( s.address - start < ph.p_memsz ) )
   holds = true;
  }
 if( ! holds )
  return( 0 );
 for( ElfW(Half) i = 0 ; i < info->dlpi_phnum ; ++i ) {
  const auto & ph = info->dlpi_phdr[ i ];
  if( ph.p_type != PT_NOTE )
   continue;
  s.id = build_id_in( reinterpret_cast< const unsigned char * >(
			info->dlpi_addr + ph.p_vaddr ) , ph.p_memsz );
  if( ! s.id.empty() )
   break;
  }
 s.found = true;
 return( 1 );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_build_id( const void * address )
{
 Search s;
 s.address = reinterpret_cast< std::uintptr_t >( address );
 dl_iterate_phdr( look_at , & s );
 return( s.id );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- End File SMSFactoryId-elf.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
