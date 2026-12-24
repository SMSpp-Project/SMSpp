/** @file
 * Unit tests for Block and AbstractBlock.
 *
 * \author Niccolo' Iardella \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Niccolo' Iardella, Donato Meoli
 */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "AbstractBlock.h"
#include "FRowConstraint.h"
#include "ColVariable.h"
#include "ColVariableSolution.h"

#include "BlockInspection.h"
#include "BoxSolver.h"
#include "ConeConstraint.h"
#include "FakeSolver.h"
#include "FRealObjective.h"
#include "DQuadFunction.h"
#include "QuadFunction.h"
#include "LinearFunction.h"
#include "OneVarConstraint.h"
#include "RowConstraintSolution.h"

#include <netcdf>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <list>
#include <memory>
#include <new>
#include <semaphore>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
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

void TearDown( AbstractBlock * block )
{
 block->reset_static_constraints();
 assert( block->get_static_constraint_groups().empty() );

 block->reset_static_variables();
 assert( block->get_static_variable_groups().empty() );

 block->reset_dynamic_constraints();
 assert( block->get_dynamic_constraint_groups().empty() );

 block->reset_dynamic_variables();
 assert( block->get_dynamic_variable_groups().empty() );

 delete block;
}

/*--------------------------------------------------------------------------*/

void runAllTests()
{
 // test Sets_UpperBound
 double ub = 1.0;
 AbstractBlock * block = new AbstractBlock(); // SetUp
 assert( block->get_valid_upper_bound() == Inf< double >() );
 block->set_valid_upper_bound( ub , true );
 assert( block->get_valid_upper_bound( true ) == ub );
 TearDown( block ); // TearDown

 // test Sets_LowerBound
 double lb = -1.0;
 block = new AbstractBlock(); // SetUp
 assert( block->get_valid_lower_bound() == -Inf< double >() );
 block->set_valid_lower_bound( lb , true );
 assert( block->get_valid_lower_bound( true ) == lb );
 TearDown( block ); // TearDown

 // test Adds_StaticConstraints_One
 block = new AbstractBlock(); // SetUp
 auto c = kept( new FRowConstraint() );
 block->add_static_constraint( *c );
 assert( block->get_static_constraint< FRowConstraint >( 0 ) == c );
 assert(
  block->get_static_constraint< FRowConstraint >( 0 )->get_Block() == block );
 TearDown( block ); // TearDown

 // test Adds_StaticConstraints_Vector: the group is the vector, and each of
 // its elements knows the Block and where it sits in the group
 block = new AbstractBlock(); // SetUp
 auto v_c = kept( new std::vector< FRowConstraint >( 5 ) );
 block->add_static_constraint( *v_c , "v_c" );
 assert( block->get_static_constraint_v< FRowConstraint >( 0 ) == v_c );
 assert( block->get_number_static_constraints() == 1 );
 assert( block->get_static_constraint_groups()[ 0 ]->get_num_elements() == 5 );
 assert( block->get_static_constraint_groups()[ 0 ]->get_rank() == 1 );
 for( Block::Index i = 0 ; i < v_c->size() ; ++i ) {
  assert( ( *v_c )[ i ].get_Block() == block );
  assert( inspection::get_element< FRowConstraint >( block , true , 0 , i )
	  == & ( *v_c )[ i ] );
  assert( std::get< 2 >( inspection::get_element_index( & ( *v_c )[ i ] ) )
	  == i );
  }
 Constraint::clear( *v_c );
 TearDown( block ); // TearDown

 // test Adds_StaticConstraints_MultiArray
 block = new AbstractBlock(); // SetUp
 auto m_c = kept( new boost::multi_array< FRowConstraint , 2 > );
 m_c->resize( boost::extents[ 2 ][ 2 ] );
 block->add_static_constraint( *m_c );
 assert( ( block->get_static_constraint< FRowConstraint , 2 >( 0 ) ) == m_c );
 for( auto i = m_c->data() ; i < ( m_c->data() + m_c->num_elements() ) ; ++i )
  assert( i->get_Block() == block );
 Constraint::clear( *m_c );
 TearDown( block ); // TearDown

 // test Adds_StaticVariables_One
 block = new AbstractBlock(); // SetUp
 auto v = kept( new ColVariable() );
 block->add_static_variable( *v );
 assert( block->get_static_variable< ColVariable >( 0 ) == v );
 assert( block->get_static_variable< ColVariable >( 0 )->get_Block() ==
	 block );
 TearDown( block ); // TearDown

 // test Adds_StaticVariables_Vector
 block = new AbstractBlock(); // SetUp
 auto v_v = kept( new std::vector< ColVariable >( 5 ) );
 block->add_static_variable( *v_v );
 assert( block->get_static_variable_v< ColVariable >( 0 ) == v_v );
 for( const auto & i : *v_v )
  assert( i.get_Block() == block );
 assert( ColVariable::is_feasible( *v_v ) );
 TearDown( block ); // TearDown

 // test Adds_StaticVariables_MultiArray
 block = new AbstractBlock(); // SetUp
 auto m_v = kept( new boost::multi_array< ColVariable , 2 > );
 m_v->resize( boost::extents[ 2 ][ 2 ] );
 block->add_static_variable( *m_v );
 assert( ( block->get_static_variable< ColVariable , 2 >( 0 ) ) == m_v );
 for( auto i = m_v->data() ; i < ( m_v->data() + m_v->num_elements() ) ; ++i )
  assert( i->get_Block() == block );
 assert( ColVariable::is_feasible( *m_v ) );
 TearDown( block ); // TearDown

 // test Adds_DynamicConstraints_List
 block = new AbstractBlock(); // SetUp
 auto l_c = kept( new std::list< FRowConstraint >( 5 ) );
 block->add_dynamic_constraint( *l_c );
 assert( block->get_dynamic_constraint< FRowConstraint >( 0 ) == l_c );
 for( const auto & i : *l_c )
  assert( i.get_Block() == block );
 Constraint::clear( *l_c );
 TearDown( block ); // TearDown

 // test Adds_DynamicConstraints_Vector
 block = new AbstractBlock(); // SetUp
 auto v_l_c = kept( new std::vector< std::list< FRowConstraint > >( 5 ) );
 for( auto & i : *v_l_c )
  i.resize( 3 );
 block->add_dynamic_constraint( *v_l_c );
 assert( block->get_dynamic_constraint_v< FRowConstraint >( 0 ) == v_l_c );
 for( auto & i : *v_l_c )
  for( auto & j : i )
   assert( j.get_Block() == block );
 Constraint::clear( *v_l_c );
 TearDown( block ); // TearDown

 // test Adds_DynamicConstraints_MultiArray
 block = new AbstractBlock(); // SetUp
 auto m_l_c =
  kept( new boost::multi_array< std::list< FRowConstraint > , 2 > );
 m_l_c->resize( boost::extents[ 2 ][ 2 ] );
 for( auto i = m_l_c->data() ;
      i < ( m_l_c->data() + m_l_c->num_elements() ) ; ++i )
  i->resize( 3 );
 block->add_dynamic_constraint( *m_l_c );
 assert(
  ( block->get_dynamic_constraint< FRowConstraint , 2 >( 0 ) ) == m_l_c );
 for( auto i = m_l_c->data() ;
      i < ( m_l_c->data() + m_l_c->num_elements() ) ; ++i )
  for( auto & j : *i )
   assert( j.get_Block() == block );
 Constraint::clear( *m_l_c );
 TearDown( block ); // TearDown

 // test Adds_DynamicVariables_List
 block = new AbstractBlock(); // SetUp
 auto l_v = kept( new std::list< ColVariable >( 5 ) );
 block->add_dynamic_variable( *l_v );
 assert( block->get_dynamic_variable< ColVariable >( 0 ) == l_v );
 for( const auto & i : *l_v )
  assert( i.get_Block() == block );
 assert( ColVariable::is_feasible( *l_v ) );
 TearDown( block ); // TearDown

 // test Adds_DynamicVariables_Vector
 block = new AbstractBlock(); // SetUp
 auto v_l_v = kept( new std::vector< std::list< ColVariable > >( 5 ) );
 for( auto & i : *v_l_v )
  i.resize( 3 );
 block->add_dynamic_variable( *v_l_v );
 assert( block->get_dynamic_variable_v< ColVariable >( 0 ) == v_l_v );
 for( auto & i : *v_l_v )
  for( auto & j : i )
   assert( j.get_Block() == block );
 assert( ColVariable::is_feasible( *v_l_v ) );
 TearDown( block ); // TearDown

 // test Adds_DynamicVariables_MultiArray
 block = new AbstractBlock(); // SetUp
 auto m_l_v = kept( new boost::multi_array< std::list< ColVariable > , 2 > );
 m_l_v->resize( boost::extents[ 2 ][ 2 ] );
 for( auto i = m_l_v->data() ;
      i < ( m_l_v->data() + m_l_v->num_elements() ) ; ++i )
  i->resize( 3 );
 block->add_dynamic_variable( *m_l_v );
 assert( ( block->get_dynamic_variable< ColVariable , 2 >( 0 ) ) == m_l_v );
 for( auto i = m_l_v->data() ;
      i < ( m_l_v->data() + m_l_v->num_elements() ) ; ++i )
  for( auto & j : *i )
   assert( j.get_Block() == block );
 assert( ColVariable::is_feasible( *m_l_v ) );
 TearDown( block ); // TearDown
}

/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* A Solution written to a netCDF group and read back from it holds what it
 * held: the values of the static Variable, group by group, and those of the
 * dynamic ones, group by group and cell by cell. */

static void test_solution_round_trip( void )
{
 AbstractBlock block;

 std::vector< ColVariable > v( 3 );
 for( int i = 0 ; i < 3 ; ++i )
  v[ i ].set_value( 1.0 + i );
 block.add_static_variable( v , "x" );

 auto cells = new std::vector< std::list< ColVariable > >( 2 );
 ( *cells )[ 0 ].resize( 2 );
 ( *cells )[ 1 ].resize( 1 );
 double k = 10;
 for( auto & cell : *cells )
  for( auto & element : cell )
   element.set_value( k++ );
 block.add_dynamic_variable( *cells , "y" );

 ColVariableSolution written;
 written.read( & block );

 const char * const name = "tests_AbstractBlock_solution.nc4";
 {
  netCDF::NcFile file( name , netCDF::NcFile::replace );
  auto g = file.addGroup( "Solution" );
  written.serialize( g );
 }

 ColVariableSolution read;
 {
  netCDF::NcFile file( name , netCDF::NcFile::read );
  read.deserialize( file.getGroup( "Solution" ) );
 }
 std::remove( name );

 assert( read.get_static_variable_values() ==
	 written.get_static_variable_values() );
 assert( read.get_dynamic_variable_values() ==
	 written.get_dynamic_variable_values() );

 // the shape survives too: one group of 3, and one of 2 cells of 2 and 1
 assert( read.get_static_variable_values().size() == 1 );
 assert( read.get_static_variable_values()[ 0 ].size() == 3 );
 assert( read.get_dynamic_variable_values().size() == 1 );
 assert( read.get_dynamic_variable_values()[ 0 ].size() == 2 );
 assert( read.get_dynamic_variable_values()[ 0 ][ 0 ].size() == 2 );
 assert( read.get_dynamic_variable_values()[ 0 ][ 1 ].size() == 1 );

 delete cells;
 }

/*--------------------------------------------------------------------------*/
/* A Block written as an LP file and read back from it is the same model: the
 * same rows, the same bounds, the same columns declared integer. What is not
 * the same is the way it is grouped, since an LP file has no notion of
 * groups and read_lp() builds one group of columns and one of rows. */

static void test_lp_round_trip( void )
{
 AbstractBlock block;

 auto cols = kept( new std::vector< ColVariable >( 3 ) );
 ( *cols )[ 0 ].set_type( ColVariable::kNatural );
 ( *cols )[ 1 ].is_positive( true , eNoMod );
 block.add_static_variable( *cols , "x" );

 auto rows = kept( new std::vector< FRowConstraint >( 2 ) );
 {
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 0 ] , 1.0 } );
  p.push_back( { & ( *cols )[ 1 ] , 2.0 } );
  ( *rows )[ 0 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 0 ].set_lhs( 1 );   // both sides finite: the LP file says it
  ( *rows )[ 0 ].set_rhs( 4 );   // in two rows, since it has no two-sided one
 }
 {
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 2 ] , -3.0 } );
  ( *rows )[ 1 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 1 ].set_lhs( - Inf< double >() );
  ( *rows )[ 1 ].set_rhs( 7 );
 }
 block.add_static_constraint( *rows , "r" );

 LinearFunction::v_coeff_pair o;
 o.push_back( { & ( *cols )[ 0 ] , 5.0 } );
 o.push_back( { & ( *cols )[ 2 ] , -1.0 } );
 auto obj = kept( new FRealObjective( & block ,
				      new LinearFunction( std::move( o ) ) ) );
 obj->set_sense( Objective::eMin , eNoMod );
 block.set_objective( obj , eNoMod );

 std::ostringstream written;
 block.write_lp( written );

 // the file says what the model is: the three columns are named after the
 // group they sit in, the row with both sides is there twice, and the one
 // integer column is in the Generals section
 const auto lp = written.str();
 assert( lp.find( "Minimize" ) != std::string::npos );
 assert( lp.find( "x_0" ) != std::string::npos );
 assert( lp.find( "r_0_up" ) != std::string::npos );
 assert( lp.find( "r_0_lo" ) != std::string::npos );
 assert( lp.find( "Generals" ) != std::string::npos );
 assert( lp.find( "End" ) != std::string::npos );

 // and what is written is read back into the same model
 const char * const name = "tests_AbstractBlock_model.nc4";
 block.Block::serialize( name , eBlockFile );

 auto read = dynamic_cast< AbstractBlock * >( Block::deserialize( name ) );
 std::remove( name );
 assert( read );

 std::ostringstream again;
 read->write_lp( again );
 delete read;

 // the LP of the copy has the same rows and the same bounds; the names of
 // the groups are those read_lp() gives, so the two files are not compared
 // character by character
 const auto lp2 = again.str();
 assert( lp2.find( "Minimize" ) != std::string::npos );
 assert( lp2.find( "Generals" ) != std::string::npos );
 assert( std::count( lp2.begin() , lp2.end() , '\n' ) ==
	 std::count( lp.begin() , lp.end() , '\n' ) );
 }

/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* The same model written as an MPS file and read back from it. The format
 * says a two-sided row once, with its second side in RANGES, so the file has
 * one row per Constraint and not two as the LP one has. */

static void test_mps_round_trip( void )
{
 AbstractBlock block;

 auto cols = kept( new std::vector< ColVariable >( 3 ) );
 ( *cols )[ 0 ].set_type( ColVariable::kNatural );
 ( *cols )[ 1 ].is_positive( true , eNoMod );
 block.add_static_variable( *cols , "x" );

 auto rows = kept( new std::vector< FRowConstraint >( 2 ) );
 {
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 0 ] , 1.0 } );
  p.push_back( { & ( *cols )[ 1 ] , 2.0 } );
  ( *rows )[ 0 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 0 ].set_lhs( 1 );       // both sides finite: RANGES says the
  ( *rows )[ 0 ].set_rhs( 4 );       // second one
 }
 {
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 2 ] , -3.0 } );
  ( *rows )[ 1 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 1 ].set_lhs( - Inf< double >() );
  ( *rows )[ 1 ].set_rhs( 7 );
 }
 block.add_static_constraint( *rows , "r" );

 LinearFunction::v_coeff_pair o;
 o.push_back( { & ( *cols )[ 0 ] , 5.0 } );
 o.push_back( { & ( *cols )[ 2 ] , -1.0 } );
 auto obj = kept( new FRealObjective( & block ,
				      new LinearFunction( std::move( o ) ) ) );
 obj->set_sense( Objective::eMin , eNoMod );
 block.set_objective( obj , eNoMod );

 std::ostringstream written;
 block.write_mps( written );

 const auto mps = written.str();
 assert( mps.find( "OBJSENSE" ) != std::string::npos );
 assert( mps.find( " L  r_0" ) != std::string::npos );
 assert( mps.find( "RANGES" ) != std::string::npos );
 assert( mps.find( "'INTORG'" ) != std::string::npos );
 assert( mps.find( "ENDATA" ) != std::string::npos );

 // read back: the same rows, the same bounds, the same integer column
 AbstractBlock again;
 std::istringstream in( mps );
 again.load( in , 'M' );

 const auto & gv = again.get_static_variable_groups();
 const auto & gc = again.get_static_constraint_groups();
 assert( gv.size() == 1 );
 assert( gc.size() == 2 );          // the rows, and the box of the columns
 assert( gv[ 0 ]->get_num_elements() == 3 );
 assert( gc[ 0 ]->get_num_elements() == 2 );  // one row each, not two

 // and what it says is what was written
 std::vector< double > lhs , rhs;
 gc[ 0 ]->for_each_as< FRowConstraint >(
  [ & lhs , & rhs ]( FRowConstraint & c ) {
   lhs.push_back( c.get_lhs() ); rhs.push_back( c.get_rhs() ); } );
 assert( lhs.size() == 2 );
 assert( lhs[ 0 ] == 1 );
 assert( rhs[ 0 ] == 4 );
 assert( lhs[ 1 ] <= - Inf< double >() );
 assert( rhs[ 1 ] == 7 );

 bool first = true;
 gv[ 0 ]->for_each_as< ColVariable >(
  [ & first ]( ColVariable & v ) {
   if( first ) { assert( v.is_integer() ); first = false; } } );

 /* Writing the copy does NOT give the first file back: an MPS file has no
  * notion of groups, so the copy has the one group of columns and the one of
  * rows read_mps() builds, and its elements are named after those. What does
  * hold is that from there on the file is a fixed point, which is what says
  * that nothing is lost or added at each trip. */

 std::ostringstream twice;
 again.write_mps( twice );
 assert( twice.str() != mps );

 AbstractBlock third;
 std::istringstream in2( twice.str() );
 third.load( in2 , 'M' );

 std::ostringstream thrice;
 third.write_mps( thrice );
 assert( thrice.str() == twice.str() );
 }


/*--------------------------------------------------------------------------*/
/* The constant terms in an MPS file: that of the Objective is minus the
 * right-hand side of the objective row, as the solvers write it, and that of
 * a row is moved to its sides. Written and read back, the Objective keeps
 * its constant and the rows are the same rows with no constant; an MPS file
 * written elsewhere with a right-hand side on the objective row is read. */

static void test_mps_constants( void )
{
 AbstractBlock block;
 auto cols = kept( new std::vector< ColVariable >( 3 ) );
 block.add_static_variable( *cols , "x" );

 auto rows = kept( new std::vector< FRowConstraint >( 2 ) );
 {
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 0 ] , 1.0 } );
  p.push_back( { & ( *cols )[ 1 ] , 1.0 } );
  ( *rows )[ 0 ].set_function( new LinearFunction( std::move( p ) , 2 ) );
  ( *rows )[ 0 ].set_lhs( 1 );       // 1 <= x0 + x1 + 2 <= 5
  ( *rows )[ 0 ].set_rhs( 5 );
 }
 {
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 2 ] , 1.0 } );
  ( *rows )[ 1 ].set_function( new LinearFunction( std::move( p ) , -0.5 ) );
  ( *rows )[ 1 ].set_both( 1 );      // x2 - 0.5 = 1
 }
 block.add_static_constraint( *rows , "r" );

 LinearFunction::v_coeff_pair o;
 o.push_back( { & ( *cols )[ 0 ] , 1.0 } );
 block.set_objective( kept( new FRealObjective( & block ,
			    new LinearFunction( std::move( o ) , 2.5 ) ) ) ,
		      eNoMod );

 std::ostringstream written;
 block.write_mps( written );
 const auto mps = written.str();
 assert( mps.find( "RHS  obj  -2.5" ) != std::string::npos );

 AbstractBlock again;
 std::istringstream in( mps );
 again.load( in , 'M' );

 auto of = static_cast< const LinearFunction * >(
	     static_cast< const FRealObjective * >( again.get_objective() )
	     ->get_function() );
 assert( of->get_constant_term() == 2.5 );

 std::vector< double > lhs , rhs , cnst;
 again.get_static_constraint_groups()[ 0 ]->for_each_as< FRowConstraint >(
  [ & ]( FRowConstraint & c ) {
   lhs.push_back( c.get_lhs() );
   rhs.push_back( c.get_rhs() );
   cnst.push_back( static_cast< const LinearFunction * >(
				 c.get_function() )->get_constant_term() );
   } );
 assert( ( lhs.size() == 2 ) && ( cnst[ 0 ] == 0 ) && ( cnst[ 1 ] == 0 ) );
 assert( ( lhs[ 0 ] == -1 ) && ( rhs[ 0 ] == 3 ) );
 assert( ( lhs[ 1 ] == 1.5 ) && ( rhs[ 1 ] == 1.5 ) );

 // a file written elsewhere, with its own names and the right-hand side
 // of the objective row next to that of a row on the same line
 const std::string other =
  "NAME          other\n"
  "ROWS\n"
  " N  COST\n"
  " L  c1\n"
  "COLUMNS\n"
  "    y  COST  1  c1  1\n"
  "RHS\n"
  "    B  c1  4  COST  -3\n"
  "ENDATA\n";
 AbstractBlock third;
 std::istringstream in2( other );
 third.load( in2 , 'M' );
 auto of3 = static_cast< const LinearFunction * >(
	     static_cast< const FRealObjective * >( third.get_objective() )
	     ->get_function() );
 assert( of3->get_constant_term() == 3 );
 third.get_static_constraint_groups()[ 0 ]->for_each_as< FRowConstraint >(
  []( FRowConstraint & c ) { assert( c.get_rhs() == 4 ); } );

 std::cout << "constant terms in an MPS file: OK" << std::endl;
 }
/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* The rows a dual ray names. What a Solver does when it proves a model
 * unfeasible is writing the ray into the Block, one multiplier per
 * Constraint, so the ray is put there by hand here and what is checked is
 * that the printer names the rows that carry one and leaves the others
 * alone. The model is x >= 2 and x <= 1, which cannot both hold. */

static void test_is( void )
{
 AbstractBlock block;

 auto cols = kept( new std::vector< ColVariable >( 2 ) );
 block.add_static_variable( *cols , "x" );

 auto rows = kept( new std::vector< FRowConstraint >( 3 ) );
 for( int i = 0 ; i < 3 ; ++i ) {
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ i == 2 ? 1 : 0 ] , 1.0 } );
  ( *rows )[ i ].set_function( new LinearFunction( std::move( p ) ) );
 }
 ( *rows )[ 0 ].set_lhs( 2 );                    // x_0 >= 2
 ( *rows )[ 0 ].set_rhs( Inf< double >() );
 ( *rows )[ 1 ].set_lhs( - Inf< double >() );    // x_0 <= 1
 ( *rows )[ 1 ].set_rhs( 1 );
 ( *rows )[ 2 ].set_lhs( - Inf< double >() );    // and one that has nothing
 ( *rows )[ 2 ].set_rhs( 9 );                    // to do with it
 block.add_static_constraint( *rows , "r" );

 // with no ray in the Block the printer says so rather than naming rows
 {
  std::ostringstream none;
  block.write_is( none );
  assert( none.str().find( "no multiplier" ) != std::string::npos );
 }

 // the ray a Solver would have written: the two rows that fight, and not
 // the third one
 ( *rows )[ 0 ].set_dual( 1 );
 ( *rows )[ 1 ].set_dual( -1 );
 ( *rows )[ 2 ].set_dual( 0 );

 std::ostringstream is;
 block.write_is( is );
 const auto said = is.str();

 assert( said.find( "r_2" ) == std::string::npos );
 assert( said.find( "no multiplier" ) == std::string::npos );

 // the line is read by somebody, so it is the whole line that is checked:
 // the multiplier, the name, and the row with its side where it belongs
 assert( said.find( " 1 * ( r_0: 2 <= x_0 )" ) != std::string::npos );
 assert( said.find( " -1 * ( r_1: x_0 <= 1 )" ) != std::string::npos );

 // eps leaves out what is smaller than it
 ( *rows )[ 1 ].set_dual( 1e-12 );
 std::ostringstream cut;
 block.write_is( cut , 1e-9 );
 assert( cut.str().find( "r_0" ) != std::string::npos );
 assert( cut.str().find( "r_1" ) == std::string::npos );
 }

/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* What the two writers do with what is degenerate: no Objective at all, a
 * row every coefficient of which is zero, a free column, a fixed one, a
 * column that is in no row and in no Objective, an equality row, a row whose
 * two sides are both infinite, a group with no name, a coefficient of 1 and
 * one of -1, a number that wants all of its digits, and a Block that is
 * maximizing. Each of these is a branch of the two writers that the plain
 * model does not go through. */

static void test_writers_edge_cases( void )
{
 AbstractBlock block;

 auto cols = kept( new std::vector< ColVariable >( 5 ) );
 // x_0 free, x_1 fixed, x_2 in nothing, x_3 and x_4 ordinary
 ( *cols )[ 0 ].is_positive( false , eNoMod );
 ( *cols )[ 0 ].is_negative( false , eNoMod );
 ( *cols )[ 1 ].set_value( 2.5 );
 ( *cols )[ 1 ].is_fixed( true , eNoMod );
 block.add_static_variable( *cols , "x" );

 // a group with no name: its elements are named after its index
 auto more = kept( new std::vector< ColVariable >( 1 ) );
 block.add_static_variable( *more );

 auto rows = kept( new std::vector< FRowConstraint >( 4 ) );
 {                                       // every coefficient zero
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 3 ] , 0.0 } );
  ( *rows )[ 0 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 0 ].set_lhs( - Inf< double >() );
  ( *rows )[ 0 ].set_rhs( 1 );
 }
 {                                       // an equality, and a 1 and a -1
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 3 ] , 1.0 } );
  p.push_back( { & ( *cols )[ 4 ] , -1.0 } );
  ( *rows )[ 1 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 1 ].set_both( 3 );
 }
 {                                       // both sides infinite
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 4 ] , 2.0 } );
  ( *rows )[ 2 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 2 ].set_lhs( - Inf< double >() );
  ( *rows )[ 2 ].set_rhs( Inf< double >() );
 }
 {                                       // a number that wants its digits
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *more )[ 0 ] , 0.1 } );
  ( *rows )[ 3 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 3 ].set_lhs( 1.0 / 3.0 );
  ( *rows )[ 3 ].set_rhs( Inf< double >() );
 }
 block.add_static_constraint( *rows , "r" );

 // ---- with no Objective at all -------------------------------------------

 std::ostringstream noobj;
 block.write_lp( noobj );
 assert( noobj.str().find( "Minimize" ) != std::string::npos );
 assert( noobj.str().find( " obj: 0" ) != std::string::npos );

 // ---- the LP file --------------------------------------------------------

 LinearFunction::v_coeff_pair o;
 o.push_back( { & ( *cols )[ 3 ] , 1.0 } );
 auto obj = kept( new FRealObjective( & block ,
				      new LinearFunction( std::move( o ) ) ) );
 obj->set_sense( Objective::eMax , eNoMod );
 block.set_objective( obj , eNoMod );

 std::ostringstream lps;
 block.write_lp( lps );
 const auto lp = lps.str();

 assert( lp.find( "Maximize" ) != std::string::npos );
 // a row with no coefficient left is still a row, and says 0
 assert( lp.find( " r_0_up: 0 <= 1" ) != std::string::npos );
 // an equality is one row, and a coefficient of 1 or -1 is not written
 assert( lp.find( " r_1: x_3 - x_4 = 3" ) != std::string::npos );
 // the free column says so, the fixed one is a point, and the group with
 // no name is named after its index
 assert( lp.find( " x_0 free" ) != std::string::npos );
 assert( lp.find( " v1_0" ) != std::string::npos );
 // the number is there whole
 assert( lp.find( "0.3333333333333333" ) != std::string::npos );
 assert( lp.find( "0.1 v1_0" ) != std::string::npos );

 // ---- the MPS file -------------------------------------------------------

 std::ostringstream mpss;
 block.write_mps( mpss );
 const auto mps = mpss.str();

 assert( mps.find( "OBJSENSE" ) != std::string::npos );
 assert( mps.find( "    MAX" ) != std::string::npos );
 assert( mps.find( " E  r_1" ) != std::string::npos );
 // the row with both sides infinite is not in the file at all
 assert( mps.find( "r_2" ) == std::string::npos );
 // the column that is in no row is, with a zero cost
 assert( mps.find( "    x_2  obj  0" ) != std::string::npos );
 // the fixed column is a point and the free one is free
 assert( mps.find( " FX BND  x_1  2.5" ) != std::string::npos );
 assert( mps.find( " FR BND  x_0" ) != std::string::npos );
 // no INTORG marker, nothing here being integer
 assert( mps.find( "INTORG" ) == std::string::npos );

 // and it still makes the trip: reading it and writing it again is a fixed
 // point, which is what says that none of these was lost on the way
 AbstractBlock again;
 std::istringstream in( mps );
 again.load( in , 'M' );

 std::ostringstream twice , thrice;
 again.write_mps( twice );

 /* The copy has no named group at all, and its group of columns and its
  * group of rows both have index 0: the two markers have to differ, or the
  * file would call a row and a column by the same name and no reader could
  * tell which of them a name means. */

 assert( twice.str().find( " E  c0_1" ) != std::string::npos );
 assert( twice.str().find( "    v0_1  obj" ) != std::string::npos );

 AbstractBlock third;
 std::istringstream in2( twice.str() );
 third.load( in2 , 'M' );
 third.write_mps( thrice );
 assert( thrice.str() == twice.str() );

 // ---- a Function that is not linear is refused, not written wrong --------

 auto quad = kept( new std::vector< FRowConstraint >( 1 ) );
 {
  DQuadFunction::v_coeff_triple t;
  t.push_back( { & ( *cols )[ 3 ] , 1.0 , 1.0 } );
  ( *quad )[ 0 ].set_function( new DQuadFunction( std::move( t ) ) );
  ( *quad )[ 0 ].set_rhs( 1 );
 }
 block.add_static_constraint( *quad , "q" );

 bool refused = false;
 try { std::ostringstream no; block.write_lp( no ); }
 catch( const std::invalid_argument & ) { refused = true; }
 assert( refused );

 refused = false;
 try { std::ostringstream no; block.write_mps( no ); }
 catch( const std::invalid_argument & ) { refused = true; }
 assert( refused );
 }

/*--------------------------------------------------------------------------*/
/* What write_is() does at its own edges: a multiplier exactly equal to eps,
 * which the comparison leaves out; an equality row, which is written with
 * its one side; a row that is not linear, which has no place in a
 * certificate written this way; and a ray that names nothing at all. */

static void test_is_edge_cases( void )
{
 AbstractBlock block;

 auto cols = kept( new std::vector< ColVariable >( 2 ) );
 block.add_static_variable( *cols , "y" );

 auto rows = kept( new std::vector< FRowConstraint >( 2 ) );
 {
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 0 ] , 1.0 } );
  ( *rows )[ 0 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 0 ].set_both( 4 );              // an equality
  ( *rows )[ 0 ].set_dual( 1e-9 );
 }
 {
  LinearFunction::v_coeff_pair p;
  p.push_back( { & ( *cols )[ 1 ] , 1.0 } );
  ( *rows )[ 1 ].set_function( new LinearFunction( std::move( p ) ) );
  ( *rows )[ 1 ].set_lhs( - Inf< double >() );
  ( *rows )[ 1 ].set_rhs( 2 );
  ( *rows )[ 1 ].set_dual( -1 );
 }
 block.add_static_constraint( *rows , "e" );

 // a multiplier exactly equal to eps is left out: the comparison is <=, so
 // the row on the threshold does not enter the certificate
 std::ostringstream at;
 block.write_is( at , 1e-9 );
 assert( at.str().find( "e_0" ) == std::string::npos );
 assert( at.str().find( "e_1" ) != std::string::npos );

 // just below eps it does enter, and an equality is written with its side
 std::ostringstream under;
 block.write_is( under , 1e-10 );
 assert( under.str().find( " 1e-09 * ( e_0: y_0 = 4 )" ) !=
	 std::string::npos );

 // a row that is not linear carries no multiplier into the certificate
 auto quad = kept( new std::vector< FRowConstraint >( 1 ) );
 {
  DQuadFunction::v_coeff_triple t;
  t.push_back( { & ( *cols )[ 0 ] , 1.0 , 1.0 } );
  ( *quad )[ 0 ].set_function( new DQuadFunction( std::move( t ) ) );
  ( *quad )[ 0 ].set_rhs( 1 );
  ( *quad )[ 0 ].set_dual( 7 );
 }
 block.add_static_constraint( *quad , "q" );

 std::ostringstream withq;
 block.write_is( withq );
 assert( withq.str().find( "q_0" ) == std::string::npos );
 assert( withq.str().find( "e_1" ) != std::string::npos );

 // a ray that names nothing says so rather than writing an empty answer
 ( *rows )[ 0 ].set_dual( 0 );
 ( *rows )[ 1 ].set_dual( 0 );
 std::ostringstream none;
 block.write_is( none );
 assert( none.str().find( "no multiplier" ) != std::string::npos );
 }

/*--------------------------------------------------------------------------*/
/*------------------ SERIALIZATION, Objective AND mirror() -----------------*/
/*--------------------------------------------------------------------------*/

/// writes the Block into a netCDF file and reads it back, nullptr if it fails

static Block * through_a_file( const Block & block )
{
 const char * const name = "tests_AbstractBlock_round_trip.nc4";
 block.Block::serialize( name , eBlockFile );
 auto read = Block::deserialize( name );
 std::remove( name );
 return( read );
 }

/*--------------------------------------------------------------------------*/
/// a LinearFunction with coefficient 1 for each of the given Variable

static LinearFunction * sum_of( const std::vector< ColVariable * > & vars )
{
 LinearFunction::v_coeff_pair p;
 for( auto var : vars )
  p.push_back( { var , 1.0 } );
 return( new LinearFunction( std::move( p ) ) );
 }

/*--------------------------------------------------------------------------*/

/* An empty Block goes through a netCDF file and comes back as an empty
 * AbstractBlock: no group, no Objective, no nested Block. */

static void test_serialize_empty( void )
{
 AbstractBlock block;

 auto read = through_a_file( block );
 assert( read );
 assert( dynamic_cast< AbstractBlock * >( read ) );
 assert( read->get_static_variable_groups().empty() );
 assert( read->get_dynamic_variable_groups().empty() );
 assert( read->get_static_constraint_groups().empty() );
 assert( read->get_dynamic_constraint_groups().empty() );
 assert( ! read->get_objective() );
 assert( read->get_nested_Blocks().empty() );

 delete read;
 std::cout << "serialize an empty Block: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The dynamic groups travel as the model they are part of [see
 * AbstractBlock::serialize()]: what comes back has the same columns and the
 * same rows, in the static groups read_lp() builds. */

static void test_serialize_dynamic_groups( void )
{
 AbstractBlock block;

 auto cols = kept( new std::list< ColVariable >( 3 ) );
 block.add_dynamic_variable( *cols , "y" );
 std::vector< ColVariable * > y;
 for( auto & col : *cols )
  y.push_back( & col );

 auto rows = kept( new std::list< FRowConstraint >( 2 ) );
 double rhs = 5;
 for( auto & row : *rows ) {
  row.set_function( sum_of( { y[ 0 ] , y[ 1 ] } ) );
  row.set_lhs( - Inf< double >() );
  row.set_rhs( rhs++ );
  }
 block.add_dynamic_constraint( *rows , "d" );

 block.set_objective( kept( new FRealObjective( & block , sum_of( y ) ) ) ,
		      eNoMod );

 auto read = through_a_file( block );
 assert( read );
 assert( read->get_dynamic_variable_groups().empty() );
 assert( read->get_dynamic_constraint_groups().empty() );

 const auto & sv = read->get_static_variable_groups();
 const auto & sc = read->get_static_constraint_groups();
 assert( sv.size() == 1 );
 assert( sv[ 0 ]->get_num_elements() == 3 );
 assert( sc.size() == 2 );                // the rows, and the box of columns
 assert( sc[ 0 ]->get_num_elements() == 2 );

 std::vector< double > got;
 sc[ 0 ]->for_each_as< FRowConstraint >( [ & got ]( FRowConstraint & c ) {
   assert( c.get_lhs() <= - Inf< double >() );
   got.push_back( c.get_rhs() ); } );
 assert( ( got == std::vector< double >( { 5 , 6 } ) ) );
 assert( read->get_objective() );

 delete read;
 std::cout << "serialize dynamic groups: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The bounds a :OneVarConstraint puts on a column travel as bounds of that
 * column; the Objective as it is. */

static void test_serialize_one_var_constraint( void )
{
 AbstractBlock block;

 auto cols = kept( new std::vector< ColVariable >( 2 ) );
 block.add_static_variable( *cols , "x" );
 auto box = kept( new std::vector< BoxConstraint >( 1 ) );
 ( *box )[ 0 ].set_variable( & ( *cols )[ 1 ] );
 ( *box )[ 0 ].set_lhs( 1 );
 ( *box )[ 0 ].set_rhs( 3 );
 block.add_static_constraint( *box , "b" );

 // both columns in the Objective, so that each of them is in the model
 // somewhere else than in the Bounds [see test_serialize_column_in_no_row()]
 block.set_objective( kept( new FRealObjective( & block ,
			sum_of( { & ( *cols )[ 0 ] , & ( *cols )[ 1 ] } ) ) ) ,
		      eNoMod );

 auto read = through_a_file( block );
 assert( read );

 // the bounds of the columns read back: x_0 is free, x_1 is in [ 1 , 3 ]
 std::vector< std::pair< double , double > > bounds;
 for( const auto & group : read->get_static_constraint_groups() )
  group->for_each_as< BoxConstraint >( [ & bounds ]( BoxConstraint & c ) {
    bounds.emplace_back( c.get_lhs() , c.get_rhs() ); } );
 assert( bounds.size() == 2 );
 assert( bounds[ 0 ].first <= - Inf< double >() );
 assert( bounds[ 0 ].second >= Inf< double >() );
 assert( ( bounds[ 1 ] == std::pair< double , double >( 1 , 3 ) ) );

 auto obj = dynamic_cast< FRealObjective * >( read->get_objective() );
 assert( obj );
 auto lf = dynamic_cast< LinearFunction * >( obj->get_function() );
 assert( lf && ( lf->get_num_active_var() == 2 ) );

 delete read;
 std::cout << "serialize a OneVarConstraint: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A column that is in no row and not in the Objective is still a column of
 * the model, and write_lp() writes it in the Bounds section: read_lp() has
 * to take it from there, or the Block cannot be read back at all. */

static void test_serialize_column_in_no_row( void )
{
 AbstractBlock block;

 auto cols = kept( new std::vector< ColVariable >( 2 ) );
 block.add_static_variable( *cols , "x" );
 block.set_objective( kept( new FRealObjective( & block ,
			    sum_of( { & ( *cols )[ 0 ] } ) ) ) ,
		      eNoMod );

 auto read = through_a_file( block );
 assert( read );
 const auto & sv = read->get_static_variable_groups();
 assert( sv.size() == 1 );
 assert( sv[ 0 ]->get_num_elements() == 2 );
 delete read;

 std::cout << "serialize a column in no row: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* An Objective that is not linear cannot be written as the LP file the
 * AbstractBlock is serialized into: it is refused, not written wrong. */

static void test_serialize_quadratic_objective( void )
{
 AbstractBlock block;

 auto cols = kept( new std::vector< ColVariable >( 1 ) );
 block.add_static_variable( *cols , "x" );
 DQuadFunction::v_coeff_triple t;
 t.push_back( { & ( *cols )[ 0 ] , 1.0 , 2.0 } );
 block.set_objective( kept( new FRealObjective( & block ,
			    new DQuadFunction( std::move( t ) ) ) ) ,
		      eNoMod );

 const char * const name = "tests_AbstractBlock_quadratic.nc4";
 bool refused = false;
 try {
  block.Block::serialize( name , eBlockFile );
  }
 catch( const std::invalid_argument & ) {
  refused = true;
  }
 std::remove( name );
 assert( refused );

 std::cout << "serialize a quadratic Objective: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The nested Block travel each in a group of its own, and come back nested
 * in the Block they were nested in, with their own model. */

static void test_serialize_nested( void )
{
 auto block = new AbstractBlock;
 auto x = kept( new std::vector< ColVariable >( 1 ) );
 block->add_static_variable( *x , "x" );
 block->set_objective( kept( new FRealObjective( block ,
			     sum_of( { & ( *x )[ 0 ] } ) ) ) ,
		       eNoMod );

 for( int k = 0 ; k < 2 ; ++k ) {
  auto inner = new AbstractBlock( block );
  auto z = kept( new std::vector< ColVariable >( 2 ) );
  inner->add_static_variable( *z , "z" );
  auto rows = kept( new std::vector< FRowConstraint >( 1 + k ) );
  for( auto & row : *rows ) {
   row.set_function( sum_of( { & ( *z )[ 0 ] , & ( *z )[ 1 ] } ) );
   row.set_lhs( - Inf< double >() );   // one side, hence one row of the LP
   row.set_rhs( 4 );
   }
  inner->add_static_constraint( *rows , "r" );
  inner->set_objective( kept( new FRealObjective( inner ,
			      sum_of( { & ( *z )[ 1 ] } ) ) ) ,
			eNoMod );
  block->add_nested_Block( inner );
  }

 auto read = through_a_file( *block );
 assert( read );
 const auto & nested = read->get_nested_Blocks();
 assert( nested.size() == 2 );
 for( int k = 0 ; k < 2 ; ++k ) {
  assert( nested[ k ] );
  assert( nested[ k ]->get_static_variable_groups().size() == 1 );
  assert( nested[ k ]->get_static_variable_groups()[ 0 ]->
	  get_num_elements() == 2 );
  assert( nested[ k ]->get_static_constraint_groups()[ 0 ]->
	  get_num_elements() == Block::Index( 1 + k ) );
  assert( nested[ k ]->get_f_Block() == read );
  }

 delete read;
 delete block;
 std::cout << "serialize nested Blocks: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The weight of the Objective [see Block::set_objective_weight()]: 1 when
 * it is not set; the product along the path from a Block up to an ancestor,
 * the latter excluded, for an ancestor that is the Block itself (1), its
 * father, the root and none (the root included); refused for a Block that
 * is not an ancestor; a weight that is negative or not finite is refused
 * and leaves the old one; so is any weight while a Solver that cannot
 * handle the change is attached to an ancestor, and not once it is
 * detached, while one attached to the Block itself does not see it. */

static void test_objective_weight( void )
{
 auto root = new AbstractBlock;
 auto mid = new AbstractBlock( root );
 auto leaf = new AbstractBlock( mid );
 root->add_nested_Block( mid );
 mid->add_nested_Block( leaf );
 AbstractBlock other;

 assert( leaf->get_objective_weight() == 1 );
 assert( leaf->get_objective_weight( nullptr ) == 1 );

 root->set_objective_weight( 5 );
 mid->set_objective_weight( 2 );
 leaf->set_objective_weight( 3 );
 assert( leaf->get_objective_weight() == 3 );
 assert( leaf->get_objective_weight( leaf ) == 1 );
 assert( leaf->get_objective_weight( mid ) == 3 );
 assert( leaf->get_objective_weight( root ) == 6 );
 assert( leaf->get_objective_weight( nullptr ) == 30 );
 assert( root->get_objective_weight( nullptr ) == 5 );

 const std::vector< const Block * > not_ancestors = { leaf , & other };
 for( auto b : not_ancestors ) {
  bool refused = false;
  try { mid->get_objective_weight( b ); }
  catch( const std::invalid_argument & ) { refused = true; }
  assert( refused );
  }

 for( double w : { -1.0 , Inf< double >() , - Inf< double >() ,
                   std::nan( "" ) } ) {
  bool refused = false;
  try { leaf->set_objective_weight( w ); }
  catch( const std::invalid_argument & ) { refused = true; }
  assert( refused );
  assert( leaf->get_objective_weight() == 3 );
  }

 // a weight of 0, a Block that counts for nothing, is one
 leaf->set_objective_weight( 0 );
 assert( leaf->get_objective_weight() == 0 );
 assert( leaf->get_objective_weight( nullptr ) == 0 );
 leaf->set_objective_weight( 3 );

 leaf->register_Solver( new BoxSolver() );
 leaf->set_objective_weight( 7 );
 assert( leaf->get_objective_weight() == 7 );
 leaf->unregister_Solvers( true );
 leaf->set_objective_weight( 3 );

 root->register_Solver( new BoxSolver() );
 bool refused = false;
 try { leaf->set_objective_weight( 7 ); }
 catch( const std::logic_error & ) { refused = true; }
 assert( refused );
 assert( leaf->get_objective_weight() == 3 );
 root->unregister_Solvers( true );
 leaf->set_objective_weight( 7 );
 assert( leaf->get_objective_weight() == 7 );
 leaf->set_objective_weight( 3 );

 delete root;
 std::cout << "weight of the Objective: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a Solver that handles a change of the weights, and keeps what it gets

class WeightListener : public FakeSolver {
 public:
 [[nodiscard]] bool handles_weight_change( void ) const override {
  return( true );
  }

 [[nodiscard]] bool handles_constraints_weight( void ) const override {
  return( true );
  }

 /// the which() of the BlockWeightMod received, in order
 std::vector< int > received( void ) {
  std::vector< int > w;
  auto lck = scoped_lock_Modification_list();
  for( auto & mod : get_Modification_list() )
   if( auto bwm = std::dynamic_pointer_cast< BlockWeightMod >( mod ) )
    w.push_back( bwm->which() );
  get_Modification_list().clear();
  return( w );
  }
 };

/* The constraints weight [see Block::set_constraints_weight()]: 1 when it
 * is not set; the factor of a Variable of a Block in a Constraint of another
 * Block is the product from the Block up to the closest one containing
 * both, the latter excluded: for the Block itself and a descendant of it
 * (1), its father, the root, a Block in another branch (up to their common
 * ancestor) and none (the root included); refused for a Block in another
 * tree. set_weight() changes both the weights; a change issues one
 * BlockWeightMod saying which weights have changed, none if nothing does,
 * received by a Solver of an ancestor that handles it, and refused, leaving
 * the weights as they are, if a Solver of an ancestor does not. */

static void test_constraints_weight( void )
{
 auto root = new AbstractBlock;
 auto mid = new AbstractBlock( root );
 auto leaf = new AbstractBlock( mid );
 auto other = new AbstractBlock( root );
 root->add_nested_Block( mid );
 root->add_nested_Block( other );
 mid->add_nested_Block( leaf );
 AbstractBlock alone;

 assert( leaf->get_constraints_weight() == 1 );
 assert( leaf->get_constraints_weight( nullptr ) == 1 );

 root->set_constraints_weight( 5 );
 mid->set_constraints_weight( 2 );
 leaf->set_constraints_weight( 3 );
 other->set_constraints_weight( 7 );
 assert( leaf->get_constraints_weight() == 3 );
 assert( leaf->get_constraints_weight( leaf ) == 1 );
 assert( mid->get_constraints_weight( leaf ) == 1 );
 assert( leaf->get_constraints_weight( mid ) == 3 );
 assert( leaf->get_constraints_weight( root ) == 6 );
 assert( leaf->get_constraints_weight( other ) == 6 );
 assert( other->get_constraints_weight( leaf ) == 7 );
 assert( leaf->get_constraints_weight( nullptr ) == 30 );
 assert( leaf->get_objective_weight() == 1 );

 bool refused = false;
 try { leaf->get_constraints_weight( & alone ); }
 catch( const std::invalid_argument & ) { refused = true; }
 assert( refused );

 for( double s : { -1.0 , Inf< double >() , std::nan( "" ) } ) {
  refused = false;
  try { leaf->set_constraints_weight( s ); }
  catch( const std::invalid_argument & ) { refused = true; }
  assert( refused );
  assert( leaf->get_constraints_weight() == 3 );
  }

 // a weight of 0, a unit of which there is no copy, is one
 leaf->set_constraints_weight( 0 );
 assert( leaf->get_constraints_weight( nullptr ) == 0 );
 leaf->set_constraints_weight( 3 );

 auto listener = new WeightListener();
 root->register_Solver( listener );
 leaf->set_constraints_weight( 4 );
 leaf->set_objective_weight( 2 );
 leaf->set_weight( 9 );
 leaf->set_weight( 9 );
 mid->set_weight( 2 );
 assert( leaf->get_objective_weight() == 9 );
 assert( leaf->get_constraints_weight() == 9 );
 assert( mid->get_objective_weight() == 2 );
 const std::vector< int > expected = { BlockWeightMod::eConstraints ,
                                       BlockWeightMod::eObjective ,
                                       BlockWeightMod::eBoth ,
                                       BlockWeightMod::eObjective };
 assert( listener->received() == expected );

 mid->register_Solver( new BoxSolver() );
 refused = false;
 try { leaf->set_weight( 1 ); }
 catch( const std::logic_error & ) { refused = true; }
 assert( refused );
 assert( leaf->get_objective_weight() == 9 );
 assert( leaf->get_constraints_weight() == 9 );
 assert( listener->received().empty() );
 mid->unregister_Solvers( true );
 root->unregister_Solvers( true );

 delete root;
 std::cout << "constraints weight: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The weight of the Objective and the constraints weight through a netCDF
 * file: what is not 1 comes back at every level of the tree, 1 is not
 * written ("ObjectiveWeight" and "ConstraintsWeight" are not there), and a
 * file whose
 * "ObjectiveWeight" is negative or not finite is refused:
 * Block::deserialize() throws, which new_Block() turns into a nullptr. */

static void test_serialize_objective_weight( void )
{
 auto root = new AbstractBlock;
 auto mid = new AbstractBlock( root );
 auto leaf = new AbstractBlock( mid );
 root->add_nested_Block( mid );
 mid->add_nested_Block( leaf );
 mid->set_objective_weight( 0.25 );
 leaf->set_objective_weight( 4 );
 leaf->set_constraints_weight( 0.5 );

 auto read = through_a_file( *root );
 assert( read );
 auto rmid = read->get_nested_Blocks()[ 0 ];
 auto rleaf = rmid->get_nested_Blocks()[ 0 ];
 assert( read->get_objective_weight() == 1 );
 assert( rmid->get_objective_weight() == 0.25 );
 assert( rleaf->get_objective_weight() == 4 );
 assert( rleaf->get_objective_weight( read ) == 1 );
 assert( rleaf->get_constraints_weight() == 0.5 );
 assert( rmid->get_constraints_weight() == 1 );
 delete read;

 const char * const name = "tests_AbstractBlock_weight.nc4";
 root->Block::serialize( name , eBlockFile );
 {
  netCDF::NcFile f( name , netCDF::NcFile::read );
  assert( f.getGroup( "Block_0" ).getAtt( "ObjectiveWeight" ).isNull() );
  assert( f.getGroup( "Block_0" ).getAtt( "ConstraintsWeight" ).isNull() );
  }

 for( double w : { -2.0 , Inf< double >() , std::nan( "" ) } ) {
  root->Block::serialize( name , eBlockFile );
  {
   netCDF::NcFile f( name , netCDF::NcFile::write );
   f.getGroup( "Block_0" ).putAtt( "ObjectiveWeight" , netCDF::NcDouble() ,
                                   w );
   }
  // new_Block() turns what deserialize() throws into a nullptr
  Block * read = nullptr;
  try { read = Block::deserialize( name ); }
  catch( const std::invalid_argument & ) {}
  assert( ! read );
  }
 std::remove( name );

 delete root;
 std::cout << "serialize the weight of the Objective: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The constraints weight goes in the attribute "ConstraintsWeight" of the
 * group of the Block: written when it is not 1, read from a file where it
 * is put by hand, and refused when it is negative. */

static void test_serialize_constraints_weight( void )
{
 AbstractBlock block;
 block.set_constraints_weight( 3 );
 const char * const name = "tests_AbstractBlock_cweight.nc4";
 block.Block::serialize( name , eBlockFile );
 {
  netCDF::NcFile f( name , netCDF::NcFile::read );
  assert( ! f.getGroup( "Block_0" ).getAtt( "ConstraintsWeight" ).isNull() );
  }

 AbstractBlock plain;
 plain.Block::serialize( name , eBlockFile );
 {
  netCDF::NcFile f( name , netCDF::NcFile::write );
  f.getGroup( "Block_0" ).putAtt( "ConstraintsWeight" ,
                                  netCDF::NcDouble() , 2.5 );
  }
 auto read = Block::deserialize( name );
 assert( read );
 assert( read->get_constraints_weight() == 2.5 );
 delete read;

 {
  netCDF::NcFile f( name , netCDF::NcFile::write );
  f.getGroup( "Block_0" ).putAtt( "ConstraintsWeight" ,
                                  netCDF::NcDouble() , -1.0 );
  }
 read = nullptr;
 try { read = Block::deserialize( name ); }
 catch( const std::invalid_argument & ) {}
 assert( ! read );
 std::remove( name );

 std::cout << "serialize the constraints weight: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A Block with no Objective, whose LP file says " obj: 0", i.e., an
 * Objective made of a constant alone: it comes back as the same model, with
 * its row, and with an Objective that has no term. */

static void test_serialize_no_objective( void )
{
 AbstractBlock block;
 auto cols = kept( new std::vector< ColVariable >( 1 ) );
 block.add_static_variable( *cols , "x" );
 auto rows = kept( new std::vector< FRowConstraint >( 1 ) );
 ( *rows )[ 0 ].set_function( sum_of( { & ( *cols )[ 0 ] } ) );
 ( *rows )[ 0 ].set_lhs( - Inf< double >() );
 ( *rows )[ 0 ].set_rhs( 2 );
 block.add_static_constraint( *rows , "r" );

 std::ostringstream lp;
 block.write_lp( lp );
 assert( lp.str().find( " obj: 0" ) != std::string::npos );

 auto read = through_a_file( block );
 assert( read );
 const auto & sc = read->get_static_constraint_groups();
 assert( sc.size() == 2 );
 assert( sc[ 0 ]->get_num_elements() == 1 );
 sc[ 0 ]->for_each_as< FRowConstraint >( []( FRowConstraint & c ) {
   assert( c.get_rhs() == 2 ); } );
 auto obj = dynamic_cast< FRealObjective * >( read->get_objective() );
 assert( obj );
 auto lf = dynamic_cast< LinearFunction * >( obj->get_function() );
 assert( lf && ( lf->get_num_active_var() == 0 ) );

 delete read;
 std::cout << "serialize a Block with no Objective: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The LP file of an empty model, as write_lp() writes it, is read back as a
 * model with no column and no row. */

static void test_read_lp_of_an_empty_model( void )
{
 AbstractBlock empty;
 std::ostringstream lp;
 empty.write_lp( lp );

 AbstractBlock again;
 std::istringstream in( lp.str() );
 again.load( in , 'L' );
 for( const auto & g : again.get_static_variable_groups() )
  assert( g->get_num_elements() == 0 );
 for( const auto & g : again.get_static_constraint_groups() )
  assert( g->get_num_elements() == 0 );

 std::cout << "read_lp of an empty model: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* What read_lp() does with what write_lp() writes at its edges: constants in
 * the Objective and in a row, which the first carries as its constant term
 * and the second moves to its side; a column whose lower bound is -infinity
 * and whose upper one is finite; a column fixed by "w = v", which takes the
 * value v; a column that is only named among the Generals. */

static void test_read_lp_edges( void )
{
 const std::string lp =
  "\\ a comment\n"
  "Maximize\n"
  " obj: 2 x + 3 - y + w\n"
  "Subject To\n"
  " r: 0 <= 4\n"
  " s: x + 1 >= 3\n"
  "Bounds\n"
  " -infinity <= x <= 5\n"
  " y free\n"
  " w = 2.5\n"
  "Generals\n"
  " z\n"
  "End\n";

 AbstractBlock block;
 std::istringstream in( lp );
 block.load( in , 'L' );

 const auto & sv = block.get_static_variable_groups();
 const auto & sc = block.get_static_constraint_groups();
 assert( sv.size() == 1 );
 assert( sv[ 0 ]->get_num_elements() == 4 );    // x , y , w and z
 assert( sc[ 0 ]->get_num_elements() == 2 );

 auto obj = dynamic_cast< FRealObjective * >( block.get_objective() );
 assert( obj && ( obj->get_sense() == Objective::eMax ) );
 auto lf = dynamic_cast< LinearFunction * >( obj->get_function() );
 assert( lf && ( lf->get_num_active_var() == 3 ) );
 assert( lf->get_linearization_constant() == 3 );

 std::vector< std::pair< double , double > > sides;
 sc[ 0 ]->for_each_as< FRowConstraint >( [ & sides ]( FRowConstraint & c ) {
   sides.emplace_back( c.get_lhs() , c.get_rhs() ); } );
 assert( sides[ 0 ].first <= - Inf< double >() );
 assert( sides[ 0 ].second == 4 );
 assert( sides[ 1 ].first == 2 );                // x + 1 >= 3 is x >= 2
 assert( sides[ 1 ].second >= Inf< double >() );

 std::vector< std::pair< double , double > > bounds;
 sc[ 1 ]->for_each_as< BoxConstraint >( [ & bounds ]( BoxConstraint & c ) {
   bounds.emplace_back( c.get_lhs() , c.get_rhs() ); } );
 assert( bounds[ 0 ].first <= - Inf< double >() );
 assert( bounds[ 0 ].second == 5 );

 bool integer = false;
 sv[ 0 ]->for_each_as< ColVariable >( [ & integer ]( ColVariable & v ) {
   integer = integer || v.is_integer(); } );
 assert( integer );

 // w = 2.5 fixes w at 2.5, not at the default value of a ColVariable
 int fixed = 0;
 sv[ 0 ]->for_each_as< ColVariable >( [ & fixed ]( ColVariable & v ) {
   if( v.is_fixed() ) {
    assert( v.get_value() == 2.5 );
    ++fixed;
    } } );
 assert( fixed == 1 );

 // and the bound -infinity <= x <= 5 is written so that it is read so
 std::ostringstream again;
 block.write_lp( again );
 assert( again.str().find( "-infinity <= " ) != std::string::npos );

 std::cout << "read_lp at its edges: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The power of a quadratic term may be written with blanks around its ^, as
 * x ^2 (the form written by Gurobi), x ^ 2 or x^ 2: read_lp() reads them all
 * as x^2. */

static void test_read_lp_powers( void )
{
 auto value = []( const std::string & quad ) {
  const std::string lp = "Minimize\n obj: x + y + [ " + quad + " ] / 2\n"
   "Subject To\n r: x + y + z >= 1\nEnd\n";
  AbstractBlock block;
  std::istringstream in( lp );
  block.load( in , 'L' );
  const auto & sv = block.get_static_variable_groups();
  assert( sv[ 0 ]->get_num_elements() == 3 );
  double v = 1;
  sv[ 0 ]->for_each_as< ColVariable >( [ & v ]( ColVariable & x ) {
    x.set_value( v++ ); } );
  auto obj = dynamic_cast< FRealObjective * >( block.get_objective() );
  auto qf = dynamic_cast< DQuadFunction * >( obj->get_function() );
  assert( qf && ( qf->get_num_active_var() == 3 ) );
  qf->compute( true );
  return( qf->get_value() );
  };

 const double ref = value( "2 x^2 + 4 y^2 + 6 z^2" );
 assert( ref == 1 + 2 + 1 + 8 + 27 );           // x = 1 , y = 2 , z = 3
 assert( value( "2 x ^2 + 4 y ^2 + 6 z ^2" ) == ref );
 assert( value( "2 x ^ 2 + 4 y^ 2 + 6 z ^2" ) == ref );

 std::cout << "read_lp of x ^2 , x ^ 2 and x^ 2: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* Input that is not an LP file, or one that ends before its End, is refused
 * with an exception that says who refuses it, and does not keep read_lp()
 * reading forever. */

static void test_read_lp_malformed( void )
{
 for( const std::string & lp : {
   std::string( "" ) ,
   std::string( "Maybe\n obj: x\nEnd\n" ) ,
   std::string( "Minimize\n obj: x\n" ) ,
   std::string( "Minimize\n obj: 0\n" ) ,
   std::string( "Minimize\n obj: x\nSubject To\n r: x <= 1\n" ) ,
   std::string( "Minimize\n obj: x\nSubject To\n r: x\n" ) ,
   std::string( "Minimize\n obj: x\nSubject To\nBounds\n x <= 1\n" ) ,
   std::string( "Minimize\n obj: x\nSubject To\nGenerals\n x\n" ) } ) {
  AbstractBlock block;
  std::istringstream in( lp );
  std::string what;
  try { block.load( in , 'L' ); }
  catch( const std::invalid_argument & e ) { what = e.what(); }
  assert( what.find( "AbstractBlock::read_lp: " ) == 0 );
  }

 std::cout << "read_lp of malformed input: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A file that cannot be opened is refused with an exception that says who
 * refuses it, rather than leaving the Block as it was [see Block::load()]. */

static void test_load_of_a_missing_file( void )
{
 AbstractBlock block;
 std::string what;
 try {
  static_cast< Block & >( block ).load( std::string( "no/such/file.lp" ) ,
					'L' );
  }
 catch( const std::invalid_argument & e ) { what = e.what(); }
 assert( what.find( "Block::load: " ) == 0 );

 std::cout << "load of a missing file: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/// an AbstractBlock whose feasibility check throws

class ThrowingBlock : public AbstractBlock {
 public:

 bool is_feasible( bool useabstract = false ,
		   Configuration * fsbc = nullptr ) override {
  throw( std::logic_error( "ThrowingBlock::is_feasible: on purpose" ) );
  }
 };

/* is_sol_feasible() writes the Solution in the Variable to check it: when
 * the check throws, the exception reaches the caller, and the Variable and
 * the direction flag are what they were before [see
 * Block::is_sol_feasible()]. */

static void test_check_of_a_Solution_that_throws( void )
{
 ThrowingBlock block;
 auto x = kept( new std::vector< ColVariable >( 2 ) );
 block.add_static_variable( *x , "x" );

 ( *x )[ 0 ].set_value( 5 );
 ( *x )[ 1 ].set_value( 6 );
 ColVariableSolution sol;
 sol.read( & block );
 sol.is_direction( true );
 ( *x )[ 0 ].set_value( 1 );
 ( *x )[ 1 ].set_value( 2 );

 bool thrown = false;
 try { block.is_sol_feasible( & sol ); }
 catch( const std::logic_error & ) { thrown = true; }
 assert( thrown );
 assert( ( ( *x )[ 0 ].get_value() == 1 ) &&
	 ( ( *x )[ 1 ].get_value() == 2 ) );
 assert( ! block.is_direction() );

 std::cout << "check of a Solution that throws: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// an AbstractBlock whose own Solution holds the dual values alone
/** As one with a BlockConfig asking for them alone [see
 * AbstractBlock::get_Solution()]. */

class DualSolutionBlock : public AbstractBlock {
 public:

 Solution * get_Solution( Configuration * solc = nullptr ,
			  bool emptys = true ) override {
  auto sol = new RowConstraintSolution;
  if( ! emptys )
   sol->read( this );
  return( sol );
  }
 };

/* is_sol_feasible() puts back all that the Solution it checks has written,
 * also when the Solution of the Block holds less of it: here the Block
 * gives the dual values alone, and the Solution checked the values of the
 * Variable [see Block::is_sol_feasible()]. */

static void test_check_of_a_Solution_larger_than_the_Block_one( void )
{
 DualSolutionBlock block;
 auto x = kept( new std::vector< ColVariable >( 2 ) );
 block.add_static_variable( *x , "x" );

 ( *x )[ 0 ].set_value( 5 );
 ( *x )[ 1 ].set_value( 6 );
 ColVariableSolution sol;
 sol.read( & block );
 ( *x )[ 0 ].set_value( 1 );
 ( *x )[ 1 ].set_value( 2 );

 assert( block.is_sol_feasible( & sol ) );
 assert( ( ( *x )[ 0 ].get_value() == 1 ) &&
	 ( ( *x )[ 1 ].get_value() == 2 ) );

 std::cout << "check of a Solution larger than that of the Block: OK"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A read-lock asked from another thread while the Block is read-write
 * locked sleeps until the Block is unlocked, and then it is acquired; a
 * read-lock that waits forever fails the test after a timeout instead of
 * hanging it [see Block::read_lock()]. */

static void test_read_lock_after_a_wait( void )
{
 AbstractBlock block;
 const int owner = 0;
 assert( block.lock( & owner ) );

 std::atomic< int > state( 0 );  // 1: asking, 2: acquired, 3: failed
 std::thread reader( [ & block , & state ]() {
  state = 1;
  if( block.read_lock() ) {
   state = 2;
   block.read_unlock();
   }
  else
   state = 3;
  } );

 while( state == 0 )
  std::this_thread::yield();
 // let the reader go to sleep on the mutex of the Block
 std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
 assert( state == 1 );
 block.unlock( & owner );

 const auto end = std::chrono::steady_clock::now() +
                  std::chrono::seconds( 10 );
 while( ( state == 1 ) && ( std::chrono::steady_clock::now() < end ) )
  std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
 if( state == 1 ) {
  std::cout << "FAILED: read_lock() woken up by unlock() never returns"
	    << std::endl;
  std::_Exit( 1 );  // the reader cannot be joined
  }
 reader.join();
 assert( state == 2 );

 // the Block is free again, for a read-write lock from this thread
 assert( block.lock( & owner ) );
 block.unlock( & owner );

 std::cout << "read-lock after a wait: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A BlockLock gives the lock back exactly once, also when an exception
 * leaves its scope, takes nothing when the owner owns the Block already, and
 * tells when the lock cannot be taken [see BlockLock]. */

static void test_block_lock( void )
{
 AbstractBlock block;
 const int owner = 0;
 const int other = 0;

 // a read-write lock given back by an exception
 try {
  BlockLock lck( & block , & owner );
  assert( lck && lck.owns_lock() && block.is_owned_by( & owner ) );
  throw( std::runtime_error( "out" ) );
  }
 catch( const std::runtime_error & ) {}
 assert( ! block.is_owned_by( & owner ) );
 assert( block.lock( & other ) );
 block.unlock( & other );

 // a read-only lock given back by an explicit unlock(), only once
 {
  BlockLock lck( & block , & owner , true );
  assert( lck && lck.owns_lock() );
  assert( ! block.lock( & other ) );  // read-locked by this very thread
  lck.unlock();
  assert( ( ! lck ) && ( ! lck.owns_lock() ) );
  lck.unlock();
  }
 assert( block.lock( & other ) );
 block.unlock( & other );

 // an owner that owns the Block already takes nothing, and keeps it
 assert( block.lock( & owner ) );
 {
  BlockLock lck( & block , & owner );
  assert( lck && ( ! lck.owns_lock() ) );
  }
 assert( block.is_owned_by( & owner ) );

 // the lock of another entity of this thread cannot be taken
 {
  BlockLock lck( & block , & other );
  assert( ( ! lck ) && ( ! lck.owns_lock() ) );
  }
 assert( block.is_owned_by( & owner ) );
 block.unlock( & owner );

 std::cout << "BlockLock: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A sub-Block whose lock() and read_lock() throw, as a std::bad_alloc in
 * them would, while f_throw is true. */

class ThrowingLockBlock : public AbstractBlock {
 public:
  explicit ThrowingLockBlock( Block * father ) : AbstractBlock( father ) {}
  bool lock( const void * owner ) override {
   if( f_throw )
    throw( std::bad_alloc() );
   return( AbstractBlock::lock( owner ) );
   }
  bool read_lock( const void * owner = nullptr ) override {
   if( f_throw )
    throw( std::bad_alloc() );
   return( AbstractBlock::read_lock( owner ) );
   }
  bool f_throw = false;
 };

/* An exception in lock() or read_lock() of a Block, here coming from a
 * sub-Block, leaves the Block and its other sub-Block as they were before
 * the call [see Block::lock() and Block::read_lock()]. */

static void test_lock_that_throws( void )
{
 auto root = new AbstractBlock;
 auto first = new AbstractBlock( root );
 auto bad = new ThrowingLockBlock( root );
 root->add_nested_Block( first );
 root->add_nested_Block( bad );
 const int owner = 0;
 const int other = 0;

 const auto throws = [ & ]( auto f ) {
  bad->f_throw = true;
  bool thrown = false;
  try {
   f();
   }
  catch( const std::bad_alloc & ) {
   thrown = true;
   }
  bad->f_throw = false;
  return( thrown );
  };

 // a read-write lock
 assert( throws( [ & ]() { root->lock( & owner ); } ) );
 assert( ( ! root->is_owned_by( & owner ) ) &&
	 ( ! first->is_owned_by( & owner ) ) );
 assert( root->lock( & other ) );
 root->unlock( & other );

 // the first read-only lock
 assert( throws( [ & ]() { root->read_lock(); } ) );
 assert( root->lock( & other ) );
 root->unlock( & other );

 // a read-only lock after another one, which stays
 assert( root->read_lock() );
 assert( throws( [ & ]() { root->read_lock(); } ) );
 root->read_unlock();
 assert( root->lock( & other ) );
 root->unlock( & other );

 delete root;

 std::cout << "lock() and read_lock() that throw: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A sub-Block that its owner has locked before the father remains owned
 * when the father is unlocked, since the lock() of the father has not
 * locked it; the others are unlocked with the father [see Block::unlock()].
 */

static void test_unlock_keeps_owned_sub_block( void )
{
 auto father = new AbstractBlock;
 auto mine = new AbstractBlock( father );
 auto other = new AbstractBlock( father );
 father->add_nested_Block( mine );
 father->add_nested_Block( other );
 const int owner = 0;

 assert( mine->lock( & owner ) );
 assert( father->lock( & owner ) );
 assert( mine->is_owned_by( & owner ) && other->is_owned_by( & owner ) );
 father->unlock( & owner );
 assert( mine->is_owned_by( & owner ) );   // still owned
 assert( ! other->is_owned_by( & owner ) );  // given back with the father
 mine->unlock( & owner );

 assert( father->lock( & owner ) );  // a plain lock gives everything back
 father->unlock( & owner );
 assert( ! mine->is_owned_by( & owner ) );
 assert( ! other->is_owned_by( & owner ) );

 delete father;
 std::cout << "unlock() keeps the sub-Block owned before: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A sub-Block added while the father is locked, which the lock() has not
 * taken, is left alone by the unlock() of the father, as one added while it
 * is read-locked is by the read_unlock(); a sub-Block added in front does
 * not move the record of the one that the lock() has found owned already
 * [see Block::unlock() and Block::read_unlock()]. */

static void test_unlock_after_adding_sub_block( void )
{
 auto father = new AbstractBlock;
 auto mine = new AbstractBlock( father );
 auto other = new AbstractBlock( father );
 father->add_nested_Block( mine );
 father->add_nested_Block( other );
 const int owner = 0;

 assert( mine->lock( & owner ) );
 assert( father->lock( & owner ) );
 auto later = new AbstractBlock( father );
 father->add_nested_Block( later , true );  // in front, not locked
 father->unlock( & owner );                 // does not throw
 assert( ! father->is_owned_by( & owner ) );
 assert( ! later->is_owned_by( & owner ) );
 assert( ! other->is_owned_by( & owner ) );
 assert( mine->is_owned_by( & owner ) );     // still owned
 mine->unlock( & owner );

 assert( father->read_lock() );
 auto last = new AbstractBlock( father );
 father->add_nested_Block( last );          // not read-locked
 father->read_unlock();                     // does not throw
 for( auto b : { static_cast< Block * >( father ) ,
		 static_cast< Block * >( mine ) ,
		 static_cast< Block * >( other ) ,
		 static_cast< Block * >( later ) ,
		 static_cast< Block * >( last ) } ) {
  assert( b->lock( & owner ) );            // everything is free
  b->unlock( & owner );
  }

 delete father;
 std::cout << "unlock() after adding a sub-Block: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* An owner that holds a sub-Block read-locks the father with its identity:
 * the sub-Block it owns is skipped, as lock() skips it, and stays owned
 * after the read_unlock(); without the identity the read_lock() fails, as
 * the sub-Block is owned from the same thread [see Block::read_lock()]. */

static void test_read_lock_skips_owned_sub_block( void )
{
 auto father = new AbstractBlock;
 auto mine = new AbstractBlock( father );
 auto other = new AbstractBlock( father );
 father->add_nested_Block( mine );
 father->add_nested_Block( other );
 const int owner = 0;
 const int stranger = 0;

 assert( mine->lock( & owner ) );
 assert( ! father->read_lock() );           // as before
 assert( ! father->read_lock( & stranger ) );
 assert( father->read_lock( & owner ) );    // mine is skipped
 assert( ! other->lock( & stranger ) );     // other is read-locked
 father->read_unlock();
 assert( mine->is_owned_by( & owner ) );    // still owned
 {
  BlockLock lck( father , & owner , true );
  assert( lck && lck.owns_lock() );
  }
 assert( mine->is_owned_by( & owner ) );
 mine->unlock( & owner );
 for( auto b : { static_cast< Block * >( father ) ,
		 static_cast< Block * >( mine ) ,
		 static_cast< Block * >( other ) } ) {
  assert( b->lock( & owner ) );            // everything is free
  b->unlock( & owner );
  }

 delete father;
 std::cout << "read_lock() skips the sub-Block owned: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A Block that is a sub-Block of two fathers, as the inner Block of an easy
 * component in the master problem [see MasterProblemBlock], is locked once,
 * by the first father that the lock() of the root reaches, and the unlock()
 * of the root gives it back once [see Block::unlock()]. The second father
 * does not own it: it lists it among its sub-Block, and forgets it before it
 * is deleted. */

struct SharingBlock : public AbstractBlock {
 explicit SharingBlock( Block * father ) : AbstractBlock( father ) {}
 void share( Block * block ) { v_Block.push_back( block ); }
 ~SharingBlock() override { v_Block.clear(); }
 };

static void test_lock_of_a_dag( void )
{
 auto root = new AbstractBlock;
 auto first = new AbstractBlock( root );
 auto second = new SharingBlock( root );
 auto shared = new AbstractBlock( first );
 root->add_nested_Block( first );
 root->add_nested_Block( second );
 first->add_nested_Block( shared );
 second->share( shared );
 const int owner = 0;

 for( int round = 0 ; round < 2 ; ++round ) {
  assert( root->lock( & owner ) );
  assert( first->is_owned_by( & owner ) &&
	  second->is_owned_by( & owner ) &&
	  shared->is_owned_by( & owner ) );
  root->unlock( & owner );  // does not throw on the second visit
  assert( ( ! root->is_owned_by( & owner ) ) &&
	  ( ! first->is_owned_by( & owner ) ) &&
	  ( ! second->is_owned_by( & owner ) ) &&
	  ( ! shared->is_owned_by( & owner ) ) );
  }

 // and the read-lock, which is counted, is taken and given back twice
 assert( root->read_lock() );
 root->read_unlock();
 assert( shared->lock( & owner ) );  // nothing is left read-locked
 shared->unlock( & owner );

 delete root;
 std::cout << "lock() and unlock() of a DAG of Block: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The lock of a Block can be given back by another thread than the one that
 * has taken it: a read-write lock by unlock(), which is thread-independent,
 * and a read-only one by the last reader, which need not be the first [see
 * Block::unlock() and Block::read_unlock()]. The interleaving of the
 * readers is forced by semaphores: A read_lock(), B read_lock(), A
 * read_unlock(), B read_unlock(), so that the mutex of the Block, taken by
 * A as the first reader, is given back by B as the last one; then A reads
 * again as the first reader, and a lock() from a third thread follows. */

static void test_unlock_from_another_thread( void )
{
 AbstractBlock block;
 const int owner = 0;

 assert( block.lock( & owner ) );
 std::thread( [ & block , & owner ]() { block.unlock( & owner ); } ).join();
 assert( block.lock( & owner ) );  // the Block is free again
 block.unlock( & owner );

 for( int round = 0 ; round < 2 ; ++round ) {
  std::binary_semaphore a_read( 0 ) , b_read( 0 ) , a_unread( 0 );
  std::atomic< bool > ok( true );
  std::thread a( [ & ]() {
   if( ! block.read_lock() )  // A, the first reader
    ok = false;
   a_read.release();
   b_read.acquire();
   block.read_unlock();       // A, not the last one
   a_unread.release();
   } );
  std::thread b( [ & ]() {
   a_read.acquire();
   if( ! block.read_lock() )  // B, the second reader
    ok = false;
   b_read.release();
   a_unread.acquire();
   block.read_unlock();       // B, the last reader
   } );
  a.join();
  b.join();
  assert( ok );
  }

 // the Block is free again, for a read-write lock from a third thread
 std::atomic< bool > locked( false );
 std::thread( [ & ]() {
  locked = block.lock( & owner );
  if( locked )
   block.unlock( & owner );
  } ).join();
 assert( locked );

 std::cout << "unlock from another thread: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* set_objective() on a Block that has one replaces it: the new one is the
 * Objective of the Block and knows it, and the old one is left to whoever
 * made it, not deleted [see Block::set_objective()]. */

static void test_set_objective_replaces( void )
{
 AbstractBlock block;
 auto cols = kept( new std::vector< ColVariable >( 2 ) );
 block.add_static_variable( *cols , "x" );

 auto first = new FRealObjective( & block , sum_of( { & ( *cols )[ 0 ] } ) );
 block.set_objective( first , eNoMod );
 assert( block.get_objective() == first );
 assert( first->get_Block() == & block );

 auto second = kept( new FRealObjective( nullptr ,
					 sum_of( { & ( *cols )[ 1 ] } ) ) );
 second->set_sense( Objective::eMax , eNoMod );
 block.set_objective( second , eNoMod );
 assert( block.get_objective() == second );
 assert( second->get_Block() == & block );

 // the old one is still there to be deleted by whoever made it
 assert( first->get_function() );
 delete first;

 // and what the Block writes is the new one, every column being in the
 // Objective, x_0 with the zero cost it now has [see write_lp()]
 std::ostringstream lp;
 block.write_lp( lp );
 assert( lp.str().find( "Maximize" ) != std::string::npos );
 assert( lp.str().find( " obj: 0 x_0 + x_1" ) != std::string::npos );

 std::cout << "set_objective replaces: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* mirror() of an empty Block gives an empty copy that knows what it is a
 * copy of, with nothing to report and nothing to move; a second mirror(), a
 * mirror() of nothing and a mirror() into a Block that is not empty are
 * refused. */

static void test_mirror_of_an_empty_Block( void )
{
 AbstractBlock original;
 AbstractBlock copy;

 copy.mirror( & original );
 assert( copy.get_mirrored() == & original );
 assert( copy.get_mirror_issues().empty() );
 assert( copy.get_static_variable_groups().empty() );
 assert( copy.get_dynamic_variable_groups().empty() );
 assert( copy.get_static_constraint_groups().empty() );
 assert( copy.get_dynamic_constraint_groups().empty() );
 assert( copy.get_nested_Blocks().empty() );
 assert( ! copy.get_objective() );
 copy.mirror_read();
 copy.mirror_write();

 bool refused = false;
 try { copy.mirror( & original ); }
 catch( const std::logic_error & ) { refused = true; }
 assert( refused );

 AbstractBlock other;
 refused = false;
 try { other.mirror( nullptr ); }
 catch( const std::invalid_argument & ) { refused = true; }
 assert( refused );
 assert( ! other.get_mirrored() );

 AbstractBlock full;
 full.add_static_variable( *kept( new std::vector< ColVariable >( 1 ) ) ,
			   "x" );
 refused = false;
 try { full.mirror( & original ); }
 catch( const std::logic_error & ) { refused = true; }
 assert( refused );

 std::cout << "mirror of an empty Block: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A mirror sized by a ColVariable v of another Block [see
 * AbstractBlock::set_size_variable()] is the mirrored Block scaled by v: a
 * point x feasible for the original makes v x feasible for the copy, and the
 * copy follows the changes of the original [see
 * AbstractBlock::mirror_forward_Modification()]. Checked on rows of every
 * kind (equality, ranged, one-sided), on bounds, on a unitary and a fixed
 * ColVariable, on the constant of the Objective, on dynamic Constraint and
 * ColVariable added and removed, and on what the copy has to refuse. */

/// an AbstractBlock that hands every Modification it is sent to a copy

class ToMirror : public AbstractBlock
{
 public:

 void add_Modification( sp_Mod mod , ChnlName chnl = 0 ) override {
  f_ok = f_ok && f_copy->mirror_forward_Modification( mod.get() , f_par );
  }

 AbstractBlock * f_copy = nullptr;  ///< the copy that follows
 bool f_ok = true;                  ///< false once the copy could not
 ModParam f_par = eNoMod;           ///< how the copy issues its changes
 };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
/// true if the current values of the Variable of b satisfy all of it

static bool holds( Block * b )
{
 bool ok = true;
 auto check = [ & ok ]( const auto & groups ) {
  for( auto & group : groups )
   if( group )
    group->for_each( [ & ok ]( Constraint & c ) {
     auto r = dynamic_cast< RowConstraint * >( & c );
     if( ( ! r ) || r->is_relaxed() )
      return;
     r->compute();
     if( r->abs_viol() > 1e-9 )
      ok = false;
     } );
  };
 check( b->get_static_constraint_groups() );
 check( b->get_dynamic_constraint_groups() );
 auto bounds = [ & ok ]( const auto & groups ) {
  for( auto & group : groups )
   if( group )
    group->for_each( [ & ok ]( Variable & v ) {
     auto x = dynamic_cast< ColVariable * >( & v );
     if( x && ( ( x->get_value() < x->get_lb() - 1e-9 ) ||
                ( x->get_value() > x->get_ub() + 1e-9 ) ) )
      ok = false;
     } );
  };
 bounds( b->get_static_variable_groups() );
 bounds( b->get_dynamic_variable_groups() );
 return( ok );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
/// the coefficient of var in the row, 0 if it is not there

static double coeff_of( const RowConstraint * row , const ColVariable * var )
{
 auto fr = static_cast< const FRowConstraint * >( row );
 auto lf = static_cast< LinearFunction * >( fr->get_function() );
 const auto i = lf->is_active( var );
 return( i < lf->get_num_active_var() ? lf->get_coefficient( i ) : 0 );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

static void test_sized_mirror( void )
{
 const double INF = Inf< double >();
 ToMirror father;
 auto orig = new AbstractBlock( & father );
 father.add_nested_Block( orig );
 orig->anyone_there( true );  // its Modification go to father

 // x0 >= 0, 0 <= x1 <= 1, x2 free, x3 fixed to 0.5
 auto x = kept( new std::vector< ColVariable >( 4 ) );
 (*x)[ 0 ].set_type( ColVariable::kNonNegative , eNoMod );
 (*x)[ 1 ].set_type( ColVariable::kPosUnitary , eNoMod );
 (*x)[ 3 ].set_value( 0.5 );
 (*x)[ 3 ].is_fixed( true , eNoMod );
 orig->add_static_variable( *x , "x" );
 auto dv = kept( new std::list< ColVariable > );
 orig->add_dynamic_variable( *dv , "dv" );

 // x0 + x1 = 1, -1 <= x0 - x2 <= 2, x2 <= 3, x0 + x2 + x3 >= 1
 auto rows = kept( new std::vector< FRowConstraint >( 4 ) );
 auto row = [ & ]( int i , LinearFunction::v_coeff_pair && t , double l ,
                   double u ) {
  (*rows)[ i ].set_function( new LinearFunction( std::move( t ) ) , eNoMod );
  (*rows)[ i ].set_lhs( l , eNoMod );
  (*rows)[ i ].set_rhs( u , eNoMod );
  };
 row( 0 , { { & (*x)[ 0 ] , 1 } , { & (*x)[ 1 ] , 1 } } , 1 , 1 );
 row( 1 , { { & (*x)[ 0 ] , 1 } , { & (*x)[ 2 ] , -1 } } , -1 , 2 );
 row( 2 , { { & (*x)[ 2 ] , 1 } } , -INF , 3 );
 row( 3 , { { & (*x)[ 0 ] , 1 } , { & (*x)[ 2 ] , 1 } , { & (*x)[ 3 ] , 1 } } ,
      1 , INF );
 orig->add_static_constraint( *rows , "r" );

 // -2 <= x2 <= 4, x0 <= 5
 auto box = kept( new std::vector< BoxConstraint >( 1 ) );
 (*box)[ 0 ].set_variable( & (*x)[ 2 ] , eNoMod );
 (*box)[ 0 ].set_lhs( -2 , eNoMod );
 (*box)[ 0 ].set_rhs( 4 , eNoMod );
 orig->add_static_constraint( *box , "box" );
 auto ub = kept( new std::vector< UBConstraint >( 1 ) );
 (*ub)[ 0 ].set_variable( & (*x)[ 0 ] , eNoMod );
 (*ub)[ 0 ].set_rhs( 5 , eNoMod );
 orig->add_static_constraint( *ub , "ub" );
 auto dc = kept( new std::list< FRowConstraint > );
 orig->add_dynamic_constraint( *dc , "dc" );

 // x0 + 2 x1 + 3
 auto obj = kept( new FRealObjective( orig , new LinearFunction(
                  { { & (*x)[ 0 ] , 1 } , { & (*x)[ 1 ] , 2 } } , 3 ) ) );
 orig->set_objective( obj , eNoMod );

 // the size Variable, of another Block
 AbstractBlock other;
 auto vv = kept( new std::vector< ColVariable >( 1 ) );
 other.add_static_variable( *vv , "v" );
 auto v = & (*vv)[ 0 ];

 // an AbstractBlock that is not a mirror refuses
 assert( ! orig->set_size_variable( v ) );

 AbstractBlock copy;
 copy.mirror( orig );
 father.f_copy = & copy;
 assert( copy.set_size_variable( v , eNoMod ) );
 assert( copy.set_size_variable( v , eNoMod ) );  // the same: nothing
 assert( ! copy.set_size_variable( & (*x)[ 2 ] ) );  // another one

 auto cx = [ & ]( int i ) { return( copy.mirror_of( & (*x)[ i ] ) ); };
 auto cr = [ & ]( int i ) { return( copy.mirror_of( & (*rows)[ i ] ) ); };

 // the point ( 0.5 , 0.5 , 0.5 , 0.5 ) is feasible for the original, twice
 // it is feasible for the copy at v = 2, and so is x1 = 1.5, which the
 // unitary bound would forbid at size 1; x3 is twice its fixed value
 for( int i = 0 ; i < 4 ; ++i )
  (*x)[ i ].set_value( 0.5 );
 assert( holds( orig ) );
 v->set_value( 2 );
 cx( 0 )->set_value( 0.5 );
 cx( 1 )->set_value( 1.5 );
 cx( 2 )->set_value( 1 );
 cx( 3 )->set_value( 1 );
 assert( holds( & copy ) );
 cx( 3 )->set_value( 0.5 );
 assert( ! holds( & copy ) );
 cx( 3 )->set_value( 1 );
 cx( 1 )->set_value( 2.5 );
 cx( 0 )->set_value( -0.5 );
 assert( ! holds( & copy ) );
 cx( 1 )->set_value( 1.5 );
 cx( 0 )->set_value( 0.5 );

 // the rows: sides to 0, v with minus the side, a second row for the
 // ranged one
 assert( coeff_of( cr( 0 ) , v ) == -1 );
 assert( ( cr( 0 )->get_lhs() == 0 ) && ( cr( 0 )->get_rhs() == 0 ) );
 assert( coeff_of( cr( 1 ) , v ) == -2 );
 assert( coeff_of( cr( 2 ) , v ) == -3 );
 assert( coeff_of( cr( 3 ) , v ) == -1 );
 assert( ( cr( 3 )->get_lhs() == 0 ) && ( cr( 3 )->get_rhs() == INF ) );

 // the Objective: the constant is the term of v, and the value doubles
 auto cobj = static_cast< FRealObjective * >( copy.get_objective() );
 auto clf = static_cast< LinearFunction * >( cobj->get_function() );
 assert( clf->get_constant_term() == 0 );
 assert( clf->get_coefficient( clf->is_active( v ) ) == 3 );

 // the changes of the original are written in the copy, sized
 (*rows)[ 0 ].set_both( 3 );
 assert( father.f_ok && ( coeff_of( cr( 0 ) , v ) == -3 ) );
 (*rows)[ 2 ].set_rhs( INF );
 assert( father.f_ok && ( coeff_of( cr( 2 ) , v ) == 0 ) );
 assert( cr( 2 )->get_rhs() == INF );
 (*rows)[ 2 ].set_rhs( 3 );
 assert( father.f_ok && ( coeff_of( cr( 2 ) , v ) == -3 ) );
 static_cast< LinearFunction * >( (*rows)[ 1 ].get_function() )->
                                         modify_coefficient( 1 , -4 );
 assert( father.f_ok && ( coeff_of( cr( 1 ) , cx( 2 ) ) == -4 ) );
 assert( coeff_of( cr( 1 ) , v ) == -2 );
 (*rows)[ 3 ].relax( true );
 assert( father.f_ok && cr( 3 )->is_relaxed() );
 (*rows)[ 3 ].relax( false );
 assert( father.f_ok && ( ! cr( 3 )->is_relaxed() ) );
 static_cast< LinearFunction * >( obj->get_function() )->
                                                set_constant_term( 5 );
 assert( father.f_ok );
 assert( clf->get_coefficient( clf->is_active( v ) ) == 5 );
 assert( clf->get_constant_term() == 0 );

 // the bound of x2 is 2 * 4 = 8: x2 = 7 is within it, and out of it once
 // the bound is 3
 (*rows)[ 0 ].set_both( 1 );
 (*rows)[ 1 ].set_lhs( -INF );
 (*rows)[ 1 ].set_rhs( INF );
 (*rows)[ 2 ].set_rhs( INF );
 assert( father.f_ok );
 cx( 2 )->set_value( 7 );
 assert( holds( & copy ) );
 (*box)[ 0 ].set_rhs( 3 );
 assert( father.f_ok && ( ! holds( & copy ) ) );
 (*box)[ 0 ].set_rhs( 4 );
 assert( father.f_ok && holds( & copy ) );
 cx( 2 )->set_value( 1 );

 // x1 loses its unitary type, x3 its fixing: the rows go
 (*x)[ 1 ].set_type( ColVariable::kNonNegative );
 assert( father.f_ok );
 cx( 1 )->set_value( 5 );
 cx( 0 )->set_value( -3 );
 assert( ! holds( & copy ) );  // x0 >= 0
 cx( 0 )->set_value( 0.5 );
 cx( 1 )->set_value( 1.5 );
 (*x)[ 3 ].is_fixed( false );
 assert( father.f_ok );
 cx( 3 )->set_value( 0.7 );
 assert( holds( & copy ) );
 cx( 3 )->set_value( 1 );

 // a dynamic Constraint added, sized, and removed
 {
  std::list< FRowConstraint > tmp( 1 );
  tmp.front().set_function( new LinearFunction(
                            { { & (*x)[ 0 ] , 1 } } ) , eNoMod );
  tmp.front().set_rhs( 0.2 , eNoMod );
  tmp.front().set_lhs( -INF , eNoMod );
  auto added = & tmp.front();
  orig->add_dynamic_constraints( *dc , tmp );
  assert( father.f_ok );
  assert( copy.mirror_of( added ) );
  assert( coeff_of( copy.mirror_of( added ) , v ) == -0.2 );
  assert( ! holds( & copy ) );  // x0 = 0.5 > 2 * 0.2
  orig->remove_dynamic_constraint( *dc , dc->begin() );
  assert( father.f_ok && ( ! copy.mirror_of( added ) ) );
  assert( holds( & copy ) );
  }

 // a dynamic ColVariable added has its copy, one removed cannot be
 {
  std::list< ColVariable > tmp( 1 );
  auto added = & tmp.front();
  orig->add_dynamic_variables( *dv , tmp );
  assert( father.f_ok && copy.mirror_of( added ) );
  orig->remove_dynamic_variable( *dv , dv->begin() );
  assert( ! father.f_ok );
  father.f_ok = true;
  }

 // the duals of the copy go back, those of the rows of the size group
 // summed to the one they stand for
 cr( 0 )->set_dual( 1.5 );
 copy.mirror_write_duals();
 assert( (*rows)[ 0 ].get_dual() == 1.5 );

 // without the size Variable the copy is the plain copy again
 assert( copy.set_size_variable( nullptr , eNoMod ) );
 assert( coeff_of( cr( 0 ) , v ) == 0 );
 assert( ( cr( 0 )->get_lhs() == 1 ) && ( cr( 0 )->get_rhs() == 1 ) );
 assert( clf->get_constant_term() == 5 );
 assert( clf->is_active( v ) >= clf->get_num_active_var() );
 for( int i = 0 ; i < 4 ; ++i )
  cx( i )->set_value( (*x)[ i ].get_value() );
 assert( holds( & copy ) );

 father.f_copy = nullptr;
 std::cout << "sized mirror: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The size Variable of the mirrored Block stays what it is [see
 * AbstractBlock::mirror()]: the copy of a sized copy keeps the size Variable
 * that one was given, the copy of a Block owning one owns its copy, and two
 * copies of the same unsized Block can be given different ones. */

static void test_mirror_keeps_size_variable( void )
{
 AbstractBlock other;
 auto vv = kept( new std::vector< ColVariable >( 2 ) );
 other.add_static_variable( *vv , "v" );
 auto v = & (*vv)[ 0 ];
 auto w = & (*vv)[ 1 ];

 // x0 + x1 <= 1
 AbstractBlock orig;
 auto x = kept( new std::vector< ColVariable >( 2 ) );
 orig.add_static_variable( *x , "x" );
 auto rows = kept( new std::vector< FRowConstraint >( 1 ) );
 (*rows)[ 0 ].set_function( new LinearFunction(
                   { { & (*x)[ 0 ] , 1 } , { & (*x)[ 1 ] , 1 } } ) , eNoMod );
 (*rows)[ 0 ].set_lhs( - Inf< double >() , eNoMod );
 (*rows)[ 0 ].set_rhs( 1 , eNoMod );
 orig.add_static_constraint( *rows , "r" );

 // two copies of the same Block, each with a size Variable of its own
 AbstractBlock sized , other_sized;
 sized.mirror( & orig );
 other_sized.mirror( & orig );
 assert( sized.set_size_variable( v , eNoMod ) );
 assert( other_sized.set_size_variable( w , eNoMod ) );
 assert( coeff_of( sized.mirror_of( & (*rows)[ 0 ] ) , v ) == -1 );
 assert( coeff_of( other_sized.mirror_of( & (*rows)[ 0 ] ) , w ) == -1 );

 // the copy of the sized copy keeps v, and takes no other one
 AbstractBlock copy;
 copy.mirror( & sized );
 assert( copy.get_given_size_variable() == v );
 assert( copy.set_size_variable( v , eNoMod ) );
 assert( ! copy.set_size_variable( w , eNoMod ) );
 assert( ! copy.set_size_variable( nullptr , eNoMod ) );
 const auto * crow = copy.mirror_of( sized.mirror_of( & (*rows)[ 0 ] ) );
 assert( coeff_of( crow , v ) == -1 );

 // the copy of a Block owning its size Variable owns the copy of it
 AbstractBlock owner;
 auto s = kept( new std::vector< ColVariable >( 1 ) );
 owner.add_static_variable( *s , "s" );
 owner.set_owned_size_variable( & (*s)[ 0 ] );
 AbstractBlock owned;
 owned.mirror( & owner );
 assert( owned.get_size_variable() == owned.mirror_of( & (*s)[ 0 ] ) );
 assert( ! owned.set_size_variable( v , eNoMod ) );

 std::cout << "mirror keeps the size Variable: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A sized copy of a Block with 2 copies of a unit, i.e., a sub-Block of
 * constraints weight 2 [see Block::set_constraints_weight()]: the rows that
 * the size Variable adds for the bounds, the unitary type and the ranged
 * row of the unit are in the copy of the unit, so that a Solver does not
 * multiply their terms by the weight, which would make the bound of x that
 * of a single copy, x <= v / 2. */

static void test_sized_mirror_of_weighted_unit( void )
{
 const double INF = Inf< double >();
 AbstractBlock other;
 auto vv = kept( new std::vector< ColVariable >( 1 ) );
 other.add_static_variable( *vv , "v" );
 auto v = &( *vv )[ 0 ];

 // the unit: 0 <= x <= 1, z in [ 0 , 1 ] by its type, 0.5 <= x + z <= 1.5
 AbstractBlock orig;
 auto unit = new AbstractBlock( &orig );
 auto x = kept( new std::vector< ColVariable >( 2 ) );
 ( *x )[ 0 ].set_type( ColVariable::kNonNegative , eNoMod );
 ( *x )[ 1 ].set_type( ColVariable::kPosUnitary , eNoMod );
 unit->add_static_variable( *x , "x" );
 auto box = kept( new std::vector< BoxConstraint >( 1 ) );
 ( *box )[ 0 ].set_variable( &( *x )[ 0 ] , eNoMod );
 ( *box )[ 0 ].set_lhs( 0 , eNoMod );
 ( *box )[ 0 ].set_rhs( 1 , eNoMod );
 unit->add_static_constraint( *box , "box" );
 auto rows = kept( new std::vector< FRowConstraint >( 1 ) );
 ( *rows )[ 0 ].set_function(
   new LinearFunction( { { &( *x )[ 0 ] , 1 } , { &( *x )[ 1 ] , 1 } } ) ,
   eNoMod );
 ( *rows )[ 0 ].set_lhs( 0.5 , eNoMod );
 ( *rows )[ 0 ].set_rhs( 1.5 , eNoMod );
 unit->add_static_constraint( *rows , "r" );
 orig.add_nested_Block( unit );
 unit->set_weight( 2 , eNoMod );

 AbstractBlock copy;
 copy.mirror( &orig );
 assert( copy.set_size_variable( v , eNoMod ) );
 auto cunit = copy.get_nested_Block( 0 );
 assert( cunit->get_constraints_weight() == 2 );
 assert( cunit->get_objective_weight() == 2 );

 // the size group of the copy of the unit: the upper side of the box, the
 // upper side of z and the lower side of the ranged row, each with the
 // weight 1 for every term of the copy (v is of another Block), that of the
 // root being empty
 const auto size_rows = []( Block * b ) {
  const auto & groups = b->get_dynamic_constraint_groups();
  assert( ! groups.empty() );
  auto list = b->get_dynamic_constraint< FRowConstraint >( groups.size() - 1 );
  assert( list );
  return( list );
  };
 assert( size_rows( &copy )->empty() );
 auto list = size_rows( cunit );
 assert( list->size() == 3 );
 for( auto & row : *list ) {
  assert( row.get_Block() == cunit );
  auto lf = static_cast< LinearFunction * >( row.get_function() );
  for( Block::Index i = 0 ; i < lf->get_num_active_var() ; ++i )
   if( lf->get_active_var( i ) != v )
    assert( lf->get_active_var( i )->get_Block()->get_constraints_weight(
	      cunit ) == 1 );
  }
 assert( coeff_of( copy.mirror_of( &( *rows )[ 0 ] ) , v ) == -1.5 );

 // the rows follow a change of the unit, and go with the size Variable
 ( *box )[ 0 ].set_rhs( 3 , eNoMod );
 assert( copy.mirror_forward_Modification(
   std::make_shared< RowConstraintMod >( &( *box )[ 0 ] ,
					 RowConstraintMod::eChgRHS )
     .get() ,
   eNoMod ) );
 assert( list->size() == 3 );
 bool found = false;
 for( auto & row : *list )
  found |= ( coeff_of( &row , copy.mirror_of( &( *x )[ 0 ] ) ) == 1 ) &&
	   ( coeff_of( &row , v ) == -3 ) && ( row.get_rhs() == 0 ) &&
	   ( row.get_lhs() == -INF );
 assert( found );
 assert( copy.set_size_variable( nullptr , eNoMod ) );
 assert( list->empty() );

 std::cout << "sized mirror of a weighted unit: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A change of the weights of a sub-Block after a compute() [see
 * Block::set_weight()] is followed by the copy [see
 * AbstractBlock::mirror_forward_Modification()]: the copy of the sub-Block
 * takes the new weights and issues a BlockWeightMod of its own, so that a
 * copy solved as the original gives the same value before and after the
 * change, and a sized copy keeps its rows. The copy does not follow when a
 * Solver of it cannot take the change, nor when the sub-Block is copied
 * into an ancestor, whose coefficients carry its weight. */

static void test_mirror_follows_weights( void )
{
 // the unit: 0 <= x <= 1, z in [ 0 , 1 ] by its type, min - x - z, of
 // weight 2, in orig, whose Modification go to father
 ToMirror father;
 auto orig = new AbstractBlock( & father );
 father.add_nested_Block( orig );
 orig->anyone_there( true );
 auto unit = new AbstractBlock( orig );
 auto x = kept( new std::vector< ColVariable >( 2 ) );
 ( *x )[ 0 ].set_type( ColVariable::kNonNegative , eNoMod );
 ( *x )[ 1 ].set_type( ColVariable::kPosUnitary , eNoMod );
 unit->add_static_variable( *x , "x" );
 auto box = kept( new std::vector< BoxConstraint >( 1 ) );
 ( *box )[ 0 ].set_variable( &( *x )[ 0 ] , eNoMod );
 ( *box )[ 0 ].set_lhs( 0 , eNoMod );
 ( *box )[ 0 ].set_rhs( 1 , eNoMod );
 unit->add_static_constraint( *box , "box" );
 auto obj = kept( new FRealObjective( unit , new LinearFunction(
                  { { &( *x )[ 0 ] , -1 } , { &( *x )[ 1 ] , -1 } } ) ) );
 unit->set_objective( obj , eNoMod );
 orig->add_nested_Block( unit );
 unit->set_weight( 2 , eNoMod );

 // a copy, and a copy sized by a ColVariable of another Block, which
 // follows unit through father and is listened to
 AbstractBlock copy;
 copy.mirror( orig );
 AbstractBlock other;
 auto vv = kept( new std::vector< ColVariable >( 1 ) );
 other.add_static_variable( *vv , "v" );
 AbstractBlock sized;
 sized.mirror( orig );
 assert( sized.set_size_variable( &( *vv )[ 0 ] , eNoMod ) );
 auto lst = new WeightListener();
 sized.register_Solver( lst );
 lst->received();
 father.f_copy = & sized;
 father.f_par = eModBlck;
 auto cunit = copy.get_nested_Block( 0 );
 auto sunit = sized.get_nested_Block( 0 );
 const auto & sgroups = sunit->get_dynamic_constraint_groups();
 auto srows = sunit->get_dynamic_constraint< FRowConstraint >(
                                                       sgroups.size() - 1 );
 const auto nrows = srows->size();

 // the optimal value, with a Solver that is there only while it computes
 auto solve = []( Block * b ) {
  auto bs = new BoxSolver();
  b->register_Solver( bs );
  assert( bs->compute() == Solver::kOK );
  const double v = bs->get_ub();
  b->unregister_Solvers( true );
  return( v );
  };
 assert( solve( orig ) == -4 );
 assert( solve( & copy ) == -4 );

 // both weights to 3, the copy issuing one BlockWeightMod
 unit->set_weight( 3 );
 assert( father.f_ok );
 assert( sunit->get_objective_weight() == 3 );
 assert( sunit->get_constraints_weight() == 3 );
 assert( lst->received() == std::vector< int >( 1 , BlockWeightMod::eBoth ) );
 assert( srows->size() == nrows );
 assert( copy.mirror_forward_Modification(
	  std::make_shared< BlockWeightMod >( unit ,
					      BlockWeightMod::eBoth ).get() ) );
 assert( cunit->get_objective_weight() == 3 );
 assert( solve( orig ) == -6 );
 assert( solve( & copy ) == -6 );

 // one weight alone
 unit->set_objective_weight( 5 );
 assert( father.f_ok );
 assert( sunit->get_objective_weight() == 5 );
 assert( sunit->get_constraints_weight() == 3 );
 assert( lst->received() ==
	 std::vector< int >( 1 , BlockWeightMod::eObjective ) );

 // a Solver of the copy that cannot take the change leaves it stale
 copy.register_Solver( new BoxSolver() );
 assert( ! copy.mirror_forward_Modification(
	    std::make_shared< BlockWeightMod >(
	     unit , BlockWeightMod::eObjective ).get() , eModBlck ) );
 assert( cunit->get_objective_weight() == 3 );
 copy.unregister_Solvers( true );

 // a sub-Block copied into its father has no weights of its own
 father.f_copy = nullptr;
 father.f_ok = true;
 orig->anyone_there( false );
 AbstractBlock flat;
 flat.mirror( orig , { 0 } );
 assert( ! flat.mirror_forward_Modification(
	    std::make_shared< BlockWeightMod >(
	     unit , BlockWeightMod::eObjective ).get() ) );

 sized.unregister_Solvers( true );
 std::cout << "mirror follows the weights: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The copy of a row whose Function is a QuadFunction is a QuadFunction with
 * the same off-diagonal terms, hence the same value at the same point. */

static void test_mirror_of_a_QuadFunction( void )
{
 AbstractBlock orig;
 auto x = kept( new std::vector< ColVariable >( 2 ) );
 orig.add_static_variable( *x , "x" );
 auto rows = kept( new std::vector< FRowConstraint >( 1 ) );
 (*rows)[ 0 ].set_function( new QuadFunction(
                   { { & (*x)[ 0 ] , 1 , 2 } , { & (*x)[ 1 ] , 3 , 4 } } ,
                   { { 1 , 0 , 5 } } , 6 ) , eNoMod );
 (*rows)[ 0 ].set_lhs( - Inf< double >() , eNoMod );
 (*rows)[ 0 ].set_rhs( 100 , eNoMod );
 orig.add_static_constraint( *rows , "r" );

 AbstractBlock copy;
 copy.mirror( & orig );
 assert( copy.get_mirror_issues().empty() );
 auto crow = dynamic_cast< FRowConstraint * >(
                                         copy.mirror_of( & (*rows)[ 0 ] ) );
 assert( crow );
 auto cqf = dynamic_cast< QuadFunction * >( crow->get_function() );
 assert( cqf );

 auto oqf = static_cast< QuadFunction * >( (*rows)[ 0 ].get_function() );
 for( const auto & [ v0 , v1 ] : { std::pair( 1.0 , 2.0 ) ,
                                  std::pair( -3.0 , 0.5 ) } ) {
  (*x)[ 0 ].set_value( v0 );
  (*x)[ 1 ].set_value( v1 );
  copy.mirror_of( & (*x)[ 0 ] )->set_value( v0 );
  copy.mirror_of( & (*x)[ 1 ] )->set_value( v1 );
  oqf->compute( true );
  cqf->compute( true );
  assert( std::abs( oqf->get_value() - cqf->get_value() ) <= 1e-12 );
  }

 std::cout << "mirror of a QuadFunction: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The edges of add_dynamic_*() and remove_dynamic_*(), for Variable and for
 * Constraint alike: adding nothing, adding to an empty list, a Range that is
 * empty (anywhere, even reversed or on an empty list), one to the end, one
 * that covers everything and one past the end (which, unlike the Range of a
 * LinearFunction, is refused rather than cut), an empty Subset (which means
 * "all of them"), an unordered one, an unordered one that is contiguous
 * (hence a Range), one that names every element and one with an index out
 * of the list. What is checked is the list, the Block and the group of the
 * elements, the size of the group, and the BlockModAdd / BlockModRmvRngd /
 * BlockModRmvSbst the Block is sent under eModBlck, which is sent whether or
 * not a Solver is listening. */

/// an AbstractBlock that records every Modification it is sent

class RecBlock : public AbstractBlock
{
 public:

 void add_Modification( sp_Mod mod , ChnlName chnl = 0 ) override {
  v_seen.push_back( mod );
  AbstractBlock::add_Modification( mod , chnl );
  }

 Lst_sp_Mod v_seen;  ///< what the Block has been sent, in order
 };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
/// the one Modification the Block has been sent, as a T, the record emptied

template< class T >
static std::shared_ptr< T > take( RecBlock * b )
{
 assert( b->v_seen.size() == 1 );
 auto mod = std::dynamic_pointer_cast< T >( b->v_seen.front() );
 assert( mod );
 b->v_seen.clear();
 return( mod );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
/// the addresses of the elements of a list, in order

template< class T >
static std::vector< const T * > addrs( const std::list< T > & l )
{
 std::vector< const T * > rv;
 for( const auto & el : l )
  rv.push_back( & el );
 return( rv );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
/// the elements of v in the given positions

template< class T >
static std::vector< const T * > pick( const std::vector< const T * > & v ,
				      std::initializer_list< Block::Index >
				      pos )
{
 std::vector< const T * > rv;
 for( auto i : pos )
  rv.push_back( v[ i ] );
 return( rv );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
// what tells Variable from Constraint, for the template below

template< class T >
static void add_d( Block * b , std::list< T > & l , std::list< T > & n ,
		   ModParam iM = eModBlck )
{
 if constexpr( std::is_base_of_v< Variable , T > )
  b->add_dynamic_variables( l , n , iM );
 else
  b->add_dynamic_constraints( l , n , iM );
 }

template< class T >
static void rmv_d( Block * b , std::list< T > & l , Block::Range range ,
		   ModParam iM = eModBlck )
{
 if constexpr( std::is_base_of_v< Variable , T > )
  b->remove_dynamic_variables( l , range , iM , iM );
 else
  b->remove_dynamic_constraints( l , range , iM );
 }

template< class T >
static void rmv_d( Block * b , std::list< T > & l , Block::Subset && nms ,
		   bool ordered , ModParam iM = eModBlck )
{
 if constexpr( std::is_base_of_v< Variable , T > )
  b->remove_dynamic_variables( l , std::move( nms ) , ordered , iM , iM );
 else
  b->remove_dynamic_constraints( l , std::move( nms ) , ordered , iM );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

template< class T >
static void test_dynamic_edges_of( RecBlock * b , std::list< T > & l ,
				   const BaseGroup * group )
{
 using Range = Block::Range;
 using Subset = Block::Subset;
 static constexpr bool isvar = std::is_base_of_v< Variable , T >;

 // the list with n new elements, nothing recorded, their addresses
 auto fill = [ b , & l ]( Block::Index n ) {
  rmv_d( b , l , Subset() , false , eNoMod );
  std::list< T > nl( n );
  add_d( b , l , nl , eNoMod );
  b->v_seen.clear();
  return( addrs( l ) );
  };

 // a removal that leaves the positions left of the old list and sends a
 // BlockModRmvRngd with the Range, or a BlockModRmvSbst with the Subset if
 // the Range is empty, carrying the elements in the positions gone
 auto removed = [ b , & l ]( const std::vector< const T * > & old ,
			     std::initializer_list< Block::Index > left ,
			     std::initializer_list< Block::Index > gone ,
			     Range range , const Subset & subset ) {
  assert( addrs( l ) == pick( old , left ) );
  if( range.second > range.first ) {
   auto mod = take< BlockModRmvRngd< T > >( b );
   assert( & mod->whc() == & l );
   assert( ( ! mod->is_added() ) && ( mod->is_variable() == isvar ) );
   assert( mod->range() == range );
   assert( addrs( mod->removed() ) == pick( old , gone ) );
   }
  else {
   auto mod = take< BlockModRmvSbst< T > >( b );
   assert( & mod->whc() == & l );
   assert( ( ! mod->is_added() ) && ( mod->is_variable() == isvar ) );
   assert( mod->subset() == subset );
   assert( addrs( mod->removed() ) == pick( old , gone ) );
   }
  };

 const Range NR( 0 , 0 );  // not a Range: a Subset is expected

 // ---- adding -------------------------------------------------------------

 {                              // nothing, to a list with something in it
  auto old = fill( 2 );
  std::list< T > nl;
  add_d( b , l , nl );
  assert( addrs( l ) == old );
  assert( b->v_seen.empty() );
 }
 {                              // nothing to nothing
  fill( 0 );
  std::list< T > nl;
  add_d( b , l , nl );
  assert( l.empty() && b->v_seen.empty() );
 }
 {                              // to an empty list, then to a non-empty one
  fill( 0 );
  for( Block::Index first : { 0 , 3 } ) {
   std::list< T > nl( 3 );
   auto want = addrs( nl );
   add_d( b , l , nl );
   assert( nl.empty() );        // spliced, not copied
   assert( l.size() == first + 3 );
   auto now = addrs( l );
   assert( std::equal( want.begin() , want.end() , now.begin() + first ) );
   for( const auto & el : l ) {
    assert( el.get_Block() == b );
    assert( el.get_Group() == group );
    }
   assert( group->get_num_elements() == first + 3 );

   auto mod = take< BlockModAdd< T > >( b );
   assert( & mod->whc() == & l );
   assert( mod->is_added() && ( mod->is_variable() == isvar ) );
   assert( mod->first() == first );
   assert( mod->added().size() == 3 );
   for( Block::Index k = 0 ; k < 3 ; ++k )
    assert( mod->added()[ k ] == want[ k ] );
   }
 }

 // ---- removing by Range --------------------------------------------------

 {                              // empty, anywhere: nothing, and no throw
  auto old = fill( 3 );
  rmv_d( b , l , Range( 1 , 1 ) );
  rmv_d( b , l , Range( 3 , 3 ) );
  rmv_d( b , l , Range( 2 , 1 ) );       // reversed
  rmv_d( b , l , Range( 7 , 7 ) );       // past the end, but empty
  assert( addrs( l ) == old );
  assert( b->v_seen.empty() );
  fill( 0 );
  rmv_d( b , l , Range( 0 , 0 ) );       // on an empty list
  assert( l.empty() && b->v_seen.empty() );
 }
 {                              // to the end
  auto old = fill( 3 );
  rmv_d( b , l , Range( 1 , 3 ) );
  removed( old , { 0 } , { 1 , 2 } , Range( 1 , 3 ) , {} );
  assert( group->get_num_elements() == 1 );
 }
 {                              // all: said with an empty Subset
  auto old = fill( 3 );
  rmv_d( b , l , Range( 0 , 3 ) );
  removed( old , {} , { 0 , 1 , 2 } , NR , {} );
  assert( group->get_num_elements() == 0 );
 }
 {                              // past the end: refused, nothing done
  auto old = fill( 3 );
  bool thrown = false;
  try { rmv_d( b , l , Range( 1 , 4 ) ); }
  catch( const std::invalid_argument & ) { thrown = true; }
  assert( thrown );
  assert( addrs( l ) == old );
  assert( b->v_seen.empty() );
 }
 {                              // anything but nothing from an empty list
  fill( 0 );
  bool thrown = false;
  try { rmv_d( b , l , Range( 0 , 1 ) ); }
  catch( const std::invalid_argument & ) { thrown = true; }
  assert( thrown );
  assert( b->v_seen.empty() );
 }
 {                              // silently: done, and nothing sent
  auto old = fill( 3 );
  rmv_d( b , l , Range( 0 , 2 ) , eNoMod );
  assert( addrs( l ) == pick( old , { 2 } ) );
  assert( b->v_seen.empty() );
 }

 // ---- removing by Subset -------------------------------------------------

 {                              // empty: all of them
  auto old = fill( 3 );
  rmv_d( b , l , Subset() , true );
  removed( old , {} , { 0 , 1 , 2 } , NR , {} );
 }
 {                              // empty, on an empty list: nothing
  fill( 0 );
  rmv_d( b , l , Subset() , false );
  assert( l.empty() && b->v_seen.empty() );
 }
 {                              // unordered: ordered inside
  auto old = fill( 4 );
  rmv_d( b , l , Subset( { 3 , 0 } ) , false );
  removed( old , { 1 , 2 } , { 0 , 3 } , NR , { 0 , 3 } );
  assert( group->get_num_elements() == 2 );
 }
 {                              // unordered and contiguous: a Range
  auto old = fill( 4 );
  rmv_d( b , l , Subset( { 2 , 1 } ) , false );
  removed( old , { 0 , 3 } , { 1 , 2 } , Range( 1 , 3 ) , {} );
 }
 {                              // one element, the last one
  auto old = fill( 4 );
  rmv_d( b , l , Subset( { 3 } ) , true );
  removed( old , { 0 , 1 , 2 } , { 3 } , Range( 3 , 4 ) , {} );
 }
 {                              // every one by name: all of them
  auto old = fill( 3 );
  rmv_d( b , l , Subset( { 2 , 0 , 1 } ) , false );
  removed( old , {} , { 0 , 1 , 2 } , NR , {} );
 }
 {                              // an index out of the list: refused
  auto old = fill( 4 );
  bool thrown = false;
  try { rmv_d( b , l , Subset( { 4 , 0 } ) , false ); }
  catch( const std::invalid_argument & ) { thrown = true; }
  assert( thrown );
  assert( addrs( l ) == old );
  assert( b->v_seen.empty() );
 }
 {                              // anything but "all" from an empty list
  fill( 0 );
  bool thrown = false;
  try { rmv_d( b , l , Subset( { 0 } ) , true ); }
  catch( const std::invalid_argument & ) { thrown = true; }
  assert( thrown );
  assert( b->v_seen.empty() );
 }
 {                              // silently: done, and nothing sent
  auto old = fill( 4 );
  rmv_d( b , l , Subset( { 3 , 1 } ) , false , eNoMod );
  assert( addrs( l ) == pick( old , { 0 , 2 } ) );
  assert( b->v_seen.empty() );
 }

 fill( 0 );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

static void test_dynamic_edges( void )
{
 auto b = new RecBlock;

 // one list of Variable and one of Constraint
 auto vars = kept( new std::list< ColVariable > );
 b->add_dynamic_variable( *vars , "y" );
 auto rows = kept( new std::list< FRowConstraint > );
 b->add_dynamic_constraint( *rows , "c" );

 test_dynamic_edges_of( b , *vars ,
			b->get_dynamic_variable_groups().back().get() );
 test_dynamic_edges_of( b , *rows ,
			b->get_dynamic_constraint_groups().back().get() );

 // ---- a vector of lists: one group, a list per cell ----------------------

 auto cells = kept( new std::vector< std::list< ColVariable > >( 3 ) );
 b->add_dynamic_variable( *cells , "z" );
 const auto group = b->get_dynamic_variable_groups().back().get();
 assert( group->get_num_elements() == 0 );
 {
  std::list< ColVariable > nl( 2 );
  b->add_dynamic_variables( ( *cells )[ 1 ] , nl );
  auto mod = take< BlockModAdd< ColVariable > >( b );
  assert( & mod->whc() == & ( *cells )[ 1 ] );
  assert( mod->first() == 0 );         // the position in its own list
 }
 {
  std::list< ColVariable > nl( 1 );
  b->add_dynamic_variables( ( *cells )[ 2 ] , nl );
  b->v_seen.clear();
 }
 assert( ( *cells )[ 0 ].empty() );
 assert( group->get_num_elements() == 3 );
 for( auto & cell : *cells )
  for( auto & v : cell )
   assert( ( v.get_Block() == b ) && ( v.get_Group() == group ) );

 // removing from one cell leaves the others alone
 b->remove_dynamic_variables( ( *cells )[ 1 ] , Block::Subset() );
 assert( ( *cells )[ 1 ].empty() && ( ( *cells )[ 2 ].size() == 1 ) );
 assert( group->get_num_elements() == 1 );
 assert( take< BlockModRmvSbst< ColVariable > >( b )->subset().empty() );

 // ---- what goes away leaves the stuff it was in --------------------------

 auto x = kept( new std::vector< ColVariable >( 1 ) );
 b->add_static_variable( *x , "x" );
 for( ModParam iM : { eNoMod , eModBlck } ) {
  // a dynamic Constraint on a static Variable: removing the Constraint
  // takes it off the active stuff of the Variable
  std::list< FRowConstraint > nl( 2 );
  for( auto & r : nl )
   r.set_function( new LinearFunction( { { & ( *x )[ 0 ] , 1.0 } } ) ,
		   eNoMod );
  b->add_dynamic_constraints( *rows , nl , eNoMod );
  assert( ( *x )[ 0 ].get_num_active() == 2 );
  b->remove_dynamic_constraints( *rows , Block::Range( 0 , 1 ) , iM );
  assert( ( *x )[ 0 ].get_num_active() == 1 );
  b->remove_dynamic_constraints( *rows , Block::Subset() , false , iM );
  assert( ( *x )[ 0 ].get_num_active() == 0 );
  assert( rows->empty() );
  b->v_seen.clear();
  }

 {
  // a dynamic Variable in a static Constraint: removing the Variable takes
  // it off the Function of the Constraint
  std::list< ColVariable > nl( 2 );
  b->add_dynamic_variables( *vars , nl , eNoMod );
  auto c = kept( new std::vector< FRowConstraint >( 1 ) );
  LinearFunction::v_coeff_pair p;
  for( auto & v : *vars )
   p.push_back( { & v , 1.0 } );
  ( *c )[ 0 ].set_function( new LinearFunction( std::move( p ) ) , eNoMod );
  b->add_static_constraint( *c , "k" );
  assert( ( *c )[ 0 ].get_function()->get_num_active_var() == 2 );
  b->remove_dynamic_variables( *vars , Block::Range( 1 , 2 ) , eModBlck ,
			       eNoMod );
  assert( ( *c )[ 0 ].get_function()->get_num_active_var() == 1 );
  assert( ( *c )[ 0 ].get_function()->get_active_var( 0 ) ==
	  & vars->front() );
  b->remove_dynamic_variables( *vars , Block::Subset() , false , eNoMod ,
			       eNoMod );
  assert( ( *c )[ 0 ].get_function()->get_num_active_var() == 0 );
  b->v_seen.clear();
 }

 delete b;
 }

/*--------------------------------------------------------------------------*/
/*---------------------------- THE DUAL R3 Block ---------------------------*/
/*--------------------------------------------------------------------------*/

/// the dual of \p b [see AbstractBlock::get_R3_Block()], nullptr if none

static AbstractBlock * dual_of( AbstractBlock & b , Block * base = nullptr )
{
 SimpleConfiguration< int > cfg( AbstractBlock::kDualR3B );
 return( static_cast< AbstractBlock * >( b.get_R3_Block( & cfg , base ) ) );
 }

/*--------------------------------------------------------------------------*/
/// the i-th ColVariable, or FRowConstraint, of the only group of the dual

static ColVariable & y_of( AbstractBlock * d , Block::Index i )
{
 return( * d->get_static_variable_groups()[ 0 ]->get_as< ColVariable >( i ) );
 }

static FRowConstraint & x_of( AbstractBlock * d , Block::Index j )
{
 return( * d->get_static_constraint_groups()[ 0 ]->get_as<
                                                    FRowConstraint >( j ) );
 }

/*--------------------------------------------------------------------------*/
/// the value of the Objective of \p b with its current solution

static double value_of( Block * b )
{
 auto obj = static_cast< FRealObjective * >( b->get_objective() );
 obj->compute();
 return( obj->value() );
 }

/*--------------------------------------------------------------------------*/
/// whether the solution of \p b is feasible, with an absolute tolerance

static bool dual_feasible( AbstractBlock * b )
{
 SimpleConfiguration< std::pair< double , int > > tol( { 1e-9 , 0 } );
 return( b->is_feasible( false , & tol ) );
 }

/*--------------------------------------------------------------------------*/

/* The dual of an empty AbstractBlock is an empty maximization knowing what
 * it is the dual of, and the solution goes both ways with nothing to move;
 * any other Configuration gives what Block gives, i.e., nothing for a Block
 * with no sub-Block and no base. */

static void test_dual_of_an_empty_Block( void )
{
 AbstractBlock primal;
 assert( ! primal.get_R3_Block() );
 SimpleConfiguration< int > other( 0 );
 assert( ! primal.get_R3_Block( & other ) );

 auto dual = dual_of( primal );
 assert( dual && ( dual->get_dualized() == & primal ) );
 assert( dual->get_static_variable_groups().size() == 1 );
 assert( dual->get_static_variable_groups()[ 0 ]->get_num_elements() == 0 );
 assert( dual->get_static_constraint_groups().size() == 1 );
 assert( dual->get_static_constraint_groups()[ 0 ]->get_num_elements() == 0 );
 assert( dual->get_objective()->get_sense() == Objective::eMax );
 assert( value_of( dual ) == 0 );
 primal.map_forward_solution( dual );
 primal.map_back_solution( dual );

 // the dual goes into an empty base, not into one that is not
 AbstractBlock base;
 assert( dual_of( primal , & base ) == & base );
 assert( base.get_dualized() == & primal );
 bool refused = false;
 try { dual_of( primal , dual ); }
 catch( const std::invalid_argument & ) { refused = true; }
 assert( refused );

 delete dual;
 std::cout << "dual of an empty Block: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A small LP with an equality, a ranged row, a row with one side, a free,
 * a non-negative, a bounded and a fixed column:
 *
 *   min  x0 + 2 x1 - x2 + 4 x3 + 3
 *        x0 + x1 = 2 , -1 <= x1 - x2 <= 1 , x0 + x2 + x3 >= 2 , x2 <= 3 ,
 *        x0 >= 0 , x1 free , x2 free , x3 = 1
 *
 * whose optimal value is 8, at x = ( 2 , 0 , 1 , 1 ) with the multipliers
 * y = ( 1 , 1 , 0 , 0 ) of the four rows (and 0 for x0 >= 0, 4 for x3 = 1),
 * i.e., the dual values - y with the sign convention of RowConstraint. The
 * dual is checked by construction (its sizes, coefficients and signs), by
 * the solution mapped to it, which has to be feasible and of the same
 * value (strong duality), and by the solution mapped back. With the
 * Objective negated and maximized all signs swap, and the value is -8. */

static void test_dual_of_an_LP( int sense )
{
 const double INF = Inf< double >();
 const double s = ( sense == Objective::eMin ) ? 1 : -1;
 AbstractBlock primal;

 auto x = kept( new std::vector< ColVariable >( 4 ) );
 (*x)[ 0 ].set_type( ColVariable::kNonNegative , eNoMod );
 (*x)[ 3 ].set_value( 1 );
 (*x)[ 3 ].is_fixed( true , eNoMod );
 primal.add_static_variable( *x , "x" );
 for( auto & v : *x )
  v.set_Block( & primal );

 auto rows = kept( new std::vector< FRowConstraint >( 3 ) );
 auto row = [ & ]( int i , LinearFunction::v_coeff_pair && t , double l ,
                   double u ) {
  (*rows)[ i ].set_function( new LinearFunction( std::move( t ) ) , eNoMod );
  (*rows)[ i ].set_lhs( l , eNoMod );
  (*rows)[ i ].set_rhs( u , eNoMod );
  };
 row( 0 , { { & (*x)[ 0 ] , 1 } , { & (*x)[ 1 ] , 1 } } , 2 , 2 );
 row( 1 , { { & (*x)[ 1 ] , 1 } , { & (*x)[ 2 ] , -1 } } , -1 , 1 );
 row( 2 , { { & (*x)[ 0 ] , 1 } , { & (*x)[ 2 ] , 1 } , { & (*x)[ 3 ] , 1 } } ,
      2 , INF );
 primal.add_static_constraint( *rows , "r" );

 auto ub = kept( new std::vector< UBConstraint >( 1 ) );
 (*ub)[ 0 ].set_variable( & (*x)[ 2 ] , eNoMod );
 (*ub)[ 0 ].set_rhs( 3 , eNoMod );
 primal.add_static_constraint( *ub , "ub" );

 auto obj = kept( new FRealObjective( & primal , new LinearFunction(
		  { { & (*x)[ 0 ] , s } , { & (*x)[ 1 ] , 2 * s } ,
		    { & (*x)[ 2 ] , - s } , { & (*x)[ 3 ] , 4 * s } } ,
		  3 * s ) ) );
 obj->set_sense( sense , eNoMod );
 primal.set_objective( obj , eNoMod );

 auto dual = dual_of( primal );
 assert( dual->get_dualized() == & primal );
 assert( dual->get_objective()->get_sense() == - sense );

 // one dual Variable for r0, two for r1, one each for r2, x2 <= 3, x0 >= 0
 // and x3 = 1, none for the free x1 and x2; one row per column
 assert( dual->get_static_variable_groups()[ 0 ]->get_num_elements() == 7 );
 assert( dual->get_static_constraint_groups()[ 0 ]->get_num_elements() ==
	 4 );
 const auto lo = ( sense == Objective::eMin ) ? ColVariable::kNonNegative
                                              : ColVariable::kNonPositive;
 const auto up = ( sense == Objective::eMin ) ? ColVariable::kNonPositive
                                              : ColVariable::kNonNegative;
 const std::vector< int > types = {
  ColVariable::kContinuous , lo , up , lo , up , lo , ColVariable::kContinuous
  };
 for( Block::Index k = 0 ; k < types.size() ; ++k )
  assert( int( y_of( dual , k ).get_type() ) == types[ k ] );

 // the row of x2: - w1 - z1 + w2 + z_ub = - c2
 auto & r2 = x_of( dual , 2 );
 assert( ( r2.get_lhs() == - s ) && ( r2.get_rhs() == - s ) );
 const LinearFunction::v_coeff_pair expected = {
  { & y_of( dual , 1 ) , -1 } , { & y_of( dual , 2 ) , -1 } ,
  { & y_of( dual , 3 ) , 1 } , { & y_of( dual , 4 ) , 1 } };
 assert( static_cast< const LinearFunction * >( r2.get_function()
					      )->get_v_var() == expected );

 // the optimal solution of (P), mapped forward, is optimal for (D)
 (*x)[ 0 ].set_value( 2 );
 (*x)[ 1 ].set_value( 0 );
 (*x)[ 2 ].set_value( 1 );
 const std::vector< double > d = { - s , - s , 0 };
 for( int i = 0 ; i < 3 ; ++i )
  (*rows)[ i ].set_dual( d[ i ] );
 (*ub)[ 0 ].set_dual( 0 );
 assert( std::abs( value_of( & primal ) - 8 * s ) < 1e-12 );

 primal.map_forward_solution( dual );
 const std::vector< double > yv = { s , s , 0 , 0 , 0 , 0 , 4 * s };
 for( Block::Index k = 0 ; k < yv.size() ; ++k )
  assert( std::abs( y_of( dual , k ).get_value() - yv[ k ] ) < 1e-12 );
 assert( dual_feasible( dual ) );
 assert( std::abs( value_of( dual ) - 8 * s ) < 1e-12 );
 for( Block::Index j = 0 ; j < 4 ; ++j )
  assert( x_of( dual , j ).get_dual() == - (*x)[ j ].get_value() );

 // and comes back as it was
 for( int i = 0 ; i < 3 ; ++i )
  (*rows)[ i ].set_dual( 7 );
 (*ub)[ 0 ].set_dual( 7 );
 for( int j = 0 ; j < 3 ; ++j )
  (*x)[ j ].set_value( 7 );
 primal.map_back_solution( dual );
 for( int i = 0 ; i < 3 ; ++i )
  assert( (*rows)[ i ].get_dual() == d[ i ] );
 assert( (*ub)[ 0 ].get_dual() == 0 );
 assert( ( (*x)[ 0 ].get_value() == 2 ) && ( (*x)[ 1 ].get_value() == 0 ) &&
	 ( (*x)[ 2 ].get_value() == 1 ) && ( (*x)[ 3 ].get_value() == 1 ) );

 // the dual of the dual is an LP as well, of the opposite sense
 auto dual2 = dual_of( *dual );
 assert( dual2->get_dualized() == dual );
 assert( dual2->get_objective()->get_sense() == sense );
 assert( dual2->get_static_constraint_groups()[ 0 ]->get_num_elements() ==
	 7 );

 delete dual2;
 delete dual;
 std::cout << "dual of an LP, "
	   << ( sense == Objective::eMin ? "min" : "max" ) << ": OK"
	   << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The dual of a Block with a sub-Block is that of the whole subtree, the
 * Objective of the sub-Block being multiplied by its weight:
 *
 *   min 3 x + 2 u , x + u >= 1 , x >= 0 , u >= 0
 *
 * with u and the Objective u (of weight 2) in the sub-Block has value 2 at
 * ( 0 , 1 ), with multiplier 2, and the dual max y , y <= 3 , y <= 2 has
 * the same value. */

static void test_dual_of_a_tree( void )
{
 const double INF = Inf< double >();
 AbstractBlock root;
 auto sub = new AbstractBlock( & root );
 root.add_nested_Block( sub );
 sub->set_objective_weight( 2 , eNoMod );

 auto x = kept( new std::vector< ColVariable >( 1 ) );
 (*x)[ 0 ].set_type( ColVariable::kNonNegative , eNoMod );
 root.add_static_variable( *x , "x" );
 (*x)[ 0 ].set_Block( & root );
 auto u = kept( new std::vector< ColVariable >( 1 ) );
 (*u)[ 0 ].set_type( ColVariable::kNonNegative , eNoMod );
 sub->add_static_variable( *u , "u" );
 (*u)[ 0 ].set_Block( sub );

 auto rows = kept( new std::vector< FRowConstraint >( 1 ) );
 (*rows)[ 0 ].set_function( sum_of( { & (*x)[ 0 ] , & (*u)[ 0 ] } ) ,
			    eNoMod );
 (*rows)[ 0 ].set_lhs( 1 , eNoMod );
 (*rows)[ 0 ].set_rhs( INF , eNoMod );
 root.add_static_constraint( *rows , "r" );

 auto ro = kept( new FRealObjective( & root , new LinearFunction(
		 { { & (*x)[ 0 ] , 3 } } ) ) );
 root.set_objective( ro , eNoMod );
 auto so = kept( new FRealObjective( sub , new LinearFunction(
		 { { & (*u)[ 0 ] , 1 } } ) ) );
 sub->set_objective( so , eNoMod );

 auto dual = dual_of( root );
 assert( dual->get_static_variable_groups()[ 0 ]->get_num_elements() == 3 );
 assert( x_of( dual , 0 ).get_rhs() == 3 );
 assert( x_of( dual , 1 ).get_rhs() == 2 );

 (*x)[ 0 ].set_value( 0 );
 (*u)[ 0 ].set_value( 1 );
 (*rows)[ 0 ].set_dual( -2 );
 root.map_forward_solution( dual );
 assert( dual_feasible( dual ) );
 assert( std::abs( value_of( dual ) - 2 ) < 1e-12 );
 assert( ( y_of( dual , 1 ).get_value() == 1 ) &&
	 ( y_of( dual , 2 ).get_value() == 0 ) );

 // a sub-Block that minimizes when the root maximizes has no LP dual
 ro->set_sense( Objective::eMax , eNoMod );
 bool refused = false;
 try { dual_of( root ); }
 catch( const std::logic_error & ) { refused = true; }
 assert( refused );
 ro->set_sense( Objective::eMin , eNoMod );

 // nor has one with an integer ColVariable
 (*u)[ 0 ].set_type( ColVariable::kNatural , eNoMod );
 refused = false;
 try { dual_of( root ); }
 catch( const std::logic_error & ) { refused = true; }
 assert( refused );
 (*u)[ 0 ].set_type( ColVariable::kNonNegative , eNoMod );

 delete dual;
 std::cout << "dual of a tree: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* What is not a Linear Program has no LP dual, and nothing is made: a
 * quadratic Objective, a quadratic row. */

static void test_dual_refusals( void )
{
 auto refuses = []( AbstractBlock & b ) {
  try { delete dual_of( b ); }
  catch( const std::logic_error & ) { return( true ); }
  return( false );
  };

 AbstractBlock primal;
 auto x = kept( new std::vector< ColVariable >( 1 ) );
 primal.add_static_variable( *x , "x" );
 (*x)[ 0 ].set_Block( & primal );

 auto obj = kept( new FRealObjective( & primal , new DQuadFunction(
		  { { & (*x)[ 0 ] , 1 , 1 } } ) ) );
 primal.set_objective( obj , eNoMod );
 assert( refuses( primal ) );
 primal.reset_objective();

 // with no Objective it is a feasibility problem, whose dual is fine
 assert( ! refuses( primal ) );

 auto q = kept( new std::vector< FRowConstraint >( 1 ) );
 (*q)[ 0 ].set_function( new DQuadFunction( { { & (*x)[ 0 ] , 0 , 1 } } ) ,
			 eNoMod );
 (*q)[ 0 ].set_rhs( 1 , eNoMod );
 primal.add_static_constraint( *q , "q" );
 assert( refuses( primal ) );
 primal.reset_static_constraints();

 std::cout << "dual refusals: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* A Variable outside of the subtree is a constant of (P), with the value it
 * has when the dual is made:
 *
 *   min x + 2 v , x + v >= 5 , x >= 0
 *
 * with v = 3 in another Block is min x + 6 , x >= 2, of value 8 at x = 2
 * with multiplier 1, and the dual max 2 w + 6 , w + w' = 1 , w , w' >= 0
 * has the same value; a later change of v is not followed. */

static void test_dual_with_an_outside_Variable( void )
{
 const double INF = Inf< double >();
 AbstractBlock primal;
 auto x = kept( new std::vector< ColVariable >( 1 ) );
 (*x)[ 0 ].set_type( ColVariable::kNonNegative , eNoMod );
 primal.add_static_variable( *x , "x" );
 (*x)[ 0 ].set_Block( & primal );

 AbstractBlock other;
 auto v = kept( new std::vector< ColVariable >( 1 ) );
 other.add_static_variable( *v , "v" );
 (*v)[ 0 ].set_Block( & other );
 (*v)[ 0 ].set_value( 3 );

 auto r = kept( new std::vector< FRowConstraint >( 1 ) );
 (*r)[ 0 ].set_function( sum_of( { & (*x)[ 0 ] , & (*v)[ 0 ] } ) , eNoMod );
 (*r)[ 0 ].set_lhs( 5 , eNoMod );
 (*r)[ 0 ].set_rhs( INF , eNoMod );
 primal.add_static_constraint( *r , "r" );
 auto obj = kept( new FRealObjective( & primal , new LinearFunction(
		  { { & (*x)[ 0 ] , 1 } , { & (*v)[ 0 ] , 2 } } ) ) );
 primal.set_objective( obj , eNoMod );

 auto dual = dual_of( primal );
 assert( dual->get_static_variable_groups()[ 0 ]->get_num_elements() == 2 );
 assert( dual->get_static_constraint_groups()[ 0 ]->get_num_elements() ==
	 1 );

 (*x)[ 0 ].set_value( 2 );
 (*r)[ 0 ].set_dual( -1 );
 assert( std::abs( value_of( & primal ) - 8 ) < 1e-12 );
 primal.map_forward_solution( dual );
 assert( dual_feasible( dual ) );
 assert( std::abs( value_of( dual ) - 8 ) < 1e-12 );

 (*x)[ 0 ].set_value( 7 );
 primal.map_back_solution( dual );
 assert( ( (*x)[ 0 ].get_value() == 2 ) && ( (*r)[ 0 ].get_dual() == -1 ) );

 (*v)[ 0 ].set_value( 4 );
 assert( std::abs( value_of( dual ) - 8 ) < 1e-12 );

 delete dual;
 std::cout << "dual with an outside Variable: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

/* The dual follows the changes of the costs and of the sides of
 *
 *   min x0 + 2 x1 , x0 + x1 >= 2 , -1 <= x0 - x1 <= 1 , x0 <= 3 ,
 *       x0 , x1 >= 0
 *
 * whose optimal value is 2.5 at ( 1.5 , 0.5 ) with the multipliers
 * ( 1.5 , -0.5 , 0 ) of the rows; with the cost 3 of x1 and the constant 1
 * it is 4 at the same point with ( 2 , -1 , 0 ), and with the rows
 * x0 + x1 + 1 >= 5 , -1 <= x0 - x1 <= 0 , x0 <= 5 it is 9 at ( 2 , 2 ) with
 * the same multipliers, also when the second row becomes an equality. The
 * Modification are mapped as they come, and after each change the optimal
 * solution of (P), mapped forward, is feasible for (D) and of the same
 * value. What is not mapped is told by false: a side that becomes finite,
 * an equality that becomes a range, a coefficient of a row. */

static void test_dual_follows_changes( void )
{
 const double INF = Inf< double >();
 AbstractBlock primal;
 auto x = kept( new std::vector< ColVariable >( 2 ) );
 for( auto & v : *x ) {
  v.set_type( ColVariable::kNonNegative , eNoMod );
  v.set_Block( & primal );
  }
 primal.add_static_variable( *x , "x" );

 auto rows = kept( new std::vector< FRowConstraint >( 2 ) );
 (*rows)[ 0 ].set_function( new LinearFunction(
		  { { & (*x)[ 0 ] , 1 } , { & (*x)[ 1 ] , 1 } } ) , eNoMod );
 (*rows)[ 0 ].set_lhs( 2 , eNoMod );
 (*rows)[ 0 ].set_rhs( INF , eNoMod );
 (*rows)[ 1 ].set_function( new LinearFunction(
		  { { & (*x)[ 0 ] , 1 } , { & (*x)[ 1 ] , -1 } } ) , eNoMod );
 (*rows)[ 1 ].set_lhs( -1 , eNoMod );
 (*rows)[ 1 ].set_rhs( 1 , eNoMod );
 primal.add_static_constraint( *rows , "r" );
 auto ub = kept( new std::vector< UBConstraint >( 1 ) );
 (*ub)[ 0 ].set_variable( & (*x)[ 0 ] , eNoMod );
 (*ub)[ 0 ].set_rhs( 3 , eNoMod );
 primal.add_static_constraint( *ub , "ub" );

 auto lf = new LinearFunction( { { & (*x)[ 0 ] , 1 } , { & (*x)[ 1 ] , 2 } } );
 auto obj = kept( new FRealObjective( & primal , lf ) );
 primal.set_objective( obj , eNoMod );

 auto dual = dual_of( primal );

 // the Modification of (P) are collected, and mapped to (D)
 auto fake = new FakeSolver();
 primal.register_Solver( fake );
 auto mapped = [ & ]() {
  bool all = true;
  auto & mods = fake->get_Modification_list();
  for( const auto & mod : mods )
   all = primal.map_forward_Modification( dual , mod.get() ) && all;
  mods.clear();
  return( all );
  };

 // the optimal solution of (P) is mapped to (D), of the same value
 auto optimal = [ & ]( double x0 , double x1 , double y0 , double y1 ,
		       double value ) {
  (*x)[ 0 ].set_value( x0 );
  (*x)[ 1 ].set_value( x1 );
  (*rows)[ 0 ].set_dual( - y0 );
  (*rows)[ 1 ].set_dual( - y1 );
  (*ub)[ 0 ].set_dual( 0 );
  assert( std::abs( value_of( & primal ) - value ) < 1e-12 );
  primal.map_forward_solution( dual );
  assert( dual_feasible( dual ) );
  assert( std::abs( value_of( dual ) - value ) < 1e-12 );
  };

 optimal( 1.5 , 0.5 , 1.5 , -0.5 , 2.5 );

 // the costs: a coefficient and the constant
 lf->modify_coefficient( 1 , 3 );
 lf->set_constant_term( 1 );
 assert( mapped() );
 assert( x_of( dual , 1 ).get_rhs() == 3 );
 optimal( 1.5 , 0.5 , 2 , -1 , 4 );

 // the sides, the constant of a row and the bound of a OneVarConstraint
 (*rows)[ 0 ].set_lhs( 5 );
 static_cast< LinearFunction * >( (*rows)[ 0 ].get_function()
				  )->set_constant_term( 1 );
 (*rows)[ 1 ].set_rhs( 0 );
 (*ub)[ 0 ].set_rhs( 5 );
 assert( mapped() );
 optimal( 2 , 2 , 2 , -1 , 9 );

 // a range that becomes an equality
 (*rows)[ 1 ].set_lhs( 0 );
 assert( mapped() );
 optimal( 2 , 2 , 2 , -1 , 9 );

 // a side that becomes finite has no dual Variable, nor has a coefficient
 // of a row any mapping
 (*rows)[ 0 ].set_rhs( 10 );
 assert( ! mapped() );
 (*rows)[ 0 ].set_rhs( INF );
 assert( mapped() );
 static_cast< LinearFunction * >( (*rows)[ 1 ].get_function()
				  )->modify_coefficient( 1 , -2 );
 assert( ! mapped() );

 // an equality that becomes a range would need a second dual Variable
 auto dual2 = dual_of( primal );
 (*rows)[ 1 ].set_rhs( 1 );
 auto & mods = fake->get_Modification_list();
 assert( mods.size() == 1 );
 assert( ! primal.map_forward_Modification( dual2 , mods.front().get() ) );
 mods.clear();

 primal.unregister_Solver( fake );
 delete fake;
 delete dual2;
 delete dual;
 std::cout << "dual follows the changes: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*---------------------------- GROUPS OF CONES -----------------------------*/
/*--------------------------------------------------------------------------*/

/// true if f() throws an E whose message has \p what in it

template< class E , class F >
static bool throws_naming( F f , const std::string & what )
{
 try {
  f();
  }
 catch( const E & e ) {
  return( std::string( e.what() ).find( what ) != std::string::npos );
  }
 return( false );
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

/* An AbstractBlock with a static group of second-order cones and a dynamic
 * one of rotated cones: print() and is_correct() take them, is_feasible()
 * checks them on a solution and on a direction (F d in K), what writes the
 * model in LP/MPS form and the dual R3 Block refuse them naming the cone
 * (both skip an empty group of cones, and the dual a group of relaxed
 * ones), mirror() leaves the groups empty in the copy recording why, and a
 * cone added to the original afterwards is not followed by the copy;
 * BoxSolver gives the cones a zero dual. */

static void test_cones( void )
{
 ToMirror father;
 auto orig = new AbstractBlock( & father );
 father.add_nested_Block( orig );
 orig->anyone_there( true );

 auto x = kept( new std::vector< ColVariable >( 3 ) );
 orig->add_static_variable( *x , "x" );
 auto & X = *x;

 // || ( x1 , x2 ) || <= x0 + 1
 auto socs = kept( new std::vector< SOConeConstraint >( 1 ) );
 ( *socs )[ 0 ].set_affine_map( { & X[ 0 ] , & X[ 1 ] , & X[ 2 ] } ,
				{ { 0 , 0 , 1 } , { 1 , 1 , 1 } ,
				  { 2 , 2 , 1 } } , 3 , { 1 , 0 , 0 } ,
				eNoMod );
 orig->add_static_constraint( *socs , "soc" );
 auto rots = kept( new std::list< RotatedSOConeConstraint > );
 orig->add_dynamic_constraint( *rots , "rot" );

 auto obj = kept( new FRealObjective( orig , new LinearFunction(
						{ { & X[ 0 ] , 1 } } ) ) );
 orig->set_objective( obj , eNoMod );

 std::ostringstream out;
 orig->print( out , 1 );
 assert( out.str().find( "second-order cone" ) != std::string::npos );
 orig->is_correct();

 // feasible: x = ( 0 , 0.6 , 0.8 ); as a direction F d = ( 0 , .6 , .8 ) is
 // not in K, the constant g not counting
 X[ 0 ].set_value( 0 ); X[ 1 ].set_value( 0.6 ); X[ 2 ].set_value( 0.8 );
 assert( orig->is_feasible() );
 orig->is_direction( true );
 assert( ! orig->is_feasible() );
 X[ 0 ].set_value( 1 );
 assert( orig->is_feasible() );
 orig->is_direction( false );
 X[ 0 ].set_value( -2 );
 assert( ! orig->is_feasible() );
 X[ 0 ].set_value( 0 );

 // what cannot take a cone says which one
 assert( throws_naming< std::invalid_argument >( [ & ] {
   std::ostringstream lp; orig->write_lp( lp ); } , "second-order cone" ) );
 assert( throws_naming< std::invalid_argument >( [ & ] {
   std::ostringstream mps; orig->write_mps( mps ); } , "ConeConstraint" ) );
 assert( throws_naming< std::invalid_argument >( [ & ] {
   std::ostringstream lp; orig->write_lp( lp ); } ,
   "AbstractBlock::write_lp: " ) );
 {
  const char * const name = "tests_AbstractBlock_cones.nc4";
  assert( throws_naming< std::invalid_argument >( [ & ] {
    netCDF::NcFile file( name , netCDF::NcFile::replace );
    orig->serialize( file ); } , "AbstractBlock::serialize: " ) );
  std::remove( name );
  }
 assert( throws_naming< std::logic_error >( [ & ] {
   delete dual_of( *orig ); } , "holds a second-order cone" ) );

 // relaxed, the cones are left out of the dual, as relaxed rows are
 ( *socs )[ 0 ].relax( true , eNoMod );
 delete dual_of( *orig );
 ( *socs )[ 0 ].relax( false , eNoMod );

 // a direction is checked as F d in K, F d taken from F and not as
 // ( F d + g ) - g, which loses the entries of F d below the ulp of g
 {
  AbstractBlock e;
  auto ex = kept( new std::vector< ColVariable >( 2 ) );
  e.add_static_variable( *ex , "x" );
  auto ec = kept( new std::vector< SOConeConstraint >( 1 ) );
  ( *ec )[ 0 ].set_affine_map( { & ( *ex )[ 0 ] , & ( *ex )[ 1 ] } ,
			       { { 0 , 0 , 1 } , { 1 , 1 , 1 } } , 2 ,
			       { 1 , 0 } , eNoMod );
  e.add_static_constraint( *ec , "soc" );
  e.is_direction( true );
  SimpleConfiguration< double > exact( 0 );
  ( *ex )[ 0 ].set_value( -1e-17 ); ( *ex )[ 1 ].set_value( 0 );
  assert( ! e.is_feasible( false , & exact ) );
  ( *ex )[ 0 ].set_value( 1e-17 ); ( *ex )[ 1 ].set_value( 5e-18 );
  assert( e.is_feasible( false , & exact ) );
  }

 // an empty group of cones changes nothing in an LP file
 {
  AbstractBlock e;
  auto ex = kept( new std::vector< ColVariable >( 1 ) );
  e.add_static_variable( *ex , "x" );
  auto ec = kept( new std::list< SOConeConstraint > );
  e.add_dynamic_constraint( *ec , "soc" );
  std::ostringstream lp;
  e.write_lp( lp );
  assert( ! lp.str().empty() );
  delete dual_of( e );  // nor in the dual
  }

 // the mirror: both groups empty in the copy, each with its issue
 AbstractBlock copy;
 copy.mirror( orig );
 father.f_copy = & copy;
 const auto & issues = copy.get_mirror_issues();
 assert( issues.size() == 2 );
 for( const auto & i : issues )
  assert( i.find( "group of ConeConstraint" ) != std::string::npos );
 assert( copy.get_static_constraint_groups().size() == 1 );
 assert( copy.get_dynamic_constraint_groups().size() == 1 );
 for( const auto & g : copy.get_static_constraint_groups() )
  assert( ( ! g ) || ( g->get_num_elements() == 0 ) );
 for( const auto & g : copy.get_dynamic_constraint_groups() )
  assert( ( ! g ) || ( g->get_num_elements() == 0 ) );
 assert( copy.mirror_of( & X[ 1 ] ) );

 // a cone added to the original is not followed
 std::list< RotatedSOConeConstraint > more( 1 );
 more.front().set_affine_map( { & X[ 0 ] , & X[ 1 ] } ,
			      { { 0 , 0 , 1 } , { 1 , 1 , 1 } } , 2 , {} ,
			      eNoMod );
 assert( father.f_ok );
 orig->add_dynamic_constraints( *rots , more );
 assert( ! father.f_ok );
 father.f_copy = nullptr;

 // BoxSolver writes a zero dual in the cones
 orig->anyone_there( false );
 ( *socs )[ 0 ].set_dual( std::vector< double >( { -1 , 0.6 , 0.8 } ) );
 rots->front().set_dual( std::vector< double >( { 1 , 1 } ) );
 for( auto & v : X ) {
  v.set_type( ColVariable::kPosUnitary , eNoMod );
  }
 // also in a cone of a class that is none of the core
 auto mine = kept( new std::vector< TestCone >( 1 ) );
 ( *mine )[ 0 ].set_affine_map( { & X[ 0 ] } , { { 0 , 0 , 1 } } , 1 , {} ,
				eNoMod );
 ( *mine )[ 0 ].set_dual( std::vector< double >( { 3 } ) );
 orig->add_static_constraint( *mine , "mine" );
 auto bs = new BoxSolver();
 orig->register_Solver( bs );
 assert( bs->compute() == Solver::kOK );
 bs->get_dual_solution();
 for( auto d : ( *socs )[ 0 ].get_dual() )
  assert( d == 0 );
 for( auto d : rots->front().get_dual() )
  assert( d == 0 );
 assert( ( *mine )[ 0 ].get_dual() == std::vector< double >( { 0 } ) );

 // the checks of an AbstractBlock refuse such a cone, naming it
 {
  AbstractBlock t;
  auto tx = kept( new std::vector< ColVariable >( 1 ) );
  t.add_static_variable( *tx , "x" );
  auto tc = kept( new std::vector< TestCone >( 1 ) );
  ( *tc )[ 0 ].set_affine_map( { & ( *tx )[ 0 ] } , { { 0 , 0 , 1 } } , 1 ,
			       {} , eNoMod );
  t.add_static_constraint( *tc , "mine" );
  assert( throws_naming< std::logic_error >( [ & ] { t.is_feasible(); } ,
	    "is a test cone, which is not one of the cones of the core" ) );
  assert( throws_naming< std::logic_error >( [ & ] { t.is_correct(); } ,
					     "is a test cone" ) );
  assert( throws_naming< std::logic_error >( [ & ] {
    std::ostringstream o; t.print( o , 1 ); } , "is a test cone" ) );
  }
 orig->unregister_Solvers( true );

 father.f_copy = nullptr;
 std::cout << "groups of cones: OK" << std::endl;
 }

/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 runAllTests();
 test_solution_round_trip();
 test_lp_round_trip();
 test_mps_round_trip();
 test_mps_constants();
 test_is();
 test_writers_edge_cases();
 test_is_edge_cases();

 test_serialize_empty();
 test_serialize_dynamic_groups();
 test_serialize_one_var_constraint();
 test_serialize_column_in_no_row();
 test_serialize_quadratic_objective();
 test_serialize_nested();
 test_serialize_no_objective();
 test_objective_weight();
 test_constraints_weight();
 test_serialize_objective_weight();
 test_serialize_constraints_weight();
 test_set_objective_replaces();
 test_mirror_of_an_empty_Block();
 test_sized_mirror();
 test_mirror_keeps_size_variable();
 test_sized_mirror_of_weighted_unit();
 test_mirror_follows_weights();
 test_mirror_of_a_QuadFunction();
 test_read_lp_of_an_empty_model();
 test_read_lp_edges();
 test_read_lp_powers();
 test_read_lp_malformed();
 test_load_of_a_missing_file();
 test_check_of_a_Solution_that_throws();
 test_check_of_a_Solution_larger_than_the_Block_one();
 test_read_lock_after_a_wait();
 test_block_lock();
 test_lock_that_throws();
 test_unlock_from_another_thread();
 test_unlock_keeps_owned_sub_block();
 test_unlock_after_adding_sub_block();
 test_read_lock_skips_owned_sub_block();
 test_lock_of_a_dag();
 test_dynamic_edges();
 test_dual_of_an_empty_Block();
 test_dual_of_an_LP( Objective::eMin );
 test_dual_of_an_LP( Objective::eMax );
 test_dual_of_a_tree();
 test_dual_refusals();
 test_dual_with_an_outside_Variable();
 test_dual_follows_changes();
 test_cones();

 while( ! given.empty() )
  given.pop_back();

 std::cout << "All tests passed!!" << std::endl;
 return( 0 );
}

/*--------------------------------------------------------------------------*/
/*--------------------- End File tests_AbstractBlock.cpp -------------------*/
/*--------------------------------------------------------------------------*/
