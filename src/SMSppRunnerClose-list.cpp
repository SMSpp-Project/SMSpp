/*--------------------------------------------------------------------------*/
/*--------------------- File SMSppRunnerClose-list.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSpp_runner_close_others() where posix_spawn() has not
 * the flag POSIX_SPAWN_CLOEXEC_DEFAULT: by the action of
 * posix_spawn_file_actions_addclosefrom_np(), where the C library has it,
 * or else by one action of close per descriptor [see SMSppRunnerClose.h].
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

#include "details/SMSppRunnerClose.h"

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/resource.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <string>

/*--------------------------------------------------------------------------*/
/*----------------------------- LOCAL TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace
{

/// the type of posix_spawn_file_actions_addclosefrom_np()
using closefrom_type = int ( * )( posix_spawn_file_actions_t * , int );

/// the highest descriptor tried by fcntl(), whatever the limit says (it
/// may be 2^20 or more in a container, or infinite)
constexpr long max_tried = 65536;

/// the descriptors above 2 that are open now, but the one of the listing,
/// from /proc/self/fd, or an empty vector and false if it cannot be read
bool listed( std::vector< int > & fds ) {
 DIR * d = opendir( "/proc/self/fd" );
 if( ! d )
  return( false );
 const int own = dirfd( d );
 while( const auto e = readdir( d ) ) {
  char * end = nullptr;
  errno = 0;
  const long fd = std::strtol( e->d_name , & end , 10 );
  if( ( end == e->d_name ) || * end || errno || ( fd <= 2 ) ||
      ( fd == own ) )
   continue;
  fds.push_back( static_cast< int >( fd ) );
  }
 closedir( d );
 return( true );
 }

/// the descriptors above 2 that are open now, as fcntl() finds them up to
/// the limit of the descriptors, at most max_tried
void probed( std::vector< int > & fds ) {
 struct rlimit rl;
 long top = max_tried;
 if( ( getrlimit( RLIMIT_NOFILE , & rl ) == 0 ) &&
     ( rl.rlim_cur != RLIM_INFINITY ) &&
     ( static_cast< long >( rl.rlim_cur ) < top ) )
  top = static_cast< long >( rl.rlim_cur );
 for( long fd = 3 ; fd < top ; ++fd )
  if( fcntl( static_cast< int >( fd ) , F_GETFD ) != -1 )
   fds.push_back( static_cast< int >( fd ) );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

int SMSpp_di_unipi_it::SMSpp_runner_close_others(
				  short & , posix_spawn_file_actions_t & actions ,
				  const std::vector< int > & sources )
{
 const char * env = std::getenv( "SMSpp_RUNNER_CLOSE" );
 const std::string test = env ? env : "";

 // the function of the C library, if it has it (glibc 2.34, FreeBSD,
 // Solaris), as it runs where the program runs
 if( ( test != "1" ) && ( test != "2" ) )
  if( const auto f = reinterpret_cast< closefrom_type >(
			 dlsym( RTLD_DEFAULT ,
				"posix_spawn_file_actions_addclosefrom_np" ) ) )
   return( f( & actions , 3 ) );

 std::vector< int > fds;
 if( ( test == "2" ) || ( ! listed( fds ) ) ) {
  fds.clear();
  probed( fds );
  }
 for( const int fd : fds )
  if( std::find( sources.begin() , sources.end() , fd ) == sources.end() )
   if( const int rc = posix_spawn_file_actions_addclose( & actions , fd ) )
    return( rc );
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*------------------ End File SMSppRunnerClose-list.cpp --------------------*/
/*--------------------------------------------------------------------------*/
