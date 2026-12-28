/*--------------------------------------------------------------------------*/
/*------------------ File tests_MasterProblemBlock.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for MasterProblemBlock: the Objective of the primal master
 * problem is up to date after each change.
 *
 * As any Block, the MasterProblemBlock has to be the problem it says at any
 * time, so that whoever wants its solution can call compute() of a Solver
 * registered to it. After each method that changes something the Objective of
 * the primal form depends on (t, the stability centre, the linear part, the
 * quadratic 0-th component, the integer coordinates, the box, the end and
 * the return of the initial objective of the pure level, the addition and
 * removal of coordinates) the tests compare the coefficients of each
 * coordinate with those of the formula, for each stabilization and for both
 * the displacement and the iterate form. No Solver is needed.
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Antonio Frangioni
 */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "DQuadFunction.h"
#include "FRealObjective.h"
#include "MasterProblemBlock.h"

#include <cmath>
#include <iostream>
#include <vector>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using MPB = MasterProblemBlock;
using Vec = std::vector< double >;

/*--------------------------------------------------------------------------*/
/*------------------------------- FUNCTIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

/// what the Objective of the primal master problem depends on
struct Data {
 MPB::stabilization_type stab;
 bool iterate;               ///< iterate (raw) form
 bool probe;                 ///< the initial objective of the pure level
 double t = 1;
 Vec xb;                     ///< the stability centre
 Vec b;                      ///< the linear part
 Vec rho;                    ///< the quadratic 0-th component, if any
 std::vector< bool > bin;    ///< the binary coordinates, if any
 };

/*--------------------------------------------------------------------------*/

/// the coefficients of the coordinates are those that d says
static void check( MPB & m , const Data & d )
{
 auto x = m.get_dynamic_variable< ColVariable >( d.iterate ? "MPB_x"
                                                           : "MPB_d" );
 assert( x && ( x->size() == d.xb.size() ) );
 auto obj = dynamic_cast< FRealObjective * >( m.get_objective() );
 assert( obj );
 auto f = dynamic_cast< DQuadFunction * >( obj->get_function() );
 assert( f );

 const bool level = ( d.stab == MPB::kLevel ) && ( ! d.probe );
 const bool prox = d.probe || ( d.stab == MPB::kProximal ) ||
                   ( d.stab == MPB::kDoublyStabilized );
 std::size_t j = 0;
 for( auto & xj : *x ) {
  // the coefficients of x_j in the form where the Variable is x itself,
  // then those of the displacement x_j - x_bar_j
  double q = level ? 0.5 : prox ? 1 / ( 2 * d.t ) : 0;
  double l = level ? 0 : d.b[ j ];
  if( d.iterate )
   l -= 2 * q * d.xb[ j ];
  if( ! d.rho.empty() ) {
   q += d.rho[ j ] / 2;
   if( ! d.iterate )
    l += d.rho[ j ] * d.xb[ j ];
   }
  if( ( ! d.bin.empty() ) && d.bin[ j ] ) {
   l += q;
   q = 0;
   }

  const auto i = f->is_active( & xj );
  assert( i < f->get_num_active_var() );
  assert( std::abs( f->get_linear_coefficient( i ) - l ) <= 1e-12 );
  assert( std::abs( f->get_quadratic_coefficient( i ) - q ) <= 1e-12 );
  ++j;
  }
 }

/*--------------------------------------------------------------------------*/

/// all the changes, one at a time, each followed by check()
static void test_changes( MPB::stabilization_type stab , bool iterate )
{
 Data d { stab , iterate , stab == MPB::kLevel , 1 , { 0 , 0 , 0 } ,
          { 0 , 0 , 0 } , {} , {} };

 MPB m;
 m.set_v2_form( iterate );
 m.configure( true , 4 , 3 , 2 , {} , {} , stab );
 m.generate_abstract_variables();
 m.generate_abstract_constraints();

 // what is given before the Objective is there has to be in it
 m.set_t( d.t = 2 );
 m.set_linear_part( d.b = { 1 , -2 , 3 } );
 m.set_x_bar( d.xb = { 0.5 , 0 , -1 } );
 m.generate_objective();
 check( m , d );

 m.set_t( d.t = 3 );
 check( m , d );
 m.set_x_bar( d.xb = { 1 , 2 , 3 } );
 check( m , d );
 m.set_linear_part( d.b = { 4 , 5 , 6 } );
 check( m , d );
 m.set_b( d.b = { -4 , 5 , 1 } );
 check( m , d );
 d.b[ 1 ] = 7;
 m.set_linear_part( Vec( { 7 } ) , Block::Range( 1 , 2 ) );
 check( m , d );
 d.b[ 0 ] = 8;
 d.b[ 2 ] = 9;
 m.set_linear_part( Vec( { 8 , 9 } ) , Block::Subset( { 0 , 2 } ) , true );
 check( m , d );
 m.set_reference( d.xb = { -1 , 0 , 2 } , { 1 , 1 } );
 check( m , d );

 if( stab == MPB::kLevel ) {
  m.remove_initial_level_objective();
  d.probe = false;
  check( m , d );
  m.set_x_bar( d.xb = { 3 , 1 , 0 } );
  check( m , d );
  m.set_t( d.t = 5 );
  check( m , d );
  m.set_linear_part( d.b = { 1 , 1 , 2 } );
  check( m , d );
  m.restore_initial_level_objective();
  d.probe = true;
  check( m , d );
  m.set_t( d.t = 4 );
  check( m , d );
  }

 // the quadratic 0-th component
 if( ( stab != MPB::kLevel ) && ( stab != MPB::kDoublyStabilized ) ) {
  m.set_zeroth_quadratic( d.rho = { 1 , 0 , 2 } );
  check( m , d );
  m.set_x_bar( d.xb = { 1 , 1 , 4 } );
  check( m , d );
  m.set_t( d.t = 0.5 );
  check( m , d );
  m.set_zeroth_quadratic( { 0 , 0 , 0 } );
  d.rho.clear();
  check( m , d );
  }

 // the binary coordinates, those that are integer in [ 0 , 1 ]
 if( iterate ) {
  m.set_x_bar( d.xb = { 1 , 0 , 1 } );
  m.set_box( { 0 , 0 , 0 } , { 1 , 1 , 5 } );
  check( m , d );
  m.set_integer( { true , false , true } );
  d.bin = { true , false , false };
  check( m , d );
  m.set_box( { 0 , 0 , 0 } , { 1 , 1 , 1 } );
  d.bin[ 2 ] = true;
  check( m , d );
  m.set_t( d.t = 2 );
  check( m , d );
  m.set_integer( {} );
  d.bin.clear();
  check( m , d );
  }

 // the coordinates
 m.add_vars( 2 );
 d.xb.resize( 5 , 0 );
 d.b.resize( 5 , 0 );
 check( m , d );
 m.set_linear_part( d.b = { 1 , 2 , 3 , 4 , 5 } );
 check( m , d );
 m.set_x_bar( d.xb = { 1 , 0 , 1 , 2 , 3 } );
 check( m , d );
 const int gone[ 2 ] = { 1 , 3 };
 m.remove_vars( gone , 2 );
 d.xb = { 1 , 1 , 3 };
 d.b = { 1 , 3 , 5 };
 check( m , d );
 m.set_t( d.t = 7 );
 check( m , d );
 }

/*--------------------------------------------------------------------------*/

int main( void )
{
 for( auto stab : { MPB::kProximal , MPB::kLevel , MPB::kDoublyStabilized ,
                    MPB::kTrustRegion , MPB::kNone } )
  for( bool iterate : { false , true } ) {
   test_changes( stab , iterate );
   std::cout << "stabilization " << int( stab )
             << ( iterate ? ", iterate" : ", displacement" ) << " form: OK"
             << std::endl;
   }

 std::cout << "All tests passed!!" << std::endl;

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*---------------- End File tests_MasterProblemBlock.cpp -------------------*/
/*--------------------------------------------------------------------------*/
