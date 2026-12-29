/*--------------------------------------------------------------------------*/
/*------------------------ File tests_LagBFunction.cpp ---------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for LagBFunction.
 *
 * The inner Block is a box: three ColVariable, each with a BoxConstraint,
 * and a linear Objective, solved by BoxSolver. The Lagrangian function then
 * has a closed form: with c^y = c + y A the Lagrangian costs,
 *
 *     l( y ) = \sum_j min { c^y_j x_j : l_j <= x_j <= u_j } + y b
 *
 * and every value and linearization the LagBFunction gives is checked
 * against it. The tests go over what happens to the Lagrangian term when it
 * is empty, when it is removed all at once and then given again, and when
 * it is set twice, over the Modification that these changes issue, over the
 * points where the minimizer is not unique, over the copy of the global
 * pool that a State holds, and over the Modification that put_State()
 * issues when it replaces a global pool that is full or empty.
 *
 * A LagBFunction with intInnrSlvr -1 is checked not to use the Solver the
 * inner Block has, and to take as inner Solver the first one that the
 * BlockSolverConfig of its ComputeConfig registers, read from
 * LagBFCfg-Box.txt.
 *
 * A Solver registered by apply_lazy_inner_BlockSolverConfig() is checked to
 * be used by compute() while the inner Block is owned by an entity that has
 * lent its identity to the LagBFunction.
 *
 * An inner Solver stopped at a cutoff, with the minimizer but only a lower
 * bound below its value, is checked to give the linearization of the
 * minimizer, whose constant is its cost, and not one through the bound.
 *
 * A change of a cost handled after a Variable of the inner Block has been
 * fixed at a value other than that of a linearization in the global pool,
 * as a Solver that gives the inner Block back to its father hands them, is
 * checked not to throw, the fixing deleting the linearization. A Variable
 * fixed and then no longer fixed is checked to have the Solver above told
 * which way the value of the function has changed, the region having
 * shrunk and then grown, for a minimization and a maximization inner
 * Block, the fixing deleting the linearization of a point it cuts off.
 *
 * The Solution of a linearization in the global pool is checked to follow
 * two removals of dynamic Variable of the inner Block, one after the
 * other, issued alone, inside a channel and inside a channel nested in
 * another: the linearization is kept, and the Solution written back in the
 * inner Block gives each Variable that is left the value it had.
 *
 * A change of the right-hand side of a row of the inner Block is checked to
 * move the entries of the global pool whose Solution follows the sides with
 * intPoolSides 1, read from LagBFCfg-sides.txt, recomputing their
 * linearization, keeping the dual values of the inner Block and issuing
 * AllLinearizationChanged for the moved entries and GlobalPoolRemoved for
 * the deleted ones in one GroupModification, and with intPoolSides 0 to
 * delete every entry the new side cuts off. An entry whose moved Solution
 * cannot be written, a fixed Variable having another value, is checked to
 * be put back as it was before the move, constant, convexified flag and
 * subgradient cache included, both when it is then purged, and handed to
 * the handler of eColumnPurged, and when it stays in the global pool.
 *
 * The entries purged by a fixing and given back by
 * restore_purged_solutions() are checked to take the constant of the cost
 * changed while they were out of the global pool, a convexified one being
 * then deleted and kept as it was if no cost has changed, and to be
 * deleted if given back while the fixing that purged them is still there.
 *
 * A change of the quadratic coefficients of a DQuadFunction Objective is
 * checked to update the constant of each linearization of the global pool
 * with a single point to its cost at the new coefficients, and to delete a
 * convexified one with intPoolQuadMem 0 and to update it to the combination
 * of the costs of its points with intPoolQuadMem 1, with intPoolExtMem 0
 * and 1; a change of the constant term then shifts all of them.
 *
 * intPushCostToOwner changed after compute(), on an inner Block with a
 * sub-Block, is checked to give the values and linearizations of a
 * LagBFunction with it from the start, and a cost of a sub-Block changed by
 * another thread while compute() writes the Lagrangian costs in another one
 * is checked not to be lost, as one after cleanup_inner_objective() has
 * thrown halfway. The value with the costs taken away by
 * swap_original_costs(), and that once they are back, are checked with and
 * without quadratic ones. The parameters of the inner Solver
 * are checked to reach a new inner Solver, those given by index without an
 * inner Solver to be kept, as those given by a name that only the inner
 * Solver knows (ignored if it does not know it with a relaxed ComputeConfig,
 * an error with one not relaxed), also when a lazy BlockSolverConfig is
 * still to be applied, and get_*_par() to read what is not passed yet.
 * One given by index while a lazy BlockSolverConfig is still to be applied
 * is checked to take its name from the inner Solver that this installs,
 * and not from the one that the inner Block has, which gives another name
 * to the same index, and the log of set_inner_log() to reach the inner
 * Solver that it installs and not the one that the inner Block has.
 * The absolute accuracy is checked to reach the inner Solver divided by
 * the weight, and a NaN cutoff or accuracy given after a value to give it
 * back no cutoff and no accuracy.
 *
 * A second set of tests checks the by-column representation of the
 * Lagrangian term that the Lagrangian costs c_j + y A^j are computed from,
 * as get_A_by_col() gives it, after the Lagrangian pairs are set (once and
 * twice), added and removed (all of them, a Range, an ordered and an
 * unordered Subset, a single one), and on the edge cases of those methods
 * (empty Range and Subset, a Range past the end, a wrong index, no pair at
 * all). With more than 16 pairs, the position that is_active() gives for
 * each multiplier is checked after each of these changes, with an Observer
 * and without.
 *
 * The estimate of the value given by set_value_estimate() is checked to
 * reach the inner Solver of the LagBFunction in its units, for the next
 * compute() only.
 *
 * A check that fails because of a defect of the library prints what it
 * found and what it expected, and the test goes on with the next one; the
 * return value of main() says whether any failed.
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
#include "BlockSolverConfig.h"
#include "BoxSolver.h"
#include "DQuadFunction.h"
#include "FakeSolver.h"
#include "FRealObjective.h"
#include "FRowConstraint.h"
#include "LagBFunction.h"
#include "LinearFunction.h"
#include "OneVarConstraint.h"

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <functional>
#include <iostream>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using Index = Block::Index;
using Range = Block::Range;
using Subset = Block::Subset;
using v_dual_pair = LagBFunction::v_dual_pair;
using v_mon_pair = LagBFunction::v_mon_pair;

/*--------------------------------------------------------------------------*/
/*------------------------------- CONSTANTS --------------------------------*/
/*--------------------------------------------------------------------------*/

// the inner Block: min c x, l <= x <= u
static const std::vector< double > c_cost = { 1 , -2 , 0.5 };
static const std::vector< double > c_lb = { 0 , -1 , 1 };
static const std::vector< double > c_ub = { 2 , 1 , 3 };

// the quadratic coefficients of min c x + \sum_j q_j x_j^2 , l <= x <= u
static const std::vector< double > c_quad = { 1 , 0.5 , 2 };

// the Lagrangian term g( x ) = A x + b
static const std::vector< std::vector< double > > c_A = { { 1 , 1 , 0 } ,
							  { 0 , 1 , -2 } };
static const std::vector< double > c_b = { -1 , 3 };

static constexpr double c_eps = 1e-10;

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

static int n_failures = 0;  ///< number of failed checks of the library

/// records a failed check of the library, saying what was found

static void expect( bool ok , const std::string & what )
{
 if( ok )
  return;
 std::cout << "FAILED: " << what << std::endl;
 ++n_failures;
 }

/*--------------------------------------------------------------------------*/

static bool equal( double a , double b )
{
 return( std::abs( a - b ) <= c_eps * std::max( 1.0 , std::abs( b ) ) );
 }

/*--------------------------------------------------------------------------*/
/// the closed form of l( y ) for the rows of A in rows

static double closed_form( const std::vector< double > & y ,
			   const std::vector< Index > & rows )
{
 double val = 0;
 for( Index j = 0 ; j < c_cost.size() ; ++j ) {
  double cy = c_cost[ j ];
  for( Index k = 0 ; k < rows.size() ; ++k )
   cy += y[ k ] * c_A[ rows[ k ] ][ j ];
  val += cy * ( cy >= 0 ? c_lb[ j ] : c_ub[ j ] );
  }
 for( Index k = 0 ; k < rows.size() ; ++k )
  val += y[ k ] * c_b[ rows[ k ] ];

 return( val );
 }

/*--------------------------------------------------------------------------*/
/// an AbstractBlock that throws after the next Modification, if so asked
class ThrowingBlock : public AbstractBlock {
 public:
 bool armed = false;
 void add_Modification( sp_Mod mod , ChnlName chnl = 0 ) override {
  AbstractBlock::add_Modification( mod , chnl );
  if( armed ) {
   armed = false;
   throw( std::runtime_error( "ThrowingBlock: asked to throw" ) );
   }
  }
 };

/*--------------------------------------------------------------------------*/
/// everything a test needs: the outer and inner Block, the LagBFunction

struct Fixture {
 AbstractBlock * outer;
 std::vector< ColVariable > * y;       ///< the multipliers, in outer
 AbstractBlock * inner;
 std::vector< ColVariable > * x;       ///< the primal variables, in inner
 LagBFunction * lbf;
 FakeSolver * fake;                    ///< registered to outer

 // what the Block do not own, deleted after them
 std::vector< BoxConstraint > * box;
 FRealObjective * inner_obj;
 FRealObjective * outer_obj = nullptr;

 /// the Block are built, the LagBFunction has no Lagrangian term yet
 /** The Objective of the inner Block is c x, or c x + \sum_j q_j x_j^2 if
  * the quadratic coefficients q are given, with the given sense. */

 explicit Fixture( const std::vector< double > & q = {} ,
		   int sense = Objective::eMin ) {
  inner = new ThrowingBlock();
  x = new std::vector< ColVariable >( c_cost.size() );
  inner->add_static_variable( *x , "x" );
  box = new std::vector< BoxConstraint >( c_cost.size() );
  inner->add_static_constraint( *box , "box" );
  LinearFunction::v_coeff_pair cp;
  DQuadFunction::v_coeff_triple ct;
  for( Index j = 0 ; j < c_cost.size() ; ++j ) {
   ( *box )[ j ].set_variable( & ( *x )[ j ] , eNoMod );
   ( *box )[ j ].set_lhs( c_lb[ j ] , eNoMod );
   ( *box )[ j ].set_rhs( c_ub[ j ] , eNoMod );
   cp.push_back( { & ( *x )[ j ] , c_cost[ j ] } );
   if( ! q.empty() )
    ct.emplace_back( & ( *x )[ j ] , c_cost[ j ] , q[ j ] );
   }
  if( q.empty() )
   inner_obj = new FRealObjective( inner ,
				   new LinearFunction( std::move( cp ) ) );
  else
   inner_obj = new FRealObjective( inner ,
				   new DQuadFunction( std::move( ct ) ) );
  inner_obj->set_sense( sense , eNoMod );
  inner->set_objective( inner_obj , eNoMod );

  outer = new AbstractBlock();
  y = new std::vector< ColVariable >( c_A.size() );
  outer->add_static_variable( *y , "y" );

  lbf = new LagBFunction( inner );
  inner->register_Solver( new BoxSolver() );

  fake = new FakeSolver();
  outer->register_Solver( fake );
  }

 /// the i-th row of the Lagrangian term, with y_k as multiplier

 LagBFunction::dual_pair pair( Index i , Index k ) {
  LinearFunction::v_coeff_pair cp;
  for( Index j = 0 ; j < c_cost.size() ; ++j )
   cp.push_back( { & ( *x )[ j ] , c_A[ i ][ j ] } );
  return( LagBFunction::dual_pair( & ( *y )[ k ] ,
		      new LinearFunction( std::move( cp ) , c_b[ i ] ) ) );
  }

 /// makes the LagBFunction the Function of the Objective of outer

 void observe( void ) {
  outer_obj = new FRealObjective( outer , lbf );
  const bool max = ( inner_obj->get_sense() == Objective::eMax );
  outer_obj->set_sense( max ? Objective::eMin : Objective::eMax , eNoMod );
  outer->set_objective( outer_obj , eNoMod );
  observed = true;
  }

 /// the multipliers take the given values

 void set_y( const std::vector< double > & vals ) {
  for( Index k = 0 ; k < vals.size() ; ++k )
   ( *y )[ k ].set_value( vals[ k ] );
  }

 ~Fixture() {
  outer->unregister_Solvers( true );
  inner->unregister_Solvers( true );
  // the Objective of outer only clear()s its Function when outer goes, so
  // the LagBFunction (and the inner Block with it) is deleted here, while
  // the multipliers it refers to are still there
  if( observed )
   static_cast< FRealObjective * >( outer->get_objective() )->set_function(
						  nullptr , eNoMod , true );
  else
   delete lbf;
  delete outer;
  delete outer_obj;
  delete y;
  delete inner_obj;
  delete box;
  delete x;
  }

 bool observed = false;
 };

/*--------------------------------------------------------------------------*/
/* Computes the LagBFunction at the current y and checks the value and the
 * last linearization against the closed form for the given rows: the value
 * is l( y ), the coefficients are g( x* ) for a minimizer x* in the box,
 * and the constant is c x*, so that the linearization at y is exact. */

static void check_at( Fixture & f , const std::vector< double > & yv ,
		      const std::vector< Index > & rows ,
		      const std::string & where )
{
 f.set_y( yv );
 assert( f.lbf->compute() == Solver::kOK );

 const double expected = closed_form( yv , rows );
 const double got = f.lbf->get_value();
 expect( equal( got , expected ) ,
	 where + ": l( y ) = " + std::to_string( got ) + ", expected " +
	 std::to_string( expected ) );

 assert( f.lbf->has_linearization() );
 const Index nv = f.lbf->get_num_active_var();
 std::vector< double > g( nv );
 if( nv )
  f.lbf->get_linearization_coefficients( g.data() );
 const double alpha = f.lbf->get_linearization_constant();

 // the minimizer is in the box and it is optimal for the Lagrangian costs
 double cx = 0;
 double cyx = 0;
 for( Index j = 0 ; j < c_cost.size() ; ++j ) {
  const double xj = ( *f.x )[ j ].get_value();
  assert( ( xj >= c_lb[ j ] - c_eps ) && ( xj <= c_ub[ j ] + c_eps ) );
  double cy = c_cost[ j ];
  for( Index k = 0 ; k < rows.size() ; ++k )
   cy += yv[ k ] * c_A[ rows[ k ] ][ j ];
  cx += c_cost[ j ] * xj;
  cyx += cy * xj;
  }
 double yb = 0;
 for( Index k = 0 ; k < rows.size() ; ++k )
  yb += yv[ k ] * c_b[ rows[ k ] ];
 expect( equal( cyx + yb , expected ) ,
	 where + ": the minimizer written in the inner Block is not optimal" );

 // the coefficients are the relaxed rows at the minimizer
 for( Index k = 0 ; k < nv ; ++k ) {
  double gk = c_b[ rows[ k ] ];
  for( Index j = 0 ; j < c_cost.size() ; ++j )
   gk += c_A[ rows[ k ] ][ j ] * ( *f.x )[ j ].get_value();
  expect( equal( g[ k ] , gk ) ,
	  where + ": g[ " + std::to_string( k ) + " ] = " +
	  std::to_string( g[ k ] ) + ", expected " + std::to_string( gk ) );
  }

 // the constant is the original cost, and the linearization is exact at y
 expect( equal( alpha , cx ) , where + ": constant = " +
	 std::to_string( alpha ) + ", expected " + std::to_string( cx ) );
 double lin = alpha;
 for( Index k = 0 ; k < nv ; ++k )
  lin += g[ k ] * yv[ k ];
 expect( equal( lin , expected ) , where + ": linearization at y = " +
	 std::to_string( lin ) + ", expected " + std::to_string( expected ) );
 }

/*--------------------------------------------------------------------------*/
/* True if no column of the Lagrangian costs refers to a multiplier: what the
 * LagBFunction has to hold when its Lagrangian term is empty. */

static bool no_multiplier_in_costs( Fixture & f )
{
 for( auto & xj : *f.x )
  if( auto col = f.lbf->get_A_by_col( & xj ) )
   if( ! col->second.empty() )
    return( false );
 return( true );
 }

/*--------------------------------------------------------------------------*/
/*--------------------------------- TESTS ----------------------------------*/
/*--------------------------------------------------------------------------*/

/* An empty Lagrangian term: the LagBFunction has no active Variable, no
 * nonzero, and its value is the minimum of c x over the box. */

static void test_empty_dual_pairs( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair() );
 f.observe();
 f.fake->get_Modification_list().clear();

 assert( f.lbf->get_num_active_var() == 0 );
 assert( f.lbf->get_A_nz() == 0 );
 assert( no_multiplier_in_costs( f ) );

 check_at( f , {} , {} , "empty Lagrangian term" );

 // setting the empty term again changes nothing, and issues nothing
 f.lbf->set_dual_pairs( v_dual_pair() );
 assert( f.lbf->get_num_active_var() == 0 );
 check_at( f , {} , {} , "empty Lagrangian term set twice" );
 assert( f.fake->get_Modification_list().empty() );

 std::cout << "empty Lagrangian term: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The Lagrangian term is added to an observed LagBFunction and removed all
 * at once with remove_variables( Subset() ): the Modification issued say
 * which multipliers came and went, the Lagrangian costs lose every
 * multiplier, and the value goes back to the minimum of c x. The same term
 * is then given again, and the value has to be the one of that term alone. */

static void test_add_then_remove_all( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair() );
 f.observe();
 auto & mods = f.fake->get_Modification_list();
 mods.clear();

 // add: one C05FunctionModVarsAddd with the two multipliers from 0
 f.lbf->add_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 assert( f.lbf->get_num_active_var() == 2 );
 assert( f.lbf->get_active_var( 0 ) == & ( *f.y )[ 0 ] );
 assert( f.lbf->get_active_var( 1 ) == & ( *f.y )[ 1 ] );
 assert( f.lbf->get_A_nz() == 6 );  // the zero coefficients count too
 assert( mods.size() == 1 );
 {
  auto mod = std::dynamic_pointer_cast< C05FunctionModVarsAddd >(
							      mods.front() );
  assert( mod && ( mod->function() == f.lbf ) && ( mod->first() == 0 ) );
  assert( ( mod->vars().size() == 2 ) && ( mod->shift() == 0 ) );
  assert( ( mod->vars()[ 0 ] == & ( *f.y )[ 0 ] ) &&
	  ( mod->vars()[ 1 ] == & ( *f.y )[ 1 ] ) );
  }
 mods.clear();

 check_at( f , { 0.5 , -0.25 } , { 0 , 1 } , "after add_dual_pairs" );

 // remove all: one C05FunctionModVarsSbst with an empty subset and all the
 // multipliers
 f.lbf->remove_variables( Subset() );
 assert( f.lbf->get_num_active_var() == 0 );
 assert( mods.size() == 1 );
 {
  auto mod = std::dynamic_pointer_cast< C05FunctionModVarsSbst >(
							      mods.front() );
  assert( mod && ( mod->function() == f.lbf ) && mod->subset().empty() );
  assert( ( mod->vars().size() == 2 ) && ( mod->shift() == 0 ) );
  }
 mods.clear();

 // the Lagrangian costs refer to no multiplier any longer
 const bool clean = no_multiplier_in_costs( f );
 expect( clean , "remove_variables( Subset() ) leaves the entries of the "
	 "removed multipliers in the Lagrangian costs (get_A_by_col( x_j )"
	 "->second not empty)" );
 expect( f.lbf->get_A_nz() == 0 , "get_A_nz() = " +
	 std::to_string( f.lbf->get_A_nz() ) + " with no Lagrangian term" );

 // with no multiplier, compute() would read the stale entries past the end
 // of the (empty) vector of multipliers: only done if there are none
 if( clean )
  check_at( f , {} , {} , "after removing all the Lagrangian term" );
 else
  std::cout << "SKIPPED: compute() with no Lagrangian term, it would read "
	    << "past the end of the multipliers" << std::endl;

 // the same term again: its value is the one of the term alone
 f.lbf->add_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 assert( f.lbf->get_num_active_var() == 2 );
 assert( mods.size() == 1 );
 expect( f.lbf->get_A_nz() == 6 , "get_A_nz() = " +
	 std::to_string( f.lbf->get_A_nz() ) + " after the term is given "
	 "again, expected 6" );
 check_at( f , { 0.5 , -0.25 } , { 0 , 1 } ,
	   "after removing all and adding the same term again" );

 std::cout << "add, remove all, add again: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* set_dual_pairs() starts from a "tabula rasa": called a second time it
 * replaces the Lagrangian term, and only the second one counts. */

static void test_set_dual_pairs_twice( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 assert( f.lbf->get_num_active_var() == 2 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 1 , 0 ) } ) );
 assert( f.lbf->get_num_active_var() == 1 );
 assert( f.lbf->get_active_var( 0 ) == & ( *f.y )[ 0 ] );

 const bool clean = ( f.lbf->get_A_nz() == 3 );
 expect( clean , "get_A_nz() = " + std::to_string( f.lbf->get_A_nz() ) +
	 " after set_dual_pairs() of one row of 3 entries over a term of two "
	 "rows, expected 3" );

 // the entries left of the first term refer to a multiplier that is no
 // longer there: compute() would read past the end of the multipliers
 if( clean )
  check_at( f , { 0.75 } , { 1 } , "set_dual_pairs() called twice" );
 else
  std::cout << "SKIPPED: compute() after set_dual_pairs() called twice, it "
	    << "would read past the end of the multipliers" << std::endl;

 std::cout << "set_dual_pairs twice: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The value and the linearization over a few multipliers, the one of the
 * original problem ( y = 0 ) and some on a kink, i.e., where a Lagrangian
 * cost is zero and the minimizer is not unique; the linearizations are also
 * checked to be supergradients of the (concave) l( y ) at the other points. */

static void test_values_and_kinks( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );

 // y = 0; c^y_0 = 0; c^y_0 = c^y_2 = 0; two generic points
 const std::vector< std::vector< double > > ys = {
  { 0 , 0 } , { -1 , 0 } , { -1 , 0.25 } , { 2 , 0.5 } , { -3 , -1 } };

 for( Index p = 0 ; p < ys.size() ; ++p ) {
  const std::string where = "y = ( " + std::to_string( ys[ p ][ 0 ] ) + " , "
                            + std::to_string( ys[ p ][ 1 ] ) + " )";
  check_at( f , ys[ p ] , { 0 , 1 } , where );

  double g[ 2 ];
  f.lbf->get_linearization_coefficients( g );
  const double alpha = f.lbf->get_linearization_constant();
  for( Index q = 0 ; q < ys.size() ; ++q ) {
   const double lq = closed_form( ys[ q ] , { 0 , 1 } );
   const double lin = alpha + g[ 0 ] * ys[ q ][ 0 ] + g[ 1 ] * ys[ q ][ 1 ];
   expect( lq <= lin + c_eps , where + ": the linearization is below l at "
	   "point " + std::to_string( q ) );
   }
  }

 // compute() with no change of y gives the same value
 f.set_y( ys.back() );
 assert( f.lbf->compute( false ) == Solver::kOK );
 expect( equal( f.lbf->get_value() , closed_form( ys.back() , { 0 , 1 } ) ) ,
	 "compute( false ) changes the value" );

 std::cout << "values and kinks: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The State holds a copy of the global pool: a linearization stored and then
 * deleted comes back, with the same coefficients and constant, when the
 * State is put back. */

static void test_state_copy( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.lbf->set_par( C05Function::intGPMaxSz , 2 );

 f.set_y( { 2 , 0.5 } );
 assert( f.lbf->compute() == Solver::kOK );
 assert( f.lbf->has_linearization() );
 double g[ 2 ];
 f.lbf->get_linearization_coefficients( g );
 const double alpha = f.lbf->get_linearization_constant();
 f.lbf->store_linearization( 0 , eNoMod );
 assert( f.lbf->is_linearization_there( 0 ) );
 assert( ! f.lbf->is_linearization_vertical( 0 ) );

 auto state = f.lbf->get_State();
 assert( state );

 f.lbf->delete_linearization( 0 , eNoMod );
 assert( ! f.lbf->is_linearization_there( 0 ) );

 // a different y changes the Solution written in the inner Block
 f.set_y( { -3 , -1 } );
 assert( f.lbf->compute() == Solver::kOK );

 f.lbf->put_State( *state );
 delete state;
 expect( f.lbf->is_linearization_there( 0 ) ,
	 "put_State() does not bring back the stored linearization" );
 if( f.lbf->is_linearization_there( 0 ) ) {
  double h[ 2 ];
  f.lbf->get_linearization_coefficients( h , Block::INFRange , 0 );
  expect( equal( h[ 0 ] , g[ 0 ] ) && equal( h[ 1 ] , g[ 1 ] ) ,
	  "the coefficients of the linearization put back differ" );
  expect( equal( f.lbf->get_linearization_constant( 0 ) , alpha ) ,
	  "the constant of the linearization put back differs" );
  }

 std::cout << "State copy of the global pool: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* put_State() of a State holding one linearization, the global pool having
 * one (full) or none: with an Observer, the linearizations of the old pool
 * are told gone by a C05FunctionMod of type GlobalPoolRemoved and an empty
 * which() if the pool had any, and not otherwise, before the one of type
 * GlobalPoolAdded of those the State brings in; checked for both
 * put_State(), with a const and a moved State. */

static void test_state_pool_Mods( bool full , bool move )
{
 const std::string who = std::string( full ? " (full pool" : " (empty pool" )
                         + ( move ? ", moved State)" : ")" );
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.lbf->set_par( C05Function::intGPMaxSz , 2 );
 f.observe();

 f.set_y( { 2 , 0.5 } );
 assert( f.lbf->compute() == Solver::kOK );
 assert( f.lbf->has_linearization() );
 double g[ 2 ];          // read from the Solver: the one to be stored
 f.lbf->get_linearization_coefficients( g );
 f.lbf->store_linearization( 0 , eNoMod );
 auto state = f.lbf->get_State();
 assert( state );

 if( full ) {           // another linearization in the place of the first
  f.set_y( { -3 , -1 } );
  assert( f.lbf->compute() == Solver::kOK );
  assert( f.lbf->has_linearization() );
  f.lbf->get_linearization_coefficients( g );
  f.lbf->store_linearization( 1 , eNoMod );
  f.lbf->delete_linearization( 0 , eNoMod );
  assert( f.lbf->is_linearization_there( 1 ) );
  }
 else
  f.lbf->delete_linearization( 0 , eNoMod );

 f.fake->get_Modification_list().clear();
 if( move )
  f.lbf->put_State( std::move( *state ) );
 else
  f.lbf->put_State( *state );
 delete state;

 int removed = -1;      // position of the GlobalPoolRemoved of all
 int added = -1;        // position of the GlobalPoolAdded of { 0 }
 int pos = 0;
 for( const auto & mod : f.fake->get_Modification_list() ) {
  if( const auto cm = std::dynamic_pointer_cast< C05FunctionMod >( mod ) ) {
   if( ( cm->type() == C05FunctionMod::GlobalPoolRemoved ) &&
       cm->which().empty() && ( removed < 0 ) )
    removed = pos;
   if( ( cm->type() == C05FunctionMod::GlobalPoolAdded ) &&
       ( cm->which() == Subset( { 0 } ) ) && ( added < 0 ) )
    added = pos;
   }
  ++pos;
  }

 expect( f.lbf->is_linearization_there( 0 ) &&
         ( ! f.lbf->is_linearization_there( 1 ) ) ,
	 "put_State() does not give back the global pool of the State" + who );
 if( full )
  expect( removed >= 0 , "put_State() does not tell that the linearizations "
	  "of the old global pool are gone" + who );
 else
  expect( removed < 0 , "put_State() tells that the linearizations of an "
	  "empty global pool are gone" + who );
 expect( added >= 0 , "put_State() does not tell the linearization that "
	 "the State brings in" + who );
 if( full && ( removed >= 0 ) && ( added >= 0 ) )
  expect( removed < added , "put_State() tells the removal after the "
	  "addition" + who );

 std::cout << "Modification of put_State()" << who << ": done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver stopped before the end, at a cutoff: it has the minimizer
/// but proves only a lower bound gap below its value

class StoppedBoxSolver : public BoxSolver {
 public:
 explicit StoppedBoxSolver( double gap ) : f_gap( gap ) {}

 int compute( bool changedvars = true ) override {
  BoxSolver::compute( changedvars );
  return( kCutOff );
  }

 [[nodiscard]] OFValue get_lb( void ) override {
  return( BoxSolver::get_lb() - f_gap );
  }

 private:
 double f_gap;
 };

/*--------------------------------------------------------------------------*/
/* An inner Solver stopped at a cutoff has the minimizer x* but proves only a
 * lower bound below l( y ): the linearization is that of x*, whose constant
 * is c x*, and not one through the bound, which would be below the concave
 * l( y ) at y and cut off its maximum; checked for the last linearization
 * and for one stored in the global pool, at all the points. */

static void test_stopped_inner_Solver( void )
{
 const double gap = 7;
 Fixture f;
 f.inner->unregister_Solvers( true );
 f.inner->register_Solver( new StoppedBoxSolver( gap ) );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.lbf->set_par( C05Function::intGPMaxSz , 1 );

 const std::vector< std::vector< double > > ys = {
  { 0 , 0 } , { -1 , 0.25 } , { 2 , 0.5 } , { -3 , -1 } };
 f.set_y( ys[ 2 ] );
 assert( f.lbf->compute() == Solver::kCutOff );

 const double value = closed_form( ys[ 2 ] , { 0 , 1 } );
 expect( equal( f.lbf->get_lower_estimate() , value - gap ) ,
	 "stopped inner Solver: the lower estimate is not its bound" );
 expect( equal( f.lbf->get_upper_estimate() , value ) ,
	 "stopped inner Solver: the upper estimate is not the value of x*" );

 assert( f.lbf->has_linearization() );
 double g[ 2 ];
 f.lbf->get_linearization_coefficients( g );
 double cx = 0;
 for( Index j = 0 ; j < c_cost.size() ; ++j )
  cx += c_cost[ j ] * ( *f.x )[ j ].get_value();

 const double alpha = f.lbf->get_linearization_constant();
 expect( equal( alpha , cx ) , "stopped inner Solver: constant = " +
	 std::to_string( alpha ) + ", expected c x* = " +
	 std::to_string( cx ) );

 // the constant of the stored linearization is read after a compute() at
 // another point, as a Solver does, so that it comes from the global pool
 // and not from the Solution still in the inner Block
 f.lbf->store_linearization( 0 , eNoMod );
 f.set_y( ys[ 0 ] );
 assert( f.lbf->compute() == Solver::kCutOff );
 assert( f.lbf->has_linearization() );
 const double alpha0 = f.lbf->get_linearization_constant( 0 );
 expect( equal( alpha0 , cx ) , "stopped inner Solver: stored constant = " +
	 std::to_string( alpha0 ) + ", expected c x* = " +
	 std::to_string( cx ) );

 for( Index q = 0 ; q < ys.size() ; ++q ) {
  const double lq = closed_form( ys[ q ] , { 0 , 1 } );
  const double lin = alpha0 + g[ 0 ] * ys[ q ][ 0 ] + g[ 1 ] * ys[ q ][ 1 ];
  expect( lq <= lin + c_eps , "stopped inner Solver: the stored "
	  "linearization is below l at point " + std::to_string( q ) );
  }

 std::cout << "inner Solver stopped at a cutoff: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* set_inner_block() given the inner Block the LagBFunction already has, with
 * deleteold == true, does not delete it (it used to delete it and take it
 * in again) and leaves the LagBFunction as it is, Lagrangian term included,
 * and the value is still that of the closed form. */

static void test_same_inner_block( void )
{
 Fixture f;
 v_dual_pair lp;
 lp.push_back( f.pair( 0 , 0 ) );
 f.lbf->set_dual_pairs( std::move( lp ) );
 f.observe();

 f.lbf->set_inner_block( f.inner , true );
 expect( ( f.lbf->get_inner_block() == f.inner ) &&
	 ( f.inner->get_f_Block() == f.lbf ) , "set_inner_block( inner , "
	 "true ) with the same inner Block does not keep it" );
 expect( f.lbf->get_num_active_var() == 1 , "set_inner_block( inner , "
	 "true ) with the same inner Block leaves " +
	 std::to_string( f.lbf->get_num_active_var() ) + " active Variable" );
 check_at( f , { 0.5 } , { 0 } , "same inner Block set again" );

 std::cout << "same inner Block set again: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* set_inner_block( nullptr ) detaches the inner Block: with deleteold ==
 * true the LagBFunction deletes it (a double delete would be found by the
 * sanitizers), with deleteold == false it gives it back with no father, and
 * in both cases the LagBFunction is left with no inner Block and can take a
 * new one. A LagBFunction that has no inner Block is left as it is. Another
 * inner Block detaches the old one in the same way. */

static void test_detach_inner_block( void )
{
 // the inner Block, whose Variable and Objective are deleted after it
 struct Inner {
  AbstractBlock * b;
  std::vector< ColVariable > * x;
  FRealObjective * obj;
  Inner( void ) {
   b = new AbstractBlock();
   x = new std::vector< ColVariable >( c_cost.size() );
   b->add_static_variable( *x , "x" );
   LinearFunction::v_coeff_pair cp;
   for( Index j = 0 ; j < c_cost.size() ; ++j )
    cp.push_back( { & ( *x )[ j ] , c_cost[ j ] } );
   obj = new FRealObjective( b , new LinearFunction( std::move( cp ) ) );
   b->set_objective( obj , eNoMod );
   }
  void release( bool deleted ) {
   if( ! deleted )
    delete b;
   delete obj;
   delete x;
   }
  };

 const auto detached = []( LagBFunction & lbf ) {
  return( ( ! lbf.get_inner_block() ) &&
	  ( lbf.get_number_nested_Blocks() == 0 ) );
  };

 for( bool deleteold : { true , false } ) {
  const std::string what = std::string( "set_inner_block( nullptr , " ) +
			   ( deleteold ? "true" : "false" ) + " )";

  // no inner Block yet
  {
   LagBFunction lbf;
   lbf.set_inner_block( nullptr , deleteold );
   expect( detached( lbf ) , what + " without an inner Block" );
   }

  // an inner Block replaced by another one, which detaches it
  {
   Inner in1 , in2;
   auto lbf = new LagBFunction( in1.b );
   lbf->set_inner_block( in2.b , deleteold );
   expect( ( lbf->get_inner_block() == in2.b ) &&
	     ( lbf->get_number_nested_Blocks() == 1 ) &&
	     ( in2.b->get_f_Block() == lbf ) ,
	   std::string( "set_inner_block( another , " ) +
	     ( deleteold ? "true" : "false" ) +
	     " ) does not take the new inner Block" );
   if( ! deleteold )
    expect( ! in1.b->get_f_Block() ,
	    "set_inner_block( another , false ) "
	    "leaves the father of the old inner Block" );
   in1.release( deleteold );
   delete lbf;
   in2.release( true );
   }

  // an inner Block, detached and then replaced by another one
  {
   Inner in1;
   auto lbf = new LagBFunction( in1.b );
   lbf->set_inner_block( nullptr , deleteold );
   expect( detached( *lbf ) , what + " leaves an inner Block" );
   if( ! deleteold )
    expect( ! in1.b->get_f_Block() , what + " leaves the father of the "
	    "inner Block" );
   in1.release( deleteold );

   Inner in2;
   lbf->set_inner_block( in2.b );
   expect( ( lbf->get_inner_block() == in2.b ) &&
	   ( in2.b->get_f_Block() == lbf ) , "set_inner_block() after " +
	   what + " does not take the new inner Block" );
   delete lbf;
   in2.release( true );
   }
  }

 std::cout << "detach the inner Block: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A new LagBFunction has intLPMaxSz at its default, which set_par() takes
 * back, as a ComputeConfig read off the LagBFunction would give it. */

static void test_default_LPMaxSz( void )
{
 Fixture f;
 const int v = f.lbf->get_int_par( C05Function::intLPMaxSz );
 expect( v == f.lbf->get_dflt_int_par( C05Function::intLPMaxSz ) ,
	 "intLPMaxSz of a new LagBFunction is " + std::to_string( v ) +
	 ", not its default " +
	 std::to_string( f.lbf->get_dflt_int_par( C05Function::intLPMaxSz ) ) );
 bool thrown = false;
 try {
  f.lbf->set_par( C05Function::intLPMaxSz , v );
  }
 catch( const std::exception & ) {
  thrown = true;
  }
 expect( ! thrown , "intLPMaxSz of a new LagBFunction is refused by "
	 "set_par()" );

 std::cout << "default of intLPMaxSz: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A LagBFunction told that it has no inner Solver (intInnrSlvr -1) does not
 * use the BoxSolver the inner Block has, and compute() throws; the
 * BlockSolverConfig of a ComputeConfig then registers a second BoxSolver,
 * which becomes the inner Solver, and the value is that of the closed form.
 * The ComputeConfig is read from LagBFCfg-Box.txt. The parameters of the
 * inner Solver are then read through the LagBFunction, by index and by
 * name, and set_ComputeConfig( nullptr ) takes everything back to the
 * defaults. */

static void test_no_inner_Solver( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 const std::vector< double > yv = { -1 , 0.25 };
 f.set_y( yv );

 f.lbf->set_par( LagBFunction::intInnrSlvr , -1 );
 expect( f.lbf->get_int_par( LagBFunction::intInnrSlvr ) == -1 ,
	 "intInnrSlvr set to -1 reads " +
	 std::to_string( f.lbf->get_int_par( LagBFunction::intInnrSlvr ) ) );

 bool thrown = false;
 try {
  f.lbf->compute();
  }
 catch( const std::logic_error & ) {
  thrown = true;
  }
 expect( thrown , "compute() with intInnrSlvr -1 does not throw, although "
	 "the inner Block has a Solver" );

 auto c = Configuration::deserialize( "LagBFCfg-Box.txt" );
 auto cc = dynamic_cast< ComputeConfig * >( c );
 if( ! cc ) {
  expect( false , "LagBFCfg-Box.txt is not a ComputeConfig" );
  delete c;
  return;
  }

 f.lbf->set_ComputeConfig( cc );
 delete cc;
 expect( f.lbf->get_int_par( LagBFunction::intInnrSlvr ) == 1 ,
	 "after the ComputeConfig registers a second Solver, intInnrSlvr is " +
	 std::to_string( f.lbf->get_int_par( LagBFunction::intInnrSlvr ) ) +
	 ", expected 1" );

 const int status = f.lbf->compute();
 expect( status == Solver::kOK , "compute() with the Solver of the "
	 "ComputeConfig returns " + std::to_string( status ) );
 const double expected = closed_form( yv , { 0 , 1 } );
 expect( equal( f.lbf->get_value() , expected ) ,
	 "with the Solver of the ComputeConfig l( y ) = " +
	 std::to_string( f.lbf->get_value() ) + ", expected " +
	 std::to_string( expected ) );

 // the parameters of the inner Solver are read through the LagBFunction
 // at the indices that int_par_is() gives them
 const auto is = f.inner->get_registered_solvers().back();
 const auto ip = f.lbf->int_par_is( is->get_num_int_par() - 1 );
 expect( f.lbf->get_dflt_int_par( ip ) ==
	 is->get_dflt_int_par( is->get_num_int_par() - 1 ) ,
	 "the default of the last int parameter of the inner Solver read "
	 "through the LagBFunction differs" );
 expect( f.lbf->get_int_par( ip ) ==
	 is->get_int_par( is->get_num_int_par() - 1 ) ,
	 "the last int parameter of the inner Solver read through the "
	 "LagBFunction differs" );

 // and so are their names, both ways: the last int and double parameters
 // of the BoxSolver come after those of Solver, hence their indices in the
 // LagBFunction are not the ones in the inner Solver
 const auto & iname = is->int_par_idx2str( is->get_num_int_par() - 1 );
 expect( f.lbf->int_par_str2idx( iname ) == ip ,
	 "int_par_str2idx( \"" + iname + "\" ) of the LagBFunction is " +
	 std::to_string( f.lbf->int_par_str2idx( iname ) ) + ", expected " +
	 std::to_string( ip ) );
 expect( f.lbf->int_par_idx2str( ip ) == iname ,
	 "int_par_idx2str( " + std::to_string( ip ) + " ) of the "
	 "LagBFunction is \"" + f.lbf->int_par_idx2str( ip ) +
	 "\", expected \"" + iname + "\"" );
 const auto dp = f.lbf->dbl_par_is( is->get_num_dbl_par() - 1 );
 const auto & dname = is->dbl_par_idx2str( is->get_num_dbl_par() - 1 );
 expect( f.lbf->dbl_par_str2idx( dname ) == dp ,
	 "dbl_par_str2idx( \"" + dname + "\" ) of the LagBFunction is " +
	 std::to_string( f.lbf->dbl_par_str2idx( dname ) ) + ", expected " +
	 std::to_string( dp ) );
 expect( f.lbf->dbl_par_idx2str( dp ) == dname ,
	 "dbl_par_idx2str( " + std::to_string( dp ) + " ) of the "
	 "LagBFunction is \"" + f.lbf->dbl_par_idx2str( dp ) +
	 "\", expected \"" + dname + "\"" );
 expect( f.lbf->int_par_str2idx( "intInnrSlvr" ) ==
	 LagBFunction::intInnrSlvr ,
	 "int_par_str2idx( \"intInnrSlvr\" ) is not intInnrSlvr" );

 // set_ComputeConfig( nullptr ) takes the LagBFunction back to its
 // defaults, and the inner Block back to the BoxSolver of the fixture
 f.lbf->set_ComputeConfig( nullptr );
 expect( f.lbf->get_int_par( LagBFunction::intInnrSlvr ) == 0 ,
	 "set_ComputeConfig( nullptr ) leaves intInnrSlvr at " +
	 std::to_string( f.lbf->get_int_par( LagBFunction::intInnrSlvr ) ) );
 expect( f.inner->get_registered_solvers().size() == 1 ,
	 "set_ComputeConfig( nullptr ) leaves " +
	 std::to_string( f.inner->get_registered_solvers().size() ) +
	 " Solver on the inner Block, expected the 1 of the fixture" );

 std::cout << "no inner Solver: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that has to lock the Block to load it, as many Solver do

class LockingBoxSolver : public BoxSolver
{
 public:
 void set_Block( Block * block ) override {
  if( block && ( ! BlockLock( block , f_id ) ) )
   throw( std::runtime_error( "LockingBoxSolver: unable to lock the Block" ) );
  BoxSolver::set_Block( block );
  }

 private:
 SMSpp_insert_in_factory_h;
 };

SMSpp_insert_in_factory_cpp_0( LockingBoxSolver );

/*--------------------------------------------------------------------------*/
/* compute() called by who owns the inner Block and has lent its identity to
 * the LagBFunction, with a lazy BlockSolverConfig whose Solver has to lock
 * the inner Block when it is registered: this is possible only before the
 * inner Block is owned, by apply_lazy_inner_BlockSolverConfig(). */

static void test_lazy_Solver_of_an_owned_Block( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 const std::vector< double > yv = { -1 , 0.25 };
 f.set_y( yv );

 auto bsc = new BlockSolverConfig;
 bsc->add_ComputeConfig( "LockingBoxSolver" );
 f.lbf->set_lazy_inner_BlockSolverConfig( bsc );
 expect( f.lbf->lazy_inner_BlockSolverConfig_pending() ,
	 "a lazy BlockSolverConfig is not waiting for the first compute()" );

 f.lbf->apply_lazy_inner_BlockSolverConfig();
 expect( ( ! f.lbf->lazy_inner_BlockSolverConfig_pending() ) &&
	   ( f.lbf->get_int_par( LagBFunction::intInnrSlvr ) == 1 ) ,
	 "the Solver of the lazy BlockSolverConfig is not the inner one" );

 BlockLock owned( f.inner , &f );
 f.lbf->set_id( &f );
 int status = Solver::kError;
 try {
  status = f.lbf->compute();
  }
 catch( const std::exception & e ) {
  std::cout << e.what() << std::endl;
  }
 f.lbf->set_id();
 expect( ( status == Solver::kOK ) &&
	   equal( f.lbf->get_value() , closed_form( yv , { 0 , 1 } ) ) ,
	 "compute() with the inner Block owned by who has lent its identity "
	 "is wrong" );

 std::cout << "lazy Solver of an owned Block: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/*------------------ THE GLOBAL POOL FOLLOWING THE SIDES -------------------*/
/*--------------------------------------------------------------------------*/

/* The inner Block of these tests, a SideBlock, has x0 and x1 in [ 0 , 2 ],
 * x2 >= 0 (an LB0Constraint) and the row r: x0 + x1 <= 4, which BoxSolver
 * ignores and which no box vertex violates; the Objective is
 * x0 + x1 + x2, and the Lagrangian term < y0 , x0 > + < y1 , x1 >. Its
 * Solution, a SideSolution, holds x and the dual values of r and of the
 * LB0Constraint, and writes all of them back, as a MCFSolution writes the
 * potentials and the reduced costs; asked to follow the sides, it takes
 * the excess of x0 + x1 over the right-hand side of r off x1, or off x0
 * if x1 is 0, which is the point the test prescribes for the new side. */

struct SideBlock;

class SideSolution : public Solution {
 public:
 std::vector< double > x = std::vector< double >( 3 , 0 );
 double dr = 0;  ///< the dual value of r
 double dl = 0;  ///< the dual value of the LB0Constraint

 void read( const Block * const block ) override;
 void write( Block * const block ) override;

 [[nodiscard]] SideSolution * clone( bool empty = false ) const override {
  auto s = new SideSolution();
  if( ! empty ) {
   s->x = x;
   s->dr = dr;
   s->dl = dl;
   }
  s->is_direction( is_direction() );
  return( s );
  }

 [[nodiscard]] SideSolution * scale( double factor ) const override {
  auto s = clone();
  for( auto & xj : s->x )
   xj *= factor;
  s->dr *= factor;
  s->dl *= factor;
  return( s );
  }

 void sum( const Solution * solution , double multiplier ) override {
  auto s = static_cast< const SideSolution * >( solution );
  for( Index j = 0 ; j < x.size() ; ++j )
   x[ j ] += multiplier * s->x[ j ];
  dr += multiplier * s->dr;
  dl += multiplier * s->dl;
  }

 [[nodiscard]] Solution * follow_sides( const Block * const block ,
					const Modification & mod )
  const override;
 };

/*--------------------------------------------------------------------------*/

struct SideBlock : public AbstractBlock {
 std::vector< ColVariable > * x = nullptr;
 std::vector< BoxConstraint > * box = nullptr;
 LB0Constraint * lb = nullptr;
 FRowConstraint * r = nullptr;

 /// if nonzero, a SideSolution is checked out of its values alone, the
 /// fixed Variable being not looked at: against the box, the LB0Constraint
 /// and r with 1, against the box and the LB0Constraint only with 2
 int physical = 0;

 bool is_sol_feasible( Solution * sol , Configuration * fsbc = nullptr )
  override;

 [[nodiscard]] bool is_sol_feasible_physical( void ) const override {
  return( physical != 0 );
  }

 Solution * get_Solution( Configuration * solc = nullptr ,
			  bool emptys = true ) override {
  auto s = new SideSolution();
  if( ! emptys )
   s->read( this );
  return( s );
  }
 };

/*--------------------------------------------------------------------------*/

bool SideBlock::is_sol_feasible( Solution * sol , Configuration * fsbc )
{
 if( ! physical )
  return( AbstractBlock::is_sol_feasible( sol , fsbc ) );
 const auto & v = static_cast< const SideSolution * >( sol )->x;
 return( ( v[ 0 ] >= 0 ) && ( v[ 0 ] <= 2 ) && ( v[ 1 ] >= 0 ) &&
	 ( v[ 1 ] <= 2 ) && ( v[ 2 ] >= 0 ) &&
	 ( ( physical == 2 ) || ( v[ 0 ] + v[ 1 ] <= r->get_rhs() ) ) );
 }

/*--------------------------------------------------------------------------*/

void SideSolution::read( const Block * const block )
{
 auto b = static_cast< const SideBlock * >( block );
 for( Index j = 0 ; j < x.size() ; ++j )
  x[ j ] = ( *b->x )[ j ].get_value();
 dr = b->r->get_dual();
 dl = b->lb->get_dual();
 }

/*--------------------------------------------------------------------------*/

void SideSolution::write( Block * const block )
{
 auto b = static_cast< SideBlock * >( block );
 for( Index j = 0 ; j < x.size() ; ++j )
  ( *b->x )[ j ].set_value( x[ j ] );
 b->r->set_dual( dr );
 b->lb->set_dual( dl );
 }

/*--------------------------------------------------------------------------*/

Solution * SideSolution::follow_sides( const Block * const block ,
				       const Modification & mod ) const
{
 if( is_direction() )
  return( nullptr );
 auto b = static_cast< const SideBlock * >( block );
 const double excess = x[ 0 ] + x[ 1 ] - b->r->get_rhs();
 if( excess <= 0 )
  return( nullptr );
 auto s = clone();
 s->x[ x[ 1 ] > 0 ? 1 : 0 ] -= excess;
 return( s );
 }

/*--------------------------------------------------------------------------*/
/// the SideBlock inside a LagBFunction, and the outer Block that observes it

struct SideRig {
 SideBlock * inner;
 std::vector< ColVariable > x = std::vector< ColVariable >( 3 );
 std::vector< BoxConstraint > box = std::vector< BoxConstraint >( 2 );
 LB0Constraint lb;
 FRowConstraint r;
 FRealObjective * inner_obj;

 AbstractBlock * outer;
 std::vector< ColVariable > y = std::vector< ColVariable >( 2 );
 FRealObjective * outer_obj;
 LagBFunction * lbf;
 FakeSolver * fake;

 /// the ComputeConfig of the LagBFunction is read from cfg
 explicit SideRig( const std::string & cfg ) {
  inner = new SideBlock();
  inner->x = & x;
  inner->box = & box;
  inner->lb = & lb;
  inner->r = & r;
  inner->add_static_variable( x , "x" );
  inner->add_static_constraint( box , "box" );
  inner->add_static_constraint( lb , "lb" );
  inner->add_static_constraint( r , "r" );
  for( Index j = 0 ; j < 2 ; ++j ) {
   box[ j ].set_variable( & x[ j ] , eNoMod );
   box[ j ].set_lhs( 0 , eNoMod );
   box[ j ].set_rhs( 2 , eNoMod );
   }
  lb.set_variable( & x[ 2 ] , eNoMod );
  r.set_function( new LinearFunction( { { & x[ 0 ] , 1 } , { & x[ 1 ] , 1 } } )
		  , eNoMod );
  r.set_lhs( -Inf< double >() , eNoMod );
  r.set_rhs( 4 , eNoMod );
  inner_obj = new FRealObjective( inner , new LinearFunction(
		  { { & x[ 0 ] , 1 } , { & x[ 1 ] , 1 } , { & x[ 2 ] , 1 } } ) );
  inner_obj->set_sense( Objective::eMin , eNoMod );
  inner->set_objective( inner_obj , eNoMod );

  outer = new AbstractBlock();
  outer->add_static_variable( y , "y" );

  lbf = new LagBFunction( inner );
  auto c = Configuration::deserialize( cfg );
  auto cc = dynamic_cast< ComputeConfig * >( c );
  if( ! cc ) {
   delete c;
   throw( std::logic_error( cfg + " is not a ComputeConfig" ) );
   }
  lbf->set_ComputeConfig( cc );
  delete cc;

  v_dual_pair dp;
  for( Index k = 0 ; k < 2 ; ++k )
   dp.push_back( LagBFunction::dual_pair( & y[ k ] ,
			    new LinearFunction( { { & x[ k ] , 1 } } ) ) );
  lbf->set_dual_pairs( std::move( dp ) );
  lbf->set_par( C05Function::intGPMaxSz , 3 );

  outer_obj = new FRealObjective( outer , lbf );
  outer_obj->set_sense( Objective::eMax , eNoMod );
  outer->set_objective( outer_obj , eNoMod );
  fake = new FakeSolver();
  outer->register_Solver( fake );
  }

 /// the point that the inner Solver gives at y is stored as entry name
 void store( Index name , const std::vector< double > & yv ) {
  for( Index k = 0 ; k < 2 ; ++k )
   y[ k ].set_value( yv[ k ] );
  assert( lbf->compute() == Solver::kOK );
  assert( lbf->has_linearization() );
  double g[ 2 ];
  lbf->get_linearization_coefficients( g );
  lbf->get_linearization_constant();
  lbf->store_linearization( name , eNoMod );
  }

 ~SideRig() {
  outer->unregister_Solvers( true );
  lbf->set_ComputeConfig( nullptr );
  static_cast< FRealObjective * >( outer->get_objective() )->set_function(
						       nullptr , eNoMod , true );
  delete outer;
  delete outer_obj;
  delete inner_obj;
  }
 };

/*--------------------------------------------------------------------------*/
/// the C05FunctionMod that the LagBFunction has issued, and the groups

struct Issued {
 std::vector< std::shared_ptr< C05FunctionMod > > alone;
 std::vector< std::vector< std::shared_ptr< C05FunctionMod > > > groups;
 };

static Issued issued( SideRig & r )
{
 Issued is;
 for( const auto & mod : r.fake->get_Modification_list() ) {
  if( auto gm = std::dynamic_pointer_cast< GroupModification >( mod ) ) {
   std::vector< std::shared_ptr< C05FunctionMod > > sub;
   for( const auto & m : gm->sub_Modifications() )
    if( auto cm = std::dynamic_pointer_cast< C05FunctionMod >( m ) )
     sub.push_back( cm );
   if( ! sub.empty() )
    is.groups.push_back( std::move( sub ) );
   }
  else
   if( auto cm = std::dynamic_pointer_cast< C05FunctionMod >( mod ) )
    is.alone.push_back( cm );
  }
 return( is );
 }

/*--------------------------------------------------------------------------*/

static bool is_mod( const std::shared_ptr< C05FunctionMod > & m , int type ,
		    const Subset & which , bool inf = false )
{
 const auto w = m->which();
 return( ( m->type() == type ) &&
	 ( inf ? std::isinf( m->shift() ) : std::isnan( m->shift() ) ) &&
	 ( Subset( w.begin() , w.end() ) == which ) );
 }

/*--------------------------------------------------------------------------*/
/* With intPoolSides 1 (LagBFCfg-sides.txt), the global pool holds the
 * points ( 2 , 0 , 0 ), ( 2 , 2 , 0 ) and ( 0 , 0 , 0 ) as entries 0, 1 and
 * 2, and the right-hand side of r goes from 4 to 1: entry 0 is moved to
 * ( 1 , 0 , 0 ), whose linearization is ( g , c x ) = ( ( 1 , 0 ) , 1 ),
 * entry 1 is moved to ( 2 , -1 , 0 ), out of the box, and deleted, entry 2
 * is feasible as it is. The LagBFunction issues one GroupModification with
 * AllLinearizationChanged { 0 } and then GlobalPoolRemoved { 1 }, both
 * with shift() NaN, and the dual values set in the inner Block before the
 * change are there after it, which the write() of the SideSolution would
 * otherwise overwrite. With entries 0 and 2 only, the same change issues
 * AllLinearizationChanged { 0 } alone. With intPoolSides 0 (LagBFCfg-Box.txt)
 * nothing is moved and GlobalPoolRemoved { 0 , 1 } is issued alone, with
 * the infinite shift() of a value that the tighter side moves one way only
 * [see shift_of() in LagBFunction.cpp]. */

static void test_pool_follows_sides( void )
{
 // with intPoolSides 1, a move and a deletion
 {
  SideRig r( "LagBFCfg-sides.txt" );
  expect( r.lbf->get_int_par( LagBFunction::intPoolSides ) == 1 ,
	  "LagBFCfg-sides.txt does not give intPoolSides 1" );
  r.store( 0 , { -2 , 0 } );
  r.store( 1 , { -2 , -2 } );
  r.store( 2 , { 0 , 0 } );
  r.r.set_dual( 7 );
  r.lb.set_dual( -5 );
  r.fake->get_Modification_list().clear();
  r.r.set_rhs( 1 , eModBlck );

  const auto is = issued( r );
  expect( is.alone.empty() , "intPoolSides 1: a C05FunctionMod is issued "
	  "outside of the GroupModification" );
  expect( ( is.groups.size() == 1 ) && ( is.groups[ 0 ].size() == 2 ) &&
	  is_mod( is.groups[ 0 ][ 0 ] ,
		  C05FunctionMod::AllLinearizationChanged , { 0 } ) &&
	  is_mod( is.groups[ 0 ][ 1 ] , C05FunctionMod::GlobalPoolRemoved ,
		  { 1 } ) ,
	  "intPoolSides 1: not one GroupModification with "
	  "AllLinearizationChanged { 0 } and GlobalPoolRemoved { 1 }, "
	  "shift() NaN" );
  expect( ( r.lbf->get_pool_moved() == 1 ) &&
	  ( r.lbf->get_pool_purged() == 1 ) ,
	  "intPoolSides 1: moved " + std::to_string( r.lbf->get_pool_moved() )
	  + " and purged " + std::to_string( r.lbf->get_pool_purged() ) +
	  ", expected 1 and 1" );
  expect( ( r.r.get_dual() == 7 ) && ( r.lb.get_dual() == -5 ) ,
	  "intPoolSides 1: the dual values of the inner Block are " +
	  std::to_string( r.r.get_dual() ) + " and " +
	  std::to_string( r.lb.get_dual() ) + ", not 7 and -5" );

  std::vector< double > g( 2 );
  r.lbf->get_linearization_coefficients( g.data() , Block::INFRange , 0 );
  const double a0 = r.lbf->get_linearization_constant( 0 );
  expect( equal( g[ 0 ] , 1 ) && equal( g[ 1 ] , 0 ) && equal( a0 , 1 ) ,
	  "intPoolSides 1: the moved entry has g = ( " +
	  std::to_string( g[ 0 ] ) + " , " + std::to_string( g[ 1 ] ) +
	  " ) and constant " + std::to_string( a0 ) +
	  ", expected ( 1 , 0 ) and 1" );
  expect( std::isnan( r.lbf->get_linearization_constant( 1 ) ) ,
	  "intPoolSides 1: the deleted entry is still there" );
  expect( equal( r.lbf->get_linearization_constant( 2 ) , 0 ) ,
	  "intPoolSides 1: the entry that stays has changed" );
  }

 // with intPoolSides 1, a move and no deletion
 {
  SideRig r( "LagBFCfg-sides.txt" );
  r.store( 0 , { -2 , 0 } );
  r.store( 2 , { 0 , 0 } );
  r.fake->get_Modification_list().clear();
  r.r.set_rhs( 1 , eModBlck );

  const auto is = issued( r );
  expect( is.groups.empty() && ( is.alone.size() == 1 ) &&
	  is_mod( is.alone[ 0 ] , C05FunctionMod::AllLinearizationChanged ,
		  { 0 } ) ,
	  "intPoolSides 1 with no deletion: not AllLinearizationChanged "
	  "{ 0 } alone" );
  expect( ( r.lbf->get_pool_moved() == 1 ) &&
	  ( r.lbf->get_pool_purged() == 0 ) ,
	  "intPoolSides 1 with no deletion: moved " +
	  std::to_string( r.lbf->get_pool_moved() ) + " and purged " +
	  std::to_string( r.lbf->get_pool_purged() ) + ", expected 1 and 0" );
  }

 // with intPoolSides 0, the deletion of all that the new side cuts off
 {
  SideRig r( "LagBFCfg-Box.txt" );
  expect( r.lbf->get_int_par( LagBFunction::intPoolSides ) == 0 ,
	  "LagBFCfg-Box.txt does not leave intPoolSides at 0" );
  r.store( 0 , { -2 , 0 } );
  r.store( 1 , { -2 , -2 } );
  r.store( 2 , { 0 , 0 } );
  r.fake->get_Modification_list().clear();
  r.r.set_rhs( 1 , eModBlck );

  const auto is = issued( r );
  expect( is.groups.empty() && ( is.alone.size() == 1 ) &&
	  is_mod( is.alone[ 0 ] , C05FunctionMod::GlobalPoolRemoved ,
		  { 0 , 1 } , true ) ,
	  "intPoolSides 0: not GlobalPoolRemoved { 0 , 1 } alone, with "
	  "the infinite shift of a value that moves one way only" );
  expect( ( r.lbf->get_pool_moved() == 0 ) &&
	  ( r.lbf->get_pool_purged() == 2 ) ,
	  "intPoolSides 0: moved " + std::to_string( r.lbf->get_pool_moved() )
	  + " and purged " + std::to_string( r.lbf->get_pool_purged() ) +
	  ", expected 0 and 2" );
  }

 std::cout << "global pool following the sides: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* With intPoolSides 1 and a SideBlock that checks a SideSolution out of its
 * values, the global pool holds the point ( 2 , 0 , 0 ) as entries 0 and 2
 * and their half-and-half combination as entry 1, convexified, all with
 * constant 2; x0 is fixed at 2 and the right-hand side of r goes from 4 to
 * 1. Each entry is moved to ( 1 , 0 , 0 ), which the check accepts but the
 * fixed x0 does not let be written, and the original is put back. If the
 * check looks at r (physical 1), the original is cut off and purged, and the
 * handler of eColumnPurged takes the three entries as they were before the
 * move: the constant 2, convexified for entry 1 only, and, under eager
 * (intPoolExtMem 0), the subgradient cache of the points. If it does not
 * (physical 2), the three entries stay in the pool with constant 2. */

static void test_pool_side_write_fails( int physical )
{
 const std::string head = "a move that cannot be written, physical " +
                          std::to_string( physical ) + ": ";
 SideRig r( "LagBFCfg-sides.txt" );
 r.inner->physical = physical;
 r.store( 0 , { -2 , 0 } );
 r.store( 2 , { -2 , 0 } );
 r.lbf->store_combination_of_linearizations( { { 0 , 0.5 } , { 2 , 0.5 } } ,
					     1 , eNoMod );
 r.x[ 0 ].set_value( 2 );
 r.x[ 0 ].is_fixed( true );

 std::vector< LagBFunction::gpool_el > purged;
 auto lbf = r.lbf;
 const auto id = lbf->set_event_handler( LagBFunction::eColumnPurged ,
					 [ lbf , & purged ]( void ) -> int {
  purged.push_back( lbf->release_current_purged_solution() );
  return( LagBFunction::eContinue );
  } );
 r.r.set_rhs( 1 , eModBlck );
 lbf->reset_event_handler( LagBFunction::eColumnPurged , id );

 const Index np = ( physical == 1 ) ? 3 : 0;
 expect( ( lbf->get_pool_moved() == 0 ) && ( purged.size() == np ) ,
	 head + "moved " + std::to_string( lbf->get_pool_moved() ) +
	 " and purged " + std::to_string( purged.size() ) + ", expected 0 and "
	 + std::to_string( np ) );
 const bool eager = ( lbf->get_int_par( LagBFunction::intPoolExtMem ) == 0 );
 for( Index k = 0 ; k < purged.size() ; ++k ) {
  const auto & el = purged[ k ];
  const auto s = static_cast< const SideSolution * >( el.sol );
  expect( s && equal( s->x[ 0 ] , 2 ) && equal( s->x[ 1 ] , 0 ) ,
	  head + "entry " + std::to_string( k ) +
	  " is not the original point" );
  expect( equal( el.value , eager ? 2 : 0 ) ,
	  head + "entry " + std::to_string( k ) + " has constant " +
	  std::to_string( el.value ) + ", expected " + ( eager ? "2" : "0" ) );
  expect( el.convexified == ( k == 1 ) ,
	  head + "entry " + std::to_string( k ) +
	  ( el.convexified ? " is" : " is not" ) + " convexified" );
  expect( ( k == 1 ) || ( ! eager ) || ( ! el.conv_active.empty() ) ,
	  head + "entry " + std::to_string( k ) +
	  " has lost its subgradient cache" );
  delete el.sol;
  }
 if( physical == 2 )
  for( Index k = 0 ; k < 3 ; ++k ) {
   const double a = lbf->get_linearization_constant( k );
   expect( equal( a , 2 ) , head + "entry " + std::to_string( k ) +
	   " stays with constant " + std::to_string( a ) + ", expected 2" );
   }

 std::cout << "global pool with a move that cannot be written, physical "
	   << physical << ": done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* With intPoolSides 0, the global pool holds ( 2 , 0 , 0 ), ( 0 , 0 , 0 )
 * and their half-and-half combination ( 1 , 0 , 0 ), convexified, as
 * entries 0, 1 and 2, with constants 2, 0 and 1. Fixing x0 at 0 purges
 * entries 0 and 2, which the handler of eColumnPurged takes; with cost
 * true, the cost of x0 then goes from 1 to 3, which the entries out of the
 * pool do not follow. Given back by restore_purged_solutions() after x0 is
 * unfixed, they take positions 0 and 2: entry 0 with the constant at the
 * current cost, 6 or 2, entry 2, whose constant cannot be computed again at
 * its point, as it was, 1, if the cost has not changed, and deleted if it
 * has. Given back while x0 is still fixed at 0, both are deleted, since
 * neither can be written in the inner Block. */

static void test_restore_purged( bool unfix , bool cost )
{
 const std::string head = std::string( "purged entries given back " ) +
                          ( unfix ? "after" : "before" ) + " the unfixing" +
                          ( cost ? ", a cost changed: " : ": " );
 SideRig r( "LagBFCfg-Box.txt" );
 r.store( 0 , { -2 , 0 } );
 r.store( 1 , { 0 , 0 } );
 r.lbf->store_combination_of_linearizations( { { 0 , 0.5 } , { 1 , 0.5 } } ,
					     2 , eNoMod );

 LagBFunction::v_gpool_el purged;
 auto lbf = r.lbf;
 const auto id = lbf->set_event_handler( LagBFunction::eColumnPurged ,
					 [ lbf , & purged ]( void ) -> int {
  purged.push_back( lbf->release_current_purged_solution() );
  return( LagBFunction::eContinue );
  } );
 r.x[ 0 ].set_value( 0 );
 r.x[ 0 ].is_fixed( true );
 lbf->reset_event_handler( LagBFunction::eColumnPurged , id );
 expect( purged.size() == 2 , head + std::to_string( purged.size() ) +
	 " entries purged by the fixing, expected 2" );

 if( cost )
  static_cast< LinearFunction * >( r.inner_obj->get_function() )
   ->modify_coefficient( 0 , 3 );
 if( unfix )
  r.x[ 0 ].is_fixed( false );
 r.fake->get_Modification_list().clear();
 lbf->restore_purged_solutions( std::move( purged ) );

 const double a0 = lbf->get_linearization_constant( 0 );
 const double a1 = lbf->get_linearization_constant( 1 );
 const double a2 = lbf->get_linearization_constant( 2 );
 if( unfix ) {
  const bool ok = cost ? ( equal( a0 , 6 ) && std::isnan( a2 ) )
		       : ( equal( a0 , 2 ) && equal( a2 , 1 ) );
  expect( ok && equal( a1 , 0 ) ,
	  head + "the constants are " + std::to_string( a0 ) + ", " +
	  std::to_string( a1 ) + " and " + std::to_string( a2 ) +
	  ( cost ? ", expected 6, 0 and NaN" : ", expected 2, 0 and 1" ) );
  }
 else
  expect( std::isnan( a0 ) && equal( a1 , 0 ) && std::isnan( a2 ) ,
	  head + "the constants are " + std::to_string( a0 ) + ", " +
	  std::to_string( a1 ) + " and " + std::to_string( a2 ) +
	  ", expected NaN, 0 and NaN" );

 std::cout << head << "done" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/*------------------- THE COLUMNS OF THE LAGRANGIAN TERM -------------------*/
/*--------------------------------------------------------------------------*/

/* The inner Block has four ColVariable x0, ..., x3 and the linear Objective
 * 1 x0 + 2 x1: x2 enters the Objective (with cost 0) as soon as a Lagrangian
 * term has it, x3 is never in any. The multipliers y are ColVariable held by
 * the Rig, as the Lagrangian pairs only point to them. */

struct Rig {
 std::vector< ColVariable > * x;
 std::vector< ColVariable > y;
 LagBFunction * f;
 FRealObjective * obj;

 Rig( void ) : y( 8 ) {
  auto block = new AbstractBlock();
  x = new std::vector< ColVariable >( 4 );
  block->add_static_variable( *x , "x" );
  obj = new FRealObjective( nullptr ,
			    new LinearFunction( { { X( 0 ) , 1 } ,
						  { X( 1 ) , 2 } } ) );
  block->set_objective( obj , eNoMod );
  f = new LagBFunction( block );
  }

 // the LagBFunction deletes the inner Block, not what is given to it
 ~Rig( void ) { delete f; delete obj; delete x; }

 ColVariable * X( Index j ) { return( & ( *x )[ j ] ); }

 // the Lagrangian pair < y[ k ] , sum_j a_j x_j > for terms { { j , a_j } }
 LagBFunction::dual_pair pair( Index k ,
			       std::vector< std::pair< Index , double > > t ) {
  LinearFunction::v_coeff_pair cp;
  for( auto & el : t )
   cp.push_back( { X( el.first ) , el.second } );
  return( LagBFunction::dual_pair( & y[ k ] ,
				    new LinearFunction( std::move( cp ) ) ) );
  }

 // the by-column representation A^j of x_j, which must be there
 const v_mon_pair & A( Index j ) {
  auto col = f->get_A_by_col( X( j ) );
  assert( col );
  return( col->second );
  }

 // the original cost c_j of x_j
 double c( Index j ) { return( f->get_A_by_col( X( j ) )->first ); }

 // the Lagrangian cost c_j + y A^j of x_j, with the names in A^j checked to
 // be those of the current Lagrangian pairs
 double lag_cost( Index j ) {
  auto col = f->get_A_by_col( X( j ) );
  assert( col );
  double cost = col->first;
  for( auto & el : col->second ) {
   assert( el.first < f->get_num_active_var() );
   cost += static_cast< ColVariable * >(
			 f->get_active_var( el.first ) )->get_value()
    * el.second;
   }
  return( cost );
  }
 };

/*--------------------------------------------------------------------------*/

static bool same( const v_mon_pair & a , const v_mon_pair & b )
{
 if( a.size() != b.size() )
  return( false );
 for( Index i = 0 ; i < a.size() ; ++i )
  if( ( a[ i ].first != b[ i ].first ) || ( a[ i ].second != b[ i ].second ) )
   return( false );
 return( true );
 }

/*--------------------------------------------------------------------------*/

// the two pairs < y0 , x0 + 2 x1 > and < y1 , 3 x1 + 4 x2 >

static void set_two_pairs( Rig & r )
{
 v_dual_pair dp;
 dp.push_back( r.pair( 0 , { { 0 , 1 } , { 1 , 2 } } ) );
 dp.push_back( r.pair( 1 , { { 1 , 3 } , { 2 , 4 } } ) );
 r.f->set_dual_pairs( std::move( dp ) );

 assert( r.f->get_num_active_var() == 2 );
 assert( same( r.A( 0 ) , { { 0 , 1 } } ) );
 assert( same( r.A( 1 ) , { { 0 , 2 } , { 1 , 3 } } ) );
 assert( same( r.A( 2 ) , { { 1 , 4 } } ) );
 }

/*--------------------------------------------------------------------------*/

// no Lagrangian pair left: every A^j is empty and every cost is the original

static void check_empty( Rig & r )
{
 assert( r.f->get_num_active_var() == 0 );
 for( Index j = 0 ; j < 3 ; ++j )
  assert( r.A( j ).empty() );
 assert( r.c( 0 ) == 1 );
 assert( r.c( 1 ) == 2 );
 assert( r.c( 2 ) == 0 );
 }

/*--------------------------------------------------------------------------*/

// after the Lagrangian term is emptied, the single pair < z , 5 x2 > is added:
// A^2 is { < 0 , 5 > } and nothing else, since the name 0 is now z

static void check_after_readd( Rig & r )
{
 v_dual_pair dp;
 dp.push_back( r.pair( 4 , { { 2 , 5 } } ) );
 r.f->add_dual_pairs( std::move( dp ) );

 assert( r.f->get_num_active_var() == 1 );
 assert( r.A( 0 ).empty() );
 assert( r.A( 1 ).empty() );
 assert( same( r.A( 2 ) , { { 0 , 5 } } ) );

 r.y[ 4 ].set_value( 7 );
 assert( equal( r.lag_cost( 0 ) , 1 ) );
 assert( equal( r.lag_cost( 1 ) , 2 ) );
 assert( equal( r.lag_cost( 2 ) , 35 ) );
 }

/* set_dual_pairs() builds A^j for each x_j, x2 entering the Objective with
 * cost 0, and the Lagrangian costs are c_j + y A^j; x3 has no column. */

static void test_columns_set_dual_pairs( void )
{
 Rig r;
 set_two_pairs( r );

 assert( r.c( 0 ) == 1 );
 assert( r.c( 1 ) == 2 );
 assert( r.c( 2 ) == 0 );
 assert( r.f->get_A_by_col( r.X( 3 ) ) == nullptr );

 r.y[ 0 ].set_value( 10 );
 r.y[ 1 ].set_value( -1 );
 assert( equal( r.lag_cost( 0 ) , 1 + 10 ) );
 assert( equal( r.lag_cost( 1 ) , 2 + 20 - 3 ) );
 assert( equal( r.lag_cost( 2 ) , 0 - 4 ) );
 }

/*--------------------------------------------------------------------------*/

/* set_dual_pairs() called a second time replaces the Lagrangian term: the
 * columns of the first one must not survive into the second, whose pairs
 * take the names from 0 again. */

static void test_columns_set_dual_pairs_twice( void )
{
 Rig r;
 set_two_pairs( r );

 v_dual_pair dp;
 dp.push_back( r.pair( 2 , { { 0 , 6 } } ) );
 dp.push_back( r.pair( 3 , { { 2 , 8 } } ) );
 r.f->set_dual_pairs( std::move( dp ) );

 assert( r.f->get_num_active_var() == 2 );
 assert( same( r.A( 0 ) , { { 0 , 6 } } ) );
 assert( r.A( 1 ).empty() );
 assert( same( r.A( 2 ) , { { 1 , 8 } } ) );

 r.y[ 2 ].set_value( 2 );
 r.y[ 3 ].set_value( 3 );
 assert( equal( r.lag_cost( 0 ) , 1 + 12 ) );
 assert( equal( r.lag_cost( 1 ) , 2 ) );
 assert( equal( r.lag_cost( 2 ) , 24 ) );

 // and set to no pair at all
 r.f->set_dual_pairs( v_dual_pair() );
 check_empty( r );
 }

/*--------------------------------------------------------------------------*/

/* Removing all the pairs, with a Range covering them (exactly or past the
 * end) or with an empty Subset, empties every A^j; the pairs added then
 * take the names from 0. */

static void test_columns_remove_all( void )
{
 for( int how = 0 ; how < 4 ; ++how ) {
  Rig r;
  set_two_pairs( r );

  switch( how ) {
   case( 0 ): r.f->remove_variables( Range( 0 , 2 ) ); break;
   case( 1 ): r.f->remove_variables( Range( 0 , Inf< Index >() ) ); break;
   case( 2 ): r.f->remove_variables( Subset() ); break;
   default:   r.f->remove_variables( Subset( { 1 , 0 } ) );
   }

  check_empty( r );
  check_after_readd( r );
  }
 }

/*--------------------------------------------------------------------------*/

/* Partial removals keep the pairs left, renamed, in A^j, and the pairs
 * added afterwards take the names that follow. */

static void test_columns_remove_some( void )
{
 {  // a Range with the first pair
  Rig r;
  set_two_pairs( r );
  r.f->remove_variables( Range( 0 , 1 ) );
  assert( r.f->get_num_active_var() == 1 );
  assert( r.A( 0 ).empty() );
  assert( same( r.A( 1 ) , { { 0 , 3 } } ) );
  assert( same( r.A( 2 ) , { { 0 , 4 } } ) );

  v_dual_pair dp;
  dp.push_back( r.pair( 4 , { { 0 , 5 } , { 1 , -1 } } ) );
  r.f->add_dual_pairs( std::move( dp ) );
  assert( same( r.A( 0 ) , { { 1 , 5 } } ) );
  assert( same( r.A( 1 ) , { { 0 , 3 } , { 1 , -1 } } ) );
  assert( same( r.A( 2 ) , { { 0 , 4 } } ) );

  r.y[ 1 ].set_value( 2 );
  r.y[ 4 ].set_value( 3 );
  assert( equal( r.lag_cost( 0 ) , 1 + 15 ) );
  assert( equal( r.lag_cost( 1 ) , 2 + 6 - 3 ) );
  assert( equal( r.lag_cost( 2 ) , 8 ) );
  }
 {  // a Subset with the last pair
  Rig r;
  set_two_pairs( r );
  r.f->remove_variables( Subset( { 1 } ) );
  assert( r.f->get_num_active_var() == 1 );
  assert( same( r.A( 0 ) , { { 0 , 1 } } ) );
  assert( same( r.A( 1 ) , { { 0 , 2 } } ) );
  assert( r.A( 2 ).empty() );

  v_dual_pair dp;
  dp.push_back( r.pair( 4 , { { 2 , 5 } } ) );
  r.f->add_dual_pairs( std::move( dp ) );
  assert( same( r.A( 0 ) , { { 0 , 1 } } ) );
  assert( same( r.A( 1 ) , { { 0 , 2 } } ) );
  assert( same( r.A( 2 ) , { { 1 , 5 } } ) );
  }
 {  // an unordered Subset of three pairs out of four, and remove_variable()
  Rig r;
  v_dual_pair dp;
  dp.push_back( r.pair( 0 , { { 0 , 1 } } ) );
  dp.push_back( r.pair( 1 , { { 0 , 2 } , { 1 , 2 } } ) );
  dp.push_back( r.pair( 2 , { { 1 , 3 } } ) );
  dp.push_back( r.pair( 3 , { { 0 , 4 } , { 2 , 4 } } ) );
  r.f->set_dual_pairs( std::move( dp ) );

  r.f->remove_variables( Subset( { 2 , 0 } ) );
  assert( r.f->get_num_active_var() == 2 );
  assert( r.f->get_active_var( 0 ) == & r.y[ 1 ] );
  assert( r.f->get_active_var( 1 ) == & r.y[ 3 ] );
  assert( same( r.A( 0 ) , { { 0 , 2 } , { 1 , 4 } } ) );
  assert( same( r.A( 1 ) , { { 0 , 2 } } ) );
  assert( same( r.A( 2 ) , { { 1 , 4 } } ) );

  r.f->remove_variable( 0 );
  assert( r.f->get_num_active_var() == 1 );
  assert( same( r.A( 0 ) , { { 0 , 4 } } ) );
  assert( r.A( 1 ).empty() );
  assert( same( r.A( 2 ) , { { 0 , 4 } } ) );

  // the last pair removed by index: the Lagrangian term is empty
  r.f->remove_variable( 0 );
  check_empty( r );
  check_after_readd( r );
  }
 }

/*--------------------------------------------------------------------------*/

/* The edge cases: an empty Range and a Range past the end remove nothing,
 * adding no pair does nothing, a wrong index throws, and removing all the
 * pairs when there are none leaves the columns as they are. */

static void test_columns_edge_cases( void )
{
 Rig r;
 set_two_pairs( r );

 r.f->remove_variables( Range( 1 , 1 ) );
 r.f->remove_variables( Range( 5 , 9 ) );
 r.f->add_dual_pairs( v_dual_pair() );
 assert( r.f->get_num_active_var() == 2 );
 assert( same( r.A( 0 ) , { { 0 , 1 } } ) );
 assert( same( r.A( 1 ) , { { 0 , 2 } , { 1 , 3 } } ) );
 assert( same( r.A( 2 ) , { { 1 , 4 } } ) );

 bool thrown = false;
 try { r.f->remove_variable( 2 ); }
 catch( std::invalid_argument & ) { thrown = true; }
 assert( thrown );

 thrown = false;
 try { r.f->remove_variables( Subset( { 0 , 2 } ) ); }
 catch( std::invalid_argument & ) { thrown = true; }
 assert( thrown );

 r.f->remove_variables( Subset() );
 check_empty( r );
 r.f->remove_variables( Subset() );
 r.f->remove_variables( Range( 0 , Inf< Index >() ) );
 check_empty( r );
 check_after_readd( r );
 }

/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* The weight of the Objective of the inner Block changed with a Solver that
 * cannot handle it attached above the LagBFunction: the LagBFunction tells
 * it of the change as a change of itself, hence the change is not refused;
 * the value is then that of the Lagrangian with the costs times the weight,
 * the Lagrangian term entering with none, and a linearization stored before
 * the change, with its constant computed again, is still above it. */

/// l( y ) with the costs of the inner Block times w
static double closed_form_w( const std::vector< double > & y ,
			     const std::vector< Index > & rows , double w )
{
 double val = 0;
 for( Index j = 0 ; j < c_cost.size() ; ++j ) {
  double cy = w * c_cost[ j ];
  for( Index k = 0 ; k < rows.size() ; ++k )
   cy += y[ k ] * c_A[ rows[ k ] ][ j ];
  val += cy * ( cy >= 0 ? c_lb[ j ] : c_ub[ j ] );
  }
 for( Index k = 0 ; k < rows.size() ; ++k )
  val += y[ k ] * c_b[ rows[ k ] ];
 return( val );
 }

static void test_weight_change( void )
{
 Fixture f;
 f.lbf->set_par( C05Function::intGPMaxSz , 1 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();

 const std::vector< double > y0 = { -1 , 0.25 };
 check_at( f , y0 , { 0 , 1 } , "before the weight" );
 f.lbf->store_linearization( 0 , eNoMod );
 double g[ 2 ];
 f.lbf->get_linearization_coefficients( g , Range( 0 , 2 ) , 0 );

 bool refused = false;
 try { f.inner->set_objective_weight( 2.5 ); }
 catch( std::logic_error & ) { refused = true; }
 expect( ! refused , "a change of the weight inside the LagBFunction is "
	 "refused by a Solver above it" );

 const std::vector< std::vector< double > > ys = {
  { 0 , 0 } , { -1 , 0.25 } , { 2 , 0.5 } , { -3 , -1 } };
 for( const auto & yv : ys ) {
  f.set_y( yv );
  assert( f.lbf->compute() == Solver::kOK );
  const double lw = closed_form_w( yv , { 0 , 1 } , 2.5 );
  expect( equal( f.lbf->get_value() , lw ) , "l( y ) with the weight = " +
	  std::to_string( f.lbf->get_value() ) + ", expected " +
	  std::to_string( lw ) );
  const double alpha = f.lbf->get_linearization_constant( 0 );
  expect( lw <= alpha + g[ 0 ] * yv[ 0 ] + g[ 1 ] * yv[ 1 ] + c_eps ,
	  "the stored linearization is below l with the weight" );
  }

 std::cout << "weight of the inner Block: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that records the cutoffs it is given

class CutOffBoxSolver : public BoxSolver {
 public:

 using BoxSolver::set_par;

 void set_par( idx_type par , double value ) override {
  if( par == dblUpCutOff )
   up = value;
  if( par == dblLwCutOff )
   lw = value;
  CDASolver::set_par( par , value );
  }

 double up = std::numeric_limits< double >::quiet_NaN();
 double lw = std::numeric_limits< double >::quiet_NaN();
 };

/* The value of the LagBFunction is W v + y b, with v that of the inner
 * Solver, W the weight of the Objective of the inner Block and y b the
 * constant terms of the relaxed rows times the multipliers: a cutoff c of
 * the LagBFunction is ( c - y b ) / W for the inner Solver, and it follows
 * y b as y changes [see LagBFunction::set_par( idx_type , double )]. */

static void test_cutoffs_with_constant_terms( void )
{
 Fixture f;
 f.inner->unregister_Solvers( true );
 auto is = new CutOffBoxSolver;
 f.inner->register_Solver( is );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();
 const double w = 2.5;
 f.inner->set_objective_weight( w );

 const double up = 10;
 const double lw = -5;
 f.lbf->set_par( Function::dblUpCutOff , up );
 f.lbf->set_par( Function::dblLwCutOff , lw );

 for( const std::vector< double > & yv : { std::vector< double >{ -1 , 1 } ,
				   std::vector< double >{ 2 , 0.5 } } ) {
  f.set_y( yv );
  f.lbf->compute();
  double yb = 0;
  for( Index k = 0 ; k < yv.size() ; ++k )
   yb += yv[ k ] * c_b[ k ];
  expect( equal( is->up , ( up - yb ) / w ) , "the upper cutoff of the "
	  "inner Solver is " + std::to_string( is->up ) + ", expected " +
	  std::to_string( ( up - yb ) / w ) );
  expect( equal( is->lw , ( lw - yb ) / w ) , "the lower cutoff of the "
	  "inner Solver is " + std::to_string( is->lw ) + ", expected " +
	  std::to_string( ( lw - yb ) / w ) );
  }

 std::cout << "cutoffs with constant terms: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that keeps the estimate, and records what compute() consumes

class EstimateBoxSolver : public BoxSolver {
 public:
 void set_value_estimate( double lo , double up ) override {
  pending = { lo , up };
  }

 int compute( bool changedvars = true ) override {
  last = std::exchange( pending , std::make_pair( - Inf< double >() ,
						  Inf< double >() ) );
  ++calls;
  return( BoxSolver::compute( changedvars ) );
  }

 std::pair< OFValue , OFValue > pending{ - Inf< double >() ,
					 Inf< double >() };
 std::pair< OFValue , OFValue > last{
  std::numeric_limits< double >::quiet_NaN() ,
  std::numeric_limits< double >::quiet_NaN() };
 int calls = 0;
 };

/*--------------------------------------------------------------------------*/
/* The estimate [ lo , up ] given to the LagBFunction goes at once to its
 * inner Solver as [ ( lo - y b ) / W , ( up - y b ) / W ], as the cutoffs
 * do, and a second one replaces it; it serves the next compute() only, and
 * the inner Solver is left with none after it [see
 * LagBFunction::set_value_estimate()]. */

static void test_value_estimate_forwarded( void )
{
 Fixture f;
 f.inner->unregister_Solvers( true );
 auto is = new EstimateBoxSolver;
 f.inner->register_Solver( is );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();
 const double w = 2.5;
 f.inner->set_objective_weight( w );
 const double inf = Inf< double >();

 const std::vector< double > yv = { 2 , 0.5 };
 f.set_y( yv );
 double yb = 0;
 for( Index k = 0 ; k < yv.size() ; ++k )
  yb += yv[ k ] * c_b[ k ];

 const double lo = -5;
 const double up = 10;
 f.lbf->set_value_estimate( lo + 1 , up + 1 );
 f.lbf->set_value_estimate( lo , up );
 expect( equal( is->pending.first , ( lo - yb ) / w ) &&
	 equal( is->pending.second , ( up - yb ) / w ) ,
	 "the inner Solver is given the estimate [ " +
	 std::to_string( is->pending.first ) + " , " +
	 std::to_string( is->pending.second ) + " ], expected [ " +
	 std::to_string( ( lo - yb ) / w ) + " , " +
	 std::to_string( ( up - yb ) / w ) + " ]" );
 f.lbf->compute();
 expect( equal( is->last.first , ( lo - yb ) / w ) &&
	 equal( is->last.second , ( up - yb ) / w ) ,
	 "the inner Solver has the estimate [ " +
	 std::to_string( is->last.first ) + " , " +
	 std::to_string( is->last.second ) + " ], expected [ " +
	 std::to_string( ( lo - yb ) / w ) + " , " +
	 std::to_string( ( up - yb ) / w ) + " ]" );

 // one end infinite stays so
 f.lbf->set_value_estimate( lo , inf );
 f.lbf->compute();
 expect( equal( is->last.first , ( lo - yb ) / w ) &&
	 ( is->last.second == inf ) ,
	 "the infinite upper end of the estimate does not stay so" );

 // the next compute() gives the inner Solver no estimate
 f.lbf->compute();
 expect( ( is->last.first == - inf ) && ( is->last.second == inf ) ,
	 "the estimate of the LagBFunction serves two compute()" );
 expect( ( is->pending.first == - inf ) && ( is->pending.second == inf ) ,
	 "the inner Solver has an estimate pending after compute()" );

 std::cout << "value estimate forwarded: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The sizes of the pools: intLPMaxSz has to be positive, and intGPMaxSz not
 * negative, as for any C05Function [see LagBFunction::set_par( idx_type ,
 * int )]; a refused value changes nothing. Without an inner Solver nothing
 * is known of the value: the lower estimate is - INF and the upper one
 * + INF [see LagBFunction::get_upper_estimate()]. */

static void test_pool_sizes_and_no_Solver_estimates( void )
{
 Fixture f;
 f.lbf->set_par( C05Function::intGPMaxSz , 2 );
 f.lbf->set_par( C05Function::intLPMaxSz , 3 );
 for( int v : { 0 , -1 } ) {
  bool thrown = false;
  try { f.lbf->set_par( C05Function::intLPMaxSz , v ); }
  catch( const std::invalid_argument & ) { thrown = true; }
  expect( thrown && ( f.lbf->get_int_par( C05Function::intLPMaxSz ) == 3 ) ,
	  "intLPMaxSz " + std::to_string( v ) + " is not refused" );
  }
 bool thrown = false;
 try { f.lbf->set_par( C05Function::intGPMaxSz , -1 ); }
 catch( const std::invalid_argument & ) { thrown = true; }
 expect( thrown && ( f.lbf->get_int_par( C05Function::intGPMaxSz ) == 2 ) ,
	 "intGPMaxSz -1 is not refused" );
 f.lbf->set_par( C05Function::intGPMaxSz , 0 );
 expect( f.lbf->get_int_par( C05Function::intGPMaxSz ) == 0 ,
	 "intGPMaxSz 0 is not taken" );

 f.lbf->set_par( LagBFunction::intInnrSlvr , -1 );
 expect( f.lbf->get_lower_estimate() == - Inf< double >() ,
	 "without an inner Solver the lower estimate is not - INF" );
 expect( f.lbf->get_upper_estimate() == Inf< double >() ,
	 "without an inner Solver the upper estimate is not + INF" );

 std::cout << "pool sizes and estimates without a Solver: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A Lagrangian cost within the rounding of its own terms is written as 0:
 * with y = ( 1 , 1 - 2^-51 ) the cost of x_1 is - 2 + y_0 + y_1 = - 2^-51,
 * below 3 eps ( |c_1| + |y_0| + |y_1| ), which is a cancellation and not a
 * cost, while the costs of x_0 and x_2 are written as they are. */

static void test_cost_cancellation( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );

 const double y1 = 1 - std::ldexp( 1.0 , -51 );
 f.set_y( { 1 , y1 } );
 assert( f.lbf->compute() == Solver::kOK );

 const auto & cost = static_cast< LinearFunction * >(
			      f.inner_obj->get_function() )->get_v_var();
 expect( cost[ 1 ].second == 0 , "cost cancellation: the cost of x_1 is " +
	 std::to_string( cost[ 1 ].second ) + ", expected exactly 0" );
 expect( equal( cost[ 0 ].second , c_cost[ 0 ] + 1 ) ,
	 "cost cancellation: the cost of x_0 is wrong" );
 expect( equal( cost[ 2 ].second , c_cost[ 2 ] - 2 * y1 ) ,
	 "cost cancellation: the cost of x_2 is wrong" );

 std::cout << "cost cancellation: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The Modification of the inner Block handled after the inner Block has
 * changed further, as a Solver does that gives the inner Block back to its
 * father while it does not need it: a change of a cost, then a Variable
 * fixed at a value other than that of the linearization in the global
 * pool. When the change of the cost is handled, the Variable is fixed
 * already and the Solution of the pool cannot be written; the change is
 * handled all the same, and the fixing deletes the linearization. */

static void test_fixed_after_cost_change( void )
{
 Fixture f;
 f.lbf->set_par( C05Function::intGPMaxSz , 1 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );

 // c^y_0 = -2, hence x*_0 = 2
 check_at( f , { -3 , -1 } , { 0 , 1 } , "before the fixing" );
 f.lbf->store_linearization( 0 , eNoMod );
 assert( f.lbf->is_linearization_there( 0 ) );

 // the inner Block given to another father, which keeps its Modification
 const auto father = f.inner->get_f_Block();
 const bool there = f.inner->anyone_there();
 AbstractBlock other;
 auto keep = new FakeSolver();
 other.register_Solver( keep );
 f.inner->set_f_Block( & other );
 f.inner->anyone_there( true );

 static_cast< LinearFunction * >( f.inner_obj->get_function() )
  ->modify_coefficient( 0 , 3 );
 ( *f.x )[ 0 ].set_value( 1 );
 ( *f.x )[ 0 ].is_fixed( true );

 const auto mods = keep->get_Modification_list();
 keep->get_Modification_list().clear();
 f.inner->set_f_Block( father );
 f.inner->anyone_there( there );

 bool thrown = false;
 try {
  for( const auto & mod : mods )
   f.lbf->add_Modification( mod );
  }
 catch( const std::exception & e ) {
  thrown = true;
  std::cout << e.what() << std::endl;
  }
 expect( ! thrown , "a change of a cost handled after a Variable is fixed "
	 "throws" );
 expect( ! f.lbf->is_linearization_there( 0 ) , "the linearization of a "
	 "point with a fixed Variable at another value is not deleted" );

 other.unregister_Solvers( true );

 std::cout << "Variable fixed after a change of a cost: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The interval of the change of the LagBFunction after a change of a cost
 * of the inner Block [see FunctionMod::shift_lower()] has to bound it also
 * when the inner Solver solves the continuous relaxation of the inner
 * Block: with x_0 integer in the box [ 0 , 1.5 ] and its cost up by 1, the
 * change ranges over the weight of the Objective times [ 0 , 1.5 ], not
 * times [ 0 , 1 ] as the box made integer would say. */

static void test_integer_box_interval( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();
 ( *f.x )[ 0 ].is_integer( true , eNoMod );
 ( *f.box )[ 0 ].set_rhs( 1.5 , eNoMod );
 f.set_y( { -3 , -1 } );
 assert( f.lbf->compute() == Solver::kOK );
 f.fake->get_Modification_list().clear();

 static_cast< LinearFunction * >( f.inner_obj->get_function() )
   ->modify_coefficient( 0 , c_cost[ 0 ] + 1 );

 bool any = false;
 for( const auto & mod : f.fake->get_Modification_list() )
  if( const auto cm = std::dynamic_pointer_cast< C05FunctionMod >( mod ) )
   if( cm->type() == C05FunctionMod::AlphaChanged ) {
    any = true;
    const double lo = cm->shift_lower();
    const double hi = cm->shift_upper();
    expect( ( lo <= 0 ) && ( hi >= 0 ) &&
	      ( std::max( -lo , hi ) >= 1.5 - 1e-12 ) ,
	    "integer box: the interval of the change is [ " +
	      std::to_string( lo ) + " , " + std::to_string( hi ) +
	      " ], which misses 1.5 times the weight" );
    }
 expect( any , "integer box: the change of a cost is not told" );

 std::cout << "integer Variable with a fractional box: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A Variable of the inner Block fixed and then no longer fixed, as a Solver
 * above does when it goes down and back up a tree: the fixing shrinks the
 * feasible region of the inner Block, deleting the linearization of the
 * global pool whose point it cuts off, and the unfixing grows it, which
 * takes away no linearization but changes the value of the LagBFunction all
 * the same. If the inner Block is a minimization one, the Solver above has
 * to be told that the value does not decrease with C05FunctionMod of shift
 * +INF, and then that it does not increase with one of shift -INF; the
 * other way round if it is a maximization one. */

static void test_unfixing_told( bool max )
{
 Fixture f( {} , max ? Objective::eMax : Objective::eMin );
 f.lbf->set_par( C05Function::intGPMaxSz , 1 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();

 // true if the Solver has been told, only with C05FunctionMod of that shift
 const auto told = [ &f ]( double shift ) {
  bool any = false;
  for( const auto & mod : f.fake->get_Modification_list() )
   if( const auto cm = std::dynamic_pointer_cast< C05FunctionMod >( mod ) ) {
    if( cm->shift() != shift )
     return( false );
    any = true;
    }
  return( any );
  };

 // the linearization of the point at y = ( -3 , -1 ) in the global pool,
 // whose x_0 is then fixed at the other end of its box
 f.set_y( { -3 , -1 } );
 assert( f.lbf->compute() == Solver::kOK );
 assert( f.lbf->has_linearization() );
 std::vector< double > g( f.lbf->get_num_active_var() );
 f.lbf->get_linearization_coefficients( g.data() );
 f.lbf->store_linearization( 0 , eNoMod );
 assert( f.lbf->is_linearization_there( 0 ) );
 f.fake->get_Modification_list().clear();

 const std::string sense = max ? "maximization" : "minimization";
 const std::string var = " of a Variable of the " + sense + " inner Block";
 const double up = max ? -Inf< double >() : Inf< double >();
 const double x0 = ( *f.x )[ 0 ].get_value();
 ( *f.x )[ 0 ].set_value( x0 == c_lb[ 0 ] ? c_ub[ 0 ] : c_lb[ 0 ] );
 ( *f.x )[ 0 ].is_fixed( true );
 expect( told( up ) , "the fixing" + var + " is not told with shift " +
		       std::to_string( up ) );
 expect( ! f.lbf->is_linearization_there( 0 ) ,
	 "the fixing" + var + " does not delete the linearization it cuts" );
 f.fake->get_Modification_list().clear();

 ( *f.x )[ 0 ].is_fixed( false );
 expect( told( -up ) , "the unfixing" + var + " is not told with shift " +
			std::to_string( -up ) );

 if( ! max )
  check_at( f , { -3 , -1 } , { 0 , 1 } , "after the unfixing" );

 std::cout << "Variable no longer fixed, " << sense << ": done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* With intNoSol the global pool holds no Solution to check, and a change
 * that may shrink the feasible region of the inner Block, as the fixing of
 * a Variable, deletes all of it: the Solver above has to be told so with a
 * C05FunctionMod of type GlobalPoolRemoved and an empty which(), i.e., all
 * the linearizations, and not with one of type NothingChanged, which would
 * let it keep in its bundle the linearizations the pool no longer has. */

static void test_no_solution_flush( void )
{
 Fixture f;
 f.lbf->set_par( C05Function::intGPMaxSz , 1 );
 f.lbf->set_par( LagBFunction::intNoSol , 1 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();

 f.set_y( { -3 , -1 } );
 assert( f.lbf->compute() == Solver::kOK );
 assert( f.lbf->has_linearization() );
 std::vector< double > g( f.lbf->get_num_active_var() );
 f.lbf->get_linearization_coefficients( g.data() );
 f.lbf->store_linearization( 0 , eNoMod );
 assert( f.lbf->is_linearization_there( 0 ) );
 f.fake->get_Modification_list().clear();

 ( *f.x )[ 0 ].set_value( c_lb[ 0 ] );
 ( *f.x )[ 0 ].is_fixed( true );

 bool all = false;
 for( const auto & mod : f.fake->get_Modification_list() )
  if( const auto cm = std::dynamic_pointer_cast< C05FunctionMod >( mod ) )
   if( ( cm->type() == C05FunctionMod::GlobalPoolRemoved ) &&
       cm->which().empty() )
    all = true;
 expect( ! f.lbf->is_linearization_there( 0 ) ,
	 "with intNoSol the fixing of a Variable does not empty the pool" );
 expect( all , "with intNoSol the emptied pool is not told with a "
	 "GlobalPoolRemoved of all the linearizations" );
 expect( f.lbf->get_pool_purged() == 1 , "with intNoSol the emptied pool "
	 "counts " + std::to_string( f.lbf->get_pool_purged() ) +
	 " entries deleted, expected 1" );

 std::cout << "intNoSol, the pool emptied: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The quadratic coefficients of the Objective of the inner Block multiplied
 * by 3, as a change of scale does, with the linear ones written back at the
 * original costs, and its constant term set to 0.75. The global pool
 * holds the linearizations of two points and their convex combination
 * with weights 1/2: the constant of each of the first two has to be the
 * cost of its point at the new coefficients; the third, whose constant is
 * the combination of the two costs and not the cost of the combination,
 * has to be deleted, and the Solver above told so, with intPoolQuadMem 0,
 * and to be the combination of the new costs with intPoolQuadMem 1. */

/// the cost of the point xv with the quadratic coefficients q times s and
/// the constant term c0
static double quad_cost( const std::vector< double > & xv , double s ,
			 double c0 = 0 )
{
 double val = c0;
 for( Index j = 0 ; j < c_cost.size() ; ++j )
  val += c_cost[ j ] * xv[ j ] + s * c_quad[ j ] * xv[ j ] * xv[ j ];
 return( val );
 }

static void test_quad_cost_change( int extmem , int quadmem )
{
 const std::string where = "quadratic costs, intPoolExtMem " +
  std::to_string( extmem ) + ", intPoolQuadMem " + std::to_string( quadmem );

 Fixture f( c_quad );
 f.lbf->set_par( LagBFunction::intPoolExtMem , extmem );
 f.lbf->set_par( LagBFunction::intPoolQuadMem , quadmem );
 f.lbf->set_par( C05Function::intGPMaxSz , 3 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();

 // the two points, x* = ( 1 , 1 , 1 ) and x* = ( 0 , -0.5 , 1 ), whose
 // combination has squares other than the combination of their squares
 const std::vector< std::vector< double > > ys = { { -3 , -1 } ,
						     { 2 , 0.5 } };
 std::vector< std::vector< double > > xs( ys.size() );
 for( Index k = 0 ; k < ys.size() ; ++k ) {
  f.set_y( ys[ k ] );
  assert( f.lbf->compute() == Solver::kOK );
  assert( f.lbf->has_linearization() );
  double g[ 2 ];
  f.lbf->get_linearization_coefficients( g );
  for( auto & xj : *f.x )
   xs[ k ].push_back( xj.get_value() );
  f.lbf->store_linearization( k , eNoMod );
  }
 f.lbf->store_combination_of_linearizations( { { 0 , 0.5 } , { 1 , 0.5 } } ,
					     2 , eNoMod );
 for( Index k = 0 ; k < ys.size() ; ++k )
  expect( equal( f.lbf->get_linearization_constant( k ) ,
		 quad_cost( xs[ k ] , 1 ) ) ,
	  where + ": constant " + std::to_string( k ) + " before the change" );

 f.fake->get_Modification_list().clear();
 std::vector< double > nq( c_quad );
 for( auto & qj : nq )
  qj *= 3;
 static_cast< DQuadFunction * >( f.inner_obj->get_function() )->modify_terms(
	    nq.cbegin() , c_cost.cbegin() , Range( 0 , c_cost.size() ) );
 const double c0 = 0.75;
 static_cast< DQuadFunction * >( f.inner_obj->get_function()
				 )->set_constant_term( c0 );

 for( Index k = 0 ; k < ys.size() ; ++k ) {
  const double got = f.lbf->get_linearization_constant( k );
  const double exp = quad_cost( xs[ k ] , 3 , c0 );
  expect( equal( got , exp ) , where + ": constant " + std::to_string( k ) +
	  " = " + std::to_string( got ) + ", expected " +
	  std::to_string( exp ) );
  }

 if( quadmem ) {
  expect( f.lbf->is_linearization_there( 2 ) ,
	  where + ": the convexified linearization is deleted" );
  if( f.lbf->is_linearization_there( 2 ) ) {
   const double got = f.lbf->get_linearization_constant( 2 );
   const double exp = ( quad_cost( xs[ 0 ] , 3 , c0 ) +
			quad_cost( xs[ 1 ] , 3 , c0 ) ) / 2;
   expect( equal( got , exp ) , where + ": convexified constant = " +
	   std::to_string( got ) + ", expected " + std::to_string( exp ) );
   }
  }
 else {
  expect( ! f.lbf->is_linearization_there( 2 ) ,
	  where + ": the convexified linearization is not deleted" );
  bool told = false;
  for( const auto & mod : f.fake->get_Modification_list() )
   if( const auto cm = std::dynamic_pointer_cast< C05FunctionMod >( mod ) )
    if( ( cm->type() == C05FunctionMod::GlobalPoolRemoved ) &&
	( cm->which() == Subset( { 2 } ) ) )
     told = true;
  expect( told , where + ": the deletion is not told to the Solver" );
  }
 const unsigned long purged = quadmem ? 0 : 1;
 expect( f.lbf->get_pool_purged() == purged , where + ": " +
	 std::to_string( f.lbf->get_pool_purged() ) + " entries counted as "
	 "deleted, expected " + std::to_string( purged ) );

 std::cout << where << ": done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The Variable x_1 removed from the Objective of the inner Block, by a
 * range or by a subset. The global pool is that of test_quad_cost_change():
 * the constant of each point has to lose c_1 x^*_1 + q_1 ( x^*_1 )^2, that
 * of the convexified entry the combination of those terms of the two points
 * with intPoolQuadMem 1, while with intPoolQuadMem 0 it has to be deleted,
 * since its constant is not the cost of a point. */

/// the cost of the point xv without the term of the Variable skip
static double quad_cost_without( const std::vector< double > & xv ,
				 Index skip )
{
 double val = 0;
 for( Index j = 0 ; j < c_cost.size() ; ++j )
  if( j != skip )
   val += c_cost[ j ] * xv[ j ] + c_quad[ j ] * xv[ j ] * xv[ j ];
 return( val );
 }

static void test_quad_var_removal( int extmem , int quadmem , bool sbst )
{
 const std::string where = std::string( "quadratic term removed by " ) +
  ( sbst ? "subset" : "range" ) + ", intPoolExtMem " +
  std::to_string( extmem ) + ", intPoolQuadMem " + std::to_string( quadmem );

 Fixture f( c_quad );
 f.lbf->set_par( LagBFunction::intPoolExtMem , extmem );
 f.lbf->set_par( LagBFunction::intPoolQuadMem , quadmem );
 f.lbf->set_par( C05Function::intGPMaxSz , 3 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();

 const std::vector< std::vector< double > > ys = { { -3 , -1 } ,
						     { 2 , 0.5 } };
 std::vector< std::vector< double > > xs( ys.size() );
 for( Index k = 0 ; k < ys.size() ; ++k ) {
  f.set_y( ys[ k ] );
  assert( f.lbf->compute() == Solver::kOK );
  assert( f.lbf->has_linearization() );
  double g[ 2 ];
  f.lbf->get_linearization_coefficients( g );
  for( auto & xj : *f.x )
   xs[ k ].push_back( xj.get_value() );
  f.lbf->store_linearization( k , eNoMod );
  }
 f.lbf->store_combination_of_linearizations( { { 0 , 0.5 } , { 1 , 0.5 } } ,
					     2 , eNoMod );

 f.fake->get_Modification_list().clear();
 const Index skip = 1;
 auto qf = static_cast< DQuadFunction * >( f.inner_obj->get_function() );
 if( sbst )
  qf->remove_variables( Subset( { skip } ) , true );
 else
  qf->remove_variable( skip );

 for( Index k = 0 ; k < ys.size() ; ++k ) {
  const double got = f.lbf->get_linearization_constant( k );
  const double exp = quad_cost_without( xs[ k ] , skip );
  expect( equal( got , exp ) , where + ": constant " + std::to_string( k ) +
	  " = " + std::to_string( got ) + ", expected " +
	  std::to_string( exp ) );
  }

 if( quadmem ) {
  expect( f.lbf->is_linearization_there( 2 ) ,
	  where + ": the convexified linearization is deleted" );
  if( f.lbf->is_linearization_there( 2 ) ) {
   const double got = f.lbf->get_linearization_constant( 2 );
   const double exp = ( quad_cost_without( xs[ 0 ] , skip ) +
			quad_cost_without( xs[ 1 ] , skip ) ) / 2;
   expect( equal( got , exp ) , where + ": convexified constant = " +
	   std::to_string( got ) + ", expected " + std::to_string( exp ) );
   }
  }
 else
  expect( ! f.lbf->is_linearization_there( 2 ) ,
	  where + ": the convexified linearization is not deleted" );

 std::cout << where << ": done" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* With more than 16 Lagrangian pairs is_active() reads the position of a
 * multiplier in an index that the methods changing the pairs keep: after
 * each of set_dual_pairs(), add_dual_pairs(), remove_variable() and
 * remove_variables() (a Range, an ordered and an unordered Subset), both
 * with an Observer and without, the position it gives for each multiplier
 * is checked against the one found by looking through get_active_var(),
 * also when the pairs go under 16 and over again. */

static void test_is_active_index( bool observed )
{
 const Index m = 40;
 std::vector< ColVariable > ym( m );  // outlives the Block of f
 Fixture f;
 f.outer->add_static_variable( ym , "ym" );

 auto pair = [ & ]( Index k ) {
  LinearFunction::v_coeff_pair cp;
  for( Index j = 0 ; j < c_cost.size() ; ++j )
   cp.push_back( { & ( *f.x )[ j ] , c_A[ k % 2 ][ j ] } );
  return( LagBFunction::dual_pair( & ym[ k ] ,
			 new LinearFunction( std::move( cp ) , c_b[ k % 2 ] ) ) );
  };

 const std::string who = observed ? " (with an Observer)" : "";
 auto check = [ & ]( const std::string & when ) {
  for( Index k = 0 ; k < m ; ++k ) {
   Index pos = Inf< Index >();
   for( Index i = 0 ; i < f.lbf->get_num_active_var() ; ++i )
    if( f.lbf->get_active_var( i ) == & ym[ k ] ) {
     pos = i;
     break;
     }
   const Index got = f.lbf->is_active( & ym[ k ] );
   if( got != pos ) {
    expect( false , "is_active( ym[ " + std::to_string( k ) + " ] ) = " +
	    std::to_string( got ) + " " + when + who + ", expected " +
	    std::to_string( pos ) );
    return;
    }
   }
  };

 v_dual_pair dp;
 for( Index k = 0 ; k < 20 ; ++k )
  dp.push_back( pair( k ) );
 f.lbf->set_dual_pairs( std::move( dp ) );
 if( observed )
  f.observe();
 check( "after set_dual_pairs()" );

 dp.clear();
 for( Index k = 20 ; k < m ; ++k )
  dp.push_back( pair( k ) );
 f.lbf->add_dual_pairs( std::move( dp ) );
 check( "after add_dual_pairs()" );

 f.lbf->remove_variable( 5 );
 check( "after remove_variable( 5 )" );

 f.lbf->remove_variables( Range( 3 , 10 ) );
 check( "after remove_variables( Range( 3 , 10 ) )" );

 f.lbf->remove_variables( Subset( { 0 , 7 , 8 , 20 } ) , true );
 check( "after remove_variables() of an ordered Subset" );

 f.lbf->remove_variables( Subset( { 15 , 1 , 12 } ) , false );
 check( "after remove_variables() of an unordered Subset" );

 // under 16 pairs and then over again
 f.lbf->remove_variables( Range( 0 , 12 ) );
 check( "after going under 16 pairs" );

 dp.clear();
 for( Index k : { 0 , 3 , 4 , 6 , 7 , 8 , 9 , 10 , 11 , 12 } )
  dp.push_back( pair( k ) );
 f.lbf->add_dual_pairs( std::move( dp ) );
 check( "after going over 16 pairs again" );

 f.lbf->remove_variables( Subset( { 2 , 9 } ) , true );
 check( "after the last remove_variables()" );

 std::cout << "is_active() with more than 16 pairs" << who << ": done"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* intPushCostToOwner changed on a LagBFunction that has been compute()-d,
 * whose Objective holds the Lagrangian costs, gives the same values and
 * linearizations as one configured with it from the start. The inner Block
 * has x_0 and a sub-Block with x_1 and x_2, each with its own Objective, so
 * that the Lagrangian costs are written in two Objective with
 * intPushCostToOwner 1 and in one with 0
 * [see LagBFunction::set_par( idx_type , int )]. */

struct Nested {
 AbstractBlock * outer;
 std::vector< ColVariable > * y;
 AbstractBlock * inner;
 AbstractBlock * sub;
 std::vector< ColVariable > * x0;
 std::vector< ColVariable > * x12;
 std::vector< BoxConstraint > * box0;
 std::vector< BoxConstraint > * box12;
 FRealObjective * obj0;
 FRealObjective * obj12;
 LagBFunction * lbf;

 explicit Nested( int push ) {
  inner = new AbstractBlock();
  x0 = new std::vector< ColVariable >( 1 );
  inner->add_static_variable( *x0 , "x0" );
  box0 = new std::vector< BoxConstraint >( 1 );
  inner->add_static_constraint( *box0 , "box0" );
  sub = new AbstractBlock( inner );
  x12 = new std::vector< ColVariable >( 2 );
  sub->add_static_variable( *x12 , "x12" );
  box12 = new std::vector< BoxConstraint >( 2 );
  sub->add_static_constraint( *box12 , "box12" );
  inner->add_nested_Block( sub );

  LinearFunction::v_coeff_pair cp0 , cp12;
  for( Index j = 0 ; j < c_cost.size() ; ++j ) {
   auto & bj = j ? ( *box12 )[ j - 1 ] : ( *box0 )[ 0 ];
   bj.set_variable( & var( j ) , eNoMod );
   bj.set_lhs( c_lb[ j ] , eNoMod );
   bj.set_rhs( c_ub[ j ] , eNoMod );
   ( j ? cp12 : cp0 ).push_back( { & var( j ) , c_cost[ j ] } );
   }
  obj0 = new FRealObjective( inner , new LinearFunction( std::move( cp0 ) ) );
  obj0->set_sense( Objective::eMin , eNoMod );
  inner->set_objective( obj0 , eNoMod );
  obj12 = new FRealObjective( sub , new LinearFunction( std::move( cp12 ) ) );
  obj12->set_sense( Objective::eMin , eNoMod );
  sub->set_objective( obj12 , eNoMod );

  outer = new AbstractBlock();
  y = new std::vector< ColVariable >( c_A.size() );
  outer->add_static_variable( *y , "y" );

  // the choice is made before there is an inner Block, if asked so
  lbf = new LagBFunction();
  if( push >= 0 )
   lbf->set_par( LagBFunction::intPushCostToOwner , push );
  lbf->set_inner_block( inner );
  inner->register_Solver( new BoxSolver() );

  v_dual_pair dp;
  for( Index i = 0 ; i < c_A.size() ; ++i ) {
   LinearFunction::v_coeff_pair cp;
   for( Index j = 0 ; j < c_cost.size() ; ++j )
    cp.push_back( { & var( j ) , c_A[ i ][ j ] } );
   dp.emplace_back( & ( *y )[ i ] ,
		    new LinearFunction( std::move( cp ) , c_b[ i ] ) );
   }
  lbf->set_dual_pairs( std::move( dp ) );
  }

 ColVariable & var( Index j ) {
  return( j ? ( *x12 )[ j - 1 ] : ( *x0 )[ 0 ] );
  }

 ~Nested() {
  inner->unregister_Solvers( true );
  delete lbf;  // and the inner Block, and sub with it
  delete outer;
  delete y;
  delete obj12;
  delete obj0;
  delete box12;
  delete box0;
  delete x12;
  delete x0;
  }
 };

/// computes l( y ) and the last linearization at y, in val and g
static void value_at( Nested & n , const std::vector< double > & yv ,
		      double & val , std::vector< double > & g ,
		      double & alpha )
{
 for( Index k = 0 ; k < yv.size() ; ++k )
  ( *n.y )[ k ].set_value( yv[ k ] );
 assert( n.lbf->compute() == Solver::kOK );
 val = n.lbf->get_value();
 g.assign( n.lbf->get_num_active_var() , 0 );
 assert( n.lbf->has_linearization() );
 n.lbf->get_linearization_coefficients( g.data() );
 alpha = n.lbf->get_linearization_constant();
 }

static void test_switch_PushCostToOwner( void )
{
 const std::vector< std::vector< double > > ys = {
  { -1 , 0.25 } , { 2 , 0.5 } , { -3 , -1 } , { 0.5 , 2 } };

 // compares, at each y of ys, n with one configured with push from the start
 auto compare = [ & ]( Nested & n , int push , const std::string & when ) {
  Nested ref( push );
  for( const auto & yv : ys ) {
   double v , vr , a , ar;
   std::vector< double > g , gr;
   value_at( n , yv , v , g , a );
   value_at( ref , yv , vr , gr , ar );
   const double cf = closed_form( yv , { 0 , 1 } );
   expect( equal( v , cf ) && equal( vr , cf ) , when + ": l( y ) = " +
	   std::to_string( v ) + ", from the start " + std::to_string( vr ) +
	   ", expected " + std::to_string( cf ) );
   expect( equal( a , ar ) , when + ": the constant is " +
	   std::to_string( a ) + ", from the start " + std::to_string( ar ) );
   for( Index k = 0 ; k < g.size() ; ++k )
    expect( equal( g[ k ] , gr[ k ] ) , when + ": g[ " +
	    std::to_string( k ) + " ] = " + std::to_string( g[ k ] ) +
	    ", from the start " + std::to_string( gr[ k ] ) );
   }
  };

 for( int from : { 1 , 0 } ) {
  Nested n( from );
  double v , a;
  std::vector< double > g;
  value_at( n , { 1 , -1 } , v , g , a );  // the Lagrangian costs written
  const auto to = 1 - from;
  n.lbf->set_par( LagBFunction::intPushCostToOwner , to );
  expect( n.lbf->get_int_par( LagBFunction::intPushCostToOwner ) == to ,
	  "intPushCostToOwner not changed" );
  compare( n , to , "intPushCostToOwner " + std::to_string( from ) +
	   " -> " + std::to_string( to ) );
  n.lbf->set_par( LagBFunction::intPushCostToOwner , from );
  compare( n , from , "intPushCostToOwner " + std::to_string( from ) +
	   " -> " + std::to_string( to ) + " -> " + std::to_string( from ) );
  }

 std::cout << "intPushCostToOwner changed after compute(): done"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The weight of the Objective of the sub-Block changed with
 * intPushCostToOwner 0, whence the sub-Block is not one of those whose
 * weights the LagBFunction keeps: the convex combination of the two
 * linearizations in the global pool cannot follow the change and is
 * deleted [see LagBFunction::pool_weight_change()], and get_pool_purged()
 * has to count it, while the two points stay. The BoxSolver, which refuses
 * a change of the weights below its Block, is out of the inner Block while
 * the weight changes. */

static void test_weight_change_purges( void )
{
 Nested n( 0 );
 n.lbf->set_par( C05Function::intGPMaxSz , 3 );
 const std::vector< std::vector< double > > ys = { { -3 , -1 } ,
						     { 2 , 0.5 } };
 for( Index k = 0 ; k < ys.size() ; ++k ) {
  double v , a;
  std::vector< double > g;
  value_at( n , ys[ k ] , v , g , a );
  n.lbf->store_linearization( k , eNoMod );
  }
 n.lbf->store_combination_of_linearizations( { { 0 , 0.5 } , { 1 , 0.5 } } ,
					     2 , eNoMod );

 const auto box = n.inner->get_registered_solvers().front();
 n.inner->unregister_Solver( box );
 n.sub->set_objective_weight( 2 );
 n.inner->register_Solver( box );

 expect( n.lbf->is_linearization_there( 0 ) &&
	 n.lbf->is_linearization_there( 1 ) ,
	 "weight of the sub-Block: a point is deleted" );
 expect( ! n.lbf->is_linearization_there( 2 ) ,
	 "weight of the sub-Block: the combination is not deleted" );
 expect( n.lbf->get_pool_purged() == 1 , "weight of the sub-Block: " +
	 std::to_string( n.lbf->get_pool_purged() ) + " entries counted as "
	 "deleted, expected 1" );

 std::cout << "weight of the sub-Block, the pool purged: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that records the parameters it is given

class ParBoxSolver : public BoxSolver {
 public:

 using BoxSolver::set_par;

 void set_par( idx_type par , int value ) override {
  ints[ par ] = value;
  BoxSolver::set_par( par , value );
  }

 void set_par( idx_type par , double value ) override {
  dbls[ par ] = value;
  BoxSolver::set_par( par , value );
  }

 std::map< idx_type , int > ints;
 std::map< idx_type , double > dbls;
 };

/* The parameters of the inner Solver given to the LagBFunction are kept:
 * a new inner Solver (here, a different intInnrSlvr) gets all those given
 * before, by name or by index, and not only those given after the change;
 * one given by index or by name before there is an inner Solver is kept and
 * reaches it, and so is one given by name before a lazy BlockSolverConfig
 * is applied, with an inner Solver that does not know it; and get_*_par()
 * reads what has been given and not yet passed to the inner Solver [see
 * LagBFunction::set_ComputeConfig()]. */

static void test_parameters_new_Solver( void )
{
 Fixture f;
 f.inner->unregister_Solvers( true );
 auto s0 = new ParBoxSolver;
 auto s1 = new ParBoxSolver;
 f.inner->register_Solver( s0 );
 f.inner->register_Solver( s1 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.set_y( { -1 , 0.25 } );

 const auto ipd = f.lbf->int_par_is( BoxSolver::intPDSol );
 const auto dra = f.lbf->dbl_par_is( CDASolver::dblRAccDSol );
 f.lbf->set_par( ThinComputeInterface::intMaxIter , 77 );
 f.lbf->set_par( Function::dblRelAcc , 1e-3 );
 f.lbf->set_par( ipd , 1 );
 f.lbf->set_par( dra , 1e-4 );

 // given and not yet passed: read from the LagBFunction
 expect( f.lbf->get_int_par( ThinComputeInterface::intMaxIter ) == 77 ,
	 "intMaxIter given and not passed reads " +
	 std::to_string( f.lbf->get_int_par(
				       ThinComputeInterface::intMaxIter ) ) );
 expect( f.lbf->get_dbl_par( Function::dblRelAcc ) == 1e-3 ,
	 "dblRelAcc given and not passed reads " +
	 std::to_string( f.lbf->get_dbl_par( Function::dblRelAcc ) ) );
 expect( f.lbf->get_dbl_par( dra ) == 1e-4 ,
	 "dblRAccDSol given and not passed reads " +
	 std::to_string( f.lbf->get_dbl_par( dra ) ) );

 assert( f.lbf->compute() == Solver::kOK );

 auto check = [ & ]( ParBoxSolver * s , int maxit ,
		     const std::string & who ) {
  expect( s->ints[ Solver::intMaxIter ] == maxit ,
	  who + " has intMaxIter " +
	  std::to_string( s->ints[ Solver::intMaxIter ] ) );
  expect( s->ints[ BoxSolver::intPDSol ] == 1 ,
	  who + " has intPDSol " +
	  std::to_string( s->ints[ BoxSolver::intPDSol ] ) );
  expect( s->dbls[ Solver::dblRelAcc ] == 1e-3 ,
	  who + " has dblRelAcc " +
	  std::to_string( s->dbls[ Solver::dblRelAcc ] ) );
  expect( s->dbls[ CDASolver::dblRAccDSol ] == 1e-4 ,
	  who + " has dblRAccDSol " +
	  std::to_string( s->dbls[ CDASolver::dblRAccDSol ] ) );
  };
 check( s0 , 77 , "the first inner Solver" );

 // a new inner Solver gets them all, with the value given last
 f.lbf->set_par( ThinComputeInterface::intMaxIter , 88 );
 f.lbf->set_par( LagBFunction::intInnrSlvr , 1 );
 expect( f.lbf->get_int_par( ThinComputeInterface::intMaxIter ) == 88 ,
	 "intMaxIter given and not passed to the new Solver reads " +
	 std::to_string( f.lbf->get_int_par(
				       ThinComputeInterface::intMaxIter ) ) );
 assert( f.lbf->compute() == Solver::kOK );
 check( s1 , 88 , "the new inner Solver" );

 // the same Solver unregistered and registered again, whose parameters may
 // have changed meanwhile, is a new one even at the same address (as one
 // deleted and another allocated there): it gets them all again
 f.inner->unregister_Solver( s1 );
 s1->set_par( Solver::intMaxIter , 5 );
 f.inner->register_Solver( s1 );
 s1->ints.clear();
 assert( f.lbf->compute() == Solver::kOK );
 expect( s1->ints[ Solver::intMaxIter ] == 88 ,
	 "the inner Solver registered again has intMaxIter " +
	 std::to_string( s1->ints[ Solver::intMaxIter ] ) );
 const double expected = closed_form( { -1 , 0.25 } , { 0 , 1 } );
 expect( equal( f.lbf->get_value() , expected ) ,
	 "with the new inner Solver l( y ) = " +
	 std::to_string( f.lbf->get_value() ) + ", expected " +
	 std::to_string( expected ) );

 // given by index when there is no inner Solver, then the one of the
 // BlockSolverConfig of LagBFCfg-Box.txt
 Fixture h;
 h.lbf->set_dual_pairs( v_dual_pair( { h.pair( 0 , 0 ) , h.pair( 1 , 1 ) } ) );
 h.set_y( { -1 , 0.25 } );
 h.lbf->set_par( LagBFunction::intInnrSlvr , -1 );
 h.lbf->set_par( ipd , 1 );
 h.lbf->set_par( dra , 2e-4 );
 expect( h.lbf->get_int_par( ipd ) == 1 , "intPDSol given by index without "
	 "an inner Solver reads " +
	 std::to_string( h.lbf->get_int_par( ipd ) ) );
 expect( h.lbf->get_dbl_par( dra ) == 2e-4 , "dblRAccDSol given by index "
	 "without an inner Solver reads " +
	 std::to_string( h.lbf->get_dbl_par( dra ) ) );
 auto c = Configuration::deserialize( "LagBFCfg-Box.txt" );
 auto cc = dynamic_cast< ComputeConfig * >( c );
 if( ! cc ) {
  expect( false , "LagBFCfg-Box.txt is not a ComputeConfig" );
  delete c;
  return;
  }
 h.lbf->set_ComputeConfig( cc );
 delete cc;
 assert( h.lbf->compute() == Solver::kOK );
 const auto bs = h.inner->get_registered_solvers().back();
 expect( bs->get_int_par( BoxSolver::intPDSol ) == 1 ,
	 "intPDSol given by index without an inner Solver is lost" );

 // given by name when there is no inner Solver, then the same: a relaxed
 // ComputeConfig gives what the inner Solver knows and ignores the rest,
 // one not relaxed with a name it does not know makes compute() throw
 for( bool relaxed : { true , false } ) {
  Fixture g;
  g.lbf->set_dual_pairs( v_dual_pair( { g.pair( 0 , 0 ) ,
					g.pair( 1 , 1 ) } ) );
  g.set_y( { -1 , 0.25 } );
  g.lbf->set_par( LagBFunction::intInnrSlvr , -1 );
  for( const char * file : { relaxed ? "LagBFCfg-PDSol.txt" :
			                "LagBFCfg-Bad.txt" ,
			     "LagBFCfg-Box.txt" } ) {
   auto gc = dynamic_cast< ComputeConfig * >(
				      Configuration::deserialize( file ) );
   if( ! gc ) {
    expect( false , std::string( file ) + " is not a ComputeConfig" );
    return;
    }
   g.lbf->set_ComputeConfig( gc );
   delete gc;
   }
  bool thrown = false;
  try {
   const auto rc = g.lbf->compute();
   expect( rc == Solver::kOK , "compute() returns " + std::to_string( rc ) );
   }
  catch( const std::invalid_argument & ) {
   thrown = true;
   }
  expect( thrown != relaxed , relaxed ?
	  "an unknown name of a relaxed ComputeConfig makes compute() throw" :
	  "an unknown name of a ComputeConfig not relaxed is ignored" );
  if( relaxed ) {
   const auto gs = g.inner->get_registered_solvers().back();
   expect( gs->get_int_par( BoxSolver::intPDSol ) == 1 ,
	   "intPDSol given by name without an inner Solver is lost" );
   }
  }

 // given by name while a lazy BlockSolverConfig is still to be applied,
 // with an inner Solver that knows none of them: the names of the relaxed
 // ComputeConfig are kept by the second one, whose unknown name makes the
 // first compute() throw once the lazy one has given the BoxSolver
 {
  Fixture k;
  k.lbf->set_dual_pairs( v_dual_pair( { k.pair( 0 , 0 ) ,
					k.pair( 1 , 1 ) } ) );
  k.set_y( { -1 , 0.25 } );
  k.inner->unregister_Solvers( true );
  k.inner->register_Solver( new FakeSolver );
  auto lb = dynamic_cast< BlockSolverConfig * >(
			      Configuration::deserialize( "BoxBSCfg.txt" ) );
  if( ! lb ) {
   expect( false , "BoxBSCfg.txt is not a BlockSolverConfig" );
   return;
   }
  k.lbf->set_lazy_inner_BlockSolverConfig( lb );
  for( const char * file : { "LagBFCfg-PDSol.txt" , "LagBFCfg-Bad.txt" } ) {
   auto kc = dynamic_cast< ComputeConfig * >(
				      Configuration::deserialize( file ) );
   if( ! kc ) {
    expect( false , std::string( file ) + " is not a ComputeConfig" );
    return;
    }
   bool thrown = false;
   try {
    k.lbf->set_ComputeConfig( kc );
    }
   catch( const std::invalid_argument & ) {
    thrown = true;
    }
   delete kc;
   expect( ! thrown , std::string( file ) + " refused while a lazy "
	   "BlockSolverConfig is still to be applied" );
   }
  bool thrown = false;
  try {
   (void) k.lbf->compute();
   }
  catch( const std::invalid_argument & ) {
   thrown = true;
   }
  expect( thrown , "an unknown name of a ComputeConfig not relaxed given "
	  "before a lazy BlockSolverConfig is ignored" );
  const auto rc = k.lbf->compute();
  expect( rc == Solver::kOK , "compute() returns " + std::to_string( rc ) );
  const auto ks = k.inner->get_registered_solvers().back();
  expect( ks->get_int_par( BoxSolver::intPDSol ) == 1 ,
	  "intPDSol given by name before a lazy BlockSolverConfig is lost" );
  }

 std::cout << "parameters of a new inner Solver: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that gives another name to the index of intPDSol

class RenameBoxSolver : public BoxSolver {
 public:

 [[nodiscard]] const std::string & int_par_idx2str( idx_type idx )
  const override {
  static const std::string other( "intNotPDSol" );
  return( idx == intPDSol ? other : BoxSolver::int_par_idx2str( idx ) );
  }
 };

/// reads the log of any Solver [see Solver::set_log()]

struct LogOf : public Solver {
 static std::ostream * of( Solver * s ) {
  return( s->*( & LogOf::f_log ) );
  }
 };

/* A parameter of the inner Solver given by index while the BlockSolverConfig
 * of set_lazy_inner_BlockSolverConfig() is still to be applied, with the
 * inner Block that has a Solver which gives another name to the same index,
 * is translated by the BoxSolver that the lazy BlockSolverConfig installs;
 * the log given to set_inner_log() meanwhile does not reach the Solver that
 * the inner Block has, but the BoxSolver at the first compute(), and then
 * any new inner Solver. */

static void test_lazy_index_and_log( void )
{
 Fixture k;
 k.lbf->set_dual_pairs( v_dual_pair( { k.pair( 0 , 0 ) , k.pair( 1 , 1 ) } ) );
 k.set_y( { -1 , 0.25 } );
 k.inner->unregister_Solvers( true );
 auto old = new RenameBoxSolver;
 k.inner->register_Solver( old );
 auto lb = dynamic_cast< BlockSolverConfig * >(
			      Configuration::deserialize( "BoxBSCfg.txt" ) );
 if( ! lb ) {
  expect( false , "BoxBSCfg.txt is not a BlockSolverConfig" );
  return;
  }
 k.lbf->set_lazy_inner_BlockSolverConfig( lb );

 const auto ipd = k.lbf->int_par_is( BoxSolver::intPDSol );
 k.lbf->set_par( ipd , 1 );
 expect( k.lbf->get_int_par( ipd ) == 1 , "intPDSol given by index before "
	 "a lazy BlockSolverConfig reads " +
	 std::to_string( k.lbf->get_int_par( ipd ) ) );

 std::ostringstream log;
 k.lbf->set_inner_log( & log );
 expect( LogOf::of( old ) == nullptr , "the log given before a lazy "
	 "BlockSolverConfig reaches the Solver the inner Block has" );

 auto rc = k.lbf->compute();
 expect( rc == Solver::kOK , "compute() returns " + std::to_string( rc ) );
 const auto ks = k.inner->get_registered_solvers().back();
 expect( ks != old , "the lazy BlockSolverConfig installs no Solver" );
 expect( ks->get_int_par( BoxSolver::intPDSol ) == 1 ,
	 "intPDSol given by index before a lazy BlockSolverConfig is "
	 "translated by the Solver the inner Block has" );
 expect( LogOf::of( ks ) == & log , "the log given before a lazy "
	 "BlockSolverConfig does not reach the Solver that it installs" );
 expect( LogOf::of( old ) == nullptr , "the log given before a lazy "
	 "BlockSolverConfig reaches the Solver the inner Block has" );

 // a new inner Solver gets it too, and nullptr makes both mum
 k.lbf->set_par( LagBFunction::intInnrSlvr , 0 );
 rc = k.lbf->compute();
 expect( rc == Solver::kOK , "compute() returns " + std::to_string( rc ) );
 expect( LogOf::of( old ) == & log ,
	 "the log does not reach a new inner Solver" );
 k.lbf->set_inner_log( nullptr );
 expect( LogOf::of( old ) == nullptr ,
	 "a nullptr log does not reach the inner Solver" );

 std::cout << "parameters and log before a lazy BlockSolverConfig: done"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that records the cutoffs and the accuracy it is given

class AccBoxSolver : public BoxSolver {
 public:

 using BoxSolver::set_par;

 void set_par( idx_type par , double value ) override {
  if( par == dblUpCutOff )
   up = value;
  if( par == dblLwCutOff )
   lw = value;
  if( par == dblAbsAcc )
   acc = value;
  CDASolver::set_par( par , value );
  }

 double up = std::numeric_limits< double >::quiet_NaN();
 double lw = std::numeric_limits< double >::quiet_NaN();
 double acc = std::numeric_limits< double >::quiet_NaN();
 };

/* The cutoffs and the absolute accuracy reach the inner Solver in its
 * scale, the accuracy divided by W [see LagBFunction::set_par( idx_type ,
 * double )]; a NaN given after a value gives the inner Solver back no
 * cutoff (+ INF above, - INF below) and no absolute accuracy (+ INF). A
 * negative W, for which the two cutoffs would be swapped, is refused by
 * Block::set_objective_weight(). */

static void test_cutoffs_and_nan( void )
{
 for( double w : { 2.5 } ) {
  Fixture f;
  f.inner->unregister_Solvers( true );
  auto is = new AccBoxSolver;
  f.inner->register_Solver( is );
  f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) ,
					f.pair( 1 , 1 ) } ) );
  f.observe();
  f.inner->set_objective_weight( w );
  const std::string ws = " with W = " + std::to_string( w );

  const double up = 10;
  const double lw = -5;
  const double acc = 0.5;
  f.lbf->set_par( Function::dblUpCutOff , up );
  f.lbf->set_par( Function::dblLwCutOff , lw );
  f.lbf->set_par( Function::dblAbsAcc , acc );

  const std::vector< double > yv = { -1 , 1 };
  f.set_y( yv );
  f.lbf->compute();
  double yb = 0;
  for( Index k = 0 ; k < yv.size() ; ++k )
   yb += yv[ k ] * c_b[ k ];
  const double iup = ( ( w > 0 ? up : lw ) - yb ) / w;
  const double ilw = ( ( w > 0 ? lw : up ) - yb ) / w;
  expect( equal( is->up , iup ) , "the upper cutoff of the inner Solver is "
	  + std::to_string( is->up ) + ", expected " + std::to_string( iup ) +
	  ws );
  expect( equal( is->lw , ilw ) , "the lower cutoff of the inner Solver is "
	  + std::to_string( is->lw ) + ", expected " + std::to_string( ilw ) +
	  ws );
  expect( equal( is->acc , acc / std::abs( w ) ) , "the absolute accuracy "
	  "of the inner Solver is " + std::to_string( is->acc ) +
	  ", expected " + std::to_string( acc / std::abs( w ) ) + ws );

  const double NaN = std::numeric_limits< double >::quiet_NaN();
  f.lbf->set_par( Function::dblUpCutOff , NaN );
  f.lbf->set_par( Function::dblLwCutOff , NaN );
  f.lbf->set_par( Function::dblAbsAcc , NaN );
  f.lbf->compute();
  expect( ( is->up == Inf< double >() ) && ( is->lw == - Inf< double >() ) ,
	  "after NaN the cutoffs of the inner Solver are " +
	  std::to_string( is->lw ) + " and " + std::to_string( is->up ) + ws );
  expect( is->acc == Inf< double >() , "after NaN the absolute accuracy of "
	  "the inner Solver is " + std::to_string( is->acc ) + ws );
  }

 std::cout << "cutoffs and accuracy after NaN: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A Modification of a Block of the inner Block that another thread issues
 * while compute() writes the Lagrangian costs in the Objective of another
 * one is not ignored: the inner Block has x_0, and two sub-Block with x_1 and
 * x_2, each with its own Objective (intPushCostToOwner 1); while the cost of
 * x_1 is written, another thread changes the original cost of x_2, and the
 * LagBFunction has to give the values of one built with that cost.
 * compute() ignores the Modification of the Blocks of the inner Block while
 * it writes, which is safe only if no other thread can change them. */

/// a FakeSolver that runs once a given function when it gets a Modification
class HookSolver : public FakeSolver {
 public:
 std::function< void( void ) > hook;
 void add_Modification( sp_Mod & mod ) override {
  FakeSolver::add_Modification( mod );
  if( hook ) {
   auto h = std::move( hook );
   hook = nullptr;
   h();
   }
  }
 };

struct Siblings {
 AbstractBlock * outer;
 std::vector< ColVariable > * y;
 AbstractBlock * inner;
 AbstractBlock * sub[ 2 ];
 std::vector< ColVariable > * x[ 3 ];
 std::vector< BoxConstraint > * box[ 3 ];
 FRealObjective * obj[ 3 ];
 HookSolver * hs;
 LagBFunction * lbf;

 explicit Siblings( double c2 ) {
  inner = new AbstractBlock();
  for( Index j = 0 ; j < 3 ; ++j ) {
   AbstractBlock * b = inner;
   if( j ) {
    b = sub[ j - 1 ] = new AbstractBlock( inner );
    inner->add_nested_Block( b );
    }
   x[ j ] = new std::vector< ColVariable >( 1 );
   b->add_static_variable( *x[ j ] , "x" );
   box[ j ] = new std::vector< BoxConstraint >( 1 );
   b->add_static_constraint( *box[ j ] , "box" );
   auto & bj = ( *box[ j ] )[ 0 ];
   bj.set_variable( & var( j ) , eNoMod );
   bj.set_lhs( c_lb[ j ] , eNoMod );
   bj.set_rhs( c_ub[ j ] , eNoMod );
   LinearFunction::v_coeff_pair cp = { { & var( j ) ,
					 j == 2 ? c2 : c_cost[ j ] } };
   obj[ j ] = new FRealObjective( b , new LinearFunction( std::move( cp ) ) );
   obj[ j ]->set_sense( Objective::eMin , eNoMod );
   b->set_objective( obj[ j ] , eNoMod );
   }

  outer = new AbstractBlock();
  y = new std::vector< ColVariable >( c_A.size() );
  outer->add_static_variable( *y , "y" );

  lbf = new LagBFunction();
  lbf->set_par( LagBFunction::intPushCostToOwner , 1 );
  lbf->set_inner_block( inner );
  inner->register_Solver( new BoxSolver() );
  hs = new HookSolver();
  sub[ 0 ]->register_Solver( hs );

  v_dual_pair dp;
  for( Index i = 0 ; i < c_A.size() ; ++i ) {
   LinearFunction::v_coeff_pair cp;
   for( Index j = 0 ; j < 3 ; ++j )
    cp.push_back( { & var( j ) , c_A[ i ][ j ] } );
   dp.emplace_back( & ( *y )[ i ] ,
		    new LinearFunction( std::move( cp ) , c_b[ i ] ) );
   }
  lbf->set_dual_pairs( std::move( dp ) );
  }

 ColVariable & var( Index j ) { return( ( *x[ j ] )[ 0 ] ); }

 double value_at( const std::vector< double > & yv ) {
  for( Index k = 0 ; k < yv.size() ; ++k )
   ( *y )[ k ].set_value( yv[ k ] );
  assert( lbf->compute() == Solver::kOK );
  return( lbf->get_value() );
  }

 ~Siblings() {
  sub[ 0 ]->unregister_Solvers( true );
  inner->unregister_Solvers( true );
  delete lbf;  // and the inner Block, and the sub-Block with it
  delete outer;
  delete y;
  for( Index j = 0 ; j < 3 ; ++j ) {
   delete obj[ j ];
   delete box[ j ];
   delete x[ j ];
   }
  }
 };

static void test_concurrent_cost_change( void )
{
 const double c2 = 5;  // the new cost of x_2
 Siblings n( c_cost[ 2 ] );
 n.value_at( { 1 , -1 } );

 // while the cost of x_1 is written, another thread changes the one of x_2
 // under the lock of its Block; it is waited for a while, since it may have
 // to wait for compute() to give its Block back
 std::thread writer;
 std::mutex m;
 std::condition_variable cv;
 bool done = false;
 const char tag = 0;
 n.hs->hook = [ & ]() {
  writer = std::thread( [ & ]() {
   auto b = n.sub[ 1 ];
   while( ! b->lock( & tag ) )
    std::this_thread::yield();
   static_cast< LinearFunction * >( n.obj[ 2 ]->get_function() )
    ->modify_coefficient( 0 , c2 );
   b->unlock( & tag );
   std::scoped_lock lck( m );
   done = true;
   cv.notify_all();
   } );
  std::unique_lock lck( m );
  cv.wait_for( lck , std::chrono::seconds( 2 ) , [ & ]() { return( done ); } );
  };
 n.value_at( { 2 , 0.5 } );
 if( writer.joinable() )
  writer.join();
 expect( ! n.hs->hook , "the cost of x_1 was not written" );

 Siblings ref( c2 );
 for( const std::vector< double > & yv : { std::vector< double >{ -3 , -1 } ,
					   std::vector< double >{ 0.5 , 2 } } )
  {
  const double v = n.value_at( yv );
  const double vr = ref.value_at( yv );
  expect( equal( v , vr ) , "after a cost changed by another thread while "
	  "compute() writes: l( y ) = " + std::to_string( v ) +
	  ", with that cost from the start " + std::to_string( vr ) );
  }

 std::cout << "cost changed by another thread during compute(): done"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A finite change of the constant of the Objective of a sub-Block of the
 * inner Block, with intPushCostToOwner 0, shifts the LagBFunction by it
 * times the weights from that sub-Block up to the inner Block; when the
 * sub-Block has been moved under another father, the walk up never meets
 * the inner Block, the weight is not known and the change is an
 * unpredictable one (an AlphaChanged LagBFunctionMod with NaN shift). */

static void test_shift_from_moved_sub_Block( void )
{
 // what the sub-Block does not own, deleted after it
 std::vector< ColVariable > xs( 1 );
 std::unique_ptr< FRealObjective > sobj;

 Fixture f;
 f.lbf->set_par( LagBFunction::intPushCostToOwner , 0 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();

 auto sb = new AbstractBlock( f.inner );
 f.inner->add_nested_Block( sb );
 sb->add_static_variable( xs , "xs" );
 auto lf = new LinearFunction( LinearFunction::v_coeff_pair(
                                             { { & xs[ 0 ] , 1.0 } } ) );
 sobj.reset( new FRealObjective( sb , lf ) );
 sobj->set_sense( Objective::eMin , eNoMod );
 sb->set_objective( sobj.get() , eNoMod );

 // the sub-Block given to another father, which keeps its Modification
 const auto father = sb->get_f_Block();
 const bool there = sb->anyone_there();
 AbstractBlock other;
 auto keep = new FakeSolver();
 other.register_Solver( keep );
 sb->set_f_Block( & other );
 sb->anyone_there( true );
 lf->set_constant_term( 2 );
 const auto mods = keep->get_Modification_list();
 keep->get_Modification_list().clear();

 f.fake->get_Modification_list().clear();
 for( const auto & mod : mods )
  f.lbf->add_Modification( mod );
 sb->set_f_Block( father );
 sb->anyone_there( there );

 bool exact = false;
 bool any = false;
 for( const auto & mod : f.fake->get_Modification_list() )
  if( auto lmod = std::dynamic_pointer_cast< const LagBFunctionMod >( mod ) )
   {
   any = true;
   if( ! std::isnan( lmod->shift() ) )
    exact = true;
   }
 f.fake->get_Modification_list().clear();
 expect( any , "a change of the constant of a moved sub-Block issued no "
	 "LagBFunctionMod" );
 expect( ! exact , "a change of the constant of a sub-Block moved under "
	 "another father is taken as an exact shift" );

 other.unregister_Solvers( true );
 std::cout << "shift from a moved sub-Block: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* cleanup_inner_objective() that throws halfway, here because the inner
 * Block throws after the first cost written back, stops ignoring the
 * Modification of the inner Block: a change of a cost afterwards reaches
 * the Solver of the Block whose Objective is the LagBFunction. */

static void test_cleanup_throws( void )
{
 Fixture f;
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();
 f.set_y( { 2 , 0.5 } );
 assert( f.lbf->compute() == Solver::kOK );  // the Lagrangian costs written

 auto thrower = static_cast< ThrowingBlock * >( f.inner );
 thrower->armed = true;
 bool thrown = false;
 try {
  f.lbf->cleanup_inner_objective();
  }
 catch( const std::runtime_error & ) {
  thrown = true;
  }
 thrower->armed = false;
 expect( thrown , "cleanup_inner_objective() did not throw" );

 f.fake->get_Modification_list().clear();
 static_cast< LinearFunction * >( f.inner_obj->get_function() )
  ->modify_coefficient( 2 , 5 );
 expect( ! f.fake->get_Modification_list().empty() , "after "
	 "cleanup_inner_objective() threw, a change of a cost of the inner "
	 "Block does not reach the Solver of the outer one" );
 f.fake->get_Modification_list().clear();

 std::cout << "cleanup_inner_objective() throwing halfway: done"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* With no costs given, swap_original_costs() leaves l( y ) with the
 * Lagrangian term alone, which is y b plus the minimum over the box of
 * ( y A ) x, and a second call puts the costs back, linear and quadratic,
 * with nothing told to the Solver of the outer Block. */

static void test_swap_costs( const std::vector< double > & q )
{
 const std::string where =
   q.empty() ? "swapped linear costs" : "swapped quadratic costs";
 Fixture f( q );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();
 const std::vector< double > y = { 2 , 0.5 };
 f.set_y( y );
 assert( f.lbf->compute() == Solver::kOK );
 const double before = f.lbf->get_value();
 f.fake->get_Modification_list().clear();

 double expected = 0;
 for( Index k = 0 ; k < y.size() ; ++k )
  expected += y[ k ] * c_b[ k ];
 for( Index j = 0 ; j < c_cost.size() ; ++j ) {
  const double c = y[ 0 ] * c_A[ 0 ][ j ] + y[ 1 ] * c_A[ 1 ][ j ];
  expected += c * ( c >= 0 ? c_lb[ j ] : c_ub[ j ] );
  }

 std::vector< std::vector< std::pair< double , double > > > costs;
 f.lbf->swap_original_costs( costs );
 expect( ! f.lbf->computed_at_current_point() ,
	 where + ": the solution of "
		 "the other costs is taken as one of these" );
 assert( f.lbf->compute() == Solver::kOK );
 expect( equal( f.lbf->get_value() , expected ) ,
	 where + ": the value is " + std::to_string( f.lbf->get_value() ) +
	   ", expected " + std::to_string( expected ) );

 f.lbf->swap_original_costs( costs );
 assert( f.lbf->compute() == Solver::kOK );
 expect( equal( f.lbf->get_value() , before ) ,
	 where + ": the value is not that of before once they are back" );
 expect( f.fake->get_Modification_list().empty() ,
	 where + ": the Solver of the outer Block is told" );

 std::cout << where << ": done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* With intPushCostToOwner == 0 the costs of the sub-Block of the inner Block
 * are not those of the LagBFunction, and swap_original_costs() refuses to
 * leave them there; without a sub-Block, or if it has none, it does not. */

static void test_swap_costs_of_sub_block( void )
{
 // what the sub-Block does not own, deleted after it
 ColVariable w;
 std::unique_ptr< FRealObjective > obj;

 Fixture f;
 auto son = new AbstractBlock( f.inner );
 son->add_static_variable( w , "w" );
 obj.reset( new FRealObjective( son , new LinearFunction() ) );
 son->set_objective( obj.get() , eNoMod );
 f.inner->add_nested_Block( son );
 f.lbf->set_par( LagBFunction::intPushCostToOwner , 0 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );

 auto throws = [ &f ]() {
  std::vector< std::vector< std::pair< double , double > > > costs;
  try {
   f.lbf->swap_original_costs( costs );
   }
  catch( const std::logic_error & ) {
   return( true );
   }
  f.lbf->swap_original_costs( costs );
  return( false );
  };

 expect( ! throws() , "a sub-Block without costs: the swap throws" );
 static_cast< LinearFunction * >( obj->get_function() )
   ->add_variable( &w , 10 , eNoMod );
 expect( throws() , "a sub-Block with costs: the swap does not throw" );

 std::cout << "swapped costs with a sub-Block: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The inner Block has a dynamic group of three ColVariable, with values 10,
 * 20 and 30 when a linearization is stored in the global pool; then the
 * first one is removed, and the second of those left after it (the one
 * with 30). The removals are issued alone (how 0), both inside a channel
 * (how 1), or the first inside a channel nested in the one of the second
 * (how 2), so that the LagBFunction receives them as two Modification, as
 * one GroupModification, or as one GroupModification inside another. In
 * all cases the linearization stays in the pool, and its Solution, written
 * back in the inner Block, gives 20 to the only Variable left: one that has
 * not followed the removals in the order they were issued would give it
 * 10 or 30, or it would not be there. */

static void test_pool_follows_removed_variables( int how )
{
 const std::string where = std::string( "dynamic Variable removed " ) +
  ( how == 0 ? "alone" : how == 1 ? "in a channel" : "in a nested channel" );

 std::list< ColVariable > d( 3 );  // outlives the Block of f
 Fixture f;
 f.inner->add_dynamic_variable( d , "d" );
 f.lbf->set_par( LagBFunction::intPoolExtMem , 1 );
 f.lbf->set_par( C05Function::intGPMaxSz , 1 );
 f.lbf->set_dual_pairs( v_dual_pair( { f.pair( 0 , 0 ) , f.pair( 1 , 1 ) } ) );
 f.observe();

 check_at( f , { -3 , -1 } , { 0 , 1 } , where + ", before" );
 double v = 10;
 for( auto & dj : d ) {
  dj.set_value( v );
  v += 10;
  }
 f.lbf->store_linearization( 0 , eNoMod );
 assert( f.lbf->is_linearization_there( 0 ) );

 bool thrown = false;
 try {
  if( how == 0 ) {
   f.inner->remove_dynamic_variables( d , Subset( { 0 } ) );
   f.inner->remove_dynamic_variables( d , Subset( { 1 } ) );
   }
  else {
   const auto chnl = f.inner->open_channel();
   const auto par = Observer::make_par( eModBlck , chnl );
   if( how == 2 )
    f.inner->open_channel( chnl );
   f.inner->remove_dynamic_variables( d , Subset( { 0 } ) , false , par );
   if( how == 2 )
    f.inner->close_channel( chnl );
   f.inner->remove_dynamic_variables( d , Subset( { 1 } ) , false , par );
   f.inner->close_channel( chnl );
   }
  }
 catch( const std::exception & e ) {
  thrown = true;
  std::cout << e.what() << std::endl;
  }
 expect( ! thrown , where + ": the removal throws" );
 assert( d.size() == 1 );

 expect( f.lbf->is_linearization_there( 0 ) ,
	 where + ": the linearization is deleted" );
 if( f.lbf->is_linearization_there( 0 ) ) {
  // another point, then the linearization of the pool, which writes its
  // Solution in the inner Block
  check_at( f , { 2 , 0.5 } , { 0 , 1 } , where + ", after" );
  d.front().set_value( -1 );
  double g[ 2 ];
  f.lbf->get_linearization_coefficients( g , Block::INFRange , 0 );
  expect( equal( d.front().get_value() , 20 ) , where + ": the Variable "
	  "left has " + std::to_string( d.front().get_value() ) +
	  " in the Solution of the pool, expected 20" );
  }

 std::cout << where << ": done" << std::endl;
 }

/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 test_is_active_index( false );
 test_is_active_index( true );
 test_empty_dual_pairs();
 test_add_then_remove_all();
 test_set_dual_pairs_twice();
 test_values_and_kinks();
 test_state_copy();
 for( bool full : { false , true } )
  for( bool move : { false , true } )
   test_state_pool_Mods( full , move );
 test_stopped_inner_Solver();
 test_detach_inner_block();
 test_same_inner_block();
 test_no_inner_Solver();
 test_lazy_Solver_of_an_owned_Block();
 test_default_LPMaxSz();
 test_columns_set_dual_pairs();
 test_columns_set_dual_pairs_twice();
 test_columns_remove_all();
 test_columns_remove_some();
 test_columns_edge_cases();
 test_weight_change();
 test_cutoffs_with_constant_terms();
 test_value_estimate_forwarded();
 test_cutoffs_and_nan();
 test_switch_PushCostToOwner();
 test_weight_change_purges();
 test_concurrent_cost_change();
 test_cleanup_throws();
 test_swap_costs( {} );
 test_swap_costs( c_quad );
 test_swap_costs_of_sub_block();
 test_shift_from_moved_sub_Block();
 test_parameters_new_Solver();
 test_lazy_index_and_log();
 test_pool_sizes_and_no_Solver_estimates();
 test_fixed_after_cost_change();
 test_integer_box_interval();
 test_unfixing_told( false );
 test_unfixing_told( true );
 test_no_solution_flush();
 test_cost_cancellation();
 for( int how : { 0 , 1 , 2 } )
  test_pool_follows_removed_variables( how );
 test_pool_follows_sides();
 for( int physical : { 1 , 2 } )
  test_pool_side_write_fails( physical );
 test_restore_purged( true , true );
 test_restore_purged( true , false );
 test_restore_purged( false , false );
 for( int extmem : { 0 , 1 } )
  for( int quadmem : { 0 , 1 } )
   test_quad_cost_change( extmem , quadmem );

 for( int extmem : { 0 , 1 } )
  for( int quadmem : { 0 , 1 } )
   for( bool sbst : { false , true } )
    test_quad_var_removal( extmem , quadmem , sbst );

 if( n_failures ) {
  std::cout << "LagBFunction_unit_test: " << n_failures << " check(s) failed"
	    << std::endl;
  return( 1 );
  }

 std::cout << "All tests passed!!" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*---------------------- End File tests_LagBFunction.cpp -------------------*/
/*--------------------------------------------------------------------------*/
