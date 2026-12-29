/*--------------------------------------------------------------------------*/
/*---------------------------- File Executor.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the parts of the Executor class that do not depend on
 * how the threads are made: the Executor of the current thread, the split
 * among several children, the factory by name, and the Sequential
 * Executor with its TaskGroup, which makes the tasks on the thread that
 * waits for them. The pool of threads is in ExecutorThreadPool.cpp.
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

#include <deque>
#include <exception>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "Executor.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC DATA --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// the Executor whose work the thread is doing
thread_local Executor * tl_current = nullptr;

/*--------------------------------------------------------------------------*/
/*-------------------------- CLASS InlineGroup -----------------------------*/
/*--------------------------------------------------------------------------*/
// the TaskGroup whose tasks are made by the thread that waits, in the order
// in which they have been handed; wait_any() makes one of them

class InlineGroup : public Executor::TaskGroup
{
 public:

 explicit InlineGroup( Executor * e ) : f_e( e ) {}

 ~InlineGroup() override = default;  // the tasks left are never made

 std::size_t run( std::function< void( void ) > f ) override {
  v_task.emplace_back( f_next , std::move( f ) );
  return( f_next++ );
  }

 std::size_t wait_any( void ) override {
  if( v_task.empty() )
   return( Executor::npos );
  auto t = std::move( v_task.front() );
  v_task.pop_front();
  make( t.second );
  return( t.first );
  }

 void wait( void ) override {
  while( ! v_task.empty() ) {
   auto t = std::move( v_task.front() );
   v_task.pop_front();
   make( t.second );
   }
  if( auto e = std::exchange( f_error , nullptr ) )
   std::rethrow_exception( e );
  }

 void cancel( void ) override { v_task.clear(); }

 private:

 // makes f with f_e current; the first exception is kept for wait(), and
 // drops the tasks not yet made
 void make( std::function< void( void ) > & f ) {
  try {
   Scope s( f_e );
   f();
   }
  catch( ... ) {
   if( ! f_error )
    f_error = std::current_exception();
   v_task.clear();
   }
  }

 // the current Executor for a task
 class Scope
 {
  public:
  explicit Scope( Executor * e ) noexcept
   : f_old( std::exchange( tl_current , e ) ) {}
  Scope( const Scope & ) = delete;
  Scope & operator=( const Scope & ) = delete;
  ~Scope() { tl_current = f_old; }

  private:
  Executor * f_old;
  };

 Executor * f_e;            ///< the Executor of the tasks
 std::size_t f_next = 0;    ///< the index of the next task
 std::exception_ptr f_error;  ///< the first exception of a task
 std::deque< std::pair< std::size_t , std::function< void( void ) > > >
  v_task;                   ///< the tasks not yet made, with their index
 };

/*--------------------------------------------------------------------------*/
/*-------------------------- CLASS Sequential ------------------------------*/
/*--------------------------------------------------------------------------*/
// the calling thread alone; its children are Sequential as well

class Sequential : public Executor
{
 public:

 int concurrency( void ) const override { return( 1 ); }

 std::unique_ptr< Executor > split( int ) override {
  return( std::make_unique< Sequential >() );
  }

 void parallel_for( std::size_t n ,
		    const std::function< void( std::size_t ) > & f ) override {
  CurrentScope s( this );
  for( std::size_t i = 0 ; i < n ; ++i )
   f( i );
  }

 int run_gang( int k , const std::function< void( int , int ) > & f )
  override {
  if( k < 1 )
   return( 0 );
  CurrentScope s( this );
  f( 0 , 1 );
  return( 1 );
  }

 std::unique_ptr< TaskGroup > new_TaskGroup( void ) override {
  return( new_inline_TaskGroup( this ) );
  }
 };

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/
/*----------------------- METHODS OF Executor ------------------------------*/
/*--------------------------------------------------------------------------*/

std::unique_ptr< Executor > Executor::new_Executor( const std::string & name ,
						     int p )
{
 if( name == "Sequential" )
  return( std::make_unique< Sequential >() );

 if( ! ( name.empty() || ( name == "ThreadPool" ) ) )
  throw( std::invalid_argument( "Executor::new_Executor: unknown Executor "
				+ name ) );
 if( p <= 1 )
  return( std::make_unique< Sequential >() );

 try {
  return( new_ThreadPool( p ) );
  }
 catch( const std::system_error & ) {  // the threads cannot be created
  return( std::make_unique< Sequential >() );
  }
 }

/*--------------------------------------------------------------------------*/

std::vector< std::unique_ptr< Executor > > Executor::split(
					        const std::vector< int > & q )
{
 std::vector< std::unique_ptr< Executor > > children;
 children.reserve( q.size() );
 for( auto qi : q )
  children.push_back( split( qi ) );
 return( children );
 }

/*--------------------------------------------------------------------------*/

Executor * Executor::current( void ) { return( tl_current ); }

/*--------------------------------------------------------------------------*/

Executor * Executor::set_current( Executor * e ) noexcept
{
 return( std::exchange( tl_current , e ) );
 }

/*--------------------------------------------------------------------------*/

std::unique_ptr< Executor::TaskGroup > Executor::new_inline_TaskGroup(
								 Executor * e )
{
 return( std::make_unique< InlineGroup >( e ) );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- End File Executor.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
