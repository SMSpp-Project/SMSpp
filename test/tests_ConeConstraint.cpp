/*--------------------------------------------------------------------------*/
/*--------------------- File tests_ConeConstraint.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for ConeConstraint and its four cones of vectors (the
 * second-order, rotated second-order, exponential and power ones).
 *
 * The tests go over the affine map y = F x + g (the identity by default,
 * evaluate()), the violation of each cone inside, on the boundary and
 * outside, its closure and the points where a naive formula overflows, the
 * cuts of separate(), violated at the point and valid on points sampled in
 * the cone (also where the cut is taken in logarithms), the Modification
 * each setter issues and the ones it must not issue, the registration of
 * the cone in its Variable through every change and every throw, the dual
 * of VectorConeConstraint, the groups of cones in a Block and the
 * inspection that finds them.
 *
 * A few checks are made with expect() rather than assert(), so that one
 * run prints all the values of a table that are wrong rather than the
 * first one only.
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
#include "BlockInspection.h"
#include "ConeConstraint.h"
#include "FakeSolver.h"
#include "LinearFunction.h"
#include "QuadFunction.h"
#include "RowConstraintSolution.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <list>
#include <new>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <boost/multi_array.hpp>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using Index = Block::Index;
using Subset = Block::Subset;
using Range = Block::Range;
using Term = ConeConstraint::Term;
using v_var = ConeConstraint::v_var_type;
using v_term = ConeConstraint::v_term_type;
using v_value = ConeConstraint::v_value_type;

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

static int n_failed = 0;  ///< number of failed expect()

/// records and prints a failed check without stopping the test

static void expect( bool ok , const std::string & what )
{
 if( ok )
  return;
 ++n_failed;
 std::cout << "FAILED: " << what << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// how many times \p stuff is in the active stuff of \p var

static long listed( const ColVariable & var ,
		    const ThinVarDepInterface * stuff )
{
 const auto & act = var.active_stuff();
 return( std::count( act.begin() , act.end() , stuff ) );
 }

/*--------------------------------------------------------------------------*/
/// calls f(), and says whether it threw std::invalid_argument

static bool invalid( const std::function< void( void ) > & f )
{
 try {
  f();
  }
 catch( const std::invalid_argument & ) {
  return( true );
  }
 return( false );
 }

/*--------------------------------------------------------------------------*/
/// the ConeConstraintMod the Solver got, which are then cleared

static std::vector< std::shared_ptr< ConeConstraintMod > > cone_mods(
							 FakeSolver * solver )
{
 std::vector< std::shared_ptr< ConeConstraintMod > > rv;
 for( auto & mod : solver->get_Modification_list() ) {
  auto cmod = std::dynamic_pointer_cast< ConeConstraintMod >( mod );
  assert( cmod );
  rv.push_back( cmod );
  }
 solver->get_Modification_list().clear();
 return( rv );
 }

/*--------------------------------------------------------------------------*/
/// the dot product of \p a and \p y, both of size k

static double dot( const double * a , const double * y , Index k )
{
 double s = 0;
 for( Index i = 0 ; i < k ; ++i )
  s += a[ i ] * y[ i ];
 return( s );
 }

/*--------------------------------------------------------------------------*/
/// a ColVariable whose add_active() throws when told to

class FailingVariable : public ColVariable {
 public:
 bool fail = false;
 void add_active( ThinVarDepInterface * stuff ) override {
  if( fail )
   throw( std::bad_alloc() );
  ColVariable::add_active( stuff );
  }
 };

/*--------------------------------------------------------------------------*/
/*------------------------------ THE AFFINE MAP ----------------------------*/
/*--------------------------------------------------------------------------*/
/* The constructor with the Variable alone is F = I and g = 0; the one with
 * the whole map orders the Term by row and Variable, and evaluate() is
 * F x + g; get_row() gives the nonzeros of each row. */

static void test_affine_map( void )
{
 ColVariable x , y , z;
 x.set_value( 3 ); y.set_value( 1 ); z.set_value( 2 );

 SOConeConstraint id( nullptr , { & x , & y , & z } );
 assert( ( id.get_dimension() == 3 ) && ( id.get_terms().size() == 3 ) &&
	 id.get_constant_term().empty() );
 double v[ 3 ];
 id.evaluate( v );
 assert( ( v[ 0 ] == 3 ) && ( v[ 1 ] == 1 ) && ( v[ 2 ] == 2 ) );

 // y = ( 2 x + 1 , y - z , z ) with the Term out of order
 SOConeConstraint c( nullptr , { & x , & y , & z } ,
		     { { 2 , 2 , 1 } , { 1 , 1 , 1 } , { 0 , 0 , 2 } ,
		       { 1 , 2 , -1 } } , 3 , { 1 , 0 , 0 } );
 const auto & F = c.get_terms();
 for( Index i = 1 ; i < F.size() ; ++i )
  assert( ( F[ i - 1 ].row < F[ i ].row ) ||
	  ( ( F[ i - 1 ].row == F[ i ].row ) &&
	    ( F[ i - 1 ].var < F[ i ].var ) ) );
 c.evaluate( v );
 assert( ( v[ 0 ] == 7 ) && ( v[ 1 ] == -1 ) && ( v[ 2 ] == 2 ) );
 assert( ( c.get_row( 1 ) == Range( 1 , 3 ) ) &&
	 ( c.get_row( 0 ) == Range( 0 , 1 ) ) );
 assert( invalid( [ & ] { ( void ) c.get_row( 3 ); } ) );
 assert( c.is_active( & y ) == 1 );

 // what the constructor refuses
 assert( invalid( [ & ] {
   SOConeConstraint( nullptr , { & x , & x } ); } ) );
 assert( invalid( [ & ] {
   SOConeConstraint( nullptr , { & x } , { { 1 , 0 , 1 } } , 1 ); } ) );
 assert( invalid( [ & ] {
   SOConeConstraint( nullptr , { & x } , { { 0 , 1 , 1 } } , 1 ); } ) );
 assert( invalid( [ & ] {
   SOConeConstraint( nullptr , { & x } , { { 0 , 0 , 1 } , { 0 , 0 , 2 } } ,
		     1 ); } ) );
 assert( invalid( [ & ] {
   SOConeConstraint( nullptr , { & x } , { { 0 , 0 , 1 } } , 1 ,
		     { 1 , 2 } ); } ) );
 assert( invalid( [ & ] {
   RotatedSOConeConstraint( nullptr , { & x } ); } ) );
 assert( invalid( [ & ] {
   ExponentialConeConstraint( nullptr , { & x , & y } ); } ) );
 assert( invalid( [ & ] {
   PowerConeConstraint( nullptr , { & x , & y , & z } , 1.0 ); } ) );
 // none of them is left in the active stuff
 assert( ( x.get_num_active() == 2 ) && ( y.get_num_active() == 2 ) &&
	 ( z.get_num_active() == 2 ) );

 std::cout << "affine map: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* compute() on a cone of no dimension is kError; on a cone it is kOK and
 * the relative violation is the absolute one divided by
 * max( 1 , || y ||_inf ). */

static void test_compute( void )
{
 SOConeConstraint empty;
 assert( empty.compute() == Constraint::kError );
 assert( ! ConeConstraint::is_feasible( empty ) );

 ColVariable t , w1 , w2;
 t.set_value( 1 ); w1.set_value( 3 ); w2.set_value( 4 );
 SOConeConstraint c( nullptr , { & t , & w1 , & w2 } );
 assert( c.compute() == Constraint::kOK );
 assert( ( ! c.feasible() ) && ( std::abs( c.abs_viol() - 4 ) < 1e-12 ) &&
	 ( std::abs( c.rel_viol() - 1 ) < 1e-12 ) );
 assert( ! ConeConstraint::is_feasible( c ) );
 c.relax( true );
 assert( ConeConstraint::is_feasible( c ) );
 c.relax( false );
 t.set_value( 5 );
 assert( ( c.compute() == Constraint::kOK ) && c.feasible() );

 // an infinite entry and a finite positive violation: rel_viol() is
 // + infinity, as for a RowConstraint of infinite value, and not 0
 {
  ColVariable y0 , y1 , y2;
  y0.set_value( std::numeric_limits< double >::infinity() );
  y1.set_value( -1 ); y2.set_value( 0 );
  RotatedSOConeConstraint r( nullptr , { & y0 , & y1 , & y2 } );
  ExponentialConeConstraint e( nullptr , { & y0 , & y1 , & y2 } );
  PowerConeConstraint p( nullptr , { & y0 , & y1 , & y2 } , 0.5 );
  for( ConeConstraint * k : std::initializer_list< ConeConstraint * >{
	& r , & e , & p } ) {
   const std::string what = "infinite entry, " + k->cone_name();
   expect( k->compute() == Constraint::kOK , what + ": compute()" );
   expect( k->abs_viol() == 1 , what + ": abs_viol()" );
   expect( std::isinf( k->rel_viol() ) && ( k->rel_viol() > 0 ) ,
	   what + ": rel_viol()" );
   expect( ! ConeConstraint::is_feasible( *k ) , what + ": infeasible" );
   }
  }

 std::cout << "compute: OK" << std::endl;
 std::cout << "sizeof: ConeConstraint " << sizeof( ConeConstraint )
	   << ", SOConeConstraint " << sizeof( SOConeConstraint )
	   << ", PowerConeConstraint " << sizeof( PowerConeConstraint )
	   << ", FRowConstraint " << sizeof( FRowConstraint ) << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*------------------------------ THE VIOLATIONS ----------------------------*/
/*--------------------------------------------------------------------------*/
/* Each cone on a point inside, on the boundary and outside, and the points
 * where a naive formula would overflow or be discontinuous. */

static void test_violations( void )
{
 auto so = []( std::vector< double > y ) {
  return( SOConeConstraint::cone_viol( y.data() , y.size() ) ); };
 auto ro = []( std::vector< double > y ) {
  return( RotatedSOConeConstraint::cone_viol( y.data() , y.size() ) ); };
 auto ex = []( std::vector< double > y ) {
  return( ExponentialConeConstraint::cone_viol( y.data() ) ); };
 auto po = []( std::vector< double > y , double alpha ) {
  return( PowerConeConstraint::cone_viol( y.data() , y.size() , alpha ) );
  };

 expect( so( { 5 , 3 , 4 } ) == 0 , "SOC boundary" );
 expect( so( { 6 , 3 , 4 } ) == 0 , "SOC inside" );
 expect( std::abs( so( { 4 , 3 , 4 } ) - 1 ) < 1e-12 , "SOC outside" );
 expect( so( { -1 } ) == 1 , "SOC k = 1" );
 expect( so( { 1e300 , 1e300 , 1e300 } ) > 0 , "SOC no overflow" );
 expect( std::isfinite( so( { 1e300 , 1e300 , 1e300 } ) ) ,
	 "SOC finite" );

 // 2 u v >= || w ||^2: ( 1 , 2 , 2 ) on the boundary
 expect( ro( { 1 , 2 , 2 } ) < 1e-12 , "rotated boundary" );
 expect( ro( { 2 , 2 , 2 } ) == 0 , "rotated inside" );
 expect( ro( { 1 , 1 , 2 } ) > 0 , "rotated outside" );
 expect( ro( { -1 , -1 } ) > 0 , "rotated negative" );
 expect( ro( { 0 , 0 } ) == 0 , "rotated origin" );
 // an infinite u or v with the other negative: u + v is infinite too
 const double inf = std::numeric_limits< double >::infinity();
 expect( ro( { inf , -1 , 0 } ) == 1 , "rotated u infinite, v < 0" );
 expect( ro( { -1 , inf , 0 } ) == 1 , "rotated v infinite, u < 0" );
 { double a[ 3 ];
   std::vector< double > y = { inf , -1 , 0 };
   expect( RotatedSOConeConstraint::dual_cut( y.data() , a , 3 ) &&
	   ( a[ 0 ] == 0 ) && ( a[ 1 ] == 1 ) && ( a[ 2 ] == 0 ) ,
	   "rotated u infinite, v < 0: the cut v >= 0" );
   y = { -1 , inf , 0 };
   expect( RotatedSOConeConstraint::dual_cut( y.data() , a , 3 ) &&
	   ( a[ 0 ] == 1 ) && ( a[ 1 ] == 0 ) && ( a[ 2 ] == 0 ) ,
	   "rotated v infinite, u < 0: the cut u >= 0" ); }

 const double e = std::exp( 1.0 );
 expect( ex( { e , 1 , 1 } ) < 1e-12 , "exp boundary" );
 expect( ex( { 3 , 1 , 1 } ) == 0 , "exp inside" );
 expect( ex( { 2 , 1 , 1 } ) > 0 , "exp outside" );
 expect( ex( { 1 , 0 , -1 } ) == 0 , "exp closure s = 0, r <= 0" );
 expect( ex( { 1 , 0 , 1 } ) == 1 , "exp closure s = 0, r > 0" );
 expect( ex( { 1 , -1 , 0 } ) == 1 , "exp s < 0" );
 // a NaN gives 0, as in the other cones
 const double nan = std::numeric_limits< double >::quiet_NaN();
 expect( ex( { 0 , 1 , nan } ) == 0 , "exp r NaN" );
 expect( ex( { 0 , nan , 1 } ) == 0 , "exp s NaN" );
 // continuous at t = 0 coming from s > 0 with r -> -inf
 expect( ex( { 0 , 1 , -800 } ) < 1e-300 , "exp continuous at t = 0" );
 // s = 1e-5, rho = 710, t = e^699 > s e^rho = e^{710 - 11.5}
 expect( ex( { std::exp( 699.0 ) , 1e-5 , 710 * 1e-5 } ) == 0 ,
	 "exp feasible beyond overflow" );
 expect( ex( { 1 , 1e-5 , 1e-5 * 1000 } ) > 0 , "exp large rho" );
 expect( std::isfinite( ex( { 1 , 1e-5 , 1e-5 * 1000 } ) ) ,
	 "exp large rho finite" );

 expect( po( { 1 , 1 , 1 } , 0.5 ) == 0 , "power boundary" );
 expect( po( { 4 , 1 , 1 } , 0.5 ) == 0 , "power inside" );
 expect( std::abs( po( { 1 , 1 , 2 } , 0.5 ) - 1 ) < 1e-12 ,
	 "power outside" );
 expect( po( { -1 , 1 , 0 } , 0.5 ) == 1 , "power x1 < 0" );
 expect( po( { 0 , 1 , 1 } , 0.3 ) == 1 , "power x1 = 0" );

 std::cout << "violations: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*-------------------------------- THE CUTS --------------------------------*/
/*--------------------------------------------------------------------------*/
/// checks the cut a of point y: violated at y (if \p violated), valid on
/// the sample of K

static void check_cut( const std::string & what , const double * a ,
		       const std::vector< double > & y ,
		       const std::vector< std::vector< double > > & sample ,
		       bool violated = true )
{
 const Index k = y.size();
 for( Index i = 0 ; i < k ; ++i )
  expect( std::isfinite( a[ i ] ) , what + ": finite a" );
 if( violated )
  expect( dot( a , y.data() , k ) < 0 , what + ": violated at the point" );
 for( const auto & p : sample ) {
  double scale = 0;
  for( Index i = 0 ; i < k ; ++i )
   scale = std::max( scale , std::abs( a[ i ] * p[ i ] ) );
  expect( dot( a , p.data() , k ) >= - 1e-9 * std::max( 1.0 , scale ) ,
	  what + ": valid on K" );
  }
 }

/*--------------------------------------------------------------------------*/
/* The cut of each cone at points outside it, the degenerate ones included,
 * checked against points sampled in the cone. */

static void test_cuts( void )
{
 std::mt19937 gen( 4711 );
 std::uniform_real_distribution< double > U( -3 , 3 );
 std::uniform_real_distribution< double > P( 0 , 3 );
 double a[ 8 ];

 // second-order cone, k = 4
 std::vector< std::vector< double > > soc;
 for( int i = 0 ; i < 200 ; ++i ) {
  std::vector< double > p( 4 );
  for( int j = 1 ; j < 4 ; ++j )
   p[ j ] = U( gen );
  p[ 0 ] = std::sqrt( p[ 1 ] * p[ 1 ] + p[ 2 ] * p[ 2 ] + p[ 3 ] * p[ 3 ] )
           + ( i % 2 ? P( gen ) : 0 );
  soc.push_back( p );
  }
 for( auto y : std::vector< std::vector< double > >{
       { 1 , 2 , 2 , 1 } , { -1 , 0 , 0 , 0 } , { 0 , 1 , 0 , 0 } } ) {
  assert( SOConeConstraint::dual_cut( y.data() , a , 4 ) );
  check_cut( "SOC" , a , y , soc );
  }
 { std::vector< double > y = { 2 , 1 , 1 , 1 };
   assert( ! SOConeConstraint::dual_cut( y.data() , a , 4 ) ); }

 // rotated, k = 4: 2 u v >= || w ||^2
 std::vector< std::vector< double > > rot;
 for( int i = 0 ; i < 200 ; ++i ) {
  std::vector< double > p( 4 );
  p[ 2 ] = U( gen ); p[ 3 ] = U( gen );
  p[ 1 ] = P( gen ) + 1e-3;
  p[ 0 ] = ( p[ 2 ] * p[ 2 ] + p[ 3 ] * p[ 3 ] ) / ( 2 * p[ 1 ] ) +
           ( i % 2 ? P( gen ) : 0 );
  rot.push_back( p );
  }
 for( auto y : std::vector< std::vector< double > >{
       { 1 , 1 , 2 , 0 } , { 1 , -1 , 0 , 0 } , { 1 , 0 , 1 , 0 } ,
       { -1 , 1 , 0 , 0 } , { 1 , 1e-100 , 1e60 , 0 } ,
       { 1 , 1e200 , 1e-200 , 1e-200 } } ) {
  if( ! RotatedSOConeConstraint::dual_cut( y.data() , a , 4 ) ) {
   expect( RotatedSOConeConstraint::cone_viol( y.data() , 4 ) == 0 ,
	   "rotated: no cut on a violated point" );
   continue;
   }
  check_cut( "rotated" , a , y , rot );
  }

 // exponential: ordinary points, then r / s beyond overflow
 std::vector< std::vector< double > > exc;
 for( int i = 0 ; i < 200 ; ++i ) {
  const double s = P( gen ) + 1e-3;
  const double r = U( gen );
  exc.push_back( { s * std::exp( r / s ) * ( 1 + ( i % 2 ) * P( gen ) ) ,
		   s , r } );
  }
 exc.push_back( { 1 , 0 , -1 } );
 exc.push_back( { 0 , 0 , 0 } );
 // rho in ( 745 , 1400 ): s = e^{c - rho}, t = s e^rho = e^c
 std::uniform_real_distribution< double > R( 745 , 1400 );
 std::uniform_real_distribution< double > C( 0 , 300 );
 std::vector< std::vector< double > > big = exc;
 for( int i = 0 ; i < 200 ; ++i ) {
  const double rho = R( gen ) , c = C( gen );
  const double s = std::exp( c - rho );
  big.push_back( { std::exp( c ) * ( 1 + ( i % 2 ) * P( gen ) ) , s ,
		   rho * s } );
  }
 // rho in ( -1400 , -709 ): t = s e^rho, possibly 0
 std::vector< std::vector< double > > small = exc;
 for( int i = 0 ; i < 200 ; ++i ) {
  const double rho = - R( gen ) , s = P( gen ) + 1e-3;
  small.push_back( { s * std::exp( rho ) , s , rho * s } );
  }
 small.push_back( { 0 , 1 , -1000 } );

 for( auto y : std::vector< std::vector< double > >{
       { 1 , 1 , 1 } , { 0.1 , 1 , -1 } , { 1 , -1 , 0 } ,
       { -1 , 0 , 1 } , { 0 , 0 , 1 } , { 2 , 0 , 1 } } ) {
  assert( ExponentialConeConstraint::dual_cut( y.data() , a ) );
  check_cut( "exp" , a , y , exc );
  }
 for( auto y : std::vector< std::vector< double > >{
       { 1 , 1e-5 , 1e-5 * 1000 } , { 1 , 1 , 800 } } ) {
  assert( ExponentialConeConstraint::dual_cut( y.data() , a ) );
  check_cut( "exp large rho" , a , y , big );
  }
 // e^{- rho} below the smallest normal double, which a_1 is raised to: the
 // cut stays valid, and it is not violated when that a_1 t exceeds s
 { std::vector< double > y = { 1e100 , 1e-300 , 1e-300 * 1300 };
   assert( ExponentialConeConstraint::dual_cut( y.data() , a ) );
   check_cut( "exp rho 1300" , a , y , big , false ); }
 for( auto y : std::vector< std::vector< double > >{
       { -1e-300 , 1 , -1000 } , { -1 , 1 , -800 } } ) {
  assert( ExponentialConeConstraint::dual_cut( y.data() , a ) );
  check_cut( "exp small rho" , a , y , small );
  }
 // e^rho subnormal: the cut t >= 0
 { std::vector< double > y = { -1 , 1 , -800 };
   assert( ExponentialConeConstraint::dual_cut( y.data() , a ) );
   expect( ( a[ 0 ] == 1 ) && ( a[ 1 ] == 0 ) && ( a[ 2 ] == 0 ) ,
	   "exp subnormal cut" ); }

 // r / s overflowing: to - infinity the cut t >= 0, to + infinity that
 // of the closure s = 0
 { std::vector< double > y = { -1 , 1e-300 , -1e10 };
   assert( ExponentialConeConstraint::dual_cut( y.data() , a ) );
   expect( ( a[ 0 ] == 1 ) && ( a[ 1 ] == 0 ) && ( a[ 2 ] == 0 ) ,
	   "exp rho - inf cut" );
   check_cut( "exp rho - inf" , a , y , small ); }
 { std::vector< double > y = { 1 , 1e-310 , 1 };
   assert( ExponentialConeConstraint::dual_cut( y.data() , a ) );
   check_cut( "exp rho + inf" , a , y , big ); }

 // near the largest double: u + v and the norm overflow unless divided by
 // the largest entry; the cut is homogeneous, hence checked on y / 1e308
 std::vector< std::vector< double > > rot3;  // the sample, with k = 3
 for( const auto & p : rot )
  rot3.push_back( { p[ 0 ] , p[ 1 ] , std::hypot( p[ 2 ] , p[ 3 ] ) } );
 for( auto y : std::vector< std::vector< double > >{
       { 1.5e308 , 0.5e308 , 1.3e308 } , { 1e308 , 1e308 , 1.5e308 } } ) {
  expect( RotatedSOConeConstraint::cone_viol( y.data() , 3 ) > 0 ,
	  "rotated: violation near the largest double" );
  assert( RotatedSOConeConstraint::dual_cut( y.data() , a , 3 ) );
  const std::vector< double > ys = { y[ 0 ] / 1e308 , y[ 1 ] / 1e308 ,
				     y[ 2 ] / 1e308 };
  check_cut( "rotated near the largest double" , a , ys , rot3 );
  }

 // an infinite entry would make some entry of a NaN: no cut
 { const double inf = std::numeric_limits< double >::infinity();
   std::vector< double > y = { 0 , inf , 1 , 0 };
   expect( ! SOConeConstraint::dual_cut( y.data() , a , 4 ) ,
	   "SOC: no cut with an infinite entry" );
   y = { 1 , 1 , inf , 0 };
   expect( ! RotatedSOConeConstraint::dual_cut( y.data() , a , 4 ) ,
	   "rotated: no cut with an infinite entry" );
   expect( ! PowerConeConstraint::dual_cut( y.data() , a , 4 , 0.5 ) ,
	   "power: no cut with an infinite entry" );
   y = { inf , 0 , 1 };
   expect( ExponentialConeConstraint::cone_viol( y.data() ) > 0 ,
	   "exp: t infinite, s = 0, r > 0 is violated" );
   expect( ! ExponentialConeConstraint::dual_cut( y.data() , a ) ,
	   "exp: no cut with an infinite entry" ); }

 // power, alpha 0.5 and 0.01
 for( double alpha : { 0.5 , 0.01 , 0.9 } ) {
  std::vector< std::vector< double > > pw;
  for( int i = 0 ; i < 200 ; ++i ) {
   const double x1 = P( gen ) , x2 = P( gen );
   const double g = std::pow( x1 , alpha ) * std::pow( x2 , 1 - alpha );
   const double ang = U( gen );
   const double rr = g * ( i % 2 ? P( gen ) / 3 : 1 );
   pw.push_back( { x1 , x2 , rr * std::cos( ang ) , rr * std::sin( ang ) } );
   }
  pw.push_back( { 0 , 5 , 0 , 0 } );
  pw.push_back( { 5 , 0 , 0 , 0 } );
  for( auto y : std::vector< std::vector< double > >{
	{ 1 , 1 , 2 , 0 } , { 0 , 1 , 1 , 0 } , { 1 , 0 , 1 , 1 } ,
	{ -1 , 1 , 0 , 0 } , { 1 , -1 , 0 , 0 } , { 0 , 0 , 1 , 0 } ,
	{ 1e-300 , 1e300 , 1e200 , 0 } , { 1e300 , 1e-300 , 1e200 , 0 } ,
	{ 0 , 1e-200 , 1e-100 , 0 } } ) {
   const std::string what = "power " + std::to_string( alpha );
   if( ! PowerConeConstraint::dual_cut( y.data() , a , 4 , alpha ) ) {
    expect( PowerConeConstraint::cone_viol( y.data() , 4 , alpha ) == 0 ,
	    what + ": no cut on a violated point" );
    continue;
    }
   check_cut( what , a , y , pw );
   }
  // finite entries whose norm overflows: the cut is homogeneous, hence
  // checked on y / 1e308
  { std::vector< double > y = { 1 , 1 , 1.5e308 , 1.5e308 };
    assert( PowerConeConstraint::dual_cut( y.data() , a , 4 , alpha ) );
    for( auto & yi : y )
     yi /= 1e308;
    check_cut( "power " + std::to_string( alpha ) + ", || w || overflowing" ,
	       a , y , pw ); }
  }

 // the same for the second-order cone, and for the rotated one at v = 0,
 // whose sqrt( 2 ) w would overflow
 { std::vector< double > y = { 1 , 1.5e308 , 1.5e308 , 0 };
   assert( SOConeConstraint::dual_cut( y.data() , a , 4 ) );
   for( auto & yi : y )
    yi /= 1e308;
   check_cut( "SOC, || w || overflowing" , a , y , soc ); }
 { std::vector< double > y = { 1 , 0 , 1.3e308 };
   assert( RotatedSOConeConstraint::dual_cut( y.data() , a , 3 ) );
   for( auto & yi : y )
    yi /= 1e308;
   check_cut( "rotated v = 0, sqrt( 2 ) w overflowing" , a , y , rot3 ); }

 std::cout << "cuts: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* separate() as a member and as a static: the cut ( F^T a )^T x >= - a^T g
 * is violated at x, and with a point inside nothing is returned. */

static void test_separate( void )
{
 ColVariable x , y;
 x.set_value( 0 ); y.set_value( 3 );
 // || ( y ) ||_2 <= x + 1, i.e., y = ( x + 1 , y ) in the SOC
 SOConeConstraint c( nullptr , { & x , & y } ,
		     { { 0 , 0 , 1 } , { 1 , 1 , 1 } } , 2 , { 1 , 0 } );
 LinearFunction::v_coeff_pair coeffs;
 double lhs = 0;
 assert( c.separate( coeffs , lhs ) );
 // a = ( 1 , -1 ): x - y >= -1
 double lin = 0;
 for( auto & [ v , coef ] : coeffs )
  lin += coef * static_cast< ColVariable * >( v )->get_value();
 assert( lin < lhs );
 assert( ( coeffs.size() == 2 ) && ( std::abs( lhs + 1 ) < 1e-12 ) );

 LinearFunction::v_coeff_pair c2;
 double l2 = 0;
 assert( ConeConstraint::separate(
	  c.get_terms() , c.get_constant_term() , c.get_variables() , 2 ,
	  []( const double * yy , double * aa ) {
	   return( SOConeConstraint::dual_cut( yy , aa , 2 ) ); } ,
	  c2 , l2 ) );
 assert( ( c2 == coeffs ) && ( l2 == lhs ) );

 x.set_value( 5 );
 coeffs.clear();
 assert( ! c.separate( coeffs , lhs ) );
 assert( coeffs.empty() );

 SOConeConstraint empty;
 assert( ! empty.separate( coeffs , lhs ) );

 std::cout << "separate: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* quadratic_form() of both cones, evaluated at points inside and outside
 * the cone and compared with the closed formula: for the second-order cone
 * q( x ) = sum_{ i >= 2 } s_i^2 x_i^2 - s_1^2 x_1^2, for the rotated one
 * q( x ) = sum_{ i >= 3 } s_i^2 x_i^2 - 2 s_1 s_2 x_1 x_2 (the bilinear
 * term counted once), the rhs being - || g_w ||^2 in both. */

static void test_quadratic_form( void )
{
 std::vector< ColVariable > x( 3 );
 auto value = [ & ]( QuadFunction * q , std::vector< double > v ) {
  for( std::size_t i = 0 ; i < v.size() ; ++i )
   x[ i ].set_value( v[ i ] );
  q->compute( true );
  return( q->get_value() );
  };
 auto near = []( double a , double b ) {
  return( std::abs( a - b ) <= 1e-12 * std::max( 1.0 , std::abs( b ) ) );
  };

 // second-order cone, s = ( 2 , 1 , 3 ), g_w = ( 1 , 2 )
 Function::FunctionValue rhs = 1;
 auto soc = SOConeConstraint::quadratic_form( { & x[ 0 ] , & x[ 1 ] ,
						 & x[ 2 ] } , { 2 , 1 , 3 } ,
					       { 1 , 2 } , & rhs );
 expect( rhs == -5 , "quadratic_form: SOC rhs" );
 for( const auto & p : std::vector< std::vector< double > >(
			       { { 1 , 0.5 , -0.2 } , { 0.1 , 0.5 , -0.2 } ,
				 { -1 , 2 , 0 } } ) ) {
  const double q = p[ 1 ] * p[ 1 ] + 9 * p[ 2 ] * p[ 2 ] -
		   4 * p[ 0 ] * p[ 0 ];
  expect( near( value( soc , p ) , q ) , "quadratic_form: SOC value" );
  }
 // inside the cone for g_w = 0 and outside for g_w = ( 1 , 2 )
 expect( value( soc , { 1 , 0.5 , -0.2 } ) <= 0 , "quadratic_form: SOC in" );
 expect( value( soc , { 1 , 0.5 , -0.2 } ) > rhs ,
	 "quadratic_form: SOC out with g_w" );
 delete soc;

 // rotated cone, s = ( 2 , 3 , 0.5 ): q = 0.25 x_3^2 - 12 x_1 x_2
 rhs = 1;
 auto rot = RotatedSOConeConstraint::quadratic_form(
		     { & x[ 0 ] , & x[ 1 ] , & x[ 2 ] } , { 2 , 3 , 0.5 } ,
		     {} , & rhs );
 expect( rhs == 0 , "quadratic_form: rotated rhs" );
 for( const auto & p : std::vector< std::vector< double > >(
			       { { 1 , 2 , 4 } , { 0.01 , 0.02 , 4 } ,
				 { -1 , 3 , 0.5 } } ) ) {
  const double q = 0.25 * p[ 2 ] * p[ 2 ] - 12 * p[ 0 ] * p[ 1 ];
  expect( near( value( rot , p ) , q ) , "quadratic_form: rotated value" );
  }
 delete rot;

 // theta r >= c as in the header: ( theta , r ) , s = ( 1/2 , 1 ) and
 // g_w = ( sqrt( c ) ), q = - theta r and rhs = - c
 const double c = 6;
 auto per = RotatedSOConeConstraint::quadratic_form( { & x[ 0 ] , & x[ 1 ] } ,
						     { 0.5 , 1 } ,
						     { std::sqrt( c ) } ,
						     & rhs );
 expect( near( rhs , - c ) , "quadratic_form: perspective rhs" );
 expect( near( value( per , { 2 , 4 } ) , -8 ) ,
	 "quadratic_form: perspective value" );
 expect( value( per , { 2 , 4 } ) <= rhs , "quadratic_form: theta r >= c" );
 expect( value( per , { 2 , 2 } ) > rhs , "quadratic_form: theta r < c" );
 delete per;

 std::cout << "quadratic_form: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The rotated cone as the perspective cut of a quadratic cost: the point
 * ( u , v , w ) = ( z / 2 , p , sqrt( A ) x ) is in K iff z p >= A x^2,
 * and the cut at a point outside, a = ( 1 , || w ||^2 / ( 2 v^2 ) ,
 * - w / v ), has the row of u equal to 1, that of v equal to
 * A ( x / p )^2 / 2 and that of w equal to - sqrt( A ) x / p. On a point
 * where ( w / v )^2 would overflow the cut is a positive multiple of it. */

static void test_perspective( void )
{
 const double A = 3 , x = 2 , p = 0.5;
 std::vector< double > y = { 0.1 / 2 , p , std::sqrt( A ) * x };
 double a[ 3 ];
 assert( RotatedSOConeConstraint::dual_cut( y.data() , a , 3 ) );
 // a = ( 1 , || w ||^2 / ( 2 v^2 ) , - w / v )
 expect( std::abs( a[ 0 ] - 1 ) < 1e-12 , "perspective: row of u" );
 expect( std::abs( a[ 1 ] - A * x * x / ( 2 * p * p ) ) < 1e-9 ,
	 "perspective: row of v" );
 expect( std::abs( a[ 2 ] + std::sqrt( A ) * x / p ) < 1e-9 ,
	 "perspective: row of w" );

 std::vector< double > big = { 1 , 1e-100 , 1e60 };
 assert( RotatedSOConeConstraint::dual_cut( big.data() , a , 3 ) );
 for( int i = 0 ; i < 3 ; ++i )
  expect( std::isfinite( a[ i ] ) , "perspective: finite on overflow" );
 expect( ( a[ 0 ] >= 0 ) && ( a[ 1 ] > 0 ) && ( a[ 2 ] < 0 ) ,
	 "perspective: signs on overflow" );
 // a_3 / a_2 = - 2 v / w, as in ( 1 , w^2 / ( 2 v^2 ) , - w / v )
 expect( std::abs( a[ 2 ] / a[ 1 ] + 2e-160 ) <= 1e-12 * 2e-160 ,
	 "perspective: a multiple of the cut on overflow" );
 expect( dot( a , big.data() , 3 ) < 0 ,
	 "perspective: violated on overflow" );

 std::cout << "perspective: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*---------------------------- THE MODIFICATIONS ---------------------------*/
/*--------------------------------------------------------------------------*/
/* Every setter issues its ConeConstraintMod, with the changes() of its
 * type; eNoMod issues nothing and eDryRun changes nothing. */

static void test_mods( void )
{
 auto block = new AbstractBlock();
 auto solver = new FakeSolver();
 block->register_Solver( solver );
 ColVariable x , y , z , w;
 {
  PowerConeConstraint c( block , { & x , & y , & z } , 0.5 );
  assert( solver->get_Modification_list().empty() );

  c.set_affine_map( { & x , & y , & z } ,
		    { { 0 , 0 , 1 } , { 1 , 1 , 1 } , { 2 , 2 , 2 } } , 3 ,
		    {} );
  c.set_rows( { { 2 , 2 , 3 } } , Range( 2 , 3 ) );
  c.set_rows( { { 1 , 1 , 4 } } , Subset( { 1 } ) );
  c.set_constant_term( { 1 , 2 , 3 } );
  c.set_constant_term( { 5 } , Subset( { 0 } ) );
  c.set_alpha( 0.3 );
  c.add_variables( { & w } );
  c.remove_variable( 3 );
  c.add_variables( { & w } );
  c.remove_variables( Subset( { 3 } ) );

  auto mods = cone_mods( solver );
  const int types[] = { ConeConstraintMod::eChgMap ,
			ConeConstraintMod::eChgRows ,
			ConeConstraintMod::eChgRows ,
			ConeConstraintMod::eChgConst ,
			ConeConstraintMod::eChgConst ,
			ConeConstraintMod::eChgPar ,
			ConeConstraintMod::eAddVars ,
			ConeConstraintMod::eRmvVars ,
			ConeConstraintMod::eAddVars ,
			ConeConstraintMod::eRmvVars };
  assert( mods.size() == 10 );
  for( int i = 0 ; i < 10 ; ++i ) {
   expect( mods[ i ]->type() == types[ i ] ,
	   "Mod type " + std::to_string( i ) );
   expect( mods[ i ]->changes() ==
	   ConeConstraintMod::changes_of( types[ i ] ) ,
	   "Mod changes " + std::to_string( i ) );
   expect( mods[ i ]->cone() == & c , "Mod cone " + std::to_string( i ) );
   }
  assert( std::dynamic_pointer_cast< ConeConstraintModVarsAddd >(
							     mods[ 6 ] ) );
  assert( std::dynamic_pointer_cast< ConeConstraintModVarsRngd >(
							     mods[ 7 ] ) );
  assert( std::dynamic_pointer_cast< ConeConstraintModVarsSbst >(
							     mods[ 9 ] ) );
  assert( ( c.get_constant_term() == v_value( { 5 , 2 , 3 } ) ) &&
	  ( c.get_alpha() == 0.3 ) && ( c.get_num_active_var() == 3 ) );

  // eNoMod: changed, nothing issued
  c.set_alpha( 0.4 , eNoMod );
  c.set_constant_term( {} , Range( 0 , Inf< Index >() ) , eNoMod );
  assert( cone_mods( solver ).empty() );
  assert( ( c.get_alpha() == 0.4 ) && c.get_constant_term().empty() );

  // eDryRun: nothing changes
  c.set_alpha( 0.6 , eDryRun );
  c.set_constant_term( { 1 , 1 , 1 } , Range( 0 , 3 ) , eDryRun );
  c.add_variables( { & w } , eDryRun );
  c.remove_variable( 0 , eDryRun );
  c.set_affine_map( {} , {} , 0 , {} , eDryRun );
  assert( cone_mods( solver ).empty() );
  assert( ( c.get_alpha() == 0.4 ) && c.get_constant_term().empty() &&
	  ( c.get_num_active_var() == 3 ) && ( c.get_dimension() == 3 ) );
  assert( ! listed( w , & c ) );

  // the same alpha issues nothing, a wrong one throws
  c.set_alpha( 0.4 );
  assert( cone_mods( solver ).empty() );
  assert( invalid( [ & ] { c.set_alpha( 1 ); } ) );
  }

 block->unregister_Solvers( true );
 delete block;
 std::cout << "Modification: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*---------------------------- THE ACTIVE STUFF ----------------------------*/
/*--------------------------------------------------------------------------*/
/* The cone is in the active stuff of each of its Variable, once, after
 * every change; a throw (a wrong input, add_active() failing) leaves the
 * active stuff of every Variable as it was. */

static void test_active_stuff( void )
{
 ColVariable x , y , z;
 FailingVariable f;
 {
  SOConeConstraint c( nullptr , { & x , & y } );
  assert( ( listed( x , & c ) == 1 ) && ( listed( y , & c ) == 1 ) );

  c.set_affine_map( { & y , & z } , { { 0 , 0 , 1 } , { 1 , 1 , 1 } } , 2 ,
		    {} );
  assert( ( listed( x , & c ) == 0 ) && ( listed( y , & c ) == 1 ) &&
	  ( listed( z , & c ) == 1 ) );

  // a change of a nonzero k is refused, changing nothing
  assert( invalid( [ & ] {
    c.set_affine_map( { & x } , { { 0 , 0 , 1 } } , 3 , {} ); } ) );
  assert( ( c.get_dimension() == 2 ) && ( listed( x , & c ) == 0 ) &&
	  ( listed( z , & c ) == 1 ) );
  // a wrong map too
  assert( invalid( [ & ] {
    c.set_affine_map( { & x , & x } , {} , 2 , {} ); } ) );
  assert( ( listed( x , & c ) == 0 ) && ( listed( y , & c ) == 1 ) );

  // add_active() failing: nothing registered, the old map kept
  f.fail = true;
  assert( listed( x , & c ) == 0 );
  bool threw = false;
  try {
   c.set_affine_map( { & x , & f } , {} , 2 , {} );
   }
  catch( const std::bad_alloc & ) { threw = true; }
  assert( threw && ( listed( x , & c ) == 0 ) && ( listed( y , & c ) == 1 ) &&
	  ( listed( f , & c ) == 0 ) );
  threw = false;
  try {
   SOConeConstraint d( nullptr , { & x , & f } );
   }
  catch( const std::bad_alloc & ) { threw = true; }
  assert( threw && ( x.get_num_active() == 0 ) );
  f.fail = false;

  c.add_variables( { & x } );
  assert( listed( x , & c ) == 1 );
  c.remove_variables( Range( 0 , 2 ) );
  assert( ( listed( y , & c ) == 0 ) && ( listed( z , & c ) == 0 ) &&
	  ( c.get_num_active_var() == 1 ) );
  // the Term of the removed Variable are gone, the others reindexed
  for( const auto & t : c.get_terms() )
   assert( t.var == 0 );
  }
 assert( ( x.get_num_active() == 0 ) && ( y.get_num_active() == 0 ) &&
	 ( z.get_num_active() == 0 ) );

 // the Variable removed from the Block before their cone
 {
  auto block = new AbstractBlock();
  auto vars = new std::list< ColVariable >( 3 );
  block->add_dynamic_variable( *vars , "x" );
  auto cones = new std::list< SOConeConstraint >( 1 );
  block->add_dynamic_constraint( *cones , "c" );
  v_var vs;
  for( auto & v : *vars )
   vs.push_back( & v );
  cones->front().set_affine_map( std::move( vs ) ,
				 { { 0 , 0 , 1 } , { 1 , 1 , 1 } ,
				   { 2 , 2 , 1 } } , 3 , {} , eNoMod );
  block->remove_dynamic_variable( *vars , vars->begin() , eNoMod , eNoMod );
  assert( cones->front().get_num_active_var() == 2 );
  assert( cones->front().get_terms().size() == 2 );
  for( auto & v : *vars )
   assert( listed( v , & cones->front() ) == 1 );
  delete block;
  delete cones;
  delete vars;
  }

 std::cout << "active stuff: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*-------------------------------- THE DUAL --------------------------------*/
/*--------------------------------------------------------------------------*/
/* The dual of VectorConeConstraint: empty until the first write, which
 * sizes it to k; nullptr zeroes it and keeps it; clear() frees it; a vector
 * of the wrong size is refused. */

static void test_dual( void )
{
 ColVariable x , y , z;
 SOConeConstraint c( nullptr , { & x , & y , & z } );
 assert( c.get_dual().empty() );
 c.set_dual( static_cast< const double * >( nullptr ) );
 assert( c.get_dual().empty() );

 const double d[] = { -1 , 0.5 , 0.5 };
 c.set_dual( d );
 assert( c.get_dual() == v_value( { -1 , 0.5 , 0.5 } ) );
 const double * storage = c.get_dual().data();
 c.set_dual( static_cast< const double * >( nullptr ) );
 assert( ( c.get_dual() == v_value( 3 , 0 ) ) &&
	 ( c.get_dual().data() == storage ) );
 c.set_dual( v_value( { 2 , 1 , 1 } ) );
 assert( ( c.get_dual()[ 0 ] == 2 ) && ( c.get_dual().data() == storage ) );
 c.set_dual( v_value() );
 assert( c.get_dual() == v_value( 3 , 0 ) );
 assert( invalid( [ & ] { c.set_dual( v_value( { 1 , 2 } ) ); } ) );

 // a copy is refused, as for any Constraint
 c.set_dual( d );
 bool threw = false;
 try {
  SOConeConstraint copy( c );
  }
 catch( const std::logic_error & ) { threw = true; }
 assert( threw );

 // clear() frees the dual and does not unregister, which is left here to
 // the test, as a Block does it before clear()-ing
 for( auto v : { & x , & y , & z } )
  v->remove_active( & c );
 c.clear();
 assert( c.get_dual().empty() && ( c.get_dimension() == 0 ) );
 c.set_dual( d );  // k = 0: nothing
 assert( c.get_dual().empty() );

 std::cout << "dual: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*------------------------------- THE GROUPS -------------------------------*/
/*--------------------------------------------------------------------------*/
/* Cones in a std::vector, a boost::multi_array and a dynamic std::list of a
 * Block: the inspection finds their type, the elements by index and their
 * names; a multi_array of rotated cones resizes from empty. */

static void test_groups( void )
{
 auto block = new AbstractBlock();
 auto solver = new FakeSolver();
 block->register_Solver( solver );

 auto xs = new std::vector< ColVariable >( 6 );
 block->add_static_variable( *xs , "x" );

 auto socs = new std::vector< SOConeConstraint >( 2 );
 ( *socs )[ 0 ].set_affine_map( { & ( *xs )[ 0 ] , & ( *xs )[ 1 ] } ,
				{ { 0 , 0 , 1 } , { 1 , 1 , 1 } } , 2 , {} ,
				eNoMod );
 ( *socs )[ 1 ].set_affine_map( { & ( *xs )[ 2 ] } , { { 0 , 0 , 1 } } , 1 ,
				{} , eNoMod );
 block->add_static_constraint( *socs , "soc" );

 auto rots = new boost::multi_array< RotatedSOConeConstraint , 2 >();
 rots->resize( boost::extents[ 0 ][ 0 ] );
 rots->resize( boost::extents[ 1 ][ 2 ] );
 for( auto & r : { & ( *rots )[ 0 ][ 0 ] , & ( *rots )[ 0 ][ 1 ] } )
  r->set_affine_map( { & ( *xs )[ 3 ] , & ( *xs )[ 4 ] } ,
		     { { 0 , 0 , 1 } , { 1 , 1 , 1 } } , 2 , {} , eNoMod );
 block->add_static_constraint( *rots , "rot" );

 auto exps = new std::list< ExponentialConeConstraint >();
 block->add_dynamic_constraint( *exps , "exp" );

 const auto & sg = block->get_static_constraint_groups();
 const auto & dg = block->get_dynamic_constraint_groups();
 assert( inspection::cone_kind_of( *sg[ 0 ] ) == ConeConstraint::eSOCone );
 assert( inspection::cone_kind_of( *sg[ 1 ] ) ==
	 ConeConstraint::eRotatedSOCone );
 assert( inspection::cone_kind_of( *dg[ 0 ] ) == ConeConstraint::eExpCone );
 int n = 0;
 assert( inspection::for_each_cone( *dg[ 0 ] , [ & n ]( auto & ) { ++n; } ) );
 assert( n == 0 );
 assert( inspection::for_each_cone( *sg[ 1 ] , [ & n ]( auto & ) { ++n; } ) );
 assert( n == 2 );
 assert( sg[ 0 ]->elements_are< ConeConstraint >() &&
	 sg[ 0 ]->elements_are< VectorConeConstraint >() );

 // a batch of cones added to the dynamic group: one Modification
 solver->get_Modification_list().clear();
 std::list< ExponentialConeConstraint > more( 2 );
 for( auto & e : more )
  e.set_affine_map( { & ( *xs )[ 0 ] , & ( *xs )[ 1 ] , & ( *xs )[ 5 ] } ,
		    { { 0 , 0 , 1 } , { 1 , 1 , 1 } , { 2 , 2 , 1 } } , 3 ,
		    {} , eNoMod );
 block->add_dynamic_constraints( *exps , more );
 assert( ( exps->size() == 2 ) &&
	 ( solver->get_Modification_list().size() == 1 ) );
 solver->get_Modification_list().clear();

 // the elements by identifier, and their names
 assert( inspection::get_Constraint( block , { 1 , 1 } ) ==
	 & ( *rots )[ 0 ][ 1 ] );
 assert( inspection::get_Constraint( block , { 2 , 1 } ) ==
	 & exps->back() );
 int named = 0;
 assert( inspection::for_each_named_as< SOConeConstraint >( *sg[ 0 ] ,
		 [ & named ]( const std::string & , auto & ) { ++named; } ) );
 assert( named == 2 );

 // the Block finds them feasible or not
 for( auto & v : *xs )
  v.set_value( 1 );
 ( *xs )[ 5 ].set_value( -1 );  // 1 >= e^{-1}
 assert( block->is_feasible() );
 ( *xs )[ 2 ].set_value( -1 );
 assert( ! block->is_feasible() );

 block->unregister_Solvers( true );
 delete block;
 delete exps;
 delete rots;
 delete socs;
 delete xs;
 std::cout << "groups: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A class derived from a cone of the core is a cone for every site: the
 * inspection gives its kind, write_lp() refuses it, and a
 * RowConstraintSolution keeps the duals of a static group of it. An empty
 * group of it says nothing, as for BaseGroup::elements_are(), and a
 * RowConstraintSolution refuses it, as it refuses the cells of a dynamic
 * group of it, which it cannot walk; print() names the cones of a dynamic
 * or jagged group of it as those of a group of the core. */

class MyCone : public SOConeConstraint {};

static void test_derived( void )
{
 auto block = new AbstractBlock();
 auto xs = new std::vector< ColVariable >( 3 );
 block->add_static_variable( *xs , "x" );

 auto mine = new std::vector< MyCone >( 2 );
 for( auto & c : *mine )
  c.set_affine_map( { & ( *xs )[ 0 ] , & ( *xs )[ 1 ] , & ( *xs )[ 2 ] } ,
		    { { 0 , 0 , 1 } , { 1 , 1 , 1 } , { 2 , 2 , 1 } } , 3 ,
		    {} , eNoMod );
 block->add_static_constraint( *mine , "mine" );

 const auto & sg = block->get_static_constraint_groups();
 assert( inspection::cone_kind_of( *sg[ 0 ] ) == ConeConstraint::eSOCone );
 int n = 0;
 assert( inspection::for_each_cone( *sg[ 0 ] ,
				    [ & n ]( auto & ) { ++n; } ) );
 assert( n == 2 );

 bool thrown = false;
 try {
  std::ostringstream lp;
  block->write_lp( lp );
  }
 catch( const std::invalid_argument & e ) {
  thrown = std::string( e.what() ).find( "second-order cone" ) !=
           std::string::npos;
  }
 expect( thrown , "derived: write_lp() refuses the cone" );

 const std::vector< double > d0 = { 1 , -0.5 , 0.25 } , d1 = { 2 , 0 , 0 };
 ( *mine )[ 0 ].set_dual( d0 );
 ( *mine )[ 1 ].set_dual( d1 );
 RowConstraintSolution duals;
 duals.read( block );
 const auto & sgk = duals.get_static_cone_kinds();
 expect( ( sgk.size() == 1 ) && ( sgk[ 0 ] == ConeConstraint::eSOCone ) ,
	 "derived: the kind in the Solution" );
 for( auto & c : *mine )
  c.set_dual( static_cast< const double * >( nullptr ) );
 duals.write( block );
 expect( ( ( *mine )[ 0 ].get_dual() == d0 ) &&
	 ( ( *mine )[ 1 ].get_dual() == d1 ) ,
	 "derived: the duals written back" );

 // a dynamic group of it, not empty: its cells cannot be walked
 auto dyn = new std::list< MyCone >( 1 );
 dyn->front().set_affine_map( { & ( *xs )[ 0 ] } , { { 0 , 0 , 1 } } , 1 ,
			      {} , eNoMod );
 block->add_dynamic_constraint( *dyn , "dyn" );
 thrown = false;
 try {
  RowConstraintSolution more;
  more.read( block );
  }
 catch( const std::logic_error & ) {
  thrown = true;
  }
 expect( thrown , "derived: the cells of a dynamic group are refused" );

 // print() names each cone of a dynamic or jagged group of it, as for a
 // cone of the core, and is_feasible() and is_correct() take them too
 auto one = [ & ]( MyCone & c ) {
  c.set_affine_map( { & ( *xs )[ 0 ] } , { { 0 , 0 , 1 } } , 1 , {} ,
		    eNoMod );
  };
 dyn->emplace_back();
 one( dyn->back() );
 auto jag = new std::vector< std::vector< MyCone > >( 3 );
 ( *jag )[ 0 ].resize( 1 );
 ( *jag )[ 2 ].resize( 2 );
 for( auto & cell : *jag )
  for( auto & c : cell )
   one( c );
 block->add_static_constraint( *jag , "jag" );
 {
  std::ostringstream out;
  block->print( out , 1 );
  const auto text = out.str();
  for( const char * name : { "mine[ 1 ]" , "dyn[ 0 ]" , "dyn[ 1 ]" ,
			     "jag[ 0 ][ 0 ]" , "jag[ 2 ][ 0 ]" ,
			     "jag[ 2 ][ 1 ]" } )
   expect( text.find( std::string( name ) + ": " ) != std::string::npos ,
	   std::string( "derived: print() names " ) + name );
  expect( text.find( "jag[ 1 ][ 0 ]" ) == std::string::npos ,
	  "derived: print() skips the empty cell" );
  }
 block->is_feasible();
 block->is_correct();

 // an empty group of it
 auto other = new AbstractBlock();
 auto none = new std::vector< MyCone >();
 other->add_static_constraint( *none , "none" );
 assert( inspection::cone_kind_of(
			 *other->get_static_constraint_groups()[ 0 ] ) == -1 );
 assert( ! inspection::for_each_cone(
			 *other->get_static_constraint_groups()[ 0 ] ,
			 []( auto & ) {} ) );
 thrown = false;
 try {
  RowConstraintSolution empty;
  empty.read( other );
  }
 catch( const std::logic_error & ) {
  thrown = true;
  }
 expect( thrown , "derived: an empty group is refused" );

 delete other;
 delete none;
 delete block;
 delete dyn;
 delete jag;
 delete mine;
 delete xs;
 std::cout << "derived: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

int main( void )
{
 test_affine_map();
 test_compute();
 test_violations();
 test_cuts();
 test_separate();
 test_perspective();
 test_quadratic_form();
 test_mods();
 test_active_stuff();
 test_dual();
 test_groups();
 test_derived();

 if( n_failed ) {
  std::cout << n_failed << " checks FAILED" << std::endl;
  return( 1 );
  }

 std::cout << "All tests passed!!" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File tests_ConeConstraint.cpp -------------------*/
/*--------------------------------------------------------------------------*/
