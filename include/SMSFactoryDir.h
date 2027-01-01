/*--------------------------------------------------------------------------*/
/*-------------------------- File SMSFactoryDir.h --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file of the functions by which SMSpp_load_plugin() tells whether a
 * directory of the tables of the plugins may be written or replaced by
 * others, and by which SMSpp_resolve_class() tells whether it may run the
 * code of a tree [see SMSFactory.h], which depend on how the system guards
 * its files: by the permissions of POSIX (SMSFactoryDir-posix.cpp) or by
 * the access lists of Windows (SMSFactoryDir-windows.cpp), the build
 * compiling the one of its system. It is used only by SMSFactory.cpp.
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
/// the directory by whose rights others may replace the directory dir
/** Returns the directory whose rights let someone else than the user that
 * runs (the same others as in SMSpp_dir_open_to_others()) rename the
 * directory dir, and so put another at its path, or an empty path if none
 * does: under POSIX, the parent of dir, if anyone may write in it and it
 * has not the sticky bit (with which only the owner of an entry, the one
 * of the parent and the superuser may rename the entry, as in /tmp); on
 * Windows, dir itself, if its owner is another or an entry of its access
 * list grants another the right to delete it or to change the list or the
 * owner, or else its parent, if its owner is another or an entry of its
 * list grants another the right to delete a child or to change the list or
 * the owner (the right to add a directory, which the Authenticated Users
 * have in C:\\, does not suffice to take away the one there). A directory
 * whose access list cannot be read lets it. The root of a file system (/,
 * or that of a volume of Windows, as C:\\), which cannot be renamed, is
 * never replaced, and its rights are not asked as those of a parent: they
 * are the system's (e.g., the owner of the root of a volume of Windows may
 * be the account that made the image of the system, and every user may add
 * a directory to it, as in C:\\). The caller asks it for dir and for every
 * directory above it, as replacing any of them replaces dir. */

std::filesystem::path
SMSpp_dir_replaced_through( const std::filesystem::path & dir );

/*--------------------------------------------------------------------------*/
/// why the owner or the group of the file or directory path is not trusted
/** Returns why someone else than the user that runs, and than those who
 * may become the superuser anyway, may change path by its owner or by its
 * group, or an empty string if none may (or if path is not there): under
 * POSIX, its owner is neither the user nor root, or its group may write in
 * it and is neither the private group of the user (the one with the name
 * of the user and the uid of the user as its identifier, as USERGROUPS_ENAB
 * makes them) nor a group that may write in a directory of the PATH of
 * root (by ENV_SUPATH of /etc/login.defs, else by /etc/paths, else
 * /usr/local/sbin, /usr/local/bin, /usr/sbin, /usr/bin, /sbin and /bin),
 * whose members may already put there a program that root runs, nor one
 * whose members may already become the superuser (the group 0, and those
 * named admin, as the one of macOS that owns the prefix of Homebrew, wheel
 * and sudo). This is a
 * heuristic: the PATH of sudo, of systemd and of cron are not read, and
 * the right to write that an access list gives, which the permissions do
 * not show (those of macOS and of NFSv4), is not seen. path is read
 * through its symbolic links. The reason ends with the command that
 * closes path, chown to the user (which root runs) or chmod g-w. On Windows
 * it returns an empty string, as SMSpp_dir_open_to_others() checks the
 * owner there. With above true, path is a directory above the one that
 * matters, and its group is not asked if it has the sticky bit (as /tmp
 * has), with which the members may add an entry but not rename one of
 * another, the one below belonging to the user or to root. The loader of
 * the plugins asks it for the directories of the tables and of the map
 * from their real paths up to the root, and the resolver for its trees
 * and their sources. */

std::string
SMSpp_path_owner_untrusted( const std::filesystem::path & path ,
			    bool above = false );

/*--------------------------------------------------------------------------*/
/// the command that makes the directory dir closed to others
/** The command of the system after which SMSpp_dir_open_to_others() is false
 * for the directory dir, and SMSpp_dir_replaced_through() returns dir no
 * longer for it or for an entry of it, to be told to whom a table in dir is
 * not read: under POSIX, chmod o-w; on Windows, icacls, which takes away the
 * entries inherited and those of the others, and grants the full control to
 * the user that runs, to the administrators and to the system, and the right
 * to read to the Users (preceded by takeown, which only an administrator may
 * run, if the owner is someone else). */

std::string SMSpp_dir_closing_command( const std::filesystem::path & dir );

/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* SMSFactoryDir.h included */

/*--------------------------------------------------------------------------*/
/*------------------------ End File SMSFactoryDir.h ------------------------*/
/*--------------------------------------------------------------------------*/
