/*--------------------------------------------------------------------------*/
/*----------------------- File SMSFactoryDir-posix.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSpp_dir_open_to_others(), of
 * SMSpp_dir_replaced_through(), of SMSpp_path_owner_untrusted() and of
 * SMSpp_dir_closing_command() where the files are guarded by the
 * permissions of POSIX [see SMSFactoryDir.h].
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

#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fstream>
#include <set>
#include <sstream>
#include <vector>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

namespace fs = std::filesystem;

/*--------------------------------------------------------------------------*/
/*----------------------------- LOCAL FUNCTIONS ----------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// the directories of the PATH of root: ENV_SUPATH of /etc/login.defs
/// (Linux), else the lines of /etc/paths (macOS), else the usual ones

std::vector< std::string > root_path( void ) {
 std::vector< std::string > dirs;
 std::ifstream defs( "/etc/login.defs" );
 for( std::string line ; std::getline( defs , line ) ; ) {
  std::istringstream ls( line );
  std::string key , value;
  if( ( ls >> key >> value ) && ( key == "ENV_SUPATH" ) ) {
   if( value.compare( 0 , 5 , "PATH=" ) == 0 )
    value.erase( 0 , 5 );
   std::istringstream vs( value );
   for( std::string d ; std::getline( vs , d , ':' ) ; )
    if( ! d.empty() )
     dirs.push_back( d );
   }
  }
 if( dirs.empty() ) {
  std::ifstream paths( "/etc/paths" );
  for( std::string line ; std::getline( paths , line ) ; )
   if( ( ! line.empty() ) && ( line.front() == '/' ) )
    dirs.push_back( line );
  }
 if( dirs.empty() )
  dirs = { "/usr/local/sbin" , "/usr/local/bin" , "/usr/sbin" ,
	   "/usr/bin" , "/sbin" , "/bin" };
 return( dirs );
 }

/// the groups that may write in a directory of the PATH of root, read
/// through their symbolic links (/bin is one where /usr is merged)

std::set< gid_t > root_path_groups( void ) {
 std::set< gid_t > groups;
 for( const auto & d : root_path() ) {
  struct stat st;
  if( ( stat( d.c_str() , & st ) == 0 ) && S_ISDIR( st.st_mode ) &&
      ( st.st_mode & S_IWGRP ) )
   groups.insert( st.st_gid );
  }
 return( groups );
 }

/// the name of the user uid, empty if unknown

std::string user_name( uid_t uid ) {
 std::vector< char > buf( 16384 );
 struct passwd pw , * res = nullptr;
 if( ( getpwuid_r( uid , & pw , buf.data() , buf.size() , & res ) != 0 ) ||
     ( ! res ) || ( ! res->pw_name ) )
  return( "" );
 return( res->pw_name );
 }

/// the name of the group gid, empty if unknown

std::string group_name( gid_t gid ) {
 std::vector< char > buf( 16384 );
 struct group gr , * res = nullptr;
 if( ( getgrgid_r( gid , & gr , buf.data() , buf.size() , & res ) != 0 ) ||
     ( ! res ) || ( ! res->gr_name ) )
  return( "" );
 return( res->gr_name );
 }

}  // end( namespace )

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
SMSpp_di_unipi_it::SMSpp_path_owner_untrusted( const fs::path & path ,
					       bool above )
{
 struct stat st;
 if( stat( path.c_str() , & st ) != 0 )
  return( "" );
 const uid_t me = geteuid();
 if( ( st.st_uid != me ) && ( st.st_uid != 0 ) ) {
  const auto owner = user_name( st.st_uid );
  const auto mine = user_name( me );
  return( path.string() + " belongs to " +
	  ( owner.empty() ? "the uid " + std::to_string( st.st_uid ) :
	                    owner ) + " (closed by: sudo chown " +
	  ( mine.empty() ? std::to_string( me ) : mine ) + " '" +
	  path.string() + "')" );
  }
 if( ( ! ( st.st_mode & S_IWGRP ) ) ||
     ( above && S_ISDIR( st.st_mode ) && ( st.st_mode & S_ISVTX ) ) )
  return( "" );
 // the private group of the user, with the name and the uid of the user
 const auto name = user_name( me );
 const auto group = group_name( st.st_gid );
 if( ( st.st_gid == gid_t( me ) ) && ( ! name.empty() ) && ( group == name ) )
  return( "" );
 if( root_path_groups().count( st.st_gid ) )
  return( "" );
 // a group whose members may already become the superuser
 if( ( st.st_gid == 0 ) || ( group == "admin" ) || ( group == "wheel" ) ||
     ( group == "sudo" ) )
  return( "" );
 return( "the group " + ( group.empty() ? std::to_string( st.st_gid ) :
			                  group ) + " may write in " +
	 path.string() + " (closed by: chmod g-w '" + path.string() + "')" );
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
