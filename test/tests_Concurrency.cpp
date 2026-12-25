/*--------------------------------------------------------------------------*/
/*----------------------- File tests_Concurrency.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for the pieces of the core that more threads share: the scoped
 * lock of the list of Modification of a FakeSolver, which is given back also
 * when an exception leaves its scope; the Modification that came to a
 * Solver after a mark [see Solver::mods_after()], which are all of the queue
 * when an NBModification has cleared it, also if as many Modification as
 * there were before have come after it; the prefix of the file names [see
 * FilenamePrefix], set by a thread while another one reads it; the Solver
 * registered and unregistered with a Block, and whether anyone listens to
 * it, changed by a thread while another one issues Modification of a son
 * of the Block [see Block::register_Solver()]; the images of netCDF files
 * [see NcMemFile] written and read back by several threads at once. The
 * threads are ordered by std::latch, so that each interleaving is the one
 * wanted, but where many rounds run at once, and then only what any
 * interleaving gives is checked.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "AbstractBlock.h"
#include "Configuration.h"
#include "FakeSolver.h"
#include "Solution.h"

#include <algorithm>
#include <iostream>
#include <latch>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/

/// a Modification that only stands in the queue

class PlainMod : public Modification {
 public:
  [[nodiscard]] Block * get_Block( void ) const override {
   return( nullptr );
   }

  void print( std::ostream & output ) const override {
   output << "PlainMod";
   }
 };

/*--------------------------------------------------------------------------*/
/// a FakeSolver showing its active lock and the queue after a mark

class ProbeSolver : public FakeSolver {
 public:
  /// whether the active lock of the queue is free, left as it was
  bool queue_free( void ) {
   if( f_mod_lock.test_and_set( std::memory_order_acquire ) )
    return( false );
   f_mod_lock.clear( std::memory_order_release );
   return( true );
   }

  using Solver::mod_back;
  using Solver::mods_after;
 };

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

static sp_Mod plain( void ) { return( std::make_shared< PlainMod >() ); }

/*--------------------------------------------------------------------------*/
/// the scoped lock of the list of a FakeSolver is given back by an exception

static bool scoped_lock_on_throw( void )
{
 ProbeSolver fs;
 try {
  auto lck = fs.scoped_lock_Modification_list();
  if( fs.queue_free() )
   return( false );
  throw( std::runtime_error( "out of the scope" ) );
  }
 catch( const std::runtime_error & ) {}

 if( ! fs.queue_free() )
  return( false );

 // the queue takes a Modification, which needs the lock
 auto mod = plain();
 fs.add_Modification( mod );
 auto lck = fs.scoped_lock_Modification_list();
 return( fs.get_Modification_list().size() == 1 );
 }

/*--------------------------------------------------------------------------*/
/// the Modification after a mark, with the queue changed by another thread:
/// \p clear says whether it sends an NBModification first

static bool after_the_mark( bool clear )
{
 AbstractBlock block;
 ProbeSolver fs;

 // two old Modification, the second one being the mark
 for( int i = 0 ; i < 2 ; ++i ) {
  auto mod = plain();
  fs.add_Modification( mod );
  }
 const auto mark = fs.mod_back();

 // another thread adds, between the mark and the reading, an NBModification
 // (which clears the queue) and as many Modification as were there before,
 // or just one Modification
 std::vector< sp_Mod > sent;
 std::latch marked( 1 ) , added( 1 );
 std::thread other( [ & ] {
  marked.wait();
  if( clear )
   sent.push_back( std::make_shared< NBModification >( & block ) );
  for( int i = 0 ; i < ( clear ? 2 : 1 ) ; ++i )
   sent.push_back( plain() );
  for( auto & mod : sent )
   fs.add_Modification( mod );
  added.count_down();
  } );

 marked.count_down();
 added.wait();
 other.join();

 return( fs.mods_after( mark ) == sent );
 }

/*--------------------------------------------------------------------------*/
/// the Modification after the mark of an empty queue are all of them

static bool after_an_empty_mark( void )
{
 ProbeSolver fs;
 const auto mark = fs.mod_back();
 if( mark )
  return( false );
 std::vector< sp_Mod > sent{ plain() , plain() };
 for( auto & mod : sent )
  fs.add_Modification( mod );
 return( fs.mods_after( mark ) == sent );
 }

/*--------------------------------------------------------------------------*/
/// the reference to a prefix stays valid and unchanged after a set(), and a
/// value set again is the one kept the first time

static bool prefix_reference( void )
{
 FilenamePrefix p;
 const auto & empty = p.get();
 if( ! empty.empty() )
  return( false );
 p.set( "a/" );
 const auto & a = p.get();
 p.set( "b/" );
 if( ( ! empty.empty() ) || ( a != "a/" ) || ( p.get() != "b/" ) )
  return( false );
 p.set( "a/" );
 return( & p.get() == & a );
 }

/*--------------------------------------------------------------------------*/
/// the prefixes of Block, Configuration, Solution and State, set by a
/// thread while this one reads them: each read gives a value that was set

static bool prefix_set_while_read( void )
{
 auto set_all = []( const std::string & v ) {
  Block::set_filename_prefix( std::string( v ) );
  Configuration::set_filename_prefix( std::string( v ) );
  Solution::set_filename_prefix( std::string( v ) );
  State::set_filename_prefix( std::string( v ) );
  };
 auto valid = []( const std::string & v ) {
  return( v.empty() || ( v == "dir_one/" ) || ( v == "dir_two/" ) );
  };

 const int rounds = 2000;
 std::latch start( 2 );
 std::thread setter( [ & ] {
  start.arrive_and_wait();
  for( int i = 0 ; i < rounds ; ++i )
   set_all( ( i % 2 ) ? "dir_two/" : "dir_one/" );
  } );

 bool ok = true;
 start.arrive_and_wait();
 for( int i = 0 ; i < rounds ; ++i ) {
  const auto & b = Block::get_filename_prefix();
  const auto & c = Configuration::get_filename_prefix();
  const auto & s = Solution::get_filename_prefix();
  const auto & t = State::get_filename_prefix();
  ok = ok && valid( b ) && valid( c ) && valid( s ) && valid( t );
  }
 setter.join();

 // after the join the last value is the one read, and "" is set back
 ok = ok && ( Block::get_filename_prefix() == "dir_two/" ) &&
      ( State::get_filename_prefix() == "dir_two/" );
 set_all( "" );
 return( ok && Configuration::get_filename_prefix().empty() );
 }

/*--------------------------------------------------------------------------*/
/// the number of the Modification in the queue of \p fs

static std::size_t queued( ProbeSolver & fs )
{
 auto lck = fs.scoped_lock_Modification_list();
 return( fs.get_Modification_list().size() );
 }

/*--------------------------------------------------------------------------*/
/// a Solver registered with a Block by another thread gets the Modification
/// that this thread then issues in a son, and none once unregistered

static bool register_by_another_thread( void )
{
 AbstractBlock father;
 auto son = new AbstractBlock( & father );
 father.add_nested_Block( son );
 ProbeSolver fs;

 std::latch registered( 1 ) , issued( 1 ) , unregistered( 1 );
 std::thread other( [ & ] {
  father.register_Solver( & fs );
  registered.count_down();
  issued.wait();
  father.unregister_Solver( & fs );
  unregistered.count_down();
  } );

 registered.wait();
 bool ok = son->anyone_there();
 son->add_Modification( plain() );
 ok = ok && ( queued( fs ) == 1 );
 issued.count_down();

 unregistered.wait();
 other.join();
 const auto before = queued( fs );
 ok = ok && ( ! son->anyone_there() );
 son->add_Modification( plain() );
 return( ok && ( queued( fs ) == before ) );
 }

/*--------------------------------------------------------------------------*/
/// a thread registers and unregisters a Solver with a Block, or tells a
/// son of it that someone listens from above and then that no one does,
/// many times, while this one issues Modification of the son: no
/// Modification is passed more than once, and at the end no one listens

static bool register_while_issued( bool toggle )
{
 AbstractBlock father;
 auto son = new AbstractBlock( & father );
 father.add_nested_Block( son );
 ProbeSolver fs;
 if( toggle )
  son->register_Solver( & fs );

 const int rounds = 2000;
 std::latch start( 2 );
 std::thread other( [ & ] {
  start.arrive_and_wait();
  for( int i = 0 ; i < rounds ; ++i )
   if( toggle ) {
    son->anyone_there( true );
    son->anyone_there( false );
    }
   else {
    father.register_Solver( & fs , i % 2 );
    father.unregister_Solver( & fs );
    }
  } );

 start.arrive_and_wait();
 for( int i = 0 ; i < rounds ; ++i ) {
  son->add_Modification( plain() );
  ( void ) son->concerned();
  }
 other.join();

 bool ok = ( queued( fs ) <= std::size_t( rounds ) ) &&
           father.get_registered_solvers().empty();
 if( toggle ) {
  // the Solver of the son gets all of them, the son stays listened to
  ok = ok && ( queued( fs ) == std::size_t( rounds ) ) &&
       son->anyone_there();
  son->unregister_Solver( & fs );
  }
 return( ok && ( ! son->anyone_there() ) );
 }

/*--------------------------------------------------------------------------*/
/// images of netCDF files written and read back by several threads at
/// once, each NcMemFile under the NcLock it holds, which nests

static bool images_in_threads( void )
{
 const int num_threads = 8;
 const int rounds = 200;
 std::latch start( num_threads );
 std::vector< int > ok( num_threads , 1 );
 std::vector< std::thread > threads;
 for( int t = 0 ; t < num_threads ; ++t )
  threads.emplace_back( [ & , t ] {
   start.arrive_and_wait();
   for( int r = 0 ; r < rounds ; ++r ) {
    std::vector< int > data( 100 , t * rounds + r );
    NcMemFile::Image image;
    {
     NcMemFile mem;
     NcLock nested;
     auto g = mem.addGroup( "part" );
     auto d = g.addDim( "N" , data.size() );
     g.addVar( "x" , netCDF::NcInt() , d ).putVar( data.data() );
     mem.close( image );
     }
    NcMemFile file( image );
    std::vector< int > back( data.size() );
    file.getGroup( "part" ).getVar( "x" ).getVar( back.data() );
    if( back != data )
     ok[ t ] = 0;
    }
   } );
 for( auto & th : threads )
  th.join();
 return( std::find( ok.begin() , ok.end() , 0 ) == ok.end() );
 }

/*--------------------------------------------------------------------------*/
/*--------------------------------- MAIN -----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( void )
{
 assert( scoped_lock_on_throw() );
 assert( after_the_mark( true ) );
 assert( after_the_mark( false ) );
 assert( after_an_empty_mark() );
 assert( prefix_reference() );
 assert( prefix_set_while_read() );
 assert( register_by_another_thread() );
 assert( register_while_issued( false ) );
 assert( register_while_issued( true ) );
 assert( images_in_threads() );

 std::cout << "All tests passed!!" << std::endl;

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File tests_Concurrency.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
