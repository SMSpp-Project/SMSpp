/*--------------------------------------------------------------------------*/
/*------------------------ File ConeConstraint.h ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the class ConeConstraint, a Constraint saying that an
 * affine map of a set of "active" ColVariable lies in a closed convex cone,
 * and for the classes deriving from it, one for each cone: the second-order
 * cone (SOConeConstraint), the rotated second-order cone
 * (RotatedSOConeConstraint), the exponential cone
 * (ExponentialConeConstraint) and the power cone (PowerConeConstraint).
 * The Modification of these Constraint, ConeConstraintMod and the
 * ConeConstraintModVars* for the Variable, are also defined here.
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

#ifndef __ConeConstraint
 #define __ConeConstraint /* self-identification: #endif at the end of file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <functional>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#include <boost/multi_array.hpp>

#include "ColVariable.h"
#include "Constraint.h"
#include "LinearFunction.h"

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
 class QuadFunction;  // forward declaration of QuadFunction

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup ConeConstraint_CLASSES Classes in ConeConstraint.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS ConeConstraint ---------------------------*/
/*--------------------------------------------------------------------------*/
/// a Constraint saying that an affine map of the Variable is in a cone
/** The class ConeConstraint, derived from Constraint, represents
 * \f[
 *   y = F x + g \in K
 * \f]
 * where \f$ x \f$ is the vector of the "active" ColVariable of the
 * ConeConstraint, \f$ F \f$ is a sparse \f$ k \times n \f$ matrix, \f$ g
 * \in \mathbb{R}^k \f$ and \f$ K \subseteq \mathbb{R}^k \f$ is a closed
 * convex cone, which each derived class fixes, together with the meaning of
 * the rows of \f$ y \f$ (e.g., the first row of a SOConeConstraint is the
 * "height" \f$ t \f$ of the cone, the others its "radius" \f$ w \f$). A
 * ConeConstraint is not a RowConstraint: it has no single left-hand and
 * right-hand side, and the sides of a linear row are the special case
 * \f$ K = \mathbb{R}_+ \f$ (with \f$ k = 1 \f$) that it does not try to
 * represent.
 *
 * The data are stored as the active Variable (#v_var, with no repetitions),
 * the nonzeros of \f$ F \f$ (#v_F), each one a Term giving its row, the
 * index of its ColVariable in #v_var and its coefficient, ordered by row
 * and then by Variable, the dimension \f$ k \f$ (#f_k) and \f$ g \f$
 * (#v_g), which is either empty, meaning \f$ g = 0 \f$ (nothing stored,
 * nothing evaluated), or of size \f$ k \f$. The base class keeps no dual
 * information, since its form depends on the cone: it is a vector of
 * \f$ k \f$ values for the cones of vectors [see VectorConeConstraint],
 * and it would be a symmetric matrix for a semidefinite cone.
 *
 * By default, i.e., with the constructor taking only the Variable,
 * \f$ F = I \f$ and \f$ g = 0 \f$, so that \f$ k = n \f$ and the
 * ConeConstraint says that the Variable themselves are in \f$ K \f$.
 *
 * Nothing in the class assumes that \f$ K \f$ is self-dual or that it is
 * a product of simple cones: a derived class only has to say which
 * dimensions are valid [see valid_dimension()], how much a point violates
 * \f$ K \f$ [see violation()] and which element of the dual cone
 * \f$ K^* \f$ separates it [see cut()]; each derived class also gives
 * the two as static functions of a point (cone_viol() and dual_cut()), so
 * that a Block can separate the perspective cuts, i.e., the linear outer
 * approximation of the cone, with no ConeConstraint at all [see the static
 * separate()]. A semidefinite cone, whose \f$ y \f$ is the scaled lower
 * triangle of a symmetric matrix of order \f$ m \f$, \f$ k = m ( m + 1 )
 * / 2 \f$, fits the same scheme.
 *
 * A Block that has a cone can write it in three forms: as a ConeConstraint
 * (the explicit cone), as a quadratic row [see
 * SOConeConstraint::quadratic_form()], or as the perspective cuts that it
 * separates. The form is chosen by each Block, not in a field common to
 * every BlockConfig: in the Configuration passed to
 * generate_abstract_constraints() / generate_objective() of the Block; and
 * nothing in the core decides it.
 *
 * As for any Constraint, the "name" of a ConeConstraint is its memory
 * address, hence it cannot be moved or copied once it is in a Block. */

class ConeConstraint : public Constraint
{
/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

/*--------------------------------------------------------------------------*/
/*---------------------------- PUBLIC TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Public Types
 *  @{ */

 using ConeValue = double;  ///< type of the entries of F, g and y

 /// type of the values of a Function, as the left-hand side of a cut
 using FunctionValue = Function::FunctionValue;

 using c_ConeValue = const ConeValue;  ///< a const ConeValue

 /// a nonzero of F: its row, the index of its Variable, its coefficient
 struct Term {
  Index row;          ///< the row of F, 0 <= row < k
  Index var;          ///< the index of the ColVariable in v_var
  ConeValue coeff;    ///< the coefficient
  };

 using v_var_type = std::vector< ColVariable * >;  ///< the Variable

 using v_term_type = std::vector< Term >;  ///< the nonzeros of F

 using v_value_type = std::vector< ConeValue >;  ///< g, or a point y

 /// the kinds of cone, one for each derived class
 /** The kind of the cone of a ConeConstraint, so that a Solver can ask
  * whether it takes a cone and dispatch on it with no cast. A new cone
  * (e.g., the semidefinite one) takes the next value. */

 enum cone_kind {
  eSOCone = 0 ,       ///< the second-order cone
  eRotatedSOCone ,    ///< the rotated second-order cone
  eExpCone ,          ///< the exponential cone
  ePowerCone ,        ///< the power cone
  eConeKindLast       ///< first value for further cones
  };

/** @} ---------------------------------------------------------------------*/
/*--------------------- CONSTRUCTOR AND DESTRUCTOR -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructor and Destructor
 *  @{ */

 /// void constructor: k = n = 0, to be set with set_affine_map()

 explicit ConeConstraint( Block * my_block = nullptr )
  : Constraint( my_block ) , f_k( 0 ) , f_viol( 0 ) , f_rel_viol( 0 ) {}

/*--------------------------------------------------------------------------*/
 /// constructor with F = I and g = 0, i.e., the Variable are in K
 /** The ConeConstraint registers itself with each Variable of \p vars.
  * Throws std::invalid_argument ("ConeConstraint::ConeConstraint: ...") if a
  * Variable of \p vars is repeated; as every method of the class that
  * changes the active Variable, it validates all its input first and
  * registers with the Variable last; add_active() may throw std::bad_alloc,
  * and then the registrations already done are undone (remove_active(),
  * which does not allocate) before rethrowing. A throw thus leaves no
  * pointer to the object in their "active stuff" (the object is not
  * constructed, and its destructor would not run). The derived class checks
  * the dimension after this constructor, which is safe: if it throws, the
  * destructor of ConeConstraint runs and unregisters. */

 ConeConstraint( Block * my_block , v_var_type && vars );

/*--------------------------------------------------------------------------*/
 /// constructor taking the whole affine map
 /** \p terms are the nonzeros of F, with Term::var indexing \p vars, \p k
  * is the dimension and \p g is g, empty for 0 or of size \p k. \p terms
  * need not be ordered: the constructor orders them by row and Variable.
  * Throws std::invalid_argument ("ConeConstraint::ConeConstraint: ...")
  * on two Term with the same row and Variable, a row >= \p k, a Variable
  * index >= the size of \p vars, a repeated Variable, or \p g neither
  * empty nor of size \p k; all is checked before registering with any
  * Variable, as above. The derived class checks the dimension. */

 ConeConstraint( Block * my_block , v_var_type && vars ,
                 v_term_type && terms , Index k , v_value_type && g = {} );

/*--------------------------------------------------------------------------*/
 /// copy constructor: it cannot be used, as for any Constraint
 /** As for FRowConstraint, a std::vector of ConeConstraint is sized first
  * (which needs the copy constructor to exist, and Constraint's throws if
  * it is ever run) and each element is then filled with
  * set_affine_map( ... , eNoMod ). */

 ConeConstraint( const ConeConstraint & c )
  : Constraint( c ) , f_k( 0 ) , f_viol( 0 ) , f_rel_viol( 0 ) {}

/*--------------------------------------------------------------------------*/
 /// copy assignment: it cannot be used, but it is not deleted
 /** boost::multi_array::resize() assigns the overlapping part of the old
  * array to the new one, so it needs the copy assignment at compile time
  * even when the array is empty, which is the only case in which a Block
  * resizes a multi_array of Constraint. The implicit one would copy the
  * active Variable without registering with them, so it is declared, and
  * it throws if it is ever run, as the copy constructor of Constraint. */

 ConeConstraint & operator=( const ConeConstraint & ) {
  throw( std::logic_error( "ConeConstraint::operator=: cannot be used" ) );
  }

/*--------------------------------------------------------------------------*/
 /// destructor: unregisters from the active Variable, unless clear()-ed

 ~ConeConstraint() override;

/*--------------------------------------------------------------------------*/
 /// "guts of destructor", not unregistering from the ColVariable

 void clear( void ) override {
  v_var.clear();
  v_F.clear();
  v_g.clear();
  f_k = 0;
  }

/** @} ---------------------------------------------------------------------*/
/*---------------------- CHANGING THE ConeConstraint -----------------------*/
/*--------------------------------------------------------------------------*/
/** @name Changing the ConeConstraint
 *
 * Each method takes the parameter issueMod, which decides if and how the
 * ConeConstraintMod (ConeConstraintModVars for the Variable) is issued, as
 * described in Observer::make_par(); under eDryRun nothing is done.
 *
 * Each method gives the strong guarantee for what it does itself: it
 * validates all its input first, builds the new storage and the
 * Modification in local objects, then registers with the new Variable
 * (add_active(), which may throw std::bad_alloc: the registrations already
 * done are then undone with remove_active(), which does not allocate,
 * before rethrowing), and only then unregisters from the old ones and
 * swaps, so that if it throws std::invalid_argument (with
 * "ConeConstraint::<method>: ") or std::bad_alloc the ConeConstraint and
 * the "active stuff" of every Variable are as they were. The Modification
 * is then given to the Block [see Block::add_Modification()]: whatever
 * that throws comes after the change, which stays done.
 *  @{ */

 /// replaces the whole affine map, F, g and the Variable
 /** The same as the constructor taking the affine map, for an existing
  * ConeConstraint; it issues a ConeConstraintMod of type eChgMap. Throws
  * std::invalid_argument, changing nothing, in the cases of the
  * constructor, if \p k is not valid for the cone, and if \p k differs
  * from a nonzero current k: the dimension is set once, on an element of
  * a vector that was sized and not yet filled (k = 0). A cone of another
  * dimension is a new cone (removed and added), since a change of k in
  * place would change the layout of every Solution held of the Block
  * [see RowConstraintSolution], which Solution::adapt() does not follow
  * and pools of Solution (LagBFunction) write back as they are. A cone
  * is filled before it is added to a dynamic group: a Solver checks k at
  * its BlockModAdd, and refuses k = 0 there. */

 void set_affine_map( v_var_type && vars , v_term_type && terms ,
                      Index k , v_value_type && g = {} ,
                      ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// replaces the rows of F in \p rows by the nonzeros in \p terms
 /** Each Term of \p terms must have its row in \p rows and its Variable
  * among the active ones; \p ordered tells that \p rows is in increasing
  * order, as in LinearFunction::modify_coefficients(). Throws
  * std::invalid_argument, changing nothing, on a row >= k, a Term whose
  * row is not in \p rows or whose Variable index is >= the number of
  * active Variable, or two Term with the same row and Variable. Issues a
  * ConeConstraintMod of type eChgRows carrying \p rows. */

 void set_rows( v_term_type && terms , Subset && rows ,
                bool ordered = false , ModParam issueMod = eModBlck );

 /// replaces the rows of F in [ range.first , min( range.second , k ) )
 /** As above, on a Range; the default INFRange means all the rows. */

 void set_rows( v_term_type && terms , Range range = INFRange ,
                ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// replaces the entries of g in \p rows by \p values
 /** \p values[ i ] is the new g[ rows[ i ] ], \p ordered as in set_rows().
  * Throws std::invalid_argument, changing nothing, if \p values and
  * \p rows differ in size or a row is >= k. Issues a ConeConstraintMod
  * of type eChgConst carrying \p rows, which is a change of the sides of
  * the ConeConstraint, as that of the lhs / rhs of a RowConstraint [see
  * ConeConstraintMod::changes_of()]. */

 void set_constant_term( v_value_type && values , Subset && rows ,
                         bool ordered = false ,
                         ModParam issueMod = eModBlck );

 /// replaces the entries of g in [ range.first , min( range.second , k ) )
 /** \p values[ i ] is the new g[ range.first + i ]; the default INFRange
  * means all of g, \p values then having size k or being empty, which
  * sets g = 0. Throws std::invalid_argument, changing nothing, if the size
  * of \p values differs from that of the Range. */

 void set_constant_term( v_value_type && values , Range range = INFRange ,
                         ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// adds \p vars to the active Variable, with a zero column of F
 /** The new Variable go at the end of #v_var, with no nonzero in F, so the
  * set of points of the ConeConstraint does not change: their
  * coefficients are then given by set_rows(). Throws
  * std::invalid_argument, changing nothing, if a Variable of \p vars is
  * repeated or is already active. Issues a ConeConstraintModVarsAddd
  * carrying the index of the first new Variable, as LinearFunction issues
  * a FunctionModVarsAddd. */

 void add_variables( v_var_type && vars , ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// removes the i-th active Variable and its column of F
 /** The implementation of ThinVarDepInterface::remove_variable(): the
  * column of the Variable is deleted from F, which is the same as zeroing
  * it, and the indices of the Variable after it are decreased. Throws
  * std::invalid_argument, changing nothing, if \p i is not smaller than
  * the number of active Variable. Issues a ConeConstraintModVarsRngd of
  * type eRmvVars.
  *
  * Block::remove_variable_from_stuff() calls this once for each removed
  * Variable and each of its "active stuff", so removing the Variable of
  * many cones before the cones costs one Modification per cone and per
  * Variable (millions, for a Block with hundreds of thousands of cones).
  * The supported order for a batch is therefore the cones first [see
  * Block::remove_dynamic_constraints()], then their Variable, which by
  * then are in no cone; the other order is correct but slow.
  *
  * Unless \p issueMod is eDryRun, the ConeConstraint is always taken out
  * of the "active stuff" of the Variable (remove_active()), eNoMod
  * included: otherwise the list would keep a pointer to a ConeConstraint
  * that no longer depends on the Variable (Block::remove_variable_from_
  * stuff() walks it, advancing when it does not shrink). */

 void remove_variable( Index i , ModParam issueMod = eModBlck ) override;

 /// removes the active Variable in \p range, as remove_variable()
 /** Issues a ConeConstraintModVarsRngd. */

 void remove_variables( Range range , ModParam issueMod = eModBlck )
  override;

 /// removes the active Variable in \p nms, all if it is empty
 /** As ThinVarDepInterface::remove_variables(); issues a
  * ConeConstraintModVarsSbst. */

 void remove_variables( Subset && nms , bool ordered = false ,
                        ModParam issueMod = eModBlck ) override;

/** @} ---------------------------------------------------------------------*/
/*------------- METHODS FOR READING THE DATA OF THE ConeConstraint ---------*/
/*--------------------------------------------------------------------------*/
/** @name Reading the data of the ConeConstraint
 *  @{ */

 /// the kind of the cone K [see cone_kind]

 [[nodiscard]] virtual cone_kind get_cone_kind( void ) const = 0;

/*--------------------------------------------------------------------------*/
 /// the name of the cone K, for the messages of Solver that refuse it

 [[nodiscard]] virtual std::string cone_name( void ) const = 0;

/*--------------------------------------------------------------------------*/
 /// true if K is defined in dimension \p k

 [[nodiscard]] virtual bool valid_dimension( Index k ) const = 0;

/*--------------------------------------------------------------------------*/
 /// the dimension k of the cone, i.e., the number of rows of F

 [[nodiscard]] Index get_dimension( void ) const { return( f_k ); }

/*--------------------------------------------------------------------------*/
 /// the nonzeros of F, ordered by row and then by Variable

 [[nodiscard]] const v_term_type & get_terms( void ) const {
  return( v_F );
  }

/*--------------------------------------------------------------------------*/
 /// the range [ first , second ) of the nonzeros of row \p i in get_terms()
 /** Throws std::invalid_argument if \p i >= k. */

 [[nodiscard]] Range get_row( Index i ) const;

/*--------------------------------------------------------------------------*/
 /// the constant g, empty meaning g = 0

 [[nodiscard]] const v_value_type & get_constant_term( void ) const {
  return( v_g );
  }

/*--------------------------------------------------------------------------*/
 /// the active Variable, F having one column for each of them

 [[nodiscard]] const v_var_type & get_variables( void ) const {
  return( v_var );
  }

/** @} ---------------------------------------------------------------------*/
/*------------------ METHODS FOR HANDLING "ACTIVE" Variable ----------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for handling the set of "active" Variable
 *  @{ */

 [[nodiscard]] Index get_num_active_var( void ) const override {
  return( v_var.size() );
  }

 [[nodiscard]] Index is_active( const Variable * var ) const override {
  for( Index i = 0 ; i < v_var.size() ; ++i )
   if( v_var[ i ] == var )
    return( i );
  return( Inf< Index >() );
  }

 [[nodiscard]] Variable * get_active_var( Index i ) const override {
  return( v_var[ i ] );
  }

 /// virtualized iterator over v_var
 class v_iterator : public ThinVarDepInterface::v_iterator
 {
  public:

  explicit v_iterator( v_var_type::iterator itr ) : itr_( itr ) {}

  v_iterator * clone( void ) final { return( new v_iterator( itr_ ) ); }

  void operator++( void ) final { ++itr_; }
  reference operator*( void ) const final { return( **itr_ ); }
  pointer operator->( void ) const final { return( *itr_ ); }

  bool operator==( const ThinVarDepInterface::v_iterator & rhs )
   const final {
   return( itr_ == static_cast< const v_iterator & >( rhs ).itr_ );
   }

  bool operator!=( const ThinVarDepInterface::v_iterator & rhs )
   const final {
   return( itr_ != static_cast< const v_iterator & >( rhs ).itr_ );
   }

  private:

  v_var_type::iterator itr_;
  };

 /// virtualized const_iterator over v_var
 class v_const_iterator : public ThinVarDepInterface::v_const_iterator
 {
  public:

  explicit v_const_iterator( v_var_type::const_iterator itr )
   : itr_( itr ) {}

  v_const_iterator * clone( void ) final {
   return( new v_const_iterator( itr_ ) );
   }

  void operator++( void ) final { ++itr_; }
  reference operator*( void ) const final { return( **itr_ ); }
  pointer operator->( void ) const final { return( *itr_ ); }

  bool operator==( const ThinVarDepInterface::v_const_iterator & rhs )
   const final {
   return( itr_ == static_cast< const v_const_iterator & >( rhs ).itr_ );
   }

  bool operator!=( const ThinVarDepInterface::v_const_iterator & rhs )
   const final {
   return( itr_ != static_cast< const v_const_iterator & >( rhs ).itr_ );
   }

  private:

  v_var_type::const_iterator itr_;
  };

 ThinVarDepInterface::v_iterator * v_begin( void ) override {
  return( new v_iterator( v_var.begin() ) );
  }

 [[nodiscard]] ThinVarDepInterface::v_const_iterator * v_begin( void )
  const override {
  return( new v_const_iterator( v_var.begin() ) );
  }

 ThinVarDepInterface::v_iterator * v_end( void ) override {
  return( new v_iterator( v_var.end() ) );
  }

 [[nodiscard]] ThinVarDepInterface::v_const_iterator * v_end( void )
  const override {
  return( new v_const_iterator( v_var.end() ) );
  }

/** @} ---------------------------------------------------------------------*/
/*---------- METHODS DESCRIBING THE BEHAVIOR OF THE ConeConstraint ---------*/
/*--------------------------------------------------------------------------*/
/** @name Methods describing the behavior of the ConeConstraint
 *  @{ */

 /// writes y = F x + g at the current values of the Variable in \p y
 /** \p y must have room for get_dimension() entries. */

 void evaluate( ConeValue * y ) const;

/*--------------------------------------------------------------------------*/
 /// computes the violation of y = F x + g, which abs_viol() returns
 /** Returns kOK, or kError, with no violation computed, if k is not
  * valid for the cone (e.g., k = 0 for an element of a vector of
  * ConeConstraint that was sized and never filled). Only the violation is
  * kept, so as not to give each object room for y. y is written in a
  * fixed buffer of 16 values on the stack, and if k is larger (a SOC with
  * more than 15 rows, the m ( m + 1 ) / 2 of a semidefinite cone) in a
  * thread_local std::vector grown on demand (for y, a and F^T a together,
  * before any pointer into it is taken), so that no compute() pays an
  * allocation once the buffer has grown and compute() stays reentrant
  * across threads; no variable-length array. */

 int compute( bool changedvars = true ) override;

/*--------------------------------------------------------------------------*/
 /// true if the violation at the last compute() is zero

 [[nodiscard]] bool feasible( void ) const override {
  return( f_viol <= 0 );
  }

/*--------------------------------------------------------------------------*/
 /// the violation of y at the last compute() [see violation()]
 /** Virtual, as in RowConstraint: a cone whose violation is costly (e.g.,
  * the semidefinite one) overrides compute() to leave the violation to
  * be computed here, only when asked. */

 [[nodiscard]] virtual ConeValue abs_viol( void ) const { return( f_viol ); }

/*--------------------------------------------------------------------------*/
 /// abs_viol() divided by max( 1 , || y ||_inf ) at the last compute()
 /** As relative_violation() gives it: + infinity for a positive violation
  * of a y with an infinite entry, as for a RowConstraint whose value is
  * infinite. */

 [[nodiscard]] virtual ConeValue rel_viol( void ) const {
  return( f_rel_viol );
  }

/*--------------------------------------------------------------------------*/
 /// the violation \p viol of the point \p y, of size \p k, made relative
 /** \p viol divided by \f$ \max( 1 , \| y \|_\infty ) \f$, except that a
  * positive \p viol of a \p y with an infinite entry gives + infinity
  * (and not 0, which would make the point feasible for any tolerance); a
  * zero \p viol gives 0. */

 static ConeValue relative_violation( ConeValue viol , const ConeValue * y ,
				      Index k );

/*--------------------------------------------------------------------------*/
 /// a linear cut valid for the ConeConstraint and violated at x, if any
 /** If y = F x + g at the current values of the Variable is not in K, and
  * cut() gives \f$ a \in K^* \f$ with \f$ a^\top y < 0 \f$, then
  * \f[
  *   ( F^\top a )^\top x \geq - a^\top g
  * \f]
  * is valid for every point of the ConeConstraint, since \f$ a^\top y \geq
  * 0 \f$ for every \f$ y \in K \f$, and violated at x. The method writes
  * the coefficients \f$ F^\top a \f$ over the active Variable with a
  * nonzero in \p coeffs, the left-hand side \f$ - a^\top g \f$ in \p lhs,
  * \f$ a \f$ being scaled as cut() gives it, and returns true; it returns
  * false, changing nothing, if \f$ a^\top y \geq - \epsilon \f$, with
  * \f$ \epsilon \f$ = \p eps, or if k is not valid. It is the static
  * separate() below on the data of this ConeConstraint; y, a and
  * \f$ F^\top a \f$ use the scratch space of compute(). */

 bool separate( LinearFunction::v_coeff_pair & coeffs ,
                FunctionValue & lhs , ConeValue eps = 0 ) const;

/*--------------------------------------------------------------------------*/
 /// the same as separate(), on an affine map given by the caller
 /** The cut of the cone that \p cut separates [e.g., the static dual_cut()
  * of a derived class, bound to its k] for the affine map \p terms, \p g
  * (empty for 0), \p k over \p vars, at the current values of \p vars.
  * This is what a Block uses when it writes the cone as perspective cuts,
  * i.e., as the linear outer approximation that it separates: it holds no
  * ConeConstraint, which would be "active stuff" of its Variable and a
  * group that a Solver not taking the cone refuses, and it puts each cut
  * in a FRowConstraint with the LinearFunction \p coeffs and left-hand
  * side \p lhs, in a dynamic group of FRowConstraint (the type that the
  * groups, the inspection, the Solution and the Solvers know). The Block
  * decides when to separate and which cuts to keep. A Block whose F is a
  * selection can as well call the static dual_cut() on y and write the cut
  * itself. \p cut must not call compute() or separate() of any
  * ConeConstraint on the same thread, which would overwrite the
  * thread_local scratch space in use. */

 static bool separate( const v_term_type & terms , const v_value_type & g ,
                       const v_var_type & vars , Index k ,
                       const std::function< bool( const ConeValue * ,
                                                  ConeValue * ) > & cut ,
                       LinearFunction::v_coeff_pair & coeffs ,
                       FunctionValue & lhs , ConeValue eps = 0 );

/*--------------------------------------------------------------------------*/
 /// checks that the violation of a ConeConstraint is within \p tolerance
 /** As RowConstraint::is_feasible(): true if the ConeConstraint is relaxed,
  * otherwise it is compute()-d and its relative (\p rel_viol == true) or
  * absolute violation is compared with \p tolerance. */

 template< class T >
 static std::enable_if_t< std::is_base_of_v< ConeConstraint , T > , bool >
 is_feasible( T & constraint , double tolerance = 1e-10 ,
              bool rel_viol = true ) {
  if( constraint.is_relaxed() )
   return( true );
  if( auto ret = constraint.compute();
      ( ret <= Constraint::kUnEval ) || ( ret > Constraint::kOK ) )
   return( false );
  return( ( rel_viol ? constraint.rel_viol() : constraint.abs_viol() )
          <= tolerance );
  }

/*--------------------------------------------------------------------------*/
 /// checks the violation of each ConeConstraint of a collection

 template< template< class ... > class C , class T , class ... CA >
 static std::enable_if_t< std::is_base_of_v< ConeConstraint , T > , bool >
 is_feasible( C< T , CA ... > & constraints , double tolerance = 1e-10 ,
              bool rel_viol = true ) {
  for( auto & constraint : constraints )
   if( ! is_feasible( constraint , tolerance , rel_viol ) )
    return( false );
  return( true );
  }

/*--------------------------------------------------------------------------*/
 /// checks the violation of each ConeConstraint of a K-D multi_array

 template< class T , std::size_t K >
 static std::enable_if_t< std::is_base_of_v< ConeConstraint , T > , bool >
 is_feasible( boost::multi_array< T , K > & constraints ,
              double tolerance = 1e-10 , bool rel_viol = true ) {
  auto n = constraints.num_elements();
  auto constraint = constraints.data();
  for( decltype( n ) i = 0 ; i < n ; ++i , ++constraint )
   if( ! is_feasible( *constraint , tolerance , rel_viol ) )
    return( false );
  return( true );
  }

/*--------------------------------------------------------------------------*/
 /// checks each ConeConstraint of a K-D multi_array of collections

 template< template< class ... > class C , class T , class ... CA ,
           std::size_t K >
 static std::enable_if_t< std::is_base_of_v< ConeConstraint , T > , bool >
 is_feasible( boost::multi_array< C< T , CA ... > , K > & constraints ,
              double tolerance = 1e-10 , bool rel_viol = true ) {
  auto n = constraints.num_elements();
  auto l_constraints = constraints.data();
  for( decltype( n ) i = 0 ; i < n ; ++i , ++l_constraints )
   if( ! ConeConstraint::is_feasible( *l_constraints , tolerance ,
                                      rel_viol ) )
    return( false );
  return( true );
  }

/** @} ---------------------------------------------------------------------*/
/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

/*--------------------------------------------------------------------------*/
/*-------------------------- PROTECTED METHODS -----------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Protected methods that define the cone
 *  @{ */

 /// how much \p y, of size get_dimension(), violates K; 0 if y is in K
 /** The static cone_viol() of the derived class, on its k (and its
  * parameter). A y with a NaN entry gives 0, as a NaN side gives nothing
  * to RowConstraint::abs_viol(). */

 [[nodiscard]] virtual ConeValue violation( const ConeValue * y ) const
  = 0;

/*--------------------------------------------------------------------------*/
 /// an element \p a of the dual cone with a^T y < 0, if y is not in K
 /** Writes in \p a, of size get_dimension(), an element of \f$ K^* \f$
  * whose product with \p y is negative and returns true, or returns false
  * if it finds none (y in K, a point of the boundary of the closure where
  * the derived class does not separate, as its static dual_cut() says, or
  * an infinite entry of y that would make some entry of \p a NaN or
  * infinite).
  *
  * Every dual_cut() takes care of over- and underflow in the same way:
  * the entries that are ratios or powers are computed in logarithms, and
  * only if one of them would overflow or underflow \p a is scaled by a
  * positive factor so that its largest entry is 1 in absolute value
  * (\f$ K^* \f$ being a cone, it stays in it); otherwise \p a is the one
  * documented by the derived class, unscaled. The norms are computed with
  * scaling (as std::hypot()), and an entry that
  * \f$ K^* \f$ wants positive and that underflows to 0 is raised to the
  * smallest normal double, which keeps \p a in \f$ K^* \f$ for all the
  * cones here (raising such an entry only enlarges the left-hand side of
  * the inequality that defines \f$ K^* \f$). The cut stays valid; it may
  * then no longer be violated, and separate() returns false while
  * violation() still reports the point. */

 virtual bool cut( const ConeValue * y , ConeValue * a ) const = 0;

/*--------------------------------------------------------------------------*/
 /// throws std::invalid_argument if \p k is not valid for K
 /** Called by the constructors of the derived classes, which are the ones
  * that know K, and by set_affine_map() before it changes anything;
  * \p where is the "Class::method" that the message names. */

 void check_dimension( Index k , const std::string & where ) const {
  if( ! valid_dimension( k ) )
   throw( std::invalid_argument( where + ": dimension " +
                                 std::to_string( k ) +
                                 " is not valid for the " + cone_name() ) );
  }

/*--------------------------------------------------------------------------*/
 /// print the ConeConstraint

 void print( std::ostream & output ) const override {
  output << "ConeConstraint [" << this << "] of Block [" << get_Block()
         << "]: " << cone_name() << " of dimension " << get_dimension()
         << " on " << v_var.size() << " active variables" << std::endl;
  }

/** @} ---------------------------------------------------------------------*/
/*--------------------------- PROTECTED FIELDS  ----------------------------*/
/*--------------------------------------------------------------------------*/

 v_var_type v_var;     ///< the active Variable, the columns of F

 v_term_type v_F;      ///< the nonzeros of F, by row and then Variable

 v_value_type v_g;     ///< g, of size k, or empty for g = 0

 Index f_k;            ///< the dimension k of the cone

 ConeValue f_viol;     ///< the violation at the last compute()

 ConeValue f_rel_viol; ///< the relative violation at the last compute()

/*--------------------------------------------------------------------------*/

 };  // end( class( ConeConstraint ) )

/*--------------------------------------------------------------------------*/
/*----------------------- CLASS VectorConeConstraint -----------------------*/
/*--------------------------------------------------------------------------*/
/// a ConeConstraint whose dual information is a vector of k values
/** The intermediate base of the cones of vectors, i.e., those whose dual
 * cone \f$ K^* \f$ is a set of vectors of \f$ \mathbb{R}^k \f$ as
 * \f$ K \f$ is: the second-order, rotated second-order, exponential and
 * power cones. It is where the dual information is, because its form
 * depends on the cone: a semidefinite cone, whose \f$ y \f$ is the scaled
 * lower triangle of a symmetric matrix, would rather have that matrix as
 * dual, and it derives from ConeConstraint without this class.
 *
 * The dual is a std::vector of k values, empty meaning all zero, so that a
 * cone that never gets one costs the empty vector. */

class VectorConeConstraint : public ConeConstraint
{
 public:

 /// void constructor
 explicit VectorConeConstraint( Block * my_block = nullptr )
  : ConeConstraint( my_block ) {}

 /// constructor with F = I and g = 0 [see ConeConstraint]
 VectorConeConstraint( Block * my_block , v_var_type && vars )
  : ConeConstraint( my_block , std::move( vars ) ) {}

 /// constructor taking the whole affine map [see ConeConstraint]
 VectorConeConstraint( Block * my_block , v_var_type && vars ,
                       v_term_type && terms , Index k ,
                       v_value_type && g = {} )
  : ConeConstraint( my_block , std::move( vars ) , std::move( terms ) , k ,
                    std::move( g ) ) {}

 /// copy constructor: it cannot be used, as for any Constraint
 /** It exists only for the resize() of an empty std::vector, as that of
  * ConeConstraint, and the dual is not copied. */
 VectorConeConstraint( const VectorConeConstraint & c )
  : ConeConstraint( c ) {}

 /// copy assignment: it throws, as that of ConeConstraint
 VectorConeConstraint & operator=( const VectorConeConstraint & c ) {
  ConeConstraint::operator=( c );
  return( *this );
  }

 /// "guts of destructor", also emptying the dual
 void clear( void ) override {
  ConeConstraint::clear();
  v_dual.clear();
  }

/*--------------------------------------------------------------------------*/
 /// the dual information, k values [see set_dual()], or empty for zero
 /** Empty for a cone whose set_dual() has never been given values (a
  * nullptr or an empty vector only zero the values already there) since it
  * was last clear()-ed, meaning that the multiplier is zero. A dual
  * written by a Solver may be read only under the read_lock() of the Block
  * [see set_dual()]. */

 [[nodiscard]] const v_value_type & get_dual( void ) const {
  return( v_dual );
  }

/*--------------------------------------------------------------------------*/
 /// sets the dual information to the k values in \p dual
 /** If the dual is empty, the call resizes it to k values, which are then
  * kept and overwritten by the next calls; nullptr zeroes them if there
  * are any, and leaves the dual empty otherwise (the dual is not shrunk,
  * as a reader may be walking through the reference that get_dual() gave,
  * and a cone whose dual goes zero and back between two solves would
  * allocate each time). The k values are freed only by clear().
  *
  * An empty dual, or zeros, means a zero multiplier: a Solver writes it
  * only for a cone whose multiplier is zero or that is relaxed, and a
  * Solver that cannot give the dual of some cone reports no dual solution
  * at all (has_dual_solution() false) rather than writing zeros. As for
  * RowConstraint, no Solver takes a lock to write its duals, so a reader
  * running beside a Solver of the same Block (another Solver running
  * beside it on the same Block, or RowConstraintSolution::read()) must
  * hold the read_lock() of the Block; once the vector has its k values a
  * later concurrent read is at worst stale, as for the double of a
  * RowConstraint. The first nonzero write, which resizes the vector, must
  * instead run with no other reader or writer of the duals of the cone
  * (under the lock of the Block, or before any of them starts), since
  * the resize moves its storage. A dual direction (an infeasibility
  * certificate) is written with the same rule and sign on every enforced
  * cone, the column multipliers of the certificate then including the
  * cones, \f$ - A^\top y - F^\top d \f$; a Solver that cannot give them
  * reports no dual direction [see CDASolver::has_dual_direction()].
  *
  * As for RowConstraint [see the comments to its get_dual()], the stored
  * value \f$ d \f$ is the coefficient of \f$ y = F x + g \f$ in the
  * Lagrangian function: with \f$ a \in K^* \f$ the multiplier of
  * \f$ y \in K \f$, it is \f$ d = - a \f$ if the Objective is minimized
  * (\f$ L = f( x ) - a^\top y \f$) and \f$ d = a \f$ if it is maximized
  * (\f$ L = f( x ) + a^\top y \f$). It is the Solver's responsibility to
  * write the dual with this sign. How the reduced cost of a Variable and
  * the constant of a Benders cut take it (\f$ ( F^\top d )_j \f$ and
  * \f$ d^\top g \f$) is an open point: reduced_cost() [see ColVariable.h]
  * and BendersBFunction refuse a non-relaxed ConeConstraint. As set_dual()
  * of RowConstraint, it issues no Modification.
  *
  * Does nothing if k is 0. */

 void set_dual( const ConeValue * dual );

 /// as above, with the values in \p dual, which is empty or of size k
 /** An empty \p dual is as nullptr; throws std::invalid_argument if it is
  * neither empty nor of size k. */

 void set_dual( const v_value_type & dual );

/*--------------------------------------------------------------------------*/

 protected:

 v_value_type v_dual;  ///< the k dual values, or empty for zero

 };  // end( class( VectorConeConstraint ) )

/*--------------------------------------------------------------------------*/
/*------------------------ CLASS SOConeConstraint --------------------------*/
/*--------------------------------------------------------------------------*/
/// the second-order cone: || w ||_2 <= t
/** \f$ K = \{ ( t , w ) \in \mathbb{R} \times \mathbb{R}^{k - 1} :
 * \| w \|_2 \leq t \} \f$, the first row of F x + g being t and the others
 * w; the constraint \f$ \| A x + b \|_2 \leq h^\top x + c \f$ is F with
 * first row \f$ h^\top \f$ and then A, and g = ( c , b ). Valid for
 * \f$ k \geq 1 \f$ (with k = 1 the cone is \f$ t \geq 0 \f$). */

class SOConeConstraint : public VectorConeConstraint
{
 public:

 /// void constructor

 explicit SOConeConstraint( Block * my_block = nullptr )
  : VectorConeConstraint( my_block ) {}

 /// constructor with F = I and g = 0

 SOConeConstraint( Block * my_block , v_var_type && vars )
  : VectorConeConstraint( my_block , std::move( vars ) ) {
  check_dimension( f_k , "SOConeConstraint::SOConeConstraint" );
  }

 /// constructor taking the whole affine map

 SOConeConstraint( Block * my_block , v_var_type && vars ,
                   v_term_type && terms , Index k ,
                   v_value_type && g = {} )
  : VectorConeConstraint( my_block , std::move( vars ) ,
                          std::move( terms ) , k , std::move( g ) ) {
  check_dimension( f_k , "SOConeConstraint::SOConeConstraint" );
  }

 /// k >= 1

 static bool valid( Index k ) { return( k >= 1 ); }

 /// max( 0 , || w ||_2 - t ) for the point \p y of size \p k

 static ConeValue cone_viol( const ConeValue * y , Index k );

 /// a in K^* with a^T y < 0, if || w ||_2 > t
 /** \f$ a = ( 1 , - w / \| w \|_2 ) \f$ if \f$ w \neq 0 \f$, and
  * \f$ a = ( 1 , 0 ) \f$ (the cut \f$ t \geq 0 \f$) if \f$ w = 0 \f$ and
  * \f$ t < 0 \f$, which is also the case \f$ k = 1 \f$. */

 static bool dual_cut( const ConeValue * y , ConeValue * a , Index k );

 /// the QuadFunction of the quadratic form of a selection cone
 /** For the cone whose F is the selection \f$ y_i = s_i x_i \f$ of the
  * distinct Variable \p vars (\p scale empty meaning all \f$ s_i = 1
  * \f$), a new QuadFunction \f$ q \f$ with \f$ q( x ) = \sum_{i \geq 2}
  * s_i^2 x_i^2 - s_1^2 x_1^2 \f$, so that \f$ y \in K \f$ is
  * \f$ q( x ) \leq 0 \f$ with \f$ s_1 x_1 \geq 0 \f$. The Block puts it in
  * a FRowConstraint with rhs 0 and lhs \f$ - \infty \f$, and keeps the
  * sign of \f$ x_1 \f$ in its bounds; the QuadFunction is the Block's,
  * as any Function of a FRowConstraint. The w part may end with
  * constant rows, \p g_w, whose squared norm is moved to the right-hand
  * side: \p rhs (if not nullptr) gets \f$ - \| g_w \|^2 \f$, the rhs of
  * the FRowConstraint (0 when \p g_w is empty). Throws
  * std::invalid_argument if \p vars has a repetition or \p scale has a
  * zero entry or a size other than that of \p vars. */

 static QuadFunction * quadratic_form( v_var_type && vars ,
                                       v_value_type && scale = {} ,
                                       v_value_type && g_w = {} ,
                                       FunctionValue * rhs = nullptr );

 [[nodiscard]] cone_kind get_cone_kind( void ) const override {
  return( eSOCone );
  }

 [[nodiscard]] std::string cone_name( void ) const override {
  return( "second-order cone" );
  }

 [[nodiscard]] bool valid_dimension( Index k ) const override {
  return( valid( k ) );
  }

 protected:

 [[nodiscard]] ConeValue violation( const ConeValue * y ) const override {
  return( cone_viol( y , f_k ) );
  }

 bool cut( const ConeValue * y , ConeValue * a ) const override {
  return( dual_cut( y , a , f_k ) );
  }

 };  // end( class( SOConeConstraint ) )

/*--------------------------------------------------------------------------*/
/*-------------------- CLASS RotatedSOConeConstraint -----------------------*/
/*--------------------------------------------------------------------------*/
/// the rotated second-order cone: 2 u v >= || w ||_2^2 , u , v >= 0
/** \f$ K = \{ ( u , v , w ) \in \mathbb{R}^2 \times \mathbb{R}^{k - 2} :
 * 2 u v \geq \| w \|_2^2 , u \geq 0 , v \geq 0 \} \f$, the first two rows
 * of F x + g being u and v and the others w, with the factor 2 of the
 * rotated quadratic cone of MOSEK. The perspective constraint
 * \f$ z y \geq p^2 \f$ is \f$ u = z / 2 \f$, \f$ v = y \f$, \f$ w = p \f$.
 * The cone is the second-order one of \f$ ( u + v , u - v , \sqrt{2} w )
 * \f$, which is how its violation is computed. Valid for
 * \f$ k \geq 2 \f$. */

class RotatedSOConeConstraint : public VectorConeConstraint
{
 public:

 /// void constructor

 explicit RotatedSOConeConstraint( Block * my_block = nullptr )
  : VectorConeConstraint( my_block ) {}

 /// constructor with F = I and g = 0

 RotatedSOConeConstraint( Block * my_block , v_var_type && vars )
  : VectorConeConstraint( my_block , std::move( vars ) ) {
  check_dimension( f_k ,
                   "RotatedSOConeConstraint::RotatedSOConeConstraint" );
  }

 /// constructor taking the whole affine map

 RotatedSOConeConstraint( Block * my_block , v_var_type && vars ,
                          v_term_type && terms , Index k ,
                          v_value_type && g = {} )
  : VectorConeConstraint( my_block , std::move( vars ) ,
                          std::move( terms ) , k , std::move( g ) ) {
  check_dimension( f_k ,
                   "RotatedSOConeConstraint::RotatedSOConeConstraint" );
  }

 /// k >= 2

 static bool valid( Index k ) { return( k >= 2 ); }

 /// max( 0 , || ( u - v , sqrt( 2 ) w ) ||_2 - ( u + v ) )

 static ConeValue cone_viol( const ConeValue * y , Index k );

 /// the perspective cut: u moves, the ratio w / v is kept
 /** With \f$ \bar{v} > 0 \f$, \f$ a = ( 1 , \| \bar{w} \|^2 / ( 2
  * \bar{v}^2 ) , - \bar{w} / \bar{v} ) \f$, which is on the boundary of
  * \f$ K^* = K \f$; the cut \f$ u \geq ( \bar{w} / \bar{v} )^\top w -
  * \| \bar{w} \|^2 / ( 2 \bar{v}^2 ) v \f$ is the tangent of the
  * perspective of \f$ \| w \|^2 / 2 \f$ along the ray of \f$ ( v , w )
  * \f$. For \f$ z y \geq p^2 \f$ (\f$ u = z / 2 \f$, \f$ v = y \f$,
  * \f$ w = p \f$) it is \f$ z \geq 2 \check{p} p - \check{p}^2 y \f$
  * with \f$ \check{p} = \bar{p} / \bar{y} \f$, the half-space of the
  * perspective cut that a Block writes as -2 times this row (as long as
  * no entry over- or underflows, so that \p a is not rescaled [see
  * cut()]). With \f$ \bar{v} < 0 \f$ it is \f$ v \geq 0 \f$, and with
  * \f$ \bar{u} < 0 \f$ and an infinite entry \f$ u \geq 0 \f$; with
  * \f$ \bar{v} = 0 \f$ the cut of the second-order form, i.e., that of
  * \f$ M y = ( u + v , u - v , \sqrt{2} w ) \f$, mapped back by
  * \f$ M^\top \f$: if \f$ a' = ( a'_t , a'_x , a'_w ) \f$ is the cut of
  * \f$ M y \f$, \f$ a = ( a'_t + a'_x , a'_t - a'_x , \sqrt{2} a'_w )
  * \f$. The first row u is the one that moves, so a Block puts the
  * epigraph variable there. */

 static bool dual_cut( const ConeValue * y , ConeValue * a , Index k );

 /// the QuadFunction of the quadratic form of a selection cone
 /** As SOConeConstraint::quadratic_form(), with \f$ q( x ) = \sum_{i
  * \geq 3} s_i^2 x_i^2 - 2 s_1 s_2 x_1 x_2 \f$ (one off-diagonal term,
  * as the rows of a Block may have), so that \f$ y \in K \f$ is
  * \f$ q( x ) \leq 0 \f$ with \f$ s_1 x_1 , s_2 x_2 \geq 0 \f$, kept by
  * the Block in its bounds. For \f$ z y \geq p^2 \f$ the Variable are
  * \f$ ( z , y , p ) \f$ with \f$ s = ( 1/2 , 1 , 1 ) \f$; for
  * \f$ \theta r \geq c \f$, with a constant \f$ c \geq 0 \f$, they are
  * \f$ ( \theta , r ) \f$ with \f$ s = ( 1/2 , 1 ) \f$ and \p g_w =
  * \f$ ( \sqrt{c} ) \f$, the rhs being \f$ - c \f$. */

 static QuadFunction * quadratic_form( v_var_type && vars ,
                                       v_value_type && scale = {} ,
                                       v_value_type && g_w = {} ,
                                       FunctionValue * rhs = nullptr );

 [[nodiscard]] cone_kind get_cone_kind( void ) const override {
  return( eRotatedSOCone );
  }

 [[nodiscard]] std::string cone_name( void ) const override {
  return( "rotated second-order cone" );
  }

 [[nodiscard]] bool valid_dimension( Index k ) const override {
  return( valid( k ) );
  }

 protected:

 [[nodiscard]] ConeValue violation( const ConeValue * y ) const override {
  return( cone_viol( y , f_k ) );
  }

 bool cut( const ConeValue * y , ConeValue * a ) const override {
  return( dual_cut( y , a , f_k ) );
  }

 };  // end( class( RotatedSOConeConstraint ) )

/*--------------------------------------------------------------------------*/
/*------------------- CLASS ExponentialConeConstraint ----------------------*/
/*--------------------------------------------------------------------------*/
/// the exponential cone: t >= s exp( r / s ) , s > 0
/** \f$ K = \mathrm{cl} \{ ( t , s , r ) : t \geq s e^{r / s} , s > 0 \}
 * \f$, in the order of the primal exponential cone of MOSEK (a back-end
 * whose library uses another order permutes the rows); k = 3. The term
 * \f$ c e^{a^\top x + b} \leq t \f$ of a sum of exponentials is
 * \f$ ( t / c , 1 , a^\top x + b ) \in K \f$. */

class ExponentialConeConstraint : public VectorConeConstraint
{
 public:

 /// void constructor

 explicit ExponentialConeConstraint( Block * my_block = nullptr )
  : VectorConeConstraint( my_block ) {}

 /// constructor with F = I and g = 0

 ExponentialConeConstraint( Block * my_block , v_var_type && vars )
  : VectorConeConstraint( my_block , std::move( vars ) ) {
  check_dimension( f_k ,
                   "ExponentialConeConstraint::ExponentialConeConstraint" );
  }

 /// constructor taking the whole affine map

 ExponentialConeConstraint( Block * my_block , v_var_type && vars ,
                            v_term_type && terms , Index k ,
                            v_value_type && g = {} )
  : VectorConeConstraint( my_block , std::move( vars ) ,
                          std::move( terms ) , k , std::move( g ) ) {
  check_dimension( f_k ,
                   "ExponentialConeConstraint::ExponentialConeConstraint" );
  }

 /// k == 3

 static bool valid( Index k ) { return( k == 3 ); }

 /// the violation, written so as not to overflow
 /** For \f$ s > 0 \f$, with \f$ \rho = r / s \f$ and \f$ \lambda =
  * \log s + \rho \f$ (the logarithm of \f$ s e^\rho \f$): if \f$ \lambda
  * \leq 700 \f$, the epigraph gap \f$ \max( 0 , e^\lambda - t ) \f$ (\f$ s
  * e^\rho \f$ computed as \f$ e^\lambda \f$, since \f$ e^\rho \f$ alone may
  * overflow when s is small), which is continuous and goes to \f$ \max( 0 ,
  * - t ) \f$ as \f$ e^\rho \f$ underflows; if \f$ \lambda > 700 \f$ and \f$
  * t > 0 \f$, the violation of the equivalent \f$ r \leq s ( \log t - \log s
  * ) \f$, i.e., \f$ \max( 0 , r - s ( \log t - \log s ) ) \f$ (a difference
  * of logarithms, not \f$ \log( t / s ) \f$, which may over- or underflow);
  * if \f$ \lambda > 700 \f$ and \f$ t \leq 0 \f$, \f$ e^{700} - t \f$. For
  * \f$ s \leq 0 \f$ that of the closure, \f$ \max( 0 , - s ) + \max( 0 , - t
  * ) + \max( 0 , r ) \f$ with the last term only if \f$ s = 0 \f$, since the
  * closure at \f$ s = 0 \f$ is \f$ t \geq 0 \f$, \f$ r \leq 0 \f$. The
  * value is zero exactly on K, but its unit changes at \f$ \lambda = 700
  * \f$ (that of t below, that of r above), so a tolerance on rel_viol()
  * is not uniform across that threshold. */

 static ConeValue cone_viol( const ConeValue * y , Index k = 3 );

 /// the gradient cut of s e^{r / s}, scaled so as not to overflow
 /** With \f$ \bar{s} > 0 \f$ and \f$ \rho = \bar{r} / \bar{s} > 0 \f$,
  * \f$ a = ( e^{- \rho} , \rho - 1 , - 1 ) \f$, i.e., \f$ t \geq
  * \nabla \phi( \bar{s} , \bar{r} )^\top ( s , r ) \f$ divided by
  * \f$ e^\rho \f$, \f$ \phi( s , r ) = s e^{r / s} \f$ being homogeneous;
  * it is on the boundary of \f$ K^* = \{ a : a_3 < 0 , a_1 \geq - a_3
  * e^{a_2 / a_3 - 1} \} \cup \{ a : a_1 , a_2 \geq 0 , a_3 = 0 \} \f$.
  * For \f$ \rho \f$ above about 745, \f$ e^{- \rho} \f$ underflows to 0
  * and \f$ ( 0 , \rho - 1 , - 1 ) \f$ is not in \f$ K^* \f$ (it would
  * cut feasible points off); as any \f$ a_1 \geq e^{- \rho} \f$ keeps
  * \f$ a \f$ in \f$ K^* \f$, \f$ a_1 = \max( e^{- \rho} , \epsilon_m )
  * \f$, with \f$ \epsilon_m \f$ the smallest normal double. The cut is
  * then valid, but it may no longer be violated (\f$ \epsilon_m \bar{t}
  * \geq \bar{s} \f$): separate() then returns false, and the point stays
  * infeasible for cone_viol(). With \f$ \rho \leq 0 \f$ the same direction is
  * scaled by \f$ e^\rho \f$, \f$ a = ( 1 , ( \rho - 1 ) e^\rho , -
  * e^\rho ) \f$, still on the boundary of \f$ K^* \f$ (\f$ a_1 = - a_3
  * e^{a_2 / a_3 - 1} = 1 \f$), so that nothing overflows for \f$ \rho
  * \f$ below about -709 (where \f$ e^{- \rho} \f$ would be infinite and
  * \f$ a^\top \bar{y} \f$ NaN at \f$ \bar{t} = 0 \f$); when
  * \f$ e^\rho \f$ is below the smallest normal double (subnormal values
  * would lose the relative precision that keeps \p a in \f$ K^* \f$),
  * \f$ a = ( 1 , 0 , 0 ) \f$, the valid cut \f$ t \geq 0 \f$ (the second
  * entry is set to 0, not computed as \f$ ( \rho - 1 ) \cdot 0 \f$, which
  * is NaN for an infinite \f$ \rho \f$), which is also the cut when
  * \f$ \bar{r} / \bar{s} \f$ overflows to \f$ - \infty \f$. With
  * \f$ \bar{s} < 0 \f$ it is \f$ s \geq 0 \f$, \f$ a = ( 0 , 1 , 0 ) \f$.
  * With \f$ \bar{s} = 0 \f$, or \f$ \bar{r} / \bar{s} \f$ overflowing to
  * \f$ + \infty \f$, the cut is that of the closure: with \f$ \bar{t} < 0
  * \f$ it is \f$ t \geq 0 \f$; with \f$ \bar{t} \geq 0 \f$ and
  * \f$ \bar{r} > 0 \f$, \f$ a = ( e^{- \beta - 1} , \beta , - 1 ) \f$ with
  * \f$ \beta = \max( 0 , \log \bar{t} - \log \bar{r} ) \f$, on the
  * boundary of \f$ K^* \f$, which gives \f$ a^\top \bar{y} \leq \bar{r}
  * ( 1 / e - 1 ) + \beta \bar{s} < 0 \f$ (\f$ \bar{s} \f$ being 0, or
  * negligible as \f$ \bar{r} / \bar{s} \f$ overflows) and the cut
  * \f$ r \leq \beta s + e^{- \beta - 1} t \f$; \f$ e^{- \beta - 1} \f$
  * is computed as \f$ \bar{r} / ( e \bar{t} ) \f$ when \f$ \beta > 0
  * \f$, with the same clamp. */

 static bool dual_cut( const ConeValue * y , ConeValue * a , Index k = 3 );

 [[nodiscard]] cone_kind get_cone_kind( void ) const override {
  return( eExpCone );
  }

 [[nodiscard]] std::string cone_name( void ) const override {
  return( "exponential cone" );
  }

 [[nodiscard]] bool valid_dimension( Index k ) const override {
  return( valid( k ) );
  }

 protected:

 [[nodiscard]] ConeValue violation( const ConeValue * y ) const override {
  return( cone_viol( y ) );
  }

 bool cut( const ConeValue * y , ConeValue * a ) const override {
  return( dual_cut( y , a ) );
  }

 };  // end( class( ExponentialConeConstraint ) )

/*--------------------------------------------------------------------------*/
/*---------------------- CLASS PowerConeConstraint -------------------------*/
/*--------------------------------------------------------------------------*/
/// the power cone: x1^alpha x2^( 1 - alpha ) >= || w ||_2 , x1 , x2 >= 0
/** \f$ K_\alpha = \{ ( x_1 , x_2 , w ) : x_1^\alpha x_2^{1 - \alpha} \geq
 * \| w \|_2 , x_1 , x_2 \geq 0 \} \f$ with \f$ 0 < \alpha < 1 \f$, the
 * primal power cone of MOSEK with two "left" rows; valid for
 * \f$ k \geq 3 \f$. The p-norm \f$ \| z \|_p \leq t \f$ is n of them,
 * \f$ ( r_i , t , z_i ) \in K_{1/p} \f$, plus \f$ \sum_i r_i = t \f$, with
 * the auxiliary \f$ r_i \f$ given by the Block. */

class PowerConeConstraint : public VectorConeConstraint
{
 public:

 /// void constructor, alpha = 1/2

 explicit PowerConeConstraint( Block * my_block = nullptr )
  : VectorConeConstraint( my_block ) , f_alpha( 0.5 ) {}

 /// constructor with F = I and g = 0

 PowerConeConstraint( Block * my_block , v_var_type && vars ,
                      ConeValue alpha )
  : VectorConeConstraint( my_block , std::move( vars ) ) , f_alpha( alpha ) {
  check_dimension( f_k , "PowerConeConstraint::PowerConeConstraint" );
  check_alpha( alpha , "PowerConeConstraint::PowerConeConstraint" );
  }

 /// constructor taking the whole affine map

 PowerConeConstraint( Block * my_block , v_var_type && vars ,
                      v_term_type && terms , Index k , v_value_type && g ,
                      ConeValue alpha )
  : VectorConeConstraint( my_block , std::move( vars ) ,
                          std::move( terms ) , k , std::move( g ) ) ,
    f_alpha( alpha ) {
  check_dimension( f_k , "PowerConeConstraint::PowerConeConstraint" );
  check_alpha( alpha , "PowerConeConstraint::PowerConeConstraint" );
  }

 /// changes alpha, issuing a ConeConstraintMod of type eChgPar
 /** Throws std::invalid_argument, changing nothing, if \p alpha is not in
  * ( 0 , 1 ). */

 void set_alpha( ConeValue alpha , ModParam issueMod = eModBlck );

 /// the exponent alpha

 [[nodiscard]] ConeValue get_alpha( void ) const { return( f_alpha ); }

 /// k >= 3

 static bool valid( Index k ) { return( k >= 3 ); }

 /// max( 0 , || w ||_2 - x1^alpha x2^( 1 - alpha ) , - x1 , - x2 )
 /** -x1 and -x2 are taken first: if either is positive the point is out
  * of K and the power is not computed (\f$ x_1^\alpha \f$ of a negative
  * \f$ x_1 \f$ is NaN, and max() with a NaN depends on the order of the
  * arguments): if \f$ x_1 < 0 \f$ or \f$ x_2 < 0 \f$ the violation is
  * \f$ \max( - x_1 , - x_2 , \| w \| ) \f$, the power being taken as
  * 0. */

 static ConeValue cone_viol( const ConeValue * y , Index k ,
                             ConeValue alpha );

 /// the gradient cut of the concave x1^alpha x2^( 1 - alpha )
 /** With \f$ \sigma = \bar{w} / \| \bar{w} \| \f$ and \f$ \bar{x}_1 ,
  * \bar{x}_2 > 0 \f$, \f$ a = ( \alpha \bar{g} / \bar{x}_1 , ( 1 - \alpha )
  * \bar{g} / \bar{x}_2 , - \sigma ) \f$, \f$ \bar{g} = \bar{x}_1^\alpha
  * \bar{x}_2^{1 - \alpha} \f$, on the boundary of \f$ K_\alpha^* = \{ a :
  * ( a_1 / \alpha )^\alpha ( a_2 / ( 1 - \alpha ) )^{1 - \alpha} \geq \|
  * a_w \| , a_1 , a_2 \geq 0 \} \f$; \f$ a_1 = \alpha ( \bar{x}_2 /
  * \bar{x}_1 )^{1 - \alpha} \f$ and \f$ a_2 \f$ are computed in
  * logarithms and \f$ a \f$ normalized, as every cut [see cut()], since
  * they overflow for extreme ratios. With \f$ \bar{x}_1 < 0 \f$ (or
  * \f$ \bar{x}_2 < 0 \f$) it is \f$ x_1 \geq 0 \f$ (\f$ x_2 \geq 0
  * \f$). With \f$ \bar{x}_1 = 0 \f$, \f$ \bar{x}_2 \geq 0 \f$ and
  * \f$ \bar{w} \neq 0 \f$ (the start of a p-norm, \f$ r_i = 0 \f$) it is
  * \f$ a = ( \alpha \tau^{- ( 1 - \alpha ) / \alpha} , ( 1 - \alpha ) \tau
  * , - \sigma ) \f$, in \f$ K_\alpha^* \f$
  * for any \f$ \tau > 0 \f$, with \f$ \tau = \| \bar{w} \| / ( 2 ( 1 -
  * \alpha ) \bar{x}_2 ) \f$ (\f$ \tau = 1 \f$ if \f$ \bar{x}_2 = 0 \f$), so
  * that \f$ a^\top \bar{y} = - \| \bar{w} \| / 2 \f$ (or \f$ - \| \bar{w}
  * \| \f$); symmetrically for \f$ \bar{x}_2 = 0 < \bar{x}_1 \f$. For
  * small \f$ \alpha \f$ (a p-norm with large p) and small \f$ \tau \f$
  * the first entry, and for tiny \f$ \bar{x}_2 \f$ the second, would
  * overflow: both are computed in logarithms, \f$ \log a_1 = \log
  * \alpha - \frac{1 - \alpha}{\alpha} \log \tau \f$, and \f$ a \f$ is
  * normalized [see cut()], the third entry possibly underflowing to 0;
  * the cut stays valid, and separate() checks that it is violated. */

 static bool dual_cut( const ConeValue * y , ConeValue * a , Index k ,
                       ConeValue alpha );

 [[nodiscard]] cone_kind get_cone_kind( void ) const override {
  return( ePowerCone );
  }

 [[nodiscard]] std::string cone_name( void ) const override {
  return( "power cone" );
  }

 [[nodiscard]] bool valid_dimension( Index k ) const override {
  return( valid( k ) );
  }

 protected:

 /// throws std::invalid_argument if \p alpha is not in ( 0 , 1 )

 static void check_alpha( ConeValue alpha , const std::string & where ) {
  if( ! ( ( alpha > 0 ) && ( alpha < 1 ) ) )
   throw( std::invalid_argument( where + ": alpha " +
                                 std::to_string( alpha ) +
                                 " is not in ( 0 , 1 )" ) );
  }

 [[nodiscard]] ConeValue violation( const ConeValue * y ) const override {
  return( cone_viol( y , f_k , f_alpha ) );
  }

 bool cut( const ConeValue * y , ConeValue * a ) const override {
  return( dual_cut( y , a , f_k , f_alpha ) );
  }

 ConeValue f_alpha;  ///< the exponent alpha

 };  // end( class( PowerConeConstraint ) )

/*--------------------------------------------------------------------------*/
/*----------------------- CLASS ConeConstraintMod --------------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe modifications specific to a ConeConstraint
/** Derived class from ConstraintMod to describe the changes of the data of
 * a ConeConstraint: the whole affine map, some rows of F, some entries of
 * g, or the parameter of the cone. Relaxing and enforcing a ConeConstraint
 * issue the ConstraintMod of the base class, which a Solver must recognize
 * as concerning a ConeConstraint as well.
 *
 * As FRowConstraintMod, it does not carry the new data, and the contract
 * is that
 *
 *     A Solver READS THE DATA OUT OF THE ConeConstraint AFTER IT HAS
 *     PROCESSED THE WHOLE QUEUE OF Modification, NOT WHILE PROCESSING
 *     THIS ONE
 *
 * since while the queue is processed the ConeConstraint may already refer
 * to a Variable whose BlockModAdd comes later in it. At the end of the
 * queue the ConeConstraint only refers to Variable that exist for the
 * Solver, and a cone removed in the meantime has had its BlockModRmv
 * processed. A Solver that keeps pointers to cones to read at the end of
 * the queue (changed ones, and the new ones of a BlockModAdd) must
 * therefore (i) record the cones of each BlockModRmv as removed, so that
 * it skips them, and (ii) hold the BlockModRmv itself until the
 * end-of-queue reading: the BlockModRmv owns the removed cones,
 * so while it is held they are alive and their addresses cannot be
 * reused, while once it is released the pointers dangle.
 * The Modification that owns the removed cones may be a sub-Modification
 * of a GroupModification, and a Solver gets raw pointers to it while
 * processing: what it holds is the entry of its queue that contains it
 * (the BlockModRmv or the GroupModification around it), which owns its
 * sub-Modification. Before releasing it, the Solver erases the removed
 * cones from every structure keyed by their address (e.g., a dictionary
 * from cone to index), since a new cone may later get the same address
 * [see the comments to BlockModRmv]. A Solver that loads its problem
 * again while processing the queue (for any reason) clears what it holds
 * for the end-of-queue reading, which the new load has made useless, and
 * drops the rest of the queue, which the new load reads from the Block.
 *
 * A Solver that executes a GroupModification as one operation (e.g., a
 * VariableGroupMod as a column operation) must still process every
 * BlockModAdd and BlockModRmv of a ConeConstraint in it, or process such
 * a group one Modification at a time.
 *
 * A relax(), an enforce() or a ConeConstraintMod of a cone added in the
 * same queue may come before the Solver has any index for it: a Solver
 * reading at the end of the queue takes the relaxed state from
 * is_relaxed() then, not from the Modification.
 *
 * The order of the Modification of one cone (its BlockModAdd first, its
 * BlockModRmv last) holds only if they are all issued in the SAME
 * CHANNEL, OR ALL OUTSIDE CHANNELS: a Modification sent to an open
 * channel reaches the Solver only when the channel closes, after the ones
 * issued meanwhile outside it [see Block::add_Modification()]. This is a
 * precondition on the Block. Within one processing of its queue, a Solver
 * still tolerates a removal or a change of a cone that comes before its
 * BlockModAdd (it records the cone as removed or changed, and at the end
 * skips a removed cone and a changed one that has no index and was not
 * added).
 *
 * This needs every change to have its Modification in the queue when the
 * Solver processes it, i.e., NO CHANNEL OPEN over the Block of the
 * ConeConstraint at that time: the Modification of an open channel are
 * still in the GroupModification [see Observer::open_channel()], and an
 * owner of the Block may compute() in the same thread. A Solver that,
 * rewriting a cone, finds a Variable with no column throws
 * std::logic_error rather than writing an index that is not there.
 *
 * A Solver taking ConeConstraint has in its concerned_by() eModCnsSide,
 * eModCnsCoef, eModVarSet and eModCnsSet [see Solver::concerned_by()],
 * since Block::add_Modification() filters by it. A Variable of a cone
 * removed by Block::remove_dynamic_variables() with issueindMod = eNoMod
 * leaves the cone with no ConeConstraintModVars: the Solver takes its
 * column away from the cone on the BlockModRmv of the ColVariable alone.
 *
 * It carries the rows that changed, as a Subset or as a Range (rows()
 * empty means range()), so that a Solver changing them in place (e.g., by
 * affine expressions) need not rewrite the others. */

class ConeConstraintMod : public ConstraintMod
{
 public:

 using Subset = ThinVarDepInterface::Subset;    ///< a set of indices

 using c_Subset = ThinVarDepInterface::c_Subset;  ///< a const Subset

 /// public enum "extending" cons_mod_type for a ConeConstraint
 enum ConeC_mod_type {
  eChgMap = eConstModLastParam ,  ///< F, g and the Variable all changed
  eChgRows ,                      ///< the rows of F in rows() changed
  eChgConst ,                     ///< the entries of g in rows() changed
  eChgPar ,                       ///< the parameter of the cone changed
  eAddVars ,                      ///< Variable added [see ModVars]
  eRmvVars ,                      ///< Variable removed [see ModVars]
  eConeConstModLastParam          ///< first value for derived classes
  };

 using Index = ThinVarDepInterface::Index;  ///< an index

 using Range = ThinVarDepInterface::Range;  ///< a range of indices

 /// constructor: takes the ConeConstraint, the type and a Subset of rows
 /** With the next constructor, a call with {} as third argument is
  * ambiguous: pass Subset() or a Range explicitly. */

 ConeConstraintMod( ConeConstraint * cnst , int mod , Subset && rows ,
                    bool cB = true )
  : ConstraintMod( cnst , mod , cB ) , v_rows( std::move( rows ) ) ,
    f_range( 0 , 0 ) {
  set_changes( changes_of( mod ) );
  }

 /// constructor: takes the ConeConstraint, the type and a Range of rows

 ConeConstraintMod( ConeConstraint * cnst , int mod ,
                    Range range = ThinVarDepInterface::INFRange ,
                    bool cB = true )
  : ConstraintMod( cnst , mod , cB ) , f_range( range ) {
  set_changes( changes_of( mod ) );
  }

 ~ConeConstraintMod() override = default;  ///< destructor: does nothing

 /// what a ConeConstraintMod of type \p mod changes [see changes()]
 /** A change of g is one of the sides, as the change of the lhs / rhs of a
  * RowConstraint, so that a dual solution stays valid
  * [see Modification::changes_only_sides()]; a change of the whole map
  * (eChgMap) changes g too, hence both sides and coefficients; adding and
  * removing Variable is a change of the set of Variable (eModVarSet, as a
  * FunctionModVars declares, which is also what the ConeConstraint asks
  * its Block before issuing it), with no effect on the region when the
  * added Variable get a zero column; any other change is one of the
  * coefficients; all may make the region shrink or grow but eAddVars;
  * relaxing and enforcing are as for any Constraint. */

 static constexpr ModConcern changes_of( int mod ) {
  if( mod == eChgConst )
   return( eModCnsSide | eRegnShrink | eRegnGrow );
  if( mod == eChgMap )
   return( eModCnsSide | eModCnsCoef | eRegnShrink | eRegnGrow );
  if( mod == eAddVars )
   return( eModVarSet );
  if( mod == eRmvVars )
   return( eModVarSet | eRegnShrink | eRegnGrow );
  if( mod >= eConstModLastParam )
   return( eModCnsCoef | eRegnShrink | eRegnGrow );
  return( ConstraintMod::changes_of( mod ) );
  }

 /// the changed ConeConstraint

 [[nodiscard]] ConeConstraint * cone( void ) const {
  return( static_cast< ConeConstraint * >( f_constraint ) );
  }

 /// the rows that changed, empty meaning those in range()

 [[nodiscard]] c_Subset & rows( void ) const { return( v_rows ); }

 /// the Range of the rows that changed, if rows() is empty

 [[nodiscard]] Range range( void ) const { return( f_range ); }

 protected:

 void print( std::ostream & output ) const override {
  output << "ConeConstraintMod[" << ( concerns_Block() ? "t" : "f" )
         << "]: type " << f_type << " on ConeConstraint ["
         << f_constraint << "], ";
  if( v_rows.empty() )
   output << "rows [" << f_range.first << ", " << f_range.second << ")";
  else
   output << v_rows.size() << " rows";
  output << std::endl;
  }

 Subset v_rows;  ///< the rows that changed, empty meaning f_range

 Range f_range;  ///< the Range of the rows that changed

 };  // end( class( ConeConstraintMod ) )

/*--------------------------------------------------------------------------*/
/*--------------------- CLASS ConeConstraintModVars ------------------------*/
/*--------------------------------------------------------------------------*/
/// Variable added to or removed from a ConeConstraint
/** The base of the three classes that tell which Variable were added
 * (ConeConstraintModVarsAddd, of type eAddVars, the new Variable being
 * at the end) or removed (ConeConstraintModVarsRngd for a Range of the
 * former indices, the common case, and ConeConstraintModVarsSbst for a
 * Subset, both of type eRmvVars), as FunctionModVarsAddd / Rngd / Sbst
 * do for a Function. It carries the Variable, a removed one being
 * possibly "undead" [see ThinVarDepInterface::remove_variable()]. The
 * ConeConstraint asks its Block whether to issue it with
 * Modification::eModVarSet, as FRowConstraint does with
 * Function::eModFVars. */

class ConeConstraintModVars : public ConeConstraintMod
{
 public:

 /// constructor: the ConeConstraint, the type and the Variable

 ConeConstraintModVars( ConeConstraint * cnst , int mod ,
                        Vec_p_Var && vars , bool cB = true )
  : ConeConstraintMod( cnst , mod , Range( 0 , 0 ) , cB ) ,
    v_vars( std::move( vars ) ) {}

 ~ConeConstraintModVars() override = default;  ///< does nothing

 /// the Variable added or removed

 [[nodiscard]] c_Vec_p_Var & vars( void ) const { return( v_vars ); }

 protected:

 void print( std::ostream & output ) const override {
  output << "ConeConstraintModVars[" << ( concerns_Block() ? "t" : "f" )
         << "]: " << ( f_type == eAddVars ? "adding " : "removing " )
         << v_vars.size() << " Variable of ConeConstraint ["
         << f_constraint << "]" << std::endl;
  }

 Vec_p_Var v_vars;  ///< the Variable added or removed

 };  // end( class( ConeConstraintModVars ) )

/*--------------------------------------------------------------------------*/
/*-------------------- CLASS ConeConstraintModVarsAddd ---------------------*/
/*--------------------------------------------------------------------------*/
/// Variable added at the end of the active ones of a ConeConstraint

class ConeConstraintModVarsAddd : public ConeConstraintModVars
{
 public:

 /// constructor: the ConeConstraint, the new Variable and their first index

 ConeConstraintModVarsAddd( ConeConstraint * cnst , Vec_p_Var && vars ,
                            Index first , bool cB = true )
  : ConeConstraintModVars( cnst , eAddVars , std::move( vars ) , cB ) ,
    f_first( first ) {}

 ~ConeConstraintModVarsAddd() override = default;  ///< does nothing

 /// the index among the active Variable of the first added one

 [[nodiscard]] Index first( void ) const { return( f_first ); }

 protected:

 Index f_first;  ///< the index of the first added Variable

 };  // end( class( ConeConstraintModVarsAddd ) )

/*--------------------------------------------------------------------------*/
/*-------------------- CLASS ConeConstraintModVarsRngd ---------------------*/
/*--------------------------------------------------------------------------*/
/// a Range of Variable removed from the active ones of a ConeConstraint

class ConeConstraintModVarsRngd : public ConeConstraintModVars
{
 public:

 /// constructor: the ConeConstraint, the Variable and their former Range

 ConeConstraintModVarsRngd( ConeConstraint * cnst , Vec_p_Var && vars ,
                            Range removed , bool cB = true )
  : ConeConstraintModVars( cnst , eRmvVars , std::move( vars ) , cB ) ,
    f_removed( removed ) {}

 ~ConeConstraintModVarsRngd() override = default;  ///< does nothing

 /// the former Range of the removed Variable among the active ones

 [[nodiscard]] Range removed( void ) const { return( f_removed ); }

 protected:

 Range f_removed;  ///< the former Range of the removed Variable

 };  // end( class( ConeConstraintModVarsRngd ) )

/*--------------------------------------------------------------------------*/
/*-------------------- CLASS ConeConstraintModVarsSbst ---------------------*/
/*--------------------------------------------------------------------------*/
/// a Subset of Variable removed from the active ones of a ConeConstraint

class ConeConstraintModVarsSbst : public ConeConstraintModVars
{
 public:

 /// constructor: the ConeConstraint, the Variable and their former indices

 ConeConstraintModVarsSbst( ConeConstraint * cnst , Vec_p_Var && vars ,
                            Subset && removed , bool cB = true )
  : ConeConstraintModVars( cnst , eRmvVars , std::move( vars ) , cB ) ,
    v_removed( std::move( removed ) ) {}

 ~ConeConstraintModVarsSbst() override = default;  ///< does nothing

 /// the former indices of the removed Variable, in increasing order

 [[nodiscard]] c_Subset & removed( void ) const { return( v_removed ); }

 protected:

 Subset v_removed;  ///< the former indices of the removed Variable

 };  // end( class( ConeConstraintModVarsSbst ) )

/** @} end( group( ConeConstraint_CLASSES ) ) ------------------------------*/
/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* ConeConstraint.h included */

/*--------------------------------------------------------------------------*/
/*---------------------- End File ConeConstraint.h -------------------------*/
/*--------------------------------------------------------------------------*/
