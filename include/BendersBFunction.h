/*--------------------------------------------------------------------------*/
/*----------------------- File BendersBFunction.h --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the class BendersBFunction, which implements C05Function
 * and Block with a Benders function.
 *
 * \author Rafael Durbano Lobato \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Rafael Durbano Lobato, Antonio Frangioni
 */
/*--------------------------------------------------------------------------*/
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __BendersBFunction
 #define __BendersBFunction
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "Block.h"
#include "C05Function.h"
#include "CDASolver.h"
#include "ColVariable.h"
#include "Objective.h"
#include <cmath>
#include <limits>

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
 class AbstractBlock;      // forward declaration of AbstractBlock

 class AbstractPath;       // forward declaration of AbstractPath

 class ConstraintMod;      // forward declaration of ConstraintMod

 class RowConstraint;      // forward declaration of RowConstraint

 class Solution;           // forward declaration of Solution

 class BlockSolverConfig;  // forward definition of BlockSolverConfig

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup BendersBFun_CLASSES Classes in BendersBFunction.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*----------------------- CLASS BendersBFunction ---------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// a Benders Function
/** The class BendersBFunction is a convenience class implementing the
 * "abstract" concept of a Benders Function of "any" Block. BendersBFunction
 * derives from *both* C05Function and Block.
 *
 * The main ingredients of a BendersBFunction are the following:
 *
 * 1) A "base" Block B, representing an optimization problem of the form
 *
 *        (B)    min { c(y) : l <= E(y) <= u, y \in Y },
 *
 *    where c, l, and u are vectors of appropriate sizes, E is a function of
 *    y, and Y is a convex set. We assume that the set Y is represented by a
 *    set of RowConstraint and bounds on the variables y. This will be the
 *    one, and only, sub-Block of BendersBFunction (when "seen" as a Block).
 *
 * 2) A matrix A with m rows and n columns, a vector b with m rows, and a
 *    vector of pairs \f$ [ ( C_i , S_i ) ]_{i \in I} \f$, each pair being
 *    formed by a pointer C_i to a RowConstraint of Block B and a
 *    #ConstraintSide S_i, where I = {0, ..., m-1}.
 *
 *    Problem (B) would typically be associated with an original problem
 *
 *        (O)    min { d(x) + c(y) : g <= Fx + E(y) <= h, x \in X, y \in Y }
 *
 *    defined in terms of variables x and y. By reformulating problem (O) as
 *
 *        (O')   min { d(x) + phi(x) : x \in X },
 *
 *    where
 *
 *        (P)    phi(x) = min { c(y) : (g - Fx) <= E(y) <= (h - Fx), y \in Y },
 *
 *    we see that (P) assumes the form of (B) with l = g - Fx and u = h -
 *    Fx. The BendersBFunction represents the function phi whose underlying
 *    optimization problem is given by (B). The variables x are the active
 *    Variables of this BendersBFunction. As it can be seen in (P), the left-
 *    and right-hand sides of (some or all) the constraints may depend on
 *    x. The Block B, however, does not depend on x. In order to have the
 *    left- and right-hand sides of the constraints in (B) dependent on x, we
 *    consider the mappings "x -> g - Fx" and "x -> h - Fx", which are used to
 *    update the left- and right-hand sides l and u of the constraints in (B)
 *    according to the values of the variables x.
 *
 *    These mappings are bunched together into a single mapping M defined by
 *    the matrix A and the vector b such that M(x) = Ax + b. The i-th
 *    component of this mapping, namely M_i(x) = [ Ax + b ]_i, is associated
 *    with the left- or right-hand side (or both) of the RowConstraint of
 *    Block B pointed by C_i. The #ConstraintSide S_i indicates which sides of
 *    the RowConstraint (pointed by) C_i are affected, as follows:
 *
 *    - If S_i = eLHS, then M_i(x) gives the value of the left-hand side of
 *      the RowConstraint (pointed by) C_i.
 *
 *    - If S_i = eRHS, then M_i(x) gives the value of the right-hand side of
 *      the RowConstraint (pointed by) C_i.
 *
 *    - If S_i = eBoth, then M_i(x) gives the value of both the left- and
 *      right-hand sides of the RowConstraint (pointed by) C_i. This is the
 *      case, for example, of an equality constraint, in which the left- and
 *      right-hand sides are equal.
 *
 *    Notice that the affected constraints must necessarily be
 *    RowConstraint. Moreover, if a RowConstraint in Block B has finite bounds
 *    that can be different from each other and are affected by the values of
 *    x, then it would be listed twice (once for each of its bounds). That is,
 *    there would be indices \f$ i, j \in I \f$ such that i != j and
 *    C_i = C_j, S_i = eLHS, and S_j = eRHS.
 *
 *        The vector of pairs [ ( C_i , S_i ) ]_{i \in I} must not contain
 *        duplicate entries (i.e., there must not exist indices i, j \in I
 *        such that i != j, C_i == C_j and S_i == S_j). Moreover, if there is
 *        i \in I such that S_i == eBoth, there must not exist j \in I such
 *        that i != j and C_i == C_j.
 *
 *    We stress that the i-th active Variable of this BendersBFunction is
 *    associated with the i-th column of the mapping matrix A. In other words,
 *    the i-th active Variable serves as the coefficient of the i-th column of
 *    the A matrix in the mapping M.
 *
 * Note that the BendersBFunction is not supposed to have any Variable or
 * Constraint (besides those defined in its only inner Block B).
 *
 * The linearizations come from the dual solutions of the Solver of B, hence
 * they need B to be convex and that Solver to be a CDASolver. When the
 * active Variable that appear in the mapping are binary, a Solver that gives
 * no dual solution (e.g., one of a B with integer variables) gives the
 * no-good cuts instead, which are valid at the binary points only [see
 * intNoGood].
 *
 * BendersBFunction handles all possible changes in its input data:
 *
 * - A complete reset of all the data (A, b, constraints, sides), which
 *   results in a FunctionMod (with shift() == FunctionMod::NaNshift, i.e.,
 *   "everything changed") being issued.
 *
 * - Addition of variables (adding columns to A), either one or a range, which
 *   results in a C05FunctionModVarsAddd being issued (since a
 *   BendersBFunction is strongly quasi-additive, and with shift() == 0 as
 *   expected).
 *
 * - Removal of variables (removing columns from A), either one, or a range,
 *   or a subset of them, which results in either a C05FunctionModVarsRngd or
 *   a C05FunctionModVarsSbst being issued (since a BendersBFunction is
 *   strongly quasi-additive, and with shift() == 0 as expected).
 *
 * - Changes of rows in A (either one, or a range or a subset of them) and in
 *   the corresponding elements of b, which results in either a
 *   BendersBFunctionModRngd or a BendersBFunctionModSbst being issued, with
 *   shift() == NANshift (the function has changed "unpredictably"), type() ==
 *   AllLinearizationChanged (all the linearizations may have changed,
 *   although actually only a subset of them has) and BFtype() == ModifyRows.
 *
 * - Changes of elements of b (either one, or a range or a subset of them)
 *   only, which results in either a BendersBFunctionModRngd or a
 *   BendersBFunctionModSbst being issued, with type() == AlphaChanged (all
 *   the alphas may have changed, although actually only a subset of them
 *   has), BFtype() == ModifyCnst, and shift() == NANshift.
 *
 * - Addition of rows to A and b, either one or a range, which results in
 *   BendersBFunctionModAddd being issued with shift() == NANshift and either
 *   type() == C05FunctionMod::AllLinearizationChanged or type() ==
 *   C05FunctionMod::AllEntriesChanged (when the new constants b are all
 *   zero).
 *
 * - Removal of rows from A and b, either one, or a range, or a subset of
 *   them, which results in any of the following Modification being issued:
 *
 *   - a BendersBFunctionModRngd with BFtype() == DeleteRows and shift() ==
 *     C05FunctionMod::NaNshift;
 *
 *   - a BendersBFunctionModSbst with BFtype() == DeleteRows and shift() ==
 *     C05FunctionMod::NaNshift;
 *
 *   - a FunctionMod with shift() == FunctionMod::NaNshift.
 *
 * A Modification of the inner Block B that changes only the sides of its
 * Constraint keeps the dual solutions of the global pool, whose constants
 * are computed again; a changed constant of an Objective of B moves the
 * value, and the diagonal linearizations of the global pool, by an exact
 * shift; any other gives the NaN shift and empties the global pool. The
 * shift that FunctionMod::shift_of() gives, with the global pool kept when
 * its linearizations stay valid (+INF for a convex BendersBFunction, -INF
 * for a concave one) [see GlobalPool::freeze()], is written but switched
 * off until the meaning of a non-finite shift for the Solver of the
 * function is settled.
 *
 * Every dual value of B that a linearization reads is NaN before the Solver
 * of B is asked for its dual solution or its dual direction: one that the
 * Solver does not write (as a LagrangianDualSolver does with the Constraint
 * of a component solved by a dynamic programming or a MILP) makes compute()
 * return kError rather than give a linearization made of the dual values of
 * another evaluation [see compute()]. */

class BendersBFunction : public C05Function , public Block {

/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

/*--------------------------------------------------------------------------*/
/*-------------------------------- FRIENDS ---------------------------------*/
/*--------------------------------------------------------------------------*/

 friend class BendersBFunctionState;

/*--------------------------------------------------------------------------*/
/*---------------------- PUBLIC TYPES OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Public Types
 *  @{ */

 /* Since BendersBFunction is both a ThinVarDepInterface and a Block, it
  * "sees" two definitions of "Index", "Range", and "Subset". These are
  * actually the same, but compilers still don't like it. Disambiguate by
  * declaring we use the ThinVarDepInterface versions (but it could have been
  * the Block versions, as they are the same). */

 using Index    = ThinVarDepInterface::Index;
 using c_Index  = ThinVarDepInterface::c_Index;

 using Range    = ThinVarDepInterface::Range;
 using c_Range  = ThinVarDepInterface::c_Range;

 using Subset   = ThinVarDepInterface::Subset;
 using c_Subset = ThinVarDepInterface::c_Subset;

 /// public enum representing the sides of a RowConstraint
 /** Public enum representing the sides of a RowConstraint. */

 enum ConstraintSide : char {
  eLHS  = 'L' ,  ///< the left-hand side of a RowConstraint
  eRHS  = 'R' ,  ///< the right-hand side of a RowConstraint
  eBoth = 'B' ,  ///< both sides of a RowConstraint
  eNone = 'N'
  };

 using ConstraintVector = std::vector< RowConstraint * >;
 ///< a vector of pointers to RowConstraint

 using ConstraintSideVector = std::vector< ConstraintSide >;
 ///< a vector of ConstraintSide

 using RealVector = std::vector < FunctionValue >;
 ///< a real n-vector, useful for both the rows of A and b

 using c_RealVector = const RealVector;   ///< a const RealVector

 using MultiVector = std::vector< RealVector >;
 ///< representing the A matrix: a vector of m elements, each a real n-vector

 using c_MultiVector = const MultiVector;   ///< a const MultiVector

 // TODO It should be a vector of const ColVariable *
 using VarVector = std::vector< ColVariable * >;
 ///< representing the x variables upon which the function depends

 using c_VarVector = const VarVector;
 ///< a const version of the x variables upon which the function depends

/*--------------------------------------------------------------------------*/
 /// virtualized concrete iterator
 /** A concrete class deriving from ThinVarDepInterface::v_iterator and
  * implementing the concrete iterator for sifting through the "active"
  * Variable of a BendersBFunction. */

 class v_iterator : public ThinVarDepInterface::v_iterator
 {
  public:

  explicit v_iterator( VarVector::iterator & itr ) : itr_( itr ) {}
  explicit v_iterator( VarVector::iterator && itr )
   : itr_( std::move( itr ) ) {}

  v_iterator * clone( void ) override final {
   return( new v_iterator( itr_ ) );
   }

  void operator++( void ) override final { ++(itr_); }

  reference operator*( void ) const override final {
   return( *((*itr_)) );
   }
  pointer operator->( void ) const override final {
   return( (*itr_) );
   }

  bool operator==( const ThinVarDepInterface::v_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const BendersBFunction::v_iterator * >( & rhs );
    return( itr_ == tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const BendersBFunction::v_iterator * >( & rhs );
    return( tmp ? itr_ == tmp->itr_ : false );
   #endif
   }
  bool operator!=( const ThinVarDepInterface::v_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const BendersBFunction::v_iterator * >( & rhs );
    return( itr_ != tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const BendersBFunction::v_iterator * >( & rhs );
    return( tmp ? itr_ != tmp->itr_ : true );
   #endif
   }

  private:

  VarVector::iterator itr_;
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// virtualized concrete const_iterator
 /** A concrete class deriving from ThinVarDepInterface::v_const_iterator and
  * implementing the concrete iterator for sifting through the "active"
  * Variable of a BendersBFunction. */

 class v_const_iterator : public ThinVarDepInterface::v_const_iterator
 {
  public:

  explicit v_const_iterator( VarVector::const_iterator & itr ) : itr_( itr ) {}
  explicit v_const_iterator( VarVector::const_iterator && itr )
   : itr_( std::move( itr ) ) {}

  v_const_iterator * clone( void ) override final {
   return( new v_const_iterator( itr_ ) );
   }

  void operator++( void ) override final { ++(itr_); }

  reference operator*( void ) const override final { return( *((*itr_)) ); }
  pointer operator->( void ) const override final { return( (*itr_) ); }

  bool operator==( const ThinVarDepInterface::v_const_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const BendersBFunction::v_const_iterator * >(
								      & rhs );
    return( itr_ == tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const BendersBFunction::v_const_iterator * >(
								      & rhs );
    return( tmp ? itr_ == tmp->itr_ : false );
   #endif
   }
  bool operator!=( const ThinVarDepInterface::v_const_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const BendersBFunction::v_const_iterator * >(
								      & rhs );
    return( itr_ != tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const BendersBFunction::v_const_iterator * >(
								      & rhs );
    return( tmp ? itr_ != tmp->itr_ : true );
   #endif
   }

  private:

  VarVector::const_iterator itr_;
  };

/*--------------------------------------------------------------------------*/
 /// public enum for the int algorithmic parameters
 /** Public enum describing the different algorithmic parameters of int type
  * that BendersBFunction has in addition to those of C05Function. The value
  * intLastBendersBFPar is provided so that the list can be easily further
  * extended by derived classes. */

 enum int_par_type_BendersBF {

  intLinComp = intLastParC05F , ///< determines how linearizations are computed
  /**< Bit-wise: bit 0 computes the constant from the bound of the inner
   * Solver rather than from all the dual values, bits 1 and 2 say whether
   * the stored Solution suffice to recompute the coefficients and the
   * constant; default 7 [see set_par( int )]. */

  intSolverIndex , ///< the index of the Solver of the inner Block to be used
  /**< Position of the Solver in the list of Solver registered in the inner
   * Block; default 0 [see set_par( int )]. */

  intNoGood ,      ///< when the linearizations are the no-good cuts
  /**< Bit-wise: bit 0 makes the vertical linearization the no-good cut
   * always, bit 1 makes the no-good cuts those of an inner Solver that
   * gives no dual information; default 2 [see set_par( int )]. */

  intLastBendersBFPar ///< first allowed new int parameter for derived classes
                      /**< Convenience value for easily allow derived classes
                       * to extend the set of int algorithmic parameters. */

 };  // end( int_par_type_BendersBF )

/*--------------------------------------------------------------------------*/
 /// public enum for the double algorithmic parameters
 /** Public enum describing the different algorithmic parameters of double
  * type that BendersBFunction has in addition to those of C05Function. The
  * value dblLastBendersBFPar is provided so that the list can be easily
  * further extended by derived classes.
  *
  * The two parameters say when an entry of the matrix A of the mapping is
  * small, and therefore taken as zero: an entry \f$ a_{ij} \f$ is set to 0
  * when it enters A if
  *
  *  \f[ | a_{ij} | \leq \max \{\, \mathrm{dblAZeroAbs} \,,\,
  *      \mathrm{dblAZeroRel} \max_k | a_{ik} | \,\} \f]
  *
  * i.e., if it is small in absolute terms or relative to the largest entry
  * (in absolute value) of its row. An entry enters A when the matrix is set
  * [see set_mapping()], when the row is added or modified [see add_rows()
  * and modify_rows()], and when its column is added [see add_variables()],
  * in which case the largest entry of the row is taken after the column has
  * been added. Setting either parameter applies it to the current A as
  * well; an entry that has been set to 0 stays so if the parameter is then
  * decreased. With both at their default 0 only the entries that are 0
  * already are, i.e., A is taken as it is given. */

 enum dbl_par_type_BendersBF {

  dblAZeroAbs = dblLastParC05F , ///< absolute threshold of the zero of A
  /**< The absolute threshold \f$ T_a \geq 0 \f$ below which (or at which) an
   * entry of A is taken as zero; the default is 0. */

  dblAZeroRel ,  ///< relative threshold of the zero of A
  /**< The fraction \f$ 0 \leq T_r < 1 \f$ of the largest entry (in absolute
   * value) of a row of A below which (or at which) an entry of that row is
   * taken as zero; the default is 0. */

  dblLastBendersBFPar ///< first allowed new double parameter for derived
                      /**< Convenience value for easily allow derived classes
                       * to extend the set of double algorithmic
                       * parameters. */

 };  // end( dbl_par_type_BendersBF )

/** @} ---------------------------------------------------------------------*/
/*------------- CONSTRUCTING AND DESTRUCTING BendersBFunction --------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructing and destructing BendersBFunction
 *  @{ */

 /// constructor of BendersBFunction, possibly inputting the data
 /** Constructor of BendersBFunction, taking possibly all the data
  * characterising the function:
  *
  * @param inner_block the only sub-Block of this BendersBFunction,
  *        representing the problem (B) as stated in the general notes of this
  *        class.
  *
  * @param x an n-vector of pointers to ColVariable representing the x
  *        variable vector in the definition of the function. Note that the
  *        order of the variables in x is crucial, since
  *
  *            THE ORDER OF THE x VECTOR WILL DICTATE THE ORDER OF THE
  *            "ACTIVE" [Col]Variable OF THE BendersBFunction
  *
  *        That is, get_active_var( 0 ) == x[ 0 ], get_active_var( 1 ) == x[ 1
  *        ], ...
  *
  * @param A an m-vector of n-vectors of Function::FunctionValue representing
  *        the A matrix in the definition of the linear mapping; the
  *        correspondence between \p A[][] and \p x[] is positional, i.e.,
  *        entry \p A[ i ][ j ] is (obviously) meant to be the coefficient of
  *        variable <tt>*x[ j ]</tt> (i.e., get_active_var( j )) for the i-th
  *        row;
  *
  * @param b an m-vector of Function::FunctionValue representing the b vector
  *        in the definition of the linear mapping;
  *
  * @param constraints the vector of (pointers to) affected RowConstraint.
  *
  * @param sides the vector containing the affected sides of the affected
  *        RowConstraint. There is a correspondence between the vectors \p
  *        sides and \p constraints: \p sides[i] is associated with \p
  *        constraints[i]. Of course, \p sides and \p constraints must have
  *        the same size.
  *
  * @param observer a pointer to the Observer of this BendersBFunction.
  *
  * As the && implies, \p x, \p A, \p b, and \p constraints become property of
  * the BendersBFunction object.
  *
  * All inputs have a default (nullptr, {}, {}, {}, {}, {}, and nullptr,
  * respectively) so that this can be used as the void constructor. */

 BendersBFunction( Block * inner_block = nullptr ,
                   VarVector && x = {} , MultiVector && A = {} ,
                   RealVector && b = {} ,
                   ConstraintVector && constraints = {} ,
                   ConstraintSideVector && sides = {} ,
                   Observer * const observer = nullptr );

/*--------------------------------------------------------------------------*/
 /// load the BendersBFunction out of an istream
 /** This method loads the BendersBFunction out of an istream, or better it
  * should do that if it were properly implemented, which it is not. */

 void load( std::istream & input , char frmt = 0 ) override final {
  throw( std::logic_error( "BendersBFunction::load: not implemented yet" ) );
  }

/*--------------------------------------------------------------------------*/
 /// de-serialize a BendersBFunction out of netCDF::NcGroup
 /** The method takes a netCDF::NcGroup supposedly containing all the
  * *numerical* information required to de-serialize the BendersBFunction,
  * i.e., an m x n real matrix A, a real m-vector b, and a vector of pairs of
  * pointers to RowConstraint and their sides, and initializes the
  * BendersBFunction by calling set_mapping() with the recovered data. See the
  * comments to BendersBFunction::serialize() for the detailed description of
  * the expected format of the netCDF::NcGroup.
  *
  * Note that this method does *not* change the set of active variables, that
  * must be initialized independently either before (like, in the
  * constructor) or after a call to this method (cf. set_variable()).
  *
  * Note, however that there is a significant difference between calling
  * deserialize() before or after set_variables(). More specifically, the
  * difference is between calling the method when the current set of "active"
  * Variable is empty, or not. Indeed, in the former case the number of
  * "active" Variable is dictated by the data found in the netCDF::NcGroup;
  * calling set_variables() afterwards with a vector of different size will
  * fail. Symmetrically, if the set of "active" Variable is not empty when
  * this method is called, finding non-conforming data (a matrix A with a
  * different number of columns from get_num_active_var()) in the
  * netCDF::NcGroup within this method will cause it to fail. Also, note that
  * in the former case the function is "not completely initialized yet" after
  * deserialize(), and therefore it should not be passed to the Observer quite
  * as yet.
  *
  * Usually [de]serialization is done by Block, but BendersBFunction is a
  * complex enough object so that having its own ready-made [de]serialization
  * procedure may make sense. Besides, it *is* a Block, and  therefore the
  * netCDF::NcGroup will have to have contain whatever is managed by the
  * serialize() method of the base Block class in addition to the
  * BendersBFunction-specific data. However, because this method can then
  * conceivably be called when the BendersBFunction is attached to an
  * Observer (although it is expected to be used before that), it is also
  * necessary to specify if and how a Modification is issued.
  *
  * @param group a netCDF::NcGroup holding the data in the format described
  *        in the comments to serialize();
  *
  * @param issueMod which decides if and how the FunctionMod (with shift()
  *        == FunctionMod::NaNshift, i.e., "everything changed") is issued,
  *        as described in Observer::make_par(). */

 void deserialize( const netCDF::NcGroup & group , ModParam issueMod );

/*--------------------------------------------------------------------------*/
 /// de-serialize a BendersBFunction out of netCDF::NcGroup
 /** This method simply calls deserialize( group , eNoMod ). Please refer to
  * the comments to that method for details. The value eNoMod is passed as
  * argument, since this method is mostly thought to be used during
  * initialization when "no one is listening". */

 void deserialize( const netCDF::NcGroup & group ) override {
  deserialize( group , eNoMod );
  }

/*--------------------------------------------------------------------------*/
 /// destructor of BendersBFunction
 /** Destructor of BendersBFunction. It destroys the inner Block (if any),
  * releasing its memory. If the inner Block should not be destroyed then,
  * before this BendersBFunction is destroyed, the pointer to the inner Block
  * must be set to \c nullptr. This can be done by invoking set_inner_block(),
  * passing \c nullptr as a pointer to the new inner Block and \c false to the
  * \c destroy_previous_block parameter. */

 virtual ~BendersBFunction();

/*--------------------------------------------------------------------------*/
 /// clear method: clears the v_x field
 /** Method to "clear" the BendersBFunction: it clear() the vector v_x. This
  * destroys the list of "active" Variable without unregistering from them.
  * Not that the BendersBFunction would have to, but an Observer using it to
  * "implement itself" should. By not having any Variable, the Observer can no
  * longer do that. */

 void clear( void ) override { v_x.clear(); }

/** @} ---------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Other initializations
 *  @{ */

 /// sets the set of active Variable of the BendersBFunction
 /** Sets the set of active Variable of the BendersBFunction. This method is
  * basically provided to work in tandem with the methods which only load the
  * "numerical data" of the BendersBFunction, i.e., deserialize() and
  * set_mapping( A , b , constraints , sides ). These (if the variables have
  * not been defined prior to calling them, see below) leave the
  * BendersBFunction in a somewhat inconsistent state whereby one knows the
  * data but not the input Variable, cue this method.
  *
  * Note that there are two distinct patterns of usage:
  *
  * - set_variables() is called *before* deserialize() or
  *   set_mapping( A , b , constraints , sides );
  *
  * - set_variables() is called *after* deserialize() or
  *   set_mapping( A , b , constraints , sides ).
  *
  * In the former case, the BendersBFunction is in a "well defined state" at
  * all times: after the call to set_variables() everything is there, only A
  * is empty and therefore the function does not depend on its active
  * variables x. In the latter case, however, the data is there, except that
  * the BendersBFunction has no input Variable; the object is in a
  * not-fully-consistent defined state. Having an Observer (then, Solver)
  * dealing with a call to set_variables() would be possible by issuing a
  * FunctionModVars( ... , AddVar ), but this is avoided because this method
  * is only thought to be called during initialization where the Observer is
  * not there already, whence no "issueMod" parameter.
  *
  * @param x a n-vector of pointers to ColVariable representing the x variable
  *        vector in the definition of the function. Note that the order of
  *        the variables in x is crucial, since the correspondence with A
  *        (whether already provided, or to be provided later, cf. discussion
  *        above) is positional: entry \p A[ i ][ j ] is (obviously) meant to
  *        be the coefficient of variable <tt>*x[ j ]</tt> for the i-th
  *        row. In other words, after the call to this method, <tt>x[ 0 ] ==
  *        get_active_var( 0 ), x[ 1 ] = get_active_var( 1 )</tt>, ...
  *
  * As the && implies, x become property of the BendersBFunction object. */

 void set_variables( VarVector && x );

/*--------------------------------------------------------------------------*/
 /// set the (only) sub-Block of the BendersBFunction
 /** This method sets the only sub-Block of the BendersBFunction (a.k.a. Block
  * B representing problem (B) in the definition of this BendersBFunction).
  *
  * @param block the pointer to a Block satisfying the conditions stated in
  *        the definition of this BendersBFunction.
  *
  * @param destroy_previous_block indicates whether the previous inner Block
  *        must be destroyed. The default value of this parameter is \c true,
  *        which means that the previous inner Block (if any) is destroyed and
  *        its allocated memory is released; otherwise, it is given back
  *        with nullptr as its father. The inner Block given again is never
  *        destroyed: the method then does nothing.
  *
  * If \p block == nullptr, the previous inner Block (if any) is detached and
  * the BendersBFunction is left with no inner Block. */

 void set_inner_block( Block * block , bool destroy_previous_block = true ) {
  if( ( ! v_Block.empty() ) && ( block == v_Block.front() ) )
   return;  // the given Block is already here, and it is not deleted

  if( ! v_Block.empty() )
   // un-do the BlockSolverConfig-uration of the outgoing inner Block, i.e.,
   // remove the Solver that this BendersBFunction has registered there
   unconfigure_inner_Block_Solver();

  // the outgoing inner Block is deleted, or else given back with no father
  if( ! v_Block.empty() ) {
   if( destroy_previous_block )
    delete v_Block.front();
   else if( v_Block.front()->get_f_Block() == this )
    v_Block.front()->set_f_Block( nullptr );
   }

  v_Block.clear();

  /* Detaching the inner Block, which is what a nullptr means here, leaves
   * the sub-Block vector *empty*: a null entry in it would be found by
   * whoever walks the Block tree. */

  if( block ) {
   v_Block.push_back( block );
   block->set_f_Block( this );
   }

  send_nuclear_modification();
  }

/*--------------------------------------------------------------------------*/
 using C05Function::set_par;  // restore the hidden overloaded methods
 using C05Function::get_int_par;
 using C05Function::get_dbl_par;
 using C05Function::get_str_par;
 using C05Function::get_vint_par;
 using C05Function::get_vdbl_par;
 using C05Function::get_vstr_par;

 /// set a given integer (int) numerical parameter
 /** Set a given integer (int) numerical parameter. The parameters of the
  * Solver of the inner Block are kept in a differential ComputeConfig that
  * compute() gives to that Solver, all of it to a new one and only when it
  * has changed to the same one, as LagBFunction does: they can therefore be
  * set before the inner Block has a Solver, or before a BlockSolverConfig
  * replaces it [see set_ComputeConfig()], and they are kept when
  * intSolverIndex changes. BendersBFunction takes care of the following
  * parameters:
  *
  * - intMaxIter, intMaxThread, intEverykIt (those of ThinComputeInterface):
  *   given to the Solver of the inner Block by their name. The default value
  *   is that of the Solver, if there is one, and otherwise that of
  *   C05Function.
  *
  * - intLPMaxSz: This parameter is given as CDASolver::intMaxDSol to the
  *   Solver of the inner Block; if that Solver is not a CDASolver, there
  *   being no dual solutions to keep, it is ignored, and the value is the
  *   default one. std::invalid_argument is thrown if the value is not
  *   positive. The default value for this parameter is defined by the
  *   C05Function.
  *
  * - intGPMaxSz: This parameter specifies the maximum number of Solution from
  *               the Solver of the inner Block that can be stored in the
  *   global pool, each one of which corresponds to a linearization;
  *   std::invalid_argument is thrown if it is negative. The default value
  *   for this parameter is defined by the C05Function.
  *
  *   The Solution stored in the global pool are those of get_Solution() of
  *   the inner Block, i.e., as the Solution Configuration in its BlockConfig
  *   asks, and a linearization is computed out of the dual values of the
  *   RowConstraint of the inner Block that its Solution writes back there.
  *   The coefficients and the constant of each linearization are computed
  *   when it is stored, as get_linearization_coefficients() and
  *   get_linearization_constant() give them then, and kept (the
  *   coefficients per unit weight [see inner_weight()]): a linearization read
  *   by name is the one that was stored, whatever the Solution holds. They
  *   are computed again out of the Solution only after a change of the data
  *   of the BendersBFunction (the constants after a change of b or of the
  *   sides of the inner Block, the coefficients after a change of A, of its
  *   rows or of the active Variable); the linearizations stored with their
  *   coefficients and no Solution, as the no-good cuts [see intNoGood], are
  *   deleted instead, save that removing an active Variable only takes its
  *   coefficient away [see GlobalPool::remove_coefficients()]. For this, that
  *   Solution Configuration has to ask for (at least) the dual values, as
  *   one that only holds the values of the Variable (as the
  *   ColVariableSolution that an AbstractBlock gives without a
  *   Configuration) leaves in the inner Block the dual values of its last
  *   solve, and the linearizations are then computed as that one. This is
  *   not checked, and it is the responsibility of whoever configures the
  *   inner Block.
  *
  * - intLinComp [7]: This parameter, coded bit-wise, determines how
  *                   linearizations are computed. This parameter specifies
  *   how linearization constants are computed and whether the Solution of the
  *   inner Block stored in the global pool are enough to re-compute the
  *   linearization coefficients and/or the linearization constant.
  *
  *   The first bit indicates how a linearization constant associated with the
  *   most recent call to has_linearization() must be computed. If it is set
  *   to 1, then the linearization constant is computed by using the bound
  *   provided by the Solver of the inner Block and the dual values of the
  *   Constraint handled by this BendersBFunction. More specifically, in this
  *   case, the linearization constant is computed as
  *
  *     \f[ \alpha = w \beta - g^\top \bar{x} \f]
  *
  *   where \f$ \bar{x} \f$ is the vector with the values of the active
  *   Variable of this BendersBFunction, g are the linearization coefficients
  *   associated with the last call to has_linearization(), w is
  *   inner_weight() (the weight of the Objective of the inner Block times
  *   that of this BendersBFunction) and \f$ \beta \f$ is the bound on the
  *   value of the inner Block obtained in the last call to compute() (the
  *   lower bound for a minimization, the upper bound for a maximization);
  *   this is the standard optimality cut of Benders' decomposition
  *   \f$ f( x ) \geq f( \bar{x} ) + g^\top ( x - \bar{x} ) \f$ (reversed
  *   for a maximization), with \f$ \beta \f$ in place of
  *   \f$ f( \bar{x} ) \f$, and it is exact if the inner Block is solved to
  *   optimality. The computation of g involves only the RowConstraint
  *   handled by this BendersBFunction and the mapping matrix A.
  *
  *   If the first bit is 0, the linearization constant is computed based on
  *   the dual values of all RowConstraint of the inner Block (and its
  *   sub-Block, recursively) instead, together with the reduced costs of the
  *   bounds implied by the type of its ColVariable [see
  *   compute_linearization_constant()], and does not use any bound provided
  *   by the Solver of the inner Block.
  *
  *   If the second bit is set to 1, it indicates that the Solution of the
  *   inner Block stored in the global pool contains enough information to
  *   recompute the linearization coefficients. If it is set to 0, it
  *   indicates that changes made to the inner Block that affect the
  *   linearization coefficients will result in the deletion of the
  *   linearization from the global pool.
  *
  *   If the third bit is set to 1, it indicates that the Solution of the
  *   inner Block stored in the global pool contains enough information to
  *   recompute the linearization constant. If it is set to 0, it indicates
  *   that changes made to the inner Block that affect the linearization
  *   constant will result in the deletion of the linearization from the
  *   global pool.
  *
  *   The default value for this parameter is 7, which means that all bits
  *   mentioned above are set to 1.
  *
  * - intSolverIndex [0]: This parameter is the index of the Solver of
  *   the inner Block that must be used to compute this
  *   BendersBFunction. The default value is 0, which means that the
  *   first Solver in the list of registered Solver of the inner Block
  *   is considered.
  *
  * - intNoGood [2]: This parameter, coded bit-wise, says when the
  *   linearizations are the no-good cuts, which ask nothing of the Solver
  *   of the inner Block but its bounds, and which are valid only at the
  *   points where the active Variable that appear in the mapping (those
  *   with a nonzero column in A, the only ones the value depends on) are
  *   binary. With \f$ \bar{x} \f$ the current point,
  *   \f$ S = \{\, i : \bar{x}_i = 1 \,\} \f$ and
  *
  *     \f[ d( x ) = \sum_{i \in S} x_i - \sum_{i \notin S} x_i - | S | + 1
  *     \f]
  *
  *   (the sums being over the active Variable that appear in the mapping),
  *   which is 1 at \f$ \bar{x} \f$ and nonpositive at any other binary
  *   point:
  *
  *   - the vertical linearization, given when the inner Block is
  *     infeasible, is \f$ d( x ) \leq 0 \f$, i.e., the no-good cut
  *     \f$ \sum_{i \in S} ( 1 - x_i ) + \sum_{i \notin S} x_i \geq 1 \f$
  *     that forbids \f$ \bar{x} \f$ alone, the weakest form of the
  *     combinatorial Benders cuts of Codato and Fischetti (Oper. Res. 54(4),
  *     2006);
  *
  *   - the diagonal one, given when the inner Block has been solved (kOK or
  *     kLowPrecision), is the optimality cut of the integer L-shaped method
  *     of Laporte and Louveaux (Oper. Res. Lett. 13(3), 1993)
  *
  *     \f[ f( x ) \geq ( \beta - L ) d( x ) + L \f]
  *
  *     where L is the global lower bound [see set_global_lower_bound()] and
  *     \f$ \beta \f$ is the largest between L and the lower estimate at
  *     \f$ \bar{x} \f$ [see get_lower_estimate()], i.e.,
  *     \f$ f( \bar{x} ) \f$ if the inner Block is solved to optimality;
  *     for a concave BendersBFunction (a maximization, or a negative
  *     inner_weight()) the inequality is reversed, L being the global upper
  *     bound and \f$ \beta \f$ the smallest between L and the upper
  *     estimate. std::logic_error is thrown if L is not finite.
  *
  *   If bit 0 is set, the vertical linearization is always the no-good cut,
  *   and nothing else is asked for it, i.e., neither the unbounded dual
  *   direction of the Solver of the inner Block, nor the phase one [see
  *   set_phase_one()], nor the rows with lhs > rhs; std::logic_error is
  *   thrown if the active Variable that appear in the mapping are not all
  *   binary. If bit 1 is set, the no-good cuts are given when the Solver of
  *   the inner Block gives no dual information, i.e., the diagonal one when
  *   that Solver is not a CDASolver or it has no dual solution (as a
  *   :MILPSolver of a mixed-integer inner Block), and the vertical one when
  *   no other vertical linearization is found, provided that the active
  *   Variable that appear in the mapping are binary (there is no
  *   linearization otherwise, as without the bit). In both cases,
  *   std::logic_error is thrown if one of these Variable has, at the
  *   current point, a value farther than 1e-6 from 0 and 1: the cuts are not
  *   valid out of the binary points, whence whoever uses this
  *   BendersBFunction has to keep the active Variable binary (say, a
  *   BundleSolver with intIntVars == 1). The no-good cuts are stored in the
  *   global pool with their coefficients and constant, there being no dual
  *   solution to compute them out of [see GlobalPool::store()], and they are
  *   deleted from it whenever the function changes, since, unlike the dual
  *   solutions, they do not stay valid; with the value 0 they are never
  *   given.
  *
  * Each index >= intLastBendersBFPar is the parameter of the Solver of the
  * inner Block with index Solver::intLastAlgPar plus the difference, i.e.,
  * one of those that the :Solver itself adds to the ones of Solver, whose
  * name only that Solver knows: without a Solver, it is kept by index and
  * given by its name to the first Solver there is [see name_idx_pars()].
  * Any other parameter is
  * handled by the C05Function.
  *
  * @param par The parameter to be set.
  *
  * @param value The value of the parameter. */

 void set_par( idx_type par , int value ) override;

/*--------------------------------------------------------------------------*/
 /// gives the estimate [ lo , up ] of the value to the Solver
 /** Gives the estimate [ \p lo , \p up ] of the value of the
  * BendersBFunction at the current point [see
  * ThinComputeInterface::set_value_estimate()] at once to the Solver of
  * the sub-Block, divided by inner_weight() as dblUpCutOff and dblLwCutOff
  * are: [ lo / w , up / w ] for a positive weight w, [ up / w , lo / w ]
  * for a negative one. The BendersBFunction keeps nothing: the estimate is
  * dropped for a zero weight, or if the sub-Block has no Solver yet. A
  * compute() that does not reach the one of the Solver (say, because
  * nothing has changed since the last one) takes the estimate back from
  * it, so that it serves that compute() only. */

 void set_value_estimate( double lo = - Inf< double >() ,
			  double up = Inf< double >() ) override;

/*--------------------------------------------------------------------------*/
 /// set the ostream for the log of the Solver of the sub-Block
 /** Sets the ostream upon which the Solver of the sub-Block logs [see
  * Solver::set_log()]: it is given now to the Solver, if there is one, and
  * then to any new Solver by the first compute() that uses it, before the
  * parameters, so that a strLogFileName among them prevails. Passing
  * nullptr makes the Solver mum, the current one and the new ones; until
  * this is called, the log of the Solver is left as it is, as in
  * LagBFunction::set_inner_log(). */

 void set_inner_log( std::ostream * log_stream = nullptr ) {
  f_inner_log = log_stream;
  f_inner_log_set = true;
  if( auto solver = get_solver() )
   solver->set_log( f_inner_log );
  }

/*--------------------------------------------------------------------------*/
 /// returns the ostream given to set_inner_log(), nullptr if none

 [[nodiscard]] std::ostream * get_inner_log( void ) const {
  return( f_inner_log );
  }

/*--------------------------------------------------------------------------*/
 /// set a given float (double) numerical parameter
 /** Set a given float (double) numerical parameter. BendersBFunction takes
  * care of the following parameters, which, except dblAAccMlt and the last
  * two, are kept for the Solver of the inner Block as those of
  * set_par( int ) are, with the name they have there given between
  * parenthesis:
  *
  * - dblAAccMlt
  * - dblMaxTime  ( dblMaxTime ), and dblEveryTTm ( dblEveryTTm )
  * - dblRelAcc   ( dblRelAcc )
  * - dblAbsAcc   ( dblAbsAcc )
  * - dblUpCutOff ( dblUpCutOff )
  * - dblLwCutOff ( dblLwCutOff )
  * - dblRAccLin  ( dblRAccDSol )
  * - dblAAccLin  ( dblAAccDSol )
  * - dblAZeroAbs
  * - dblAZeroRel
  *
  * dblAbsAcc, dblUpCutOff and dblLwCutOff are in the units of this
  * BendersBFunction, and compute() gives them to the Solver divided by
  * inner_weight() (by its absolute value for dblAbsAcc), and with a
  * negative weight dblUpCutOff is the lower cutoff of the Solver and
  * dblLwCutOff the upper one; with a zero weight they are not given. A NaN
  * cutoff is no cutoff, i.e., +INF for dblUpCutOff and -INF for
  * dblLwCutOff. dblRAccLin and dblAAccLin, which are about the dual
  * solutions, are ignored if the Solver is not a CDASolver, and their value
  * is then the default one. Setting dblAZeroAbs (which must be >= 0) or
  * dblAZeroRel (which must be in [ 0 , 1 )) also sets to 0 the entries of
  * the current A that the new value makes small [see
  * dbl_par_type_BendersBF]; if any is, the BendersBFunctionMod of
  * modify_rows() is issued for the rows that have changed. Each index >=
  * dblLastBendersBFPar is a parameter of the Solver, as for
  * set_par( int ). Any other parameter is handled by the C05Function.
  *
  * @param par The parameter to be set.
  *
  * @param value The value of the parameter. */

 void set_par( idx_type par , double value ) override;

/*--------------------------------------------------------------------------*/
 /// set a parameter of the Solver of the inner Block of the other types
 /** BendersBFunction has no parameter of these types of its own: each index
  * >= strLastParC05F (vintLastParC05F, ...) is the parameter of the Solver
  * of the inner Block with index Solver::strLastAlgPar (vintLastAlgPar,
  * ...) plus the difference, kept for it as those of set_par( int ) are.
  * Any other parameter is handled by the C05Function. */

 void set_par( idx_type par , std::string && value ) override;

 void set_par( idx_type par , std::vector< int > && value ) override;

 void set_par( idx_type par , std::vector< double > && value ) override;

 void set_par( idx_type par , std::vector< std::string > && value )
  override;

/** @} ---------------------------------------------------------------------*/
/*------------------- METHODS FOR HANDLING THE PARAMETERS ------------------*/
/*--------------------------------------------------------------------------*/
/** @name Handling the parameters of the BendersBFunction
 *
 * The parameters of this BendersBFunction are those of C05Function, its own
 * [see int_par_type_BendersBF and dbl_par_type_BendersBF], and those that
 * the :Solver of the inner Block adds to the ones of Solver, after them. A
 * parameter of the Solver is the value it has been given [see set_par()],
 * or else that of the Solver, or else the default; without a Solver, those
 * of the :Solver itself are the value given by index, if any, or else the
 * default, and none of the methods throws.
 *  @{ */

 [[nodiscard]] idx_type get_num_int_par( void ) const override;
 [[nodiscard]] idx_type get_num_dbl_par( void ) const override;
 [[nodiscard]] idx_type get_num_str_par( void ) const override;
 [[nodiscard]] idx_type get_num_vint_par( void ) const override;
 [[nodiscard]] idx_type get_num_vdbl_par( void ) const override;
 [[nodiscard]] idx_type get_num_vstr_par( void ) const override;

/*--------------------------------------------------------------------------*/

 [[nodiscard]] int get_int_par( idx_type par ) const override;

 [[nodiscard]] double get_dbl_par( idx_type par ) const override;

 [[nodiscard]] const std::string & get_str_par( idx_type par )
  const override;

 [[nodiscard]] const std::vector< int > & get_vint_par( idx_type par )
  const override;

 [[nodiscard]] const std::vector< double > & get_vdbl_par( idx_type par )
  const override;

 [[nodiscard]] const std::vector< std::string > & get_vstr_par(
                                               idx_type par ) const override;

/*--------------------------------------------------------------------------*/

 [[nodiscard]] int get_dflt_int_par( idx_type par ) const override;

 [[nodiscard]] double get_dflt_dbl_par( idx_type par ) const override;

 [[nodiscard]] const std::string & get_dflt_str_par( idx_type par )
  const override;

 [[nodiscard]] const std::vector< int > & get_dflt_vint_par( idx_type par )
  const override;

 [[nodiscard]] const std::vector< double > & get_dflt_vdbl_par(
                                               idx_type par ) const override;

 [[nodiscard]] const std::vector< std::string > & get_dflt_vstr_par(
                                               idx_type par ) const override;

/*--------------------------------------------------------------------------*/

 [[nodiscard]] idx_type int_par_str2idx( const std::string & name )
  const override;

 [[nodiscard]] idx_type dbl_par_str2idx( const std::string & name )
  const override;

 [[nodiscard]] idx_type str_par_str2idx( const std::string & name )
  const override;

 [[nodiscard]] idx_type vint_par_str2idx( const std::string & name )
  const override;

 [[nodiscard]] idx_type vdbl_par_str2idx( const std::string & name )
  const override;

 [[nodiscard]] idx_type vstr_par_str2idx( const std::string & name )
  const override;

/*--------------------------------------------------------------------------*/

 [[nodiscard]] const std::string & int_par_idx2str( idx_type idx )
  const override;

 [[nodiscard]] const std::string & dbl_par_idx2str( idx_type idx )
  const override;

 [[nodiscard]] const std::string & str_par_idx2str( idx_type idx )
  const override;

 [[nodiscard]] const std::string & vint_par_idx2str( idx_type idx )
  const override;

 [[nodiscard]] const std::string & vdbl_par_idx2str( idx_type idx )
  const override;

 [[nodiscard]] const std::string & vstr_par_idx2str( idx_type idx )
  const override;

/** @} ---------------------------------------------------------------------*/
/*--------- METHODS FOR HANDLING THE State OF THE BendersBFunction ---------*/
/*--------------------------------------------------------------------------*/
/** @name Handling the State of the BendersBFunction
 *  @{ */

 State * get_State( void ) const override;

/*--------------------------------------------------------------------------*/

 void put_State( const State & state ) override;

/*--------------------------------------------------------------------------*/

 void put_State( State && state ) override;

/*--------------------------------------------------------------------------*/

 void serialize_State( netCDF::NcGroup & group ,
		       const std::string & sub_group_name = "" )
  const override;

/** @} ---------------------------------------------------------------------*/
/*----------------- METHODS FOR MANAGING THE "IDENTITY" --------------------*/
/*--------------------------------------------------------------------------*/
/** @name Managing the "identity" of the BendersBFunction
 *
 * Actually implement the methods of ThinComputeInterface relative to
 * temporarily changing the "identity" of the BendersBFunction.
 *
 *  @{ */

 /// set the "identity" of the BendersBFunction
 /** Actually implement the ThinComputeInterface::set_id() by setting the
  * f_id member of the BendersBFunction class, which is initialized with
  * "this" in the constructor. BendersBFunction always uses f_id to try to
  * "lock and own" the Block. This method allows to change f_id ("lend
  * another identity"); when called with nullptr argument, the id() is reset
  * to the default "this". Also, if the inner Block is set and has
  * registered Solver, their identity is also set (or reset) in anticipation
  * that they also may have to lock() the inner Block during their line of
  * work. */

 void set_id( void * id = nullptr ) override {
  if( f_id == id )  // nothing to do
   return;          // silently (and cowardly) return

  f_id = id ? id : this;

  // propagate downwards the id change
  if( ! v_Block.empty() )
   Solver::lend_id( v_Block.front()->get_registered_solvers() , id );
  }

/** @} ---------------------------------------------------------------------*/
/*----- METHODS FOR HANDLING "ACTIVE" Variable IN THE BendersBFunction -----*/
/*--------------------------------------------------------------------------*/
/** @name Methods for handling the set of "active" Variable in the
 * BendersBFunction; this is the actual concrete implementation exploiting
 * the vector v_x of pointers.
 * @{ */

 Index get_num_active_var( void ) const override final {
  return( v_x.size() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 Index is_active( const Variable * const var ) const override final
 {
  auto idx = std::find( v_x.begin() , v_x.end() , var );
  if( idx == v_x.end() )
   return( Inf< Index >() );
  else
   return( std::distance( v_x.begin() , idx ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void map_active( c_Vec_p_Var & vars , Subset & map , bool ordered = false )
  const override final;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 Subset map_index( const std::vector< Variable * > & vars , c_Subset & nms )
  const override {
  if( vars.size() != nms.size() )
   throw( std::invalid_argument( "vars and nms sizes do not match" ) );

  Subset map( nms.size() );
  if( map.empty() )
   return( map );

  auto nmsit = nms.begin();
  auto varsit = vars.begin();
  auto mapit = map.begin();

  // for all Variable in the set
  while( varsit != vars.end() ) {
   auto var = *(varsit++);  // next variable
   auto oi = *(nmsit++);    // its original index

   if( v_x.empty() ) {
    *(mapit++) = Inf< Index >();
    continue;
    }

   // Phase 1: search backward from the original index oi down to 0.
   // If oi is no longer a valid index (because Variable(s) have been
   // deleted since the Modification was issued), the search starts at
   // the last valid index instead --- which means Phase 1 already
   // covers the entire v_x and Phase 2 below is unneeded.
   Index i = std::min( oi , Index( v_x.size() - 1 ) );
   auto avoi = v_x[ i ];
   while( var != avoi ) {
    if( ! i )
     break;
    avoi = v_x[ --i ];
    }

   if( var == avoi ) {  // the Variable was found
    *(mapit++) = i;     // this is its index
    continue;           // all done for this variable
    }

   // Phase 2: var was not found in [0, min(oi, size-1)]. Search the
   // remaining range (oi, size-1], which is non-empty only when
   // oi + 1 < v_x.size().
   if( oi + 1 < v_x.size() ) {
    i = v_x.size();
    avoi = v_x[ --i ];
    while( ( var != avoi ) && ( i > oi ) )
     avoi = v_x[ --i ];
    *(mapit++) = ( var == avoi ) ? i : Inf< Index >();
    }
   else
    *(mapit++) = Inf< Index >();

   }  // end( for all Variable )

  return( map );

  }  // end( map_index( Subset )

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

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

   if( v_x.empty() ) {
    *(mapit++) = Inf< Index >();
    continue;
    }

   // Phase 1: search backward from the original index oi down to 0.
   // If oi is no longer a valid index (because Variable(s) have been
   // deleted since the Modification was issued), the search starts at
   // the last valid index instead --- which means Phase 1 already
   // covers the entire v_x and Phase 2 below is unneeded.
   Index i = std::min( oi , Index( v_x.size() - 1 ) );
   auto avoi = v_x[ i ];
   while( var != avoi ) {
    if( ! i )
     break;
    avoi = v_x[ --i ];
    }

   if( var == avoi ) {  // the Variable was found
    *(mapit++) = i;     // this is its index
    continue;           // all done for this variable
    }

   // Phase 2: var was not found in [0, min(oi, size-1)]. Search the
   // remaining range (oi, size-1], which is non-empty only when
   // oi + 1 < v_x.size().
   if( oi + 1 < v_x.size() ) {
    i = v_x.size();
    avoi = v_x[ --i ];
    while( ( var != avoi ) && ( i > oi ) )
     avoi = v_x[ --i ];
    *(mapit++) = ( var == avoi ) ? i : Inf< Index >();
    }
   else
    *(mapit++) = Inf< Index >();

   }  // end( for all Variable )

  return( map );

  }  // end( map_index( Range )

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 Variable * get_active_var( Index i ) const override final {
  return( v_x[ i ] );
  }

/*--------------------------------------------------------------------------*/

 v_iterator * v_begin( void ) override final {
  return( new BendersBFunction::v_iterator( v_x.begin() ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 v_const_iterator * v_begin( void ) const override final {
  return( new BendersBFunction::v_const_iterator( v_x.begin() ) );
  }

/*--------------------------------------------------------------------------*/

 v_iterator * v_end( void ) override final {
  return( new BendersBFunction::v_iterator( v_x.end() ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 v_const_iterator * v_end( void ) const override final {
  return( new BendersBFunction::v_const_iterator( v_x.end() ) );
  }

/** @} ---------------------------------------------------------------------*/
/*------------- METHODS FOR MODIFYING THE BendersBFunction -----------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for modifying the BendersBFunction
 *  @{ */

/*--------------------------------------------------------------------------*/
 /// sets the mapping used to update the constraints of the sub-Block
 /** This method sets the (linear) mapping M describing how the set of
  * Constraint of the inner Block is affected by the values of the active
  * Variable x of this BendersBFunction. The affected Constraint are assumed
  * to be RowConstraint and only the left- or right-hand side (or both) of the
  * RowConstraint are affected by the values of x.
  *
  * The mapping is given by a matrix A, having m rows and n columns, and a
  * vector b with size n, where m is the number of affected Constraint and n
  * is the number of active Variable of this BendersBFunction. This mapping is
  * defined as M(x) = Ax + b, and the i-th entry of M(x), denoted by [ M(x)
  * ]_i gives the value of the left- or right-hand side (or both in the case
  * of an equality constraint) of the i-th affected RowConstraint. The pointer
  * to the i-th affected RowConstraint is given by the first element of the
  * i-th pair of the vector \p constraints. The second element of the i-th
  * pair of the vector \p constraints indicates which sides of the i-th
  * affected RowConstraint is associated with [ M(x) ]_i. Notice that if both
  * the left- and right-hand side of a Constraint are affected, but in
  * different ways, then the mapping would have two entries associated with
  * this Constraint, one for the left- and the other for the right-hand side
  * of this Constraint.
  *
  *      AT THE TIME THIS METHOD IS INVOKED, THE VARIABLES x MUST HAVE ALREADY
  *      BEEN SET AND THE NUMBER OF COLUMNS OF THE A MATRIX MUST BE EQUAL TO
  *      THE SIZE OF x. ALSO, THE NUMBER OF ROWS OF A MUST BE EQUAL TO BOTH
  *      THE SIZE OF b AND THE SIZE OF constraints. IF ANY OF THOSE CONDITIONS
  *      IS NOT MET, AN EXCEPTION IS THROWN.
  *
  * @param A The matrix A in the linear mapping.
  *
  * @param b The vector b in the linear mapping.
  *
  * @param constraints the vector of (pointers to) affected RowConstraint.
  *
  * @param sides the vector containing the affected sides of the affected
  *        RowConstraint. There is a correspondence between the vectors \p
  *        side and \p constraints: \p sides[i] is associated with \p
  *        constraints[i]. Of course, \p sides and \p constraints must have
  *        the same size.
  *
  * @param issueMod It indicates if and how the FunctionMod (with f_shift ==
  *        FunctionMod::NaNshift, i.e., "everything changed") is issued, as
  *        described in Observer::make_par().
  *
  * As the && implies, \p A, \p b, and \p constraints become property of this
  * object. */

 void set_mapping( MultiVector && A , RealVector && b ,
                   ConstraintVector && constraints ,
                   ConstraintSideVector && sides ,
                   ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// add a set of new Variable to the BendersBFunction
 /** This method adds a new set of Variable to the BendersBFunction, possibly
  * together with the columns of matrix A associated with these new Variable.
  * The method receives:
  *
  * @param nx a <tt>std::vector< ColVariable * > &&</tt> containing the
  *        pointers to k new ColVariable, which will take indices n, n + 1,
  *        ..., n + k - 1 where <tt>n = get_num_active_var()</tt> (*before*
  *        the call). Note that the order of the variables in nx dictates the
  *        index of the "active" Variable: after the call, <tt>nx[ 0 ] ==
  *        get_active_var( n ), nx[ 1 ] = get_active_var( n + 1 )</tt>,
  *        ... Also, the correspondence with nA is (see below)
  *        positional. Note that
  *
  *            IT IS EXPECTED THAT NONE OF THE NEW ColVariable IS ALREADY
  *            "ACTIVE" IN THE BendersBFunction, BUT NO CHECK IS DONE TO
  *            ENSURE THIS
  *
  *        Indeed, the check is costly, and the BendersBFunction does not
  *        really have a functional issue with repeated ColVariable. The
  *        real issue rather comes whenever the BendersBFunction is used
  *        within a Constraint or Objective that need to register itself
  *        among the "active" Variable of the BendersBFunction; this
  *        process is not structured to work with multiple copies of the same
  *        "active" Variable. Thus, a BendersBFunction used within such an
  *        object should not have repeated Variable, but if this is an issue
  *        then the check will have to be performed elsewhere.
  *
  * @param nA a MultiVector && having as many rows as the current A matrix (if
  *        the current A matrix is not empty) and exactly k columns
  *        representing the new part of the linear mapping; entry \p nA[ i ][
  *        h ] is (obviously) meant to be the coefficient of *nx[ h ] for the
  *        i-th row. This parameter is optional. If it is not provided, then
  *        the columns of the A matrix of the linear mapping associated with
  *        the new given Variable must be set later by calling, for example,
  *        set_mapping() or add_column().
  *
  * @param issueMod which decides if and how the C05FunctionModVarsAddd (since
  *        a BendersBFunction is strongly quasi-additive, and with shift() ==
  *        0 as expected) is issued, as described in Observer::make_par().
  *
  * As the && tells, nx and nA become "property" of the BendersBFunction
  * object, although this likely only happens if A is currently "empty of
  * columns" (say, only the rows have been defined, or all previous columns
  * have been deleted). */

 void add_variables( VarVector && nx , MultiVector && nA = {} ,
                     ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// add one single new Variable to the BendersBFunction
 /** Like add_variables(), but it adds just only one Variable:
  *
  * @param var is a ColVariable *, and the pointed ColVariable must *not* be
  *        already among the active Variable of the BendersBFunction.
  *
  * @param Aj is a RealVector that, if present, must have size equal to the
  *        number of rows of the current A matrix (if A is not currently
  *        empty) and contain the new column of the linear mapping associated
  *        with the new active Variable; entry \p Aj[ i ][ h ] is (obviously)
  *        meant to be the coefficient of *var for the i-th row. This
  *        parameter is optional. If it is not provided, then the column of
  *        the A matrix of the linear mapping associated with the new given
  *        Variable must be set later by calling, for example, set_mapping()
  *        or add_column().
  *
  * @param issueMod which decides if and how the C05FunctionModVarsAddd
  *        (since a BendersBFunction is strongly quasi-additive, and with
  *        shift() == 0 as expected) is issued, as described in
  *        Observer::make_par(). */

 void add_variable( ColVariable * var , c_RealVector & Aj = {} ,
                    ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// remove the i-th active Variable
 /** This method removes the active Variable whose index is \p i.
  *
  * @param i the index of the Variable to be removed. It must be an integer
  *        between 0 and get_num_active_var() - 1.
  *
  * @param issueMod decides if and how the C05FunctionModVarsRngd (since a
  *        BendersBFunction is strongly quasi-additive, and with shift() == 0
  *        as expected) is issued, as described in Observer::make_par(). */

 void remove_variable( Index i , ModParam issueMod = eModBlck )
  override final;

/*--------------------------------------------------------------------------*/
 /// remove a range of active Variable
 /** This method removes a range of "active" Variable.
  *
  * @param range contains the indices of the Variable to be deleted
  *        (hence, range.second <= get_num_active_var());
  *
  * @param issueMod decides if and how the C05FunctionModVarsRngd (since a
  *        BendersBFunction is strongly quasi-additive, and with shift() == 0
  *        as expected) is issued, as described in Observer::make_par(). */

 void remove_variables( Range range , ModParam issueMod = eModBlck )
  override final;

/*--------------------------------------------------------------------------*/
 /// remove a subset of Variable
 /** This method removes all the Variable in the given set of indices. If \p
  * nms is empty, all Variable are removed.
  *
  * @param nms a Subset & containing the indices of the Variable to be
  *        removed, i.e., integers between 0 and get_num_active_var() - 1. If
  *        \p nms is empty, all Variable are removed.
  *
  * @param ordered a bool indicating if \p nms[] is already ordered in
  *        increasing sense (otherwise this is done inside the method,
  *        which is why \p nms[] is not const).
  *
  * @param issueMod decides if and how the C05FunctionModVars (with f_shift ==
  *        0, since a BendersBFunction is strongly quasi-additive) is issued,
  *        as described in Observer::make_par(). */

 void remove_variables( Subset && nms , bool ordered = false ,
                        ModParam issueMod = eModBlck ) override final;

/*--------------------------------------------------------------------------*/
 /// modify a range of rows of the linear mapping
 /** Modifies a range of rows of the linear mapping:
  *
  * @param range contains the indices of the rows to be modified, hence
  *        <tt>range.second <= get_b().size()</tt>;
  *
  * @param nA a MultiVector && with <tt>nA.size() == range.second -
  *        range.first</tt>, and exactly as many columns as the current A
  *        matrix: entry \p nA[ i ][ h ] is (obviously) meant to be the new
  *        coefficient for the h-th variable in row <tt>range.first + i</tt>;
  *        as the && implies, \p nA becomes property of the BendersBFunction
  *        object;
  *
  * @param nb a vector of Function::FunctionValue with <tt>nb.size() ==
  *        range.second - range.first</tt>: entry \p nb[ i ] is (obviously)
  *        meant to be the new value of the constant term for row
  *        <tt>range.first + i</tt>;
  *
  * @param issueMod decides if and how the BendersBFunctionModRngd is issued,
  *        as described in Observer::make_par(). Note that shift() == NANshift
  *        (the function has changed "unpredictably"), type() ==
  *        AllLinearizationChanged (all the linearizations may have changed,
  *        although actually only a subset of them has) and BFtype() ==
  *        ModifyRows. */

 void modify_rows( MultiVector && nA , c_RealVector & nb , Range range ,
                   ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// modify a subset of rows of the linear mapping
 /** Modifies a subset of rows of the linear mapping:
  *
  * @param rows contains the indices of the rows to be modified; all entries
  *        must therefore be numbers in 0, ..., get_A().size() - 1; as the &&
  *        tells, the vector becomes property of the BendersBFunction, to be
  *        dispatched to the issued BendersBFunctionModSbst (if any);
  *
  * @param ordered tells if \p rows is already ordered by increasing index (if
  *        not it may be ordered inside, after all it becomes property of the
  *        BendersBFunction);
  *
  * @param nA a MultiVector && with \p nA.size() == \p rows.size() (with one
  *        possible exception, see later) and exactly as many columns as the
  *        current A matrix; entry \p nA[ i ][ h ] is (obviously) meant to be
  *        the new coefficient for the h-th variable in row \p rows[ i ]; as
  *        the && implies, nA becomes property of the BendersBFunction object;
  *
  * @param nb a vector of Function::FunctionValue with \p nb.size() ==
  *        \p rows.size(): entry \p nb[ i ] is (obviously) meant to be the
  *        new value of the constant term for row \p rows[ i ];
  *
  * @param issueMod which decides if and how the BendersBFunctionModSbst is
  *        issued, as described in Observer::make_par(). Note that shift() ==
  *        NANshift (the function has changed "unpredictably"),  type() ==
  *        AllLinearizationChanged (all the linearizations may have changed,
  *        although actually only a subset of them has) and BFtype() ==
  *        ModifyRows. */

 void modify_rows( MultiVector && nA , c_RealVector & nb , Subset && rows ,
                   bool ordered = false , ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// modify one single row of the linear mapping
 /** Like modify_rows(), but only for one row:
  *
  * @param i is the index of the row to be modified;
  *
  * @param Ai is the new RealVector, with exactly n = get_num_active_var()
  *        elements, to replace the existing vector of coefficients in the
  *        i-th linear mapping; as the && tells, \p Ai becomes "property" of
  *        the BendersBFunction object and physically replaces the previous
  *        vector;
  *
  * @param bi is the new constant term of the i-th mapping;
  *
  * @param issueMod decides if and how the BendersBFunctionModRngd is issued,
  *        as described in Observer::make_par(). Note that shift() == NANshift
  *        (the function has changed "unpredictably"), type() ==
  *        AllLinearizationChanged (all the linearizations may have changed,
  *        although actually only a subset of them has) and BFtype() ==
  *        ModifyRows. */

 void modify_row( Index i , RealVector && Ai , FunctionValue bi ,
                  ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// modify only the constant term of a range of rows of the linear mapping
 /** Like modify_rows( range ), but modify the constant terms only.
  *
  * @param nb a vector of Function::FunctionValue with <tt>nb.size() ==
  *        range.second - range.first</tt>: entry \p nb[ i ] is (obviously)
  *        meant to be the new value of the constant term for row
  *        <tt>range.first + i</tt>;
  *
  * @param range contains the indices of the rows to be modified, hence
  *        <tt>range.second <= get_b().size()</tt>;
  *
  * @param issueMod decides if and how the BendersBFunctionModRngd is issued,
  *        as described in Observer::make_par(). Note that type() ==
  *        AlphaChanged (all the alphas may have changed, although actually
  *        only a subset of them has) and BFtype() == ModifyCnst. The
  *        shift() is NANshift: whether a larger constant increases or
  *        decreases the function depends on the side of the RowConstraint
  *        it is mapped to and on the sense of the inner Block, and not on
  *        the constant alone (if all the values are equal, the function
  *        value has not changed and the method does nothing). */

 void modify_constants( c_RealVector & nb , Range range ,
                        ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// modify only the constant term of a subset of rows of the linear mapping
 /** Like modify_rows( subset ), but modify the constant terms only.
  *
  * @param rows contains the indices of the rows to be modified; all entries
  *        must therefore be numbers in 0, ..., get_A().size() - 1; as the &&
  *        tells, the vector becomes property of the BendersBFunction, to be
  *        dispatched to the issued BendersBFunctionModSbst (if any);
  *
  * @param ordered tells if \p rows is already ordered by increasing index
  *        (if not it may be ordered inside, after all it becomes property
  *        of the BendersBFunction);
  *
  * @param nb a vector of Function::FunctionValue with <tt>nb.size() ==
  *        rows.size()</tt>: entry \p nb[ i ] is (obviously) meant to be the
  *        new value of the constant term for row \p rows[ i ] of the linear
  *        mapping;
  *
  * @param issueMod decides if and how the BendersBFunctionModSbst is issued,
  *        as described in Observer::make_par(). Note that type() ==
  *        AlphaChanged (all the alphas may have changed, although actually
  *        only a subset of them has) and BFtype() == ModifyCnst. The
  *        shift() is NANshift: whether a larger constant increases or
  *        decreases the function depends on the side of the RowConstraint
  *        it is mapped to and on the sense of the inner Block, and not on
  *        the constant alone (if all the values are equal, the function
  *        value has not changed and the method does nothing). */

 void modify_constants( c_RealVector & nb , Subset && rows ,
                        bool ordered , ModParam issueMod );

/*--------------------------------------------------------------------------*/
 /// modify only the constant term of a range of rows of the linear mapping
 /** Like modify_rows( range ), but modify the constant terms only.
  *
  * @param nb the new values of the constants: <tt>nb[ i ]</tt> is the new
  *        value of the constant term for row <tt>range.first + i</tt>, hence
  *        \p nb must be at least as long as \p range, once \p range is
  *        restricted to the rows there are (std::invalid_argument is thrown
  *        if it is shorter);
  *
  * @param range contains the indices of the rows whose constants will be
  *        modified, hence <tt>range.second <= get_b().size()</tt>;
  *
  * @param issuePMod this parameter is ignored as this function does not issue
  *        any physical modifications.
  *
  * @param issueAMod decides if and how the BendersBFunctionModRngd is issued,
  *        as described in Observer::make_par(), hence under eDryRun the
  *        constants are not changed at all. Note that type() ==
  *        AlphaChanged (all the alphas may have changed, although actually
  *        only a subset of them has) and BFtype() == ModifyCnst. The
  *        shift() is NANshift: whether a larger constant increases or
  *        decreases the function depends on the side of the RowConstraint
  *        it is mapped to and on the sense of the inner Block, and not on
  *        the constant alone (if all the values are equal, the function
  *        value has not changed and the method does nothing). */

 void modify_constants( MF_dbl_sp nb , Range range = Block::INFRange ,
                        ModParam issuePMod = eNoBlck ,
                        ModParam issueAMod = eNoBlck );

/*--------------------------------------------------------------------------*/
 /// modify only the constant term of a subset of rows of the linear mapping
 /** Like modify_rows( subset ), but modify the constant terms only.
  *
  * @param nb the new values of the constants: <tt>nb[ i ]</tt> is the new
  *        value of the constant term for \p rows[ i ] of the linear
  *        mapping, hence \p nb must be at least as long as \p rows
  *        (std::invalid_argument is thrown if it is shorter);
  *
  * @param rows contains the indices of the rows to be modified; all entries
  *        must therefore be numbers in 0, ..., get_A().size() - 1; as the &&
  *        tells, the vector becomes property of the BendersBFunction, to be
  *        dispatched to the issued BendersBFunctionModSbst (if any);
  *
  * @param ordered tells if \p rows is already ordered by increasing index
  *        (if not it may be ordered inside, after all it becomes property
  *        of the BendersBFunction);
  *
  * @param issuePMod this parameter is ignored as this function does not issue
  *        any physical modifications.
  *
  * @param issueAMod decides if and how the BendersBFunctionModSbst is issued,
  *        as described in Observer::make_par(), hence under eDryRun the
  *        constants are not changed at all. Note that type() ==
  *        AlphaChanged (all the alphas may have changed, although actually
  *        only a subset of them has) and BFtype() == ModifyCnst. The
  *        shift() is NANshift: whether a larger constant increases or
  *        decreases the function depends on the side of the RowConstraint
  *        it is mapped to and on the sense of the inner Block, and not on
  *        the constant alone (if all the values are equal, the function
  *        value has not changed and the method does nothing). */

 void modify_constants( MF_dbl_sp nb , Subset && rows ,
			bool ordered = false ,
                        ModParam issuePMod = eNoBlck ,
                        ModParam issueAMod = eNoBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// modify only the constant term of one row of the linear mapping
 /** Like modify_constants(), but only for one row:
  *
  * @param i is the index of the row to be modified;
  *
  * @param bi is the new constant term of the i-th row of the linear mapping;
  *
  * @param issueMod which decides if and how the BendersBFunctionModRngd is
  *        issued, as described in Observer::make_par(). Note that type() ==
  *        AlphaChanged (all the alphas may have changed, although actually
  *        only a subset of them has) and BFtype() == ModifyCnst. The
  *        shift() is NANshift: whether a larger bi increases or decreases
  *        the function depends on the side of the RowConstraint the row is
  *        mapped to and on the sense of the inner Block (if bi is == the
  *        current value the method does nothing). */

 void modify_constant( Index i , FunctionValue bi ,
                       ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// add some rows to the linear mapping in the BendersBFunction
 /** Adds some rows to the linear mapping in the BendersBFunction, leaving
  * the current set of n = get_num_active_var() input Variable and all the
  * current rows:
  *
  * @param nA a k-vector of n-vectors of Function::FunctionValue representing
  *        the new rows of the A matrix in the definition of the linear
  *        mapping; entry \p nA[ i ][ j ] is (obviously) meant to be the
  *        coefficient of variable <tt>*x[ j ]</tt> for the i-th new row; as
  *        the && tells, the object (most likely, its individual rows) becomes
  *        "property" of the BendersBFunction.
  *
  * @param nb a k-vector of Function::FunctionValue representing the new
  *        entries of b vector in the definition of the linear mapping (that
  *        is, \p nb[ i ] is the constant factor of the i-th given row of the
  *        linear mapping);
  *
  * @param nc the i-th element of this vector includes the pointer to the
  *        RowConstraint associated with the given i-th row.
  *
  * @param ns the vector containing the affected sides of the affected
  *        RowConstraint. There is a correspondence between the vectors \p ns
  *        and \p nc: \p ns[i] is associated with \p nc[i], i.e., ns[i] is the
  *        affected side of the nc[i] RowConstraint. Of course, ns and nc must
  *        have the same size.
  *
  * @param issueMod decides if and how the BendersBFunctionModAdd is issued,
  *        as described in Observer::make_par().
  */

 void add_rows( MultiVector && nA , c_RealVector & nb ,
                const ConstraintVector & nc ,
                const ConstraintSideVector & ns ,
                ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// add one single new row to the linear mapping
 /** Like add_row(), but just only one row of the linear mapping:
  *
  * @param Ai is the RealVector, with exactly n = get_num_active_var()
  *        elements, with the coefficients of the new row in the mapping; as
  *        the && tells, \p Ai becomes "property" of the BendersBFunction
  *        object;
  *
  * @param bi is the constant term of the new row in the mapping;
  *
  * @param ci is the pointer to the RowConstraint for the new row.
  *
  * @param si is the #ConstraintSide for the new row.
  *
  * @param issueMod decides if and how the BendersBFunctionModAdd is issued,
  *        as described in Observer::make_par().
  */

 void add_row( RealVector && Ai , FunctionValue bi , RowConstraint * ci ,
               ConstraintSide si , ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// deletes a range of rows from the linear mapping in the BendersBFunction
 /** Deletes a range rows from the linear mapping in the BendersBFunction,
  * leaving the current set of n = get_num_active_var() input Variable and
  * all rows that are not explicitly deleted:
  *
  * @param range contains the indices of the rows to be deleted, hence
  *        <tt>range.second <= get_b().size()</tt>.
  *
  * @param issueMod decides if and how the BendersBFunctionModRngd is issued,
  *        as described in Observer::make_par().
  *
  * TODO: if the deleted rows are "too many", rather issue a FunctionMod
  * with shift() == FunctionMod::NaNshift, i.e., "everything changed"
  * (cf. delete_rows( all )). */

 void delete_rows( Range range , ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// deletes a subset of rows from the linear mapping
 /** Deletes a subset of rows from the linear mapping in the
  * BendersBFunction, leaving the current set of n = get_num_active_var()
  * input Variable and all rows that are not explicitly deleted:
  *
  * @param rows contains the indices of the rows to be deleted; all entries
  *        must therefore be numbers in 0, ..., get_A().size() - 1; as the &&
  *        tells, the vector becomes property of the BendersBFunction, to be
  *        dispatched to the issued BendersBFunctionModSbst (if any);
  *
  * @param ordered tells if \p rows is already ordered by increasing index (if
  *        not it may be ordered inside, after all it becomes property of the
  *        BendersBFunction);
  *
  * @param issueMod decides if and how the BendersBFunctionModSbst is issued,
  *        as described in Observer::make_par().
  *
  * TODO: if the deleted rows are "too many", rather issue a FunctionMod
  * with shift() == FunctionMod::NaNshift, i.e., "everything changed"
  * (cf. delete_rows( all )). */

 void delete_rows( Subset && rows , bool ordered = false ,
                   ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// deletes one single existing row from the linear mapping
 /** Like delete_rows(), but just only the i-th row of the linear mapping.
  *
  * @param i the index of the row to be deleted; it must be an integer between
  *        0 and get_A().size() - 1;
  *
  * @param issueMod decides if and how the BendersBFunctionModRngd is issued,
  *        as described in Observer::make_par().
  */

 void delete_row( Index i , ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// deletes all rows from the linear mapping in the BendersBFunction
 /** Like delete_rows( range ), but immediately removes *all* the matrix A
  * and vector b, leaving the mapping "empty". Since no previous linearization
  * is valid after deleting all rows, a FunctionMod with shift() ==
  * FunctionMod::NaNshift, i.e., "everything changed", is issued. */

 void delete_rows( ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/

 /// set the whole set of parameters of this BendersBFunction
 /** The extra Configuration of the given ComputeConfig (see
  * ComputeConfig::f_extra_Configuration), if not nullptr, is assumed to be of
  * type SimpleConfiguration< std::map< std::string , Configuration * > >. If
  * it is not of this type, an exception is thrown. The map in that
  * SimpleConfiguration is meant to provide pointers to a number of
  * Configuration, that should be used in different situations. The following
  * keys, and their corresponding Configuration, are considered:
  *
  * - "BlockConfig": a pointer to a BlockConfig to be applied to the inner
  *    Block of this BendersBFunction.
  *
  * - "BlockSolverConfig": a pointer to a BlockSolverConfig to be applied to
  *    the inner Block of this BendersBFunction.
  *
  * - "get_dual_solution_partial": a pointer to a Configuration to be passed
  *    to the method Solver::get_dual_solution() of the Solver attached to the
  *    inner Block, whenever this method is invoked for obtaining the dual
  *    values of the RowConstraint handled by this BendersBFunction (i.e., the
  *    RowConstraint that are affected by the active Variable of this
  *    BendersBFunction).
  *
  * - "get_dual_direction_partial": a pointer to a Configuration to be passed
  *    to the method Solver::get_dual_direction() of the Solver attached to
  *    the inner Block, whenever this method is invoked for obtaining the dual
  *    values of the RowConstraint handled by this BendersBFunction (i.e., the
  *    RowConstraint that are affected by the active Variable of this
  *    BendersBFunction).
  *
  * - "get_dual_partial": a pointer to a Configuration to be passed to the
  *    methods Solver::get_dual_solution() and Solver::get_dual_direction() of
  *    the Solver attached to the inner Block, whenever these methods are
  *    invoked for obtaining the dual values of the RowConstraint handled by
  *    this BendersBFunction (i.e., the RowConstraint that are affected by the
  *    active Variable of this BendersBFunction). Clearly, this key is defined
  *    for convenience, so as to avoid the need of passing two identical
  *    Configuration by means of the "get_dual_solution_partial" and
  *    "get_dual_direction_partial" keys.
  *
  * - "get_dual_solution": a pointer to a Configuration to be passed to the
  *    method Solver::get_dual_solution() of the Solver attached to the inner
  *    Block, whenever this method is invoked for obtaining the dual values of
  *    all RowConstraint of the inner Block (and their sub-Block,
  *    recursively).
  *
  * - "get_dual_direction": a pointer to a Configuration to be passed to the
  *    method Solver::get_dual_direction() of the Solver attached to the inner
  *    Block, whenever this method is invoked for obtaining the dual values of
  *    all RowConstraint of the inner Block (and their sub-Block,
  *    recursively).
  *
  * - "get_dual": a pointer to a Configuration to be passed to the methods
  *    Solver::get_dual_solution() and Solver::get_dual_direction() of the
  *    Solver attached to the inner Block, whenever these methods are invoked
  *    for obtaining the dual values of all RowConstraint of the inner Block
  *    (and their sub-Block, recursively). Clearly, this key is defined for
  *    convenience, so as to avoid the need of passing two identical
  *    Configuration by means of the "get_dual_solution" and
  *    "get_dual_direction" keys.
  *
  * If a key, that is not any of the above, is provided, an exception is
  * thrown. No pointer is kept by the BendersBFunction, so the caller can (and
  * is responsible to) delete any pointer provided.
  *
  * The parameters of the ComputeConfig are set after the extra
  * Configuration has been applied, so that those of the Solver of the inner
  * Block are kept for the Solver that a "BlockSolverConfig" has just
  * registered [see set_par()], and with no inner Block they are set all the
  * same. A name that neither this BendersBFunction nor C05Function know,
  * given while the inner Block has no Solver, may be one of the parameters
  * of the Solver to come, and it is kept for it as one given by index: if
  * it does not know it, the Solver ignores it when scfg->relax() == true,
  * while compute() throws std::invalid_argument when it is not, as this
  * method does when there is a Solver [see name_idx_pars()].
  *
  * If the given pointer to the ComputeConfig is nullptr, then the
  * Configuration of the BendersBFunction is reset to its default. This means
  * that
  *
  *  (1) all parameters of the BendersBFunction are reset to their default
  *      values, and those kept for the Solver of the inner Block are
  *      forgotten (those given by index or by name while there was no
  *      Solver included), leaving the Solver with the ones of its
  *      BlockSolverConfig (this needs no Solver);
  *
  *  (2) the inner Block (if any) is configured to its default configuration;
  *
  *  (3) the Solver that this BendersBFunction has registered in the inner
  *      Block (and in its sub-Block) are unregistered and deleted, any other
  *      one is left alone [see unconfigure_inner_Block_Solver()].
  *
  * If the given pointer to the ComputeConfig is not nullptr but its extra
  * Configuration is nullptr, then (2) and (3) above are performed. If the
  * pointer to the BlockConfig (if provided) in the extra Configuration is
  * nullptr, then (2) above is performed. If the pointer to the
  * BlockSolverConfig (if provided) in the extra Configuration is nullptr,
  * then (3) above is performed.
  *
  * @param scfg a pointer to a ComputeConfig. */

 void set_ComputeConfig( const ComputeConfig *scfg = nullptr ) override;

/** @} ---------------------------------------------------------------------*/
/*-------------------- Methods for handling Modification -------------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for handling Modification
 *  @{ */

 void add_Modification( sp_Mod mod , Observer::ChnlName chnl = 0 ) override;

/*--------------------------------------------------------------------------*/
 /// the kinds of Modification of the sub-Block the BendersBFunction reads
 /** The BendersBFunction reads of the sub-Block what may change the dual
  * solutions of its global pool and the Constraint it handles:
  *
  * - the physical Modification (eModPhys), which say how the model of the
  *   sub-Block changes, its Objective included;
  *
  * - the abstract Modification of the Constraint (eModCnsSide, eModCnsCoef
  *   and eModCnsSet), since the Constraint it handles are in the abstract
  *   representation, and so are the dynamic ones;
  *
  * - those of the Variable (eModVarSet, eModVarData and eModVarType).
  *
  * The abstract Modification of the Objective are not read, hence a
  * sub-Block that has no other use for them need not issue them; an
  * AbstractBlock reads them anyway, its abstract representation being its
  * physical one [see AbstractBlock::concerned()]. */

 [[nodiscard]] Modification::ModConcern concerned_by( void ) const override {
  return( Modification::eModAnything & ~ Modification::eModObj );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the kinds of Modification read by anyone listening to the sub-Block
 /** What the BendersBFunction reads itself [see concerned_by()] and what
  * its Solver read: unlike in Block::concerned(), the father is left out,
  * since the Modification of the sub-Block stop at the BendersBFunction
  * [see add_Modification()]. */

 [[nodiscard]] Modification::ModConcern concerned( void ) const override {
  auto c = concerned_by();
  std::scoped_lock lck( f_Solver_mutex );
  for( auto slvr : v_Solver )
   c |= slvr->concerned_by();
  return( c );
  }

/** @} ---------------------------------------------------------------------*/
/*------------ METHODS FOR Saving THE DATA OF THE BendersBFunction ---------*/
/*--------------------------------------------------------------------------*/
/** @name Saving the data of the BendersBFunction
 *  @{ */

 using Block::print;  // restore the hidden overloaded methods

 /// print information about the BendersBFunction on an ostream
 /** Prints some very basuc information about the BendersBFunction; vlvl is
  * ignored, and no "complete" format is implemented. */

void print( std::ostream & output ) override {
  output << "BendersBFunction [" << this << "]" << " with "
	 << get_num_active_var() << " active variables and a"
         << " mapping with " << get_b().size() << " rows.";
  }

 void print( std::ostream & output , char vlvl = 0 ) const override {
  output << "BendersBFunction [" << this << "]" << " with "
	 << get_num_active_var() << " active variables and a"
         << " mapping with " << get_b().size() << " rows.";
  }

/*--------------------------------------------------------------------------*/
 /// serialize a BendersBFunction into a netCDF::NcGroup
 /** Serialize a BendersBFunction into a netCDF::NcGroup. Note that,
  * BendersBFunction being both a Function and a Block, the netCDF::NcGroup
  * will have to have the "standard format of a :Block", meaning whatever is
  * managed by the serialize() method of the base Block class, plus the
  * BendersBFunction-specific data with the following format:
  *
  * - The dimension "NumVar" containing the number of columns of the A matrix,
  *   i.e., the number of active variables.
  *
  * - The dimension "NumRow" containing the number of rows of the A
  *   matrix. This dimension is optional; if it is not provided then 0 (no
  *   rows) is assumed.
  *
  * - The dimension "NumNonzero", of type netCDF::NcUint, containing the
  *   number of nonzero entries in the A matrix. This dimension is optional
  *   and determines in which format the matrix A is given. If this dimension
  *   is present, then "NumRow" must also be. If "NumNonzero" is not present,
  *   then the A matrix is given as a dense matrix. If it is present, then the
  *   A matrix is given in a sparse format as defined by the variables "Row",
  *   "Column", and "A". During serialization, the following criterion is used
  *   to decide the format in which the A matrix is stored. If at most 25% of
  *   its elements are nonzero, it is stored in sparse format; otherwise, it
  *   is stored in dense format.
  *
  * - The variable "NumNonzeroAtRow", of type netCDF::NcUint and indexed over
  *   the dimension "NumRow", containing the number of nonzero elements of the
  *   A matrix in each row.  If the dimension "NumNonzero" is not present,
  *   then this variable is ignored.  If "NumNonzero" is present, then
  *   "NumNonzeroAtRow" is optional only if "NumVar", "NumRow", and
  *   "NumNonzero" are equal. In this case, if "NumNonzeroAtRow" is not
  *   provided, then the A matrix is assumed to be the identity matrix. If
  *   "NumVar", "NumRow", and "NumNonzero" are not all equal, then
  *   "NumNonzeroAtRow" must be provided. For each i in {0, ..., NumRow-1},
  *   NumNonzeroAtRow[i] is the number of nonzero elements in the i-th row of
  *   the A matrix.
  *
  * - The variable "Column", of type netCDF::NcUint and indexed over the
  *   dimension "NumNonzero", containing the column indices of the entries of
  *   the matrix. If "NumNonzero" or "NumNonzeroAtRow" is not present, then
  *   this variable is ignored. For each k in {0, ..., NumNonzero-1}, Column[k]
  *   is the column index of the k-th nonzero entry of the A matrix, whose
  *   value is given by A[k]. "Column" stores the column indices in row-major
  *   order, that is, if (i,j) and (p,q) are the entries of the k-th and l-th
  *   nonzero elements of A, respectively, with k < l, then i <= p.
  *
  * - The variable "A", of type netCDF::NcDouble. This variable stores the
  *   values of the elements of the A matrix of the mapping. If the dimension
  *   "NumNonzero" is provided but the variable "NumNonzeroAtRow" is not, then
  *   the A matrix is assumed to be the identity matrix and the variable "A"
  *   is ignored. If both the dimension "NumNonzero" and the variable
  *   "NumNonzeroAtRow" are provided, then the "A" variable is indexed over
  *   the "NumNonzero" dimension and contains the values of the (potentially)
  *   nonzero entries of the matrix. In this case, A[k] is the value of the
  *   k-th nonzero entry, whose column index is given by Column[k]. The
  *   nonzero elements of the matrix are given in left-to-right top-to-bottom
  *   ("row-major") order. If the dimension "NumNonzero" is not present,
  *   then "A" is indexed over both the "NumRow" and "NumVar" dimensions (in
  *   this order); it contains the (row-major) representation of the matrix
  *   A. This variable is optional only if NumRow == 0.
  *
  * - The variable "b", of type netCDF::NcDouble and indexed over the
  *   dimension "NumRow", which contains the vector b. This variable is
  *   optional. If it is not provided, then we assume b[i] = 0 for each i in
  *   {0, ..., NumRow - 1}.
  *
  * - The variable "ConstraintSide", of type netCDF::NcChar and indexed over
  *   the dimension "NumRow", indicating, at position i, which side of the
  *   i-th Constraint is affected. The possible values are 'L' for the
  *   left-hand (or lower bound) side, 'R' for the right-hand (or upper bound)
  *   side, and 'B' for both sides. This variable is optional. If it is not
  *   provided, then all entries of this array are assumed to be 'B'.
  *
  * - The group "AbstractPath" containing the description of a vector of
  *   AbstractPath to the affected RowConstraints. The number of AbstractPath
  *   in that vector must be equal to the number of rows of the A matrix and,
  *   therefore, the dimension associated with the number of AbstractPath is
  *   "NumRow". The i-th AbstractPath in this vector must be the path to the
  *   i-th affected RowConstraint (which is associated with the i-th row of
  *   the A matrix). This group is optional only if NumRow == 0. Each
  *   AbstractPath is taken with respect to the inner Block of this
  *   BendersBFunction (i.e., the inner Block of this BendersBFunction must be
  *   the reference Block of the path).
  *
  * - The group "Block", containing the description of the inner Block. */

 void serialize( netCDF::NcGroup & group ) const override;

/** @} ---------------------------------------------------------------------*/
/*------- METHODS DESCRIBING THE BEHAVIOR OF THE BendersBFunction ----------*/
/*--------------------------------------------------------------------------*/
/** @name Methods describing the behavior of the BendersBFunction
 *  @{ */

 /// compute the BendersBFunction
 /** Writes the mapping in the sides of the RowConstraint of the inner Block
  * (if the point or the mapping have changed), gives the Solver of the
  * inner Block the parameters kept for it [see set_par()], and solves it;
  * with nothing changed and a final status of the last solve, that status
  * is returned with no solve. A CDASolver is then asked for the dual
  * values that the linearization reads, with NaN written before in all of
  * them: if it leaves NaN one of the RowConstraint of the mapping, or one
  * of the other Constraint when the constant is computed out of the dual
  * values [see intLinComp], kError is returned, and no diagonal
  * linearization is given. A dual direction with a NaN left is no dual
  * direction, and the vertical linearization comes from the rows with
  * lhs > rhs, the phase one or the no-good cuts [see has_linearization()];
  * kError is returned if none of them can be there. */

 int compute( bool changedvars = true ) override;

/*--------------------------------------------------------------------------*/
 /// returns the value of the BendersBFunction
 /** This method returns an approximation to the value of this
  * BendersBFunction associated with the most recent call to compute(). The
  * returned value depends on the sense of the Objective of the sub-Block. If
  * the sense of the Objective of the sub-Block is "minimization", then this
  * method returns a valid upper bound on the optimal objective function value
  * of the sub-Block (see Solver::get_ub()). If the sense of the Objective of
  * the sub-Block is "maximization", then this method returns a valid upper
  * bound on the optimal objective function value of the sub-Block (see
  * Solver::get_lb()). If compute() has returned kInfeasible, then it
  * returns + Inf< FunctionValue >() times the weight of the inner Block
  * [see inner_weight()] for a minimization and - Inf< FunctionValue >()
  * times it for a maximization.
  *
  * Notice that if compute() has never been invoked, then the value returned
  * by this method is meaningless. Moreover, if this BendersBFunction does not
  * have a sub-Block or its sub-Block does not have a Solver attached to it,
  * then an exception is thrown. */

 FunctionValue get_value( void ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// sets a global lower bound on the value of the BendersBFunction
 /** Sets a value that the BendersBFunction is known to be not below at any
  * point, e.g., 0 when the Objective of the sub-Block is a sum of squares;
  * it is not checked, and it is returned as it is by
  * get_global_lower_bound(). The default - Inf< FunctionValue >() means
  * that none is known. */

 void set_global_lower_bound( FunctionValue lb ) { f_global_LB = lb; }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the global lower bound given by set_global_lower_bound()

 FunctionValue get_global_lower_bound( void ) override {
  return( f_global_LB );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// sets the phase one that gives the vertical linearizations
 /** Sets a BendersBFunction \p f1 with the same active Variable as this one,
  * in the same order, whose inner Block is a copy of the inner Block of this
  * one [see AbstractBlock::mirror()] in which the Constraint handled by
  * this BendersBFunction are relaxed by nonnegative slacks and the
  * Objective minimizes their weighted sum: the value of \p f1 is the least
  * violation of these Constraint, positive exactly where the inner Block of
  * this BendersBFunction is infeasible.
  *
  * When the inner Block is infeasible, its Solver gives no unbounded dual
  * direction (as a Solver of convex QPs usually does not) and no Constraint
  * has lhs > rhs, the vertical linearization is that of \p f1: \p f1 is
  * computed, its optimal dual solution is written in the Constraint of the
  * inner Block of which those of the copy are the copies (0 in those that
  * have none), where it is a dual direction since the Objective of the copy
  * is zero on the Variable of the inner Block, and the linearization is
  * \f$ g^\top x + \alpha \le 0 \f$ with \f$ g^\top x + \alpha \f$ the
  * linearization of \p f1 scaled by the ratio of the weights of the two
  * inner Block [see inner_weight()], which no x where the inner Block is
  * feasible violates. One is given at each point, and only for an inner
  * Block that minimizes.
  *
  * When the Solver of the inner Block says kUnbounded (as a Solver of
  * convex QPs may do for an inner Block that is infeasible by less than its
  * own tolerance) and \p f1 gives a linearization, compute() returns
  * kInfeasible, and the value and the vertical linearization are those of
  * an infeasible inner Block.
  *
  * With \p first, the vertical linearization is that of \p f1 whenever \p
  * f1 gives one, and the unbounded dual direction of the Solver, or the
  * Constraint with lhs > rhs, only when it does not: this is the choice of
  * the costs of the slacks of \p f1 deciding which cut is taken, which the
  * unbounded dual direction the Solver happens to give does not let one
  * make.
  *
  * \p f1 is not owned by this BendersBFunction, its inner Block has to have
  * its Solver and it must outlive this BendersBFunction; nullptr, the
  * default, means no phase one. */

 void set_phase_one( BendersBFunction * f1 , bool first = false );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// sets the replica that gives the Pareto-optimal cuts
 /** Sets a BendersBFunction \p fc whose inner Block is a copy of the inner
  * Block of this one [see AbstractBlock::mirror()], with the same mapping,
  * and whose active Variable, as many as those of this one and in the same
  * order, are not those of this one but hold the *core point* \f$ x^\circ
  * \f$, a point in the relative interior of the set where the value
  * function is evaluated. Its linearizations are those of the very same
  * value function at \f$ x^\circ \f$, hence valid everywhere, and the
  * diagonal one is Pareto-optimal (Papadakos): it is given as one more
  * diagonal linearization at each point, after those of the Solver of the
  * inner Block [see compute_new_linearization()], its constant being that
  * of \p fc scaled by the ratio of the weights of the two inner Block [see
  * inner_weight()]. Each time it is given the core point is moved towards
  * the point where this BendersBFunction is,
  * \f$ x^\circ \leftarrow x^\circ + m ( x - x^\circ ) \f$ with \f$ m
  * \f$ = \p move, so that it keeps track of where the Solver using this
  * BendersBFunction goes.
  *
  * \p fc is not owned by this BendersBFunction, its inner Block has to have
  * its Solver and it must outlive this BendersBFunction; nullptr, the
  * default, means no Pareto-optimal cuts. */

 void set_pareto( BendersBFunction * fc , double move = 0 );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns a lower estimate of the BendersBFunction
 /** This method returns the lower bound of the Solver of the sub-Block (its
  * upper bound if inner_weight() is negative) times inner_weight(), which
  * is below get_value() when the Solver has stopped before optimality, as
  * at a cutoff or at a loose accuracy; with an infeasible sub-Block, or no
  * Solver, it returns get_value(). */

 FunctionValue get_lower_estimate( void ) override {
  return( estimate( true ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns an upper estimate of the BendersBFunction
 /** This method returns the upper bound of the Solver of the sub-Block (its
  * lower bound if inner_weight() is negative) times inner_weight(); with an
  * infeasible sub-Block, or no Solver, it returns get_value(). */

 FunctionValue get_upper_estimate( void ) override {
  return( estimate( false ) );
  }

/*--------------------------------------------------------------------------*/
 /// returns the "constant term" of the BendersBFunction

 FunctionValue get_constant_term( void ) const override;

/*--------------------------------------------------------------------------*/
 /// the weight of the Objective of the inner Block
 /** The weight of the Objective of the inner Block [see
  * Block::set_objective_weight()] times that of the BendersBFunction, which
  * as its ancestor multiplies it: the value of the BendersBFunction and its
  * linearizations are those of the Solver of the inner Block multiplied by
  * it, since that Solver does not see it. */

 double inner_weight( void ) const {
  return( get_objective_weight() *
          ( ( v_Block.empty() || ( ! v_Block.front() ) ) ? 1 :
            v_Block.front()->get_objective_weight() ) );
  }

/*--------------------------------------------------------------------------*/
 /// returns true only if this BendersBFunction is convex
 /** This method returns true only if this BendersBFunction is convex. If this
  * BendersBFunction has no sub-Block or the sense of the Objective of its
  * sub-Block is maximization, then this method returns false. Otherwise, it
  * returns true. Convexity is assumed, not checked: the answer only relies
  * on the sense of the Objective, and it is correct when Y is convex and
  * the sub-Block has no integer variables. */

 bool is_convex( void ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns true only if this BendersBFunction is concave
 /** This method returns true only if this BendersBFunction is concave. If
  * this BendersBFunction has no sub-Block or the sense of the Objective of
  * its sub-Block is minimization, then this method returns false. Otherwise,
  * it returns true. Concavity is assumed, not checked: the answer only
  * relies on the sense of the Objective, and it is correct when Y is convex
  * and the sub-Block has no integer variables. */

 bool is_concave( void ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns true only if this BendersBFunction is linear
 /** Method that returns true only if this BendersBFunction is linear. In
  * particular (and probably very rare) cases, this Function could be
  * linear. We do not attempt to find this out and this method simply returns
  * \c false. */

 bool is_linear( void ) override { return( false ); }

/*--------------------------------------------------------------------------*/
 /// tells whether a linearization is available

 bool has_linearization( bool diagonal = true ) override final;

/*--------------------------------------------------------------------------*/
 /// compute a new linearization for this BendersBFunction

 bool compute_new_linearization( bool diagonal = true ) override final;

/*--------------------------------------------------------------------------*/
 /// store a linearization in the global pool

 void store_linearization( Index name , ModParam issueMod = eModBlck )
  override final;

/*--------------------------------------------------------------------------*/

 bool is_linearization_there( Index name ) const override final {
  return( global_pool.is_linearization_there( name ) );
 }

/*--------------------------------------------------------------------------*/

 bool is_linearization_vertical( Index name ) const override final {
  return( global_pool.is_linearization_vertical( name ) );
 }

/*--------------------------------------------------------------------------*/
 /// stores a combination of the given linearizations
  /** This method creates a combination of the given set of linearizations,
  * with the given coefficients, and stores it into the global pool of
  * linearizations with the given name.
  *
  * BendersBFunction can produce two types of linearizations: diagonal and
  * vertical ones. For a combination of linearizations to be valid, it must
  * satisfy one of the following two conditions:
  *
  * -# It is a combination involving only vertical linearizations, and each
  *    coefficient (multiplier) must be nonnegative (actually, greater than or
  *    equal to - #dblAAccMlt).
  *
  * -# It is a combination involving at least one diagonal linearization, each
  *    coefficient (multiplier) must be nonnegative (actually, greater than or
  *    equal to - #dblAAccMlt), and the sum of the coefficients of the
  *    diagonal linearizations must be approximately equal to 1:
  *
  *    abs( 1 - sum coefficients of diagonal linearizations )
  *      <= K * #dblAAccMlt
  *
  *    where K is the number of linearizations being combined.
  *
  * In the first case, the resulting linearization is a vertical one, while in
  * the second case it is a diagonal linearization. If none of the above two
  * conditions are met, an exception is thrown. */

 void store_combination_of_linearizations(
			    c_LinearCombination & coefficients , Index name ,
			    ModParam issueMod = eModBlck )
  override final;

/*--------------------------------------------------------------------------*/
 /// specify which linearization is "the important one"

 void set_important_linearization( LinearCombination && coefficients )
  override final {
  global_pool.set_important_linearization( std::move( coefficients ) );
  }

/*--------------------------------------------------------------------------*/
 /// return the combination used to form "the important linearization"

 c_LinearCombination & get_important_linearization_coefficients( void )
  const override final {
  return( global_pool.get_important_linearization_coefficients() );
  }

/*--------------------------------------------------------------------------*/
 /// delete the given linearization from the global pool of linearizations

 void delete_linearization( Index name ,
                            ModParam issueMod = eModBlck ) override final;

/*--------------------------------------------------------------------------*/

 void delete_linearizations( Subset && which , bool ordered = true ,
                             ModParam issueMod = eModBlck ) override final;

/*--------------------------------------------------------------------------*/

 void get_linearization_coefficients( FunctionValue * g ,
				      Range range = Block::INFRange ,
                                      Index name = Inf< Index >() ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void get_linearization_coefficients( SparseVector & g ,
				      Range range = Block::INFRange ,
                                      Index name = Inf< Index >() ) override;

/*--------------------------------------------------------------------------*/

 void get_linearization_coefficients( FunctionValue * g , c_Subset & subset  ,
				      bool ordered = false ,
                                      Index name = Inf< Index >() ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void get_linearization_coefficients( SparseVector & g , c_Subset & subset ,
				      bool ordered = false ,
                                      Index name = Inf< Index >() ) override;

/*--------------------------------------------------------------------------*/
 /// return the constant term of a linearization

 FunctionValue get_linearization_constant( Index name = Inf< Index >() )
  override final;

/*--------------------------------------------------------------------------*/
 /// return a pointer to the (only) sub-Block of the BendersBFunction
 /** This method returns a pointer to the only sub-Block of the
  * BendersBFunction (a.k.a. Block B representing problem (B) in the
  * definition of this BendersBFunction). If this BendersBFunction has no
  * sub-Block, a \c nullptr is returned.
  */

 Block * get_inner_block( void ) const {
  if( v_Block.empty() )
   return( nullptr );
  return( v_Block.front() );
  }

/*--------------------------------------------------------------------------*/
 /// returns a (const reference) to the current A matrix in the mapping

 const MultiVector & get_A( void ) const { return( v_A ); }

/*--------------------------------------------------------------------------*/
 /// returns a (const reference) to the current b vector in the mapping

 const RealVector & get_b( void ) const { return( v_b ); }

/*--------------------------------------------------------------------------*/
 /// returns a (const reference) to the constraint vector of the mapping
 /** Returns a const reference to the vector of pointers
  *     [ C_i ]_{i in I}
  * to RowConstraint(s) of the inner Block that the mapping
  *     M_i( x ) = ( A x + b )_i
  * is associated with. The i-th element is the RowConstraint pointed by
  * C_i, whose left- and/or right-hand side is set to M_i( x ) according
  * to the corresponding entry of get_sides(). The vector has the same
  * size as get_A() and get_b(). */

 const ConstraintVector & get_constraints( void ) const
  { return( v_constraints ); }

/*--------------------------------------------------------------------------*/
 /// returns a (const reference) to the side vector of the mapping
 /** Returns a const reference to the vector of #ConstraintSide(s)
  *     [ S_i ]_{i in I}
  * specifying, for every mapping row i, which side(s) of the RowConstraint
  * pointed by get_constraints()[ i ] is/are set to M_i( x ) = ( A x + b )_i.
  * The vector has the same size as get_A() and get_b(). */

 const ConstraintSideVector & get_sides( void ) const
  { return( v_sides ); }

/*--------------------------------------------------------------------------*/
 /// returns a pointer to the Solver attached to the sub-Block (if any)
 /** This method returns a pointer to the Solver attached to the sub-Block of
  * this BendersBFunction. The template parameter \p T indicates the type of
  * Solver whose pointer will be returned; its default value is Solver. If
  *
  * - this BendersBFunction does not have a sub-Block; or
  *
  * - the sub-Block of this BendersBFunction does not have a Solver attached
  *   to it; or
  *
  * - the Solver attached to the sub-Block is not or does not derive from \p T
  *
  * then a nullptr is returned. Otherwise, a pointer of type \p T is returned.
  */

 template< class T = Solver >
 inline T * get_solver( Index solver_index = Inf< Index >() ) const {
  if( v_Block.empty() )
   return( nullptr );

  if( v_Block.front()->get_registered_solvers().empty() )
   return( nullptr );

  auto & registered_solvers = v_Block.front()->get_registered_solvers();

  if( solver_index == Inf< Index >() )
   solver_index = f_inner_solver_index;

  if( solver_index >= registered_solvers.size() )
   return( nullptr );

  return( dynamic_cast< T * >( *std::next( registered_solvers.begin() ,
					   solver_index ) ) );
 }

/*--------------------------------------------------------------------------*/

 /// get the whole set of parameters of this BendersBFunction
 /** The extra Configuration (see ComputeConfig::f_extra_Configuration) of the
  * ComputeConfig of the BendersBFunction is a
  * SimpleConfiguration< std::map< std::string , Configuration * > >, as in
  * set_ComputeConfig(), whose keys "BlockConfig" and "BlockSolverConfig"
  * hold the :BlockConfig and the :BlockSolverConfig of the inner Block of
  * this BendersBFunction.
  *
  * If an appropriate extra Configuration is not provided in \p ocfg (either
  * \p ocfg is nullptr or ocfg->f_extra_Configuration does not have the type
  * above), the extra Configuration in \p ocfg is deleted (if any) and a new
  * SimpleConfiguration< std::map< std::string , Configuration * > > is
  * constructed.
  *
  * If an appropriate extra Configuration is provided, then it is used to
  * obtain the BlockConfig (see BlockConfig::get()) and the BlockSolverConfig
  * (see BlockSolverConfig::get()) of the inner Block, which are put in the
  * map under the two keys above if it does not have them.
  *
  * The parameters of this BendersBFunction (that are not related with its
  * inner Block), are obtained via a call to
  * ThinComputeInterface::get_ComputeConfig(). So, please take a look at
  * ThinComputeInterface::get_ComputeConfig() to understand the behavior of
  * this method and how it may affect the (possibly) given \p ocfg.
  *
  * @param all see ThinComputeInterface::get_ComputeConfig().
  *
  * @param ocfg a pointer to a ComputeConfig.
  *
  * @return a pointer to the ComputeConfig of this BendersBFunction. */

 ComputeConfig * get_ComputeConfig
 ( bool all = false , ComputeConfig * ocfg = nullptr ) const override;

/** @} ---------------------------------------------------------------------*/
/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

/*--------------------------------------------------------------------------*/
/*--------------------------- PROTECTED METHODS ----------------------------*/
/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/*--------------------------- PROTECTED FIELDS  ----------------------------*/
/*--------------------------------------------------------------------------*/

 VarVector v_x;       ///< the pointer to the active variables x

 MultiVector v_A;     ///< the A matrix of the mapping A x + b

 RealVector v_b;      ///< the b vector of the mapping A x + b

 ConstraintVector v_constraints;
 ///< the pointers to RowConstraint

 std::vector< std::unique_ptr< AbstractPath > > v_paths_to_constraints;
 ///< The AbstractPath to the affected RowConstraint

 ConstraintSideVector v_sides;
 ///< the affected sides of the affected RowConstraint
 /**< The affected sides of the affected RowConstraint. There is a
  * correspondence between the vectors v_side and v_constraints: v_sides[i] is
  * associated with v_constraints[i]. */

 bool f_constraints_are_updated = false;
 ///< indicates whether the constraints of the sub-Block are updated

 int f_solver_status = 0;
 ///< the most recent status returned by the Solver of the sub-Block

 bool f_solver_changed = true;
 ///< whether the sub-Block or its Solver changed since the last solve
 /**< Set by any Modification of the sub-Block that is not ignored, by a
  * new ComputeConfig and by intSolverIndex; compute( false ) returns the
  * status of the last solve without solving again only if this is false,
  * the Solver is the same [see same_solver()], no parameter of it has
  * changed [see f_CC] and the status is final [see compute()]. */

 Solver * f_last_solver = nullptr;
 ///< the Solver of the sub-Block at the last solve, nullptr if none

 unsigned long f_last_solver_version = 0;
 ///< the Block::get_Solver_version() of the sub-Block at the last solve
 /**< A Solver of the sub-Block is the one of the last solve only if both
  * its address and this version are the same [see same_solver()]: a Solver
  * deleted by someone else and a new one allocated at its address are
  * thus told apart. */

 ComputeConfig f_CC;
 ///< the parameters given to the Solver of the sub-Block
 /**< A differential ComputeConfig with all the parameters of the Solver of
  * the sub-Block that this BendersBFunction has been given [see
  * set_par()], and the accuracy and the cutoffs in the units of the Solver
  * [see add_scaled_parameters()]: compute() gives it to the Solver whenever
  * it has changed [see f_CC_changed] or the Solver is a new one, as
  * LagBFunction does. It is relaxed, so that a Solver that is not a
  * CDASolver ignores those of the dual solutions. A reset of the
  * parameters [see set_ComputeConfig()] empties it. */

 bool f_CC_changed = false;
 ///< whether f_CC has changed since it was last given to the Solver

 /// the type of a parameter, i.e., which of the *_par_str2idx() knows it
 enum class par_kind { eInt , eDbl , eStr , eVInt , eVDbl , eVStr };

 /// parameters of the Solver of the inner Block given by index, by type
 template< class T >
 using v_idx_par = std::vector< std::pair< idx_type , T > >;

 v_idx_par< int > v_pnd_int;
 /**< The parameters of the :Solver of the inner Block (those with index >=
  * intLastBendersBFPar) given by index while the inner Block has no Solver,
  * whose name only the Solver knows: name_idx_pars() translates them into
  * their names, and keeps them in f_CC, as soon as there is one. */

 v_idx_par< double > v_pnd_dbl;                         ///< as v_pnd_int
 v_idx_par< std::string > v_pnd_str;                    ///< as v_pnd_int
 v_idx_par< std::vector< int > > v_pnd_vint;            ///< as v_pnd_int
 v_idx_par< std::vector< double > > v_pnd_vdbl;         ///< as v_pnd_int
 v_idx_par< std::vector< std::string > > v_pnd_vstr;    ///< as v_pnd_int

 std::vector< std::pair< std::string , par_kind > > v_pnd_chk;
 /**< The names that neither this BendersBFunction nor C05Function know,
  * given by a ComputeConfig with relax() == false while the inner Block has
  * no Solver: they are kept in f_CC as all the others, and here with their
  * type, and name_idx_pars() throws if the Solver does not know them, as
  * set_ComputeConfig() does when there is a Solver. */

 bool f_reset = false;
 ///< the parameters are being reset: those of the Solver are not kept

 std::ostream * f_inner_log = nullptr;
 ///< the log of the Solver of the sub-Block [see set_inner_log()]

 bool f_inner_log_set = false;
 ///< true if set_inner_log() has been called

 double f_abs_acc = std::numeric_limits< double >::quiet_NaN();
 ///< dblAbsAcc, in the units of this BendersBFunction, NaN if not given

 double f_up_cut = std::numeric_limits< double >::quiet_NaN();
 ///< dblUpCutOff, in the units of this BendersBFunction, NaN if not given

 double f_lw_cut = std::numeric_limits< double >::quiet_NaN();
 ///< dblLwCutOff, in the units of this BendersBFunction, NaN if not given

 char f_dual_nan = 0;
 ///< which dual values read by a linearization the Solver has not written
 /**< Set after each dual solution or dual direction asked to the Solver of
  * the sub-Block [see fetch_dual_solution(), fetch_dual_direction() and
  * check_inner_duals()]: bit 0 if one of the RowConstraint of the mapping
  * has no dual value, bit 1 if one of the other Constraint has none. */

 char f_dir_fetched = 0;
 ///< what the sub-Block holds of the dual direction of the last compute()
 /**< As #f_dual_fetched, for the dual direction: 0 if it is not known to
  * hold any of it, 1 if it holds the part of the RowConstraint of the
  * mapping, 2 if it holds all of it [see fetch_dual_direction()], 3 if it
  * holds the zeros of the cut of the rows with lhs > rhs [see
  * vertical_duals()]. */

 bool f_dir_bad = false;
 ///< the dual direction of the last compute() has dual values unwritten

 bool f_diagonal_linearization_required = false;
 ///< indicates whether a diagonal linearization is required

 char f_dual_fetched = 0;
 ///< what the sub-Block holds of the dual solution of the last compute()
 /**< 0 if it is not known to hold any of it, 1 if it holds the dual values
  * that #f_get_dual_solution_partial_config asks for, 2 if it holds those
  * that #f_get_dual_solution_config asks for [see fetch_dual_solution()].
  * Anything that may write other dual values in the sub-Block, or change
  * the meaning of these, sets it back to 0. */

 bool f_lin_cached = false;
 ///< #v_lin_g holds the coefficients of the last diagonal linearization

 FunctionValue f_lin_weight = 0;
 ///< the inner_weight() with which #v_lin_g has been computed

 std::vector< FunctionValue > v_lin_g;
 ///< the coefficients of the diagonal linearization of the last compute()
 /**< The coefficients of the diagonal linearization of the last compute(),
  * for all the active Variable, valid if #f_lin_cached [see
  * diagonal_coefficients()]. */

 bool f_lin_alpha_cached = false;
 ///< #f_lin_alpha is the constant of the diagonal linearization in #v_lin_g

 FunctionValue f_lin_alpha = 0;
 ///< the constant of the diagonal linearization computed from the bound
 /**< The constant of the diagonal linearization of the last compute(),
  * computed from the bound [see compute_linearization_constant_from_bound()]
  * at the values of the active Variable in #v_lin_x, valid if
  * #f_lin_alpha_cached. */

 std::vector< FunctionValue > v_lin_x;
 ///< the values of the active Variable at which #f_lin_alpha is computed

 FunctionValue AAccMlt; ///< maximum absolute error in the multipliers

 FunctionValue AZeroAbs = 0;  ///< absolute threshold of the zero of A

 FunctionValue AZeroRel = 0;  ///< relative threshold of the zero of A

 bool f_ignore_modifications = false; ///< ignore any Modification

 FunctionValue f_global_LB = - Inf< FunctionValue >();
 ///< the global lower bound given by set_global_lower_bound()

 BendersBFunction * f_phase_one = nullptr;
 ///< the phase one given by set_phase_one()

 bool f_p1_first = false;
 ///< whether the phase one comes before the dual direction [see
 ///< set_phase_one()]

 bool f_p1_tried = false;
 ///< the phase one has been asked at the current point

 bool f_p1_cut = false;
 ///< the current vertical linearization is the one of the phase one

 bool f_p1_ok = false;

 BendersBFunction * f_pareto = nullptr;
 ///< the replica giving the Pareto-optimal cuts [see set_pareto()]

 double f_pareto_move = 0;  ///< how the core point moves [see set_pareto()]

 bool f_par_tried = false;  ///< the Pareto-optimal cut asked at this point
 bool f_par_cut = false;    ///< the last linearization is the Pareto one

 FunctionValue f_par_alpha = 0;  ///< the constant of the Pareto one

 int f_no_good = 2;  ///< when the linearizations are the no-good cuts
                     ///< [see intNoGood]

 bool f_ng_cut = false;  ///< the current linearization is a no-good cut

 char f_ng_given = 0;
 ///< the no-good cuts given at the current point, bit 0 the vertical one
 ///< and bit 1 the diagonal one

 FunctionValue f_ng_alpha = 0;  ///< the constant of the no-good cut

 std::vector< FunctionValue > v_ng_g;
 ///< the coefficients of the no-good cut, for all the active Variable
 ///< the phase one has given a linearization at the current point

 FunctionValue f_p1_alpha = 0;
 ///< the constant of the vertical linearization of the phase one

 void * f_id; ///< the "identity" of the BendersBFunction

 int LinComp; ///< determines how linearizations are computed

 int f_inner_solver_index = 0; ///< the index of the Solver of the inner Block

 BlockSolverConfig * f_BSC = nullptr;
 ///< the clear()-ed BlockSolverConfig that configured the inner Block
 /**< The clone of the BlockSolverConfig that has actually been apply()-ed to
  * the inner Block, kept clear()-ed: apply()-ing it removes all and only the
  * Solver that it has registered there [see BlockSolverConfig::apply()],
  * which is how the configuration is un-done when the inner Block is
  * released, replaced or destroyed. A clone is necessary because the same
  * BlockSolverConfig is typically apply()-ed to many Block, while the record
  * of the registered Solver that its cleared apply() uses is per-Block.
  * nullptr if the inner Block has not been BlockSolverConfig-ured. */

 Configuration * f_get_dual_solution_config = nullptr;
 ///< Configuration to be passed to Solver::get_dual_solution()
 /**< Configuration to be passed to the method Solver::get_dual_solution() of
  * the Solver attached to the inner Block, whenever this method is invoked
  * for obtaining the dual values of all RowConstraint of the inner Block (and
  * their sub-Block, recursively). */

 Configuration * f_get_dual_direction_config = nullptr;
 ///< Configuration to be passed to Solver::get_dual_direction()
 /**< Configuration to be passed to the method Solver::get_dual_direction() of
  * the Solver attached to the inner Block, whenever this method is invoked
  * for obtaining the dual values of all RowConstraint of the inner Block (and
  * their sub-Block, recursively). */

 Configuration * f_get_dual_solution_partial_config = nullptr;
 ///< Configuration to be passed to Solver::get_dual_solution()
 /**< Configuration to be passed to the method Solver::get_dual_solution() of
  * the Solver attached to the inner Block, whenever this method is invoked
  * for obtaining the dual values of the RowConstraint handled by this
  * BendersBFunction (i.e., the RowConstraint that are affected by the active
  * Variable of this BendersBFunction). */

 Configuration * f_get_dual_direction_partial_config = nullptr;
 ///< Configuration to be passed to Solver::get_dual_direction()
 /**< Configuration to be passed to the method Solver::get_dual_direction() of
  * the Solver attached to the inner Block, whenever this method is invoked
  * for obtaining the dual values of the RowConstraint handled by this
  * BendersBFunction (i.e., the RowConstraint that are affected by the active
  * Variable of this BendersBFunction). */

/*--------------------------------------------------------------------------*/
/*--------------------- PRIVATE PART OF THE CLASS --------------------------*/
/*--------------------------------------------------------------------------*/

 private:

/*--------------------------------------------------------------------------*/
/*---------------------- PRIVATE TYPES OF THE CLASS ------------------------*/
/*--------------------------------------------------------------------------*/

 /// private enum for describing the behaviour of a function when it changes
 enum function_value_behaviour {
  unchanged ,
  increase ,
  decrease ,
  unknown
  };

/*--------------------------------------------------------------------------*/
/*-------------------------- PRIVATE CLASSES -------------------------------*/
/*--------------------------------------------------------------------------*/

 /// A convenience class for representing the global pool of linearizations
 class GlobalPool {

 public:

  static constexpr auto NaN =
    std::numeric_limits< FunctionValue >::quiet_NaN();

/*--------------------------------------------------------------------------*/

  GlobalPool() = default;

/*--------------------------------------------------------------------------*/

  ~GlobalPool();

/*--------------------------------------------------------------------------*/
  /// de-serialize a GlobalPool out of the given netCDF::NcGroup
  /** De-serialize a GlobalPool out of the given netCDF::NcGroup; see
   * GlobalPool::serialize() for a description of the format.
   *
   * @param group a netCDF::NcGroup out of which the GlobalPool will be
   *        de-serialized. */

  void deserialize( const netCDF::NcGroup & group );

/*--------------------------------------------------------------------------*/
  /// serialize this GlobalPool into the given netCDF::NcGroup
  /** This function serializes this GlobalPool into the given
   * netCDF::NcGroup. The netCDF::NcGroup \p group will contain the following
   * data:
   *
   * - The dimension "BendersBFunction_MaxGlob" containing 1 + the maximum
   *   active name in the global pool; this means that there can be only
   *   BendersBFunction_MaxGlob nonempty entries in the global pool, and the
   *   largest possible name of an active entry is BendersBFunction_MaxGlob -
   *   1. This variable is optional. If it is not present then 0 (empty
   *   global pool) is assumed.
   *
   * - The variable "BendersBFunction_Type", of type netCDF::NcByte and
   *   indexed over the dimension BendersBFunction_MaxGlob, which contains the
   *   vector of booleans specifying the type (diagonal/vertical) of each
   *   linearization in the global pool. The i-th element of this vector
   *   indicates the type of the i-th linearization: if it is zero, then the
   *   linearization is vertical; otherwise, the linearization is
   *   diagonal. This variable is optional only if
   *   BendersBFunction_MaxGlob == 0.
   *
   * - The variable "BendersBFunction_Constants", of type netCDF::NcDouble and
   *   indexed over the dimension BendersBFunction_MaxGlob, which contains the
   *   constants of the linearizations. This variable is optional only if
   *   BendersBFunction_MaxGlob == 0.
   *
   * - At most BendersBFunction_MaxGlob netCDF::NcGroup with name
   *   "BendersBFunction_Sol_X", with X being an integer between 0 and
   *   BendersBFunction_MaxGlob - 1, each one containing the serialization of
   *   the Solution in the corresponding position of the global pool. If the
   *   group "BendersBFunction_Sol_X" is not present, then position X in the
   *   global pool is empty, unless the variable below is there.
   *
   * - The dimension "BendersBFunction_NumCoef", the number of coefficients
   *   of the linearizations stored with their coefficients rather than with
   *   a Solution [see store()]. This dimension is optional, and it is only
   *   there if some linearization of the global pool is stored so.
   *
   * - At most BendersBFunction_MaxGlob variables with name
   *   "BendersBFunction_Coef_X", of type netCDF::NcDouble and indexed over
   *   the dimension BendersBFunction_NumCoef, with X being an integer
   *   between 0 and BendersBFunction_MaxGlob - 1, each one containing the
   *   coefficients of the linearization in the corresponding position of
   *   the global pool, which is then stored with them.
   *
   * - The dimension "BendersBFunction_ImpCoeffNum" containing the number of
   *   coefficients of the important combination of linearizations. This
   *   dimension is optional. If it is not provided then 0 (no important
   *   linearization) is assumed.
   *
   * - The variable "BendersBFunction_ImpCoeffInd", of type netCDF::NcInt and
   *   indexed over the dimension BendersBFunction_ImpCoeffNum, which contains
   *   indices of the linearizations that are part of the important
   *   combination. This variable is optional only if
   *   BendersBFunction_ImpCoeffNum == 0.
   *
   * - The variable "BendersBFunction_ImpCoeffVal", of type netCDF::NcDouble
   *   and indexed over the dimension BendersBFunction_ImpCoeffNum, which
   *   contains the coefficients of the important combination of
   *   linearizations. The variable is optional only if
   *   BendersBFunction_ImpCoeffNum == 0.
   *
   * @param group a netCDF::NcGroup into which this GlobalPool will be
   *        serialized. */

  void serialize( netCDF::NcGroup & group ) const;

/*--------------------------------------------------------------------------*/
  /// clone the given GlobalPool into this one

  void clone( const GlobalPool & global_pool );

/*--------------------------------------------------------------------------*/
  /// clone the given GlobalPool into this one

  void clone( GlobalPool && global_pool );

/*--------------------------------------------------------------------------*/
  // resizes the global pool
  /** Resize the global pool to have the given \p size. It is important to
   * notice that
   *
   *         IF THE SIZE OF THE POOL IS BEING DECREASED, ANY LINEARIZATION
   *         WHOSE name IS GREATER THAN OR EQUAL TO THE GIVEN NEW size IS
   *         DESTROYED.
   *
   * @param size The size of the global pool.
   */

  void resize( Index size );

/*--------------------------------------------------------------------------*/
  /// returns the size of the global pool

  Index size() const { return( solutions.size() ); }

/*--------------------------------------------------------------------------*/
  /// returns true if and only if this GlobalPool contains no linearization

  bool empty() const {
   return( std::all_of( linearization_constants.cbegin() ,
                        linearization_constants.cend() ,
                        []( const auto & constant ) {
                         return( std::isnan( constant ) );
                        } ) );
  }

/*--------------------------------------------------------------------------*/
  /// stores the given linearization constant and solution in the global pool
  /** This function stores the given linearization constant and solution into
   * the global pool under the given \p name. If the given \p name is invalid,
   * an exception is thrown. If a Solution is currently stored under the given
   * \p name, this Solution is destroyed.
   *
   * @param linearization_constant the value of the linearization constant.
   *
   * @param solution a pointer to the Solution that must be stored.
   *
   * @param name the name under which the linearization constant and the
   *        pointer to the Solution will be stored.
   *
   * @param diagonal_linearization indicates whether the linearization is a
   *        diagonal one. */

  void store( FunctionValue linearization_constant , Solution * solution ,
              Index name , bool diagonal_linearization );

/*--------------------------------------------------------------------------*/
  /// stores the given linearization, with its coefficients, in the pool
  /** This function stores under the given \p name the linearization whose
   * constant is \p linearization_constant and whose coefficients, one for
   * each active Variable, are \p coefficients, which become property of
   * the GlobalPool: no Solution is stored, the linearization being given
   * explicitly rather than by a dual solution (as the no-good cuts are
   * [see intNoGood]). If the given \p name is invalid, an exception is
   * thrown; whatever was stored under it is destroyed.
   *
   * @param linearization_constant the value of the linearization constant.
   *
   * @param coefficients the coefficients of the linearization.
   *
   * @param name the name under which the linearization will be stored.
   *
   * @param diagonal_linearization indicates whether the linearization is a
   *        diagonal one. */

  void store( FunctionValue linearization_constant ,
              std::vector< FunctionValue > && coefficients , Index name ,
              bool diagonal_linearization );

/*--------------------------------------------------------------------------*/
  /// tells if the linearization with the given name is given explicitly
  /** Returns true if \p name is the name of a linearization currently in
   * this GlobalPool that has been stored with its coefficients [see
   * store()] rather than with a Solution. */

  bool is_explicit( Index name ) const {
   return( is_linearization_there( name ) && v_is_explicit[ name ] );
   }

/*--------------------------------------------------------------------------*/
  /// the coefficients stored with the linearization with the given name
  /** Returns the coefficients stored under the given \p name: if
   * is_explicit( \p name ), those given to store(), in the units of the
   * function; otherwise, those of set_coefficients(), per unit weight of the
   * inner Block, empty if none is kept [see drop_coefficients()]. */

  const std::vector< FunctionValue > & get_coefficients( Index name ) const {
   return( v_coefficients[ name ] );
   }

/*--------------------------------------------------------------------------*/
  /// deletes the linearizations that are given explicitly
  /** Deletes all the linearizations stored with their coefficients [see
   * store()], which, unlike those stored with a dual solution, are no
   * longer valid when the function changes, and returns their names, in
   * increasing order. */

  Subset delete_explicit( void );

/*--------------------------------------------------------------------------*/
  /// removes the given coefficients of the explicit linearizations
  /** Removes, from each linearization stored with its coefficients [see
   * store()], the coefficients with index in \p range, whose active
   * Variable have been removed. */

  void remove_coefficients( Range range );

/*--------------------------------------------------------------------------*/
  /// removes the given coefficients of the explicit linearizations
  /** Removes, from each linearization stored with its coefficients [see
   * store()], the coefficients with index in \p nms, which must be ordered,
   * whose active Variable have been removed; all of them if \p nms is
   * empty. */

  void remove_coefficients( const Subset & nms );

/*--------------------------------------------------------------------------*/
  /// tells if there is a linearization in this GlobalPool with the given name
  /** This method returns true if \p name is the index (name) of a
   * linearization currently in this GlobalPool. */

  bool is_linearization_there( Index name ) const;

/*--------------------------------------------------------------------------*/
 /// tells if the linearization in this GlobalPool with that name is vertical
 /** This method returns true if \p name is the index (name) of a vertical
  * linearization currently in this GlobalPool. */

  bool is_linearization_vertical( Index name ) const;

/*--------------------------------------------------------------------------*/
  /// returns a pointer to the Solution stored under the given name
  /** This function returns a pointer to the Solution that is stored under the
   * given \p name. If the given \p name is invalid, an exception is thrown.
   *
   * @param name the name of the desired Solution.
   *
   * @return a pointer to the Solution that is stored under the given \p name.
   */

  Solution * get_solution( Index name ) const {
   if( name < solutions.size() )
    return( solutions[ name ] );
   throw( std::invalid_argument( "GlobalPool::get_solution: linearization "
                                 "with name " + std::to_string( name ) +
                                 " does not exist." ) );
   }

/*--------------------------------------------------------------------------*/
  /// returns the linearization constant stored under the given name
  /** This function returns the value of the linearization constant that is
   * stored under the given \p name. If the given \p name is invalid, an
   * exception is thrown.
   *
   * @param name the name of the desired constant.
   *
   * @return the value of the linearization constant that is stored under the
   *         given \p name. */

  FunctionValue get_linearization_constant( Index name ) const {
   if( name < size() )
    return( linearization_constants[ name ] );
   throw( std::invalid_argument(
     "GlobalPool::get_linearization_constant: linea"
     "rization with name " + std::to_string( name )
     + " does not exist." ) );
   }

/*--------------------------------------------------------------------------*/
  /// sets the linearization constant under the given name
  /** This function sets the value of the linearization constant under the
   * given \p name. If the given \p name is invalid, an exception is thrown.
   *
   * @param constant the value of the linearization constant to be stored.
   *
   * @param name the name under which the constant will be stored. */

  void set_linearization_constant( FunctionValue constant , Index name ) {
   if( name >= size() )
    throw( std::invalid_argument( "GlobalPool::set_linearization_constant: "
                                  "linearization with name " +
                                  std::to_string( name ) +
                                  " does not exist." ) );

   linearization_constants[ name ] = constant;
   }

/*--------------------------------------------------------------------------*/
  /// invalidates all linearizations
  /** This function invalidates all linearizations, by setting NaN to each
   * linearization constant currently stored. This means that any
   * linearization previously computed may no longer be valid. Moreover, it
   * tells that the dual solutions that are currently stored may not be
   * feasible (and, therefore, the recalculation of the linearizations based
   * on these dual solutions may not provide valid linearizations. The dual
   * solutions, however, remain stored in this global pool. If they should be
   * destroyed, explicit calls to delete_linearization() must be made.
   */

  void invalidate( void ) {
   linearization_constants.assign( linearization_constants.size() , NaN );
   for( auto & g : v_coefficients )  // no linearization is there any longer
    std::vector< FunctionValue >().swap( g );
   v_is_explicit.assign( v_is_explicit.size() , false );
   }

/*--------------------------------------------------------------------------*/
  /// keeps the coefficients of the linearization with the given name
  /** Keeps \p g as the coefficients of the linearization with the given
   * name, stored with its Solution, divided by the weight of the inner Block
   * [see inner_weight()]: they are those of the dual values the inner Block
   * held when the linearization was stored, whatever its Solution keeps.
   * Nothing is done for a linearization stored with its coefficients [see
   * is_explicit()], which keeps those given to store(). */

  void set_coefficients( Index name , std::vector< FunctionValue > && g ) {
   if( name >= size() )
    throw( std::invalid_argument( "GlobalPool::set_coefficients: "
                                  "linearization with name " +
                                  std::to_string( name ) +
                                  " does not exist." ) );
   if( ! v_is_explicit[ name ] )
    v_coefficients[ name ] = std::move( g );
   }

/*--------------------------------------------------------------------------*/
  /// drops the coefficients kept, when the rows of A or the columns change
  /** The coefficients of each linearization stored with its Solution are
   * computed again out of it, which then has to hold the dual values [see
   * intGPMaxSz]; those of the linearizations stored with their coefficients
   * [see is_explicit()] are left as they are [see delete_explicit() and
   * remove_coefficients()]. */

  void drop_coefficients( void ) {
   for( Index i = 0 ; i < size() ; ++i )
    if( ! v_is_explicit[ i ] )
     std::vector< FunctionValue >().swap( v_coefficients[ i ] );
   }

/*--------------------------------------------------------------------------*/
  /// moves the constants of the diagonal linearizations by \p shift
  /** Adds \p shift to the constant of each diagonal linearization of this
   * GlobalPool that has one [see reset_linearization_constants()], i.e.,
   * moves it as the whole function is moved by a changed constant of an
   * Objective of the inner Block, and returns the names of all the
   * diagonal linearizations. Those stored with their coefficients [see
   * store()] have to be deleted before. */

  Subset shift_diagonal( FunctionValue shift ) {
   Subset names;
   for( Index i = 0 ; i < size() ; ++i )
    if( is_linearization_there( i ) && is_diagonal[ i ] ) {
     if( linearization_constants[ i ] < Inf< FunctionValue >() )
      linearization_constants[ i ] += shift;
     names.push_back( i );
     }
   return( names );
   }

/*--------------------------------------------------------------------------*/
  /// keeps each linearization as it is, deleting those that cannot be
  /** Makes each linearization of this GlobalPool stored with its Solution
   * one stored with its coefficients [see store()], those kept per unit
   * weight multiplied by \p w, and its constant, so that it is not
   * computed again out of a dual solution that may no longer be dual
   * feasible, and is deleted at the next change of the function [see
   * delete_explicit()]; one whose coefficients or constant are not kept,
   * having to be computed again, is deleted. \p n is the number of the
   * active Variable. Returns the names of the deleted ones. */

  Subset freeze( FunctionValue w , Index n );

/*--------------------------------------------------------------------------*/
  /// resets all the linearization constants
  /** This function resets all linearizations, by setting Inf to each
   * linearization constant currently stored. This means that any
   * linearization previously computed may no longer be valid, but dual
   * solutions are still feasible and the linearizations can be recomputed
   * from them. The linearizations stored with their coefficients [see
   * store()], which cannot be, have to be deleted before [see
   * delete_explicit()]: their constants are left as they are. */

  void reset_linearization_constants( void ) {
   for( Index i = 0 ; i < size() ; ++i )
    if( ! v_is_explicit[ i ] )
     linearization_constants[ i ] = Inf< FunctionValue >();
   }

/*--------------------------------------------------------------------------*/

  void set_important_linearization( LinearCombination && coefficients ) {
   important_linearization_lin_comb = std::move( coefficients );
   }

/*--------------------------------------------------------------------------*/
  /// return the combination used to form "the important linearization"

  c_LinearCombination & get_important_linearization_coefficients( void )
   const { return( important_linearization_lin_comb ); }

/*--------------------------------------------------------------------------*/
  /// stores a combination of the linearizations that are already stored
  /** This method creates a linear combination of a given set of
   * linearizations, with given \p coefficients, and stores it into the global
   * pool of linearizations with the given \p name (which must be an integer
   * between 0 and size() - 1). If \p coefficients is empty, an exception is
   * thrown. If any of the names in the given \p coefficients is invalid, an
   * exception is thrown. If the given name is invalid, an exception is
   * thrown.
   *
   * @param coefficients the LinearCombination containing the names of the
   *        linearizations and their respective coefficients in the
   *        combination.
   *
   * @param name the name under which the combination of linearizations will
   *        be stored.
   *
   * @param AAccMlt the maximum absolute error in the multipliers. */

  void store_combination_of_linearizations(
				        c_LinearCombination & coefficients ,
                                        Index name , FunctionValue AAccMlt );

/*--------------------------------------------------------------------------*/
  /// deletes the linearization with the given name
  /** This function deletes the linearization with the given \p name,
   * destroying the Solution associated with it. If the given \p name is
   * invalid, an exception is thrown.
   *
   * @param name the name of the linearization to be deleted. */

  void delete_linearization( Index name );

/*--------------------------------------------------------------------------*/
  /// deletes the linearizations with the given names
  /** This function deletes the linearizations with the given names given in
   * \p which, destroying all the Solution associated with them. If any given
   * name is invalid, an exception is thrown.
   *
   * @param which the names of the linearizations that must be deleted. */

  void delete_linearizations( Subset & which , bool ordered );

/*--------------------------------------------------------------------------*/

 private:

  std::vector< FunctionValue > linearization_constants;
  ///< linearization constants

  std::vector< Solution * > solutions;
  ///< pointers to the Solutions

  LinearCombination important_linearization_lin_comb;
  ///< the linear combination of the important linearization

  std::vector< bool > is_diagonal;
  ///< indicates whether a linearization is diagonal

  std::vector< bool > v_is_explicit;
  ///< indicates whether a linearization is stored with its coefficients

  std::vector< std::vector< FunctionValue > > v_coefficients;
  ///< the coefficients of each linearization: those it is stored with, if
  ///< it is so, and otherwise those kept per unit weight, empty if none

 }; // end( class( GlobalPool ) )

/*--------------------------------------------------------------------------*/
 /// convenience class used to serialize the A matrix in sparse format

 template< class T >
 class SparseMatrix {
 public:

  using Index = BendersBFunction::Index;

  SparseMatrix( Index num_rows ) {
   nnz_at_row.resize( num_rows , 0 );
  }

  void reserve( Index size ) {
   nnz_at_row.reserve( size );
   column.reserve( size );
   values.reserve( size );
  }

  void clear() {
   // the number of rows stays, so that a row with no nonzero is counted
   nnz_at_row.assign( nnz_at_row.size() , 0 );
   column.clear();
   values.clear();
  }

  void insert( Index i , Index j , T value ) {
   if( nnz_at_row.size() <= i )
    nnz_at_row.resize( i + 1 , 0 );
   ++nnz_at_row[ i ];
   column.push_back( j );
   values.push_back( value );
  }

  void serialize( netCDF::NcGroup & group , netCDF::NcDim & row_dim ) const {
   auto nnz_dim = group.addDim( "NumNonzero" , column.size() );
   SMSpp_di_unipi_it::serialize( group , "NumNonzeroAtRow" , netCDF::NcUint() ,
                                 row_dim , nnz_at_row );
   SMSpp_di_unipi_it::serialize( group , "Column" , netCDF::NcUint() ,
				 nnz_dim , column );
   SMSpp_di_unipi_it::serialize( group , "A" , netCDF::NcDouble() , nnz_dim ,
				 values );
  }

  inline Index get_nnz() const {
   return( column.size() );
  }

 private:
  std::vector< Index > nnz_at_row;
  std::vector< Index > column;
  std::vector< T > values;

 };  // end( class( SparseMatrix ) )

/*--------------------------------------------------------------------------*/
/*-------------------------- PRIVATE METHODS -------------------------------*/
/*--------------------------------------------------------------------------*/
 /// sets to 0 the small entries of a row of A, from the given one onwards
 /** Sets to 0 each entry of \p row from position \p first onwards that is
  * small according to dblAZeroAbs and dblAZeroRel, the largest entry of the
  * row being taken over all of it [see dbl_par_type_BendersBF].
  *
  * @return true if any entry has been changed. */

 bool zero_small_entries( RealVector & row , Index first = 0 ) const;

/*--------------------------------------------------------------------------*/
 /// sets dblAZeroAbs or dblAZeroRel, and applies it to the current A

 void set_zero_threshold( idx_type par , double value );

/*--------------------------------------------------------------------------*/
 /// the lower (upper) estimate of the value, from the bounds of the Solver
 /** The lower (upper, if \p lower is false) bound of the Solver of the
  * sub-Block times inner_weight(), the bounds swapped with a negative
  * weight [see get_lower_estimate() and get_upper_estimate()]. */

 FunctionValue estimate( bool lower ) {
  auto solver = get_solver();
  if( ( ! solver ) || ( v_Block.size() != 1 ) ||
      ( f_solver_status == Solver::kInfeasible ) )
   return( get_value() );
  const auto w = inner_weight();
  return( w * ( ( lower == ( w > 0 ) ) ? solver->get_lb()
                                       : solver->get_ub() ) );
  }

/*--------------------------------------------------------------------------*/
 /// the index for the Solver of the inner Block of a parameter
 /** The index that the parameter \p par of this BendersBFunction has for
  * the Solver of the inner Block, Inf< idx_type >() if it is none of those
  * kept for it [see f_CC]: those of ThinComputeInterface have the same
  * index, intLPMaxSz is CDASolver::intMaxDSol, dblRelAcc, dblRAccLin and
  * dblAAccLin are Solver::dblRelAcc, CDASolver::dblRAccDSol and
  * CDASolver::dblAAccDSol, and each index past the last of this
  * BendersBFunction is the one of the :Solver itself with the same offset
  * past the last of Solver. */

 static idx_type inner_int_par( idx_type par );
 static idx_type inner_dbl_par( idx_type par );
 static idx_type inner_str_par( idx_type par );
 static idx_type inner_vint_par( idx_type par );
 static idx_type inner_vdbl_par( idx_type par );
 static idx_type inner_vstr_par( idx_type par );

/*--------------------------------------------------------------------------*/
 /// the name that a parameter has for the Solver of the inner Block
 /** The name for the Solver of the inner Block of the parameter \p par of
  * this BendersBFunction, whose index for it is \p ipar [see
  * inner_int_par()]: those of ThinComputeInterface and those that are
  * mapped on a parameter of Solver or CDASolver have a name without the
  * Solver, while one of the :Solver itself needs the Solver, and without
  * it this throws std::invalid_argument. */

 std::string inner_int_name( idx_type par , idx_type ipar ) const;
 std::string inner_dbl_name( idx_type par , idx_type ipar ) const;
 std::string inner_par_name( idx_type ipar , char type ) const;

/*--------------------------------------------------------------------------*/
 /// keeps a parameter for the Solver of the inner Block [see f_CC]

 template< class T >
 void add_par( std::string && name , T && value ) {
  // those given by index before have been given before this one
  if( has_idx_pars() )
   if( const auto solver = get_solver() )
    name_idx_pars( solver );
  if( f_CC.set_par( std::move( name ) , std::forward< T >( value ) ) )
   f_CC_changed = true;
  }

/*--------------------------------------------------------------------------*/
 /// the name of the type of a parameter [see par_kind]

 static const char * par_kind_name( par_kind kind ) {
  static constexpr const char * names[] = { "int" , "double" , "string" ,
					    "vector-of-int" ,
					    "vector-of-double" ,
					    "vector-of-string" };
  return( names[ int( kind ) ] );
  }

/*--------------------------------------------------------------------------*/
 /// keeps \p value for the parameter \p par, given while there is no Solver
 template< class T >
 static void keep_idx_par( v_idx_par< T > & pnd , idx_type par ,
			   T && value ) {
  for( auto & el : pnd )
   if( el.first == par ) {
    el.second = std::move( value );
    return;
    }
  pnd.emplace_back( par , std::move( value ) );
  }

 /// whether some parameter waits for the Solver [see v_pnd_int]
 bool has_idx_pars( void ) const {
  return( ! ( v_pnd_int.empty() && v_pnd_dbl.empty() && v_pnd_str.empty() &&
	      v_pnd_vint.empty() && v_pnd_vdbl.empty() &&
	      v_pnd_vstr.empty() && v_pnd_chk.empty() ) );
  }

 /// gives their name to the parameters given by index [see v_pnd_int],
 /// and checks that \p solver knows the names in v_pnd_chk
 void name_idx_pars( Solver * solver );

 /// forgets the parameters waiting for the Solver [see v_pnd_int]
 void clear_idx_pars( void ) {
  v_pnd_int.clear();
  v_pnd_dbl.clear();
  v_pnd_str.clear();
  v_pnd_vint.clear();
  v_pnd_vdbl.clear();
  v_pnd_vstr.clear();
  v_pnd_chk.clear();
  }

/*--------------------------------------------------------------------------*/
 /// adds to f_CC the accuracy and the cutoffs in the units of the Solver
 /** dblAbsAcc divided by the absolute value of inner_weight(), the cutoffs
  * divided by inner_weight(), the upper one of this BendersBFunction being
  * the lower one of the Solver with a negative weight; nothing with a zero
  * weight, or for what has not been given [see set_par( double )]. */

 void add_scaled_parameters( void );

/*--------------------------------------------------------------------------*/
 /// gives the Solver of the inner Block its parameters [see f_CC]
 /** Adds to f_CC the accuracy and the cutoffs in the units of \p solver
  * [see add_scaled_parameters()], and gives f_CC to \p solver if it has
  * changed or if \p solver is not the one of the last solve. */

 void push_parameters( Solver * solver );

/*--------------------------------------------------------------------------*/
 /// whether solver is the Solver of the sub-Block at the last solve
 /** Both the address and Block::get_Solver_version() of the sub-Block must
  * be the same, as in LagBFunction: any other Solver registered in the
  * sub-Block and then unregistered makes the Solver look new, so that it is
  * given all the parameters again and compute( false ) solves again; the
  * result does not change. */

 bool same_solver( Solver * solver ) const {
  return( ( solver == f_last_solver ) && ( ! v_Block.empty() ) &&
          ( v_Block.front()->get_Solver_version() ==
            f_last_solver_version ) );
  }

/*--------------------------------------------------------------------------*/
 /// writes NaN as the dual value of every Constraint of the sub-Block
 /** Every Constraint of the sub-Block, its sub-Blocks included, that is not
  * relaxed gets \p value (NaN by default) as its dual value. NaN is written
  * before the Solver of the sub-Block is asked for its dual solution or its
  * dual direction: a dual value that the Solver does not write (as a
  * LagrangianDualSolver does with the Constraint of a component whose
  * Solver gives no dual values) stays NaN, and check_inner_duals() finds
  * it, instead of being the one of another evaluation. */

 void forget_inner_duals( double value =
                         std::numeric_limits< double >::quiet_NaN() );

/*--------------------------------------------------------------------------*/
 /// which of the dual values read by a linearization are NaN
 /** Returns 0 if no dual value that a linearization reads is NaN, and
  * otherwise the OR of 1, if one of the RowConstraint of the mapping has a
  * NaN dual value (no coefficient can be computed), and 2, if one of the
  * other Constraint of the sub-Block has (the constant cannot be computed
  * out of the dual values) [see compute_linearization_constant()]; the
  * rows with lhs > rhs, whose dual value is not read, are not looked at.
  * Only the RowConstraint of the mapping are looked at if \p all is false.
  */

 char check_inner_duals( bool all );

/*--------------------------------------------------------------------------*/
 /// asks the Solver for its dual direction, which must be written
 /** Writes NaN as all the dual values [see forget_inner_duals()], asks the
  * Solver of the sub-Block for its dual direction (all of it if \p full,
  * the part of the RowConstraint of the mapping otherwise), and records in
  * #f_dual_nan which of the dual values read by the vertical linearization
  * it has not written [see check_inner_duals()]; the sub-Block may hold it
  * already, and then nothing is asked. */

 void fetch_dual_direction( CDASolver * solver , bool full );

/*--------------------------------------------------------------------------*/
 /// throws if the dual values read by the linearization are not there
 /** Throws std::logic_error if #f_dual_nan says that a dual value read by
  * the linearization being computed has not been written by the Solver of
  * the sub-Block: the coefficients (\p constant false) need those of the
  * RowConstraint of the mapping, the constant out of the dual values
  * (\p constant true) all of them. compute() returns kError in this case,
  * and so this happens only if a linearization is asked all the same, by
  * get_linearization_coefficients(), get_linearization_constant() or
  * store_linearization(), which have no status to return. */

 void require_inner_duals( bool constant , const char * where ) const;

/*--------------------------------------------------------------------------*/
 /// the exact shift that a Modification gives, NaN if not known
 /** The shift of the value of this BendersBFunction that \p mod gives when
  * it is the FunctionMod with a finite shift() of the Function of an
  * Objective of the sub-Block (or of one of its sub-Blocks), i.e., a
  * changed constant of that Objective: inner_weight() times the weight of
  * that Objective in the sub-Block times the shift(); NaN for any other
  * Modification. */

 FunctionValue exact_shift( const Modification & mod ) const;

/*--------------------------------------------------------------------------*/
 /// update the RowConstraint of the sub-Block
 /** This function updates the RowConstraint of the sub-Block to reflect the
  * current mapping and values of the x variables. */

 void update_constraints( void );

/*--------------------------------------------------------------------------*/
 /// write the Solution with the given name in the sub-Block
 /** If <tt>name == Inf< Index >()</tt>, this function writes the dual solution
  * associated with the last computed linearization in the sub-Block. In this
  * case, only the dual solution associated with the Constraint handled by
  * this BendersBFunction may be considered (see
  * #f_get_dual_solution_partial_config and
  * #f_get_dual_direction_partial_config). If <tt>name != Inf< Index >()</tt>,
  * then it writes the Solution that is stored in the global pool under the
  * given \p name in the sub-Block. In the last case, if the given \p name is
  * invalid or the Solution is not present in the global pool, an exception is
  * thrown.
  *
  * @param name the name of the solution to be written */

 void write_dual_solution( Index name );

/*--------------------------------------------------------------------------*/
 /// asks \p solver for the dual solution, recording what it has written
 /** Asks \p solver for the dual values of all the RowConstraint of the
  * sub-Block (with #f_get_dual_solution_config) if \p full, and for those of
  * the RowConstraint handled by this BendersBFunction (with
  * #f_get_dual_solution_partial_config) otherwise, unless the sub-Block
  * holds them already since the last compute() [see #f_dual_fetched]. All
  * the dual values are NaN before [see forget_inner_duals()], and
  * #f_dual_nan records which of those that a linearization reads the
  * Solver has left unwritten [see check_inner_duals()]. */

 void fetch_dual_solution( CDASolver * solver , bool full );

/*--------------------------------------------------------------------------*/
 /// forgets the dual solution in the sub-Block and the linearization
 /** The sub-Block no longer holds the dual solution of the last compute(),
  * and #v_lin_g no longer holds the coefficients of its diagonal
  * linearization. */

 void forget_dual_solution( void ) {
  f_dual_fetched = f_dir_fetched = 0;
  f_dual_nan = 0;
  f_lin_cached = f_lin_alpha_cached = false;
  }

/*--------------------------------------------------------------------------*/
 /// computes the diagonal linearization at the end of compute()
 /** Fetches the dual solution that store_linearization() asks for and, if
  * the last linearization asked was diagonal, computes out of it the
  * coefficients of the diagonal linearization and, if
  * is_linearization_constant_computed_from_bound(), its constant, so that
  * get_linearization_coefficients(), get_linearization_constant() and
  * store_linearization(), possibly called by another thread, only copy
  * them. Returns false if \p solver has left unwritten a dual value that
  * the diagonal linearization needs [see diagonal_usable()], for which
  * compute() returns kError; any other thing that goes wrong is left to the
  * methods above, which do it all again. */

 bool prefetch_diagonal_linearization( CDASolver * solver );

/*--------------------------------------------------------------------------*/
 /// whether the dual solution in the sub-Block gives the diagonal one
 /** True if the dual solution fetched last [see fetch_dual_solution()] has
  * all the dual values of the RowConstraint of the mapping and, unless the
  * constant is computed from the bound [see intLinComp], of all the other
  * Constraint of the sub-Block [see #f_dual_nan]. */

 bool diagonal_usable( void ) const;

/*--------------------------------------------------------------------------*/
 /// whether the Solver of the sub-Block has a usable dual direction
 /** True if \p solver has a dual direction and, asked all of it [see
  * fetch_dual_direction()], it has written all the dual values of the
  * sub-Block; a dual direction that has not is no dual direction until the
  * next compute() or new_dual_direction() [see #f_dir_bad]. */

 bool direction_usable( CDASolver * solver );

/*--------------------------------------------------------------------------*/
 /// makes the sub-Block hold the dual values of the vertical linearization
 /** Those of the phase one if it gives the cut (nothing to do then), the
  * dual direction of \p solver if it is usable (all of it if \p full,
  * the part of the RowConstraint of the mapping otherwise), and 0 for all
  * otherwise, for the cut of the rows with lhs > rhs, which reads no dual
  * value of the Solver [see effective_dual_for_cut()]. */

 void vertical_duals( CDASolver * solver , bool full );

/*--------------------------------------------------------------------------*/
 /// makes #v_lin_g hold the coefficients of the diagonal linearization
 /** Makes #v_lin_g hold the coefficients of the diagonal linearization of
  * the last compute(), for all the active Variable, out of the dual values
  * of the RowConstraint handled by this BendersBFunction, which are fetched
  * from the Solver if the sub-Block does not hold them already. Each one is
  * computed as each of the get_linearization_coefficients() did, hence
  * these just copy it.
  *
  * @return false if no diagonal linearization is required, in which case
  *         #v_lin_g is left untouched. */

 bool diagonal_coefficients( void );

/*--------------------------------------------------------------------------*/
 /// the linearization coefficients out of the dual values in the sub-Block
 /** Writes in \p g the coefficients of the linearization, for the active
  * Variable with index in \p range, out of the dual values that the
  * RowConstraint handled by this BendersBFunction currently hold. */

 void coefficients_from_duals( FunctionValue * g , Range range );

/*--------------------------------------------------------------------------*/
 /// write the Solution with the given name in the sub-Block
 /** This function writes the Solution stored in the global pool under the
  * given \p name in the sub-Block. If the given \p name is invalid or the
  * Solution is not present, an exception is thrown.
  *
  * @param name the name under which the Solution is stored in the global
  *        pool. */

 void write_dual_solution_from_global_pool( Index name );

/*--------------------------------------------------------------------------*/
 /// the coefficients kept in the global pool for \p name, if any
 /** Returns the coefficients, per unit weight [see inner_weight()], of the
  * linearization with the given name, stored with its Solution, as they
  * were when it was stored, or nullptr if the global pool keeps none for it
  * (or \p name is Inf, or the linearization is stored with its coefficients
  * [see explicit_coefficients()]) [see GlobalPool::set_coefficients()]. */

 const std::vector< FunctionValue > * kept_coefficients( Index name ) const {
  if( ( ! global_pool.is_linearization_there( name ) ) ||
      global_pool.is_explicit( name ) )
   return( nullptr );
  const auto & kg = global_pool.get_coefficients( name );
  return( ( ( ! kg.empty() ) && ( kg.size() == v_x.size() ) ) ? & kg
                                                               : nullptr );
  }

/*--------------------------------------------------------------------------*/

 /// compute the linearization constant
 /** Compute the linearization constant considering the dual solution
  * currently stored in the sub-Block: each RowConstraint with nonzero dual
  * value adds minus that value times its active side (the one handled by
  * this BendersBFunction, if any), and each ColVariable of the sub-Block
  * with a nonzero bound implied by its type [see ColVariable::var_type],
  * or fixed to a nonzero value, adds \f$ d \cdot b \f$, where
  * \f$ d \f$ is the part of its reduced cost left by the RowConstraint
  * and its OneVarConstraint [see reduced_cost() with bounds true], for
  * which no dual value is stored anywhere, and \f$ b \f$ is the bound at
  * which \f$ d \f$ puts it (the lower one if \f$ d > 0 \f$ in a
  * minimization or \f$ d < 0 \f$ in a maximization, the fixed value if
  * it is fixed). Thus the constant is right also when the Solver of the
  * sub-Block cannot write a reduced cost in a OneVarConstraint, as a
  * :MILPSolver with intThrowReducedCostException 0 does for a column at a
  * bound of its type. If \p diagonal is false the dual solution is a
  * direction, whose \f$ d \f$ has no part of the Objective. The
  * reduced_cost() of such a ColVariable throws std::logic_error if the
  * sub-Block is not of the kind it handles (e.g., a QuadFunction), which
  * this method then throws too.
  *
  * @return the computed linearization constant.
  */

 FunctionValue compute_linearization_constant( bool diagonal = true );

/*--------------------------------------------------------------------------*/

 /// compute the linearization constant
 /** Compute the linearization constant considering a bound to the function
  * value and the dual solution of the RowConstraint handled by this
  * BendersBFunction. The linearization constant is computed as
  *
  *     bound - g'x
  *
  * where x is the vector with the values of the active Variable of this
  * BendersBFunction, g are the linearization coefficients associated with the
  * last call to compute(), and "bound" is a bound on the function value
  * obtained in the last call to compute(). If the inner Block of this
  * BendersBFunction represents a minimization problem, then "bound" must be a
  * lower bound on the value of this BendersBFunction at x. Otherwise, "bound"
  * must be an upper bound on the value of this BendersBFunction at x. If the
  * computation of the value of this BendersBFunction is exact, then this
  * bound is typically the value of this BendersBFunction. A bound that is
  * not finite gives no linearization, and std::logic_error is thrown.
  *
  * @return the computed linearization constant.
  */

 FunctionValue compute_linearization_constant_from_bound();

/*--------------------------------------------------------------------------*/

 /// indicate whether the linearization constant must be computed from bound
 /** This method indicates whether linearization constants must be computed by
  * using the bound provided by the Solver attached to the inner Block
  * and the duals of the RowConstraint handled by this BendersBFunction.
  *
  * @return true if and only if linearization constants should be computed
  *         from the bound provided by the inner Solver and the duals of the
  *         RowConstraint handled by this BendersBFunction.
  */

 bool is_linearization_constant_computed_from_bound() const {
  return( LinComp & 1 );
 }

/*--------------------------------------------------------------------------*/
 /// indicate whether linearization constants can be recomputed
 /** This method indicates whether linearization constants can be recomputed
  * from a Solution stored in the global pool.
  *
  * @return true only if linearization constants can be recomputed from the
  *         Solution stored in the global pool. */

 bool can_recompute_linearization_constant( void ) const {
  return( LinComp & 2 );
  }

/*--------------------------------------------------------------------------*/
 /// indicate whether linearization coefficients can be recomputed
 /** This method indicates whether linearization coefficients can be
  * recomputed from a Solution stored in the global pool.
  *
  * @return true only if linearization coefficients can be recomputed from the
  *         Solution stored in the global pool. */

 bool can_recompute_linearization_coefficients( void ) const {
  return( LinComp & 4 );
  }

/*--------------------------------------------------------------------------*/
 /// sends a nuclear modification, invalidates the global pool
 /** Besides sending a "nuclear modification" for Function, it also invalidates
  * the global pool and declares that the Constraint of the sub-Block are not
  * updated.
  *
  * @param chnl the name of the channel to which the Modification should be
  *        sent. */

 void send_nuclear_modification( const Observer::ChnlName chnl = 0 );

/*--------------------------------------------------------------------------*/
 /// what to do when only the sides of Constraint of the sub-Block change
 /** Called when \p mod only changes, of the sub-Block, the sides of some
  * Constraint that are not among those this BendersBFunction handles [see
  * Modification::changes_only_sides()]: the dual solutions of the global
  * pool stay dual feasible, the g part of the linearizations stays valid and
  * only their constants have to be computed again. The value of the
  * Function moves the way the region of the sub-Block does, when it moves
  * one way only [see get_behaviour()], and unpredictably otherwise. */

 void sides_changed( const Modification & mod ,
		     const Observer::ChnlName chnl = 0 );

/*--------------------------------------------------------------------------*/
 /// keeps the entries of the global pool that survive removed RowConstraint
 /** Called when dynamic Constraint have been removed from the sub-Block, with
  * the Modification that says so, whose removed Constraint are still alive
  * while it is being processed. The dual variable of a removed row is gone,
  * hence what is left of a dual solution in the global pool satisfies the
  * dual constraints only if the multiplier of that row was zero: this method
  * asks each Solution of the pool to drop what it holds for those rows [see
  * Solution::drop_dynamic_values()] and deletes the entries whose dropped
  * multipliers were not all zero, writing in \p which the names of those it
  * deleted. Returns false if the Modification does not say which rows went,
  * or if a Solution of the pool cannot drop them, in which case nothing can
  * be said of the pool and the caller has to invalidate it whole.
  *
  * @param mod the Modification saying that the Constraint were removed
  *
  * @param which the names of the entries of the global pool that have been
  *        deleted, in increasing order */

 bool keep_pool_after_removal( const Modification * mod , Subset & which );

/*--------------------------------------------------------------------------*/
 /// returns the behaviour of this Function considering the given Modification

 function_value_behaviour get_behaviour( std::shared_ptr< BlockModAD > mod );


/*--------------------------------------------------------------------------*/
 /// returns the behaviour of this Function considering the given Modification
 /** Returns the behaviour of this BendersBFunction considering that some
  * Constraint was added or enforced (if \p added_or_enforced_constraint is
  * true) or removed or relaxed (if \p added_or_enforced_constraint is false)
  * in some sub-Block whose Objective has the given \p sense.
  *
  * @param sense the sense of the Objective of the Block to which the
  *        Constraint belongs.
  *
  * @param added_or_enforced_constraint if true, indicates that the Constraint
  *        was added or enforced; if false, indicates that the Constraint
  *        was removed or relaxed. */

 function_value_behaviour get_behaviour( Objective::of_type sense ,
                                         bool added_or_enforced_constraint )
  const;

/*--------------------------------------------------------------------------*/
 /// returns true if the given Constraint is handled by this BendersBFunction
 /** Returns true if and only if the Constraint pointed by the given pointer
  * is handled by this BendersBFunction.
  *
  * @param constraint the pointer to the Constraint.
  *
  * @return true if the given Constraint is handled by this BendersBFunction;
  *         false otherwise. */

 bool has_constraint( Constraint * constraint );

/*--------------------------------------------------------------------------*/
 /// returns true if and only if the A matrix is sparse
 /** This function returns true if and only if the A matrix stored in v_A is
  * sparse. This matrix is considered sparse if at most a quarter of its
  * elements is nonzero. If it is sparse, then its sparse representation is
  * stored in the given SparseMatrix \p matrix. If it is not sparse, then the
  * given \p matrix will become empty.
  *
  * @param matrix The SparseMatrix that will contain the sparse representation
  *        of the A matrix in case it turns out to be sparse.
  *
  * @return true if and ony if A is sparse. */

 template< class T >
 bool is_A_sparse( SparseMatrix< T > & matrix ) const;

/*--------------------------------------------------------------------------*/
 /// retrieve the list of affected RowConstraint from the inner Block
 /** If the vector of AbstractPath to the affected RowConstraint
  * (#v_paths_to_constraints) is not empty, this method retrieves the pointers
  * to the Constraint specified by those paths and put them in
  * #v_constraints. After the end of the call to this method,
  * #v_paths_to_constraints is emptied. */

 void retrieve_constraints( void );

/*--------------------------------------------------------------------------*/
 /// return the pointer to the RowConstraint at the given \p index

 RowConstraint * get_constraint( Block::Index index ) {
  retrieve_constraints();
  assert( index < v_constraints.size() );
  return( v_constraints[ index ] );
  }

/*--------------------------------------------------------------------------*/
 /// true if any handled RowConstraint currently has lhs > rhs
 /** Returns true iff at least one of the RowConstraints handled by this
  * BendersBFunction (i.e., in v_constraints) is in an "inverted" state
  * with lhs > rhs, which makes the inner sub-Block structurally
  * infeasible. Used as a fallback by has_linearization() /
  * compute_new_linearization() to synthesize a feasibility (vertical)
  * linearization when the inner Solver cannot produce a Farkas
  * certificate (e.g., because infeasibility was detected by presolve
  * before any simplex/barrier iteration). */

 bool has_inverted_row( void );

 /// the vertical linearization of the phase one [see set_phase_one()]
 /** Computes the phase one at the current point, if it has not been already,
  * and writes its dual solution in the inner Block; returns true only if it
  * gives a linearization, i.e., if its value is positive. */

 bool phase_one_cut( void );

/*--------------------------------------------------------------------------*/
 /// makes the Pareto-optimal cut the current linearization [see set_pareto()]
 /** Computes the replica at the core point, writes its dual solution in the
  * Constraint of the inner Block of which those of the replica are the
  * copies, and keeps its coefficients and constant as those of the current
  * diagonal linearization; false, having changed nothing, if it was asked
  * at this point already or the replica gives none. */

 bool pareto_cut( void );

/*--------------------------------------------------------------------------*/
 /// makes the no-good cut the current linearization [see intNoGood]
 /** Makes the no-good cut at the current point the current linearization,
  * the vertical one if \p diagonal is false and the diagonal one (the cut
  * of the integer L-shaped method) otherwise, writing its coefficients in
  * #v_ng_g and its constant in #f_ng_alpha. Returns false, the current
  * linearization being none, if the cut is not there, i.e., if the inner
  * Block is feasible for a vertical one and has not been solved (kOK or
  * kLowPrecision) for a diagonal one, or if the active Variable that appear
  * in the mapping are not all binary, which makes std::logic_error be
  * thrown if \p asked. std::logic_error is thrown, whatever \p asked, if
  * one of these Variable has a value that is not binary, or if no finite
  * global bound is there for the diagonal one. */

 bool no_good_cut( bool diagonal , bool asked );

/*--------------------------------------------------------------------------*/
 /// the coefficients of a linearization given explicitly, if it is so
 /** Returns a pointer to the coefficients of the linearization with the
  * given \p name if it is given explicitly, i.e., if it is the current
  * no-good cut [see no_good_cut()] for <tt>name == Inf< Index >()</tt> and
  * if it has been stored with its coefficients [see GlobalPool::store()]
  * otherwise, and nullptr if it is not. */

 const std::vector< FunctionValue > * explicit_coefficients( Index name )
  const {
  if( name == Inf< Index >() )
   return( f_ng_cut ? & v_ng_g : nullptr );
  return( global_pool.is_explicit( name ) ?
          & global_pool.get_coefficients( name ) : nullptr );
  }

/*--------------------------------------------------------------------------*/
 /// deletes the linearizations of the global pool given explicitly
 /** Deletes from the global pool the linearizations that are stored with
  * their coefficients [see GlobalPool::store()], which are no longer valid
  * when the function changes, and issues the BendersBFunctionMod saying
  * so, as \p issueMod says, on the channel \p chnl. */

 void delete_explicit_linearizations( ModParam issueMod ,
                                      Observer::ChnlName chnl );

/*--------------------------------------------------------------------------*/
 /// forgets the Pareto-optimal cut, if it is the current linearization

 void drop_pareto_cut( void ) {
  if( ! f_par_cut )
   return;
  f_par_cut = false;
  f_last_solution = Inf< Index >();
  forget_dual_solution();   // the sub-Block holds those of the replica
  }

/*--------------------------------------------------------------------------*/
 /// writes the dual solution of the copy \p rep in the inner Block

 void duals_from_copy( AbstractBlock * rep );

 /// effective per-entry dual value used to assemble a vertical cut
 /** Returns the dual value to be used for the j-th BendersBFunction row
  * entry when building a linearization. When the underlying RowConstraint
  * has lhs > rhs (structurally infeasible), the inner Solver may have no
  * Farkas certificate available; in that case a side-aware synthetic
  * value is returned, equal to \p obj_sign for an eLHS entry and to
  * \f$ -\p obj\_sign \f$ for an eRHS entry, so that the standard
  * (sign-based) accumulation in get_linearization_coefficients() and
  * compute_linearization_constant() picks up both sides and yields the
  * cut \f$ (M_1 - M_2)\,y \leq b_2 - b_1 \f$, which is exactly the
  * Farkas-derived feasibility cut for the inverted row. */

 FunctionValue effective_dual_for_cut( RowConstraint * c , Block::Index j ,
                                       int obj_sign );

/*--------------------------------------------------------------------------*/
 /// return the index of the given  RowConstraint

 Index get_constraint_index( RowConstraint * constraint ) {
  retrieve_constraints();
  auto it = std::find( std::begin( v_constraints ) ,
		       std::end( v_constraints ) , constraint );
  if( it != std::end( v_constraints ) )
   return( std::distance( std::begin( v_constraints ) , it ) );
  return( Inf< Index >() );
  }

/*--------------------------------------------------------------------------*/
 /// return the index of the given RowConstraint

 Index get_constraint_index( RowConstraint * constraint ,
                             ConstraintSide side ) {
  retrieve_constraints();
  for( Index i = 0 ; i < v_constraints.size() ; ++i )
   if( v_constraints[ i ] == constraint && v_sides[ i ] == side )
    return( i );
  return( Inf< Index >() );
  }

/*--------------------------------------------------------------------------*/
 /// add the pointers to the Constraint in the given vector

 void add_constraints( const ConstraintVector & nc );

/*--------------------------------------------------------------------------*/
 /// add the pointer to the given Constraint

 void add_constraint( RowConstraint * constraint );

/*--------------------------------------------------------------------------*/
 /// remove all the Constraint in the given \p range

 void remove_constraints( Range range );

/*--------------------------------------------------------------------------*/
 /// remove all the Constraint indicated in \p rows
 /** This function removes all the Constrant indicated in \p rows. It is
  * assumed that \p rows is ordered. */

 void remove_constraints( const Subset & rows );

/*--------------------------------------------------------------------------*/
 /// removes all Constraint

 void remove_constraints( void );

/*--------------------------------------------------------------------------*/
 /// remove the Constraint with the given \p index

 void remove_constraint( Block::Index index );

/*--------------------------------------------------------------------------*/
 /// reset the BlockConfig of the inner Block to the default one

 void set_default_inner_Block_BlockConfig();

/*--------------------------------------------------------------------------*/
 /// reset the BlockSolverConfig of the inner Block to the default one

 void set_default_inner_Block_BlockSolverConfig();

/*--------------------------------------------------------------------------*/
 /// remove the Solver that this BendersBFunction registered in the inner Block
 /** Applies the clear()-ed BlockSolverConfig that configured the inner Block
  * [see f_BSC], i.e., un-registers and deletes all and only the Solver that
  * this BendersBFunction has registered there, leaving any other one alone;
  * does nothing if the inner Block has not been BlockSolverConfig-ured. */

 void unconfigure_inner_Block_Solver();

/*--------------------------------------------------------------------------*/
 /// applies the extra Configuration of \p scfg to the inner Block
 /** The part of set_ComputeConfig() that applies the Configuration under the
  * keys of the extra Configuration of \p scfg, which is not nullptr, to
  * \p inner_block and keeps those for the dual values; the parameters are
  * set after it. */

 void configure_inner_Block( const ComputeConfig * scfg ,
			     Block * inner_block );

/*--------------------------------------------------------------------------*/
 /// reset the configuration of the inner Block to the default one
 /** Reset both the BlockConfig and the BlockSolverConfig of the inner Block
  * to the default ones. */

 void set_default_inner_Block_configuration( void ) {
  set_default_inner_Block_BlockSolverConfig();
  set_default_inner_Block_BlockConfig();
  }

/*--------------------------------------------------------------------------*/

 static void static_initialization()
 {
  /*!!
   * Warning: Not all C++ compilers enjoy the template wizardry behind the
   * three-args version of register_method<> with the compact MS_*_*::args(),
   * so we just use the slightly less compact one with the explicit argument
   * and be done with it.

  register_method< BendersBFunction >( "BendersBFunction::modify_constants" ,
                                       & BendersBFunction::modify_constants ,
                                       MS_sp_dbl_sbst::args() );

  register_method< BendersBFunction >( "BendersBFunction::modify_constants" ,
                                       & BendersBFunction::modify_constants ,
                                       MS_sp_dbl_rngd::args() );
				       !!*/
  register_method< BendersBFunction , MF_dbl_sp , Subset && , const bool >(
   "BendersBFunction::modify_constants" ,
   & BendersBFunction::modify_constants );

  register_method< BendersBFunction , MF_dbl_sp , Range >(
   "BendersBFunction::modify_constants" ,
   & BendersBFunction::modify_constants );
  }

/*--------------------------------------------------------------------------*/

 SMSpp_insert_in_factory_h; // insert BendersBFunction in the Block factory

/*--------------------------------------------------------------------------*/
/*---------------------------- PRIVATE FIELDS  -----------------------------*/
/*--------------------------------------------------------------------------*/

 /// global pool of linearizations
 GlobalPool global_pool;

 /// the linearization of the global pool the sub-Block holds
 /** The "name" of the linearization of the global pool whose dual solution
  * is currently written in the sub-Block, or Inf< Index >() if what the
  * sub-Block holds is not one of them, which is the case when a Solver has
  * just written its own dual solution there, when the sub-Block has changed,
  * and when the entry that was there is no longer in the pool. It spares the
  * writing of a dual solution that is in the sub-Block already, the same
  * LagBFunction::LastSolution does for the primal ones. */

 Index f_last_solution = Inf< Index >();

 /// Names of the netCDF sub-groups
 inline static const std::string BLOCK_NAME = "Block";

 };  // end( class( BendersBFunction ) )

/*--------------------------------------------------------------------------*/
/*----------------------- CLASS BendersBFunctionMod ------------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe modifications specific to a BendersBFunction
/** Derived class from C05FunctionMod to describe modifications to a
 * BendersBFunction. This obviously "keeps the same interface" as
 * C05FunctionMod, so that it can be used by Solver and/or Block just relying
 * on the C05Function interface, but it also adds BendersBFunction-specific
 * information, so that Solver and/or Block can actually react in
 * BendersBFunction-specific if they want to.
 *
 * This base class actually has *no* BendersBFunction-specific information,
 * besides being of a specific type. */

class BendersBFunctionMod : public C05FunctionMod {

/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- PUBLIC TYPES --------------------------------*/

  /// Definition of the possibles types of BendersBFunctionMod
  /** This enum specifies what kind of assumption can be made about any
   * previously produced linearization. Note that the enum is *not* useful for
   * all derived classes, in particular for BendersBFunctionModAddd that only
   * encodes for a single type of operation, but it is still defined here to
   * avoid being defined identically multiple times. */
  enum benders_function_mod_type {
   ModifyRows = C05FunctionModLastParam,///< modify a set of rows (both A and
					///< b)
   ModifyCnst ,                         ///< modify a set of constants (b only)
   DeleteRows ,                         ///< delete a set of rows
   BendersBFunctionModLastParam
   ///< First allowed parameter value for derived classes
   /**< Convenience value for easily allow derived classes to extend
    * the set of types of modifications. */
   };

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: identical to that of C05FunctionMod
 /** Constructor: takes a pointer to the affected C05Function, the type of the
  * Modification, which linearizations have changed, the value of the shift,
  * and the "concerns Block" value. No other BendersBFunction-specific
  * information is needed. */

 BendersBFunctionMod( C05Function * f , int type , Subset && which = {} ,
                      FunctionValue shift = NaNshift , bool cB = true )
  : C05FunctionMod( f , type , std::move( which ) , shift , cB ) { }

/*------------------------------ DESTRUCTOR --------------------------------*/

 virtual ~BendersBFunctionMod() { }  ///< destructor: does nothing

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/
  /// print the BendersBFunctionMod

 inline void print( std::ostream &output ) const override
 {
  output << "BendersBFunctionMod[";
  if( concerns_Block() )
   output << "t";
  else
   output << "f";
  output << "] on BendersBFunction [" << &f_function << " ]: ";
  if( f_type == NothingChanged )
   output << "nothing changed";
  else {
   if( f_type <= AllLinearizationChanged ) {
    if( v_which.empty() )
     output << "in all";
    else
     output << "in " << v_which.size();
    output << " linearizations ";
   }
   else
    output << v_which.size();
   switch( f_type ) {
    case( AlphaChanged ): output << "all the \alpha"; break;
    case( AllEntriesChanged ): output << "all the g"; break;
    case( AllLinearizationChanged ):
     output << "both \alpha and g have changed"; break;
    case( GlobalPoolAdded ): output << " linearizations added"; break;
    case( GlobalPoolRemoved ): output << " linearizations removed"; break;
    default: output << " unknown operation (?)";
   }
  }
  if( f_shift ) {
   output << ", f-values changed";
   if( std::isnan( f_shift ) )
    output << "(+-)";
   else if( f_shift >= INFshift )
    output << "(+)";
   else if( f_shift <= - INFshift )
    output << "(-)";
   else
    output << " by " << f_shift;
  }
  output << std::endl;
 }

/*--------------------------------------------------------------------------*/

 };  // end( class( BendersBFunctionMod ) )

/*--------------------------------------------------------------------------*/
/*---------------------- CLASS BendersBFunctionModAddd ---------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe modification specific to a BendersBFunction: add rows
/** Derived class from BendersBFunctionMod to describe a very specific
 * modification to a BendersBFunction: add some new rows. The
 * BendersBFunction-specific information is therefore the number of added
 * rows. */

class BendersBFunctionModAddd : public BendersBFunctionMod {

/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: like that of BendersBFunctionMod + the added rows
 /** Constructor: takes a pointer \p f to the affected C05Function, the \p
  * type of the Modification, the number \p ar of added rows, the value of the
  * \p shift, and the "concerns Block" \p cb value. */

 explicit BendersBFunctionModAddd( C05Function * f , int type , Index ar ,
                                   FunctionValue shift = NaNshift ,
                                   bool cB = true )
  : BendersBFunctionMod( f , type , Subset( {} ) , shift , cB ) ,
    f_addedrows( ar ) { }

/*------------------------------ DESTRUCTOR --------------------------------*/

 virtual ~BendersBFunctionModAddd() = default;  ///< default destructor

/*--------------------- PUBLIC METHODS OF THE CLASS ------------------------*/

 /// accessor to the number of added rows

 Index addedrows( void ) const { return( f_addedrows ); }

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/

 /// print the BendersBFunctionModAddd

  inline void print( std::ostream &output ) const override
  {
   output << "BendersBFunctionModAddd[";
   if( concerns_Block() )
    output << "t";
   else
    output << "f";
   output << "] on BendersBFunction [" << &f_function << " ]: added "
          << f_addedrows << " rows" << std::endl;
   }

/*--------------------- PROTECTED FIELDS OF THE CLASS ----------------------*/

  Index f_addedrows;  ///< number of added rows

/*--------------------------------------------------------------------------*/

 };  // end( class( BendersBFunctionModAddd ) )

/*--------------------------------------------------------------------------*/
/*--------------------- CLASS BendersBFunctionModRngd ----------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe range modification specific to a BendersBFunction
/** Derived class from BendersBFunctionMod to describe all modifications to a
 * BendersBFunction that involve a Range set of rows:
 *
 * - modify_row[s]
 * - modify_constant[s]
 * - delete_row[s]
 *
 * For all these, the Range of the affected rows is provided, as well as the
 * exact type of operation. */

class BendersBFunctionModRngd : public BendersBFunctionMod
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: like that of BendersBFunctionMod + the Range of affected rows
 /** Constructor: takes a pointer to the affected C05Function, the type of the
  * C05FunctionMod, the type of the BendersBFunctionMod, the Range of
  * concerned rows, which linearizations have changed, the value of the shift,
  * and the "concerns Block" value.
  */

 explicit BendersBFunctionModRngd( C05Function * f , int type ,
                                   int bftype , c_Range & range ,
                                   Subset && which = {} ,
                                   FunctionValue shift = NaNshift ,
                                   bool cB = true )
  : BendersBFunctionMod( f , type , std::move( which ) , shift , cB ) ,
    f_BFtype( bftype ) , f_range( range ) { }

/*------------------------------ DESTRUCTOR --------------------------------*/

 virtual ~BendersBFunctionModRngd() = default;  ///< default destructor

/*--------------------- PUBLIC METHODS OF THE CLASS ------------------------*/

 /// accessor to the specific sub-type of BendersBFunctionMod

 int BFtype( void ) { return( f_BFtype ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// accessor to the range of the affected rows

 c_Range & range( void ) { return( f_range ); }

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/

 /// print the BendersBFunctionModRngd

 inline void print( std::ostream &output ) const override
 {
  output << "BendersBFunctionModRngd[";
  if( concerns_Block() )
   output << "t";
  else
   output << "f";
  output << "] on BendersBFunction [" << &f_function << " ]: ";
  if( f_BFtype == ModifyCnst )
   output << " constants";
  else
   output << " rows";
  output << " [ " << f_range.first << " , " << f_range.second << " )";
  if( f_BFtype == DeleteRows )
   output << " deleted";
  else
   output << " modified";
  output << std::endl;
  }

/*--------------------- PROTECTED FIELDS OF THE CLASS ----------------------*/

 int f_BFtype;    ///< the exact BendersBFunction-specific operation

 Range f_range;   ///< the set of affected rows

/*--------------------------------------------------------------------------*/

 };  // end( class( BendersBFunctionModRngd ) )

/*--------------------------------------------------------------------------*/
/*---------------------- CLASS BendersBFunctionModSbst ---------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe subset modification specific to a BendersBFunction
/** Derived class from BendersBFunctionMod to describe all modifications to
 * a BendersBFunction that involve an arbitrary set of rows:
 *
 * - modify_row[s]
 * - modify_constant[s]
 * - delete_row[s]
 *
 * For all these, the Subset of the affected rows is provided, as well as
 * the exact type of operation. */

class BendersBFunctionModSbst : public BendersBFunctionMod {

/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: like that of BendersBFunctionMod + the affected rows
 /** Constructor: takes a pointer to the affected C05Function, the type of the
  * C05FunctionMod, the type of the BendersBFunctionMod, the Subset of
  * concerned rows, whether or not the subset is ordered, which linearizations
  * have changed, the value of the shift, and the "concerns Block" value. As
  * the && tells, the rows parameter becomes property of the
  * BendersBFunctionModRng. */

 explicit BendersBFunctionModSbst( C05Function * f , int type , int bftype ,
                                   Subset && rows , bool ordered = false ,
                                   Subset && which = {} ,
                                   FunctionValue shift = NaNshift ,
                                   bool cB = true )
  : BendersBFunctionMod( f , type , std::move( which ) , shift , cB ) ,
    f_BFtype( bftype ) , v_rows( std::move( rows ) ) , f_ordered( ordered ) { }

/*------------------------------ DESTRUCTOR --------------------------------*/

 virtual ~BendersBFunctionModSbst() = default;  ///< default destructor

/*--------------------- PUBLIC METHODS OF THE CLASS ------------------------*/

 /// accessor to the specific sub-type of BendersBFunctionMod

 int BFtype( void ) { return( f_BFtype ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// accessor to the subset of the deleted Variable

 c_Subset & rows( void ) { return( v_rows ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// accessor to the ordered status

 bool ordered( void ) { return( f_ordered ); }

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/

 /// print the BendersBFunctionModSbst

 inline void print( std::ostream &output ) const override
 {
  output << "BendersBFunctionModSbst[";
  if( concerns_Block() )
   output << "t";
  else
   output << "f";
  output << "] on BendersBFunction [" << &f_function << " ]: "
         << v_rows.size();
  if( f_ordered )
   output << " (ordered)";
  if( f_BFtype == ModifyCnst )
   output << " constants";
   else
    output << " rows";
  if( f_BFtype == DeleteRows )
   output << " deleted";
  else
   output << " modified";
  output << std::endl;
  }

/*--------------------- PROTECTED FIELDS OF THE CLASS ----------------------*/

 int f_BFtype;    ///< the exact BendersBFunction-specific operation

 Subset v_rows;   ///< the set of affected rows

 bool f_ordered;  ///< true if v_subset is ordered

/*--------------------------------------------------------------------------*/

};  // end( class( BendersBFunctionModSbst ) )

/*--------------------------------------------------------------------------*/
/*---------------------- CLASS BendersBFunctionState -----------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe the "internal state" of a BendersBFunction
/** Derived class from State to describe the "internal state" of a
 * BendersBFunction, i.e., its global pool. This means saving the
 * linearization constants, the types of the linearizations, the associated
 * Solution, and the coefficients of the important combination of
 * linearizations. */

class BendersBFunctionState : public State {

/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

public:

/*-------------------------------- FRIENDS ---------------------------------*/

 friend BendersBFunction;

/*---------- CONSTRUCTING AND DESTRUCTING BendersBFunctionState ------------*/

 /// constructor, doing everything or nothing.
 /** Constructor of BendersBFunctionState. If provided with a pointer to a
  * BendersBFunction, it immediately copies its "internal state", which is the
  * only way in which the BendersBFunctionState can be initialised out of an
  * existing BendersBFunction. If nullptr is passed (as by default), then an
  * "empty" BendersBFunctionState is constructed that can only be filled by
  * calling deserialize(). */

 BendersBFunctionState( const BendersBFunction * function = nullptr );

/*--------------------------------------------------------------------------*/
 /// de-serialize a BendersBFunctionState out of netCDF::NcGroup
 /** De-serialize a BendersBFunctionState out of netCDF::NcGroup; see
  * BendersBFunctionState::serialize() for a description of the format. */

 void deserialize( const netCDF::NcGroup & group ) override;

/*--------------------------------------------------------------------------*/
 /// destructor

 virtual ~BendersBFunctionState() {}

/*------- METHODS DESCRIBING THE BEHAVIOR OF A BendersBFunctionState -------*/

 /// serialize a BendersBFunctionState into a netCDF::NcGroup
 /** This method serializes this BendersBFunctionState into the provided
  * netCDF::NcGroup, so that it can later be read back by deserialize(). After
  * the call, \p group will contain the attribute "type", common to all State,
  * and everything necessary to describe a GlobalPool (see
  * BendersBFunction::GlobalPool::serialize()).
  *
  * @param group The netCDF::NcGroup into which into which this
  *        BendersBFunctionState will be serialized. */

 void serialize( netCDF::NcGroup & group ) const override;

/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/

protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/

 void print( std::ostream &output ) const override {
  output << "BendersBFunctionState [" << this
         << "] with max global pool element " << global_pool.size();
  }

/*--------------------------- PROTECTED FIELDS -----------------------------*/

 /// global pool of linearizations
 BendersBFunction::GlobalPool global_pool;

/*---------------------- PRIVATE PART OF THE CLASS -------------------------*/

private:

/*---------------------------- PRIVATE FIELDS ------------------------------*/

 SMSpp_insert_in_factory_h;

/*--------------------------------------------------------------------------*/

};  // end( class( BendersBFunctionState ) )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

/** @} end( group( BendersBFun_CLASSES ) ) ---------------------------------*/
/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* BendersBFunction.h included */

/*--------------------------------------------------------------------------*/
/*------------------- End File BendersBFunction.h --------------------------*/
/*--------------------------------------------------------------------------*/
