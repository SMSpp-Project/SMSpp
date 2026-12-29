/*--------------------------------------------------------------------------*/
/*----------------------------- File Executor.h ----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file of the *abstract* class Executor, the threads on which a
 * :ThinComputeInterface runs the parallel parts of its computation, which
 * can be split recursively among the inner :ThinComputeInterface it drives,
 * along the tree of the Block. The concrete executors are built by name
 * [see Executor::new_Executor()].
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
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __Executor
 #define __Executor
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

/*--------------------------------------------------------------------------*/
/*----------------------------- NAMESPACE ----------------------------------*/
/*--------------------------------------------------------------------------*/
/// namespace for the Structured Modeling System++ (SMS++)

namespace SMSpp_di_unipi_it
{

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup Executor_CLASSES Classes in Executor.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*---------------------------- CLASS Executor ------------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// the threads of a computation, recursively divisible among its parts
/** An Executor gives a :ThinComputeInterface (typically a :Solver) at most
 * concurrency() threads, the calling one included, on which it runs the
 * parallel parts of its computation in three forms:
 *
 * - parallel_for( n , f ) makes the calls f( 0 ) , ... , f( n - 1 ) and
 *   returns when all have returned; the calls may run on any thread, the
 *   calling one included, and in any order. The first exception thrown by
 *   a call stops the calls not yet started, and is thrown again once those
 *   started have returned;
 *
 * - a TaskGroup [see new_TaskGroup()] takes the tasks one at a time, and
 *   gives back the index of the first that has returned [see
 *   TaskGroup::wait_any()], so that the caller can use a result as soon as
 *   it is there and hand a new task;
 *
 * - run_gang( k , f ) makes the calls f( i , w ), i = 0 , ... , w - 1, of a
 *   *gang* of w workers that run at the same time on w distinct threads, and
 *   that may hence wait for each other (say, workers that exchange their
 *   work and meet at the end); w is k if k - 1 threads are free at once, and
 *   1 (the call f( 0 , 1 ) on the caller) otherwise, so that f has to work
 *   with any width it is given. A gang never waits for a thread, and no
 *   thread of a gang runs other work while it is in the gang.
 *
 * The threads of an Executor can be split among the inner
 * :ThinComputeInterface that the computation drives [see split()], each
 * child receiving an Executor of its own with a quota of the threads of
 * its father; the children can be split in turn, along the tree of the
 * Block. Throughout the tree, the threads used by the subtree of an
 * Executor are at most its concurrency(), and the threads that a child
 * leaves as soon as it has no more work to give them go back to its
 * father, and hence to the parallel parts that its siblings start
 * afterwards. A thread that waits for its calls or its tasks runs only work
 * of its own subtree, so that the nesting can neither deadlock nor make
 * the stack grow without bound.
 *
 * While a call of parallel_for(), a task of a TaskGroup or a call of a gang
 * runs, current() gives the Executor that runs it, so that a
 * :ThinComputeInterface computed inside it [see Solver::executor()] can
 * take its share of the same threads instead of starting threads of its
 * own.
 *
 * The concrete Executor are built by new_Executor() from a name: "" or
 * "ThreadPool" for a pool of threads with work stealing, "Sequential" for
 * the calling thread alone. A child must not outlive its father, nor a
 * TaskGroup its Executor. */

class Executor
{
/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

/*--------------------------------------------------------------------------*/
/*---------------------------- PUBLIC TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/

 /// the index of no task [see TaskGroup::wait_any()]
 static constexpr std::size_t npos = std::size_t( -1 );

/*--------------------------------------------------------------------------*/
 /// a group of tasks on an Executor
 /** A TaskGroup takes its tasks one at a time by run(), which returns the
  * index of the task (the number of the calls of run() before it), and
  * runs them on the threads of its Executor, at most as many at once as
  * the Executor allows. wait_any() returns the index of a task that has
  * returned and that it has not returned before, the first to return, or
  * npos if no task is left; wait() returns when all the tasks have
  * returned, and throws again the first exception that a task has thrown
  * (a task that throws counts as returned for wait_any()). After cancel(),
  * the tasks not yet started are never made, nor returned by wait_any().
  * The thread that waits makes tasks of the group, and only of the group,
  * while it waits. A TaskGroup that is destroyed without having been
  * waited for cancels its tasks and waits for those started, dropping
  * their exceptions; a task must not wait for its own group. */

 class TaskGroup
 {
  public:

  virtual ~TaskGroup() = default;

  /// hands the group the task f, returning its index
  virtual std::size_t run( std::function< void( void ) > f ) = 0;

  /// the index of the first task returned and not returned before, npos if
  /// none is left
  [[nodiscard]] virtual std::size_t wait_any( void ) = 0;

  /// returns when all the tasks have returned, throwing the first
  /// exception of a task
  virtual void wait( void ) = 0;

  /// the tasks not yet started are never made
  virtual void cancel( void ) = 0;
  };

/*--------------------------------------------------------------------------*/
/*------------------------ DESTRUCTING Executor ----------------------------*/
/*--------------------------------------------------------------------------*/

 virtual ~Executor() = default;

/*--------------------------------------------------------------------------*/
/*--------------------- BUILDING AN Executor BY NAME -----------------------*/
/*--------------------------------------------------------------------------*/
 /// a new Executor of \p p threads of the kind named by \p name
 /** Returns a new Executor of \p p threads (\p p >= 1, the calling one
  * included) of the kind named by \p name: "" or "ThreadPool" for a pool of
  * \p p - 1 threads with work stealing besides the caller, "Sequential"
  * for the calling thread alone. A pool of 1 thread is the calling thread
  * alone, and so is a pool whose threads cannot be created (say, when the
  * process is at its limit of threads). Throws std::invalid_argument for
  * an unknown name. */

 [[nodiscard]] static std::unique_ptr< Executor > new_Executor(
					      const std::string & name , int p );

/*--------------------------------------------------------------------------*/
/*-------------------------- THE OPERATIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

 /// the number of threads of the Executor, the calling one included
 [[nodiscard]] virtual int concurrency( void ) const = 0;

/*--------------------------------------------------------------------------*/
 /// a child Executor with a quota of \p q threads
 /** Returns a child of this Executor whose subtree uses at most
  * min( \p q , concurrency() ) threads (at least 1). The threads of all
  * the children of an Executor are at most its concurrency() together, and
  * a child may use those that its siblings leave free; hence, a child with
  * the whole quota of its father takes what the others do not use, and
  * explicit quotas whose sum is concurrency() keep the children apart. The
  * child must not outlive its father. */

 [[nodiscard]] virtual std::unique_ptr< Executor > split( int q ) = 0;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// one child per element of \p q, with that quota [see split( int )]

 [[nodiscard]] std::vector< std::unique_ptr< Executor > > split(
					       const std::vector< int > & q );

/*--------------------------------------------------------------------------*/
 /// the calls f( 0 ) , ... , f( n - 1 ), on the threads of the Executor

 virtual void parallel_for( std::size_t n ,
			    const std::function< void( std::size_t ) > & f )
  = 0;

/*--------------------------------------------------------------------------*/
 /// a gang of at most \p k workers f( i , w ), i < w; returns w

 virtual int run_gang( int k , const std::function< void( int , int ) > & f )
  = 0;

/*--------------------------------------------------------------------------*/
 /// a new group of tasks on the Executor, which must outlive it

 [[nodiscard]] virtual std::unique_ptr< TaskGroup > new_TaskGroup( void )
  = 0;

/*--------------------------------------------------------------------------*/
 /// the Executor whose work the calling thread is doing, if any
 /** Returns the Executor that runs the call of parallel_for(), the task of a
  * TaskGroup or the call of a gang in which the calling thread is, and
  * nullptr if it is in none. */

 [[nodiscard]] static Executor * current( void );

/*--------------------------------------------------------------------------*/
/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

 /// installs \p e as the current() Executor, returning the one it replaces

 static Executor * set_current( Executor * e ) noexcept;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the current() Executor set for the life of the object

 class CurrentScope
 {
  public:
  explicit CurrentScope( Executor * e ) noexcept
   : f_old( set_current( e ) ) {}
  CurrentScope( const CurrentScope & ) = delete;
  CurrentScope & operator=( const CurrentScope & ) = delete;
  ~CurrentScope() { set_current( f_old ); }

  private:
  Executor * f_old;  ///< the Executor current before
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// a group whose tasks run on the calling thread, while it waits
 /** The TaskGroup of an Executor that has no thread to give to its tasks
  * (a Sequential one, or a child with no free thread): wait_any() makes the
  * next task and returns its index, and wait() makes all of them, each
  * with \p e as the current() Executor. */

 [[nodiscard]] static std::unique_ptr< TaskGroup > new_inline_TaskGroup(
							      Executor * e );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// a new pool of \p p threads with work stealing [see new_Executor()]

 [[nodiscard]] static std::unique_ptr< Executor > new_ThreadPool( int p );

/*--------------------------------------------------------------------------*/

 };   // end( class Executor )

/** @} end( group( Executor_CLASSES ) ) */

/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* Executor.h included */

/*--------------------------------------------------------------------------*/
/*--------------------------- End File Executor.h --------------------------*/
/*--------------------------------------------------------------------------*/
