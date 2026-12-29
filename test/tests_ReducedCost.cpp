/*--------------------------------------------------------------------------*/
/*------------------------ File tests_ReducedCost.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for reduced_cost(), which reconstructs the reduced cost of a
 * ColVariable out of the dual values stored in its RowConstraint.
 *
 * The dual values are written by hand from a known optimal dual solution of
 * small problems, with the sign of RowConstraint: a linear program where a
 * bound implied by the type of a ColVariable, an explicit bound and a row
 * are active, as a minimization and as a maximization, checked against the
 * reduced costs computed by hand, the complementary slackness and the value
 * of the Lagrangian dual; a nested Block with the weights of its Objective
 * and of its Variable; a DQuadFunction in the Objective and in a row; and
 * the cases that are refused.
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
#include "ColVariable.h"
#include "ConeConstraint.h"
#include "DQuadFunction.h"
#include "FRealObjective.h"
#include "FRowConstraint.h"
#include "LinearFunction.h"
#include "OneVarConstraint.h"
#include "QuadFunction.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

static constexpr double INF = Inf< double >();

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

/// true if a and b are equal up to the rounding errors

static bool near( double a , double b )
{
 return( std::abs( a - b ) <= 1e-12 * ( 1 + std::abs( b ) ) );
 }

/*--------------------------------------------------------------------------*/

/// true if f() throws std::logic_error

template< class F >
static bool throws( F f )
{
 try {
  f();
  }
 catch( const std::logic_error & ) {
  return( true );
  }
 return( false );
 }

/*--------------------------------------------------------------------------*/
/*--------------------------------- TESTS ----------------------------------*/
/*--------------------------------------------------------------------------*/

/* The linear program
 *
 *   min  3 x1 - 2 x2 + x3
 *        x1 + x2 + x3 >= 3                  (row r)
 *        x1 >= 0 , x3 >= 0                  (types: kNonNegative)
 *        0 <= x2 <= 2                       (BoxConstraint b)
 *
 * has optimum x = ( 0 , 2 , 1 ), of value -3, and the LP dual y = 1 of r,
 * i.e., the dual value pi = - 1 of r (its lower side) and 3 of b (its upper
 * side). The reduced costs are d = c + pi a = ( 2 , -3 , 0 ): x1 is on the
 * lower bound of its type (d > 0), x2 on the upper side of b (d < 0), which
 * takes - d as its dual value, and x3 is basic. As a maximization of the
 * opposite objective the dual values, and the reduced costs, change sign. */

static void test_linear_program( int sense )
{
 const double sg = ( sense == Objective::eMin ) ? 1 : -1;

 ColVariable x1 , x2 , x3;
 x1.set_type( ColVariable::kNonNegative , eNoMod );
 x3.set_type( ColVariable::kNonNegative , eNoMod );
 x1.set_value( 0 );
 x2.set_value( 2 );
 x3.set_value( 1 );

 FRowConstraint r( nullptr , 3 , INF ,
		   new LinearFunction( { { & x1 , 1 } , { & x2 , 1 } ,
					 { & x3 , 1 } } ) );
 BoxConstraint b( nullptr , & x2 , 0 , 2 );
 FRealObjective obj( nullptr ,
		     new LinearFunction( { { & x1 , 3 * sg } ,
					   { & x2 , -2 * sg } ,
					   { & x3 , 1 * sg } } ) );
 obj.set_sense( sense , eNoMod );

 r.set_dual( - sg );
 b.set_dual( 3 * sg );

 // the Objective is found among the active stuff, or given
 const double d1 = reduced_cost( x1 );
 const double d2 = reduced_cost( x2 );
 const double d3 = reduced_cost( x3 );
 assert( near( d1 , 2 * sg ) && near( d2 , -3 * sg ) && near( d3 , 0 ) );
 assert( near( reduced_cost( x2 , & obj ) , d2 ) );

 // the sign tells the bound: on the lower one d > 0 for a minimization
 // and d < 0 for a maximization, the opposite on the upper one
 assert( sense * d1 < 0 );
 assert( sense * d2 > 0 );

 // with the OneVarConstraint, what is left is the part of the bounds of
 // the type, nothing for x2 whose bound is b
 assert( near( reduced_cost( x1 , nullptr , true ) , d1 ) );
 assert( near( reduced_cost( x2 , nullptr , true ) , 0 ) );
 assert( near( b.get_dual() , - d2 ) );

 // complementary slackness, of the bounds and of the row
 assert( near( d1 * ( x1.get_value() - x1.get_lb() ) , 0 ) );
 assert( near( d2 * ( x2.get_value() - b.get_rhs() ) , 0 ) );
 assert( near( r.get_dual() * ( x1.get_value() + x2.get_value() +
				x3.get_value() - r.get_lhs() ) , 0 ) );

 // the Lagrangian dual has the value of the primal: the rows give
 // - pi times their active side, the bounds of the types nothing, since
 // with b the reduced costs are 0 where they are not bounded
 const double lag = - r.get_dual() * r.get_lhs() - b.get_dual() * b.get_rhs();
 const double val = sg * ( 3 * x1.get_value() - 2 * x2.get_value() +
			   x3.get_value() );
 assert( near( lag , val ) && near( val , -3 * sg ) );

 // a relaxed row is not one
 r.relax( true , eNoMod );
 assert( near( reduced_cost( x1 ) , 3 * sg ) );
 r.relax( false , eNoMod );

 std::cout << "linear program, "
	   << ( sense == Objective::eMin ? "min" : "max" ) << ": OK"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A Block with a sub-Block whose Objective has weight 2 and whose
 * constraints weight is 3: from the root, the problem is min 2 x s.t.
 * 3 x >= 1, with x >= 0 in the sub-Block and the row in the root, whose
 * optimum is x = 1/3
 * with the dual value - 2/3 of the row, and reduced cost 2 - 3 2/3 = 0;
 * from the sub-Block, the row is not seen and the weight not applied. */

static void test_weights( void )
{
 AbstractBlock root;
 AbstractBlock sub( & root );
 sub.set_objective_weight( 2 , eNoMod );
 sub.set_constraints_weight( 3 , eNoMod );

 ColVariable x( & sub );
 x.set_type( ColVariable::kNonNegative , eNoMod );
 x.set_value( 1.0 / 3 );

 FRowConstraint r( & root , 1 , INF , new LinearFunction( { { & x , 1 } } ) );
 FRealObjective obj( & sub , new LinearFunction( { { & x , 1 } } ) );
 r.set_dual( - 2.0 / 3 );

 assert( near( reduced_cost( x ) , 0 ) );
 assert( near( reduced_cost( x , nullptr , false , & root ) , 0 ) );
 assert( near( reduced_cost( x , nullptr , false , & sub ) , 1 ) );

 // the Objective given is taken as it is, without its weight
 assert( near( reduced_cost( x , & obj ) , 1 - 2 ) );

 std::cout << "weights: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A DQuadFunction is differentiated at the current value of the Variable.
 *
 *   min x^2 - 4 x , x <= 1 (row)  : x = 1 , pi = 2 , d = -2 + 2 = 0
 *   min x^2 - 4 x , x <= 1 (UBConstraint u) : d = -2 < 0, and 0 with u
 *   min x , x^2 <= 4 (row)        : x = -2 , pi = 1/4 , d = 1 - 4/4 = 0 */

static void test_quadratic( void )
{
 {
  ColVariable x;
  x.set_value( 1 );
  FRealObjective obj( nullptr , new DQuadFunction( { { & x , -4 , 1 } } ) );
  FRowConstraint r( nullptr , -INF , 1 ,
		    new LinearFunction( { { & x , 1 } } ) );
  r.set_dual( 2 );
  assert( near( reduced_cost( x ) , 0 ) );
  }

 {
  ColVariable x;
  x.set_value( 1 );
  FRealObjective obj( nullptr , new DQuadFunction( { { & x , -4 , 1 } } ) );
  UBConstraint u( nullptr , & x , 1 );
  u.set_dual( 2 );
  assert( near( reduced_cost( x ) , -2 ) );
  assert( near( reduced_cost( x , nullptr , true ) , 0 ) );
  }

 {
  ColVariable x;
  x.set_value( -2 );
  FRealObjective obj( nullptr , new LinearFunction( { { & x , 1 } } ) );
  FRowConstraint r( nullptr , -INF , 4 ,
		    new DQuadFunction( { { & x , 0 , 1 } } ) );
  r.set_dual( 0.25 );
  assert( near( reduced_cost( x ) , 0 ) );
  }

 std::cout << "quadratic: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The cases that are refused: a row that is not differentiated (here a
 * QuadFunction) with a nonzero dual value, Objective with different senses
 * and a ConeConstraint that is not relaxed, named in the message; the same
 * row with zero dual value adds nothing. */

static void test_refused( void )
{
 ColVariable x;
 x.set_value( 1 );

 FRowConstraint r( nullptr , -INF , 1 ,
		   new QuadFunction( { { & x , 0 , 1 } } ) );
 assert( near( reduced_cost( x ) , 0 ) );
 r.set_dual( 1 );
 assert( throws( [ & ]() { reduced_cost( x ); } ) );
 r.set_dual( 0 );

 FRealObjective o1( nullptr , new LinearFunction( { { & x , 1 } } ) );
 FRealObjective o2( nullptr , new LinearFunction( { { & x , 2 } } ) );
 assert( near( reduced_cost( x ) , 3 ) );
 o2.set_sense( Objective::eMax , eNoMod );
 assert( throws( [ & ]() { reduced_cost( x ); } ) );
 assert( near( reduced_cost( x , & o2 ) , 2 ) );

 // a cone that is not relaxed is refused, also with a zero dual, as how
 // its dual enters the reduced cost is not decided; a relaxed one is not
 {
  ColVariable y;
  SOConeConstraint c( nullptr , { & x , & y } );
  bool named = false;
  try {
   reduced_cost( x , & o2 );
   }
  catch( const std::logic_error & e ) {
   named = std::string( e.what() ).find( "second-order cone" ) !=
           std::string::npos;
   }
  assert( named );
  c.relax( true , eNoMod );
  assert( near( reduced_cost( x , & o2 ) , 2 ) );
  }

 std::cout << "refused: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*----------------------------------- MAIN ---------------------------------*/
/*--------------------------------------------------------------------------*/

int main( void )
{
 test_linear_program( Objective::eMin );
 test_linear_program( Objective::eMax );
 test_weights();
 test_quadratic();
 test_refused();

 std::cout << "All tests passed!!" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- End File tests_ReducedCost.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
