/*--------------------------------------------------------------------------*/
/*------------------------ File reflection-check.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * The reflection of C++26 (P2996) that ThinComputeInterface.h uses to read
 * the names of the algorithmic parameters off the enums that declare them:
 * a compiler that builds this file builds the core. CMakeLists.txt compiles
 * it before the library, and so does the CI of every compiler.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/

#include <cstddef>
#include <meta>
#include <string_view>

enum parameters { intFirst , intSecond , intLast };

/// the total length of the names of the enumerators of E
template< typename E >
consteval std::size_t names_length( void )
{
 std::size_t length = 0;
 template for( constexpr auto e :
               std::define_static_array( std::meta::enumerators_of( ^^E ) ) ) {
  constexpr std::string_view name = std::meta::identifier_of( e );
  length += name.size();
  }
 return( length );
 }

static_assert( names_length< parameters >() == 24 );

int main( void ) { return( 0 ); }

/*--------------------------------------------------------------------------*/
/*--------------------- End File reflection-check.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
