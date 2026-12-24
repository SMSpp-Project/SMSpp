/*--------------------------------------------------------------------------*/
/*------------------------- File tests_ClassMap.cpp ------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * The probe of ClassMap.cmake: asks the factories for the class given, in
 * the way given, and prints on std::cout what they do, while
 * SMSpp_resolve_class() writes its line on std::cerr:
 *
 *     ClassMap_probe block|solver|has|twice|nc <class> [<file>]
 *
 * block and solver call Block::new_Block() and Solver::new_Solver(), and
 * print "thrown" if they throw std::invalid_argument; twice calls
 * Block::new_Block() two times; has prints what Solver::has_Solver()
 * returns; nc writes in <file> a group of type <class> and prints "null"
 * if Block::new_Block() gives nullptr for it.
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
#include "Solver.h"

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
 if( argc < 3 ) {
  std::cerr << "Usage: " << argv[ 0 ]
	    << " block|solver|has|twice|nc <class> [<file>]" << std::endl;
  return( 1 );
  }
 const std::string how = argv[ 1 ];
 const std::string name = argv[ 2 ];

 try {
  if( how == "has" )
   std::cout << ( Solver::has_Solver( name ) ? "true" : "false" )
	     << std::endl;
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
