/*--------------------------------------------------------------------------*/
/*-------------------------- File SMSFactory.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSpp_load_plugin(), which loads the shared library
 * that registers a class that the factories do not hold, and of
 * SMSpp_load_library(), which loads an external library that a class opens
 * when it is used.
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Antonio Frangioni, Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*---------------------------- IMPLEMENTATION ------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

// the paths of std::filesystem, so that nothing has to be linked for them
#define BOOST_DLL_USE_STD_FS

#include "SMSFactory.h"

#include <boost/dll/runtime_symbol_info.hpp>
#include <boost/dll/shared_library.hpp>

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <vector>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

namespace fs = std::filesystem;

/*--------------------------------------------------------------------------*/
/*----------------------------- LOCAL TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// the tables, read once, and the plugins loaded, under the lock of the
/// factories
struct Plugins {
 bool read = false;
 std::map< std::string , fs::path > table;  ///< class -> plugin
 std::map< fs::path , boost::dll::shared_library > loaded;
 };

/*--------------------------------------------------------------------------*/
/// the plugins, never destroyed: no plugin is unloaded while its classes,
/// in the factories and in the static objects, may still be used

Plugins & plugins( void ) {
 static Plugins * p = new Plugins;
 return( *p );
 }

/*--------------------------------------------------------------------------*/
/// the directories of the tables, in the order in which they are read

std::vector< fs::path > plugin_dirs( void ) {
 std::vector< fs::path > dirs;
 if( const char * env = std::getenv( "SMSpp_PLUGIN_PATH" ) ) {
  // the separator of PATH: ';' where the directories are separated by '\'
  const char sep = ( fs::path::preferred_separator == '\\' ) ? ';' : ':';
  std::stringstream ss( env );
  for( std::string d ; std::getline( ss , d , sep ) ; )
   if( ! d.empty() )
    dirs.emplace_back( d );
  }

 #ifdef SMSpp_PLUGIN_BUILD_DIR
  dirs.emplace_back( SMSpp_PLUGIN_BUILD_DIR );
 #endif

 // the directory of the library of SMS++, and the one of the libraries of
 // its installation, if it is in that of the programs (as a DLL is)
 std::error_code ec;
 const auto self = boost::dll::this_line_location( ec );
 if( ! ec ) {
  dirs.push_back( self.parent_path() );
  #ifdef SMSpp_PLUGIN_FROM_BIN
   const auto lib = ( self.parent_path() /
		      SMSpp_PLUGIN_FROM_BIN ).lexically_normal();
   if( lib != dirs.back().lexically_normal() )
    dirs.push_back( lib );
  #endif
  }

 return( dirs );
 }

/*--------------------------------------------------------------------------*/
/// reads the tables: a class is taken from the first directory that has it

void read_tables( Plugins & p ) {
 for( const auto & d : plugin_dirs() ) {
  std::error_code ec;
  for( fs::directory_iterator it( d , ec ) , end ;
       ( ! ec ) && ( it != end ) ; it.increment( ec ) ) {
   if( it->path().extension() != ".smspp" )
    continue;
   std::ifstream f( it->path() );
   for( std::string line ; std::getline( f , line ) ; ) {
    std::istringstream ls( line );
    std::string name , file;
    if( ! ( ls >> name ) )
     continue;
    std::getline( ls >> std::ws , file );
    while( ( ! file.empty() ) && std::isspace(
				  static_cast< unsigned char >( file.back() ) ) )
     file.pop_back();
    if( ! file.empty() )
     p.table.emplace( name , it->path().parent_path() / file );
    }
   }
  }
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

std::shared_mutex & SMSpp_di_unipi_it::SMSpp_factory_mutex( void )
{
 static std::shared_mutex m;
 return( m );
 }

/*--------------------------------------------------------------------------*/

bool SMSpp_di_unipi_it::SMSpp_load_plugin( const std::string & classname )
{
 // the plugin registers its classes in the factories while it is loaded
 std::unique_lock< std::shared_mutex > lock( SMSpp_factory_mutex() );
 auto & p = plugins();
 if( ! p.read ) {
  read_tables( p );
  p.read = true;
  }

 const auto it = p.table.find( classname );
 if( ( it == p.table.end() ) || p.loaded.count( it->second ) )
  return( false );

 // its symbols are global and resolved at once, as if it were linked, and
 // the libraries it links are looked for also in its directory first, as a
 // DLL is not otherwise, by its absolute path (the modes that a system does
 // not have are 0 there)
 try {
  p.loaded.emplace( it->second , boost::dll::shared_library(
			  fs::absolute( it->second ) ,
			  boost::dll::load_mode::rtld_global |
			  boost::dll::load_mode::rtld_now |
			  boost::dll::load_mode::load_with_altered_search_path ) );
  }
 catch( const std::exception & e ) {
  throw( std::runtime_error( "SMSpp_load_plugin: " + classname +
			     " is in " + it->second.string() +
			     ", which cannot be loaded: " + e.what() ) );
  }

 return( true );
 }

/*--------------------------------------------------------------------------*/

namespace {

/*--------------------------------------------------------------------------*/
/// the external libraries loaded, never unloaded (the threads that one may
/// have started outlive the static objects), with their lock

struct Libraries {
 std::mutex mutex;
 std::map< fs::path , boost::dll::shared_library > loaded;
 };

Libraries & libraries( void ) {
 static Libraries * l = new Libraries;
 return( *l );
 }

/*--------------------------------------------------------------------------*/
/// the functions that tell whether a class can be used, with their lock

struct Usable {
 std::mutex mutex;
 std::map< std::string , bool ( * )( void ) > function;
 };

Usable & usable( void ) {
 static Usable * u = new Usable;
 return( *u );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/

const void * SMSpp_di_unipi_it::SMSpp_load_library(
			       const std::vector< std::string > & names ,
			       const std::vector< std::string > & dirs ,
			       std::string * tried )
{
 namespace dll = boost::dll;
 auto & l = libraries();
 std::lock_guard< std::mutex > lock( l.mutex );

 // tries the file, decorated as the system does unless it is a file given
 // by the caller, and returns the library, or nullptr
 auto attempt = [ & ]( const fs::path & file , dll::load_mode::type mode )
  -> const void * {
  if( tried ) {
   if( ! tried->empty() )
    *tried += ", ";
   *tried += file.string();
   }
  if( const auto it = l.loaded.find( file ) ; it != l.loaded.end() )
   return( & it->second );
  dll::shared_library lib;
  std::error_code ec;
  lib.load( file , ec , mode );
  if( ec || ( ! lib.is_loaded() ) )
   return( nullptr );
  return( & l.loaded.emplace( file , std::move( lib ) ).first->second );
  };

 const auto decorated = dll::load_mode::append_decorations |
                        dll::load_mode::load_with_altered_search_path;

 for( const auto & n : names )
  if( fs::path( n ).has_parent_path() )
   if( auto lib = attempt( fs::path( n ) ,
			   dll::load_mode::load_with_altered_search_path ) )
    return( lib );

 for( const auto & d : dirs ) {
  std::error_code ec;
  if( d.empty() || ( ! fs::is_directory( d , ec ) ) )
   continue;
  for( const auto & n : names )
   if( ! fs::path( n ).has_parent_path() )
    if( auto lib = attempt( fs::path( d ) / n , decorated ) )
     return( lib );
  }

 for( const auto & n : names )
  if( ! fs::path( n ).has_parent_path() )
   if( auto lib = attempt( fs::path( n ) ,
			   dll::load_mode::append_decorations |
			   dll::load_mode::search_system_folders ) )
    return( lib );

 return( nullptr );
 }

/*--------------------------------------------------------------------------*/

SMSpp_library_function SMSpp_di_unipi_it::SMSpp_library_symbol(
					       const void * library ,
					       const std::string & name )
{
 const auto & lib =
  * static_cast< const boost::dll::shared_library * >( library );
 if( ! lib.has( name ) )
  return( nullptr );
 return( reinterpret_cast< SMSpp_library_function >(
		       & lib.get< void( void ) >( name ) ) );
 }

/*--------------------------------------------------------------------------*/

void SMSpp_di_unipi_it::SMSpp_set_usable( const std::string & classname ,
					  bool ( * f )( void ) )
{
 auto & u = usable();
 std::lock_guard< std::mutex > lock( u.mutex );
 u.function[ classname ] = f;
 }

/*--------------------------------------------------------------------------*/

bool SMSpp_di_unipi_it::SMSpp_is_usable( const std::string & classname )
{
 bool ( * f )( void ) = nullptr;
 {
  auto & u = usable();
  std::lock_guard< std::mutex > lock( u.mutex );
  if( const auto it = u.function.find( classname ) ; it != u.function.end() )
   f = it->second;
  }
 // out of the lock: the function may open a library
 return( ( ! f ) || f() );
 }

/*--------------------------------------------------------------------------*/
/*------------------------ End File SMSFactory.cpp -------------------------*/
/*--------------------------------------------------------------------------*/
