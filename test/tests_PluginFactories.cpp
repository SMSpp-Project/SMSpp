/*--------------------------------------------------------------------------*/
/*----------------------- File tests_PluginFactories.cpp -------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * The probe of PluginFactories.cmake: asks the factories of Configuration,
 * Solution, Change and State for the classes of the plugin of
 * tests_PluginFactories_plugin.cpp, which the probe is not linked to, and
 * prints a line for each: "made" if the factory constructs it, of the
 * class asked for, and is then among the names of the factory, "absent" if
 * the factory throws std::invalid_argument, "error" if the plugin cannot be
 * loaded (and the error on std::cerr). Before the first one, it prints
 * "clean" if no factory holds any of them.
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

#include "Change.h"
#include "Configuration.h"
#include "Solution.h"
#include "ThinComputeInterface.h"

#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

/// whether the factory of T holds the class name

template< class T >
static bool held( const std::string & name ) {
 const auto n = T::get_factory_names();
 return( std::find( n.begin() , n.end() , name ) != n.end() );
 }

/*--------------------------------------------------------------------------*/
/// prints what the factory of T does with the class name, made by make

template< class T , class Make >
static void probe( const std::string & name , Make make ) {
 try {
  std::unique_ptr< T > obj( make( name ) );
  const bool ok = obj && ( obj->classname() == name ) && held< T >( name );
  std::cout << name << ( ok ? " made" : " wrong" ) << std::endl;
  }
 catch( const std::invalid_argument & ) {
  std::cout << name << " absent" << std::endl;
  }
 catch( const std::runtime_error & e ) {
  std::cout << name << " error" << std::endl;
  std::cerr << e.what() << std::endl;
  }
 }

/*--------------------------------------------------------------------------*/
/*---------------------------------- MAIN ----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( void )
{
 if( ! ( held< Configuration >( "SMSppPluginTestConfiguration" ) ||
	 held< Solution >( "SMSppPluginTestSolution" ) ||
	 held< Change >( "SMSppPluginTestChange" ) ||
	 held< State >( "SMSppPluginTestState" ) ) )
  std::cout << "clean" << std::endl;

 probe< Configuration >( "SMSppPluginTestConfiguration" ,
			 []( const std::string & n ) {
			  return( Configuration::new_Configuration( n ) ); } );
 probe< Solution >( "SMSppPluginTestSolution" ,
		    []( const std::string & n ) {
		     return( Solution::new_Solution( n ) ); } );
 probe< Change >( "SMSppPluginTestChange" ,
		  []( const std::string & n ) {
		   return( Change::new_Change( n ) ); } );
 probe< State >( "SMSppPluginTestState" ,
		 []( const std::string & n ) {
		  return( State::new_State( n ) ); } );

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File tests_PluginFactories.cpp ------------------*/
/*--------------------------------------------------------------------------*/
