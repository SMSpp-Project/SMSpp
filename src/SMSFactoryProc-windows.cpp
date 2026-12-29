/*--------------------------------------------------------------------------*/
/*--------------------- File SMSFactoryProc-windows.cpp --------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the functions of SMSFactoryProc.h by the API of
 * Windows.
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

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_host_id( void )
{
 char name[ MAX_COMPUTERNAME_LENGTH + 1 ] = {};
 DWORD size = sizeof( name );
 if( ! GetComputerNameA( name , & size ) )
  return( "-" );
 return( name );
 }

/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_boot_id( void )
{
 return( "-" );
 }

/*--------------------------------------------------------------------------*/

long SMSpp_di_unipi_it::SMSpp_process_id( void )
{
 return( long( GetCurrentProcessId() ) );
 }

/*--------------------------------------------------------------------------*/

std::string SMSpp_di_unipi_it::SMSpp_process_start( long pid )
{
 HANDLE h = OpenProcess( PROCESS_QUERY_LIMITED_INFORMATION , FALSE ,
			 DWORD( pid ) );
 if( ! h )
  return( GetLastError() == ERROR_INVALID_PARAMETER ? "" : "-" );
 FILETIME created , exited , kernel , user;
 const bool ok = GetProcessTimes( h , & created , & exited , & kernel ,
				  & user );
 DWORD code = 0;
 const bool alive = GetExitCodeProcess( h , & code ) &&
                    ( code == STILL_ACTIVE );
 CloseHandle( h );
 if( ! ok )
  return( "-" );
 if( ! alive )
  return( "" );
 const auto t = ( ULONGLONG( created.dwHighDateTime ) << 32 ) |
                created.dwLowDateTime;
 return( std::to_string( t ) );
 }

/*--------------------------------------------------------------------------*/

void SMSpp_di_unipi_it::SMSpp_kill_group( long )
{
 }

/*--------------------------------------------------------------------------*/
/*------------------- End File SMSFactoryProc-windows.cpp ------------------*/
/*--------------------------------------------------------------------------*/
