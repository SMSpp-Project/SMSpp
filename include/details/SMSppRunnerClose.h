/*--------------------------------------------------------------------------*/
/*------------------------ File SMSppRunnerClose.h -------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file of the function by which SMSppRunner, under POSIX, keeps the
 * descriptors of the program out of a command [see SMSppRunner.h], which
 * depends on what posix_spawn() offers: the flag POSIX_SPAWN_CLOEXEC_DEFAULT
 * where it has it, as on macOS (SMSppRunnerClose-cloexec.cpp), or else
 * posix_spawn_file_actions_addclosefrom_np() or a list of actions that
 * close the descriptors one by one (SMSppRunnerClose-list.cpp), the build
 * compiling the one of its system. It is used only by
 * SMSppRunner-posix.cpp.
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

#ifndef __SMSppRunnerClose
 #define __SMSppRunnerClose
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*-------------------------------- INCLUDES --------------------------------*/
/*--------------------------------------------------------------------------*/

#include <spawn.h>

#include <vector>

/*--------------------------------------------------------------------------*/
/*------------------------------ NAMESPACE ---------------------------------*/
/*--------------------------------------------------------------------------*/

namespace SMSpp_di_unipi_it
{

/*--------------------------------------------------------------------------*/
/// makes a command get no descriptor of the program but 0, 1 and 2
/** Adds to the flags of the attributes of posix_spawn(), or to its file
 * actions, after the actions that copy the descriptors sources onto the
 * standard ones, what closes in the command every descriptor above 2: the
 * flag POSIX_SPAWN_CLOEXEC_DEFAULT; or the action of
 * posix_spawn_file_actions_addclosefrom_np() from 3, where the C library
 * has it (found at run time, as packages are built on systems older than
 * those where they run); or else one action of close for each descriptor
 * above 2 that is open now but those of sources (which carry FD_CLOEXEC),
 * as /proc/self/fd lists them, or else as fcntl() finds them up to the
 * limit of the descriptors, at most 65536. The environment variable
 * SMSpp_RUNNER_CLOSE, for the tests only, makes it pass over the function
 * of the C library with the value 1, and also over /proc with the value 2.
 * Returns 0, or the error of the call that has failed. */

int SMSpp_runner_close_others( short & flags ,
			       posix_spawn_file_actions_t & actions ,
			       const std::vector< int > & sources );

/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* SMSppRunnerClose.h included */

/*--------------------------------------------------------------------------*/
/*---------------------- End File SMSppRunnerClose.h -----------------------*/
/*--------------------------------------------------------------------------*/
