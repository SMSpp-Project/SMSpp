/*--------------------------------------------------------------------------*/
/*----------------------- File ExecutorThreadPool.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the Executor on a pool of threads with work stealing,
 * the ThreadPool of ADS, whose teams, runs of a given width, groups of
 * tasks and contexts it uses [see Executor::new_ThreadPool()].
 *
 * Each Executor is a node of a tree whose root owns the pool: a node has
 * its quota q, at most that of its father, and counts the threads u that
 * its subtree uses besides the one that has entered it, with u <= q - 1 at
 * every node. A parallel_for() on a node reserves k tokens on it and on
 * all its ancestors (each the fewest that any of them has free), and runs
 * k + 1 slots on a team of k + 1 threads of the pool; a slot claims the
 * indices one at a time, and the first k slots that find none left give
 * their token back to the whole path, so that the threads of a node that
 * has no more work go back to its ancestors at once. A gang reserves its
 * k - 1 tokens in the same way and runs as a run of ADS of the width
 * granted, whose workers take nothing else; a TaskGroup reserves a token
 * for each task that it hands to the pool, and gives it back when the task
 * returns and none is waiting. The work of a node runs with the node as
 * the current() Executor, carried to each task by the hooks of the context
 * of ADS.
 *
 * This file is the only one of the library that includes ADS, and it is
 * compiled with hidden visibility, so that the code of ADS that it makes is
 * not exported and cannot be confused with that of another version of ADS
 * that a module may use.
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

#include <algorithm>
#include <atomic>
#include <deque>
#include <exception>
#include <mutex>
#include <utility>

#include "ADS/parallel/ContextExecutor.h"
#include "ADS/parallel/ThreadPool.h"

#include "Executor.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*------------------------------ CLASSES -----------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

using Team = ADS::ThreadPool::Team;

/*--------------------------------------------------------------------------*/
/*---------------------------- CLASS Node ----------------------------------*/
/*--------------------------------------------------------------------------*/
// a node of the tree of the quotas over one pool [see the file]

class Node : public Executor
{
 public:

 /// the root, owning a pool of p threads
 explicit Node( int p )
  : f_pool( std::make_shared< ADS::ThreadPool >( std::size_t( p ) ) ) ,
    f_father( nullptr ) , f_q( p ) {}

 /// a child of father with quota q
 Node( Node * father , int q )
  : f_pool( father->f_pool ) , f_father( father ) , f_q( q ) {}

 int concurrency( void ) const override { return( f_q ); }

 std::unique_ptr< Executor > split( int q ) override {
  return( std::make_unique< Node >( this , std::clamp( q , 1 , f_q ) ) );
  }

 void parallel_for( std::size_t n ,
		    const std::function< void( std::size_t ) > & f ) override;

 int run_gang( int k , const std::function< void( int , int ) > & f )
  override;

 std::unique_ptr< TaskGroup > new_TaskGroup( void ) override;

/*--------------------------------------------------------------------------*/
 /// at most want tokens taken on this node and on its ancestors
 /** Takes on each node of the path to the root the fewest tokens that any
  * of them has free, up to want, and returns how many: they are given back
  * by release(). */

 int reserve( int want ) noexcept {
  int k = take( want );
  if( ( k > 0 ) && f_father ) {
   const int kf = f_father->reserve( k );
   if( kf < k )
    f_used.fetch_sub( k - kf , std::memory_order_relaxed );
   k = kf;
   }
  return( k );
  }

 /// k tokens given back to this node and to its ancestors
 void release( int k ) noexcept {
  for( Node * v = this ; v ; v = v->f_father )
   v->f_used.fetch_sub( k , std::memory_order_relaxed );
  }

 /// the hooks by which a task of the pool has this node as current()
 [[nodiscard]] ADS::ContextHooks hooks( void ) noexcept {
  return( ADS::ContextHooks{ & Node::capture , & Node::restore , this } );
  }

 /// the pool
 [[nodiscard]] ADS::ThreadPool & pool( void ) const { return( *f_pool ); }

 /// the current() Executor installed by a task
 static void * restore( void * , void * h ) noexcept {
  return( set_current( static_cast< Executor * >( h ) ) );
  }

 using Executor::CurrentScope;

 private:

 /// the handle of the context of a frame: the node that hands the task
 static void * capture( void * user ) noexcept { return( user ); }

 /// at most want tokens taken on this node alone
 int take( int want ) noexcept {
  int u = f_used.load( std::memory_order_relaxed );
  for( ; ; ) {
   const int k = std::min( want , f_q - 1 - u );
   if( k <= 0 )
    return( 0 );
   if( f_used.compare_exchange_weak( u , u + k ,
				     std::memory_order_relaxed ) )
    return( k );
   }
  }

 std::shared_ptr< ADS::ThreadPool > f_pool;  ///< the pool of the tree
 Node * f_father;                ///< the father, nullptr at the root
 int f_q;                        ///< the quota
 std::atomic< int > f_used{ 0 };  ///< the threads of the subtree beyond 1
 };

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS PoolGroup --------------------------------*/
/*--------------------------------------------------------------------------*/
// a TaskGroup on the pool: a task is handed to the group of ADS if a token
// is free on the path of its node, and otherwise it waits in v_pending,
// whence the task that returns takes the next one, keeping its token; the
// thread that waits makes a waiting task itself when the pool has none of
// the group

class PoolGroup : public Executor::TaskGroup
{
 public:

 explicit PoolGroup( Node & e )
  : f_e( e ) , f_cx( e.pool() , e.hooks() ) , f_g( f_cx ) {}

 ~PoolGroup() override {
  {
   std::lock_guard< std::mutex > lock( f_m );
   v_pending.clear();
   }
  f_g.cancel();
  try {
   f_g.wait();
   }
  catch( ... ) {}  // dropped, as the group was not waited for
  std::lock_guard< std::mutex > lock( f_m );
  if( f_inflight > 0 )  // tasks never made after the cancel
   f_e.release( f_inflight );
  }

 std::size_t run( std::function< void( void ) > f ) override {
  std::lock_guard< std::mutex > lock( f_m );
  const std::size_t i = f_next++;
  if( ( ! f_stopped ) && ( f_e.reserve( 1 ) == 1 ) ) {
   ++f_inflight;
   hand( i , std::move( f ) );
   }
  else
   v_pending.emplace_back( i , std::move( f ) );
  return( i );
  }

 std::size_t wait_any( void ) override {
  for( ; ; ) {
   std::unique_lock< std::mutex > lock( f_m );
   if( f_stopped )
    v_pending.clear();
   while( ( ! v_pending.empty() ) && ( f_e.reserve( 1 ) == 1 ) ) {
    ++f_inflight;
    auto t = std::move( v_pending.front() );
    v_pending.pop_front();
    hand( t.first , std::move( t.second ) );
    }
   const bool in_pool = v_index.size() > f_consumed;
   if( ( ! in_pool ) && ( ! v_pending.empty() ) ) {
    auto t = std::move( v_pending.front() );
    v_pending.pop_front();
    lock.unlock();
    make_here( t.second );
    return( t.first );
    }
   lock.unlock();
   if( ! in_pool )
    return( Executor::npos );
   const std::size_t a = f_g.wait_any();
   lock.lock();
   if( a != Executor::npos ) {
    ++f_consumed;
    return( v_index[ a ] );
    }
   // none left in the pool: the group of ADS has stopped
   f_consumed = v_index.size();
   f_stopped = true;
   }
  }

 void wait( void ) override {
  while( wait_any() != Executor::npos ) {}
  std::exception_ptr e;
  try {
   f_g.wait();
   }
  catch( ... ) {
   e = std::current_exception();
   }
  std::lock_guard< std::mutex > lock( f_m );
  if( f_inflight > 0 )  // tasks never made after a stop
   f_e.release( std::exchange( f_inflight , 0 ) );
  f_stopped = false;
  if( ! e )
   e = std::exchange( f_error , nullptr );
  f_error = nullptr;
  if( e )
   std::rethrow_exception( e );
  }

 void cancel( void ) override {
  std::lock_guard< std::mutex > lock( f_m );
  v_pending.clear();
  f_stopped = true;
  f_g.cancel();
  }

 private:

 /// the task f of index i handed to the group of ADS, under f_m
 void hand( std::size_t i , std::function< void( void ) > f ) {
  v_index.push_back( i );
  f_g.run( [ this , f = std::move( f ) ]( void ) mutable {
   struct Next {
    PoolGroup * g;
    ~Next() { g->next(); }
    } next{ this };
   f();
   } );
  }

 /// a task of the pool has returned: its token goes to the next task
 void next( void ) noexcept {
  std::lock_guard< std::mutex > lock( f_m );
  if( ( ! f_stopped ) && ( ! v_pending.empty() ) ) {
   auto t = std::move( v_pending.front() );
   v_pending.pop_front();
   try {
    hand( t.first , std::move( t.second ) );
    return;
    }
   catch( ... ) {  // cannot be handed: stop the group
    f_stopped = true;
    if( ! f_error )
     f_error = std::current_exception();
    }
   }
  --f_inflight;
  f_e.release( 1 );
  }

 /// the task f made on the calling thread, its exception kept for wait()
 void make_here( std::function< void( void ) > & f ) {
  try {
   Node::CurrentScope s( & f_e );
   f();
   }
  catch( ... ) {
   std::lock_guard< std::mutex > lock( f_m );
   if( ! f_error )
    f_error = std::current_exception();
   f_stopped = true;
   v_pending.clear();
   f_g.cancel();
   }
  }

 Node & f_e;                      ///< the Executor of the group
 ADS::ContextExecutor< ADS::ThreadPool > f_cx;  ///< the pool, with hooks
 std::mutex f_m;                  ///< guards all the fields below
 std::deque< std::pair< std::size_t , std::function< void( void ) > > >
  v_pending;                      ///< the tasks waiting for a token
 std::vector< std::size_t > v_index;  ///< the index of each task of ADS
 std::size_t f_next = 0;          ///< the index of the next task
 std::size_t f_consumed = 0;      ///< the tasks of ADS returned so far
 int f_inflight = 0;              ///< the tokens held by the tasks
 bool f_stopped = false;          ///< no task is handed any more
 std::exception_ptr f_error;      ///< the first exception of a task here
 ADS::ContextExecutor< ADS::ThreadPool >::task_group f_g;  ///< of ADS
 };

/*--------------------------------------------------------------------------*/
/*------------------------- METHODS OF Node --------------------------------*/
/*--------------------------------------------------------------------------*/

void Node::parallel_for( std::size_t n ,
			 const std::function< void( std::size_t ) > & f )
{
 if( n == 0 )
  return;

 const int want = int( std::min( n - 1 , std::size_t( f_q - 1 ) ) );
 const int k = want > 0 ? reserve( want ) : 0;
 if( k == 0 ) {
  CurrentScope s( this );
  for( std::size_t i = 0 ; i < n ; ++i )
   f( i );
  return;
  }

 std::atomic< std::size_t > next( 0 );  // the next index to claim
 std::atomic< int > done( 0 );          // the slots that have returned

 // the tokens of the slots that never returned, given back at the end
 struct Rest {
  Node * v;
  int k;
  std::atomic< int > & done;
  ~Rest() {
   const int d = done.load( std::memory_order_relaxed );
   if( d < k )
    v->release( k - d );
   }
  } rest{ this , k , done };

 auto slot = [ & ]( std::size_t ) {
  struct Leave {  // the first k slots give back their token
   Node * v;
   int k;
   std::atomic< int > & done;
   ~Leave() {
    if( done.fetch_add( 1 , std::memory_order_relaxed ) < k )
     v->release( 1 );
    }
   } leave{ this , k , done };
  try {
   for( ; ; ) {
    const std::size_t i = next.fetch_add( 1 , std::memory_order_relaxed );
    if( i >= n )
     return;
    f( i );
    }
   }
  catch( ... ) {
   next.store( n , std::memory_order_relaxed );  // the others stop
   throw;
   }
  };

 Team team( *f_pool , std::size_t( k + 1 ) );
 ADS::ContextExecutor< Team > cx( team , hooks() );
 cx.bulk( std::size_t( k + 1 ) , slot );
 }

/*--------------------------------------------------------------------------*/

int Node::run_gang( int k , const std::function< void( int , int ) > & f )
{
 if( k < 1 )
  return( 0 );

 const int r = k > 1 ? reserve( std::min( k , f_q ) - 1 ) : 0;
 if( r == 0 ) {
  CurrentScope s( this );
  f( 0 , 1 );
  return( 1 );
  }

 // the tokens of the workers that the run has not granted are given back
 // by its first call, the others at the end
 std::atomic< int > early( 0 );
 struct Rest {
  Node * v;
  int r;
  std::atomic< int > & early;
  ~Rest() { v->release( r - early.load( std::memory_order_relaxed ) ); }
  } rest{ this , r , early };

 Team team( *f_pool , std::size_t( r + 1 ) );
 ADS::ContextExecutor< Team > cx( team , hooks() );
 const std::size_t w = cx.run_upto(
   std::size_t( r + 1 ) ,
   [ & ]( std::size_t i , std::size_t wi ) {
    if( ( i == 0 ) && ( int( wi ) < r + 1 ) ) {
     early.store( r + 1 - int( wi ) , std::memory_order_relaxed );
     release( r + 1 - int( wi ) );
     }
    f( int( i ) , int( wi ) );
    } ,
   ADS::RunFallback::alone );
 return( int( w ) );
 }

/*--------------------------------------------------------------------------*/

std::unique_ptr< Executor::TaskGroup > Node::new_TaskGroup( void )
{
 if( f_q <= 1 )
  return( new_inline_TaskGroup( this ) );
 return( std::make_unique< PoolGroup >( *this ) );
 }

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/
/*----------------------- METHODS OF Executor ------------------------------*/
/*--------------------------------------------------------------------------*/

std::unique_ptr< Executor > Executor::new_ThreadPool( int p )
{
 return( std::make_unique< Node >( p ) );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File ExecutorThreadPool.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
