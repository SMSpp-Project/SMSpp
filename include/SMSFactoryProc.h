/*--------------------------------------------------------------------------*/
/*------------------------- File SMSFactoryProc.h --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file of the functions by which SMSpp_resolve_class() records in
 * its journal who is building in a tree, and tells later whether that
 * process is gone [see SMSFactory.h], which depend on how the system shows
 * its processes: by /proc (SMSFactoryProc-linux.cpp), by sysctl()
 * (SMSFactoryProc-macos.cpp) or by the API of Windows
 * (SMSFactoryProc-windows.cpp), the build compiling the one of its
 * system. It is used only by SMSFactory.cpp.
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

#ifndef __SMSFactoryProc
 #define __SMSFactoryProc
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*-------------------------------- INCLUDES --------------------------------*/
/*--------------------------------------------------------------------------*/

#include <string>

/*--------------------------------------------------------------------------*/
/*------------------------------ NAMESPACE ---------------------------------*/
/*--------------------------------------------------------------------------*/

namespace SMSpp_di_unipi_it
{

/*--------------------------------------------------------------------------*/
/// the host, and the namespace of its processes, where the program runs
/** The name of the host, followed on Linux by the device and the inode of
 * /proc/self/ns/pid, since two containers of a host may share its name
 * while an identifier of a process means nothing in another namespace. */

std::string SMSpp_host_id( void );

/*--------------------------------------------------------------------------*/
/// the identifier of the boot of the system, "-" if unknown
/** /proc/sys/kernel/random/boot_id on Linux, kern.bootsessionuuid on
 * macOS, both drawn anew at each boot (unlike the time of the boot, which
 * moves with each setting of the clock). */

std::string SMSpp_boot_id( void );

/*--------------------------------------------------------------------------*/
/// the identifier of the process that runs

long SMSpp_process_id( void );

/*--------------------------------------------------------------------------*/
/// the start time of the process pid, "" if there is none, "-" if unknown
/** In the units of the system (the field 22 of /proc/<pid>/stat on Linux,
 * p_starttime of kern.proc.pid on macOS, the creation time on Windows),
 * only to be compared with another of the same host: a process with the
 * same identifier and another start time is another process. */

std::string SMSpp_process_start( long pid );

/*--------------------------------------------------------------------------*/
/// ends by SIGKILL the group of processes pgid (nothing on Windows)
/** On Windows the commands of the runner are in a Job Object that ends
 * with its last handle, i.e., with the program [see SMSppRunner.h], and
 * none can outlive it. */

void SMSpp_kill_group( long pgid );

/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* SMSFactoryProc.h included */

/*--------------------------------------------------------------------------*/
/*------------------------ End File SMSFactoryProc.h -----------------------*/
/*--------------------------------------------------------------------------*/
