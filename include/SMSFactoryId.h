/*--------------------------------------------------------------------------*/
/*-------------------------- File SMSFactoryId.h ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file of the function by which SMSpp_core_identity() tells the
 * build identifier of the library of SMS++ that runs [see SMSFactory.h],
 * which depends on the format of the executable files of the system: ELF
 * (SMSFactoryId-elf.cpp), Mach-O (SMSFactoryId-macos.cpp) or PE
 * (SMSFactoryId-windows.cpp), or none (SMSFactoryId-none.cpp), the build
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

#ifndef __SMSFactoryId
 #define __SMSFactoryId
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
/// the build identifier of the loaded file that holds the given address
/** Returns, in lower-case hexadecimal digits, the identifier that the
 * linker has written in the loaded file (the shared library or the
 * program) that holds address: the GNU build-id of an ELF file (the note
 * NT_GNU_BUILD_ID, which the linkers write with --build-id), the LC_UUID
 * of a Mach-O file, or the GUID and the age of the CodeView record of the
 * debug directory of a PE file (written by the linkers of Windows with
 * /DEBUG, or with --build-id). The identifier is a hash of the content of
 * the file at its link, which a later change of its run paths (e.g., by
 * cmake --install, conda or install_name_tool) or a strip keeps, while
 * any new link of different objects changes it. Returns an empty string if
 * the file has none, or if the format of the system is not one of these. */

std::string SMSpp_build_id( const void * address );

/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* SMSFactoryId.h included */

/*--------------------------------------------------------------------------*/
/*------------------------ End File SMSFactoryId.h -------------------------*/
/*--------------------------------------------------------------------------*/
