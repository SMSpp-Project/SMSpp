/** @file
 * Unit tests of SMSppRunner [see details/SMSppRunner.h], which runs this
 * same program as the command, with the first argument telling what the
 * command does:
 *
 * - "echo": writes "out" on the standard output and "err" on the standard
 *   error, and exits with 3, which the runner gives with both texts, or
 *   with the first only when the standard error is not merged;
 * - "env": writes the value of SMSpp_RUNNER_TEST, which only the
 *   environment given by the runner has;
 * - "input": writes how many bytes the standard input gives, none from the
 *   null device;
 * - "sleep": sleeps for 60 seconds, which the timeout of the runner, and
 *   its stop, end at once;
 * - "flood": writes without pause, which the runner reads while the
 *   timeout ends it.
 *
 * The function started gets the identifier of a command that exists, and
 * when it returns false the command is ended at once and is taken as not
 * started. A program that is not there is not started, and an exception
 * of the output function ends the command and goes through. search_path()
 * finds nothing for a name that is not in the PATH.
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

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using Runner = SMSppRunner;

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

/// what the command does, by its first argument

static int command( const std::string & what )
{
 if( what == "echo" ) {
  std::cout << "out" << std::flush;
  std::cerr << "err" << std::flush;
  return( 3 );
  }
 if( what == "env" ) {
  const char * v = std::getenv( "SMSpp_RUNNER_TEST" );
  std::cout << ( v ? v : "(none)" ) << std::flush;
  return( 0 );
  }
 if( what == "input" ) {
  std::size_t n = 0;
  while( std::getchar() != EOF )
   ++n;
  std::cout << n << std::flush;
  return( 0 );
  }
 if( what == "sleep" ) {
  std::this_thread::sleep_for( std::chrono::seconds( 60 ) );
  return( 0 );
  }
 if( what == "flood" ) {
  const std::string line( 1000 , 'x' );
  for( ; ; )
   std::cout << line << std::endl;
  }
 return( 2 );
 }

/*--------------------------------------------------------------------------*/
/// runs this program with what, and returns the result and its output

static Runner::Result run( const std::filesystem::path & self ,
			   const std::string & what , std::string & out ,
			   Runner::Options o = Runner::Options() )
{
 out.clear();
 o.output = [ & out ]( const char * b , std::size_t n ) {
  out.append( b , n );
  };
 return( Runner::run( self , { "runner" , what } , o ) );
 }

/*--------------------------------------------------------------------------*/
/*---------------------------------- MAIN ----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 if( argc > 1 )
  return( command( argv[ 1 ] ) );

 const auto self = std::filesystem::absolute( argv[ 0 ] );
 std::string out;
 using ms = std::chrono::milliseconds;

 // the exit code, and the two streams merged
 auto r = run( self , "echo" , out );
 assert( r.status == Runner::Status::exited );
 assert( r.code == 3 );
 assert( ! r.success() );
 assert( ( out == "outerr" ) || ( out == "errout" ) );

 // the standard error kept apart, as that of this program
 Runner::Options e;
 e.merge_error = false;
 r = run( self , "echo" , out , e );
 assert( ( r.status == Runner::Status::exited ) && ( r.code == 3 ) );
 assert( out == "out" );

 // the environment given, and only that
 Runner::Options o;
 o.environment = Runner::environment();
 o.environment.push_back( "SMSpp_RUNNER_TEST=given" );
 r = run( self , "env" , out , o );
 assert( r.success() && ( out == "given" ) );
 r = run( self , "env" , out );
 assert( r.success() && ( out == "(none)" ) );

 // the standard input is the null device
 r = run( self , "input" , out );
 assert( r.success() && ( out == "0" ) );

 // the timeout and the stop end a command at once
 auto t = std::chrono::steady_clock::now();
 o = Runner::Options();
 o.timeout = ms( 300 );
 o.grace = ms( 1000 );
 r = run( self , "sleep" , out , o );
 assert( r.status == Runner::Status::timed_out );
 assert( std::chrono::steady_clock::now() - t < std::chrono::seconds( 20 ) );

 t = std::chrono::steady_clock::now();
 o = Runner::Options();
 o.stop = [ t ]( void ) {
  return( std::chrono::steady_clock::now() - t > ms( 300 ) );
  };
 r = run( self , "sleep" , out , o );
 assert( r.status == Runner::Status::stopped );
 assert( std::chrono::steady_clock::now() - t < std::chrono::seconds( 20 ) );

 // the identifier of the command, once it exists, and a command refused
 // then, which ends at once
 long id = 0;
 o = Runner::Options();
 o.started = [ & id ]( long pid ) {
  id = pid;
  return( true );
  };
 r = run( self , "input" , out , o );
 assert( r.success() && ( id > 0 ) );
 t = std::chrono::steady_clock::now();
 o.started = []( long ) { return( false ); };
 r = run( self , "sleep" , out , o );
 assert( r.status == Runner::Status::not_started );
 assert( ! r.error.empty() );
 assert( std::chrono::steady_clock::now() - t < std::chrono::seconds( 20 ) );

 // a command that writes without pause is read, and ended
 o = Runner::Options();
 o.timeout = ms( 500 );
 r = run( self , "flood" , out , o );
 assert( r.status == Runner::Status::timed_out );
 assert( out.size() > 1000 );

 // a program that is not there
 r = Runner::run( self.parent_path() / "no-such-program" , { "x" } );
 assert( r.status == Runner::Status::not_started );
 assert( ! r.error.empty() );

 // an exception of the output goes through, the command ended
 o = Runner::Options();
 o.output = []( const char * , std::size_t ) {
  throw( std::runtime_error( "enough" ) );
  };
 bool thrown = false;
 try {
  Runner::run( self , { "runner" , "flood" } , o );
  }
 catch( const std::runtime_error & ) {
  thrown = true;
  }
 assert( thrown );

 // the PATH has no such name
 assert( Runner::search_path( "smspp-no-such-program-in-path" ).empty() );
 assert( Runner::search_path( "smspp-no-such-program-in-path" ,
			      Runner::path_extensions() ).empty() );

 std::cout << "Runner_test: OK" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*------------------------ End File tests_Runner.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
