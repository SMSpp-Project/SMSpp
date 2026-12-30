/*--------------------------------------------------------------------------*/
/*----------------------- File tests_PluginBuildDir.cpp --------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * The probe of PluginBuildDir.cmake: asks SMSpp_load_plugin() for the
 * class given, which a table names with a plugin that does not exist, and
 * prints "found" if the table is read (the plugin cannot be loaded), "none"
 * if no table names the class, "refused" if only tables that are not read
 * name it, e.g., in a directory that others may write in (and the error,
 * with the command that closes the directory, on the standard error), and
 * "loaded" if a plugin is loaded.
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

#include "SMSFactory.h"

#include <iostream>
#include <stdexcept>
#include <string>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*---------------------------------- MAIN ----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 if( argc < 2 ) {
  std::cerr << "Usage: " << argv[ 0 ] << " <class>" << std::endl;
  return( 1 );
  }

 try {
  std::cout << ( SMSpp_load_plugin( argv[ 1 ] ) ? "loaded" : "none" )
	    << std::endl;
  }
 catch( const std::runtime_error & e ) {
  const std::string what = e.what();
  if( what.find( "tables that are not read" ) != std::string::npos ) {
   std::cout << "refused" << std::endl;
   std::cerr << what << std::endl;
   }
  else
   std::cout << "found" << std::endl;
  }

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*------------------- End File tests_PluginBuildDir.cpp --------------------*/
/*--------------------------------------------------------------------------*/
