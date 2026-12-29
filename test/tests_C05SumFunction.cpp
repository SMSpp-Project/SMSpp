/** @file
 * Unit tests for C05SumFunction as the Observer of its members.
 *
 * The sum takes the place of the Observer of each of its members, so that a
 * change of a member is a change of the sum: what the tests check is the
 * translation, i.e. that a Modification of a member is reported as one of
 * the sum with the same names and the same shift, that the original is still
 * handed to the Observer the member had, and that a GroupModification is
 * looked into rather than passed on untranslated, the translations of the
 * sub-Modification that say the same thing about the sum being merged into
 * one. The members are PolyhedralFunction, i.e. the very C05Function the
 * master problem of a bundle method is made of.
 *
 * The tests then check what the sum computes: its value and its
 * linearization are the sums of those of the members, a member with no
 * Variable included, the share of an absolute accuracy that each member is
 * given, proportional or equal, and what the sum does not allow is
 * rejected. Then, the global pools of the members are shared with somebody
 * else, as those of the components of a Block with more than one Solver
 * are: the sum keeps to its own entries, and two sums on the same members
 * can be destroyed in either order. Then, a member that throws while the
 * members are computed together is given to the caller only after the
 * others have ended. Last, the members computed together have one thread
 * each, and the intMaxThread given to the sum when computed alone, and
 * they have the smaller of the time left to the sum and of their own time
 * limit while they are computed, and the latter back after it.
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
#include "C05SumFunction.h"
#include "ColVariable.h"
#include "DQuadFunction.h"
#include "LinearFunction.h"
#include "PolyhedralFunction.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <future>
#include <iostream>
#include <stdexcept>
#include <memory>
#include <thread>
#include <vector>

// last, so that the headers above are read as the library was compiled
#include "TestAssert.h"

/*--------------------------------------------------------------------------*/
/*-------------------------------- USING -----------------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using Index = Function::Index;
using Range = Function::Range;
using Subset = Function::Subset;
using FunctionValue = Function::FunctionValue;

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/

/// an Observer that writes down what it is told, and nothing else
/** The Observer of the sum in the tests, and the one the members had before
 * the sum took their place: it keeps the Modification it receives, so that
 * what the sum says can be read off it. */

class Recorder : public Observer
{
 public:

 [[nodiscard]] Block * get_Block( void ) const override { return( nullptr ); }

 [[nodiscard]] bool anyone_there( void ) const override { return( true ); }

 void add_Modification( sp_Mod mod , ChnlName chnl = 0 ) override {
  v_mod.push_back( std::move( mod ) );
  }

 ChnlName open_channel( ChnlName chnl = 0 ,
                        GroupModification * gmpmod = nullptr ) override {
  return( ++f_chnl );
  }

 void close_channel( ChnlName chnl , bool force = false ) override {}

 void set_default_channel( ChnlName chnl = 0 ) override {}

 void clear( void ) { v_mod.clear(); }

 [[nodiscard]] std::size_t size( void ) const { return( v_mod.size() ); }

 [[nodiscard]] const sp_Mod & operator[]( std::size_t i ) const {
  return( v_mod[ i ] );
  }

 private:

 std::vector< sp_Mod > v_mod;    ///< what the Observer has been told
 ChnlName f_chnl = 0;            ///< the last channel name given out
 };

/*--------------------------------------------------------------------------*/

/// a Block that hands to a given Observer whatever comes up to it
/** A GroupModification is built by the channel machinery of a Block, and
 * this is how the tests get one: a channel is opened on the child, the
 * Modification of the members are sent on it, and closing it delivers the
 * whole group to the father, which passes it on to the sum. */

class Relay : public AbstractBlock
{
 public:

 explicit Relay( Observer * to ) : AbstractBlock() , f_to( to ) {}

 void add_Modification( sp_Mod mod , ChnlName chnl = 0 ) override {
  f_to->add_Modification( std::move( mod ) , chnl );
  }

 [[nodiscard]] bool anyone_there( void ) const override { return( true ); }

 private:

 Observer * f_to;   ///< where the Modification go
 };

/*--------------------------------------------------------------------------*/
/*------------------------------ FUNCTIONS ---------------------------------*/
/*--------------------------------------------------------------------------*/

/// the type and the names of a Modification of the sum, if it is one

static bool is_of( const sp_Mod & mod , const Function * f , int type ,
                   const Subset & which )
{
 const auto cmod = std::dynamic_pointer_cast< C05FunctionMod >( mod );
 if( ( ! cmod ) || ( cmod->function() != f ) )
  return( false );
 return( ( cmod->type() == type ) && ( cmod->which() == which ) );
 }

/*--------------------------------------------------------------------------*/

/// one linearization changed in member h, as the member would say it

static sp_Mod changed( PolyhedralFunction & member , Index name ,
                       FunctionValue shift = 0 )
{
 return( std::make_shared< C05FunctionMod >( & member ,
                            C05FunctionMod::AllLinearizationChanged ,
                            Subset( { name } ) , shift ) );
 }

/*--------------------------------------------------------------------------*/
/*------------------- VALUE AND LINEARIZATION OF THE SUM -------------------*/
/*--------------------------------------------------------------------------*/

/// true if calling f() throws an exception of type E

template< class E , class F >
static bool throws( F f )
{
 try {
  f();
  }
 catch( E & ) {
  return( true );
  }
 catch( ... ) {
  return( false );
  }
 return( false );
 }

/*--------------------------------------------------------------------------*/
/* The value and the linearization of a sum at a point where no Variable is
 * zero: the members are a DQuadFunction on { x0 , x1 }, a PolyhedralFunction
 * on { x1 , x2 } and a PolyhedralFunction with no Variable at all (a
 * constant), so that the "active" Variable of the sum are the union
 * { x0 , x1 , x2 }, x1 being shared. The value is the sum of the values of
 * the members, and the coefficients, over a Range or a Subset, the sum of
 * the gradients of the members mapped on the union, where a member that
 * does not have a Variable gives it nothing; the constant is the sum of the
 * constants. */

static void test_value_and_linearization( void )
{
 std::vector< ColVariable > x( 3 );
 x[ 0 ].set_value( 1 );
 x[ 1 ].set_value( -2 );
 x[ 2 ].set_value( 3 );

 // f1 = x0^2 + 3 x0 + 3 x1^2 - x1 + 0.5
 DQuadFunction f1( { std::make_tuple( & x[ 0 ] , 3.0 , 1.0 ) ,
		     std::make_tuple( & x[ 1 ] , -1.0 , 3.0 ) } , 0.5 );

 // f2 = max{ x1 + 2 x2 , - x1 + x2 + 4 }
 PolyhedralFunction f2( { & x[ 1 ] , & x[ 2 ] } ,
			{ { 1 , 2 } , { -1 , 1 } } , { 0 , 4 } );

 // f3 = 5, a member with no Variable
 PolyhedralFunction f3( {} , { {} } , { 5 } );
 assert( f3.get_num_active_var() == 0 );

 C05SumFunction sum( { & f1 , & f2 , & f3 } , false );
 assert( sum.get_num_active_var() == 3 );
 for( Index i = 0 ; i < 3 ; ++i )
  assert( sum.get_active_var( i ) == & x[ i ] );

 assert( sum.compute( true ) == Function::kOK );
 assert( ( f1.compute( true ) == Function::kOK ) &&
	 ( f2.compute( true ) == Function::kOK ) &&
	 ( f3.compute( true ) == Function::kOK ) );
 const double v1 = f1.get_value() , v2 = f2.get_value() ,
              v3 = f3.get_value();
 assert( v1 == 1 + 3 + 12 + 2 + 0.5 );
 assert( v2 == std::max( -2.0 + 6 , 2.0 + 3 + 4 ) );
 assert( v3 == 5 );
 assert( std::abs( sum.get_value() - ( v1 + v2 + v3 ) ) <= 1e-12 );

 // the gradient of the sum on { x0 , x1 , x2 }
 assert( sum.has_linearization( true ) );
 std::vector< double > g1( 2 ) , g2( 2 );
 assert( f1.has_linearization( true ) && f2.has_linearization( true ) );
 f1.get_linearization_coefficients( g1.data() );
 f2.get_linearization_coefficients( g2.data() );
 assert( ( g1[ 0 ] == 2 * 1 + 3 ) && ( g1[ 1 ] == 2 * 3 * ( -2 ) - 1 ) );
 assert( ( g2[ 0 ] == -1 ) && ( g2[ 1 ] == 1 ) );   // the second row
 const std::vector< double > grad{ g1[ 0 ] , g1[ 1 ] + g2[ 0 ] , g2[ 1 ] };

 std::vector< double > g( 3 , 1e30 );
 sum.get_linearization_coefficients( g.data() );
 assert( g == grad );

 std::vector< double > gr( 2 , 1e30 );
 sum.get_linearization_coefficients( gr.data() , Range( 1 , 3 ) );
 assert( ( gr[ 0 ] == grad[ 1 ] ) && ( gr[ 1 ] == grad[ 2 ] ) );

 std::vector< double > gs( 2 , 1e30 );
 sum.get_linearization_coefficients( gs.data() , Subset( { 2 , 0 } ) );
 assert( ( gs[ 0 ] == grad[ 2 ] ) && ( gs[ 1 ] == grad[ 0 ] ) );

 // an empty Range or Subset writes nothing
 std::vector< double > none( 1 , 1e30 );
 sum.get_linearization_coefficients( none.data() , Range( 2 , 2 ) );
 sum.get_linearization_coefficients( none.data() , Subset() );
 assert( none[ 0 ] == 1e30 );

 // the constant is the sum of those of the members
 const double a = f1.get_linearization_constant() +
                  f2.get_linearization_constant() +
                  f3.get_linearization_constant();
 assert( std::abs( sum.get_linearization_constant() - a ) <= 1e-12 );

 // at another point the sum follows
 x[ 1 ].set_value( 4 );
 assert( sum.compute( true ) == Function::kOK );
 f1.compute( true );
 f2.compute( true );
 assert( std::abs( sum.get_value() - ( f1.get_value() + f2.get_value() + 5 ) )
	 <= 1e-12 );
 assert( sum.has_linearization( true ) );
 sum.get_linearization_coefficients( g.data() );
 assert( ( g[ 0 ] == 5 ) && ( g[ 1 ] == 2 * 3 * 4 - 1 + 1 ) &&
	 ( g[ 2 ] == 2 ) );
 }

/*--------------------------------------------------------------------------*/
/* A sum of LinearFunction, one of which has no Variable: its constant is
 * part of the value and of the linearization constant, and it gives no
 * coefficient. */

static void test_sum_of_linear( void )
{
 std::vector< ColVariable > x( 2 );
 x[ 0 ].set_value( 2 );
 x[ 1 ].set_value( -3 );

 LinearFunction l1( { { & x[ 0 ] , 4 } } , 1 );
 LinearFunction l2( { { & x[ 1 ] , -2 } , { & x[ 0 ] , 0.5 } } , 2 );
 LinearFunction l3( {} , -7 );

 C05SumFunction sum( { & l1 , & l2 , & l3 } , false );
 assert( sum.get_num_active_var() == 2 );
 assert( sum.is_active( & x[ 0 ] ) == 0 );
 assert( sum.is_active( & x[ 1 ] ) == 1 );
 assert( sum.is_convex() && sum.is_concave() );

 assert( sum.compute( true ) == Function::kOK );
 assert( sum.get_value() == ( 8 + 1 ) + ( 6 + 1 + 2 ) - 7 );

 assert( sum.has_linearization( true ) );
 std::vector< double > g( 2 );
 sum.get_linearization_coefficients( g.data() );
 assert( ( g[ 0 ] == 4.5 ) && ( g[ 1 ] == -2 ) );
 assert( sum.get_linearization_constant() == 1 + 2 - 7 );

 // the absolute accuracies are those given to the sum, the default before
 // any is, not the share of the first member
 assert( sum.get_dbl_par( Function::dblAbsAcc ) ==
	 sum.get_dflt_dbl_par( Function::dblAbsAcc ) );
 sum.set_par( Function::dblAbsAcc , 1e-3 );
 sum.set_par( C05Function::dblAAccLin , 2e-3 );
 sum.set_par( C05Function::dblAAccMlt , 4e-3 );
 assert( sum.get_dbl_par( Function::dblAbsAcc ) == 1e-3 );
 assert( sum.get_dbl_par( C05Function::dblAAccLin ) == 2e-3 );
 assert( sum.get_dbl_par( C05Function::dblAAccMlt ) == 4e-3 );
 assert( sum.compute( true ) == Function::kOK );
 assert( sum.get_dbl_par( Function::dblAbsAcc ) == 1e-3 );

 // a sum of one member is that member
 C05SumFunction one( { & l3 } , false );
 assert( one.get_num_active_var() == 0 );
 assert( one.compute( true ) == Function::kOK );
 assert( one.get_value() == -7 );
 }

/*--------------------------------------------------------------------------*/
/// a LinearFunction that writes down the dblAbsAcc it is given

class AbsAccRecorder : public LinearFunction
{
 public:

 using LinearFunction::LinearFunction;
 using LinearFunction::set_par;

 void set_par( idx_type par , double value ) override {
  if( par == dblAbsAcc )
   f_abs = value;
  LinearFunction::set_par( par , value );
  }

 double f_abs = -1;  ///< the last dblAbsAcc given
 };

/*--------------------------------------------------------------------------*/
/* The absolute accuracy asked of the sum is shared out among the members:
 * in equal parts at the first compute(), when what they are worth is not
 * known, then in proportion to what each of them was worth, and in equal
 * parts again after set_equal_shares(). */

static void test_accuracy_shares( void )
{
 std::vector< ColVariable > x( 1 );
 x[ 0 ].set_value( 1 );

 AbsAccRecorder big( { { & x[ 0 ] , 99 } } , 1 );  // worth 100
 AbsAccRecorder small( {} , 1 );                   // worth 1

 C05SumFunction sum( { & big , & small } , false );
 sum.set_par( Function::dblAbsAcc , 1e-3 );

 assert( sum.compute( true ) == Function::kOK );
 assert( ( big.f_abs == 5e-4 ) && ( small.f_abs == 5e-4 ) );

 // proportional, with the floor 1 / ( 10 k ) of a share
 assert( sum.compute( true ) == Function::kOK );
 assert( big.f_abs > 9 * small.f_abs );
 assert( std::abs( big.f_abs + small.f_abs - 1e-3 ) <= 1e-15 );

 sum.set_equal_shares();
 assert( sum.compute( true ) == Function::kOK );
 assert( ( big.f_abs == 5e-4 ) && ( small.f_abs == 5e-4 ) );

 sum.set_equal_shares( false );
 assert( sum.compute( true ) == Function::kOK );
 assert( big.f_abs > 9 * small.f_abs );
 }

/*--------------------------------------------------------------------------*/
/// a PolyhedralFunction whose compute() takes some time, and may throw

class Slow : public PolyhedralFunction
{
 public:

 using PolyhedralFunction::PolyhedralFunction;

 int compute( bool changedvars = true ) override {
  std::this_thread::sleep_for( std::chrono::milliseconds( f_ms ) );
  if( f_throw )
   throw( std::runtime_error( "Slow::compute: as asked" ) );
  const int r = PolyhedralFunction::compute( changedvars );
  f_done = true;
  return( r );
  }

 int f_ms = 2;                     ///< how long compute() takes
 bool f_throw = false;             ///< whether compute() throws
 std::atomic< bool > f_done{ false };  ///< whether compute() has ended
 };

/*--------------------------------------------------------------------------*/
/* The members computed together, on threads given by a runner as a pool
 * would: when one of them throws, the one run by the caller or one run on
 * another thread, the exception reaches the caller only after the member
 * that is still running has ended, i.e., no member is left working on its
 * Block once compute() has returned. */

static void test_exception_waits_for_all( void )
{
 for( Index thrower = 0 ; thrower < 2 ; ++thrower ) {
  std::vector< ColVariable > x( 1 );
  Slow a( { & x[ 0 ] } , { { 1 } } , { 0 } );
  Slow b( { & x[ 0 ] } , { { 2 } } , { 0 } );
  Slow c( { & x[ 0 ] } , { { 3 } } , { 0 } );

  std::vector< std::thread > threads;
  C05SumFunction sum( { & a , & b , & c } , false );
  sum.set_members_at_once( 3 );
  sum.set_member_runner( [ & threads ]( ThinComputeInterface * f ,
					bool cv ) {
   std::packaged_task< int() > task( [ f , cv ]() {
				      return( f->compute( cv ) ); } );
   auto fut = task.get_future();
   threads.emplace_back( std::move( task ) );
   return( fut );
   } );

  // the first compute() is one member at a time, and it says what they cost
  assert( sum.compute( true ) == Function::kOK );
  for( auto & t : threads )
   t.join();
  threads.clear();

  // now a (thrower 0, run by the caller) or b (thrower 1, on a thread of
  // the runner) throws at once, while c takes much longer
  ( thrower ? b : a ).f_throw = true;
  c.f_ms = 200;
  c.f_done = false;
  assert( throws< std::runtime_error >( [ & sum ]() {
   sum.compute( true ); } ) );
  assert( c.f_done );     // c has ended before the exception got here

  for( auto & t : threads )
   t.join();
  }
 }

/*--------------------------------------------------------------------------*/
/// a Slow that writes down the intMaxThread it is given, and the one it
/// holds when computed

class ThreadRecorder : public Slow
{
 public:

 using Slow::Slow;
 using Slow::set_par;

 void set_par( idx_type par , int value ) override {
  if( par == intMaxThread )
   f_thread = value;
  Slow::set_par( par , value );
  }

 int compute( bool changedvars = true ) override {
  f_seen = f_thread;
  return( Slow::compute( changedvars ) );
  }

 int f_thread = -1;  ///< the last intMaxThread given
 int f_seen = -1;    ///< the intMaxThread held at the last compute()
 };

/*--------------------------------------------------------------------------*/
/* The intMaxThread given to the sum is what each member spends on itself
 * when computed alone; computed together, the members are given one thread
 * each, and they get back the one given to the sum when computed one at a
 * time again and when the sum is destroyed. */

static void test_member_threads( void )
{
 std::vector< ColVariable > x( 1 );
 ThreadRecorder a( { & x[ 0 ] } , { { 1 } } , { 0 } );
 ThreadRecorder b( { & x[ 0 ] } , { { 2 } } , { 0 } );
 ThreadRecorder c( { & x[ 0 ] } , { { 3 } } , { 0 } );
 const std::vector< ThreadRecorder * > all{ & a , & b , & c };
 auto seen = [ & all ]( int n ) {
  for( auto m : all )
   if( m->f_seen != n )
    return( false );
  return( true );
  };

 {
  C05SumFunction sum( { & a , & b , & c } , false );
  sum.set_members_at_once( 3 );
  sum.set_par( ThinComputeInterface::intMaxThread , 4 );
  assert( sum.get_int_par( ThinComputeInterface::intMaxThread ) == 4 );

  // the first compute() is one member at a time: each has its 4 threads
  assert( sum.compute( true ) == Function::kOK );
  assert( seen( 4 ) );

  // the members, worth a thread each, are computed together: one thread
  // each, while the sum still says 4
  assert( sum.compute( true ) == Function::kOK );
  assert( seen( 1 ) );
  assert( sum.get_int_par( ThinComputeInterface::intMaxThread ) == 4 );

  // one at a time again: the 4 threads are back
  sum.set_members_at_once( 1 );
  assert( sum.compute( true ) == Function::kOK );
  assert( seen( 4 ) );

  // together again, then a new intMaxThread while they hold one thread:
  // it is what they have from then on when alone
  sum.set_members_at_once( 3 );
  assert( sum.compute( true ) == Function::kOK );
  assert( seen( 1 ) );
  sum.set_par( ThinComputeInterface::intMaxThread , 2 );
  assert( sum.compute( true ) == Function::kOK );
  assert( seen( 1 ) );
  assert( sum.get_int_par( ThinComputeInterface::intMaxThread ) == 2 );
  sum.set_members_at_once( 1 );
  assert( sum.compute( true ) == Function::kOK );
  assert( seen( 2 ) );

  // destroyed while the members hold one thread each
  sum.set_members_at_once( 3 );
  assert( sum.compute( true ) == Function::kOK );
  assert( seen( 1 ) );
  }

 for( auto m : all )
  assert( m->f_thread == 2 );
 }

/*--------------------------------------------------------------------------*/

/// a sum, since it has a dblMaxTime, that writes down the one it has when it
/// is computed, takes some time, and may throw

class Timed : public C05SumFunction
{
 public:

 using C05SumFunction::C05SumFunction;

 int compute( bool changedvars = true ) override {
  f_seen = get_dbl_par( dblMaxTime );
  std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
  if( f_throw )
   throw( std::runtime_error( "Timed::compute: as asked" ) );
  return( C05SumFunction::compute( changedvars ) );
  }

 double f_seen = 0;      ///< the dblMaxTime at the last compute()
 bool f_throw = false;   ///< if compute() has to throw
 };

/*--------------------------------------------------------------------------*/

/// the time limits of the members, one at a time and together
/** The members of a sum with a time limit are given what is left of it, or
 * their own if it is shorter, and have the latter back when compute() ends,
 * whether it computes them one at a time or together, and also if one of
 * them throws. */

static void test_member_times( void )
{
 const double inf = Inf< double >();
 const double own[] = { inf , 50 , 1000 };  // none, shorter, longer
 const double all = 100;                    // the time of the sum

 ColVariable x;
 x.set_value( 1 );

 std::vector< std::unique_ptr< PolyhedralFunction > > pf;
 std::vector< std::unique_ptr< Timed > > timed;
 std::vector< C05Function * > members;
 for( double lim : own ) {
  pf.push_back( std::make_unique< PolyhedralFunction >(
     PolyhedralFunction::VarVector{ & x } ,
     PolyhedralFunction::MultiVector{ { 1 } , { -1 } } ,
     PolyhedralFunction::RealVector{ 0 , 0 } ) );
  timed.push_back( std::make_unique< Timed >(
                             std::vector< C05Function * >{ pf.back().get() } ) );
  timed.back()->set_par( C05Function::dblMaxTime , lim );
  members.push_back( timed.back().get() );
  }

 C05SumFunction sum( std::move( members ) );

 auto given_back = [ & ]( void ) {
  for( Index h = 0 ; h < 3 ; ++h )
   if( timed[ h ]->get_dbl_par( C05Function::dblMaxTime ) != own[ h ] )
    return( false );
  return( true );
  };

 // the first compute() is one member at a time, those with 3 threads that
 // follow are of the members together
 for( int threads : { 1 , 3 } ) {
  sum.set_par( C05Function::intMaxThread , threads );
  sum.set_par( C05Function::dblMaxTime , all );
  assert( sum.compute() == C05Function::kOK );
  assert( ( timed[ 0 ]->f_seen > 0 ) && ( timed[ 0 ]->f_seen <= all ) );
  assert( timed[ 1 ]->f_seen == own[ 1 ] );
  assert( ( timed[ 2 ]->f_seen > 0 ) && ( timed[ 2 ]->f_seen <= all ) );
  assert( given_back() );

  timed[ 1 ]->f_throw = true;
  assert( throws< std::runtime_error >( [ & sum ]() { sum.compute(); } ) );
  timed[ 1 ]->f_throw = false;
  assert( given_back() );

  // no time limit any more: each member has its own
  sum.set_par( C05Function::dblMaxTime , inf );
  assert( sum.compute() == C05Function::kOK );
  for( Index h = 0 ; h < 3 ; ++h )
   assert( timed[ h ]->f_seen == own[ h ] );
  assert( given_back() );
  }
 }

/*--------------------------------------------------------------------------*/
/* What a sum does not allow: no members at all, members that are not all
 * convex or all concave, a Variable of a member missing from those given,
 * and changing its Variable; the members are fixed once and for all, there
 * being no method to add or remove one. */

static void test_what_is_not_allowed( void )
{
 assert( throws< std::invalid_argument >( []() {
  C05SumFunction s{ std::vector< C05Function * >() }; } ) );

 std::vector< ColVariable > x( 2 );
 PolyhedralFunction convex( { & x[ 0 ] } , { { 1 } } , { 0 } );
 PolyhedralFunction concave( { & x[ 0 ] } , { { 1 } } , { 0 } ,
			     Inf< FunctionValue >() , false );
 assert( throws< std::invalid_argument >( [ & ]() {
  C05SumFunction s( { & convex , & concave } , false ); } ) );

 PolyhedralFunction other( { & x[ 1 ] } , { { 1 } } , { 0 } );
 assert( throws< std::invalid_argument >( [ & ]() {
  C05SumFunction s( { & convex , & other } , { & x[ 0 ] } , false ); } ) );

 C05SumFunction s( { & convex , & other } , false );
 assert( throws< std::logic_error >( [ & s ]() { s.remove_variable( 0 ); } ) );
 assert( s.get_num_active_var() == 2 );
 }

/*--------------------------------------------------------------------------*/
/*------------------- GLOBAL POOLS SHARED WITH OTHERS ----------------------*/
/*--------------------------------------------------------------------------*/

/// true if mod is a C05FunctionMod of f of type GlobalPoolRemoved
static bool is_removal( const sp_Mod & mod , const Function * f )
{
 const auto cmod = std::dynamic_pointer_cast< C05FunctionMod >( mod );
 return( cmod && ( cmod->function() == f ) &&
         ( cmod->type() == C05FunctionMod::GlobalPoolRemoved ) );
 }

/* The members m0 = max{ x0 , x1 } and m1 = max{ 2 x0 , 2 x1 } have their
 * global pools shared with somebody else, who stores in m0 the
 * linearization ( 0 , 1 ) at ( -1 , 1 ) under name 0, as another Solver of
 * their Block would. The sum, computed at ( 1 , -1 ), stores ( 3 , 0 ) under
 * its name 0: the entry of m1 goes to name 0 of m1, that of m0 to the first
 * name m0 has nothing at, and the linearization of the other is left as it
 * was. What the other does to its own entries is nothing to the sum, which
 * keeps its linearization; deleting its own, the sum deletes its entries
 * only, and the members say so to the Observer they had even under eNoMod;
 * when the other deletes an entry of the sum, the linearization it is in
 * leaves the sum, with the other entry. Two sums on the same members give
 * the members back their Observer whatever the order of their destruction.
 */

static void test_shared_pools( void )
{
 std::vector< ColVariable > x( 2 );
 auto make = [ & x ]( double c ) {
  return( std::make_unique< PolyhedralFunction >(
           PolyhedralFunction::VarVector( { & x[ 0 ] , & x[ 1 ] } ) ,
           PolyhedralFunction::MultiVector( { { c , 0 } , { 0 , c } } ) ,
           PolyhedralFunction::RealVector( { 0 , 0 } ) ) );
  };
 auto m0 = make( 1 );
 auto m1 = make( 2 );

 Recorder before;
 m0->register_Observer( & before );
 m1->register_Observer( & before );
 m0->set_par( C05Function::intGPMaxSz , 4 );
 m1->set_par( C05Function::intGPMaxSz , 4 );

 auto coeffs = []( C05Function & f , Index name ) {
  std::vector< FunctionValue > g( 2 );
  f.get_linearization_coefficients( g.data() , Range( 0 , 2 ) , name );
  return( g );
  };
 using Vec = std::vector< FunctionValue >;

 // the other stores ( 0 , 1 ) in m0 under name 0
 x[ 0 ].set_value( -1 );
 x[ 1 ].set_value( 1 );
 m0->compute();
 assert( m0->has_linearization( true ) );
 m0->store_linearization( 0 );
 assert( coeffs( *m0 , 0 ) == Vec( { 0 , 1 } ) );

 auto sum = std::make_unique< C05SumFunction >(
                     std::vector< C05Function * >( { m0.get() , m1.get() } ) );
 Recorder after;
 sum->register_Observer( & after );

 // the sum stores ( 3 , 0 ) under name 0, the entry of m0 elsewhere
 x[ 0 ].set_value( 1 );
 x[ 1 ].set_value( -1 );
 sum->compute();
 assert( sum->has_linearization( true ) );
 sum->store_linearization( 0 );
 assert( coeffs( *sum , 0 ) == Vec( { 3 , 0 } ) );
 assert( coeffs( *m0 , 0 ) == Vec( { 0 , 1 } ) );
 assert( coeffs( *m0 , 1 ) == Vec( { 1 , 0 } ) );
 assert( coeffs( *m1 , 0 ) == Vec( { 2 , 0 } ) );
 assert( ! sum->is_linearization_there( 1 ) );

 // the other deletes its own: nothing of the sum
 before.clear();
 after.clear();
 m0->delete_linearization( 0 );
 assert( before.size() == 1 );
 assert( after.size() == 0 );
 assert( sum->is_linearization_there( 0 ) );
 assert( coeffs( *sum , 0 ) == Vec( { 3 , 0 } ) );

 // the sum deletes its own, under eNoMod, the other keeping its entry
 m0->compute();
 assert( m0->has_linearization( true ) );
 m0->store_linearization( 2 );
 before.clear();
 after.clear();
 sum->delete_linearization( 0 , eNoMod );
 assert( after.size() == 0 );
 assert( before.size() == 2 );
 assert( is_removal( before[ 0 ] , m0.get() ) &&
         is_removal( before[ 1 ] , m1.get() ) );
 assert( ! sum->is_linearization_there( 0 ) );
 assert( ( ! m0->is_linearization_there( 1 ) ) &&
         ( ! m1->is_linearization_there( 0 ) ) );
 assert( m0->is_linearization_there( 2 ) );

 // the other deletes an entry of the sum: the linearization of the sum goes
 sum->compute();
 assert( sum->has_linearization( true ) );
 sum->store_linearization( 0 );
 assert( m0->is_linearization_there( 0 ) && m1->is_linearization_there( 0 ) );
 before.clear();
 after.clear();
 m1->delete_linearization( 0 );
 assert( after.size() == 1 );
 assert( is_of( after[ 0 ] , sum.get() , C05FunctionMod::GlobalPoolRemoved ,
                Subset( { 0 } ) ) );
 assert( ! sum->is_linearization_there( 0 ) );
 assert( ! m0->is_linearization_there( 0 ) );
 assert( m0->is_linearization_there( 2 ) );

 // two sums on the same members, the earlier one destroyed first
 auto later = std::make_unique< C05SumFunction >(
                     std::vector< C05Function * >( { m0.get() , m1.get() } ) );
 assert( m0->get_Observer() == later.get() );
 sum.reset();
 before.clear();
 m0->delete_linearization( 2 );
 assert( ( before.size() == 1 ) && is_removal( before[ 0 ] , m0.get() ) );
 later.reset();
 assert( ( m0->get_Observer() == & before ) &&
         ( m1->get_Observer() == & before ) );

 // and the later one first
 sum = std::make_unique< C05SumFunction >(
                     std::vector< C05Function * >( { m0.get() , m1.get() } ) );
 later = std::make_unique< C05SumFunction >(
                     std::vector< C05Function * >( { m0.get() , m1.get() } ) );
 later.reset();
 assert( m0->get_Observer() == sum.get() );
 sum.reset();
 assert( ( m0->get_Observer() == & before ) &&
         ( m1->get_Observer() == & before ) );
 }

/*--------------------------------------------------------------------------*/
/*--------------------------------- MAIN -----------------------------------*/
/*--------------------------------------------------------------------------*/

int main( void )
{
 // the members: three PolyhedralFunction on the same two Variable - - - - - -

 std::vector< ColVariable > x( 2 );

 auto make = []( std::vector< ColVariable > & x , double c ) {
  PolyhedralFunction::VarVector vars( { & x[ 0 ] , & x[ 1 ] } );
  PolyhedralFunction::MultiVector A( { { c , 0 } , { 0 , c } } );
  PolyhedralFunction::RealVector b( { 0 , 0 } );
  return( new PolyhedralFunction( std::move( vars ) , std::move( A ) ,
                                  std::move( b ) ) );
  };

 std::vector< PolyhedralFunction * > members{ make( x , 1 ) , make( x , 2 ) ,
                                              make( x , 3 ) };

 // the Observer the members had before the sum took their place
 Recorder before;
 for( auto m : members )
  m->register_Observer( & before );

 // the sum does not own the members: deleted after it
 std::vector< std::unique_ptr< PolyhedralFunction > > owned( members.begin() ,
							     members.end() );

 std::vector< C05Function * > cmp( members.begin() , members.end() );
 C05SumFunction sum( std::move( cmp ) , true );

 Recorder after;             // the Observer of the sum
 sum.register_Observer( & after );

 // the sum holds the names 0, 1 and 2, which are those of its entries in
 // the members, the global pools of the members being its alone
 sum.set_par( C05Function::intGPMaxSz , 3 );
 sum.compute();
 assert( sum.has_linearization( true ) );
 for( Index n = 0 ; n < 3 ; ++n ) {
  sum.store_linearization( n );
  for( auto m : members )
   assert( m->is_linearization_there( n ) );
  }

 // one Modification of one member is one Modification of the sum - - - - - -

 before.clear();
 after.clear();
 sum.add_Modification( changed( *members[ 0 ] , 1 ) );

 assert( after.size() == 1 );
 assert( is_of( after[ 0 ] , & sum ,
                C05FunctionMod::AllLinearizationChanged , Subset( { 1 } ) ) );
 assert( before.size() == 1 );   // the original still goes to the member's
 assert( std::dynamic_pointer_cast< FunctionMod >( before[ 0 ]
                                       )->function() == members[ 0 ] );

 // three of them, one per member, are three of the sum, since the sum is - -
 // told of them one at a time and cannot know that more are coming

 before.clear();
 after.clear();
 for( Index h = 0 ; h < 3 ; ++h )
  sum.add_Modification( changed( *members[ h ] , 1 ) );

 assert( after.size() == 3 );
 assert( before.size() == 3 );

 // the same three inside a GroupModification are one of the sum - - - - - - -

 before.clear();
 after.clear();
 {
  Relay relay( & sum );
  auto child = new AbstractBlock( & relay );
  relay.add_nested_Block( child );

  const auto chnl = child->open_channel();
  for( Index h = 0 ; h < 3 ; ++h )
   child->add_Modification( changed( *members[ h ] , 1 ) , chnl );
  child->close_channel( chnl );
  }

 assert( after.size() == 1 );
 assert( is_of( after[ 0 ] , & sum ,
                C05FunctionMod::AllLinearizationChanged , Subset( { 1 } ) ) );
 assert( before.size() == 1 );   // the group goes on whole, and once
 assert( std::dynamic_pointer_cast< GroupModification >( before[ 0 ] ) );

 // a group whose members do not say the same thing is not merged - - - - - -

 before.clear();
 after.clear();
 {
  Relay relay( & sum );
  auto child = new AbstractBlock( & relay );
  relay.add_nested_Block( child );

  const auto chnl = child->open_channel();
  child->add_Modification( changed( *members[ 0 ] , 1 ) , chnl );
  child->add_Modification( changed( *members[ 1 ] , 2 ) , chnl );
  child->close_channel( chnl );
  }

 assert( after.size() == 2 );
 assert( is_of( after[ 0 ] , & sum ,
                C05FunctionMod::AllLinearizationChanged , Subset( { 1 } ) ) );
 assert( is_of( after[ 1 ] , & sum ,
                C05FunctionMod::AllLinearizationChanged , Subset( { 2 } ) ) );

 // the shift of the merged one is the sum of theirs, a shift of one - - - - -
 // addend being a shift of the sum

 before.clear();
 after.clear();
 {
  Relay relay( & sum );
  auto child = new AbstractBlock( & relay );
  relay.add_nested_Block( child );

  const auto chnl = child->open_channel();
  for( Index h = 0 ; h < 3 ; ++h )
   child->add_Modification( changed( *members[ h ] , 1 , 2.5 ) , chnl );
  child->close_channel( chnl );
  }

 assert( after.size() == 1 );
 {
  const auto fmod = std::dynamic_pointer_cast< FunctionMod >( after[ 0 ] );
  assert( fmod );
  assert( fmod->shift() == 7.5 );
  }

 // the shifts of the merged ones add up as changes do: a monotone one
 // (+-INFshift) stays so only with ones of its sign, otherwise the change
 // is unpredictable (NaN), and the intervals [see FunctionMod::shift_lower()]
 // add up end by end - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 {
  static constexpr auto INF = FunctionMod::INFshift;
  static constexpr auto NaN = FunctionMod::NaNshift;
  // what the sum says of the members changed by the shifts sh, the first
  // member also with the interval [ lo , hi ] if it is not empty
  auto merged = [ & ]( std::vector< FunctionValue > sh , FunctionValue lo ,
                       FunctionValue hi ) {
   before.clear();
   after.clear();
   {
    Relay relay( & sum );
    auto child = new AbstractBlock( & relay );
    relay.add_nested_Block( child );

    const auto chnl = child->open_channel();
    for( Index h = 0 ; h < sh.size() ; ++h ) {
     auto mod = changed( *members[ h ] , 1 , sh[ h ] );
     if( ( ! h ) && ( lo <= hi ) )
      std::static_pointer_cast< FunctionMod >( mod )->set_shift_interval(
								    lo , hi );
     child->add_Modification( mod , chnl );
     }
    child->close_channel( chnl );
    }
   assert( after.size() == 1 );
   const auto fmod = std::dynamic_pointer_cast< FunctionMod >( after[ 0 ] );
   assert( fmod );
   return( fmod );
   };

  assert( merged( { INF , 2.5 } , 1 , 0 )->shift() == INF );
  assert( merged( { INF , INF , 0 } , 1 , 0 )->shift() == INF );
  assert( std::isnan( merged( { INF , -INF } , 1 , 0 )->shift() ) );
  assert( std::isnan( merged( { INF , -1 } , 1 , 0 )->shift() ) );
  assert( std::isnan( merged( { INF , NaN } , 1 , 0 )->shift() ) );
  assert( merged( { -INF , -2 } , 1 , 0 )->shift() == -INF );
  assert( std::isnan( merged( { -INF , 2 } , 1 , 0 )->shift() ) );

  // up at least 0 and by [ -1 , 2 ] with nothing known: [ -1 , INF ]
  auto fm = merged( { NaN , INF } , -1 , 2 );
  assert( std::isnan( fm->shift() ) );
  assert( ( fm->shift_lower() == -1 ) && ( fm->shift_upper() == INF ) );

  // [ -1 , 2 ] and a shift of 3 and one of -0.5: [ 1.5 , 4.5 ]
  fm = merged( { NaN , 3 , -0.5 } , -1 , 2 );
  assert( ( fm->shift_lower() == 1.5 ) && ( fm->shift_upper() == 4.5 ) );
  }

 // a single Modification of a member passes its interval on to the sum - - -

 before.clear();
 after.clear();
 {
  auto mod = changed( *members[ 2 ] , 0 , FunctionMod::NaNshift );
  std::static_pointer_cast< FunctionMod >( mod )->set_shift_interval( -3 ,
                                                                      0.5 );
  sum.add_Modification( mod );
  }
 assert( after.size() == 1 );
 {
  const auto fmod = std::dynamic_pointer_cast< FunctionMod >( after[ 0 ] );
  assert( fmod && ( fmod->function() == & sum ) );
  assert( ( fmod->shift_lower() == -3 ) && ( fmod->shift_upper() == 0.5 ) );
  }

 // the "active" Variable of the sum are the union of those of the members - -

 ColVariable y;                   // a Variable no member has
 assert( sum.get_num_active_var() == 2 );

 before.clear();
 after.clear();
 members[ 1 ]->add_variable( & y ,
			     PolyhedralFunction::RealVector( { 1 , 1 } ) );

 assert( sum.get_num_active_var() == 3 );      // the sum has gained it
 assert( sum.is_active( & y ) == 2 );
 {
  const auto vmod = std::dynamic_pointer_cast< FunctionModVarsAddd >(
                                                                after[ 0 ] );
  assert( vmod );
  assert( vmod->function() == & sum );
  assert( vmod->first() == 2 );
  assert( vmod->vars().size() == 1 );
  assert( vmod->vars().front() == & y );
  }

 // the same Variable added to another member is not new for the sum - - - - -

 before.clear();
 after.clear();
 members[ 2 ]->add_variable( & y ,
			     PolyhedralFunction::RealVector( { 1 , 1 } ) );

 assert( sum.get_num_active_var() == 3 );      // nothing has changed
 for( std::size_t i = 0 ; i < after.size() ; ++i )
  assert( ! std::dynamic_pointer_cast< FunctionModVars >( after[ i ] ) );

 // and it leaves the sum only when no member has it any more - - - - - - - -

 before.clear();
 after.clear();
 members[ 1 ]->remove_variable( members[ 1 ]->is_active( & y ) );

 assert( sum.get_num_active_var() == 3 );      // member 2 still has it
 for( std::size_t i = 0 ; i < after.size() ; ++i )
  assert( ! std::dynamic_pointer_cast< FunctionModVars >( after[ i ] ) );

 before.clear();
 after.clear();
 members[ 2 ]->remove_variable( members[ 2 ]->is_active( & y ) );

  assert( sum.get_num_active_var() == 2 );      // now nobody has it
 assert( sum.is_active( & y ) == Inf< Index >() );   // not "active" any more
 {
  bool said = false;
  for( std::size_t i = 0 ; i < after.size() ; ++i )
   if( const auto vmod = std::dynamic_pointer_cast< FunctionModVars >(
                                                              after[ i ] ) ) {
    assert( vmod->function() == & sum );
    assert( ! vmod->added() );
    assert( vmod->vars().size() == 1 );
    assert( vmod->vars().front() == & y );
    said = true;
    }
  assert( said );
  }

 // a Modification of something else is passed on as it is - - - - - - - - - -

 PolyhedralFunction stranger;
 before.clear();
 after.clear();
 sum.add_Modification( std::make_shared< FunctionMod >( & stranger , 1.0 ) );

 assert( after.size() == 1 );
 {
  const auto fmod = std::dynamic_pointer_cast< FunctionMod >( after[ 0 ] );
  assert( fmod );
  assert( fmod->function() == & stranger );   // not translated
  }
 assert( before.size() == 0 );

 for( auto m : members )
  m->register_Observer( nullptr );

 test_value_and_linearization();
 test_sum_of_linear();
 test_accuracy_shares();
 test_what_is_not_allowed();
 test_shared_pools();
 test_exception_waits_for_all();
 test_member_threads();
 test_member_times();

 std::cout << "All tests passed!!" << std::endl;

 return( 0 );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- End File tests_C05SumFunction.cpp ------------------*/
/*--------------------------------------------------------------------------*/
