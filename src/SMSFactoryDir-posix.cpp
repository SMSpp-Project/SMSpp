/*--------------------------------------------------------------------------*/
/*----------------------- File SMSFactoryDir-posix.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSpp_dir_open_to_others(), of
 * SMSpp_dir_replaced_through() and of SMSpp_dir_closing_command() where the
 * files are guarded by the permissions of POSIX [see SMSFactoryDir.h].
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

#include "SMSFactoryDir.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

namespace fs = std::filesystem;

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

bool SMSpp_di_unipi_it::SMSpp_dir_open_to_others( const fs::path & dir )
{
 std::error_code ec;
 const auto s = fs::status( dir , ec );
 return(
   ( ! ec ) && fs::exists( s ) &&
   ( ( s.permissions() & fs::perms::others_write ) != fs::perms::none ) );
 }

/*--------------------------------------------------------------------------*/

fs::path
SMSpp_di_unipi_it::SMSpp_dir_replaced_through( const fs::path & dir )
{
 const auto parent = dir.parent_path();
 std::error_code ec;
 if( ! parent.has_relative_path() )
  return( fs::path() );
 const auto s = fs::status( parent , ec );
 if( ec || ( ! fs::exists( s ) ) )
  return( fs::path() );
 const auto p = s.permissions();
 if( ( ( p & fs::perms::others_write ) != fs::perms::none ) &&
     ( ( p & fs::perms::sticky_bit ) == fs::perms::none ) )
  return( parent );
 return( fs::path() );
 }

/*--------------------------------------------------------------------------*/

std::string
SMSpp_di_unipi_it::SMSpp_dir_closing_command( const fs::path & dir )
{
 return( "chmod o-w '" + dir.string() + "'" );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File SMSFactoryDir-posix.cpp --------------------*/
/*--------------------------------------------------------------------------*/
