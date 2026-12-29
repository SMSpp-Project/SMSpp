/*--------------------------------------------------------------------------*/
/*------------------------- File tests_ClassMap.cpp ------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * The probe of ClassMap.cmake: asks the factories for the class given, in
 * the way given, and prints on std::cout what they do, while
 * SMSpp_resolve_class() writes its line on std::cerr:
 *
 *     ClassMap_probe block|solver|has|twice|nc|latin1|first|owner
 *                    <class> [<file>]
 *
 * block and solver call Block::new_Block() and Solver::new_Solver(), and
 * print "thrown" if they throw std::invalid_argument; latin1 does what
 * block does under a Latin-1 locale, in which std::isalnum() calls letters
 * some bytes beyond 127, and prints "skipped" if there is none; twice calls
 * Block::new_Block() two times; has prints what Solver::has_Solver()
 * returns; nc writes in <file> a group of type <class> and prints "null"
 * if Block::new_Block() gives nullptr for it; first prints what
 * SMSpp_first_available() returns for the list <class> of names separated
 * by ',', with Solver::has_Solver(); owner prints what
 * SMSpp_path_owner_untrusted() says of the path <class>, or "trusted".
 * If the environment variable SMSpp_TEST_STOP_FILE names a file, the
 * resolver is asked to stop once that file exists [see
 * SMSpp_set_resolve_stop()].
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "Block.h"
#include "SMSFactoryDir.h"
#include "Solver.h"

#include <cctype>
#include <clocale>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

// whether the file of SMSpp_TEST_STOP_FILE exists, i.e., the resolver is
// asked to stop

static bool stop_file( void )
{
 const char * f = std::getenv( "SMSpp_TEST_STOP_FILE" );
 std::error_code ec;
 return( f && std::filesystem::exists( f , ec ) );
 }

/*--------------------------------------------------------------------------*/
// sets a Latin-1 locale (or the Windows-1252 one, where 0xE9 is the same
// letter), and returns whether there is one where std::isalnum() takes 0xE9

static bool set_latin1( void )
{
 for( const char * name : { "en_US.ISO-8859-1" , "en_US.ISO8859-1" ,
			    "en_US.iso88591" , "de_DE.ISO-8859-1" ,
			    "fr_FR.ISO-8859-1" , "it_IT.ISO-8859-1" ,
			    "en_US.ISO8859-15" , ".1252" } )
  if( std::setlocale( LC_CTYPE , name ) && std::isalnum( 0xE9 ) )
   return( true );

 std::setlocale( LC_CTYPE , "C" );
 return( false );
 }

/*--------------------------------------------------------------------------*/
/*---------------------------------- MAIN ----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 if( argc < 3 ) {
  std::cerr << "Usage: " << argv[ 0 ]
	    << " block|solver|has|twice|nc|latin1|first|owner <class> [<file>]"
	    << std::endl;
  return( 1 );
  }
 if( std::getenv( "SMSpp_TEST_STOP_FILE" ) )
  SMSpp_set_resolve_stop( stop_file );
 const std::string how = argv[ 1 ];
 const std::string name = argv[ 2 ];

 try {
  if( how == "has" )
   std::cout << ( Solver::has_Solver( name ) ? "true" : "false" )
	     << std::endl;
  else if( how == "first" ) {
   std::vector< std::string > names;
   std::stringstream ss( name );
   for( std::string n ; std::getline( ss , n , ',' ) ; )
    names.push_back( n );
   std::cout << SMSpp_first_available( names , Solver::has_Solver )
	     << std::endl;
   }
  else if( how == "owner" ) {
   const auto why = SMSpp_path_owner_untrusted( name );
   std::cout << ( why.empty() ? "trusted" : why ) << std::endl;
   }
  else if( how == "nc" ) {
   if( argc < 4 )
    return( 1 );
   {
    netCDF::NcFile f( argv[ 3 ] , netCDF::NcFile::replace ,
		      netCDF::NcFile::nc4 );
    f.addGroup( "Block_0" ).putAtt( "type" , name );
    }
   netCDF::NcFile f( argv[ 3 ] , netCDF::NcFile::read );
   std::cout << ( Block::new_Block( f.getGroup( "Block_0" ) ) ? "block"
		                                                  : "null" )
	     << std::endl;
   }
  else if( ( how == "latin1" ) && ( ! set_latin1() ) )
   std::cout << "skipped" << std::endl;
  else {
   for( int i = ( how == "twice" ) ? 2 : 1 ; i-- ; )
    try {
     if( how == "solver" )
      delete Solver::new_Solver( name );
     else
      delete Block::new_Block( name );
     std::cout << "made" << std::endl;
     }
    catch( const std::invalid_argument & ) {
     std::cout << "thrown" << std::endl;
     }
   }
  }
 catch( const std::exception & e ) {
  std::cout << "error " << e.what() << std::endl;
  }

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*---------------------- End File tests_ClassMap.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
