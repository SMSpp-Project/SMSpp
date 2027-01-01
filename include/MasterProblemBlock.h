/*--------------------------------------------------------------------------*/
/*-------------------- File MasterProblemBlock.h ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the class MasterProblemBlock, which derives from Block to
 * implement, within the SMS++ framework, the Master Problem of a stabilized
 * method, i.e., the problem of minimizing a model made of linearizations plus
 * a stabilizing term.
 *
 * MasterProblemBlock represents and solves that Master Problem (MP) on a
 * sum-function
 *
 *     f( x ) = b * x + \sum_{ k \in K } f^k( x )
 *
 * where each component f^k is accessed either via a black-box oracle ("hard"
 * component) or has a known compact convex description ("easy" component, cf.
 * [Frangioni, Gorgone, MP 2014]).
 *
 * Two complementary formulations of the MP are supported, both directly
 * encoded as a Block structure (and therefore solvable by any Solver
 * registered to MasterProblemBlock, typically a [MILP]Solver):
 *
 * - the **primal** form reads
 *   \f[
 *     \begin{array}{lll}
 *       \min & b x + \sum_k v^k + \frac{1}{2t} \| x - \bar{x} \|^2_2 & \\
 *       \mbox{s.t.} & v^k \geq g^k_i x + \alpha^k_i
 *                   & \forall i \in B^k \qquad (P) \\
 *                   & v^k \geq LB^k &
 *     \end{array}
 *   \f]
 *
 *   where \f$ \bar{x} \f$ is the current stability center, v^k is the
 *   epigraph variable for component k, and \f$ ( g^k_i , \alpha^k_i ) \f$
 *   are the linearizations (cuts) \f$ \alpha^k_i + g^k_i x \f$ of the k-th
 *   component, whose set is B^k, \f$ \alpha^k_i \f$ being the constant term
 *   as in C05Function; in the translated form the variables are the step
 *   \f$ d = x - \bar{x} \f$, and each cut reads
 *   \f$ v^k \geq g^k_i d + f^k( \bar{x} ) - \sigma^k_i \f$, with
 *   \f$ \sigma^k_i = f^k( \bar{x} ) - \alpha^k_i - g^k_i \bar{x} \geq 0 \f$
 *   its linearization error at \f$ \bar{x} \f$;
 *
 * - the **dual** form reads
 *   \f[
 *     \begin{array}{lll}
 *       \max & \sum_k \sum_i \theta^k_i \alpha^k_i
 *              + \sum_k \gamma^k LB^k
 *              + \bar{x} z - \frac{t}{2} \| z \|^2_2 & \\
 *       \mbox{s.t.} & \sum_i \theta^k_i + \gamma^k = \lambda
 *                   & \forall k \qquad (D) \\
 *                   & z = \lambda b + \sum_k \sum_i \theta^k_i g^k_i & \\
 *                   & \theta^k_i \geq 0 \, , \; \gamma^k \geq 0 \, , \;
 *                     \lambda \geq 0 &
 *     \end{array}
 *   \f]
 *
 *   where \f$ \lambda = 1 \f$ under the proximal stabilization with no
 *   global bound, and then \f$ x^* = \bar{x} - t z^* \f$.
 *   The global lower bound \f$ b x + \sum_k v^k \geq LB \f$ and the level
 *   row \f$ b x + \sum_k v^k \leq f_{lev} \f$ of (P) give the multipliers
 *   \f$ r \geq 0 \f$ and \f$ \omega \geq 0 \f$, the terms
 *   \f$ LB \, r - f_{lev} \, \omega \f$ in the objective of (D) and the row
 *   \f$ \lambda + r - \omega = 1 \f$ (= 0 under the pure level, whose
 *   quadratic term is \f$ - \frac{1}{2} \| z \|^2_2 \f$). The per-component
 *   bounds LB^k enter through \f$ \gamma^k \f$, the global one through r.
 *   In the Lagrangian case \f$ f^k( x ) = \max \{ c^k u - x A^k u :
 *   u \in U^k \} \f$ one has \f$ \alpha^k_i = c^k u^k_i \f$ and
 *   \f$ g^k_i = - A^k u^k_i \f$, hence
 *   \f$ z = \lambda b - \sum_k A^k ( \sum_i \theta^k_i u^k_i ) \f$.
 *   Both forms are written here for a convex f, the concave case being
 *   symmetric;
 *
 *   plus the additional native u^k variables and constraints of any "easy"
 *   component k (its compact polyhedral description being directly inserted
 *   in the MP, rather than inner-approximated by extreme points).
 *
 * In both formulations:
 *
 * - one PolyhedralFunctionBlock is registered as a sub-Block of
 *   MasterProblemBlock for each "hard" component, holding its cuts B^k
 *   (either in primal or in dual representation, consistently with the
 *   chosen MP form);
 *
 * - each "easy" component is registered as a sub-Block containing the
 *   compact convex description of f^k (typically a linear/convex program
 *   inherited from a LagBFunction);
 *
 * - the MasterProblemBlock itself owns the *coupling* part of the MP, i.e.,
 *   the static Variable and Constraint that glue the per-component sub-MPs
 *   together (lambda, r, omega, gamma^k, the coupling constraint on z,
 *   the level/global-LB rows, ...), and an FRealObjective with the
 *   stabilizing quadratic term plus the linear part.
 *
 * The stabilization scheme is selected via the
 * MasterProblemBlock::stabilization_type enum, whose six values are:
 *
 * - **Proximal**: quadratic term (1/2t) || d ||^2_2 in (P), equivalently
 *   - (t/2) || z ||^2_2 in (D);
 *
 * - **Level**: an additional level constraint v <= f_lev together with a
 *   non-negative multiplier omega in the dual;
 *
 * - **Doubly-Stabilized**: combines both, see [de Oliveira, Solodov,
 *   MP 2016];
 *
 * - **None**: no stabilization, i.e., the cutting-plane (Kelley) master;
 *
 * - **Trust Region**: the hard box || d ||_inf <= t;
 *
 * - **Upper-Lower**: a pair of upper / lower centres, a reserved value that
 *   the construction of the MP rejects [see stabilization_type].
 *
 * Following the SMS++ distinction between physical and abstract
 * representations, the physical representation of a MasterProblemBlock is the
 * compact state that characterizes the current master problem: the registered
 * sub-Blocks, the current stability center, and the stabilization parameters
 * (the proximal parameter t, the level value Lvl and the selected
 * stabilization type). The Variable, Constraint and Objective objects forming
 * the primal or dual MP are the corresponding abstract representation
 * generated from that physical state.
 *
 * MasterProblemBlock is meant to be used by an algorithm that keeps the sets
 * B^k of linearizations updated as it proceeds and reads the solution of the
 * MP; the class makes no assumption on what that algorithm is, and different
 * stabilized or cutting-plane methods can use the very same object for
 * different purposes. The caller does *not* directly call any MILP backend:
 * it only manipulates the MP at the Block/Modification level and triggers
 * compute() on the [MILP]Solver attached to the MasterProblemBlock.
 *
 * The MasterProblemBlock is not locked while its tree changes (the easy
 * inner Block and the Block of the hard components that configure() and
 * clear() add and remove, the hosted Block of set_hosted_Block()): all this
 * is done by the thread of the algorithm that owns it, which is also the
 * only one that runs the Solver attached to it, between two of its
 * compute(); a lock() would also take the inner and the hosted Block,
 * which that algorithm may hold already. What other threads may do at the
 * same time is to issue Modification of the inner and of the hosted Block,
 * which reach the MasterProblemBlock through their father, and to register
 * Solver with them: whether anyone listens to them is safe to change while
 * they do [see Block::register_Solver()].
 *
 * For the underlying theory and notation, the reader is referred to:
 *
 *  A. Frangioni, E. Gorgone "Generalized Bundle Methods for Sum-Functions
 *  with 'Easy' Components: Applications to Multicommodity Network Design"
 *  Mathematical Programming 145(1), 133 - 161, 2014
 *
 * available at
 *
 *  http://www.di.unipi.it/~frangio/abstracts.html#MP11c
 *
 *  A. Frangioni "Generalized Bundle Methods"
 *  SIAM Journal on Optimization 13(1), 117 - 156, 2002
 *
 * available at
 *
 *  http://www.di.unipi.it/~frangio/abstracts.html#SIOPT02
 *
 * \author Enrico Calandrini \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Enrico Calandrini, Antonio Frangioni, Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __MasterProblemBlock
 #define __MasterProblemBlock
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "AbstractBlock.h"
#include "Block.h"
#include "C05Function.h"
#include "ColVariable.h"
#include "ColVariableSolution.h"
#include "RowConstraintSolution.h"
#include "FRealObjective.h"
#include "FRowConstraint.h"
#include "LinearFunction.h"
#include "OneVarConstraint.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <iosfwd>
#include <list>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

/*--------------------------------------------------------------------------*/
/*-------------------------- NAMESPACE & USING -----------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{

/*--------------------------------------------------------------------------*/
/*--------------------- FORWARD-DECLARED FRIENDS ---------------------------*/
/*--------------------------------------------------------------------------*/

class BendersBFunction;
class LagBFunction;
class DQuadFunction;
class PolyhedralFunctionBlock;

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup MasterProblemBlock_CLASSES Classes in MasterProblemBlock.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*---------------------- CLASS MasterProblemBlock --------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// A Block representing the Master Problem of a stabilized method
/** MasterProblemBlock implements, as an SMS++ Block, the Master Problem (MP)
 * of a stabilized method, its formulations being those of the Generalized
 * Bundle Methods of the references (cf. \link MasterProblemBlock.h \endlink
 * for the mathematical description of the supported primal and dual forms,
 * and for the underlying references).
 *
 * The Block exposes the coupling part of the MP (the static Variable and
 * Constraint linking together the per-component models, plus the stabilizing
 * quadratic Objective), while each component f^k is represented by a dedicated
 * sub-Block:
 *
 * - "hard" components -> a PolyhedralFunctionBlock holding the cuts B^k
 *   (in the same primal/dual representation as the master);
 *
 * - "easy" components -> a sub-Block containing the compact convex
 *   description of f^k (e.g. inherited from a LagBFunction).
 *
 * A regular Solver (typically a [MILP]Solver) is attached to
 * MasterProblemBlock through register_Solver(), and is then asked to solve
 * the MP at every iteration of whoever drives it, who does with it what is
 * done with the Solver of any Block: compute() is called and its status
 * checked, together with has_var_solution() and is_var_feasible(), then
 * get_var_solution() and, if needs_dual_solution() or if the dual solution
 * of the easy components is wanted, get_dual_solution() write the solution
 * in the MasterProblemBlock. This is what "the MP is solved" means in the
 * comments of the methods that return the results of the MP, which are read
 * from there; get_Solution() gives an object to save it. All the changes to
 * the MP are in its abstract representation as soon as the method that
 * makes them returns, hence nothing else is needed before compute().
 *
 * That Solver is asked for something rather more specific than an optimal
 * value, which puts two demands on how it is configured. It has to re-optimise
 * from the basis of the previous call, a handful of new columns at a time, so
 * it has to be an active-set method: an interior point one cannot restart, and
 * its multipliers, which here *are* the algorithm rather than a by-product,
 * are only accurate to about 1e-7 relative, which a stopping test built on
 * them does not survive. And it has to satisfy the rows of the MP more
 * tightly than the oracle satisfies its own: a step that violates a row by
 * less than the accuracy the oracle works at is feasible for the MP and
 * infeasible for the component, which answers with the cut that is already
 * there, and the iteration repeats forever. Hence the feasibility and
 * optimality tolerances of the Solver go well below the accuracy the algorithm
 * using the MP is asked to reach. */

class MasterProblemBlock : public Block {

 friend class MasterProblemBlockSolution;
              ///< it reads and writes the parts of the master problem

/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

/*--------------------------------------------------------------------------*/
/*---------------------------- PUBLIC TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Public Types
 *  @{ */

 /// stabilization scheme used by the Master Problem
 /** The enum #stabilization_type lists the stabilization mechanisms that
  * MasterProblemBlock can insert into the MP. They differ in the term that is
  * added to the cutting-plane model to dampen the oscillations of the
  * unstabilized Kelley method:
  *
  * - #kNone: no stabilization (pure Kelley cutting-plane);
  *
  * - #kProximal: proximal quadratic term (1/2t) || d ||^2_2;
  *
  * - #kLevel: level constraint v <= f_lev with dual multiplier omega >= 0
  *   (C. Lemarechal, A. Nemirovskii, Yu. Nesterov, "New variants of bundle
  *   methods", Math. Program. 69, 1995);
  *
  * - #kTrustRegion: hard trust region || d ||_inf <= t;
  *
  * - #kDoublyStabilized: kProximal + kLevel combined;
  *
  * - #kUpperLower: two-sided upper/lower centres [u_bar, l_bar] with a
  *   proximal term anchored at the upper centre u_bar; #kProximal,
  *   #kLevel and #kDoublyStabilized are recovered as special cases by
  *   degenerating one of the two centres.
  *
  * #kProximal, #kLevel, #kDoublyStabilized, #kTrustRegion and #kNone are
  * wired in CreatePrimalMP / CreateDualMP. In the primal MP the master of
  * #kTrustRegion has a linear Objective and the box
  * \f$ \| x - \bar{x} \|_\infty \leq t \f$, which \f$ t = \infty \f$
  * removes [see set_t()], hence it is a mixed-integer linear problem when
  * some coordinates are integer [see set_integer()]; the primal master of
  * #kNone is that of #kTrustRegion with \f$ t = \infty \f$ whatever t is,
  * i.e., the cutting-plane master over the box [ L , U ] [see set_box()],
  * which is unbounded below as long as the cuts do not bound the model on
  * it. Likewise, the dual master of #kNone is that of #kTrustRegion with
  * \f$ t = \infty \f$, where only the finite sides of [ L , U ] have a
  * multiplier. CreatePrimalMP / CreateDualMP throw `std::logic_error` with
  * #kUpperLower, a reserved enumerator. */

 enum stabilization_type {
  kProximal         = 0 ,  ///< proximal stabilization
  kLevel            = 1 ,  ///< level stabilization
  kDoublyStabilized = 2 ,  ///< doubly-stabilized (proximal + level)
  kNone             = 3 ,  ///< no stabilization (pure cutting plane)
  kTrustRegion      = 4 ,  ///< trust region || d ||_inf <= t
  kUpperLower       = 5    ///< upper / lower centre pair
  };

 /** Coefficients of the cuts already in the master on coordinates being
  * appended. The three indices are, respectively, hard component, persistent
  * cut slot, and position among the new coordinates. Empty entries correspond
  * to empty slots. The slot-indexed form deliberately leaves the
  * slot-to-local-row translation inside MasterProblemBlock, which owns it. */

 using AddedCutCoefficients =
  std::vector< std::vector< std::vector< double > > >;

/*----------------------------- CONSTANTS ----------------------------------*/

/** @} ---------------------------------------------------------------------*/
/*----------- CONSTRUCTING AND DESTRUCTING MasterProblemBlock --------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructing and destructing MasterProblemBlock
 *  @{ */

 /// constructor: initializes every algorithmic field to a safe default
 /** All "size" fields are set to 0; the default stabilization is
  * #kDoublyStabilized and the default form is the dual one (IsPrimal ==
  * false). The actual size of the MP is then established by SetDim() and the
  * formulation is selected by CreateEmptyMP(). */

 explicit MasterProblemBlock( Block * father = nullptr )
  : Block( father ) , IsPrimal( false ) , IsConvex( true ) ,
    StblType( kDoublyStabilized ) ,
    MaxBSize( 0 ) , MaxSGLen( 0 ) , NumVars( 0 ) ,
    NoTotCmps( 0 ) , NoEasyCmps( 0 ) , NoHardCmps( 0 ) , DoEasy( 0 ) ,
    t_stab( 1.0 ) , f_lev( 0.0 ) ,
    r_obj_idx( -1 ) , omega_obj_idx( -1 ) { }

/*--------------------------------------------------------------------------*/
 /// destructor: releases all the resources owned by MasterProblemBlock
 /** The destructor releases the dynamic Variable/Constraint that
  * MasterProblemBlock owns via the abstract representation, and detaches any
  * registered Solver. The actual cleanup is delegated to clear(), save for
  * the Objective, which clear() leaves without a Function, and the Block of
  * the hard components [see v_stale_hard], which can only go here. */

 ~MasterProblemBlock() override {
  clear();
  delete get_objective();
  for( auto * hard : v_stale_hard )
   delete hard;
  v_stale_hard.clear();
  }

/*--------------------------------------------------------------------------*/
 /// release the abstract representation and any per-component state
 /** clear() resets MasterProblemBlock to an "empty" state: all per-component
  * bookkeeping is forgotten, every size field goes back to 0 and the MP type
  * information is reset, as are the data given per coordinate (the quadratic
  * 0-th component [see set_zeroth_quadratic()] and the integer coordinates
  * [see set_integer()]). Non-owning easy-component inner-Block registrations
  * are detached first and restored to the father they had [see configure()].
  * A subsequent SetDim() + CreateEmptyMP() rebuilds the MP. */

 void clear();

/** @} ---------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Other initializations
 *  @{ */

 /// one-shot configuration of MasterProblemBlock
 /** Single-call configuration that groups dimensioning, primal/dual
  * variant selection and easy-component registration into one entry
  * point, through which the caller populates MasterProblemBlock with
  * everything it needs.
  *
  * MasterProblemBlock never sees the "hard" components directly: only
  * their number (\p num_hard_cmps) is fed in, since their cuts B^k
  * are held internally in initially empty PolyhedralFunctionBlock(s)
  * under *this* and are given by the caller through the add_cut() /
  * remove_cut() interface. The "easy" components are passed in via
  * \p easy_components, type-dispatched (LagBFunction,
  * BendersBFunction, ...) and absorbed into the master in the form
  * dictated by the requested primal / dual MP. The dualization details
  * stay inside MasterProblemBlock, so callers only need to know which
  * components are easy.
  *
  * For both a LagBFunction in the dual MP and a BendersBFunction in the primal
  * MP, the inner Block is registered in the MasterProblemBlock sub-Block list
  * and has this MasterProblemBlock as father, but it is deliberately not
  * removed from the Function Block's own sub-Block list. The Function Block
  * therefore retains ownership and direct access, while modifications from
  * the inner Block propagate through MasterProblemBlock. The latter intercepts
  * them in add_Modification(), notifies the father the inner Block had when
  * it was registered and then forwards them normally along the master Block
  * tree. That father is the Function Block, unless the MasterProblemBlock of
  * another Solver attached to the same Block has registered the inner Block
  * before: then it is that MasterProblemBlock, which does the same in turn,
  * so that the Modification reach the master Solver of each of them and
  * finally the Function Block. clear() gives the inner Block back the father
  * it had, or has the MasterProblemBlock that registered it next record that
  * father in its place. Both change the father under the lock of the inner
  * Block, taken with this MasterProblemBlock as owner, since whoever changes
  * the inner Block in another thread reads it in add_Modification(); if the
  * lock fails, the inner Block is held in the calling thread already (e.g.,
  * read_lock()-ed by the Solver of the master), and no other thread can be
  * changing it. The same holds for the hosted Block [see set_hosted_Block()].
  *
  * In the dual MP the mass lambda of the lower model can differ from 1 only
  * if the feasible set of every easy component is scaled by it, which is
  * done by a size Variable of the inner Block [see Block::get_size_variable()
  * and Block::set_size_variable()], never by scaling coefficients. When the
  * abstract variables are generated, each easy inner Block is asked, in this
  * order:
  *
  * - get_size_variable(): a non-null result is a size Variable tau_k that
  *   the inner Block owns and its rows are already written with; it must be
  *   a ColVariable, and it receives a master row tau_k = lambda;
  *
  * - set_size_variable( lambda , eNoMod ): if it answers true the inner
  *   Block has written lambda itself into its rows, and no row is needed.
  *   The master is being built, and a full reload of it follows, which is
  *   why no Modification is issued. lambda is given as it is, rather than a
  *   column of the component tied to it, so that a new configure() on the
  *   same inner Block passes it the Variable it already has;
  *
  * - otherwise, if asked [see use_easy_mirrors()], the master builds a
  *   copy of the inner Block [see
  *   AbstractBlock::mirror()] and gives it lambda [see
  *   AbstractBlock::set_size_variable()], and the copy is in the master in
  *   place of the inner Block, which is not touched: its Modification are
  *   written in the copy, its solutions are written back into it, and if
  *   one of its Modification is one that the copy cannot follow the inner
  *   Block goes back in the master, unscaled, and lambda is fixed to 1
  *   [see EasyMirror].
  *
  * A component for which the three answer no (the third when no copy is
  * asked for, or when the copy is not faithful or has something that
  * cannot be scaled) cannot be scaled. If every easy component can, lambda
  * is nonnegative and free, and the global lower bound [see
  * set_global_LB()] can be used; otherwise lambda is fixed to 1,
  * which also fixes to 1 the size Variable of the components that can be
  * scaled, through their rows or directly, and the global lower bound has
  * no effect under the proximal stabilization, the trust region and none
  * (r = 0 there), while under the level and the doubly stabilized ones it
  * leaves the term r ( LB - f_lev ) [see is_lambda_fixed()]. The same holds
  * when the scaling is not wanted [see use_easy_size_variables()], in which
  * case neither set_size_variable() is called nor any copy is made. No
  * per-component lower bound exists for the easy components.
  * MPB never changes the bounds of a size Variable. The owned variables
  * remain owned by their inner Blocks, and the master removes its rows on
  * clear(); an inner Block given lambda keeps it in its rows after clear(),
  * since Block::set_size_variable() has no way of taking it back. The
  * primal MP is unaffected.
  *
  * The optional \p ignored_blocks list is forwarded to the inner Solver
  * via Solver::set_excluded_blocks(), telling it which registered
  * sub-Block subtrees have to be skipped.
  *
  * @param primal            if true the MP is built in its primal form,
  *                          else in its dual form. The primal form
  *                          currently supports only BendersBFunction as
  *                          easy components; the dual form supports
  *                          only LagBFunction. Any other C05Function
  *                          type, or a mismatch with \p primal, makes
  *                          configure() throw.
  * @param max_cuts_per_cmp  maximum number of items (subgradients +
  *                          feasibility cuts) kept per hard component;
  *                          stored in #MaxBSize.
  * @param num_vars          number of optimization variables in the
  *                          underlying sum-function space (the dimension
  *                          of the step d, of the dual z, ...); stored
  *                          in #NumVars.
  * @param num_hard_cmps     number of "hard" components, i.e. components
  *                          whose cuts B^k are given incrementally by the
  *                          caller through add_cut() / remove_cut();
  *                          stored in #NoHardCmps.
  * @param easy_components   pointers to the easy C05Function components.
  *                          Each pointer must be non-null and must be of
  *                          a supported type (LagBFunction in the dual
  *                          MP, BendersBFunction in the primal MP);
  *                          its size is stored in #NoEasyCmps.
  * @param ignored_blocks    set of sub-Blocks the inner Solver must
  *                          ignore (forwarded to BlockSolverConfig::apply
  *                          when register_Solver() is called, which in
  *                          turn calls Solver::set_excluded_blocks() on
  *                          the freshly-created Solver). Default = empty.
  * @param reg               stabilization scheme, see
  *                          #stabilization_type.
  * @param convex            true if the underlying C05Function is convex
  *                          (the master is minimised), false if it is
  *                          concave (the master is maximised). */

 /** \param is_easy
  *        per-global-component flag distinguishing easy from hard. When
  *        provided (and of size num_hard_cmps + easy_components.size())
  *        it is copied into MasterProblemBlock::IsEasyCmp, which the
  *        per-component getters (\see get_FiBLambda(k), and similar)
  *        consult to dispatch the EASY branch. Empty by default, for
  *        callers that do not keep such a flag vector; in that case
  *        IsEasyCmp stays at the all-false default initialised by SetDim()
  *        and only the all-hard path is taken.
  *  \param hard_cmp_scaling
  *        bit-wise numerical scaling requested for every hard-component
  *        PolyhedralFunctionBlock: bit 0 enables local row scaling and bit 1
  *        enables global epigraph scaling. Thus 0 = none, 1 = local only,
  *        2 = global only, 3 = both.
  *  \param easy_local2global
  *        the local-to-global maps of the easy components, as
  *        set_easy_local2global() takes them; empty = all identities.
  *  \param hard_local2global
  *        the supports of the hard components: if not empty, it has one
  *        entry per hard component, the k-th being the distinct global
  *        indices \f$ S_k \subseteq \{ 0 , \ldots , n - 1 \} \f$ of
  *        the variables on which component k depends, in any order (that
  *        of the variables of the component, say), possibly ended by
  *        Inf< Index >(), which is dropped. The cuts of component k are
  *        then stored as rows of \f$ |S_k| \f$ entries, the i-th on the
  *        variable \f$ S_k[ i ] \f$, their coefficients
  *        out of \f$ S_k \f$ being 0 by definition: with
  *        \f$ \bar{S}_k \f$ the complement of \f$ S_k \f$,
  *        \f[
  *          a_i \cdot x = \sum_{j \in S_k} a_{ij} x_j
  *          \qquad \mbox{since } a_{ij} = 0 \;\; \forall j \in \bar{S}_k
  *        \f]
  *        for each cut \f$ a_i \f$ of component k, so the master is the
  *        same but its memory and the time of whatever goes through the cuts
  *        scale with \f$ \sum_k |S_k| \f$ rather than with \f$ n \f$ times
  *        the number of components. Empty (the default) means
  *        \f$ S_k = \{ 0 , \ldots , n - 1 \} \f$ for all k. */
 void configure( bool primal ,
                 int max_cuts_per_cmp ,
                 int num_vars ,
                 int num_hard_cmps ,
                 const std::vector< C05Function * > & easy_components ,
                 std::unordered_set< Block * > ignored_blocks = {} ,
                 stabilization_type reg = kDoublyStabilized ,
                 bool convex = true ,
                 const std::vector< bool > & is_easy = {} ,
                 int hard_cmp_scaling = 0 ,
                 const std::vector< std::vector< Index > > & easy_local2global
                                                                        = {} ,
                 const std::vector< std::vector< Index > > & hard_local2global
                                                                        = {} );

/*--------------------------------------------------------------------------*/
 /// provide MasterProblemBlock with the basic dimensions of the MP
 /** Provides MasterProblemBlock with the four numbers fully describing the
  * "size" of the MP it has to solve:
  *
  * - \p MxBSz is the maximum number of items (subgradients + feasibility
  *   cuts) that can be kept *per component*; it is stored in #MaxBSize;
  *
  * - \p NVars is the number of optimization variables in the Primal MP
  *   (i.e., the dimension of the step d); it is stored in #NumVars;
  *
  * - \p NrFi is the total number of components of the sum-function; it is
  *   stored in #NoTotCmps;
  *
  * - \p NrFiEasy is the number of "easy" components, which receive a
  *   compact in-place representation rather than being approximated by a
  *   cutting-plane model; it is stored in #NoEasyCmps and the
  *   number of "hard" components is derived as NoTotCmps - NoEasyCmps.
  *
  * Calling SetDim() resets any previous state: existing sub-Blocks are dropped
  * and the abstract representation is destroyed; CreateEmptyMP() must be
  * called afterwards to actually populate the new MP. */

 void SetDim( int MxBSz , int NVars , int NrFi , int NrFiEasy );

/*--------------------------------------------------------------------------*/
 /// register the inner Solver of MasterProblemBlock
 /** Attaches a Solver to MasterProblemBlock, used to (re-)solve the MP at
  * every iteration of the algorithm using the MP. \p solv_cfg_filename
  * is the path of a file containing a BlockSolverConfig (in either text or
  * netCDF format): the file is deserialized via Configuration::deserialize()
  * and apply()-ed to MasterProblemBlock.
  *
  * Two kinds of error are reported via std::invalid_argument:
  *
  * - \p solv_cfg_filename is empty: there is *no* default backend hard-wired
  *   into MasterProblemBlock; the choice of the actual [MILP]Solver must
  *   always be expressed by the caller through a BlockSolverConfig (and
  *   resolved by the SMS++ Solver factory at apply() time), exactly like
  *   for any other Block in the framework;
  *
  * - the file does not contain a BlockSolverConfig.
  *
  * After a successful call the registered Solver is ready to be compute()-ed.
  * Block::register_Solver(), which takes the Solver itself, is still
  * available [see the using below]. */

 void register_Solver( std::string && solv_cfg_filename );

 using Block::register_Solver;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// register the inner Solver + install an exclusion list on it
 /** Same as register_Solver(filename) but, after the inner Solver is
  * attached, also forwards \p ignored_blocks to it via
  * Solver::set_excluded_blocks() (through BlockSolverConfig::apply()'s
  * second argument). Use this overload when registered sub-Block subtrees
  * contain Variable / Constraint that should be invisible to the inner Solver
  * (e.g. a subtree represented by an internally-managed block). The
  * eager descendant expansion is performed Solver-side; the caller only
  * has to name the roots of the sub-trees to skip. */

 void register_Solver( std::string && solv_cfg_filename ,
                       std::unordered_set< Block * > && ignored_blocks );

/*--------------------------------------------------------------------------*/
 /// initialize an *empty* Master Problem with the given stabilization
 /** Populates the physical representation of MasterProblemBlock with the
  * compact ingredients of the Master Problem, in either the primal or the dual
  * formulation depending on the chosen stabilization scheme and on the
  * presence of "easy" components. The Variable, Constraint and Objective
  * objects are left to the generate_abstract_*() methods.
  *
  * At call time the per-component sets of cuts B^k are *empty*: the cuts of
  * each "hard" component are given later by the caller through add_cut(),
  * which issues the Modification of the corresponding PolyhedralFunctionBlock
  * sub-Block.
  *
  * As a general rule the primal form is preferred when no "easy" component is
  * present, while the dual form is the only viable choice when \p NoEasy > 0
  * *and* \p DoEasyCmp != 0 (because easy components are naturally expressed in
  * the dual MP).
  *
  * @param Stbl       the stabilization scheme, see #stabilization_type;
  * @param NoCmps     total number of components (NoTotCmps);
  * @param DoEasyCmp  bit-wise flag controlling the easy-component handling,
  *                   stored in #DoEasy: bit 3 (+8) is
  *                   use_easy_size_variables( false ), bit 4 (+16) is
  *                   use_easy_mirrors( true ), and the other bits are not
  *                   read by MasterProblemBlock;
  * @param NoEasy     number of "easy" components;
  * @param IsEasy     boolean vector of length \p NoCmps such that
  *                   <tt>IsEasy[k] == true</tt> iff component \p k is
  *                   "easy"; a copy is kept inside the class. */

 void CreateEmptyMP( stabilization_type Stbl , int NoCmps , int DoEasyCmp ,
                     int NoEasy , std::vector< bool > IsEasy );

/*--------------------------------------------------------------------------*/
 /// initialize the primal physical representation of the Master Problem
 /** Builds only the physical representation of the primal MP: the registered
  * PolyhedralFunctionBlock sub-Blocks, the current stability-center data and
  * the stabilization parameters. The corresponding Variable, Constraint and
  * Objective objects are generated later by generate_abstract_variables(),
  * generate_abstract_constraints() and generate_objective().
  *
  * This method is called internally by CreateEmptyMP() when the dual form is
  * not strictly required, and is exposed publicly so that derived classes can
  * override the physical construction. */

 void CreatePrimalMP( stabilization_type Stbl );

/*--------------------------------------------------------------------------*/
 /// initialize the dual physical representation of the Master Problem
 /** Builds only the physical representation of the dual MP: the registered
  * PolyhedralFunctionBlock sub-Blocks, the current stability-center data and
  * the stabilization parameters. The corresponding Variable, Constraint and
  * Objective objects are generated later by generate_abstract_variables(),
  * generate_abstract_constraints() and generate_objective().
  *
  * This method is called internally by CreateEmptyMP() whenever "easy"
  * components are present, since their compact description is naturally
  * expressed in the dual form; it is exposed publicly so that derived classes
  * can override the physical construction. */

 void CreateDualMP( stabilization_type Stbl );

/*--------------------------------------------------------------------------*/
 /// generate the Variable groups in the abstract representation
 /** Dispatches to the primal or dual generator according to the currently
  * selected MP form. The optional Configuration is interpreted as in
  * PolyhedralFunctionBlock: a SimpleConfiguration<int> may carry already-built
  * abstract-representation bits, so repeated calls can be harmless no-ops. */

 void generate_abstract_variables( Configuration * stvv = nullptr ) override;

/*--------------------------------------------------------------------------*/
 /// generate the Constraint groups in the abstract representation
 /** Dispatches to the primal or dual constraint generator. It requires that
  * generate_abstract_variables() has already materialized the Variable side
  * and records the generated-constraint stage to make repeated calls
  * idempotent. */

 void generate_abstract_constraints( Configuration * stcc = nullptr ) override;

/*--------------------------------------------------------------------------*/
 /// generate the Objective in the abstract representation
 /** Dispatches to the primal or dual objective generator. It requires the
  * abstract Variable side to exist and records the generated-objective stage
  * to make repeated calls idempotent. */

 void generate_objective( Configuration * objc = nullptr ) override;

/*--------------------------------------------------------------------------*/
 /// absorb the row-mapping of a BendersBFunction into the primal MP
 /** Embeds an easy BendersBFunction into the primal Master Problem. The
  * BendersBFunction is associated with the optimization problem
  *
  *      phi( x ) = min { c( y ) : ( g - F x ) <= E( y ) <= ( h - F x ) ,
  *                                y in Y }
  *
  * and its inner Block carries the constraints in fixed-rhs form
  *
  *      bar{w}_i <= E_i( y ) <= bar{z}_i
  *
  * (the current values returned by BendersBFunction::map_f_value() at
  * the previous stability centre). To absorb the BendersBFunction into
  * the primal master, every active mapping row i (read from
  * BendersBFunction::get_A() / get_b() / get_constraints() /
  * get_sides()) is relaxed on the inner Block (LHS = -INF, RHS = +INF
  * on the corresponding RowConstraint, depending on its
  * BendersBFunction::ConstraintSide) and re-installed on *this* as an
  * FRowConstraint
  *
  *      E_i( y ) - ( A x )_i  [<=, =, >=]  b_i
  *
  * built by appending the linear coupling -A_i . x to the function of
  * the original RowConstraint. The cast on the function of the original
  * RowConstraint is type-specific (LinearFunction, DQuadFunction,
  * QuadFunction); unsupported types currently trigger an exception.
  *
  * @param bbf  pointer to the BendersBFunction to absorb; must be non-null. */

 void absorb_BBF_into_primal_MP( BendersBFunction * bbf );

/*--------------------------------------------------------------------------*/
 /// Append the contribution of all easy LagBFunction components to the dual
 /// coupling rows.
 /** In the dual MP, each easy LagBFunction contributes to the stationarity
  * rows associated with the master-space variables. For every active variable
  * y_i of an easy LagBFunction, this method retrieves the corresponding
  * Lagrangian term
  *
  *     g_i( u ) = sum_h a_ih u_h + c_i
  *
  * through LagBFunction::get_Lagrangian_term( i ), maps the local active
  * index i to the global master coordinate j, and appends the
  * objective-sense-adjusted easy subgradient to CouplingCns[ j ].
  * Thus the dual coupling row becomes
  *
  *     z_j - lambda b_j + s^+_j - s^-_j
  *          - sign( F_internal ) sum_E g^k_j( u^k )
  *          - hard-component terms = 0.
  *
  * This method is meaningful only in the dual MP and only after CouplingCns
  * has been initialized. vp_Cns represents the global coordinate interval
  * [first, first + vp_Cns.size()); contributions outside it are ignored. The
  * default first == 0 preserves the full-row construction used at startup.
  */

 void add_LBF_to_coupling_rows(
  std::vector< LinearFunction::v_coeff_pair > & vp_Cns ,
  Index first = 0 );

/*--------------------------------------------------------------------------*/
 /// x_bar_j part of the easy objective correction for a Lagrangian term
 /** In the displacement form, records that the local_i-th Lagrangian term
  * of the easy component easy_id is on the global coordinate j, with its
  * current coefficients whatever they were before, adding to the root
  * DQuadFunction the Variable of the term that are not there yet,
  * and writes again with the current x_bar the objective coefficients of
  * the Variable of the term; does nothing in the iterate form. */

 void add_easy_objective_terms( Index easy_id , Index j , Index local_i ,
                                ModParam issueMod );

/*--------------------------------------------------------------------------*/
 /// Map a local active-variable index of an easy component to the global
 /// master-space coordinate.
 /** For dense Lambda representations, no explicit map is stored and the
  * local index is already the global index, so this method returns local_i.
  *
  * For sparse Lambda representations, EasyLocal2Global[ easy_id ][ local_i ]
  * stores the global master coordinate corresponding to the local active
  * variable local_i of easy component easy_id.
  *
  * @param easy_id  local index of the easy component among EasyCmps.
  * @param local_i  local active-variable index inside that easy component.
  *
  * @return the global coordinate j such that the corresponding contribution
  *         must be inserted into CouplingCns[ j ].
  */

 [[nodiscard]] Index easy_local_to_global( Index easy_id ,
                                           Index local_i ) const;

/*--------------------------------------------------------------------------*/
 /// the easy component easy_id no longer depends on the global Variable j
 /** Called when the easy LagBFunction easy_id has lost the Lagrangian term
  * of the global coordinate j while the coordinate stays in the master,
  * other components still depending on it. The terms of that component in
  * CouplingCns[ j ], i.e., those whose Variable belong to its inner Block,
  * are given a 0 coefficient, which leaves the positions of all the terms
  * of the row where they are; in the displacement form the x_bar_j part of
  * the Objective coefficients of the same Variable goes as well. The map of
  * the component [see set_easy_local2global()] is the caller's to update. */

 void drop_easy_coupling( Index easy_id , Index j );

/*--------------------------------------------------------------------------*/
 /// the easy component easy_id now depends on the global Variable j
 /** Called when the easy LagBFunction easy_id has got the Lagrangian term
  * of the global coordinate j, which is already in the master, as its
  * local_i-th active Variable, or when the coefficients of that term have
  * changed. The terms of that Lagrangian term are put in CouplingCns[ j ],
  * those already there, possibly with the 0 coefficient given by
  * drop_easy_coupling(), getting the current one; in the displacement form
  * the x_bar_j part goes in the Objective coefficients of the same
  * Variable. The map of the component [see set_easy_local2global()] is the
  * caller's to update. */

 void add_easy_coupling( Index easy_id , Index j , Index local_i );

/*--------------------------------------------------------------------------*/
 /// replaces the local-to-global maps of the easy components
 /** \p maps has one entry per easy component, in the order in which they
  * were passed to configure(), each as the map easy_local_to_global() reads;
  * an empty \p maps means that all of them are the identity (dense case). */

 void set_easy_local2global(
                  const std::vector< std::vector< Index > > & maps ) {
  EasyLocal2Global = maps;
  }

/*--------------------------------------------------------------------------*/
 /// returns the k-th hard-component sub-Block
 /** Returns the PolyhedralFunctionBlock used to model the k-th "hard"
  * component of the sum-function, for k in [0, NoHardCmps). The pointer stays
  * valid as long as the MP is not torn down by clear() or SetDim(); it is
  * meant to be used by the caller to feed cuts into the underlying
  * PolyhedralFunction via the Modification interface. */

 [[nodiscard]] Block * get_hard_component( int k ) const;

/*--------------------------------------------------------------------------*/
 /// returns the k-th easy-component sub-Block
 /** Returns the Block registered as the k-th "easy" component, for k in
  * [0, EasyCmps.size()), or nullptr if it has not been registered yet. */

 [[nodiscard]] Block * get_easy_component( int k ) const;

/*--------------------------------------------------------------------------*/
 /// returns a Solution holding what is asked of the solution of the MP
 /** Returns a MasterProblemBlockSolution [see], whose read() saves what the
  * Solver of the MP has written in the Block, and whose write() puts it back
  * whatever has been written over it since. What it holds is decided by an
  * int and a Configuration *, which are
  *
  * - the two of \p solc, if it is a
  *   SimpleConfiguration< std::pair< int , Configuration * > >;
  *
  * - the value of \p solc and nullptr, if it is a SimpleConfiguration< int >;
  *
  * - those of the f_solution_Configuration of the BlockConfig, if any, if
  *   \p solc is nullptr, and 15 and nullptr, i.e., everything, if there is
  *   none; any other type of Configuration is an error.
  *
  * The int is coded bit-wise:
  *
  * - bit 0 (& 1): the primal solution of the master itself and of the Block
  *   of the hard components;
  *
  * - bit 1 (& 2): their dual solution;
  *
  * - bit 2 (& 4): the primal solution of the easy components;
  *
  * - bit 3 (& 8): their dual solution, with which come the reduced costs of
  *   their ColVariable, as the dual values of the bounds;
  *
  * - bit 4 (& 16): the primal solution of the easy components is saved
  *   divided by the mass lambda of the dual MP [see get_lambda()], hence it
  *   is the solution u^k of the k-th inner Block in its own units, and not
  *   the lambda u^k that the Variable of an inner Block sized by lambda hold
  *   [see use_easy_size_variables()]; it is written as such into the inner
  *   Block, while the copy of the latter in the master, if any, gets lambda
  *   u^k again, lambda being the one at the time of the reading. The dual
  *   solution needs no such division, the multipliers of the rows sized by
  *   lambda being those of the rows as they are. Nothing is divided if
  *   lambda is not positive, the MP then saying nothing on u^k. An inner
  *   Block that has been given lambda [see Block::set_size_variable()] is
  *   in the master itself, whose Variable then hold u^k until the MP is
  *   solved again, or MasterProblemBlockSolution::write_sized() is called.
  *
  * The easy components are Block of any kind, each with its own idea of what
  * a Configuration for its Solution is, while whoever drives the MP may only
  * know that it wants the primal solution, the dual one or both. Hence the
  * Configuration * says
  *
  * - if it is nullptr, that the Solution of each easy component is the one
  *   for any Block, a ColVariableSolution, a RowConstraintSolution or a
  *   ColRowSolution, according to bits 2 and 3;
  *
  * - if it is a SimpleConfiguration< std::vector< std::pair< int ,
  *   Configuration * > > >, the components to be saved, by their index
  *   among all those of the MP, the others not being so, and the
  *   Configuration for the Solution of each easy one; that of a hard one is
  *   ignored, and the master itself is always saved if the bits say so;
  *
  * - if it is a SimpleConfiguration< std::map< std::string ,
  *   Configuration * > >, the Configuration of the easy components by the
  *   classname() of their inner Block, "*" being for those with no entry of
  *   their own; an easy component with neither is not saved;
  *
  * - otherwise, the Configuration of all the easy components.
  *
  * With a Configuration of its own the Solution of an easy component is
  * what get_Solution() of its inner Block returns with it, which decides by
  * itself if the primal and the dual solution are there: bits 2 and 3 only
  * say that the component is to be saved, if either is set. It may take less
  * space than that for any Block, or not have all that is needed, as the
  * reduced costs. nullptr in the vector or in the map is as nullptr in place
  * of them.
  *
  * The Solution for any Block needs the abstract representation. The
  * ColVariable of an easy component are always there, since the coupling
  * part of the MP is written on them, while its Constraint only are if the
  * Solver of the MP, or anybody else, has generated them. If they are not
  * the dual solution that is saved is empty, as it is that of a Block that
  * has none, which cannot be told from it [see
  * Block::generate_abstract_constraints()]: with a Solver that does not use
  * the abstract representation a Configuration for the component is needed.
  *
  * The hosted Block [see set_hosted_Block()] is not a component, and is not
  * saved. */

 [[nodiscard]] Solution * get_Solution( Configuration * solc = nullptr ,
                                        bool emptys = true ) override;

/*--------------------------------------------------------------------------*/
 /// says whether the easy components are to be scaled by a size Variable
 /** In the dual MP the mass lambda of the lower model may differ from 1
  * only if every easy component is scaled with it, through a size Variable
  * of its inner Block or of a copy of it [see configure()]. With \p yes
  * false no inner Block is given lambda and no copy is made: lambda is
  * fixed to 1 even if every easy component could be scaled, the global
  * lower bound has no effect, and the MP is the one without lambda, which
  * may be cheaper to solve. A size Variable that an
  * inner Block owns is still tied to lambda, its rows being written with
  * it, and is therefore at 1 too. It is read when the abstract Variable of
  * the dual MP are generated, i.e., by the next configure(); the default is
  * true. */

 void use_easy_size_variables( bool yes ) { f_use_easy_size = yes; }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// says whether an easy component may be scaled through a copy
 /** An easy component whose inner Block neither owns a size Variable nor
  * takes one may be scaled through a copy of the inner Block, sized by
  * lambda, that the master has in its place [see configure() and
  * EasyMirror]; with \p yes false, the default, no copy is made and such a
  * component is not scaled, so that lambda is fixed to 1. It has no effect
  * if the scaling is not wanted [see use_easy_size_variables()], and it is
  * read when the abstract Variable of the dual MP are generated, i.e., by
  * the next configure(). */

 void use_easy_mirrors( bool yes ) { f_use_easy_mirror = yes; }

/*--------------------------------------------------------------------------*/
 /// returns ||z*||^2, the squared 2-norm of the aggregate subgradient
 /** Reads the normalized aggregate returned by get_z_vector() and squares it.
  * This matters in pure-level dual form because Var_z stores eta z*, not z*
  * itself; callers of this method always get the norm of z* as such. */

 [[nodiscard]] double get_dual_norm_squared( void ) const;

/*--------------------------------------------------------------------------*/
 /// returns D*_t( z* ), the conjugate of the stabilizing term at z*
 /** Returns the value at the aggregate z* of get_z_vector() of the conjugate
  * of the stabilizing term with parameter \p t, i.e., what the master
  * promises at most in the dual of a step of size \p t:
  *
  *  - \f$ t \| z^* \|_1 \f$ under #kTrustRegion, whose stabilizing term
  *    is the indicator of \f$ \| d \|_\infty \le t \f$;
  *
  *  - \f$ ( t / 2 ) \| z^* \|_2^2 \f$ under every other stabilization,
  *    whose term is (or, under the level ones, is measured as) the
  *    quadratic one.
  *
  * The \f$ \Delta^* \f$ of the master is \f$ \Sigma^* \f$ plus the value
  * at t = get_step_scale(), t~, since d* solves the proximal master with
  * t~ [see get_step_scale()], and t under #kTrustRegion.
  *
  * \p t needs not be the current parameter of the master, e.g., a solver
  * may ask it for a larger "optimality" t to build its stopping test.
  * Meaningful only after the MP is solved. */

 [[nodiscard]] double get_conjugate_stabilization( double t ) const;

/*--------------------------------------------------------------------------*/
 /// add a new linearization (g, alpha_raw) at slot \p slot of B^k
 /** Appends one new linearization to the set B^k of cuts of the k-th "hard"
  * component, occupying the persistent "slot" \p slot of that component.
  * \p slot must lie in [0, MaxBSize) and must currently be empty
  * (an std::logic_error is thrown otherwise). \p g is the new subgradient
  * (size NumVars; moved into the PolyhedralFunction); \p alpha is the *raw*
  * cut constant (the b such that F_k( x ) >= b + g . x in convex-min sign,
  * un-translated). The caller is *not* expected to pre-promote alpha to the
  * linearization-error-at-x_bar form: the master keeps the raw value and
  * rebuilds the linearization-error form on demand from the cached
  * F_k( x_bar ) installed via set_reference().
  *
  * The (k, slot) pair is a persistent name of the cut, which stays *unchanged*
  * across subsequent remove_cut() calls: MasterPB internally tracks the slot
  * -> local-row mapping into the PolyhedralFunction of HardCmps[k] (rows are
  * renumbered on delete_row(), the slot is not).
  *
  * The call issues the appropriate PolyhedralFunctionModAddd through the usual
  * Modification interface, so the [MILP]Solver attached to MasterProblemBlock
  * picks it up on the next compute(). Each cut owns a physical row, even
  * when its coefficients coincide with those of another cut: duplicate
  * management is a responsibility of the caller [see find_identical_cut()],
  * not of the master representation. The return value is #kCutInserted. */

 static constexpr int kCutInserted = -1;

 int add_cut( int k , int slot , std::vector< double > && g , double alpha ,
              bool is_vert = false );

/*--------------------------------------------------------------------------*/
 /// add a new linearization (g, alpha) to B^k, auto-allocating a slot
 /** Like add_cut(k, slot, g, alpha, is_vert) but the slot is chosen by
  * MasterPB itself; returns the chosen slot (or -1 if no slot is free, i.e.
  * all MaxBSize positions of B^k are occupied). \p is_vert tags the cut as a
  * vertical (feasibility) one so that the PolyhedralFunction back-end records
  * it as such (no v_k epigraph variable on the LHS of the row). */

 int add_cut( int k , std::vector< double > && g , double alpha ,
              bool is_vert = false );

/*--------------------------------------------------------------------------*/
 /// returns the number of cuts currently in B^k, for the k-th hard cmp
 /** Returns the size of the set B^k, i.e. the number of subgradient /
  * feasibility cuts currently stored in the underlying PolyhedralFunction of
  * HardCmps[k]. \p k must lie in [0, NoHardCmps); returns 0 if the k-th hard
  * component is not registered yet. */

 [[nodiscard]] int get_bundle_size( int k ) const;

/*--------------------------------------------------------------------------*/
 /// returns the number of local row indices in use in B^k
 /** MasterPB names a cut only by its persistent slot [see add_cut()] and
  * keeps no other per-cut name: the PolyhedralFunction rows are simply
  * indexed [0, get_nrows()) sequentially, so this method returns
  * get_bundle_size(k). It bounds the local row indices, not the slots. */

 [[nodiscard]] int get_max_cut_name( int k ) const
  { return( get_bundle_size( k ) ); }

/*--------------------------------------------------------------------------*/
 /// returns whether every hard-component set of cuts B^k is empty
 /** Returns true iff get_bundle_size(k) == 0 for every k in
  * [0, NoHardCmps); a convenience for the typical "empty MP" check of the
  * caller at its very first iteration (or after every cut has been
  * removed). */

 [[nodiscard]] bool is_bundle_empty( void ) const;

/*--------------------------------------------------------------------------*/
 /// returns whether any hard component is in the "stuck simplex" state
 /** Returns true iff there exists a hard component k whose dual simplex
  * row
  *     sum_i theta^k_i + gamma^k = lambda
  * forces lambda = 0, because:
  *  - gamma^k is fixed to 0 (no individual lower bound LB^k has been
  *    installed on HardCmps[k], so the gamma^k * LB^k contribution is
  *    structurally absent), AND
  *  - B^k has no diagonal row (no diagonal cut pushed via add_cut() has
  *    survived for this component) [see get_diagonal_count()].
  * With r and omega fixed to 0 this contradicts lambda + r - omega = 1,
  * so the dual MP is infeasible; with a finite global lower bound, r
  * being free, lambda = 0 is admissible, but true is returned all the
  * same. The caller can use this hook
  * to detect such a transient state (typically after a change of the
  * component has invalidated every cut of it) and give new cuts of the
  * affected components [see add_cut()] before the master is asked to
  * solve a non-degenerate dual MP. */

 [[nodiscard]] bool has_pinned_empty_cmp( void ) const;

/*--------------------------------------------------------------------------*/
 /// remove the cut occupying slot \p slot from B^k
 /** Deletes the cut stored at the persistent slot \p slot of the
  * k-th hard component; \p slot must lie in [0, MaxBSize) and must currently
  * be occupied (no-op if empty). The corresponding row of the
  * PolyhedralFunction is delete_row()-ed, and the slot->local-row mapping of
  * MasterPB is updated coherently (every other slot whose local row was past
  * the removed one is shifted down by one). */

 void remove_cut( int k , int slot );

/*--------------------------------------------------------------------------*/
 /// remove the cuts occupying the slots in \p slots from B^k
 /** Like calling remove_cut( k , s ) for every s in \p slots, but the rows
  * of the PolyhedralFunction are deleted all at once with delete_rows(),
  * hence with one Modification rather than one per cut; the empty slots in
  * \p slots are ignored. */

 void remove_cuts( int k , const std::vector< int > & slots );

/*--------------------------------------------------------------------------*/
 /// replace the cut at slot \p slot of B^k with (g, alpha)
 /** Overwrites both the subgradient and the linearization error of the
  * cut at slot \p slot of B^k. \p g and \p alpha follow the same sign
  * convention as add_cut(); the slot must currently be occupied. */

 void modify_cut( int k , int slot ,
                  std::vector< double > && g , double alpha );

/*--------------------------------------------------------------------------*/
 /// replace only the raw constant alpha_raw at slot \p slot of B^k
 /** Like modify_cut() but only the constant term is touched (a cheaper
  * Modification, C05FunctionModLin instead of full row replacement).
  *
  * Stored cut constants are otherwise *immutable* from the caller's point
  * of view: this entry point exists exclusively to keep the master in
  * sync with C05Function modifications that change the native cut
  * constant (e.g. when the inner Block evolves and the linearization is
  * still in the global pool). A move of the stability centre needs no
  * change of the constants, which set_reference() handles. */

 void modify_alpha( int k , int slot , double alpha );

/*--------------------------------------------------------------------------*/
 /// add \p delta to the subgradient of a set of cuts of B^k
 /** Adds \p delta to the subgradient of every cut of B^k whose slot is in
  * \p slots, the constant alpha of each of them staying as it is. This is
  * the linear part of the component changing under the cuts: a
  * C05FunctionModLin carries the delta of the linear part, and every
  * linearization of that component moves by that same delta, so there is
  * nothing to ask the component and no reason to throw the cuts away.
  *
  * \p delta is given in the same (physical) space as the \p g of add_cut(),
  * and is indexed as it is, i.e., entry j of \p delta goes on entry j of
  * the subgradient; an empty entry of \p slots, or one out of range, is
  * skipped. The vertical cuts are left alone: they say where the component
  * is finite, which the linear part does not move.
  *
  * The stored constant follows the subgradient wherever the representation
  * makes it depend on it (the displacement form, both primal and dual),
  * and stays as it is where it does not (the iterate form). */

 void shift_cuts( int k , const std::vector< int > & slots ,
                  const std::vector< double > & delta );

/*--------------------------------------------------------------------------*/
 /// returns the optimal multiplier theta at slot \p slot of B^k
 /** Returns the current value of the dual multiplier theta^k stored at
  * persistent slot \p slot of HardCmps[k]; the lookup goes through the slot
  * -> local-row mapping. Meaningful only after the MP is solved, in both
  * forms: in the dual MP it is the value of the variable theta, in the
  * primal one the dual value of the row of the cut, hence only after the
  * Solver has written its dual solution [see
  * CDASolver::get_dual_solution()]; returns 0 if the slot is empty. */

 [[nodiscard]] double get_theta( int k , int slot ) const;

/*--------------------------------------------------------------------------*/
 /// returns the linearization error alpha at slot \p slot of B^k
 /** Returns the constant term b_i of the row of the PolyhedralFunction
  * of HardCmps[k] that currently lives in slot \p slot. Returns 0 if the slot
  * is empty. */

 [[nodiscard]] double get_alpha( int k , int slot ) const;

/*--------------------------------------------------------------------------*/
 /// find an item with exactly the same coefficient vector
 /** Returns the slot of a cut in component \p k whose coefficient vector is
  * element-wise identical to \p g and whose diagonal/vertical type matches
  * \p is_vert. The comparison is exact, with no tolerance. Returns -1 if no
  * copy exists. */

 [[nodiscard]] int find_identical_cut(
                         int k , const std::vector< double > & g ,
                         bool is_vert = false ) const;

/*--------------------------------------------------------------------------*/
 /// convert an incoming raw constant to the representation stored by MPB
 /** Applies the same reference-frame and objective-sense transformation used
  * by add_cut() without modifying the master. */

 [[nodiscard]] double get_stored_constant(
                         int k , const std::vector< double > & g ,
                         double alpha , bool is_vert = false ) const;

/*--------------------------------------------------------------------------*/
 /// returns whether a new stored constant makes an identical cut stronger
 /** Compares the constants of two cuts that have the same coefficient vector
  * in the representation stored by the PolyhedralFunctionBlock of component
  * \p k. For a convex PolyhedralFunction (a maximum of affine functions), a
  * larger constant is stronger; for a concave one (a minimum), a smaller
  * constant is stronger. Differences not exceeding \p tolerance are ignored.
  *
  * This deliberately uses the sense of the actual PolyhedralFunction rather
  * than #IsConvex, since construction of a dual master reverses that sense. */

 [[nodiscard]] bool is_stronger_constant(
                         int k , double old_constant , double new_constant ,
                         double tolerance = 0.0 ) const;

/*--------------------------------------------------------------------------*/
 /// returns the subgradient at slot \p slot of B^k
 /** Returns a const reference to the row vector of the
  * PolyhedralFunction of HardCmps[k] that currently lives in slot \p slot,
  * as it is stored: in the sign of the master (negated in the dual), and
  * with one entry per variable of the support of component k when the
  * supports are given [see configure() and get_hard_support()]. Returns an
  * empty vector if the slot is empty. */

 [[nodiscard]] const std::vector< double > &
                            get_subgradient( int k , int slot ) const;

/*--------------------------------------------------------------------------*/
 /// the support of hard component k [see configure()]
 /** Returns the global indices of the variables on which hard component k
  * depends, in the order of the entries of its cuts as get_subgradient()
  * returns them, which is that given to configure(), add_vars() and
  * add_to_support() and need not be increasing. If has_hard_supports() is
  * false all the supports are full, the i-th entry of a cut being the i-th
  * variable, and an empty vector is returned; otherwise an empty vector is
  * the empty support of a component that depends on no variable. */

 [[nodiscard]] const std::vector< Index > & get_hard_support( int k ) const {
  static const std::vector< Index > full;
  return( HardLocal2Global.empty() ? full : HardLocal2Global[ k ] );
  }

 /// true if the hard components have supports [see configure()]
 [[nodiscard]] bool has_hard_supports( void ) const {
  return( ! HardLocal2Global.empty() );
  }

/*--------------------------------------------------------------------------*/
 /// is the cut at slot \p slot of B^k a "true" subgradient (vs feasibility)?
 /** Returns true iff the cut occupying slot \p slot of HardCmps[k] is a
  * diagonal linearization (a "true" subgradient), false if it is a vertical /
  * feasibility cut (in the PolyhedralFunction's is_row_vertical sense).
  * Returns false for empty slots. */

 [[nodiscard]] bool is_subgradient( int k , int slot ) const;

/*--------------------------------------------------------------------------*/
 /// returns the total number of vertical (feasibility) cuts across all B^k
 /** The sum over k of get_vertical_count( k ), i.e., the number of rows of
  * every HardCmps[ k ] for which PolyhedralFunction::is_row_vertical() is
  * true. O(sum_k get_bundle_size(k)). */

 [[nodiscard]] int get_vertical_count( void ) const;

/*--------------------------------------------------------------------------*/
 /// returns the number of *vertical* rows in B^k, the cuts of HardCmps[ k ]
 /** The rows of HardCmps[ k ] for which
  * PolyhedralFunction::is_row_vertical() is true, i.e., the feasibility
  * cuts of the k-th component, the complement of get_diagonal_count( k ) in
  * get_bundle_size( k ); 0 if k is not the index of a hard component.
  * O(get_bundle_size(k)). */

 [[nodiscard]] int get_vertical_count( int k ) const;

/*--------------------------------------------------------------------------*/
 /// returns the number of *diagonal* rows in B^k, the cuts of HardCmps[ k ]
 /** The rows that carry the convexity mass of the per-component simplex row
  *
  *     sum_i theta^k_i + gamma^k = lambda
  *
  * are the diagonal ones alone: a vertical row enters that row with a zero
  * coefficient, being a recession direction rather than a piece of the
  * model. A component whose B^k holds vertical rows only is therefore
  * still "empty" as far as that row is concerned, which is what this counts
  * and get_bundle_size() does not. */

 [[nodiscard]] int get_diagonal_count( int k ) const;

/*--------------------------------------------------------------------------*/
 /// returns Sigma* = aggregated linearization error of the MP
 /** Computes the "Sigma" of stabilized methods, i.e., the aggregated
  * linearization error at the current stability centre x_bar.
  *
  * Each cut is stored in its native (un-translated) form, i.e. as a pair
  * (g, alpha_raw) that bounds the function as
  *     F_k( x ) >= alpha_raw + g . x      (convex case)
  *     F_k( x ) <= alpha_raw + g . x      (concave case)
  * The per-cut linearization error at x_bar is therefore
  *     e_i = F_k( x_bar ) - alpha_raw_i - g_i . x_bar
  * in the convex case (the opposite in the concave one), nonnegative for a
  * valid diagonal cut, and without the F_k( x_bar ) term for a vertical one.
  * This method assembles
  *     Sigma_k = sum_i theta^k_i * e_i + gamma^k ( F_k( x_bar ) - LB^k )
  * from the cuts B^k, the F_k( x_bar ) installed via set_reference() and
  * the stability centre x_bar; in the primal MP it is read from the
  * identity < z*[k] , d* > = v*[k] + Sigma_k instead.
  *
  * \p k in [0, NoHardCmps) gives Sigma_k divided by the mass of the rows of
  * component k [see get_component_mass()], as
  * get_aggregated_subgradient( k ) is, in both forms, i.e., the Sigma*_k
  * of z*[k], all the rows of the component and its lower bound, not the
  * error of the aggregate row that replaces rows of a full bundle [see
  * get_aggregate_combination()]. \p k == -1 (default) gives the total:
  * in the dual MP it adds to the sum over the hard components the error
  * F( x_bar ) - LB of the global lower bound row with its multiplier r, the
  * slacks at x_bar of the box and of the linear constraints with their
  * multipliers and the part of the easy components, and divides by
  * aggregate_mass(); in the primal MP it is < z* , d* > - ( lambda ( v* -
  * q ) + r ( LB - F( x_bar ) ) ) / aggregate_mass() - q, the same
  * normalized error as z* of get_z_vector(), q being the change from x_bar
  * to x_bar + d* of a quadratic 0-th component, which has the coefficient
  * 1 [see set_zeroth_quadratic()]. All of it is read from the values of the
  * Variable, or from the multipliers, that are in the Block. Meaningful only
  * after the MP is solved. */

 [[nodiscard]] double get_aggregated_alpha( int k = -1 ) const;

/*--------------------------------------------------------------------------*/
 /// returns sum_i theta^k_i * alpha_raw_i, the un-translated combination
 /** Companion of #get_aggregated_alpha that exposes the *raw* convex
  * combination of the native cut constants stored in B^k, without
  * applying the F_k( x_bar ) / g . x_bar translation. Useful for callers
  * that want to perform the translation themselves or just need the raw
  * aggregate (e.g. diagnostics). The sum is over all the rows of B^k, the
  * vertical ones included, whose multipliers also enter
  * get_aggregated_subgradient(), and it is not divided by any mass; it is
  * given in both forms. It is the constant of z*[k], not that of the
  * aggregate row that replaces rows of a full bundle [see
  * get_aggregate_combination()]. \p k == -1 sums over every hard
  * component. */

 [[nodiscard]] double get_raw_aggregated_alpha( int k = -1 ) const;

/*--------------------------------------------------------------------------*/
 /// returns sum_i theta_i alpha_i + gamma LB for the k-th hard component
 /** This is the raw constant of z*[k], the part of component k in the
  * stationarity of the master, which divided by get_component_mass( k ) is
  * the constant of the linearization whose subgradient is
  * get_aggregated_subgradient( k ), in both forms, i.e., the combination of
  * all the rows of the component and of its lower bound; the aggregate row
  * that replaces rows of a full bundle is that of
  * get_aggregate_combination(). The theta
  * part is the same raw aggregate returned by get_raw_aggregated_alpha(k);
  * the gamma contribution is the horizontal lower-bound cut, if a genuine
  * finite LB^k is installed. */

 [[nodiscard]] double get_raw_aggregated_alpha_with_LB( int k ) const;

/*--------------------------------------------------------------------------*/
 /// returns the model value v*[k] of the cutting-plane model at the step
 /** In the primal MP this is just Var_v_hard[k].get_value() (per-cmp, \p k >=
  * 0) or the sum over every k (\p k == -1), the latter not below the
  * global lower bound, the model being the maximum of the two, whatever the
  * Solver of the MP gives to the v^k. In the dual MP the same quantity
  * is read from the dual optimality identities, d* = - t~ z* with t~ of
  * get_step_scale(), i.e., v* = - ( Sigma* + t~ || z* ||^2 ), and under
  * #kTrustRegion, where d* is not a multiple of z*, v* = < z* , d* > -
  * Sigma*, i.e., - ( Sigma* + t || z* ||_1 ) at the optimum. \p k is the
  * index of the component among all of them, the easy ones included [see
  * the is_easy of configure()], which is the index among the hard ones when
  * there are no easy ones. For an easy
  * component of the dual MP it is instead the value of the component at the
  * tentative point x_bar + d*, which the master knows exactly: the Objective
  * of its inner Block and of the sub-Block of the latter, each multiplied by
  * its weight as seen from the master [see Block::get_objective_weight()],
  * as the Solver of the master does, plus the Lagrangian term. Meaningful
  * only after the MP is solved. */

 [[nodiscard]] double get_FiBLambda( int k = -1 ) const;

/*--------------------------------------------------------------------------*/
 /// returns the value of the model of each component at a point
 /** Writes in v[ k ] the value of the model of component \p k, k being the
  * index among all the components as in get_FiBLambda(), and in v.back() that
  * of the model of the whole function, hence v has one element more than the
  * components. All the values have the sign and the reference of the ones of
  * get_FiBLambda(), of which they are the same if the MP is solved exactly.
  * But the latter are what the solution of the MP says, which is as accurate
  * as the Solver is, while these are computed out of the linearizations:
  *
  * - for a hard component it is the largest value of its diagonal
  *   linearizations and of its lower bound (0 for the fictitious one, see
  *   set_fictitious_LB()), - Inf if it has none of them; the vertical ones
  *   have no value, and whether the point satisfies them is not checked;
  *
  * - for an easy one it is the value at the point of the solution u^k of
  *   its inner Block that the MP has found at d*, which is feasible, hence
  *   below the component in the units of the master: it is the
  *   linearization of the component at x_bar + d*, i.e., get_FiBLambda( k )
  *   when \p d = d*, and only a lower estimate at another point, where the
  *   solution of the MP says nothing more;
  *
  * - the total has the 0-th component too, and it is not below the global
  *   lower bound.
  *
  * The point is \f$ \bar{x} + d \f$, where \p d has the frame of
  * get_d_vector(), which is what is used if \p d is empty. The call takes the
  * product of all the linearizations by \p d; a Solver of the MP that is a
  * MasterProblemModelValueSolver may have the values already. Without \p d,
  * or with easy components, the solution of the MP must have been written in
  * it by its Solver. */

 void get_model_values( std::vector< double > & v ,
                        const std::vector< double > & d = {} ) const;

/*--------------------------------------------------------------------------*/
 /// returns the aggregated subgradient z* in a fresh std::vector
 /** Returns the dense, global aggregate. In the dual MP it is Var_z divided
  * by aggregate_mass(), i.e., lambda + r, or the multiplier of the level row
  * in pure level, so that it is a convex combination. In the primal MP z*
  * is reconstructed from the solved displacement as z* = - d* /
  * get_step_scale(), which is the same normalized aggregate. Under
  * #kTrustRegion the master has no term in z, and z* is the part of the
  * multipliers of the box that belongs to the trust region rather than to
  * the box [ L , U ]: on coordinate j it is the aggregate of the cuts if
  * d*_j lies on a side of the trust region, 0 if it lies on a side of
  * [ L , U ] (the aggregate is then in the normal cone of the latter).
  * Meaningful only after the MP is solved. */

 [[nodiscard]] std::vector< double > get_z_vector( void ) const;

/*--------------------------------------------------------------------------*/
 /// returns the multipliers of the sides of the box [ L , U ]
 /** At the optimum of the master the aggregate z* of get_z_vector() is
  * \f$ z^* = c - lo + up \f$, where \f$ c \f$ is the combination of the
  * rows of the model (and of the normals of the linear constraints) and
  * \f$ lo_j \geq 0 \f$, \f$ up_j \geq 0 \f$ are the multipliers of
  * \f$ x_j \geq L_j \f$ and \f$ x_j \leq U_j \f$, normalized as z*; those
  * of the sides of the trust region are not among them, they are part of
  * z* [see #kTrustRegion]. Hence \f$ c = z^* + lo - up \f$, which is what
  * a bound by sign over [ L , U ] needs [see BundleSolver]. \p lo and \p up
  * are resized to NumVars, 0 on the infinite sides.
  *
  * In the dual form they are the box slacks \f$ s^+ \f$, \f$ s^- \f$
  * divided by aggregate_mass(); in the primal form, under #kProximal (not
  * the pure level form) and #kTrustRegion, they are the difference between
  * the aggregate of the rows, read from the dual values of the rows, and
  * z*, on the side of [ L , U ] where d*_j lies. Returns false, with \p lo
  * and \p up at 0, in the other primal cases. Meaningful only after
  * the MP is solved. */

 bool get_box_multipliers( std::vector< double > & lo ,
                           std::vector< double > & up ) const;

/*--------------------------------------------------------------------------*/
 /// returns Z[k] = sum_i theta^k_i * g^k_i for the k-th hard component
 /** Materialises in a fresh std::vector<double> of length NumVars the
  * aggregated subgradient of the k-th hard component, i.e., the combination
  * of all the rows g^k_i of B^k, the vertical ones included, weighted by
  * their optimal multipliers theta^k_i and divided by the mass of the rows
  * of the component [see get_component_mass()], in both forms: this is
  * z*[k], the part of the component in the stationarity of the master (all
  * its rows and its lower bound), not the aggregate row that replaces rows
  * of a full bundle [see get_aggregate_combination()]. Meaningful only
  * after the MP is solved; returns an all-zero vector when \p k is out of
  * range. */

 [[nodiscard]] std::vector< double > get_aggregated_subgradient( int k ) const;

/*--------------------------------------------------------------------------*/
 /// the combination of the rows of B^k that the aggregate is made of
 /** Fills \p comb with the pairs ( slot , coefficient ) of the rows of the
  * k-th hard component with a positive multiplier theta_i, in increasing
  * order of slot. If the diagonal ones have mass
  * \f$ m_D = \sum_{d \in D} \theta_d \f$ larger than \p eps, these are the
  * diagonal rows with coefficient \f$ \theta_d / m_D \f$ (and, if
  * \p all_rows, also the vertical ones with \f$ \theta_v / m_D \f$), and
  * false is returned: the combination
  * \f[
  *   \sum_{d \in D} \frac{ \theta_d }{ m_D } ( g_d , \alpha_d )
  * \f]
  * of the diagonal rows is convex, hence a linearization below the
  * function, and with \p all_rows the vertical rows are conic on the same
  * scale. Otherwise these are the vertical rows with coefficient
  * \f$ \theta_v / m_V \f$, \f$ m_V = \sum_{v \in V} \theta_v \f$, and true
  * is returned (a vertical combination); \p comb is empty if \f$ m_V \f$ is
  * not larger than \p eps either. The horizontal row \f$ v_k \geq LB_k \f$
  * never enters. This is the aggregate that replaces rows of a full bundle;
  * z*[k] [see get_aggregated_subgradient()] also has the vertical rows and
  * the lower bound. Meaningful only after the MP is solved. */

 bool get_aggregate_combination( int k ,
                                 std::vector< std::pair< int , double > > &
                                 comb , double eps ,
                                 bool all_rows = false ) const;

/*--------------------------------------------------------------------------*/
 /// returns the primal direction d in a fresh std::vector
 /** In the translated primal MP the step d is stored directly in Var_d. In
  * the raw primal MP Var_d stores absolute x and the call returns
  * x - x_bar. In the dual MP the identity is d* = - t~ z* [see
  * get_step_scale()]; in pure level Var_z stores eta z*, so d* = -Var_z.
  * Under
  * #kTrustRegion there is no such identity, and d* is the dual value of the
  * coupling rows. Meaningful only after the MP is solved. */

 [[nodiscard]] std::vector< double > get_d_vector( void ) const;

/*--------------------------------------------------------------------------*/
 /// returns the multiplier of the level constraint, if available
 /** In primal form this is the dual value of the explicit level row; in
  *  dual form this is the value of the explicit omega variable. Meaningful
  * after the MP is solved in level / doubly-stabilized modes. */

 [[nodiscard]] double get_level_multiplier( void ) const;

/*--------------------------------------------------------------------------*/
 /// returns z* . d, the scalar product of the aggregated subgradient and d
 /** The global variant, on the aggregate rather than on a single cut.
  * get_z_vector() and get_d_vector() first map the solved primal/dual master
  * representation to the common physical quantities; this method then computes
  * the same scalar product for every stabilization. Meaningful only after
  * the MP is solved. */

 [[nodiscard]] double get_Gid_aggregate( void ) const;

/*--------------------------------------------------------------------------*/
 /// returns g^k_slot . d, the scalar product of the cut subgradient and d
 /** The per-cut variant of get_Gid_aggregate().
  * \p k and \p slot identify the cut in B^k, of the k-th hard component;
  * the call returns sum_j g^k_slot[j] * d[j] using get_subgradient(k, slot)
  * and get_d_vector(). Returns 0 if the slot is empty or if d is not
  * available. */

 [[nodiscard]] double get_Gid( int k , int slot ) const;

/*--------------------------------------------------------------------------*/
 /// invalidate every cut of B^k (NBModification on the underlying f_polyf)
 /** Marks the whole set of cuts B^k as "stale", to be used when the
  * underlying subgradient values changed (e.g. the active Variable of the
  * C05Function were re-bound). MasterPB
  * issues an NBModification on the PolyhedralFunctionBlock of HardCmps[k],
  * which is the SMS++ "everything in this Block has just changed" signal: the
  * [MILP]Solver attached to MasterProblemBlock will then re-load the full
  * PolyhedralFunction on the next compute(). Returns silently if the slot is
  * empty / not a PFB. */

 void invalidate_subgradients( int k );

/*--------------------------------------------------------------------------*/
 /// bulk replacement of the linearization errors of B^k
 /** Replaces the constant terms of the cuts B^k with the values in
  * \p alphas; \p alphas must have size at least equal to MaxBSize and is
  * read at the slots holding a cut of HardCmps[k], in increasing order of
  * slot, the other slots being skipped. The underlying
  * PolyhedralFunction issues one C05FunctionModLin per touched row (a future
  * optimisation could collapse them with a single modify_constants call). */

 void set_alphas_bulk( int k , const std::vector< double > & alphas );

/*--------------------------------------------------------------------------*/
 /// the solution of the master as a function of t
 /** The solution of the master, in either form, as a function of the t of
  * set_t(). As long as the base does not change, i.e., for t in [ tMin ,
  * tMax ], an interval that contains the current t, it is
  *
  *    x( t ) = x1 + ( 1 / t ) x0 ,  d( t ) = d0 + t d1 ,
  *    v( t ) = v0 + t v1 ,  || d( t ) ||^2 = v2 - t^2 v1
  *
  * where x( t ) are the multipliers of the cuts, of the lower bounds and of
  * the level, all nonnegative, d( t ) is the step of get_d_vector() and
  * v( t ) is the value of the model in it, that of get_FiBLambda(). Hence
  * the optimal value of the master, but for its constants, is
  *
  *    f( t ) = v( t ) + || d( t ) ||^2 / ( 2 t )
  *           = v0 + t v1 / 2 + v2 / ( 2 t )
  *
  * Under #kTrustRegion, where the master has no quadratic term, it is
  * f( t ) = v( t ), and v2 == 0 says nothing about || d( t ) ||. Under
  * #kNone and #kLevel, once the latter has no proximal term any more [see
  * remove_initial_level_objective()], nothing depends on t: v1 == 0, and the
  * interval is [ 0 , + Inf ].
  *
  * Outside the interval, whatever the bases there are, the above gives
  * bounds: with q = v2 / tMax^2 - v1, which is || d( tMax ) ||^2 / tMax^2
  * save under #kTrustRegion, for all t >= tMax
  *
  *    v( t ) >= v( tMax ) - ( t - tMax ) q ,
  *    f( t ) >= f( tMax ) - ( t - tMax ) q / 2
  *
  * (with q rather than q / 2 also in the latter under #kTrustRegion).
  * Indeed d( t ) minimizes F( d ) + || d ||^2 / ( 2 t ), with F convex, and
  * therefore F( y ) >= F( d( t ) ) - < d( t ) , y - d( t ) > / t for all y,
  * while || d( t ) || / t does not increase with t. */

 struct Sensitivity {

  /// the parts of the information, to be summed

  enum part {
   kX   = 1 ,          ///< x( t )
   kD   = 2 ,          ///< d( t )
   kV   = 4 ,          ///< v( t ), f( t ) and || d( t ) ||
   kT   = 8 ,          ///< the interval
   kAll = 15           ///< everything
   };

  int what = 0;        ///< the parts which are there: the others mean nothing

  double tMin = 0;     ///< #kT: the interval of t where all this is exact
  double tMax = 0;

  std::vector< std::vector< double > > x0;
                       ///< #kX: x0[ k ][ i ] is that of the i-th row of the
                       ///< PolyhedralFunction of the k-th hard component
  std::vector< std::vector< double > > x1;
  std::vector< double > gamma0;  ///< #kX: of the lower bound of each hard
  std::vector< double > gamma1;  ///< component, 0 if it has none
  double r0 = 0;       ///< #kX: of the global lower bound, 0 if none
  double r1 = 0;
  double omega0 = 0;   ///< #kX: of the level, 0 if none
  double omega1 = 0;

  std::vector< double > d0;      ///< #kD
  std::vector< double > d1;

  double v0 = 0;       ///< #kV
  double v1 = 0;
  double v2 = 0;
  };

/*--------------------------------------------------------------------------*/
 /// what the solution of the master alone says of it as a function of t
 /** Fills \p S with those of the parts \p what [see Sensitivity], a sum of
  * Sensitivity::part, that the current solution gives by itself, whatever
  * the Solver that has found it: Sensitivity::what says which ones are
  * there at the end, whatever \p S had is lost.
  *
  * These are at most Sensitivity::kV and Sensitivity::kT. The interval has
  * only the current t, unless nothing depends on it: v0, v1 and v2 give
  * v( t ) and f( t ) there, and the bounds of Sensitivity elsewhere (with v2
  * == 0, hence q == - v1). This is all that BundleSolver, say, needs to
  * choose a t, but it is less than what a Solver may know: if it is a
  * MasterProblemSensitivitySolver, the same information has to be asked to
  * it. This method never does it, it is up to the caller to choose.
  *
  * Meaningful only when the solution of the master is there: both the primal
  * and the dual one in the dual MP of #kTrustRegion, the primal one is
  * enough otherwise. */

 void sensitivity_analysis( Sensitivity & S ,
                            int what = Sensitivity::kAll ) const;

/*--------------------------------------------------------------------------*/
 /// returns the whole vector of linearization errors of B^k
 /** Returns a const reference to the full RealVector b of the
  * PolyhedralFunction of HardCmps[k] (i.e. every alpha^k_i in one shot,
  * indexed by the *local* position i in B^k). The reference stays valid until
  * the next modification of B^k (add_cut / remove_cut / modify_cut /
  * modify_alpha) on the same component. */

 [[nodiscard]] const std::vector< double > & get_alphas( int k ) const;

/*--------------------------------------------------------------------------*/
 /// returns a fresh vector of optimal multipliers theta^k_i for B^k
 /** Materialises the std::list<ColVariable> f_theta of HardCmps[k] into
  * a std::vector<double> of length get_bundle_size(k), with entry i
  * containing the optimal theta^k_i (the call is O(n)). Meaningful only
  * after the MP is solved, in both forms, as get_theta() is; returns an
  * empty vector if \p k is out of range. */

 [[nodiscard]] std::vector< double > get_thetas( int k ) const;

/*--------------------------------------------------------------------------*/
 /// set the stability-centre shift C used by the LB / Lvl rows
 /** Updates the additive shift
  *
  *   \f[ C = - f^0( \bar{x} ) - \sum_{k \in H} f^{k,H}( \bar{x} ) \f]
  *
  * that turns LB into \f$ LB_{\bar{x}} = LB + C \f$ and Lvl into
  * \f$ Lvl_{\bar{x}} = Lvl + C \f$. The shift is stored as a member and
  * applied on top of the value passed to set_global_LB() / set_f_lev() /
  * set_LB() when their coefficients are committed to the dual Objective.
  * The default is 0 (= no shift): a caller that gives LB and Lvl already in
  * the frame of x_bar, i.e., translates them itself at each move of the
  * stability centre, need not call it. */

 void set_C( double C );

/*--------------------------------------------------------------------------*/
 /// select the master storage frame ( translated vs raw/iterate )
 /** Select which algebraically-equivalent storage frame the master uses.
  * The choice is INTERNAL to MasterProblemBlock and invisible to the caller,
  * which always passes / reads raw alpha.
  *
  * - 0 = displacement form (the default): each cut \f$ ( g , \alpha ) \f$
  *   of component k is stored by its linearization error at the stability
  *   centre, \f$ b = F_k( \bar{x} ) - \alpha - g^\top \bar{x} \f$
  *   (sign reversed for a concave function), so that the dependence on
  *   \f$ \bar{x} \f$ is in the constants (close to 0 for the cuts that
  *   are tight at \f$ \bar{x} \f$, hence well scaled), the linear
  *   coefficient of Var_z is 0, and set_reference() shifts the constants
  *   when the centre moves;
  *
  * - 1 = iterate form: in the primal MP the variable is the point x itself,
  *   the proximal term is \f$ \| x - \bar{x} \|^2 / ( 2 t ) \f$ and the
  *   constant of a cut is the raw \f$ \alpha \f$; in the dual MP the
  *   dependence on \f$ \bar{x} \f$ is in the linear coefficient
  *   \f$ sgn \cdot \bar{x} \f$ of Var_z, and the constant of a cut is
  *   \f$ b = F_k( \bar{x} ) - \alpha \f$, which set_reference() shifts by
  *   \f$ F_k( \bar{x}_{new} ) - F_k( \bar{x}_{old} ) \f$ when the centre
  *   moves.
  *
  * Set before configure(); switching mid-solve is not supported.
  * Out-of-range -> 0. */

 void set_v2_form( int form = 1 ) noexcept
  { f_v2_form = ( form < 0 || form > 1 ) ? 0 : form; }

/*--------------------------------------------------------------------------*/
 /// query the master storage frame ( 0 = translated, 1 = raw/iterate )

 [[ nodiscard ]] int get_v2_form() const noexcept { return( f_v2_form ); }

/*--------------------------------------------------------------------------*/
 /// whether the dual MP of #kProximal keeps a fixed quadratic term
 /** With \p fix, the dual MP of #kProximal has the variable
  * \f$ z' = \sqrt{t} z \f$ in place of z: its quadratic term
  * \f$ ( 1 / 2 ) \| z' \|^2 \f$ is that of \f$ ( t / 2 ) \| z \|^2 \f$ and
  * does not change with t, which is in the coefficient
  * \f$ 1 / \sqrt{t} \f$ of z'_j in the j-th coupling row instead (and in
  * the linear coefficient of z'_j, if any, divided by \f$ \sqrt{t} \f$).
  * The problem, its optimal value and the dual values of its rows are the
  * same, and so is what get_z_vector(), get_d_vector() and get_z() give;
  * but a Solver that drops its basis when the quadratic term of the
  * Objective changes (as GUROBI does) re-optimizes from it when t does.
  * Any other form of the MP ignores it. Set before configure(); switching
  * mid-solve is not supported. */

 void set_fixed_curvature( bool fix = true ) noexcept { f_fix_curv = fix; }

/*--------------------------------------------------------------------------*/
 /// set the global lower bound LB on the value of the sum-function
 /** In the dual MP the global lower bound enters as the linear coefficient
  * of the r multiplier in the master Objective (+ r * LB_xbar term, with
  * LB_xbar = LB + C, cf. set_C). This API forwards \p LB to that coefficient
  * via modify_term on the FRealObjective LinearFunction. In the primal MP it
  * is the left-hand side of the value row LB <= b*d + sum_k v^k, whose
  * right-hand side is the level, if any [see set_f_lev()]; the row is there
  * whatever the stabilization, with infinite sides as long as they are not
  * given. A non-finite \p LB means that there is no global lower bound.
  *
  * The row has no quadratic 0-th component [see set_zeroth_quadratic()],
  * which would make it not convex: with that component, \p LB bounds the
  * function without the quadratic part, the linear part b plus the hard
  * components, and it has to be a lower bound of that function, in the
  * frame of the master; a lower bound of the whole function, the
  * quadratic part included, may cut off the optimum, and if none of the
  * former is known no finite \p LB has to be set. */

 void set_global_LB( double LB );

/*--------------------------------------------------------------------------*/
 /// set the stability centre x_bar of the master problem
 /** In the dual MP the stability centre x_bar enters as the linear
  * coefficient on every z_j (the term + x_bar * z in the Objective); this API
  * forwards every \p x_bar[j] to the LinearFunction coefficient of Var_z[j].
  * \p x_bar must have size NumVars. Under the primal MP it moves with x_bar
  * the box of d (in the displacement form, and with the trust region), the
  * local branching, the sides of the linear constraints, of the rows
  * binding the hosted Block and of the absorbed BendersBFunction rows, and
  * the linear part of the Objective in the iterate form and with a
  * quadratic 0-th component. */

 void set_x_bar( const std::vector< double > & x_bar );

 /// read back the current stability centre

 [[nodiscard]] const std::vector< double > & get_x_bar( void ) const
  { return( f_x_bar ); }

/*--------------------------------------------------------------------------*/
 /// atomically refresh the master reference (x_bar + per-component F_k)
 /** Single-call companion of set_x_bar that, in one shot, installs the new
  * stability centre and the (hard) per-component reference values F_k( x_bar
  * ). The atomic form exists so callers can not forget to update either side:
  * the master's notion of "current reference" is one indivisible piece of
  * state.
  *
  * \p x_bar must have size NumVars (same contract as set_x_bar).
  *
  * \p F_at_x_bar must have one entry per *hard* component, in the same order
  * used by HardCmps (i.e. F_at_x_bar[ k ] is F_k( x_bar ) for the k-th hard
  * component). Internally each value is cached as a member and used to
  * translate, on demand, the raw α stored in B^k (each cut keeps the
  * native b such that  F_k( x ) >= b + g . x  ) into the linearization-error
  *   e_i = F_k( x_bar ) - b_i - g_i . x_bar
  * which stopping tests use [see get_aggregated_alpha()]; the cuts stay
  * untouched. Default for every entry is 0.
  *
  * The two sides may still be poked individually via the lower-level
  * set_x_bar() / set_F_at_x_bar() if a partial refresh is genuinely
  * meaningful (e.g. the very first call when F_k( x_bar ) is not yet known),
  * but the supported pattern is the atomic one.
  *
  * An entry of \p F_at_x_bar that is not finite (a centre whose value is
  * not known yet, or a component found unbounded) is no reference: the
  * stored constants of that component are expressions of F_k( x_bar ) and
  * would become NaN [inf - inf], hence the component keeps the reference
  * value it has, which is only the origin the stored constants are measured
  * from, and gets the geometric shift of the move of x_bar alone. */

 void set_reference( const std::vector< double > & x_bar ,
                     const std::vector< double > & F_at_x_bar );

/*--------------------------------------------------------------------------*/
 /// set the reference and the parameter t of the stabilization together
 /** As set_reference( x_bar , F_at_x_bar ) and set_t( t ) one after the
  * other, but what depends on both the stability centre and t (the linear
  * coefficients of the Objective in the iterate form, the box with the trust
  * region) is written only once. This is for whoever changes both between
  * two solutions of the master problem. */

 void set_reference( const std::vector< double > & x_bar ,
                     const std::vector< double > & F_at_x_bar , double t );

/*--------------------------------------------------------------------------*/
 /// lower-level: set the per-component reference value F_k( x_bar )
 /** Per-component poke used internally by set_reference and exposed as a
  * fallback. The caller is normally expected to call set_reference()
  * instead. Default for every entry is 0.
  *
  * \p k is the index in HardCmps; must satisfy 0 <= k < NoHardCmps. */

 void set_F_at_x_bar( int k , double value );

/*--------------------------------------------------------------------------*/
 /// set the "lazy reference" tolerance for the displacement form
 /** The diagonal cuts store the linearization error at a reference point
  * \f$ x_{ref} \f$. By default ( tol == 0 ) \f$ x_{ref} \f$ follows the
  * stability centre \f$ \bar{x} \f$ at each of its moves, i.e., the plain
  * displacement form, which shifts the constant of every cut at every
  * move. With tol > 0, \f$ x_{ref} \f$ lags behind \f$ \bar{x} \f$: the
  * residual \f$ g^\top ( \bar{x} - x_{ref} ) \f$ is carried by the linear
  * coefficient \f$ sgn ( \bar{x} - x_{ref} ) \f$ of Var_z (with
  * sgn = -1 for a convex function and 1 for a concave one), which costs
  * O( NumVars ) per move and no product per cut, and \f$ x_{ref} \f$ is
  * moved to \f$ \bar{x} \f$, paying the shift of every cut once, only when
  * \f$ \| \bar{x} - x_{ref} \|_\infty > tol \f$. Since Var_z also
  * aggregates the slacks of the box, of the linear constraints and of the
  * easy components, these are written at \f$ x_{ref} \f$ as well. The
  * linear part b of the 0-th component, which enters z with the mass
  * \f$ \lambda \f$, would need the term
  * \f$ sgn \, b^\top ( \bar{x} - x_{ref} ) \f$ on \f$ \lambda \f$, for
  * which the master has no place: while \f$ b \neq 0 \f$,
  * \f$ x_{ref} \f$ is moved at every move of \f$ \bar{x} \f$. The
  * master problem is the same for any tol, since
  * \f$ g^\top ( x - x_{ref} ) = g^\top ( x - \bar{x} ) +
  * g^\top ( \bar{x} - x_{ref} ) \f$ is an identity; tol only trades the
  * cost of a move against the magnitude of the constants of the cuts, and
  * tol == 0 changes nothing. Only the dual MP in the displacement form
  * [see set_v2_form()] uses tol, the primal one ignores it; the dual MP
  * under #kTrustRegion, and under #kNone, which is the former with an
  * infinite t [see has_trust_region()], has Var_z fixed to 0, hence no
  * place for the residual: there tol is always 0. */

 void set_xref_tol( double tol ) noexcept {
  f_xref_tol =
    ( ( tol > 0.0 ) && ( IsPrimal || ( ! has_trust_region() ) ) ) ? tol : 0.0;
  }

/*--------------------------------------------------------------------------*/
 /// set every how many moves of the reference the constants are recomputed
 /** At each move of the reference [see set_reference()] the stored constant
  * of every cut is shifted by the change of the reference, e.g., in the
  * displacement form the linearization error of row i of component k by
  * \f[
  *   \alpha_i' = \alpha_i + ( F_k' - F_k ) - g_i^\top ( \bar{x}' - \bar{x} )
  *   \;,
  * \f]
  * which accumulates the rounding of each move in the stored constant. With
  * r > 0, at every r-th move the constants are instead recomputed from the
  * raw ones \f$ a_i \f$ given to add_cut(), modify_cut() and
  * modify_alpha(), e.g.,
  * \f[
  *   \alpha_i = F_k( \bar{x} ) - a_i - g_i^\top \bar{x} \;,
  * \f]
  * with a compensated scalar product and a compensated sum [see Ogita, Rump
  * and Oishi, Accurate sum and dot product, SIAM J. Sci. Comput. 26(6),
  * 2005], so that the error is of a few units in the last place of the
  * result whatever the number of moves and the size of
  * \f$ g_i^\top \bar{x} \f$. In exact arithmetic the two are the same;
  * the recomputation costs about three times the shift. r == 0, the
  * default, never recomputes. */

 void set_alpha_refresh( int r ) noexcept {
  f_alpha_refresh = std::max( r , 0 );
  }

/*--------------------------------------------------------------------------*/
 /// read back the cached reference value F_k( x_bar )
 /** Returns the last value passed to set_F_at_x_bar / set_reference for \p k ;
  * 0 if never set or if \p k is out of range. */

 [[nodiscard]] double get_F_at_x_bar( int k ) const;

 /// read back all cached component values of the current reference

 [[nodiscard]] const std::vector< double > & get_F_at_x_bar( void ) const
  { return( f_F_at_x_bar ); }

/*--------------------------------------------------------------------------*/
 /// set the per-coordinate box  L <= x <= U  on the optimization variables
 /** Installs the lower / upper bounds on the optimization variable x that
  * the caller is minimising on. In terms of the step
  * variable  d = x - x_bar  the box reads
  *     L - x_bar <= d <= U - x_bar
  * which on the dual MP enters as
  *     + s^+_j ( L_j - x_bar_j ) - s^-_j ( U_j - x_bar_j )
  * in the objective with non-negative slacks s^+, s^- .
  *
  * For each coordinate j the corresponding slack(s) are unfixed only if
  * the matching side is finite; otherwise the slack stays fixed to 0,
  * meaning the bound does not really apply.
  *
  * In the primal MP the same box is installed directly on the absolute x
  * variables in raw form, or translated to [ L - x_bar , U - x_bar ] on the
  * displacement variables.
  *
  * \p L and \p U must both have size NumVars; passing an empty vector is
  * equivalent to "no bound on that side" (= all slacks of that side
  * stay / become fixed to 0). */

 void set_box( const std::vector< double > & L ,
               const std::vector< double > & U );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// modify the box on a contiguous range of coordinates
 /** Installs the values in \p L and \p U on the left-closed, right-open
  * interval [ range.first , range.second ). Each nonempty vector must have
  * range.second - range.first entries. An empty \p L (respectively \p U)
  * removes that side of the box throughout the range.
  *
  * A changed lower side issues a MasterProblemRngdMod of type
  * MasterProblemMod::BoxLowerChanged carrying the new lower values; a
  * changed upper side analogously issues MasterProblemMod::BoxUpperChanged.
  * Each Modification therefore carries one direct vector of new values. */

 void set_box( std::vector< double > L , std::vector< double > U ,
               Range range );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// modify the box on an arbitrary subset of coordinates
 /** Installs L[ i ] and U[ i ] on coordinate subset[ i ]. Each nonempty
  * value vector must have subset.size() entries. An empty \p L
  * (respectively \p U) removes that side of the box on the entire subset.
  * Repeated or out-of-range indices are rejected.
  *
  * If \p ordered is false, the subset is sorted and both value vectors are
  * reordered with it before the change is applied. Each changed side issues
  * its own MasterProblemSbstMod of type BoxLowerChanged or BoxUpperChanged;
  * each Modification exposes a strictly increasing subset and one aligned
  * vector of new values. */

 void set_box( std::vector< double > L , std::vector< double > U ,
               Subset subset , bool ordered = false );

 /// read back the lower-bound vector of the current box

 [[nodiscard]] const std::vector< double > & get_box_lower( void ) const
  { return( f_L ); }

 /// read back the upper-bound vector of the current box

 [[nodiscard]] const std::vector< double > & get_box_upper( void ) const
  { return( f_U ); }

/*--------------------------------------------------------------------------*/
 /// a row of linear constraints: the ( coordinate , coefficient ) pairs

 using LinearRow = std::vector< std::pair< Index , double > >;

 /// set the linear constraints  l <= A x <= u  on the optimization variables
 /** Installs the linear constraints
  *
  *     l_i <= A_i x <= u_i
  *
  * on the optimization variable x, i.e., on the point the caller is
  * minimising on, as set_box() installs its box; row i is \p A[ i ], the
  * ( coordinate , coefficient ) pairs of its nonzeros, and its sides are
  * \p l[ i ] and \p u[ i ], each possibly infinite. The rows replace
  * whatever rows had been set before, and an empty \p A removes them all.
  *
  * Only the primal MP has them, as rows on its Variable: as they are in raw
  * form, and in displacement form in terms of the step d = x - x_bar, i.e.,
  * as
  *
  *     l_i - A_i x_bar <= A_i d <= u_i - A_i x_bar
  *
  * with the sides following the stability centre [see set_x_bar()]. Their
  * multipliers belong to the normal cone of the feasible set, hence to the
  * aggregate z* = - d* / t~ [see get_step_scale()], and by complementary
  * slackness their part of < z* , d* > is their linearization error at
  * x_bar, which therefore gets into the aggregated one [see
  * get_aggregated_alpha()].
  *
  * The dual MP has their multipliers instead, as it has those of the box:
  * row i gets two non-negative Variable mu^+_i and mu^-_i, which enter the
  * coupling rows with coefficients A_i and - A_i, and the objective with
  * the sides above, + mu^+_i l_i - mu^-_i u_i in the textbook max form (in
  * the frame of the Variable, hence following x_bar in displacement form),
  * a multiplier of an infinite side being fixed to 0. Their part of the
  * aggregated linearization error is mu^+_i ( A_i x_bar - l_i ) + mu^-_i (
  * u_i - A_i x_bar ), as for the box. Setting them again replaces the old
  * ones, whose multipliers leave the dual MP.
  *
  * The coordinates are those of x, in [ 0 , NumVars ), and the rows are
  * kept across add_vars(), while remove_vars() throws if any of them has a
  * coordinate being removed. */

 void set_linear_constraints( std::vector< LinearRow > A ,
                              std::vector< double > l ,
                              std::vector< double > u );

 /// the number of linear constraints [see set_linear_constraints()]

 [[nodiscard]] Index get_num_linear_constraints( void ) const
  { return( Index( f_lc_A.size() ) ); }

/*--------------------------------------------------------------------------*/
 /// host in the primal MP the Block whose Variable are the coordinates
 /** Makes \p block a sub-Block of the primal MP, as the inner Block of an
  * easy component is, so that the Solver of the MP has all its Variable and
  * Constraint, of any type and structure, and receives their Modification
  * through the usual channel; \p x[ j ] is the ColVariable of \p block
  * that is the coordinate j of the point the caller is minimising on. The
  * MP then has the rows
  *
  *     x_j - d_j = x_bar_j        ( x_j - d_j = 0 in raw form )
  *
  * binding each of them to the Variable of the MP, with the sides following
  * the stability centre [see set_x_bar()], so that the feasible set of the
  * MP is the projection onto the coordinates of the one \p block defines,
  * the other Variable of \p block being free to take whatever value it
  * needs. What \p block minimises is not part of the MP: its Objective is
  * given to Solver::set_excluded_objectives(), its sub-Block to
  * Solver::set_excluded_blocks(), of the Solver of the MP, which may have
  * to load the problem again (an NBModification is issued). Whether integer
  * Variable of \p block keep being so in the MP is for the configuration of
  * that Solver to say.
  *
  * The multipliers of the rows belong to the normal cone of the feasible
  * set, and are treated as those of the linear constraints are [see
  * set_linear_constraints()]. \p block stays owned by its owner, and gets
  * back the father it had when it is no longer hosted, i.e., when this is
  * called with nullptr or another Block, or by clear().
  *
  * Calling it again with the same \p block replaces the rows; an empty \p
  * x removes them and keeps \p block hosted, which is what the caller does
  * while the coordinates change, since remove_vars() throws while the rows
  * are there, and add_vars() does not give the new coordinates a row. Only
  * the primal MP can host a Block, the dual one would need its
  * dualization. */

 void set_hosted_Block( Block * block , std::vector< ColVariable * > x );

 /// the Block hosted in the MP, nullptr if none [see set_hosted_Block()]

 [[nodiscard]] Block * get_hosted_Block( void ) const { return( f_host ); }

/*--------------------------------------------------------------------------*/
 /// set the upper centre u_bar of an #kUpperLower stabilization
 /** Companion of #set_x_bar to be used under #kUpperLower stabilization
  * (which is currently a reserved-but-not-implemented type, see
  * #stabilization_type): \p u_bar is the upper centre, around
  * which the proximal term is anchored on the "upper" side. Throws when
  * called under any other stabilization. \p u_bar must have size
  * NumVars.
  *
  * Not yet implemented: the method exists as an API skeleton so callers
  * can be written against the final interface today, but it currently
  * throws std::logic_error unconditionally. */

 void set_u_bar( const std::vector< double > & u_bar );

/*--------------------------------------------------------------------------*/
 /// set the lower centre l_bar of an #kUpperLower stabilization
 /** Companion of #set_u_bar: \p l_bar is the lower centre, around
  * which the proximal term is anchored on the "lower" side. Throws when
  * called under any stabilization other than #kUpperLower. \p l_bar
  * must have size NumVars.
  *
  * Not yet implemented: the method exists as an API skeleton so callers
  * can be written against the final interface today, but it currently
  * throws std::logic_error unconditionally. */

 void set_l_bar( const std::vector< double > & l_bar );

/*--------------------------------------------------------------------------*/
 /// install the constant linear part \p b of the original sum-function
 /** The original objective minimized by the algorithm using the MP has the
  * structure
  * \f[
  *    \min \; b^\top \lambda \,+\, \sum_{k=1}^K F_k( \lambda )
  * \f]
  * where every \f$F_k\f$ is a generic convex component (handled through a
  * PolyhedralFunctionBlock sub-Block) and \f$b\f$ is the gradient of the
  * single linear "0-th" component, an affine term of the sum-function whose
  * value at \f$\lambda\f$ is exactly \f$b^\top \lambda\f$.
  *
  * In the dual master problem the multipliers \f$\theta\f$ and
  * \f$\gamma\f$ are tied to the step direction \f$z\f$ by the coupling
  * equations
  * \f[
  *    z_j \;=\; \lambda b_j \;-\; \sum_{k=1}^K \sum_{i \in B_k}
  *                          \theta^k_i \, A^k_{i,j}
  *    \quad \forall j = 0, \dots, NumVars - 1
  * \f]
  * (CreateDualMP builds them with the coefficient of \f$\lambda\f$ zero,
  * and this method installs \f$- b_j\f$ as that coefficient for every
  * \f$j\f$). The \f$\lambda b_j\f$ term acts as the "free" drift of \f$z\f$
  * that exists irrespective of the cuts in the \f$B_k\f$: if all
  * \f$\theta^k_i\f$ vanish (no cuts or a degenerate dual solution) the
  * equation collapses to \f$z = \lambda b\f$, so \f$z\f$ inherits the
  * direction of steepest ascent of the linear component.
  *
  * \p b must have size NumVars. Under the primal MP the linear term is
  * absorbed directly in the master Objective via the lower-level set_b()
  * helper; this method still owns the physical-state update and issues the
  * corresponding MasterProblemRngdMod over [ 0 , NumVars ), carrying the
  * complete new coefficient vector. */

 void set_linear_part( const std::vector< double > & b );

/*--------------------------------------------------------------------------*/
 /// install the quadratic "0-th" component \p rho
 /** The original objective may have, besides the linear "0-th" component
  * \f$ b^\top \lambda \f$ installed by set_linear_part(), a separable
  * quadratic one
  * \f[
  *    \frac{1}{2} \sum_j \rho_j \lambda_j^2 \; , \qquad \rho_j \geq 0 \; ,
  * \f]
  * which is what a regularised risk, and in general a strongly convex
  * objective of this form, has in front of the sum of the components.
  *
  * In the *primal* MP it costs nothing to carry, since with
  * \f$ \lambda = \bar{x} + d \f$
  * \f[
  *   \frac{\rho}{2} \| \bar{x} + d \|^2 + \frac{1}{2t} \| d \|^2 =
  *   \frac{1}{2t'} \| d \|^2 + \rho \, \bar{x}^\top d +
  *   \frac{\rho}{2} \| \bar{x} \|^2 \; , \qquad
  *   t' = \frac{t}{1 + \rho t} \; ,
  * \f]
  * i.e. the master stays the very same quadratic program with the proximal
  * parameter shrunk to \f$ t'_j \f$ on each coordinate and the linear part
  * shifted to \f$ b + \rho \bar{x} \f$, plus a constant that only the
  * *value* sees. The effective \f$ t \f$ is therefore bounded by
  * \f$ 1 / \rho_j \f$, which is proper: a strongly convex objective cannot
  * be destabilized. The coordinates with \f$ \rho_j = 0 \f$, such as a bias
  * that is not regularised, simply keep the proximal parameter they had.
  *
  * Under #kTrustRegion and #kNone the master has no quadratic term of its
  * own, and the component is written as it is: the quadratic coefficient of
  * coordinate j is \f$ \rho_j / 2 \f$, and in the translated form the
  * linear one is shifted by \f$ \rho_j \bar{x}_j \f$, so the master is a
  * quadratic program instead of a linear one. In all three cases the part
  * of the aggregate that belongs to the quadratic term is its gradient
  * \f$ \rho \lambda^* \f$ at the solution \f$ \lambda^* = \bar{x} + d^*
  * \f$ of the master, and its linearization error at the centre is
  * \f$ \frac{1}{2} \sum_j \rho_j ( d^*_j )^2 \f$, both with the
  * coefficient 1 of the objective, while b has the mass of the rows, which
  * is smaller than 1 when the row of the global lower bound, which does not
  * carry the quadratic term, takes some of it [see get_z_vector() and
  * get_aggregated_alpha()].
  *
  * With \p rho empty or all-zero, which is the default, nothing at all
  * changes: this is why the quadratic component costs nothing when it is not
  * there. It must have one entry per Variable of the master.
  *
  * Only the primal MP with #kProximal, #kTrustRegion or #kNone stabilization
  * supports it: the dual MP would need the term dualized, and the level ones
  * would need the level row, which is linear in the model, to carry it. Any
  * other stabilization throws std::logic_error, and so does CreatePrimalMP()
  * with any of them once the term is there. Nor does the term go into
  * the row of the global lower bound [see set_global_LB()], whose bound
  * then has to be one of the function without the term. */

 void set_zeroth_quadratic( const std::vector< double > & rho );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// declare which coordinates of the primal MP are integer
 /** Declares coordinate j of the master integer if \p integer[ j ] is true,
  * so that the master Solver, if it does not relax the integer Variable,
  * solves a mixed-integer problem: the master is
  * \f[
  *   \min \{ b x + \sum_k v^k + \frac{1}{2t} \| x - \bar{x} \|^2 :
  *           v^k \geq g_i^k x + \alpha_i^k \, , \, x \in [ L , U ] \, , \,
  *           x_j \in \mathbb{Z} \; \forall j : integer[ j ] \} \; ,
  * \f]
  * an integer quadratic program, and a mixed-integer linear one, i.e., the
  * cutting-plane master over the integer points of the box, with
  * \f$ t = \infty \f$ [see set_t()]. On a binary coordinate, i.e., an
  * integer one with box \f$ [ 0 , 1 ] \f$, \f$ x_j^2 = x_j \f$, and its
  * quadratic coefficient is moved into the linear one: with only binary
  * coordinates the stabilized master is a mixed-integer linear program as
  * well, with the same value at every integer point. A master with integer
  * coordinates has no dual solution: the multipliers of the cuts, hence the
  * aggregated linearization error and subgradient, are not available, and
  * only the primal solution and the bounds on its value that the Solver
  * gives, get_lb() and get_ub(), can be used.
  *
  * Only the primal MP in raw form [see set_v2_form()] supports it, since
  * that is where the Variable of the master are the x themselves: in the
  * translated form d = x - x_bar is integer only if x_bar is. Otherwise, as
  * well as when \p integer has not NumVars entries, std::logic_error is
  * thrown; an empty \p integer, which is the default, declares every
  * coordinate continuous. It can be called both before and after the
  * abstract representation is generated. */

 void set_integer( std::vector< bool > integer );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// true if any coordinate of the primal MP is integer [see set_integer()]

 [[nodiscard]] bool has_integer( void ) const { return( f_has_integer ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// set the radius of the local branching on the binary coordinates
 /** Sets to \p kappa the radius of the local branching on the binary
  * coordinates of the primal MP, i.e., the integer ones [see set_integer()]
  * whose box is [ 0 , 1 ] [see set_box()]: with B their set and
  * \f$ \bar{x} \f$ the stability centre [see set_x_bar()], the master gets
  * the constraint
  * \f[
  *   \Delta( x , \bar{x} ) = \sum_{j \in B : \bar{x}_j = 1} ( 1 - x_j ) +
  *                         \sum_{j \in B : \bar{x}_j = 0} x_j \leq \kappa
  *   \; ,
  * \f]
  * which limits to \p kappa the number of binary coordinates that differ
  * from those of \f$ \bar{x} \f$ (the local branching constraint of
  * M. Fischetti, A. Lodi, "Local branching", Math. Program. 98, 2003), as
  * in the stabilized Benders' method of Baena, Castro and Frangioni
  * (Manag. Sci. 66, 2020), and the trust region
  * [see #kTrustRegion] no longer restricts them, so that the trust region
  * acts on the general integer and continuous coordinates and the local
  * branching on the binary ones. The constraint follows the centre, and
  * \p kappa == Inf< double >(), the default, removes it. It can be called
  * both before and after the abstract representation is generated, and
  * only the primal MP in raw form has it, as set_integer(). */

 void set_local_branching( double kappa );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the radius of the local branching [see set_local_branching()]

 [[nodiscard]] double get_local_branching( void ) const {
  return( f_kappa );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the number of binary coordinates [see set_local_branching()]

 [[nodiscard]] Index get_num_binary( void ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// exclude from the master the current region of the local branching
 /** Adds to the master the reverse local branching constraint
  * \f$ \Delta( x , \bar{x} ) \geq \kappa + 1 \f$ for the current
  * stability centre and radius [see set_local_branching()], which excludes
  * the region the local branching constraint allows. It is meant for a
  * region that has been explored, i.e., where the master has proven that
  * nothing is better than the centre: the constraint stays when the centre
  * moves, and all of them go when clear_reverse_local_branching() is called
  * or some coordinate is removed [see remove_vars()]. Since it says nothing
  * about the coordinates that are not binary, the region it excludes has
  * been explored only if they have not been restricted while doing it. It
  * does nothing if the radius is infinite or no coordinate is binary. */

 void add_reverse_local_branching( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// remove all the reverse local branching constraints

 void clear_reverse_local_branching( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the number of reverse local branching constraints

 [[nodiscard]] Index get_num_reverse_local_branching( void ) const {
  return( RevLBranchCns.size() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// modify the linear part on a contiguous range of coordinates
 /** Installs b[ i ] on coordinate range.first + i for the left-closed,
  * right-open interval [ range.first , range.second ). The size of \p b must
  * equal range.second - range.first. A real change issues a
  * MasterProblemRngdMod of type MasterProblemMod::LinearPartChanged,
  * carrying the new values. */

 void set_linear_part( std::vector< double > b , Range range );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// modify the linear part on an arbitrary subset of coordinates
 /** Installs b[ i ] on coordinate subset[ i ]. The size of \p b must equal
  * subset.size(), and all indices must be valid and distinct. If \p ordered
  * is false, the subset is sorted and \p b is reordered with it before the
  * change is applied. A real change issues a MasterProblemSbstMod of type
  * MasterProblemMod::LinearPartChanged carrying the sorted subset and its
  * aligned new values. */

 void set_linear_part( std::vector< double > b , Subset subset ,
                       bool ordered = false );

 /// read back the current linear part b

 [[nodiscard]] const std::vector< double > & get_linear_part( void ) const
  { return( f_linear_part ); }

/*--------------------------------------------------------------------------*/
 /// append \p n new optimization variables to a Master Problem with no cuts
 /** Convenience overload for the case in which every hard-component set of
  * cuts B^k is empty. If cuts are present their new coefficients are
  * indispensable and this overload throws; use add_vars(n, coefficients)
  * instead. */

 void add_vars( int n );

 /// append \p n variables and extend every cut already in the master
 /** Extends the master from NumVars to NumVars + n coordinates without
  * rebuilding it. \p coefficients[ k ][ s ][ h ] is the coefficient, on the
  * h-th new coordinate, of the cut in the persistent slot s of the
  * hard component k. It must contain one n-vector for every occupied slot;
  * empty slots may be omitted or represented by an empty vector.
  *
  * The operation appends the MP-owned coordinate variables and constraints,
  * the root-objective terms, the primal level-row terms or dual coupling rows,
  * and the active variables/columns of every hard PolyhedralFunctionBlock.
  * The latter issue the ordinary incremental SMS++ Modifications, so the
  * registered Solver can update the live master in place.
  *
  * When the hard components have supports [see configure()], \p
  * new_support[ k ] lists the distinct new coordinates (as global indices
  * in [ NumVars , NumVars + n ) ) on which component k depends, which are
  * appended to its support in this order, whatever it is; the
  * coefficients of its cuts on the other new coordinates must be 0. An
  * empty \p new_support means that every new coordinate enters every
  * support. Without supports, \p new_support is ignored. */

 void add_vars( int n , AddedCutCoefficients coefficients ,
                const std::vector< std::vector< Index > > & new_support
                                                                       = {} );

/*--------------------------------------------------------------------------*/
 /// hard component k no longer depends on the variables in \p vars
 /** Only with supports [see configure()], it throws std::logic_error
  * otherwise. \p vars are distinct global indices in \f$ S_k \f$, the
  * support of hard component k, and they stay in the master, some other
  * component still depending on them (remove_vars() is for those that
  * leave it). They leave \f$ S_k \f$, and their coefficients leave each
  * cut of k: with \f$ V \f$ the set \p vars, the cut
  * \f$ ( g , \alpha ) \f$ of k becomes \f$ ( g' , \alpha ) \f$, where
  * \f$ g'_j = g_j \f$ for \f$ j \in S_k \setminus V \f$, with the same
  * raw constant \f$ \alpha \f$: this is a cut of the new component, if
  * this is the old one with \f$ x_j = 0 \f$ for \f$ j \in V \f$, since
  * \f[
  *   f( x ) \geq \alpha + g x = \alpha + g' x
  *   \qquad \mbox{if } x_j = 0 \;\; \forall j \in V \; .
  * \f]
  * The stored constants follow [see get_stored_constant()], which moves
  * them by \f$ - \sum_{j \in V} g_j \bar{x}_j \f$ in the displacement
  * form. The rows of k keep their slots, and the master is changed by the
  * ordinary Modifications of the constants and of the coefficients of the
  * rows (in the dual form, of the terms of k in the coupling rows of
  * \p vars), in one channel, so that a registered Solver can update it in
  * place: nothing else in the master changes. */

 void remove_from_support( int k , const std::vector< Index > & vars );

/*--------------------------------------------------------------------------*/
 /// hard component k now depends on the variables in \p vars
 /** Only with supports [see configure()], it throws std::logic_error
  * otherwise. \p vars are distinct global indices in [ 0 , NumVars ) not in
  * \f$ S_k \f$, the support of hard component k, i.e., variables already in
  * the master that component k did not depend upon; they are appended to
  * \f$ S_k \f$ in this order. \p coefficients[ s ][ h ] is the coefficient
  * on \p vars[ h ] of the cut in the persistent slot s of k, one vector for
  * each occupied slot of k (those of the other slots may be omitted or
  * empty), as add_vars() takes them: the cut \f$ ( g , \alpha ) \f$ of k
  * becomes \f$ ( g' , \alpha ) \f$ with the same raw constant, \f$ g' \f$
  * being \f$ g \f$ plus these coefficients. The stored constants follow,
  * by \f$ + \sum_{h} g'_{vars[ h ]} \bar{x}_{vars[ h ]} \f$ in the
  * displacement form, and, as with remove_from_support(), the master is
  * changed in place by the Modifications of the rows of k only. */

 void add_to_support( int k , const std::vector< Index > & vars ,
                      std::vector< std::vector< double > > coefficients );

/*--------------------------------------------------------------------------*/
 /// remove a subset of optimization variables from the Master Problem
 /** The indices in \p subset refer to the coordinate space *before* any
  * removal. They must be strictly increasing, unique and in [0, NumVars).
  * A null \p subset denotes all current coordinates; \p sz must then be
  * either 0 or NumVars. The method projects the stored hard-component cuts,
  * removes the corresponding primal or dual master entities, and compacts
  * all remaining coordinate-indexed state without rebuilding the master. */

 void remove_vars( const int * subset , int sz );

/*--------------------------------------------------------------------------*/
 /// the difference between the Objective and the stabilized model
 /** The Objective of the primal master problem, comprised those of its
  * sub-Block, i.e., what a Solver optimizes, is at every point the value of
  * the model there (that of the linear part, of the quadratic 0-th component
  * and of the components) plus the stabilization, plus the constant that
  * this method returns, since
  *
  * - in the iterate form [see set_v2_form()] the proximal term is written
  *   without its constant: \f$ - \| \bar{x} \|^2 / ( 2 t ) \f$, or 0 with the
  *   trust region or no stabilization;
  *
  * - in the displacement form the value of the model is the difference with
  *   that of the function at the stability centre: \f$ - ( b \bar{x} +
  *   \sum_j \rho_j \bar{x}_j^2 / 2 + \sum_k F_k( \bar{x} ) ) \f$, the sum
  *   over the hard components.
  *
  * Whoever has a value of the function, say one for the cutoffs of the
  * Solver of the master problem (dblLwCutOff, dblUpCutOff), adds this to it
  * to have one of the Objective. The constant of the 0-th component, that
  * the master problem does not know, is in neither. This only depends on
  * what the master problem has been given, not on its solution. The
  * Objective of the dual form, and that of the pure level stabilization
  * after its initial one [see has_initial_level_objective()], are not of
  * this kind, and NaN is returned. */

 [[nodiscard]] double get_objective_shift( void ) const;

/*--------------------------------------------------------------------------*/
 /// whether the results of the master problem need its dual solution
 /** Returns true if the dual solution has to be written in the
  * MasterProblemBlock [see CDASolver::get_dual_solution()], besides the
  * primal one, before asking for the results of the master problem (the
  * step, the multipliers of the linearizations, the aggregated ones, ...):
  *
  * - in the primal form the multipliers of the linearizations are the dual
  *   values of their constraints; with integer coordinates [see
  *   set_integer()] there is none, and those results are not available;
  *
  * - in the dual form with the trust region there is no z to give the step
  *   with, which is the dual value of the coupling rows [see
  *   get_d_vector()].
  *
  * The dual values of the easy components are another matter: whoever wants
  * them needs the dual solution whatever this says. */

 [[nodiscard]] bool needs_dual_solution( void ) const {
  return( IsPrimal ? ! f_has_integer : has_trust_region() );
  }

/*--------------------------------------------------------------------------*/
 /// manage the proximal objective used to seed or restart pure level

 [[nodiscard]] bool has_initial_level_objective( void ) const;

 void remove_initial_level_objective( void );

 /// give the MP back the one-shot proximal objective of pure level
 /** Undoes remove_initial_level_objective(): the proximal probe is back,
  * with the unit normalization and the curvature in t, while the cuts B^k
  * and the coordinate frame are kept; the caller must disable the obsolete
  * level before calling it. In the primal MP the model terms are back in the
  * Objective together with the proximal term, so that with t ==
  * Inf< double >() [see set_t()] and no finite level [see set_f_lev()] the
  * master is the cutting-plane one again, whose value is a lower bound. It
  * does nothing if the Objective is already the initial one. */
 void restore_initial_level_objective( void );

 [[nodiscard]] bool uses_pure_level_aggregation( void ) const {
  return( StblType == kLevel && ! has_initial_level_objective() );
  }

 /// Whether the current pure-level solution supplies a normalized aggregate.
 /** A solved projection with zero level multiplier can be perfectly feasible
  * without defining an aggregate. Test this before consuming aggregate
  * quantities. The tolerance concerns normalized multiplier identities, not
  * the size of the aggregate subgradient. Non-level masters return true. */
 [[nodiscard]] bool aggregate_is_valid( double tolerance = 1e-7 ) const;

/*--------------------------------------------------------------------------*/
 /// returns the current optimal value of the global multiplier lambda
 /** lambda is the master-side non-negative dual multiplier paired with the
  * model-value equation of the lower model (
  * stationarity (i): lambda + r - omega = 1), shared across every hard
  * component (cf. PolyhedralFunctionBlock::set_lambda). In the primal form
  * it is 1 plus the multiplier of the level row, if any, that the rows of
  * each component share with the proximal term, less the multiplier r of
  * the global lower bound row [see get_r()], and in pure level, in both
  * forms, the multiplier eta of the level row less r [see
  * uses_pure_level_aggregation()]. Meaningful only after the MP is solved. */

 [[nodiscard]] double get_lambda( void ) const {
  if( ! IsPrimal )
   return( Var_lambda.get_value() );
  if( uses_pure_level_aggregation() )
   return( get_level_multiplier() - get_r() );
  if( ( StblType == kDoublyStabilized ) || ( StblType == kLevel ) )
   return( 1.0 + get_level_multiplier() - get_r() );
  return( 1.0 - get_r() );
  }

/*--------------------------------------------------------------------------*/
 /// tells whether lambda is fixed to 1 in the dual MP
 /** In the dual MP lambda is fixed to 1 when some easy component is not
  * scaled by it [see use_easy_size_variables() and use_easy_mirrors()].
  * Then lambda + r - omega = 0 gives omega = 1 + r under #kLevel, and
  * lambda + r - omega = 1 gives omega = r under #kDoublyStabilized: the
  * level f_lev only shifts the objective by - f_lev omega, and the MP is
  * the proximal one, under #kLevel with the t of set_t() and the step
  * scale t omega [see get_step_scale()], whose solution does not depend on
  * f_lev and which no level at or above the global lower bound LB makes
  * empty: r is free with a finite LB [see set_global_LB()], and with
  * f_lev < LB the term r ( LB - f_lev ) makes the dual unbounded, i.e.,
  * the MP empty. The aggregate of get_z_vector()
  * is then divided by a mass of at least 1 under #kLevel. Always false in
  * the primal MP; meaningful after the abstract Variable of the MP have
  * been generated. */

 [[nodiscard]] bool is_lambda_fixed( void ) const
  { return( ( ! IsPrimal ) && Var_lambda.is_fixed() ); }

/*--------------------------------------------------------------------------*/
 /// returns the physical gamma multiplier of the k-th hard component
 /** The PFB stores gamma in the same locally-scaled units as its internal
  * normalization row. Multiplying it by get_v_scale() maps it back to the
  * physical mass where sum_i theta_i + gamma = lambda. In the primal MP
  * it is the rest lambda - sum_i theta_i (the multiplier of the level row
  * less r in pure level) where v^k is at its bound, and 0 where the bound
  * is not set or not active, as complementary slackness has it. */

 [[nodiscard]] double get_gamma( int k ) const;

/*--------------------------------------------------------------------------*/
 /// returns the mass of the rows of the k-th hard component
 /** The sum of the multipliers of the diagonal rows of the k-th hard
  * component and of gamma^k [see get_gamma()], which is lambda [see
  * get_lambda()], or the multiplier of the level row less r in pure level,
  * up to the errors of the multipliers: z*[k], the part of the component
  * in the stationarity of the master [see get_aggregated_subgradient() and
  * get_aggregated_alpha()], is divided by it, as it has to be to be a
  * convex combination of its rows and of its lower bound, i.e., a
  * linearization below the function, also where lambda is small and the
  * errors are not; the aggregate row that replaces rows of a full bundle is
  * divided by the mass of the diagonal rows alone [see
  * get_aggregate_combination()]. 0 if \p k is out of range. Meaningful only
  * after the MP is solved. */

 [[nodiscard]] double get_component_mass( int k ) const;

/*--------------------------------------------------------------------------*/
 /// returns the current optimal value of r
 /** r is the dual multiplier of the global LB row: a variable of the dual
  * MP, the dual value of the left-hand side of the value row in the primal
  * one [see set_global_LB()]. Meaningful only after the MP is solved. */

 [[nodiscard]] double get_r( void ) const;

/*--------------------------------------------------------------------------*/
 /// returns the mass the aggregate of the dual master is divided by
 /** The rows of each component share the mass lambda, the global lower
  * bound row, which is the horizontal linearization at LB, takes r, and
  * lambda + r = 1 + omega, the level row making it larger than one: the
  * aggregate subgradient z* and the aggregated linearization error Sigma*
  * that get_z_vector() and get_aggregated_alpha() give are those of all
  * these rows, divided by lambda + r so that they are a convex combination,
  * hence a certificate on the maximum of the function and the global lower
  * bound. In the pure level form the mass is that of the level row [see
  * uses_pure_level_aggregation()]. Meaningful only after the MP is solved and
  * only in the dual MP form. */

 [[nodiscard]] double aggregate_mass( void ) const {
  if( uses_pure_level_aggregation() )
   return( get_level_multiplier() );
  // in the primal form lambda + r is 1 plus the multiplier of the level
  // row, if any [see get_lambda()], here without the roundings of the sum
  if( IsPrimal )
   return( ( ( StblType == kDoublyStabilized ) || ( StblType == kLevel ) )
           ? 1.0 + get_level_multiplier() : 1.0 );
  return( get_lambda() + ( Var_r.is_fixed() ? 0.0 : get_r() ) );
  }

/*--------------------------------------------------------------------------*/
 /// returns the step scale, the t of the proximal master with the same d*
 /** By the KKT conditions of the quadratic master problems the step d* is
  * that of the proximal master with the parameter
  * \f[
  *   \tilde{t} = t \, \mu \; ,
  * \f]
  * with \f$ \mu \f$ the mass of all the rows [see aggregate_mass()],
  * i.e., \f$ \tilde{t} = t \f$ under #kProximal and
  * \f$ \tilde{t} = t ( 1 + \eta^* ) \f$ under #kDoublyStabilized, while
  * in pure level, whose master has no t, \f$ \tilde{t} = \mu = \eta^*
  * \f$, \f$ \eta^* \f$ the multiplier of the level row [see
  * uses_pure_level_aggregation()]: \f$ d^* = - \tilde{t} z^* \f$, z* the
  * normalized aggregate of get_z_vector(), and
  * \f[
  *   - v^* = \Sigma^* + \tilde{t} \| z^* \|_2^2 \; , \quad
  *   \Delta^* = \Sigma^* + D^*_{\tilde{t}}( z^* ) \; ,
  * \f]
  * with \f$ \Sigma^* \f$ of get_aggregated_alpha() and \f$ D^* \f$ of
  * get_conjugate_stabilization(), are those of that proximal master. It
  * is t under #kTrustRegion and #kNone. The same value in both forms;
  * meaningful only after the MP is solved. */

 [[nodiscard]] double get_step_scale( void ) const {
  if( uses_pure_level_aggregation() )
   return( is_lambda_fixed() ? t_stab * get_level_multiplier()
                             : get_level_multiplier() );
  if( ( StblType == kTrustRegion ) || ( StblType == kNone ) )
   return( t_stab );
  return( t_stab * aggregate_mass() );
  }

/*--------------------------------------------------------------------------*/
 /// returns the current optimal value of omega
 /** omega is the dual multiplier of the level/X row. Fixed to 0 under
  * #kProximal. Meaningful only after the MP is solved. */

 [[nodiscard]] double get_omega( void ) const
  { return( Var_omega.get_value() ); }

/*--------------------------------------------------------------------------*/
 /// returns the current optimal value of z_j
 /** z_j is the j-th coordinate of the aggregated subgradient z*. \p j
  * must lie in [0, NumVars). Meaningful only after the MP is solved. */

 [[nodiscard]] double get_z( int j ) const {
  return( Var_z_idx[ j ]->get_value() / z_scale() );
  }

/*--------------------------------------------------------------------------*/
 /// update the proximal stabilization parameter t
 /** Sets the proximal stabilization parameter t used in the quadratic /
  * linear term of the MP Objective. The new value is stored in #t_stab, and
  * the Objective is updated at once in both the primal and the dual MP.
  *
  * With #kTrustRegion t is instead the radius of the trust region
  * \f$ \| x - \bar{x} \|_\infty \leq t \f$, which is part of the box and
  * is updated at once. In the primal MP t may be Inf< double >(), which
  * removes the stabilization: the master is then the cutting-plane one,
  * which the primal MP of #kNone is whatever t is, t being only stored.
  *
  * \note this method only updates the proximal coefficient: issuing the
  *       call at every change of t, and re-solving the MP after it, is up
  *       to the caller. */

 void set_t( double t );

/*--------------------------------------------------------------------------*/
 /// returns the current value of the proximal stabilization parameter t
 /** Returns the proximal stabilization parameter t currently used in the
  * quadratic / linear term of the MP Objective. Needed by the caller to
  * convert the master-side step d* = -t * z* back to a t-independent
  * displacement when applying a different t. */

 [[nodiscard]] double get_t() const { return( t_stab ); }

/*--------------------------------------------------------------------------*/
 /// returns the stabilization of the MP [see stabilization_type]

 [[nodiscard]] stabilization_type get_stabilization( void ) const
  { return( StblType ); }

/*--------------------------------------------------------------------------*/
 /// returns true if the MP is in its primal form, false if in the dual one

 [[nodiscard]] bool is_primal( void ) const { return( IsPrimal ); }

/*--------------------------------------------------------------------------*/
 /// returns the current level f_lev (level and doubly stabilization only)

 [[nodiscard]] double get_level( void ) const { return( f_lev ); }

/*--------------------------------------------------------------------------*/
 /// returns the global lower bound [see set_global_LB()], -INF if none
 [[nodiscard]] double get_global_LB( void ) const {
  return( std::isfinite( f_global_LB_xbar ) ? f_global_LB_xbar - f_C
                                            : - Inf< double >() );
  }

/*--------------------------------------------------------------------------*/
 /// returns the diagonal of the quadratic 0-th component, empty if none
 /** Returns the diagonal \f$ \rho \f$ of the quadratic 0-th component
  * \f$ \frac{1}{2} \sum_j \rho_j x_j^2 \f$ of the primal MP [see
  * set_zeroth_quadratic()], which is empty if there is no such component. */

 [[nodiscard]] const std::vector< double > & get_zeroth_quadratic( void )
  const { return( f_rho ); }

/*--------------------------------------------------------------------------*/
 /// returns the bit-wise scaling of the hard components
 /** Returns the scaling of the PolyhedralFunctionBlock of the hard
  * components: bit 0 for the local rows, bit 1 for the global epigraph
  * [see configure()]; 0 means that no component is scaled. */

 [[nodiscard]] int get_hard_cmp_scaling( void ) const
  { return( HardCmpScaling ); }

/*--------------------------------------------------------------------------*/
 /// gives the box of coordinate j of the primal MP
 /** Writes in \p lhs and \p rhs the box of coordinate \p j of the primal
  * MP, i.e., [ L , U ] intersected with the trust region under
  * #kTrustRegion, in the frame of the Variable [see set_v2_form()]: the
  * displacement d_j in the translated form, x_j in the raw one. An infinite
  * side is - / + Inf< double >(). */

 void get_primal_box( Index j , double & lhs , double & rhs ) const
  { primal_box( j , lhs , rhs ); }

/*--------------------------------------------------------------------------*/
 /// update the linear coefficient vector b of the primal Objective
 /** Sets the linear coefficient on every d_i of the primal MP Objective
  * to the value \p b[i] (i.e. the "b" of the paper's primal MP b * d + sum_k
  * v^k + (1/(2t)) || d ||^2_2). \p b must have size #NumVars. The call is a
  * no-op under the dual MP. The primal Objective is updated at once. */

 void set_b( const std::vector< double > & b );

/*--------------------------------------------------------------------------*/
 /// set the lower bound LB^k of the k-th hard component
 /** Sets the constraint v^k >= LB^k of the primal MP (or, equivalently,
  * the linear coefficient on gamma^k of the dual one). \p k must lie in [0,
  * NoHardCmps). LB^k = -INF turns the bound off. */

 void set_LB( int k , double LB );

/*--------------------------------------------------------------------------*/
 /// install (\p on == true) or remove a fictitious model LB v^k >= 0
 /** Installs (\p on == true) or removes (\p on == false) a *fictitious*
  * lower bound  v^k >= 0  on the model value of the k-th hard component.
  *
  * It is meant for the transient state in which the set of cuts B^k of
  * component k is empty: an empty PolyhedralFunction models F_k as the max
  * over an empty set of affine pieces, i.e. the improper constant -infinity,
  * so the master would be primal-unbounded / dual-infeasible. The fictitious
  * v^k >= 0 makes the empty component "disappear": v^k is held at 0 and
  * gamma^k becomes a free, zero-cost multiplier that absorbs the per-PFB
  * simplex mass lambda.
  *
  * The bound is expressed directly in the d-space / linearization-error
  * frame (no F_k(x_bar) translation, unlike a genuine native bound passed
  * to set_LB), because the model value v^k already lives in that frame.
  * The caller must remove it (\p on == false) as soon as the component
  * gets a real cut, restoring the gamma^k-fixed "no bound" state. \p k
  * must lie in [0, NoHardCmps).
  *
  * It is not needed when a finite global lower bound has been set [see
  * set_global_LB()]: the master is then bounded with the empty components
  * left free (in the dual, lambda = 0 and r = 1 satisfy their rows). */

 void set_fictitious_LB( int k , bool on );

/*--------------------------------------------------------------------------*/
 /// update the level stabilization parameter f_lev
 /** Sets the level target f_lev used by the #kLevel / #kDoublyStabilized
  * stabilization schemes. In the dual MP the value enters the objective as
  * the term - omega ( f_lev + C ) of the omega multiplier [see set_C()],
  * with the opposite sign when the function is convex, a non-finite f_lev
  * fixing omega to 0; in the primal MP it is the right-hand side of the
  * level row. It is a no-op when #StblType == #kProximal (omega is fixed to
  * 0 in that case).
  *
  * \note choosing f_lev consistently with a level-management strategy is
  *       up to the caller. */

 void set_f_lev( double f );

/*--------------------------------------------------------------------------*/
 /// route easy-subtree Modification to both their owner and the master tree
 /** A LagBFunction or BendersBFunction keeps ownership of its inner Block
  * while MasterProblemBlock is temporarily registered as that inner Block's
  * father. Consequently, Modification issued in the inner subtree reach this
  * method instead of the owning Function Block's add_Modification().
  *
  * This override restores the logical two-way dispatch: each Modification from
  * an easy-component subtree is first passed to the father the inner Block
  * had when it was registered, i.e., the Function Block, allowing it to
  * update its caches and issue the corresponding Function Modification, or
  * the MasterProblemBlock of another Solver that had registered the inner
  * Block before, which does the same; the original Modification is then
  * passed to Block::add_Modification() with \p chnl so the master Solver and
  * master ancestors receive it normally.
  *
  * The owner notification deliberately uses its default channel. The owner and
  * MasterProblemBlock belong to different Block-tree branches while
  * configured, so a nonzero channel valid on the master branch is not
  * necessarily valid on the owner's original branch. An already-formed
  * homogeneous GroupModification is preserved; a group spanning different easy
  * owners or mixing easy and non-easy origins is recursively split only for
  * owner notification. The original group remains unchanged on the master
  * branch. */

 void add_Modification( sp_Mod mod , ChnlName chnl = 0 ) override;

/*--------------------------------------------------------------------------*/
 /// the kinds of Modification read by anyone listening to the Block
 /** Besides what Block::concerned() says, what is read by the father each
  * easy inner Block and the host had when they were registered, since
  * their Modification are passed there too [see add_Modification()]: an
  * inner Block that asks its father whether to issue a Modification must
  * also hear about the Solver of its original branch. The fathers are
  * asked only until all the kinds are read, since what the other ones read
  * then changes nothing of which Modification are issued [see
  * Modification::is_of_concern()], while each of them walks up its tree and
  * this is called for each Modification of the master problem. Hence, the
  * bits that are not kinds [see Modification::eVariableOp] are those of the
  * fathers that have been asked only: they are not to be read here [see
  * variable_ops_taken_whole()]. */

 [[nodiscard]] Modification::ModConcern concerned( void ) const override {
  auto c = Block::concerned();
  for( auto * owner : EasyCmps_Father ) {
   if( ( c & Modification::eModAnything ) == Modification::eModAnything )
    return( c );
   if( owner )
    c |= owner->concerned();
   }
  if( f_host_father )
   c |= f_host_father->concerned();
  return( c );
  }

/*--------------------------------------------------------------------------*/
 /// true if all those listening to the Block take a VariableGroupMod whole
 /** As concerned(), it asks also the father each easy inner Block and the
  * host had when they were registered, since the Modification go there too
  * [see Block::variable_ops_taken_whole()]. */

 [[nodiscard]] bool variable_ops_taken_whole( void ) const override {
  if( ! Block::variable_ops_taken_whole() )
   return( false );
  for( auto * owner : EasyCmps_Father )
   if( owner && ( ! owner->variable_ops_taken_whole() ) )
    return( false );
  return( ( ! f_host_father ) || f_host_father->variable_ops_taken_whole() );
  }

/*--------------------------------------------------------------------------*/
 /// load a MasterProblemBlock out of an istream
 /** Required by the abstract interface of Block, but currently not
  * implemented (a MasterProblemBlock is always built programmatically by its
  * caller): always throws an std::logic_error. */

 void load( std::istream & input , char frmt = 0 ) override {
  throw( std::logic_error(
       "MasterProblemBlock::load not implemented yet" ) );
  }

/** @} ---------------------------------------------------------------------*/
/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

/*--------------------------------------------------------------------------*/
/*--------------------------- PROTECTED METHODS ----------------------------*/
/*--------------------------------------------------------------------------*/
 /// how many components there are, and the position of the k-th in its kind
 /** The components are numbered all together, the easy and the hard ones in
  * the order they have been given to configure(); the position of the k-th
  * one is among the easy ones, or among the hard ones, according to what it
  * is. */

 [[nodiscard]] Index num_components( void ) const {
  return( IsEasyCmp.empty() ? HardCmps.size() : IsEasyCmp.size() );
  }

 [[nodiscard]] bool is_easy_component( Index k ) const {
  return( ( k < IsEasyCmp.size() ) && IsEasyCmp[ k ] );
  }

 [[nodiscard]] Index component_position( Index k ) const {
  return( IsEasyCmp.empty() ? k
                            : std::count( IsEasyCmp.begin() ,
                                          IsEasyCmp.begin() + k ,
                                          bool( IsEasyCmp[ k ] ) ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the value of the i-th Lagrangian term of the k-th easy component
 /** Computed at the values of the ColVariable that are in the master [see
  * easy_var()], whatever is in those of the inner Block. */

 [[nodiscard]] double easy_term_value( Index k , Index i ) const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the value at x_bar + d of the k-th component, easy, with its solution
 /** \p k is the index among all the components, and \p d has the frame of
  * get_d_vector(): the value is that of the solution u^k of the inner Block
  * that the MP has found at d*, that of get_FiBLambda( k ), with x_bar + d
  * in the Lagrangian term. As u^k is feasible, it is below the component at
  * x_bar + d in the units of the master, the linearization of the component
  * at x_bar + d*, and the value of the latter at d = d*. */

 [[nodiscard]] double easy_value( int k , const std::vector< double > & d )
  const;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the Block that is in the master for the k-th easy component
 /** Its sized copy if it has one [see EasyMirror], else its inner Block. */

 [[nodiscard]] Block * easy_block( Index k ) const {
  return( ( k < EasyMirror.size() ) && EasyMirror[ k ] ? EasyMirror[ k ]
                                                       : EasyCmps_SB[ k ] );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the ColVariable that is in the master for \p u of the k-th component
 /** The copy of \p u if the k-th easy component has a copy in the master
  * [see EasyMirror] and \p u has a copy there, else \p u itself. */

 [[nodiscard]] ColVariable * easy_var( Index k , ColVariable * u ) const {
  if( ( k < EasyMirror.size() ) && EasyMirror[ k ] )
   if( auto c = EasyMirror[ k ]->mirror_of( u ) )
    return( c );
  return( u );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the coefficient in the coupling rows of \p u with \p a in the term
 /** The coefficients of the Lagrangian terms already are times the
  * constraints weight of the Block of the Variable [see
  * Block::get_constraints_weight( const Block * )], by which the Solver of
  * the master multiplies in turn those of the rows of the master: \p a is
  * divided by it, unless it is 0 and so is the term. \p u is the Variable
  * in the master of the \p k-th easy component [see easy_var()]: its weight
  * is the product up to the Block of the component, that comprised, rather
  * than up to the master, which is not the father of the inner Block if the
  * master problem of another Solver has registered it after this one. */

 [[nodiscard]] double easy_row_coeff( Index k , const ColVariable * u ,
				      double a ) const {
  const Block * top = easy_block( k );
  const double w = u->get_Block()->get_constraints_weight( top ) *
		   top->get_constraints_weight();
  return( w == 0 ? 0 : a / w );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// puts in the master a sized copy of the k-th easy inner Block
 /** Builds the copy of the k-th easy inner Block, sizes it by lambda, and
  * puts it in the master in place of the inner Block [see EasyMirror];
  * returns false, with the master as it was, if the copy is not faithful or
  * cannot be sized. */

 bool mirror_easy( Index k );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// puts back the k-th easy inner Block in the master, in place of its copy
 /** Called when the copy cannot follow a Modification of the inner Block
  * [see AbstractBlock::mirror_forward_Modification()]: the inner Block is
  * put in the master, the terms the master has on the ColVariable of the
  * copy are zeroed and written again on those of the inner Block, the
  * copy is left in the master with its rows relaxed and its Objective
  * zeroed, lambda is fixed to 1, and the master is reloaded as a whole. */

 void mirror_fallback( Index k );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// writes in the copies the Modification of the inner Blocks they copy
 /** Returns what of \p mod remains for the Solver of the master, i.e.,
  * \p mod without the Modification issued by an easy inner Block that has
  * a copy in the master [see EasyMirror], which are written in the copy
  * instead, the changes of the copy issuing their own Modification on
  * channel \p chnl; nullptr if nothing remains, as when a group that has
  * both kinds has had the others sent on one by one. */

 sp_Mod forward_to_mirrors( const sp_Mod & mod , ChnlName chnl );

/*--------------------------------------------------------------------------*/
/*---------------------------- PROTECTED FIELDS  ---------------------------*/
/*--------------------------------------------------------------------------*/

 // - - - - - - - - -  algorithmic / structural parameters - - - - - - - - - -

 bool IsPrimal;     ///< whether the MP is in its primal or dual form
 bool IsConvex;     ///< whether the C05Function is convex (true) or concave

 stabilization_type StblType;
                          ///< type of stabilization, see #stabilization_type

 int MaxBSize;      ///< maximum number of items kept per set B^k

 int MaxSGLen;      ///< maximum length of a subgradient (currently == NumVars)

 int NumVars;       ///< number of optimization variables in the Primal MP

 int NoTotCmps;     ///< total number of components in the sum-function

 int NoEasyCmps;    ///< number of "easy" components

 int NoHardCmps;    ///< number of "hard" components
                    ///< ( == NoTotCmps - NoEasyCmps)

 int DoEasy;        ///< bit-wise flag controlling the easy-component handling

 std::vector< bool > IsEasyCmp;
                              ///< IsEasyCmp[k] == true iff component k is easy

 std::vector< LagBFunction * > EasyCmps;  ///< the "easy" components

 std::vector< std::vector< Index > > EasyLocal2Global;
                    ///< map local index of easy components into MP global ones

 /// the scalar product of a cut g of hard component k with a vector x of
 /// the master space: g may be dense (NumVars entries) or local to the
 /// support of k [see configure()], i.e., \f$ \sum_{j \in S_k} g_j x_j \f$
 [[nodiscard]] double hard_dot( int k , const std::vector< double > & g ,
                                const std::vector< double > & x ) const;

 /// make a cut g of hard component k local to its support, if it is dense
 /// and the support is not full, checking that it is 0 out of it; \p who
 /// names the caller in the exceptions
 void gather_cut( int k , std::vector< double > & g , const char * who )
  const;

 /// gl = the NumVars-vector g on the support of k, which must not be full;
 /// false if g is not 0 out of it
 bool gather_dense( int k , const std::vector< double > & g ,
                    std::vector< double > & gl ) const;

 /// moves the stored constants of the rows of hard component k as the
 /// stored coefficients of row i on the variables vars change by delta[ i ]
 /// [see get_stored_constant()]; nothing moves in the iterate form
 void shift_support_constants( int k ,
                               const std::vector< Index > & vars ,
                           const std::vector< std::vector< double > > & delta ,
                               ModParam issueMod );

 /// the global index of the i-th variable of hard component k
 [[nodiscard]] Index hard_glob( int k , Index i ) const {
  return( HardLocal2Global.empty() ? i : HardLocal2Global[ k ][ i ] );
  }

 /// the number of variables hard component k depends on
 [[nodiscard]] Index hard_size( int k ) const {
  return( HardLocal2Global.empty() ? Index( NumVars )
                                   : Index( HardLocal2Global[ k ].size() ) );
  }

 std::vector< std::vector< Index > > HardLocal2Global;
                    ///< the support S_k of each hard component, i.e., the
                    /// global index of each of its local variables in
                    /// increasing order; empty if all supports are full
                    /// [see configure()]

 // - - - - - - - - -  pointers to the per-component sub-Blocks - - - - - - - -

 std::vector< Block * > EasyCmps_Father;
 ///< the fathers that the entries of EasyCmps_SB had when registered: the
 ///< Function Block that owns each, or the MasterProblemBlock of another
 ///< Solver that had registered it before; add_Modification() passes them
 ///< the Modification of the inner Block, clear() gives it back to them

 std::vector< Block * > EasyCmps_SB;
 ///< sub-Blocks of the "easy" components; these are non-owning registrations
 ///< and remain owned by the Function Block of the component

 std::vector< bool > EasyGivenLambda;
 ///< EasyGivenLambda[ k ] == true iff the inner Block EasyCmps_SB[ k ] has
 ///< taken lambda of this master as its size Variable [see
 ///< Block::set_size_variable()], hence writes this master's column in its
 ///< rows and cannot be used by the master of another Solver

 std::vector< ColVariable * > EasySizeVars;
 ///< borrowed size variables owned by easy inner Blocks in the dual MP
 ///< [see Block::get_size_variable()], each linked to Var_lambda; the
 ///< inner Blocks given Var_lambda itself are not here [see configure()]

 std::vector< Block * > HardCmps;  ///< sub-Blocks of the "hard" components

 std::vector< AbstractBlock * > EasyMirror;
 ///< the sized copy of each easy inner Block that has one, else nullptr
 /**< An easy inner Block that neither owns a size Variable nor takes one
  * is copied [see AbstractBlock::mirror()], and the copy, sized by lambda
  * [see AbstractBlock::set_size_variable()], is in the master in its place:
  * the inner Block keeps the master as father, its Modification are written
  * in the copy [see add_Modification()], and the solutions of the copy are
  * written back into it [see MasterProblemBlockSolution]. A Modification that
  * the copy cannot follow puts the inner Block back in the master in place
  * of the copy, unscaled [see mirror_fallback()]. The copies are allocated
  * here, and released as the Block of the hard components are [see
  * v_stale_hard]. */

 std::vector< Block * > v_stale_hard;
 ///< the Block allocated here of the incarnations gone by
 /**< The Block of the hard components, and the copies of the easy ones
  * [see EasyMirror], are allocated by the master itself
  * [see CreatePrimalMP() and CreateDualMP()], so it is the master that has
  * to release them; they cannot be released when the master is cleared,
  * though, because a Solver registered on the master keeps the Variable of
  * the rows it has loaded and reads them again when it reloads the problem,
  * so that freeing them any earlier is a read of freed memory (which only
  * some allocators turn into a crash). They therefore leave v_Block when the
  * master is cleared, wait here while the master is built again, and are
  * deleted by the destructor, after which nothing can reach them. */

 bool f_use_easy_size = true;
 ///< true if the easy components are scaled by a size Variable when they
 ///< can be [see use_easy_size_variables()]

 bool f_use_easy_mirror = false;
 ///< true if an easy component may be scaled through a copy of its inner
 ///< Block [see use_easy_mirrors()]

 /// metadata of one absorbed BendersBFunction row in the primal MP
 /** When absorb_BBF_into_primal_MP() processes the i-th mapping row of a
  * BendersBFunction it (i) relaxes the original RowConstraint C_i in the
  * inner Block and (ii) re-installs an equivalent FRowConstraint
  *
  *     g_i( y ) - A_i . d  [<=, =, >=]  ( A_i . x_bar + b_i )
  *
  * on *this*, where A_i = bbf->get_A()[ i ], b_i = bbf->get_b()[ i ] and
  * the d on the master side stands for the step variables Var_d (the
  * BBF active variables x are split as x = x_bar + d). EasyBBFRow stores
  * the bookkeeping needed by set_x_bar() to refresh the absorbed
  * RowConstraint's right-hand side(s) whenever the stability centre
  * changes. */

 struct EasyBBFRow {
  FRowConstraint * cns;                ///< absorbed RowConstraint on *this*
  std::vector< double > A_row;         ///< i-th row of bbf->get_A()
  double b_i;                          ///< i-th entry of bbf->get_b()
  char side;                           ///< BendersBFunction::ConstraintSide
  double orig_lhs;                     ///< C_i->get_lhs() at absorption time
  double orig_rhs;                     ///< C_i->get_rhs() at absorption time
  };

 std::vector< EasyBBFRow > EasyBBFRows;

 std::vector< std::vector< FRowConstraint > > EasyLBFCns;
                                   ///< generated rows indexed by original
                                   ///< component k and row

 // - - - - - - - - - - coordinate MP entities (primal form) - - - - - - - - -

 /* Coordinate objects live in lists so insertions keep their addresses
  * stable; the parallel *_idx vectors are non-owning O(1) indexed views.
  * Reallocating a view moves only pointers, never the objects themselves. */

 std::list< ColVariable > Var_d;
                                ///< d in translated primal form, absolute x
                                ///< in raw primal form (free, size NumVars)

 std::vector< ColVariable * > Var_d_idx;
                                ///< indexed, non-owning view of Var_d

 std::list< BoxConstraint > Bounds_d;
                                ///< per-coordinate primal box on x (raw form)
                                ///< or on d (translated form)

 std::vector< BoxConstraint * > Bounds_d_idx;
                                ///< indexed, non-owning view of Bounds_d

 std::vector< ColVariable > Var_v_hard;
                                ///< the epigraph variables v^k
                                ///< per hard component

 std::vector< BoxConstraint > Bounds_v_hard;
                                ///< per-hard-component LB^k: v^k >= LB^k
                                ///< (rhs = +INF by default)

 FRowConstraint LevelCns;                ///< primal value row
                                         ///< LB <= b*d + sum_k v^k <= f_lev
                                         ///< (kLevel / kDoublyStabilized only)

 std::vector< int > level_d_idx;
                                ///< positions of d_j in the LinearFunction of
                                ///< LevelCns (new d terms may follow the
                                ///< existing v^k)

 // - - - - - - - - - - - coordinate MP entities (dual form) - - - - - - - - -

 ColVariable Var_lambda;
                                   ///< global non-negative dual multiplier
                                   ///< of the model-value equation of the
                                   ///< lower model. The *same* Var_lambda
                                   ///< enters with coefficient +1 the
                                   ///< simplex (= normalization) row of
                                   ///< every hard-component PFB sub-Block
                                   ///< (cf. PolyhedralFunctionBlock::set_-
                                   ///< lambda) and with coefficient +1 the
                                   ///< master-side NormalizationCns
                                   ///< (lambda + r - omega = 1).

 std::list< ColVariable > Var_s_plus;
                                   ///< non-negative slack multipliers s^+
                                   ///< paired with the lower side of the
                                   ///< box  L - x_bar <= d  (cf.
                                   ///<
                                   ///< / (48)). One entry per coordinate
                                   ///< (size NumVars); coordinates without
                                   ///< a finite L are kept fixed to 0,
                                   ///< i.e. the corresponding slack does
                                   ///< not really exist.

 std::vector< ColVariable * > Var_s_plus_idx;
                                   ///< indexed, non-owning view of Var_s_plus

 std::list< ColVariable > Var_s_minus;
                                   ///< non-negative slack multipliers s^-
                                   ///< paired with the upper side of the
                                   ///< box  d <= U - x_bar  (cf.
                                   ///<
                                   ///< / (48)). One entry per coordinate
                                   ///< (size NumVars); coordinates without
                                   ///< a finite U are kept fixed to 0.

 std::vector< ColVariable * > Var_s_minus_idx;
                                   ///< indexed, non-owning view of Var_s_minus

 ColVariable Var_r;                ///< dual multiplier of the global LB row

 ColVariable Var_omega;            ///< dual multiplier of the level / X row

 std::list< ColVariable > Var_z;
                                   ///< auxiliary dual variables z (one per
                                   ///< coordinate of the original sum-function
                                   ///< variable space; size NumVars)

 std::vector< ColVariable * > Var_z_idx;
                                   ///< indexed, non-owning view of Var_z

 FRowConstraint NormalizationCns;
                                   ///< global normalization row
                                   ///< sum_k lambda_k + r - omega = NoHardCmps
                                   ///< (one +1 lambda_k coefficient per hard
                                   ///< component, see Var_lambdas)

 std::vector< FRowConstraint > EasySizeCns;
 ///< master-owned rows tau_k - lambda = 0, one per entry of EasySizeVars

 std::list< FRowConstraint > CouplingCns;
                                   ///< dynamic coupling rows z_j = b_j
                                   ///< (j = 0 .. NumVars-1); populated by each
                                   ///< hard-cmp sub-Block via PolyhedralFunc-
                                   ///< tionBlock::set_conjugate_constraint

 // - - - - - - - - - - - - - - -  stabilization parameters  - - - - - - - -

 double t_stab;     ///< current value of the proximal parameter t

 /// the diagonal of the quadratic "0-th" component, empty if there is none
 std::vector< double > f_rho;

 /// which coordinates of the primal MP are integer, empty if none is
 std::vector< bool > f_integer;

 bool f_has_integer = false;  ///< true if any entry of f_integer is

 double f_kappa = Inf< double >();  ///< radius of the local branching

 std::list< FRowConstraint > LBranchCns;     ///< the local branching
                                             ///< constraint, if any
 std::list< FRowConstraint > RevLBranchCns;  ///< the reverse ones

 std::vector< double > f_lbranch_x_bar;  ///< the centre LBranchCns is
                                         ///< written for

 std::vector< LinearRow > f_lc_A;  ///< the rows of the linear constraints
 std::vector< double > f_lc_l;     ///< their lower sides
 std::vector< double > f_lc_u;     ///< and their upper ones

 std::list< FRowConstraint > LinCns;  ///< the linear constraints in the
                                      ///< primal MP, one per row of f_lc_A

 Block * f_host = nullptr;         ///< the hosted Block, if any [see
                                   ///< set_hosted_Block()]
 Block * f_host_father = nullptr;  ///< the father f_host had when hosted,
                                   ///< to which add_Modification() passes
                                   ///< its Modification
 std::vector< ColVariable * > f_host_x;  ///< the coordinates in f_host

 std::list< FRowConstraint > HostCns;  ///< the rows x_j - d_j = x_bar_j,
                                       ///< one per coordinate, if any

 std::unordered_set< Block * > f_host_obj;  ///< { f_host }, or empty, the
                                            ///< Block whose Objective the
                                            ///< Solver of the MP ignores

 std::vector< Block * > f_host_ignored;  ///< the sub-Block of f_host that
                                         ///< have been added to
                                         ///< f_ignored_blocks

 std::list< ColVariable > Var_mu_plus;   ///< the multipliers of the left-hand
                                         ///< sides of the linear constraints
                                         ///< in the dual MP, one per row

 std::list< ColVariable > Var_mu_minus;  ///< and those of the right-hand ones

 double f_C = 0.0;  ///< additive shift used to express LB_xbar = LB + C
                    ///< and Lvl_xbar = Lvl + C, with C = -f^0( x_bar )
                    ///< - sum_H f^{k,H}( x_bar ); refreshed by set_C() at
                    ///< every stability-centre move

 double f_global_LB_xbar = - Inf< Function::FunctionValue >();
                    ///< translated global lower bound LB + f_C last
                    ///< installed by set_global_LB(); -INF means "no
                    ///< global LB". Read by set_fictitious_LB() to place
                    ///< the fictitious per-component bound strictly below
                    ///< the aggregate one

 std::vector< double > f_L;
                    ///< per-coordinate lower bound L on x for the box
                    ///< constraint L - x_bar <= d <= U - x_bar; a
                    ///< non-finite L_t means "no lower bound on
                    ///< coordinate t", in which case s^+_t stays fixed
                    ///< to 0 (= the slack does not really exist)

 std::vector< double > f_U;
                    ///< per-coordinate upper bound U on x; mirrors f_L
                    ///< with s^-_t playing the role of s^+_t

 std::vector< double > f_x_bar;
                    ///< snapshot of the latest stability centre passed
                    ///< to set_x_bar(), used by set_box() and the box
                    ///< refresh logic to compute (L - x_bar) and
                    ///< (U - x_bar) without re-asking the caller

 std::vector< double > f_linear_part;
                    ///< gradient b of the linear 0-th component installed
                    ///< in the dual coupling rows by set_linear_part()

 std::vector< double > f_F_at_x_bar;
                    ///< per-hard-component cache of  F_k( x_bar ) ; sized
                    ///< NoHardCmps in configure(), refreshed by the caller
                    ///< via set_F_at_x_bar() at every stability-centre
                    ///< change. Used (or will be used) to derive Sigma in
                    ///< linearization-error form without forcing the
                    ///< caller to pre-promote each cut's alpha

 double f_xref_tol = 0.0;
                    ///< "lazy reference" tolerance (see set_xref_tol). 0 =
                    ///< x_ref tracks x_bar at every move of it (plain
                    ///< displacement, strict no-op); > 0 defers the per-cut
                    ///< g . ( x_bar - x_ref ) shift to the lin-z and re-aligns
                    ///< x_ref only when || x_bar - x_ref ||_inf exceeds it

 std::vector< double > f_x_ref;
                    ///< the lazy storage reference: the diagonal cut constants
                    ///< bake g . x_ref ( not g . x_bar ); the residual
                    ///< g . ( x_bar - x_ref ) rides in the Var_z lin-z. Equal
                    ///< to f_x_bar whenever f_xref_tol == 0

 // the reference vector against which the diagonal cut constants are baked:
 // x_ref under an active lazy reference ( f_xref_tol > 0, sized ), x_bar
 // otherwise. At f_xref_tol == 0 this is x_bar, so every cut-baking site
 // ( add_cut / modify_cut / modify_alpha / get_raw_aggregated_alpha )
 // reduces to the plain displacement frame
 const std::vector< double > & cut_ref() const {
  return( ( ( f_xref_tol > 0.0 ) &&
            ( f_x_ref.size() == f_x_bar.size() ) ) ? f_x_ref : f_x_bar );
  }

 // the point the displacement form is written at: cut_ref() in the dual
 // master, where the box, the linear constraints and the easy components
 // follow the cuts, x_bar in the primal one
 const std::vector< double > & dual_anchor() const {
  return( IsPrimal ? f_x_bar : cut_ref() );
  }

 // the coefficient in the Objective of the h-th Variable of EasyObjVars in
 // the displacement form, i.e., \f$ \sum_j a_j \bar{x}_j \f$ over the pairs
 // ( j , a_j ) of EasyObjCoeffs[ h ], at dual_anchor() for \f$ \bar{x} \f$
 double easy_obj_coeff( std::size_t h ) const {
  const auto & xa = dual_anchor();
  double coeff = 0.0;
  for( const auto & [ j , a ] : EasyObjCoeffs[ h ] )
   if( j < xa.size() )
    coeff += xa[ j ] * a;
  return( coeff );
  }

 std::vector< double > f_LB_raw;
                    ///< per-hard-component cache of the raw native lower
                    ///< bound LB^k installed via set_LB(); -INFshift means
                    ///< "no bound" (gamma^k stays fixed to 0). MPB feeds
                    ///< the dual master gamma * LB^k contribution in
                    ///< linearization-error form ( LB^k - F_k( x_bar ) )
                    ///< and refreshes it on every set_reference() so the
                    ///< caller does not have to re-call set_LB

 double f_lev;      ///< current value of the level f_lev (level / doubly only)

 bool f_fix_curv = false;  ///< fixed quadratic term
                           ///< [see set_fixed_curvature()]

 /// whether Var_z holds z' = sqrt( t ) z [see set_fixed_curvature()]
 [[nodiscard]] bool z_scaled( void ) const {
  return( f_fix_curv && ( ! IsPrimal ) && ( StblType == kProximal ) );
  }

 /// the factor between Var_z and z, i.e., sqrt( t ) or 1
 [[nodiscard]] double z_scale( void ) const {
  return( z_scaled() ? std::sqrt( t_stab ) : 1.0 );
  }

 int f_v2_form = 0; ///< master storage frame: 0 = translated/displacement
                    ///< (default, production; cuts in the lin-error frame,
                    ///< x_bar baked into the constants, 0 linear z term),
                    ///< 1 = raw/iterate form. The primal variable is absolute
                    ///< x; in the dual MP x_bar is in the explicit +x_bar^T R
                    ///< z term and cut constants are function-value-relative.
                    ///< See set_v2_form

 int HardCmpScaling = 0;
                    ///< bit-wise PFB scaling for hard components:
                    ///< bit 0 = local rows, bit 1 = global epigraph

 std::vector< int > d_obj_idx;
                    ///< per-coordinate positions of d_j in the primal root
                    ///< DQuadFunction; new coordinates may be appended
                    ///< after non-coordinate terms, hence a single base is
                    ///< not enough

 std::vector< int > z_obj_idx;
                    ///< per-coordinate positions of z_j in the dual root
                    ///< DQuadFunction

 int r_obj_idx;     ///< index of the r multiplier in the DQuadFunction
                    ///< triples; carries the (+ r * LB) global lower
                    ///< bound contribution, refreshed by set_global_LB

 int omega_obj_idx; ///< index of omega in the DQuadFunction triples, or -1
                    ///< if omega does not contribute to the master Objective
                    ///< (i.e. under #kProximal)

 std::vector< int > s_plus_obj_idx;
                    ///< per-coordinate positions of s^+_j in the dual root
                    ///< DQuadFunction; carries +sgn*(L_j - x_bar_j)

 std::vector< int > s_minus_obj_idx;
                    ///< per-coordinate positions of s^-_j in the dual root
                    ///< DQuadFunction; carries -sgn*(U_j - x_bar_j)

 std::vector< int > easy_obj_idx;
                    ///< per easy variable in EasyObjVars, the position of its
                    ///< displacement-form objective correction in the root
                    ///< DQuadFunction

 int level_model_obj_idx = -1;
                    ///< first v^k term in the primal one-shot level probe
                    ///< objective

 int level_model_obj_num = 0;
                    ///< number of consecutive v^k terms starting at
                    ///< level_model_obj_idx; later coordinate terms can follow

 bool f_dual_level_probe_active = false;
                    ///< true while pure-level dual form is temporarily solved
                    ///< as a proximal seed before switching to eta/omega level

 char f_abs_rep = 0;
                    ///< built-stage bits for MPB's abstract representation

 std::vector< ColVariable * > EasyObjVars;
                    ///< unique easy inner variables receiving x_bar * g(u)

 std::vector< std::vector< std::pair< Index , double > > > EasyObjCoeffs;
                    ///< per easy variable, the (global j, g coefficient)
                    ///< contributions determining its objective coefficient

/*--------------------------------------------------------------------------*/
/*--------------------- PRIVATE PART OF THE CLASS --------------------------*/
/*--------------------------------------------------------------------------*/

 private:

/*--------------------------------------------------------------------------*/
/*---------------------------- PRIVATE METHODS -----------------------------*/
/*--------------------------------------------------------------------------*/

 void generate_primal_abstract_variables();
                    ///< materialize the primal master variables and wire
                    ///< the hard-component PolyhedralFunctionBlock ones

 void generate_primal_abstract_constraints();
                    ///< materialize the primal box, level row and PFB rows

 void generate_primal_objective();
                    ///< materialize the primal master objective and PFB
                    ///< objective pieces

 void generate_dual_abstract_variables();
                    ///< materialize the dual master variables and wire
                    ///< the hard-component PolyhedralFunctionBlock ones

 void generate_dual_abstract_constraints();
                    ///< materialize the dual normalization/coupling rows and
                    ///< the hard-component PFB rows

 void generate_dual_objective();
                    ///< materialize the dual master objective and PFB
                    ///< objective pieces

 void append_coordinate_state( int n , ModParam issueMod );
                    ///< append the MP-owned objects and numeric caches for n
                    ///< coordinates; objective, coupling rows and PFB columns
                    ///< are deliberately left to the coordinating caller

 void append_coupling_rows( int first , int n , ModParam issueMod );
                    ///< append the dual coupling rows of coordinates
                    ///< [first, first + n), including base and easy terms;
                    ///< hard-component theta terms are added by the PFBs

 void append_primal_level_coordinates( int first , int n , ModParam issueMod );
                    ///< append d_j terms to the primal level row and record
                    ///< their possibly non-contiguous LinearFunction positions

 void append_coordinate_objective( int first , int n , ModParam issueMod );
                    ///< append the root-objective terms of coordinates
                    ///< [first, first + n); the coordinate state must
                    ///< already exist, while coupling rows and PFB columns
                    ///< are external

 [[nodiscard]] std::pair< double , double > primal_objective_term(
                                                            Index j ) const;
                    ///< the linear and quadratic coefficient that the j-th
                    ///< coordinate has in the primal Objective given the
                    ///< current t, x_bar, linear part, quadratic 0-th
                    ///< component and binary coordinates

 void refresh_primal_objective( ModParam issueMod = eModBlck );
                    ///< writes the coefficients of all the coordinates in
                    ///< the primal Objective, in one Modification, if any
                    ///< has changed: called by whatever changes the data of
                    ///< primal_objective_term(), so that the Objective is
                    ///< always up to date

 void refresh_primal_level_linear_part();
                    ///< refresh the b coefficients in the primal level row
                    ///< without changing its v^k terms

 void refresh_primal_level_linear_part( Range range );
                    ///< refresh a range of b coefficients in the primal
                    ///< level row

 void refresh_primal_level_linear_part( const Subset & subset );
                    ///< refresh a subset of b coefficients in the primal
                    ///< level row

 [[nodiscard]] bool is_binary( Index j ) const;
                    ///< whether coordinate j is integer with box [ 0 , 1 ],
                    ///< whose proximal term is then linear, x_j^2 = x_j

 void local_branching_row( FRowConstraint & row , bool reverse );
                    ///< write in row Delta( x , x_bar ) <= kappa, or
                    ///< >= kappa + 1 if reverse [see set_local_branching()]

 void refresh_local_branching( ModParam issueMod , bool building = false );
                    ///< make the local branching constraint agree with
                    ///< kappa, the binary coordinates and the centre;
                    ///< building tells that the abstract constraints are
                    ///< being generated

 void linear_constraint_sides( Index i , double & lhs , double & rhs ) const;
                    ///< the sides of the i-th linear constraint in the
                    ///< frame of the Variable [see set_linear_constraints()]

 FRealObjective * objective_for_rebuild( void );
                    ///< the Objective of the master, made the first time:
                    ///< a rebuild gives it a new Function, so that it is
                    ///< never lost and whoever holds it holds it still

 void build_linear_constraints( ModParam issueMod );
                    ///< replace the rows of LinCns with the current
                    ///< linear constraints

 void refresh_linear_constraint_sides( ModParam issueMod );
                    ///< make the sides of the linear constraints follow
                    ///< the centre: those of LinCns in the primal MP, the
                    ///< objective coefficients of their multipliers in the
                    ///< dual one

 void build_host_constraints( ModParam issueMod );
                    ///< replace the rows of HostCns with those binding
                    ///< f_host_x to the Variable of the MP

 void refresh_host_sides( ModParam issueMod );
                    ///< make the sides of HostCns follow the centre

 void unhost_Block( void );
                    ///< give f_host back to its father, and drop what
                    ///< hosting it has added [see set_hosted_Block()]

 void send_exclusions( void );
                    ///< tell the Solver of the MP what it has to ignore

 void add_dual_linear_constraints( ModParam issueMod );
                    ///< give the dual MP the multipliers of the linear
                    ///< constraints, once its representation is complete

 void remove_dual_linear_constraints( ModParam issueMod );
                    ///< take the multipliers of the linear constraints out
                    ///< of the dual MP, as f_lc_A says they are

 void refresh_easy_BBF_sides( ModParam issueMod );
                    ///< make the sides of the absorbed BendersBFunction
                    ///< rows follow the centre (displacement form only)

 void align_reference( void );
                    ///< re-align the lazy reference of the dual MP to x_bar
                    ///< if there is a linear part [see set_xref_tol()]

 bool has_linear_part( void ) const {
  return( std::any_of( f_linear_part.begin() , f_linear_part.end() ,
                       []( double bj ) { return( bj != 0.0 ); } ) );
  }
                    ///< true if the linear part b is not 0

 void primal_box( Index j , double & lhs , double & rhs ) const;

 std::vector< double > primal_rows_aggregate( void ) const;
                    ///< the aggregate of the rows in the primal MP, raw

 /// the global lower bound in the frame of the stability centre
 /** The value of the global lower bound row minus the value of the model at
  * x_bar, i.e., LB - F( x_bar ), whose opposite is the linearization error
  * of the row; 0 if there is no global lower bound. */

 [[nodiscard]] double global_LB_displacement( void ) const;

 /// the change of the quadratic 0-th component from x_bar to x_bar + d
 /** It is rho x_bar . d + ( rho / 2 ) || d ||^2 [see
  * set_zeroth_quadratic()], 0 if there is no such component. */

 [[nodiscard]] double zeroth_quadratic_change( const std::vector< double > &
                                               d ) const;
                    ///< the box of coordinate j of the primal MP: [ L , U ]
                    ///< intersected with the trust region, in the frame of
                    ///< the Variable

 bool trust_region_side( Index j , bool lower ) const;
                    ///< true if the lower (upper) side of the box of
                    ///< coordinate j is the one of the trust region, i.e.,
                    ///< under #kTrustRegion with a finite t, and not
                    ///< farther than the side of [ L , U ]; a tie goes to
                    ///< the trust region, so that z* is not underestimated

 bool has_trust_region( void ) const {
  return( ( StblType == kTrustRegion ) || ( StblType == kNone ) );
  }
 ///< true if the master is the one of #kTrustRegion, as
 ///< that of #kNone is with an infinite t

 void refresh_box_coordinate( Index j , DQuadFunction * dqf ,
                              ModParam issueMod = eModBlck );
                    ///< synchronize one cached box coordinate with the
                    ///< generated primal/dual abstract representation
                    /**< The Modification are issued with the given
                     * parameter, so that a caller refreshing many
                     * coordinates can have them all travel in one channel
                     * and reach a Solver as one group. */

 void refresh_box( Range rng , DQuadFunction * dqf ,
                   ModParam issueMod = eModBlck );
                    ///< refresh_box_coordinate() for the coordinates in
                    ///< rng, with the coefficients of the box slacks that
                    ///< change written by one Modification
                    /**< In the dual MP the coefficients of the slacks of
                     * the box that change are written by one
                     * DQuadFunction::modify_terms(), and only
                     * the fixings of the slacks, which change only when a
                     * side turns finite or infinite, one at a time; in the
                     * primal MP the sides of the rows of the box are set one
                     * at a time. All is issued with the given parameter. */

 double refreshed_constant( int k , const std::vector< double > & Ai ,
                            double raw , bool is_vert ) const;
                    ///< get_stored_constant() of the row Ai as it is
                    ///< stored (with the sign of the dual MP), computed
                    ///< with a compensated scalar product and sum
                    ///< [see set_alpha_refresh()]

 static PolyhedralFunctionBlock *
 pfb_at( const std::vector< Block * > & HardCmps , int k , const char * fn );

 int local_of( int k , int slot ) const {
  return( ( slot >= 0 ) && ( slot < int( slot_owner.size() ) ) &&
	       ( slot_owner[ slot ] == k )
	     ? slot_local[ slot ]
	     : -1 );
  }
 ///< the local row of the cut of HardCmps[ k ] in \p slot
 ///< (in range), -1 if the slot holds no cut of k

 /// records in cut_index[ k ] that \p slot holds \p row, as it is stored
 /** Nothing is done if cut_index[ k ] is not there, as find_identical_cut()
  * then builds it from the rows. */

 void cut_index_add( int k , int slot , const std::vector< double > & row ,
		     bool is_vert ) const;

 /// makes find_identical_cut() build cut_index again from the rows

 void cut_index_drop( void ) const { cut_index.clear(); }

 /// the hash of cut_index: the hash of a row is already a hash

 struct RowHashHash
 {
  std::size_t operator()( std::size_t x ) const { return( x ); }
  };

/*--------------------------------------------------------------------------*/
/*---------------------------- PRIVATE FIELDS ------------------------------*/
/*--------------------------------------------------------------------------*/

 /// hard component owning each slot
 /** slot_owner has size MaxBSize: slot_owner[ s ] is the index k of the
  * hard component whose cut occupies slot s, or -1 if the slot is empty; a
  * slot has at most one occupant across all the components. */
 std::vector< int > slot_owner;

 /// local row of the cut occupying each slot
 /** slot_local[ s ] is the index of the row of the cut occupying slot s in
  * the PolyhedralFunction of HardCmps[ slot_owner[ s ] ], or -1 if the slot
  * is empty. PolyhedralFunction rows shift on delete_row(); this map absorbs
  * the shift so that the slot, the persistent name of a cut, stays intact
  * across remove_cut() calls. */
 std::vector< int > slot_local;

 /// raw constant of the cut occupying each slot
 /** f_raw_alpha[ s ] is the constant last given to add_cut(), modify_cut()
  * or modify_alpha() for the cut occupying slot s, NaN if there is none; it
  * is what the stored constant is recomputed from [see
  * set_alpha_refresh()]. */
 std::vector< double > f_raw_alpha;

 int f_alpha_refresh = 0;
                    ///< every how many moves of the reference the stored
                    ///< constants are recomputed [see set_alpha_refresh()]

 int f_ref_moves = 0;
                    ///< moves of the reference since the last recomputation

 /// slot of each row of the PolyhedralFunction of HardCmps[ k ]
 /** local_to_slot[ k ][ i ] is the slot of the cut stored in row i of the
  * PolyhedralFunction of HardCmps[ k ], or -1 if that row has no slot; it
  * is the inverse of slot_local, and lets remove_cut() renumber only the
  * rows of the component that follow the deleted one. */
 std::vector< std::vector< int > > local_to_slot;

 /// the slots of the cuts of each hard component by the hash of their row
 /** cut_index[ k ] maps the hash of a row of the PolyhedralFunction of
  * HardCmps[ k ], as it is stored, by a hash_combine() of its values
  * (+0 for -0) from seed 1 for a vertical row and 0 for a diagonal one,
  * to the slots that
  * were given that row. A slot may since have been emptied or given another
  * row: find_identical_cut() compares the row of each slot it finds, so
  * cut_index[ k ] need only have the current row of every slot. It is
  * built by find_identical_cut() when cut_index has not one table per hard
  * component, or when cut_index_n[ k ] exceeds twice the rows by more than
  * a constant, the stale slots being then too many; it is not kept for a
  * component with fewer rows than a threshold, whose rows find_identical_cut()
  * compares one by one. */
 mutable std::vector< std::unordered_map< std::size_t , std::vector< int > ,
					  RowHashHash > > cut_index;

 /// the slots recorded in cut_index[ k ], Inf if it is not built
 mutable std::vector< std::size_t > cut_index_n;

 /// set of sub-Blocks the inner Solver must ignore; populated by
 /// configure() (and/or by the two-argument register_Solver() overload)
 /// and forwarded to the inner Solver via BlockSolverConfig::apply()'s
 /// second argument when register_Solver() is called (or already if a
 /// Solver is registered). Stored as eagerly-expandable set of typed
 /// Block * (the descendants are added by Solver::set_excluded_blocks
 /// itself); see Solver.h.
 std::unordered_set< Block * > f_ignored_blocks;

/*--------------------------------------------------------------------------*/

 SMSpp_insert_in_factory_h;

/*--------------------------------------------------------------------------*/

 };  // end( class MasterProblemBlock )

/*--------------------------------------------------------------------------*/
/*---------------------- CLASS MasterProblemMod ----------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe physical modifications specific to MasterProblemBlock
/** MasterProblemMod describes changes in the physical representation of a
 * MasterProblemBlock. In the SMS++ terminology this is a physical
 * Modification: it is issued after the MasterProblemBlock state has already
 * changed, and therefore it does not concern the Block again
 * (concerns_Block() remains false, as in the base Modification class).
 *
 * The affected physical data are the MPB-level ingredients of the master
 * problem, such as the stability centre, the stabilization parameters and the
 * MPB-owned coefficients / bounds. Modifications of the registered
 * PolyhedralFunctionBlock sub-Blocks are not duplicated here: those sub-Blocks
 * issue their own PolyhedralFunctionMod objects. */

class MasterProblemMod : public Modification
{

/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- PUBLIC TYPES --------------------------------*/

 /// type of physical change in the MasterProblemBlock
 /** This enum follows the convention of C05FunctionMod,
  * PolyhedralFunctionMod and LagBFunctionMod: the actual field is stored as
  * an int so that derived classes may extend the set of supported
  * modifications if more detailed payloads are needed later. */

 enum master_problem_mod_type {
  ReferenceChanged ,       ///< the complete cached reference has changed
  TChanged ,               ///< the proximal stabilization parameter t changed
  LevelChanged ,           ///< the level stabilization value changed
  BoxLowerChanged ,        ///< the lower side of the variable box changed
  BoxUpperChanged ,        ///< the upper side of the variable box changed
  LinearPartChanged ,      ///< the MPB-owned linear part b changed
  LowerBoundChanged ,      ///< a component or global lower bound changed
  MasterProblemModLastParam
  ///< first value available to derived classes
  };

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: takes the affected MasterProblemBlock and the change type

 explicit MasterProblemMod( MasterProblemBlock * block , int type )
  : Modification() , f_Block( block ) , f_type( type ) {}

/*------------------------------ DESTRUCTOR --------------------------------*/

 ~MasterProblemMod() override = default;  ///< destructor: does nothing

/*---------------------------- ACCESSORS -----------------------------------*/
 /// returns the Block this Modification was originated from

 [[nodiscard]] Block * get_Block( void ) const override { return( f_Block ); }

 /// accessor to the type of physical change

 [[nodiscard]] int type( void ) const { return( f_type ); }

/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/

 void print( std::ostream & output ) const override {
  output << "MasterProblemMod on MasterProblemBlock [" << f_Block
         << "]: type = " << f_type << std::endl;
  }

/*-------------------------- PROTECTED FIELDS ------------------------------*/

 MasterProblemBlock * f_Block;  ///< affected MasterProblemBlock

 int f_type;                    ///< type of physical change

/*--------------------------------------------------------------------------*/

 };  // end( class MasterProblemMod )

/*--------------------------------------------------------------------------*/
/*-------------------- CLASS MasterProblemParamMod -------------------------*/
/*--------------------------------------------------------------------------*/
/// physical Modification carrying a new scalar master parameter value
/** MasterProblemParamMod specializes MasterProblemMod for the inexpensive
 * scalar payloads associated with MasterProblemMod::TChanged and
 * MasterProblemMod::LevelChanged. Storing the value that was current when
 * the Modification was issued preserves that information even if the same
 * parameter changes again before an asynchronous Solver processes it. */

class MasterProblemParamMod : public MasterProblemMod
{

 public:

 /// constructor: takes the affected Block, parameter type and new value

 MasterProblemParamMod( MasterProblemBlock * block , int type ,
                        double new_value )
  : MasterProblemMod( block , type ) , f_new_value( new_value ) {
  if( type != TChanged && type != LevelChanged )
   throw( std::invalid_argument(
    "MasterProblemParamMod: only TChanged and LevelChanged are supported" ) );
  }

 ~MasterProblemParamMod() override = default;  ///< destructor: does nothing

 /// returns the parameter value installed when the Modification was issued

 [[nodiscard]] double new_value( void ) const { return( f_new_value ); }

 protected:

 /// print the MasterProblemParamMod

 void print( std::ostream & output ) const override {
  output << "MasterProblemParamMod on MasterProblemBlock [" << f_Block
         << "]: type = " << f_type << ", new value = " << f_new_value
         << std::endl;
  }

 double f_new_value;  ///< value installed by the corresponding setter

 };  // end( class MasterProblemParamMod )

/*--------------------------------------------------------------------------*/
/*-------------------- CLASS MasterProblemRngdMod --------------------------*/
/*--------------------------------------------------------------------------*/
/// physical master Modification localized to a contiguous range
/** Besides the affected range, MasterProblemRngdMod owns the new values that
 * were installed when the Modification was issued. Its type identifies the
 * affected master datum: lower bounds, upper bounds, or (when partial linear
 * updates are added) linear-part coefficients. Values are snapshots, not
 * deltas. */

class MasterProblemRngdMod : public MasterProblemMod
{

 public:

 using Range = Block::Range;
 using Values = std::vector< double >;

 /// constructor: takes ownership of the new values

 MasterProblemRngdMod( MasterProblemBlock * block , int type , Range range ,
                       Values && new_values )
  : MasterProblemMod( block , type ) , f_range( range ) ,
    f_new_values( std::move( new_values ) ) {
  if( f_range.second < f_range.first )
   throw( std::invalid_argument(
    "MasterProblemRngdMod: invalid range" ) );
  const auto size = f_range.second - f_range.first;
  if( f_new_values.size() != size )
   throw( std::invalid_argument(
    "MasterProblemRngdMod: values and range sizes do not match" ) );
  }

 ~MasterProblemRngdMod() override = default;

 /// returns the affected left-closed, right-open range

 [[nodiscard]] const Range & range( void ) const { return( f_range ); }

 /// returns the new values aligned with range()

 [[nodiscard]] const Values & new_values( void ) const
  { return( f_new_values ); }

 protected:

 void print( std::ostream & output ) const override {
  output << "MasterProblemRngdMod on MasterProblemBlock [" << f_Block
         << "]: type = " << f_type << ", range = [ " << f_range.first
         << " , " << f_range.second << " ), values = "
         << f_new_values.size() << std::endl;
  }

 Range f_range;       ///< affected coordinates at issue time

 Values f_new_values; ///< new values aligned with f_range

 };  // end( class MasterProblemRngdMod )

/*--------------------------------------------------------------------------*/
/*-------------------- CLASS MasterProblemSbstMod --------------------------*/
/*--------------------------------------------------------------------------*/
/// physical master Modification localized to an arbitrary subset
/** MasterProblemSbstMod is the subset counterpart of
 * MasterProblemRngdMod. It owns a strictly increasing subset and one vector
 * of new values positionally aligned with that subset. If the incoming subset
 * is not ordered, the constructor sorts it and reorders the values in exactly
 * the same way. */

class MasterProblemSbstMod : public MasterProblemMod
{

 public:

 using Index = Block::Index;
 using Subset = Block::Subset;
 using Values = std::vector< double >;

 /// constructor: takes ownership of the subset and new values

 MasterProblemSbstMod( MasterProblemBlock * block , int type ,
                       Subset && subset , Values && new_values ,
                       bool ordered = false )
  : MasterProblemMod( block , type ) , f_subset( std::move( subset ) ) ,
    f_new_values( std::move( new_values ) ) {
  if( f_new_values.size() != f_subset.size() )
   throw( std::invalid_argument(
    "MasterProblemSbstMod: values and subset sizes do not match" ) );

  if( ( ! ordered ) && f_subset.size() > 1 ) {
   std::vector< std::size_t > order( f_subset.size() );
   std::iota( order.begin() , order.end() , std::size_t( 0 ) );
   std::sort( order.begin() , order.end() ,
              [ this ]( auto i , auto j )
              { return( f_subset[ i ] < f_subset[ j ] ); } );

   Subset sorted_subset( f_subset.size() );
   Values sorted_values( f_new_values.size() );
   for( std::size_t i = 0 ; i < order.size() ; ++i ) {
    sorted_subset[ i ] = f_subset[ order[ i ] ];
    sorted_values[ i ] = f_new_values[ order[ i ] ];
    }
   f_subset = std::move( sorted_subset );
   f_new_values = std::move( sorted_values );
   }

  for( std::size_t i = 1 ; i < f_subset.size() ; ++i )
   if( f_subset[ i - 1 ] >= f_subset[ i ] )
    throw( std::invalid_argument(
     "MasterProblemSbstMod: unordered or repeated subset" ) );
  }

 ~MasterProblemSbstMod() override = default;

 /// returns the strictly increasing affected subset

 [[nodiscard]] const Subset & subset( void ) const { return( f_subset ); }

 /// returns the new values aligned with subset()

 [[nodiscard]] const Values & new_values( void ) const
  { return( f_new_values ); }


 protected:
 void print( std::ostream & output ) const override {
  output << "MasterProblemSbstMod on MasterProblemBlock [" << f_Block
         << "]: type = " << f_type << ", subset size = "
         << f_subset.size() << ", values = "
         << f_new_values.size() << std::endl;
  }

 Subset f_subset;     ///< affected coordinates at issue time

 Values f_new_values; ///< new values aligned with f_subset

 };  // end( class MasterProblemSbstMod )

/*--------------------------------------------------------------------------*/
/*--------------- CLASS MasterProblemLowerBoundMod -------------------------*/
/*--------------------------------------------------------------------------*/
/// physical Modification carrying a new master lower-bound value
/** The target is either one hard component or the aggregate global lower
 * bound. Both identifiers and values are small enough to preserve each
 * individual change for an asynchronously processing Solver. */

class MasterProblemLowerBoundMod : public MasterProblemMod
{

 public:

 /// sentinel identifying the aggregate global lower bound

 static constexpr int GlobalLowerBound = -1;

 /// constructor: component index (or GlobalLowerBound) and new value

 MasterProblemLowerBoundMod( MasterProblemBlock * block , int component ,
                             double new_value )
  : MasterProblemMod( block , LowerBoundChanged ) ,
    f_component( component ) , f_new_value( new_value ) {
  if( component < GlobalLowerBound )
   throw( std::invalid_argument(
    "MasterProblemLowerBoundMod: invalid lower-bound target" ) );
  }

 ~MasterProblemLowerBoundMod() override = default;

 /// returns the hard-component index, or GlobalLowerBound

 [[nodiscard]] int component( void ) const { return( f_component ); }

 /// returns true when this Modification concerns the global lower bound

 [[nodiscard]] bool is_global( void ) const
  { return( f_component == GlobalLowerBound ); }

 /// returns the lower-bound value installed by the setter

 [[nodiscard]] double new_value( void ) const { return( f_new_value ); }

 protected:

 void print( std::ostream & output ) const override {
  output << "MasterProblemLowerBoundMod on MasterProblemBlock [" << f_Block
         << "]: target = " << f_component
         << " (-1 = global), new value = " << f_new_value << std::endl;
  }

 int f_component;       ///< hard-component index, or GlobalLowerBound

 double f_new_value;    ///< value installed by the corresponding setter

 };  // end( class MasterProblemLowerBoundMod )

/*--------------------------------------------------------------------------*/
/*----------------- CLASS MasterProblemSensitivitySolver -------------------*/
/*--------------------------------------------------------------------------*/
/// the trait of a Solver that knows how the master changes with t
/** Trait, i.e., a further base class, of the :Solver of a MasterProblemBlock
 * that after compute() can give the solution of the master as a function of
 * the t of MasterProblemBlock::set_t() [see MasterProblemBlock::Sensitivity].
 *
 * A Solver may have it or not, and whoever needs the information checks it
 * with a dynamic_cast: if the Solver does not have it, or there is none,
 * what is left is MasterProblemBlock::sensitivity_analysis(), with the same
 * interface, that gives less. */

class MasterProblemSensitivitySolver
{
 public:

 virtual ~MasterProblemSensitivitySolver() = default;

 /// the solution of the last compute() as a function of t
 /** Fills \p S with the parts \p what, a sum of
  * MasterProblemBlock::Sensitivity::part, of the solution as a function of
  * t; whatever \p S had is lost. Only what is asked for needs be computed,
  * and asking again about the same compute() should cost no more than what
  * has not been computed yet.
  *
  * MasterProblemBlock::Sensitivity::what says which parts are there at the
  * end. If there is no solution there are none, otherwise there must be at
  * least those that MasterProblemBlock::sensitivity_analysis() gives, which
  * is what a Solver has to call when it can do no better.
  *
  * To be called when the solution of the last compute() has been written in
  * the MasterProblemBlock with get_var_solution() (and get_dual_solution(),
  * if there is a dual one), before anything in the latter is changed. */

 virtual void sensitivity_analysis( MasterProblemBlock::Sensitivity & S ,
            int what = MasterProblemBlock::Sensitivity::kAll ) = 0;

 };  // end( class MasterProblemSensitivitySolver )

/*--------------------------------------------------------------------------*/
/*------------------ CLASS MasterProblemModelValueSolver -------------------*/
/*--------------------------------------------------------------------------*/
/// the trait of a Solver that knows the value of the model at its solution
/** Trait, i.e., a further base class, of the :Solver of a MasterProblemBlock
 * that after compute() can give the value of the model of each component at
 * the point d* it has found, computed out of the linearizations rather than
 * taken from the solution of the master, for less than what
 * MasterProblemBlock::get_model_values() takes, which is the product of all
 * the linearizations by d*.
 *
 * A Solver may have it or not, and whoever needs the information checks it
 * with a dynamic_cast: if the Solver does not have it, or there is none,
 * what is left is MasterProblemBlock::get_model_values(). */

class MasterProblemModelValueSolver
{
 public:

 virtual ~MasterProblemModelValueSolver() = default;

 /// the value of the model of each component at the d* of the last compute()
 /** Writes in \p v what MasterProblemBlock::get_model_values( v ) does, save
  * for the rounding, and also by calling it if the Solver does not have the
  * values. If there is no solution \p v is empty at the end.
  *
  * To be called when the solution of the last compute() has been written in
  * the MasterProblemBlock with get_var_solution() (and get_dual_solution(),
  * if there is a dual one), before anything in the latter is changed. */

 virtual void get_model_values( std::vector< double > & v ) = 0;

 };  // end( class MasterProblemModelValueSolver )

/*--------------------------------------------------------------------------*/
/*------------------- CLASS MasterProblemBlockSolution ---------------------*/
/*--------------------------------------------------------------------------*/
/// a Solution of a MasterProblemBlock, or some parts of it
/** The Solution that MasterProblemBlock::get_Solution() returns: see there
 * for what it may hold, and how it is told. It has
 *
 * - the values of the ColVariable and/or the dual values of the
 *   RowConstraint of the master itself, and of the PolyhedralFunctionBlock
 *   of the hard components chosen;
 *
 * - the Solution of the inner Block of each easy component chosen.
 *
 * An easy component may be in the master through a copy of its inner Block
 * [see MasterProblemBlock::use_easy_mirrors()]: read() brings the solution
 * of the copy into the inner Block, and the Solution, with its
 * Configuration, is always that of the latter.
 *
 * As the results of the MP are read from the values that are in the Block,
 * they are those of the solution that write() has put there, provided that
 * all of it had been saved and that the MP, with its reference, is the same;
 * what comes from the Solver, e.g., its get_lb() and get_ub(), is of its
 * last compute() in any case. */

class MasterProblemBlockSolution : public Solution
{
/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

 using Index = Block::Index;

 /// what may be saved, coded bit-wise
 enum what_type {
  kPrimal = 1 ,      ///< primal solution of the master and hard components
  kDual = 2 ,        ///< dual solution of the master and hard components
  kEasyPrimal = 4 ,  ///< primal solution of the easy components
  kEasyDual = 8 ,    ///< dual solution of the easy components
  kAll = 15 ,        ///< everything
  kEasyUnit = 16     ///< primal of the easy components divided by lambda
  };

/*--------------------------------------------------------------------------*/
 /// constructor: \p what and \p cfg as in MasterProblemBlock::get_Solution()
 /** The Solution keeps a copy of its own of \p cfg. */

 explicit MasterProblemBlockSolution( int what = kAll ,
                                      const Configuration * cfg = nullptr )
  : Solution() , f_what( what ) , f_cfg( cfg ? cfg->clone() : nullptr ) {}

 MasterProblemBlockSolution( const MasterProblemBlockSolution & ) = delete;

 MasterProblemBlockSolution & operator=( const MasterProblemBlockSolution & )
  = delete;

 ~MasterProblemBlockSolution() override;

/*--------------------------------------------------------------------------*/
 /// deserialize the Solution out of what serialize() has written
 /** The Configuration is not in the file: the Solution then has the
  * components it was saved with, and what it saves of the easy ones, also
  * of their copy in the master, is what their Solution holds [see
  * Solution::adapts()]. */

 void deserialize( const netCDF::NcGroup & group ) override;

/*--------------------------------------------------------------------------*/
 /// saves the parts of the solution of the MasterProblemBlock it holds
 /** Which components are saved is decided the first time, and again if the
  * number of components of the MasterProblemBlock has changed, or which of
  * them are easy. */

 void read( const Block * block ) override;

/*--------------------------------------------------------------------------*/
 /// writes all that is saved into the MasterProblemBlock

 void write( Block * block ) override;

/*--------------------------------------------------------------------------*/
 /// writes only what is saved of the \p k-th component, among all of them
 /** Returns false, having written nothing, if nothing is saved of it. Meant
  * for whoever is asked for the components one at a time. */

 bool write( MasterProblemBlock * block , Index k );

/*--------------------------------------------------------------------------*/
 /// gives the MP back the lambda u^k that write() has replaced by u^k
 /** Under kEasyUnit, write() puts u^k in the Variable of the inner Block of
  * an easy component that is in the master itself, sized by lambda [see
  * MasterProblemBlock::use_easy_size_variables()], which the master reads
  * as lambda u^k: this writes there lambda u^k again, with the lambda of
  * the reading, so that the results of the master are those of its
  * solution. Nothing is done for the inner Block that the master has a
  * copy of, nor without kEasyUnit. Meant for a Solver that hands u^k out
  * while it still needs the master, e.g., to an event handler. */

 void write_sized( MasterProblemBlock * block ) const;

/*--------------------------------------------------------------------------*/
 /// serialize the Solution into a netCDF::NcGroup, with the format
 /** - the dimension "MPBS_NumberComponents", the number of components of the
  *   MasterProblemBlock;
  *
  * - the dimension "MPBS_NumberEasyOfAll", how many of them are easy;
  *
  * - the attribute "MPBS_EasyMass", of type netCDF::NcDouble, the lambda by
  *   which the primal solution of the easy components has been divided,
  *   only if it has [see kEasyUnit];
  *
  * - the dimension "MPBS_NumberHard" and the variable "MPBS_Hard", of type
  *   netCDF::NcInt and indexed over it, the indices of the hard components
  *   that are saved; both optional, none being saved if they are not there;
  *
  * - the variables "MPBS_Primal" and "MPBS_PrimalStart", a matrix with rows
  *   of different length [see serialize() in SMSTypedefs.h]: the first row
  *   has the values of the ColVariable of the master, and the others those
  *   of the hard components in "MPBS_Hard"; optional, as the next ones;
  *
  * - the variables "MPBS_Dual" and "MPBS_DualStart", the same for the dual
  *   values of the RowConstraint;
  *
  * - the dimension "MPBS_NumberEasy" and the variable "MPBS_Easy", as above
  *   for the easy components, and for the h-th of them the group
  *   "MPBS_EasySolution_<h>" with its Solution. */

 void serialize( netCDF::NcGroup & group ) const override;

/*--------------------------------------------------------------------------*/

 MasterProblemBlockSolution * scale( double factor ) const override;

 void sum( const Solution * solution , double multiplier ) override;

 /// a copy, which saves the same parts, of the same components, as this
 /** The copy has a Configuration of its own, a clone of that of this, and
  * reads each easy component with the part of it that this uses. */

 MasterProblemBlockSolution * clone( bool empty = false ) const override;

/*--------------------------------------------------------------------------*/
 /// what is saved, coded as in what_type

 [[nodiscard]] int get_what( void ) const { return( f_what ); }

 /// the Solution of the \p k-th component, nullptr if it is hard or not saved

 [[nodiscard]] const Solution * get_easy_Solution( Index k ) const;

/*--------------------------------------------------------------------------*/
/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

 void print( std::ostream & output ) const override;

/*--------------------------------------------------------------------------*/
/*---------------------- PRIVATE PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 private:

 /// whether what choose() has decided is good for \p mpb

 [[nodiscard]] bool fits( const MasterProblemBlock * mpb ) const;

 /// decides which components are saved, and with which Configuration

 void choose( const MasterProblemBlock * mpb );

 /// saves the h-th easy component of v_easy

 void read_easy( const MasterProblemBlock * mpb , std::size_t h );

 /// writes the h-th easy component of v_easy

 void write_easy( MasterProblemBlock * mpb , std::size_t h ) const;

/*--------------------------------------------------------------------------*/

 int f_what;                   ///< what is saved [see what_type]

 double f_mass = 1;
 ///< the lambda of the MP when the easy components were read, by which
 ///< their primal solution has been divided under kEasyUnit, 1 otherwise

 const Configuration * f_cfg;  ///< which components, and how; owned

 Index f_num = 0;              ///< number of components, 0 if not chosen yet

 Index f_num_easy = 0;         ///< number of those that are easy

 std::vector< int > v_hard;    ///< indices of the hard components saved

 std::vector< int > v_easy;    ///< indices of the easy components saved

 std::vector< const Configuration * > v_easy_cfg;
 ///< the Configuration of the Solution of each of v_easy, inside f_cfg;
 ///< empty if the Solution has been deserialized

 std::vector< Solution * > v_easy_sol;
 ///< the Solution of each of v_easy, owned

 std::vector< std::vector< double > > v_primal;
 ///< the values of the ColVariable of the master, then of each of v_hard

 std::vector< std::vector< double > > v_dual;
 ///< the dual values of the RowConstraint of the master and of v_hard

/*--------------------------------------------------------------------------*/

 SMSpp_insert_in_factory_h;

 };  // end( class( MasterProblemBlockSolution ) )

/** @} end( group( MasterProblemBlock_CLASSES ) ) --------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* __MasterProblemBlock */

/*--------------------------------------------------------------------------*/
/*--------------------- End File MasterProblemBlock.h ----------------------*/
/*--------------------------------------------------------------------------*/
