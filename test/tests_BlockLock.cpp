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

#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>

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
/*--------------------------------- MAIN -----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( void )
{
 assert( lock_in_the_window( false ) );
 assert( lock_in_the_window( true ) );

 std::cout << "All tests passed!!" << std::endl;

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- End File tests_BlockLock.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
