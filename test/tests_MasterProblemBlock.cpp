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
 * the displacement and the iterate form, and its value at a point with that
 * of the stabilized model plus get_objective_shift(). Then the stability
 * centre and t changed together by set_reference() have to give the same
 * master problem as one after the other, in the primal and in the dual form,
 * each coefficient of the Objective being written once. No Solver is needed
 * but a FakeSolver, which counts the Modification.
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
#include "FakeSolver.h"
#include "FRowConstraint.h"
#include "FRealObjective.h"
#include "LinearFunction.h"
#include "MasterProblemBlock.h"
#include "PolyhedralFunctionBlock.h"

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
 Vec F = { 0 , 0 };          ///< the values of the components at xb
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

 // the value at a point y, with that of the model of component k equal to
 // 3 k - 1: that of the stabilized model plus the shift
 const double shift = m.get_objective_shift();
 assert( std::isnan( shift ) == level );
 if( level )
  return;

 double val = 0;
 j = 0;
 for( auto & xj : *x ) {
  const double yj = j % 2 ? 1 : 0;  // also good for the binary ones
  const double dj = yj - d.xb[ j ];
  xj.set_value( d.iterate ? yj : dj );
  val += d.b[ j ] * yj;
  if( ! d.rho.empty() )
   val += d.rho[ j ] / 2 * yj * yj;
  if( prox )
   val += dj * dj / ( 2 * d.t );
  ++j;
  }
 // the term of the model is in the Objective of the component, but for the
 // initial one of the pure level
 double oval = 0;
 int k = 0;
 for( auto blk : m.get_nested_Blocks() )
  if( auto pfb = dynamic_cast< PolyhedralFunctionBlock * >( blk ) ) {
   const double vk = 3 * k - 1 - ( d.iterate ? 0 : d.F[ k ] );
   pfb->get_v()->set_value( vk );
   if( ! d.probe )
    oval += vk;
   val += 3 * k - 1;
   ++k;
   }
 assert( k == 2 );
 f->compute( true );
 oval += f->get_value();
 assert( std::abs( oval - val - shift ) <=
         1e-12 * std::max( 1.0 , std::abs( val ) ) );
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
 m.set_reference( d.xb = { -1 , 0 , 2 } , d.F = { 1 , 4 } );
 check( m , d );
 m.set_reference( d.xb = { 2 , 1 , 2 } , d.F = { 3 , -1 } , d.t = 6 );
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

/// how many times the Modification of the list have written a coefficient of
/// the Function f
static std::size_t writes( const Lst_sp_Mod & mods , const Function * f )
{
 std::size_t n = 0;
 for( auto & mod : mods )
  if( auto g = std::dynamic_pointer_cast< GroupModification >( mod ) )
   n += writes( g->sub_Modifications() , f );
  else
   if( auto r = std::dynamic_pointer_cast< C05FunctionModRngd >( mod ) )
    n += r->function() == f ? r->range().second - r->range().first : 0;
   else
    if( auto s = std::dynamic_pointer_cast< C05FunctionModSbst >( mod ) )
     n += s->function() == f ? s->subset().size() : 0;
 return( n );
 }

/*--------------------------------------------------------------------------*/

/// set_reference() with t gives the same as set_reference() and set_t()
static void test_together( MPB::stabilization_type stab , bool primal ,
                           bool iterate , bool fixed_curvature )
{
 const int n = 3;
 MPB m[ 2 ];
 FakeSolver s[ 2 ];
 DQuadFunction * f[ 2 ];
 std::size_t w[ 2 ];

 for( int h = 0 ; h < 2 ; ++h ) {
  m[ h ].set_v2_form( iterate );
  if( fixed_curvature )
   m[ h ].set_fixed_curvature( true );
  m[ h ].configure( primal , 4 , n , 2 , {} , {} , stab );
  m[ h ].generate_abstract_variables();
  m[ h ].generate_abstract_constraints();
  m[ h ].generate_objective();
  m[ h ].set_box( { -5 , -6 , -7 } , { 5 , 6 , 7 } );
  for( int k = 0 ; k < 2 ; ++k )
   m[ h ].add_cut( k , 0 , { 1 , double( k ) , -2 } , 3.0 );
  m[ h ].set_reference( { 1 , 1 , 1 } , { 1 , 2 } );
  m[ h ].set_t( 2 );
  m[ h ].register_Solver( & s[ h ] );

  if( h ) {
   m[ h ].set_reference( { -1 , 0 , 2 } , { 5 , -3 } );
   m[ h ].set_t( 3 );
   }
  else
   m[ h ].set_reference( { -1 , 0 , 2 } , { 5 , -3 } , 3 );

  assert( m[ h ].get_t() == 3 );
  auto obj = static_cast< FRealObjective * >( m[ h ].get_objective() );
  f[ h ] = dynamic_cast< DQuadFunction * >( obj->get_function() );
  w[ h ] = writes( s[ h ].get_Modification_list() , f[ h ] );
  }

 // the same Objective, and the same rows
 assert( f[ 0 ]->get_num_active_var() == f[ 1 ]->get_num_active_var() );
 for( Function::Index i = 0 ; i < f[ 0 ]->get_num_active_var() ; ++i ) {
  assert( std::abs( f[ 0 ]->get_linear_coefficient( i ) -
                    f[ 1 ]->get_linear_coefficient( i ) ) <= 1e-12 );
  assert( std::abs( f[ 0 ]->get_quadratic_coefficient( i ) -
                    f[ 1 ]->get_quadratic_coefficient( i ) ) <= 1e-12 );
  }
 for( std::size_t k = 0 ; k < 2 ; ++k ) {
  std::vector< PolyhedralFunctionBlock * > p;
  for( int h = 0 ; h < 2 ; ++h ) {
   std::size_t c = 0;
   for( auto blk : m[ h ].get_nested_Blocks() )
    if( auto pfb = dynamic_cast< PolyhedralFunctionBlock * >( blk ) )
     if( c++ == k )
      p.push_back( pfb );
   }
  assert( p.size() == 2 );
  assert( p[ 0 ]->get_PolyhedralFunction().get_b() ==
          p[ 1 ]->get_PolyhedralFunction().get_b() );
  assert( p[ 0 ]->get_PolyhedralFunction().get_A() ==
          p[ 1 ]->get_PolyhedralFunction().get_A() );
  }

 if( primal ) {  // the box, that is that of the trust region as well
  auto b0 = m[ 0 ].get_dynamic_constraint< BoxConstraint >( "MPB_box" );
  auto b1 = m[ 1 ].get_dynamic_constraint< BoxConstraint >( "MPB_box" );
  assert( b0 && b1 && ( b0->size() == n ) && ( b1->size() == n ) );
  for( auto i0 = b0->begin() , i1 = b1->begin() ; i0 != b0->end() ;
       ++i0 , ++i1 )
   assert( ( std::abs( i0->get_lhs() - i1->get_lhs() ) <= 1e-12 ) &&
           ( std::abs( i0->get_rhs() - i1->get_rhs() ) <= 1e-12 ) );
  }
 else {       // the coupling rows, where t is if the curvature is fixed
  auto c0 = m[ 0 ].get_dynamic_constraint< FRowConstraint >( "MPB_coupling" );
  auto c1 = m[ 1 ].get_dynamic_constraint< FRowConstraint >( "MPB_coupling" );
  assert( c0 && c1 && ( c0->size() == n ) && ( c1->size() == n ) );
  for( auto i0 = c0->begin() , i1 = c1->begin() ; i0 != c0->end() ;
       ++i0 , ++i1 ) {
   auto f0 = static_cast< LinearFunction * >( i0->get_function() );
   auto f1 = static_cast< LinearFunction * >( i1->get_function() );
   assert( f0->get_num_active_var() == f1->get_num_active_var() );
   for( Function::Index i = 0 ; i < f0->get_num_active_var() ; ++i )
    assert( std::abs( f0->get_coefficient( i ) -
                      f1->get_coefficient( i ) ) <= 1e-12 );
   if( fixed_curvature )
    assert( std::abs( std::abs( f0->get_coefficient( 0 ) ) -
                      1 / std::sqrt( 3.0 ) ) <= 1e-12 );
   }
  }

 // never more writes than one after the other, and each coefficient once
 assert( w[ 0 ] <= w[ 1 ] );
 assert( w[ 0 ] <= f[ 0 ]->get_num_active_var() );
 if( primal && iterate && ( stab == MPB::kProximal ) )
  assert( w[ 0 ] < w[ 1 ] );

 for( int h = 0 ; h < 2 ; ++h )
  m[ h ].unregister_Solver( & s[ h ] );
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

 for( auto stab : { MPB::kProximal , MPB::kLevel , MPB::kDoublyStabilized ,
                    MPB::kTrustRegion , MPB::kNone } )
  for( bool primal : { true , false } )
   for( bool iterate : { false , true } )
    test_together( stab , primal , iterate , false );
 test_together( MPB::kProximal , false , true , true );
 std::cout << "centre and t together: OK" << std::endl;

 std::cout << "All tests passed!!" << std::endl;

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*---------------- End File tests_MasterProblemBlock.cpp -------------------*/
/*--------------------------------------------------------------------------*/
