/*--------------------------------------------------------------------------*/
/*-------------------------- File SMSFactory.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of SMSpp_load_plugin(), which loads the shared library
 * that registers a class that the factories do not hold, of
 * SMSpp_record_class() and SMSpp_recorded_classes(), which know the
 * classes registered in any factory, of
 * SMSpp_resolve_class(), which says how to get one that no plugin has, of
 * SMSpp_core_identity(), which the tables record, and of
 * SMSpp_load_library(), which loads an external library that a class
 * opens when it is used.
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
#include "SMSFactoryDir.h"
#include "SMSFactoryId.h"
#include "SMSFactoryProc.h"
#include "details/SMSppRunner.h"

#include <boost/dll/runtime_symbol_info.hpp>
#include <boost/dll/shared_library.hpp>
#include <boost/interprocess/sync/file_lock.hpp>
#include <boost/predef/os.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>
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

/// whether c is an ASCII letter or digit, whatever the locale: std::isalnum()
/// follows the one of the program, and a single-byte one calls letters some
/// of the bytes beyond 127

constexpr bool ascii_alnum( char c ) {
 return( ( ( c >= 'a' ) && ( c <= 'z' ) ) ||
	 ( ( c >= 'A' ) && ( c <= 'Z' ) ) ||
	 ( ( c >= '0' ) && ( c <= '9' ) ) );
 }

/// whether c is a blank of the "C" locale, whatever the locale

constexpr bool ascii_space( char c ) {
 return( ( c == ' ' ) || ( c == '\t' ) || ( c == '\n' ) || ( c == '\v' ) ||
	 ( c == '\f' ) || ( c == '\r' ) );
 }

/// c in upper case if it is an ASCII letter, c otherwise, whatever the
/// locale (std::toupper() makes 'i' a byte beyond 127 in a Turkish one)

constexpr char ascii_upper( char c ) {
 return( ( ( c >= 'a' ) && ( c <= 'z' ) ) ?
	 static_cast< char >( c - 'a' + 'A' ) : c );
 }

/*--------------------------------------------------------------------------*/
/// the tables, read once, and the plugins loaded, under the lock of the
/// factories
struct Plugins {
 bool read = false;
 std::map< std::string , fs::path > table;  ///< class -> plugin
 /// class -> why its table is not read: the directory open to others, or
 /// the owner or the group not trusted, with the command that closes it
 std::map< std::string , std::string > refused;
 /// class -> the table of another core that has it, and its core
 std::map< std::string , std::pair< fs::path , std::string > > stale;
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
/// whether file is in the directory dir, both absolute and normal

bool is_within( const fs::path & file , const fs::path & dir ) {
 auto f = file.begin();
 for( auto d = dir.begin() ; d != dir.end() ; ++d , ++f ) {
  if( d->empty() )  // the trailing separator of a directory
   continue;
  if( ( f == file.end() ) || ( *f != *d ) )
   return( false );
  }
 return( true );
 }

/*--------------------------------------------------------------------------*/
/// the last directory from dir up to anchor (or dir alone, if it is not in
/// anchor) that is open to others, or an empty path if none is: who is not
/// the owner could put a directory of his in the chain only through one
/// above it that is open to him [see SMSFactoryDir.h], and the last one is
/// told, since closing it closes those below it that inherit from it

fs::path open_up_to( const fs::path & dir , const fs::path & anchor )
{
 fs::path open;
 for( auto d = dir.lexically_normal() ; ; d = d.parent_path() ) {
  if( SMSpp_dir_open_to_others( d ) )
   open = d;
  if( ( ! is_within( d , anchor ) ) || is_within( anchor , d ) ||
      ( d.parent_path() == d ) )
   return( open );
  }
 }

/*--------------------------------------------------------------------------*/
/// the directory by whose rights others may replace dir or one above it
/// (the one of the nearest such), or an empty path if there is none: who
/// renames a directory puts another at its path, with all below it [see
/// SMSpp_dir_replaced_through() in SMSFactoryDir.h]

fs::path replaced_through( const fs::path & dir )
{
 std::error_code ec;
 auto d = fs::absolute( dir , ec ).lexically_normal();
 if( ec )
  return( fs::path() );
 if( d.has_relative_path() && d.filename().empty() )
  d = d.parent_path();  // the trailing separator of a directory
 for( ; d.has_relative_path() ; d = d.parent_path() )
  if( auto r = SMSpp_dir_replaced_through( d ); ! r.empty() )
   return( r );
 return( fs::path() );
 }

/*--------------------------------------------------------------------------*/
/// why the owner or the group of the path, or of a directory above its
/// real path, is not trusted [see SMSpp_path_owner_untrusted()], or an
/// empty string if they all are; the group of a directory above with the
/// sticky bit is not asked

std::string owner_untrusted_up( const fs::path & path ) {
 std::error_code ec;
 const auto real = fs::canonical( path , ec );
 if( ec )
  return( "" );
 for( auto d = real ; ; d = d.parent_path() ) {
  if( const auto why = SMSpp_path_owner_untrusted( d , d != real ) ;
      ! why.empty() )
   return( why );
  if( d.parent_path() == d )
   return( "" );
  }
 }

/*--------------------------------------------------------------------------*/
/// where the core runs: the file that holds this code (the library of
/// SMS++, or the program that a static one is linked into), the build tree
/// of the core if the file is in that tree, and the prefix of the
/// installation that holds the tree (as the one of INSTALL.sh does, the
/// tree being a directory of the prefix) if the file is in that prefix

struct Place {
 fs::path self;  ///< the file, as it is reached; empty if unknown
 fs::path tree;  ///< the build tree, if the file is in it or in the prefix
 fs::path root;  ///< the prefix of the installation, if the file is in it
 bool fixed = false;  ///< whether the file is the program
 };

Place place( void ) {
 Place pl;
 std::error_code ec;
 pl.self = boost::dll::this_line_location( ec );
 if( ec ) {
  pl.self.clear();
  return( pl );
  }
 const auto prog = boost::dll::program_location( ec );
 pl.fixed = ( ! ec ) && fs::equivalent( pl.self , prog , ec ) && ( ! ec );

 // the real paths of the tree and of the prefix are taken when the tree is
 // configured, and the one of the file at run time, while those of the
 // tree are never looked up, so that a copy installed elsewhere (e.g., by a
 // package recipe), whose build tree may be gone, stale or made again by
 // someone else, is in neither
 #ifdef SMSpp_PLUGIN_BUILD_TREE
  if( const auto real = fs::canonical( pl.self , ec ) ; ! ec ) {
   const auto file = real.lexically_normal();
   const auto tree = fs::path( SMSpp_PLUGIN_BUILD_TREE ).lexically_normal();
   if( is_within( file , tree ) )
    pl.tree = tree;
   #ifdef SMSpp_PLUGIN_INSTALL_ROOT
    else {
     const auto root =
      fs::path( SMSpp_PLUGIN_INSTALL_ROOT ).lexically_normal();
     if( is_within( file , root ) ) {
      pl.tree = tree;
      pl.root = root;
      }
     }
   #endif
   }
 #endif

 // the umbrella whose SMS++ the makefiles have built the file in
 #ifdef SMSpp_MAKEFILE_TREE
  if( const auto real = fs::canonical( pl.self , ec ) ; ! ec ) {
   const auto tree = fs::path( SMSpp_MAKEFILE_TREE ).lexically_normal();
   if( is_within( real.lexically_normal() , tree ) )
    pl.tree = tree;
   }
 #endif

 return( pl );
 }

/*--------------------------------------------------------------------------*/
/// a directory of the tables, and the one open to others by which they are
/// not read (empty if they are)

struct TableDir
{
 fs::path dir;
 fs::path open;
 };

/*--------------------------------------------------------------------------*/
/// the directories of the tables, in the order in which they are read

std::vector< TableDir > plugin_dirs( void )
{
 std::vector< TableDir > dirs;
 if( const char * env = std::getenv( "SMSpp_PLUGIN_PATH" ) ) {
  // the separator of PATH: ';' where the directories are separated by '\'
  const char sep = ( fs::path::preferred_separator == '\\' ) ? ';' : ':';
  std::stringstream ss( env );
  for( std::string d ; std::getline( ss , d , sep ) ; )
   if( ! d.empty() )
    dirs.push_back( { d , {} } );
  }

 const auto pl = place();
 if( pl.self.empty() )
  return( dirs );
 const auto & self = pl.self;

 // the directory of the plugins of the build tree, only to a file of that
 // tree or of the installation that holds the tree [see place()], and only
 // if no directory from it up to that tree or prefix is open to others
 // (else it is not read, which is told if a class is only there)
 #ifdef SMSpp_PLUGIN_BUILD_DIR
  if( ! pl.tree.empty() )
   dirs.push_back( { SMSpp_PLUGIN_BUILD_DIR ,
		     open_up_to( SMSpp_PLUGIN_BUILD_DIR ,
				 pl.root.empty() ? pl.tree : pl.root ) } );
 #endif

 // the directory of the library of SMS++, and the one of the libraries of
 // its installation, if it is in that of the programs (as a DLL is), as
 // they are reached and not as their links resolve
 dirs.push_back( { self.parent_path() , {} } );
 #ifdef SMSpp_PLUGIN_FROM_BIN
  const auto lib = ( self.parent_path() /
		     SMSpp_PLUGIN_FROM_BIN ).lexically_normal();
  if( lib != dirs.back().dir.lexically_normal() )
   dirs.push_back( { lib , {} } );
 #endif

 return( dirs );
 }

/*--------------------------------------------------------------------------*/
/// the core of a table, given by its line "@core <version> <build>", if it
/// is another than the one that runs, else an empty string: a field that
/// either does not know ("-") is not compared [see SMSpp_core_identity()]

std::string other_core( const std::string & line ) {
 std::istringstream mine( SMSpp_core_identity() ) , its( line );
 std::string mv , mb , tag , tv , tb;
 mine >> mv >> mb;
 its >> tag >> tv >> tb;
 const auto differ = []( const std::string & a , const std::string & b ) {
  return( ( ! a.empty() ) && ( a != "-" ) && ( ! b.empty() ) &&
	  ( b != "-" ) && ( a != b ) );
  };
 if( differ( tv , mv ) || differ( tb , mb ) )
  return( "version " + tv + ", build " + tb + ", while this core has " +
	  mv + ", " + mb );
 return( "" );
 }

/*--------------------------------------------------------------------------*/
/// reads the tables: a class is taken from the first directory that has it;
/// a table where others may write, or in a directory that they may replace
/// (or one above it), or whose real path up to the root has an owner or a
/// group that is not trusted [see SMSpp_path_owner_untrusted()], could name
/// a library of anyone, and the classes it names are only kept with why
/// they are not there, and so are those of a table of another core, with
/// its core [see other_core()]

void read_tables( Plugins & p ) {
 for( auto & [ d , open ] : plugin_dirs() ) {
  if( open.empty() && SMSpp_dir_open_to_others( d ) )
   open = d;
  if( open.empty() )
   open = replaced_through( d );
  const auto why = open.empty() ? owner_untrusted_up( d ) :
   "others may write in " + open.string() + " (closed by: " +
   SMSpp_dir_closing_command( open ) + ")";
  std::error_code ec;
  for( fs::directory_iterator it( d , ec ) , end ;
       ( ! ec ) && ( it != end ) ; it.increment( ec ) ) {
   if( it->path().extension() != ".smspp" )
    continue;
   std::ifstream f( it->path() );
   std::string other;
   for( std::string line ; std::getline( f , line ) ; ) {
    std::istringstream ls( line );
    std::string name , file;
    if( ! ( ls >> name ) )
     continue;
    // the core of the table, and any other line of the kind of a later
    // core, which is no class
    if( name == "@core" )
     other = other_core( line );
    if( name.front() == '@' )
     continue;
    std::getline( ls >> std::ws , file );
    while( ( ! file.empty() ) && ascii_space( file.back() ) )
     file.pop_back();
    if( file.empty() )
     continue;
    if( ! why.empty() )
     p.refused.emplace( name , why );
    else if( ! other.empty() )
     p.stale.emplace( name , std::make_pair( it->path() , other ) );
    else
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

namespace {

/// the classes recorded by SMSpp_record_class(), with their lock: they are
/// recorded before main() and while a plugin is loaded, under the lock of
/// the factories, and read by whoever asks, which need not hold it

struct Recorded {
 std::mutex mutex;
 std::set< std::string > names;
 };

Recorded & recorded( void ) {
 static Recorded * r = new Recorded;
 return( *r );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/

void SMSpp_di_unipi_it::SMSpp_record_class( const std::string & classname )
{
 auto & r = recorded();
 std::lock_guard< std::mutex > lock( r.mutex );
 r.names.insert( classname );
 }

/*--------------------------------------------------------------------------*/

std::vector< std::string > SMSpp_di_unipi_it::SMSpp_recorded_classes( void )
{
 auto & r = recorded();
 std::lock_guard< std::mutex > lock( r.mutex );
 return( std::vector< std::string >( r.names.begin() , r.names.end() ) );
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
 if( it == p.table.end() ) {
  if( const auto r = p.refused.find( classname ) ; r != p.refused.end() )
   throw( std::runtime_error( "SMSpp_load_plugin: " + classname +
			      " is only in tables that are not read, since " +
			      r->second ) );
  if( const auto o = p.stale.find( classname ) ; o != p.stale.end() )
   throw( std::runtime_error( "SMSpp_load_plugin: " + classname +
			      " is only in tables of another build of the"
			      " core, as " + o->second.first.string() +
			      " (" + o->second.second + "): build its module"
			      " again against this core" ) );
  return( false );
  }
 if( p.loaded.count( it->second ) )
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

#ifndef SMSpp_CORE_VERSION
 #define SMSpp_CORE_VERSION ""
#endif

std::string SMSpp_di_unipi_it::SMSpp_core_identity( void )
{
 // an object of the core, whose file is the one of its build identifier
 static const char anchor = 0;
 static const std::string identity = [] {
  std::string version = SMSpp_CORE_VERSION;
  std::string build = SMSpp_build_id( & anchor );
  return( ( version.empty() ? "-" : version ) + " " +
	  ( build.empty() ? "-" : build ) );
  }();
 return( identity );
 }

/*--------------------------------------------------------------------------*/

namespace {

/*--------------------------------------------------------------------------*/
/// a record of the map of the classes [see SMSpp_resolve_class()]: the
/// module, the target of its library, the acronym of its packages ("-" if
/// none), the modules it needs, the externals of the class (<name>:run for
/// one that it needs at run time only, <name>:run=<option> if only with the
/// option <option> of CMake on), its access

struct Record {
 std::string module , target , acronym , needs , externals , access;
 };

/// what the core of a channel is, and what gets a module there, as a row
/// of channels.tsv, next to the map, says

struct Way {
 std::string what , action;
 };

/// the map, read once, the ways of the channels, by name, and the names
/// already said, with their lock

struct ClassMap {
 std::mutex mutex;
 bool read = false;
 std::map< std::string , Record > records;
 std::map< std::string , Way > ways;
 std::set< std::string > said;
 };

ClassMap & class_map( void ) {
 static ClassMap * m = new ClassMap;
 return( *m );
 }

/*--------------------------------------------------------------------------*/
/// whether a field of the map, which goes into a command, has only ASCII
/// letters, digits and "_+-" (and ',' if it is a list): the map may come
/// from any directory of SMSpp_PLUGIN_PATH; the test does not depend on the
/// locale, so that a single-byte one set by the program does not let in
/// the bytes beyond 127 that it calls letters

bool safe( const std::string & field , bool list ) {
 if( field.empty() )
  return( false );
 for( const char c : field )
  if( ! ( ascii_alnum( c ) ||
	  ( c == '_' ) || ( c == '+' ) || ( c == '-' ) ||
	  ( list && ( c == ',' ) ) ) )
   return( false );
 return( true );
 }

/*--------------------------------------------------------------------------*/
/// whether an external of the map is needed at run time only, i.e., it ends
/// with ":run" or ":run=<option>", which is taken away from it (the option
/// going in option)

bool at_run_time( std::string & external , std::string & option ) {
 option.clear();
 const auto pos = external.find( ":run" );
 if( ( pos == std::string::npos ) || ( pos == 0 ) )
  return( false );
 const auto rest = external.substr( pos + 4 );
 if( ( ! rest.empty() ) && ( rest.front() != '=' ) )
  return( false );
 if( ! rest.empty() )
  option = rest.substr( 1 );
 external.resize( pos );
 return( true );
 }

/// whether the externals of a record are safe(), each without its ":run"
/// and with its option, if any, safe() too

bool safe_externals( const std::string & list ) {
 if( list == "-" )
  return( true );
 std::stringstream ss( list );
 for( std::string e , opt ; std::getline( ss , e , ',' ) ; ) {
  const bool given = e.find( ":run=" ) != std::string::npos;
  if( at_run_time( e , opt ) && given && ( ! safe( opt , false ) ) )
   return( false );
  if( ! safe( e , false ) )
   return( false );
  }
 return( ( ! list.empty() ) && ( list.back() != ',' ) );
 }

/*--------------------------------------------------------------------------*/
/// the text without its blanks at the two ends

std::string trimmed( const std::string & text ) {
 const auto b = text.find_first_not_of( " \t" );
 if( b == std::string::npos )
  return( "" );
 return( text.substr( b , text.find_last_not_of( " \t" ) - b + 1 ) );
 }

/// reads the ways of the channels of the file channels.tsv: a row is a
/// line, which goes on in the next one (whose leading blanks are dropped)
/// when it ends with '\', made of the channel, what the core is there and
/// what gets a module there, separated by '|'

void read_ways( ClassMap & m , const fs::path & file ) {
 std::ifstream f( file );
 std::string rec;
 for( std::string line ; std::getline( f , line ) ; ) {
  if( ( ! line.empty() ) && ( line.back() == '\r' ) )
   line.pop_back();
  if( rec.empty() && ( line.empty() || ( line.front() == '#' ) ) )
   continue;
  if( ( ! line.empty() ) && ( line.back() == '\\' ) ) {
   rec += trimmed( line.substr( 0 , line.size() - 1 ) ) + " ";
   continue;
   }
  rec += trimmed( line );
  const auto a = rec.find( '|' );
  const auto b = ( a == std::string::npos ) ? a : rec.find( '|' , a + 1 );
  if( b != std::string::npos )
   m.ways[ trimmed( rec.substr( 0 , a ) ) ] =
    { trimmed( rec.substr( a + 1 , b - a - 1 ) ) ,
      trimmed( rec.substr( b + 1 ) ) };
  rec.clear();
  }
 }

/*--------------------------------------------------------------------------*/
/// reads the map in the subdirectory smspp of the first directory of the
/// tables that has it, but those that others may write in or replace (or
/// one above them), or whose owner or group, or that of one above them, is
/// not trusted [see SMSpp_path_owner_untrusted()], without the records
/// whose fields are not safe(), and the ways of the channels of
/// channels.tsv next to it

void read_map( ClassMap & m ) {
 for( const auto & [ d , open ] : plugin_dirs() ) {
  if( ( ! open.empty() ) || SMSpp_dir_open_to_others( d ) ||
      SMSpp_dir_open_to_others( d / "smspp" ) ||
      ( ! replaced_through( d / "smspp" ).empty() ) ||
      ( ! owner_untrusted_up( d / "smspp" ).empty() ) )
   continue;
  std::ifstream f( d / "smspp" / "smspp-classes.tsv" );
  if( ! f )
   continue;
  // a record goes on in the next line when it ends with '\'
  std::string rec;
  for( std::string line ; std::getline( f , line ) ; ) {
   if( ( ! line.empty() ) && ( line.back() == '\r' ) )
    line.pop_back();
   if( line.empty() || ( line.front() == '#' ) )
    continue;
   if( line.back() == '\\' ) {
    rec += line.substr( 0 , line.size() - 1 ) + " ";
    continue;
    }
   std::istringstream ls( rec + line );
   rec.clear();
   std::string name;
   Record r;
   if( ( ls >> name >> r.module >> r.target >> r.acronym >> r.needs
	   >> r.externals >> r.access ) &&
       safe( r.module , false ) && safe( r.target , false ) &&
       safe( r.acronym , false ) && safe( r.needs , true ) &&
       safe_externals( r.externals ) )
    m.records.emplace( name , std::move( r ) );
   }
  read_ways( m , d / "smspp" / "channels.tsv" );
  return;
  }
 }

/*--------------------------------------------------------------------------*/
/// the items of a list of the map, separated by ','

std::vector< std::string > items( const std::string & list ) {
 std::vector< std::string > v;
 if( list == "-" )
  return( v );
 std::stringstream ss( list );
 for( std::string i ; std::getline( ss , i , ',' ) ; )
  v.push_back( i );
 return( v );
 }

/*--------------------------------------------------------------------------*/
/// whether the core runs on Windows, where the paths are separated by '\'

bool on_windows( void ) {
 return( fs::path::preferred_separator == '\\' );
 }

/// a path quoted for the shell of the system

std::string quoted( const fs::path & p ) {
 const std::string s = p.string();
 if( on_windows() )
  return( "\"" + s + "\"" );
 std::string q = "'";
 for( const char c : s )
  q += ( c == '\'' ) ? std::string( "'\\''" ) : std::string( 1 , c );
 return( q + "'" );
 }

/*--------------------------------------------------------------------------*/
/// the channel the core comes from: "static" for a program that a static
/// core is linked into, then the environment variable SMSpp_CHANNEL if it
/// is set, "install" for the installation of INSTALL.sh, "tree" for its
/// build tree if it is one of the umbrella, "make" for the SMS++ of an
/// umbrella built by the makefiles, "conda" for the package of
/// conda (a record of a package smspp in the conda-meta above the directory
/// of the library, which lists the library: a core installed by cmake in
/// an environment of conda is not that package), the
/// SMSpp_CHANNEL of its build (e.g., "apt"), or "" if none of these

#ifndef SMSpp_CHANNEL
 #define SMSpp_CHANNEL ""
#endif

/// whether a record of a package smspp in prefix/conda-meta lists the file
/// self (as it is reached, or its real path), relative to prefix

bool in_conda_meta( const fs::path & self , const fs::path & prefix ) {
 std::error_code ec;
 const auto meta = prefix / "conda-meta";
 if( ! fs::is_directory( meta , ec ) )
  return( false );
 std::vector< std::string > names;
 for( const auto & f : { self , fs::canonical( self , ec ) } )
  if( ( ! f.empty() ) && is_within( f.lexically_normal() ,
				    prefix.lexically_normal() ) )
   names.push_back( "\"" + f.lexically_normal().lexically_relative(
			  prefix.lexically_normal() ).generic_string() + "\"" );
 if( names.empty() )
  return( false );
 for( fs::directory_iterator it( meta , ec ) , end ; ( ! ec ) && it != end ;
      it.increment( ec ) ) {
  const auto file = it->path().filename().string();
  if( ( file.find( "smspp" ) == std::string::npos ) ||
      ( it->path().extension() != ".json" ) )
   continue;
  std::ifstream in( it->path() );
  const std::string text( ( std::istreambuf_iterator< char >( in ) ) ,
			  std::istreambuf_iterator< char >() );
  for( const auto & n : names )
   if( text.find( n ) != std::string::npos )
    return( true );
  }
 return( false );
 }

std::string channel( const Place & pl ) {
 if( pl.fixed )
  return( "static" );
 if( const char * env = std::getenv( "SMSpp_CHANNEL" ) )
  return( env );
 if( ! pl.root.empty() )
  return( "install" );
 // a tree of the umbrella, where a module is built by its option
 #ifdef SMSpp_UMBRELLA_TREE
  if( ! pl.tree.empty() )
   return( "tree" );
 #endif
 // the SMS++ of an umbrella built by the makefiles
 #ifdef SMSpp_MAKEFILE_TREE
  if( ! pl.tree.empty() )
   return( "make" );
 #endif
 // the prefix is above lib/, or above Library/bin/ on Windows
 if( ! pl.self.empty() ) {
  std::error_code ec;
  auto d = pl.self.parent_path().parent_path();
  for( int i = 0 ; ( i < 2 ) && ( ! d.empty() ) ;
       ++i , d = d.parent_path() )
   if( in_conda_meta( pl.self , d ) )
    return( "conda" );
  }
 return( SMSpp_CHANNEL );
 }

/*--------------------------------------------------------------------------*/
/// text with each {key} replaced by its value

std::string fill( std::string text ,
		  const std::map< std::string , std::string > & values ) {
 for( const auto & [ key , value ] : values )
  for( auto pos = text.find( key ) ; pos != std::string::npos ;
       pos = text.find( key , pos + value.size() ) )
   text.replace( pos , key.size() , value );
 return( text );
 }

/*--------------------------------------------------------------------------*/

#ifndef SMSpp_BUILD_CONFIG
 #define SMSpp_BUILD_CONFIG ""
#endif

/// the line that says how to get the class name of the record r, where the
/// tables have the module of r if built, by the ways of m: the row of the
/// channel, whose {module}, {target}, {acronym}, {tree}, {config},
/// {installer}, {without}, {channel} and {url} are replaced ({config} is
/// " --config <type>" with the type of the build of the core, so that a
/// generator of several configurations builds the module as the core, or
/// nothing if the type is not known; {without} the options of {installer}
/// that leave out the externals that the target needs, joined by " and "),
/// the row "<channel>+externals", if any, for a target that needs
/// externals at build time, the row "-" if there is no channel, the row
/// "@other" for a channel that has none, and the row "@none" for a module
/// that has no package where the action has {acronym}; the row "@url"
/// gives {url}. Without the ways, the line says no more than where the
/// class is and what it needs

std::string message( const std::string & name , const Record & r ,
		     bool built , const ClassMap & m ) {
 const auto pl = place();
 const std::string type = SMSpp_BUILD_CONFIG;
 const std::string config = type.empty() ? "" : " --config " + type;
 const auto ch = channel( pl );
 // the externals that the target needs, and those that the class needs at
 // run time only, without which the target is built all the same
 std::vector< std::string > ext , run;
 for( auto e : items( r.externals ) ) {
  std::string opt;
  ( at_run_time( e , opt ) ? run : ext ).push_back( e );
  }
 const std::string installer = on_windows() ? "INSTALL.ps1" : "INSTALL.sh";

 const auto way = [ & m ]( const std::string & key ) {
  const auto w = m.ways.find( key );
  return( ( w == m.ways.end() ) ? Way() : w->second );
  };
 const auto key = ch.empty() ? std::string( "-" ) : ch;
 const bool known = m.ways.count( key );
 auto row = way( known ? key : "@other" );
 if( known && ( ! ext.empty() ) && m.ways.count( key + "+externals" ) )
  row = way( key + "+externals" );
 std::string what = row.what;
 std::string action = row.action;
 if( ( r.acronym == "-" ) &&
     ( action.find( "{acronym}" ) != std::string::npos ) )
  action = way( "@none" ).action;

 // the options of the installer that leave out the externals (e.g., those
 // by which the installation of INSTALL.sh lacks the module)
 std::string without;
 for( std::size_t i = 0 ; i < ext.size() ; ++i ) {
  const auto & e = ext[ i ];
  without += ( i ? " and " : "" ) +
             ( on_windows() ? "-without" + std::string( 1 , ascii_upper(
				e[ 0 ] ) ) + e.substr( 1 ) : "--without-" + e );
  }

 std::string line = "SMSpp: " + name + " is in the ";
 if( built )
  line += "target {target} of the module {module}";
 else
  line += "module {module}";
 if( ! what.empty() )
  line += ", which " + what + ( built ? " has without it" :
                                        " does not have" );
 if( ! ( ext.empty() && run.empty() ) ) {
  line += " (it needs ";
  for( std::size_t i = 0 ; i < ext.size() ; ++i )
   line += ( i ? ", " : "" ) + ext[ i ];
  for( std::size_t i = 0 ; i < run.size() ; ++i )
   line += ( ( i || ( ! ext.empty() ) ) ? ", " : "" ) + run[ i ] +
           " at run time";
  line += ")";
  }
 if( ! action.empty() )
  line += "; " + action;
 if( r.access == "private" )
  line += " (the repository of {module} is private: ask for access to it)";

 return( fill( line , { { "{module}" , r.module } ,
			{ "{target}" , r.target } ,
			{ "{acronym}" , r.acronym } ,
			{ "{tree}" , quoted( pl.tree ) } ,
			{ "{config}" , config } ,
			{ "{installer}" , installer } ,
			{ "{without}" , without } ,
			{ "{channel}" , ch } ,
			{ "{url}" , way( "@url" ).what } } ) );
 }

/*--------------------------------------------------------------------------*/
/*----------------------------- THE RESOLVER -------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef SMSpp_CMAKE_COMMAND
 #define SMSpp_CMAKE_COMMAND ""
#endif

/// whether the resolver is on: the environment variable SMSpp_RESOLVE is
/// "on" or "1" (off by default)

bool resolver_on( void ) {
 const char * v = std::getenv( "SMSpp_RESOLVE" );
 return( v && ( ( std::string( v ) == "on" ) ||
		( std::string( v ) == "1" ) ) );
 }

/*--------------------------------------------------------------------------*/
/// whether the program runs under MPI, as the variables that the launchers
/// of Open MPI, MPICH, Intel MPI, MVAPICH and PMIx set tell: there the
/// processes of the run would each build, or wait for one another in a
/// collective, and the resolver only says how to get the module

bool under_mpi( void ) {
 for( const char * v : { "OMPI_COMM_WORLD_SIZE" , "PMI_SIZE" , "PMIX_RANK" ,
			 "MV2_COMM_WORLD_SIZE" , "MPI_LOCALNRANKS" ,
			 "I_MPI_HYDRA_TOPOLIB" } )
  if( std::getenv( v ) )
   return( true );
 return( false );
 }

/*--------------------------------------------------------------------------*/
/// the directory of the state of the user: XDG_STATE_HOME, or
/// ~/.local/state, or the directory of the temporary files if there is no
/// home (on Windows, LOCALAPPDATA); and the one of its data: XDG_DATA_HOME,
/// or ~/.local/share, or the same

fs::path user_dir( const char * xdg , const char * below ) {
 if( const char * x = std::getenv( xdg ) ; x && * x )
  return( x );
 if( const char * l = std::getenv( "LOCALAPPDATA" ) ; l && * l )
  return( l );
 if( const char * h = std::getenv( "HOME" ) ; h && * h )
  return( fs::path( h ) / ".local" / below );
 std::error_code ec;
 return( fs::temp_directory_path( ec ) );
 }

/// the file of the log of the resolver, smspp/smspp-resolve.log in the
/// directory of the state of the user

fs::path log_file( void ) {
 return( user_dir( "XDG_STATE_HOME" , "state" ) / "smspp" /
	 "smspp-resolve.log" );
 }

/// the prefix of the externals that the resolver installs,
/// smspp/externals in the directory of the data of the user

fs::path externals_root( void ) {
 return( user_dir( "XDG_DATA_HOME" , "share" ) / "smspp" / "externals" );
 }

/*--------------------------------------------------------------------------*/
/// the value of the entry name of the cache of CMake of the tree, empty if
/// it has none, and whether it has it

std::string cache_value( const fs::path & tree , const std::string & name ,
			 bool * has = nullptr ) {
 if( has )
  * has = false;
 std::ifstream f( tree / "CMakeCache.txt" );
 const std::string head = name + ":";
 for( std::string line ; std::getline( f , line ) ; ) {
  if( line.compare( 0 , head.size() , head ) != 0 )
   continue;
  const auto eq = line.find( '=' );
  if( eq == std::string::npos )
   return( "" );
  if( has )
   * has = true;
  auto v = line.substr( eq + 1 );
  if( ( ! v.empty() ) && ( v.back() == '\r' ) )
   v.pop_back();
  return( v );
  }
 return( "" );
 }

/// whether a value of the cache is true, as if() of CMake reads it

bool cache_true( std::string v ) {
 for( auto & c : v )
  c = ascii_upper( c );
 return( ( v == "1" ) || ( v == "ON" ) || ( v == "YES" ) ||
	 ( v == "TRUE" ) || ( v == "Y" ) );
 }

/*--------------------------------------------------------------------------*/
/// the stop that the program has asked for [see SMSpp_set_resolve_stop()],
/// and whether a command of the resolver has been cut by it in this run,
/// after which no other starts

struct Stop {
 std::atomic< bool ( * )( void ) > asked{ nullptr };
 std::atomic< bool > cut{ false };
 };

Stop & stop_state( void ) {
 static Stop * s = new Stop;
 return( * s );
 }

bool stop_asked( void ) {
 const auto f = stop_state().asked.load();
 return( f && f() );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- THE TABLES OF THE UMBRELLA ---------------------*/
/*--------------------------------------------------------------------------*/

/// the records of a table of the umbrella (packages.tsv, toolchains.tsv,
/// deps.tsv), each a map from the names of its fields to their values, the
/// names being those of the comment line whose first two are key and second
/// (e.g., "# name role apt ..."); a record goes on in the next line when it
/// ends with '\', and a field that a record lacks is missing in its map

using Table = std::vector< std::map< std::string , std::string > >;

Table read_table( const fs::path & file , const std::string & key ,
		  const std::string & second ) {
 Table t;
 std::vector< std::string > names;
 std::ifstream f( file );
 std::string rec;
 for( std::string line ; std::getline( f , line ) ; ) {
  if( ( ! line.empty() ) && ( line.back() == '\r' ) )
   line.pop_back();
  if( rec.empty() && ( line.empty() || ( line.front() == '#' ) ) ) {
   std::istringstream ls( line.empty() ? line : line.substr( 1 ) );
   std::vector< std::string > words;
   for( std::string w ; ls >> w ; )
    words.push_back( w );
   if( ( words.size() > 2 ) && ( words[ 0 ] == key ) &&
       ( words[ 1 ] == second ) )
    names = words;
   continue;
   }
  if( line.back() == '\\' ) {
   rec += line.substr( 0 , line.size() - 1 ) + " ";
   continue;
   }
  std::istringstream ls( rec + line );
  rec.clear();
  std::map< std::string , std::string > r;
  std::string v;
  for( std::size_t i = 0 ; ( i < names.size() ) && ( ls >> v ) ; ++i )
   r[ names[ i ] ] = v;
  if( ! r.empty() )
   t.push_back( std::move( r ) );
  }
 return( t );
 }

/// the field of a record of a table, empty if it lacks it or it is "-"

std::string field( const std::map< std::string , std::string > & r ,
		   const std::string & name ) {
 const auto it = r.find( name );
 return( ( ( it == r.end() ) || ( it->second == "-" ) ) ? std::string() :
	 it->second );
 }

/// the record of a table whose field key is value, nullptr if none

const std::map< std::string , std::string > * find_record(
 const Table & t , const std::string & key , const std::string & value ) {
 for( const auto & r : t )
  if( field( r , key ) == value )
   return( & r );
 return( nullptr );
 }

/*--------------------------------------------------------------------------*/
/*------------------------------ THE EXTERNALS -----------------------------*/
/*--------------------------------------------------------------------------*/

/// whether the core runs on macOS (by Boost.Predef, with no #ifdef)

constexpr bool on_macos( void ) {
 return( BOOST_OS_MACOS != 0 );
 }

/// the externals that the class of a record needs at build time

std::vector< std::string > build_externals( const Record & r ) {
 std::vector< std::string > v;
 for( auto e : items( r.externals ) ) {
  std::string opt;
  if( ! at_run_time( e , opt ) )
   v.push_back( e );
  }
 return( v );
 }

/// the jobs of a build, or of an installer: CMAKE_BUILD_PARALLEL_LEVEL if
/// it is set, else as many as the hardware has threads

std::string jobs( void ) {
 if( const char * j = std::getenv( "CMAKE_BUILD_PARALLEL_LEVEL" ) ;
     j && * j )
  return( j );
 return( std::to_string( std::max( 1u ,
				   std::thread::hardware_concurrency() ) ) );
 }

/// how the resolver installs an external: the installer of a module and
/// its arguments (the first being the name of the shell), the file of the
/// environment that it writes, or why it does not install it

struct Installer {
 std::vector< std::string > args;
 fs::path env;
 std::string why;
 };

/// the installer of the external e, as the tables of the umbrella of the
/// sources src say [see SMSpp_resolve_class()], for the core of the build
/// tree tree

Installer installer_of( const std::string & e , const fs::path & src ,
			const fs::path & tree ) {
 Installer in;
 const auto pk = read_table( src / "packages.tsv" , "name" , "role" );
 const auto rec = find_record( pk , "name" , e );
 if( ! rec ) {
  in.why = e + " is not in " + ( src / "packages.tsv" ).string();
  return( in );
  }

 // the toolchain of the core: the record of its system whose C++
 // compiler is the one of the cache, else the first one of its system,
 // whose manager names the column of packages.tsv
 const std::string os = on_windows() ? "windows" :
                        ( on_macos() ? "macos" : "linux" );
 const auto cxx = fs::path( cache_value( tree , "CMAKE_CXX_COMPILER" ) )
                   .filename().string();
 std::string key , manager;
 bool first = true;
 for( const auto & t : read_table( src / "toolchains.tsv" , "key" , "os" ) )
  if( field( t , "os" ) == os ) {
   if( first || ( ( ! cxx.empty() ) && ( field( t , "cxx" ) == cxx ) ) ) {
    manager = field( t , "manager" );
    if( ! first )
     key = field( t , "key" );
    }
   if( ( ! cxx.empty() ) && ( field( t , "cxx" ) == cxx ) ) {
    key = field( t , "key" );
    break;
    }
   first = false;
   }
 if( manager.empty() )
  manager = ( os == "linux" ) ? "apt" : ( ( os == "macos" ) ? "brew" :
						            "vcpkg" );

 const auto v = field( * rec , manager );
 if( v.empty() || ( v == "+" ) ) {
  in.why = e + " is not to be had by " + manager;
  return( in );
  }
 const auto slash = v.find( '/' );
 if( v.front() != '@' ) {
  in.why = e + " is installed by " + manager + " (" + v + ")";
  return( in );
  }
 if( slash == std::string::npos ) {
  in.why = "the record of " + e + " in packages.tsv names no installer";
  return( in );
  }
 if( field( * rec , "license" ) == "yes" ) {
  in.why = "installing " + e + " accepts its license, which only the user"
           " may do";
  return( in );
  }
 const auto module = v.substr( 1 , slash - 1 );
 auto what = v.substr( slash + 1 );
 std::string backend;
 if( const auto colon = what.find( ':' ) ; colon != std::string::npos ) {
  backend = what.substr( colon + 1 );
  what.resize( colon );
  }
 if( ! ( safe( module , false ) && safe( what , false ) &&
	 ( backend.empty() || safe( backend , false ) ) ) ) {
  in.why = "the installer of " + e + " in packages.tsv is not safe";
  return( in );
  }
 const auto script = src / module / "tools" / ( "install_" + what + ".sh" );
 std::error_code ec;
 if( ! fs::is_regular_file( script , ec ) ) {
  in.why = "the installer " + script.string() + " is not there";
  return( in );
  }

 auto dir = field( * rec , "dir" );
 if( dir.empty() )
  dir = e;
 in.env = externals_root() / ( "." + e + ".env" );
 in.args = { "bash" , script.string() ,
	     "--prefix=" + ( externals_root() / dir ).string() ,
	     "--env-file=" + in.env.string() , "--jobs=" + jobs() };
 if( ! backend.empty() )
  in.args.push_back( "--backend=" + backend );
 if( ! key.empty() )
  in.args.push_back( "--toolchain=" + key );
 // the version that the CI tests, i.e., the fallback of deps.tsv
 const auto dp = read_table( src / "deps.tsv" , "name" , "kind" );
 if( const auto d = find_record( dp , "name" , e ) ; d &&
     ( ! field( * d , "fallback" ).empty() ) )
  in.args.push_back( "--version=" + field( * d , "fallback" ) );
 return( in );
 }

/*--------------------------------------------------------------------------*/
/*----------------------------- THE TRUST ----------------------------------*/
/*--------------------------------------------------------------------------*/

/// the modules of the record r, i.e., its own and those it needs, also
/// through the modules they need, as the map says

std::vector< std::string > modules_of( const Record & r ,
				       const ClassMap & m ) {
 std::vector< std::string > mods = { r.module };
 for( std::size_t i = 0 ; i < mods.size() ; ++i )
  for( const auto & [ name , o ] : m.records )
   if( o.module == mods[ i ] ) {
    for( const auto & n : items( o.needs ) )
     if( std::find( mods.begin() , mods.end() , n ) == mods.end() )
      mods.push_back( n );
    break;
    }
 return( mods );
 }

/// the file config of the directory of git of the checkout dir, whose
/// .git is that directory or, for a submodule, a file "gitdir: <dir>";
/// empty if it has none

fs::path git_config_of( const fs::path & dir ) {
 std::error_code ec;
 const auto git = dir / ".git";
 if( fs::is_directory( git , ec ) )
  return( git / "config" );
 std::ifstream f( git );
 std::string line;
 if( ! std::getline( f , line ) || ( line.compare( 0 , 8 , "gitdir: " ) ) )
  return( fs::path() );
 line.erase( 0 , 8 );
 while( ( ! line.empty() ) && ascii_space( line.back() ) )
  line.pop_back();
 const fs::path g( line );
 return( ( g.is_absolute() ? g : dir / g ) / "config" );
 }

/// why the resolver may not build in the tree of pl the modules mods, or an
/// empty string if it may: the tree, and the sources of the umbrella whose
/// CMake code its build runs, must be closed to the others (as the loader
/// wants the directories of the tables [see SMSFactoryDir.h]), up to the
/// prefix of the installation that holds the tree, if any; the directories
/// from their real paths up to the root must belong to the user or to root,
/// with no group but a trusted one that may write in them [see
/// SMSpp_path_owner_untrusted()], and so must the CMakeLists.txt and the
/// config of git of the umbrella, of SMS++ and of the modules, which no
/// other may write either

std::string untrusted( const Place & pl ,
		       const std::vector< std::string > & mods ) {
 const auto anchor = pl.root.empty() ? pl.tree : pl.root;
 std::vector< fs::path > dirs = { pl.tree };
 const fs::path src = cache_value( pl.tree , "CMAKE_HOME_DIRECTORY" );
 if( ! src.empty() )
  dirs.push_back( src );
 for( const auto & d : dirs ) {
  if( const auto o = open_up_to( d , anchor ) ; ! o.empty() )
   return( "others may write in " + o.string() + " (closed by: " +
	   SMSpp_dir_closing_command( o ) + ")" );
  if( const auto r = replaced_through( d ) ; ! r.empty() )
   return( "others may replace " + d.string() + " through " + r.string() +
	   " (closed by: " + SMSpp_dir_closing_command( r ) + ")" );
  if( const auto why = owner_untrusted_up( d ) ; ! why.empty() )
   return( why );
  }
 if( src.empty() )
  return( "" );

 std::vector< fs::path > checkouts = { src , src / "SMS++" };
 for( const auto & m : mods )
  checkouts.push_back( src / m );
 for( const auto & c : checkouts )
  for( const auto & f : { c / "CMakeLists.txt" , git_config_of( c ) } ) {
   std::error_code ec;
   if( f.empty() || ( ! fs::exists( f , ec ) ) )
    continue;
   const auto real = fs::canonical( f , ec );
   if( ec )
    continue;
   const auto s = fs::status( real , ec );
   if( ( ! ec ) && ( ( s.permissions() & fs::perms::others_write ) !=
		     fs::perms::none ) )
    return( "others may write in " + real.string() );
   if( const auto why = SMSpp_path_owner_untrusted( real ) ; ! why.empty() )
    return( why );
   if( const auto why = owner_untrusted_up( real.parent_path() ) ;
       ! why.empty() )
    return( why );
   }
 return( "" );
 }

/*--------------------------------------------------------------------------*/
/*----------------------------- THE JOURNAL --------------------------------*/
/*--------------------------------------------------------------------------*/

/// the journal of a resolution in a tree, smspp-resolve.journal next to
/// its lock, one line "<key> <value>" per entry: who writes it (host, boot,
/// pid and start of the process), what it builds (class, module) and the
/// entry of the option of the module in the cache as it was (was, "@unset"
/// if missing), and, while a command runs, its group (command, the
/// identifier and the start of its leader), or cut if the program has
/// stopped one; written by a temporary file and a rename, so that a reader
/// never sees half of it

struct Journal {
 fs::path file;
 std::map< std::string , std::string > entries;

 bool write( void ) const {
  const auto tmp = fs::path( file.string() + ".tmp" );
  {
   std::ofstream f( tmp , std::ios::trunc );
   for( const auto & [ k , v ] : entries )
    f << k << " " << v << "\n";
   if( ! ( f.flush() ) )
    return( false );
   }
  std::error_code ec;
  fs::rename( tmp , file , ec );
  return( ! ec );
  }

 void read( void ) {
  entries.clear();
  std::ifstream f( file );
  for( std::string line ; std::getline( f , line ) ; ) {
   const auto sp = line.find( ' ' );
   if( sp != std::string::npos )
    entries[ line.substr( 0 , sp ) ] = line.substr( sp + 1 );
   }
  }

 std::string get( const std::string & k ) const {
  const auto it = entries.find( k );
  return( it == entries.end() ? std::string() : it->second );
  }

 void remove( void ) const {
  std::error_code ec;
  fs::remove( file , ec );
  }
 };

/// whether the process that has written the journal j is gone: another
/// boot, or no process with its identifier and its start time; false if
/// this cannot be told (e.g., the journal of another host)

bool writer_gone( const Journal & j ) {
 if( j.get( "host" ) != SMSpp_host_id() )
  return( false );
 const auto boot = SMSpp_boot_id();
 if( ( boot != "-" ) && ( j.get( "boot" ) != "-" ) &&
     ( j.get( "boot" ) != boot ) )
  return( true );
 const auto start = SMSpp_process_start( std::atol(
					    j.get( "pid" ).c_str() ) );
 return( ( start != "-" ) && ( start != j.get( "start" ) ) );
 }

/*--------------------------------------------------------------------------*/
/// runs a command of the resolver, its output appended to the log, with
/// the environment of the program but SMSpp_RESOLVE, no prompt of git, the
/// grace of the stop, and the command marked in the journal j while it
/// runs; returns an empty string if it succeeds, why it has failed
/// otherwise; a command that the program stops is recorded as cut in the
/// journal, which is kept for the next resolution in the tree, and no other
/// command starts in this run

std::string run_logged( const fs::path & program ,
			const std::vector< std::string > & args ,
			std::ofstream & log , std::chrono::minutes timeout ,
			Journal & j ,
			std::chrono::seconds grace = std::chrono::seconds( 5 ) )
{
 if( stop_state().cut )
  return( "a command of the resolver has been stopped in this run" );
 SMSppRunner::Options o;
 for( auto & e : SMSppRunner::environment() )
  if( ( e.compare( 0 , 14 , "SMSpp_RESOLVE=" ) != 0 ) &&
      ( e.compare( 0 , 20 , "GIT_TERMINAL_PROMPT=" ) != 0 ) )
   o.environment.push_back( std::move( e ) );
 o.environment.push_back( "GIT_TERMINAL_PROMPT=0" );
 o.timeout = timeout;
 o.grace = grace;
 o.output = [ & log ]( const char * b , std::size_t n ) {
  log.write( b , std::streamsize( n ) );
  log.flush();
  };
 o.stop = stop_asked;
 // a command that no mark names could outlive the program unseen
 o.started = [ & j ]( long pid ) {
  j.entries[ "command" ] = std::to_string( pid ) + " " +
                           SMSpp_process_start( pid );
  return( j.write() );
  };
 log << "$";
 for( const auto & a : args )
  log << " " << a;
 log << std::endl;
 const auto r = SMSppRunner::run( program , args , o );
 const std::string what = args[ 0 ] + ( ( args[ 0 ] == "cmake" ) ?
					" " + args[ 1 ] : std::string() );
 if( r.status == SMSppRunner::Status::stopped ) {
  stop_state().cut = true;
  j.entries.erase( "command" );
  j.entries[ "cut" ] = "yes";
  j.write();
  return( what + " has been stopped by the program" );
  }
 j.entries.erase( "command" );
 j.write();
 switch( r.status ) {
  case( SMSppRunner::Status::exited ):
   if( r.code == 0 )
    return( "" );
   return( what + " has exited with " + std::to_string( r.code ) );
  case( SMSppRunner::Status::signaled ):
   return( what + " has ended by the signal " + std::to_string( r.code ) );
  case( SMSppRunner::Status::timed_out ):
   return( what + " has not ended in " +
	   std::to_string( timeout.count() ) + " minutes" );
  case( SMSppRunner::Status::not_started ):
   return( what + " could not start: " + r.error );
  default:
   return( what + " has ended in an unknown way" );
  }
 }

/*--------------------------------------------------------------------------*/
/// what the journal of an earlier resolution in the tree of pl asks, run
/// under the lock of the tree: nothing if there is none, or if its writer
/// is alive and has not been stopped (its build goes on); else the group of
/// a command it has left running is killed, and, unless the tables now
/// have its class, the option of its module is put back as it was (off if
/// it was missing) by a configuration, and the journal is removed. Returns
/// an empty string if the tree may be built in, why not otherwise.

std::string recover( const Place & pl , const fs::path & cmake ,
		     std::ofstream & log ) {
 Journal j{ pl.tree / "smspp-resolve.journal" , {} };
 std::error_code ec;
 if( ! fs::exists( j.file , ec ) )
  return( "" );
 j.read();
 const bool gone = writer_gone( j );
 if( ( ! gone ) && ( j.get( "cut" ) != "yes" ) ) {
  if( j.get( "host" ) != SMSpp_host_id() )
   return( "the resolution of " + j.get( "class" ) + " by the host " +
	   j.get( "host" ) + " has left " + j.file.string() +
	   ", which only that host can judge" );
  return( "the process " + j.get( "pid" ) + " of this host is building " +
	  j.get( "module" ) + " in the tree, by " + j.file.string() );
  }
 log << "SMSpp: the resolution of " << j.get( "class" ) << " by the process "
     << j.get( "pid" ) << " has not ended, and is undone" << std::endl;

 // the group of its command, if still there: its leader has the start
 // time of the mark
 if( const auto c = j.get( "command" ) ; ! c.empty() ) {
  std::istringstream cs( c );
  long pg = 0;
  std::string st;
  if( ( cs >> pg >> st ) && ( st != "-" ) && ( pg > 1 ) ) {
   for( int i = 0 ; ( i < 100 ) && ( SMSpp_process_start( pg ) == st ) ;
	++i ) {
    SMSpp_kill_group( pg );
    std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
    }
   if( SMSpp_process_start( pg ) == st )
    return( "the command " + std::to_string( pg ) + " of an earlier "
	    "resolution does not end" );
   }
  }

 // its module complete: the tables have its class
 {
  std::unique_lock< std::shared_mutex > lock( SMSpp_factory_mutex() );
  auto & p = plugins();
  p.table.clear();
  p.refused.clear();
  p.stale.clear();
  read_tables( p );
  p.read = true;
  if( p.table.count( j.get( "class" ) ) ) {
   j.remove();
   return( "" );
   }
  }

 const auto module = j.get( "module" );
 if( ! safe( module , false ) )
  return( j.file.string() + " names no module" );
 auto was = j.get( "was" );
 if( ( was == "@unset" ) || ( ! cache_true( was ) ) )
  was = "OFF";
 Journal none{ j.file , j.entries };
 none.entries.erase( "command" );
 if( const auto why = run_logged( cmake , { "cmake" , "-DBUILD_" + module +
					    "=" + was , pl.tree.string() } ,
				  log , std::chrono::minutes( 30 ) , none ) ;
     ! why.empty() )
  return( "the option of " + module + " cannot be put back: " + why );
 j.remove();
 return( "" );
 }

/*--------------------------------------------------------------------------*/
/// the modules that the resolver has tried in this run, built or not, with
/// their lock, which is also held while one is built, so that the threads
/// of the program build one module at a time

struct Tried {
 std::mutex mutex;
 std::set< std::string > modules;
 };

Tried & tried( void ) {
 static Tried * t = new Tried;
 return( * t );
 }

/*--------------------------------------------------------------------------*/
/// why the resolver may not build the module of the record r from the core
/// of pl, whose channel is ch, or an empty string if it may

std::string cannot_build( const Record & r , const ClassMap & m ,
			  const Place & pl , const std::string & ch ) {
 if( ( ch != "tree" ) && ( ch != "install" ) )
  return( "the resolver builds only in a build tree of the umbrella or in"
	  " the installation of INSTALL.sh" );
 if( pl.tree.empty() || pl.fixed )
  return( "the core is not in a build tree" );
 if( on_windows() )
  return( "the resolver does not build on Windows yet" );
 if( under_mpi() )
  return( "the program runs under MPI" );
 if( stop_state().cut )
  return( "a command of the resolver has been stopped in this run" );
 return( untrusted( pl , modules_of( r , m ) ) );
 }

/*--------------------------------------------------------------------------*/
/// builds the module of the record r in the build tree of the umbrella
/// that the core of pl comes from (channel "tree"), or in the one of the
/// installation of INSTALL.sh that holds it (channel "install"), which it
/// then installs, as the line of the channel would: the option of the
/// module turned on, its target built (with the installation, all of the
/// module), and the tables read again; if they lack the class and it needs
/// externals at build time, these are installed by the installers of the
/// modules and the module is configured and built again; the option is
/// turned off again if this fails, when it was off. Only one process builds
/// in a tree at a time, by a lock on a file of the tree, and a journal
/// next to it tells the next one what to undo if this one dies. Returns an
/// empty string if the target has been built, why it has not otherwise.

std::string build_module( const std::string & name , const Record & r ,
			  bool built , const Place & pl ,
			  const std::string & ch , const ClassMap & m ) {
 if( const auto why = cannot_build( r , m , pl , ch ) ; ! why.empty() )
  return( why );

 auto & t = tried();
 std::lock_guard< std::mutex > guard( t.mutex );
 if( ! t.modules.insert( r.module ).second )
  return( "the module " + r.module + " has already been tried in this run" );

 fs::path cmake = SMSpp_CMAKE_COMMAND;
 std::error_code ec;
 if( cmake.empty() || ( ! fs::exists( cmake , ec ) ) )
  cmake = SMSppRunner::search_path( "cmake" );
 if( cmake.empty() )
  return( "cmake is not found" );

 const auto logf = log_file();
 fs::create_directories( logf.parent_path() , ec );
 std::ofstream log( logf , std::ios::app );
 const auto now = std::time( nullptr );
 log << "\n" << std::ctime( & now ) << "SMSpp: " << name << " of the module "
     << r.module << ", in " << pl.tree.string() << std::endl;
 std::cerr << "SMSpp: building the module " << r.module << " for " << name
	   << " (log in " << logf.string() << ")" << std::endl;

 // one process at a time in the tree, waiting for the lock as long as the
 // program does not ask to stop
 const auto lockf = pl.tree / ".smspp-resolve.lock";
 { std::ofstream touch( lockf , std::ios::app ); }
 boost::interprocess::file_lock flock;
 try {
  boost::interprocess::file_lock l( lockf.c_str() );
  flock.swap( l );
  while( ! flock.try_lock() ) {
   if( stop_asked() )
    return( "the program has asked to stop while " + lockf.string() +
	    " was held by another" );
   std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
   }
  }
 catch( const std::exception & e ) {
  return( "the lock " + lockf.string() + " cannot be taken: " + e.what() );
  }
 struct Unlock {
  boost::interprocess::file_lock & l;
  ~Unlock() { try { l.unlock(); } catch( ... ) {} }
  } unlock{ flock };

 if( const auto why = recover( pl , cmake , log ) ; ! why.empty() )
  return( why );

 const std::string tree = pl.tree.string();
 const std::string type = SMSpp_BUILD_CONFIG;
 const std::string option = "BUILD_" + r.module;
 bool had = false;
 const auto value = cache_value( pl.tree , option , & had );
 const bool was_on = had && cache_true( value );

 // the journal, before the first command that changes the tree
 const auto self = SMSpp_process_id();
 Journal j{ pl.tree / "smspp-resolve.journal" ,
	    { { "host" , SMSpp_host_id() } , { "boot" , SMSpp_boot_id() } ,
	      { "pid" , std::to_string( self ) } ,
	      { "start" , SMSpp_process_start( self ) } ,
	      { "class" , name } , { "module" , r.module } ,
	      { "was" , had ? ( value.empty() ? "OFF" : value ) :
		              "@unset" } } };
 if( ! j.write() )
  return( "the journal " + j.file.string() + " cannot be written" );

 // a failure that the program has not stopped puts the option back
 const auto fail = [ & ]( const std::string & why ) {
  if( ! stop_state().cut ) {
   if( ! was_on )
    run_logged( cmake , { "cmake" , "-D" + option + "=OFF" , tree } , log ,
		std::chrono::minutes( 30 ) , j );
   j.remove();
   }
  return( why );
  };
 const auto configure = [ & ]( const std::vector< std::string > & defs ) {
  std::vector< std::string > c = { "cmake" , "-D" + option + "=ON" };
  c.insert( c.end() , defs.begin() , defs.end() );
  c.push_back( tree );
  return( run_logged( cmake , c , log , std::chrono::minutes( 30 ) , j ) );
  };
 const auto build = [ & ]( void ) {
  std::vector< std::string > b = { "cmake" , "--build" , tree };
  if( ! type.empty() ) {
   b.push_back( "--config" );
   b.push_back( type );
   }
  b.push_back( "--target" );
  b.push_back( ( ch == "install" ) ? r.module + "_all" : r.target );
  b.push_back( "--parallel" );
  b.push_back( jobs() );
  return( run_logged( cmake , b , log , std::chrono::minutes( 120 ) , j ) );
  };
 // whether the tables, read again, now have the class
 const auto tabled = [ & ]( void ) {
  std::unique_lock< std::shared_mutex > lock( SMSpp_factory_mutex() );
  auto & p = plugins();
  p.table.clear();
  p.refused.clear();
  p.stale.clear();
  read_tables( p );
  p.read = true;
  return( p.table.count( name ) > 0 );
  };

 // the option of the module, which also clones its submodule if missing
 if( ! ( built && was_on ) )
  if( const auto why = configure( {} ) ; ! why.empty() )
   return( fail( why ) );
 const auto built_why = build();

 // the externals that the target needs at build time, by the installers
 // of the modules, after which the module is configured and built again:
 // without them, the target is not there, or it lacks the class
 if( ( ch != "install" ) && ( ( ! built_why.empty() ) || ( ! tabled() ) ) ) {
  const auto ext = build_externals( r );
  if( ext.empty() )
   return( fail( built_why.empty() ? "the build has not given " + name +
				     " (see the log)" : built_why ) );
  if( stop_state().cut )
   return( fail( built_why ) );
  const fs::path src = cache_value( pl.tree , "CMAKE_HOME_DIRECTORY" );
  std::vector< std::string > defs;
  for( const auto & e : ext ) {
   const auto in = installer_of( e , src , pl.tree );
   if( ! in.why.empty() )
    return( fail( name + " needs " + e + ", but " + in.why ) );
   fs::create_directories( in.env.parent_path() , ec );
   fs::remove( in.env , ec );
   const auto bash = SMSppRunner::search_path( "bash" );
   if( bash.empty() )
    return( fail( "bash is not found" ) );
   std::cerr << "SMSpp: installing " << e << " for " << name << " in "
	     << externals_root().string() << std::endl;
   // an installer may be inside a transaction that it undoes on SIGTERM
   if( const auto why = run_logged( bash , in.args , log ,
				    std::chrono::minutes( 120 ) , j ,
				    std::chrono::seconds( 60 ) ) ;
       ! why.empty() )
    return( fail( ( why.find( "exited with 3" ) != std::string::npos ) ?
		  "the installer of " + e + " cannot install it here" :
		  "the installer of " + e + ": " + why ) );
   std::ifstream envf( in.env );
   bool root = false;
   for( std::string line ; std::getline( envf , line ) ; ) {
    const auto eq = line.find( '=' );
    if( ( eq == std::string::npos ) || ( eq < 5 ) ||
	( line.compare( eq - 5 , 5 , "_ROOT" ) != 0 ) )
     continue;
    defs.push_back( "-D" + line );
    root = true;
    }
   if( ! root )
    return( fail( "the installer of " + e + " has not said where it is" ) );
   }
  if( const auto why = configure( defs ) ; ! why.empty() )
   return( fail( why ) );
  if( const auto why = build() ; ! why.empty() )
   return( fail( why ) );
  }
 else if( ! built_why.empty() )
  return( fail( built_why ) );

 if( ch == "install" ) {
  std::vector< std::string > i = { "cmake" , "--install" ,
				   ( pl.tree / r.module ).string() };
  if( ! type.empty() ) {
   i.push_back( "--config" );
   i.push_back( type );
   }
  if( const auto why = run_logged( cmake , i , log ,
				   std::chrono::minutes( 30 ) , j ) ;
      ! why.empty() )
   return( fail( why ) );
  }

 if( ! tabled() )
  return( fail( "the build has not given " + name + " (see the log)" ) );
 j.remove();
 log << "SMSpp: built " << r.module << std::endl;
 std::cerr << "SMSpp: built " << r.module << "; the times of this run "
	   << "include the build" << std::endl;
 return( "" );
 }

/*--------------------------------------------------------------------------*/
/// the record of the map of the class name, read under the lock of the map
/// (which the caller holds), nullptr if none

const Record * record_of( ClassMap & m , const std::string & name ) {
 if( ! m.read ) {
  read_map( m );
  m.read = true;
  }
 const auto it = m.records.find( name );
 return( it == m.records.end() ? nullptr : & it->second );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/

void SMSpp_di_unipi_it::SMSpp_set_resolve_stop( bool ( * stop )( void ) )
{
 stop_state().asked = stop;
 }

/*--------------------------------------------------------------------------*/

bool SMSpp_di_unipi_it::SMSpp_resolvable( const std::string & classname )
{
 if( ! resolver_on() )
  return( false );
 auto & m = class_map();
 std::unique_lock< std::mutex > lock( m.mutex );
 const auto r = record_of( m , classname );
 if( ! r )
  return( false );
 const auto pl = place();
 if( ! cannot_build( * r , m , pl , channel( pl ) ).empty() )
  return( false );
 {
  auto & t = tried();
  std::lock_guard< std::mutex > guard( t.mutex );
  if( t.modules.count( r->module ) )
   return( false );
  }
 const fs::path src = cache_value( pl.tree , "CMAKE_HOME_DIRECTORY" );
 for( const auto & e : build_externals( * r ) )
  if( ! installer_of( e , src , pl.tree ).why.empty() )
   return( false );
 return( true );
 }

/*--------------------------------------------------------------------------*/

bool SMSpp_di_unipi_it::SMSpp_resolve_class( const std::string & classname )
{
 // the module is built if the tables have another class of it: they are
 // read under the lock of the factories
 std::vector< std::string > tabled;
 {
  std::unique_lock< std::shared_mutex > lock( SMSpp_factory_mutex() );
  auto & p = plugins();
  if( ! p.read ) {
   read_tables( p );
   p.read = true;
   }
  // a class of the tables is not one that its module lacks
  if( p.table.count( classname ) )
   return( false );
  for( const auto & t : p.table )
   tabled.push_back( t.first );
  }

 auto & m = class_map();
 std::unique_lock< std::mutex > lock( m.mutex );
 const auto r = record_of( m , classname );
 if( ( ! r ) || ( ! m.said.insert( classname ).second ) )
  return( false );

 bool built = false;
 for( const auto & t : tabled )
  if( const auto o = m.records.find( t ) ; ( o != m.records.end() ) &&
      ( o->second.module == r->module ) )
   built = true;

 // the resolver, if it is on, builds the module, and the plugin that has
 // the class is then loaded (out of the lock of the map, which a class
 // that the plugin creates when loaded could need)
 std::string why;
 if( resolver_on() ) {
  const auto pl = place();
  why = build_module( classname , * r , built , pl , channel( pl ) , m );
  if( why.empty() ) {
   lock.unlock();
   SMSpp_load_plugin( classname );
   return( true );
   }
  }

 std::cerr << message( classname , * r , built , m ) << std::endl;
 if( ! why.empty() )
  std::cerr << "SMSpp: not built by SMSpp_RESOLVE, since " << why
	    << std::endl;
 return( false );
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
