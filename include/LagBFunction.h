/*--------------------------------------------------------------------------*/
/*------------------------- File LagBFunction.h ----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the LagBFunction class, which is derived from both a
 * C05Function and a Block and implements the concept of the Lagrangian
 * function of some Block (the unique sub-Block of LagBFunction when "seen"
 * as a Block) w.r.t. a given set of linear terms.
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Enrico Gorgone \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Antonio Frangioni, Enrico Gorgone, Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __LagBFunction
 #define __LagBFunction
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <limits>

#include <unordered_map>
#include <utility>

#include "Block.h"

#include "C05Function.h"

#include "DQuadFunction.h"

#include "FRealObjective.h"

#include "LinearFunction.h"

#include "Solution.h"

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
 class BlockSolverConfig;  // forward definition of BlockSolverConfig

 class LagBFunctionState;  // forward declaration of LagBFunctionState

 class BoxSolver;          // forward declaration of BoxSolver

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup LagBFunction_CLASSES Classes in LagBFunction.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS LagBFunction -----------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// a Lagrangian Function, which is also a Block
/** The class LagBFunction is a convenience class implementing the "abstract"
 * concept of Lagrangian Relaxation of "any" Block. LagBFunction derives from
 * *both* C05Function and Block.
 *
 * The main ingredients of a LagBFunction are three:
 *
 * 1) A "base" Block B, representing "any" optimization problem
 *
 *      (B)    max { c( x ) : x \in X }
 *
 *    This will be the one, and only, inner Block of LagBFunction (when
 *    "seen" as a Block).
 *
 * 2) A vector of pairs defining the Lagrangian term:
 *    \f$ \langle y , g(x) \rangle =
 *    [ \langle y_i , g_i(x) \rangle ]_{ i \in I } \f$. The vector-valued
 *    function \f$ g(x) = [ g_i( x ) ]_{ i \in I } \f$ is defined in the same
 *    Variable x as B, and it should be thought as [a part of] the
 *    "complicating constraints" of some original problem
 *
 *      \f[ (O) \quad \max \{ c(x) [+ \ldots] : g(x) [+ \ldots] \; [<]=[>] \;
 *          0 \,,\, x \in X [, \ldots] \} \f]
 *
 *    that are relaxed to make it easier. The "[...]" are meant to convey the
 *    fact that (O) may have other groups of variables besides x, but when
 *    the constraints are relaxed in a Lagrangian way the links between the
 *    other groups of variables and x are rescinded, and (B) (with a changed
 *    objective) is one of the independent subproblems which form the
 *    Lagrangian relaxations. Each of them clearly makes a different and
 *    independent Lagrangian function (of y), and here we are focussing on
 *    just an arbitrary one of them. In the comments, the relaxed constraints
 *    will sometimes be also referred to as (RCs). The notation "[<]=[>]"
 *    means that the constraints can (almost) indifferently be equalities or
 *    inequalities, the difference simply yielding (or not) sign constraints
 *    (on either direction) on the Lagrangian multipliers. This also depends
 *    on whether g(x) is the original constraint or is opposite (- g(x)).
 *    LagBFunction assumes that the right choices regarding to the signs are
 *    done by whomever constructed the g(x) it is passed and takes no
 *    responsibility for this. The vector \f$ y = [ y_i ]_{ i \in I } \f$ of
 *    Lagrangian multipliers, real-valued Variable (ColVariable) each one
 *    associated to one of the complicating terms g_i(x), must *not* be of
 *    Variable of the LagBFunction seen as a Block, because they are
 *    conceptually fixed when the Block is solved. The y_i corresponding to
 *    inequality constraints will have an appropriate sign constraint (either
 *    by y_i being is_positive() or is_negative() or by, say, some appropriate
 *    :OneVarConstraint regarding y_i); however, this will be a concern of
 *    the "outer" Block defining them, and therefore is not a concern of the
 *    LagBFunction.
 *
 * 3) A list of pairs of relaxed functions and their Lagrangian multipliers:
 *    \f$ \{ ( y_i , g_i( x ) ) \}_{ i \in \bar{I} } \f$ which handle the
 *    dynamic generation/removal which handle the dynamic relaxation of
 *    constraints.
 *
 * Note that the LagBFunction is not supposed to have any Constraint or
 * Variable in itself, that is, besides "x" and "x in X"  (respectively) that
 * come with (B).
 *
 * With these elements, LagBFunction represents the Lagrangian function
 *
 *   \f[ (L_y) \quad
 *       l( y ) = \max \{ c( x ) + \sum_{ i \in I } y_i g_i( x ) : x \in X \}
 *   \f]
 *
 * The function l(y) is convex in y (concave if (B) is a minimization
 * problem), since it is the pointwise maximum of (possibly, infinitely
 * many) linear functions in y. As such it is continuous in the interior of
 * its domain; however, it typically is non differentiable. Indeed, if x(y)
 * is the (eps-)optimal solution of (L_y), then
 *
 *       h = g( x(  y ) ) = [ g_i( x( y ) ) ]_{ i \in I }
 *
 * is a(n eps-)subgradient of l( y ) at y (supergradient if (B) is a
 * minimization problem and therefore l is concave). Hence, the gradient of l
 * at y is well-defined only if x( y ) is unique, which may easily not happen.
 * This is why in general LagBFunction is a C05Function depending on the
 * variables y; note that the LagBFunction can still easily declare to be
 * smooth [see C05Function::is_continuously_differentiable()] if it knows it
 * to be the case (say, c( x ) is strictly concave).
 *
 * The aim of LagBFunction is to automate the process of turning the block B
 * (given g and y) into the Lagrangian function l( y ), implementing all the
 * nontrivial mechanics about local and global pool of linearizations (=
 * eps-subgradients = eps-optimal solutions to (L_y)), transforming
 * Modification of the block (B) into Modification of the C05Function, and so
 * on. To do this in the most general way, no assumption is made on (B) and g
 * save that:
 *
 * - the Objective c( x ) of (B) is a "simple" function, i.e., it belongs to
 *   following classes:
 *
 *   = FRealObjective whose inside Function is a LinearFunction
 *
 *   = FRealObjective whose inside Function is a DQuadFunction
 *
 * - each g[ i ] is a generic Function (*), but the Function has to be
 *   "simple" function, i.e., belonging to following classes:
 *
 *   = LinearFunction
 *
 * - If (B) has sub-Block, each of them having a nonempty "physical Objective"
 *   must also have an abstract Objective, which must be a :RealObjective,
 *   so that the value() of all the Objective can be summed up to that of
 *   the modified FRealObjective of (B) to compute the cost of each Solution
 *   (this is not really needed for the Lagrangian cost, since this is
 *   supposedly done by the solver, but rather for the original cost of a
 *   solution which is necessary to compute the linearization_constant.
 *   Note that, if intPushCostToOwner == 0 [see] only the "root" (B)
 *   Objective is modified, so that for all the Objective of the sub-Block of
 *   (B) the Lagrangian cost and the original cost are the same); however,
 *   this is not true if intPushCostToOwner == 1.
 *
 * Under these assumptions, LagBFunction can implement the required machinery
 * to use the inner Block (B), with any attached Solver, to implement the
 * C05Function interface for the Lagrangian function l( y ).
 *
 *     SINCE LagBFunction RELIES ON THE Solver ATTACHED TO THE INNER Block TO
 *     COMPUTE ITSELF, THERE MUST BE SUCH A Solver BY THE TIME compute() IS
 *     FIRST CALLED. IF MORE THAN ONE Solver IS ATTACHED TO THE INNER Block,
 *     LagBFunction USES THE ONE SPECIFIED BY THE InnrSlvr PARAMETER (by
 *     default the first of them). REGISTERING OR UN-REGISTERING Solver FROM
 *     THE INNER Block OF THE LagBFunction MUST NEVER CAUSE InnrSlvr TO
 *     BECOME INVALID, OR TO CHANGE IF INFORMATION PRODUCED IN THE LAST
 *     compute() (FUNCTION VALUES, LINEARIZATIONS, ...) IS STILL TO BE
 *     RETRIEVED.
 *     IF InnrSlvr IS SET TO -1, THE LagBFunction HAS NO INNER Solver AT ALL
 *     (WHATEVER Solver ARE ATTACHED TO THE INNER Block) AND compute() THROWS
 *     std::logic_error; THIS IS MEANT FOR A LagBFunction THAT IS NEVER
 *     SUPPOSED TO BE COMPUTED, E.G., BECAUSE ITS INNER Block IS "EASY" AND
 *     IS DIRECTLY HANDLED BY WHOEVER USES THE LagBFunction.
 *
 * It should, however, in principle be possible to change the Solver at every
 * call of compute(), provided this is done "right before the call".
 *
 * The Observer of a LagBFunction will be, say, a FRealObjective or a
 * FRowConstraint belonging to some Block. In turn, a LagBFunction is the
 * Observer of both the (linear) Function g[ i ] defining the Lagrangian
 * term, as well as the inner Block (B) (since the LagBFunction is also a
 * Block, and the father of (B)). This means that a LagBFunction have to
 * handle the Modification which come to it from both ways: the inner Block
 * (B) and the constraints (RCs). Note that these Modification, per se, will
 * *not* be sent to the Oserver of the LagBFunction; rather, they will be
 * "digested" and become (typically, C05)FunctionMod* which describe the
 * impact on the LagBFunction of the corresponding chenges.
 *
 * The current implementation of LagBFunction has the following limitations
 * (implementation decisions) that somewhat further limit the kind of
 * Block that can be used as (B):
 *
 * - THE LAGRANGIAN TERM \f$ c( x ) + \sum_{ i \in I } y_i g_i(x) \f$ FOR
 *   FIXED VALUE OF y_i AND LINEAR c( x ), g_i( x ) BECOMES EITHER A
 *   LinearFunction OR A DQuadFunction (DEPENDING ON WHAT IT WAS ORIGINALLY)
 *   THAT IS WRITTEN IN THE OBJECTIVE OF (B).
 *
 *   The first, obvious consequence is that (B) must necessarily have an
 *   "abstract") Objective that is a FRealObjective whose Function is either
 *   a LinearFunction or a DQuadFunction, as already stated. This also
 *   means that if (B) has a "physical" representation, it must reflect all
 *   changes of its Objective resulting from the Lagrangian term into it.
 *   Some :Block may make assumptions on the form of its Objective (say, a
 *   certain set of Variable is *not* in it) that are satisfied by c(x) but
 *   are no longer so when the Lagrangian term is added; these cannot be used
 *   as (B). However, note that ALL "EXTRA" TERMS IN THE Objective OF (B) WILL
 *   BE ADDED "AFTER" THE ORIGINAL ONES, which may make it possible for a
 *   Block/Solver to ignore them since THE ORIGINAL ONES WILL STILL BE IN
 *   THEIR ORIGINAL POSITION.
 *
 * - If intPushCostToOwner == 0, all the individual terms c'_j x_j of the
 *   Lagrangian cost (for fixed y) are added to / modified into the Objective
 *   of (B), even for those [Col]Variable defined in aub-Block of (B). This is
 *   consistent with the assumption that a Variable in a sub-Block is still
 *   owned by the father Block, but it also means that the same Variable may
 *   end up in more than one Objective; say, that of the sub-Block
 *   defining it as well as that of (B). This should in general be supported,
 *   but there may be :Solver that do not allow such an arrangement. This is
 *   why intPushCostToOwner == 1 is supported (and it is actually the default)
 *   where instead the Objective that is modified is that of the sub-Block
 *   originarily defining x_j (which may be (B)). Note that in the
 *   intPushCostToOwner == 0 case THE Objective OF THE sub-Block IN NEVER
 *   MODIFIED, and therefore it CAN IN PRINCIPLE BE ANY KIND OF Function, NOT
 *   NECESSARILY A LinearFunction OR A DQuadFunction (provided that the Solver
 *   attached to (B) can deal with it).
 *
 * - THE LAGRANGIAN TERM MAY HAVE A DIFFERENT "SHAPE" THAN THE ORIGINAL
 *   LinearFunction c( x ) (i.e., more ColVariable may have a nonzero
 *   coefficient than in happened in c( x )), which means that ColVariable
 *   CAN BE ADDED TO c( x ) THAT WERE NOT ORIGINALLY THERE.
 *
 *   This, as already mentioned, my be a problem for some Block/Solver that
 *   require a specific arrangement. Furthermore, it means that ANY PROCESS
 *   CHANGING THE COEFFICIENTS OF c( x ) "FROM OUTSIDE OF THE LagBFunction"
 *   MAY FIND "UNEXPECTED" ColVariable IN IT; ALSO, A PROCESS MAY DELETE A
 *   ColVariable FROM c( x ) AND "MYSTERIOUSLY SEE IT IMMEDIATELY REINSTATED"
 *   (since that ColVariable has a nonzero coefficient in the Lagrangian
 *   function even if it has not in c( x )). This must not be a problem for
 *   the "outside" process.
 *
 * - THE LagBFunction WILL ONLY *ADD* TERMS TO c(x), BUT NEVER REMOVE THEM.
 *   In particular, it may happen that a coefficient is added to c( x ) for
 *   some variable x_j due to some term g_i(x) having a nonzero coefficient
 *   in x_j, while, say, the original coefficient(s) of x_j in c( x ) was 0,
 *   i.e., x_j was *not* in c( x ). Later, the Lagrangian term(s) g_i(x )
 *   may be changed and x_j may no longer have a nonzero coefficient in the
 *   Lagrangian term for any value of y. YET, x_j IS KEPT IN THE
 *   LinearFunction / DQuadFunction IN THE Objective OF the Block WITH 0
 *   COEFFICIENT(S): no attempt is made to "optimize away" such Variable. The
 *   rationale is that it is hard to distinguish whether or not the 0
 *   coefficient(s) was there in the original c( x ) or x_j was not in c( x ).
 *   While the two things are mathematically equivalent, they may not be so
 *   for a Block / Solver assuming that some Variable *are* in the Objective
 *   even if their coefficient(s) is 0. Optimizing away these Variable would
 *   not allow such a Block/Solver to be used, so it is just not done. In the
 *   odd case where this is not appropriate, the external process changing the
 *   g_i( x ) (which is what may cause this to happen) also has to do the
 *   cleanup of c( x ). Indeed, removing ColVariable from c( x ) is allowed,
 *   with the only provision that if the ColVariable is present in any
 *   Lagrangian term g_i( x ) it will be automatically re-added.
 *
 * - Similarly, A TERM < x_j , a_{ij} > IN g_i( x ) WILL GIVE RISE TO AN
 *   EXPLICIT TERM < y_i , a_{ij} > IN THE (LINEAR) EXPRESSION FOR THE
 *   LAGRANGIAN COST OF x_j EVEN IF a_{ij} == 0; no attempt is done to
 *   optimize away zero coefficients from g_i( x ), in case the entity
 *   producing them relies on their position in the LinearFunction to handle
 *   them.
 *
 * We finish with a LARGELY THEORETICAL, BUT STILL POSSIBLY INTERESTING NOTE.
 * The LagBFunction is both a C05Function and a Block. This is done in order
 * for it to be able to "intercept" any Modification from its sub-Block (B)
 * and properly react to it; however, the current implementation
 *
 *    KNOWINGLY AND INTENTIONALLY VIOLATE SOME OF THE STANDARD ASSUMPTIONS
 *    OF Block, WHICH IMPLIES THAT LagBFunction SHOULD NOT BE DIRECTLY
 *    PASSED TO A GENERAL-PURPOSE Solver AS A STAND-ALONE Block
 *
 * The point is about the Objective of the LagBFunction and that of its
 * sub-Block (B). To properly represent, in an "abstract" form, the
 * mathematical reality of (L_y), these should be arranged as follows:
 *
 * - the Objective of the LagBFunction should be the function
 *
 *       \sum_{ i \in I } y_i g_i( x )
 *
 * - the Objective of (B) should be its original function c( x ).
 *
 * However, this is not how the object is implemented. The point is that
 * LagBFunction has to compute l( y ) using (B) and its Solver; this means
 * that it has to "translate" the Objective of (B) in a form that (B) (and
 * its solver) accepts. For instance, if c() is a linear function, then
 * (B) will typically allow its coefficients to be changed, but *not* it
 * to be transformed into another kind of function. If, say, g() are also
 * linear functions ( g( x ) = Ax ), the LagBFunction will, each time when
 * compute() is called [roughly], compute the Lagrangian costs
 *
 *      c^y = c + yA
 *
 * and change the Objective of (B) accordingly. Note, however, the g( x ) may
 * have constant terms: for instance, it could be an affine function
 * ( g( x ) = Ax + b ) rather than a linear function. In this case, which is
 * actually supported by LagBFunction, the value of the LagBFunction has the
 * form
 *
 *       c x^* + y ( A x^* + b ) = ( c + y A x^* ) + yb = c^y x^* + yb
 *
 * with x^* the optimal solution of the Lagrangian problem. Then, the extra
 * linear term yb will have to be exogenously computed and added to the
 * optimal value c^y x^* directly produced by the Solver of (B).
 *
 * This is not mathematically required; in principle, one could define a
 * BilinearFunction l( x , y ) = c x + y A x, and insist that the objective
 * of (B) be that. This would work, since y are not variables of (B), and
 * therefore are fixed when it is solved. However, it would require (B) and
 * its Solver to specifically cater for this case. The choice has been to
 * rather have LagBFunction to perform the necessary machinery, in order to
 * leave (B) and its solver completely unaware of what is happening.
 *
 * The downside of this choice is that, when examining the "abstract"
 * implementation of the LagBFunction, one finds:
 *
 * - the Objective of the LagBFunction is empty
 *
 * - the Objective of (B) is that corresponding to the last value of
 *   \f$ \bar{y} \f$ on which compute() has been called (in the linear case,
 *   \f$ c^{\bar{y}} x \f$).
 *
 * Thus, this violates the intended mathematical definition of Block. Yet,
 * this is acceptable in the following two scenarios. When the LagBFunction
 * is used as a C05Function (say, inside a FRealObjective), its "innards"
 * (B) are not looked at, and do not really appear in the "abstract
 * representation": C05Function is a "black box", and any Solver seeing it
 * makes no assumption about what's there inside. However, some Solver may
 * exploit the specific form of a LagBFunction. Yet, if they do this, they
 * will check if the C05Function actually is a LagBFunction, and in this
 * case they will know exactly what to do with it. In other words, even if
 * the Objective of the LagBFunction (seen as a Block) is empty, such a
 * Solver, which is *not* general-purpose but specialized for the case, will
 * be able to "pretend" to see the right term
 * \f$ c(x) + \sum_{i \in I} y_i g_i(x) \f$ in there. Thus, while it will not
 * be possible to use a LagBFunction as "any" Block to be passed to "any"
 * general-purpose Solver, the most important use cases for it are covered.
 *
 * It would actually be possible to make the "abstract representation" of the
 * LagBFunction to exactly match its intended mathematical semantic. To do
 * that, one should (in the linear case, for notational simplicity):
 *
 * - set the Objective of the LagBFunction as
 *   \f$ c x + y A x - c^{\bar{y}} x \f$
 *   (a BiLinearFunction);
 *
 * - keep the Objective of (B) to \f$ c^{\bar{y}} x \f$.
 *
 * Since the Objective of the son is (implicitly) summed to that of the
 * father, this would work being the f_sense of Objective of both LagBFunction
 * and its sub-block B is eMax. By contrast, the "outer" block defining
 * LagBFunction has to minimize (L_y) in the Variable y, so f_sense of the
 * Objective of the "outer" block must be eMin. In fact, the Lagrangian dual
 * is a min-max problem (max-min if (B) is a minimization).
 *
 * However, the Objective would change each time y changes and compute() is
 * called, which is unwieldy. Also, it would require the definition of
 * BiLinearFunction and extensions. More importantly, so far there is no
 * evidence that a specialized Solver exists that it may be appropriate to
 * use to solve this kind of problem, and therefore there does not appear to
 * be any compelling reason to implement this kludge. */

class LagBFunction : public C05Function , public Block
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

 /* Since LagBFunction is both a ThinVarDepInterface and a Block, it "sees"
  * two definitions of "Index", "Range" and "Subset". These are actually the
  * same, but compilers still don't like it. Disambiguate by declaring we
  * use the ThinVarDepInterface versions (but it could have been the Block
  * versions, as they are the same. */

 using Index = ThinVarDepInterface::Index;
 using c_Index = ThinVarDepInterface::c_Index;

 using Range = ThinVarDepInterface::Range;
 using c_Range = ThinVarDepInterface::c_Range;

 using Subset = ThinVarDepInterface::Subset;
 using c_Subset = ThinVarDepInterface::c_Subset;

 using OFValue = RealObjective::OFValue;

 /* LagBFunction uses stuff from LinearFunction a lot, hence "import" here
  * corresponding names. */
 using Coefficient = LinearFunction::Coefficient;
 using coeff_pair = LinearFunction::coeff_pair;
 using v_coeff_pair = LinearFunction::v_coeff_pair;

 /// a dual_pair: (the Function defining) a Constraint and its dual variable
 using dual_pair = std::pair< ColVariable * , Function * >;

 using v_dual_pair = std::vector< dual_pair >;  ///< a vector of dual_pair
 using v_c_dual_pair = const v_dual_pair;       ///< a const v_dual_pair

 /* LagBFunction also uses stuff from DQuadFunction, hence "import" here
  * corresponding names. */
 using coeff_triple = DQuadFunction::coeff_triple;
 using v_coeff_triple = DQuadFunction::v_coeff_triple;

/*--------------------------------------------------------------------------*/
/*----------------------------- THE GLOBAL POOL ----------------------------*/
/*--------------------------------------------------------------------------*/
 /** The global pool (g_pool) stores the linearizations that the enclosing
  * Solver may want to keep across iterations. It is a vector of gpool_el
  * indexed by a "name" in [ 0 , f_max_glob ): g_pool[ name ].sol points to
  * the primal point/direction the linearization came from (nullptr for an
  * empty slot), and f_max_glob is 1 + the largest active name.
  *
  * ORIGINAL vs CONVEXIFIED. Most entries are ORIGINAL: a genuine solution
  * (or unbounded direction) x* of the inner subproblem, stored by
  * store_linearization(). Its linearization has subgradient
  * g[ i ] = A_i x* - b_i (the i-th relaxed constraint at x*) and constant
  * c x* (the original objective at x*). A CONVEXIFIED entry
  * (gpool_el::convexified) is instead an aggregated point
  * conv = sum_k mult_k x*_k built by store_combination_of_linearizations()
  * (the "important" / master cut).
  *
  * THE VALUE OF A CONVEXIFIED LINEARIZATION. Re-evaluating the objective at
  * the fractional point conv gives f( conv ) -- the DOMAIN value -- whereas
  * the dual sees the EPIGRAPHIC value agg = sum_k mult_k f( x*_k ). These
  * coincide when f is affine; for a convex f, Jensen's inequality gives
  * agg >= f( conv ) (the non-affine "Jensen" gap). gpool_el::value carries
  * the constant so that this gap is handled, in one of two ways chosen by
  * the intPoolExtMem parameter (internally the flag f_lazy_eval; see its
  * field comment):
  *  - EXTERNAL / eager (intPoolExtMem == 0, the DEFAULT): value holds the
  *    full epigraphic constant directly (c x* for an original entry, agg
  *    for a convexified one). get_linearization_constant() returns it
  *    as-is; affine cost changes update it in place by < Delta_c , x* >.
  *    Nothing is ever re-evaluated at a fractional point.
  *  - INTERNAL / lazy (intPoolExtMem == 1): value holds only the cost-
  *    independent correction delta_na = agg - f( conv ) (0 for an original
  *    entry); the constant is reconstructed on demand as f( conv ) + value
  *    by re-evaluating the objective at the stored point. Correct only for
  *    affine f (or Blocks that convex-combine every non-linear auxiliary in
  *    their Solution); kept for backward compatibility.
  *
  * THE SUBGRADIENT CACHE (conv_active). The subgradient A_i x* - b_i needs
  * the point x*. Under the default EXTERNAL mode it is rebuilt from
  * gpool_el::conv_active -- x* restricted to the dual-pair coordinates
  * (v_active) -- WITHOUT writing the Solution into the inner Block (that
  * write is costly and perturbs the Block state and cost propagation).
  * conv_active is filled from the Block when the entry is stored, and again
  * "on miss" right after a fallback write. It is USABLE only in external
  * mode and while it is consistent with the CURRENT v_active: a structural
  * change (variable / dual-pair add/remove) makes compute() rebuild
  * v_active and drop every conv_active, and while that rebuild is pending
  * (f_active_dirty) conv_active is treated as stale. When it is NOT usable
  * the code FALLS BACK to sol->write() plus reading the relaxed constraints
  * (always correct), then re-fills conv_active from the just-written Block
  * so later queries are write-free again. Under INTERNAL mode conv_active is
  * unused and every query writes the Solution.
  *
  * QUADRATIC COSTS. When the quadratic coefficients q_j of a DQuadFunction
  * in the Objective of the inner Block change by \f$ \Delta q_j \f$, the
  * constant of an original entry changes by
  * \f$ \sum_j \Delta q_j ( x^*_j )^2 \f$, which is computed after writing
  * the entry in the inner Block. That of a convexified entry changes by
  * \f$ \sum_j \Delta q_j \sum_k \theta_k ( x^*_{kj} )^2 \f$, which the
  * combination point alone does not give (\f$ \sum_k \theta_k x^*_k \f$
  * squared is not the combination of the squares). The intPoolQuadMem
  * parameter chooses what is done: with 0 the convexified entries are
  * deleted, with 1 every entry keeps in gpool_el::quad_sq the value of
  * \f$ \sum_k \theta_k ( x^*_{kj} )^2 \f$ for each Variable of the
  * DQuadFunction (\f$ ( x^*_j )^2 \f$ for an original entry), combined
  * as the Solution are when a convexified entry is formed, and the update
  * is exact; an entry without it is deleted. A vertical entry is deleted if
  * a changed q_j multiplies a nonzero component of its direction.
  *
  * PERSISTENCE. LagBFunctionState saves sol, varsol, value and convexified;
  * conv_active is a pure cache (derived from sol + v_active) and is NOT
  * saved -- a restored entry rebuilds it on the first query (via fallback).
  * Neither is quad_sq, which cannot be rebuilt from a convexified sol: a
  * restored entry has none.
  */

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// an element of the global pool
 /** An element of the global pool (see the "THE GLOBAL POOL" note above for
  * the full picture):
  * - sol        : the stored primal point/direction x* (nullptr if empty);
  * - varsol     : the type of linearization (true = a point / "diagonal"
  *                one, false = a direction / "vertical" one);
  * - convexified: true iff the entry is an aggregated convex-combination
  *                point rather than a genuine subproblem solution;
  * - value      : the linearization constant -- under EXTERNAL/eager mode
  *                the full epigraphic constant, under INTERNAL/lazy mode the
  *                cost-independent correction delta_na (see above);
  * - conv_active: the subgradient cache, x* on the dual-pair coords
  *                (v_active), to rebuild the subgradient without sol->write;
  * - quad_sq    : under intPoolQuadMem == 1, the pairs ( x_j , s_j ) for the
  *                Variable of the DQuadFunction in the Objective, sorted by
  *                address, with s_j the convex combination of the squares
  *                of the values of x_j (empty if unknown);
  * - cost_epoch, struct_epoch: for an entry taken out of the global pool by
  *                release_current_purged_solution(), how many changes of
  *                the constants of the entries, and how many additions or
  *                removals of Variable or Constraint of the inner Block, the
  *                LagBFunction had followed when the entry left the pool,
  *                for restore_purged_solutions() to know what the entry
  *                has missed meanwhile.
  * The field order keeps  gpool_el{ sol , varsol }  working as before. */
 struct gpool_el {
  p_Solution sol         = nullptr;
  bool       varsol      = true;
  bool       convexified = false;
  double     value       = 0;
  std::vector< Vec_FunctionValue > conv_active;
  std::vector< std::pair< const Variable * , double > > quad_sq;
  unsigned long cost_epoch = 0;
  unsigned long struct_epoch = 0;
  };

 /// a global pool (a vector of gpool_el)
 using v_gpool_el = std::vector< gpool_el >;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// a pair to represent a monomial y_i * a_{ij}
 using mon_pair = std::pair< Index , Coefficient >;

 /// a vector of mon_pair (a complete term y_i A_i)
 using v_mon_pair = std::vector< mon_pair >;

 /// a pair to represent the original c_i and the vector of < y_i , A_i >
 using col_pair = std::pair< Coefficient , v_mon_pair >;

 using m_column = std::vector< col_pair >;   ///< a vector of col_pair

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the kind of SimpleConfiguration used as extra_Configuration

 using SimpleConfig_p_p = SimpleConfiguration< std::pair< Configuration * ,
							  Configuration * > >;

/*--------------------------------------------------------------------------*/
 /// virtualized concrete iterator
 /** A concrete class deriving from ThinVarDepInterface::v_iterator and
  * implementing the concrete iterator for "sifting through" the "active"
  * Variable of a LagBFunction. */

 class v_iterator : public ThinVarDepInterface::v_iterator
 {
  public:

  explicit v_iterator( v_dual_pair::iterator & itr ) : itr_( itr ) {}
  explicit v_iterator( v_dual_pair::iterator && itr )
   : itr_( std::move( itr ) ) {}

  v_iterator * clone( void ) override final {
   return( new v_iterator( itr_ ) );
   }

  void operator++( void ) override final { ++(itr_); }

  reference operator*( void ) const override final {
   return( *((*itr_).first) );
   }
  pointer operator->( void ) const override final {
   return( (*itr_).first );
   }

  bool operator==( const ThinVarDepInterface::v_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const LagBFunction::v_iterator * >( & rhs );
    return( itr_ == tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const LagBFunction::v_iterator * >( & rhs );
    return( tmp ? itr_ == tmp->itr_ : false );
   #endif
   }
  bool operator!=( const ThinVarDepInterface::v_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const LagBFunction::v_iterator * >( & rhs );
    return( itr_ != tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const LagBFunction::v_iterator * >( & rhs );
    return( tmp ? itr_ != tmp->itr_ : false );
   #endif
   }

  private:

  v_dual_pair::iterator itr_;
  };

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// virtualized concrete const_iterator
 /** A concrete class deriving from ThinVarDepInterface::v_const_iterator and
  * implementing the concrete iterator for sifting through the "active"
  * Variable of a LinearFunction. */

 class v_const_iterator : public ThinVarDepInterface::v_const_iterator
 {
  public:

  explicit v_const_iterator( v_dual_pair::const_iterator & itr )
   : itr_( itr ) {}
  explicit v_const_iterator( v_dual_pair::const_iterator && itr )
   : itr_( std::move( itr ) ) {}

  v_const_iterator * clone( void ) override final {
   return( new v_const_iterator( itr_ ) );
   }

  void operator++( void ) override final { (itr_)++; }
  reference operator*( void ) const override final {
   return( *((*itr_).first) );
   }
  pointer operator->( void ) const override final {
   return( (*itr_).first );
   }

  bool operator==( const ThinVarDepInterface::v_const_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const LagBFunction::v_const_iterator * >( & rhs );
    return( itr_ == tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const LagBFunction::v_const_iterator * >( & rhs );
    return( tmp ? itr_ == tmp->itr_ : false );
   #endif
   }
  bool operator!=( const ThinVarDepInterface::v_const_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const LagBFunction::v_const_iterator * >( & rhs );
    return( itr_ != tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const LagBFunction::v_const_iterator * >( & rhs );
    return( tmp ? itr_ != tmp->itr_ : false );
   #endif
   }

  private:

  v_dual_pair::const_iterator itr_;
  };

/*--------------------------------------------------------------------------*/
 /// public enum for the events of LagBFunction
 /** Public enum describing the events that LagBFunction handles itself,
  * rather than passing them to its inner Solver [see set_event_handler()]:
  *
  * - eColumnPurged: a Solution of the global pool has to be deleted because
  *   it is no longer feasible for the inner Block (say, a variable has been
  *   fixed to a value different from the one it has there); the handlers are
  *   called before the deletion, and one of them may take the Solution with
  *   release_current_purged_solution() to give it back later with
  *   restore_purged_solutions() (say, when the variable is unfixed).
  *
  * The values follow those of ThinComputeInterface, which no Solver extends
  * at the moment; were the inner Solver to define events of its own, the
  * two lists would have to be told apart. */

 enum event_type_LagBF {
  eColumnPurged = e_last_event_type ,  ///< a Solution leaves the global pool
  eLastLagBFEvent                      ///< first event for derived classes
  };

/*--------------------------------------------------------------------------*/
 /// public enum for the int algorithmic parameters
 /** Public enum describing the different algorithmic parameters of int type
  * that LagBFunction has in addition to these of C05Function. The value
  * intLastLagBFPar is provided so that the list can be easily further
  * extended by derived classes. */

 enum int_par_type_LagBF {

 intInnrSlvr = intLastParC05F ,  ///< index of the inner Solver
                   /**< Position of the inner Solver in the list of Solver
		    * registered in the inner Block; default 0, a negative
		    * value means none [see set_par( int )]. */

 intNoSol ,        ///< whether Solution are required from the inner Block
                   /**< If nonzero, Solution of the inner Block are neither
		    * stored nor used, and almost every change of the inner
 * Block issues a C05FunctionMod invalidating all the linearizations;
 * default 0 [see set_par( int )]. */

 intChkState ,     ///< whether to check the Solution in the put_State
                   /**< If nonzero, put_State() checks that the Solution in
		    * the State are still feasible for the inner Block;
		    * default 0, i.e., they are trusted [see set_par( int )].
		    */

 intPushCostToOwner,  ///< whether sub-Block Objective are changed
                   /**< If nonzero (the default), the Lagrangian cost of each
		    * ColVariable goes into the Objective of the (sub-)Block
 * that defines it, else all of them into that of the root inner Block
 * [see set_par( int )]. */

 intPoolExtMem,    ///< how the global-pool linearizations are kept up to date
                   /**< Selects how the constant and the subgradient of each
		    * entry of the global pool are recomputed when the costs
 * or the multipliers change. An entry combining the points \f$ x^k \f$
 * with multipliers \f$ \theta_k \f$ has constant
 * \f$ \sum_k \theta_k c( x^k ) \f$, which for a convex objective c is
 * \f$ \geq c( \bar{x} ) \f$, \f$ \bar{x} = \sum_k \theta_k x^k \f$, by
 * Jensen's inequality, with equality if c is affine. 0 (the default)
 * keeps the constant and \f$ \bar{x} \f$ (restricted to the Variables of
 * the dual pairs) in the entry, updating the constant by
 * \f$ \langle \Delta c , \bar{x} \rangle \f$ when the costs change, and
 * never writes the stored Solution into the inner Block; 1 keeps only
 * \f$ \delta = \sum_k \theta_k c( x^k ) - c( \bar{x} ) \f$ and
 * recomputes the constant as \f$ c( \bar{x} ) + \delta \f$ by writing the
 * Solution into the inner Block, which saves memory but is exact only if
 * c is affine. Drives the internal flag f_lazy_eval. */

 intPoolQuadMem,   ///< what a change of quadratic costs does to the pool
                   /**< Selects what happens to the convexified entries of
		    * the global pool when the quadratic coefficients of the
 * DQuadFunction in the Objective of the inner Block change: 0 (default)
 * deletes them, 1 updates them exactly from the convex combination of the
 * squares kept in each entry (gpool_el::quad_sq). The other entries are
 * updated exactly in both cases. Drives the internal flag f_quad_mem. */

 intPoolSides ,    ///< whether the global pool follows a change of the sides
 /**< What happens to the global pool when a Modification changes only the
  * sides of some Constraint of the inner Block [see
  * Modification::changes_only_sides()], e.g., the deficits of a MCFBlock.
  * With 1, the Solution of each entry is asked for a copy moved to the
  * point \f$ x^*( b' ) \f$ that the same structure gives for the new sides
  * [see Solution::follow_sides()], which a Solution that does not know how
  * does not make; if is_sol_feasible() of the inner Block (with the
  * tolerance of strChkCfg) says the copy is feasible, it replaces the
  * Solution of the entry, whose linearization
  * \f$ ( g( x^*( b' ) ) , c x^*( b' ) ) \f$ is recomputed (valid since
  * \f$ x^*( b' ) \f$ is in the new feasible region), and a LagBFunctionMod
  * of type AllLinearizationChanged with shift() NaN names these entries,
  * so that a bundle method keeps the other linearizations, all valid for
  * the new function; the entries deleted, if any, are named by a
  * LagBFunctionMod of type GlobalPoolRemoved with shift() NaN, which a
  * bundle method takes as a reset of the component unless told otherwise
  * (bit 2 of intFrcLstSS of BundleSolver), the two being sent in one
  * GroupModification. Recomputing an entry writes it in the inner Block,
  * so that the solution of the last compute() is no longer there and
  * store_linearization() throws, as it should, that solution being one for
  * the old sides. Any other entry is checked as it is, and deleted if it
  * is infeasible, as it is with 0, the default. A LagBFunction gets 1
  * from a file, e.g., through str_LagBF_CCfg of LagrangianDualSolver.
  * Only the Solution of the inner Block itself is asked: with nested
  * Blocks (e.g., the MCFBlock inside the inner Block) no entry follows.
  * When the LagBFunction is a member of a C05SumFunction (e.g., with
  * dblCmpAggr of BundleSolver), an entry deleted here deletes the entry
  * with the same name of the whole sum. Drives the internal flag
  * f_pool_sides. */

 intLastLagBFPar   ///< first allowed new int parameter for derived classes
                   /**< Convenience value for easily allow derived classes
		    * to extend the set of int algorithmic parameters. */

 };  // end( int_par_type_LagBF )

/*--------------------------------------------------------------------------*/
 /// public enum for the double algorithmic parameters
 /** Public enum describing the different algorithmic parameters of double
  * type that LagBFunction has in addition to these of C05Function. The value
  * dblLastLagBFPar is provided so that the list can be easily further
  * extended by derived classes. */

 enum dbl_par_type_LagBF {

  dblCostTol = dblLastParC05F ,  ///< rel. tol. for a Lagrangian-cost change
  /**< Relative tolerance below which a change in a Lagrangian cost is
   * treated as numerical noise and not re-written into the inner Objective
   * (see compute()): the new cost \f$ c^{new}_j \f$ of a Variable replaces
   * the one currently loaded, \f$ c^{old}_j \f$, only if
   *
   *  \f[ | c^{new}_j - c^{old}_j | > \tau \max\{ 1 , | c^{new}_j | \} \f]
   *
   * where \f$ \tau \f$ is the value of dblCostTol. Since the comparison is
   * against the loaded value, changes below the tolerance accumulate and
   * eventually cross it; the value should be well below the relative
   * accuracy of the oracle. Default 1e-12. */

  dblLastLagBFPar
  ///< first allowed new double parameter for derived classes
  /**< Convenience value for easily allow derived classes to extend the set
   * of double algorithmic parameters. */

  };  // end( dbl_par_type_LagBF )

/*--------------------------------------------------------------------------*/
 /// public enum for the string algorithmic parameters
 /** Public enum describing the different algorithmic parameters of string
  * type that LagBFunction has in addition to these of C05Function. The value
  * strLastLagBFPar is provided so that the list can be easily further
  * extended by derived classes. */

 enum str_par_type_LagBF {
  strChkCfg = strLastParC05F ,  ///< the Configuration of the pool check
  /**< The name of the file of the Configuration that is passed to
   * is_sol_feasible() of the inner Block when an entry of the global pool is
   * checked [see check_Solution()], i.e., typically the tolerance of the
   * check; empty (the default) means none, i.e., the one of the BlockConfig
   * of the inner Block, or else Block::DefaultFeasTol. */

  strLastLagBFPar
  ///< first allowed new string parameter for derived classes
  /**< Convenience value for easily allow derived classes to extend the set
   * of string algorithmic parameters. */

  };  // end( str_par_type_LagBF )

/*--------------------------------------------------------------------------*/
 /// public enum for the vector-of-int algorithmic parameters
 /** Public enum describing the different algorithmic parameters of type
  * vector-of-int that LagBFunction has in addition to these of C05Function
  * (currently, none). The value vintLastLagBFPar is provided so that the
  * list can be easily further extended by derived classes. */

 enum vint_par_type_LagBF {
  vintLastLagBFPar = vintLastParC05F
  ///< first allowed new vector-of-int parameter for derived classes
  /**< Convenience value for easily allow derived classes to extend the set
   * of vector-of-int algorithmic parameters. */

  };  // end( vint_par_type_LagBF )

/*--------------------------------------------------------------------------*/
 /// public enum for the vector-of-double algorithmic parameters
 /** Public enum describing the different algorithmic parameters of type
  * vector-of-double that LagBFunction has in addition to these of
  * C05Function (currently, none). The value vdblLastLagBFPar is provided so
  * that the list can be easily further extended by derived classes. */

 enum vdbl_par_type_LagBF {
  vdblLastLagBFPar = vdblLastParC05F
  ///< first allowed new vector-of-double parameter for derived classes
  /**< Convenience value for easily allow derived classes to extend the set
   * of vector-of-double algorithmic parameters. */

  };  // end( vdbl_par_type_LagBF )

/*--------------------------------------------------------------------------*/
 /// public enum for the vector-of-string algorithmic parameters
 /** Public enum describing the different algorithmic parameters of type
  * vector-of-string that LagBFunction has in addition to these of
  * C05Function (currently, none). The value vstrLastLagBFPar is provided so
  * that the list can be easily further extended by derived classes. */

 enum vstr_par_type_LagBF {
  vstrLastLagBFPar = vstrLastParC05F
  ///< first allowed new vector-of-string parameter for derived classes
  /**< Convenience value for easily allow derived classes to extend the set
   * of vector-of-string algorithmic parameters. */

  };  // end( vstr_par_type_LagBF )

/** @} ---------------------------------------------------------------------*/
/*--------------------- PUBLIC METHODS OF THE CLASS ------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------- CONSTRUCTOR AND DESTRUCTOR -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructor and Destructor
 *  @{ */

 /// constructor of LagBFunction, taking the static Lagrangian pairs
 /** Constructor of LagBFunction. It accepts a pointer both to a Block and
  * an Observer, in particular the Block is the one and only inner Block (B),
  * the one defining the Lagrangian function.
  *
  * If the inner Block is not passed in the constructor, this has to be done
  * with set_inner_block().
  *
  * The constructor does not accept an array of dual pair, which consists of
  * a pair of a relaxed constraint g_i(x) and its Lagrangian multiplier y_i,
  * for \f$ i \in I \f$. The assumption makes sure that, before saving the
  * Lagrangian multipliers, the Observer has been registered. */

 LagBFunction( Block * innerblock = nullptr , Observer * observer = nullptr );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// destructor of LagBFunction: delete the allocated memory.
 /** destructor of LagBFunction. It deletes delete the global pool and the
  * LagMatrix which is used to change the Lagrangian costs. */

 virtual ~LagBFunction( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void clear( void ) override;

/** @} ---------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Other initializations
 *  @{ */

 /// sets the inner Block (B)
 /** Method to set the inner Block (B). This is supposed to be called before
  * the LagBFunction gets an Observer, as it does not issue any Modification
  * to signal that the LagBFunction has (very radically) changed.
  *
  * An inner Block already in the LagBFunction and different from \p
  * innerblock is detached: it is cleaned up as in the destructor (the
  * Lagrangian term and the Solver registered by the BlockSolverConfig go,
  * the inner Block gets nullptr as its father), and deleted only if \p
  * deleteold == true. If \p innerblock == nullptr, the LagBFunction is then
  * left with no inner Block.
  *
  * The inner Block given again is never deleted: with \p deleteold == true
  * the method does nothing, with \p deleteold == false the inner Block is
  * kept with everything of it and only its costs are read again. */

 void set_inner_block( Block * innerblock , bool deleteold = true );

/*--------------------------------------------------------------------------*/
 /// set the Lagrangian term < y , g(x) >, hence the active Variable
 /** Method to initialise all the Lagrangian term < y , g(x) > of the
  * LagBFunction, hence its active Variable. This is supposed to be called
  * before the LagBFunction gets an Observer, as it does not issue any
  * Modification to signal that the LagBFunction has (very radically)
  * changed. In case the LagBFunction already has an Observer which is
  * actually "listening", add_dual_pairs() should be called instead
  * (preceded by a call to remove_variables( Subset() ) to remove all the
  * existing ones, if any. */

 void set_dual_pairs( v_dual_pair && dp );

/*--------------------------------------------------------------------------*/
 /// gives the y of the Lagrangian term that deserialize() has read
 /** The netCDF format of a LagBFunction [see serialize()] has the functions
  * g_i( x ) of its Lagrangian term < y , g( x ) >, but not the ColVariable y,
  * which are not the LagBFunction's: after deserialize() the LagBFunction
  * has no active Variable, as a BendersBFunction or a PolyhedralFunction
  * that is read has none, and this method gives them, y[ i ] being the
  * multiplier of the i-th function read. It then does what set_dual_pairs()
  * does, and as it issues no Modification either.
  *
  * \p y must have as many elements as the functions deserialize() has read
  * and not been given the y of yet (none, if set_dual_pairs() or
  * set_inner_block() has been called after deserialize()), or else
  * std::invalid_argument is thrown. */

 void set_variables( std::vector< ColVariable * > && y );

/*--------------------------------------------------------------------------*/
 using C05Function::set_par;  // restore the hidden overloaded methods
 using C05Function::get_int_par;
 using C05Function::get_dbl_par;
 using C05Function::get_str_par;
 using C05Function::get_vint_par;
 using C05Function::get_vdbl_par;
 using C05Function::get_vstr_par;

 /// set a given int numerical parameter (see set_ComputeConfig())
 /** Set the int numerical parameters of the LagBFunction, which mostly (but
  * not exclusively) means setting those of the inner Solver used to
  * compute() it. In fact, the int parameters here can be divided in three
  * cases:
  *
  * - those of the LagBFunction itself
  *
  * - those of the LagBFunction that are "directly translated" into parameters
  *   of the inner Solver;
  *
  * - those that are directly meant for the inner Solver and therefore are not
  *   "understood" by the LagBFunction, and therefore are passed over to the
  *   inner Solver (after an appropriate name shift, see set_ComputeConfig()
  *   for details).
  *
  * The first group comprises:
  *
  * - intInnrSlvr: the index of the inner Solver, i.e., its position in the
  *                list of registered Solver in the inner Block; the default
  *                is 0 (first position), and a negative value means that
  *                the LagBFunction has no inner Solver, whatever Solver the
  *                inner Block has, so that compute() throws [see compute()],
  *                until a BlockSolverConfig that it apply()-es itself (that
  *                of set_ComputeConfig() or that of
  *                set_lazy_inner_BlockSolverConfig()) registers some, the
  *                first of which then becomes the inner one;
  *
  * - intNoSol: if nonzero, it is taken to mean that the inner Block will not
  *             produce workable Solution objects and therefore that
  *   LagBFunction should not store them and use them; this severely cripples
  *   the ability of LagBFunction to efficiently respond to Modification from
  *   the inner Block, as almost every change there will have to result in a
  *   "very bad" C05FunctionMod being issued invalidting all previous
  *   information since it is impossible to update it, which is why the
  *   default value is 0 (false), which requires a working get_Solution()
  *   from the inner Block;
  *
  * - intChkState: if nonzero, it is taken to mean that the LagBFunction
  *                should check the Solution contained in its State, when
  *   the latter is put back (cf. put_State()), to verify that they are
  *   still feasible/correct directions. The default is 0, meaning that the
  *   LagBFunction will trust this being true; ensuring this is then the
  *   user's responsibility, requiring to keep a close watch on the state of
  *   the inner Block when the State is read (get_State) and put back but
  *   saving the potentially costly feasibility check. By setting this
  *   parameter to nonzero (true) the user gains considerable feasibility in
  *   re-using a State even if the inner Block is not completely identical
  *   (constraint-wise) to what it was when it was created, at a cost.
  *
  * - intGPMaxSz: controls the maximum number of stored Solution from
  *               the Solver, each one of which (again) corresponds to a
  *               linearization; std::invalid_argument is thrown if it is
  *               negative
  *
  * - intPushCostToOwner [default 1]: if nonzero, it sets that the Lagrangian
  *                                   term corresponding to any ColVariable
  *                                   appearing in the g( x ) functions added
  *   with add_dual_pairs() is added (or the existing value changed) in the
  *   [Linear/DQuad]Function inside the FRealObjective of the Block where the
  *   ColVariable is defined. Otherwise all of them are added to the [...]
  *   FRealObjective to the "root" inner Block. It can be changed at any
  *   time: the Objective of the inner Block is first given back its
  *   original costs [see cleanup_inner_objective()], then the structure
  *   giving the Lagrangian costs is rebuilt for the new choice, which gives
  *   the same function and keeps the global pool; the Lagrangian costs are
  *   written by the next compute().
  *
  * - intPoolExtMem [default 0]: selects how each global-pool linearization is
  *                             kept up to date as the costs / multipliers
  *   change (see the "GLOBAL POOL" note before the gpool_el struct, and the
  *   f_lazy_eval field). 0 (EXTERNAL, the default) keeps the epigraphic
  *   constant of each entry in gpool_el::value and the subgradient point in
  *   gpool_el::conv_active, so that neither get_linearization_constant() nor
  *   get_linearization_coefficients() has to write the stored Solution into
  *   the inner Block; 1 re-reads the Solution via sol->write() each time (no
  *   extra memory, but disturbs the inner Block).
  *
  * - intPoolQuadMem [default 0]: selects what happens to the convexified
  *                              entries of the global pool when the
  *   quadratic coefficients of the DQuadFunction in the Objective of the
  *   inner Block change (see the "GLOBAL POOL" note before the gpool_el
  *   struct). 0 deletes them, which costs nothing as long as the quadratic
  *   coefficients do not change; 1 keeps in each entry, for each Variable
  *   x_j of the DQuadFunction, \f$ \sum_k \theta_k ( x^*_{kj} )^2 \f$
  *   over the points the entry combines, so that they are updated exactly,
  *   at the price of one more value per Variable in each entry and of
  *   reading it when the entry is stored. The entries with a single point
  *   are updated exactly in both cases.
  *
  * - intPoolSides [default 0]: if nonzero, a Modification that changes
  *                            only the sides of some Constraint of the
  *   inner Block moves the Solution of each entry of the global pool to
  *   the new sides, if it knows how [see Solution::follow_sides()], and
  *   the entries so moved stay in the pool with their linearization
  *   recomputed, instead of being deleted if infeasible [see the
  *   intPoolSides value of int_par_type_LagBF].
  *
  * The second group comprises:
  *
  * - intLPMaxSz: the value of intLPMaxSz is passed to the inner Solver as
  *               the Solver::intMaxSol parameter, since each different
  *   Variable Solution produced by the Solver immediately translates into
  *   a linearization of the LagBFunction; std::invalid_argument is thrown
  *   if it is not positive
  *
  * Finally, each parameter with index >= intLastLagBFPar belongs to the last
  * group. */

 void set_par( idx_type par , int value ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// set a given double numerical parameter (see set_ComputeConfig())
 /** Set the double numerical parameters of the LagBFunction, which mostly
  * (but not exclusively) means setting those of the inner Solver used to
  * compute() it. In fact, the int parameters here can be divided in three
  * cases:
  *
  * - those of the LagBFunction itself
  *
  * - those of the LagBFunction that are "directly translated" into parameters
  *   of the inner Solver;
  *
  * - those that are directly meant for the inner Solver and therefore are not
  *   "understood" by the LagBFunction, and therefore are passed over to the
  *   inner Solver (after an appropriate name shift, see set_ComputeConfig()
  *   for details).
  *
  * The first group comprises dblCostTol [see dbl_par_type_LagBF].
  *
  * The second group comprises:
  *
  * - dblRelAcc: the value of dblRelAcc is passed to the inner Solver as
  *              the Solver::dblRelAcc parameter
  *
  * - dblAbsAcc: the value of dblAbsAcc divided by the weight W of the
  *              Objective of the inner Block [see v_ObjW] is passed to the
  *   inner Solver as the Solver::dblAbsAcc parameter
  *
  * - dblUpCutOff: the value c of dblUpCutOff is passed to the inner Solver
  *                as the Solver::dblUpCutOff parameter ( c - y b ) / W, the
  *   value of the LagBFunction being W v + y b with v that of the inner
  *   Solver; it is given anew by each compute(), y b changing with y
  *
  * - dblLwCutOff: as dblUpCutOff, for the Solver::dblLwCutOff parameter
  *
  * With W == 0 none of the three is passed [see inner_weight()]; should W
  * be negative, which Block::set_objective_weight() does not allow today,
  * an upper bound on W v + y b would be a lower bound on v, hence the two
  * cutoffs are swapped and dblAbsAcc is divided by | W |, as in
  * BendersBFunction. A NaN means "not given", so
  * that the inner Solver keeps the value it has; given after a number, it
  * gives back the default (+ INF for dblUpCutOff and dblAbsAcc, - INF for
  * dblLwCutOff) to the inner Solver at the next compute().
  *
  * - dblRAccLin: the value of dblRAccLin is passed to the inner Solver as
  *               the Solver::dblRAccSol parameter, since the relative error
  *   made by the Solver in computing the Variable Solution immediately
  *   translates into the accuracy of the corresponding linearization.
  *
  * - dblAAccLin: the value of dblAAccLin is passed to the inner Solver as
  *               the Solver::dblAAccSol parameter, since the absolute error
  *   made by the Solver in computing the Variable Solution immediately
  *   translates into the accuracy of the corresponding linearization.
  *
  * Finally, each parameter with index >= dblLastLagBFPar belongs to the last
  * group. */

 void set_par( idx_type par , double value ) override;

/*--------------------------------------------------------------------------*/
 /// gives the estimate [ lo , up ] of the value to the inner Solver
 /** Gives the estimate [ \p lo , \p up ] of the value of the LagBFunction
  * at the current point [see ThinComputeInterface::set_value_estimate()]
  * at once to the Solver of the inner Block, as [ ( lo - y b ) / W ,
  * ( up - y b ) / W ] with y the current value of the Lagrangian
  * multipliers, the value of the LagBFunction being W v + y b with v that
  * of the Solver, as compute() does with dblUpCutOff and dblLwCutOff. The
  * LagBFunction keeps nothing: the estimate is dropped if W is not
  * positive [see inner_weight()], if there is no inner Solver, or if the
  * BlockSolverConfig of set_lazy_inner_BlockSolverConfig() is still to be
  * applied, which may change the inner Solver. A compute() that does not
  * reach the one of the inner Solver takes the estimate back from it, so
  * that it serves that compute() only. */

 void set_value_estimate( double lo = - Inf< double >() ,
			  double up = Inf< double >() ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// set a given string parameter (see set_ComputeConfig())
 /** Sets strChkCfg, reading the Configuration from the file it names, or
  * else a string parameter of the inner Solver. */

 void set_par( idx_type par , std::string && value ) override {
  if( par == strChkCfg ) {
   set_chk_cfg( std::move( value ) );
   return;
   }
  if( auto is = naming_Solver() )
   add_par( is->str_par_idx2str( str_par_lbf( par ) ) , std::move( value ) );
  else  // kept until the inner Solver can give its name [see naming_Solver()]
   set_idx_par( v_pnd_str , par , std::move( value ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// set a given vector-of-int parameter (see set_ComputeConfig())
 /** Since LagBFunction does not have any vector-of-int parameter itself, nor
  * there currently is any vector-of-int parameter of C05Function that needs
  * to be translated to a parameter of the inner Solver, this method can only
  * be used to set the vector-of-int parameters of the inner Solver. */

 void set_par( idx_type par , std::vector< int > && value ) override {
  // note: assumes no vector-of-int params in C05Function & LagBFunction
  if( auto is = naming_Solver() )
   add_par( is->vint_par_idx2str( vint_par_lbf( par ) ) ,
	    std::move( value ) );
  else
   set_idx_par( v_pnd_vint , par , std::move( value ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// set a given vector-of-double parameter (see set_ComputeConfig())
 /** Since LagBFunction does not have any vector-of-double parameter itself,
  * nor there currently is any vector-of-double parameter of C05Function that
  * needs to be translated to a parameter of the inner Solver, this method
  * can only be used to set the vector-of-double parameters of the inner
  * Solver. */

 void set_par( idx_type par , std::vector< double > && value ) override {
  // note: assumes no vector-of-double params in C05Function & LagBFunction
  if( auto is = naming_Solver() )
   add_par( is->vdbl_par_idx2str( vdbl_par_lbf( par ) ) ,
	    std::move( value ) );
  else
   set_idx_par( v_pnd_vdbl , par , std::move( value ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// set a given vector-of-string parameter (see set_ComputeConfig())
 /** Since LagBFunction does not have any vector-of-string parameter itself,
  * nor there currently is any vector-of-string parameter of C05Function that
  * needs to be translated to a parameter of the inner Solver, this method
  * can only be used to set the vector-of-string parameters of the inner
  * Solver. */

 void set_par( idx_type par , std::vector< std::string > && value ) override {
  // note: assumes no vector-of-string params in C05Function & LagBFunction
  if( auto is = naming_Solver() )
   add_par( is->vstr_par_idx2str( vstr_par_lbf( par ) ) ,
	    std::move( value ) );
  else
   set_idx_par( v_pnd_vstr , par , std::move( value ) );
  }

/*--------------------------------------------------------------------------*/
 /// "translate" an int parameter index of the inner Solver
 /** Takes the index \p par of an int parameter of the inner Solver and
  * returns the index that has to be passed to the LagBFunction to have
  * that very same parameter set in the inner Solver; see the comments to
  * set_ComputeConfig() for details. */

 idx_type int_par_is( idx_type par ) const {
  if constexpr( idx_type( Solver::intLastAlgPar ) <
		idx_type( intLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= Solver::intLastAlgPar )
    par += idx_type( intLastLagBFPar ) - idx_type( Solver::intLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// "translate" a double parameter index of the inner Solver
 /** Takes the index \p par of a double parameter of the inner Solver and
  * returns the index that has to be passed to the LagBFunction to have
  * that very same parameter set in the inner Solver; see the comments to
  * set_ComputeConfig() for details. */

 idx_type dbl_par_is( idx_type par ) const {
  if constexpr( idx_type( Solver::dblLastAlgPar ) <
		idx_type( dblLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= Solver::dblLastAlgPar )
    par += idx_type( dblLastLagBFPar ) - idx_type( Solver::dblLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// "translate" a string parameter index of the inner Solver
 /** Takes the index \p par of a string parameter of the inner Solver and
  * returns the index that has to be passed to the LagBFunction to have
  * that very same parameter set in the inner Solver; see the comments to
  * set_ComputeConfig() for details. */

 idx_type str_par_is( idx_type par ) const {
  if constexpr( idx_type( Solver::strLastAlgPar ) <
		idx_type( strLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= Solver::strLastAlgPar )
    par += idx_type( strLastLagBFPar ) - idx_type( Solver::strLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// "translate" a vector-of-int parameter index of the inner Solver
 /** Takes the index \p par of a vector-of-int parameter of the inner Solver
  * and returns the index that has to be passed to the LagBFunction to
  * have that very same parameter set in the inner Solver; see the comments
  * to set_ComputeConfig() for details. */

 idx_type vint_par_is( idx_type par ) const {
  if constexpr( idx_type( Solver::vintLastAlgPar ) <
		idx_type( vintLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= Solver::vintLastAlgPar )
    par += idx_type( vintLastLagBFPar ) - idx_type( Solver::vintLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// "translate" a vector-of-double parameter index of the inner Solver
 /** Takes the index \p par of a vector-of-double parameter of the inner
  * Solver and returns the index that has to be passed to the LagBFunction
  * to have that very same parameter set in the inner Solver; see the
  * comments to set_ComputeConfig() for details. */

 idx_type vdbl_par_is( idx_type par ) const {
  if constexpr( idx_type( Solver::vdblLastAlgPar ) <
		idx_type( vdblLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= Solver::vdblLastAlgPar )
    par += idx_type( vdblLastLagBFPar ) - idx_type( Solver::vdblLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// "translate" a vector-of-string parameter index of the inner Solver
 /** Takes the index \p par of a vector-of-string parameter of the inner
  * Solver and returns the index that has to be passed to the LagBFunction
  * to have that very same parameter set in the inner Solver; see the
  * comments to set_ComputeConfig() for details. */

 idx_type vstr_par_is( idx_type par ) const {
  if constexpr( idx_type( Solver::vstrLastAlgPar ) <
		idx_type( vstrLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= Solver::vstrLastAlgPar )
    par += idx_type( vstrLastLagBFPar ) - idx_type( Solver::vstrLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// "translate" a int parameter index of the LagBFunction
 /** Takes the index \p par of an int parameter of the LagBFunction that is
  * actually meant for the inner Solver and returns the value that it would
  * have to be used to set directly in there; see the comments to
  * set_ComputeConfig() for details. */

 idx_type int_par_lbf( idx_type par ) const {
  if constexpr( idx_type( Solver::intLastAlgPar ) <
		idx_type( intLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= intLastLagBFPar )
    par -= idx_type( intLastLagBFPar ) - idx_type( Solver::intLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
/// "translate" a double parameter index of the LagBFunction
 /** Takes the index \p par of a double parameter of the LagBFunction that is
  * actually meant for the inner Solver and returns the value that it would
  * have to be used to set directly in there; see the comments to
  * set_ComputeConfig() for details. */

 idx_type dbl_par_lbf( idx_type par ) const {
  if constexpr( idx_type( Solver::dblLastAlgPar ) <
		idx_type( dblLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= dblLastLagBFPar )
    par -= idx_type( dblLastLagBFPar ) - idx_type( Solver::dblLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
/// "translate" a string parameter index of the LagBFunction
 /** Takes the index \p par of a string parameter of the LagBFunction that is
  * actually meant for the inner Solver and returns the value that it would
  * have to be used to set directly in there; see the comments to
  * set_ComputeConfig() for details. */

 idx_type str_par_lbf( idx_type par ) const {
  if constexpr( idx_type( Solver::strLastAlgPar ) <
		idx_type( strLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= strLastLagBFPar )
    par -= idx_type( strLastLagBFPar ) - idx_type( Solver::strLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// "translate" a vector-of-int parameter index of the LagBFunction
 /** Takes the index \p par of a vector-of-int parameter of the LagBFunction
  * that is actually meant for the inner Solver and returns the value that it
  * would have to be used to set directly in there; see the comments to
  * set_ComputeConfig() for details. */

 idx_type vint_par_lbf( idx_type par ) const {
  if constexpr( idx_type( Solver::vintLastAlgPar ) <
		idx_type( vintLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= vintLastLagBFPar )
    par -= idx_type( vintLastLagBFPar ) - idx_type( Solver::vintLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// translate a vector-of-double parameter index of the LagBFunction
 /** Takes the index \p par of a vector-of-double parameter of the
  * LagBFunction that is actually meant for the inner Solver and returns the
  * value that it would have to be used to set directly in there; see the
  * comments to set_ComputeConfig() for details. */

 idx_type vdbl_par_lbf( idx_type par ) const {
  if constexpr( idx_type( Solver::vdblLastAlgPar ) <
		idx_type( vdblLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= vdblLastLagBFPar )
    par -= idx_type( vdblLastLagBFPar ) - idx_type( Solver::vdblLastAlgPar );
   }
  return( par );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// translate a vector-of-string parameter index of the LagBFunction
 /** Takes the index \p par of a vector-of-string parameter of the
  * LagBFunction that is actually meant for the inner Solver and returns the
  * value that it would have to be used to set directly in there; see the
  * comments to set_ComputeConfig() for details. */

 idx_type vstr_par_lbf( idx_type par ) const {
  if constexpr( idx_type( Solver::vstrLastAlgPar ) <
		idx_type( vstrLastLagBFPar ) ) {
   if( par == Inf< idx_type >() )
    return( par );
   if( par >= vstrLastLagBFPar )
    par -= idx_type( vstrLastLagBFPar ) - idx_type( Solver::vstrLastAlgPar );
   }
  return( par );
  }

/*--------------------------------------------------------------------------*/
 /// set the whole set of parameters in one blow
 /** This method sets the whole set of parameters in one blow using a
  * ComputeConfig object.
  *
  * LagBFunction is, in some sense, no litle more than a wrapper of the
  * inner Solver used to compute() the Lagrangian function (except that this
  * wrapping is nontrivial). As such, it has comparatively few parameters,
  * while the inner Solver may have many. It is therefore advantageous to
  * allow to set the algorithmic parameters of the inner Solver to b
  * directly set by the set_par() of LagBFunction.
  *
  * This is done by "translating" all the indices of the parameters of the
  * inner Solver, apart from the standard ones that any ThinComputeInterface
  * (and, therefore, Solver) has, so that they are > than the indices of
  * LagBFunction parameters (of the same type). If necessary *_par_is() and
  * *_par_lbf() are provided to translate an index of the inner Solver into
  * one of LagBFunction and vice-versa, respectively, but it is not necessary
  * to use them directly if the Configuration is made via set_ComputeConfig(),
  * as the translation is automatically done by the parameters setting /
  * getting methods. Basically
  *
  *     ALL PARAMETERS OF THE INNER Solver BEHAVE AS IF THEY WERE NATIVE
  *     PARAMETERS OF LagBFunction WHEN ACCESSED VIA THEIR STRING NAME
  *
  * Hence, to set the int parameter "intMyParam" of the iner Solver, it is
  * possible to just use
  *
  *     LBF->set_par( LBF->int_par_str2idx( "intMyParam" ) , value );
  *
  * as if one would be accessing the inner Solver directly; this allows all
  * the standard Configuration stuff to work unchanged. When using indices
  * to access parameters, instead, one has to do either
  *
  *     LBF->set_par( LBF->int_par_is( intMyParam ) , value );
  *
  * (assuming the enum value intMyParam to correspond to the string name
  * "intMyParam" as customary) or
  *
  *     LBF->inner_Solver()->set_par( intMyParam , value );
  *
  * (except inner_Solver() is protected, so this is only possible from a
  * derived class). In both cases one has to know that it is using a
  * LagBFunction, but this is not a big deal since using of an explicit
  * index (intMyParam) implies compile-time knowledge of the specific solver
  * one is using (in this case, a specific inner Solver inside a
  * LagBFunction).
  *
  * However, this mechanism has a consequence:
  *
  *     THE PARAMETER INDICES CHANGE MEANING IF THE TYPE OF THE INNER Solver
  *     CHANGES
  *
  * which happens changing intInnrSlvr. Hence, if one wants to change the
  * inner Solver and configure it, it should first do the change and then set
  * the parameters (which is logically required anyway). This is why in
  * set_ComputeConfig() first it is checked if "intInnrSlvr" changes, and
  * only after this is acted upon the standard
  * ThinComputeInterface::set_ComputeConfig() is called to do the bulk of the
  * work.
  *
  * LagBFunction also uses the f_extra_Configuration field of the provided
  * ComputeConfig. That field, if non-nullptr, is assumed to be:
  *
  * - either (a pointer to) a
  *
  *     SimpleConfiguration< std::pair< Configuration * , Configuration * > >
  *
  *   in which case, f_extra_Configuration->f_value.first is assumed to be a
  *   BlockSolverConfig *, and f_extra_Configuration->f_value.second is
  *   assumed to be a BlockConfig *
  *
  * - or a BlockConfig *
  *
  * - or a BlockSolverConfig *
  *
  * Note that passing nullptr resets the inner Block, as does passing a
  * non-nullptr scfg with a nullptr f_extra_Configuration if scfg->f_diff ==
  * false.  Also, if a pair of Configuration * is passed, any one of those is
  * nullptr and scfg->f_diff == false, then the corresponding part of the
  * inner Block (BlockConfig or BlockSolverConfig) is reset.
  *
  * These are used to configure the inner Block of the LagBFunction. Note that
  * exception will be thrown if any of the non-null pointers turns out not to
  * be of the right type.
  *
  * The parameters meant for the inner Solver are not given to it at once:
  * they are kept, and compute() gives them to it. The LagBFunction keeps all
  * those that have been given, so that a new inner Solver (a different
  * intInnrSlvr, a new BlockSolverConfig, the one of
  * set_lazy_inner_BlockSolverConfig()) gets them all at its first compute(),
  * with the ones that it does not know ignored, while the same inner Solver
  * only gets those that have changed since the last compute(). A parameter
  * given by index before there is an inner Solver to give its name is kept
  * by index and translated into its name as soon as there is one, and one
  * given by a name that neither the LagBFunction nor C05Function know while
  * there is no inner Solver, or while that of a BlockSolverConfig given to
  * set_lazy_inner_BlockSolverConfig() is still to come, is kept by name: if
  * it does not know it, the inner Solver ignores it when scfg->relax() ==
  * true, while an exception is thrown when there is one, as it would be had
  * it been there [see name_idx_pars()]; until compute() has given it,
  * get_*_par() return the value given and not that of the inner Solver. A
  * "factory reset" (scfg == nullptr, or scfg->diff() == false) forgets what
  * was given before, so that a new inner Solver keeps the values that its
  * BlockSolverConfig has given it, while the current one is given back the
  * defaults. */

 void set_ComputeConfig( const ComputeConfig * scfg = nullptr ) override;

/*--------------------------------------------------------------------------*/
 /// give a BlockSolverConfig for the inner Block, applied at first compute()
 /** Gives the LagBFunction a BlockSolverConfig for the inner Block that is
  * not apply()-ed now, but only the first time compute() is called; thus,
  * if the LagBFunction is never compute()-d (say, because its inner Block
  * is handled by the caller in some other way) no Solver is ever registered
  * to the inner Block. apply_lazy_inner_BlockSolverConfig() applies it
  * before that. The LagBFunction takes ownership of bsc.
  *
  * When compute() applies it, bsc is apply()-ed in additive mode
  * [see BlockSolverConfig::eAddMode], so that the Solver it names are
  * registered in addition to those the inner Block may already have, and
  * intInnrSlvr is set to the first Solver it has registered. bsc is then
  * kept clear()-ed, and apply()-ing it removes exactly the Solver it has
  * registered [see BlockSolverConfig::apply()]: this is done when the
  * LagBFunction is destroyed, its inner Block changes, or this method is
  * called again. In particular, calling it with nullptr un-does the current
  * one, if it has been applied, and deletes it.
  *
  * Parameters of the inner Solver set by index (i.e., those with index >=
  * intLastLagBFPar) before the BlockSolverConfig is applied are kept by
  * index, and translated into their names by the inner Solver that it
  * installs, even if the inner Block has a Solver already, which may give
  * another name to the same index [see naming_Solver()]; those given by a
  * name that the LagBFunction does not know are kept by name even if the
  * inner Block has a Solver that does not know it either [see
  * set_ComputeConfig()]. */

 void set_lazy_inner_BlockSolverConfig( BlockSolverConfig * bsc );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// applies the BlockSolverConfig that is waiting for the first compute()
 /** Applies the BlockSolverConfig of set_lazy_inner_BlockSolverConfig() as
  * the first compute() does, or does nothing if none is waiting.
  *
  * Whoever owns the inner Block during compute(), and lends its identity to
  * the LagBFunction for this, has to call it before locking the inner Block:
  * set_id() gives the identity only to the Solver already registered, and
  * one registered later may fail to lock the inner Block. */

 void apply_lazy_inner_BlockSolverConfig( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// tells if a BlockSolverConfig is waiting for the first compute()
 /** Returns true if a BlockSolverConfig has been given with
  * set_lazy_inner_BlockSolverConfig() and not applied since, i.e., if the
  * Solver that it names are not registered to the inner Block yet. */

 bool lazy_inner_BlockSolverConfig_pending( void ) const {
  return( f_lBSC && ( ! f_lBSC_on ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// set the ostream for the log of the inner Solver
 /** Sets the ostream upon which the inner Solver logs [see
  * Solver::set_log()]: it is given now to the inner Solver, if there is
  * one and no BlockSolverConfig of set_lazy_inner_BlockSolverConfig() is
  * still to be applied, and then to any new inner Solver by the first
  * compute() that uses it, as the one that such a BlockSolverConfig
  * registers, before the parameters, so that a strLogFileName among them
  * prevails. Passing nullptr makes the inner Solver mum, the current one and
  * the new ones; until this is called, the log of the inner Solver is left
  * as it is. */

 void set_inner_log( std::ostream * log_stream = nullptr ) {
  f_inner_log = log_stream;
  f_inner_log_set = true;
  if( auto is = naming_Solver() )
   is->set_log( f_inner_log );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the ostream given to set_inner_log(), nullptr if none

 [[nodiscard]] std::ostream * get_inner_log( void ) const {
  return( f_inner_log );
  }

/*--------------------------------------------------------------------------*/
 /// load a LagBFunction out of an istream - not implemented yet

 void load( std::istream & input , char frmt = 0 ) override {
  // input >> LPMaxSz;
  // input >> GPMaxSz;
  // input >> AAccLin;
  // input >> RAccLin;
  throw( std::logic_error( "LagBFunction::load not implemented yet" ) );
  }

/*--------------------------------------------------------------------------*/

 /// de-serialize a LagBFunction out of netCDF::NcGroup
 /** De-serialize a LagBFunction out of netCDF::NcGroup, in the format
  * described in serialize(). Whatever the LagBFunction had is removed first,
  * the inner Block included, and the functions g_i( x ) of the Lagrangian
  * term are read but kept waiting for their y: the LagBFunction has no
  * active Variable until set_variables() gives them. As set_inner_block()
  * and set_dual_pairs(), this is supposed to be called before the
  * LagBFunction gets an Observer, as it issues no Modification. */

 void deserialize( const netCDF::NcGroup & group ) override;

/** @} ---------------------------------------------------------------------*/
/*---------------------- METHODS FOR EVENTS HANDLING -----------------------*/
/*--------------------------------------------------------------------------*/
/** @name Set event handlers
 *
 * Since LagBFunction basically only acts as a "front end" for the "inner
 * Solver" that actually compute()s the Lagrangian function, it does not
 * handle the events itself; rather, it passes them through to the "true"
 * Solver, save those of event_type_LagBF, which concern the global pool of
 * the LagBFunction itself.
 *
 *  @{ */

 EventID set_event_handler( int type , EventHandler && event ) override {
  if( type == eColumnPurged ) {  // a free position, or a new one
   EventID id = 0;
   while( ( id < v_purged_handlers.size() ) && v_purged_handlers[ id ] )
    ++id;
   if( id == std::numeric_limits< EventID >::max() )
    throw( std::invalid_argument( "LagBFunction::set_event_handler: too "
				  "many handlers of eColumnPurged" ) );
   if( id == v_purged_handlers.size() )
    v_purged_handlers.emplace_back();
   v_purged_handlers[ id ] = std::move( event );
   return( id );
   }
  if( auto is = inner_Solver() )
   return( is->set_event_handler( type , std::move( event ) ) );
  throw( std::logic_error(
      "LagBFunction::set_event_handler: inner Solver not available yet" ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void reset_event_handler( int type , EventID id ) override {
  if( type == eColumnPurged ) {
   if( ( id >= v_purged_handlers.size() ) || ( ! v_purged_handlers[ id ] ) )
    throw( std::invalid_argument( "LagBFunction::reset_event_handler: "
				  "wrong handler of eColumnPurged" ) );
   v_purged_handlers[ id ] = EventHandler();
   while( ( ! v_purged_handlers.empty() ) && ( ! v_purged_handlers.back() ) )
    v_purged_handlers.pop_back();
   return;
   }
  if( auto is = inner_Solver() )
   is->reset_event_handler( type , id );
  else
   throw( std::logic_error(
    "LagBFunction::reset_event_handler: inner Solver not available yet" ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// take the Solution that is being purged from the global pool
 /** To be called by a handler of eColumnPurged: returns the element of the
  * global pool that is being deleted, whose Solution then belongs to the
  * caller; a second call (or one outside the handler) returns an element
  * with no Solution. */

 gpool_el release_current_purged_solution( void ) noexcept {
  return( std::exchange( f_purged , gpool_el{} ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// put back in the global pool the given (purged) Solution
 /** Puts each element of \p sols with a Solution in a free position of the
  * global pool, the LagBFunction taking ownership of the Solution, and
  * tells the Observer (if any, and as \p issueMod says) about all of them
  * with one C05FunctionMod of type GlobalPoolAdded. Throws if the global
  * pool has not enough free positions.
  *
  * Between the purge of an element and this call the inner Block may have
  * changed (its costs, the weights or the constant of its Objective, its
  * Variable and Constraint, the fixings of its Variable), and the element,
  * being out of the global pool, has followed none of these changes, so
  * that its linearization may no longer be valid. Hence each element is
  * handled as follows [see gpool_el::cost_epoch and struct_epoch]:
  *
  * - one that has missed an addition or removal of Variable or Constraint
  *   is deleted, as its Solution no longer fits the inner Block;
  *
  * - a point (not convexified) is written in the inner Block, with its dual
  *   values kept [see global_pool_to_block()], and its constant and
  *   subgradient caches are computed again there, which is exact whatever
  *   has changed; it is deleted if a Variable fixed at another value stops
  *   the write;
  *
  * - a convexified one, whose constant is not that of the point it holds
  *   but comes from the points it combines (or from the inner Solver), and
  *   so cannot be computed again, is kept as it is if no constant of the
  *   global pool has changed since its purge and its point can be written
  *   in the inner Block, and it is deleted otherwise.
  *
  * The feasibility of the element is not checked otherwise: the feasible
  * region is assumed to be again the one it was when the element left the
  * pool, minus the fixings that the write catches, as when the fixings and
  * unfixings are undone in reverse order, which is what
  * LagrangianDualRelaxationSolver does under BranchAndXSolver; in
  * particular, a point that is not integer, which the check of the purge
  * deletes, is kept. */

 void restore_purged_solutions( v_gpool_el && sols ,
				ModParam issueMod = eModBlck );

/** @} ---------------------------------------------------------------------*/
/*----------------- METHODS FOR MANAGING THE "IDENTITY" --------------------*/
/*--------------------------------------------------------------------------*/
/** @name Managing the "identity" of the LagBFunction
 *
 * Actually implement the methods of ThinComputeInterface relative to
 * temporarily changing the "identity" of the LagBFunction.
 *
 *  @{ */

 /// set the "identity" of the LagBFunction
 /** Actually implement the ThinComputeInterface::set_id() by setting the
  * f_id member of the LagBFunction class, which is initialized with "this"
  * in the constructor. LagBFunction always uses f_id to try to "lock and
  * own" the Block. This method allows to change f_id ("lend another
  * identity"); when called with nullptr argument, the id() is reset to the
  * default "this". Also, if the inner Block is set and has registered
  * Solver, their identity is also set (or reset) in anticipation that they
  * also may have to lock() the inner Block during their line of work. */

 void set_id( void * id = nullptr ) override {
  if( f_id == id )  // nothing to do
   return;          // silently (and cowardly) return

  f_id = id ? id : this;

  // propagate downwards the id change
  if( ! v_Block.empty() )
   Solver::lend_id( v_Block.front()->get_registered_solvers() , id );
  }

/** @} ---------------------------------------------------------------------*/
/*---------------- METHODS FOR MODIFYING THE LagBFunction ------------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for modifying the LagBFunction
 *
 * Methods to add ar delete Lagrangian pairs < y , g( x ) >, i.e., active
 * Variable of the LagBFunction. Note that there are no explicit methods
 * to *modify* the g_i( x ) in the current Lagrangian terms because this can
 * be done by acquiring the pointer to the corresponding Function (currently
 * necessarily a LinearFunction) and directly modifying it.
 *
 *  @{ */

 /// add new Lagrangian pairs < y , g( x ) > (hence, active Variable)
 /** This method adds a bunch of new Lagrangian pairs < y , g( x ) > to the
  * existing ones, thereby increasing the number of the active [Col]Variable
  * of the LagBFunction.
  *
  * The parameter issueMod decides if and how the C05FunctionModVarsAddd is
  * issued, as described in Observer::make_par(); note that a Lagrangian
  * function is strongly quasi-additive. */

 void add_dual_pairs( v_dual_pair && lp , ModParam issueMod = eNoBlck );

/*--------------------------------------------------------------------------*/
 /// sets the latent coefficients of the Lagrangian term of a multiplier
 /** Sets to \p coeffs the latent coefficients of the Lagrangian term of the
  * multiplier \p y, i.e., the pairs ( j , a ), sorted by j, of the latent
  * entities j of the inner Block [see Block::get_latent_coefficients()]
  * whose Variable, once created, would have coefficient a in the relaxed
  * constraint of \p y; an empty \p coeffs removes them. Each time the
  * Lagrangian costs are computed, the inner Block is given those of its
  * latent entities, i.e., for each j the sum of y a over the multipliers,
  * divided by the weight of its Objective as the Lagrangian costs of its
  * Variable are [see Block::set_latent_costs()], so that its Solver looks
  * at all its problem while its formulation has only a part of it. A
  * multiplier that is not, or no longer, the one of a Lagrangian term is
  * ignored.
  *
  * The value of a latent entity in a solution of the inner Block cannot
  * enter the linearizations, which are read from the Variable: a solution
  * with any latent entity at a nonzero value [see
  * Block::get_latent_solution()] makes the linearization methods throw, and
  * it is meant to be turned into Variable first, as BundleSolver does for
  * an easy component that it evaluates as a hard one [see intDoEasy]. */

 void set_latent_terms( ColVariable * y ,
                        std::vector< std::pair< Index , double > > && coeffs );

/*--------------------------------------------------------------------------*/
 /// moves on their new Variable the latent coefficients of opened entities
 /** Reads from the inner Block the latent entities that have got their
  * Variable [see Block::get_latent_opened()], and for each of them, j with
  * Variable x, and each latent coefficient ( j , a ) of the term of a
  * multiplier y, adds ( x , a ) to that term, i.e., to the LinearFunction
  * of the dual pair of y, which issues the Modification that any other
  * addition to it does; j is then no longer latent. Returns the
  * multipliers whose term has changed, sorted by address, for whoever has
  * to follow the change at once, e.g., the master problem of a bundle
  * method for which this is an easy component [see intDoEasy]. */

 std::vector< ColVariable * > latent_to_terms( void );

/*--------------------------------------------------------------------------*/
 /// true if any latent coefficient has ever been set
 /** True if set_latent_terms() has ever been given any coefficient, i.e.,
  * if the abstract representation of the inner Block is a restriction of
  * its problem, which it stays when its latent entities have all become
  * Variable: what is computed out of that representation alone (e.g., a
  * bound of the problem from the bounds of its Variable) is not about the
  * whole problem. */

 [[nodiscard]] bool has_latent_entities( void ) const {
  return( f_latent_seen );
  }

/*--------------------------------------------------------------------------*/
 /// remove the i-th Lagrangian term < y_i , g_i( x ) > from the LagBFunction
 /** Remove the i-th Lagrangian term < y_i , g_i( x ) > from the LagBFunction,
  * i.e., its i-th "active" Variable. If there is no Variable with the given
  * index, an exception is thrown.
  *
  * The parameter issueMod decides if and how the C05FunctionModVarsRngd is
  * issued, as described in Observer::make_par(); Note that a LagBFunction is
  * strongly quasi-additive. */

 void remove_variable( Index i , ModParam issueMod = eModBlck ) override;

/*--------------------------------------------------------------------------*/
 /// remove a range of Lagrangian terms from the LagBFunction
 /** Remove Lagrangian terms < y_i , g_i( x ) > with range.first <= i <
  * range.second from the LagBFunction, i.e., the corresponding range of
  * the "active" Variable.
  *
  * The parameter issueMod decides if and how the C05FunctionModVarsRngd is
  * issued, as described in Observer::make_par(); Note that a LagBFunction is
  * strongly quasi-additive. */

 void remove_variables( Range range , ModParam issueMod = eModBlck ) override;

/*--------------------------------------------------------------------------*/
 /// remove a subset of Lagrangian terms from the LagBFunction
 /** Remove the Lagrangian terms \f$ \langle y_i , g_i( x ) \rangle \f$ with
  * i in subset from the LagBFunction, i.e., the corresponding subset of the
  * "active" Variable.
  * If \p nms.empty(), then *all* the Lagrangian terms ("active" Variable) are
  * removed. \p ordered tells if \p nms is already ordered in increasing
  * sense.
  *
  * The parameter issueMod decides if and how the C05FunctionModVarsSbst is
  * issued, as described in Observer::make_par(); Note that a LagBFunction is
  * strongly quasi-additive. */

 void remove_variables( Subset && nms , bool ordered = false ,
			ModParam issueMod = eModBlck ) override;

/*--------------------------------------------------------------------------*/
 /// writes the solution of the last compute() into the inner Block
 /** Writes into the Variable of the inner Block the solution (or the
  * direction) that the inner Solver has found in the last compute(), unless
  * they hold it already. It is what get_linearization_coefficients() and
  * get_linearization_constant() do for the last computed linearization, for
  * whoever wants the solution and not the linearization, say to have the
  * inner Block generate what its abstract representation lacks to describe
  * it [see Block::generate_dynamic_variables()]. */

 void solution_to_block( void ) {
  last_solution_to_block( "solution_to_block" );
  }

/*--------------------------------------------------------------------------*/
 /// tells if the last compute() was done at the current point
 /** Returns true if compute() has been called, and each of the active
  * Variable of the LagBFunction has now the value it had then, i.e., if what
  * the inner Solver holds (say, its dual solution) belongs to the current
  * point; false otherwise, and in particular if the active Variable have
  * changed since. A Solver evaluating the LagBFunction at several points
  * (e.g., a bundle method) need not have done it last at the point it
  * returns, and whoever reads out of the inner Solver something that must
  * be of that point [see LagrangianDualSolver::get_dual_solution()] uses
  * this to know whether the inner Block must be solved again there. */

 bool computed_at_current_point( void ) const {
  if( v_y_computed.size() != LagPairs.size() )
   return( false );
  for( Index i = 0 ; i < LagPairs.size() ; ++i )
   if( ( v_y_computed[ i ].first != LagPairs[ i ].first ) ||
       ( v_y_computed[ i ].second != LagPairs[ i ].first->get_value() ) )
    return( false );
  return( true );
  }

/*--------------------------------------------------------------------------*/
 /// the entries of the global pool moved to new sides, since construction
 /** Returns how many times an entry of the global pool has been moved to
  * the new sides of the inner Block and kept, its linearization recomputed
  * [see intPoolSides], since the LagBFunction was constructed. */

 [[nodiscard]] unsigned long get_pool_moved( void ) const {
  return( f_pool_moved );
  }

/*--------------------------------------------------------------------------*/
 /// the entries of the global pool deleted by a change of the inner Block
 /** Returns how many entries of the global pool the LagBFunction has
  * deleted, since it was constructed, because a Modification of the inner
  * Block made them invalid: those that the change makes infeasible, among
  * which those that a change of the sides alone could not move [see
  * intPoolSides], those that cannot follow a Variable or a Constraint added
  * or removed [see Solution::adapt()], all of them under intNoSol, and
  * those whose constant cannot follow a change of the quadratic costs [see
  * intPoolQuadMem] or of the weight of an Objective [see BlockWeightMod].
  * The entries that the Solver deletes, by delete_linearization(),
  * delete_linearizations() or a smaller intGPMaxSz, are not counted. */

 [[nodiscard]] unsigned long get_pool_purged( void ) const {
  return( f_pool_purged );
  }

/*--------------------------------------------------------------------------*/
 /// stores the Solution in position i of the global pool to the Block
 /** Given a position \p i into the global pool, writes back the corresponding
  * Solution into the Block. Only the value of the Variable is the entry's:
  * the Solution of the pool is the one the inner Block hands out [see
  * store_linearization()], which may also carry the dual values of its
  * Constraint, but the inner Solver is only asked for its primal solution,
  * and those were never computed for the entry. The dual values the Block
  * holds, say those that a get_dual_solution() has just written there, are
  * therefore kept [see Solver::get_var_solution()]: they are read before the
  * write and written back after it, which is done for every Constraint that
  * RowConstraintSolution can read, and skipped (the Solution of the pool
  * then being written whole) for a Block having any other. */

 void global_pool_to_block( Index i );

/*--------------------------------------------------------------------------*/
 /// checks a Solution of the global pool against the inner Block
 /** Asks the inner Block if what sol holds is still feasible for it. Whether
  * that is a solution or a direction sol says itself [see
  * Solution::is_direction()], one method answering for both cases; note that
  * the Solution need not be written in the Block, whether it is being the
  * Block's business [see Block::is_sol_feasible() and
  * Block::is_sol_feasible_physical()].
  *
  * An entry that cannot be checked is declared not feasible: a Block that
  * does not know what a direction of its own is cannot say anything about
  * one [see Block::has_directions()], and keeping an entry that may be
  * wrong costs a wrong answer, while dropping one that was right costs the
  * work of finding it again. */

 bool check_Solution( Solution * sol ) {
  auto blck = v_Block.front();
  if( sol->is_direction() && ( ! blck->has_directions() ) )
   return( false );
  const bool feas = blck->is_sol_feasible( sol , f_chk_cfg );

  // a Block that is not physical answers by writing sol in its Variable and
  // putting back what was there, which is only as complete as the Solution
  // it hands out: what the Block holds is no longer known to be the entry
  // that was written in it
  if( ! blck->is_sol_feasible_physical() )
   LastSolution = g_pool.size();

  return( feas );
  }

/*--------------------------------------------------------------------------*/
 /// returns the objective of the inner Block to its "pristine" state
 /** This method removes the effect of all the Lagrangian terms from the
  * Objective of the inner Block, which is basically equivalent to forcing
  * all the y to be 0 (but without explicitly changing their value, which is
  * not something LagBFunction is supposed to do since they are not its
  * Variable). This supposedly returns the inner Block to a state completely
  * equivalent to its "initial" one.
  *
  * Note: this is not necessarily true. In fact, the Objective of the inner
  * Block may have "extra" active Variable that were not initially present,
  * save with a 0 coefficient. We are implicitly assuming that this difference
  * is irrelevant "to the outside", which is a somewhat reasonable but not
  * completely watertight assumption. */

 void cleanup_inner_objective( void );

/** @} ---------------------------------------------------------------------*/
/*-------------------- Methods for handling Modification -------------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for handling Modification
 *  @{ */

 /// handles Modification issued to the LagBFunction as a Block
 /** Modification reaching the LagBFunction can only be originated by its
  * only inner Block, and will be treated in an highly non-standard way:
  *
  * - There cannot be Solver attached to LagBFunction as a Block,
  *   LagBFunction as a Block has no father Block, and it makes no sense to
  *   open a channel on LagBFunction as a Block (since if a channel is
  *   needed, it can be opened directly on the inner Block); thus, it makes
  *   no sense call Block::add_Modification() to pass the Modification to the
  *   registered Solver and/or to the father Block and/or to open a channel.
  *
  * - The Modification as and of itself will not "exit" LagBFunction;
  *   rather, it can be converted in appropriate [C05]FunctionMod that will
  *   be issued to the Observer of LagBFunction.
  *
  *     FOR LACK OF A WAY TO DO DIFFERENTLY, ANY SUCH Modification WILL BE
  *     ISSUED ASSUMING THE STANDARD eModBlck TYPE, WITH concerns_Block() ==
  *     true AND THE DEFAULT CHANNEL (this could be a case where "hijacking"
  *     the default channel may be useful)
  *
  *     FOR THE EXCESSIVE RIGIDITY OF THE CURRENT Modification SYSTEM
  *     (OR, PERHAPS BETTER, ITS LACK OF GENERAL INFORMATION), ONLY THE
  *     "ABSTRACT" Modification COMING OUT OF THE INNER Block CAN BE
  *     PROCESSED, THE OTHER ONES BEING IGNORED. THIS IS CLEARLY AN
  *     ISSUE IF THE CHANGES IN THE INNER Block ONLY RESULT IN "PHYSICAL"
  *     Modification BEING ISSUED (this will be improved upon by the
  *     planned re-haul of the Modification system).
  *
  * - Most of the changes made to the inner Block result in a C05FunctionMod
  *   (actually, LagBFunctionMod) with type() == GlobalPoolRemoved because
  *   they mess up with feasibility of the previous solutions / directions.
  *   Thus, there is a risk of a long stream of basically identical
  *   Modification to be produced, which is clearly useless. It would be
  *   nice to be able to "wait until the last Modification is received and
  *   answer only once", but there is no way to know when the "last
  *   Modification" will happen.
  *
  *   However, some degree of aggregation indeed happens when the original
  *   Modification are bunched together in a GroupModification, because in
  *   this case only one LagBFunctionMod is produced for them all. Hence
  *
  *     IF MANY CHANGES ARE MADE TO THE INNER Block, IT IS MOST DEFINITELY
  *     A GOOD IDEA TO BUNCH AS MANY AS POSSIBLE OF THE CORRESPONDING
  *     Modification INTO AS FEW AS POSSIBLE GroupModification
  *
  *   in order to reduce the number of produced LagBFunctionMod.
  *
  * - Each Solution of the global pool is adapted [see Solution::adapt()] to
  *   every Modification that adds or removes Variable or Constraint of the
  *   inner Block [see Modification::changes_structure()], abstract or
  *   physical, issued alone or nested at any depth in a GroupModification,
  *   in the order they have been issued, and before it is checked for
  *   feasibility; one that cannot be adapted is deleted, since what it
  *   holds only fits the inner Block as it was. Its values are then never
  *   written on the Variable that have taken the place of the removed ones.
  *
  * - If the intNoSol parameter is set to nonzero (true), then basically all
  *   changes made to the inner Block will result in a C05FunctionMod
  *   (actually, LagBFunctionMod) with type() == GlobalPoolRemoved and
  *   which().empty() meaning that all the global pool need be reset since
  *   there is no way of checking if the previous Solution are still
  *   feasible. */

 void add_Modification( sp_Mod mod , ChnlName chnl = 0 ) override;

/*--------------------------------------------------------------------------*/
 /// the LagBFunction "is always listening"
 /** In principle, a Block "is listening" only if some Solver is registered to
  * it or to one of its ancestors (cf. Block::anyone_there()). However, a
  * LagBFunction uses the Modification from its inner Block to keep its own
  * data structures up to date (the CostMatrix that stores the original costs,
  * and the global pool of linearizations), *independently* of whether some
  * Observer is "listening" to the LagBFunction. For this to happen, those
  * Modification must be issued by the inner Block (and Function) even when
  * no Solver is (yet) registered to the LagBFunction: a typical case is the
  * cost of the inner Block being changed (by whatever external agent owns it)
  * while the LagBFunction is still being constructed, before any Solver is
  * attached to it. To force this, LagBFunction "is always listening", much
  * like FRealObjective and FRowConstraint do for the Function they contain.
  * This may cause some Modification to be issued even if no-one external is
  * listening, but that is a (minor) price for correctness. Note this only
  * concerns the Modification produced by the inner Block; the one that
  * the LagBFunction itself produces (as a Function) still depend on the
  * anyone_there() of its own Observer, so that the day a finer mechanism
  * replaces this one, that case will still behave correctly. */

 [[nodiscard]] bool anyone_there( void ) const override { return( true ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the kinds of Modification of the inner Block the LagBFunction reads
 /** The LagBFunction reads of the inner Block only what it needs to keep its
  * data structures up to date [see anyone_there()], so that what nobody
  * else reads need not be issued [see Observer::issue_mod()]:
  *
  * - the abstract Modification of the Objective (eModObj), which keep the
  *   CostMatrix in step, and those of the set of the Variable (eModVarSet),
  *   which the Function of the Objective issues when its Variable change;
  *
  * - the physical Modification (eModPhys), which say how the feasible
  *   region of the inner Block changes, since the abstract representation
  *   of its static Constraint may not be there;
  *
  * - those of the set of the Constraint (eModCnsSet), since the dynamic
  *   Constraint, e.g., the cuts, are only in the abstract representation;
  *
  * - the Modification of the Variable (eModVarData and eModVarType), whose
  *   fixing and integrality may take away the feasibility of the Solution
  *   in the global pool.
  *
  * The abstract Modification of the sides and of the coefficients of the
  * Constraint are not read, hence an inner Block that has no other use for
  * them need not issue them; those that come anyway are dealt with through
  * what they say of themselves [see Modification::changes()]. An inner
  * AbstractBlock reads them anyway, its abstract representation being its
  * physical one [see AbstractBlock::concerned()]. */

 [[nodiscard]] Modification::ModConcern concerned_by( void ) const override {
  return( Modification::eModPhys | Modification::eModObj |
	  Modification::eModCnsSet | Modification::eModVarSet |
	  Modification::eModVarData | Modification::eModVarType );
  }

/** @} ---------------------------------------------------------------------*/
/*---------- METHODS FOR PRINING/SAVING THE DATA OF THE LagBFunction -------*/
/*--------------------------------------------------------------------------*/
/** @name Saving the data of the LagBFunction
 *  @{ */

 using Block::print;  // restore the hidden overloaded methods

 /// printing very basic information about the LagBFunction

 void print( std::ostream & output , char vlvl = 0 ) const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// serialize a LagBFunction into a netCDF::NcGroup
 /** Serialize a LagBFunction into a netCDF::NcGroup. Note that, LagBFunction
  * being both a Function and a Block, the netCDF::NcGroup will have to have
  * the "standard format of a :Block", meaning whatever is managed by the
  * serialize() method of the base Block class, plus the
  * LagBFunction-specific data with the following format, which writes the
  * Lagrangian term < y , g( x ) > as g( x ) = A x + b with A in the sparse
  * format of the matrix of a BendersBFunction, the columns being given by
  * AbstractPath rather than by index:
  *
  * - The dimension "NumVar" containing the number n of Lagrangian terms,
  *   i.e., of rows of A, i.e., of active Variable y. This dimension is
  *   optional; if it is not provided, then 0 is assumed. As for any
  *   :Function, the active Variable y themselves are not part of the format
  *   [see set_variables()].
  *
  * - The dimension "NumNonzero" containing the number of the coefficients
  *   of A, i.e., of the terms of the n LinearFunction g_i( x ) together.
  *   This dimension is optional; if it is not provided, then 0 is assumed.
  *
  * - The variable "NumNonzeroAtRow", of type netCDF::NcUint and indexed over
  *   the dimension "NumVar": NumNonzeroAtRow[ i ] is the number of terms of
  *   g_i( x ). This variable is optional only if NumNonzero == 0.
  *
  * - The variable "A", of type netCDF::NcDouble and indexed over the
  *   dimension "NumNonzero", containing the coefficients of the terms, those
  *   of g_0( x ) first, then those of g_1( x ), and so on. This variable is
  *   optional only if NumNonzero == 0.
  *
  * - The group "AbstractPath", containing the description of a vector of
  *   NumNonzero AbstractPath [see AbstractPath::serialize()]: the k-th is
  *   the path to the ColVariable of the k-th term, taken with respect to the
  *   inner Block (i.e., the inner Block is the reference Block of the path).
  *   This group is optional only if NumNonzero == 0.
  *
  * - The variable "b", of type netCDF::NcDouble and indexed over the
  *   dimension "NumVar", containing the constant terms of the g_i( x ). This
  *   variable is optional; if it is not provided, then b = 0 is assumed.
  *
  * - The group "Block", containing the description of the inner Block, with
  *   the costs of its Objective being the original ones, i.e., without the
  *   Lagrangian term. This group is mandatory.
  *
  * The Lagrangian term written is the one of set_dual_pairs() [or
  * set_variables()], or else the one deserialize() has read that has not
  * been given its y yet. */

 void serialize( netCDF::NcGroup & group ) const override;

/** @} ---------------------------------------------------------------------*/
/*--------- METHODS DESCRIBING THE BEHAVIOR OF THE LagBFunction ------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods describing the behavior of the LagBFunction
 *  @{ */

 /// tells whether a linearization is available
 /** A diagonal linearization is c x^* + y ( A x^* + b ), with x^* the
  * solution of the inner Solver: it bounds the Lagrangian function from
  * above (for a minimization inner Block) only if x^* is feasible, hence it
  * is available only if the inner Solver has a solution and says that it is
  * feasible [see Solver::is_var_feasible()]. An inner Solver that stops
  * before optimality may have neither: say, a LagrangianDualSolver stopped
  * at a target has a convexified solution that violates the relaxed
  * Constraint, and then there is no linearization. A vertical one is
  * available if the inner Solver has an unbounded direction. */

 bool has_linearization( bool diagonal = true ) override;

/*--------------------------------------------------------------------------*/

 bool compute_new_linearization( bool diagonal = true ) override;

/*--------------------------------------------------------------------------*/

 void store_linearization( Index name , ModParam issueMod = eModBlck  )
  override;

/*--------------------------------------------------------------------------*/

 bool is_linearization_there( Index name ) const override {
  if( name >= g_pool.size() )
   throw( std::invalid_argument(
       "LagBFunction::is_linearization_there: invalid linearization name" ) );
  return( g_pool[ name ].sol );
  }

/*--------------------------------------------------------------------------*/

 bool is_linearization_vertical( Index name ) const override {
  if( name >= g_pool.size() )
   throw( std::invalid_argument(
     "LagBFunction::is_linearization_vertical:invalid linearization name" ) );
  return( ! g_pool[ name ].varsol );
  }

/*--------------------------------------------------------------------------*/

 void store_combination_of_linearizations(
		           c_LinearCombination & coefficients , Index name  ,
		           ModParam issueMod = eModBlck ) override;

/* - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -  */

 void set_important_linearization( LinearCombination && coefficients )
  override { zLC = std::move( coefficients ); };

/*--------------------------------------------------------------------------*/

 c_LinearCombination & get_important_linearization_coefficients( void )
  const override { return( zLC ); }

/*--------------------------------------------------------------------------*/

 void delete_linearization( Index name , ModParam issueMod = eModBlck )
  override;

/*--------------------------------------------------------------------------*/

 void delete_linearizations( Subset && which , bool ordered = true ,
			     ModParam issueMod = eModBlck ) override;

/*--------------------------------------------------------------------------*/
 /// compute the LagBFunction
 /** Compute the LagBFunction: this amounts at computing the Lagrangian costs
  * and changing the costs in the inner Block accordingly (if the Lagrangian
  * variables have changed, i.t., \p changedvars == true), and then using the
  * specified Solver attached to the inner Block to solve it.
  *
  * Note that LagBFunction "stealthily" adds [Col]Variable to the Objective
  * of the inner Block in case there are Lagrangian terms involving some
  * [Col]Variable that does not naturally belong there. If some Modification
  * causing new [Col]Variable to be thusly added is received from the inner
  * Block, the information corresponding to the [Col]Variable is stored, and
  * the actual addition to the Objective of the inner Block is done in the
  * next call to compute(), just before computing the new Lagrangian costs. */

 int compute( bool changedvars = true ) override;

/*--------------------------------------------------------------------------*/
 /// ensure that the Objective of the inner Block is up-to-date
 /** LagBFunction "stealthily" adds [Col]Variable to the Objective of the
  * inner Block in case there are Lagrangian terms involving some
  * [Col]Variable that does not naturally belong there. If some Modification
  * causing new [Col]Variable to be thusly added is received from the inner
  * Block, the information corresponding to the [Col]Variable is stored, and
  * the actual addition to the Objective of the inner Block is only
  * *automatically* done in the next call to compute(). However, the user of
  * the LagBFunction may actually "look" at the inner Block, which is the
  * "physical representation" of the LagBFunction, rather than relying on
  * the LagBFunction to produce the function values and linearizations (which
  * are the "abstract representation"); see also the comments to
  * silence_inner_Modification(). Such a user may never call compute(), and
  * therefore never have the chance for the necessary [Col]Variable to be
  * "stealthily" added to the Objective of the inner Block. This method
  * ensures that the latter is, in fact, done. */

 void apply_obj_Modification( void ) {
  if( ( ! v_tmpCP.empty() ) && flush_v_tmpCP() )
   v_Block.front()->unlock( this );
  }

/*--------------------------------------------------------------------------*/
 /// returns the value of the Function
 /** It returns the value of the Function that was computed in the most recent
  * call to compute(); if the latter has never been invoked, then the value
  * returned by this method is meaningless.
  *
  * If (B) is computed with a low accuracy and the function value lays in an
  * interval, the upper estimate shall be returned if the function is convex,
  * i.e., (B) is a maximization problem, while the lower estimate is returned
  * otherwse (the function is concave, i.e., (B) is a minimization problem).
  *
  * The rationale for this choice is that the Lagrangian function is typically
  * used to compute bounds on the original problem, which is a maximization if
  * and only if (B) is. Thus, the bound is an upper bound if and only if (B)
  * is a maximization, i.e., the function is convex. In order to guarantee
  * that the value returned by the function is a valid upper bound, one
  * needs to return an upper estimate of it (the converse for a minimization
  * problem). */

 FunctionValue get_value( void ) override {
  return( is_convex() ? get_upper_estimate() : get_lower_estimate() );
  }

/* - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns a lower estimate of the value of the Function
 /** The lower bound of the inner Solver times the weight W of the Objective
  * of the inner Block [see v_ObjW], plus y b; - INF with no inner Solver,
  * nothing being known of the value. */

 FunctionValue get_lower_estimate( void ) override {
  if( auto is = inner_Solver() ) {
   auto lb = is->get_lb();
   if( lb == - Inf< FunctionValue >() )
    return( lb );
   else {
    if( std::isnan( f_yb ) )
     throw( std::logic_error( "get_lower_estimate called before compute" ) );
    lb *= inner_weight();
    return( f_yb > - Inf< FunctionValue >() ? lb + f_yb : lb );
    }
   }
  else
   return( - Inf< FunctionValue >() );
  }

/* - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns an upper estimate of the value of the Function
 /** As get_lower_estimate(), with the upper bound of the inner Solver; + INF
  * with no inner Solver. */

 FunctionValue get_upper_estimate( void ) override {
  if( auto is = inner_Solver() ) {
   auto ub = is->get_ub();
   if( ub == Inf< FunctionValue >() )
    return( ub );
   else {
    if( std::isnan( f_yb ) )
     throw( std::logic_error( "get_upper_estimate called before compute" ) );
    ub *= inner_weight();
    return( f_yb > - Inf< FunctionValue >() ? ub + f_yb : ub );
    }
   }
  else  // with no inner Solver nothing is known of the value
   return( Inf< FunctionValue >() );
  }

/*--------------------------------------------------------------------------*/
 /// returns the "constant term" of the LagBFunction

 FunctionValue get_constant_term( void ) const override;

/*--------------------------------------------------------------------------*/

 FunctionValue get_Lipschitz_constant( void ) override {
  //f_Lc = Inf< FunctionValue >();
  if( f_Lc < 0 )
   compute_Lipschitz_constant();

  return( f_Lc );
  }

/*--------------------------------------------------------------------------*/

 bool is_convex( void ) override { return( IsConvex ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 bool is_concave( void ) override { return( ! IsConvex ); }

/*--------------------------------------------------------------------------*/

 void get_linearization_coefficients( FunctionValue * g ,
				      Range range = Block::INFRange ,
				      Index name = Inf< Index >() ) override;

/*--------------------------------------------------------------------------*/

 void get_linearization_coefficients( FunctionValue * g , c_Subset & subset ,
				      bool ordered = false ,
				      Index name = Inf< Index >() ) override;

/*--------------------------------------------------------------------------*/

 FunctionValue get_linearization_constant( Index name = Inf< Index >() )
  override;

/*--------------------------------------------------------------------------*/
 /// returns a pointer to the inner Block (B) defining the LagBFunction

 Block * get_inner_block( void ) const {
  return( v_Block.empty() ? nullptr : v_Block.front() );
  }

/*--------------------------------------------------------------------------*/
 /// returns a pointer to the i-th Lagrangian term
 /** Returns a pointer to the Function defining the Lagrangian term g_i(x)
  * associated with the i-th ColVariable y_i of the LagBFunction (that
  * returned by get_active_var( i )). Currently, this can only be a
  * LinearFunction, hence the return value can be safely static_cast-ed to
  * a LinearFunction *. */

 Function * get_Lagrangian_term( Index i ) const {
  return( LagPairs[ i ].second );
  }

/*--------------------------------------------------------------------------*/
 /// get the number of nonzeros in the matrix representation of g(x)
 /** Since LagBFunction currently only deals with linear [affine] functions
  * g(x) = A x [+ b], g(x) can be represented in matrix form. Usually the
  * matrix would be sparse, hence this method returns the total number of
  * nonzeros in such a representation. */

 int get_A_nz( void );

/*--------------------------------------------------------------------------*/
 /// get the by-columns representation of g(x)
 /** Since LagBFunction currently only deals with linear [affine] functions
  * g( x ) = A x [+ b], g(x) can be represented in matrix form. The by-row
  * representation of the term (for each variable y_i, the linear function
  * g_i(x) = A_i x [+ b_i]) can be easily accessed via get_Lagrangian_term().
  * However, the by-column representation (for each variable x_j in the
  * inner Block, the information necessary to compute its Lagrangian cost
  * c_j - y A^j) can also be useful, and indeed LagBFunction does store it
  * internally. This method provides access to the data structure: given a
  * (pointer to) a [Col]Variable in the inner Block, it returns a (const
  * pointer to) a data structure describing its Lagrangian cost. In
  * particular, if the [Col]Variable does *not* belong to any Lagrangian
  * term, i.e., it appears nowhere in A, then it returns nullptr. Otherwise,
  * it returns a (const) pointer to a std::pair< Coefficient , v_mon_pair >.
  * The coefficient is the original cost c_j of the [Col]Variable.
  * v_mon_pair is a vector of std::pair< Index , Coefficient > describing the
  * linear function \f$ y A^j = \sum_i y_i a_{ij} \f$, where the Index is j
  * (the index of y_i as an active Variable of the LagBFunction), while the
  * Coefficient is a_{ij}.
  *
  * Note that if xj is actually not a [Col]Variable of the inner Block, the
  * method will not bother and still return nullptr. */

 const col_pair * get_A_by_col( const ColVariable * xj ) {
  // mirror the special case of add_to_CostMatrix: when PushCostToOwner == 0
  // we have v_Obj.size() == 1 and add_to_CostMatrix forces h = 0 for every
  // Lagrangian-coupled variable regardless of where xj is declared, so we
  // must look it up in CostMatrix[ 0 ] directly. otherwise (PushCostToOwner
  // == 1) the coupling is distributed across blocks and we resolve via
  // Block2Idx using the variable's owning Block.
  Index h;
  if( v_Obj.size() == 1 )
   h = 0;
  else {
   Block * bj = xj->get_Block();
   auto it = Block2Idx.find( bj );
   if( it == Block2Idx.end() )
    return( nullptr );
   h = it->second;
   }

  if( v_ObjIsQuad[ h ] )
   throw( std::logic_error( "get_A_by_col: matrix representation not"
                            " available for quadratic objective" ) );

  auto * linf = dynamic_cast< LinearFunction * >( v_Obj[ h ]->get_function() );
  if( ! linf )
   throw( std::logic_error( "get_A_by_col: expected linear objective" ) );

  Index j = linf->is_active( xj );
  if( j >= linf->get_num_active_var() )
   return( nullptr );

  return( &CostMatrix[ h ][ j ] );
  }

/*--------------------------------------------------------------------------*/
 /// get the matrix representation of g(x) TO BE DELETED
 /** Since LagBFunction currently only deals with linear [affine] functions
  * g(x) = A x [+ b], g(x) can be represented in matrix form. This method
  * provides the usual three-vectors sparse matrix representation of A,
  * with the number of nonzeros being provided by get_NzMat().
  *
  * TODO: EXPLAIN THE FORMAT IN DETAIL. */

 void get_MatDesc( int *Abeg , int *Aind , double *Aval , int strt ,
		   int stp );

/** @} ---------------------------------------------------------------------*/
/*------------------- METHODS FOR HANDLING THE PARAMETERS ------------------*/
/*--------------------------------------------------------------------------*/
/** @name Handling the parameters of the LagBFunction
 *
 * While LagBFunction itself has comparatively few parameters, it allows to
 * change via its standard parameter interface all the parameters of the
 * "inner Solver" used to actually compute() the Lagrangian function. The
 * indices of these parameters are automatically translated (see *_par_is()
 * and the comments to set_ComputeConfig() for details) so that they can be
 * automatically set and queried as if they were "natural" parameters of
 * LagBFunction itself. While a BlockSolverConfig given to
 * set_lazy_inner_BlockSolverConfig() is still to be applied, the inner
 * Solver that it installs is not there to translate them, and any Solver
 * that the inner Block already has is not asked [see naming_Solver()]:
 * the names and the indices of the parameters of the inner Solver are then
 * unknown, those given by name or by index are kept as such, and
 * get_*_par() read what has been given, or else the default of
 * C05Function.
 * @{ */

/*--------------------------------------------------------------------------*/

 [[nodiscard]] idx_type get_num_int_par( void ) const override {
  idx_type rv = intLastLagBFPar;
  if( auto is = naming_Solver() )
   return( std::max( rv , int_par_is( is->get_num_int_par() ) ) );
  return( rv );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type get_num_dbl_par( void ) const override {
  idx_type rv = dblLastLagBFPar;
  if( auto is = naming_Solver() )
   return( std::max( rv , dbl_par_is( is->get_num_dbl_par() ) ) );
  return( rv );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type get_num_str_par( void ) const override {
  idx_type rv = strLastLagBFPar;
  if( auto is = naming_Solver() )
   return( std::max( rv , str_par_is( is->get_num_str_par() ) ) );
  return( rv );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type get_num_vint_par( void ) const override {
  idx_type rv = vintLastLagBFPar;
  if( auto is = naming_Solver() )
   return( std::max( rv , vint_par_is( is->get_num_vint_par() ) ) );
  return( rv );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type get_num_vdbl_par( void ) const override {
  idx_type rv = vdblLastLagBFPar;
  if( auto is = naming_Solver() )
   return( std::max( rv , vdbl_par_is( is->get_num_vdbl_par() ) ) );
  return( rv );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type get_num_vstr_par( void ) const override {
  idx_type rv = vstrLastLagBFPar;
  if( auto is = naming_Solver() )
   return( std::max( rv , vstr_par_is( is->get_num_vstr_par() ) ) );
  return( rv );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] int get_dflt_int_par( idx_type par ) const override {
  if( ( par >= intInnrSlvr ) && ( par <= intChkState ) )
   return( 0 );

  if( par == intPushCostToOwner )
   return( 1 );

  if( par == intPoolExtMem )    // default: external / no-write (0)
   return( 0 );

  if( par == intPoolQuadMem )   // default: delete the convexified entries
   return( 0 );

  if( par == intPoolSides )     // default: the pool does not follow sides
   return( 0 );

  if( par < intLastLagBFPar )
   return( C05Function::get_dflt_int_par( par ) );

  if( auto is = naming_Solver() )
   return( is->get_dflt_int_par( int_par_lbf( par ) ) );
  else
   return( Inf< int >() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] double get_dflt_dbl_par( idx_type par ) const override {
  if( par == dblCostTol )
   return( 1e-12 );

  if( par < dblLastLagBFPar )
   return( C05Function::get_dflt_dbl_par( par ) );

  if( auto is = naming_Solver() )
   return( is->get_dflt_dbl_par( dbl_par_lbf( par ) ) );
  else
   return( Inf< double >() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::string & get_dflt_str_par( idx_type par )
  const override {
  static const std::string _empty;

  if( par == strChkCfg )
   return( _empty );

  if( par < strLastLagBFPar )
   return( C05Function::get_dflt_str_par( par ) );

  if( auto is = naming_Solver() )
   return( is->get_dflt_str_par( str_par_lbf( par ) ) );
  else
   return( _empty );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]]  const std::vector< int > & get_dflt_vint_par( idx_type par )
  const override {
  static const std::vector< int > _empty;

  if( par < vintLastLagBFPar )
   return( C05Function::get_dflt_vint_par( par ) );

  if( auto is = naming_Solver() )
   return( is->get_dflt_vint_par( vint_par_lbf( par ) ) );
  else
   return( _empty );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::vector< double > & get_dflt_vdbl_par( idx_type par )
  const override {
  static const std::vector< double > _empty;

  if( par < vdblLastLagBFPar )
   return( C05Function::get_dflt_vdbl_par( par ) );

  if( auto is = naming_Solver() )
   return( is->get_dflt_vdbl_par( vdbl_par_lbf( par ) ) );
  else
   return( _empty );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::vector< std::string > & get_dflt_vstr_par(
					                       idx_type par )
  const override {
  static const std::vector< std::string > _empty;

  if( par < vstrLastLagBFPar )
   return( C05Function::get_dflt_vstr_par( par ) );

  if( auto is = naming_Solver() )
   return( is->get_dflt_vstr_par( vstr_par_lbf( par ) ) );
  else
   return( _empty );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] int get_int_par( idx_type par ) const override {
  if( ( par < intLastAlgParTCI ) || ( par >= intLastLagBFPar ) ) {
   // the value given and not yet passed to the inner Solver, if any
   // [see set_ComputeConfig()]
   if( auto v = find_par( v_pnd_int , par ) )
    return( *v );
   auto is = naming_Solver();
   if( is || ( par < intLastAlgParTCI ) )
    if( auto v = find_pending( & ComputeConfig::int_pars ,
			       int_par_idx2str( par ) ) )
     return( *v );
   if( is )
    return( is->get_int_par( int_par_lbf( par ) ) );
   else
    return( C05Function::get_dflt_int_par( par ) );
   }

  switch( par ) {
   case( intLPMaxSz ):         return( LPMaxSz );
   case( intGPMaxSz ):         return( g_pool.size() );
   case( intInnrSlvr ):
    return( InnrSlvr == Inf< Index >() ? -1 : int( InnrSlvr ) );
   case( intNoSol ):           return( NoSol ? 1 : 0 );
   case( intChkState ):        return( ChkState ? 1 : 0 );
   case( intPushCostToOwner ): return( PushCostToOwner ? 1 : 0 );
   case( intPoolExtMem ):      return( f_lazy_eval ? 1 : 0 );
   case( intPoolQuadMem ):     return( f_quad_mem ? 1 : 0 );
   case( intPoolSides ):       return( f_pool_sides ? 1 : 0 );
   }

  return( C05Function::get_dflt_int_par( par ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] double get_dbl_par( idx_type par ) const override {
  if( par == dblCostTol )
   return( f_cost_tol );

  if( ( par < dblLastAlgParTCI ) || ( par >= dblLastLagBFPar ) ) {
   // the value given and not yet passed to the inner Solver, if any
   // [see set_ComputeConfig()]
   if( auto v = find_par( v_pnd_dbl , par ) )
    return( *v );
   auto is = naming_Solver();
   if( is || ( par < dblLastAlgParTCI ) )
    if( auto v = find_pending( & ComputeConfig::dbl_pars ,
			       dbl_par_idx2str( par ) ) )
     return( *v );
   if( is )
    return( is->get_dbl_par( dbl_par_lbf( par ) ) );
   else
    return( C05Function::get_dflt_dbl_par( par ) );
   }

  // those given in the scale of the LagBFunction [see f_up_cut]
  if( ( par == dblUpCutOff ) && ( ! std::isnan( f_up_cut ) ) )
   return( f_up_cut );
  if( ( par == dblLwCutOff ) && ( ! std::isnan( f_lw_cut ) ) )
   return( f_lw_cut );
  if( ( par == dblAbsAcc ) && ( ! std::isnan( f_abs_acc ) ) )
   return( f_abs_acc );

  // those passed to the inner Solver under another name, the value given
  // and not yet passed first
  {
   const char * name = nullptr;
   switch( par ) {
    case( dblRelAcc ):  name = "dblRelAcc";  break;
    case( dblRAccLin ): name = "dblRAccSol"; break;
    case( dblAAccLin ): name = "dblAAccSol"; break;
    }
   if( name )
    if( auto v = find_pending( & ComputeConfig::dbl_pars ,
			       std::string( name ) ) )
     return( *v );
   }

  if( auto is = naming_Solver() )
   switch( par ) {
    case( dblRelAcc ):   return( is->get_dbl_par( Solver::dblRelAcc ) );
    case( dblAbsAcc ):   return( is->get_dbl_par( Solver::dblAbsAcc ) );
    case( dblUpCutOff ): return( is->get_dbl_par( Solver::dblUpCutOff ) );
    case( dblLwCutOff ): return( is->get_dbl_par( Solver::dblLwCutOff ) );
    case( dblRAccLin ):  return( is->get_dbl_par( Solver::dblRAccSol ) );
    case( dblAAccLin ):  return( is->get_dbl_par( Solver::dblAAccSol ) );
    }

  return( C05Function::get_dflt_dbl_par( par ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::string & get_str_par( idx_type par )
  const override {
  if( par == strChkCfg )
   return( f_chk_cfg_name );

  if( auto v = find_par( v_pnd_str , par ) )
   return( *v );
  if( auto is = naming_Solver() ) {
   if( auto v = find_pending( & ComputeConfig::str_pars ,
			  is->str_par_idx2str( str_par_lbf( par ) ) ) )
    return( *v );
   return( is->get_str_par( str_par_lbf( par ) ) );
   }
  else
   return( C05Function::get_dflt_str_par( par ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::vector< int > & get_vint_par( idx_type par )
  const override {
  if( auto v = find_par( v_pnd_vint , par ) )
   return( *v );
  if( auto is = naming_Solver() ) {
   if( auto v = find_pending( & ComputeConfig::vint_pars ,
			  is->vint_par_idx2str( vint_par_lbf( par ) ) ) )
    return( *v );
   return( is->get_vint_par( vint_par_lbf( par ) ) );
   }
  else
   return( C05Function::get_dflt_vint_par( par ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::vector< double > & get_vdbl_par( idx_type par )
  const override {
  if( auto v = find_par( v_pnd_vdbl , par ) )
   return( *v );
  if( auto is = naming_Solver() ) {
   if( auto v = find_pending( & ComputeConfig::vdbl_pars ,
			  is->vdbl_par_idx2str( vdbl_par_lbf( par ) ) ) )
    return( *v );
   return( is->get_vdbl_par( vdbl_par_lbf( par ) ) );
   }
  else
   return( C05Function::get_dflt_vdbl_par( par ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::vector< std::string > & get_vstr_par( idx_type par )
  const override {
  if( auto v = find_par( v_pnd_vstr , par ) )
   return( *v );
  if( auto is = naming_Solver() ) {
   if( auto v = find_pending( & ComputeConfig::vstr_pars ,
			  is->vstr_par_idx2str( vstr_par_lbf( par ) ) ) )
    return( *v );
   return( is->get_vstr_par( vstr_par_lbf( par ) ) );
   }
  else
   return( C05Function::get_dflt_vstr_par( par ) );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] idx_type int_par_str2idx( const std::string & name )
  const override {
  if( name == "intInnrSlvr" )
   return( intInnrSlvr );
  if( name == "intNoSol" )
   return( intNoSol );
  if( name == "intChkState" )
   return( intChkState );
  if( name == "intPushCostToOwner" )
   return( intPushCostToOwner );
  if( name == "intPoolExtMem" )
   return( intPoolExtMem );
  if( name == "intPoolQuadMem" )
   return( intPoolQuadMem );
  if( name == "intPoolSides" )
   return( intPoolSides );

  if( auto is = naming_Solver() )
   return( int_par_is( is->int_par_str2idx( name ) ) );
  else
   return( C05Function::int_par_str2idx( name ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type dbl_par_str2idx( const std::string & name )
  const override {
  if( name == "dblCostTol" )
   return( dblCostTol );
  if( auto is = naming_Solver() )
   return( dbl_par_is( is->dbl_par_str2idx( name ) ) );
  else
   return( C05Function::dbl_par_str2idx( name ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type str_par_str2idx( const std::string & name )
  const override {
  if( name == "strChkCfg" )
   return( strChkCfg );

  if( auto is = naming_Solver() )
   return( str_par_is( is->str_par_str2idx( name ) ) );
  else
   return( C05Function::str_par_str2idx( name ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type vint_par_str2idx( const std::string & name )
  const override {
  if( auto is = naming_Solver() )
   return( vint_par_is( is->vint_par_str2idx( name ) ) );
  else
   return( C05Function::vint_par_str2idx( name ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type vdbl_par_str2idx( const std::string & name )
  const override {
  if( auto is = naming_Solver() )
   return( vdbl_par_is( is->vdbl_par_str2idx( name ) ) );
  else
   return( C05Function::vdbl_par_str2idx( name ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] idx_type vstr_par_str2idx( const std::string & name )
  const override {
  if( auto is = naming_Solver() )
   return( vstr_par_is( is->vstr_par_str2idx( name ) ) );
  else
   return( C05Function::vstr_par_str2idx( name ) );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] const std::string & int_par_idx2str( idx_type idx )
  const override {
  static const std::array< std::string , 7 > pars =
   { "intInnrSlvr", "intNoSol" , "intChkState" , "intPushCostToOwner" ,
     "intPoolExtMem" , "intPoolQuadMem" , "intPoolSides" };

  if( ( idx >= intInnrSlvr ) && ( idx <= intPoolSides ) )
   return( pars[ idx - intInnrSlvr ] );

  if( auto is = naming_Solver() )
   return( is->int_par_idx2str( int_par_lbf( idx ) ) );
  else
   return( C05Function::int_par_idx2str( idx ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::string & dbl_par_idx2str( idx_type idx )
  const override {
  static const std::array< std::string , 1 > pars = { "dblCostTol" };

  if( idx == dblCostTol )
   return( pars[ idx - dblCostTol ] );

  if( auto is = naming_Solver() )
   return( is->dbl_par_idx2str( dbl_par_lbf( idx ) ) );
  else
   return( C05Function::dbl_par_idx2str( idx ) );
  }

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::string & str_par_idx2str( idx_type idx )
  const override {
  static const std::string _chk = "strChkCfg";
  if( idx == strChkCfg )
   return( _chk );

  if( auto is = naming_Solver() )
   return( is->str_par_idx2str( str_par_lbf( idx ) ) );
  else
   return( C05Function::str_par_idx2str( idx ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::string & vint_par_idx2str( idx_type idx )
  const override {
  if( auto is = naming_Solver() )
   return( is->vint_par_idx2str( vint_par_lbf( idx ) ) );
  else
   return( C05Function::vint_par_idx2str( idx ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::string & vdbl_par_idx2str( idx_type idx )
  const override {
  if( auto is = naming_Solver() )
   return( is->vdbl_par_idx2str( vdbl_par_lbf( idx ) ) );
  else
   return( C05Function::vdbl_par_idx2str( idx ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] const std::string & vstr_par_idx2str( idx_type idx )
  const override {
  if( auto is = naming_Solver() )
   return( is->vstr_par_idx2str( vstr_par_lbf( idx ) ) );
  else
   return( C05Function::vstr_par_idx2str( idx ) );
  }

/*--------------------------------------------------------------------------*/
 /// get the whole set of parameters in one blow
 /** Mostly, this method has to fetch the :BlockConfig and :BlockSolverConfig
  * from the inner Block to fill the f_extra_Configuration field of the
  * ComputeConfig. If an appropriate
  *
  *     SimpleConfiguration< std::pair< Configuration * , Configuration * > >
  *
  * is passed as the f_extra_Configuration of the provided non-nullptr
  * \p ocfg, then
  *
  *     f_extra_Configuration->f_value.first
  *
  * is used as the :BlockSolverConfig, and
  *
  *     f_extra_Configuration->f_value.second
  *
  * is used as the :BlockConfig (note that exception will be thrown if
  * f_extra_Configuration or its two inner Configuration are not of the right
  * type). Otherwise the get_right_Block*Config() methods of OCRBlockConfig
  * and RBlockSolverConfig are used to get() the "smallest possible types" of
  * :BlockConfig and :BlockSolverConfig, which may still result in an overall
  * nullptr to be returned (although a functioning LagBFunction does need at
  * least a Solver registered to the inner Block and the cleanest way to have
  * this is to use set_ComputeConfig(), so one would expect
  * f_extra_Configuration *not* to be "empty" in the end). */

 ComputeConfig * get_ComputeConfig( bool all = false ,
				    ComputeConfig * ocfg = nullptr )
  const override;

/** @} ---------------------------------------------------------------------*/
/*----------- METHODS FOR HANDLING THE State OF THE LagBFunction -----------*/
/*--------------------------------------------------------------------------*/
/** @name Handling the State of the LagBFunction
 *  @{ */

 State * get_State( void ) const override;

/*--------------------------------------------------------------------------*/
 /// puts back the global pool of the State in place of the current one
 /** The global pool of the given LagBFunctionState replaces the current
  * one. If there is an Observer, a C05FunctionMod of type GlobalPoolRemoved
  * and an empty which() (all the linearizations) is issued if the current
  * global pool had any linearization, followed by one of type
  * GlobalPoolAdded with the names of those that the State brings in, if
  * any. */

 void put_State( const State & state ) override;

/*--------------------------------------------------------------------------*/
 /// as put_State( const State & ), moving what the State owns

 void put_State( State && state ) override;

/*--------------------------------------------------------------------------*/

 void serialize_State( netCDF::NcGroup & group ,
		       const std::string & sub_group_name = "" )
  const override;

/** @} ---------------------------------------------------------------------*/
/*----- METHODS FOR HANDLING "ACTIVE" Variable IN THE LagBFunction ---------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for handling the set of "active" Variable in the
 * LagBFunction; this is the actual concrete implementation exploiting the
 * vector lag_p of Lagrangian pairs.
 * @{ */

 Index get_num_active_var( void ) const override {
  return( LagPairs.size() );
  }

/*--------------------------------------------------------------------------*/
 /// the position of var among the Lagrangian pairs, Inf< Index >() if none
 /** Returns the position of var among the Lagrangian pairs, Inf< Index >()
  * if var is not one of their Variable. With more than LP_IDX_MIN pairs the
  * position is read in a hash index that the methods changing the pairs
  * keep, hence a batch of k queries costs O( k ) rather than O( k m ) on m
  * pairs; since this only reads, any number of threads can call it at once
  * on the same LagBFunction, as long as none changes the pairs meanwhile
  * (since SMS++ 0.9.0). */

 Index is_active( const Variable * const var ) const override;

/*--------------------------------------------------------------------------*/

 void map_active( c_Vec_p_Var & vars , Subset & map ,
		  bool ordered = false ) const override;

/*--------------------------------------------------------------------------*/

 Subset map_index( const std::vector< Variable * > & vars , c_Subset & nms )
  const override {
  if( vars.size() != nms.size() )
   throw( std::invalid_argument( "vars and nms sizes do not match" ) );

  Subset map( vars.size() );
  if( map.empty() )
   return( map );

  auto nmsit = nms.begin();
  auto varsit = vars.begin();
  auto mapit = map.begin();

  // for all Variable in the set
  while( varsit != vars.end() ) {
   auto var = *(varsit++);  // next variable
   auto oi = *(nmsit++);    // its original index

   if( LagPairs.empty() ) {
    *(mapit++) = Inf< Index >();
    continue;
    }

   // Phase 1: search backward from the original index oi down to 0.
   // If oi is no longer a valid index (because Variable(s) have been
   // deleted since the Modification was issued), the search starts at
   // the last valid index instead --- which means Phase 1 already
   // covers the entire LagPairs and Phase 2 below is unneeded.
   Index i = std::min( oi , Index( LagPairs.size() - 1 ) );
   auto avoi = LagPairs[ i ].first;
   while( var != avoi ) {
    if( ! i )
     break;
    avoi = LagPairs[ --i ].first;
    }

   if( var == avoi ) {  // the Variable was found
    *(mapit++) = i;     // this is its index
    continue;           // all done for this variable
    }

   // Phase 2: var was not found in [0, min(oi, size-1)]. Search the
   // remaining range (oi, size-1], which is non-empty only when
   // oi + 1 < LagPairs.size().
   if( oi + 1 < LagPairs.size() ) {
    i = LagPairs.size();
    avoi = LagPairs[ --i ].first;
    while( ( var != avoi ) && ( i > oi ) )
     avoi = LagPairs[ --i ].first;
    *(mapit++) = ( var == avoi ) ? i : Inf< Index >();
    }
   else
    *(mapit++) = Inf< Index >();

   }  // end( for all Variable )

  return( map );

  }  // end( map_index( Subset )

/*--------------------------------------------------------------------------*/

 Subset map_index( const std::vector< Variable * > & vars , Range rng )
  const override {
  if( vars.size() != rng.second - rng.first )
   throw( std::invalid_argument( "vars and rng sizes do not match" ) );

  Subset map( vars.size() );
  if( map.empty() )
   return( map );

  auto varsit = vars.begin();
  auto mapit = map.begin();

  // for all Variable in the set
  for( auto oi = rng.first ; oi < rng.second ; ++oi ) {
   auto var = *(varsit++);  // next variable

   if( LagPairs.empty() ) {
    *(mapit++) = Inf< Index >();
    continue;
    }

   // Phase 1: search backward from the original index oi down to 0.
   // If oi is no longer a valid index (because Variable(s) have been
   // deleted since the Modification was issued), the search starts at
   // the last valid index instead --- which means Phase 1 already
   // covers the entire LagPairs and Phase 2 below is unneeded.
   Index i = std::min( oi , Index( LagPairs.size() - 1 ) );
   auto avoi = LagPairs[ i ].first;
   while( var != avoi ) {
    if( ! i )
     break;
    avoi = LagPairs[ --i ].first;
    }

   if( var == avoi ) {  // the Variable was found
    *(mapit++) = i;     // this is its index
    continue;           // all done for this variable
    }

   // Phase 2: var was not found in [0, min(oi, size-1)]. Search the
   // remaining range (oi, size-1], which is non-empty only when
   // oi + 1 < LagPairs.size().
   if( oi + 1 < LagPairs.size() ) {
    i = LagPairs.size();
    avoi = LagPairs[ --i ].first;
    while( ( var != avoi ) && ( i > oi ) )
     avoi = LagPairs[ --i ].first;
    *(mapit++) = ( var == avoi ) ? i : Inf< Index >();
    }
   else
    *(mapit++) = Inf< Index >();

   }  // end( for all Variable )

  return( map );

  }  // end( map_index( Range )

/*--------------------------------------------------------------------------*/

 Variable * get_active_var( Index i ) const override {
  return( LagPairs[ i ].first );
  }

/*--------------------------------------------------------------------------*/

 v_iterator * v_begin( void ) override {
  return( new LagBFunction::v_iterator( LagPairs.begin() ) );
  }

/* - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -  */

 v_const_iterator * v_begin( void ) const override {
  return( new LagBFunction::v_const_iterator( LagPairs.begin() ) );
  }

/*--------------------------------------------------------------------------*/

 v_iterator * v_end( void ) override {
  return( new LagBFunction::v_iterator( LagPairs.end() ) );
  }

/* - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -  */

 v_const_iterator * v_end( void ) const override {
  return( new LagBFunction::v_const_iterator( LagPairs.end() ) );
  }

/*--------------------------------------------------------------------------*/
/*-------------------------------- FRIENDS ---------------------------------*/
/*--------------------------------------------------------------------------*/

 friend class LagBFunctionState;  // make LagBFunctionState friend

/** @} ---------------------------------------------------------------------*/
/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

/*--------------------------------------------------------------------------*/
/*--------------------------- PROTECTED METHODS ----------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Protected methods for inserting and extracting
 *  @{ */

 // the print() of C05Function, which the one of Block above hides
 using C05Function::print;

// delete all the Lagrangian terms (and the ColVariable with them)
// the columns of CostMatrix stay, aligned with the Objective, but they no
// longer refer to any multiplier

 void clear_lp( void ) {
  for( const auto & dp : LagPairs )
   delete dp.second;
  LagPairs.clear();
  if( ! m_latent.empty() )
   f_dirty_Lc = true;  // the latent costs are to be taken away
  m_latent.clear();
  m_latent_inv.clear();
  f_lp_idx.clear();
  for( auto & CMh : CostMatrix )
   for( auto & col : CMh )
    col.second.clear();
  f_active_dirty = true;
  f_Lc = -1;
  }

/*--------------------------------------------------------------------------*/

 bool flush_v_tmpCP( void );

/*--------------------------------------------------------------------------*/

// writes in f_lp_idx the position of LagPairs[ i ].first for each i >= from,
// all the positions before from being right; the entries of the removed
// Variable must have been erased before

 void update_lp_idx( Index from = 0 );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void add_to_CostMatrix( v_c_dual_pair & newdp );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void mod_CostMatrix( Index i , Index first );

/*--------------------------------------------------------------------------*/
 /// changes intPushCostToOwner of a LagBFunction that has its inner Block
 /** Gives the Objective of the inner Block back its original costs, then
  * rebuilds CostMatrix for \p push out of them and of LagPairs, as
  * set_inner_block() and set_dual_pairs() would do; if this throws (say, an
  * Objective of a sub-Block that is not linear), the previous choice is
  * restored before the exception is passed on. */

 void switch_PushCostToOwner( bool push );

/*--------------------------------------------------------------------------*/

 void init_CC( void );

/*--------------------------------------------------------------------------*/

 void guts_of_destructor( bool deleteinner = true );

/*--------------------------------------------------------------------------*/

 // the values of the Objective of the sub-Block of blck, whose weight in
 // the LagBFunction is w, each multiplied by its weight [see v_ObjW]
 OFValue get_objective_value( Block * blck , double w ) {
  OFValue ret = 0;
  for( auto sb : blck->get_nested_Blocks() ) {
   const double ws = w * sb->get_objective_weight();
   if( auto ro = dynamic_cast< RealObjective * >( sb->get_objective() ) ) {
    ro->compute();
    ret += ws * ro->value();
    }
   ret += get_objective_value( sb , ws );
   }
  return( ret );
  }

/*--------------------------------------------------------------------------*/
 /** handle every Modification, comprised GroupModification. returns a char
  * telling what changes must be done to the global pool (what has to be
  * checked for feasibility, etc.) coded bit-wise, with the same encoding
  * of the what() field of LagBFunctionMod [see]. If \p mod is a
  * GroupModification, this is the combination of the what() values of the
  * individual Modification in the GroupModification, i.e., their logical
  * or. */

 char guts_of_add_Modification( p_Mod mod , ChnlName chnl );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /** handle only "basic" Modification, i.e., no GroupModification. returns
  * a char telling what changes must be done to the global pool (what has
  * to be checked for feasibility, etc.) coded bit-wise, with the same
  * encoding of the what() field of LagBFunctionMod [see]. */

 char guts_of_guts_of_add_Modification( p_Mod mod , ChnlName chnl );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /** handle only "basic" Modification coming directly from the LagBFunction
  * itself, i.e., changes of the linear terms; hence it must necessarily
  * be either a FunctionMod or a FunctionModVars. returns a char telling
  * what changes must be done to the global pool (what has to be checked for
  * feasibility, etc.) coded bit-wise, with the same encoding of the what()
  * field of LagBFunctionMod [see]. */

 char guts_of_this_add_Modification( p_Mod mod , ChnlName chnl );

/*--------------------------------------------------------------------------*/

 void triple_to_pair( const v_coeff_triple & orig , v_coeff_pair & vc ) {
  vc.resize( orig.size() );
  for( Index i = 0 ; i < orig.size() ; ++i ) {
   vc[ i ].first = std::get< 0 >( orig[ i ] );
   vc[ i ].second = std::get< 1 >( orig[ i ] );
   }
  }

/*--------------------------------------------------------------------------*/
 /// an interval [ lo , hi ] containing the change of the value
 /** The first is lo, the second hi, either possibly infinite [see
  * FunctionMod::set_shift_interval()]. */

 using shift_interval = std::pair< FunctionValue , FunctionValue >;

 /// the change of the quadratic coefficient of a Variable, as the pairs
 /// ( x_j , \f$ \Delta q_j \f$ ) that a DQuadFunctionModRngd/Sbst gives
 using v_quad_delta = std::vector< std::pair< const Variable * , double > >;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the original costs of v_Obj[ h ] that change, one by one
 /** Each change( j , k ) writes in CostMatrix[ h ][ j ] the new original
  * cost rc[ k ].second, the coefficient of the Variable rc[ k ].first in the
  * Objective, with d its difference with the old one. Since the
  * Lagrangian costs do not change, at every value of the multipliers the
  * LagBFunction changes by \f$ w \sum d_j x_j \f$ at the optimal x of the
  * inner Block, w the weight of the Objective [see obj_w()], whence for
  * every multiplier
  * \f[
  *   \min_{x \in X} w \sum_j d_j x_j \leq f( y ) - f_{old}( y ) \leq
  *   \max_{x \in X} w \sum_j d_j x_j
  * \f]
  * (the optimal x of the new function is feasible for the old one, and
  * vice-versa, whether the inner Block is a min or a max), with X the
  * feasible region of the inner Block, or of its continuous relaxation if
  * that is what the inner Solver solves, which is contained in the box of
  * BoxSolver::get_box() with its extremes not made integer; each term
  * ranges over d_j [ l_j , u_j ], and their sum is what interval()
  * returns, multiplied by w; since it only bounds the linear terms, it is
  * [ -INF , INF ] if the quadratic coefficients change as well (qd not
  * empty). finish() updates the eager constants of
  * the global pool, for these changes and for those qd of the quadratic
  * coefficients [see eager_pool_cost_delta()]. */

 class cost_change {
  public:
   cost_change( LagBFunction & lbf , Index h , const v_coeff_pair & rc );

   /// the index in rc of vi, looked for around j; Inf< Index >() if none
   Index find( Variable * vi , Index j ) const;

   /// CostMatrix[ h ][ j ] takes the coefficient rc[ k ]
   void change( Index j , Index k );

   /// the interval of the change of the LagBFunction
   shift_interval interval( const v_quad_delta & qd = {} ) const;

   /// update the global pool; returns the entries that cannot be updated
   Subset finish( const v_quad_delta & qd = {} );

  private:
   LagBFunction & f_lbf;
   Index f_h;
   const v_coeff_pair & f_rc;
   m_column & f_CM;
   FunctionValue f_lo;
   FunctionValue f_hi;
   std::vector< std::pair< Index , double > > f_jdeltas;
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// update CostMatrix and the global pool for a change of the costs
 /** Reads the new original linear costs of the Variable in vars, whose
  * positions in the Objective h were rng when the Modification was issued,
  * and updates the constants of the global pool for them and for the
  * changes qd of the quadratic coefficients [see eager_pool_cost_delta()].
  * Returns the names of the entries of the global pool that cannot be
  * updated, which the caller deletes, and gives in dv the interval of the
  * change of the LagBFunction [see cost_change]. */

 Subset update_CostMatrix_ModLinRngd( Index h , const v_coeff_pair & rc ,
				      c_Vec_p_Var & vars , c_Range & rng ,
				      shift_interval & dv ,
				      const v_quad_delta & qd = {} );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// as update_CostMatrix_ModLinRngd(), with a Subset of positions

 Subset update_CostMatrix_ModLinSbst( Index h , const v_coeff_pair & rc ,
				      c_Vec_p_Var & vars , c_Subset & sbst ,
				      shift_interval & dv ,
				      const v_quad_delta & qd = {} );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// issue a LagBFunctionMod AlphaChanged with the interval dv of the change
 /** The Modification has what() == 1 and shift() == NaN, the interval dv
  * being set [see FunctionMod::set_shift_interval()] if either of its ends
  * is finite. */

 void issue_alpha_changed( shift_interval dv , ChnlName chnl );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// EAGER: propagate an original-cost change to the stored pool constants
 /** Under intPoolExtMem == 0 the full epigraphic constant of each global-pool
  * linearization is kept in gpool_el::value. When the *original* costs change
  * (the only place where the actual per-Variable delta is known, see
  * update_CostMatrix_ModLin*()), each stored constant must be updated by
  * < Delta_c , x* >; the cost-independent part (delta_na) is untouched.
  * jdeltas holds ( j , Delta_c_j ) for the changed CM columns of obj rc;
  * the j-th Variable value of each stored Solution is read by writing it into
  * the inner Block (the only general way, since reading inside a Solution is
  * not possible without a write); the update is multiplied by w, the
  * weight of the Objective [see v_ObjW].
  *
  * qd holds the changes \f$ \Delta q_j \f$ of the quadratic coefficients:
  * the constant of an original entry is increased by
  * \f$ w \sum_j \Delta q_j ( x^*_j )^2 \f$, that of a convexified one by
  * \f$ w \sum_j \Delta q_j s_j \f$ with s_j from gpool_el::quad_sq [see
  * intPoolQuadMem]; under lazy, where the constant of an original entry is
  * evaluated again, only the correction of a convexified one changes, by
  * \f$ w \sum_j \Delta q_j ( s_j - \bar{x}_j^2 ) \f$. Returns the names
  * of the entries that cannot be updated exactly: the convexified ones
  * without quad_sq, and the vertical ones a changed q_j bites on. Does
  * nothing under NoSol. */

 Subset eager_pool_cost_delta( const v_coeff_pair & rc ,
	       const std::vector< std::pair< Index , double > > & jdeltas ,
	       double w , const v_quad_delta & qd = {} );

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// EAGER: remove original linear-cost terms from stored pool constants
 /** A C05FunctionModVarsRngd/Sbst reaches LagBFunction after the Variable have
  * already been removed from the Objective, while CostMatrix still contains
  * their old original costs. Before changing CostMatrix, subtract
  * sum_j c_j x*_j from every eager full epigraphic constant. This is exact for
  * a LinearFunction Objective, including convexified pool entries, because the
  * removed objective term is affine; the update is multiplied by w, the
  * weight of the Objective [see v_ObjW]. Does nothing under lazy or NoSol. */

 void eager_pool_cost_removal( c_Vec_p_Var & vars ,
                               c_Vec_FunctionValue & costs , double w );

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// EAGER: shift the stored pool constants by s
 /** The constant term of an Objective of the inner Block enters the
  * constant of every linearization as it enters the value, hence a change
  * of it by \f$ \Delta c_0 \f$ changes all of them by
  * \f$ s = w \Delta c_0 \f$, w being the weight of the Objective in the
  * LagBFunction. Does nothing under lazy, where the constant is evaluated
  * again, under NoSol, or if s is not finite. */

 void eager_pool_shift( double s );

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the constants of the global pool after a change of the weights
 /** Called once v_ObjW holds the weights of the Objective after a change of
  * the weight of the Objective of a Block of the inner Block [see
  * BlockWeightMod], \p old_w holding those before it, and \p known telling
  * if that Block is one of v_BlockBFS. The constant of an entry is
  * \f$ \sum_h w_h a_h \f$, \f$ a_h \f$ the value of v_Obj[ h ] at the
  * point of the entry, or the combination of the values at the points it
  * combines; if all the \f$ w_h \f$ change by the same ratio r, as when
  * the weight of the inner Block changes, every value is multiplied by r,
  * under eager and lazy alike. Otherwise, the constant of a point is
  * computed again there, and that of a combination changes by
  * \f$ \sum_h \Delta w_h a_h \f$ at the combined point, with the
  * combined squares of the quadratic terms [see gpool_el::quad_sq]. Returns
  * the names of the entries for which this cannot be done, i.e., the
  * combinations without the squares that a changed quadratic Objective
  * needs, and all the combinations if \p known is false. Does nothing
  * under NoSol. */

 Subset pool_weight_change( const std::vector< double > & old_w ,
			    bool known );
 
 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// deletes the entries of the global pool that a change makes invalid
 /** Deletes the entries of the global pool named in \p drop, nonempty and
  * ordered, that a Modification of the inner Block, received on channel
  * \p chnl, makes invalid, counting them [see get_pool_purged()]. */

 void purge_linearizations( Subset && drop , ChnlName chnl ) {
  f_pool_purged += drop.size();
  delete_linearizations( std::move( drop ) , true ,
			 Observer::make_par( eModBlck , chnl ) );
  }

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the value of v_Obj[ h ] with the original costs, at the current point
 /** Computes in \p ah the value of v_Obj[ h ] at the point the inner Block
  * holds, with the original costs of CostMatrix[ h ], the Objective holding
  * the Lagrangian ones. If \p sq is not nullptr, the square of the
  * Variable of each quadratic term is the one in \p sq [see
  * gpool_el::quad_sq], and false is returned if one is not there. */

 bool own_objective_value( Index h , OFValue & ah ,
			   const v_quad_delta * sq = nullptr ) const;

 /// the value of v_Obj[ h ] with the original costs, at the current point
 OFValue own_objective_value( Index h ) const {
  OFValue ah;
  own_objective_value( h , ah );
  return( ah );
  }

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// writes entry k of the global pool in the inner Block, if it can
 /** Writes the Solution of entry k of the global pool in the inner Block,
  * returning false if there is none or if it gives a fixed Variable another
  * value than the one it is fixed at [see ColVariable::set_value()], the
  * write then stopping there. This happens when a Modification is handled
  * after the inner Block has been changed further, e.g., by a Solver that
  * holds the Modification of a sub-Block it has given back to its father
  * while it does not need it: the entry is then no longer feasible, and the
  * Modification of the fixing, which comes after, deletes it [see
  * add_Modification()]. */

 bool write_pool_entry( Index k );

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// writes entry i of the global pool in the inner Block, keeping the duals
 /** Writes the Solution of entry i of the global pool in the inner Block,
  * as global_pool_to_block() does: the dual values the Block holds are read
  * in a RowConstraintSolution before the write and written back after it,
  * and they are not kept if a Constraint of the Block cannot be read so.
  * LastSolution is set to i. The exceptions of Solution::write() are let
  * through. */

 void write_keeping_duals( Index i );

 /*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// recomputes the linearization of entry i after its Solution has changed
 /** Called by add_Modification() after the Solution of entry i of the
  * global pool has been replaced by the one that Solution::follow_sides()
  * gives [see intPoolSides]: the entry becomes a genuine point (not
  * convexified), is written in the inner Block with write_keeping_duals(),
  * and its constant (under eager) and its subgradient cache are recomputed
  * from there, as store_linearization() does for a fresh solution. Returns
  * false if the write fails because of a fixed Variable (the
  * std::domain_error of Solution::write()), the entry being left as it was
  * but for its Solution, the moved one, which the caller replaces with the
  * original [see add_Modification()]. */

 bool refresh_pool_entry( Index i );


/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// EAGER subgradient: fill g from conv_active without writing the Solution
 /** Rebuilds the subgradient of a global-pool linearization `name` --
  * g_i = const_i + sum_j a_{ij} x*_j, the relaxed-constraint value at the
  * stored point x* -- directly from the cached conv_active, WITHOUT
  * g_pool[name].sol->write() into the Block. const_i is the constant term of
  * the relaxed-constraint LinearFunction LagPairs[i].second (exactly what
  * get_value() adds), the a_{ij} come from CostMatrix (transpose of the dual
  * pairs), x*_j from conv_active (aligned with v_active). Returns false,
  * filling nothing, when the external mode is off (f_lazy_eval) or
  * conv_active is missing/inconsistent with the current v_active, so the
  * caller falls back to writing the Solution and evaluating.
  * Two overloads, one per requested-index form (Range / Subset). */

 /// true iff g_pool[name].conv_active can rebuild the subgradient (external
 /// mode on, and conv_active stored against the current v_active shape)
 bool conv_active_usable( Index name ) const;

 bool coeff_from_conv_active( FunctionValue * g , Range range , Index name );

 bool coeff_from_conv_active( FunctionValue * g , c_Subset & subset ,
			      Index name );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// (re)fill g_pool[name].conv_active from the current inner-Block state
 /** Reads x*_name at the dual-pair coords (v_active) straight from the inner
  * Block's Variables into g_pool[name].conv_active, so the subgradient can
  * later be rebuilt without a sol->write. PRECONDITION: the Block currently
  * holds x*_name (just solved in store_linearization, or just written back in
  * the get_linearization_coefficients fallback -- "populate on miss", #4). A
  * no-op leaving conv_active EMPTY (sol->write fallback) under lazy / NoSol,
  * or while v_active is not current (f_active_dirty), or if a stored position
  * is out of range. Idempotent: safe to call whether or not conv_active was
  * already populated. */

 void populate_conv_active( Index name );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// fill g_pool[name].quad_sq from the current inner-Block state
 /** Under intPoolQuadMem == 1 (and not NoSol), reads the value of each
  * Variable of the DQuadFunction in the Objective from the inner Block,
  * which must hold the point of entry name, and stores its square in
  * g_pool[ name ].quad_sq, sorted by the address of the Variable; leaves it
  * empty otherwise. */

 void populate_quad_sq( Index name );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// remove the Variable in vars from gpool_el::quad_sq of every entry
 /** Called when the Variable in vars leave the DQuadFunction: their address
  * may be given to another Variable, of which the entries know nothing. */

 void drop_quad_sq( c_Vec_p_Var & vars );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// true if the inner Solver has the value of the function at the point
 /** True if the bound \p fv returned by get_value() is the value of the
  * function, i.e., the other estimate is finite and equal to it, which is
  * what the epigraphic constant of a linearization needs [see
  * get_linearization_constant()]: an inner Solver stopped before the end
  * (e.g., at a cutoff) has a bound on the wrong side of the function, and a
  * linearization through it would cut the function off. */

 bool inner_value_exact( FunctionValue fv ) {
  const auto fo = is_convex() ? get_lower_estimate() : get_upper_estimate();
  return( ( std::abs( fo ) < Inf< FunctionValue >() ) &&
          ( std::abs( fo - fv ) <=
            1e-9 * std::max( FunctionValue( 1 ) , std::abs( fv ) ) ) );
  }

/*--------------------------------------------------------------------------*/

 void update_CostMatrix_ModVarsAddd( Index h , c_Vec_p_Var & vars ,
				     Index first );

/*--------------------------------------------------------------------------*/
 /// remove the rows of CostMatrix[ h ] of the Variable removed from obj
 /** Before that, the constants of the global pool lose the terms of the
  * removed Variable: the linear ones, whose costs are still in CostMatrix,
  * and for a DQuadFunction the quadratic ones, whose changes qd come with
  * the Modification and are applied as by eager_pool_cost_delta();
  * quad_known is false if the Modification does not carry them, and then
  * every entry is returned. Returns the names of the entries whose
  * constant cannot be updated exactly, which the caller deletes. */

 Subset update_CostMatrix_ModVarsRngd( Index h , c_Vec_p_Var & vars ,
				       c_Range & rng ,
				       const v_quad_delta & qd = {} ,
				       bool quad_known = true );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// as update_CostMatrix_ModVarsRngd(), with a Subset of positions

 Subset update_CostMatrix_ModVarsSbst( Index h , c_Vec_p_Var & vars ,
				       c_Subset & sbst ,
				       const v_quad_delta & qd = {} ,
				       bool quad_known = true );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the pool update of the removal of Variable with costs from a quadratic obj

 Subset eager_pool_quad_removal( c_Vec_p_Var & vars ,
				 c_Vec_FunctionValue & costs , double w ,
				 const v_quad_delta & qd , bool quad_known );

/*--------------------------------------------------------------------------*/
 /// reset the BlockConfig of the inner Block to the default one

 void set_default_inner_BlockConfig( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// reset the BlockSolverConfig of the inner Block to the default one
 /** Un-registers and deletes the Solver that the BlockSolverConfig of the
  * last set_ComputeConfig() has registered to the inner Block, and only
  * them: those that are there for any other reason, the lazy
  * BlockSolverConfig included [see set_lazy_inner_BlockSolverConfig()],
  * are left where they are. */

 void set_default_inner_BlockSolverConfig( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// reset the configuration of the inner Block to the default one
 /** Reset both the BlockConfig and the BlockSolverConfig of the inner Block
  * to the default ones. */

 void set_default_inner_Block_configuration( void ) {
  set_default_inner_BlockSolverConfig();
  set_default_inner_BlockConfig();
  }

/*--------------------------------------------------------------------------*/

 void update_f_max_glob( void ) {
  while( f_max_glob && ( ! g_pool[ f_max_glob - 1 ].sol ) )
   --f_max_glob;
  }

/*--------------------------------------------------------------------------*/

 template< typename par_type >
 void add_par( std::string && name , par_type && value );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 template< typename par_type >
 void add_par( const std::string & name , par_type && value ) {
  add_par( std::string( name ) , std::move( value ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// adds to f_CC only a parameter that compute() gives anew each time

 void add_scaled_par( std::string && name , double value ) {
  if( f_CC->set_par( std::move( name ) , value ) )
   f_CC_changed = true;
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the type of a parameter, i.e., which of the *_par_str2idx() knows it

 enum class par_kind { eInt , eDbl , eStr , eVInt , eVDbl , eVStr };

 static const char * par_kind_name( par_kind kind ) {
  static constexpr const char * names[] = { "int" , "double" , "string" ,
					    "vector-of-int" ,
					    "vector-of-double" ,
					    "vector-of-string" };
  return( names[ int( kind ) ] );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// a parameter of the inner Solver given by index, waiting for its name

 template< typename T >
 using v_idx_par = std::vector< std::pair< idx_type , T > >;

 template< typename T >
 static void set_idx_par( v_idx_par< T > & v , idx_type idx , T && value ) {
  for( auto & el : v )
   if( el.first == idx ) {
    el.second = std::move( value );
    return;
    }
  v.emplace_back( idx , std::move( value ) );
  }

 /// the value with the given index in v, nullptr if none
 template< typename T >
 static const T * find_par( const v_idx_par< T > & v , idx_type idx ) {
  for( const auto & el : v )
   if( el.first == idx )
    return( & el.second );
  return( nullptr );
  }

 /// the value with the given name in v, nullptr if none
 template< typename T >
 static const T * find_par(
		    const std::vector< std::pair< std::string , T > > & v ,
		    const std::string & name ) {
  for( const auto & el : v )
   if( el.first == name )
    return( & el.second );
  return( nullptr );
  }

 /// true if some parameter given by index waits for its name
 bool has_idx_pars( void ) const {
  return( ! ( v_pnd_int.empty() && v_pnd_dbl.empty() && v_pnd_str.empty() &&
	      v_pnd_vint.empty() && v_pnd_vdbl.empty() &&
	      v_pnd_vstr.empty() && v_pnd_chk.empty() ) );
  }

 /// gives their name to the parameters given by index [see v_pnd_int],
 /// and checks that \p is knows the names in v_pnd_chk
 void name_idx_pars( Solver * is );

 /// forgets the parameters given by index [see v_pnd_int]
 void clear_idx_pars( void ) {
  v_pnd_int.clear();
  v_pnd_dbl.clear();
  v_pnd_str.clear();
  v_pnd_vint.clear();
  v_pnd_vdbl.clear();
  v_pnd_vstr.clear();
  v_pnd_chk.clear();
  }

 /// the value of a parameter not yet passed to the inner Solver, if any
 /** That in f_CC, or else that in f_allCC if the inner Solver is not the
  * one compute() has last given the parameters to, since a new one gets
  * them all; nullptr if neither has it. */

 template< typename T >
 const T * find_pending( std::vector< std::pair< std::string , T > >
			 ComputeConfig::* pars , const std::string & name )
  const {
  if( auto v = find_par( f_CC->*pars , name ) )
   return( v );
  const auto is = inner_Solver();
  if( ( ! is ) || ( ! same_slv( is ) ) )
   return( find_par( f_allCC->*pars , name ) );
  return( nullptr );
  }

/*--------------------------------------------------------------------------*/

 /// whether is is the inner Solver that compute() last gave the parameters
 /** Both the address and Block::get_Solver_version() of the inner Block
  * must be the same: a Solver deleted by someone else and a new one at its
  * address are thus told apart. The price is that any other Solver
  * registered in the inner Block and then unregistered (as one that
  * SDDPSimulationSolver registers for a simulation) makes the inner Solver
  * look new, so that it is given all the parameters again; the result does
  * not change. */

 bool same_slv( Solver * is ) const {
  return( ( is == f_last_slv ) && ( ! v_Block.empty() ) &&
	  ( v_Block.front()->get_Solver_version() == f_last_slv_version ) );
  }

/*--------------------------------------------------------------------------*/

 void last_solution_to_block( const char * caller );

/*--------------------------------------------------------------------------*/

 Solver * inner_Solver( void ) const {
  // note: we used to save the pointer to the inner Solver in a field of the
  //       class to avoid having to std::advance()-ing the list each time,
  //       but this fails if the list of Solver of the inner Block is
  //       changed between two calls, since LagBFunction has no way of
  //       knowing this happened
  if( v_Block.empty() )
   return( nullptr );

  auto & rs = v_Block.front()->get_registered_solvers();
  if( rs.empty() )
   return( nullptr );

  if( InnrSlvr == Inf< Index >() )  // no inner Solver [see intInnrSlvr]
   return( nullptr );

  if( rs.size() > InnrSlvr ) {
   auto rsit = rs.begin();
   std::advance( rsit , InnrSlvr );
   return( *rsit );
   }
  else
   return( rs.back() );
  }

/*--------------------------------------------------------------------------*/
 /// the inner Solver that gives their name to the parameters given by index
 /** The inner Solver, if any, save while a BlockSolverConfig given to
  * set_lazy_inner_BlockSolverConfig() is still to be applied, since that
  * may install a different one, which may give another name to the same
  * index [see v_pnd_int]. */

 Solver * naming_Solver( void ) const {
  return( lazy_inner_BlockSolverConfig_pending() ? nullptr :
	                                           inner_Solver() );
  }

/*--------------------------------------------------------------------------*/

 void compute_Lipschitz_constant( void );

/** @} ---------------------------------------------------------------------*/
/*--------------------------- PROTECTED FIELDS  ----------------------------*/
/*--------------------------------------------------------------------------*/

 bool IsConvex;         ///< true if the LagBFunction is convex

 Index InnrSlvr;        ///< [index of the] Solver of the inner Block

 bool NoSol;            ///< true if no Solution are stored

 bool ChkState;         ///< true if the State is checked for correctness

 bool PushCostToOwner;  ///< true if sub-Block objectives are changed

 double f_cost_tol;     ///< rel. cost-change tolerance (dblCostTol)

 /// the dblUpCutOff, dblLwCutOff and dblAbsAcc of the LagBFunction, NaN if
 /// not set: the Solver of the inner Block, which sees neither the weight W
 /// of its Objective [see v_ObjW] nor y b, has the cutoffs c as
 /// ( c - y b ) / W, the two swapped if W < 0, and the accuracy divided by
 /// | W |, which is what compute() gives it
 double f_up_cut = std::numeric_limits< double >::quiet_NaN();
 double f_lw_cut = std::numeric_limits< double >::quiet_NaN();
 double f_abs_acc = std::numeric_limits< double >::quiet_NaN();

 std::string f_chk_cfg_name;           ///< the file of strChkCfg
 Configuration * f_chk_cfg = nullptr;  ///< the Configuration it holds

 /// sets strChkCfg, reading the Configuration from the file it names
 void set_chk_cfg( std::string && name ) {
  delete f_chk_cfg;
  f_chk_cfg = nullptr;
  f_chk_cfg_name = std::move( name );
  if( ! f_chk_cfg_name.empty() ) {
   f_chk_cfg = Configuration::deserialize( f_chk_cfg_name );
   if( ! f_chk_cfg )
    throw( std::invalid_argument( "LagBFunction::set_par: cannot read the "
				  "Configuration of strChkCfg from " +
				  f_chk_cfg_name ) );
   }
  }

 std::vector< Subset > v_active;  ///< per objective, the sorted positions j
                                  /**< with CostMatrix[ h ][ j ].second
				   * non-empty, i.e. the variables coupled
 * to a multiplier (the dual-pair coords). Used to iterate only the coords
 * whose c^y can change (compute()) and to index conv_active for the
 * subgradient. Rebuilt lazily when f_active_dirty (on dual-pair / variable
 * structural change). */

 bool f_active_dirty;   ///< true if v_active must be rebuilt from CostMatrix

 /// the latent coefficients of the Lagrangian terms, by multiplier
 std::unordered_map< ColVariable * ,
                     std::vector< std::pair< Index , double > > > m_latent;

 /// the latent coefficients by entity: ( y , a ) for each term that has it
 std::unordered_map< Index ,
                     std::vector< std::pair< ColVariable * , double > > >
                                                             m_latent_inv;

 /// removes the latent coefficients of the term of \p y, if any
 void drop_latent( ColVariable * y );

 /// gives CostMatrix a column for each Variable the Objective has got
 void grow_CostMatrix( void );

 bool f_latent_sent = false;  ///< true if the inner Block has latent costs

 bool f_latent_seen = false;  ///< true if latent coefficients were ever set

 bool f_lazy_eval;      /**< selects how a convexified linearization's value
			 * is kept up to date as the costs change; it is the
			 * internal form of the intPoolExtMem parameter
   * (false == 0 == EXTERNAL/eager, the default; true == 1 == INTERNAL/lazy).
   * See the "THE GLOBAL POOL" note (before the gpool_el struct) for the full
   * rationale. In short:
   * - EAGER (false, the DEFAULT): gpool_el::value holds the full epigraphic
   *   constant agg = sum_k mult_k f( x_k ); an affine cost change updates it
   *   in place by agg += < Delta_c , conv >. Never re-evaluates f at the
   *   fractional combination point conv = sum_k mult_k x_k, so it does not
   *   need the Block to write/read a Solution consistently at a fractional
   *   point (e.g. threshold-derived auxiliaries). Robust; hence the default.
   * - LAZY (true): value holds only the cost-independent correction
   *   delta_na = agg - f( conv ), and agg is reconstructed on demand as
   *   f( conv ) + delta_na by re-evaluating f at the stored point. Correct
   *   only for affine f (then delta_na == 0), or Blocks that convex-combine
   *   every non-linear auxiliary in their Solution. Kept for backward
   *   compatibility; do NOT use with non-linear costs otherwise. */

 bool f_quad_mem;       ///< true if the pool keeps the squares of the points
                        /**< The internal form of the intPoolQuadMem
			 * parameter: true if each entry of the global pool
  * keeps the convex combination of the squares of the values of the
  * Variable of the DQuadFunction in the Objective [see gpool_el::quad_sq]. */

 bool f_pool_sides = false;
                        ///< true if the pool follows a change of the sides
                        /**< The internal form of the intPoolSides parameter:
			 * true if the entries of the global pool are moved to
  * the new sides of the inner Block [see Solution::follow_sides()]. */

 unsigned long f_pool_moved = 0;
                        ///< entries moved to new sides, since construction

 unsigned long f_pool_purged = 0;
                        ///< entries deleted by a change of the inner Block

 unsigned long f_cost_epoch = 0;
                        ///< how many changes of the constants of the pool
                        /**< How many times the constants of the entries of
  * the global pool have been changed to follow a Modification of the inner
  * Block (a cost, the constant term or the weight of an Objective, a
  * removed Variable), for restore_purged_solutions() [see gpool_el]. */

 unsigned long f_struct_epoch = 0;
                        ///< how many changes of the structure followed
                        /**< How many Modification adding or removing
  * Variable or Constraint of the inner Block the Solution of the global
  * pool have been adapted to, for restore_purged_solutions() [see
  * gpool_el]. */

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 std::vector< LinearFunction::v_coeff_pair > v_readA;
                        ///< the terms of the g_i( x ) read by deserialize()
                        /**< The terms of the functions g_i( x ) that
			 * deserialize() has read and set_variables() has not
  * been given the y of yet, each term on a ColVariable of the inner Block;
  * empty otherwise. */

 std::vector< double > v_readb;
                        ///< the constants of the g_i( x ) of v_readA

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 v_dual_pair LagPairs;  ///< vector of Lagrangian dual pairs

                        /**< LagPairs has an element j for each active
			 * ColVariable y[ j ] of the LagBFunction:
  * LagPairs[ j ].first contains (a pointer to) y[ j ], while
  * LagPairs[ j ].second contains (a pointer to) a LinearFunction that
  * contains the Lagrangian term g_i(x) = A_i x + b_i. Note that the
  * LagBFunction is the Observer of all these LinearFunction. */

 std::unordered_map< const Variable * , Index > f_lp_idx;
                        ///< the position in LagPairs of each Lagrangian
                        /// Variable, kept by every method that changes
                        /// LagPairs when it has more than LP_IDX_MIN
                        /// elements and empty otherwise, so that
                        /// is_active() only reads it

 static constexpr Index LP_IDX_MIN = 16;
                        ///< up to this many Lagrangian pairs, is_active()
                        /// looks through LagPairs and f_lp_idx is empty

 std::vector< EventHandler > v_purged_handlers;
 ///< the handlers of eColumnPurged, empty where a handler has been reset

 gpool_el f_purged;     ///< the element being purged [see eColumnPurged]

 v_gpool_el g_pool;     ///< the global pool
                        /**< g_pool has the size of the global pool;
			 * g_pool[ i ].sol is (a pointer to) the Solution
 * corresponding to the i-th linearization of the global pool, or nullptr
 * if there is no such linearization, while g_pool[ i ].varsol is a bool
 * telling if the linearization is diagonal. If NoSol == true,
 * g_pool[ i ].sol contains "any" non-nullptr when the linearization is
 * there. */

 Index f_max_glob;      ///< 1 + maximum active name in the global pool
                        /**< f_max_glob is strictly larger than the maximum
			 * index h such that g_pool[ h ].sol != nullptr,
  * i.e., g_pool[ f_max_glob ].sol == nullptr while
  * g_pool[ f_max_glob - 1 ] != nullptr. Note that one should never check
  * g_pool[ f_max_glob ], as f_max_glob == g_pool.size() may happen (in
  * particular when g_pool.empty() and f_max_glob == 0). */

 std::vector< m_column > CostMatrix;
 ///< the matrix < c_j , y A^j > used to update the Lagrangian cost vector
 /**< CostMatrix[ j ] contains the information < c_j , y A^j > that is
  * needed to construct the Lagrangian cost of x[ j ], the j-th ColVariable
  * in the LinearFunction of the inner Block. Therefore, CostMatrix HAS
  * THE SAME ORDERING AS THE ACTIVE Variable IN OBJ. At the beginning
  * CostMatrix has as many rows as there "naturally" are active Variable in
  * obj; if a Lagrangian term causes a nonzero Lagrangian cost to potentially
  * appear for an x[ j ] that originally had 0 coefficient in obj, x[ j ] is
  * added to the list of active Variable (at the bottom, as usual) and a new
  * row is added to CostMatrix (at the bottom). The linear term y A^j is
  * represented by a v_mon_pair, where each mod_pair < i , a_{ij} > is the
  * *index* of y_i (as active Variable in the LagBFunction) with its
  * coefficient. Note that THE VECTOR IS KEPT ORDERED BY INDEX.
  *
  * However, it is important to remark that CostMatrix CAN BE LONGER THAN THE
  * NUMBER OF ACTIVE [Col]Variable IN OBJ. This is because THE "STEALTH"
  * INSERTION OF [Col]Variable IN OBJ IS "BATCHED" IN compute(), which means
  * that until compute() is called, there can be elements of CostMatrix[ i ]
  * even for i >= obj->get_num_active_var(). However, these corresponds to
  * variables (and their coefficients) stored in v_tmpCP in the same order,
  * i.e., CostMatrix[ i ] corresponds to
  * v_tmpCP[ i - obv->get_num_active_var() ]. */

 std::vector< v_coeff_pair > v_tmpCP;
 ///< temporary for coefficients to be re-added
 /**< If [Col]Variable are removed from the objective of the inner Block that
  * appear in any Lagrangian term, they must be "stealthily" be re-added.
  * This is done in compute() just before the Lagrangian costs are recomputed,
  * but doing this requires keeping information about what stuff should be
  * added. This vector contains the coeff_pair( ColVariable * , double ) to
  * be inserted in the objective, but note that the corresponding Lagrangian
  * terms are already stored in CostMatrix in the same order, i.e.,
  * v_tmpCP[ i ] corresponds to CostMatrix[ i + obj->get_num_active_var() ].
  */

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 Index LastSolution;  ///< the last Solution read by get_linearization
                      /**< the "name" of the Solution currently in the
		       * Variable of the inner Block:
 * - Inf : the Solution is the last one from the local pool
 *
 * - in [ 0 , g_pool.size() ): is the index of a Solution of the global pool
 *
 * - in [ g_pool.size() , INF ): the Solution is not significant
 *
 * It of course only makes sense if NoSol == false. */

 /// the active Variable, with their value, at the last compute()
 /** Empty until compute() is called [see computed_at_current_point()]. */
 std::vector< std::pair< const ColVariable * , double > > v_y_computed;

 bool VarSol;         ///< true if Variable in the inner Block are a solution
                      /**< true if the values of the Variable in the inner
		       * Block describe a feasible solution, i.e., they
 * correspond to a diagonal linearization; false if the values of the
 * Variable in the inner Block describe a direction of the feasible set,
 * i.e., they correspond to a vertical linearization. It of course only makes
 * sense if NoSol == false. */

 LinearCombination zLC;
 ///< the LinearCombination of the important linearization

 FunctionValue f_yb;  ///< the yb term of the Lagrangian function
                      /**< The yb term  of the Lagrangian function, or what
		       * need to be done to compute it:
  * - -INF: b == 0, hence the term is 0
  *
  * - +INF: have to check whether b == 0 or not
  *
  * -  NaN: b != 0 and yb have to be computed
  *
  *  - any other value: the correct value of yb */

 bool f_play_dumb;    ///< true if self-inflicted Modification are ignored
                      /**< Since LagBFunction modifies the objective of the
		       * inner Block (by both changing costs and adding
  * [Col]Variable to it) it causes Modification to be issued. LagBFunction
  * itself must ignore these, but it is in general not possible to avoid them
  * being issued in the first place because the Solver attached to the inner
  * Block need them. This field is used in add_Modification() to know that a
  * Modification coming from the inner Block must be ignored. Note that this
  * is in general dangerous in a parallel context since another thread may be
  * independently modifying the inner Block, but LagBFunction ONLY SETS
  * f_play_dumb == true WHEN THE INNER Block IS LOCKED, which avoids any
  * such problem. */

 bool f_dirty_Lc;     ///< true if Lagrangian costs have to be modified

 bool f_c_changed;    ///< true if the costs in the Block are not original

 FunctionValue f_Lc;  ///< the Lipschitz constant

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 /// maximum size of the "local pool" (intLPMaxSz), 1 as the default of
 /// C05Function until set_par() changes it
 int LPMaxSz;

 BlockSolverConfig * f_BSC;  ///< a BlockSolverConfig for the inner Block

 BlockSolverConfig * f_lBSC; ///< the one applied at the first compute()

 bool f_lBSC_on;             ///< true if f_lBSC has been applied

 ComputeConfig * f_CC;       ///< the parameters of the inner Solver that
                             ///< have changed since the last compute()

 bool f_CC_changed;          ///< true if the ComputeConfig has changed

 /// all the parameters of the inner Solver that have been given
 /** All the parameters for the inner Solver, by name, that have been given
  * since the last "factory reset" [see set_ComputeConfig()], save the
  * cutoffs and the accuracy that compute() gives anew each time: a new inner
  * Solver [see f_last_slv] gets them all, with relax() == true since it may
  * not know some of them. */
 ComputeConfig * f_allCC;

 /// the inner Solver that compute() has last given the parameters to
 Solver * f_last_slv = nullptr;

 /// the log of the inner Solver [see set_inner_log()]
 std::ostream * f_inner_log = nullptr;

 /// true if set_inner_log() has been called [see set_inner_log()]
 bool f_inner_log_set = false;

 /// the Block::get_Solver_version() of the inner Block then [see same_slv()]
 unsigned long f_last_slv_version = 0;

 /// the parameters of the inner Solver given by index when there was none
 /** The name of a parameter of the inner Solver given by index (>=
  * *LastLagBFPar) can only be had from the inner Solver: until there is one,
  * or while that of a lazy BlockSolverConfig is still to come [see
  * naming_Solver()], it is kept by index, and the first set_par() or
  * compute() with one adds it by name [see name_idx_pars()]. */
 v_idx_par< int > v_pnd_int;
 v_idx_par< double > v_pnd_dbl;               ///< as v_pnd_int
 v_idx_par< std::string > v_pnd_str;          ///< as v_pnd_int
 v_idx_par< std::vector< int > > v_pnd_vint;  ///< as v_pnd_int
 v_idx_par< std::vector< double > > v_pnd_vdbl;            ///< as v_pnd_int
 v_idx_par< std::vector< std::string > > v_pnd_vstr;       ///< as v_pnd_int

 /// the names given without an inner Solver by a ComputeConfig not relaxed
 /** A name that neither the LagBFunction nor C05Function know, given by a
  * ComputeConfig with relax() == false when there is no inner Solver, or
  * while a lazy BlockSolverConfig is still to be applied, is kept as all the
  * others [see f_allCC], and also here with its type:
  * name_idx_pars() throws if the inner Solver does not know it, as
  * set_ComputeConfig() does with an inner Solver. */
 std::vector< std::pair< std::string , par_kind > > v_pnd_chk;

 /// false while the defaults of a "factory reset" are given, which are not
 /// kept in f_allCC [see set_ComputeConfig()]
 bool f_keep_pars = true;

 BoxSolver * f_BS;    ///< the BoxSolver to compute the Lipschitz constant

 void * f_id;         ///< the "identity" of the LagBFunction

/*--------------------------------------------------------------------------*/
/*--------------------- PRIVATE PART OF THE CLASS --------------------------*/
/*--------------------------------------------------------------------------*/

 private:

/*--------------------------------------------------------------------------*/
/*-------------------------- PRIVATE METHODS -------------------------------*/
/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/*---------------------------- PRIVATE FIELDS ------------------------------*/
/*--------------------------------------------------------------------------*/

 /// Blocks in BFS order
 std::vector< Block * > v_BlockBFS;

 /// Objectives in BFS order
 std::vector< FRealObjective * > v_Obj;

 /// true if v_Obj[ h ] is a DQuadFunction, false if is a LinearFunction
 std::vector< bool > v_ObjIsQuad;

 /// the weight of v_Obj[ h ] in the LagBFunction [see v_ObjW]
 double obj_w( Index h ) const {
  return( get_objective_weight() * v_ObjW[ h ] );
  }

 /// the weight of the Objective of the inner Block [see v_ObjW]
 double inner_weight( void ) const {
  return( v_ObjW.empty() ? get_objective_weight() : obj_w( 0 ) );
  }

 /// the weight of v_Obj[ h ] in the inner Block
 /** The product of the weights of the Objective [see
  * Block::set_objective_weight()] of v_BlockBFS[ h ] and of its ancestors
  * up to the inner Block, the latter comprised; times the weight of the
  * LagBFunction itself, which as their ancestor multiplies them, it is the
  * factor by which the Objective of v_BlockBFS[ h ] enters the value of the
  * LagBFunction [see obj_w()], the Lagrangian term entering with none. The
  * Solver of the inner Block does not see the weight of the inner Block,
  * and sees that of the others divided by it, hence the Lagrangian term
  * written in v_Obj[ h ] is divided by obj_w( h ), and the value of the
  * Solver is multiplied by obj_w( 0 ). */
 std::vector< double > v_ObjW;

 /// fast lookup Block wrt its index h in v_BlockBFS and v_Obj
 std::unordered_map< const Block * , Index > Block2Idx;

 SMSpp_insert_in_factory_h;  // insert LagBFunction in the Block factory

/*--------------------------------------------------------------------------*/

 };  // end( class( LagBFunction ) )

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS LagBFunctionMod --------------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe modifications specific to a LagBFunction
/** Derived class from C05FunctionMod to describe modifications to a
 * LagBFunction. This obviously "keeps the same interface" as C05FunctionMod,
 * so that it can be used by Solver and/or Block just relying on the
 * C05Function interface, but it also add LagBFunction-specific information,
 * so that Solver and/or Block can actually react in LagBFunction-specific
 * if they want to.
 *
 * The reason for having this LagBFunction-specific information is that
 * LagBFunction "filters away a lot of information" about what happens in the
 * inner Block. In particular, a very large number of different changes in the
 * inner Block results in the same C05FunctionMod (now LagBFunctionMod) with
 * type() == GlobalPoolRemoved because they mess up with feasibility of the
 * previous solutions / directions. A Solver and/or Block knowing they are
 * dealing with a LagBFunction may want to know more about what happened in
 * order to react more appropriately.
 *
 * A very "aggressive" way to do that would be to keep inside the
 * LagBFunctionMod a (smart) pointer to the original Modification, but that
 * would require the Solver and/or Block to delve too deep in the details of
 * what has happened. The current chosen middle ground is to add a simple
 * bit-coded integer field what(), whose bits have the following meaning (if
 * they are set to 1):
 *
 *   0 = the objective of the inner Block or of some sub-Block of the inner
 *       Block has changed; this results in type() == AlphaChanged if the
 *       (say) coefficients have changed and/or Variable have been added or
 *       removed, while type() == NothingChanged if the constant term in the
 *       objective (if any) has changed so that the function values have only
 *       been shifted by a constant.
 *
 *   1 = only the sides of some Constraint in the inner Block have changed
 *       (possibly comprised the bounds on the ColVariable implemented via
 *       the OneVarConstraint, but not the "inherent" ones), or a relaxed
 *       Constraint has been enforced.
 *
 *   2 = the coefficients, or anything else besides the sides, of some of
 *       the Constraint in the inner Block have changed.
 *
 *   3 = some Variable in the inner Block has changed state (fixed/unfixed,
 *       changed type ...) in a way that can take away feasibility
 *
 *   4 = not used.
 *
 *   5 = some Variable or Constraint has been added or removed in a way
 *       that can take away feasibility, e.g., some dynamic Variable has been
 *       removed or some dynamic Constraint has been added (it is assumed
 *       that adding Variable or removing Constraint cannot take away
 *       feasibility and therefore is not an issue)
 *
 *   6 = some physical or otherwise arbitrary change of the inner Block that
 *       can take away feasibility
 *
 *   7 = the Objective of the inner Block has changed in a way that the
 *       LagBFunction does not know, e.g., its sense
 *
 * Bits 1 to 6 are decided by what the original Modification says of itself
 * [see Modification::changes()], not by its type, and they are set only if
 * the Modification changes the feasible region [see
 * Modification::may_shrink_region() and may_grow_region()]: if it may
 * shrink it, in the LagBFunctionMod that follows the check of the global
 * pool, and if it may only grow it, in the one of type NothingChanged,
 * with the shift() that FunctionMod::shift_of() gives, issued right away;
 * in the latter case "can take away feasibility" in bits 3, 5 and 6 reads
 * "can give feasibility", as for a Variable no longer fixed.
 *
 * Note that a single LagBFunctionMod may have more than one bit set to 1
 * (and surely it has at least one of them), since multiple original
 * Modification coming from the inner Block and "bunched together" in the
 * same GroupModification produce a single LagBFunctionMod. Indeed,
 *
 *     IF MANY CHANGES ARE MADE TO THE INNER Block., IT IS MOST DEFINITELY
 *     A GOOD IDEA TO BUNCH AS MANY AS POSSIBLE OF THE CORRESPONDING
 *     Modification INTO AN AS SMALL AS POSSIBLE NUMBER OF GroupModification
 *
 *   in order to reduce the number of produced LagBFunctionMod. */

class LagBFunctionMod : public C05FunctionMod {

/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: that of C05FunctionMod plus the what() value
 /** Constructor: like that of C05FunctionMod takes a pointer to the affected
  * LagBFunction, the type of the Modification, the Subset of affected
  * linearizations, the value of the shift, and the "concerns Block" value.
  * However, it also takes the \p what value that specifies how the inner
  * Block of the LagBFunction has changed, whose default value is
  * "everything". */

 LagBFunctionMod( LagBFunction * f , int type , Subset && which = {} ,
		  char what = 127 , FunctionValue shift = NaNshift ,
		  bool cB = true )
  : C05FunctionMod( f , type , std::move( which ) , shift , cB ) ,
    f_what( what ) { }

/*------------------------------ DESTRUCTOR --------------------------------*/

 virtual ~LagBFunctionMod() { }  ///< destructor: does nothing

/*-------------------- PUBLIC METHODS OF THE CLASS -------------------------*/

 /// accessor to the what value

 char what( void ) const { return( f_what ); }

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/
 /// print the LagBFunctionMod

 void print( std::ostream &output ) const override {
  output << "LagBFunctionMod[";
  if( concerns_Block() )
   output << "t";
  else
   output << "f";
  output << "] with what() = " << what() << " on LagBFunction ["
	 << &f_function << " ]: ";
  guts_of_print( output );
  }

/*--------------------- PROTECTED FIELDS OF THE CLASS ----------------------*/

 char f_what;  ///< the "what" value

/*--------------------------------------------------------------------------*/

 };  // end( class( LagBFunctionMod ) )

/*--------------------------------------------------------------------------*/
/*------------------------ CLASS LagBFunctionState -------------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe the "internal state" of a LagBFunction
/** Derived class from State to describe the "internal state" of a
 * LagBFunction, i.e., its global pool. This means saving the stored Solution
 * (and their type). */

class LagBFunctionState : public State {

/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*------------ CONSTRUCTING AND DESTRUCTING LagBFunctionState --------------*/

 /// constructor, doing everything or nothing.
 /** Constructor of LagBFunctionState. If provided with a pointer to a
  * LagBFunction it immediately copies its "internal state", which is the
  * only way in which the LagBFunctionState can be initialised out of an
  * existing LagBFunction. If nullptr is passed (as by default), then an
  * "empty" LagBFunctionState is constructed that can only be filled by
  * calling deserialize(). */

 LagBFunctionState( const LagBFunction * lbf = nullptr ) : State() {
  if( ! lbf ) {
   f_max_glob = 0;
   return;
   }
  if( lbf->NoSol )
   f_max_glob = 0;
  else {
   f_max_glob = lbf->f_max_glob;
   g_pool.resize( f_max_glob );
   auto gpit = lbf->g_pool.begin();
   for( auto & el : g_pool ) {
    if( gpit->sol )
     el.sol = gpit->sol->clone();
    else
     el.sol = nullptr;
    el.varsol = gpit->varsol;
    // preserve the eager/lazy constant and the convexified flag; conv_active
    // is a rebuildable cache, intentionally NOT copied (a restored entry
    // falls back to sol->write until it is re-stored, see put_State())
    el.value = gpit->value;
    el.convexified = gpit->convexified;
    ++gpit;
    }
   }
  zLC = lbf->zLC;
  }

/*--------------------------------------------------------------------------*/
 /// a LagBFunctionState is not copied, as it owns its Solution

 LagBFunctionState( const LagBFunctionState & ) = delete;

 LagBFunctionState & operator=( const LagBFunctionState & ) = delete;

/*--------------------------------------------------------------------------*/
 /// de-serialize a LagBFunctionState out of netCDF::NcGroup
 /** De-serialize a LagBFunctionState out of netCDF::NcGroup; see
  * LagBFunctionState::serialize() for a description of the format. */

 void deserialize( const netCDF::NcGroup & group ) override;

/*--------------------------------------------------------------------------*/
 /// destructor

 virtual ~LagBFunctionState() {
  for( auto el : g_pool )
   delete el.sol;
  }

/*--------- METHODS DESCRIBING THE BEHAVIOR OF A LagBFunctionState ---------*/

 /// serialize a LagBFunctionState into a netCDF::NcGroup
 /** The method serializes the LagBFunctionState into the provided
  * netCDF::NcGroup, so that it can later be read back by deserialize().
  *
  * After the call, \p will contain:
  *
  * - The dimension "LagBFunction_MaxGlob" containing 1 + the maximum active
  *   name in the global pool; this means that there can be only
  *   LagBFunction_MaxGlob nonempty entries in the global pool, and the
  *   largest possible name of an active entry is LagBFunction_MaxGlob - 1.
  *   The variable is optional, if not present then 0 (empty global pool) is
  *   assumed.
  *
  * - The variable "LagBFunction_Type", of type netCDF::NcByte and indexed
  *   over the dimension LagBFunction_MaxGlob, which contains the vector of
  *   booleans specifying the type (solution/direction) of each element in
  *   the global pool. The variable is optional if LagBFunction_MaxGlob == 0.
  *
  * - The variable "LagBFunction_Value", of type netCDF::NcDouble and indexed
  *   over the dimension LagBFunction_MaxGlob, with the linearization constant
  *   (gpool_el::value: the full epigraphic constant under eager, delta_na
  *   under lazy) of each pool element. Optional for backward compatibility
  *   (assumed 0 if absent); optional anyway if LagBFunction_MaxGlob == 0.
  *
  * - The variable "LagBFunction_Convexified", of type netCDF::NcByte and
  *   indexed over the dimension LagBFunction_MaxGlob, with the convexified
  *   flag of each pool element. Optional for backward compatibility (assumed
  *   false if absent); optional anyway if LagBFunction_MaxGlob == 0. The
  *   subgradient cache gpool_el::conv_active is NOT serialized (rebuilt).
  *
  * - At most LagBFunction_MaxGlob netCDF::NcGroup with name
  *   "LagBFunction_Sol_X", with X an integer between 0 and
  *   LagBFunction_MaxGlob - 1, each one containing the deserialization of
  *   the Solution in the corresponding position of the global pool. If the
  *   group ".._X" is not there, then position X in the global pool is empty
  *
  * - The dimension "LagBFunction_ImpCoeffNum" containing the number of
  *   elements of the important coefficients. The dimension is optional, if
  *   it is not provided than 0 (no important coefficients) is assumed.
  *
  * - The variable "LagBFunction_ImpCoeffInd", of type netCDF::NcInt and
  *   indexed over the dimension LagBFunction_ImpCoeffNum, which contains
  *   the vector of indices of the important coefficients. The variable is
  *   optional if LagBFunction_ImpCoeffNum == 0.
  *
  * - The variable "LagBFunction_ImpCoeffVal", of type netCDF::NcDouble and
  *   indexed over the dimension LagBFunction_ImpCoeffNum, which contains
  *   the vector of real values of the important coefficients. The variable
  *   is optional if LagBFunction_ImpCoeffNum == 0. */

 void serialize( netCDF::NcGroup & group ) const override;

/*-------------------------------- FRIENDS ---------------------------------*/

 friend class LagBFunction;  // make LagBFunction friend

/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/

 void print( std::ostream &output ) const override {
  output << "LagBFunctionState [" << this << "] with max global pool element "
	 << f_max_glob;
  }

/*--------------------------- PROTECTED FIELDS -----------------------------*/

 LagBFunction::Index f_max_glob;      ///< 1 + maximum active name

 LagBFunction::v_gpool_el g_pool;     ///< the global pool

 LagBFunction::LinearCombination zLC;
 ///< the LinearCombination of the important linearization

/*---------------------- PRIVATE PART OF THE CLASS -------------------------*/

 private:

/*---------------------------- PRIVATE FIELDS ------------------------------*/

 SMSpp_insert_in_factory_h;

/*--------------------------------------------------------------------------*/

 };  // end( class( LagBFunctionState ) )

/** @} end( group( LagBFunction_CLASSES ) ) --------------------------------*/
/*--------------------------------------------------------------------------*/

 }  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* LagBFunction.h included */

/*--------------------------------------------------------------------------*/
/*--------------------- End File LagBFunction.h ----------------------------*/
/*--------------------------------------------------------------------------*/
