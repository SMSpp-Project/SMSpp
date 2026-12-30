/*--------------------------------------------------------------------------*/
/*---------------------- File SMSFactoryDir-windows.cpp --------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSpp_dir_open_to_others(), of
 * SMSpp_dir_replaced_through(), of SMSpp_path_owner_untrusted() and of
 * SMSpp_dir_closing_command() where the files are guarded by the
 * access lists of Windows [see SMSFactoryDir.h].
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

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <memory>
#include <set>
#include <vector>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

namespace fs = std::filesystem;

/*--------------------------------------------------------------------------*/
/*----------------------------- LOCAL TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace
{

/// the rights by which one may put a file in a directory or replace one,
/// replace the directory itself (DELETE lets him rename it and put one of
/// his at its path), or give himself the right to
constexpr DWORD write_rights = FILE_WRITE_DATA | FILE_APPEND_DATA |
			       FILE_DELETE_CHILD | DELETE | WRITE_DAC |
			       WRITE_OWNER | GENERIC_WRITE | GENERIC_ALL;

/// the rights by which one may rename a directory, or give himself the
/// right to
constexpr DWORD rename_rights = DELETE | WRITE_DAC | WRITE_OWNER | GENERIC_ALL;

/// the rights by which one may rename an entry of a directory, whatever
/// the rights of the entry, or give himself the right to
constexpr DWORD remove_rights =
  FILE_DELETE_CHILD | WRITE_DAC | WRITE_OWNER | GENERIC_ALL;

/// a SID, in a buffer of its own
using Sid = std::vector< unsigned char >;

/*--------------------------------------------------------------------------*/
/// the SID of the user that runs, empty if it cannot be read

Sid current_user( void )
{
 HANDLE token = nullptr;
 if( ! OpenProcessToken( GetCurrentProcess() , TOKEN_QUERY , &token ) )
  return( Sid() );
 DWORD len = 0;
 GetTokenInformation( token , TokenUser , nullptr , 0 , &len );
 std::vector< unsigned char > buf( len );
 const bool ok =
   len && GetTokenInformation( token , TokenUser , buf.data() , len , &len );
 CloseHandle( token );
 if( ! ok )
  return( Sid() );
 const auto sid = reinterpret_cast< TOKEN_USER * >( buf.data() )->User.Sid;
 const auto p = static_cast< unsigned char * >( sid );
 return( Sid( p , p + GetLengthSid( sid ) ) );
 }

/*--------------------------------------------------------------------------*/
/// the SID of the given string form, empty if it is not one

Sid sid_of( const wchar_t * str )
{
 PSID sid = nullptr;
 if( ! ConvertStringSidToSidW( str , &sid ) )
  return( Sid() );
 const auto p = static_cast< unsigned char * >( sid );
 Sid s( p , p + GetLengthSid( sid ) );
 LocalFree( sid );
 return( s );
 }

/*--------------------------------------------------------------------------*/
/// the string form of a SID, empty if it cannot be had

std::string string_of( PSID sid )
{
 LPWSTR str = nullptr;
 if( ! ConvertSidToStringSidW( sid , &str ) )
  return( std::string() );
 std::string s;
 for( auto c = str ; *c ; ++c )  // a SID is written in ASCII
  s.push_back( static_cast< char >( *c ) );
 LocalFree( str );
 return( s );
 }

/*--------------------------------------------------------------------------*/
/// the SIDs that may write: the user that runs, the administrators, the
/// system and the installer of Windows

const std::vector< Sid > & trusted( void )
{
 static const std::vector< Sid > t = {
  current_user() , sid_of( L"S-1-5-32-544" ) , sid_of( L"S-1-5-18" ) ,
  sid_of( L"S-1-5-80-956008885-3418522649-1831038044-1851230218-"
	  L"1271336226" )
  };
 return( t );
 }

/*--------------------------------------------------------------------------*/

bool is_trusted( PSID sid )
{
 for( const auto & t : trusted() )
  if( ( ! t.empty() ) && EqualSid( sid , PSID( t.data() ) ) )
   return( true );
 return( false );
 }

/*--------------------------------------------------------------------------*/
/// the owner and the access list of the directory dir, in the descriptor
/// that holds them; ERROR_SUCCESS or the error of the system

struct Security
{
 PSID owner = nullptr;
 PACL dacl = nullptr;
 std::unique_ptr< void , decltype( &LocalFree ) > sd{ nullptr , &LocalFree };
 DWORD error;

 explicit Security( const fs::path & dir ) {
  PSECURITY_DESCRIPTOR d = nullptr;
  // non-const in some headers, which do not write it
  error = GetNamedSecurityInfoW(
    const_cast< LPWSTR >( dir.c_str() ) , SE_FILE_OBJECT ,
    OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION , &owner , nullptr ,
    &dacl , nullptr , &d );
  sd.reset( d );
  }
 };

/*--------------------------------------------------------------------------*/
/// the SIDs of the others to which an entry of the list that applies to
/// the directory grants one of the rights (by default, those to write);
/// all is set if an entry that grants rights cannot be read, or the list
/// is null (all to everyone)

std::set< std::string > writers( const Security & s , bool & all ,
				 bool explicit_only ,
				 DWORD rights = write_rights )
{
 std::set< std::string > w;
 all = ! s.dacl;
 if( all )
  return( w );
 for( DWORD i = 0 ; i < s.dacl->AceCount ; ++i ) {
  void * ace = nullptr;
  if( ! GetAce( s.dacl , i , &ace ) ) {
   all = true;
   continue;
   }
  const auto h = static_cast< ACE_HEADER * >( ace );
  // one that applies only to what is created in it, or that is inherited
  if( ( h->AceFlags & INHERIT_ONLY_ACE ) ||
      ( explicit_only && ( h->AceFlags & INHERITED_ACE ) ) )
   continue;
  if( ( h->AceType == ACCESS_ALLOWED_OBJECT_ACE_TYPE ) ||
      ( h->AceType == ACCESS_ALLOWED_CALLBACK_OBJECT_ACE_TYPE ) ) {
   all = true;  // no file has them
   continue;
   }
  if( ( h->AceType != ACCESS_ALLOWED_ACE_TYPE ) &&
      ( h->AceType != ACCESS_ALLOWED_CALLBACK_ACE_TYPE ) )
   continue;  // a denial, or an entry of the audit
  // the two types have the same layout
  const auto a = static_cast< ACCESS_ALLOWED_ACE * >( ace );
  const PSID sid = &a->SidStart;
  if( ( a->Mask & rights ) && ( ! is_trusted( sid ) ) )
   w.insert( string_of( sid ) );
  }
 return( w );
 }

/*--------------------------------------------------------------------------*/
/// whether the directory dir is there and its owner is another, or an
/// entry of its list grants to another one of the rights, or its list
/// cannot be read

bool grants( const fs::path & dir , DWORD rights )
{
 const Security s( dir );
 if( ( s.error == ERROR_FILE_NOT_FOUND ) ||
     ( s.error == ERROR_PATH_NOT_FOUND ) )
  return( false );
 if( ( s.error != ERROR_SUCCESS ) || ( ! s.owner ) ||
     ( ! is_trusted( s.owner ) ) )
  return( true );
 bool all;
 return( ( ! writers( s , all , false , rights ).empty() ) || all );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

bool SMSpp_di_unipi_it::SMSpp_dir_open_to_others( const fs::path & dir )
{
 return( grants( dir , write_rights ) );
 }

/*--------------------------------------------------------------------------*/

fs::path
SMSpp_di_unipi_it::SMSpp_dir_replaced_through( const fs::path & dir )
{
 const auto parent = dir.parent_path();
 if( parent.empty() || ( parent == dir ) )
  return( fs::path() );
 if( grants( dir , rename_rights ) )
  return( dir );
 if( parent.has_relative_path() && grants( parent , remove_rights ) )
  return( parent );
 return( fs::path() );
 }

/*--------------------------------------------------------------------------*/

std::string
SMSpp_di_unipi_it::SMSpp_dir_closing_command( const fs::path & dir )
{
 const std::string d = "\"" + dir.string() + "\"";
 const Security s( dir );
 std::string cmd;
 if( ( s.error == ERROR_SUCCESS ) && s.owner && ( ! is_trusted( s.owner ) ) )
  cmd = "takeown /F " + d + " && ";
 cmd += "icacls " + d + " /inheritance:r";
 bool all;
 if( s.error == ERROR_SUCCESS )
  for( const auto & w : writers( s , all , true ) )
   if( ! w.empty() )
    cmd += " /remove:g *" + w;
 const auto me = trusted().front();
 if( ! me.empty() )
  cmd += " /grant:r \"*" +
	 string_of( PSID( const_cast< unsigned char * >( me.data() ) ) ) +
	 ":(OI)(CI)F\"";
 // quoted, as PowerShell reads a ( as the start of an expression
 return( cmd + " \"*S-1-5-32-544:(OI)(CI)F\" \"*S-1-5-18:(OI)(CI)F\""
		" \"*S-1-5-32-545:(OI)(CI)RX\"" );
 }

/*--------------------------------------------------------------------------*/

std::string
SMSpp_di_unipi_it::SMSpp_path_owner_untrusted( const fs::path & , bool )
{
 return( "" );
 }

/*--------------------------------------------------------------------------*/
/*------------------- End File SMSFactoryDir-windows.cpp -------------------*/
/*--------------------------------------------------------------------------*/
