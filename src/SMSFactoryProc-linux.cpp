/*--------------------------------------------------------------------------*/
/*---------------------- File SMSFactoryProc-linux.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the functions of SMSFactoryProc.h where the system
 * shows its processes by /proc, as Linux does.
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

#include "SMSFactoryProc.h"

#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fstream>
#include <iterator>
#include <sstream>

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_host_id( void )
{
 char name[ 256 ] = {};
 if( gethostname( name , sizeof( name ) - 1 ) != 0 )
  name[ 0 ] = 0;
 std::string id = name[ 0 ] ? name : "-";
 struct stat st;
 if( stat( "/proc/self/ns/pid" , & st ) == 0 )
  id += ":" + std::to_string( st.st_dev ) + ":" + std::to_string( st.st_ino );
 return( id );
 }

/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_boot_id( void )
{
 std::ifstream f( "/proc/sys/kernel/random/boot_id" );
 std::string id;
 if( ! ( f >> id ) )
  return( "-" );
 return( id );
 }

/*--------------------------------------------------------------------------*/

long SMSpp_di_unipi_it::SMSpp_process_id( void )
{
 return( long( getpid() ) );
 }

/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_process_start( long pid )
{
 // without the /proc of the program, nothing can be told
 if( access( "/proc/self/stat" , R_OK ) != 0 )
  return( "-" );
 std::ifstream f( "/proc/" + std::to_string( pid ) + "/stat" );
 const std::string text( ( std::istreambuf_iterator< char >( f ) ) ,
			 std::istreambuf_iterator< char >() );
 // the name of the program, in parentheses, may hold blanks and ')'
 const auto close = text.rfind( ')' );
 if( close == std::string::npos )
  return( "" );
 std::istringstream ss( text.substr( close + 1 ) );
 std::string field;
 // the fields from the 3rd (the state) on: the 22nd is the start time
 for( int i = 3 ; i <= 22 ; ++i )
  if( ! ( ss >> field ) )
   return( "" );
 return( field );
 }

/*--------------------------------------------------------------------------*/

void SMSpp_di_unipi_it::SMSpp_kill_group( long pgid )
{
 if( pgid > 1 )
  kill( pid_t( -pgid ) , SIGKILL );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File SMSFactoryProc-linux.cpp -------------------*/
/*--------------------------------------------------------------------------*/
