/** @file
 * Unit tests for the lock of a Block taken by turns from different threads.
 *
 * Block::lock() takes the ownership of a Block, then locks its sub-Block, and
 * only then records the thread of the new owner, so that, for the time the
 * sub-Block take, the thread recorded is the one of the former owner. A
 * lock() or a read_lock() from that thread, made in that window, has to wait
 * for the new owner, not fail as if the Block were owned in its own thread.
 * The window is held open by a sub-Block whose lock() pauses, so that the
 * test is deterministic: the caller enters lock(), then read_lock(), while
 * the new owner is paused, and either has to succeed.
 *
 * read_lock() and read_unlock() made at the same time by a few threads, each
 * many times, never find the Block as if it were not read-locked, and leave
 * it free.
 *
 * Solver::LentId lends an identity to a Solver, or to a range of them, and
 * gives each back the one it had, when the object is destroyed (also by an
 * exception) or by give_back().
 *
 * BoxSolver::compute(), which writes the Variable of its Block, waits for a
 * lock of the Block that another thread holds, returns kBlockLocked under
 * one of another owner in its thread, goes on under one of its identity (as
 * lent to it), and gives the Block back.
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
#include "BoxSolver.h"
#include "FRealObjective.h"
#include "LinearFunction.h"
#include "OneVarConstraint.h"

#include <atomic>
#include <chrono>
#include <iostream>
#include <latch>
#include <stdexcept>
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

/// an AbstractBlock whose lock() pauses, when asked to, until it is let go

class PausingBlock : public AbstractBlock {
 public:
  std::atomic< bool > pause{ false } , entered{ false } , go{ false };

  bool lock( const void * owner ) override {
   if( pause ) {
    entered = true;
    while( ! go )
     std::this_thread::yield();
    }
   return( AbstractBlock::lock( owner ) );
   }
 };

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

/// whether a lock() (read == false) or a read_lock() (read == true) from the
/// thread of the former owner, made while a new owner of another thread is
/// paused on the sub-Block, waits for it rather than failing

static bool lock_in_the_window( bool read )
{
 auto father = new AbstractBlock();
 auto sub = new PausingBlock();
 father->add_nested_Block( sub );
 int a , b;

 // this thread owns the Block once, and gives it back
 if( ! father->lock( &a ) ) {
  delete father;
  return( false );
  }
 father->unlock( &a );

 // another thread takes the Block, and pauses before recording its thread
 sub->pause = true;
 std::thread tb( [ & ] {
  if( father->lock( &b ) ) {
   std::this_thread::sleep_for( std::chrono::milliseconds( 50 ) );
   father->unlock( &b );
   }
  } );
 while( ! sub->entered )
  std::this_thread::yield();
 sub->pause = false;

 // the window stays open until this thread is in lock() or read_lock()
 std::thread tc( [ & ] {
  std::this_thread::sleep_for( std::chrono::milliseconds( 300 ) );
  sub->go = true;
  } );

 bool ok = read ? father->read_lock() : father->lock( &a );
 if( ok ) {
  if( read )
   father->read_unlock();
  else
   father->unlock( &a );
  }
 else
  sub->go = true;

 tc.join();
 tb.join();
 delete father;
 return( ok );
 }

/*--------------------------------------------------------------------------*/
/// whether read_lock() and read_unlock() made at the same time by a few
/// threads, each many times, never throw and leave the Block free

static bool concurrent_read_locks( void )
{
 AbstractBlock block;
 const int nthreads = 4;
 std::atomic< bool > ok( true );
 std::latch start( nthreads );
 std::vector< std::thread > threads;
 for( int t = 0 ; t < nthreads ; ++t )
  threads.emplace_back( [ & ]() {
   start.arrive_and_wait();
   for( int k = 0 ; ( k < 50000 ) && ok ; ++k ) {
    if( ! block.read_lock() ) {
     ok = false;
     break;
     }
    try {
     block.read_unlock();
     }
    catch( ... ) {
     ok = false;
     }
    }
   } );
 for( auto & th : threads )
  th.join();
 return( ok && block.is_owned_by( nullptr ) );
 }

/*--------------------------------------------------------------------------*/
/// whether Solver::LentId lends an identity, to a Solver or to a range of
/// them, and gives back the one each had, at give_back(), at its end and
/// when an exception leaves

static bool lent_id( void )
{
 BoxSolver s;
 int a , b;
 bool ok = true;
 s.set_id( & a );
 {
  Solver::LentId lent( & s , & b );
  ok = ok && ( s.id() == & b );
  lent.give_back();
  ok = ok && ( s.id() == & a );
  }
 ok = ok && ( s.id() == & a );
 try {
  Solver::LentId lent( & s , & b );
  throw( std::runtime_error( "out" ) );
  }
 catch( const std::runtime_error & ) {}
 ok = ok && ( s.id() == & a );
 s.set_id();
 {
  Solver::LentId lent( & s , & b );
  Solver::LentId none( static_cast< Solver * >( nullptr ) , & b );
  }
 ok = ok && ( s.id() == static_cast< void * >( & s ) );

 // a range, nullptr entries comprised, each given back its own identity
 BoxSolver t;
 t.set_id( & a );
 {
  std::vector< Solver * > range{ & s , nullptr , & t };
  Solver::LentId lent( range , & b );
  ok = ok && ( s.id() == & b ) && ( t.id() == & b );
  }
 return( ok && ( s.id() == static_cast< void * >( & s ) ) &&
         ( t.id() == & a ) );
 }

/*--------------------------------------------------------------------------*/
/// whether BoxSolver::compute() waits for a lock of the Block that another
/// thread holds, returns kBlockLocked under one of another owner in this
/// thread, goes on under one of its identity, and gives the Block back

static bool box_solver_lock( void )
{
 // min x , 0 <= x <= 1
 auto b = new AbstractBlock();
 auto x = new std::vector< ColVariable >( 1 );
 b->add_static_variable( *x , "x" );
 b->get_static_variable_groups().back()->set_storage_deleter(
					       [ x ]( void ) { delete x; } );
 auto box = new std::vector< BoxConstraint >( 1 );
 ( *box )[ 0 ].set_variable( & ( *x )[ 0 ] );
 ( *box )[ 0 ].set_lhs( 0 );
 ( *box )[ 0 ].set_rhs( 1 );
 b->add_static_constraint( *box , "box" );
 b->get_static_constraint_groups().back()->set_storage_deleter(
					   [ box ]( void ) { delete box; } );
 LinearFunction::v_coeff_pair cost = { { & ( *x )[ 0 ] , 1 } };
 auto obj = new FRealObjective( b , new LinearFunction( std::move( cost ) ) );
 obj->set_sense( Objective::eMin , eNoMod );
 b->set_objective( obj );
 auto bs = new BoxSolver();
 b->register_Solver( bs );

 bool ok = true;
 int other = 0;  // the identity of another owner

 // a lock of another thread: compute() waits until it is given back
 {
  std::latch held( 1 );
  std::latch release( 1 );
  std::atomic< bool > done = false;
  bool locked = false;
  int st = Solver::kUnEval;
  std::thread holder( [ & ]() {
   locked = b->lock( & other );
   held.count_down();
   release.wait();
   if( locked )
    b->unlock( & other );
   } );
  held.wait();
  std::thread solver( [ & ]() {
   st = bs->compute();
   done = true;
   } );
  std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
  const bool waited = ! done;
  release.count_down();
  holder.join();
  solver.join();
  ok &= locked && waited && ( st == Solver::kOK );
  }

 // a lock of another owner in this thread
 if( b->lock( & other ) ) {
  ok &= ( bs->compute() == Solver::kBlockLocked );
  b->unlock( & other );
  }
 else
  ok = false;

 // a lock of the identity of the Solver, as lent to it
 if( b->lock( bs->id() ) ) {
  ok &= ( bs->compute() == Solver::kOK ) && b->is_owned_by( bs->id() );
  b->unlock( bs->id() );
  }
 else
  ok = false;

 // the Block is free after compute()
 if( b->lock( & other ) )
  b->unlock( & other );
 else
  ok = false;

 // the Objective given to the AbstractBlock is deleted after it [see
 // Block::set_objective()]
 b->unregister_Solver( bs , true );
 delete b;
 delete obj;
 return( ok );
 }

/*--------------------------------------------------------------------------*/
/*--------------------------------- MAIN -----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( void )
{
 assert( lock_in_the_window( false ) );
 assert( lock_in_the_window( true ) );
 assert( concurrent_read_locks() );
 assert( lent_id() );
 assert( box_solver_lock() );

 std::cout << "All tests passed!!" << std::endl;

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- End File tests_BlockLock.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
