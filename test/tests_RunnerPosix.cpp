/** @file
 * Unit tests of SMSppRunner under POSIX [see details/SMSppRunner.h], which
 * runs this same program as the command, with the first argument telling
 * what the command does:
 *
 * - "fd <n>": exits with 0 if the descriptor <n> is not open, which the
 *   program has opened without FD_CLOEXEC, and the runner keeps out of the
 *   command (by whichever of its ways SMSpp_RUNNER_CLOSE chooses);
 * - "orphan": leaves a process in the background, in its group, that
 *   holds the output for 30 seconds, and exits: the runner returns when
 *   the command ends, killing that process;
 * - "abort": ends by SIGABRT, which the runner gives.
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

#include "details/SMSppRunner.h"

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using Runner = SMSppRunner;

/*--------------------------------------------------------------------------*/
/*---------------------------------- MAIN ----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 if( argc > 1 ) {
  const std::string what = argv[ 1 ];
  if( ( what == "fd" ) && ( argc > 2 ) )
   return( fcntl( std::atoi( argv[ 2 ] ) , F_GETFD ) == -1 ? 0 : 1 );
  if( what == "orphan" )
   return( std::system( "sleep 30 &" ) == 0 ? 0 : 1 );
  if( what == "abort" )
   std::abort();
  return( 2 );
  }

 const auto self = std::filesystem::absolute( argv[ 0 ] ).string();

 // a descriptor of the program, open in it, is not in the command
 const int fd = open( self.c_str() , O_RDONLY );
 assert( fd > 2 );
 auto r = Runner::run( self , { "runner" , "fd" , std::to_string( fd ) } );
 assert( r.success() );
 close( fd );

 // a process left behind in the group does not hold the runner
 const auto t = std::chrono::steady_clock::now();
 r = Runner::run( self , { "runner" , "orphan" } );
 assert( r.success() );
 assert( std::chrono::steady_clock::now() - t < std::chrono::seconds( 20 ) );

 // the signal that ends the command
 r = Runner::run( self , { "runner" , "abort" } );
 assert( ( r.status == Runner::Status::signaled ) && ( r.code == SIGABRT ) );

 // the PATH has sh
 assert( ! Runner::search_path( "sh" ).empty() );

 const char * how = std::getenv( "SMSpp_RUNNER_CLOSE" );
 std::cout << "RunnerPosix_test (SMSpp_RUNNER_CLOSE=" << ( how ? how : "" )
	   << "): OK" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- End File tests_RunnerPosix.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
