/*--------------------------------------------------------------------------*/
/*-------------------------- File SMSFactoryDir.h --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file of the two functions by which SMSpp_load_plugin() tells
 * whether a directory of the tables of the plugins may be written by
 * others [see SMSFactory.h], which depend on how the system guards its
 * files: by the permissions of POSIX (SMSFactoryDir-posix.cpp) or by the
 * access lists of Windows (SMSFactoryDir-windows.cpp), the build compiling
 * the one of its system. It is used only by SMSFactory.cpp.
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

#ifndef __SMSFactoryDir
 #define __SMSFactoryDir
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*-------------------------------- INCLUDES --------------------------------*/
/*--------------------------------------------------------------------------*/

#include <filesystem>
#include <string>

/*--------------------------------------------------------------------------*/
/*------------------------------ NAMESPACE ---------------------------------*/
/*--------------------------------------------------------------------------*/

namespace SMSpp_di_unipi_it
{

/*--------------------------------------------------------------------------*/
/// whether the directory dir is there and others may write in it
/** Tells whether the directory dir exists and someone else than the user
 * that runs may put a file in it, replace one or the directory itself,
 * or give himself the right to: under POSIX, whether anyone may write in
 * it (no permission of the directory itself lets one replace it, which
 * only the right to write in its parent does); on Windows, whether its
 * owner is not the user, the administrators, the system or the installer
 * of Windows (TrustedInstaller), who can always change its
 * access list, or whether an entry of the list that applies to it grants
 * to anyone else (e.g., the Authenticated Users, the Users or Everyone)
 * the right to write, append, delete a child, delete the directory itself
 * (by which one renames it and puts another at its path), or change the
 * list or the owner. A directory whose access list cannot be read is taken
 * as open. */

bool SMSpp_dir_open_to_others( const std::filesystem::path & dir );

/*--------------------------------------------------------------------------*/
/// the command that makes the directory dir closed to others
/** The command of the system after which SMSpp_dir_open_to_others() is
 * false for the directory dir, to be told to whom a table in dir is not
 * read: under POSIX, chmod o-w; on Windows, icacls, which takes away the
 * entries inherited and those of the others, and grants the full control
 * to the user that runs, to the administrators and to the system, and the
 * right to read to the Users (preceded by takeown, which only an
 * administrator may run, if the owner is someone else). */

std::string SMSpp_dir_closing_command( const std::filesystem::path & dir );

/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* SMSFactoryDir.h included */

/*--------------------------------------------------------------------------*/
/*------------------------ End File SMSFactoryDir.h ------------------------*/
/*--------------------------------------------------------------------------*/
