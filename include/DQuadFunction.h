/*--------------------------------------------------------------------------*/
/*------------------------- File DQuadFunction.h ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the *concrete* class DQuadFunction, which implements
 * C15Function with a diagonal (separable) quadratic function.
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

#ifndef __DQuadFunction
 #define __DQuadFunction
                     /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "C15Function.h"

#include "ColVariable.h"

#include "Observer.h"

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup DQuadFunction_CLASSES Classes in DQuadFunction.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS DQuadFunction ----------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// a diagonal quadratic Function
/**< The class DQuadFunction implements C15Function with a diagonal
 * quadratic function of the form
 * \f[
 * f(x) = c + sum{i = 1, ..., n} ( a_i * x_i^2 + b_i * x_i )
 * \f]
 * where the scalar c is the constant term of the Function, and a_i and b_i
 * are the coefficients of the Variable x_i in the quadratic and linear
 * terms, respectively.
 *
 * This Function issues the following :Modification:
 *
 * - A C05FunctionModVarsAddd when Variable are added; note that, being this
 *   a separable Function, the addition is strongly quasi-additive.
 *
 * - A DQuadFunctionModVarsRngd or DQuadFunctionModVarsSbst when Variable
 *   are removed (depending if they were in a range or not), carrying the
 *   changes of their linear and quadratic coefficients; note that, being
 *   this a separable Function, the removal is strongly quasi-additive.
 *
 * - a C05FunctionModLinRngd or a C05FunctionModLinSbst when the *linear*
 *   coefficients *only* of some Variable change (depending if they were in
 *   a range or not); the shift is NaN, no check on the sign of the
 *   Variables / coefficient change is performed (yet).
 *
 * - a C05FunctionModRngd or a C05FunctionModSbst when the *quadratic*
 *   coefficients (and, possibly the linear ones as well) of some Variable
 *   change, (depending if they were in a range or not); the shift is NaN,
 *   no check on the sign of the coefficients is performed (yet) [note that
 *   it is somewhat easier to prove increase/decrease only for a quadratic
 *   function, think e.g. of the case of no linear coefficients, all
 *   positive a_i which all grow].
 *
 * - a FunctionMod when the constant term changes, with the shift equal to
 *   the difference between the new and old constant term values.
 *
 * TODO: when "a lot" of the linear and/or quadratic coefficients change,
 *       rather issue a C05FunctionMod of type AllEntriesChanged, because it
 *       might be faster to just re-read all the coefficients than to skip
 *       the few non-changed ones. */

class DQuadFunction : public C15Function {

/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

/*--------------------------------------------------------------------------*/
/*---------------------- PUBLIC TYPES OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 /// type of the coefficients of linear and quadratic terms = FunctionValue
 using Coefficient = FunctionValue;

 using v_coeff = std::vector< Coefficient >;  ///< a vector of Coefficients

 using v_coeff_it = v_coeff::iterator;  ///< iterator in v_coeff

 using c_v_coeff_it = v_coeff::const_iterator;  ///< const iterator in v_coeff

 using coeff_pair = std::pair< Coefficient , Coefficient >;
 ///< a std::pait of Coefficient (the linear and the quadratic one)
 
 using v_coeff_pair = std::vector< coeff_pair >;  ///< a vector of coeff_pair

 using c_v_coeff_pair = const v_coeff_pair;  ///< a const vector of coeff_pair

 using v_coeff_pair_it = v_coeff_pair::iterator;  ///< iterator in v_coeff_pair

 using c_v_coeff_pair_it = v_coeff_pair::const_iterator;
 ///< const iterator in v_coeff_pair

 /// one term of the sum: < ColVariable * , Coefficient , Coefficient >
 /** Triple < ColVariable * , Coefficient , Coefficient > that describes
  * the term of the sum corresponding to one [Col]Variable. */
 using coeff_triple = std::tuple< ColVariable * , Coefficient , Coefficient >;

 using c_coeff_triple = const coeff_triple;  ///< a const coeff_triple
 
 /// a vector of coeff_triple
 using v_coeff_triple = std::vector< coeff_triple >;

 /// a const vector of coeff_triple
 using v_c_coeff_triple = const v_coeff_triple;

/*--------------------------------------------------------------------------*/
 /// virtualized concrete iterator
 /** A concrete class deriving from ThinVarDepInterface::v_iterator and
  * implementing the concrete iterator for sifting through the "active"
  * Variable of a DQuadFunction. */

 class v_iterator : public ThinVarDepInterface::v_iterator {
  public:

  explicit v_iterator( v_coeff_triple::iterator & itr ) : itr_( itr ) {}
  explicit v_iterator( v_coeff_triple::iterator && itr )
   : itr_( std::move( itr ) ) {}

  v_iterator * clone( void ) override final {
   return( new v_iterator( itr_ ) );
   }

  void operator++( void ) override final { ++(itr_); }

  reference operator*( void ) const override final {
   return( *std::get< 0 >( *itr_ ) );
   }

  pointer operator->( void ) const override final {
   return( std::get< 0 >( *itr_ ) );
   }

  bool operator==( const ThinVarDepInterface::v_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const DQuadFunction::v_iterator * >( & rhs );
    return( itr_ == tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const DQuadFunction::v_iterator * >( &rhs );
    return( tmp ? itr_ == tmp->itr_ : false );
   #endif
   }

  bool operator!=( const ThinVarDepInterface::v_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const DQuadFunction::v_iterator * >( & rhs );
    return( itr_ != tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const DQuadFunction::v_iterator * >( &rhs );
    return( tmp ? itr_ != tmp->itr_ : true );
   #endif
   }

  private:

  v_coeff_triple::iterator itr_;
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// virtualized concrete const_iterator
 /** A concrete class deriving from ThinVarDepInterface::v_const_iterator and
  * implementing the concrete iterator for sifting through the "active"
  * Variable of a DQuadFunction. */

 class v_const_iterator : public ThinVarDepInterface::v_const_iterator {
  public:

  explicit v_const_iterator( v_c_coeff_triple::const_iterator & itr )
   : itr_( itr ) {}
  explicit v_const_iterator( v_c_coeff_triple::const_iterator && itr )
   : itr_( std::move( itr ) ) {}

  v_const_iterator * clone( void ) override final {
   return( new v_const_iterator( itr_ ) );
   }

  void operator++( void ) override final { ++(itr_); }

  reference operator*( void ) const override final {
   return( *std::get< 0 >( *itr_ ) );
   }

  pointer operator->( void ) const override final {
   return( std::get< 0 >( *itr_ ) );
   }

  bool operator==( const ThinVarDepInterface::v_const_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const DQuadFunction::v_const_iterator * >( & rhs );
    return( itr_ == tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const DQuadFunction::v_const_iterator * >( &rhs );
    return( tmp ? itr_ == tmp->itr_ : false );
   #endif
   }

  bool operator!=( const ThinVarDepInterface::v_const_iterator & rhs )
   const override final {
   #ifdef NDEBUG
    auto tmp = static_cast< const DQuadFunction::v_const_iterator * >( & rhs );
    return( itr_ != tmp->itr_ );
   #else
    auto tmp = dynamic_cast< const DQuadFunction::v_const_iterator * >( &rhs );
    return( tmp ? itr_ != tmp->itr_ : true );
   #endif
   }

  private:

  v_coeff_triple::const_iterator itr_;
  };

/*--------------------------------------------------------------------------*/
/*--------------------- PUBLIC METHODS OF THE CLASS ------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------- CONSTRUCTOR AND DESTRUCTOR -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructor and Destructor
 *  @{ */

 /// constructor of DQuadFunction, taking the data describing it
 /** Constructor of DQuadFunction. It accepts:
  *
  * @param v_var a && to a vector of triples < ColVariable * , Coefficient ,
  *        Coefficient >, with the first coefficient being that of the linear
  *        term and the second being that of the quadratic term of the
  *        function corresponding to the given ColVariable; as the &&
  *        tells, vars is "consumed" by the constructor and its resources
  *        become property of the LinearFunction object.
  *
  * @param ct a FunctionValue providing the value of the constant term of the
  *        function;
  *
  * @param observer a pointer to the Observer of this DQuadFunction.
  *
  * All inputs have a default ({}, 0, and nullptr, respectively) so that this
  * can be used as the void constructor.
  *
  * Important note:
  *
  *     THE ORDER OF THE vars VECTOR WILL DICTATE THE ORDER OF THE "ACTIVE"
  *     [Col]Variable OF THE DQuadFunction
  *
  * That is, get_active_var( 0 ) == std::get< 0 >( vars[ 0 ] ),
  * get_active_var( 1 ) == std::get< 0 >( vars[ 1 ] ), ... */

 explicit DQuadFunction( v_coeff_triple && v_var = {} ,
                         const FunctionValue ct = 0 ,
                         Observer * const observer = nullptr )
  : C15Function( observer ) , v_triples( std::move( v_var ) ) ,
    f_value( Inf< FunctionValue >() ), f_constant_term( ct ) {
 #ifndef NDEBUG
  // check that all the triples in v_var have distinct variables
  if( v_triples.size() > 1 ) {
   std::vector< Index > sorted( v_triples.size() );
   std::iota( sorted.begin() , sorted.end() , 0 );
   std::sort( sorted.begin() , sorted.end() ,
	      [ this ]( Index i , Index j ) {
	       return( std::less< ColVariable * >{}(
					 std::get< 0 >( v_triples[ i ] ) ,
					 std::get< 0 >( v_triples[ j ] ) ) );
	       } );
   for( Index i = 0 ; i < v_triples.size() - 1 ; ++i )
    if( std::get< 0 >( v_triples[ sorted[ i ] ] ) ==
	std::get< 0 >( v_triples[ sorted[ i + 1 ] ] ) )
     throw( std::invalid_argument( "DQuadFunction: repeated ColVariable in "
				   "v_var[ " + std::to_string( sorted[ i ] ) +
				   " ] and v_var[ "
				   + std::to_string( sorted[ i + 1 ] ) + " ]"
				   ) );
   }
 #endif
 }

/*--------------------------------------------------------------------------*/
 /// destructor: it does nothing (explicitly)

 ~DQuadFunction() override = default;

/*--------------------------------------------------------------------------*/
 /// clear method: clears the v_triples field
 /** Method to "clear" the DQuadFunction: it clear() the vector v_triples.
  * This destroys the list of "active" Variable without unregistering from
  * them. Not that the LinearFunction would have, but the Observer may.
  * By not having any Variable, the Observer can no longer do that. */

 void clear( void ) override {
  v_triples.clear();
  f_dirty = f_quad_changed = true;
  }

/** @} ---------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Other initializations
 *  @{ */

 /// set the whole (empty) set of parameters in one blow
 /** Although a DQuadFunction formally has a lot of parameters, in fact it
  * "listens to no-one"; hence, the implementation of set_ComputeConfig() is
  * almost (but not quite) a trivial one. The issue is that DQuadFunction
  * does not currently implement the global pool management, and therefore
  * it will throw exception if a nonzero global pool size is set. */

 void set_ComputeConfig( const ComputeConfig * scfg = nullptr ) override
 {
  if( ! scfg )  // setting nothing
   return;      // nothing to do

  for( auto pair : scfg->int_pars )
   if( int_par_str2idx( pair.first ) == intGPMaxSz ) {
    if( pair.second > 0 )
     throw( std::invalid_argument( 
			"global pool not supported yet by DQuadFunction" ) );
    break;
    }
  }

/*--------------------------------------------------------------------------*/
 using C15Function::set_par;  // restore the hidden overloaded methods

 /// set a given integer (int) numerical parameter
 /** Set a given integer (int) numerical parameter. DQuadFunction in fact
  * "listens to no parameter"; hence, the implementation of set_par() should
  * be void. However, DQuadFunction does not currently implement the global
  * pool management, and therefore it will throw exception if a nonzero
  * global pool size is set. */

 void set_par( const idx_type par , const int value ) override final
 {
  if( ( par == intGPMaxSz ) && ( value > 0 ) )
   throw( std::invalid_argument( 
			"global pool not supported yet by DQuadFunction" ) );
  }

/** @} ---------------------------------------------------------------------*/
/*----------- METHODS FOR READING THE DATA OF THE DQuadFunction ------------*/
/*--------------------------------------------------------------------------*/
/** @name Reading the data of the DQuadFunction
    @{ */

 /// returns the vector of triples (ColVariable *, Coefficient, Coefficient)

 v_c_coeff_triple & get_v_var( void ) const { return( v_triples ); }

/*--------------------------------------------------------------------------*/
 /// returns the linear Coefficient of the i-th Variable
 /** This method returns the linear Coefficient of the i-th Variable of this
  * DQuadFunction. The index i must be between 0 and get_num_active_var() - 1.
  *
  * @param i Index of the Variable whose linear coefficient is desired. */

 Coefficient get_linear_coefficient( Index i ) const {
  return( std::get< 1 >( *( v_triples.begin() + i ) ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the quadratic Coefficient of the i-th Variable
 /** This method returns the linear Coefficient of the i-th Variable of this
  * DQuadFunction. The index i must be between 0 and get_num_active_var() - 1.
  *
  * @param i Index of the Variable whose quadratic coefficient is desired. */

 Coefficient get_quadratic_coefficient( Index i ) const {
  return( std::get< 2 >( *( v_triples.begin() + i ) ) );
  }

/** @} ---------------------------------------------------------------------*/
/*--------- METHODS DESCRIBING THE BEHAVIOR OF THE DQuadFunction -----------*/
/*--------------------------------------------------------------------------*/
/** @name Methods describing the behavior of the DQuadFunction
 *  @{ */

 /// computes the value of the DQuadFunction
 /** Computes the value of the DQuadFunction at the current value of the
  * Variable if changedvars is true or if the DQuadFunction has changed (any
  * of the methods modifying it has been called) since the last call;
  * otherwise the value of the last call is still the right one, and it is
  * kept. */

 int compute( bool changedvars ) override;

/*--------------------------------------------------------------------------*/
 /// returns the value of the DQuadFunction

 FunctionValue get_value( void ) override { return( f_value ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the DQuadFunction is exact, hence lower_estimate == value

 FunctionValue get_lower_estimate( void ) override final {
  return( f_value );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the DQuadFunction is exact, hence upper_estimate == value

 FunctionValue get_upper_estimate( void ) override final {
  return( f_value );
  }

/*--------------------------------------------------------------------------*/

 bool is_convex( void ) override;

/*--------------------------------------------------------------------------*/

 bool is_concave( void ) override;

/*--------------------------------------------------------------------------*/

 bool is_lower_semicontinuous( void ) const override final { return( true ); }

/*--------------------------------------------------------------------------*/

 bool is_upper_semicontinuous( void ) const override final { return( true ); }

/*--------------------------------------------------------------------------*/

 bool is_linear( void ) override;

/*--------------------------------------------------------------------------*/

 void compute_hessian_approximation( void ) override { };

/*--------------------------------------------------------------------------*/

 void get_hessian_approximation( DenseHessian & hessian ) const override;

/*--------------------------------------------------------------------------*/

 void get_hessian_approximation( SparseHessian & hessian ) const override;

/*--------------------------------------------------------------------------*/

 bool is_continuously_differentiable( void ) const override final {
  return( true );
  }

/*--------------------------------------------------------------------------*/

 bool is_twice_continuously_differentiable( void ) const override final {
  return( true );
  }

/*--------------------------------------------------------------------------*/
 /// returns the linearization coefficient of the i-th active Variable

 double get_linearization_coefficient( c_Index i ) {
  return( 2 * std::get<0>( v_triples[ i ] )->get_value() *
	  std::get<2>( v_triples[ i ] ) + std::get<1>( v_triples[ i ] ) );
  }

/*--------------------------------------------------------------------------*/

 void get_linearization_coefficients( FunctionValue * g ,
				      Range range = INFRange ,
				      Index name = Inf< Index >() ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void get_linearization_coefficients( SparseVector & g ,
				      Range range = INFRange ,
				      Index name = Inf< Index >() ) override;

/*--------------------------------------------------------------------------*/

 void get_linearization_coefficients( FunctionValue * g , c_Subset & subset ,
				      const bool ordered = false ,
				      Index name = Inf< Index >() ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void get_linearization_coefficients( SparseVector & g , c_Subset & subset ,
				      const bool ordered = false ,
				      Index name = Inf< Index >() ) override;

/*--------------------------------------------------------------------------*/
 /// returns the linearization constant of the current point
 /** Since DQuadFunction currently does not support the global pool, the
  * method only works for returning the value of the linearization constant
  * at the current point x, which is given by c - x^T A x. */

 FunctionValue get_linearization_constant( Index name = Inf< Index >() )
  override {
  if( name < Inf< Index >() )
   throw( std::invalid_argument(
			"global pool not supported yet by DQuadFunction" ) );

  FunctionValue quadratic_term = 0.0;

  for( const auto & triple : v_triples ) {
   auto variable_value = std::get< 0 >( triple )->get_value();
   auto quadratic_coefficient_value = std::get< 2 >( triple );
   quadratic_term += variable_value * variable_value *
                     quadratic_coefficient_value;
   }

 return( this->f_constant_term - quadratic_term );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 ///< Returns the value of the constant term of this DQuadFunction.

 [[nodiscard]] FunctionValue get_constant_term( void ) const override {
  return( f_constant_term );
  }

/** @} ---------------------------------------------------------------------*/
/*------------------- METHODS FOR HANDLING THE PARAMETERS ------------------*/
/*--------------------------------------------------------------------------*/
/** @name Handling the parameters of the DQuadFunction
 *  @{ */

 ///< get the whole (empty) set of parameters in one blow
 /** Although a DQuadFunction formally has a lot of parameters, in fact it
  * "listens to no-one"; hence, the implementation of get_ComputeConfig() is
  * quite a trivial one. */

 ComputeConfig * get_ComputeConfig( bool all , ComputeConfig * ocfg )
  const override final { return( nullptr ); }

/** @} ---------------------------------------------------------------------*/
/*----- METHODS FOR HANDLING "ACTIVE" Variable IN THE DQuadFunction --------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for handling the set of "active" Variable in the
 * DQuadFunction; this is the actual concrete implementation exploiting the
 * vector v_triples of triples.
 * @{ */

 Index get_num_active_var() const override final {
  return( v_triples.size() );
  }

/*--------------------------------------------------------------------------*/

 Index is_active( const Variable * const var ) const override final
 {
  auto idx = std::find_if( v_triples.begin() , v_triples.end() ,
			   [ & var ]( const auto & p ) -> bool {
			    return( std::get< 0 >( p ) == var );
			    } );
  return( idx != v_triples.end() ? std::distance( v_triples.begin(), idx )
	                         : Inf< Index >() );
  }

/*--------------------------------------------------------------------------*/

 void map_active( c_Vec_p_Var & vars , Subset & map , bool ordered )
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

   if( v_triples.empty() ) {
    *(mapit++) = Inf< Index >();
    continue;
    }

   // Phase 1: search backward from the original index oi down to 0.
   // If oi is no longer a valid index (because Variable(s) have been
   // deleted since the Modification was issued), the search starts at
   // the last valid index instead --- which means Phase 1 already
   // covers the entire v_triples and Phase 2 below is unneeded.
   Index i = std::min( oi , Index( v_triples.size() - 1 ) );
   auto avoi = std::get< 0 >( v_triples[ i ] );
   while( var != avoi ) {
    if( ! i )
     break;
    avoi = std::get< 0 >( v_triples[ --i ] );
    }

   if( var == avoi ) {  // the Variable was found
    *(mapit++) = i;     // this is its index
    continue;           // all done for this variable
    }

   // Phase 2: var was not found in [0, min(oi, size-1)]. Search the
   // remaining range (oi, size-1], which is non-empty only when
   // oi + 1 < v_triples.size().
   if( oi + 1 < v_triples.size() ) {
    i = v_triples.size();
    avoi = std::get< 0 >( v_triples[ --i ] );
    while( ( var != avoi ) && ( i > oi ) )
     avoi = std::get< 0 >( v_triples[ --i ] );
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

   if( v_triples.empty() ) {
    *(mapit++) = Inf< Index >();
    continue;
    }

   // Phase 1: search backward from the original index oi down to 0.
   // If oi is no longer a valid index (because Variable(s) have been
   // deleted since the Modification was issued), the search starts at
   // the last valid index instead --- which means Phase 1 already
   // covers the entire v_triples and Phase 2 below is unneeded.
   Index i = std::min( oi , Index( v_triples.size() - 1 ) );
   auto avoi = std::get< 0 >( v_triples[ i ] );
   while( var != avoi ) {
    if( ! i )
     break;
    avoi = std::get< 0 >( v_triples[ --i ] );
    }

   if( var == avoi ) {  // the Variable was found
    *(mapit++) = i;     // this is its index
    continue;           // all done for this variable
    }

   // Phase 2: var was not found in [0, min(oi, size-1)]. Search the
   // remaining range (oi, size-1], which is non-empty only when
   // oi + 1 < v_triples.size().
   if( oi + 1 < v_triples.size() ) {
    i = v_triples.size();
    avoi = std::get< 0 >( v_triples[ --i ] );
    while( ( var != avoi ) && ( i > oi ) )
     avoi = std::get< 0 >( v_triples[ --i ] );
    *(mapit++) = ( var == avoi ) ? i : Inf< Index >();
    }
   else
    *(mapit++) = Inf< Index >();

   }  // end( for all Variable )

  return( map );

  }  // end( map_index( Range )

/*--------------------------------------------------------------------------*/

 Variable * get_active_var( const Index i ) const override final {
  return( std::get< 0 >( v_triples[ i ] ) );
  }

/*--------------------------------------------------------------------------*/

 v_iterator * v_begin( void ) override final {
  return( new DQuadFunction::v_iterator( v_triples.begin() ) );
  }

/*--------------------------------------------------------------------------*/

 v_const_iterator * v_begin( void ) const override final {
  return( new DQuadFunction::v_const_iterator( v_triples.begin() ) );
  }

/*--------------------------------------------------------------------------*/

 v_iterator * v_end( void ) override final {
  return( new DQuadFunction::v_iterator( v_triples.end() ) );
  }

/*--------------------------------------------------------------------------*/

 v_const_iterator * v_end( void ) const override final {
  return( new DQuadFunction::v_const_iterator( v_triples.end() ) );
  }

/** @} ---------------------------------------------------------------------*/
/*-------------- METHODS FOR MODIFYING THE DQuadFunction -------------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for modifying the DQuadFunction
 *  @{ */

 /// add a set of new Variable to the DQuadFunction
 /**< Method that receives a pointer to a vector of triples < ColVariable * ,
  * Coefficient , Coefficient > and adds these triples to the list of
  * triples already in the DQuadFunction. The first coefficient is that in
  * the linear term and the second one is that in the quadratic term. Note
  * that
  *
  *     IT IS EXPECTED THAT NONE OF THE NEW ColVariable IS ALREADY "ACTIVE"
  *     IN THE DQuadFunction, BUT NO CHECK IS DONE TO ENSURE THIS
  *
  * Indeed, the check is costly, and the DQuadFunction does not really have
  * a functional issue with repeated ColVariable. The real issue rather comes
  * whenever the DQuadFunction is used within a Constraint or Objective that
  * need to register itself among the "active" Variable of the DQuadFunction;
  * this process is not structured to work with multiple copies of the same
  * "active" Variable. Thus, a DQuadFunction used within such an object
  * should not have repeated Variable, but if this is an issue then the
  * check will have to be performed elsewhere, it is not done here.
  *
  * As the && tells, vars is "consumed" by the method and its resources
  * become property of the DQuadFunction object.
  *
  * The parameter issueMod decides if and how the C05FunctionModVars is
  * issued, as described in Observer::make_par(). Note that a diagonal
  * quadratic function is additive, and therefore strongly quasi-additive. */

 void add_variables( v_coeff_triple && vars ,
                     ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// add one single new Variable to the DQuadFunction
 /** Like add_variables(), but just only one Variable. The linear_coeff is
  * the coefficient of the Variable in the linear term and quadratic_coeff
  * is the coefficient of the Variable in the quadratic term. */

 void add_variable( ColVariable * var , Coefficient lin_coeff ,
                    Coefficient quad_coeff , ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// modify a single existing quadratic term
 /** Method that modifies both the linear and the quadratic coefficients for
  * the i-th "active" Variable; if i is not a valid index, exception is
  * thrown. 
  *
  * The parameter issueMod decides if and how the C05FunctionModRngd is
  * issued, as described in Observer::make_par(). */

 void modify_term( Index i , Coefficient lin_coeff ,
                   Coefficient quad_coeff , ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// modify a single existing linear coefficient
 /** Method that modifies only the linear coefficient for the i-th "active"
  * Variable; if i is not a valid index, exception is thrown.
  *
  * The parameter issueMod decides if and how the C05FunctionModLinRngd is
  * issued, as described in Observer::make_par(). This is precisely the
  * advantage of  using this method w.r.t. modify_term( i , lin , quad )
  * with quad == 0; a "less general" C05FunctionModLinRngd can be issued in
  * place of a C05FunctionModRngd one. */

 void modify_linear_coefficient( Index i , Coefficient coeff ,
                                 ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// modify a set of existing quadratic terms
 /** Method that receives (an iterator into) the vector of quadratic
  * coefficient values, (an iterator into) the vector of linea coefficient
  * values, and the set of index of the ColVariable whose (both) coefficients
  * need be modified, and sets the quadratic coefficient of ColVariable
  * nms[ i ] to *( NQuadCoef + i ), and the linear one to *( NLinCoef + i ).
  * As the && tells, nms becomes property of the DQuadFunction object
  * (possibly to be immediately dispatched to the issued C05FunctionModSbst).
  * The ordered parameter tells if subset is ordered by increasing Index,
  * which is actually *not* helpful for DQuadFunction but it may be for 
  * Block/Solver having to deal with the C05FunctionModSbst.

  * The parameter issueMod decides if and how the C05FunctionModSbst is
  * issued, as described in Observer::make_par(). */

 void modify_terms( c_v_coeff_it NQuadCoef , c_v_coeff_it NLinCoef ,
                    Subset && nms , bool ordered = false ,
                    ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// modify a set of existing linear coefficients
 /** Method that receives the vector of linear coefficient values and the set
  * of indices of the ColVariable whose linear coefficients need be modified,
  * and sets the linear coefficient of ColVariable nms[ i ] to NCoef[ i ]. As
  * the && tells, both NCoef and nms become property of the DQuadFunction
  * object (possibly to be immediately dispatched to the issued
  * C05FunctionModLinSbst). The ordered parameter tells if subset is ordered
  * by increasing Index, which is actually *not* helpful for DQuadFunction
  * but it may be for a Block/Solver having to deal with the
  * C05FunctionModLinSbst.
  *
  * The parameter issueMod decides if and how the C05FunctionModLinSbst is
  * issued, as described in Observer::make_par(). This is precisely the
  * advantage of using this method w.r.t. modify_terms() with all-zero
  * quadratic coefficients; a "less general" C05FunctionModLinSbst can be
  * issued in place of a C05FunctionModSbst one. */

 void modify_linear_coefficients( Vec_FunctionValue && NCoef ,
                                  Subset && nms , bool ordered = false ,
                                  ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// modify a range of existing quadratic terms
 /** Method that receives (an iterator into) the vector of quadratic
  * coefficient values, (an iterator into) the vector of linea coefficient
  * values, and modifies both the linear and quadratic coefficients of all
  * the Variable that are in position i, where range.first <= i <
  * min( range.second , get_num_active_var() ), giving them value 
  * respectively *( NQuadCoef + i - range.first ), and 
  * *( NLinCoef + i - range.first ).
  *
  * The parameter issueMod decides if and how the C05FunctionModSbst is
  * issued, as described in Observer::make_par(). */

 void modify_terms( c_v_coeff_it NQuadCoef , c_v_coeff_it NLinCoef ,
                    Range range = INFRange , ModParam issueMod = eModBlck );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// modify a range of linear coefficients
 /** Modify the linear coefficients of all the Variable that are in position
  * i, where range.first <= i < min( range.second , get_num_active_var() ),
  * giving them value NCoef[ i - range.first ]. As the && tells, NCoef
  * becomes property of the LinearFunction object (possibly to be
  * immediately dispatched to the issued C05FunctionModLinRngd).
  *
  * The parameter issueMod decides if and how the C05FunctionModLinRngd is
  * issued, as described in Observer::make_par(). This is precisely the
  * advantage of using this method w.r.t. modify_terms() with all-zero
  * quadratic coefficients; a "less general" C05FunctionModLinRngd can be
  * issued in place of a C05FunctionModRngd one. */

 void modify_linear_coefficients( Vec_FunctionValue && NCoef ,
                                  Range range = INFRange ,
                                  ModParam issueMod = eModBlck );

/*--------------------------------------------------------------------------*/
 /// remove the i-th "active" Variable from the DQuadFunction
 /** Remove the i-th "active" Variable from the DQuadFunction. This is
  * *mathematically* equivalent to setting both its linear and quadratic
  * coefficients to zero, but it is considered a "stronger" operation (it is
  * possible to have an active Variable with both zero coefficients). If there
  * is no Variable with the given index, an exception is thrown.
  *
  * The parameter issueMod decides if and how the C05FunctionModVarsRngd is
  * issued, as described in Observer::make_par(). Note that a diagonal
  * quadratic function is additive, and therefore strongly quasi-additive,
  * which is why a C05FunctionModVarsRngd is issued as opposed to a
  * FunctionModVarsRngd one. */

 void remove_variable( Index i , ModParam issueMod = eModBlck )
  override;

/*--------------------------------------------------------------------------*/
 /// remove a range of "active" Variable
 /** Remove all the "active" Variable in the given Range, i.e., all those
  * with index i s.t. range.first <= i < min( range.second ,
  * get_num_active_var() ), from this DQuadFunction.
  *
  * The parameter issueMod decides if and how the C05FunctionModVarsRngd is
  * issued, as described in Observer::make_par(). Note that a linear function
  * is additive, and therefore strongly quasi-additive, which is why a
  * C05FunctionModVarsRngd is issued as opposed to a FunctionModVarsRngd
  * one. */

 void remove_variables( Range range , ModParam issueMod = eModBlck )
  override;
  
/*--------------------------------------------------------------------------*/
 /// remove the given subset of Variable
/** Remove all the Variable in the given set of indices. As the && tells,
  * nms becomes property of the DQuadFunction object (possibly to be
  * immediately dispatched to the issued C05FunctionModVarSbst). a special
  * setting is if
  *
  *     nms.empty() == true, IN WHICH CASE ALL Variable ARE ELIMINATED
  *
  * The parameter ordered tells if nms is ordered by increasing index. This
  * is useful for efficiently deleting them; indeed, if ordered == false the
  * vector is sorted inside. The parameter is provided to signal the lucky
  * case in which this operation can be avoided since nms "naturally" comes
  * out ordered.
  *
  * The parameter issueMod decides if and how the C05FunctionModVarSbst is
  * issued, as described in Observer::make_par(). Note that a linear function
  * is additive, and therefore strongly quasi-additive, which is why a
  * C05FunctionModVarSbst is issued as opposed to a FunctionModVarSbst one. */

 /* Not final, unlike it used to be: QuadFunction derives from this and has
  * the non-diagonal terms of the removed Variable to take away as well. */

 void remove_variables( Subset && nms , bool ordered = false ,
                        ModParam issueMod = eModBlck ) override;

/*--------------------------------------------------------------------------*/
 ///< sets the value of the constant term of this function.
 /** Method that sets the new value to the constant term of this
  * diagonal quadratic Function to constant_term.
  *
  * The parameter issueMod decides if and how the C05FunctionMod (with
  * type() == NothingChanged and therefore clearly which().empty, and with
  * shift() == constant_term - < old constant term >) is issued, as
  * described in Observer::make_par(). */

 void set_constant_term( FunctionValue constant_term ,
                         ModParam issueMod = eModBlck );

/** @} ---------------------------------------------------------------------*/
/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

/*--------------------------------------------------------------------------*/
/*--------------------------- PROTECTED METHODS ----------------------------*/
/*--------------------------------------------------------------------------*/

 /// printing the DQuadFunction
 void print( std::ostream & output ) override {
  output << "DQuadFunction [" << this << "] observed by ["
         << f_Observer << "] with " << get_num_active_var()
         << " active variables;";
  output << "current value = " << get_value();
  }

/*--------------------------------------------------------------------------*/
/*--------------------------- PROTECTED FIELDS  ----------------------------*/
/*--------------------------------------------------------------------------*/

 v_coeff_triple v_triples;
 /**< vector of triples < ColVariable * , Coefficient , Coefficient >
  * characterizing the linear and the quadratic terms of the DQuadFunction;
  * the first coefficient is the linear one and the second one is the
  * quadratic term. */

 FunctionValue f_value;  ///< the value of the function

 bool f_dirty = true;
 ///< true if the DQuadFunction has changed since the last compute()
 /**< Set by every method modifying the DQuadFunction and cleared by
  * compute(), so that compute( false ) computes the value anew if the data
  * has changed even if the Variable have not. */

 bool f_quad_changed = true;
 ///< true if the quadratic part may have changed
 /**< Set, together with f_dirty, by every method that changes a quadratic
  * coefficient or the set of the "active" Variable, and never cleared by
  * DQuadFunction: a derived class that keeps something computed out of the
  * quadratic part (as the convexity of QuadFunction) computes it anew, and
  * clears the flag, when it finds it set. Being a field and not a virtual
  * method, it costs DQuadFunction nothing but the store. */

 FunctionValue f_constant_term = 0;
 ///< the value of the constant term of this function

/*--------------------------------------------------------------------------*/
/*--------------------- PRIVATE PART OF THE CLASS --------------------------*/
/*--------------------------------------------------------------------------*/

 private:

/*--------------------------------------------------------------------------*/

 };  // end( class( DQuadFunction ) )

/*--------------------------------------------------------------------------*/
/*------------------- Class DQuadFunctionModVarsAddd -----------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe "nicely" adding Variable of a DQuadFunction
/** Derived class from C05FunctionModVarsAddd to describe adding "active"
 * ColVariable to a DQuadFunction. The only difference with the base
 * C05FunctionModVarsAddd is that the DQuadFunctionModVarsAddd stores the
 * values of the linear and quadratic coefficients given to the new
 * ColVariable in the DQuadFunction at the time when they are added. */

class DQuadFunctionModVarsAddd : public C05FunctionModVarsAddd
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: that of C05FunctionModVarsAddd plus the coefficients
 /** Constructor of DQuadFunctionModVarsAddd: takes the same arguments as
  * that of C05FunctionModVarsAddd plus a
  * std::vector( std::pair< Coefficient , Coefficient > ) with the initial
  * values given to the newly added ColVariable, with positional
  * correspondence to vars[] (i.e., coeff[ i ].first and coeff[ i ].second
  * are respectively the linear and quadratic coefficient given to vars[ i ]).
  */

 DQuadFunctionModVarsAddd( C05Function * f ,
			   DQuadFunction::v_coeff_pair && coeff ,
			   Vec_p_Var && vars , Index first ,
			   FunctionValue shift = NaNshift , bool cB = true )
  : C05FunctionModVarsAddd( f , std::move( vars ) , first , shift , cB ) ,
    f_coeff( std::move( coeff ) ) {}

/*------------------------------ DESTRUCTOR --------------------------------*/
 /// destructor: does nothing (explicitly)
 
 ~DQuadFunctionModVarsAddd() override = default;

/*-------------------------------- GETTERS ----.----------------------------*/
 /// returns (a const reference to) the vector of initial coefficient
 
 DQuadFunction::c_v_coeff_pair & coeff( void ) const { return( f_coeff ); }

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/

 /// print the DQuadFunctionModVarsAddd

 void print( std::ostream & output ) const override {
  output << "DQuadFunctionModVarsAddd[";
  if( concerns_Block() )
   output << "t";
  else
   output << "f";
  output << "] on Function [" << f_function
         << " ]: strongly quasi-additively (";

  if( std::isnan( f_shift ) )
   output << "+-(?)";
  else
   if( f_shift >= Inf< FunctionValue >() )
    output << "+(?)";
   else
    if( f_shift <= - Inf< FunctionValue >() )
     output << "-(?)";
    else
     output << f_shift;

  output << ") adding variables [ " << f_first << " , "
         << f_first + v_vars.size() << " ]" << std::endl;
  }

/*--------------------------- PROTECTED FIELDS -----------------------------*/

 DQuadFunction::v_coeff_pair f_coeff;
 ///< the coefficients (linear and quadratic) given to the added ColVariable
  
/*--------------------------------------------------------------------------*/

 };  // end( class( DQuadFunctionModVarsAddd ) )

/*--------------------------------------------------------------------------*/
/*------------------- Class DQuadFunctionModVarsRngd -----------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe "nicely" removing a range of Variable of a DQuadFunction
/** Derived class from C05FunctionModVarsRngd to describe removing a range of
 * "active" ColVariable from a DQuadFunction. Besides the changes of the
 * linear coefficients of the base class [see linear_delta()], it stores
 * those of the quadratic ones: if the quadratic coefficient of vars()[ i ]
 * was a_i, quadratic_delta()[ i ] is -a_i. */

class DQuadFunctionModVarsRngd : public C05FunctionModVarsRngd
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: that of C05FunctionModVarsRngd plus the quadratic delta

 DQuadFunctionModVarsRngd( C05Function * f , Vec_p_Var && vars ,
			   c_Range & range , FunctionValue shift , bool cB ,
			   Vec_FunctionValue && delta ,
			   Vec_FunctionValue && qdelta )
  : C05FunctionModVarsRngd( f , std::move( vars ) , range , shift , cB ,
			    std::move( delta ) ) ,
    v_quadratic_delta( std::move( qdelta ) ) {
  if( v_quadratic_delta.size() != v_vars.size() )
   throw( std::invalid_argument(
     "vars and quadratic delta sizes do not match" ) );
  }

/*------------------------------ DESTRUCTOR --------------------------------*/

 ~DQuadFunctionModVarsRngd() override = default;  ///< destructor: does nothing

/*-------------------------------- GETTERS ---------------------------------*/
 /// the quadratic coefficient changes, in the same order as vars()

 [[nodiscard]] c_Vec_FunctionValue & quadratic_delta( void ) const {
  return( v_quadratic_delta );
  }

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*--------------------------- PROTECTED FIELDS -----------------------------*/

 Vec_FunctionValue v_quadratic_delta;  ///< quadratic coefficient changes

/*--------------------------------------------------------------------------*/

 };  // end( class( DQuadFunctionModVarsRngd ) )

/*--------------------------------------------------------------------------*/
/*------------------- Class DQuadFunctionModVarsSbst -----------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe "nicely" removing a subset of Variable of a DQuadFunction
/** Derived class from C05FunctionModVarsSbst to describe removing a subset
 * of "active" ColVariable from a DQuadFunction, which also stores the
 * changes of the quadratic coefficients as DQuadFunctionModVarsRngd does.
 * The subset must be ordered (or empty, meaning all the Variable), since
 * the deltas are not reordered with it. */

class DQuadFunctionModVarsSbst : public C05FunctionModVarsSbst
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: that of C05FunctionModVarsSbst plus the quadratic delta

 DQuadFunctionModVarsSbst( C05Function * f , Vec_p_Var && vars ,
			   Subset && subset , FunctionValue shift , bool cB ,
			   Vec_FunctionValue && delta ,
			   Vec_FunctionValue && qdelta )
  : C05FunctionModVarsSbst( f , std::move( vars ) , std::move( subset ) ,
			    true , shift , cB , std::move( delta ) ) ,
    v_quadratic_delta( std::move( qdelta ) ) {
  if( v_quadratic_delta.size() != v_vars.size() )
   throw( std::invalid_argument(
     "vars and quadratic delta sizes do not match" ) );
  }

/*------------------------------ DESTRUCTOR --------------------------------*/

 ~DQuadFunctionModVarsSbst() override = default;  ///< destructor: does nothing

/*-------------------------------- GETTERS ---------------------------------*/
 /// the quadratic coefficient changes, in the same order as vars()

 [[nodiscard]] c_Vec_FunctionValue & quadratic_delta( void ) const {
  return( v_quadratic_delta );
  }

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*--------------------------- PROTECTED FIELDS -----------------------------*/

 Vec_FunctionValue v_quadratic_delta;  ///< quadratic coefficient changes

/*--------------------------------------------------------------------------*/

 };  // end( class( DQuadFunctionModVarsSbst ) )

/*--------------------------------------------------------------------------*/
/*---------------------- Class DQuadFunctionModRngd ------------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe changes to a DQuadFunction involving a range of Variable
/** Derived class from C05FunctionModRngd to describe modification to a range 
 * of "active" ColVariable of a DQuadFunction. The only difference with the
 * base C05FunctionModRngd is that the DQuadFunctionModRngd stores the
 * difference between the old and the new values of both linear and
 * quadratic coefficients of each modified ColVariable in the DQuadFunction.
 */

class DQuadFunctionModRngd : public C05FunctionModRngd
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: that of C05FunctionModRngd plus the coefficients
 /** Constructor of DQuadFunctionModRngd: takes the same arguments as
  * that of C05FunctionModRngd plus a 
  * std::vector( std::pair< Coefficient , Coefficient > ) with the delta
  * values given to the modified ColVariable, with positional
  * correspondence to vars[] (i.e., coeff[ i ].first and coeff[ i ].second
  * are respectively the delta of linear and quadratic coefficient given 
  * to vars[ i ]). */

 DQuadFunctionModRngd( C05Function * f , int type,
			   DQuadFunction::v_coeff_pair && coeff ,
			   Vec_p_Var && vars , c_Range & range ,
			   Subset && which = {} ,
			   FunctionValue shift = NaNshift , bool cB = true )
  : C05FunctionModRngd( f , type , std::move( vars ) , range , 
      std::move( which ), shift , cB ) , f_coeff( std::move( coeff ) ) {}

/*------------------------------ DESTRUCTOR --------------------------------*/
 /// destructor: does nothing (explicitly)
 
 ~DQuadFunctionModRngd() override = default;

/*-------------------------------- GETTERS ----.----------------------------*/
 /// returns (a const reference to) the vector of coefficient
 
 DQuadFunction::c_v_coeff_pair & delta( void ) const { return( f_coeff ); }

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/

 /// print the DQuadFunctionModRngd

 void print( std::ostream & output ) const override {
  output << "DQuadFunctionModRngd[";
  if( concerns_Block() )
   output << "t";
  else
   output << "f";
  output << "] on Function [" << f_function << " ]: in ";
  if( ( f_type == AllEntriesChanged ) ||
      ( f_type == AllLinearizationChanged ) ) {
   if( v_which.empty() )
    output << "all";
   else
    output << v_which.size();
   output << "linearizations";
   if( f_type == AllEntriesChanged )
    output << " the g have changed";
   else
    output << "both \alpha and g have changed";
   }
  else
   output << "[ incorrect type() ]";
  if( f_shift ) {
   output << ", f-values changed";
   if( std::isnan( f_shift ) )
    output << "(+-)";
   else
    if( f_shift >= INFshift )
     output << "(+)";
    else
     if( f_shift <= - INFshift )
      output << "(-)";
     else
      output << " by " << f_shift;
   }
  output << std::endl;
  }

/*--------------------------- PROTECTED FIELDS -----------------------------*/

 DQuadFunction::v_coeff_pair f_coeff;
 ///< the delta coefficients (linear and quadratic) given to the modified 
 ///  ColVariable
  
/*--------------------------------------------------------------------------*/

 };  // end( class( DQuadFunctionModRngd ) )

/*--------------------------------------------------------------------------*/
/*---------------------- Class DQuadFunctionModSbst ------------------------*/
/*--------------------------------------------------------------------------*/
/// class to describe changes to a DQuadFunction involving a subset of
/// Variables
/** Derived class from C05FunctionModSbst to describe modification to a subset 
 * of "active" ColVariables of a DQuadFunction. The only difference with the
 * base C05FunctionModSbst is that the DQuadFunctionModSbst stores the
 * difference between the old and the new values of both linear and quadratic
 * coefficients of each modified ColVariable in the DQuadFunction. */

class DQuadFunctionModSbst : public C05FunctionModSbst
{
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/

 public:

/*---------------------------- CONSTRUCTOR ---------------------------------*/
 /// constructor: that of C05FunctionModSbst plus the coefficients
 /** Constructor of DQuadFunctionModSbst: takes the same arguments as
  * that of C05FunctionModSbst plus a 
  * std::vector( std::pair< Coefficient , Coefficient > ) with the delta
  * values given to the modified ColVariable, with positional
  * correspondence to vars[] (i.e., coeff[ i ].first and coeff[ i ].second
  * are respectively the delta of linear and quadratic coefficient given 
  * to vars[ i ]). */

 DQuadFunctionModSbst( C05Function * f , int type,
			   DQuadFunction::v_coeff_pair && coeff ,
			   Vec_p_Var && vars , Subset && subset ,
			   bool ordered = false ,
			   Subset && which = {} ,
			   FunctionValue shift = NaNshift , 
         bool cB = true )
  : C05FunctionModSbst( f , type , std::move( vars ) ,
                        sort_by_index( subset , vars , coeff , ordered ) ,
                        ordered , std::move( which ) , shift , cB ) ,
    f_coeff( std::move( coeff ) ) {}

/*------------------------------ DESTRUCTOR --------------------------------*/
 /// destructor: does nothing (explicitly)
 
 ~DQuadFunctionModSbst() override = default;

/*-------------------------------- GETTERS ----.----------------------------*/
 /// returns (a const reference to) the vector of coefficient
 
 DQuadFunction::c_v_coeff_pair & delta( void ) const { return( f_coeff ); }

/*--------------------- PROTECTED PART OF THE CLASS ------------------------*/

 protected:

/*-------------------------- PROTECTED METHODS -----------------------------*/

 /// sorts subset by increasing index, and vars and coeff along with it
 /** The base C05FunctionModSbst sorts subset and vars when they are not
  * ordered, but it does not know of coeff: they are therefore sorted here,
  * all three together, before the base is constructed, so that coeff[ i ]
  * stays that of vars[ i ]. Returns subset, to be moved into the base. */

 static Subset && sort_by_index( Subset & subset , Vec_p_Var & vars ,
                                 DQuadFunction::v_coeff_pair & coeff ,
                                 bool ordered ) {
  if( ( ! ordered ) && ( subset.size() > 1 ) &&
      ( vars.size() == subset.size() ) && ( coeff.size() == subset.size() ) ) {
   // the base sorts them again, finding them already sorted
   std::vector< Index > perm( subset.size() );
   std::iota( perm.begin() , perm.end() , 0 );
   std::sort( perm.begin() , perm.end() , [ & subset ]( Index a , Index b ) {
    return( subset[ a ] < subset[ b ] );
    } );
   Subset ts( subset.size() );
   Vec_p_Var tv( vars.size() );
   DQuadFunction::v_coeff_pair tc( coeff.size() );
   for( Index i = 0 ; i < perm.size() ; ++i ) {
    ts[ i ] = subset[ perm[ i ] ];
    tv[ i ] = vars[ perm[ i ] ];
    tc[ i ] = coeff[ perm[ i ] ];
    }
   subset = std::move( ts );
   vars = std::move( tv );
   coeff = std::move( tc );
   }
  return( std::move( subset ) );
  }

/*--------------------------------------------------------------------------*/

 /// print the DQuadFunctionModSbst

 void print( std::ostream & output ) const override {
  output << "DQuadFunctionModSbst[";
  if( concerns_Block() )
   output << "t";
  else
   output << "f";
  output << "] on Function [" << f_function << " ]: in ";
  if( ( f_type == AllEntriesChanged ) ||
      ( f_type == AllLinearizationChanged ) ) {
   if( v_which.empty() )
    output << "all";
   else
    output << v_which.size();
   output << "linearizations";
   if( f_type == AllEntriesChanged )
    output << " the g have changed";
   else
    output << "both \alpha and g have changed";
   }
  else
   output << "[ incorrect type() ]";
  if( f_shift ) {
   output << ", f-values changed";
   if( std::isnan( f_shift ) )
    output << "(+-)";
   else
    if( f_shift >= INFshift )
     output << "(+)";
    else
     if( f_shift <= - INFshift )
      output << "(-)";
     else
      output << " by " << f_shift;
   }
  output << std::endl;
  }

/*--------------------------- PROTECTED FIELDS -----------------------------*/

 DQuadFunction::v_coeff_pair f_coeff;
 ///< the delta coefficients (linear and quadratic) given to the modified 
 ///  ColVariable
  
/*--------------------------------------------------------------------------*/

 };  // end( class( DQuadFunctionModSbst ) )

/*--------------------------------------------------------------------------*/
/** @} end( group( DQuadFunction_CLASSES ) ) -------------------------------*/
/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* DQuadFunction.h included */

/*--------------------------------------------------------------------------*/
/*--------------------- End File DQuadFunction.h ---------------------------*/
/*--------------------------------------------------------------------------*/
