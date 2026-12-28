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
#include "details/SMSppRunner.h"

#include <boost/dll/runtime_symbol_info.hpp>
#include <boost/dll/shared_library.hpp>
#include <boost/interprocess/sync/file_lock.hpp>

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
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
 /// class -> the directory open to others by which its table is not read
 std::map< std::string , fs::path > refused;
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
/// (or one above it), could name a library of anyone, and the classes it
/// names are only kept with the directory open to others, to tell why they
/// are not there, and so are those of a table of another core, with its
/// core [see other_core()]

void read_tables( Plugins & p ) {
 for( auto & [ d , open ] : plugin_dirs() ) {
  if( open.empty() && SMSpp_dir_open_to_others( d ) )
   open = d;
  if( open.empty() )
   open = replaced_through( d );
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
    if( ! open.empty() )
     p.refused.emplace( name , open );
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
			      " is only in tables that are not read, since"
			      " others may write in " +
			      r->second.string() + " (closed by: " +
			      SMSpp_dir_closing_command( r->second ) + ")" ) );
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
/// one above them), without the records whose fields are not safe(), and
/// the ways of the channels of channels.tsv next to it

void read_map( ClassMap & m ) {
 for( const auto & [ d , open ] : plugin_dirs() ) {
  if( ( ! open.empty() ) || SMSpp_dir_open_to_others( d ) ||
      SMSpp_dir_open_to_others( d / "smspp" ) ||
      ( ! replaced_through( d / "smspp" ).empty() ) )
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
/// the file of the log of the resolver: smspp/smspp-resolve.log in
/// XDG_STATE_HOME, or in ~/.local/state, or in the directory of the
/// temporary files if there is no home (on Windows, LOCALAPPDATA)

fs::path log_file( void ) {
 fs::path dir;
 if( const char * x = std::getenv( "XDG_STATE_HOME" ) ; x && * x )
  dir = x;
 else if( const char * l = std::getenv( "LOCALAPPDATA" ) ; l && * l )
  dir = l;
 else if( const char * h = std::getenv( "HOME" ) ; h && * h )
  dir = fs::path( h ) / ".local" / "state";
 else {
  std::error_code ec;
  dir = fs::temp_directory_path( ec );
  }
 return( dir / "smspp" / "smspp-resolve.log" );
 }

/*--------------------------------------------------------------------------*/
/// the value of the entry name of the cache of CMake of the tree, empty if
/// it has none

std::string cache_value( const fs::path & tree , const std::string & name ) {
 std::ifstream f( tree / "CMakeCache.txt" );
 const std::string head = name + ":";
 for( std::string line ; std::getline( f , line ) ; ) {
  if( line.compare( 0 , head.size() , head ) != 0 )
   continue;
  const auto eq = line.find( '=' );
  if( eq == std::string::npos )
   return( "" );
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
/// why the resolver may not build in the tree of pl, or an empty string if
/// it may: the tree, and the sources of the umbrella whose CMake code its
/// build runs, must be closed to the others (as the loader wants the
/// directories of the tables [see SMSFactoryDir.h]), up to the prefix of
/// the installation that holds the tree, if any

std::string untrusted( const Place & pl ) {
 const auto anchor = pl.root.empty() ? pl.tree : pl.root;
 std::vector< fs::path > dirs = { pl.tree };
 if( const auto src = cache_value( pl.tree , "CMAKE_HOME_DIRECTORY" ) ;
     ! src.empty() )
  dirs.push_back( src );
 for( const auto & d : dirs ) {
  if( const auto o = open_up_to( d , anchor ) ; ! o.empty() )
   return( "others may write in " + o.string() + " (closed by: " +
	   SMSpp_dir_closing_command( o ) + ")" );
  if( const auto r = replaced_through( d ) ; ! r.empty() )
   return( "others may replace " + d.string() + " through " + r.string() +
	   " (closed by: " + SMSpp_dir_closing_command( r ) + ")" );
  }
 return( "" );
 }

/*--------------------------------------------------------------------------*/
/// runs a command of the resolver, its output appended to the log, with
/// the environment of the program but SMSpp_RESOLVE, and no prompt of git;
/// returns an empty string if it succeeds, why it has failed otherwise

std::string run_logged( const fs::path & program ,
			const std::vector< std::string > & args ,
			std::ofstream & log , std::chrono::minutes timeout ) {
 SMSppRunner::Options o;
 for( auto & e : SMSppRunner::environment() )
  if( ( e.compare( 0 , 14 , "SMSpp_RESOLVE=" ) != 0 ) &&
      ( e.compare( 0 , 20 , "GIT_TERMINAL_PROMPT=" ) != 0 ) )
   o.environment.push_back( std::move( e ) );
 o.environment.push_back( "GIT_TERMINAL_PROMPT=0" );
 o.timeout = timeout;
 o.output = [ & log ]( const char * b , std::size_t n ) {
  log.write( b , std::streamsize( n ) );
  log.flush();
  };
 log << "$";
 for( const auto & a : args )
  log << " " << a;
 log << std::endl;
 const auto r = SMSppRunner::run( program , args , o );
 switch( r.status ) {
  case( SMSppRunner::Status::exited ):
   if( r.code == 0 )
    return( "" );
   return( args[ 1 ] + " " + args[ 2 ] + " has exited with " +
	   std::to_string( r.code ) );
  case( SMSppRunner::Status::signaled ):
   return( "cmake has ended by the signal " + std::to_string( r.code ) );
  case( SMSppRunner::Status::timed_out ):
   return( "cmake has not ended in " +
	   std::to_string( timeout.count() ) + " minutes" );
  case( SMSppRunner::Status::not_started ):
   return( "cmake could not start: " + r.error );
  default:
   return( "cmake has ended in an unknown way" );
  }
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
/// builds the module of the record r in the build tree of the umbrella
/// that the core of pl comes from (channel "tree"), or in the one of the
/// installation of INSTALL.sh that holds it (channel "install"), which it
/// then installs, as the line of the channel would: the option of the
/// module turned on (and off again if the configuration fails, when it was
/// off), its target built (with the installation, all of the module), and
/// the tables read again. Only one process builds in a tree at a time, by
/// a lock on a file of the tree. Returns an empty string if the target has
/// been built, why it has not otherwise.

std::string build_module( const std::string & name , const Record & r ,
			  bool built , const Place & pl ,
			  const std::string & ch ) {
 if( ( ch != "tree" ) && ( ch != "install" ) )
  return( "the resolver builds only in a build tree of the umbrella or in"
	  " the installation of INSTALL.sh" );
 if( pl.tree.empty() || pl.fixed )
  return( "the core is not in a build tree" );
 if( on_windows() )
  return( "the resolver does not build on Windows yet" );
 if( under_mpi() )
  return( "the program runs under MPI" );
 if( const auto why = untrusted( pl ) ; ! why.empty() )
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

 // one process at a time in the tree
 const auto lockf = pl.tree / ".smspp-resolve.lock";
 { std::ofstream touch( lockf , std::ios::app ); }
 boost::interprocess::file_lock flock;
 try {
  boost::interprocess::file_lock l( lockf.c_str() );
  flock.swap( l );
  flock.lock();
  }
 catch( const std::exception & e ) {
  return( "the lock " + lockf.string() + " cannot be taken: " + e.what() );
  }
 struct Unlock {
  boost::interprocess::file_lock & l;
  ~Unlock() { try { l.unlock(); } catch( ... ) {} }
  } unlock{ flock };

 const std::string tree = pl.tree.string();
 const std::string type = SMSpp_BUILD_CONFIG;
 const std::string option = "BUILD_" + r.module;
 const bool was_on = cache_true( cache_value( pl.tree , option ) );

 // the option of the module, which also clones its submodule if missing
 if( ! ( built && was_on ) ) {
  auto why = run_logged( cmake , { "cmake" , "-D" + option + "=ON" , tree } ,
			 log , std::chrono::minutes( 30 ) );
  if( ! why.empty() ) {
   if( ! was_on )
    run_logged( cmake , { "cmake" , "-D" + option + "=OFF" , tree } , log ,
		std::chrono::minutes( 30 ) );
   return( why );
   }
  }

 // the target, or the whole module if it is then installed, with the
 // jobs of CMAKE_BUILD_PARALLEL_LEVEL if it is set, else as many as the
 // hardware has threads
 std::vector< std::string > b = { "cmake" , "--build" , tree };
 if( ! type.empty() ) {
  b.push_back( "--config" );
  b.push_back( type );
  }
 b.push_back( "--target" );
 b.push_back( ( ch == "install" ) ? r.module + "_all" : r.target );
 b.push_back( "--parallel" );
 if( ! std::getenv( "CMAKE_BUILD_PARALLEL_LEVEL" ) )
  b.push_back( std::to_string(
		 std::max( 1u , std::thread::hardware_concurrency() ) ) );
 if( const auto why = run_logged( cmake , b , log ,
				  std::chrono::minutes( 120 ) ) ;
     ! why.empty() )
  return( why );

 if( ch == "install" ) {
  std::vector< std::string > i = { "cmake" , "--install" ,
				   ( pl.tree / r.module ).string() };
  if( ! type.empty() ) {
   i.push_back( "--config" );
   i.push_back( type );
   }
  if( const auto why = run_logged( cmake , i , log ,
				   std::chrono::minutes( 30 ) ) ;
      ! why.empty() )
   return( why );
  }

 // the tables, read again, which now have the module
 {
  std::unique_lock< std::shared_mutex > lock( SMSpp_factory_mutex() );
  auto & p = plugins();
  p.table.clear();
  p.refused.clear();
  p.stale.clear();
  read_tables( p );
  p.read = true;
  if( ! p.table.count( name ) )
   return( "the build has not given " + name + " (see the log)" );
  }
 log << "SMSpp: built " << r.module << std::endl;
 std::cerr << "SMSpp: built " << r.module << "; the times of this run "
	   << "include the build" << std::endl;
 return( "" );
 }

}  // end( namespace )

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
 if( ! m.read ) {
  read_map( m );
  m.read = true;
  }
 const auto it = m.records.find( classname );
 if( ( it == m.records.end() ) || ( ! m.said.insert( classname ).second ) )
  return( false );

 bool built = false;
 for( const auto & t : tabled )
  if( const auto o = m.records.find( t ) ; ( o != m.records.end() ) &&
      ( o->second.module == it->second.module ) )
   built = true;

 // the resolver, if it is on, builds the module, and the plugin that has
 // the class is then loaded (out of the lock of the map, which a class
 // that the plugin creates when loaded could need)
 std::string why;
 if( resolver_on() ) {
  const auto pl = place();
  why = build_module( classname , it->second , built , pl , channel( pl ) );
  if( why.empty() ) {
   lock.unlock();
   SMSpp_load_plugin( classname );
   return( true );
   }
  }

 std::cerr << message( classname , it->second , built , m ) << std::endl;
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
