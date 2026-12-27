/*--------------------------------------------------------------------------*/
/*--------------------------- File tests_Misc.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Unit tests for the smaller pieces of the core that have no test of their
 * own: GlobalInformation and its Collection, SimpleDataMapping, Change and
 * GroupChange, BoxSolver, UpdateSolver, R3BSolver (also on the LP dual of
 * an AbstractBlock), and what the base Solver class does by itself
 * (registration to a Block, the queue of Modification, the tables of the
 * parameters, the log file, the lock of the Block in get_Solution()),
 * together with the set_par() and get_*_par() that a class of the core
 * which redefines some of them has to keep.
 *
 * BoxSolver is taken over box LPs and separable box QPs whose optimum is
 * known in closed form, in both senses, and over the two cases where there
 * is no optimum, a box that is empty and a cost pushing towards an infinite
 * bound, against what the Solver interface says has to be answered then,
 * and over a Block with no sense, whose compute() throws and leaves the
 * Solver unlocked.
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
#include "AbstractChange.h"
#include "AbstractPath.h"
#include "BendersBFunction.h"
#include "BoxSolver.h"
#include "C05SumFunction.h"
#include "CDASolver.h"
#include "Change.h"
#include "DataMapping.h"
#include "DQuadFunction.h"
#include "FakeSolver.h"
#include "FRealObjective.h"
#include "FRowConstraint.h"
#include "GlobalInformation.h"
#include "LagBFunction.h"
#include "LinearFunction.h"
#include "OneVarConstraint.h"
#include "PolyhedralFunction.h"
#include "QuadFunction.h"
#include "R3BSolver.h"
#include "UpdateSolver.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <concepts>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <span>
#include <sstream>
#include <stdexcept>
#include <thread>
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
using MF_dbl_sp = Block::MF_dbl_sp;

/*--------------------------------------------------------------------------*/
/*------------------------------- CONSTANTS --------------------------------*/
/*--------------------------------------------------------------------------*/

static constexpr double c_eps = 1e-10;
static constexpr double INF = Inf< double >();

/*--------------------------------------------------------------------------*/
/*---------------------------- A TEST Change -------------------------------*/
/*--------------------------------------------------------------------------*/
/// a Change setting the value of one ColVariable of the first static group

class ValueChange : public Change {

 public:

 explicit ValueChange( Index i = 0 , double v = 0 )
  : Change() , f_i( i ) , f_v( v ) {}

 using Change::serialize;

 Change * apply( Block * block , bool doUndo = false ,
		 ModParam issueMod = eNoBlck ,
		 ModParam issueAMod = eNoBlck ) override {
  auto & x = ( *block->get_static_variable_v< ColVariable >( 0 ) )[ f_i ];
  Change * undo = doUndo ? new ValueChange( f_i , x.get_value() ) : nullptr;
  x.set_value( f_v );
  return( undo );
  }

 void serialize( netCDF::NcGroup & group ) const override {
  Change::serialize( group );
  group.putAtt( "index" , netCDF::NcUint() , f_i );
  group.putAtt( "value" , netCDF::NcDouble() , f_v );
  }

 void deserialize( const netCDF::NcGroup & group ) override {
  group.getAtt( "index" ).getValues( & f_i );
  group.getAtt( "value" ).getValues( & f_v );
  }

 [[nodiscard]] Index index( void ) const { return( f_i ); }
 [[nodiscard]] double value( void ) const { return( f_v ); }

 protected:

 void print( std::ostream & output ) const override {
  output << "ValueChange x[ " << f_i << " ] = " << f_v;
  }

 private:

 Index f_i;
 double f_v;

 SMSpp_insert_in_factory_h;
 };

SMSpp_insert_in_factory_cpp_0( ValueChange );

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
 if( std::isinf( b ) )
  return( a == b );
 return( std::abs( a - b ) <= c_eps * std::max( 1.0 , std::abs( b ) ) );
 }

/*--------------------------------------------------------------------------*/
/// true if calling f() throws an E

template< class E , class F >
static bool throws( F f )
{
 try {
  f();
  }
 catch( E & ) {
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
/// an AbstractBlock with n ColVariable in its first static group, "x"

static AbstractBlock * block_with_x( Index n , Block * father = nullptr )
{
 auto block = new AbstractBlock( father );
 block->add_static_variable( *kept( new std::vector< ColVariable >( n ) ) ,
			     "x" );
 return( block );
 }

/*--------------------------------------------------------------------------*/

static std::vector< ColVariable > & x_of( Block * block )
{
 return( *block->get_static_variable_v< ColVariable >( 0 ) );
 }

/*--------------------------------------------------------------------------*/
/// the values of the ColVariable in the first static group

static std::vector< double > values_of( Block * block )
{
 std::vector< double > v;
 for( auto & x : x_of( block ) )
  v.push_back( x.get_value() );
 return( v );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- GlobalInformation ------------------------------*/
/*--------------------------------------------------------------------------*/
/* Collection are added, found by name and type, and removed; a name is
 * taken once whatever the type; the values of a Collection are read and
 * written, directly and through a functor; the atomic form gives out a
 * reference that stays valid as the map grows. */

static void test_GlobalInformation( void )
{
 GlobalInformation gi;

 assert( ! gi.exists( "pool" ) );
 assert( ! gi.get_from_Universe< int >( "pool" ) );

 gi.add_to_Universe< int >( "pool" );
 assert( gi.exists( "pool" ) );

 // a name is taken once, whatever the type
 assert( throws< std::runtime_error >( [ & ]() {
	  gi.add_to_Universe< int >( "pool" ); } ) );
 assert( throws< std::runtime_error >( [ & ]() {
	  gi.add_to_Universe< double >( "pool" ); } ) );

 // found with its type, not with another one
 auto pool = gi.get_from_Universe< int >( "pool" );
 assert( pool );
 assert( ! gi.get_from_Universe< double >( "pool" ) );
 assert( gi.get_from_Universe< int >( "pool" ) == pool );
 {
  const GlobalInformation & cgi = gi;
  assert( cgi.get_from_Universe< int >( "pool" ) == pool );
  }

 // reading and writing the values
 int v = -1;
 assert( pool->size() == 0 );
 assert( ! pool->read( "a" , v ) && ( v == -1 ) );
 pool->write( "a" , 3 );
 pool->write( "b" , 4 );
 pool->write( "a" , 5 );
 assert( pool->size() == 2 );
 assert( pool->contains( "a" ) && ( ! pool->contains( "c" ) ) );
 assert( pool->read( "a" , v ) && ( v == 5 ) );
 {
  auto keys = pool->keys();
  std::sort( keys.begin() , keys.end() );
  assert( ( keys == std::vector< std::string >( { "a" , "b" } ) ) );
  }
 int sum = 0;
 pool->for_each( [ & sum ]( const std::string & , int val ) { sum += val; } );
 assert( sum == 9 );

 // the functors run on the value found, and are not run on a missing key
 bool run = false;
 assert( pool->write_with( "b" , []( int & val ) { val *= 10; } ) );
 assert( pool->read_with( "b" , [ & v ]( const int & val ) { v = val; } ) &&
	 ( v == 40 ) );
 assert( ! pool->write_with( "c" , [ & run ]( int & ) { run = true; } ) );
 assert( ! pool->read_with( "c" , [ & run ]( const int & ) { run = true; } ) );
 assert( ! run );

 // the atomic form: operator[] creates the value as T{}, and the reference
 // it gives stays valid while the map grows past a rehash
 gi.add_to_Universe< std::atomic< double > >(
				       GlobalInformation::str_AtomicScalars );
 auto scalars = gi.get_from_Universe< std::atomic< double > >(
				       GlobalInformation::str_AtomicScalars );
 assert( scalars );
 auto & inc = ( *scalars )[ GlobalInformation::str_Incumbent ];
 assert( inc.load() == 0 );
 inc.store( 12.5 );
 for( int i = 0 ; i < 1000 ; ++i )
  scalars->write( "k" + std::to_string( i ) , i );
 assert( scalars->size() == 1001 );
 double d = 0;
 assert( scalars->read( GlobalInformation::str_Incumbent , d ) &&
	 ( d == 12.5 ) );
 assert( & ( *scalars )[ GlobalInformation::str_Incumbent ] == & inc );
 scalars->write( GlobalInformation::str_Incumbent , 7 );
 assert( inc.load() == 7 );
 assert( ! scalars->read( "missing" , d ) && ( d == 12.5 ) );

 // removal: whoever holds the Collection keeps it, and the name is free
 gi.remove_from_Universe( "pool" );
 assert( ! gi.exists( "pool" ) );
 assert( ! gi.get_from_Universe< int >( "pool" ) );
 assert( pool->read( "a" , v ) && ( v == 5 ) );
 gi.add_to_Universe< double >( "pool" );
 assert( gi.get_from_Universe< double >( "pool" ) );
 assert( gi.get_from_Universe< double >( "pool" )->size() == 0 );
 gi.remove_from_Universe( "nonesuch" );  // removing nothing is not an error

 std::cout << "GlobalInformation: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*---------------------------- DataMapping ---------------------------------*/
/*--------------------------------------------------------------------------*/
/// the method of the tests: sets the values of x[ range ]

static void set_x_range( Block * block , MF_dbl_sp data , Range range ,
			 ModParam , ModParam )
{
 auto & x = x_of( block );
 assert( data.size() >= range.second - range.first );
 for( Index i = range.first ; i < range.second ; ++i )
  x[ i ].set_value( data[ i - range.first ] );
 }

/// the method of the tests: sets the values of x[ subset ]

static void set_x_subset( Block * block , MF_dbl_sp data , Subset && subset ,
			  bool , ModParam , ModParam )
{
 auto & x = x_of( block );
 assert( data.size() >= subset.size() );
 for( Index h = 0 ; h < subset.size() ; ++h )
  x[ subset[ h ] ].set_value( data[ h ] );
 }

/*--------------------------------------------------------------------------*/
/* SimpleDataMapping takes the SetFrom part of the data and gives it to the
 * SetTo part of the caller, broadcasting when SetFrom is the smaller; the
 * serialization gives back a mapping that does the same to the caller found
 * again from the reference Block, and the one whose sets cannot be matched
 * is refused when it is read. */

static void test_DataMapping( void )
{
 using FR = Block::FunctionType< MF_dbl_sp , Range >;
 using FS = Block::FunctionType< MF_dbl_sp , Subset && , bool >;
 Block::register_method( "tests_Misc::set_x" , new FR( & set_x_range ) );
 Block::register_method( "tests_Misc::set_x" , new FS( & set_x_subset ) );
 auto fr = Block::get_method< FR >( "tests_Misc::set_x" );
 auto fs = Block::get_method< FS >( "tests_Misc::set_x" );
 assert( fr && fs );
 assert( Block::get_method_name( fr ) == "tests_Misc::set_x" );

 // the caller is a sub-Block of the reference one
 auto outer = block_with_x( 1 );
 auto inner = block_with_x( 4 , outer );
 outer->add_nested_Block( inner );

 const std::vector< double > data = { 10 , 11 , 12 , 13 , 14 , 15 };

 SimpleDataMapping< Range , Range > rr( fr , inner , Range( 1 , 3 ) ,
					Range( 0 , 2 ) );
 rr.set_data( data );
 assert( ( values_of( inner ) ==
	    std::vector< double >( { 11 , 12 , 0 , 0 } ) ) );

 // subsets, SetTo not ordered: the i-th of SetFrom (an ordered multiset)
 // goes to the i-th of SetTo
 SimpleDataMapping< Subset , Subset > ss( fs , inner , Subset( { 0 , 5 } ) ,
					  Subset( { 3 , 1 } ) );
 ss.set_data( data );
 assert( ( values_of( inner ) ==
	    std::vector< double >( { 11 , 15 , 0 , 10 } ) ) );

 // one value broadcast over three
 SimpleDataMapping< Range , Range > bc( fr , inner , Range( 4 , 5 ) ,
					Range( 1 , 4 ) );
 bc.set_data( data );
 assert( ( values_of( inner ) ==
	    std::vector< double >( { 11 , 14 , 14 , 14 } ) ) );

 // the data are only the part of a longer vector the span views, and a
 // SetFrom going past their end is refused, the caller left as it was
 rr.set_data( std::span( data ).subspan( 2 ) );
 assert( ( values_of( inner ) ==
	    std::vector< double >( { 13 , 14 , 14 , 14 } ) ) );
 bool refused = false;
 try {
  rr.set_data( std::span( data ).subspan( 0 , 2 ) );
  }
 catch( std::invalid_argument & ) {
  refused = true;
  }
 assert( refused );
 refused = false;
 try {
  ss.set_data( std::span( data ).first( 5 ) );
  }
 catch( std::invalid_argument & ) {
  refused = true;
  }
 assert( refused );
 assert( ( values_of( inner ) ==
	    std::vector< double >( { 13 , 14 , 14 , 14 } ) ) );

 // the round trip
 const char * file = "Misc_test_DataMapping.nc4";
 {
  netCDF::NcFile nc( file , netCDF::NcFile::replace );
  auto g1 = nc.addGroup( "RR" );
  rr.serialize( g1 , outer );
  auto g2 = nc.addGroup( "SS" );
  ss.serialize( g2 , outer );
  auto g3 = nc.addGroup( "BAD" );
  SimpleDataMapping< Range , Range > bad( fr , inner , Range( 0 , 2 ) ,
					  Range( 0 , 3 ) );
  bad.serialize( g3 , outer );
  }
 {
  netCDF::NcFile nc( file , netCDF::NcFile::read );
  auto rr2 = SimpleDataMappingFactory::deserialize( nc.getGroup( "RR" ) ,
						    outer );
  auto ss2 = SimpleDataMappingFactory::deserialize( nc.getGroup( "SS" ) ,
						    outer );
  assert( rr2 && ss2 );
  using SDM_RR = SimpleDataMapping< Range , Range >;
  using SDM_SS = SimpleDataMapping< Subset , Subset >;
  assert( dynamic_cast< SDM_RR * >( rr2 ) );
  assert( dynamic_cast< SDM_SS * >( ss2 ) );

  for( auto & x : x_of( inner ) )
   x.set_value( 0 );
  rr2->set_data( data );
  ss2->set_data( data );
  assert( ( values_of( inner ) ==
	    std::vector< double >( { 11 , 15 , 0 , 10 } ) ) );
  assert( ( values_of( outer ) == std::vector< double >( { 0 } ) ) );
  delete rr2;
  delete ss2;

  // two values over three: neither is a multiple of the other
  assert( throws< std::logic_error >( [ & ]() {
	   delete SimpleDataMappingFactory::deserialize( nc.getGroup( "BAD" ) ,
							 outer ); } ) );
  }
 std::remove( file );

 delete outer;

 std::cout << "SimpleDataMapping: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*------------------------ Change and GroupChange --------------------------*/
/*--------------------------------------------------------------------------*/
/* A Change applied with and without its undo; a GroupChange applies its
 * sub-Change in order and gives back the undo of each in the reverse order,
 * nested ones included; a Change is written to a file and read back through
 * the factory, also by its position in the file. */

static void test_Change( void )
{
 auto block = block_with_x( 2 );
 x_of( block )[ 0 ].set_value( 1 );
 x_of( block )[ 1 ].set_value( 2 );

 // the factory knows both, by name
 {
  auto c = Change::new_Change( "ValueChange" );
  assert( c && ( c->classname() == "ValueChange" ) );
  delete c;
  auto g = Change::new_Change( "GroupChange" );
  assert( g && ( g->classname() == "GroupChange" ) );
  delete g;
  assert( throws< std::invalid_argument >( []() {
	   delete Change::new_Change( "nonesuch" ); } ) );
  }

 // no undo is asked, none is given
 ValueChange c0( 0 , 5 );
 assert( c0.apply( block ) == nullptr );
 assert( ( values_of( block ) == std::vector< double >( { 5 , 2 } ) ) );

 // the undo gives back what was there
 auto undo = c0.apply( block , true );
 assert( undo );
 ValueChange( 0 , 9 ).apply( block );
 delete undo->apply( block );
 delete undo;
 assert( ( values_of( block ) == std::vector< double >( { 5 , 2 } ) ) );

 // a group: two Change on the same ColVariable, and a nested group
 GroupChange group;
 group.add( new ValueChange( 0 , 7 ) );
 group.add( new ValueChange( 0 , 8 ) );
 auto nested = new GroupChange();
 nested->add( new ValueChange( 1 , 3 ) );
 nested->add_front( new ValueChange( 1 , 4 ) );
 group.add( nested );
 assert( group.sub_Changes().size() == 3 );

 auto gundo = group.apply( block , true );
 assert( ( values_of( block ) == std::vector< double >( { 8 , 3 } ) ) );
 auto gu = dynamic_cast< GroupChange * >( gundo );
 assert( gu && ( gu->sub_Changes().size() == 3 ) );
 // the first undo is that of the last sub-Change, the nested group
 assert( dynamic_cast< GroupChange * >( gu->sub_Changes().front() ) );
 delete gundo->apply( block );
 delete gundo;
 assert( ( values_of( block ) == std::vector< double >( { 5 , 2 } ) ) );

 // written and read back
 const char * file = "Misc_test_Change.nc4";
 ValueChange( 1 , 6.5 ).serialize( std::string( file ) );
 {
  auto c = Change::deserialize( std::string( file ) );
  auto vc = dynamic_cast< ValueChange * >( c );
  assert( vc && ( vc->index() == 1 ) && ( vc->value() == 6.5 ) );
  delete vc->apply( block );
  assert( ( values_of( block ) == std::vector< double >( { 5 , 6.5 } ) ) );
  delete c;
  }

 // two in the same file, the second found by its position
 {
  netCDF::NcFile nc( file , netCDF::NcFile::replace );
  ValueChange( 0 , 1 ).serialize_f( nc );
  ValueChange( 1 , 2 ).serialize_f( nc );
  }
 {
  auto c = Change::deserialize( std::string( file ) + "[1]" );
  auto vc = dynamic_cast< ValueChange * >( c );
  assert( vc && ( vc->index() == 1 ) && ( vc->value() == 2 ) );
  delete c;
  }

 // a GroupChange cannot be read back yet: the factory says so with nullptr
 {
  netCDF::NcFile nc( file , netCDF::NcFile::replace );
  group.serialize_f( nc );
  }
 {
  netCDF::NcFile nc( file , netCDF::NcFile::read );
  auto g = nc.getGroup( "Change_0" );
  std::string type;
  g.getAtt( "type" ).getValues( type );
  assert( type == "GroupChange" );
  assert( Change::new_Change( g ) == nullptr );
  }
 std::remove( file );

 delete block;

 std::cout << "Change and GroupChange: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*------------------------------- BoxSolver --------------------------------*/
/*--------------------------------------------------------------------------*/
/// eFixX on a Variable fixed at another value, and the undo of both

static void test_AbstractChange_fix( void )
{
 auto block = block_with_x( 2 );
 auto & x = x_of( block );
 const AbstractPath path( & x[ 0 ] , block );

 auto u1 = AbstractChange( AbstractChange::eFixX , { 1 } , { path } )
            .apply( block , true );
 expect( x[ 0 ].is_fixed() && equal( x[ 0 ].get_value() , 1 ) ,
	 "eFixX: free, fixed at 1" );

 Change * u2 = nullptr;
 expect( ! throws< std::exception >( [ & ]() {
	  u2 = AbstractChange( AbstractChange::eFixX , { 2 } , { path } )
	        .apply( block , true ); } ) ,
	 "eFixX: fixed at 1, fixed again at 2" );
 expect( x[ 0 ].is_fixed() && equal( x[ 0 ].get_value() , 2 ) ,
	 "eFixX: fixed at 2" );

 if( u2 ) {
  delete u2->apply( block );
  delete u2;
  }
 expect( x[ 0 ].is_fixed() && equal( x[ 0 ].get_value() , 1 ) ,
	 "eFixX: the undo fixes it back at 1" );

 delete u1->apply( block );
 delete u1;
 expect( ! x[ 0 ].is_fixed() , "eFixX: the undo of the first unfixes it" );

 delete block;
 }

/*--------------------------------------------------------------------------*/
/// eChgLB and eChgUB on a variable whose first BoxConstraint among its active
/// stuff, which is sorted by address [see ColVariable::add_active()], is
/// not a bound of it in the Block, being of the father or relaxed: only the
/// BoxConstraint of the Block, x in [ 0 , 10 ], is changed, and the undo
/// brings back its side

static void test_AbstractChange_bounds( void )
{
 for( int where = 0 ; where < 2 ; ++where ) {
  auto father = new AbstractBlock;
  auto block = block_with_x( 1 , father );
  father->add_nested_Block( block );
  auto & x = x_of( block );
  const AbstractPath path( &x[ 0 ] , block );
  const std::string what = where ? "relaxed" : "of the father";

  auto first = kept( new std::vector< BoxConstraint >( 1 ) );
  auto second = kept( new std::vector< BoxConstraint >( 1 ) );
  if( &( *second )[ 0 ] < &( *first )[ 0 ] )
   std::swap( first , second );
  auto & other = ( *first )[ 0 ];
  auto & box = ( *second )[ 0 ];
  other.set_variable( &x[ 0 ] , eNoMod );
  other.set_lhs( 2 , eNoMod );
  other.set_rhs( 4 , eNoMod );
  ( where ? block : father )->add_static_constraint( *first , "other" );
  if( where )
   other.relax( true , eNoMod );
  box.set_variable( &x[ 0 ] , eNoMod );
  box.set_lhs( 0 , eNoMod );
  box.set_rhs( 10 , eNoMod );
  block->add_static_constraint( *second , "box" );

  Change * u = nullptr;
  expect( ! throws< std::exception >( [ & ]() {
   u = AbstractChange( AbstractChange::eChgUB , { 6 } , { path } )
	 .apply( block , true );
   } ) ,
	  "eChgUB, " + what + ": throws" );
  expect( ( box.get_rhs() == 6 ) && ( other.get_rhs() == 4 ) ,
	  "eChgUB, " + what + ": the sides are " +
	    std::to_string( box.get_rhs() ) + " and " +
	    std::to_string( other.get_rhs() ) + ", expected 6 and 4" );
  if( u ) {
   delete u->apply( block );
   delete u;
   }
  expect( box.get_rhs() == 10 , "eChgUB, " + what + ": the undo gives " +
				 std::to_string( box.get_rhs() ) +
				 ", expected 10" );

  u = nullptr;
  expect( ! throws< std::exception >( [ & ]() {
   u = AbstractChange( AbstractChange::eChgLB , { 3 } , { path } )
	 .apply( block , true );
   } ) ,
	  "eChgLB, " + what + ": throws" );
  expect( ( box.get_lhs() == 3 ) && ( other.get_lhs() == 2 ) ,
	  "eChgLB, " + what + ": the sides are " +
	    std::to_string( box.get_lhs() ) + " and " +
	    std::to_string( other.get_lhs() ) + ", expected 3 and 2" );
  if( u ) {
   delete u->apply( block );
   delete u;
   }
  expect( box.get_lhs() == 0 , "eChgLB, " + what + ": the undo gives " +
				std::to_string( box.get_lhs() ) +
				", expected 0" );

  delete father;
  }
 }

/*--------------------------------------------------------------------------*/
/// a box model: ColVariable with a BoxConstraint each, a separable Objective

struct BoxModel {
 AbstractBlock * block;
 std::vector< BoxConstraint > * box;
 FRealObjective * obj;
 BoxSolver * solver;

 /// linear if quad is empty, else the DQuadFunction sum quad x^2 + lin x

 BoxModel( const std::vector< double > & lb ,
	   const std::vector< double > & ub ,
	   const std::vector< double > & lin ,
	   const std::vector< double > & quad , int sense ) {
  const Index n = lb.size();
  block = block_with_x( n );
  auto & x = x_of( block );
  box = kept( new std::vector< BoxConstraint >( n ) );
  block->add_static_constraint( *box , "box" );
  for( Index j = 0 ; j < n ; ++j ) {
   ( *box )[ j ].set_variable( & x[ j ] , eNoMod );
   ( *box )[ j ].set_lhs( lb[ j ] , eNoMod );
   ( *box )[ j ].set_rhs( ub[ j ] , eNoMod );
   }
  Function * f;
  if( quad.empty() ) {
   LinearFunction::v_coeff_pair cp;
   for( Index j = 0 ; j < n ; ++j )
    cp.push_back( { & x[ j ] , lin[ j ] } );
   f = new LinearFunction( std::move( cp ) );
   }
  else {
   DQuadFunction::v_coeff_triple ct;
   for( Index j = 0 ; j < n ; ++j )
    ct.push_back( { & x[ j ] , lin[ j ] , quad[ j ] } );
   f = new DQuadFunction( std::move( ct ) );
   }
  obj = kept( new FRealObjective( block , f ) );
  obj->set_sense( sense , eNoMod );
  block->set_objective( obj , eNoMod );
  solver = new BoxSolver();
  block->register_Solver( solver );
  }

 /// the value of the Objective at the values in the ColVariable

 double objective_value( void ) {
  obj->compute();
  return( obj->value() );
  }

 ~BoxModel() {
  block->unregister_Solvers( true );
  delete block;
  }
 };

/*--------------------------------------------------------------------------*/
/* A 3-variable box LP, min and max: the value, the solution, the opposite
 * value, and the reduced costs on the BoxConstraint. */

static void test_BoxSolver_LP( void )
{
 const std::vector< double > lb = { 0 , -1 , 1 } , ub = { 2 , 1 , 3 };
 BoxModel m( lb , ub , { 1 , -2 , 0.5 } , {} , Objective::eMin );
 m.solver->set_par( BoxSolver::intPDSol , 2 );

 assert( throws< std::logic_error >( [ & ]() {
	   (void) m.solver->get_lb(); } ) );
 assert( m.solver->compute() == Solver::kOK );
 assert( equal( m.solver->get_var_value() , -1.5 ) );
 assert( equal( m.solver->get_lb() , -1.5 ) &&
	 equal( m.solver->get_ub() , -1.5 ) );
 assert( equal( m.solver->get_opposite_value() , 5.5 ) );
 assert( m.solver->has_var_solution() && m.solver->has_dual_solution() );
 m.solver->get_var_solution();
 assert( ( values_of( m.block ) == std::vector< double >( { 0 , 1 , 1 } ) ) );
 assert( equal( m.objective_value() , -1.5 ) );
 m.solver->get_dual_solution();
 for( Index j = 0 ; j < 3 ; ++j )
  expect( equal( ( *m.box )[ j ].get_dual() , std::vector< double >(
		  { -1 , 2 , -0.5 } )[ j ] ) , "box LP, min: dual of box " +
	  std::to_string( j ) + " = " +
	  std::to_string( ( *m.box )[ j ].get_dual() ) + ", expected " +
	  std::to_string( std::vector< double >( { -1 , 2 , -0.5 } )[ j ] ) );

 // the sense changes: the ObjectiveMod makes it computed again
 m.obj->set_sense( Objective::eMax );
 assert( m.solver->compute() == Solver::kOK );
 assert( equal( m.solver->get_var_value() , 5.5 ) );
 assert( equal( m.solver->get_opposite_value() , -1.5 ) );
 m.solver->get_var_solution();
 {
  const auto x = values_of( m.block );
  expect( x == std::vector< double >( { 2 , -1 , 3 } ) ,
	  "box LP, min then max: get_var_solution() writes ( " +
	  std::to_string( x[ 0 ] ) + " , " + std::to_string( x[ 1 ] ) + " , " +
	  std::to_string( x[ 2 ] ) + " ), expected ( 2 , -1 , 3 )" );
  }

 // a changed bound makes it computed again
 ( *m.box )[ 2 ].set_rhs( 4 );
 assert( m.solver->compute() == Solver::kOK );
 assert( equal( m.solver->get_var_value() , 6 ) );

 std::cout << "BoxSolver, box LP: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A separable box QP, with a convex, a convex clipped and a concave term,
 * min and max: the values are the closed-form ones, and the solution written
 * has that value. */

static void test_BoxSolver_QP( void )
{
 // x0^2 - 2 x0 on [0,2], 2 x1^2 + 8 x1 on [-1,1], - x2^2 on [1,3]
 BoxModel m( { 0 , -1 , 1 } , { 2 , 1 , 3 } , { -2 , 8 , 0 } , { 1 , 2 , -1 } ,
	     Objective::eMin );
 m.solver->set_par( BoxSolver::intPDSol , 2 );

 assert( m.solver->compute() == Solver::kOK );
 assert( equal( m.solver->get_var_value() , -16 ) );

 // the dual values: x0 is interior, x1 is at its lower bound with
 // derivative 4 * ( -1 ) + 8 = 4, hence dual - 4, x2 is concave
 m.solver->get_dual_solution();
 assert( ( *m.box )[ 0 ].get_dual() == 0 );
 assert( equal( ( *m.box )[ 1 ].get_dual() , -4 ) );
 assert( ( *m.box )[ 2 ].get_dual() == 0 );

 assert( equal( m.solver->get_opposite_value() , 9 ) );
 m.solver->get_var_solution();
 assert( ( values_of( m.block ) == std::vector< double >( { 1 , -1 , 3 } ) ) );
 assert( equal( m.objective_value() , -16 ) );

 m.obj->set_sense( Objective::eMax );
 assert( m.solver->compute() == Solver::kOK );
 assert( equal( m.solver->get_var_value() , 9 ) );
 m.solver->get_var_solution();
 expect( equal( m.objective_value() , 9 ) , "box QP, min then max: the "
	 "solution written has value " + std::to_string( m.objective_value() )
	 + ", expected 9" );

 // the same in a maximization from the start: x2 is at its lower bound 1
 // with derivative - 2, and the multiplier w of the lower bound is 2
 {
  BoxModel mx( { 0 , -1 , 1 } , { 2 , 1 , 3 } , { -2 , 8 , 0 } ,
	       { 1 , 2 , -1 } , Objective::eMax );
  mx.solver->set_par( BoxSolver::intPDSol , 2 );
  assert( mx.solver->compute() == Solver::kOK );
  assert( equal( mx.solver->get_var_value() , 9 ) );
  mx.solver->get_dual_solution();
  expect( equal( ( *mx.box )[ 2 ].get_dual() , 2 ) , "box QP, max: dual of "
	  "the lower bound of - x2^2 on [ 1 , 3 ] = " +
	  std::to_string( ( *mx.box )[ 2 ].get_dual() ) + ", expected 2" );
  }

 std::cout << "BoxSolver, box QP: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A lower and an upper bound given by two different OneVarConstraint: the
 * dual value goes to the one that is tight at the optimum, and the other
 * one gets 0, whether the dual solution is produced in compute() or asked
 * for afterwards. The sign is that of RowConstraint: the coefficient of the
 * row in the Lagrangian function, i.e., minus the cost in both senses (z - w
 * for a minimization, w - z for a maximization, z the multiplier of the
 * upper bound and w that of the lower one). */

static void test_BoxSolver_duals( void )
{
 struct Case {
  int sense;
  double cost;
  bool lb_tight;
  };
 const std::vector< Case > cases = { { Objective::eMin , 1 , true } ,
				     { Objective::eMin , -1 , false } ,
				     { Objective::eMax , 1 , false } ,
				     { Objective::eMax , -1 , true } };

 for( const auto & c : cases )
  for( int when = 0 ; when < 2 ; ++when ) {
   auto block = block_with_x( 1 );
   auto & x = x_of( block );
   auto lbc = kept( new std::vector< LBConstraint >( 1 ) );
   auto ubc = kept( new std::vector< UBConstraint >( 1 ) );
   block->add_static_constraint( *lbc , "lb" );
   block->add_static_constraint( *ubc , "ub" );
   ( *lbc )[ 0 ].set_variable( & x[ 0 ] , eNoMod );
   ( *lbc )[ 0 ].set_lhs( 0 , eNoMod );
   ( *ubc )[ 0 ].set_variable( & x[ 0 ] , eNoMod );
   ( *ubc )[ 0 ].set_rhs( 2 , eNoMod );
   auto obj = kept( new FRealObjective( block , new LinearFunction(
	       LinearFunction::v_coeff_pair( { { & x[ 0 ] , c.cost } } ) ) ) );
   obj->set_sense( c.sense , eNoMod );
   block->set_objective( obj , eNoMod );
   auto solver = new BoxSolver();
   block->register_Solver( solver );

   // when == 0: produced in compute(); when == 1: asked for afterwards
   if( when == 0 )
    solver->set_par( BoxSolver::intPDSol , 3 );
   assert( solver->compute() == Solver::kOK );
   if( when == 1 )
    solver->set_par( BoxSolver::intPDSol , 3 );
   solver->get_var_solution();
   assert( x[ 0 ].get_value() == ( c.lb_tight ? 0 : 2 ) );
   const std::string where = std::string( c.sense == Objective::eMin ?
					  "min " : "max " ) +
                             std::to_string( c.cost ) + " x on [ 0 , 2 ], "
                             + ( when ? "asked after" : "made in" ) +
                             " compute(): ";
   try {
    solver->get_dual_solution();
    const double dl = ( *lbc )[ 0 ].get_dual();
    const double du = ( *ubc )[ 0 ].get_dual();
    const double want = - c.cost;
    expect( ( dl == ( c.lb_tight ? want : 0 ) ) &&
	    ( du == ( c.lb_tight ? 0 : want ) ) , where + "dual of LB = " +
	    std::to_string( dl ) + ", of UB = " + std::to_string( du ) +
	    ", expected " + std::to_string( c.lb_tight ? want : 0 ) +
	    " and " + std::to_string( c.lb_tight ? 0 : want ) );
    }
   catch( std::exception & e ) {
    expect( false , where + "get_dual_solution() throws: " + e.what() );
    }

   block->unregister_Solvers( true );
   delete block;
   }

 // a maximization bounded by an upper bound alone, the lower one being
 // infinite: the dual solution asked for after compute() is there
 {
  auto block = block_with_x( 1 );
  auto & x = x_of( block );
  auto ubc = kept( new std::vector< UBConstraint >( 1 ) );
  block->add_static_constraint( *ubc , "ub" );
  ( *ubc )[ 0 ].set_variable( & x[ 0 ] , eNoMod );
  ( *ubc )[ 0 ].set_rhs( 2 , eNoMod );
  auto obj = kept( new FRealObjective( block , new LinearFunction(
	       LinearFunction::v_coeff_pair( { { & x[ 0 ] , 1.0 } } ) ) ) );
  obj->set_sense( Objective::eMax , eNoMod );
  block->set_objective( obj , eNoMod );
  auto solver = new BoxSolver();
  block->register_Solver( solver );
  assert( solver->compute() == Solver::kOK );
  assert( equal( solver->get_var_value() , 2 ) );
  solver->set_par( BoxSolver::intPDSol , 2 );
  try {
   solver->get_dual_solution();
   expect( ( *ubc )[ 0 ].get_dual() == -1 , "max x, x <= 2: dual of UB = " +
	   std::to_string( ( *ubc )[ 0 ].get_dual() ) + ", expected -1" );
   }
  catch( std::exception & e ) {
   expect( false , std::string( "max x, x <= 2, x free below: "
				"get_dual_solution() throws: " ) + e.what() );
   }
  block->unregister_Solvers( true );
  delete block;
  }

 std::cout << "BoxSolver, dual values: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A box that is empty ( lb > ub ) makes the problem infeasible in both
 * senses, even for a ColVariable with zero cost and even if another one is
 * unbounded; get_lb() and get_ub() then say what the Solver interface says
 * they say for kInfeasible. */

static void test_BoxSolver_empty_box( void )
{
 for( int sense : { Objective::eMin , Objective::eMax } ) {
  const std::string where = sense == Objective::eMin ? "min" : "max";

  // with a cost, and with zero cost
  for( double cost : { 1.0 , 0.0 } ) {
   BoxModel m( { 0 , 3 } , { 2 , 1 } , { 1 , cost } , {} , sense );
   assert( m.solver->compute() == Solver::kInfeasible );
   assert( ! m.solver->has_var_solution() );
   const double want = sense == Objective::eMin ? INF : -INF;
   expect( ( m.solver->get_lb() == want ) && ( m.solver->get_ub() == want ) ,
	   where + " over an empty box, cost " + std::to_string( cost ) +
	   ": get_lb() = " + std::to_string( m.solver->get_lb() ) +
	   ", get_ub() = " + std::to_string( m.solver->get_ub() ) +
	   ", expected both " + std::to_string( want ) );
   }

  // an empty box beats an unbounded direction
  BoxModel m( { 0 , 3 } , { INF , 1 } ,
	      { sense == Objective::eMin ? -1.0 : 1.0 , 1 } , {} , sense );
  assert( m.solver->compute() == Solver::kInfeasible );
  }

 std::cout << "BoxSolver, empty box: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A cost pushing towards an infinite bound makes the problem unbounded:
 * get_lb() and get_ub() are both infinite on the side of the sense, the
 * opposite value is finite, the direction is along the infinite bound, and
 * the solution, said to be there, can be read. */

static void test_BoxSolver_unbounded( void )
{
 for( int sense : { Objective::eMin , Objective::eMax } ) {
  const std::string where = sense == Objective::eMin ? "min" : "max";
  // min: - 2 x1 with x1 <= INF; max: - 2 x1 with x1 >= -INF
  const bool mn = ( sense == Objective::eMin );
  BoxModel m( { 0 , mn ? -1 : -INF , 1 } , { 2 , mn ? INF : 1 , 3 } ,
	      { 1 , -2 , 0.5 } , {} , sense );

  assert( m.solver->compute() == Solver::kUnbounded );
  const double want = mn ? -INF : INF;
  assert( ( m.solver->get_lb() == want ) && ( m.solver->get_ub() == want ) );
  assert( equal( m.solver->get_opposite_value() , mn ? 5.5 : -1.5 ) );

  assert( m.solver->has_var_direction() );
  m.solver->get_var_direction();
  assert( ( values_of( m.block ) ==
	    std::vector< double >( { 0 , mn ? 1.0 : -1.0 , 0 } ) ) );

  assert( m.solver->has_var_solution() );
  try {
   m.solver->get_var_solution();
   auto x = values_of( m.block );
   bool feasible = true;
   for( Index j = 0 ; j < 3 ; ++j )
    feasible = feasible && ( x[ j ] >= ( *m.box )[ j ].get_lhs() ) &&
               ( x[ j ] <= ( *m.box )[ j ].get_rhs() );
   expect( feasible , where + ", unbounded: the solution is not feasible" );
   }
  catch( std::exception & e ) {
   expect( false , where + ", unbounded: has_var_solution() is true but "
	   "get_var_solution() throws: " + e.what() );
   }
  }

 std::cout << "BoxSolver, unbounded: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A relaxed OneVarConstraint is not in the problem: it does not bound its
 * ColVariable, a cost pushing beyond it makes the problem unbounded, and
 * once it is enforced again it bounds as before. */

static void test_BoxSolver_relaxed( void )
{
 BoxModel m( { 0 , -1 } , { 2 , 1 } , { -1 , 1 } , {} , Objective::eMin );
 assert( m.solver->compute() == Solver::kOK );
 assert( equal( m.solver->get_var_value() , -3 ) );

 ( *m.box )[ 0 ].relax( true );
 const int rtrn = m.solver->compute();
 expect( ( rtrn == Solver::kUnbounded ) &&
	 ( m.solver->get_lb() == -INF ) ,
	 "box LP, relaxed bound: compute() = " + std::to_string( rtrn ) +
	 ", get_lb() = " + std::to_string( m.solver->get_lb() ) +
	 ", expected unbounded" );

 ( *m.box )[ 0 ].relax( false );
 assert( m.solver->compute() == Solver::kOK );
 assert( equal( m.solver->get_var_value() , -3 ) );

 std::cout << "BoxSolver, relaxed bound: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* An Objective with a QuadFunction, whose x0 x1 term makes it not
 * separable, is refused, rather than solved as the DQuadFunction it derives
 * from, which would leave the term out. */

static void test_BoxSolver_not_separable( void )
{
 BoxModel m( { 0 , 0 } , { 1 , 1 } , { 0 , 0 } , {} , Objective::eMin );
 auto & x = x_of( m.block );
 QuadFunction::v_coeff_triple ct = { { & x[ 0 ] , 0 , 1 } ,
				     { & x[ 1 ] , 0 , 1 } };
 QuadFunction::v_off_diag_term nd = { { 1 , 0 , -4 } };  // lower diagonal
 m.obj->set_function( new QuadFunction( std::move( ct ) , std::move( nd ) ) ,
		      eNoMod );
 expect( throws< std::invalid_argument >( [ & ]() {
	   (void) m.solver->compute(); } ) ,
	 "box QP with a QuadFunction: compute() does not refuse it" );

 std::cout << "BoxSolver, not separable: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*------------------------------ UpdateSolver ------------------------------*/
/*--------------------------------------------------------------------------*/
/* An UpdateSolver attached to a Block passes the Modification it receives,
 * unchanged, to another Block, and from there to its Solver; the options
 * filter them by the Block they come from and by concerns_Block(). Mapping
 * them is left to map_forward_Modification(), which the base Block does
 * not implement, and then nothing arrives and the other Block is not left
 * locked. */

static void test_UpdateSolver( void )
{
 assert( throws< std::invalid_argument >( []() {
	   UpdateSolver( nullptr ); } ) );

 struct Case {
  int options;
  bool from_root_mod , from_root_nomod , from_son;
  };
 // 2: pass unchanged; 4: only from the Block itself; 8: only from its sons;
 // 16: only concerns_Block(); 32: only ! concerns_Block()
 const std::vector< Case > cases = { { 2 , true , true , true } ,
				     { 2 | 4 , true , true , false } ,
				     { 2 | 8 , false , false , true } ,
				     { 2 | 16 , true , false , true } ,
				     { 2 | 32 , false , true , false } ,
				     { 0 , false , false , false } };

 for( const auto & c : cases ) {
  auto a = block_with_x( 2 );
  auto son = block_with_x( 1 , a );
  a->add_nested_Block( son );
  auto b = block_with_x( 1 );
  auto us = new UpdateSolver( b , nullptr , c.options );
  a->register_Solver( us );
  auto fake = new FakeSolver();
  b->register_Solver( fake );
  auto & mods = fake->get_Modification_list();
  mods.clear();

  x_of( a )[ 0 ].is_fixed( true , eModBlck );  // concerns_Block()
  x_of( a )[ 1 ].is_fixed( true , eNoBlck );   // ! concerns_Block()
  x_of( son )[ 0 ].is_fixed( true , eModBlck );

  std::vector< Variable * > expected;
  if( c.from_root_mod )
   expected.push_back( & x_of( a )[ 0 ] );
  if( c.from_root_nomod )
   expected.push_back( & x_of( a )[ 1 ] );
  if( c.from_son )
   expected.push_back( & x_of( son )[ 0 ] );

  assert( mods.size() == expected.size() );
  Index k = 0;
  for( auto & mod : mods ) {
   auto vmod = std::dynamic_pointer_cast< VariableMod >( mod );
   assert( vmod && ( vmod->variable() == expected[ k++ ] ) );
   }
  assert( b->is_owned_by( nullptr ) );  // not left locked

  // an inhibited UpdateSolver passes nothing
  mods.clear();
  us->inhibit_Modification( true );
  x_of( a )[ 0 ].is_fixed( false , eModBlck );
  assert( mods.empty() );

  a->unregister_Solvers( true );
  b->unregister_Solvers( true );
  delete a;
  delete b;
  }

 std::cout << "UpdateSolver: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*------------------------------- R3BSolver --------------------------------*/
/*--------------------------------------------------------------------------*/
/* An R3BSolver attached to a box LP whose R3 Block is a mirror of it, solved
 * by a BoxSolver: the bounds are those of the BoxSolver on the side that the
 * kind of R3 Block allows, the solution is mapped back, a change of the
 * original Block reaches the mirror, and the mirror goes when R3BSolver is
 * detached. Without its extra Configuration there is no R3 Block, and one
 * that is not the vector of the three Configuration is refused. compute(),
 * called while another thread holds the Solver, waits for it. */

/// a box LP whose R3 Block is a mirror of it

class MirroredBlock : public AbstractBlock {
 public:
 Block * get_R3_Block( Configuration * r3bc = nullptr ,
		       Block * base = nullptr ,
		       Block * father = nullptr ) override {
  auto m = new AbstractBlock( father );
  m->mirror( this );
  return( m );
  }
 };

/// the ComputeConfig of an R3BSolver whose R3 Block is solved by a BoxSolver

static const char * const r3bs_cfg =
 "ComputeConfig 1 0 0 0 0 0 0\n"
 "SimpleConfiguration<std::vector<Configuration*>> 3 * *\n"
 "BlockSolverConfig 1 1 BoxSolver 1 *\n";

static ComputeConfig * read_cfg( const std::string & text )
{
 std::istringstream is( text );
 return( dynamic_cast< ComputeConfig * >( Configuration::deserialize( is ) ) );
 }

/// min x_0 - 2 x_1 , 0 <= x_0 <= 2 , -1 <= x_1 <= 1, whose R3 Block is a
/// mirror of it; box gets its BoxConstraint

static MirroredBlock * mirrored_box_LP( std::vector< BoxConstraint > * & box )
{
 auto block = new MirroredBlock;
 block->add_static_variable( *kept( new std::vector< ColVariable >( 2 ) ) ,
			     "x" );
 auto & x = x_of( block );
 box = kept( new std::vector< BoxConstraint >( 2 ) );
 block->add_static_constraint( *box , "box" );
 const std::vector< double > lb = { 0 , -1 } , ub = { 2 , 1 };
 for( Index j = 0 ; j < 2 ; ++j ) {
  ( *box )[ j ].set_variable( & x[ j ] , eNoMod );
  ( *box )[ j ].set_lhs( lb[ j ] , eNoMod );
  ( *box )[ j ].set_rhs( ub[ j ] , eNoMod );
  }
 LinearFunction::v_coeff_pair cp = { { & x[ 0 ] , 1 } , { & x[ 1 ] , -2 } };
 auto obj = kept( new FRealObjective( block ,
				      new LinearFunction( std::move( cp ) ) ) );
 obj->set_sense( Objective::eMin , eNoMod );
 block->set_objective( obj , eNoMod );
 return( block );
 }

static void test_R3BSolver( void )
{
 std::vector< BoxConstraint > * box = nullptr;
 auto block = mirrored_box_LP( box );

 // no extra Configuration: no R3 Block, nothing to compute
 auto slv = new R3BSolver();
 block->register_Solver( slv );
 assert( ( slv->get_R3B() == nullptr ) &&
	 ( slv->compute() == Solver::kError ) );

 // a wrong extra Configuration is refused
 auto bad = read_cfg( "ComputeConfig 1 0 0 0 0 0 0\n"
		      "SimpleConfiguration<std::vector<Configuration*>> 1 *\n" );
 assert( bad && throws< std::invalid_argument >( [ & ]() {
	  slv->set_ComputeConfig( bad ); } ) );
 delete bad;

 auto cfg = read_cfg( r3bs_cfg );
 assert( cfg );
 slv->set_ComputeConfig( cfg );
 delete cfg;
 assert( slv->get_R3B() && slv->get_inner_Solver() &&
	 ( slv->get_inner_Solver()->classname() == "BoxSolver" ) );

 // a Reformulation: both bounds, and the solution mapped back
 assert( slv->compute() == Solver::kOK );
 assert( equal( slv->get_lb() , -2 ) && equal( slv->get_ub() , -2 ) );
 assert( equal( slv->get_var_value() , -2 ) );
 slv->get_var_solution();
 assert( ( values_of( block ) == std::vector< double >( { 0 , 1 } ) ) );

 // a change of the original Block reaches the R3 Block
 ( *box )[ 1 ].set_rhs( 3 );
 assert( slv->compute() == Solver::kOK );
 expect( equal( slv->get_lb() , -6 ) , "R3BSolver: after the change of a "
	 "bound, lb = " + std::to_string( slv->get_lb() ) + ", expected -6" );

 // compute() called by another thread while this one holds the Solver
 // waits until it is given back, and then leaves the Solver free
 {
  std::atomic< bool > done = false;
  int status = Solver::kError;
  slv->lock();
  std::thread t( [ & ]() {
   status = slv->compute();
   done = true;
   } );
  std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
  const bool waited = ! done;
  slv->unlock();
  t.join();
  expect( waited , "R3BSolver: compute() waits for the Solver" );
  assert( status == Solver::kOK );
  bool free = false;
  std::thread u( [ & ]() {
   if( ( free = slv->try_lock() ) )
    slv->unlock();
   } );
  u.join();
  expect( free , "R3BSolver: after compute() the Solver is not locked" );
  }

 // a Relaxation only gives the lower bound, a Restriction the upper one
 slv->set_par( R3BSolver::intR3BKind , R3BSolver::kRelaxation );
 assert( equal( slv->get_lb() , -6 ) && ( slv->get_ub() == INF ) );
 assert( ! slv->is_var_feasible() );
 slv->set_par( R3BSolver::intR3BKind , R3BSolver::kRestriction );
 assert( ( slv->get_lb() == - INF ) && equal( slv->get_ub() , -6 ) );
 assert( throws< std::invalid_argument >( [ & ]() {
	  slv->set_par( R3BSolver::intR3BKind , 3 ); } ) );

 // the extra Configuration is given back with the parameters
 auto got = slv->get_ComputeConfig();
 assert( got && got->f_extra_Configuration );
 delete got;

 // detached, the R3 Block goes
 block->unregister_Solver( slv );
 assert( slv->get_R3B() == nullptr );
 delete slv;
 delete block;

 std::cout << "R3BSolver: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The R3 Block is made while the original Block is read_lock()-ed by the
 * R3BSolver: if another thread holds the Block, set_ComputeConfig() waits
 * for it to be given back before copying it; if another entity of this
 * thread holds it, the R3 Block cannot be made and std::runtime_error is
 * thrown; if the identity of the R3BSolver holds it, nothing is taken and
 * the R3 Block is made. */

static void test_R3BSolver_lock( void )
{
 std::vector< BoxConstraint > * box = nullptr;
 auto block = mirrored_box_LP( box );
 auto slv = new R3BSolver();
 block->register_Solver( slv );
 auto cfg = read_cfg( r3bs_cfg );
 assert( cfg );

 // another thread holds the Block: the R3 Block waits for it
 {
  int other = 0;
  std::atomic< bool > held = false , release = false , done = false;
  std::thread w( [ & ]() {
   const bool got = block->lock( & other );
   held = true;
   while( ! release )
    std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );
   if( got )
    block->unlock( & other );
   } );
  while( ! held )
   std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );
  std::thread m( [ & ]() {
   slv->set_ComputeConfig( cfg );
   done = true;
   } );
  std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
  const bool waited = ( ! done ) && ( slv->get_R3B() == nullptr );
  release = true;
  w.join();
  m.join();
  expect( waited , "R3BSolver: the R3 Block waits for the Block held by "
	  "another thread" );
  assert( slv->get_R3B() && ( slv->compute() == Solver::kOK ) );
  assert( equal( slv->get_lb() , -2 ) );
  }

 // another entity of this thread holds the Block: no R3 Block, and the
 // Block is left as it was
 {
  int other = 0;
  assert( block->lock( & other ) );
  const bool refused = throws< std::runtime_error >( [ & ]() {
   slv->set_ComputeConfig( cfg ); } );
  const bool still = block->is_owned_by( & other );
  block->unlock( & other );
  expect( refused && ( slv->get_R3B() == nullptr ) , "R3BSolver: the R3 "
	  "Block is made while the Block is held in this thread" );
  expect( still , "R3BSolver: the lock of the Block is not left as found" );
  }

 // the identity of the R3BSolver holds the Block: the R3 Block is made
 assert( block->lock( slv->id() ) );
 slv->set_ComputeConfig( cfg );
 const bool owned = block->is_owned_by( slv->id() );
 block->unlock( slv->id() );
 expect( slv->get_R3B() && owned , "R3BSolver: the R3 Block is not made "
	 "under the lock of its own identity" );
 assert( slv->compute() == Solver::kOK );
 ( *box )[ 1 ].set_rhs( 3 );
 assert( ( slv->compute() == Solver::kOK ) && equal( slv->get_lb() , -6 ) );

 delete cfg;
 block->unregister_Solver( slv );
 delete slv;
 delete block;

 std::cout << "R3BSolver under the lock of the Block: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* An R3BSolver whose R3 Block is the LP dual of an AbstractBlock [see
 * AbstractBlock::get_R3_Block()], read from R3BSCfg-dual.txt: the x of the
 * primal are minus the dual values of the rows of the dual, hence they come
 * back only if the inner Solver writes its dual solution too, which
 * intR3BDualSol asks. The inner Solver is a DualProbe, which gives the
 * optimal solution of the dual of
 *
 *   min x , x >= 2
 *
 * i.e., max 2 w , w = 1 , w >= 0, with the dual value -2 of its row. */

/// a CDASolver that gives the solution it is told, its "optimal" one

class DualProbe : public CDASolver {
 public:
 int compute( bool changedvars = true ) override { return( kOK ); }

 void get_var_solution( Configuration * solc = nullptr ) override {
  auto & y = *f_Block->get_static_variable_v< ColVariable >( 0 );
  for( Index k = 0 ; k < y.size() ; ++k )
   y[ k ].set_value( f_y[ k ] );
  }

 void get_dual_solution( Configuration * solc = nullptr ) override {
  auto & c = *f_Block->get_static_constraint_v< FRowConstraint >( 0 );
  for( Index j = 0 ; j < c.size() ; ++j )
   c[ j ].set_dual( f_d[ j ] );
  }

 std::vector< double > f_y;  ///< the values of the ColVariable
 std::vector< double > f_d;  ///< the dual values of the FRowConstraint

 private:
 SMSpp_insert_in_factory_h;
 };

SMSpp_insert_in_factory_cpp_0( DualProbe );

static void test_R3BSolver_dual( void )
{
 auto block = new AbstractBlock;
 block->add_static_variable( *kept( new std::vector< ColVariable >( 1 ) ) ,
			     "x" );
 auto & x = x_of( block );
 auto rows = kept( new std::vector< FRowConstraint >( 1 ) );
 ( *rows )[ 0 ].set_function( new LinearFunction( { { & x[ 0 ] , 1 } } ) ,
			      eNoMod );
 ( *rows )[ 0 ].set_lhs( 2 , eNoMod );
 ( *rows )[ 0 ].set_rhs( INF , eNoMod );
 block->add_static_constraint( *rows , "r" );
 auto obj = kept( new FRealObjective( block ,
				      new LinearFunction( { { & x[ 0 ] , 1 } } )
				      ) );
 block->set_objective( obj , eNoMod );

 auto slv = new R3BSolver();
 block->register_Solver( slv );
 auto cfg = dynamic_cast< ComputeConfig * >(
			     Configuration::deserialize( "R3BSCfg-dual.txt" ) );
 if( ! cfg ) {
  expect( false , "R3BSCfg-dual.txt is not a ComputeConfig" );
  block->unregister_Solver( slv );
  delete slv;
  delete block;
  return;
  }
 slv->set_ComputeConfig( cfg );
 delete cfg;
 assert( slv->get_int_par( R3BSolver::intR3BDualSol ) == 1 );
 auto dual = dynamic_cast< AbstractBlock * >( slv->get_R3B() );
 auto probe = dynamic_cast< DualProbe * >( slv->get_inner_Solver() );
 assert( dual && ( dual->get_dualized() == block ) && probe );
 probe->f_y = { 1 };
 probe->f_d = { -2 };
 assert( slv->compute() == Solver::kOK );

 // the primal solution alone: the dual values of the rows of the dual are
 // not written, and x is what they are
 slv->set_par( R3BSolver::intR3BDualSol , 0 );
 slv->get_var_solution();
 assert( equal( ( *rows )[ 0 ].get_dual() , -1 ) );
 expect( equal( x[ 0 ].get_value() , 0 ) , "R3BSolver: without "
	 "intR3BDualSol, x = " + std::to_string( x[ 0 ].get_value() ) +
	 ", expected 0" );

 // the dual solution too: x is the optimal one
 slv->set_par( R3BSolver::intR3BDualSol , 1 );
 slv->get_var_solution();
 expect( equal( x[ 0 ].get_value() , 2 ) , "R3BSolver: with intR3BDualSol, "
	 "x = " + std::to_string( x[ 0 ].get_value() ) + ", expected 2" );
 assert( throws< std::invalid_argument >( [ & ]() {
	  slv->set_par( R3BSolver::intR3BDualSol , 2 ); } ) );

 block->unregister_Solver( slv );
 delete slv;
 delete block;

 std::cout << "R3BSolver on the LP dual: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/*------------------------------ Solver base -------------------------------*/
/*--------------------------------------------------------------------------*/
/* The list of Solver registered to a Block: in the order they came, at the
 * front when so asked, a Solver registered twice being there once; each
 * Solver knows its Block, and forgets it when it is unregistered or
 * replaced; the sub-Block know that someone is listening as long as a
 * Solver is there. */

static void test_Solver_registration( void )
{
 auto a = block_with_x( 1 );
 auto son = block_with_x( 1 , a );
 a->add_nested_Block( son );
 auto s1 = new FakeSolver() , s2 = new FakeSolver() , s3 = new FakeSolver();

 assert( ! son->anyone_there() );
 a->register_Solver( s1 );
 a->register_Solver( s2 );
 a->register_Solver( s3 , true );
 a->register_Solver( s1 );
 assert( son->anyone_there() );
 {
  const auto & lst = a->get_registered_solvers();
  assert( ( std::vector< Solver * >( lst.begin() , lst.end() ) ==
	    std::vector< Solver * >( { s3 , s1 , s2 } ) ) );
  }
 assert( ( s1->get_Block() == a ) && ( s2->get_Block() == a ) &&
	 ( s3->get_Block() == a ) );
 assert( throws< std::invalid_argument >( [ & ]() {
	  a->register_Solver( nullptr ); } ) );

 // unregistered, not deleted; unregistering it again does nothing
 a->unregister_Solver( s1 );
 assert( s1->get_Block() == nullptr );
 a->unregister_Solver( s1 );
 assert( a->get_registered_solvers().size() == 2 );

 // s1 takes the place of s3
 a->replace_Solver( s1 , a->get_registered_solvers().begin() );
 {
  const auto & lst = a->get_registered_solvers();
  assert( ( std::vector< Solver * >( lst.begin() , lst.end() ) ==
	    std::vector< Solver * >( { s1 , s2 } ) ) );
  }
 assert( ( s1->get_Block() == a ) && ( s3->get_Block() == nullptr ) );
 delete s3;

 a->unregister_Solver( s2 , true );
 a->unregister_Solver( s1 , true );
 assert( a->get_registered_solvers().empty() );
 assert( ! son->anyone_there() );

 delete a;

 std::cout << "Solver registration: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The queue of Modification a Solver sees: in the order they are issued,
 * from the Block and from its sons; a NBModification wipes what came
 * before; the Modification sent on a channel arrive as one GroupModification
 * when the channel is closed, with the sub-Modification in their order; an
 * inhibited Solver sees nothing. */

static void test_Solver_Modification_queue( void )
{
 auto a = block_with_x( 3 );
 auto son = block_with_x( 1 , a );
 a->add_nested_Block( son );
 auto fake = new FakeSolver();
 a->register_Solver( fake );
 auto & mods = fake->get_Modification_list();
 mods.clear();

 auto & x = x_of( a );
 x[ 2 ].is_fixed( true );
 x_of( son )[ 0 ].is_fixed( true );
 x[ 0 ].is_fixed( true );
 {
  std::vector< Variable * > expected = { & x[ 2 ] , & x_of( son )[ 0 ] ,
					 & x[ 0 ] };
  assert( mods.size() == 3 );
  Index k = 0;
  for( auto & mod : mods ) {
   auto vmod = std::dynamic_pointer_cast< VariableMod >( mod );
   assert( vmod && ( vmod->variable() == expected[ k++ ] ) );
   }
  }

 // a NBModification wipes the queue
 a->add_Modification( std::make_shared< NBModification >( a ) );
 assert( mods.size() == 1 );
 assert( std::dynamic_pointer_cast< NBModification >( mods.front() ) );
 mods.clear();

 // a channel: nothing arrives until it is closed, then one group
 auto chnl = a->open_channel();
 x[ 1 ].is_fixed( true , Observer::make_par( eModBlck , chnl ) );
 x[ 0 ].is_fixed( false , Observer::make_par( eModBlck , chnl ) );
 assert( mods.empty() );
 a->close_channel( chnl );
 assert( mods.size() == 1 );
 {
  auto gmod = std::dynamic_pointer_cast< GroupModification >( mods.front() );
  assert( gmod && ( gmod->sub_Modifications().size() == 2 ) );
  auto m1 = std::dynamic_pointer_cast< VariableMod >(
				       gmod->sub_Modifications().front() );
  auto m2 = std::dynamic_pointer_cast< VariableMod >(
				       gmod->sub_Modifications().back() );
  assert( m1 && m2 && ( m1->variable() == & x[ 1 ] ) &&
	  ( m2->variable() == & x[ 0 ] ) );
  }
 mods.clear();

 // an inhibited Solver sees nothing, and then sees again
 fake->inhibit_Modification( true );
 x[ 1 ].is_fixed( false );
 assert( mods.empty() );
 fake->inhibit_Modification( false );
 x[ 1 ].is_fixed( true );
 assert( mods.size() == 1 );

 a->unregister_Solvers( true );
 delete a;

 std::cout << "Solver Modification queue: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* The tables of the parameters of Solver, CDASolver and BoxSolver: every
 * index has a name that is read back as the same index, the defaults are
 * those documented, a name that is no parameter is answered with Inf, and
 * an index that is no parameter is thrown at. */

template< class S >
static void check_tables( S & s , const std::string & who )
{
 using idx_type = Solver::idx_type;

 for( idx_type i = 0 ; i < s.get_num_int_par() ; ++i ) {
  assert( s.int_par_str2idx( s.int_par_idx2str( i ) ) == i );
  assert( s.get_int_par( i ) == s.get_dflt_int_par( i ) );
  }
 for( idx_type i = 0 ; i < s.get_num_dbl_par() ; ++i ) {
  assert( s.dbl_par_str2idx( s.dbl_par_idx2str( i ) ) == i );
  const double v = s.get_dbl_par( i ) , d = s.get_dflt_dbl_par( i );
  assert( ( v == d ) || ( std::isnan( v ) && std::isnan( d ) ) );
  }
 for( idx_type i = 0 ; i < s.get_num_str_par() ; ++i ) {
  assert( s.str_par_str2idx( s.str_par_idx2str( i ) ) == i );
  assert( s.get_str_par( i ) == s.get_dflt_str_par( i ) );
  }

 assert( s.int_par_str2idx( "" ) == Inf< idx_type >() );
 assert( s.int_par_str2idx( "intMaxIte" ) == Inf< idx_type >() );
 assert( s.int_par_str2idx( "dblRelAcc" ) == Inf< idx_type >() );
 assert( s.dbl_par_str2idx( "intMaxIter" ) == Inf< idx_type >() );
 assert( s.str_par_str2idx( "nonesuch" ) == Inf< idx_type >() );

 assert( throws< std::invalid_argument >( [ & ]() {
	  (void) s.int_par_idx2str( s.get_num_int_par() ); } ) );
 assert( throws< std::invalid_argument >( [ & ]() {
	  (void) s.dbl_par_idx2str( s.get_num_dbl_par() ); } ) );
 assert( throws< std::invalid_argument >( [ & ]() {
	  (void) s.str_par_idx2str( s.get_num_str_par() ); } ) );
 assert( throws< std::invalid_argument >( [ & ]() {
	  (void) s.get_dflt_int_par( s.get_num_int_par() ); } ) );
 assert( throws< std::invalid_argument >( [ & ]() {
	  (void) s.get_dflt_dbl_par( s.get_num_dbl_par() ); } ) );

 std::cout << who << " parameter tables: done" << std::endl;
 }

static void test_Solver_parameters( void )
{
 FakeSolver fake;
 assert( fake.get_num_int_par() == Solver::intLastAlgPar );
 assert( fake.get_num_dbl_par() == Solver::dblLastAlgPar );
 assert( fake.get_num_str_par() == Solver::strLastAlgPar );
 assert( fake.get_dflt_int_par( Solver::intMaxIter ) == Inf< int >() );
 assert( fake.get_dflt_int_par( Solver::intMaxThread ) == 1 );
 assert( fake.get_dflt_int_par( Solver::intEverykIt ) == 0 );
 assert( fake.get_dflt_int_par( Solver::intMaxSol ) == 1 );
 assert( fake.get_dflt_int_par( Solver::intLogVerb ) == 0 );
 assert( fake.get_dflt_dbl_par( Solver::dblMaxTime ) == INF );
 assert( fake.get_dflt_dbl_par( Solver::dblRelAcc ) == 1e-6 );
 assert( fake.get_dflt_dbl_par( Solver::dblAbsAcc ) == INF );
 assert( fake.get_dflt_dbl_par( Solver::dblUpCutOff ) == INF );
 assert( fake.get_dflt_dbl_par( Solver::dblLwCutOff ) == -INF );
 assert( fake.get_dflt_dbl_par( Solver::dblFAccSol ) == 0 );
 assert( fake.int_par_str2idx( "intMaxThread" ) == Solver::intMaxThread );
 assert( fake.str_par_str2idx( "strLogFileName" ) == Solver::strLogFileName );
 check_tables( fake , "Solver" );

 BoxSolver box;
 assert( box.get_num_int_par() == BoxSolver::intLastParBoxS );
 assert( box.get_num_dbl_par() == CDASolver::dblLastParCDAS );
 assert( box.int_par_str2idx( "intPDSol" ) == BoxSolver::intPDSol );
 assert( box.int_par_str2idx( "intMaxDSol" ) == CDASolver::intMaxDSol );
 assert( box.get_dflt_int_par( BoxSolver::intPDSol ) == 0 );
 assert( box.get_dflt_int_par( CDASolver::intMaxDSol ) == 1 );
 assert( box.get_dflt_dbl_par( CDASolver::dblRAccDSol ) == INF );
 assert( box.get_dflt_dbl_par( CDASolver::dblFAccDSol ) == 0 );
 check_tables( box , "BoxSolver" );

 R3BSolver r3b;
 assert( r3b.get_num_int_par() == R3BSolver::intLastParR3BS );
 assert( r3b.int_par_str2idx( "intR3BDualSol" ) == R3BSolver::intR3BDualSol );
 assert( r3b.get_dflt_int_par( R3BSolver::intR3BDualSol ) == 0 );
 check_tables( r3b , "R3BSolver" );

 // intPDSol is kept to its three bits
 box.set_par( BoxSolver::intPDSol , 13 );
 assert( box.get_int_par( BoxSolver::intPDSol ) == 5 );
 }

/*--------------------------------------------------------------------------*/
/* A class that redefines some of the set_par() or get_*_par() of its base
 * hides all the others, by index and by name, when it is the static type of
 * the call, and a double may then be converted to the int of the version it
 * redefines; each class below has all of them, as ThinComputeInterface. */

using vint = std::vector< int >;
using vdbl = std::vector< double >;
using vstr = std::vector< std::string >;

template< class T , class V >
concept has_set_par = requires {
 static_cast< void ( T::* )( Solver::idx_type , V ) >( & T::set_par );
 static_cast< bool ( T::* )( const std::string & , V ) >( & T::set_par );
 };

template< class T >
concept has_get_par = requires( const T & t , Solver::idx_type i ,
				const std::string & n ) {
 { t.get_int_par( i ) } -> std::same_as< int >;
 { t.get_int_par( n ) } -> std::same_as< int >;
 { t.get_dbl_par( i ) } -> std::same_as< double >;
 { t.get_dbl_par( n ) } -> std::same_as< double >;
 { t.get_str_par( n ) } -> std::same_as< const std::string & >;
 { t.get_vint_par( n ) } -> std::same_as< const vint & >;
 { t.get_vdbl_par( n ) } -> std::same_as< const vdbl & >;
 { t.get_vstr_par( n ) } -> std::same_as< const vstr & >;
 };

template< class T >
concept has_all_pars =
 has_set_par< T , int > && has_set_par< T , double > &&
 has_set_par< T , std::string && > &&
 has_set_par< T , const std::string & > &&
 has_set_par< T , vint && > && has_set_par< T , const vint & > &&
 has_set_par< T , vdbl && > && has_set_par< T , const vdbl & > &&
 has_set_par< T , vstr && > && has_set_par< T , const vstr & > &&
 has_get_par< T >;

static_assert( has_all_pars< Solver > );
static_assert( has_all_pars< BoxSolver > );
static_assert( has_all_pars< R3BSolver > );
static_assert( has_all_pars< DQuadFunction > );
static_assert( has_all_pars< PolyhedralFunction > );
static_assert( has_all_pars< C05SumFunction > );
static_assert( has_all_pars< LagBFunction > );
static_assert( has_all_pars< BendersBFunction > );
static_assert( has_all_pars< FRealObjective > );
static_assert( has_all_pars< FRowConstraint > );

/* On objects: a double reaches the version of the double also when the
 * index is that of an int parameter of the class, which the int version of
 * the class would take, and the versions by name are there. */

static void test_parameter_overloads( void )
{
 using idx_type = Solver::idx_type;

 BoxSolver box;
 assert( box.set_par( "intPDSol" , 0 ) );
 const idx_type pds = BoxSolver::intPDSol;
 assert( pds < box.get_num_dbl_par() );
 box.set_par( pds , 5.0 );
 expect( box.get_int_par( "intPDSol" ) == 0 ,
	 "BoxSolver::set_par( idx , double ) goes to the int version" );
 assert( box.set_par( "dblRelAcc" , 1e-7 ) );

 // intGPMaxSz > 0 makes the int version of DQuadFunction throw
 DQuadFunction dq;
 const idx_type gp = C05Function::intGPMaxSz;
 assert( gp < dq.get_num_dbl_par() );
 expect( ! throws< std::invalid_argument >( [ & ]() {
	  dq.set_par( gp , 2.5 ); } ) ,
	 "DQuadFunction::set_par( idx , double ) goes to the int version" );
 assert( dq.set_par( "intGPMaxSz" , 0 ) );
 assert( dq.get_int_par( "intGPMaxSz" ) == 0 );

 // intPoolSides of LagBFunction, by index and by name, after the others
 // and before intLastLagBFPar
 LagBFunction lbf;
 const idx_type ps = LagBFunction::intPoolSides;
 static_assert( LagBFunction::intPoolSides ==
		LagBFunction::intPoolQuadMem + 1 );
 static_assert( LagBFunction::intLastLagBFPar ==
		LagBFunction::intPoolSides + 1 );
 expect( lbf.get_dflt_int_par( ps ) == 0 ,
	 "LagBFunction: intPoolSides is not 0 by default" );
 expect( lbf.get_int_par( ps ) == 0 ,
	 "LagBFunction: intPoolSides does not start at its default" );
 lbf.set_par( ps , 1 );
 expect( lbf.get_int_par( ps ) == 1 ,
	 "LagBFunction: intPoolSides is not kept by index" );
 expect( lbf.get_int_par( "intPoolSides" ) == 1 ,
	 "LagBFunction: intPoolSides is not read by name" );
 expect( lbf.int_par_str2idx( "intPoolSides" ) == ps ,
	 "LagBFunction: the name intPoolSides has a wrong index" );
 expect( lbf.int_par_idx2str( ps ) == "intPoolSides" ,
	 "LagBFunction: the index of intPoolSides has a wrong name" );
 expect( lbf.int_par_idx2str( LagBFunction::intPoolQuadMem ) ==
	 "intPoolQuadMem" , "LagBFunction: intPoolQuadMem has moved" );
 assert( lbf.set_par( "intPoolSides" , 0 ) );
 expect( lbf.get_int_par( ps ) == 0 ,
	 "LagBFunction: intPoolSides is not kept by name" );

 std::cout << "set_par() and get_*_par() overloads: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a FakeSolver that shows where it logs

class LogProbe : public FakeSolver {
 public:
 std::ostream * log( void ) const { return( f_log ); }
 };

/* strLogFileName opens the log file and get_str_par() returns its name; the
 * same name given again (a ComputeConfig applied again, or the one that
 * restores the previous parameters) leaves the file as it is, with what was
 * written in it; the empty name closes it, leaving alone a log given with
 * set_log(), and stops the logging into the file. */

static void test_Solver_log_file( void )
{
 const std::string name = "Misc_unit_test.log";
 const auto content = [ & ]() {
  std::ifstream in( name );
  return( std::string( std::istreambuf_iterator< char >( in ) ,
                       std::istreambuf_iterator< char >() ) );
  };

 LogProbe s;
 s.set_par( Solver::strLogFileName , std::string( name ) );
 expect( s.get_str_par( Solver::strLogFileName ) == name ,
	 "strLogFileName is not kept" );
 assert( s.log() );
 *s.log() << "logged" << std::endl;

 s.set_par( Solver::strLogFileName , std::string( name ) );
 expect( content() == "logged\n" ,
	 "the same strLogFileName given again empties the log file" );

 s.set_log( & std::cout );
 s.set_par( Solver::strLogFileName , std::string() );
 expect( s.log() == & std::cout ,
	 "the empty strLogFileName replaces the log given with set_log()" );
 expect( s.get_str_par( Solver::strLogFileName ).empty() ,
	 "the empty strLogFileName is not kept" );

 s.set_par( Solver::strLogFileName , std::string( name ) );
 s.set_par( Solver::strLogFileName , std::string() );
 expect( ! s.log() , "the empty strLogFileName leaves the log in the file" );

 std::remove( name.c_str() );
 std::cout << "Solver log file: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/* A compute() of BoxSolver that throws (here, on a Block whose Objective
 * has no sense) gives back the mutex of the Solver, which another thread
 * can then take. */

static void test_BoxSolver_throw_unlocks( void )
{
 auto block = block_with_x( 1 );
 auto slv = new BoxSolver();
 block->register_Solver( slv );

 expect( throws< std::invalid_argument >( [ & ]() { slv->compute(); } ) ,
	 "BoxSolver::compute() of a Block with no sense does not throw" );
 bool taken = false;
 std::thread probe( [ & ]() {
  taken = slv->try_lock();
  if( taken )
   slv->unlock();
  } );
 probe.join();
 expect( taken , "BoxSolver::compute() that throws leaves the Solver "
	 "locked" );

 block->unregister_Solver( slv );
 delete slv;
 delete block;
 std::cout << "BoxSolver that throws: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/
/// a Solver (or CDASolver) whose solution is x[ 0 ] = 1, and no dual

template< class Base >
class LockProbe : public Base {
 public:
 int compute( bool changedvars = true ) override { return( Base::kOK ); }

 void get_var_solution( Configuration * solc = nullptr ) override {
  x_of( Base::f_Block )[ 0 ].set_value( 1 );
  }

 void get_dual_solution( Configuration * solc = nullptr ) { }

 [[nodiscard]] const std::string & private_name( void ) const override {
  static const std::string name( "LockProbe" );
  return( name );
  }
 };

/*--------------------------------------------------------------------------*/
/* get_Solution() of Solver and CDASolver locks the Block only if it is not
 * the owner already, and then gives it back: a Block that the Solver owns
 * stays owned by it, and a Block that another entity of the same thread
 * owns, which lock() cannot take, makes it throw std::runtime_error and is
 * left to that entity, instead of being unlock()-ed by a non-owner. */

template< class Probe >
static void check_get_Solution_lock( const std::string & what )
{
 auto block = block_with_x( 1 );
 auto slv = new Probe();
 block->register_Solver( slv );

 // free: locked and given back
 auto sol = slv->get_Solution();
 expect( sol && equal( x_of( block )[ 0 ].get_value() , 1 ) ,
	 what + "::get_Solution() of a free Block gives no solution" );
 delete sol;
 int other = 0;
 expect( block->lock( & other ) ,
	 what + "::get_Solution() leaves a free Block locked" );
 block->unlock( & other );

 // owned by the Solver: still owned afterwards
 assert( block->lock( slv->id() ) );
 sol = slv->get_Solution();
 expect( sol , what + "::get_Solution() of an owned Block gives no solution" );
 delete sol;
 expect( block->is_owned_by( slv->id() ) ,
	 what + "::get_Solution() unlocks a Block that its Solver owned" );
 block->unlock( slv->id() );

 // owned by another entity of this thread: lock() fails
 assert( block->lock( & other ) );
 bool refused = false;
 try {
  delete slv->get_Solution();
  }
 catch( std::runtime_error & ) {
  refused = true;
  }
 catch( std::logic_error & e ) {
  expect( false , what + "::get_Solution() unlocks a Block it does not "
	  "own: " + e.what() );
  }
 expect( refused , what + "::get_Solution() of a Block it cannot lock "
	 "does not throw std::runtime_error" );
 expect( block->is_owned_by( & other ) ,
	 what + "::get_Solution() takes the Block from its owner" );
 if( block->is_owned_by( & other ) )
  block->unlock( & other );

 block->unregister_Solver( slv );
 delete slv;
 delete block;
 }

static void test_get_Solution_lock( void )
{
 check_get_Solution_lock< LockProbe< Solver > >( "Solver" );
 check_get_Solution_lock< LockProbe< CDASolver > >( "CDASolver" );
 std::cout << "get_Solution() and the lock of the Block: done" << std::endl;
 }

/*--------------------------------------------------------------------------*/

int main( int argc , char ** argv )
{
 test_GlobalInformation();
 test_DataMapping();
 test_Change();
 test_AbstractChange_fix();
 test_AbstractChange_bounds();
 test_BoxSolver_LP();
 test_BoxSolver_QP();
 test_BoxSolver_duals();
 test_BoxSolver_empty_box();
 test_BoxSolver_unbounded();
 test_BoxSolver_relaxed();
 test_BoxSolver_not_separable();
 test_UpdateSolver();
 test_R3BSolver();
 test_R3BSolver_lock();
 test_R3BSolver_dual();
 test_Solver_registration();
 test_Solver_Modification_queue();
 test_Solver_parameters();
 test_parameter_overloads();
 test_Solver_log_file();
 test_get_Solution_lock();
 test_BoxSolver_throw_unlocks();

 while( ! given.empty() )
  given.pop_back();

 if( n_failures ) {
  std::cout << "Misc_unit_test: " << n_failures << " check(s) failed"
	    << std::endl;
  return( 1 );
  }

 std::cout << "All tests passed!!" << std::endl;
 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- End File tests_Misc.cpp ------------------------*/
/*--------------------------------------------------------------------------*/
