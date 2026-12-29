/*--------------------------------------------------------------------------*/
/*------------------------- File tests_Executor.cpp ------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for the Executor [see Executor.h] and for the rule by which a
 * Solver gets its own [see Solver::executor()]: the calls of a parallel loop
 * all made once, with the Executor that runs them as the current one; the
 * quota of each node of a tree of three levels or more never exceeded by the
 * calls running in its subtree; the threads of a loop given back when it
 * returns, also when a call throws; the gangs, whose workers wait for each
 * other at a barrier while other loops flood the pool, also when they are
 * opened inside a loop; the groups of tasks, each returned once by
 * wait_any(), with at most the quota running at once, and their
 * exceptions and cancellation; nested loops and groups that wait for their
 * children on a pool of two threads, which must end; and the Executor of a
 * Solver at the root, below an Executor given to it and inside a loop of
 * another one. Only bounds are checked, never how many threads a loop has
 * actually got, which depends on the load of the machine.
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

#include "Executor.h"
#include "FakeSolver.h"

#include <algorithm>
#include <atomic>
#include <barrier>
#include <chrono>
#include <iostream>
#include <mutex>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;
using namespace std::chrono_literals;

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/

/// the calls running in a subtree, and the most seen at once

class Gauge {
 public:
 void enter( void ) {
  const int a = ++f_now;
  int m = f_max.load();
  while( ( a > m ) && ( ! f_max.compare_exchange_weak( m , a ) ) ) {}
  }
 void leave( void ) { --f_now; }
 [[nodiscard]] int max( void ) const { return( f_max.load() ); }
 [[nodiscard]] int now( void ) const { return( f_now.load() ); }

 private:
 std::atomic< int > f_now{ 0 };
 std::atomic< int > f_max{ 0 };
 };

/*--------------------------------------------------------------------------*/
/// a Solver whose compute() runs body on the Executor of the call

class PoolSolver : public FakeSolver {
 public:
 using FakeSolver::set_par;

 void set_par( idx_type par , int value ) override {
  if( par == intMaxThread )
   f_max_thread = value;
  }

 [[nodiscard]] int get_int_par( idx_type par ) const override {
  if( par == intMaxThread )
   return( f_max_thread );
  return( FakeSolver::get_int_par( par ) );
  }

 int compute( bool changedvars = true ) override {
  Executor & e = executor();
  f_last = & e;
  f_last_q = e.concurrency();
  if( f_body )
   f_body( e );
  return( kOK );
  }

 std::function< void( Executor & ) > f_body;  ///< what compute() runs
 Executor * f_last = nullptr;  ///< the Executor of the last compute()
 int f_last_q = 0;             ///< its concurrency()

 private:
 int f_max_thread = 1;
 };

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

/// a short busy wait, so that the calls of a loop overlap

static void work( void )
{
 const auto end = std::chrono::steady_clock::now() + 200us;
 while( std::chrono::steady_clock::now() < end ) {}
 }

/*--------------------------------------------------------------------------*/
/// every call made once, with the Executor as the current one

static void test_loop( const std::string & name , int p )
{
 auto ex = Executor::new_Executor( name , p );
 assert( ex->concurrency() == ( name == "Sequential" ? 1 : p ) );
 assert( Executor::current() == nullptr );

 const std::size_t n = 1000;
 std::vector< std::atomic< int > > hit( n );
 std::atomic< bool > wrong( false );
 ex->parallel_for( n , [ & ]( std::size_t i ) {
  ++hit[ i ];
  if( Executor::current() != ex.get() )
   wrong = true;
  } );
 assert( ! wrong );
 for( auto & h : hit )
  assert( h == 1 );
 assert( Executor::current() == nullptr );

 ex->parallel_for( 0 , []( std::size_t ) { assert( false ); } );
 }

/*--------------------------------------------------------------------------*/
/// the quotas of a tree of three levels, plus a fourth by current()

static void test_nesting( int p )
{
 auto root = Executor::new_Executor( "ThreadPool" , p );
 const int m = 3 , q1 = std::max( 1 , p / 2 ) , q2 = 2;

 Gauge g0;
 std::vector< Gauge > g1( m );
 std::vector< Gauge > g2( m * m );
 std::atomic< long > sum( 0 );
 std::atomic< bool > wrong( false );

 auto children = root->split( std::vector< int >( m , q1 ) );
 root->parallel_for( m , [ & ]( std::size_t c ) {
  auto & child = *children[ c ];
  auto grand = child.split( std::vector< int >( m , q2 ) );
  child.parallel_for( m , [ & ]( std::size_t d ) {
   auto & gc = *grand[ d ];
   gc.parallel_for( 8 , [ & ]( std::size_t ) {
    // the fourth level, as a Solver finds it inside the loop
    auto leaf = Executor::current()->split( 1 );
    if( leaf->concurrency() != 1 )
     wrong = true;
    leaf->parallel_for( 4 , [ & ]( std::size_t k ) {
     g0.enter();
     g1[ c ].enter();
     g2[ c * m + d ].enter();
     work();
     sum += long( k + 1 );
     g2[ c * m + d ].leave();
     g1[ c ].leave();
     g0.leave();
     } );
    } );
   } );
  } );

 assert( ! wrong );
 assert( sum == long( m * m * 8 * 10 ) );
 assert( g0.max() <= p );
 for( auto & g : g1 )
  assert( g.max() <= q1 );
 for( auto & g : g2 )
  assert( g.max() <= q2 );
 std::cout << "  nesting, p = " << p << ": at most " << g0.max()
	   << " calls at once in the root" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a gang of the whole pool, which is granted once the tokens are back

static bool full_gang( Executor & ex )
{
 const int p = ex.concurrency();
 for( int t = 0 ; t < 5000 ; ++t ) {
  if( ex.run_gang( p , []( int , int ) {} ) == p )
   return( true );
  std::this_thread::sleep_for( 1ms );
  }
 return( false );
 }

/*--------------------------------------------------------------------------*/
/// the first exception of a loop, and the threads given back after it

static void test_exception( int p )
{
 auto root = Executor::new_Executor( "ThreadPool" , p );
 auto child = root->split( p );
 std::atomic< int > made( 0 );
 bool thrown = false;
 try {
  child->parallel_for( 10000 , [ & ]( std::size_t i ) {
   ++made;
   if( i == 7 )
    throw( std::runtime_error( "call 7" ) );
   } );
  }
 catch( const std::runtime_error & e ) {
  thrown = std::string( e.what() ) == "call 7";
  }
 assert( thrown );
 assert( made < 10000 );  // the others have stopped
 assert( full_gang( *root ) );
 }

/*--------------------------------------------------------------------------*/
/// gangs meeting at a barrier while the pool is flooded

static void test_gang( int p )
{
 auto root = Executor::new_Executor( "ThreadPool" , p );
 auto a = root->split( p );
 auto b = root->split( p );
 std::atomic< bool > wrong( false );

 auto gang = [ & ]( Executor & ex , int k ) {
  std::mutex mx;
  std::set< std::thread::id > ids;
  std::barrier< > * meet = nullptr;
  std::once_flag once;
  std::unique_ptr< std::barrier< > > hold;
  const int w = ex.run_gang( k , [ & ]( int i , int wi ) {
   std::call_once( once , [ & ] {
    hold = std::make_unique< std::barrier< > >( wi );
    meet = hold.get();
    } );
   {
    std::lock_guard< std::mutex > lock( mx );
    ids.insert( std::this_thread::get_id() );
    }
   for( int r = 0 ; r < 20 ; ++r )
    meet->arrive_and_wait();
   if( ( i >= wi ) || ( Executor::current() != & ex ) )
    wrong = true;
   } );
  if( ( w < 1 ) || ( w > k ) || ( int( ids.size() ) != w ) )
   wrong = true;
  return( w );
  };

 // a flood of short calls on a, a gang on b at the same time
 std::thread flood( [ & ] {
  for( int r = 0 ; r < 20 ; ++r )
   a->parallel_for( 200 , []( std::size_t ) { work(); } );
  } );
 int widest = 0;
 for( int r = 0 ; r < 20 ; ++r )
  widest = std::max( widest , gang( *b , std::max( 2 , p / 2 ) ) );
 flood.join();

 // gangs opened inside the calls of a loop, which never wait for threads
 root->parallel_for( 4 , [ & ]( std::size_t ) {
  auto c = Executor::current()->split( p );
  gang( *c , 3 );
  } );

 assert( ! wrong );
 assert( full_gang( *root ) );
 std::cout << "  gangs, p = " << p << ": widest " << widest << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a group of tasks: each returned once, the quota, exceptions, cancel

static void test_group( const std::string & name , int p , int q )
{
 auto root = Executor::new_Executor( name , p );
 auto ex = root->split( q );
 const int qq = ex->concurrency();
 Gauge g;
 std::atomic< bool > wrong( false );

 {
  auto grp = ex->new_TaskGroup();
  const std::size_t n = 50;
  for( std::size_t i = 0 ; i < n ; ++i )
   assert( grp->run( [ & ] {
    g.enter();
    work();
    if( Executor::current() != ex.get() )
     wrong = true;
    g.leave();
    } ) == i );
  std::vector< int > seen( 2 * n , 0 );
  std::size_t handed = n;
  for( std::size_t i ; ( i = grp->wait_any() ) != Executor::npos ; ) {
   assert( i < handed );
   ++seen[ i ];
   if( ( i < n ) && ( i % 10 == 0 ) )  // more tasks while some run
    assert( grp->run( [ & ] { work(); } ) == handed++ );
   }
  grp->wait();
  for( std::size_t i = 0 ; i < handed ; ++i )
   assert( seen[ i ] == 1 );
  assert( ! wrong );
  assert( g.max() <= qq );
  }

 {
  auto grp = ex->new_TaskGroup();
  for( int i = 0 ; i < 20 ; ++i )
   grp->run( [ i ] {
    if( i == 3 )
     throw( std::runtime_error( "task 3" ) );
    } );
  bool thrown = false;
  try {
   grp->wait();
   }
  catch( const std::runtime_error & e ) {
   thrown = std::string( e.what() ) == "task 3";
   }
  assert( thrown );
  // usable again after the wait
  std::atomic< int > made( 0 );
  grp->run( [ & ] { ++made; } );
  grp->wait();
  assert( made == 1 );
  }

 {
  auto grp = ex->new_TaskGroup();
  std::atomic< int > made( 0 );
  for( int i = 0 ; i < 100 ; ++i )
   grp->run( [ & ] { ++made; std::this_thread::sleep_for( 1ms ); } );
  grp->cancel();
  grp->wait();
  assert( made <= 100 );
  }

 {  // destroyed without a wait
  auto grp = ex->new_TaskGroup();
  for( int i = 0 ; i < 30 ; ++i )
   grp->run( [] { std::this_thread::sleep_for( 100us ); } );
  }

 if( name != "Sequential" )
  assert( full_gang( *root ) );
 }

/*--------------------------------------------------------------------------*/
/// loops and groups that wait for their children, deep, on two threads

static void test_no_deadlock( void )
{
 auto root = Executor::new_Executor( "ThreadPool" , 2 );
 std::atomic< long > leaves( 0 );
 std::function< void( Executor & , int ) > down =
  [ & ]( Executor & e , int depth ) {
  if( depth == 0 ) {
   ++leaves;
   return;
   }
  if( depth % 2 ) {
   auto c = e.split( e.concurrency() );
   c->parallel_for( 3 , [ & ]( std::size_t ) {
    down( *Executor::current() , depth - 1 ); } );
   }
  else {
   auto grp = e.new_TaskGroup();
   for( int i = 0 ; i < 3 ; ++i )
    grp->run( [ & ] { down( *Executor::current() , depth - 1 ); } );
   grp->wait();
   }
  };
 for( int r = 0 ; r < 5 ; ++r )
  down( *root , 6 );
 assert( leaves == 5 * 729 );
 }

/*--------------------------------------------------------------------------*/
/// the Executor of a Solver [see Solver::executor()]

static void test_solver( int p )
{
 PoolSolver s;

 // the root: intMaxThread threads, kept from one call to the next
 s.set_par( Solver::intMaxThread , p );
 s.compute();
 assert( s.f_last_q == p );
 auto first = s.f_last;
 s.compute();
 assert( s.f_last == first );
 s.set_par( Solver::strExecutor , std::string( "Sequential" ) );
 assert( s.get_str_par( Solver::strExecutor ) == "Sequential" );
 assert( s.str_par_str2idx( "strExecutor" ) == Solver::strExecutor );
 s.compute();
 assert( s.f_last_q == 1 );
 s.set_par( Solver::strExecutor , std::string( "" ) );
 s.set_par( Solver::intMaxThread , 1 );
 s.compute();
 assert( s.f_last_q == 1 );

 // below an Executor given: intMaxThread bounds the share, 0 no bound
 auto root = Executor::new_Executor( "ThreadPool" , p );
 s.set_executor( root.get() );
 assert( s.get_executor() == root.get() );
 s.set_par( Solver::intMaxThread , 2 );
 s.compute();
 assert( s.f_last_q == std::min( 2 , p ) );
 s.set_par( Solver::intMaxThread , 0 );
 s.compute();
 assert( s.f_last_q == p );
 s.set_executor();

 // inside a loop of another Executor: a share of it
 std::vector< PoolSolver > inner( 4 );
 for( auto & i : inner ) {
  i.set_par( Solver::intMaxThread , 0 );
  i.f_body = []( Executor & e ) {
   e.parallel_for( 8 , []( std::size_t ) { work(); } ); };
  }
 std::atomic< bool > wrong( false );
 root->parallel_for( inner.size() , [ & ]( std::size_t k ) {
  inner[ k ].compute();
  if( inner[ k ].f_last_q != p )
   wrong = true;
  } );
 assert( ! wrong );
 }

/*--------------------------------------------------------------------------*/
/*--------------------------------- MAIN -----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( void )
{
 const int hw = std::max( 2 , int( std::thread::hardware_concurrency() ) );
 const int p = std::min( 8 , hw );

 for( int r = 0 ; r < 3 ; ++r ) {
  test_loop( "Sequential" , 1 );
  test_loop( "ThreadPool" , p );
  test_loop( "" , 2 );
  test_nesting( p );
  test_nesting( 3 );
  test_exception( p );
  test_gang( p );
  test_group( "Sequential" , 1 , 1 );
  test_group( "ThreadPool" , p , p );
  test_group( "ThreadPool" , p , 2 );
  test_group( "ThreadPool" , p , 1 );
  test_no_deadlock();
  test_solver( p );
  }

 bool thrown = false;
 try {
  auto ex = Executor::new_Executor( "NoSuchExecutor" , 2 );
  }
 catch( const std::invalid_argument & ) {
  thrown = true;
  }
 assert( thrown );

 std::cout << "Executor_test: all tests passed" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*----------------------- End File tests_Executor.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
