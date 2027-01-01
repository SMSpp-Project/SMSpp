/*--------------------------------------------------------------------------*/
/*------------------- File tests_ColVariableReducedCost.cpp ----------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for the reduced cost stored in a ColVariable together with its
 * value [see ColVariable::set_reduced_cost()], and for write_reduced_cost()
 * and read_reduced_cost().
 *
 * Every one of the sixteen types is given a reduced cost of each sign, for
 * a minimization and for a maximization, finite, infinite and small: it is
 * stored exactly when the bound that its sign indicates is finite, it is
 * read back with the same sense and with the opposite sign with the other
 * one, and the value is on that bound and feasible. Then what cancels it
 * (set_value(), a zero reduced cost, a change of the type), the projection
 * of set_value(), the fixed ColVariable; then write_reduced_cost() and
 * read_reduced_cost() with an explicit bound that is tighter, equal or
 * looser than that of the type, or relaxed, checked against reduced_cost();
 * and last the reduced costs that BoxSolver writes in the ColVariable of a
 * box LP without OneVarConstraint, both in compute() and afterwards.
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
#include "ColVariable.h"
#include "FRealObjective.h"
#include "LinearFunction.h"
#include "OneVarConstraint.h"

#include <cmath>
#include <iostream>
#include <vector>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using VV = ColVariable::VarValue;

static constexpr double INF = Inf< double >();

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

/// true if a and b are equal up to the rounding errors, or both infinite
/// with the same sign

static bool near( double a , double b )
{
 if( std::isinf( a ) || std::isinf( b ) )
  return( a == b );
 return( std::abs( a - b ) <= 1e-12 * ( 1 + std::abs( b ) ) );
 }

/*--------------------------------------------------------------------------*/
/// true if the value of x is within the bounds implied by its type

static bool in_bounds( const ColVariable & x )
{
 return( ( x.get_value() >= x.get_lb() ) && ( x.get_value() <= x.get_ub() ) );
 }

/*--------------------------------------------------------------------------*/
/*--------------------------------- TESTS ----------------------------------*/
/*--------------------------------------------------------------------------*/
/* Each type, each sense, each reduced cost: the bound that the sign says is
 * l for a positive sigma d and u for a negative one, sigma being 1 for a
 * minimization and -1 for a maximization; the reduced cost is stored if and
 * only if that bound is finite, and then the value is the bound, which is
 * feasible for every type, integer ones included, since their bounds are
 * integer. When it is not stored, nothing changes. */

static void test_every_type( void )
{
 static const double dd[] = { 2.5 , -2.5 , 1e-3 , -1e-3 , INF , -INF };

 for( int t = 0 ; t < ColVariable::ColVarLastType ; ++t )
  for( bool is_min : { true , false } )
   for( double d : dd ) {
    ColVariable x;
    x.set_type( ColVariable::col_var_type( t ) );
    x.set_value( 0 );  // every type contains 0

    const double s = is_min ? d : - d;
    const VV b = s > 0 ? x.get_lb() : x.get_ub();
    const bool ok = x.set_reduced_cost( d , is_min );
    assert( ok == std::isfinite( b ) );

    if( ! ok ) {
     assert( x.get_value() == 0 );
     assert( x.get_reduced_cost( is_min ) == 0 );
     continue;
     }

    assert( x.get_value() == b );
    assert( in_bounds( x ) );
    assert( x.is_feasible() );
    assert( near( x.get_reduced_cost( is_min ) , d ) );
    assert( near( x.get_reduced_cost( ! is_min ) , - d ) );
    }

 std::cout << "every type: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A NaN is refused, a zero cancels and keeps the value, set_value()
 * cancels and projects, and so does a change of the type. */

static void test_cancel_and_project( void )
{
 ColVariable x;
 x.set_type( ColVariable::kBinary );

 // a NaN changes nothing
 x.set_value( 1 );
 assert( ! x.set_reduced_cost( std::nan( "" ) ) );
 assert( ( x.get_value() == 1 ) && ( x.get_reduced_cost() == 0 ) );

 // a zero reduced cost cancels it, and keeps the value
 assert( x.set_reduced_cost( -4 ) );
 assert( ( x.get_value() == 1 ) && ( x.get_reduced_cost() == -4 ) );
 assert( x.set_reduced_cost( 0 ) );
 assert( ( x.get_value() == 1 ) && ( x.get_reduced_cost() == 0 ) );

 // the value goes on the bound that the sign says
 x.set_value( 1 );
 assert( x.set_reduced_cost( 3 ) );
 assert( ( x.get_value() == 0 ) && ( x.get_reduced_cost() == 3 ) );
 assert( x.set_reduced_cost( 3 , false ) );
 assert( ( x.get_value() == 1 ) && ( x.get_reduced_cost( false ) == 3 ) );

 // set_value() cancels it
 x.set_value( 0.25 );
 assert( ( x.get_value() == 0.25 ) && ( x.get_reduced_cost() == 0 ) );

 // set_value() projects on the bounds of the type, a NaN kept
 for( auto [ v , p ] : { std::pair< VV , VV >( 2 , 1 ) , { -3 , 0 } ,
			 { 1 + 1e-9 , 1 } , { 0.5 , 0.5 } } ) {
  x.set_value( v );
  assert( ( x.get_value() == p ) && ( x.get_reduced_cost() == 0 ) );
  }
 x.set_value( std::nan( "" ) );
 assert( std::isnan( x.get_value() ) && ( x.get_reduced_cost() == 0 ) );

 ColVariable y;  // one-sided
 y.set_type( ColVariable::kNonNegative );
 y.set_value( -1 );
 assert( y.get_value() == 0 );
 y.set_value( 5 );
 assert( y.get_value() == 5 );
 assert( ! y.set_reduced_cost( -1 ) );  // the upper bound is +INF
 assert( y.get_value() == 5 );

 ColVariable z;  // no bounds: anything goes, no reduced cost
 z.set_value( -1e30 );
 assert( z.get_value() == -1e30 );
 assert( ! z.set_reduced_cost( 1 ) && ( z.get_reduced_cost() == 0 ) );
 assert( z.set_reduced_cost( 0 ) );

 // a change of the type cancels the reduced cost and projects the value,
 // while is_integer() changes neither
 x.set_value( 1 );
 assert( x.set_reduced_cost( -2 ) );
 x.is_integer( false );
 assert( ( x.get_value() == 1 ) && ( x.get_reduced_cost() == -2 ) );
 x.is_integer( true );
 x.set_type( ColVariable::kNonNegative );
 assert( ( x.get_value() == 1 ) && ( x.get_reduced_cost() == 0 ) );
 x.set_value( 7 );
 x.set_type( ColVariable::kPosUnitary );
 assert( x.get_value() == 1 );
 x.is_unitary( false );
 x.set_value( 7 );
 x.is_positive( false );
 x.is_negative( true );
 assert( x.get_value() == 0 );

 // copying copies both
 ColVariable w;
 w.set_type( ColVariable::kNegBinary );
 assert( w.set_reduced_cost( 1.5 ) );
 ColVariable wc( w );
 assert( ( wc.get_value() == -1 ) && ( wc.get_reduced_cost() == 1.5 ) );

 std::cout << "cancel and project: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A fixed ColVariable takes a reduced cost only if its sign indicates the
 * bound at which it is fixed, and set_value() with the same value cancels
 * it. */

static void test_fixed( void )
{
 ColVariable x;
 x.set_type( ColVariable::kBinary );
 x.set_value( 0 );
 x.is_fixed( true );

 assert( ! x.set_reduced_cost( -1 ) );  // it would be at 1
 assert( ( x.get_value() == 0 ) && ( x.get_reduced_cost() == 0 ) );
 assert( x.set_reduced_cost( 1 ) );
 assert( ( x.get_value() == 0 ) && ( x.get_reduced_cost() == 1 ) );
 assert( ! x.set_reduced_cost( 1 , false ) );
 assert( x.get_reduced_cost() == 1 );
 x.set_value( 0 );
 assert( ( x.get_value() == 0 ) && ( x.get_reduced_cost() == 0 ) );
 assert( x.is_feasible() );

 // a fixing at a value that is not a bound of the type has no place
 ColVariable y;
 y.set_type( ColVariable::kPosUnitary );
 y.set_value( 0.5 );
 y.is_fixed( true );
 assert( ! y.set_reduced_cost( 1 ) && ! y.set_reduced_cost( -1 ) );
 assert( y.get_value() == 0.5 );

 std::cout << "fixed: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* write_reduced_cost() puts - d in the OneVarConstraint whose side is the
 * active bound, equal to or tighter than the one of the type, and d in the
 * ColVariable when the OneVarConstraint is looser or relaxed; a fixed one
 * goes in the OneVarConstraint whose side is its value. read_reduced_cost()
 * reads it back in all cases, and the reduced cost of the LP min / max c x
 * on the box agrees with reduced_cost(). */

static void test_write_read( void )
{
 for( int sense : { Objective::eMin , Objective::eMax } ) {
  const bool is_min = ( sense == Objective::eMin );
  const double sg = is_min ? 1 : -1;

  // min 2 x, i.e., max - 2 x, has optimum on the lower bound
  for( double lhs : { 0.2 , 0.0 , -1.0 } )
   for( bool rlx : { false , true } ) {
    ColVariable x;
    x.set_type( ColVariable::kPosUnitary , eNoMod );
    BoxConstraint c( nullptr , & x , lhs , 2 );
    c.relax( rlx , eNoMod );
    FRealObjective obj( nullptr ,
			new LinearFunction( { { & x , 2 * sg } } ) );
    obj.set_sense( sense , eNoMod );

    const double d = 2 * sg;
    const bool in_c = ( lhs >= 0 ) && ( ! rlx );
    x.set_value( in_c ? lhs : 0 );
    c.set_dual( 42 );  // something to be overwritten

    assert( write_reduced_cost( x , d , is_min ) );
    if( in_c ) {
     assert( c.get_dual() == - d );
     assert( x.get_reduced_cost( is_min ) == 0 );
     assert( x.get_value() == lhs );
     }
    else {
     assert( c.get_dual() == ( rlx ? 42 : 0 ) );
     assert( x.get_reduced_cost( is_min ) == d );
     assert( x.get_value() == 0 );
     }

    assert( near( read_reduced_cost( x , is_min ) , d ) );
    assert( near( read_reduced_cost( x , is_min ) ,
		  reduced_cost( x , & obj ) ) );
    assert( near( x.get_reduced_cost( is_min ) ,
		  reduced_cost( x , & obj , true ) ) );

    // a zero cancels everything but a relaxed bound
    assert( write_reduced_cost( x , 0 , is_min ) );
    assert( c.get_dual() == ( rlx ? 42 : 0 ) );
    assert( x.get_reduced_cost( is_min ) == 0 );
    }

  // a ZOConstraint on a binary: the side equal to the bound of the type
  // takes the reduced cost, on either side
  for( double d : { 3.0 , -3.0 } ) {
   ColVariable x;
   x.set_type( ColVariable::kBinary , eNoMod );
   ZOConstraint c( nullptr , & x );
   assert( write_reduced_cost( x , d , is_min ) );
   assert( ( c.get_dual() == - d ) && ( x.get_reduced_cost( is_min ) == 0 ) );
   assert( read_reduced_cost( x , is_min ) == d );
   }

  // a kNonNegative without any OneVarConstraint: - 1 points to +INF for a
  // minimization, to 0 for a maximization
  {
   ColVariable x;
   x.set_type( ColVariable::kNonNegative , eNoMod );
   x.set_value( 3 );
   assert( write_reduced_cost( x , -1 , is_min ) == ( ! is_min ) );
   assert( x.get_value() == ( is_min ? 3 : 0 ) );
   }
  }

 // a fixed ColVariable: the OneVarConstraint whose side is its value
 {
  ColVariable x;
  x.set_type( ColVariable::kPosUnitary , eNoMod );
  x.set_value( 0.5 );
  x.is_fixed( true , eNoMod );
  LBConstraint c1( nullptr , & x , 0.2 );
  LBConstraint c2( nullptr , & x , 0.5 );
  assert( write_reduced_cost( x , 1 ) );
  assert( ( c1.get_dual() == 0 ) && ( c2.get_dual() == -1 ) );
  assert( read_reduced_cost( x ) == 1 );
  assert( ! write_reduced_cost( x , -1 ) );  // no side 0.5 above
  assert( ( c1.get_dual() == 0 ) && ( c2.get_dual() == 0 ) );
  }

 std::cout << "write_reduced_cost() and read_reduced_cost(): OK"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The box LP min / max c x over 4 binary ColVariable, the last one with a
 * ZOConstraint, solved by BoxSolver: the reduced costs are c in the
 * ColVariable of the first three and - c in the dual of the ZOConstraint
 * of the fourth, whose ColVariable has none, whether made in compute() or
 * asked for after the primal solution; the same holds of kNatural
 * ColVariable with a lower bound only, integer as they are. */

static void test_BoxSolver( void )
{
 const std::vector< double > c = { 2 , -3 , 0 , 5 };

 for( int sense : { Objective::eMin , Objective::eMax } )
  for( bool natural : { false , true } )
   for( int when = 0 ; when < 2 ; ++when ) {
    const bool is_min = ( sense == Objective::eMin );
    // a kNatural is bounded only below: each cost points to 0
    std::vector< double > cc = c;
    if( natural )
     for( auto & ci : cc )
      ci = is_min ? std::abs( ci ) : - std::abs( ci );

    std::vector< ColVariable > x( 4 );
    std::vector< ZOConstraint > zo( 1 );
    std::vector< LBConstraint > lb( 1 );
    AbstractBlock * block = new AbstractBlock();
    for( auto & xi : x )
     xi.set_type( natural ? ColVariable::kNatural : ColVariable::kBinary ,
		  eNoMod );
    block->add_static_variable( x , "x" );
    if( natural ) {
     lb[ 0 ].set_variable( & x[ 3 ] , eNoMod );
     lb[ 0 ].set_lhs( 0 , eNoMod );
     block->add_static_constraint( lb , "lb" );
     }
    else {
     zo[ 0 ].set_variable( & x[ 3 ] , eNoMod );
     block->add_static_constraint( zo , "zo" );
     }
    LinearFunction::v_coeff_pair cp;
    for( int j = 0 ; j < 4 ; ++j )
     cp.push_back( { & x[ j ] , cc[ j ] } );
    FRealObjective obj( block , new LinearFunction( std::move( cp ) ) );
    obj.set_sense( sense , eNoMod );
    block->set_objective( & obj , eNoMod );
    auto solver = new BoxSolver();
    block->register_Solver( solver );

    if( when == 0 )
     solver->set_par( BoxSolver::intPDSol , 3 );
    assert( solver->compute() == Solver::kOK );
    if( when == 1 ) {
     solver->get_var_solution();
     solver->get_dual_solution();
     }

    OneVarConstraint & c3 = natural
     ? static_cast< OneVarConstraint & >( lb[ 0 ] ) : zo[ 0 ];
    for( int j = 0 ; j < 4 ; ++j ) {
     assert( in_bounds( x[ j ] ) && x[ j ].is_feasible() );
     assert( near( read_reduced_cost( x[ j ] , is_min ) , cc[ j ] ) );
     assert( near( reduced_cost( x[ j ] , & obj ) , cc[ j ] ) );
     if( j < 3 )
      assert( near( x[ j ].get_reduced_cost( is_min ) , cc[ j ] ) );
     else {
      assert( x[ j ].get_reduced_cost( is_min ) == 0 );
      assert( near( c3.get_dual() , - cc[ j ] ) );
      }
     }

    // the value is where the reduced cost says, and the Objective is the
    // optimal one
    double val = 0;
    for( int j = 0 ; j < 4 ; ++j )
     val += cc[ j ] * x[ j ].get_value();
    assert( near( val , solver->get_var_value() ) );

    block->unregister_Solvers( true );
    delete block;
    }

 std::cout << "BoxSolver: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*----------------------------------- MAIN ---------------------------------*/
/*--------------------------------------------------------------------------*/

int main( void )
{
 test_every_type();
 test_cancel_and_project();
 test_fixed();
 test_write_read();
 test_BoxSolver();

 std::cout << "All tests passed!!" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*---------------- End File tests_ColVariableReducedCost.cpp ---------------*/
/*--------------------------------------------------------------------------*/
