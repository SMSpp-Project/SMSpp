/*--------------------------------------------------------------------------*/
/*----------------------- File SMSppRunner-posix.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSppRunner under POSIX, by posix_spawn(), poll() and
 * waitid() [see SMSppRunner.h].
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

#include "details/SMSppRunner.h"
#include "details/SMSppRunnerClose.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <sstream>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

namespace fs = std::filesystem;

/// the environment of the program, which POSIX declares in no header
extern "C" char ** environ;

/*--------------------------------------------------------------------------*/
/*----------------------------- LOCAL TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace
{

using clock_type = std::chrono::steady_clock;

/// the period of the checks of the command
constexpr auto tick = std::chrono::milliseconds( 10 );

/// the type of pipe2()
using pipe2_type = int ( * )( int * , int );

/*--------------------------------------------------------------------------*/
/// a descriptor, closed at the end
struct Fd {
 int fd = -1;
 Fd( void ) = default;
 explicit Fd( int f ) : fd( f ) {}
 Fd( const Fd & ) = delete;
 Fd & operator=( const Fd & ) = delete;
 ~Fd() { reset(); }
 void reset( int f = -1 ) {
  if( fd >= 0 )
   close( fd );
  fd = f;
  }
 };

/*--------------------------------------------------------------------------*/
/// the attributes and the file actions of posix_spawn(), destroyed at the
/// end
struct Spawn {
 posix_spawnattr_t attr;
 posix_spawn_file_actions_t actions;
 bool a = false , f = false;
 ~Spawn() {
  if( a )
   posix_spawnattr_destroy( & attr );
  if( f )
   posix_spawn_file_actions_destroy( & actions );
  }
 };

/*--------------------------------------------------------------------------*/
/// a pipe whose two ends carry FD_CLOEXEC: by pipe2(), where the C library
/// has it (found at run time), so that no command that another thread
/// starts meanwhile gets them, or else by pipe() and fcntl()
int cloexec_pipe( int fds[ 2 ] ) {
 if( const auto p2 = reinterpret_cast< pipe2_type >(
		       dlsym( RTLD_DEFAULT , "pipe2" ) ) )
  return( p2( fds , O_CLOEXEC ) == 0 ? 0 : errno );
 if( pipe( fds ) != 0 )
  return( errno );
 fcntl( fds[ 0 ] , F_SETFD , FD_CLOEXEC );
 fcntl( fds[ 1 ] , F_SETFD , FD_CLOEXEC );
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/// fd moved above 2 (with FD_CLOEXEC), the low copy closed, so that it
/// reaches 0, 1 or 2 of the command by a copy from another descriptor
int moved_up( int fd ) {
 if( fd > 2 )
  return( fd );
 const int up = fcntl( fd , F_DUPFD_CLOEXEC , 3 );
 close( fd );
 return( up );
 }

/*--------------------------------------------------------------------------*/
/// the text of an error of the system
std::string why( int err ) {
 return( std::strerror( err ) );
 }

/*--------------------------------------------------------------------------*/
/// the end of the command, and the status that waitpid() gives
void read_status( int st , SMSppRunner::Result & r ) {
 if( WIFEXITED( st ) ) {
  r.status = SMSppRunner::Status::exited;
  r.code = WEXITSTATUS( st );
  }
 else if( WIFSIGNALED( st ) ) {
  r.status = SMSppRunner::Status::signaled;
  r.code = WTERMSIG( st );
  }
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/
/*--------------------------- METHODS OF SMSppRunner -----------------------*/
/*--------------------------------------------------------------------------*/

std::vector< std::string > SMSppRunner::environment( void )
{
 std::vector< std::string > env;
 for( char ** e = environ ; e && * e ; ++e )
  env.emplace_back( * e );
 return( env );
 }

/*--------------------------------------------------------------------------*/

fs::path SMSppRunner::search_path( const std::string & name ,
				   const std::vector< std::string > & )
{
 const auto runnable = []( const fs::path & p ) {
  std::error_code ec;
  return( fs::is_regular_file( p , ec ) &&
	  ( access( p.c_str() , X_OK ) == 0 ) );
  };
 if( fs::path( name ).has_parent_path() )
  return( runnable( name ) ? fs::path( name ) : fs::path() );
 const char * path = std::getenv( "PATH" );
 if( ( ! path ) || name.empty() )
  return( fs::path() );
 std::stringstream ss( path );
 for( std::string d ; std::getline( ss , d , ':' ) ; ) {
  if( d.empty() || ( d.front() != '/' ) )
   continue;
  if( const auto p = fs::path( d ) / name ; runnable( p ) )
   return( p );
  }
 return( fs::path() );
 }

/*--------------------------------------------------------------------------*/

std::vector< std::string > SMSppRunner::path_extensions( void )
{
 return( std::vector< std::string >() );
 }

/*--------------------------------------------------------------------------*/

SMSppRunner::Result SMSppRunner::run( const fs::path & program ,
				      const std::vector< std::string > & args ,
				      const Options & options )
{
 Result r;
 const auto fail = [ & r ]( const std::string & what , int err ) {
  r.status = Status::not_started;
  r.error = what + ": " + why( err );
  return( r );
  };

 // the output, and the standard input from the null device
 int ends[ 2 ];
 if( const int err = cloexec_pipe( ends ) )
  return( fail( "pipe" , err ) );
 Fd rd( ends[ 0 ] ) , wr( moved_up( ends[ 1 ] ) );
 Fd nul( moved_up( open( "/dev/null" , O_RDONLY | O_CLOEXEC ) ) );
 if( ( rd.fd < 0 ) || ( wr.fd < 0 ) || ( nul.fd < 0 ) )
  return( fail( "/dev/null" , errno ) );

 // a group of its own, an empty mask, the default action on the signals
 // that a runtime ignores for itself and not for its children
 Spawn sp;
 if( const int err = posix_spawnattr_init( & sp.attr ) )
  return( fail( "posix_spawnattr_init" , err ) );
 sp.a = true;
 if( const int err = posix_spawn_file_actions_init( & sp.actions ) )
  return( fail( "posix_spawn_file_actions_init" , err ) );
 sp.f = true;
 sigset_t none , dfl;
 sigemptyset( & none );
 sigemptyset( & dfl );
 sigaddset( & dfl , SIGCHLD );
 sigaddset( & dfl , SIGPIPE );
 sigaddset( & dfl , SIGXFSZ );
 short flags = POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK |
               POSIX_SPAWN_SETSIGDEF;
 int err = posix_spawnattr_setpgroup( & sp.attr , 0 );
 if( ! err )
  err = posix_spawnattr_setsigmask( & sp.attr , & none );
 if( ! err )
  err = posix_spawnattr_setsigdefault( & sp.attr , & dfl );
 if( ! err )
  err = posix_spawn_file_actions_adddup2( & sp.actions , nul.fd , 0 );
 if( ! err )
  err = posix_spawn_file_actions_adddup2( & sp.actions , wr.fd , 1 );
 // the standard error: the output, or a copy of that of the program, by
 // which it reaches the command also where POSIX_SPAWN_CLOEXEC_DEFAULT
 // closes all that no action names (nothing if the program has none)
 Fd fd2( options.merge_error ? -1 : fcntl( 2 , F_DUPFD_CLOEXEC , 3 ) );
 const int to2 = options.merge_error ? wr.fd : fd2.fd;
 if( ( ! err ) && ( to2 >= 0 ) )
  err = posix_spawn_file_actions_adddup2( & sp.actions , to2 , 2 );
 // after the copies, which the closing of all the others would undo
 if( ! err )
  err = SMSpp_runner_close_others( flags , sp.actions ,
				   { wr.fd , nul.fd , to2 } );
 if( ! err )
  err = posix_spawnattr_setflags( & sp.attr , flags );
 if( err )
  return( fail( "posix_spawn" , err ) );

 // the arguments and the environment, as arrays of C strings
 const auto env = options.environment.empty() ? environment() :
                                                options.environment;
 std::vector< char * > argv , envp;
 for( const auto & a : args )
  argv.push_back( const_cast< char * >( a.c_str() ) );
 argv.push_back( nullptr );
 for( const auto & e : env )
  envp.push_back( const_cast< char * >( e.c_str() ) );
 envp.push_back( nullptr );

 pid_t pid = -1;
 err = posix_spawn( & pid , program.c_str() , & sp.actions , & sp.attr ,
		    argv.data() , envp.data() );
 if( err )
  return( fail( program.string() , err ) );
 if( options.started && ( ! options.started( long( pid ) ) ) ) {
  int st = 0;
  kill( -pid , SIGKILL );
  waitpid( pid , & st , 0 );
  r.status = Status::not_started;
  r.error = "refused by the caller once started";
  return( r );
  }
 wr.reset();
 nul.reset();
 fd2.reset();

 // the end of the runner only is non-blocking, never that of the command
 fcntl( rd.fd , F_SETFL , fcntl( rd.fd , F_GETFL ) | O_NONBLOCK );
 char buf[ 4096 ];
 const auto give = [ & ]( const char * b , std::size_t n ) {
  if( options.output && n )
   options.output( b , n );
  };

 const auto start = clock_type::now();
 bool readable = true;  // whether the pipe may still give something
 bool ended = false;   // whether the leader has ended
 bool reaped = false;  // whether its status has been read
 int st = 0;
 clock_type::time_point killed{};  // when SIGTERM has been sent, if it was
 bool hard = false;    // whether SIGKILL has been sent

 try {
  while( ! ended ) {
   pollfd p{ rd.fd , POLLIN , 0 };
   const int n = poll( & p , readable ? 1 : 0 , int( tick.count() ) );
   if( ( n > 0 ) && readable ) {
    const auto got = read( rd.fd , buf , sizeof( buf ) );
    if( got > 0 )
     give( buf , std::size_t( got ) );
    else if( ( got == 0 ) || ( ( got < 0 ) && ( errno != EAGAIN ) &&
			       ( errno != EINTR ) ) )
     readable = false;  // its writers have all closed it
    }

   // whether the leader has ended, leaving it a zombie, which keeps the
   // identifier of its group in use
   siginfo_t info;
   std::memset( & info , 0 , sizeof( info ) );
   if( waitid( P_PID , id_t( pid ) , & info ,
	       WEXITED | WNOHANG | WNOWAIT ) == 0 ) {
    if( info.si_pid == pid )
     ended = true;
    }
   else if( errno == ECHILD )  // reaped by someone else (SIGCHLD ignored)
    ended = reaped = true;

   if( ended )
    break;

   // the timeout, or a stop: SIGTERM to the group, SIGKILL after the grace
   const auto now = clock_type::now();
   if( killed == clock_type::time_point() ) {
    if( ( options.timeout.count() > 0 ) &&
	( now - start >= options.timeout ) )
     r.status = Status::timed_out;
    else if( options.stop && options.stop() )
     r.status = Status::stopped;
    if( r.status != Status::unknown ) {
     kill( -pid , SIGTERM );
     killed = now;
     }
    }
   else if( ( ! hard ) && ( now - killed >= options.grace ) ) {
    kill( -pid , SIGKILL );
    hard = true;
    }
   // after SIGKILL the leader is given 10 seconds to be seen ending
   else if( hard && ( now - killed >= options.grace +
		      std::chrono::seconds( 10 ) ) )
    break;
   }
  }
 catch( ... ) {
  kill( -pid , SIGKILL );
  waitpid( pid , & st , 0 );
  throw;
  }

 // the processes left in the group, which may hold the pipe
 kill( -pid , SIGKILL );
 if( ended && ( ! reaped ) && ( waitpid( pid , & st , 0 ) == pid ) &&
     ( r.status == Status::unknown ) )
  read_status( st , r );
 // still running 10 seconds after SIGKILL (e.g., in an uninterruptible
 // wait of the kernel): reaped if it has ended meanwhile, else left
 if( ! ended )
  waitpid( pid , & st , WNOHANG );

 // what the pipe still holds, for at most one second
 const auto drain = clock_type::now();
 while( readable &&
	( clock_type::now() - drain < std::chrono::seconds( 1 ) ) ) {
  const auto got = read( rd.fd , buf , sizeof( buf ) );
  if( got > 0 )
   give( buf , std::size_t( got ) );
  else if( ( got < 0 ) && ( errno == EINTR ) )
   continue;
  else
   break;
  }

 return( r );
 }

/*--------------------------------------------------------------------------*/
/*------------------- End File SMSppRunner-posix.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
