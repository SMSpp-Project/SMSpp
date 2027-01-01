/*--------------------------------------------------------------------------*/
/*-------------------------- File ColVariable.h ----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the ColVariable class, derived from Variable, which is
 * intended as the base class for all the Variable that are single real
 * values, possibly restricted to some subset (e.g., the integers).
 *
 * \author Rafael Durbano Lobato \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Kostas Tavlaridis-Gyparakis \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Rafael Durbano Lobato, Antonio Frangioni
 */
/*--------------------------------------------------------------------------*/
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __ColVariable
 #define __ColVariable
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

#include <boost/multi_array.hpp>

#include "SMSTypedefs.h"
#include "Variable.h"

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/

///< namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it {

 class Objective;  // forward definition of Objective

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup ColVariable_CLASSES Classes in ColVariable.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*-------------------------- CLASS ColVariable -----------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// a Variable that holds a single real value, possibly restricted to a subset
/** The ColVariable class, derived from Variable, is intended as the simple
 * version of "Variable whose value is a single real, possibly restricted to
 * some "interesting" subset (e.g., the integers)". In a Linear Program, this
 * would correspond to a column in the coefficient matrix, whence the name.
 *
 * This class extends Variable to support the following further facts:
 *
 *  - A ColVariable has a value, which is a real number. More specifically, a
 *    type "VarValue" is defined, which is bound by default to doubles, to
 *    hold the type of the variable. Changing this type here is possible, but
 *    this changes it to the whole of SMS++ that uses ColVariable; if
 *    real-valued :Variable with different precisions than double are
 *    required, one should rather re-define a specific similar class to this.
 *
 *  - Other than being fixed, a ColVariable can be restricted to live into
 *    some "interesting subsets of the reals". This is mainly used to impose
 *    integrality restrictions: each subset has both an "integral" and a
 *    "continuous" variant. However, also sign constraints and "unitary"
 *    constraints (the absolute value of the value of the ColVariable must
 *    be not larger than 1) can be imposed, yielding 13 different subsets
 *    (formally 16, but 4 only allow the value 0) which comprise many of
 *    the bound/sign/integrality constraints found in practical models, most
 *    notably that of binary values (the value being either 0 or 1).
 *
 *  - A trivial implementation of the set of "active stuff" for this
 *    ColVariable as an ordered set of pointers to ThinVarDepInterface.
 *
 * Important note: the "type" of the ColVariable is in fact a constraint on
 * its possible values; as such, it being a part of the ColVariable, rather
 * being specified by something that derives from Constraint, is a bit on the
 * slippery side. In particular, several (but not all) types imply finite
 * upper and/or lower bounds on the value. In some cases, such as in Linear
 * (Convex) Programs, these bounds may be active at an optimal solution and
 * have non-zero dual variables (often called the "reduced cost" of the
 * variable). The ColVariable stores this information in the same field as
 * its value, which is possible because a nonzero optimal reduced cost
 * implies that the value is on the corresponding bound: see
 * set_reduced_cost() and get_reduced_cost() for the encoding, which is
 * invisible to whoever only uses set_value() and get_value(). The price is
 * that the value of a ColVariable with (some) finite bounds implied by its
 * type is always within them [see set_value()], and that only reduced
 * costs satisfying the complementary slackness with the value can be
 * stored. The reduced cost can also be reconstructed out of the rest of the
 * dual solution, which reduced_cost() does, and write_reduced_cost() and
 * read_reduced_cost() write and read it wherever it is, in a
 * OneVarConstraint or in the ColVariable. Also, very many variables in
 * practical models only have these very special (bound) constraints
 * imposed on them, which means that it is possible to save a significant
 * amount of memory by not having to implement them through an explicit
 * :Constraint object. */

class ColVariable : public Variable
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

 /// Definition of the possible type of ColVariable
 /** The enum col_var_type defines all possible "types" that the ColVariable
  * can have, i.e., which subset of the reals (possibly, the whole set) its
  * value is restricted to belong to. There are 16 possible types of
  * ColVariable, according to all possible combinations of 4 independent
  * conditions:
  *
  * - the ColVariable must be integer-valued;
  *
  * - the ColVariable must be non-negative;
  *
  * - the ColVariable must be non-positive;
  *
  * - the maximum absolute value ColVariable must be 1.
  *
  * These give the possibility to specify many "interesting subsets of the
  * reals", such as binary variables (those that can only attain either value
  * 0 or value 1). Very many variables in practical models fit in one of
  * these cases. To allow all possible combinations, some "weird"
  * cases are also comprised, but likely the "type" of the ColVariable is
  * read/manipulated with the methods allowing to check/set the individual
  * properties rather than looking at these enums, so it does not matter
  * much. */

 enum col_var_type {
  kContinuous  =  0 ,  ///< any real value
  kInteger     =  1 ,  ///< any integer value
  kNonNegative =  2 ,  ///< any non-negative real value
  kNatural     =  3 ,  ///< any non-negative integer (natural)
  kNonPositive =  4 ,  ///< any non-positive real value
  kNegative    =  5 ,  ///< any non-positive integer value
  kZeroReal    =  6 ,  ///< any real value provided it is 0
  kZeroInteger =  7 ,  ///< any integer value provided it is 0
  kUnitary     =  8 ,  ///< any real value between -1 and 1
  kTernary     =  9 ,  ///< either -1, or 0, or 1
  kPosUnitary  = 10 ,  ///< any real value between 0 and 1
  kBinary      = 11 ,  ///< either 0 or 1
  kNegUnitary  = 12 ,  ///< any real value between -1 and 0
  kNegBinary   = 13 ,  ///< either -1 or 0
  kZeroRealU   = 14 ,  ///< any real value between -1 and 1 provided it is 0
  kZeroIntU    = 15 ,  ///< any int value between -1 and 1 provided it is 0
  ColVarLastType       ///< first allowed parameter value for derived classes
                       /**< Convenience value for easily allowing derived
			* classes to extend the set of types of real subsets.
			*/
  };

/*--------------------------------------------------------------------------*/

 typedef double VarValue;            ///< type of the value of the ColVariable

 typedef const VarValue c_VarValue;  ///< a const VarValue

/** @} ---------------------------------------------------------------------*/
/*---------------------------- CONSTRUCTOR ---------------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructor and destructor
 *  @{ */

 /// constructor of ColVariable, taking the Block and the type
 /** Constructor of ColVariable. It takes the pointer to the Block to which
  * the ColVariable belongs and the "type" of the ColVariable. Everything
  * has a default (nullptr and kContinuous, respectively), so that this can
  * be used as the void constructor. Note that while the enum col_var_type is
  * provided to encode the possible "types" of the ColVariable, the
  * parameter of the constructor is a generic var_type to allow
  * further derived classes to further "extend" the set of possible types.
  *
  * The constructor sets the value of the ColVariable to its default. */

 explicit ColVariable( Block * my_block = nullptr ,
                       var_type type = kContinuous )
  : Variable( my_block ) {
  f_state &= var_type( 1 );
  f_state |= type * 2;
  f_value = 0;
  }

/*--------------------------------------------------------------------------*/
 /// copy constructor: the vector of active stuff will be empty

 ColVariable( const ColVariable & v ) : Variable( v ) {
  f_value = v.f_value;
  }

/*------------------------------ DESTRUCTOR --------------------------------*/
 /// destructor, virtual and empty
 /** Destructor of ColVariable. According to the guidelines set for the
  * destructor of any :Variable, it does *not* check the list of "stuff" this
  * ColVariable, but just destroys it (and the list with it).
  *
  * This would, of course, leave any "stuff" in which the Variable is active in
  * an inconsistent state, so care has to be exercised to ensure this does not
  * happen by, if necessary, scan the list and do the removal *before*
  * destroying the Variable. However, this also ties in with the
  * ThinVarDepInterface::clear() [see ThinVarDepInterface.h] method in that
  * the combination of that method and this assumption on the destructor of
  * Variable allows Variable and "stuff" (Constraint, Objective, Function)
  * to be destroyed without having to pointlessly update the data structures
  * linking them just before destruction. */

 ~ColVariable() override = default;

/** @} ---------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Other initializations
 *  @{ */

 /// set the value of the Variable (typically done by a Solver)
 /** Method to set the value of the Variable. Typically, a Solver [see
  * Solver.h] attached to the Block to which this ColVariable belongs will do
  * it. For more ease of mind, this method is virtual.
  *
  * Note that this is *not* a Modification-spewing method, and therefore it
  * does *not* have all the standard Modification-governing parameters.
  * Changing the value of [Col]Variable is arguably not a change in the data
  * of the problem, although it could be a change of the data for a sub-Block
  * that does not directly own the Variable but for which the Variable is
  * active in some Constraint / Objective. Yet this occurrence is not
  * reported by a Modification, and other mechanisms must be put in place to
  * (avoid) deal(ing) with it; see the discussion in ThinComputeInterface.
  *
  * The value is projected on the bounds implied by the type [see get_lb()
  * and get_ub()], i.e., the value actually set is
  * \f$ \min\{ u , \max\{ l , v \} \} \f$ for the given \f$ v \f$ (a NaN is
  * kept as it is), since the field that holds the value also holds the
  * reduced cost [see set_reduced_cost()], and a value outside the bounds
  * would be read as a reduced cost. Hence, a value that violates the
  * bounds by the rounding errors of a Solver is made exactly feasible, but
  * also one that violates them by a mistake is, and is_feasible() cannot
  * see it. Also, the reduced cost stored in the ColVariable, if any, is
  * cancelled: a Solver writing both the primal and the dual solution writes
  * the primal one first.
  *
  * A fixed ColVariable [see is_fixed()] keeps the value it has been fixed
  * at: a new value equal to it up to a relative 1e-6 (as MILP solvers do)
  * leaves it as it is (but cancels the reduced cost), while a different one
  * throws std::domain_error. To give a fixed ColVariable another value, one
  * unfixes it, sets the value and fixes it again. */

 virtual void set_value( VarValue new_value = 0 ) {
  const VarValue x = get_value();
  if( is_fixed() ) {
   if( std::abs( new_value - x ) >
       1e-6 * std::max( VarValue( 1 ) , std::abs( x ) ) )
    throw( std::domain_error( "ColVariable::set_value: " +
			     std::to_string( new_value ) + " on a Variable "
			     "fixed at " + std::to_string( x ) ) );
   f_value = x;
   return;
   }
  f_value = project( new_value );
  }

/*--------------------------------------------------------------------------*/
 /// set the reduced cost of the ColVariable (typically done by a Solver)
 /** Method to set the reduced cost \p d of the ColVariable w.r.t. the
  * bounds \f$ l \leq x \leq u \f$ implied by its type [see get_lb() and
  * get_ub()], with the convention of reduced_cost(): \p d is the derivative
  * of the Lagrangian function w.r.t. x, so that at an optimal primal-dual
  * pair of a minimization \p d > 0 means that x = l and \p d < 0 that
  * x = u, the opposite for a maximization, and - \p d is the dual value
  * that a OneVarConstraint holding those bounds would have. Since the
  * ColVariable does not know the sense of the Objective, \p is_min tells
  * it; let \f$ \sigma = 1 \f$ if \p is_min and \f$ \sigma = -1 \f$
  * otherwise.
  *
  * The reduced cost is stored in the same field f_value as the value,
  * which is possible because only optimal reduced costs are stored, i.e.,
  * those that satisfy the complementary slackness with the value. With
  * \f$ s = \sigma d \f$, the field is set to \f$ l - s \f$ if
  * \f$ s > 0 \f$ and to \f$ u - s \f$ if \f$ s < 0 \f$, i.e., outside of
  * \f$ [ l , u ] \f$ exactly by \f$ | d | \f$; get_value() [which see]
  * gives the bound, and get_reduced_cost() gives back \p d. Thus, the
  * value of the ColVariable is moved on the bound that the sign of \p d
  * indicates, which in any optimal primal solution is the value of x
  * (hence, the value and the reduced cost can be set in any order, but
  * set_value() cancels the reduced cost). With \p d == 0 the reduced cost
  * is cancelled and the value is left as it is. An infinite \p d is
  * stored (the field is then infinite), as is a very small one, up to the
  * rounding error of \f$ l - s \f$ or \f$ u - s \f$, which is absolute and
  * about 1e-16 for the bounds -1, 0 and 1 of the types.
  *
  * Nothing is written, and false is returned, if \p d is NaN, if the bound
  * that the sign of \p d indicates is infinite (this includes every \p d
  * != 0 for a kContinuous or kInteger ColVariable), or if the ColVariable
  * is fixed [see is_fixed()] at a value different from that bound up to
  * the relative 1e-6 of set_value(), since the dual value of such a fixing
  * has no place to go (a fixed value that is equal up to 1e-6 becomes
  * exactly the bound); otherwise true is returned. Like set_value(), this
  * is *not* a Modification-spewing method. */

 virtual bool set_reduced_cost( double d , bool is_min = true ) {
  if( std::isnan( d ) )
   return( false );
  const VarValue x = get_value();
  if( d == 0 ) {
   f_value = x;
   return( true );
   }

  const double s = is_min ? d : - d;
  const VarValue b = s > 0 ? get_lb() : get_ub();
  if( std::isinf( b ) )
   return( false );
  if( is_fixed() && ( std::abs( b - x ) >
		      1e-6 * std::max( VarValue( 1 ) , std::abs( x ) ) ) )
   return( false );

  f_value = b - s;
  return( true );
  }

/*--------------------------------------------------------------------------*/
 /// sets the "type" of the ColVariable
 /** Sets the "type" of the ColVariable. This is encoded in the protected
  * field f_state that the base Variable class uses to store the "state",
  * i.e., whether the [Col]Variable is fixed, so this method takes
  * great care to not mess up with the LSB of the field where that information
  * is stored.
  *
  * If the type changes, the reduced cost [see set_reduced_cost()], which
  * is relative to the old bounds implied by the type, is cancelled and the
  * value is projected on the new ones [see set_value()]; so do
  * is_positive(), is_negative() and is_unitary(), while is_integer() does
  * not change the bounds and leaves both as they are.
  *
  * The parameter issueMod decides if and how the VariableMod is issued, as
  * described in Observer::make_par(). */

 virtual void set_type( var_type type , ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// method to set whether the ColVariable is integer-valued

 virtual void is_integer( bool yn , ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to set whether the ColVariable is non-negative

 virtual void is_positive( bool yn , ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to set whether the ColVariable is non-positive

 virtual void is_negative( bool yn , ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to set whether the max absolute value of the ColVariable is 1

 virtual void is_unitary( bool yn , ModParam issueMod = eModBlck );

/** @} ---------------------------------------------------------------------*/
/*------------ METHODS DESCRIBING THE BEHAVIOR OF A ColVariable ------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods describing the behavior of a ColVariable
 *  @{ */

 /// method to get the value of the ColVariable (a real, i.e., a VarValue)
 /** Returns the value \f$ \bar{x} \f$ of the ColVariable, decoded out of
  * the field \f$ f \f$ that also holds the reduced cost [see
  * set_reduced_cost()]: with \f$ l \f$ and \f$ u \f$ the bounds implied by
  * the type [see get_lb() and get_ub()], \f$ \bar{x} = l \f$ if
  * \f$ f < l \f$, \f$ \bar{x} = u \f$ if \f$ f > u \f$, and
  * \f$ \bar{x} = f \f$ otherwise (a NaN included). Hence, the value is
  * always within the bounds implied by the type. */

 [[nodiscard]] VarValue get_value( void ) const {
  if( ! has_type_bounds( f_state ) )
   return( f_value );
  if( const VarValue l = get_lb() ; f_value < l )
   return( l );
  if( const VarValue u = get_ub() ; f_value > u )
   return( u );
  return( f_value );
  }

/*--------------------------------------------------------------------------*/
 /// method to get the reduced cost of the ColVariable
 /** Returns the reduced cost of the ColVariable w.r.t. the bounds implied
  * by its type, as set by set_reduced_cost() [which see] with the same
  * \p is_min: \f$ \sigma ( \bar{x} - f ) \f$, where \f$ \bar{x} \f$ is
  * the value [see get_value()], \f$ f \f$ the field holding both and
  * \f$ \sigma \f$ is 1 if \p is_min and -1 otherwise. This is 0 if no
  * reduced cost has been set since the last set_value(), and always for a
  * kContinuous or kInteger ColVariable. */

 [[nodiscard]] double get_reduced_cost( bool is_min = true ) const {
  const double s = get_value() - f_value;
  if( ( s == 0 ) || std::isnan( s ) )  // a NaN value has no reduced cost
   return( 0 );
  return( is_min ? s : - s );
  }

/*--------------------------------------------------------------------------*/
 /// method to check the feasibility of a ColVariable
 /** The current value of a ColVariable may or may not be "compatible" with
  * the current "type" of the ColVariable; this method returns true if it is.
  * The eps parameter gives the maximum deviation from the "ideal" value;
  * that is, a non-negative ColVariable is feasible if its value is >= - eps,
  * and so on. Since the value is always within the bounds implied by the
  * type [see set_value() and get_value()], only the integrality can be
  * violated. */

 [[nodiscard]] bool is_feasible( VarValue eps = 0 ) const {
  const VarValue x = get_value();
  if( is_integer() && ( std::abs( std::round( x ) - x ) > eps ) )
   return( false );

  if( is_positive() && ( x < -eps ) )
   return( false );

  if( is_negative() && ( x > eps ) )
   return( false );

  if( is_unitary() && ( std::abs( x ) - 1 > eps ) )
   return( false );

  return( true );
  }

/*--------------------------------------------------------------------------*/
/// verifies whether the given K-D boost::multi_array of ColVariable is
/// feasible
/** This function returns true if and only if each ColVariable in the given
 * K-D boost::multi_array is feasible with respect to the given tolerance (see
 * ColVariable::is_feasible()).
 *
 * @return This function returns true if and only if each of the given
 *         ColVariable is feasible considering the given tolerance. */

 template< typename T , std::size_t K >
 static std::enable_if_t< std::is_base_of_v< ColVariable , T > , bool >
 is_feasible( const boost::multi_array< T , K > & variables ,
              double tolerance = 1e-10 ) {
  auto n = variables.num_elements();
  auto variable = variables.data();
  for( decltype( n ) i = 0 ; i < n ; ++i , ++variable )
   if( ! variable->is_feasible( tolerance ) )
    return( false );
  return( true );
 }

/*--------------------------------------------------------------------------*/
/// verifies whether the given collection of ColVariable is feasible
/** The collection can be any container, e.g., a std::vector, a std::list or
 * a std::deque. */

 template< template< class ... > class C , class T , class ... CA >
 static std::enable_if_t< std::is_base_of_v< ColVariable , T > , bool >
 is_feasible( const C< T , CA ... > & variables ,
              double tolerance = 1e-10 ) {
  // if empty, std::all_of returns true, i.e., the solution is feasible
  return( std::all_of( variables.begin() , variables.end() ,
                       [ tolerance ]( const auto & variable ) {
                        return( variable.is_feasible( tolerance ) );
                       } ) );
 }

/*--------------------------------------------------------------------------*/
/// verifies whether the given collection of collections of ColVariable is
/// feasible
/** Both collections can be any container, e.g., a std::vector of std::list. */

 template< template< class ... > class C ,
           template< class ... > class D , class T ,
           class ... DA , class ... CA >
 static std::enable_if_t< std::is_base_of_v< ColVariable , T > , bool >
 is_feasible( const C< D< T , DA ... > , CA ... > & variables ,
              double tolerance = 1e-10 ) {
  // if empty, std::all_of returns true, i.e., the solution is feasible
  return( std::all_of( variables.begin() , variables.end() ,
                       [ tolerance ]( const auto & d_variables ) {
                        return( ColVariable::is_feasible( d_variables ,
                                                          tolerance ) );
                       } ) );
 }

/*--------------------------------------------------------------------------*/
/// verifies whether the given K-D boost::multi_array of collections of
/// ColVariable is feasible
/** The collections can be any container, e.g., a std::vector. */

 template< template< class ... > class C , class T , class ... CA ,
           std::size_t K >
 static std::enable_if_t< std::is_base_of_v< ColVariable , T > , bool >
 is_feasible( const boost::multi_array< C< T , CA ... > , K > & variables ,
              double tolerance = 1e-10 ) {
  auto n = variables.num_elements();
  auto c_variables = variables.data();
  for( decltype( n ) i = 0 ; i < n ; ++i , ++c_variables )
   if( ! ColVariable::is_feasible( *c_variables , tolerance ) )
    return( false );
  return( true );
 }

/*--------------------------------------------------------------------------*/
 /// method to get the type of the ColVariable
 /** Returns the "type" of the ColVariable, encoded accordingly to the enum
  * col_var_type. */

 [[nodiscard]] var_type get_type( void ) const { return( f_state / 2 ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// what a change of the state of the ColVariable changes
 /** Returns what a change of the state of the ColVariable changes [see
  * Variable::state_changes()]: the integrality is eModVarType, becoming
  * integer shrinking the region and becoming continuous making it grow,
  * while the fixing and the sign and unitary bounds are eModVarData, as the
  * base class says, since a continuous relaxation sees them. */

 [[nodiscard]] Modification::ModConcern state_changes(
		   var_type old_state , var_type new_state ) const override {
  constexpr var_type intb = 2;  // the integrality bit [see is_integer()]
  if( ( old_state & intb ) == ( new_state & intb ) )
   return( Variable::state_changes( old_state , new_state ) );

  const Modification::ModConcern type = Modification::eModVarType |
   ( is_integer( new_state ) ? Modification::eRegnShrink
			     : Modification::eRegnGrow );
  if( ( old_state & ~intb ) == ( new_state & ~intb ) )
   return( type );
  return( type | Variable::state_changes( old_state & ~intb ,
					  new_state & ~intb ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to tell whether a state is that of an integer-valued ColVariable

 static bool is_integer( var_type state ) {
  return( state & var_type( 2 ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to tell whether the ColVariable is integer-valued

 [[nodiscard]] bool is_integer( void ) const {
  return( is_integer( f_state ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to tell whether a state is that of a non-negative ColVariable

 static bool is_positive( var_type state ) {
  return( state & var_type( 4 ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to tell whether the ColVariable is non-negative
 
 [[nodiscard]] bool is_positive( void ) const {
  return( is_positive( f_state ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to tell whether a state is that of a non-positive ColVariable
 static bool is_negative( var_type state ) {
  return( state & var_type( 8 ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to tell whether the ColVariable is non-positive

 [[nodiscard]] bool is_negative( void ) const {
  return( is_negative( f_state ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to tell whether a state is that of a unitary ColVariable

 static bool is_unitary( var_type state ) {
  return( state & var_type( 16 ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to tell whether the max absolute value of the ColVariable is 1

 [[nodiscard]] bool is_unitary( void ) const {
  return( is_unitary( f_state ) );
  }

/*--------------------------------------------------------------------------*/
 /// method to tell whether a state implies some finite bound on the value

 static bool has_type_bounds( var_type state ) {
  return( state & var_type( 4 | 8 | 16 ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to return the lower bound on the ColVariable implied by its type

 [[nodiscard]] VarValue get_lb( void ) const {
  return( is_positive() ? VarValue( 0 ) :
	  ( is_unitary() ? VarValue( -1 ) : -Inf< VarValue >() ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// method to return the upper bound on the ColVariable implied by its type

 [[nodiscard]] VarValue get_ub( void ) const {
  return( is_negative() ? VarValue( 0 ) :
	  ( is_unitary() ? VarValue( 1 ) : Inf< VarValue >() ) );
  }

/** @} ---------------------------------------------------------------------*/
/*------------------- METHODS FOR HANDLING ACTIVE "STUFF" ------------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for handling the set of "active" stuff
 *  @{ */

 [[nodiscard]] Index get_num_active( void ) const override {
  return( v_active.size() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 Index is_active( const ThinVarDepInterface * stuff ) const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] ThinVarDepInterface * get_active( Index i ) const override {
  return( v_active[ i ] );
  }

/*--------------------------------------------------------------------------*/
 /// returns (a reference to) the vector of pointers to active stuff
 /** Method that returns (a reference to) the vector of pointers to active
  * stuff, which is ordered in increasing sense (using as a key the "name"
  * of the ThinVarDepInterface, i.e., the pointer itself). */

 [[nodiscard]] const std::vector< ThinVarDepInterface * > & active_stuff(
							      void ) const {
  return( v_active );
  }

/*--------------------------------------------------------------------------*/
 /// adds a pointer to the vector of (pointers to) active stuff
 /**< Method that adds a pointer to a new active "stuff" in the proper
  * vector, keeping it sorted. */

 void add_active( ThinVarDepInterface * stuff ) override {
  // find proper position in ascending order
  auto it = std::upper_bound( v_active.begin(), v_active.end(), stuff );

  v_active.insert( it , stuff );  // insert before it
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// removes the given pointer from the vector of active stuff
 /**< Method that removes a pointer to an active "stuff" from the proper
  * vector, keeping it sorted; the input is the pointer to be removed. */

 void remove_active( ThinVarDepInterface * stuff ) override {
  // find proper position in ascending order
  auto idx = std::lower_bound( v_active.begin() , v_active.end() , stuff );

  if( ( idx == v_active.end() ) || ( *idx != stuff ) )
   throw( std::invalid_argument(
     "ColVariable::remove_active: called on non-active stuff" ) );

  v_active.erase( idx );  // now remove it
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// removes the active stuff at the given position in the vector
 /** Method that removes a pointer to an active ThinVarDepInterface from the
  * proper vector, keeping it sorted: the input is the iterator */

 void remove_active( std::vector< ThinVarDepInterface * >::iterator it ) {
  v_active.erase( it );  // just remove it
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// sets the value of this ColVariable to its default value (0)
 /** The default value of a ColVariable is 0. If ColVariable with a different
  * default value is needed, then one of the following approaches could be
  * used:
  *
  * - add a (static) field to this class that stores the default value for 
  *   a ColVariable;
  *
  * - create a class that derives from ColVariable and overrides this method.
  */

 void set_to_default_value( void ) override {
  this->set_value( VarValue( 0 ) );
  }

/** @} ---------------------------------------------------------------------*/
/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

/*--------------------------------------------------------------------------*/
/*--------------------------- PROTECTED METHODS ----------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Protected methods for printing and serializing
 *  @{ */

 /// print the ColVariable

 void print( std::ostream & output ) const override {
  output << "ColVariable [" << this << "] of Block [" << get_Block()
         << "] with " << get_num_active()
         << " active stuff, value = " << get_value() << std::endl;
 }

/*--------------------------------------------------------------------------*/
 /// the projection of v on the bounds implied by the type, a NaN kept

 [[nodiscard]] VarValue project( VarValue v ) const {
  if( ! has_type_bounds( f_state ) )
   return( v );
  if( const VarValue l = get_lb() ; v < l )
   return( l );
  if( const VarValue u = get_ub() ; v > u )
   return( u );
  return( v );
  }

/** @} ---------------------------------------------------------------------*/
/*--------------------------- PROTECTED FIELDS -----------------------------*/
/*--------------------------------------------------------------------------*/

 VarValue f_value;
 ///< value of the variable, and its reduced cost [see set_reduced_cost()]

 std::vector< ThinVarDepInterface * > v_active;  ///< set of active stiff

/*--------------------------------------------------------------------------*/
/*--------------------- PRIVATE PART OF THE CLASS --------------------------*/
/*--------------------------------------------------------------------------*/

};  // end( class( ColVariable ) )

/** @} end( group( ColVariable_CLASSES ) ) ---------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------- ColVariable-RELATED FUNCTIONS ------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup ColVariable_FUNCTIONS ColVariable-related functions.
 *  @{ */

/// the reduced cost of a ColVariable out of the dual values of its rows
/** Returns the reduced cost of \p x reconstructed out of the dual values
 * stored in the RowConstraint where \p x is active, i.e.,
 * \f[
 *   d = \frac{\partial f}{\partial x}( \bar{x} ) +
 *       \sum_i \pi_i \frac{\partial g_i}{\partial x}( \bar{x} )
 * \f]
 * where \f$ f \f$ is the objective, \f$ \pi_i \f$ the dual value
 * [see RowConstraint::get_dual()] and \f$ g_i \f$ the Function of the i-th
 * row, and \f$ \bar{x} \f$ the current value of the Variable; for a linear
 * program, \f$ d_j = c_j + \sum_i \pi_i a_{ij} \f$. The dual value of a
 * RowConstraint is the coefficient of its row in the Lagrangian function,
 * for a minimization as for a maximization [see RowConstraint]; hence, d is
 * the derivative of the Lagrangian function with respect to \p x, and at
 * an optimal primal-dual pair it lies in the normal cone of the bounds not
 * counted among the rows: for a minimization d > 0 means that \p x is on
 * its lower bound and d < 0 on its upper one, the opposite for a
 * maximization, and - d is the dual value that a OneVarConstraint holding
 * those bounds would have.
 *
 * The rows are the RowConstraint among the active stuff of \p x that are
 * not relaxed, each counted once, and the coefficient of \p x in a row of
 * a Block other than that of \p x is multiplied by the constraints weight
 * [see Block::get_constraints_weight( const Block * )]. The
 * OneVarConstraint on \p x (its explicit bounds) are among the rows only if
 * \p bounds is true, when their dual values are added to d, which is then
 * the part of the reduced cost left to the bounds implied by the type of
 * \p x [see ColVariable::var_type], which is what the ColVariable itself
 * stores [see ColVariable::set_reduced_cost()]. If \p bounds is false (the
 * default), d is the reduced cost with respect to all the bounds of \p x.
 * Thus, when a Solver writes the reduced cost with write_reduced_cost(), d
 * is the same as read_reduced_cost() with \p bounds false, and the same as
 * ColVariable::get_reduced_cost() with \p bounds true (0 if the
 * OneVarConstraint that is tight takes it).
 *
 * If \p obj is not nullptr the objective is \p obj, taken as it is.
 * Otherwise it is the sum of the Objective among the active stuff of \p x,
 * each multiplied by the weight of its Block [see
 * Block::get_objective_weight( const Block * )] within \p block, or within
 * the root of its tree if \p block is nullptr, and std::logic_error is
 * thrown if two of them have different senses. If \p block is not nullptr,
 * the rows and the Objective of a Block that is neither \p block nor one of
 * its descendants are ignored, as a Solver attached to \p block does not
 * see them.
 *
 * The Function of the objective, and that of a row with nonzero dual
 * value, must be a LinearFunction or a DQuadFunction (not a QuadFunction,
 * whose off-diagonal terms are not counted), whose derivative
 * \f$ 2 a_j \bar{x}_j + b_j \f$ is taken at the current value of \p x [see
 * DQuadFunction]; a row with zero dual value adds nothing, whatever its
 * Function. Otherwise std::logic_error is thrown, as it is when the
 * Objective is not an FRealObjective or a row is neither an FRowConstraint
 * nor a OneVarConstraint. It is also thrown if \p x is active in a
 * non-relaxed ConeConstraint of a Block that counts, how the dual of a
 * cone enters the reduced cost being an open point. The cost is a scan of
 * the active stuff of \p x and of the Function of each of them. */

double reduced_cost( const ColVariable & x , const Objective * obj = nullptr ,
		     bool bounds = false , const Block * block = nullptr );

/*--------------------------------------------------------------------------*/
/// write the reduced cost of a ColVariable where it belongs
/** Writes the reduced cost \p d of \p x, with the convention of
 * reduced_cost() and for a minimization if \p is_min is true, for a
 * maximization otherwise, where it belongs. Let \f$ s = d \f$ if \p is_min
 * and \f$ s = - d \f$ otherwise, so that \f$ s > 0 \f$ means that \p x is
 * on its lower bound and \f$ s < 0 \f$ on its upper one. The candidates
 * are the OneVarConstraint among the active stuff of \p x that are not
 * relaxed and, if \p block is not nullptr, belong to \p block or to one of
 * its descendants (as in reduced_cost()). The active bound is the largest
 * among the lower sides of the candidates and the lower bound implied by
 * the type of \p x [see ColVariable::get_lb()] if \f$ s > 0 \f$, the
 * smallest among the upper sides and ColVariable::get_ub() if
 * \f$ s < 0 \f$, and the value of \p x if it is fixed. If a candidate has
 * that side equal to the active bound (the first one, if more do), its dual
 * value is set to \f$ - d \f$ and the reduced cost of \p x to 0;
 * otherwise, the reduced cost goes in \p x [see
 * ColVariable::set_reduced_cost()], which moves the value on the bound. The
 * dual value of every other candidate is set to 0, and so is everything
 * with \p d == 0. Returns false if \p d is NaN, or if it has no place,
 * i.e., no candidate takes it and ColVariable::set_reduced_cost() returns
 * false (an infinite bound, a fixing at a value that is not a bound of the
 * type); true otherwise. */

bool write_reduced_cost( ColVariable & x , double d , bool is_min = true ,
			 const Block * block = nullptr );

/*--------------------------------------------------------------------------*/
/// read the reduced cost of a ColVariable wherever it has been written
/** Returns the reduced cost of \p x with respect to all of its bounds, for
 * a minimization if \p is_min is true, for a maximization otherwise, as a
 * Solver has written it in the ColVariable and in the OneVarConstraint on
 * \p x [see write_reduced_cost()], i.e.,
 * \f[
 *   d = \texttt{x.get\_reduced\_cost( is\_min )} - \sum_k \pi_k
 * \f]
 * where \f$ \pi_k \f$ is the dual value of the k-th OneVarConstraint among
 * the active stuff of \p x that is not relaxed and, if \p block is not
 * nullptr, belongs to \p block or to one of its descendants. Unlike
 * reduced_cost(), this needs no dual value of the rows and no derivative of
 * the Objective, and it costs a scan of the active stuff of \p x. When a
 * Solver has written the whole dual solution, the result is that of
 * reduced_cost( x , nullptr , false , block ). */

double read_reduced_cost( const ColVariable & x , bool is_min = true ,
			  const Block * block = nullptr );

/** @} end( group( ColVariable_FUNCTIONS ) ) -------------------------------*/
/*--------------------------------------------------------------------------*/

}  /* namespace SMSpp_di_unipi_it */

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* ColVariable.h included */

/*--------------------------------------------------------------------------*/
/*----------------------- End File ColVariable.h ---------------------------*/
/*--------------------------------------------------------------------------*/
