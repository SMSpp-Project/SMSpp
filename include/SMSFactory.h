/*--------------------------------------------------------------------------*/
/*--------------------------- File SMSFactory.h ----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file with the macros that insert a class in the factory of its
 * base class (SMSpp_insert_in_factory_h and SMSpp_insert_in_factory_cpp_*),
 * and the few helpers they use.
 *
 * \author Rafael Durbano Lobato \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Kostas Tavlaridis-Gyparakis \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Rafael Durbano Lobato, Antonio Frangioni
 */
/*--------------------------------------------------------------------------*/
/*------------------------------ DEFINITIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __SMSFactory
 #define __SMSFactory
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*-------------------------------- INCLUDES --------------------------------*/
/*--------------------------------------------------------------------------*/

// standard C++ libraries (alphabetical order)
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <vector>

// boost libraries
#include "boost/function.hpp"
#include "boost/functional/factory.hpp"
#include "boost/functional/forward_adapter.hpp"

/*--------------------------------------------------------------------------*/
/*------------------------------- NAMESPACE --------------------------------*/
/*--------------------------------------------------------------------------*/
/// namespace for the Structured Modeling System++ (SMS++)

namespace SMSpp_di_unipi_it
{
/*--------------------------------------------------------------------------*/
/*------------------------- UTILITIES FOR FACTORIES ------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup macro_for_factories Macros to simplify insertion in factories
 *
 * The five macros
 *
 *   SMSpp_insert_in_factory_h
 *
 *   SMSpp_insert_in_factory_cpp_0( < class name > )
 *
 *   SMSpp_insert_in_factory_cpp_1( < class name > )
 *
 *   SMSpp_insert_in_factory_cpp_0_t( < class name > )
 *
 *   SMSpp_insert_in_factory_cpp_1_t( < class name > )
 *
 * can be used to quickly ensure that < class name > is inserted in the
 * corresponding factory. As the name says, they have to be put respectively
 * in the private part of < class name > declaration in the .h, and in the
 * .cpp of < class name > (if any, in *exactly one* .cpp otherwise). The "_k"
 * versions of the _cpp macro refer to the number k of the parameters of the
 * constructor that the factory of the base class calls: "_0" is for the
 * factories that construct the object with no parameters, i.e., all but that
 * of Block, and "_1" for that of Block, which passes the father [see
 * Block::new_Block()]. Since boost::factory forwards any number of arguments
 * (see below), the two versions expand to the same code, and one used in
 * place of the other compiles and works as well. The further "_t" versions
 * need be used if the class is template, since then a template
 * specialization is needed and this requires adding "template<>" at proper
 * places.
 *
 * IMPORTANT NOTE: while the macros properly define the code in the object,
 * it has to be actually included in the final executable. If a component
 * using this feature is not *explicitly* referenced anywhere in all the
 * linked objects, the linker may decide to exclude it from the final
 * executable. This is particularly common when the unit containing the object
 * is contained in a dynamic library. In this case you may end up seeing an
 * error of the kind
 *
 *     terminate called after throwing an instance of 'std::invalid_argument'
 *      what():  XXXX not present in YYYY factory
 *
 * If this happens, it is because the code inserting it in the factory has not
 * been included due to having been aggressively optimised out by the linker.
 * In this case, one must either forcibly include an object of the specific
 * type in the final main (which requires also \#include-ing the corresponding
 * headers, and it is therefore best avoided), or ask the linker to keep the
 * code. What is dropped, and the option that keeps it, depend on the kind
 * of library:
 *
 * - from a static library the linker extracts only the objects that some
 *   symbol of the link asks for, and those of the registrations are asked
 *   for by none; the whole library is kept by "--whole-archive" with the
 *   GNU linker, "-force_load" (or "-all_load") with ld64 and "/WHOLEARCHIVE"
 *   with MSVC;
 *
 * - a shared library is dropped when no symbol of it is asked for by a
 *   regular object, which the ELF linker does under "--as-needed" (the
 *   default of some distributions) and which "--no-as-needed" prevents.
 *
 * Since the behaviour depends on the default settings of the linker, and
 * therefore it may change even for the same compiler toolchain on different
 * OS distributions, SMSpp_insert_in_factory_cpp_0 and
 * SMSpp_insert_in_factory_cpp_1 also define the empty extern "C" function
 * SMSpp_force_load_< class name >. The CMake target of a module built as a
 * shared library [see smspp_keep_module() in SMSppModule.cmake] compiles
 * into whoever links it a small source whose static object calls the
 * function of the class named after the module: a library that provides a
 * symbol to a regular object is kept by every linker, and with it all its
 * classes. The static libraries are instead linked whole by the WHOLE_ARCHIVE
 * feature of CMake [see smspp_keep_modules()]. The makefiles pass
 * "--no-as-needed" on Linux and "-u" of the same function on Windows [see
 * lib/makefile-shared]. An executable built otherwise has to do one of these
 * things by itself.
 * @{ */

/** The macro defines a very small, "fake" class _init. Its only meaning is to
 * define a static member _initializer that is initialized in whatever object
 * the other macro SMSpp_insert_in_factory_cpp() is put as soon as the program
 * starts; when the constructor is called, it will register the class in the
 * f_factory of the appropriate base class, as well as calling the
 * static_initialization() method of the class (useful for any other static
 * initialization, such as registering methods in the methods factory).
 *
 * It also defines the private_name() method and the _private_name() static
 * method which is the implementation of private_name() (but it is static,
 * and therefore can be called in initialization statements, whereas
 * private_name() is virtual and therefore it can not). */

#define SMSpp_insert_in_factory_h                                            \
 static class _init { public:  _init(); } _initializer;                      \
 const std::string & private_name() const override;                          \
 static const std::string & _private_name()

namespace SMSpp_type_traits
{
/* The name of template classes may have commas, which the preprocessor
 * takes as separating different arguments of a macro; this is why the
 * SMSpp_insert_in_factory_cpp_* macros take the name as a variable number
 * of arguments, which __VA_ARGS__ puts back together, commas included.
 *
 * The struct t is used within those macros to obtain the type U of a
 * (template) class whose name may have been enclosed in parentheses. The
 * type T is not relevant, as it is used only to obtain a well-formed type
 * name which contains parentheses. To obtain the right type of any class
 * "ClassName" within these macros, one can do the following:
 *
 *     SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type
 *
 * where ClassName is the parameter of the macro. For instance, the class
 *
 *     SimpleConfiguration< std::pair< int , int > >
 *
 * can be inserted in the factory as:
 *
 *     SMSpp_insert_in_factory_cpp_0_t( SimpleConfiguration<
 *                                      std::pair< int , int > > );
 *
 * as src/Configuration.cpp does [see IMPORTANT NOTE 2 below]. */

template< typename T >
struct t;
template< typename T , class U >
struct t< T( U ) > { using type = U; };

/* The name of a class as the factories index it, i.e., stripped of the
 * whitespaces and of all the enclosing pairs of parentheses as
 * SMSpp_classname_normalise() does, computed at compile time from the
 * string literal \p name (the stringified name of the class in the
 * SMSpp_insert_in_factory_cpp_* macros) into the first size characters of
 * str. */

template< std::size_t N >
struct name_buffer {
 char str[ N ] = {};
 std::size_t size = 0;
 };

template< std::size_t N >
consteval name_buffer< N > normalised_name( const char ( & name )[ N ] ) {
 name_buffer< N > nb;
 for( std::size_t i = 0 ; i + 1 < N ; ++i )  // name[ N - 1 ] is the '\0'
  switch( name[ i ] ) {
   case( ' ' ): case( '\t' ): case( '\n' ):
   case( '\v' ): case( '\f' ): case( '\r' ):
    break;
   default:
    nb.str[ nb.size++ ] = name[ i ];
   }
 std::size_t first = 0;
 while( nb.size && ( nb.str[ first ] == '(' ) ) {
  ++first;
  nb.size -= nb.size > 1 ? 2 : 1;
  }
 for( std::size_t i = 0 ; i < nb.size ; ++i )
  nb.str[ i ] = nb.str[ first + i ];
 for( std::size_t i = nb.size ; i < N ; ++i )
  nb.str[ i ] = '\0';
 return( nb );
 }

static_assert( std::string_view( normalised_name(
		 "( ( MyBlock< std::pair< int , int > > ) )" ).str ) ==
	       "MyBlock<std::pair<int,int>>" );
static_assert( std::string_view( normalised_name( "MyBlock" ).str ) ==
	       "MyBlock" );
}

/*--------------------------------------------------------------------------*/
/// reformats the string in the way required by the class factory
/** This functions takes a std::string && str and returns the string that has
 * been stripped of the whitespaces and of all enclosing pair of parentheses
 * so that it can be inserted in the factory. This can be useful to check if
 * an object out of the factory is of a particular class as in
 *
 *     if( object.classname() == SMSpp_classname_normalise( name_string ) )
 *
 * in the case name_string is not guaranteed to be free of whitespaces and
 * parentheses. */

inline std::string && SMSpp_classname_normalise( std::string && str ) {
 // the blanks of the "C" locale, whatever the one of the program
 str.erase( std::remove_if( str.begin() , str.end() , []( char c ) {
	     return( ( c == ' ' ) || ( c == '\t' ) || ( c == '\n' ) ||
		     ( c == '\v' ) || ( c == '\f' ) || ( c == '\r' ) );
	     } ) , str.end() );
 while( ( ! str.empty() ) && ( str.front() == '(' ) ) {
  str.pop_back();
  str.erase( 0 , 1 );
  }
 return( std::move( str ) );
 }

/*--------------------------------------------------------------------------*/
/// loads the shared library that registers the class with the given name
/** A class may be in a shared library that the program is not linked to,
 * a "plugin": the factories (of Block, Solver, Configuration, Solution,
 * Change and State) call this function with the (normalised) name of a
 * class that they do not hold [see SMSpp_find_or_load()], and if a plugin
 * registers it, the plugin is loaded, which registers its classes as if it
 * were linked, and kept loaded until the end. Which plugin registers which
 * class is told by the tables, the files with extension .smspp, each next
 * to its plugin and written by the build [see smspp_plugin() in
 * SMSppModule.cmake], which lists the classes of all the six factories; every
 * line of one is the name of a class and the file of the plugin, relative
 * to the directory of the table, but the first, "@core" followed by the
 * version and the build identifier of the core that wrote it [see
 * SMSpp_core_identity()]. A table whose core is another than the one that
 * runs (a field that either does not know, "-", is not compared) is not
 * read, as its plugin is linked to another build of the core, with which it
 * may not work, or which it may load beside the one that runs (e.g., a DLL
 * of another release, whose name has no version); a table with no such
 * line, written by an older core, is read. The tables are looked for in the
 * directories of the environment variable SMSpp_PLUGIN_PATH (separated as
 * in PATH), then in that of the plugins of the build tree, then in that of
 * the library of SMS++ and in that of the libraries of its installation
 * (which differ where the library is a DLL, installed with the programs),
 * where the plugins are installed; a name is taken
 * from the first directory whose tables have it. The directory of the
 * plugins of the build tree is read only if the library of SMS++ that runs
 * (or the program that a static one is linked into) is in the build tree,
 * or in the prefix of an installation that holds the tree (as the one of
 * INSTALL.sh, whose tree is the build directory of the prefix), and if no
 * directory from it up to that tree or prefix is writable by others; the
 * real paths of the file at run time are compared with those that the
 * tree and the prefix have when the tree is configured, which are never
 * looked up again. Thus, a copy installed elsewhere (e.g., by a package
 * recipe) never reads it, whether the tree is gone, stale, or made again
 * at the same path by someone else (e.g., in the directory of the
 * temporary files, where a recipe builds). A directory of the search path
 * that others may write in is not read either, where on Windows "others"
 * are those that are not the user, the administrators or the system, as
 * its access list tells [see SMSpp_dir_open_to_others() in
 * SMSFactoryDir.h], nor any directory of the tables that they may replace,
 * by renaming it or a directory above it and putting another at its path
 * [see SMSpp_dir_replaced_through() in SMSFactoryDir.h], nor, under POSIX,
 * one whose real path up to the root has an owner other than the user and
 * root, or a group that may write in it and is not trusted [see
 * SMSpp_path_owner_untrusted() in SMSFactoryDir.h]; a directory that
 * INSTALL.ps1 makes is closed to them, and one that it finds open is
 * closed when it runs again.
 *
 * Returns true if a plugin has been loaded, false if no table has the name
 * or its plugin is already loaded (and then the class is not there);
 * throws std::runtime_error if the plugin cannot be loaded, e.g., because
 * an external library it needs is not found, and if the name is only in
 * tables that are not read since others may write in their directory (or
 * in one above it, for that of the build tree) or since its owner or group
 * is not trusted, the error telling the directory and the command that
 * closes it, or only in tables of another
 * core, the error telling the table and its core. */

bool SMSpp_load_plugin( const std::string & classname );

/*--------------------------------------------------------------------------*/
/// the version and the build identifier of the core that runs
/** Returns the version of the library of SMS++ that runs (of the program,
 * where it is static) and its build identifier, separated by a blank, each
 * "-" if it is not known: the version is the one that CMake derives for
 * the project, which the makefiles do not know, and the build identifier
 * is the one that the linker writes in the file [see SMSpp_build_id() in
 * SMSFactoryId.h], which a new link of the library changes and a change of
 * its run paths keeps (e.g., by cmake --install or by conda), and which
 * some linkers do not write unless asked (e.g., those of Windows without
 * /DEBUG). The tool smspp_plugin_names writes it in the first line of each
 * table, after "@core", and SMSpp_load_plugin() reads a table only if it is
 * the one of the core that runs. */

std::string SMSpp_core_identity( void );

/*--------------------------------------------------------------------------*/
/// says how to get the class with the given name, which no plugin has
/** The factories call this function with the (normalised) name of a class
 * that neither the factory nor a plugin has [see SMSpp_load_plugin() and
 * SMSpp_find_or_load()], before throwing. The map of the classes of the
 * modules, the file smspp-classes.tsv, written by the umbrella out of the
 * sources of the modules, installed with the core and looked for in the
 * subdirectory smspp of the directories of the tables, gives the module
 * that has the class, the target of its library and the external libraries
 * that it needs, those that it needs at run time only (the target is built
 * without them, and the class finds them when it is used) written as
 * <name>:run, or <name>:run=<option> when the target is so only with the
 * option <option> of CMake on; if the class is there, one line on std::cerr
 * says so, and how to get it where this core runs, as the record of the
 * channel of the core in the file channels.tsv next to the map says (a new
 * channel is a new record), which today gives:
 *
 * - from the build tree of the umbrella, the commands of CMake that build
 *   it there, with -DBUILD_<module>=ON and the --config of the build of the
 *   core (which a generator of several configurations needs), where the
 *   core is the subdirectory SMS++ of the project SMS++_project (a project
 *   that takes it by FetchContent or add_subdirectory gets the last line);
 * - from the SMS++ of an umbrella built by the makefiles (a checkout of git
 *   whose CMakeLists.txt makes the project SMS++_project), the command of
 *   git that gets the sources of the module, with --recursive for its own
 *   submodules (e.g., MCFClass in MCFClassSolver), and its makefile-c to
 *   include in the makefile of the program;
 * - from the installation of INSTALL.sh (INSTALL.ps1 on Windows), which
 *   holds the tree, the same commands followed by cmake --install, or the
 *   option of the script that installs the external libraries it needs
 *   (not those needed at run time only);
 * - from the package of conda (a record of a package smspp in the
 *   conda-meta above the directory of the library that lists the library,
 *   not just any core in an environment of conda), or from the package of
 *   a channel, named at build time by the
 *   option SMSpp_CHANNEL of the core (e.g., apt or vcpkg) or at run time by
 *   the environment variable of the same name, which comes first, the
 *   package of the module, or the umbrella if the channel has none;
 * - in a program that a static core is linked into, the library to link;
 * - otherwise, the umbrella, with -DBUILD_<module>=ON.
 *
 * The line is written once per name, and nothing is written for a name
 * that the map has not (e.g., one of a class of the program), or whose
 * record has a module, a target, an acronym or a list with characters
 * other than ASCII letters, digits and "_+-" (and the ":run" of an
 * external), whatever the locale of the program, since they go into
 * commands and the map may come from any directory of SMSpp_PLUGIN_PATH.
 *
 * If the environment variable SMSpp_RESOLVE is "on" or "1" (it is off by
 * default), from the build tree of the umbrella, and from the installation
 * of INSTALL.sh, the module is built instead (the resolver): its option is
 * turned on by cmake, its target is built (with the installation, all of
 * it, then installed) by the jobs of CMAKE_BUILD_PARALLEL_LEVEL, or by as
 * many as the threads of the hardware, and the tables are read again, the
 * plugin of the class loaded. In the build tree, if the target lacks the
 * class and the class needs externals at build time, each is installed by
 * the installer of the module that packages.tsv of the umbrella names for
 * the manager of the toolchain of the core (a record @<module>/<what>, the
 * script <module>/tools/install_<what>.sh), at the fallback version of
 * deps.tsv, in smspp/externals of XDG_DATA_HOME (or ~/.local/share), never
 * with --system, and the module is configured again with the <NAME>_ROOT
 * that the installer writes and built again; an external that only the
 * package manager or INSTALL.sh install, or whose record has "yes" in its
 * column license (one whose installation accepts a license for the user,
 * as Gurobi and MOSEK), is not installed. If the configuration or the
 * build fails, the option is turned off again, if it was off. Each command
 * runs under the runner of the core [see details/SMSppRunner.h], its
 * output in the file smspp/smspp-resolve.log of XDG_STATE_HOME (or
 * ~/.local/state); the tree is locked by its file .smspp-resolve.lock, so
 * that one process builds in it at a time, and a module is tried at most
 * once per process.
 *
 * Next to the lock, the journal smspp-resolve.journal records who builds
 * (the host, the boot, the process and its start time), the class, the
 * option of the module as it was and, while a command runs, the group of
 * its processes. The next resolution in the tree that finds the journal of
 * a process gone (e.g., killed by SIGKILL), or of one whose command was
 * stopped [see SMSpp_set_resolve_stop()], kills the group of that command
 * if it is still there, puts the option back as it was (off if it was
 * missing) unless the tables have the class, and removes the journal; a
 * command that has been stopped is the last one of the resolver in that
 * process. A window is left open: a process that dies between the start
 * of a command and its mark leaves that command unmarked, which then dies
 * at its first write on the pipe of the output.
 *
 * The resolver does not build in a tree or in a source directory that
 * others may write or replace, up to the prefix [see SMSFactoryDir.h], nor
 * where a directory from the real path of the tree or of the sources up to
 * the root, or the CMakeLists.txt or the config of git of the umbrella, of
 * SMS++ and of the modules to build, belongs to another than the user and
 * root, or may be written by a group that is not trusted [see
 * SMSpp_path_owner_untrusted() in SMSFactoryDir.h] (not covered: the CMake
 * code of the packages that find_package() finds, and the hooks of git),
 * under MPI (the variables of its launchers are set), and on Windows, and
 * then writes the line, with why. Returns whether the class has been made
 * available, which the caller then looks for again: false unless the
 * resolver has built it, and the caller throws. */

bool SMSpp_resolve_class( const std::string & classname );

/*--------------------------------------------------------------------------*/
/// whether the resolver would build the class with the given name
/** True if SMSpp_RESOLVE is on, the map has the class (whose name is
 * normalised), the resolver may build its module where the core runs and
 * has not tried it in this run, and every external that the class needs at
 * build time is installed by the installer of a module [see
 * SMSpp_resolve_class()]; it builds nothing and writes nothing. */

bool SMSpp_resolvable( const std::string & classname );

/*--------------------------------------------------------------------------*/
/// the index of the first available name of a list, or of the first built
/** names is a list of classes, e.g., the :Solver of a BlockSolverConfig,
 * and has tells whether one is available (e.g., Solver::has_Solver). The
 * index of the first name of names that has holds is returned; if none,
 * the names that the resolver would build [see SMSpp_resolvable()] are
 * resolved in their order, and the index of the first that has then holds
 * is returned; names.size() if none. With the resolver off, this is the
 * first name that has holds, and nothing is written. It is a free
 * function, and not one of Solver, so that the classes know nothing of the
 * resolver and any factory may use it; it may build for minutes, and then
 * the times of the run include the build. */

template< class H >
std::size_t SMSpp_first_available( const std::vector< std::string > & names ,
				   H has ) {
 for( std::size_t i = 0 ; i < names.size() ; ++i )
  if( has( names[ i ] ) )
   return( i );
 for( std::size_t i = 0 ; i < names.size() ; ++i ) {
  const std::string n( SMSpp_classname_normalise(
					    std::string( names[ i ] ) ) );
  if( SMSpp_resolvable( n ) && SMSpp_resolve_class( n ) && has( names[ i ] ) )
   return( i );
  }
 return( names.size() );
 }

/*--------------------------------------------------------------------------*/
/// sets the function by which the program asks the resolver to stop
/** stop is called every 10 ms while a command of the resolver runs, and
 * while it waits for the lock of a tree, in the thread that resolves (it
 * must be safe there): when it returns true, the command gets SIGTERM, and
 * SIGKILL after its grace (5 seconds, 60 for an installer, which may undo
 * a transaction), the journal records the stop, no other command of the
 * resolver starts in this run, and the next resolution in the tree undoes
 * what was left [see SMSpp_resolve_class()]. It is meant for a program
 * whose interrupt does not reach the commands, which run in a group of
 * processes of their own (e.g., a binding of Python, by
 * PyErr_CheckSignals()); nullptr, the default, never stops. */

void SMSpp_set_resolve_stop( bool ( * stop )( void ) );

/*--------------------------------------------------------------------------*/
/// loads an external shared library, which then stays loaded until the end
/** A class may wrap an external library (e.g., a solver) that it does not
 * link, and open it when it is used, so that it can be built and run where
 * the library is not there. names are the names of the library, in the
 * order in which they are tried, without the decorations that the system
 * adds ("gurobi140" for libgurobi140.so, libgurobi140.dylib and
 * gurobi140.dll); dirs are the directories in which each name is looked
 * for, in their order (those that do not exist are skipped), and then each
 * name is given to the system, which looks for it where it looks for the
 * libraries of a program. A name with a directory is a file, tried as it
 * is before all the others.
 *
 * Returns a handle of the library, to be given to SMSpp_library_symbol(),
 * or nullptr if no name could be loaded; if tried is not nullptr, it gets
 * the files tried, separated by ", ", for the message of the caller. The
 * same file is loaded once. */

const void * SMSpp_load_library( const std::vector< std::string > & names ,
				 const std::vector< std::string > & dirs ,
				 std::string * tried = nullptr );

/*--------------------------------------------------------------------------*/
/// the type of a function of an external library, before its cast

using SMSpp_library_function = void ( * )( void );

/*--------------------------------------------------------------------------*/
/// the function with the given name of a library of SMSpp_load_library()
/** Returns nullptr if the library has no symbol with that name; the
 * caller casts it to its type with reinterpret_cast. */

SMSpp_library_function SMSpp_library_symbol( const void * library ,
					     const std::string & name );

/*--------------------------------------------------------------------------*/
/// tells the factories how to know whether a class can be used
/** A class in a factory may wrap an external library that it opens only
 * when it is used [see SMSpp_load_library()], and that may not be there,
 * in which case constructing the class throws, or one whose license may
 * not be there, in which case the class may be constructed but cannot
 * solve: its static_initialization() gives here the function that tells
 * whether the library, and its license, are there, which
 * Solver::has_Solver() calls, so that whoever looks for a class that it
 * can use (e.g., the first one of a configuration that is there) passes
 * over this one. A class that gives none is usable when it is in the
 * factory. */

void SMSpp_set_usable( const std::string & classname ,
		       bool ( * usable )( void ) );

/*--------------------------------------------------------------------------*/
/// whether a class of a factory can be used [see SMSpp_set_usable()]

bool SMSpp_is_usable( const std::string & classname );

/*--------------------------------------------------------------------------*/
/// the lock of the factories
/** With the plugins the factories are written while the program runs, when
 * a thread loads a plugin [see SMSpp_load_plugin()], which holds the lock
 * exclusively; who reads a factory, as Solver::new_Solver() does, holds it
 * shared, and constructs the object out of the lock. The registrations of
 * the classes linked into the program, made before main(), take no lock. */

std::shared_mutex & SMSpp_factory_mutex( void );

/*--------------------------------------------------------------------------*/
/// the constructor of the named class in a factory, empty if none
/** Read under the lock of the factories [see SMSpp_factory_mutex()], and
 * returned so that the object is constructed out of it; factory is the map
 * of a base class (e.g., Solution::f_factory()), and classname is
 * normalised [see SMSpp_classname_normalise()]. */

template< class F >
F SMSpp_find_in_factory( const std::map< std::string , F > & factory ,
			 const std::string & classname ) {
 std::shared_lock< std::shared_mutex > lock( SMSpp_factory_mutex() );
 const auto it = factory.find( classname );
 return( it == factory.end() ? F() : it->second );
 }

/*--------------------------------------------------------------------------*/
/// the constructor of the named class, from the plugin that has it if any
/** As SMSpp_find_in_factory(), but if the factory does not hold the class,
 * the plugin that registers it is loaded [see SMSpp_load_plugin()], and if
 * no plugin has it, SMSpp_resolve_class() says how to get it; the factory
 * is then looked at again, since another thread may have just loaded the
 * plugin. This is what the factories of Block, Solver, Configuration,
 * Solution, Change and State do with a name that they do not hold, before
 * throwing, and what any other factory made with the macros
 * SMSpp_insert_in_factory_cpp_* is to do (e.g., those of the modules); the
 * std::runtime_error of SMSpp_load_plugin() goes through. If resolve is
 * false, SMSpp_resolve_class() is not called, for a caller that only asks
 * whether a name is a class of the factory (e.g., a token of a stream that
 * may be something else) and does not throw when it is not.
 *
 * SMSpp_resolve_class() only writes a line on std::cerr unless
 * SMSpp_RESOLVE is on, and then it may build a module for minutes, and the
 * lock of the factories is not held when it, or SMSpp_load_plugin(), is
 * called; hence, this may be called anywhere, e.g., inside the compute() of
 * a Solver while the Block is read_lock()-ed (which then waits for the
 * build, if any), but not in the static initialization of a class, which
 * runs under the lock when a plugin is loaded (as no factory can be read
 * there). */

template< class F >
F SMSpp_find_or_load( const std::map< std::string , F > & factory ,
		      const std::string & classname , bool resolve = true ) {
 auto f = SMSpp_find_in_factory( factory , classname );
 if( ! f ) {
  SMSpp_load_plugin( classname );
  f = SMSpp_find_in_factory( factory , classname );
  }
 if( ( ! f ) && resolve && SMSpp_resolve_class( classname ) )
  f = SMSpp_find_in_factory( factory , classname );
 return( f );
 }

/*--------------------------------------------------------------------------*/
/// records the name of a class registered in a factory
/** Called by the macros SMSpp_insert_in_factory_cpp_* for each class that
 * they register, whatever its factory is (that of Block, of Solution, or
 * one of a module, e.g., of NetworkData or of Stepsize), so that the
 * classes that a plugin registers are known without knowing its factories
 * [see SMSpp_recorded_classes()]. A class registered by hand (as one in two
 * factories is) calls it too. */

void SMSpp_record_class( const std::string & classname );

/*--------------------------------------------------------------------------*/
/// the names recorded by SMSpp_record_class() so far, in alphabetical order
/** The classes registered in any factory by the libraries loaded so far,
 * i.e., those linked into the program and those of the plugins; the tool
 * smspp_plugin_names writes in the table of a plugin those that loading it
 * has added. */

std::vector< std::string > SMSpp_recorded_classes( void );

/*--------------------------------------------------------------------------*/
/// the names of the classes in a factory, in alphabetical order
/** The names that the factory holds now, i.e., those of the classes linked
 * into the program and of those of the plugins loaded so far, read under
 * the lock of the factories. */

template< class F >
std::vector< std::string > SMSpp_factory_names(
			    const std::map< std::string , F > & factory ) {
 std::shared_lock< std::shared_mutex > lock( SMSpp_factory_mutex() );
 std::vector< std::string > names;
 names.reserve( factory.size() );
 for( const auto & el : factory )
  names.push_back( el.first );
 return( names );
 }

/*--------------------------------------------------------------------------*/
/** The macros SMSpp_insert_in_factory_cpp_* do five things for the class
 * \p ClassName for which they are invoked:
 *
 * 1) the actual implementation of the ClassType::_init::_init( void )
 *    constructor, within which:
 *
 *    1.1) the class is inserted into the corresponding factory;
 *
 *    1.2) its name is recorded by SMSpp_record_class(), so that the table
 *         of a plugin names it, whatever its factory is;
 *
 *    1.3) the static_initialization() method of the class is invoked;
 *
 * 2) the actual declaration of the ClassType::_initializer static object;
 *
 * 3) the actual implementation of the static ClassType::_private_name();
 *
 * 4) the actual implementation of virtual ClassType::private_name(), itself
 *    using ClassType::_private_name();
 *
 * 5) in the non-template versions, the definition of the empty extern "C"
 *    function SMSpp_force_load_< ClassName > that the linker is told to
 *    keep (see above).
 *
 * The approach can be applied to any class deriving from a base class that
 * has the following (possibly, pure virtual) methods (that should be visible
 * to each of its derived classes, and therefore typically protected):
 *
 * - private_name(), defined e.g. as
 *
 *      virtual const std::string & private_name( void ) const = 0;
 *
 * - f_factory(), defined e.g. as
 *
 *      static XXXFactoryMap & f_factory( void );
 *
 *   where
 *
 *       using XXXFactory = boost::function< XXX *( XXX * ) >;
 *       using XXXFactoryMap = std::map< std::string , XXXFactory >;
 *
 *    and XXX is the base class
 *
 * - static_initialization(), defined e.g. as
 *
 *       static void static_initialization( void ) {}
 *
 *   (note that this need not be virtual because it will be called with the
 *   explicit classname::static_initialization() format and classname being
 *   that of the derived class, which requires care if XXX or some derived
 *   class from which classname further derives does something, as then the
 *   parent class static_initialization() will have to be explicitly called
 *   in the derived one)
 *
 * The function of the base class that constructs an object by name (as
 * Block::new_Block() does) gets its constructor by SMSpp_find_or_load() on
 * f_factory(), which loads the plugin that registers the class if the
 * program does not link it, and constructs the object out of the lock.
 *
 * The \p ClassName parameter of the macros must be the type of a class
 * satisfying the above constraints. In the non-template macros it cannot be
 * enclosed in parentheses, since it is pasted into the name of the function
 * SMSpp_force_load_< ClassName >, of which a parenthesis cannot be a part;
 * in the "_t" ones it can (see IMPORTANT NOTE 2).
 *
 *     IMPORTANT NOTE 1: THE STRING RETURNED BY [_]private_name(), WHICH IS
 *     THE ONE THAT IS USED TO INDEX THE FACTORY, IS STRIPPED OF ANY
 *     WHITESPACE AND ENCLOSING PARENTHESES. For instance, a template class
 *     like MyBlock< std::pair< int , int > > gets name
 *     "MyBlock<std::pair<int,int>>" (which is syntactically wrong due to
 *     the closing ">>" instead of "> >", but after all it is only a string).
 *     This makes it possible to read it from a std::stream, where
 *     whitespaces are separators. If MyBlock derives from Block, it is then
 *     possible to create an object of class MyBlock with
 *
 *     new_Block( "MyBlock<std::pair<int,int>>" )
 *
 *     Note that the implementation of Block::my_Block() automatically strips
 *     all the whitespaces from the input string, which means that
 *
 *     new_Block( " MyBlock<  std::pair<  int  ,  int  >  > " )
 *
 *     (and any similar version) works as well; however, this depends on
 *     my_Block() preprocessing its input, the string in the factory is
 *     the first one.
 *
 *     IMPORTANT NOTE 2: the "_t" macros take the class name as a variable
 *     number of arguments, hence a name containing commas (typically, some
 *     but not all of the template ones) is passed as it is, the commas
 *     being put back by __VA_ARGS__; for instance, the template class
 *
 *     MyBlock< std::pair< int , int > >
 *
 * is registered in the factory by
 *
 *   SMSpp_insert_in_factory_cpp_1_t( MyBlock< std::pair< int , int > > );
 *
 * as src/Configuration.cpp does for SimpleConfiguration< std::pair< int ,
 * int > >. One or more pairs of extra parentheses around the name are also
 * accepted, and stripped from the name in the factory, hence
 *
 *    SMSpp_insert_in_factory_cpp_1_t( ( MyBlock< std::pair< int , int > > ) );
 *
 *    SMSpp_insert_in_factory_cpp_1_t( ( MyTBlock< int > ) );
 *
 * are equivalent to the forms without them. The non-template macros, which
 * also define the force-load function of the class [see
 * SMSpp_define_force_load], take a name without commas.
 *
 * Note the use of the "stringification" operator "#" when converting the
 * macro parameter ClassName to its string representation.
 *
 * Note that a previous version of these macros required an ugly two-step
 * mechanism to define the object inserted in the factory in the "_1" version.
 * This was due to the fact that boost (up to and incl. 1.67) did not do
 * "perfect forwarding": factory<>() required lvalue arguments, but bind
 * provided rvalues. This flaw has apparently been fixed in later versions of
 * boost, and this implementation works with boost 1.74.0.
 *
 * The alert reader may similarly wonder why the funny "{}" after
 * "_initializer" in the _t versions, but not in the standard ones. This is
 * because for a template class (say, A, say template over the int) with a
 * static member (say, int a), something like
 *
 *   template<>
 *   int A<5>::a;
 *
 * is *not* a definition of the object for the specialization A<5>, as it
 * would be for a normal int, but rather a "specialization declaration" that
 * says "don't instantiate a from the primary template, because there is a
 * specialized definition somewhere else". In order to force it to be a
 * definition the object has to be explicitly initialized, as in
 *
 *   template<>
 *   int A<5>::a{};
 *
 * cue the funny "{}".
 *
 * As the ClassName may not be a type (as it may contain parentheses), we use
 * the trait get_type<> in order to extract the type of the class (ClassType
 * above) from ClassName.
 *
 * Finally, we remark that stripping the class name from whitespaces and
 * parentheses happens at compile time, by the consteval function
 * SMSpp_type_traits::normalised_name() applied to the stringified ClassName;
 * only the static const std::string _name of _private_name() is constructed
 * at runtime, out of the stripped characters, the first time that
 * _private_name() is called (which is immediately as the class is
 * registered in the factory). */

#define SMSpp_pp_cat_0( x , y ) x ## y
#define SMSpp_pp_cat( x , y ) SMSpp_pp_cat_0( x , y )

// using ellipsis to take all preprocessor-tokens
#define SMSpp_define_force_load( ... )                                       \
extern "C" void SMSpp_pp_cat( SMSpp_force_load_ , __VA_ARGS__ )( void );     \
extern "C" void SMSpp_pp_cat( SMSpp_force_load_ , __VA_ARGS__ )( void ) {}

// using ellipsis to take all preprocessor-tokens
#define SMSpp_insert_in_factory_cpp_0( ... )                                 \
 SMSpp_define_force_load( __VA_ARGS__ )                                      \
                                                                             \
 const std::string &                                                         \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name( void ) {  \
  static constexpr auto _n =                                                 \
   SMSpp_type_traits::normalised_name( #__VA_ARGS__ );                       \
  static const std::string _name( _n.str , _n.size );                        \
  return( _name );                                                           \
  }                                                                          \
                                                                             \
 const std::string &                                                         \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::private_name( void )     \
 const {                                                                     \
  return(                                                                    \
       SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() ); \
  }                                                                          \
                                                                             \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_init::_init( void ) {   \
  f_factory()[                                                               \
   SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() ] =    \
    boost::factory< SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type * >(); \
  SMSpp_record_class(                                                        \
   SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() );     \
  SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::static_initialization();\
  }                                                                          \
                                                                             \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_init                    \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_initializer

// using ellipsis to take all preprocessor-tokens
#define SMSpp_insert_in_factory_cpp_1( ... )                                 \
 SMSpp_define_force_load( __VA_ARGS__ )                                      \
                                                                             \
 const std::string &                                                         \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name( void ) {  \
  static constexpr auto _n =                                                 \
   SMSpp_type_traits::normalised_name( #__VA_ARGS__ );                       \
  static const std::string _name( _n.str , _n.size );                        \
  return( _name );                                                           \
  }                                                                          \
                                                                             \
 const std::string &                                                         \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::private_name( void )     \
 const {                                                                     \
  return(                                                                    \
       SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() ); \
  }                                                                          \
                                                                             \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_init::_init( void ) {   \
  f_factory()[                                                               \
   SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() ] =    \
    boost::factory< SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type * >(); \
  SMSpp_record_class(                                                        \
   SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() );     \
  SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::static_initialization();\
  }                                                                          \
                                                                             \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_init                    \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_initializer

// using ellipsis to take all preprocessor-tokens
#define SMSpp_insert_in_factory_cpp_0_t( ... )                               \
 template<>                                                                  \
 const std::string &                                                         \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name( void ) {  \
  static constexpr auto _n =                                                 \
   SMSpp_type_traits::normalised_name( #__VA_ARGS__ );                       \
  static const std::string _name( _n.str , _n.size );                        \
  return( _name );                                                           \
  }                                                                          \
                                                                             \
 template<>                                                                  \
 const std::string &                                                         \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::private_name( void )     \
 const {                                                                     \
  return(                                                                    \
       SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() ); \
  }                                                                          \
                                                                             \
 template<>                                                                  \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_init::_init( void ) {   \
  f_factory()[                                                               \
   SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() ] =    \
    boost::factory< SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type * >(); \
  SMSpp_record_class(                                                        \
   SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() );     \
  SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::static_initialization();\
  }                                                                          \
                                                                             \
 template<>                                                                  \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_init                    \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_initializer{}

// using ellipsis to take all preprocessor-tokens
#define SMSpp_insert_in_factory_cpp_1_t( ... )                               \
 template<>                                                                  \
 const std::string &                                                         \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name( void ) {  \
  static constexpr auto _n =                                                 \
   SMSpp_type_traits::normalised_name( #__VA_ARGS__ );                       \
  static const std::string _name( _n.str , _n.size );                        \
  return( _name );                                                           \
  }                                                                          \
                                                                             \
 template<>                                                                  \
 const std::string &                                                         \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::private_name( void )     \
 const {                                                                     \
  return(                                                                    \
       SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() ); \
  }                                                                          \
                                                                             \
 template<>                                                                  \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_init::_init( void ) {   \
  f_factory()[                                                               \
   SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() ] =    \
    boost::factory< SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type * >(); \
  SMSpp_record_class(                                                        \
   SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_private_name() );     \
  SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::static_initialization();\
  }                                                                          \
                                                                             \
 template<>                                                                  \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_init                    \
 SMSpp_type_traits::t< void( __VA_ARGS__ ) >::type::_initializer{}

/** @} ---------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* SMSFactory.h included */

/*--------------------------------------------------------------------------*/
/*------------------------- End File SMSFactory.h --------------------------*/
/*--------------------------------------------------------------------------*/
