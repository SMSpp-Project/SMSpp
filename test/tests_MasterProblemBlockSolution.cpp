/*--------------------------------------------------------------------------*/
/*-------------- File tests_MasterProblemBlockSolution.cpp -----------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for MasterProblemBlockSolution, the Solution of a
 * MasterProblemBlock.
 *
 * The dual form of a master problem with two hard and two easy components,
 * and the primal form of one with the former only, is given a solution,
 * which is saved; then it is given another one, and the one saved is
 * written back. All the results of the master (the step,
 * the aggregated linearizations, the values of the model, the multipliers)
 * and the primal and dual solution of the inner Block of the easy components
 * have to be again those of the first. This is done
 *
 * - with the easy components in the master as they are and through a copy of
 *   their inner Block [see MasterProblemBlock::use_easy_mirrors()];
 *
 * - with each type of Configuration of MasterProblemBlock::get_Solution(),
 *   checking that what is not to be saved is not written, and that the
 *   wrong ones are refused;
 *
 * - out of a clone, a scaled one, a sum and what is read back from a netCDF
 *   file;
 *
 * - by a clone and by what is read back from a netCDF file that read the
 *   master again, which have to save what the Solution they come from saves,
 *   also of the copy of the inner Block;
 *
 * - with the components written one at a time;
 *
 * - with the primal solution of the easy components divided by the mass
 *   lambda of the master [see MasterProblemBlockSolution::kEasyUnit].
 *
 * The values of the model of the easy components at a point other than
 * that of the master are checked too.
 *
 * The values are chosen by the test, no Solver being needed; given as
 * argument the name of one, the solutions are those it finds.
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

#include "AbstractBlock.h"
#include "CDASolver.h"
#include "ColRowSolution.h"
#include "FRealObjective.h"
#include "FRowConstraint.h"
#include "LagBFunction.h"
#include "LinearFunction.h"
#include "MasterProblemBlock.h"
#include "OneVarConstraint.h"

#include <cmath>
#include <cstdio>
#include <iostream>
#include <memory>
#include <random>
#include <vector>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using MPB = MasterProblemBlock;
using MPBS = MasterProblemBlockSolution;
using Vec = std::vector< double >;
using Cfg = Configuration *;
using IntCfg = SimpleConfiguration< int >;
using PairCfg = SimpleConfiguration< std::pair< int , Cfg > >;
using ListCfg = SimpleConfiguration< std::vector< std::pair< int , Cfg > > >;
using MapCfg = SimpleConfiguration< std::map< std::string , Cfg > >;

/*--------------------------------------------------------------------------*/
/*------------------------------- GLOBALS ----------------------------------*/
/*--------------------------------------------------------------------------*/

static std::mt19937 rng( 1 );

static std::string solver;  ///< the name of the Solver, if any

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/

/// a Block that takes no size Variable, hence that the master has to copy

class PlainBlock : public AbstractBlock
{
 public:
 using AbstractBlock::AbstractBlock;
 bool set_size_variable( Variable * , ModParam ) override { return( false ); }
 };

/*--------------------------------------------------------------------------*/
/// two Variable x in [ 0 , 2 ] with x_1 + x_2 <= 3, and max { ( c + y ) x };
/// if sized, the inner Block owns a size Variable tau and has the rows
/// 0 <= x_j <= 2 tau and x_1 + x_2 <= 3 tau

struct Easy {
 AbstractBlock * inner;
 std::vector< ColVariable > * x;
 std::unique_ptr< LagBFunction > lbf;

 Easy( std::vector< ColVariable > & y , double c , bool copied ,
       bool sized = false ) {
  using LF = LinearFunction;
  inner = copied ? new PlainBlock() : new AbstractBlock();
  x = new std::vector< ColVariable >( 2 );
  inner->add_static_variable( *x , "x" );
  ColVariable * tau = nullptr;
  if( sized ) {
   tau = new ColVariable();
   inner->add_static_variable( *tau , "tau" );
   inner->set_owned_size_variable( tau );
   auto box = new std::vector< FRowConstraint >( 2 );
   inner->add_static_constraint( *box , "box" );
   for( int j : { 0 , 1 } ) {
    ( *box )[ j ].set_function( new LF( LF::v_coeff_pair{
                          { & ( *x )[ j ] , 1 } , { tau , -2 } } ) , eNoMod );
    ( *box )[ j ].set_lhs( - Inf< double >() , eNoMod );
    ( *box )[ j ].set_rhs( 0 , eNoMod );
    }
   auto pos = new std::vector< BoxConstraint >( 2 );
   inner->add_static_constraint( *pos , "pos" );
   for( int j : { 0 , 1 } ) {
    ( *pos )[ j ].set_variable( & ( *x )[ j ] , eNoMod );
    ( *pos )[ j ].set_lhs( 0 , eNoMod );
    ( *pos )[ j ].set_rhs( Inf< double >() , eNoMod );
    }
   }
  else {
   auto box = new std::vector< BoxConstraint >( 2 );
   inner->add_static_constraint( *box , "box" );
   for( int j : { 0 , 1 } ) {
    ( *box )[ j ].set_variable( & ( *x )[ j ] , eNoMod );
    ( *box )[ j ].set_lhs( 0 , eNoMod );
    ( *box )[ j ].set_rhs( 2 , eNoMod );
    }
   }
  auto row = new FRowConstraint();
  inner->add_static_constraint( *row , "row" );
  LF::v_coeff_pair sum{ { & ( *x )[ 0 ] , 1 } , { & ( *x )[ 1 ] , 1 } };
  if( tau )
   sum.emplace_back( tau , -3 );
  row->set_function( new LF( std::move( sum ) ) , eNoMod );
  row->set_lhs( - Inf< double >() , eNoMod );
  row->set_rhs( tau ? 0 : 3 , eNoMod );
  auto obj = new FRealObjective( inner , new LF(
     LF::v_coeff_pair{ { & ( *x )[ 0 ] , c } , { & ( *x )[ 1 ] , 1 } } ) );
  obj->set_sense( Objective::eMax , eNoMod );
  inner->set_objective( obj , eNoMod );

  lbf = std::make_unique< LagBFunction >( inner );
  LagBFunction::v_dual_pair dp;
  for( int j : { 0 , 1 } )
   dp.emplace_back( & y[ j ] , new LF( LF::v_coeff_pair{
                                               { & ( *x )[ j ] , 1 } } ) );
  lbf->set_dual_pairs( std::move( dp ) );
  }
 };

/*--------------------------------------------------------------------------*/
/// the master problem: the components 0 and 2 are hard, 1 and 3 are easy
/** In the primal form there are the two hard components only. */

struct Master {
 std::vector< ColVariable > y;
 std::vector< Easy > easy;
 MPB m;
 CDASolver * slv = nullptr;

 explicit Master( bool copied , bool primal = false , bool sized = false )
  : y( 2 ) {
  if( primal )
   m.configure( true , 6 , 2 , 2 , {} );
  else {
   easy.emplace_back( y , -1.5 , copied , sized );
   easy.emplace_back( y , 0.5 , copied , sized );
   m.use_easy_mirrors( copied );
   // the dual form has the sense of the inner Block, not of the components
   m.configure( false , 6 , 2 , 2 , { easy[ 0 ].lbf.get() ,
                                      easy[ 1 ].lbf.get() } , {} ,
                MPB::kProximal , false , { false , true , false , true } );
   }
  m.generate_abstract_variables();
  m.generate_abstract_constraints();
  m.generate_objective();
  for( int k : { 0 , 1 } ) {  // a slot is of one component only
   m.add_cut( k , 3 * k , { 1.0 + k , -1 } , 1 );
   m.add_cut( k , 3 * k + 1 , { -1 , 2.0 - k } , 0 );
   m.add_cut( k , 3 * k + 2 , { -2 , -1 } , 2 );
   }
  assert( m.get_bundle_size( 0 ) == 3 );
  assert( m.get_bundle_size( 1 ) == 3 );
  if( ! solver.empty() ) {
   slv = dynamic_cast< CDASolver * >( Solver::new_Solver( solver ) );
   assert( slv );
   m.register_Solver( slv );
   }
  move( 0 );
  }

 /// another centre and t, and another solution
 void move( int h ) {
  m.set_reference( { h ? 1.5 : 0 , h ? -1 : 0.5 } ,
                   { 2.0 + h , 3.0 - h } , h ? 0.2 : 1 );
  if( slv ) {
   const auto rc = slv->compute();
   assert( rc == Solver::kOK );
   slv->get_var_solution( nullptr );
   slv->get_dual_solution( nullptr );
   }
  else
   scramble( & m );
  }

 /// random values all over the tree
 static void scramble( Block * b ) {
  std::uniform_real_distribution< double > rnd( 0.1 , 1 );
  auto var = [ & rnd ]( Variable & v ) {
   auto & x = static_cast< ColVariable & >( v );
   if( ! x.is_fixed() )  // as lambda is if a component is not scaled
    x.set_value( rnd( rng ) );
   };
  auto cns = [ & rnd ]( Constraint & c ) {
   static_cast< RowConstraint & >( c ).set_dual( rnd( rng ) ); };
  for( auto & g : b->get_static_variable_groups() )
   g->for_each( var );
  for( auto & g : b->get_dynamic_variable_groups() )
   g->for_each( var );
  for( auto & g : b->get_static_constraint_groups() )
   g->for_each( cns );
  for( auto & g : b->get_dynamic_constraint_groups() )
   g->for_each( cns );
  for( auto s : b->get_nested_Blocks() )
   scramble( s );
  }

 void scramble_all( void ) {
  scramble( & m );
  for( auto & e : easy )
   scramble( e.inner );
  }

 /// the reference and t of the solution saved are to be put back too
 void back( void ) { m.set_reference( { 0 , 0.5 } , { 2 , 3 } , 1 ); }

 /// all that the master gives of the hard components and of itself
 Vec own( void ) {
  Vec r = m.get_z_vector();
  auto add = [ & r ]( const Vec & v ) {
   r.insert( r.end() , v.begin() , v.end() ); };
  add( m.get_d_vector() );
  add( { m.get_lambda() , m.get_r() , m.get_step_scale() } );
  for( int k : { 0 , 1 } ) {
   add( m.get_thetas( k ) );
   r.push_back( m.get_gamma( k ) );
   }
  return( r );
  }

 /// the results that depend on the easy components as well
 Vec all( void ) {
  auto r = own();
  Vec v;
  m.get_model_values( v );
  r.insert( r.end() , v.begin() , v.end() );
  for( int k = -1 ; k < int( v.size() ) - 1 ; ++k )
   r.push_back( m.get_FiBLambda( k ) );
  r.push_back( m.get_aggregated_alpha() );
  return( r );
  }

 /// the solution of the inner Block of the h-th easy component
 Vec inner( int h , bool dual ) {
  Vec r;
  if( dual )
   for( auto & g : easy[ h ].inner->get_static_constraint_groups() )
    g->for_each( [ & r ]( Constraint & c ) {
     r.push_back( static_cast< RowConstraint & >( c ).get_dual() ); } );
  else
   for( auto & x : *easy[ h ].x )
    r.push_back( x.get_value() );
  return( r );
  }
 };

/*--------------------------------------------------------------------------*/
/*------------------------------- FUNCTIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

static bool same( const Vec & a , const Vec & b , double f = 1 )
{
 if( a.size() != b.size() )
  return( false );
 for( std::size_t i = 0 ; i < a.size() ; ++i )
  if( ( std::isfinite( a[ i ] ) != std::isfinite( b[ i ] ) ) ||
      ( std::isfinite( a[ i ] ) &&
        ( std::abs( a[ i ] - f * b[ i ] ) >
          1e-9 * std::max( 1.0 , std::abs( a[ i ] ) ) ) ) )
   return( false );
 return( true );
 }

/*--------------------------------------------------------------------------*/

/// f() throws an exception
template< class F >
static bool refused( F && f )
{
 try { f(); }
 catch( const std::exception & ) { return( true ); }
 return( false );
 }

/*--------------------------------------------------------------------------*/

/// everything saved, then written back by the Solution that via() makes
template< class F >
static void round_trip( bool copied , F && via , bool primal = false )
{
 Master M( copied , primal );
 Vec in[ 2 ][ 2 ];
 const int n = int( M.easy.size() );
 if( copied )  // what is in the inner Block is of no account
  for( int h = 0 ; h < n ; ++h ) {
   M.scramble( M.easy[ h ].inner );
   for( int d : { 0 , 1 } )
    in[ h ][ d ] = M.inner( h , d );
   }

 const auto res = M.all();
 std::unique_ptr< Solution > sol( M.m.get_Solution( nullptr , false ) );
 assert( same( M.all() , res ) );  // saving it changes nothing
 for( int h = 0 ; h < n ; ++h )
  for( int d : { 0 , 1 } ) {
   assert( ! same( M.inner( h , d ) , in[ h ][ d ] ) );
   in[ h ][ d ] = M.inner( h , d );
   assert( ! in[ h ][ d ].empty() );
   }

 M.move( 1 );
 assert( ! same( M.all() , res ) );
 for( auto & e : M.easy )
  M.scramble( e.inner );

 std::unique_ptr< Solution > other( via( M , sol.get() ) );
 M.back();
 other->write( & M.m );
 assert( same( M.all() , res ) );
 for( int h = 0 ; h < n ; ++h )
  for( int d : { 0 , 1 } )
   assert( same( M.inner( h , d ) , in[ h ][ d ] ) );
 }

/*--------------------------------------------------------------------------*/

/// only what is asked for is saved and written
static void test_parts( bool copied )
{
 // the Configuration of the easy components, and which ones are saved
 IntCfg both( 2 );  // of an AbstractBlock: a ColRowSolution
 ListCfg list;
 list.f_value = { { 3 , nullptr } , { 0 , nullptr } };
 MapCfg map;
 map.f_value[ "AbstractBlock" ] = both.clone();  // it is deleted by map
 MapCfg none;
 none.f_value[ "NoSuchBlock" ] = nullptr;
 MapCfg star;
 star.f_value[ "*" ] = nullptr;

 struct Case { Cfg cfg; bool easy[ 2 ]; bool by_inner; };
 for( const auto & c : { Case{ nullptr , { true , true } , false } ,
                         Case{ & both , { true , true } , true } ,
                         Case{ & list , { false , true } , false } ,
                         Case{ & map , { true , true } , true } ,
                         Case{ & none , { false , false } , false } ,
                         Case{ & star , { true , true } , false } } )
  for( int what = 0 ; what < 16 ; ++what ) {
   Master M( copied );
   PairCfg pc;
   pc.f_value = { what , c.cfg };
   std::unique_ptr< Solution > sol( M.m.get_Solution( & pc , true ) );
   pc.f_value.second = nullptr;  // the Configuration is of the caller
   sol->read( & M.m );
   auto mpbs = dynamic_cast< MPBS * >( sol.get() );
   assert( mpbs && ( mpbs->get_what() == what ) );

   // the inner Block have the solution of the copy only if it is read
   Vec in[ 2 ][ 2 ];
   bool saved[ 2 ][ 2 ];
   for( int h : { 0 , 1 } ) {
    const bool any = c.easy[ h ] && ( what & 12 );
    assert( ( mpbs->get_easy_Solution( 2 * h + 1 ) != nullptr ) == any );
    assert( ! mpbs->get_easy_Solution( 2 * h ) );
    for( int d : { 0 , 1 } ) {
     in[ h ][ d ] = M.inner( h , d );
     saved[ h ][ d ] = any && ( c.by_inner || ( what & ( d ? 8 : 4 ) ) );
     }
    }

   const auto own = M.own();
   M.scramble_all();
   Vec after[ 2 ][ 2 ];
   for( int h : { 0 , 1 } )
    for( int d : { 0 , 1 } )
     after[ h ][ d ] = M.inner( h , d );
   sol->write( & M.m );

   // with the list the hard component 2 is not saved
   assert( same( M.own() , own ) ==
           ( ( ( what & 3 ) == 3 ) && ( c.cfg != & list ) ) ||
           ( what & 1 ) );
   for( int h : { 0 , 1 } )
    for( int d : { 0 , 1 } )
     assert( same( M.inner( h , d ) , saved[ h ][ d ] ? in[ h ][ d ]
                                                      : after[ h ][ d ] ) );
   }
 }

/*--------------------------------------------------------------------------*/

/// a clone and what is read back from a netCDF file read the master as the
/// Solution they come from: with kEasyPrimal only and the Configuration of
/// the inner Block, which asks for the dual solution too, both are brought
/// from the copy of the inner Block into the latter
static void test_read_again( bool copied )
{
 IntCfg both( 2 );  // of an AbstractBlock: a ColRowSolution
 for( bool file : { false , true } ) {
  Master M( copied );
  PairCfg pc;
  pc.f_value = { MPBS::kEasyPrimal , &both };
  std::unique_ptr< Solution > sol( M.m.get_Solution( &pc , false ) );
  pc.f_value.second = nullptr;  // the Configuration is of the caller

  Vec in[ 2 ][ 2 ];
  for( int h : { 0 , 1 } )
   for( int d : { 0 , 1 } )
    in[ h ][ d ] = M.inner( h , d );

  std::unique_ptr< Solution > other;
  if( file ) {
   const std::string fn = "MasterProblemBlockSolution_again.nc4";
   sol->serialize( fn );
   other.reset( Solution::deserialize( fn ) );
   std::remove( fn.c_str() );
   }
  else
   other.reset( sol->clone() );

  // what is in the inner Block is of no account if it is copied, and the
  // master has the same solution as when sol has read it
  if( copied )
   for( auto & e : M.easy )
    M.scramble( e.inner );
  other->read( &M.m );
  M.scramble_all();
  other->write( &M.m );
  for( int h : { 0 , 1 } )
   for( int d : { 0 , 1 } )
    assert( same( M.inner( h , d ) , in[ h ][ d ] ) );
  }
 }

/*--------------------------------------------------------------------------*/

/// the components one at a time
static void test_one( bool copied )
{
 Master M( copied );
 std::unique_ptr< MPBS > sol( static_cast< MPBS * >(
                                     M.m.get_Solution( nullptr , false ) ) );
 const auto th = M.m.get_thetas( 1 );
 const auto x = M.inner( 0 , false );
 const auto dx = M.inner( 0 , true );
 M.scramble_all();
 const auto th0 = M.m.get_thetas( 0 );
 const auto x1 = M.inner( 1 , false );

 assert( sol->write( & M.m , 1 ) );
 assert( same( M.inner( 0 , false ) , x ) );
 assert( same( M.inner( 0 , true ) , dx ) );
 assert( same( M.inner( 1 , false ) , x1 ) );
 assert( ! same( M.m.get_thetas( 1 ) , th ) );

 assert( sol->write( & M.m , 2 ) );
 assert( same( M.m.get_thetas( 1 ) , th ) );
 assert( same( M.m.get_thetas( 0 ) , th0 ) );

 assert( ! sol->write( & M.m , 4 ) );

 // the other form has as many hard components but no easy one
 Master P( false , true );
 assert( ! sol->write( & P.m , 0 ) );
 assert( refused( [ & ]() { sol->write( & P.m ); } ) );
 sol->read( & P.m );
 assert( sol->write( & P.m , 0 ) && ( ! sol->write( & P.m , 2 ) ) );
 assert( ! MPBS().write( & M.m , 0 ) );
 }

/*--------------------------------------------------------------------------*/

/// the value of the model of an easy component at a point other than d* is
/// that of the solution of the master there: d*[ 0 ] moved by delta moves
/// it by delta x_0 / lambda, with the sign of the units of the master
static void test_model_moved( bool copied )
{
 Master M( copied );
 // reading the solution brings that of the copy into the inner Block
 std::unique_ptr< Solution > sol( M.m.get_Solution( nullptr , false ) );
 const double lambda = M.m.get_lambda();
 auto d = M.m.get_d_vector();
 Vec v0 , v1;
 M.m.get_model_values( v0 , d );
 const double delta = 0.5;
 d[ 0 ] += delta;
 M.m.get_model_values( v1 , d );
 for( int h : { 0 , 1 } ) {
  const int k = 2 * h + 1;
  assert( same( { v0[ k ] } , { M.m.get_FiBLambda( k ) } ) );
  assert( same( { std::abs( v1[ k ] - v0[ k ] ) } ,
                { delta * M.inner( h , false )[ 0 ] / lambda } ) );
  }
 }

/*--------------------------------------------------------------------------*/

/// with kEasyUnit the primal solution of the easy components is divided by
/// lambda, which is not 1, and the copy of the inner Block, if any, gets
/// the values of the master back; the dual solution is not divided
static void test_unit( bool copied , bool sized )
{
 IntCfg both( 2 );  // of an AbstractBlock: a ColRowSolution
 for( bool file : { false , true } )
  for( Cfg cfg : { Cfg( nullptr ) , Cfg( & both ) } ) {
   Master M( copied , false , sized );
   const double lambda = M.m.get_lambda();
   assert( ( lambda > 0 ) && ( lambda != 1 ) );
   PairCfg pc;
   pc.f_value = { MPBS::kAll | MPBS::kEasyUnit , cfg };
   std::unique_ptr< Solution > sol( M.m.get_Solution( & pc , false ) );
   pc.f_value.second = nullptr;  // the Configuration is of the caller

   // reading changes nothing: the inner Block hold lambda u^k
   const auto res = M.all();
   Vec in[ 2 ][ 2 ];
   for( int h : { 0 , 1 } )
    for( int d : { 0 , 1 } )
     in[ h ][ d ] = M.inner( h , d );

   if( file ) {
    const std::string fn = "MasterProblemBlockSolution_unit.nc4";
    sol->serialize( fn );
    sol.reset( Solution::deserialize( fn ) );
    std::remove( fn.c_str() );
    assert( static_cast< MPBS * >( sol.get() )->get_what() &
            MPBS::kEasyUnit );
    }

   M.scramble_all();
   sol->write( & M.m );
   for( int h : { 0 , 1 } ) {
    assert( same( M.inner( h , false ) , in[ h ][ 0 ] , 1 / lambda ) );
    assert( same( M.inner( h , true ) , in[ h ][ 1 ] ) );
    }

   // the master reads lambda u^k from the copy; without it, its Variable
   // are those of the inner Block, which hold u^k until write_sized()
   const auto mpbs = static_cast< MPBS * >( sol.get() );
   if( ! copied ) {
    assert( ! same( M.all() , res ) );
    mpbs->write_sized( & M.m );
    for( int h : { 0 , 1 } )
     assert( same( M.inner( h , false ) , in[ h ][ 0 ] ) );
    }
   assert( same( M.all() , res ) );
   mpbs->write_sized( & M.m );  // nothing changes
   assert( same( M.all() , res ) );
   }
 }

/*--------------------------------------------------------------------------*/

/// what is wrong is refused, what only is odd is not
static void test_wrong( void )
{
 Master M( false );
 AbstractBlock other;
 assert( refused( [ & ]() { MPBS().read( & other ); } ) );
 assert( refused( [ & ]() { MPBS().write( & other ); } ) );

 SimpleConfiguration< double > d( 1 );
 assert( refused( [ & ]() { delete M.m.get_Solution( & d ); } ) );
 for( const auto & v : { std::vector< std::pair< int , Cfg > >{
                                         { 4 , nullptr } } ,
                         { { -1 , nullptr } } ,
                         { { 1 , nullptr } , { 1 , nullptr } } } ) {
  ListCfg list;
  list.f_value = v;
  assert( refused( [ & ]() { MPBS( 15 , & list ).read( & M.m ); } ) );
  list.f_value.clear();
  }

 // an inner Block may have no Constraint: its dual solution is empty
 AbstractBlock * inner = new AbstractBlock();
 auto x = new ColVariable();
 inner->add_static_variable( *x , "x" );
 auto obj = new FRealObjective( inner , new LinearFunction(
                            LinearFunction::v_coeff_pair{ { x , 1 } } ) );
 obj->set_sense( Objective::eMax , eNoMod );
 inner->set_objective( obj , eNoMod );
 LagBFunction lbf( inner );
 std::vector< ColVariable > y( 1 );
 LagBFunction::v_dual_pair dp;
 dp.emplace_back( & y[ 0 ] , new LinearFunction(
                            LinearFunction::v_coeff_pair{ { x , 1 } } ) );
 lbf.set_dual_pairs( std::move( dp ) );
 MPB m;
 m.configure( false , 1 , 1 , 0 , { & lbf } , {} , MPB::kProximal , true ,
              { true } );
 m.generate_abstract_variables();
 m.generate_abstract_constraints();
 m.generate_objective();
 x->set_value( 3 );
 MPBS sol;
 sol.read( & m );
 x->set_value( 1 );
 sol.write( & m );
 assert( x->get_value() == 3 );
 }

/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 if( argc > 1 )
  solver = argv[ 1 ];

 for( bool copied : { false , true } ) {
  const std::string what = copied ? "copied inner Block, " : "inner Block, ";

  round_trip( copied , []( Master & , Solution * s ) {
   return( s->clone() ); } );
  std::cout << what << "clone: OK" << std::endl;

  round_trip( copied , []( Master & , Solution * s ) {
   std::unique_ptr< Solution > h( s->scale( 0.25 ) );
   h->sum( s , 0.75 );
   return( h.release() ); } );
  std::cout << what << "scale and sum: OK" << std::endl;

  round_trip( copied , []( Master & M , Solution * s ) {
   const std::string fn = "MasterProblemBlockSolution_test.nc4";
   s->serialize( fn );
   auto r = Solution::deserialize( fn );
   std::remove( fn.c_str() );
   assert( dynamic_cast< MPBS * >( r ) );
   assert( static_cast< MPBS * >( r )->get_what() == MPBS::kAll );
   // it can also save another solution, with the same components
   std::unique_ptr< Solution > c( r->clone() );
   c->read( & M.m );
   return( r ); } );
  std::cout << what << "netCDF: OK" << std::endl;

  if( solver.empty() ) {  // these change the values at will
   test_parts( copied );
   std::cout << what << "parts: OK" << std::endl;
   test_one( copied );
   std::cout << what << "one component: OK" << std::endl;
   test_read_again( copied );
   std::cout << what << "read by a clone and from netCDF: OK" << std::endl;
   test_model_moved( copied );
   std::cout << what << "easy model at another point: OK" << std::endl;
   // lambda may differ from 1 with the copy, or with a size Variable
   test_unit( copied , ! copied );
   std::cout << what << "easy primal divided by lambda"
             << ( copied ? "" : ", size Variable" ) << ": OK" << std::endl;
   }
  }

 round_trip( false , []( Master & , Solution * s ) {
  return( s->clone() ); } , true );
 std::cout << "primal form: OK" << std::endl;

 test_wrong();
 std::cout << "wrong Configuration and Block: OK" << std::endl;

 std::cout << "All tests passed!!" << std::endl;

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*------------ End File tests_MasterProblemBlockSolution.cpp ---------------*/
/*--------------------------------------------------------------------------*/
