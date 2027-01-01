/*--------------------------------------------------------------------------*/
/*------------------------ File C05FunctionBlock.h -------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the C05FunctionBlock class, the common base of the
 * C05Function that are also a Block and are computed by a Solver of their
 * unique sub-Block (the "inner Block"), which C05FunctionBlock registers
 * there, keeps and removes.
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

#ifndef __C05FunctionBlock
 #define __C05FunctionBlock
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <vector>

#include "Block.h"

#include "C05Function.h"

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
 class BlockSolverConfig;  // forward definition of BlockSolverConfig

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup C05FunctionBlock_CLASSES Classes in C05FunctionBlock.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*---------------------- CLASS C05FunctionBlock ----------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// a C05Function that is a Block computed by a Solver of its inner Block
/** C05FunctionBlock is the base of the C05Function that are also a Block
 * with a unique sub-Block, the "inner Block", and compute their value by
 * a Solver of the inner Block, the "inner Solver". What it holds is the
 * inner Solver:
 *
 *     THE INNER Solver IS ALWAYS ONE THAT THE C05FunctionBlock HAS
 *     REGISTERED ITSELF TO THE INNER Block
 *
 * Other Solver may be registered to the inner Block by anybody else: they
 * are allowed and ignored. The C05FunctionBlock receives its Solver in one
 * of two ways, which share one slot (setting one drops the other):
 *
 * - a BlockSolverConfig [see set_inner_BlockSolverConfig()], which is
 *   cloned, so that the caller keeps its object; all the Solver it names
 *   are registered, and the inner Solver is the one in position
 *   get_inner_Solver_index() among them;
 *
 * - a Solver already built by the caller [see set_inner_Solver()], which
 *   the C05FunctionBlock registers as it does those of a BlockSolverConfig.
 *
 * The Solver are registered ("attached") at the first compute() of the
 * derived class, or at the first attach_inner_Solver(), whichever comes
 * first, never when they are given: a C05FunctionBlock that is never
 * computed builds no Solver, and one computed in a thread of an outer
 * Solver builds its Solver in that thread. An error of the Solver (say, a
 * model it refuses) therefore comes out of the first compute(); whoever
 * wants it earlier calls attach_inner_Solver(). An attach that throws
 * leaves nothing behind: what it has registered is un-registered and
 * deleted, and the next one starts again from the BlockSolverConfig.
 *
 * Since only the C05FunctionBlock un-registers its Solver, it keeps the
 * pointer to the inner Solver and never searches the list of the Solver
 * of the inner Block for it; when that list has changed [see
 * Block::get_Solver_version()], say because some other Solver has come or
 * gone, it only checks that the inner Solver is still there, and throws
 * std::logic_error if it is not. A BlockSolverConfig applied to the inner
 * Block by anybody else in setting or differential mode may replace or
 * delete the inner Solver, and it is this check that finds it out: the
 * inner Block is configured through the C05FunctionBlock, not directly.
 *
 * The inner Solver can be suspended, i.e., un-registered from the inner
 * Block without being deleted, and then registered again [see
 * suspend_inner_Solver()], so that, say, two outer Solver that share the
 * inner Block do not make the Solver of the other one see their changes.
 * It is detached, i.e., un-registered (and deleted, if it comes from the
 * BlockSolverConfig), when the C05FunctionBlock gets a new
 * BlockSolverConfig or Solver, a new inner Block, or is destroyed: the
 * BlockSolverConfig is kept, so that the next compute() attaches it
 * again.
 *
 * A derived class has to call detach_inner_Solver() before it deletes or
 * changes its inner Block, and it computes with the Solver returned by
 * attach_inner_Solver(). The rules for threads are those of compute(): the
 * const getters write a mutable field, hence two threads can not access
 * the same C05FunctionBlock at the same time. */

class C05FunctionBlock : public C05Function , public Block
{
/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

/*--------------------------------------------------------------------------*/
/*---------------------- PUBLIC TYPES OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Public Types
 *  @{ */

 /// the same Index as that of ThinVarDepInterface and of Block
 using Index = ThinVarDepInterface::Index;

 /// the ticket of set_inner_BlockSolverConfig() and set_inner_Solver()
 using Ticket = unsigned long;

/** @} ---------------------------------------------------------------------*/
/*--------------------- CONSTRUCTOR AND DESTRUCTOR -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructor and destructor
 *  @{ */

 /// constructor: no inner Block, no BlockSolverConfig, no Solver

 explicit C05FunctionBlock( Observer * observer = nullptr )
  : C05Function( observer ) , Block( nullptr ) {}

/*--------------------------------------------------------------------------*/
 /// destructor: deletes what is given and not attached
 /** The derived class has already detached the inner Solver [see
  * detach_inner_Solver()], since its inner Block may be gone by now. */

 ~C05FunctionBlock() override;

/** @} ---------------------------------------------------------------------*/
/*------------------ METHODS FOR HANDLING THE INNER Solver -----------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for handling the inner Solver
 *  @{ */

 /// gives the BlockSolverConfig of the Solver of the inner Block
 /** Detaches the current inner Solver, if any, drops the Solver of
  * set_inner_Solver(), if any, and keeps a clone of \p bsc (nullptr: no
  * BlockSolverConfig, hence no inner Solver), which is apply()-ed to the
  * inner Block by the next attach [see attach_inner_Solver()]; \p bsc is
  * not used after the call. The clone is apply()-ed in additive mode
  * [see BlockSolverConfig::eAddMode] whatever is_diff() of \p bsc, since
  * it only adds its own Solver and never touches those of others; the
  * mode of the sub-BlockSolverConfig of an RBlockSolverConfig is that of
  * \p bsc, and one in setting mode is the responsibility of the caller.
  *
  * Returns a ticket, which reset_inner_BlockSolverConfig() takes to remove
  * this very BlockSolverConfig, and not one set by someone else later. */

 Ticket set_inner_BlockSolverConfig( const BlockSolverConfig * bsc );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// gives a Solver already built for the inner Block
 /** As set_inner_BlockSolverConfig(), with a Solver built by the caller in
  * place of a BlockSolverConfig: \p slv is registered to the inner Block by
  * the next attach and un-registered by the detach, and it is kept for the
  * next attach, until another BlockSolverConfig or Solver is given or the
  * C05FunctionBlock is destroyed, when it is deleted if \p own is true. If
  * someone else un-registers it meanwhile, it is forgotten (and never
  * deleted), since it may be gone. The index of the inner Solver has to be
  * 0 [see set_inner_Solver_index()]. Passing nullptr is the same as
  * set_inner_BlockSolverConfig( nullptr ). */

 Ticket set_inner_Solver( Solver * slv , bool own = true );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// removes the BlockSolverConfig (or Solver) given with ticket \p t
 /** If \p t is the ticket of the last set_inner_BlockSolverConfig() or
  * set_inner_Solver(), this is set_inner_BlockSolverConfig( nullptr ) and
  * true is returned; otherwise nothing is done and false is returned,
  * since someone else has given its own BlockSolverConfig since. */

 bool reset_inner_BlockSolverConfig( Ticket t );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the (clone of the) BlockSolverConfig given, nullptr if none

 [[nodiscard]] const BlockSolverConfig * get_inner_BlockSolverConfig( void )
  const { return( f_BSC ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// true if a BlockSolverConfig or a Solver has been given

 [[nodiscard]] bool has_inner_Solver_source( void ) const {
  return( f_BSC || f_slv );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// sets the index of the inner Solver among those attached
 /** The inner Solver is the \p i-th of the Solver of the BlockSolverConfig
  * [see BlockSolverConfig::get_Solvers()], the default being 0. If the
  * Solver are attached, \p i must be smaller than their number, otherwise
  * std::invalid_argument is thrown; before the attach the value is only
  * recorded, and the attach throws if it is too large. Changing it moves
  * the inner Solver among those attached, which stay registered. */

 void set_inner_Solver_index( Index i );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the index of the inner Solver [see set_inner_Solver_index()]

 [[nodiscard]] Index get_inner_Solver_index( void ) const {
  return( f_InnrSlvr );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// registers the Solver to the inner Block, if not done already
 /** Registers the Solver of the BlockSolverConfig, or the Solver given by
  * set_inner_Solver(), to the inner Block, as the first compute() of the
  * derived class does, and returns the inner Solver; if it is attached
  * already, it only returns it. Returns nullptr if there is neither a
  * BlockSolverConfig nor a Solver. Throws std::logic_error if there is no
  * inner Block or if the inner Solver is suspended, std::invalid_argument
  * if the index is not smaller than the number of Solver [see
  * set_inner_Solver_index()], and whatever the Solver throw; if it throws,
  * nothing that it has registered is left.
  *
  * Whoever owns the inner Block while the C05FunctionBlock is computed,
  * and lends it its identity for this [see ThinComputeInterface::set_id()],
  * calls this before it lock()-s the inner Block: a Solver registered to
  * it afterwards may not be given the identity, and fail to lock it. */

 Solver * attach_inner_Solver( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the inner Solver, nullptr if not attached or suspended
 /** Throws std::logic_error if the inner Solver has been un-registered from
  * the inner Block by anybody else [see the general notes]. */

 [[nodiscard]] Solver * get_inner_Solver( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// forgets the attached Solver that anybody else has un-registered
 /** Those that are no longer registered to the inner Block, and may be
  * gone, are forgotten for good: the detach, a suspension and a resumption
  * no longer touch them. If the inner Solver is among them, the others are
  * detached [see detach_inner_Solver()], so that the next attach starts
  * again from the BlockSolverConfig. Returns true if any was forgotten;
  * nothing is done if they are not attached or are suspended. Unlike
  * get_inner_Solver(), this scans the list of the Solver of the inner
  * Block. */

 bool forget_lost_inner_Solvers( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// un-registers the attached Solver, deleting those of the BlockSolverConfig
 /** The BlockSolverConfig (or the Solver of set_inner_Solver()) is kept, so
  * that the next attach registers the Solver again. Those that someone
  * else has un-registered meanwhile are not touched, since they may be
  * gone; the suspended ones are deleted here, save the Solver of
  * set_inner_Solver(), which is kept. Does nothing if nothing is
  * attached. */

 void detach_inner_Solver( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// un-registers the attached Solver, without deleting them
 /** Until resume_inner_Solver() the inner Block does not have them, and
  * get_inner_Solver() returns nullptr. Does nothing if nothing is attached
  * or if they are suspended already. */

 void suspend_inner_Solver( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// registers again the Solver of suspend_inner_Solver()
 /** Each Solver set_Block()-s again, i.e., reloads the inner Block, and so
  * misses no change made while suspended. If a Solver throws, those that
  * this call has registered are un-registered again, the one that throws
  * is detached from the inner Block, so that the next resume reloads it
  * from scratch, the Solver stay suspended and the exception is thrown
  * again. Does nothing if they are not suspended. */

 void resume_inner_Solver( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// true if the attached Solver are suspended

 [[nodiscard]] bool is_inner_Solver_suspended( void ) const {
  return( f_suspended );
  }

/** @} ---------------------------------------------------------------------*/
/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

/*--------------------------------------------------------------------------*/
/*-------------------------- PROTECTED METHODS -----------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Protected methods
 *  @{ */

 /// called by attach_inner_Solver() with the new inner Solver
 /** Called once the Solver are registered and the inner one is known;
  * if it throws, the attach is undone. Does nothing by default. */

 virtual void inner_Solver_attached( [[maybe_unused]] Solver * slv ) {}

/*--------------------------------------------------------------------------*/
 /// the inner Block, nullptr if none

 [[nodiscard]] Block * inner_Block( void ) const {
  return( v_Block.empty() ? nullptr : v_Block.front() );
  }

/** @} ---------------------------------------------------------------------*/
/*---------------------- PRIVATE PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 private:

/*--------------------------------------------------------------------------*/
/*--------------------------- PRIVATE METHODS ------------------------------*/
/*--------------------------------------------------------------------------*/

 /// drops the BlockSolverConfig and the Solver given, after a detach
 void drop_inner_Solver_source( void );

/*--------------------------------------------------------------------------*/
/*---------------------------- PRIVATE FIELDS ------------------------------*/
/*--------------------------------------------------------------------------*/

 /// the clone of the BlockSolverConfig given, intact
 BlockSolverConfig * f_BSC = nullptr;

 /// the clone applied at the last attach, clear()-ed: its apply() un-does it
 BlockSolverConfig * f_aBSC = nullptr;

 Solver * f_slv = nullptr;  ///< the Solver of set_inner_Solver(), if any

 bool f_own_slv = false;    ///< true if f_slv is deleted by the detach

 /// the attached Solver, empty if not attached
 std::vector< Solver * > v_attached;

 Index f_InnrSlvr = 0;      ///< the index of the inner Solver in v_attached

 bool f_suspended = false;  ///< true if v_attached are suspended

 Ticket f_ticket = 0;       ///< the ticket of the last source given

 /// Block::get_Solver_version() of the inner Block when last checked
 mutable unsigned long f_slv_version = 0;

/*--------------------------------------------------------------------------*/

 };  // end( class( C05FunctionBlock ) )

/** @} end( group( C05FunctionBlock_CLASSES ) ) ----------------------------*/
/*--------------------------------------------------------------------------*/

 }  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* C05FunctionBlock.h included */

/*--------------------------------------------------------------------------*/
/*-------------------- End File C05FunctionBlock.h -------------------------*/
/*--------------------------------------------------------------------------*/
