/*--------------------------------------------------------------------------*/
/*---------------------- File tests_BendersBFunction.cpp -------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for BendersBFunction and BendersBlock.
 *
 * The inner Block is a box: five ColVariable z, each with a BoxConstraint,
 * and a linear Objective. The mapping M( x ) = A x + b sets one side of some
 * of the BoxConstraint, so that with BoxSolver attached to the inner Block
 * the Benders function has a closed form: with the first two rows setting
 * the upper bound of z_0 and the lower bound of z_1,
 *
 *     phi( x ) = - ( A_0 x + b_0 ) + 2 ( A_1 x + b_1 )
 *
 * which is affine, so that value and linearization are both known.
 *
 * The tests go over the bookkeeping of the rows (added, modified and
 * deleted, one at a time, by range and by unordered subset) and the
 * Modification it issues, which need no Solver, with the small entries of A
 * set to 0 by dblAZeroAbs and dblAZeroRel; over the dual solution of the
 * Solver of the inner Block, which a linearization asks for once; over the
 * sides of the RowConstraint, which are only written by compute(); and over
 * the serialization of a BendersBlock, with the matrix A in both the dense
 * and the sparse format; and over compute( false ), which solves the
 * sub-Block again when a parameter of its Solver or the sub-Block has
 * changed, and only then. The estimate of the value given by
 * set_value_estimate() is checked to reach the Solver of the inner Block in
 * its units, for the next compute() only. Then over a Solver of the
 * sub-Block that leaves some dual values unwritten, which gives kError
 * rather than a wrong linearization; over the parameters of the Solver of
 * the sub-Block, given before there is one and kept for it [see
 * BBFCfg-Box.txt]; and over a changed constant of the Objective of the
 * sub-Block, which keeps the global pool, moved by its exact shift.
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
#include "BendersBFunction.h"
#include "BendersBlock.h"
#include "BoxSolver.h"
#include "ConeConstraint.h"
#include "DQuadFunction.h"
#include "FakeSolver.h"
#include "FRealObjective.h"
#include "FRowConstraint.h"
#include "LinearFunction.h"
#include "OneVarConstraint.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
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
using BBF = BendersBFunction;

/*--------------------------------------------------------------------------*/
/*------------------------------- CONSTANTS --------------------------------*/
/*--------------------------------------------------------------------------*/

// the inner Block: min d z, l <= z <= u
static const std::vector< double > c_cost = { -1 , 2 , 0 , 0 , 0 };
static const std::vector< double > c_lb = { 0 , -7 , 0 , 0 , 0 };
static const std::vector< double > c_ub = { 10 , 5 , 1 , 1 , 1 };

// the quadratic one: sum c_quad z^2 + c_qlin z, stationary at 10 and -10
static const std::vector< double > c_quad = { 1 , 1 , 0 , 0 , 0 };
static const std::vector< double > c_qlin = { -20 , 20 , 0 , 0 , 0 };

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

template< class F >
static bool throws( F f )
{
 try {
  f();
  }
 catch( std::invalid_argument & ) {
  return( true );
  }
 return( false );
 }

/*--------------------------------------------------------------------------*/
/// what the tests give to a Block that the Block does not own, deleted at the
/// end of main(), after every Block, the last given the first deleted

static std::vector< std::shared_ptr< void > > given;

template< class T >
static T * kept( T * t )
{
 given.emplace_back( t );
 return( t );
 }

/*--------------------------------------------------------------------------*/
/// the kinds of inner Block of the tests

enum InnerKind {
 eBoxLinear ,  ///< the box one, with the linear Objective d z
 eBoxQuad ,    ///< the box one, with a separable quadratic Objective
 eRows         ///< two ColVariable and two FRowConstraint, no box
 };

/*--------------------------------------------------------------------------*/
/// the inner Block of the tests; in c the RowConstraint a row can refer to

static AbstractBlock * make_inner( InnerKind kind ,
				   std::vector< RowConstraint * > & c )
{
 auto inner = new AbstractBlock();
 c.clear();

 if( kind == eRows ) {
  // min z0 + 2 z1 , z0 + z1 <= 10 , z0 - z1 >= -7; every column has a
  // nonzero cost, as a column appearing nowhere is not read back
  auto z = kept( new std::vector< ColVariable >( 2 ) );
  inner->add_static_variable( *z , "z" );
  auto rows = kept( new std::vector< FRowConstraint >( 2 ) );
  inner->add_static_constraint( *rows , "rows" );
  ( *rows )[ 0 ].set_function( new LinearFunction(
   LinearFunction::v_coeff_pair( { { & ( *z )[ 0 ] , 1.0 } ,
				   { & ( *z )[ 1 ] , 1.0 } } ) ) , eNoMod );
  ( *rows )[ 0 ].set_lhs( - Inf< double >() , eNoMod );
  ( *rows )[ 0 ].set_rhs( 10 , eNoMod );
  ( *rows )[ 1 ].set_function( new LinearFunction(
   LinearFunction::v_coeff_pair( { { & ( *z )[ 0 ] , 1.0 } ,
				   { & ( *z )[ 1 ] , -1.0 } } ) ) , eNoMod );
  ( *rows )[ 1 ].set_lhs( -7 , eNoMod );
  ( *rows )[ 1 ].set_rhs( Inf< double >() , eNoMod );
  for( auto & r : *rows )
   c.push_back( & r );
  auto obj = kept( new FRealObjective( inner , new LinearFunction(
   LinearFunction::v_coeff_pair( { { & ( *z )[ 0 ] , 1.0 } ,
				   { & ( *z )[ 1 ] , 2.0 } } ) ) ) );
  obj->set_sense( Objective::eMin , eNoMod );
  inner->set_objective( obj , eNoMod );
  return( inner );
  }

 auto z = kept( new std::vector< ColVariable >( c_cost.size() ) );
 inner->add_static_variable( *z , "z" );
 auto box = kept( new std::vector< BoxConstraint >( c_cost.size() ) );
 inner->add_static_constraint( *box , "box" );
 for( Index j = 0 ; j < c_cost.size() ; ++j ) {
  ( *box )[ j ].set_variable( & ( *z )[ j ] , eNoMod );
  ( *box )[ j ].set_lhs( c_lb[ j ] , eNoMod );
  ( *box )[ j ].set_rhs( c_ub[ j ] , eNoMod );
  c.push_back( & ( *box )[ j ] );
  }

 Function * f;
 if( kind == eBoxLinear ) {
  LinearFunction::v_coeff_pair cp;
  for( Index j = 0 ; j < c_cost.size() ; ++j )
   cp.push_back( { & ( *z )[ j ] , c_cost[ j ] } );
  f = new LinearFunction( std::move( cp ) );
  }
 else {
  DQuadFunction::v_coeff_triple ct;
  for( Index j = 0 ; j < c_cost.size() ; ++j )
   ct.push_back( { & ( *z )[ j ] , c_qlin[ j ] , c_quad[ j ] } );
  f = new DQuadFunction( std::move( ct ) );
  }
 auto obj = kept( new FRealObjective( inner , f ) );
 obj->set_sense( Objective::eMin , eNoMod );
 inner->set_objective( obj , eNoMod );
 return( inner );
 }

/*--------------------------------------------------------------------------*/
/// the ColVariable of a BendersBlock, as the active Variable of its function

static BBF::VarVector variables_of( BendersBlock & bb )
{
 // the BendersBlock only gives them as const, but they are its own
 BBF::VarVector x;
 for( auto & var : bb.get_variables() )
  x.push_back( const_cast< ColVariable * >( & var ) );
 return( x );
 }

/*--------------------------------------------------------------------------*/
/// a BendersBlock whose BendersBFunction has the given mapping

struct Fixture {
 BendersBlock * bb;
 BBF * bbf;
 AbstractBlock * inner;
 std::vector< RowConstraint * > c;     ///< the RowConstraint rows refer to
 FakeSolver * fake;                    ///< registered to bb

 Fixture( BBF::MultiVector && A , BBF::RealVector && b ,
	  const std::vector< Index > & rows ,
	  BBF::ConstraintSideVector && sides , Index nvar = 2 ,
	  InnerKind kind = eBoxLinear ) {
  bb = new BendersBlock( nullptr , nvar );
  inner = make_inner( kind , c );
  BBF::ConstraintVector cons;
  for( auto i : rows )
   cons.push_back( c[ i ] );
  bbf = new BBF( inner , variables_of( *bb ) , std::move( A ) ,
		 std::move( b ) , std::move( cons ) , std::move( sides ) );
  bb->set_function( bbf , eNoMod );
  bbf->set_f_Block( bb );
  fake = new FakeSolver();
  bb->register_Solver( fake );
  }

 /// attaches to the inner Block a BoxSolver computing the dual values

 void attach_BoxSolver( void ) {
  auto bs = new BoxSolver();
  bs->set_par( BoxSolver::intPDSol , 3 );
  inner->register_Solver( bs );
  }

 void set_x( const std::vector< double > & vals ) {
  auto x = variables_of( *bb );
  for( Index i = 0 ; i < vals.size() ; ++i )
   x[ i ]->set_value( vals[ i ] );
  }

 ~Fixture() {
  inner->unregister_Solvers( true );
  bb->unregister_Solvers( true );
  delete bb;  // which deletes the BendersBFunction and the inner Block
  }
 };

/*--------------------------------------------------------------------------*/
/// the only Modification in the list, as a T, which must be there

template< class T >
static std::shared_ptr< T > the_mod( FakeSolver * fake )
{
 auto & mods = fake->get_Modification_list();
 assert( mods.size() == 1 );
 auto mod = std::dynamic_pointer_cast< T >( mods.front() );
 assert( mod );
 mods.clear();
 return( mod );
 }

/*--------------------------------------------------------------------------*/
/// a physical Modification of a Block that says what it changes

class SaysMod : public Modification
{
 public:

 SaysMod( Block * b , ModConcern c ) : Modification( c ) , f_block( b ) {}

 [[nodiscard]] Block * get_Block( void ) const override { return( f_block ); }

 protected:

 void print( std::ostream & output ) const override {
  output << "SaysMod" << std::endl;
  }

 Block * f_block;
 };

/*--------------------------------------------------------------------------*/
/*--------------------------------- TESTS ----------------------------------*/
/*--------------------------------------------------------------------------*/

/* Rows added, modified and deleted without any Solver: A, b, the
 * RowConstraint and their sides stay aligned, the Modification say what
 * happened, and the RowConstraint themselves are not touched. */

static void test_rows_bookkeeping( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );
 auto & mods = f.fake->get_Modification_list();
 mods.clear();
 auto & box = f.c;

 assert( f.bbf->get_num_active_var() == 2 );
 assert( f.bbf->get_A().size() == 2 );
 assert( ( f.bbf->get_b() == BBF::RealVector( { 1 , 0.5 } ) ) );
 assert( ( f.bbf->get_constraints() ==
	   BBF::ConstraintVector( { box[ 0 ] , box[ 1 ] } ) ) );
 assert( ( f.bbf->get_sides() ==
	   BBF::ConstraintSideVector( { BBF::eRHS , BBF::eLHS } ) ) );

 // a row with b = 0: the constants of the linearizations do not change
 f.bbf->add_row( { 1 , -1 } , 0 , box[ 2 ] , BBF::eBoth );
 {
  auto mod = the_mod< BendersBFunctionModAddd >( f.fake );
  assert( ( mod->addedrows() == 1 ) &&
	  ( mod->type() == C05FunctionMod::AllEntriesChanged ) );
  }

 // two rows with b != 0: everything changes
 f.bbf->add_rows( { { 2 , 0 } , { 0 , 3 } } , { 1 , -2 } ,
		  { box[ 3 ] , box[ 4 ] } , { BBF::eLHS , BBF::eRHS } );
 {
  auto mod = the_mod< BendersBFunctionModAddd >( f.fake );
  assert( ( mod->addedrows() == 2 ) &&
	  ( mod->type() == C05FunctionMod::AllLinearizationChanged ) );
  }
 assert( f.bbf->get_A().size() == 5 );
 assert( ( f.bbf->get_b() == BBF::RealVector( { 1 , 0.5 , 0 , 1 , -2 } ) ) );
 assert( ( f.bbf->get_sides() == BBF::ConstraintSideVector(
   { BBF::eRHS , BBF::eLHS , BBF::eBoth , BBF::eLHS , BBF::eRHS } ) ) );
 assert( f.bbf->get_constraints()[ 4 ] == box[ 4 ] );

 // a row of the wrong size, or with no RowConstraint, changes nothing
 assert( throws( [ & ]() {
	  f.bbf->add_row( { 1 } , 0 , box[ 2 ] , BBF::eLHS ); } ) );
 assert( throws( [ & ]() {
	  f.bbf->add_row( { 1 , 1 } , 0 , nullptr , BBF::eLHS ); } ) );
 assert( f.bbf->get_A().size() == 5 );
 assert( mods.empty() );

 // one row modified
 f.bbf->modify_row( 3 , { 4 , 4 } , 0.5 );
 {
  auto mod = the_mod< BendersBFunctionModRngd >( f.fake );
  assert( ( mod->BFtype() == BendersBFunctionMod::ModifyRows ) &&
	  ( mod->range() == Range( 3 , 4 ) ) &&
	  ( mod->type() == C05FunctionMod::AllLinearizationChanged ) );
  }
 assert( ( f.bbf->get_A()[ 3 ] == BBF::RealVector( { 4 , 4 } ) ) &&
	 ( f.bbf->get_b()[ 3 ] == 0.5 ) );
 assert( throws( [ & ]() { f.bbf->modify_row( 5 , { 0 , 0 } , 0 ); } ) );

 // a constant set to the value it has changes nothing, and issues nothing
 f.bbf->modify_constant( 3 , 0.5 );
 f.bbf->modify_constants( BBF::RealVector( { 0.5 , -2 } ) , Range( 3 , 5 ) );
 assert( mods.empty() );

 // one constant changed: only the constants of the linearizations change
 f.bbf->modify_constant( 3 , 1.5 );
 {
  auto mod = the_mod< BendersBFunctionModRngd >( f.fake );
  assert( ( mod->BFtype() == BendersBFunctionMod::ModifyCnst ) &&
	  ( mod->range() == Range( 3 , 4 ) ) &&
	  ( mod->type() == C05FunctionMod::AlphaChanged ) );
  }

 // rows modified by an unordered subset: each row gets its own data
 f.bbf->modify_rows( { { 7 , 7 } , { 8 , 8 } } , { 70 , 80 } ,
		     Subset( { 4 , 0 } ) );
 {
  auto mod = the_mod< BendersBFunctionModSbst >( f.fake );
  // the rows are either ordered or said not to be
  Subset rows = mod->rows();
  if( ! mod->ordered() )
   std::sort( rows.begin() , rows.end() );
  assert( ( mod->BFtype() == BendersBFunctionMod::ModifyRows ) &&
	  ( rows == Subset( { 0 , 4 } ) ) );
  }
 assert( ( f.bbf->get_A()[ 4 ] == BBF::RealVector( { 7 , 7 } ) ) &&
	 ( f.bbf->get_b()[ 4 ] == 70 ) );
 assert( ( f.bbf->get_A()[ 0 ] == BBF::RealVector( { 8 , 8 } ) ) &&
	 ( f.bbf->get_b()[ 0 ] == 80 ) );

 // one row deleted: the ones after it shift down, all four vectors alike
 f.bbf->delete_row( 2 );
 {
  auto mod = the_mod< BendersBFunctionModRngd >( f.fake );
  assert( ( mod->BFtype() == BendersBFunctionMod::DeleteRows ) &&
	  ( mod->range() == Range( 2 , 3 ) ) &&
	  ( mod->type() == C05FunctionMod::AllEntriesChanged ) );
  }
 assert( ( f.bbf->get_b() == BBF::RealVector( { 80 , 0.5 , 1.5 , 70 } ) ) );
 assert( ( f.bbf->get_constraints() == BBF::ConstraintVector(
   { box[ 0 ] , box[ 1 ] , box[ 3 ] , box[ 4 ] } ) ) );
 assert( ( f.bbf->get_sides() == BBF::ConstraintSideVector(
   { BBF::eRHS , BBF::eLHS , BBF::eLHS , BBF::eRHS } ) ) );
 assert( throws( [ & ]() { f.bbf->delete_row( 4 ); } ) );

 // rows deleted by an unordered subset
 f.bbf->delete_rows( Subset( { 3 , 0 } ) );
 {
  auto mod = the_mod< BendersBFunctionModSbst >( f.fake );
  assert( ( mod->BFtype() == BendersBFunctionMod::DeleteRows ) &&
	  ( mod->rows() == Subset( { 0 , 3 } ) ) );
  }
 assert( ( f.bbf->get_A() ==
	   BBF::MultiVector( { { 0 , -1 } , { 4 , 4 } } ) ) );
 assert( ( f.bbf->get_b() == BBF::RealVector( { 0.5 , 1.5 } ) ) );
 assert( ( f.bbf->get_constraints() ==
	   BBF::ConstraintVector( { box[ 1 ] , box[ 3 ] } ) ) );
 assert( ( f.bbf->get_sides() ==
	   BBF::ConstraintSideVector( { BBF::eLHS , BBF::eLHS } ) ) );
 assert( throws( [ & ]() { f.bbf->delete_rows( Subset( { 0 , 2 } ) ); } ) );

 // none of this has touched the RowConstraint: only compute() writes them
 for( Index j = 0 ; j < c_cost.size() ; ++j )
  assert( ( box[ j ]->get_lhs() == c_lb[ j ] ) &&
	  ( box[ j ]->get_rhs() == c_ub[ j ] ) );

 // all rows deleted: the "nuclear" FunctionMod
 f.bbf->delete_rows();
 {
  auto mod = the_mod< FunctionMod >( f.fake );
  assert( std::isnan( mod->shift() ) );
  }
 assert( f.bbf->get_A().empty() && f.bbf->get_b().empty() &&
	 f.bbf->get_constraints().empty() && f.bbf->get_sides().empty() );

 std::cout << "rows bookkeeping: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A change of the sides of a Constraint of the inner Block that the
 * BendersBFunction does not handle keeps the global pool, the dual solutions
 * staying feasible, and only the constants of the linearizations change
 * (AlphaChanged), moving the value the way the region moves when it moves
 * one way only; a change of the coefficients is the "nuclear" FunctionMod
 * [see Modification::changes_only_sides()]. */

static void test_sides_of_other_rows( void )
{
 using M = Modification;
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );
 // the inner Block has its Solver, as it has when it is used, so that its
 // Modification are issued and reach the BendersBFunction
 f.attach_BoxSolver();
 f.fake->get_Modification_list().clear();

 // the RHS of the third row of the inner Block, which is not a row of A,
 // from 1 to 3: the region grows, and the value of a min can only decrease
 f.c[ 2 ]->set_rhs( 3 , eModBlck );
 {
  auto mod = the_mod< C05FunctionMod >( f.fake );
  assert( mod->type() == C05FunctionMod::AlphaChanged );
  assert( mod->shift() == -Inf< double >() );
  }

 // a physical Modification of the inner Block saying that it only changes
 // sides, shrinking the region: the value of a min can only increase
 f.bbf->add_Modification( std::make_shared< SaysMod >( f.inner ,
		M::eModPhys | M::eModCnsSide | M::eRegnShrink ) , 0 );
 {
  auto mod = the_mod< C05FunctionMod >( f.fake );
  assert( mod->type() == C05FunctionMod::AlphaChanged );
  assert( mod->shift() == Inf< double >() );
  }

 // and growing it: the value can only decrease
 f.bbf->add_Modification( std::make_shared< SaysMod >( f.inner ,
		M::eModPhys | M::eModCnsSide | M::eRegnGrow ) , 0 );
 {
  auto mod = the_mod< C05FunctionMod >( f.fake );
  assert( mod->shift() == - Inf< double >() );
  }

 // one that changes coefficients too is the nuclear FunctionMod
 f.bbf->add_Modification( std::make_shared< SaysMod >( f.inner ,
		M::eModPhys | M::eModCnsSide | M::eModCnsCoef |
		M::eRegnShrink ) , 0 );
 {
  auto mod = the_mod< FunctionMod >( f.fake );
  assert( ! std::dynamic_pointer_cast< C05FunctionMod >( mod ) );
  assert( std::isnan( mod->shift() ) );
  }

 std::cout << "sides of other rows: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* What the BendersBFunction reads of the inner Block [see
 * BendersBFunction::concerned_by()]: all but the abstract Objective, and not
 * what is read by the Solver of its father, since the Modification of the
 * inner Block stop at it; an inner AbstractBlock reads all the abstract
 * kinds anyway, its abstract representation being its physical one. A
 * Constraint relaxed or enforced, which the BendersBFunction does not
 * handle, only changes sides, and the value moves the way the region does;
 * a change of the sides of one it handles only means that they have to be
 * written again, and nothing is issued. */

static void test_concerned( void )
{
 using M = Modification;
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );

 assert( f.bbf->concerned_by() == ( M::eModAnything & ~ M::eModObj ) );
 assert( f.bbf->concerned() == f.bbf->concerned_by() );
 assert( f.inner->concerned() == M::eModAnything );

 f.attach_BoxSolver();
 f.fake->get_Modification_list().clear();

 // the third row of the inner Block, which is not a row of A, relaxed: the
 // region grows, and the value of a min can only decrease
 f.c[ 2 ]->relax( true , eModBlck );
 {
  auto mod = the_mod< C05FunctionMod >( f.fake );
  assert( mod->type() == C05FunctionMod::AlphaChanged );
  assert( mod->shift() == - Inf< double >() );
  }

 // and enforced again: the value can only increase
 f.c[ 2 ]->relax( false , eModBlck );
 {
  auto mod = the_mod< C05FunctionMod >( f.fake );
  assert( mod->shift() == Inf< double >() );
  }

 // the RHS of the first row, which is a row of A, changed from outside
 f.c[ 0 ]->set_rhs( 7 , eModBlck );
 assert( f.fake->get_Modification_list().empty() );

 std::cout << "concerned: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A mapping with no active Variable, i.e., each row of A empty and M( x ) = b
 * constant: deleting two rows out of three by subset leaves the third one in
 * A as in b. */

static void test_rows_with_no_variable( void )
{
 Fixture f( { {} , {} , {} } , { 1 , 2 , 3 } , { 0 , 1 , 2 } ,
	    { BBF::eRHS , BBF::eLHS , BBF::eRHS } , 0 );
 assert( f.bbf->get_num_active_var() == 0 );
 assert( f.bbf->get_A().size() == 3 );

 f.bbf->delete_rows( Subset( { 0 , 2 } ) );
 assert( ( f.bbf->get_b() == BBF::RealVector( { 2 } ) ) );
 assert( f.bbf->get_sides().size() == 1 );
 expect( f.bbf->get_A().size() == 1 ,
	 "delete_rows( { 0 , 2 } ) on 3 rows with no active Variable leaves " +
	 std::to_string( f.bbf->get_A().size() ) + " rows in A and 1 in b" );

 std::cout << "rows with no active Variable: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The small entries of A: with dblAZeroAbs and dblAZeroRel at their default
 * 0 the matrix is taken as it is given; otherwise an entry is set to 0 when
 * it is at most the absolute threshold or at most the relative one times the
 * largest entry (in absolute value) of its row, both at the boundary, when
 * the threshold is set (with the BendersBFunctionMod of modify_rows() for
 * the rows that change, and nothing when none does) and when the entry
 * enters A, by set_mapping(), add_row(), modify_row() and add_variable(),
 * which leaves the entries already there as they are. */

static void test_small_entries_of_A( void )
{
 const BBF::MultiVector A = { { 1 , 1e-12 , -1e-7 } , { 2 , 3 , 4 } };
 Fixture f( BBF::MultiVector( A ) , { 0 , 0 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } , 3 );
 auto & mods = f.fake->get_Modification_list();
 mods.clear();

 // the parameters, with their names and their default
 assert( f.bbf->get_num_dbl_par() == BBF::dblLastBendersBFPar );
 for( auto par : { BBF::dblAZeroAbs , BBF::dblAZeroRel } ) {
  assert( f.bbf->get_dbl_par( par ) == 0 );
  assert( f.bbf->get_dflt_dbl_par( par ) == 0 );
  assert( f.bbf->dbl_par_str2idx( f.bbf->dbl_par_idx2str( par ) ) == par );
  }
 assert( f.bbf->dbl_par_idx2str( BBF::dblAZeroAbs ) == "dblAZeroAbs" );
 assert( f.bbf->dbl_par_idx2str( BBF::dblAZeroRel ) == "dblAZeroRel" );
 assert( f.bbf->dbl_par_str2idx( "dblAAccMlt" ) == BBF::dblAAccMlt );

 // with the default, A is as it was given, however small its entries
 assert( f.bbf->get_A() == A );

 // the absolute threshold: 1e-12 and -1e-7 (at the boundary) are small
 f.bbf->set_par( BBF::dblAZeroAbs , 1e-7 );
 assert( f.bbf->get_dbl_par( BBF::dblAZeroAbs ) == 1e-7 );
 {
  auto mod = the_mod< BendersBFunctionModSbst >( f.fake );
  assert( ( mod->BFtype() == BendersBFunctionMod::ModifyRows ) &&
	  ( mod->rows() == Subset( { 0 } ) ) &&
	  ( mod->type() == C05FunctionMod::AllLinearizationChanged ) );
  }
 assert( ( f.bbf->get_A() ==
	   BBF::MultiVector( { { 1 , 0 , 0 } , { 2 , 3 , 4 } } ) ) );

 // the same value again changes nothing, and issues nothing
 f.bbf->set_par( BBF::dblAZeroAbs , 1e-7 );
 assert( mods.empty() );

 // a wrong value throws and changes nothing
 assert( throws( [ & ]() { f.bbf->set_par( BBF::dblAZeroAbs , -1.0 ); } ) );
 assert( throws( [ & ]() { f.bbf->set_par( BBF::dblAZeroRel , 1.0 ); } ) );
 assert( throws( [ & ]() { f.bbf->set_par( BBF::dblAZeroRel , -0.5 ); } ) );
 assert( ( f.bbf->get_dbl_par( BBF::dblAZeroAbs ) == 1e-7 ) &&
	 ( f.bbf->get_dbl_par( BBF::dblAZeroRel ) == 0 ) );
 assert( mods.empty() );

 // the relative one, against the largest entry of each row: in the second
 // row 2 <= 0.5 * 4 is small and 3 is not, in the first nothing is
 f.bbf->set_par( BBF::dblAZeroRel , 0.5 );
 {
  auto mod = the_mod< BendersBFunctionModSbst >( f.fake );
  assert( mod->rows() == Subset( { 1 } ) );
  }
 assert( ( f.bbf->get_A() ==
	   BBF::MultiVector( { { 1 , 0 , 0 } , { 0 , 3 , 4 } } ) ) );

 // a row added: 1 <= 0.5 * 8 goes, the negative -8 is the largest
 f.bbf->add_row( { -8 , 1 , 4.5 } , 0 , f.c[ 2 ] , BBF::eBoth );
 mods.clear();
 assert( ( f.bbf->get_A()[ 2 ] == BBF::RealVector( { -8 , 0 , 4.5 } ) ) );

 // a row modified: 0.1 <= 0.5 * 0.3 goes, -0.2 does not
 f.bbf->modify_row( 2 , { 0.1 , -0.2 , 0.3 } , 0 );
 mods.clear();
 assert( ( f.bbf->get_A()[ 2 ] == BBF::RealVector( { 0 , -0.2 , 0.3 } ) ) );

 // a column added: its entries against the whole row, the old ones staying
 // even when the new entry makes them small (-0.2 and 0.3 against 10)
 auto var = kept( new ColVariable() );
 f.bbf->add_variable( var , { 0.4 , 1 , 10 } , eNoMod );
 assert( ( f.bbf->get_A() == BBF::MultiVector(
   { { 1 , 0 , 0 , 0 } , { 0 , 3 , 4 , 0 } , { 0 , -0.2 , 0.3 , 10 } } ) ) );
 f.bbf->remove_variable( 3 , eNoMod );

 // lowering a threshold does not give back what has been set to 0
 f.bbf->set_par( BBF::dblAZeroRel , 0.0 );
 f.bbf->set_par( BBF::dblAZeroAbs , 0.0 );
 assert( mods.empty() );
 assert( ( f.bbf->get_A()[ 1 ] == BBF::RealVector( { 0 , 3 , 4 } ) ) );

 // and back at the default, a row enters A as it is given
 f.bbf->modify_row( 1 , { 2 , 1e-12 , -1e-7 } , 0 );
 mods.clear();
 assert( ( f.bbf->get_A()[ 1 ] == BBF::RealVector( { 2 , 1e-12 , -1e-7 } ) ) );

 // the whole mapping, by set_mapping(), with the absolute threshold only
 f.bbf->set_par( BBF::dblAZeroAbs , 0.01 );
 mods.clear();
 f.bbf->set_mapping( { { 0.005 , 1 , -0.01 } , { -0.02 , 0.02 , 0 } } ,
		     { 0 , 0 } , { f.c[ 0 ] , f.c[ 1 ] } ,
		     { BBF::eRHS , BBF::eLHS } , eNoMod );
 assert( ( f.bbf->get_A() ==
	   BBF::MultiVector( { { 0 , 1 , 0 } , { -0.02 , 0.02 , 0 } } ) ) );

 std::cout << "small entries of A: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* With BoxSolver on the inner Block, compute() writes M( x ) into the side of
 * each RowConstraint it is mapped to, and nothing into the other side; the
 * value and the linearization are those of phi( x ). With the linear
 * Objective, u_0 = M_0( x ) and l_1 = M_1( x ),
 *
 *     phi( x ) = - u_0 + 2 l_1 ,
 *
 * with the quadratic one, whose stationary points 10 and -10 are outside
 * the boxes at the points used,
 *
 *     phi( x ) = u_0^2 - 20 u_0 + l_1^2 + 20 l_1 ,
 *
 * and in both cases the gradient is phi'( u_0 ) A_0 + phi'( l_1 ) A_1. */

static void test_sides_and_value( InnerKind kind )
{
 const std::string what = kind == eBoxLinear ? "linear" : "quadratic";
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } , 2 , kind );
 f.attach_BoxSolver();
 auto & box = f.c;

 const std::vector< std::vector< double > > xs = { { 1 , 1 } , { 2 , -1 } ,
						   { 0 , 0 } };
 for( const auto & x : xs ) {
  f.set_x( x );
  assert( f.bbf->compute() == Solver::kOK );

  const double m0 = x[ 0 ] + 2 * x[ 1 ] + 1;
  const double m1 = - x[ 1 ] + 0.5;
  assert( equal( box[ 0 ]->get_rhs() , m0 ) &&
	  ( box[ 0 ]->get_lhs() == c_lb[ 0 ] ) );
  assert( equal( box[ 1 ]->get_lhs() , m1 ) &&
	  ( box[ 1 ]->get_rhs() == c_ub[ 1 ] ) );

  double phi , d0 , d1;
  if( kind == eBoxLinear ) {
   phi = - m0 + 2 * m1;
   d0 = -1;
   d1 = 2;
   }
  else {
   phi = m0 * m0 - 20 * m0 + m1 * m1 + 20 * m1;
   d0 = 2 * m0 - 20;
   d1 = 2 * m1 + 20;
   }
  const double g0 = d0 , g1 = 2 * d0 - d1;

  const std::string where = what + " inner Objective, x = ( " +
                            std::to_string( x[ 0 ] ) + " , " +
                            std::to_string( x[ 1 ] ) + " ): ";
  expect( equal( f.bbf->get_value() , phi ) , where + "phi( x ) = " +
	  std::to_string( f.bbf->get_value() ) + ", expected " +
	  std::to_string( phi ) );

  assert( f.bbf->has_linearization() );
  double g[ 2 ];
  f.bbf->get_linearization_coefficients( g );
  expect( equal( g[ 0 ] , g0 ) && equal( g[ 1 ] , g1 ) ,
	  where + "linearization coefficients ( " + std::to_string( g[ 0 ] ) +
	  " , " + std::to_string( g[ 1 ] ) + " ), expected ( " +
	  std::to_string( g0 ) + " , " + std::to_string( g1 ) + " )" );
  // the other three forms give the same coefficients
  BBF::SparseVector sg;
  f.bbf->get_linearization_coefficients( sg );
  const Block::Subset both = { 0 , 1 };
  double gs[ 2 ];
  f.bbf->get_linearization_coefficients( gs , both );
  BBF::SparseVector ssg;
  f.bbf->get_linearization_coefficients( ssg , both );
  expect( equal( sg.coeff( 0 ) , g0 ) && equal( sg.coeff( 1 ) , g1 ) &&
	  equal( gs[ 0 ] , g0 ) && equal( gs[ 1 ] , g1 ) &&
	  equal( ssg.coeff( 0 ) , g0 ) && equal( ssg.coeff( 1 ) , g1 ) ,
	  where + "the coefficients differ among the forms of "
	  "get_linearization_coefficients()" );
  const double alpha = f.bbf->get_linearization_constant();
  expect( equal( alpha + g[ 0 ] * x[ 0 ] + g[ 1 ] * x[ 1 ] , phi ) ,
	  where + "the linearization is not exact at x: constant " +
	  std::to_string( alpha ) );
  }

 // a changed constant is written by the next compute()
 f.bbf->modify_constant( 0 , 3 );
 assert( f.bbf->compute( false ) == Solver::kOK );
 assert( equal( box[ 0 ]->get_rhs() , 3 ) );

 std::cout << "sides and value, " << what << " inner Objective: done"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that counts the calls to get_dual_solution()

class CountingBoxSolver : public BoxSolver
{
 public:

 void get_dual_solution( Configuration * solc = nullptr ) override {
  ++f_calls;
  BoxSolver::get_dual_solution( solc );
  }

 int f_calls = 0;
 };

/*--------------------------------------------------------------------------*/
/* The calls that BundleSolver::GetGi() makes after a compute() (the
 * coefficients, the constant computed from the bound, the storing in the
 * global pool) ask the Solver of the inner Block for the dual solution once
 * only, and give the same linearization as the one computed afresh; after
 * the first diagonal linearization, compute() itself asks for it; writing
 * a Solution of the global pool in the inner Block, a Modification or a new
 * compute() make the dual solution be asked again. */

static void test_dual_solution_fetched_once( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } , 2 , eBoxQuad );
 auto cs = new CountingBoxSolver();
 cs->set_par( BoxSolver::intPDSol , 3 );
 f.inner->register_Solver( cs );
 f.bbf->set_par( BBF::intGPMaxSz , 6 );

 const std::vector< std::vector< double > > xs = { { 1 , 1 } , { 2 , -1 } };
 Index name = 0;
 for( const auto & x : xs ) {
  f.set_x( x );
  const int before = cs->f_calls;
  assert( f.bbf->compute() == Solver::kOK );
  const int computed = cs->f_calls;

  // what BundleSolver::GetGi() asks
  assert( f.bbf->has_linearization( true ) );
  double g[ 2 ];
  f.bbf->get_linearization_coefficients( g );
  const double alpha = f.bbf->get_linearization_constant();
  f.bbf->store_linearization( name );
  const std::string where = "x = ( " + std::to_string( x[ 0 ] ) + " , " +
                            std::to_string( x[ 1 ] ) + " ): ";
  expect( cs->f_calls - before == 1 , where + "the dual solution asked " +
	  std::to_string( cs->f_calls - before ) + " times, expected once" );
  // once a diagonal linearization has been asked, compute() fetches the
  // next one itself
  if( name )
   expect( computed - before == 1 , where + "the dual solution not asked "
	   "by compute()" );

  const double m0 = x[ 0 ] + 2 * x[ 1 ] + 1;
  const double m1 = - x[ 1 ] + 0.5;
  const double phi = m0 * m0 - 20 * m0 + m1 * m1 + 20 * m1;
  const double d0 = 2 * m0 - 20 , d1 = 2 * m1 + 20;
  expect( equal( g[ 0 ] , d0 ) && equal( g[ 1 ] , 2 * d0 - d1 ) &&
	  equal( alpha + g[ 0 ] * x[ 0 ] + g[ 1 ] * x[ 1 ] , phi ) ,
	  where + "wrong linearization ( " + std::to_string( g[ 0 ] ) +
	  " , " + std::to_string( g[ 1 ] ) + " ) , " +
	  std::to_string( alpha ) );

  // a linearization of the global pool read by name: it is the one kept
  // in the pool, the inner Block is not touched, the linearization of
  // compute() is still the same and storing it again asks nothing
  f.bbf->store_linearization( name + 1 );
  double gp[ 2 ];
  f.bbf->get_linearization_coefficients( gp , Range( 0 , 2 ) , name );
  expect( ( gp[ 0 ] == g[ 0 ] ) && ( gp[ 1 ] == g[ 1 ] ) &&
	  ( f.bbf->get_linearization_constant( name ) == alpha ) ,
	  where + "the linearization read by name is not the one stored" );
  double g2[ 2 ];
  f.bbf->get_linearization_coefficients( g2 );
  expect( ( g2[ 0 ] == g[ 0 ] ) && ( g2[ 1 ] == g[ 1 ] ) &&
	  ( f.bbf->get_linearization_constant() == alpha ) ,
	  where + "the linearization changed after one of the global pool "
	  "was read" );
  const int stored = cs->f_calls;
  f.bbf->store_linearization( name + 2 );
  expect( cs->f_calls == stored , where + "the dual solution asked again "
	  "after a linearization of the global pool was read" );

  // a changed constant of the mapping: the dual solution is asked again
  f.bbf->modify_constant( 1 , 0.7 );
  const int modified = cs->f_calls;
  double g3[ 2 ];
  f.bbf->get_linearization_coefficients( g3 );
  expect( ( cs->f_calls - modified == 1 ) && ( g3[ 0 ] == g[ 0 ] ) &&
	  ( g3[ 1 ] == g[ 1 ] ) , where + "the dual solution not asked "
	  "again, or a different linearization, after a Modification" );
  f.bbf->modify_constant( 1 , 0.5 );
  name += 3;
  }

 std::cout << "dual solution fetched once: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that keeps the estimate, and records what compute() consumes

class EstimateBoxSolver : public BoxSolver
{
 public:

 void set_value_estimate( double lo , double up ) override {
  f_pending = { lo , up };
  }

 int compute( bool changedvars = true ) override {
  f_last = std::exchange( f_pending , std::make_pair( - Inf< double >() ,
						      Inf< double >() ) );
  return( BoxSolver::compute( changedvars ) );
  }

 std::pair< OFValue , OFValue > f_pending{ - Inf< double >() ,
					   Inf< double >() };
 std::pair< OFValue , OFValue > f_last{
  std::numeric_limits< double >::quiet_NaN() ,
  std::numeric_limits< double >::quiet_NaN() };
 };

/*--------------------------------------------------------------------------*/
/* The estimate [ lo , up ] given to the BendersBFunction goes at once to
 * the Solver of the inner Block divided by the weight w of its Objective,
 * as the cutoffs do, i.e., as [ lo / w , up / w ], for the next compute()
 * only; a compute() that does not solve the sub-Block again takes it back
 * from the Solver [see BendersBFunction::set_value_estimate()]. */

static void test_value_estimate_forwarded( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );
 auto es = new EstimateBoxSolver();
 es->set_par( BoxSolver::intPDSol , 3 );
 f.inner->register_Solver( es );
 f.set_x( { 1 , 1 } );
 const double inf = Inf< double >();

 for( const double w : { 2.0 , 0.5 } ) {
  f.inner->set_objective_weight( w );
  const double lo = -3 , up = 6;
  f.bbf->set_value_estimate( lo , up );
  f.bbf->compute();
  const double elo = lo / w;
  const double eup = up / w;
  expect( equal( es->f_last.first , elo ) &&
	  equal( es->f_last.second , eup ) ,
	  "w = " + std::to_string( w ) + ": the Solver has the estimate [ " +
	  std::to_string( es->f_last.first ) + " , " +
	  std::to_string( es->f_last.second ) + " ], expected [ " +
	  std::to_string( elo ) + " , " + std::to_string( eup ) + " ]" );

  f.bbf->compute();
  expect( ( es->f_last.first == - inf ) && ( es->f_last.second == inf ) ,
	  "w = " + std::to_string( w ) + ": the estimate serves two "
	  "compute()" );

  // a compute() with nothing changed does not solve the sub-Block, and
  // leaves its Solver with no estimate
  f.bbf->set_value_estimate( lo , up );
  f.bbf->compute( false );
  expect( ( es->f_pending.first == - inf ) &&
	  ( es->f_pending.second == inf ) ,
	  "w = " + std::to_string( w ) + ": a compute() that does not solve "
	  "leaves the estimate to the Solver" );
  }

 std::cout << "value estimate forwarded: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The inner Block keeps no dual values in its Solution (an AbstractBlock
 * without a Solution Configuration gives a ColVariableSolution): a
 * linearization of the global pool read by name after compute() has been
 * called at another point is still the one that was stored, coefficients
 * and constant, densely, sparsely and on a Subset, and so is a convex
 * combination of two of them; a change of A drops what was kept. */

static void test_pool_row_after_evaluation( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } , 2 , eBoxQuad );
 f.attach_BoxSolver();
 f.bbf->set_par( BBF::intGPMaxSz , 4 );

 const std::vector< std::vector< double > > xs = { { 1 , 1 } , { 2 , -1 } };
 std::vector< std::array< double , 2 > > gs;
 std::vector< double > alphas;
 for( Index name = 0 ; name < xs.size() ; ++name ) {
  f.set_x( xs[ name ] );
  assert( f.bbf->compute() == Solver::kOK );
  assert( f.bbf->has_linearization( true ) );
  std::array< double , 2 > g;
  f.bbf->get_linearization_coefficients( g.data() );
  gs.push_back( g );
  alphas.push_back( f.bbf->get_linearization_constant() );
  f.bbf->store_linearization( name );
  }
 expect( ( gs[ 0 ][ 0 ] != gs[ 1 ][ 0 ] ) || ( gs[ 0 ][ 1 ] != gs[ 1 ][ 1 ] ) ,
	 "pool after evaluation: the two linearizations are the same" );

 for( Index name = 0 ; name < xs.size() ; ++name ) {
  const std::string where = "pool after evaluation, name " +
                            std::to_string( name ) + ": ";
  double g[ 2 ];
  f.bbf->get_linearization_coefficients( g , Range( 0 , 2 ) , name );
  expect( equal( g[ 0 ] , gs[ name ][ 0 ] ) &&
	  equal( g[ 1 ] , gs[ name ][ 1 ] ) ,
	  where + "wrong coefficients ( " + std::to_string( g[ 0 ] ) + " , " +
	  std::to_string( g[ 1 ] ) + " )" );
  expect( equal( f.bbf->get_linearization_constant( name ) ,
		 alphas[ name ] ) , where + "wrong constant" );
  BBF::SparseVector sg;
  f.bbf->get_linearization_coefficients( sg , Range( 0 , 2 ) , name );
  expect( equal( sg.coeff( 0 ) , gs[ name ][ 0 ] ) &&
	  equal( sg.coeff( 1 ) , gs[ name ][ 1 ] ) ,
	  where + "wrong sparse coefficients" );
  double h;
  f.bbf->get_linearization_coefficients( & h , Subset( { 1 } ) , true ,
					 name );
  expect( equal( h , gs[ name ][ 1 ] ) , where + "wrong coefficient on a "
	  "Subset" );
  }

 // a convex combination of the two, stored in place of the first
 f.bbf->store_combination_of_linearizations( { { 0 , 0.25 } , { 1 , 0.75 } } ,
					     2 );
 double gc[ 2 ];
 f.bbf->get_linearization_coefficients( gc , Range( 0 , 2 ) , 2 );
 expect( equal( gc[ 0 ] , 0.25 * gs[ 0 ][ 0 ] + 0.75 * gs[ 1 ][ 0 ] ) &&
	 equal( gc[ 1 ] , 0.25 * gs[ 0 ][ 1 ] + 0.75 * gs[ 1 ][ 1 ] ) &&
	 equal( f.bbf->get_linearization_constant( 2 ) ,
		0.25 * alphas[ 0 ] + 0.75 * alphas[ 1 ] ) ,
	 "pool after evaluation: wrong combination" );

 // a changed row of A: the coefficients are those of the new A, computed
 // out of the Solution, i.e., not those kept any longer
 f.bbf->modify_row( 0 , { 3 , 2 } , 1 );
 double gm[ 2 ];
 f.bbf->get_linearization_coefficients( gm , Range( 0 , 2 ) , 0 );
 expect( ! ( equal( gm[ 0 ] , gs[ 0 ][ 0 ] ) &&
	     equal( gm[ 1 ] , gs[ 0 ][ 1 ] ) ) ,
	 "pool after evaluation: the coefficients kept after a change of A" );

 std::cout << "pool after evaluation: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A BendersBlock is serialized and read back: the number of Variable, the
 * sense, A, b and the sides are the same, and the RowConstraint are found
 * in the inner Block that was read the first time compute() needs them
 * (the Solver of that inner Block does not solve it, what is checked is
 * that M( x ) is written in the right side of the right rows). The rows are
 * FRowConstraint because what an AbstractBlock writes is an LP file, which
 * gives back the bounds of the columns in a group of their own. */

static void test_BendersBlock_round_trip( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } , 2 , eRows );

 const char * file = "BendersBFunction_test_dense.nc4";
 {
  netCDF::NcFile nc( file , netCDF::NcFile::replace );
  auto g = nc.addGroup( "BendersBlock" );
  f.bb->serialize( g );
  }

 auto read = new BendersBlock();
 try {
  netCDF::NcFile nc( file , netCDF::NcFile::read );
  read->deserialize( nc.getGroup( "BendersBlock" ) );
  }
 catch( std::exception & e ) {
  expect( false , std::string( "BendersBlock::deserialize() throws: " ) +
	  e.what() );
  delete read;
  std::remove( file );
  return;
  }
 std::remove( file );

 assert( read->get_number_variables() == 2 );
 assert( read->get_objective_sense() == Objective::eMin );
 auto rf = dynamic_cast< BBF * >(
	     static_cast< FRealObjective * >( read->get_objective() )->
	     get_function() );
 assert( rf && ( rf->get_num_active_var() == 2 ) );
 assert( rf->get_A() == f.bbf->get_A() );
 assert( rf->get_b() == f.bbf->get_b() );
 assert( rf->get_sides() == f.bbf->get_sides() );

 auto rinner = rf->get_inner_block();
 assert( rinner );
 rinner->register_Solver( new FakeSolver() );
 auto rx = variables_of( *read );
 rx[ 0 ]->set_value( 1 );
 rx[ 1 ]->set_value( 1 );
 rf->compute();  // FakeSolver: kError, but the rows are written before

 const auto & rc = rf->get_constraints();
 assert( ( rc.size() == 2 ) && rc[ 0 ] && rc[ 1 ] && ( rc[ 0 ] != rc[ 1 ] ) );
 assert( ( rc[ 0 ]->get_Block() == rinner ) &&
	 ( rc[ 1 ]->get_Block() == rinner ) );
 assert( equal( rc[ 0 ]->get_rhs() , 4 ) &&
	 ( rc[ 0 ]->get_lhs() == - Inf< double >() ) );
 assert( equal( rc[ 1 ]->get_lhs() , -0.5 ) &&
	 ( rc[ 1 ]->get_rhs() == Inf< double >() ) );

 rinner->unregister_Solvers( true );
 delete read;

 std::cout << "BendersBlock round trip, dense A: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A with at most 25% nonzeros is written in the sparse format: the file has
 * the nonzeros of each row, their columns and their values, one entry per
 * row of A also for a row with no nonzero, and reading it back gives the
 * same A. The reading is done into a BendersBFunction that already has a
 * mapping of the right shape. */

static void test_sparse_round_trip( void )
{
 // 2 x 4 with 2 nonzeros, the second row nonzero only in the last column
 Fixture f( { { 1 , 0 , 0 , 0 } , { 0 , 0 , 0 , 2 } } , { 1 , 0.5 } ,
	    { 0 , 1 } , { BBF::eRHS , BBF::eLHS } , 4 , eRows );

 const char * file = "BendersBFunction_test_sparse.nc4";
 {
  netCDF::NcFile nc( file , netCDF::NcFile::replace );
  auto g = nc.addGroup( "BendersBlock" );
  f.bb->serialize( g );
  }
 {
  netCDF::NcFile nc( file , netCDF::NcFile::read );
  auto g = nc.getGroup( "BendersBlock" ).getGroup( "BendersBFunction" );
  assert( ! g.getDim( "NumNonzero" ).isNull() );
  assert( g.getDim( "NumNonzero" ).getSize() == 2 );
  std::vector< unsigned int > nnz( 2 ) , col( 2 );
  std::vector< double > val( 2 );
  g.getVar( "NumNonzeroAtRow" ).getVar( nnz.data() );
  g.getVar( "Column" ).getVar( col.data() );
  g.getVar( "A" ).getVar( val.data() );
  assert( ( nnz == std::vector< unsigned int >( { 1 , 1 } ) ) );
  assert( ( col == std::vector< unsigned int >( { 0 , 3 } ) ) );
  assert( ( val == std::vector< double >( { 1 , 2 } ) ) );

  // read it back into a BendersBFunction whose A is already 2 x 4: were it
  // empty, what is read would be written out of its bounds
  BendersBlock holder( nullptr , 4 );
  auto rf = new BBF();
  rf->set_variables( variables_of( holder ) );
  rf->set_mapping( BBF::MultiVector( 2 , BBF::RealVector( 4 , 0 ) ) ,
		   BBF::RealVector( 2 , 0 ) , BBF::ConstraintVector( 2 ) ,
		   BBF::ConstraintSideVector( 2 , BBF::eBoth ) , eNoMod );
  rf->deserialize( g );
  expect( rf->get_A() == f.bbf->get_A() ,
	  "A read back from the sparse format is not the A written: "
	  "A[ 0 ][ 0 ] = " + std::to_string( rf->get_A()[ 0 ][ 0 ] ) +
	  ", A[ 1 ][ 3 ] = " + std::to_string( rf->get_A()[ 1 ][ 3 ] ) +
	  ", expected 1 and 2" );
  assert( rf->get_b() == f.bbf->get_b() );
  assert( rf->get_sides() == f.bbf->get_sides() );
  delete rf;
  }
 std::remove( file );

 // the last row of A with no nonzero: its count is still in the file
 f.bbf->modify_row( 1 , { 0 , 0 , 0 , 0 } , 0.5 );
 f.bbf->modify_row( 0 , { 0 , 0 , 3 , 0 } , 1 );
 bool written = true;
 try {
  netCDF::NcFile nc( file , netCDF::NcFile::replace );
  auto g = nc.addGroup( "BendersBlock" );
  f.bb->serialize( g );
  }
 catch( std::exception & e ) {
  written = false;
  expect( false , std::string( "serialize() of A = { { 0 , 0 , 3 , 0 } , "
			       "{ 0 , 0 , 0 , 0 } } throws: " ) + e.what() );
  }
 if( written ) {
  netCDF::NcFile nc( file , netCDF::NcFile::read );
  auto g = nc.getGroup( "BendersBlock" ).getGroup( "BendersBFunction" );
  std::vector< unsigned int > nnz( 2 );
  g.getVar( "NumNonzeroAtRow" ).getVar( nnz.data() );
  expect( ( nnz == std::vector< unsigned int >( { 1 , 0 } ) ) ,
	  "NumNonzeroAtRow of A = { { 0 , 0 , 3 , 0 } , { 0 , 0 , 0 , 0 } } "
	  "is { " + std::to_string( nnz[ 0 ] ) + " , " +
	  std::to_string( nnz[ 1 ] ) + " }, expected { 1 , 0 }" );
  }
 std::remove( file );

 std::cout << "BendersBlock round trip, sparse A: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a cone of a class that is none of the cones of the core, derived from
/// VectorConeConstraint directly: the Solvers that refuse a cone must
/// refuse it as well

class TestCone : public VectorConeConstraint {
 public:
 using VectorConeConstraint::VectorConeConstraint;
 [[nodiscard]] cone_kind get_cone_kind( void ) const override {
  return( eConeKindLast );
  }
 [[nodiscard]] std::string cone_name( void ) const override {
  return( "test cone" );
  }
 [[nodiscard]] bool valid_dimension( Index k ) const override {
  return( k >= 1 );
  }
 protected:
 [[nodiscard]] ConeValue violation( const ConeValue * ) const override {
  return( 0 );
  }
 bool cut( const ConeValue * , ConeValue * ) const override {
  return( false );
  }
 };

/*--------------------------------------------------------------------------*/
/* A ConeConstraint in the inner Block: how its dual enters the constant of
 * the cut is not decided, hence the constant is refused with a message
 * naming the cone, unless the cone is relaxed; a cone of a class that is
 * none of the core is refused as well. */

static void test_cone_refused( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );
 f.attach_BoxSolver();
 auto z = f.inner->get_static_variable_groups()[ 0 ]->get_as<
							  ColVariable >( 0 );
 auto cones = kept( new std::vector< SOConeConstraint >( 1 ) );
 ( *cones )[ 0 ].set_affine_map( { z } , { { 0 , 0 , 1 } } , 1 , { 100 } ,
				 eNoMod );
 f.inner->add_static_constraint( *cones , "cone" );
 f.set_x( { 1 , 1 } );

 bool named = false;
 try {
  f.bbf->compute();
  f.bbf->get_linearization_constant();
  }
 catch( const std::invalid_argument & e ) {
  named = std::string( e.what() ).find( "second-order cone" ) !=
          std::string::npos;
  }
 assert( named );

 ( *cones )[ 0 ].relax( true , eNoMod );
 assert( f.bbf->compute() == Solver::kOK );
 f.bbf->get_linearization_constant();

 // a cone of a class that is none of the core is refused all the same
 auto mine = kept( new std::vector< TestCone >( 1 ) );
 ( *mine )[ 0 ].set_affine_map( { z } , { { 0 , 0 , 1 } } , 1 , { 100 } ,
				eNoMod );
 f.inner->add_static_constraint( *mine , "mine" );
 named = false;
 try {
  f.bbf->compute();
  f.bbf->get_linearization_constant();
  }
 catch( const std::invalid_argument & e ) {
  named = std::string( e.what() ).find( "test cone" ) != std::string::npos;
  }
 assert( named );

 std::cout << "cone refused: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that counts the calls to compute()

class CountingComputeBoxSolver : public BoxSolver
{
 public:

 int compute( bool changedvars = true ) override {
  ++f_calls;
  return( BoxSolver::compute( changedvars ) );
  }

 int f_calls = 0;
 };

/*--------------------------------------------------------------------------*/
/* compute( false ) at the same point solves the sub-Block again when a
 * parameter has been given to its Solver (an accuracy, a cutoff or a time,
 * as a BundleSolver gives before evaluating again the same point) or the
 * sub-Block has changed, and only when nothing has it returns the status
 * of the last solve without asking the Solver. */

static void test_compute_false_resolves( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );
 auto cs = new CountingComputeBoxSolver();
 cs->set_par( BoxSolver::intPDSol , 3 );
 f.inner->register_Solver( cs );
 f.set_x( { 1 , 1 } );

 assert( f.bbf->compute() == Solver::kOK );
 expect( cs->f_calls == 1 , "compute() did not solve the sub-Block" );

 assert( f.bbf->compute( false ) == Solver::kOK );
 expect( cs->f_calls == 1 , "compute( false ) solved again with nothing "
	 "changed" );

 using idx = BBF::idx_type;
 for( idx par : { idx( BBF::dblRelAcc ) , idx( BBF::dblAbsAcc ) ,
		  idx( BBF::dblUpCutOff ) , idx( BBF::dblMaxTime ) } ) {
  const int before = cs->f_calls;
  f.bbf->set_par( par , 1e-3 );
  assert( f.bbf->compute( false ) == Solver::kOK );
  expect( cs->f_calls == before + 1 , "compute( false ) did not solve "
	  "again after parameter " + f.bbf->dbl_par_idx2str( par ) );
  }
 f.bbf->set_par( BBF::dblUpCutOff , Inf< double >() );
 f.bbf->set_par( BBF::dblMaxTime , Inf< double >() );

 // a Modification of the sub-Block that is not one of those that the
 // BendersBFunction writes itself
 const int before = cs->f_calls;
 auto obj = static_cast< FRealObjective * >( f.inner->get_objective() );
 static_cast< LinearFunction * >( obj->get_function() )->
                                               set_constant_term( 1 );
 assert( f.bbf->compute( false ) == Solver::kOK );
 expect( cs->f_calls == before + 1 , "compute( false ) did not solve "
	 "again after a Modification of the sub-Block" );
 assert( f.bbf->compute( false ) == Solver::kOK );
 expect( cs->f_calls == before + 1 , "compute( false ) solved again with "
	 "nothing changed after a Modification" );

 std::cout << "compute( false ) solves again: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* intLPMaxSz has to be positive and intGPMaxSz not negative, and the
 * message of a refused value says so [see BendersBFunction::set_par()]. */

static void test_pool_sizes_refused( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );
 f.attach_BoxSolver();

 const auto message = [ & f ]( BBF::idx_type par , int value ) {
  try { f.bbf->set_par( par , value ); }
  catch( const std::invalid_argument & e ) {
   return( std::string( e.what() ) );
   }
  return( std::string() );
  };

 for( int v : { 0 , -1 } ) {
  const auto what = message( BBF::intLPMaxSz , v );
  expect( what.find( "must be positive" ) != std::string::npos ,
	  "intLPMaxSz " + std::to_string( v ) + " refused with \"" + what +
	  "\"" );
  }
 const auto what = message( BBF::intGPMaxSz , -1 );
 expect( what.find( "must be non-negative" ) != std::string::npos ,
	 "intGPMaxSz -1 refused with \"" + what + "\"" );
 expect( message( BBF::intGPMaxSz , 0 ).empty() , "intGPMaxSz 0 refused" );

 std::cout << "pool sizes refused: done" << std::endl;
 }


/*--------------------------------------------------------------------------*/
/// a BoxSolver that leaves unwritten the dual value of one Constraint

class SilentBoxSolver : public BoxSolver
{
 public:

 explicit SilentBoxSolver( RowConstraint * c ) : f_c( c ) {}

 void get_dual_solution( Configuration * solc = nullptr ) override {
  const auto keep = f_c->get_dual();
  BoxSolver::get_dual_solution( solc );
  f_c->set_dual( keep );
  }

 RowConstraint * f_c;
 };

/*--------------------------------------------------------------------------*/
/* A Solver of the sub-Block that does not write the dual value of a row of
 * the mapping makes compute() return kError, with no linearization, rather
 * than one made of the dual value of another evaluation. The dual value of
 * another Constraint is not read by the constant computed from the bound
 * (bit 0 of intLinComp, the default), and the linearization is given and
 * stored in the global pool as it is; it is read by the constant computed
 * out of the dual values, and that gives kError too. */

static void test_unwritten_duals( void )
{
 const std::vector< double > x = { 1 , 1 };
 const double m0 = x[ 0 ] + 2 * x[ 1 ] + 1 , m1 = - x[ 1 ] + 0.5;
 const double phi = - m0 + 2 * m1;

 for( const Index k : { Index( 0 ) , Index( 2 ) } )
  for( const int lincomp : { 7 , 6 } ) {
   Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	      { BBF::eRHS , BBF::eLHS } );
   auto bs = new SilentBoxSolver( f.c[ k ] );
   bs->set_par( BoxSolver::intPDSol , 3 );
   f.inner->register_Solver( bs );
   f.bbf->set_par( BBF::intLinComp , lincomp );
   f.bbf->set_par( BBF::intGPMaxSz , 2 );
   f.set_x( x );

   const std::string where = "the dual value of Constraint " +
                             std::to_string( k ) + " unwritten, intLinComp " +
                             std::to_string( lincomp ) + ": ";
   const int st = f.bbf->compute();
   if( ( k == 0 ) || ( lincomp == 6 ) ) {
    expect( st == Solver::kError , where + "compute() returned " +
	    std::to_string( st ) + ", expected kError" );
    expect( ! f.bbf->has_linearization( true ) ,
	    where + "a diagonal linearization is there" );
    continue;
    }

   expect( st == Solver::kOK , where + "compute() returned " +
	   std::to_string( st ) );
   if( ! f.bbf->has_linearization( true ) ) {
    expect( false , where + "no diagonal linearization" );
    continue;
    }
   double g[ 2 ];
   f.bbf->get_linearization_coefficients( g );
   const double alpha = f.bbf->get_linearization_constant();
   expect( equal( g[ 0 ] , -1 ) && equal( g[ 1 ] , -4 ) &&
	   equal( alpha + g[ 0 ] * x[ 0 ] + g[ 1 ] * x[ 1 ] , phi ) ,
	   where + "wrong linearization ( " + std::to_string( g[ 0 ] ) +
	   " , " + std::to_string( g[ 1 ] ) + " ) , " +
	   std::to_string( alpha ) );
   f.bbf->store_linearization( 0 );
   double gp[ 2 ];
   f.bbf->get_linearization_coefficients( gp , Range( 0 , 2 ) , 0 );
   expect( ( gp[ 0 ] == g[ 0 ] ) && ( gp[ 1 ] == g[ 1 ] ) &&
	   ( f.bbf->get_linearization_constant( 0 ) == alpha ) ,
	   where + "the linearization stored is not the one given" );
   }

 std::cout << "unwritten dual values: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a BoxSolver that records the parameters it is given

class RecordingBoxSolver : public BoxSolver
{
 public:

 using BoxSolver::set_par;

 void set_par( idx_type par , int value ) override {
  f_int[ par ] = value;
  BoxSolver::set_par( par , value );
  }

 void set_par( idx_type par , double value ) override {
  f_dbl[ par ] = value;
  BoxSolver::set_par( par , value );
  }

 std::map< idx_type , int > f_int;
 std::map< idx_type , double > f_dbl;
 };

/*--------------------------------------------------------------------------*/

template< class T >
static bool recorded( const std::map< BBF::idx_type , T > & m ,
		      BBF::idx_type par , T value )
{
 const auto it = m.find( par );
 return( ( it != m.end() ) && ( it->second == value ) );
 }

/*--------------------------------------------------------------------------*/
/* The parameters of the Solver of the sub-Block, those of
 * ThinComputeInterface (intMaxThread, dblEveryTTm) among them, are given to
 * the BendersBFunction before the sub-Block has a Solver, read back as they
 * were given, and given to the Solver by compute(), the cutoffs in its
 * units and a NaN one as no cutoff; one of the :Solver itself is reached by
 * name and by index; a new Solver chosen by intSolverIndex gets them all;
 * a reset and get_ComputeConfig() need no Solver; and the parameters of a
 * ComputeConfig are set after its BlockSolverConfig, so that one of the
 * Solver it registers is known [see BBFCfg-Box.txt]. */

static void test_parameters_before_Solver( void )
{
 using idx = BBF::idx_type;
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );

 f.bbf->set_par( BBF::intMaxIter , 7 );
 f.bbf->set_par( BBF::intMaxThread , 3 );
 f.bbf->set_par( BBF::dblRelAcc , 1e-4 );
 f.bbf->set_par( BBF::dblEveryTTm , 2.0 );
 f.bbf->set_par( BBF::dblAbsAcc , 1e-3 );
 f.bbf->set_par( BBF::dblUpCutOff , 50.0 );
 f.bbf->set_par( BBF::dblLwCutOff ,
		 std::numeric_limits< double >::quiet_NaN() );
 expect( ( f.bbf->get_int_par( BBF::intMaxIter ) == 7 ) &&
	 ( f.bbf->get_int_par( BBF::intMaxThread ) == 3 ) &&
	 ( f.bbf->get_dbl_par( BBF::dblRelAcc ) == 1e-4 ) &&
	 ( f.bbf->get_dbl_par( BBF::dblUpCutOff ) == 50 ) &&
	 ( f.bbf->get_dbl_par( BBF::dblLwCutOff ) == - Inf< double >() ) ,
	 "the parameters given with no Solver are not read back" );
 delete f.bbf->get_ComputeConfig( true );

 auto rs = new RecordingBoxSolver();
 rs->set_par( BoxSolver::intPDSol , 3 );
 f.inner->register_Solver( rs );
 f.set_x( { 1 , 1 } );
 assert( f.bbf->compute() == Solver::kOK );
 expect( recorded( rs->f_int , idx( Solver::intMaxIter ) , 7 ) &&
	 recorded( rs->f_int , idx( Solver::intMaxThread ) , 3 ) &&
	 recorded( rs->f_dbl , idx( Solver::dblRelAcc ) , 1e-4 ) &&
	 recorded( rs->f_dbl , idx( Solver::dblAbsAcc ) , 1e-3 ) &&
	 recorded( rs->f_dbl , idx( Solver::dblEveryTTm ) , 2.0 ) &&
	 recorded( rs->f_dbl , idx( Solver::dblUpCutOff ) , 50.0 ) &&
	 recorded( rs->f_dbl , idx( Solver::dblLwCutOff ) ,
		   - Inf< double >() ) ,
	 "the parameters given before the Solver did not reach it" );

 // one of the BoxSolver itself, by name and by index
 const auto ipd = f.bbf->int_par_str2idx( "intPDSol" );
 expect( ipd == idx( BBF::intLastBendersBFPar ) + BoxSolver::intPDSol -
	        Solver::intLastAlgPar , "intPDSol has index " +
	 std::to_string( ipd ) );
 expect( f.bbf->int_par_idx2str( ipd ) == "intPDSol" ,
	 "the index of intPDSol has another name" );
 rs->f_int.clear();
 f.bbf->set_par( ipd , 3 );
 assert( f.bbf->compute( false ) == Solver::kOK );
 expect( recorded( rs->f_int , idx( BoxSolver::intPDSol ) , 3 ) &&
	 ( f.bbf->get_int_par( ipd ) == 3 ) ,
	 "intPDSol given to the BendersBFunction did not reach the Solver" );

 // a new Solver chosen by intSolverIndex gets all of them
 auto rs2 = new RecordingBoxSolver();
 rs2->set_par( BoxSolver::intPDSol , 3 );
 f.inner->register_Solver( rs2 );
 f.bbf->set_par( BBF::intSolverIndex , 1 );
 assert( f.bbf->compute( false ) == Solver::kOK );
 expect( recorded( rs2->f_int , idx( Solver::intMaxIter ) , 7 ) &&
	 recorded( rs2->f_dbl , idx( Solver::dblAbsAcc ) , 1e-3 ) &&
	 recorded( rs2->f_dbl , idx( Solver::dblUpCutOff ) , 50.0 ) &&
	 recorded( rs2->f_dbl , idx( Solver::dblLwCutOff ) ,
		   - Inf< double >() ) ,
	 "the Solver chosen by intSolverIndex did not get the parameters" );

 // a Solver unregistered and registered again, whose parameters may have
 // been changed meanwhile, is a new one even at the same address (as one
 // deleted and another allocated there): it gets them all again
 f.inner->unregister_Solver( rs2 );
 rs2->set_par( Solver::intMaxIter , 99 );
 f.inner->register_Solver( rs2 );
 rs2->f_int.clear();
 assert( f.bbf->compute( false ) == Solver::kOK );
 expect( recorded( rs2->f_int , idx( Solver::intMaxIter ) , 7 ) ,
	 "a Solver registered again at the same address did not get the "
	 "parameters" );

 // a Solver that replaces the inner one gets the accuracy and the cutoffs
 // that the old one had, not only the parameters of the ComputeConfig
 f.inner->unregister_Solvers( true );
 auto rs3 = new RecordingBoxSolver();
 rs3->set_par( BoxSolver::intPDSol , 3 );
 f.inner->register_Solver( rs3 );
 f.bbf->set_par( BBF::intSolverIndex , 0 );
 assert( f.bbf->compute( false ) == Solver::kOK );
 expect( recorded( rs3->f_dbl , idx( Solver::dblAbsAcc ) , 1e-3 ) &&
	 recorded( rs3->f_dbl , idx( Solver::dblUpCutOff ) , 50.0 ) &&
	 recorded( rs3->f_dbl , idx( Solver::dblLwCutOff ) ,
		   - Inf< double >() ) ,
	 "the Solver that replaced the inner one lost dblAbsAcc or the "
	 "cutoffs" );

 // a reset needs no Solver, and forgets those kept for it
 {
  Fixture g( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	     { BBF::eRHS , BBF::eLHS } );
  g.bbf->set_par( BBF::intMaxIter , 7 );
  std::string what;
  try { g.bbf->set_ComputeConfig(); }
  catch( const std::exception & e ) { what = e.what(); }
  expect( what.empty() , "a reset with no Solver threw: " + what );
  expect( g.bbf->get_int_par( BBF::intMaxIter ) ==
	  g.bbf->get_dflt_int_par( BBF::intMaxIter ) ,
	  "a reset kept intMaxIter" );
  }

 // the parameters of a ComputeConfig are set after its BlockSolverConfig
 {
  Fixture h( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	     { BBF::eRHS , BBF::eLHS } );
  auto c = Configuration::deserialize( "BBFCfg-Box.txt" );
  auto cc = dynamic_cast< ComputeConfig * >( c );
  if( ! cc ) {
   delete c;
   expect( false , "BBFCfg-Box.txt is not a ComputeConfig" );
   }
  else {
   std::string what;
   try { h.bbf->set_ComputeConfig( cc ); }
   catch( const std::exception & e ) { what = e.what(); }
   delete cc;
   expect( what.empty() , "BBFCfg-Box.txt refused: " + what );
   if( what.empty() ) {
    h.set_x( { 1 , 1 } );
    expect( h.bbf->compute() == Solver::kOK ,
	    "compute() failed with the Solver of BBFCfg-Box.txt" );
    auto & slv = h.inner->get_registered_solvers();
    expect( ( ! slv.empty() ) &&
	    ( slv.front()->get_int_par( BoxSolver::intPDSol ) == 3 ) ,
	    "intPDSol of BBFCfg-Box.txt did not reach the BoxSolver" );
    }
   // the Solver of the BlockSolverConfig go before the Fixture does
   h.bbf->set_ComputeConfig();
   }
  }

 std::cout << "parameters before the Solver: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A parameter of the :Solver of the sub-Block given while the sub-Block has
 * no Solver, by index or by a name that the BendersBFunction does not know,
 * is kept and reaches the Solver registered later: with a relaxed
 * ComputeConfig a name that the Solver does not know either is ignored,
 * with one not relaxed compute() throws [see set_ComputeConfig()]. */

static void test_parameters_new_Solver( void )
{
 using idx = BBF::idx_type;
 const auto ipd = idx( BBF::intLastBendersBFPar ) + BoxSolver::intPDSol -
                  Solver::intLastAlgPar;

 // by index: intPDSol 3, without which the BoxSolver gives no dual values
 {
  Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	     { BBF::eRHS , BBF::eLHS } );
  std::string what;
  try { f.bbf->set_par( ipd , 3 ); }
  catch( const std::exception & e ) { what = e.what(); }
  expect( what.empty() , "intPDSol by index without a Solver threw: " +
	  what );
  expect( f.bbf->get_int_par( ipd ) == 3 , "intPDSol given by index "
	  "without a Solver reads " +
	  std::to_string( f.bbf->get_int_par( ipd ) ) );
  auto rs = new RecordingBoxSolver();
  f.inner->register_Solver( rs );
  f.set_x( { 1 , 1 } );
  expect( f.bbf->compute() == Solver::kOK ,
	  "compute() failed with intPDSol given by index" );
  expect( recorded( rs->f_int , idx( BoxSolver::intPDSol ) , 3 ) ,
	  "intPDSol given by index without a Solver is lost" );
  }

 // by name, relaxed and not
 for( bool relaxed : { true , false } ) {
  Fixture g( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	     { BBF::eRHS , BBF::eLHS } );
  const char * file = relaxed ? "BBFCfg-PDSol.txt" : "LagBFCfg-Bad.txt";
  auto gc = dynamic_cast< ComputeConfig * >(
				      Configuration::deserialize( file ) );
  if( ! gc ) {
   expect( false , std::string( file ) + " is not a ComputeConfig" );
   return;
   }
  std::string what;
  try { g.bbf->set_ComputeConfig( gc ); }
  catch( const std::exception & e ) { what = e.what(); }
  delete gc;
  expect( what.empty() , std::string( file ) + " without a Solver threw: " +
	  what );
  auto rs = new RecordingBoxSolver();
  if( ! relaxed )
   rs->set_par( BoxSolver::intPDSol , 3 );
  g.inner->register_Solver( rs );
  g.set_x( { 1 , 1 } );
  bool thrown = false;
  try {
   const auto rc = g.bbf->compute();
   expect( rc == Solver::kOK , "compute() returns " + std::to_string( rc ) );
   }
  catch( const std::invalid_argument & ) {
   thrown = true;
   }
  expect( thrown != relaxed , relaxed ?
	  "an unknown name of a relaxed ComputeConfig makes compute() throw" :
	  "an unknown name of a ComputeConfig not relaxed is ignored" );
  if( relaxed )
   expect( recorded( rs->f_int , idx( BoxSolver::intPDSol ) , 3 ) ,
	   "intPDSol given by name without a Solver is lost" );
  }

 std::cout << "parameters before a new Solver: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// reads the log of any Solver [see Solver::set_log()]

struct LogOf : public Solver {
 static std::ostream * of( Solver * s ) {
  return( s->*( & LogOf::f_log ) );
  }
 };

/* The log given to set_inner_log() before the sub-Block has a Solver
 * reaches the Solver registered later at the first compute(), and a new one
 * chosen by intSolverIndex as well, while nullptr makes the Solver mum. */

static void test_inner_log( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );
 std::ostringstream log;
 f.bbf->set_inner_log( & log );
 expect( f.bbf->get_inner_log() == & log ,
	 "get_inner_log() is not the log given" );

 auto rs = new RecordingBoxSolver();
 rs->set_par( BoxSolver::intPDSol , 3 );
 f.inner->register_Solver( rs );
 expect( LogOf::of( rs ) == nullptr ,
	 "the log reaches the Solver before compute()" );
 f.set_x( { 1 , 1 } );
 expect( f.bbf->compute() == Solver::kOK , "compute() failed" );
 expect( LogOf::of( rs ) == & log ,
	 "the log given before the Solver does not reach it" );

 auto rs2 = new RecordingBoxSolver();
 rs2->set_par( BoxSolver::intPDSol , 3 );
 f.inner->register_Solver( rs2 );
 f.bbf->set_par( BBF::intSolverIndex , 1 );
 expect( f.bbf->compute() == Solver::kOK , "compute() failed" );
 expect( LogOf::of( rs2 ) == & log ,
	 "the log does not reach the Solver chosen by intSolverIndex" );

 f.bbf->set_inner_log( nullptr );
 expect( LogOf::of( rs2 ) == nullptr ,
	 "a nullptr log does not reach the Solver" );

 std::cout << "log of the Solver of the sub-Block: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* set_inner_block() given the sub-Block the BendersBFunction already has,
 * with destroy_previous_block == true, does not delete it: it used to
 * delete it and take it in again, and the Fixture deleted it a second time.
 * The value is still the one computed before. */

static void test_same_inner_block( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );
 f.attach_BoxSolver();
 f.set_x( { 1 , 1 } );
 expect( f.bbf->compute() == Solver::kOK , "compute() failed" );
 const double v = f.bbf->get_value();

 f.bbf->set_inner_block( f.inner , true );
 expect( ( f.bbf->get_inner_block() == f.inner ) &&
	 ( f.bbf->get_number_nested_Blocks() == 1 ) &&
	 ( f.inner->get_f_Block() == f.bbf ) , "set_inner_block( inner , "
	 "true ) with the same sub-Block does not keep it" );
 expect( ( f.bbf->compute() == Solver::kOK ) &&
	 equal( f.bbf->get_value() , v ) , "set_inner_block( inner , true ) "
	 "with the same sub-Block changes the value" );

 std::cout << "same sub-Block set again: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* set_inner_block( nullptr , false ) detaches the sub-Block, which is given
 * back with no father, and leaves the BendersBFunction with none; another
 * sub-Block given with false detaches the old one in the same way. */

static void test_detach_inner_block( void )
{
 for( bool other : { false , true } ) {
  Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	     { BBF::eRHS , BBF::eLHS } );
  std::vector< RowConstraint * > c;
  auto in2 = other ? make_inner( eBoxLinear , c ) : nullptr;
  const std::string what = std::string( "set_inner_block( " ) +
			   ( other ? "another" : "nullptr" ) + " , false )";

  f.bbf->set_inner_block( in2 , false );
  expect( f.bbf->get_inner_block() == in2 , what + " does not set the "
	  "sub-Block" );
  expect( f.bbf->get_number_nested_Blocks() == ( other ? 1 : 0 ) ,
	  what + " leaves " +
	  std::to_string( f.bbf->get_number_nested_Blocks() ) +
	  " sub-Block" );
  expect( ! f.inner->get_f_Block() , what + " leaves the father of the old "
	  "sub-Block" );
  if( other )
   expect( in2->get_f_Block() == f.bbf , what + " is not the father of the "
	   "new sub-Block" );

  // the old sub-Block is deleted here, the new one by the Fixture
  f.inner->unregister_Solvers( true );
  delete f.inner;
  f.inner = other ? in2 : new AbstractBlock();
  if( ! other )
   f.bbf->set_inner_block( f.inner , false );
  }

 std::cout << "detach the sub-Block: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A changed constant of the Objective of the sub-Block moves the diagonal
 * linearizations of the global pool by it, keeping them, and is issued
 * with that exact shift; one that can only increase (as a cost that grows)
 * or go both ways empties the pool with the NaN shift, the +INF one being
 * switched off for now. */

static void test_objective_mods( void )
{
 Fixture f( { { 1 , 2 } , { 0 , -1 } } , { 1 , 0.5 } , { 0 , 1 } ,
	    { BBF::eRHS , BBF::eLHS } );
 f.attach_BoxSolver();
 f.bbf->set_par( BBF::intGPMaxSz , 4 );
 f.set_x( { 1 , 1 } );
 assert( f.bbf->compute() == Solver::kOK );
 assert( f.bbf->has_linearization( true ) );
 const double alpha = f.bbf->get_linearization_constant();
 f.bbf->store_linearization( 0 );
 f.fake->get_Modification_list().clear();

 auto obj = static_cast< FRealObjective * >( f.inner->get_objective() );
 auto lf = static_cast< LinearFunction * >( obj->get_function() );

 // one that can only increase still gives the NaN shift and empties the
 // pool, the +INF one being switched off [see c_INF_shift_keeps_pool in
 // BendersBFunction.cpp]
 obj->add_Modification( std::make_shared< FunctionMod >(
					 lf , FunctionMod::INFshift ) );
 {
  auto & mods = f.fake->get_Modification_list();
  auto mod = mods.size() == 1 ?
   std::dynamic_pointer_cast< FunctionMod >( mods.front() ) : nullptr;
  expect( mod && std::isnan( mod->shift() ) ,
	  "an Objective that can only increase did not issue the NaN shift" );
  mods.clear();
  }
 expect( ! f.bbf->is_linearization_there( 0 ) ,
	 "an Objective that can only increase kept the global pool" );
 (void) alpha;

 // the constant of the Objective: the value, and the pool, move by it
 assert( f.bbf->compute() == Solver::kOK );
 assert( f.bbf->has_linearization( true ) );
 f.bbf->store_linearization( 1 );
 const double alpha1 = f.bbf->get_linearization_constant( 1 );
 f.fake->get_Modification_list().clear();
 lf->set_constant_term( 1 );
 {
  auto & mods = f.fake->get_Modification_list();
  bool shifted = false;
  for( const auto & m : mods )
   if( auto mod = std::dynamic_pointer_cast< C05FunctionMod >( m ) )
    if( ( mod->type() == C05FunctionMod::AlphaChanged ) &&
	equal( mod->shift() , 1 ) )
     shifted = true;
  expect( shifted ,
	  "a changed constant of the Objective did not issue its shift" );
  mods.clear();
  }

 expect( f.bbf->is_linearization_there( 1 ) &&
	 equal( f.bbf->get_linearization_constant( 1 ) , alpha1 + 1 ) ,
	 "the pool did not move with the constant of the Objective" );
 assert( f.bbf->compute( false ) == Solver::kOK );
 assert( f.bbf->has_linearization( true ) );
 expect( equal( f.bbf->get_linearization_constant() , alpha1 + 1 ) ,
	 "the linearization after the new constant is not the one moved" );

 // one that can go both ways empties the pool
 obj->add_Modification( std::make_shared< FunctionMod >( lf ) );
 f.fake->get_Modification_list().clear();
 expect( ! f.bbf->is_linearization_there( 1 ) ,
	 "an Objective changed both ways kept the global pool" );

 std::cout << "Modification of the Objective of the sub-Block: done"
	   << std::endl;
 }
/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 test_rows_bookkeeping();
 test_rows_with_no_variable();
 test_small_entries_of_A();
 test_sides_of_other_rows();
 test_concerned();
 test_sides_and_value( eBoxLinear );
 test_sides_and_value( eBoxQuad );
 test_dual_solution_fetched_once();
 test_value_estimate_forwarded();
 test_pool_row_after_evaluation();
 test_BendersBlock_round_trip();
 test_sparse_round_trip();
 test_cone_refused();
 test_pool_sizes_refused();
 test_compute_false_resolves();
 test_unwritten_duals();
 test_parameters_before_Solver();
 test_parameters_new_Solver();
 test_inner_log();
 test_same_inner_block();
 test_detach_inner_block();
 test_objective_mods();

 while( ! given.empty() )
  given.pop_back();

 if( n_failures ) {
  std::cout << "BendersBFunction_unit_test: " << n_failures
	    << " check(s) failed"
	    << std::endl;
  return( 1 );
  }

 std::cout << "All tests passed!!" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File tests_BendersBFunction.cpp -----------------*/
/*--------------------------------------------------------------------------*/
