/*--------------------------------------------------------------------------*/
/*---------------------- File SMSFactoryProc-macos.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the functions of SMSFactoryProc.h where the system
 * shows its processes by sysctl(), as macOS does.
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
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_host_id( void )
{
 char name[ 256 ] = {};
 if( gethostname( name , sizeof( name ) - 1 ) != 0 )
  name[ 0 ] = 0;
 return( name[ 0 ] ? name : "-" );
 }

/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_boot_id( void )
{
 char id[ 64 ] = {};
 std::size_t size = sizeof( id ) - 1;
 if( ( sysctlbyname( "kern.bootsessionuuid" , id , & size , nullptr , 0 )
       != 0 ) || ( ! id[ 0 ] ) )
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
 int mib[ 4 ] = { CTL_KERN , KERN_PROC , KERN_PROC_PID , int( pid ) };
 struct kinfo_proc info = {};
 std::size_t size = sizeof( info );
 if( sysctl( mib , 4 , & info , & size , nullptr , 0 ) != 0 )
  return( "-" );
 if( ( size == 0 ) || ( info.kp_proc.p_pid != pid ) )
  return( "" );
 const auto & t = info.kp_proc.p_starttime;
 return( std::to_string( t.tv_sec ) + "." + std::to_string( t.tv_usec ) );
 }

/*--------------------------------------------------------------------------*/

void SMSpp_di_unipi_it::SMSpp_kill_group( long pgid )
{
 if( pgid > 1 )
  kill( pid_t( -pgid ) , SIGKILL );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File SMSFactoryProc-macos.cpp -------------------*/
/*--------------------------------------------------------------------------*/
