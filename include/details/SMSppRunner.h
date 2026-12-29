/*--------------------------------------------------------------------------*/
/*-------------------------- File SMSppRunner.h ----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file of SMSppRunner, which runs an external command and waits for
 * it with a timeout: with no shell, the arguments as a vector and an
 * explicit environment, the standard input from the null device and the
 * standard output and error (or the output only, if asked) given to the
 * caller as they come, in a group of processes of its own (a Job Object
 * on Windows), so that at the timeout, or when the caller asks it to stop,
 * the command is ended with all the processes it has started. It is an
 * interface of the core for the classes that run a program (e.g., a
 * solver given as an executable), not one of the modeling, hence its
 * directory.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*------------------------------ DEFINITIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __SMSppRunner
 #define __SMSppRunner
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*-------------------------------- INCLUDES --------------------------------*/
/*--------------------------------------------------------------------------*/

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

/*--------------------------------------------------------------------------*/
/*------------------------------ NAMESPACE ---------------------------------*/
/*--------------------------------------------------------------------------*/

namespace SMSpp_di_unipi_it
{

/*--------------------------------------------------------------------------*/
/*-------------------------- CLASS SMSppRunner -----------------------------*/
/*--------------------------------------------------------------------------*/
/// runs an external command, with a timeout
/** SMSppRunner::run() starts the executable program, given by its path,
 * with the arguments args (the first of which is argv[ 0 ] of the
 * command, usually the name of the program) and the environment of the
 * Options, and returns when the command has ended, or has been ended.
 *
 * Under POSIX the command is started by posix_spawn(), which copies no
 * memory of the program (with glibc 2.24 or later, musl and macOS), in a
 * group of processes of its own, with an empty mask of the signals and the
 * default action on SIGCHLD, SIGPIPE and SIGXFSZ (as on every signal that
 * the program handles), while a signal that the program ignores stays
 * ignored; no descriptor of the program but the three standard ones
 * reaches it (by POSIX_SPAWN_CLOEXEC_DEFAULT on macOS, by
 * posix_spawn_file_actions_addclosefrom_np() where the C library has it,
 * else by closing those that are open when the command starts, so that a
 * descriptor that another thread opens without O_CLOEXEC meanwhile may
 * reach it). Its output is read by poll() every 10 ms, and at each wake-up
 * waitid() tells whether the command has ended; hence no handler of
 * SIGCHLD is installed and no disposition of a signal is changed. The
 * command ends when its first process (the leader) does: the processes it
 * has left in its group are then killed, and the output that is left is
 * read, for at most one second. At the timeout, or when the stop function
 * returns true, the group gets SIGTERM, and SIGKILL after the grace. A
 * process that leaves the group (by setsid() or setpgid()) is not reached.
 *
 * On Windows the command is started by CreateProcessW(), suspended, put in
 * a Job Object that kills its processes when it is closed and resumed; it
 * inherits only the handles of its standard streams. Its output is read by
 * a thread, and given to the caller by the thread of run(). The job is
 * ended when the leader ends, at the timeout and at the stop, with no
 * grace. A program ending in .bat or .cmd is refused, since
 * CreateProcessW() runs it by cmd.exe, whose parsing of the command line
 * differs from the quoting of the arguments.
 *
 * Strings are bytes under POSIX, and UTF-8 on Windows. */

class SMSppRunner {

/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

/*--------------------------------------------------------------------------*/
/*---------------------------- PUBLIC TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/

 /// how a command has ended
 enum class Status {
  exited ,       ///< by itself, with the exit code in Result::code
  signaled ,     ///< by the signal in Result::code (POSIX only)
  timed_out ,    ///< ended at the timeout
  stopped ,      ///< ended since the stop function has returned true
  not_started ,  ///< not started, or refused by Options::started, the
                 ///< reason in Result::error
  unknown        ///< ended, but its status could not be read
  };

 /// what run() returns
 struct Result {
  Status status = Status::unknown;  ///< how the command has ended
  int code = -1;                    ///< its exit code, or its signal
  std::string error;                ///< why it has not started
  /// whether the command has ended by itself with exit code 0
  bool success( void ) const {
   return( ( status == Status::exited ) && ( code == 0 ) );
   }
  };

 /// how run() runs a command
 struct Options {
  /// the environment of the command, each item NAME=VALUE; the one of the
  /// program, by environment(), if empty
  std::vector< std::string > environment;
  /// after which the command is ended; none if zero
  std::chrono::milliseconds timeout = std::chrono::milliseconds( 0 );
  /// between SIGTERM and SIGKILL at the timeout or at a stop (POSIX only)
  std::chrono::milliseconds grace = std::chrono::milliseconds( 5000 );
  /// whether the standard error of the command goes into its output, as
  /// its standard output does, or else is that of the program (e.g., when
  /// the output is parsed, and the warnings of the command must stay out)
  bool merge_error = true;
  /// called with each piece of the output of the command, as it comes
  std::function< void( const char * , std::size_t ) > output;
  /// called every 10 ms while the command runs: true ends it
  std::function< bool( void ) > stop;
  /// called once the command exists, before it is waited for, with the
  /// identifier of its leader (under POSIX also that of its group), in
  /// the thread of run(), e.g., to record it where another process may
  /// find it: false ends the command at once, without grace, and run()
  /// returns Status::not_started
  std::function< bool( long ) > started;
  };

/*--------------------------------------------------------------------------*/
/*--------------------------- PUBLIC METHODS -------------------------------*/
/*--------------------------------------------------------------------------*/

 /// runs the program with the arguments args, as options says
 /** Returns how the command has ended, with Status::not_started and the
  * reason if it could not start (e.g., program is not an executable). It
  * never throws but std::bad_alloc, and any exception of the functions of
  * options, after the command has been ended. */

 static Result run( const std::filesystem::path & program ,
		    const std::vector< std::string > & args ,
		    const Options & options );

/*--------------------------------------------------------------------------*/
 /// runs the program with the arguments args, with the default Options

 static Result run( const std::filesystem::path & program ,
		    const std::vector< std::string > & args ) {
  return( run( program , args , Options() ) );
  }

/*--------------------------------------------------------------------------*/
 /// the environment of the program, each item NAME=VALUE

 static std::vector< std::string > environment( void );

/*--------------------------------------------------------------------------*/
 /// the executable that the PATH has for name, empty if none
 /** Looks in the absolute directories of the environment variable PATH, in
  * their order (an empty or relative one, which would name the current
  * directory, is skipped), for name: under POSIX, the first regular file
  * that the user may run; on Windows, the first file named name followed
  * by one of the extensions (".exe" if none is given; those of PATHEXT
  * are what a shell tries), but never a .bat or a .cmd. A name with a
  * directory is not looked for, and returned if it is an executable. */

 static std::filesystem::path search_path( const std::string & name ,
		       const std::vector< std::string > & extensions = {} );

/*--------------------------------------------------------------------------*/
 /// the extensions that a shell tries after a name, for search_path()
 /** On Windows those of the environment variable PATHEXT, in its order
  * (".exe" if it is not set); none under POSIX, where search_path() takes
  * no extension. */

 static std::vector< std::string > path_extensions( void );

/*--------------------------------------------------------------------------*/

 };  // end( class SMSppRunner )

/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* SMSppRunner.h included */

/*--------------------------------------------------------------------------*/
/*------------------------- End File SMSppRunner.h -------------------------*/
/*--------------------------------------------------------------------------*/
