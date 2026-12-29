/*--------------------------------------------------------------------------*/
/*----------------------- File ConeConstraint.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the ConeConstraint class, of VectorConeConstraint and
 * of the four cones of vectors deriving from it.
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Antonio Frangioni, Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*---------------------------- IMPLEMENTATION ------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <numbers>
#include <numeric>

#include "Block.h"
#include "ConeConstraint.h"
#include "QuadFunction.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

using ConeValue = ConeConstraint::ConeValue;
using Index = ConeConstraint::Index;
using Term = ConeConstraint::Term;

/// above this logarithm an entry of a cut is taken to overflow
constexpr double LogMax = 700;

/// below this logarithm a nonzero entry of a cut is taken to underflow
constexpr double LogMin = -700;

/// the square root of 2
constexpr double Sqrt2 = std::numbers::sqrt2;

/// the size of the buffer on the stack of compute() and separate()
constexpr std::size_t StackSize = 16;

/*--------------------------------------------------------------------------*/
/// the room for \p n values: \p stack if they fit, the thread_local otherwise

ConeValue * scratch( ConeValue * stack , std::size_t n )
{
 if( n <= StackSize )
  return( stack );
 thread_local std::vector< ConeValue > heap;
 if( heap.size() < n )
  heap.resize( n );
 return( heap.data() );
 }

/*--------------------------------------------------------------------------*/
/// || w ||_2 computed with scaling, so that it does not over- or underflow

ConeValue scaled_norm( const ConeValue * w , Index n )
{
 ConeValue m = 0;
 for( Index i = 0 ; i < n ; ++i )
  m = std::max( m , std::abs( w[ i ] ) );
 if( ( m == 0 ) || std::isinf( m ) )
  return( m );
 ConeValue s = 0;
 for( Index i = 0 ; i < n ; ++i ) {
  const ConeValue r = w[ i ] / m;
  s += r * r;
  }
 return( m * std::sqrt( s ) );
 }

/*--------------------------------------------------------------------------*/
/// log || w ||_2, finite also where || w ||_2 overflows; - inf for w = 0

ConeValue log_norm( const ConeValue * w , Index n )
{
 ConeValue m = 0;
 for( Index i = 0 ; i < n ; ++i )
  m = std::max( m , std::abs( w[ i ] ) );
 if( ( m == 0 ) || std::isinf( m ) )
  return( std::log( m ) );
 ConeValue s = 0;
 for( Index i = 0 ; i < n ; ++i ) {
  const ConeValue r = w[ i ] / m;
  s += r * r;
  }
 return( std::log( m ) + std::log( s ) / 2 );
 }

/*--------------------------------------------------------------------------*/
/// writes - f w / || w ||_2 in \p u, w != 0 being finite
/** The entries are divided by their largest absolute value before the
 * norm is taken, so that the unit vector is right also where || w ||_2
 * overflows (and w / || w ||_2 would be 0). */

void minus_unit( const ConeValue * w , Index n , ConeValue f ,
		 ConeValue * u )
{
 ConeValue m = 0;
 for( Index i = 0 ; i < n ; ++i )
  m = std::max( m , std::abs( w[ i ] ) );
 ConeValue s = 0;
 for( Index i = 0 ; i < n ; ++i ) {
  const ConeValue r = w[ i ] / m;
  s += r * r;
  }
 const ConeValue d = m * std::sqrt( s );
 if( std::isfinite( d ) ) {  // the plain ratio, as the documented cut
  for( Index i = 0 ; i < n ; ++i )
   u[ i ] = - ( w[ i ] / d ) * f;
  return;
  }
 const ConeValue ns = std::sqrt( s );
 for( Index i = 0 ; i < n ; ++i )
  u[ i ] = - ( ( w[ i ] / m ) / ns ) * f;
 }

/*--------------------------------------------------------------------------*/
/// orders the Term by row and then by Variable

void sort_terms( ConeConstraint::v_term_type & terms )
{
 std::sort( terms.begin() , terms.end() ,
	    []( const Term & a , const Term & b ) {
	     return( ( a.row < b.row ) ||
		     ( ( a.row == b.row ) && ( a.var < b.var ) ) ); } );
 }

/*--------------------------------------------------------------------------*/
/// throws if \p vars has a repetition, or one of \p active

void check_vars( const ConeConstraint::v_var_type & vars ,
		 const ConeConstraint::v_var_type & active ,
		 const std::string & where )
{
 auto all = active;
 all.insert( all.end() , vars.begin() , vars.end() );
 std::sort( all.begin() , all.end() );
 if( std::adjacent_find( all.begin() , all.end() ) != all.end() )
  throw( std::invalid_argument( where + ": a Variable is repeated" ) );
 if( std::find( vars.begin() , vars.end() , nullptr ) != vars.end() )
  throw( std::invalid_argument( where + ": a Variable is nullptr" ) );
 }

/*--------------------------------------------------------------------------*/
/// throws if a Term is out of \p k rows or \p n Variable, or repeated
/** \p terms must be sorted by row and Variable. */

void check_terms( const ConeConstraint::v_term_type & terms , Index k ,
		  Index n , const std::string & where )
{
 for( Index i = 0 ; i < terms.size() ; ++i ) {
  if( terms[ i ].row >= k )
   throw( std::invalid_argument( where + ": row " +
				 std::to_string( terms[ i ].row ) +
				 " of a Term is not smaller than the "
				 "dimension " + std::to_string( k ) ) );
  if( terms[ i ].var >= n )
   throw( std::invalid_argument( where + ": Variable index " +
				 std::to_string( terms[ i ].var ) +
				 " of a Term is not smaller than the number "
				 "of Variable " + std::to_string( n ) ) );
  if( i && ( terms[ i ].row == terms[ i - 1 ].row ) &&
      ( terms[ i ].var == terms[ i - 1 ].var ) )
   throw( std::invalid_argument( where + ": two Term have row " +
				 std::to_string( terms[ i ].row ) +
				 " and Variable " +
				 std::to_string( terms[ i ].var ) ) );
  }
 }

/*--------------------------------------------------------------------------*/
/// registers \p c with each Variable of \p vars, undoing it if one throws

void register_with( const ConeConstraint::v_var_type & vars ,
		    ConeConstraint * c )
{
 Index done = 0;
 try {
  for( ; done < vars.size() ; ++done )
   vars[ done ]->add_active( c );
  }
 catch( ... ) {
  while( done )
   vars[ --done ]->remove_active( c );
  throw;
  }
 }

/*--------------------------------------------------------------------------*/
/// true if the ConeConstraint has to issue a Modification of \p what

bool issue( const ConeConstraint * c , ModParam issueMod ,
	    Modification::ModConcern what )
{
 return( ( Observer::par2mod( issueMod ) != eNoMod ) && c->get_Block() &&
	 c->get_Block()->issue_mod( issueMod , what ) );
 }

/*--------------------------------------------------------------------------*/
/// sends \p mod to the Block of \p c

void send( const ConeConstraint * c , ModParam issueMod ,
	   std::shared_ptr< Modification > mod )
{
 c->get_Block()->add_Modification( std::move( mod ) ,
				   Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/
/// the ConeConstraintMod of type \p type on \p range, if one is to be issued
/** Built before the change, so that a std::bad_alloc leaves the
 * ConeConstraint as it was; nullptr if no Modification is to be issued. */

std::shared_ptr< Modification > make_mod( ConeConstraint * c ,
					  ModParam issueMod , int type ,
					  ConeConstraintMod::Range range )
{
 if( ! issue( c , issueMod , ConeConstraintMod::changes_of( type ) ) )
  return( nullptr );
 return( std::make_shared< ConeConstraintMod >(
		  c , type , range , Observer::par2concern( issueMod ) ) );
 }

/*--------------------------------------------------------------------------*/
/// true if the k entries of \p a are finite
/** False when an infinite entry of y has made some entry of the cut NaN or
 * infinite, in which case dual_cut() gives no cut. */

bool all_finite( const ConeValue * a , Index k )
{
 for( Index i = 0 ; i < k ; ++i )
  if( ! std::isfinite( a[ i ] ) )
   return( false );
 return( true );
 }

/*--------------------------------------------------------------------------*/
/// true if some of the k entries of \p y is NaN

bool has_nan( const ConeValue * y , Index k )
{
 for( Index i = 0 ; i < k ; ++i )
  if( std::isnan( y[ i ] ) )
   return( true );
 return( false );
 }

/*--------------------------------------------------------------------------*/
/// a, scaled by e^{-hi} if an entry over- or underflows, from its logarithms
/** Writes in \p a the vector whose first two entries are e^{la1} and
 * e^{la2} (both wanted positive by the dual cone) and whose other n entries
 * are - sigma_i e^{lw}, with sigma = \p w / || \p w || [see minus_unit()]
 * and lw a common logarithm scale of them. If no entry would over- or
 * underflow the vector is the one of the logarithms, otherwise it is
 * scaled so that its largest entry is 1; a positive entry that underflows
 * is raised to the smallest normal double. */

void finish_cut( ConeValue la1 , ConeValue la2 , const ConeValue * w ,
		 ConeValue lw , Index n , ConeValue * a )
{
 const ConeValue hi = std::max( { la1 , la2 , lw } );
 const ConeValue lo = std::min( la1 , la2 );
 const ConeValue s = ( ( hi > LogMax ) || ( lo < LogMin ) ) ? - hi : 0;
 a[ 0 ] = std::max( std::exp( la1 + s ) , DBL_MIN );
 a[ 1 ] = std::max( std::exp( la2 + s ) , DBL_MIN );
 minus_unit( w , n , std::exp( lw + s ) , a + 2 );
 }

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/
/*-------------------------- METHODS OF ConeConstraint ---------------------*/
/*--------------------------------------------------------------------------*/

ConeConstraint::ConeConstraint( Block * my_block , v_var_type && vars )
 : Constraint( my_block ) , f_k( 0 ) , f_viol( 0 ) , f_rel_viol( 0 )
{
 static const std::string where = "ConeConstraint::ConeConstraint";
 check_vars( vars , {} , where );

 v_term_type terms( vars.size() );
 for( Index i = 0 ; i < terms.size() ; ++i )
  terms[ i ] = { i , i , 1 };

 register_with( vars , this );
 v_var = std::move( vars );
 v_F = std::move( terms );
 f_k = v_var.size();
 }

/*--------------------------------------------------------------------------*/

ConeConstraint::ConeConstraint( Block * my_block , v_var_type && vars ,
				v_term_type && terms , Index k ,
				v_value_type && g )
 : Constraint( my_block ) , f_k( 0 ) , f_viol( 0 ) , f_rel_viol( 0 )
{
 static const std::string where = "ConeConstraint::ConeConstraint";
 check_vars( vars , {} , where );
 sort_terms( terms );
 check_terms( terms , k , vars.size() , where );
 if( ( ! g.empty() ) && ( g.size() != k ) )
  throw( std::invalid_argument( where + ": g has size " +
				std::to_string( g.size() ) + ", not " +
				std::to_string( k ) ) );

 register_with( vars , this );
 v_var = std::move( vars );
 v_F = std::move( terms );
 v_g = std::move( g );
 f_k = k;
 }

/*--------------------------------------------------------------------------*/

ConeConstraint::~ConeConstraint()
{
 for( auto var : v_var )
  var->remove_active( this );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::set_affine_map( v_var_type && vars ,
				     v_term_type && terms , Index k ,
				     v_value_type && g , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 static const std::string where = "ConeConstraint::set_affine_map";
 check_dimension( k , where );
 if( f_k && ( k != f_k ) )
  throw( std::invalid_argument( where + ": dimension " + std::to_string( k )
				+ " differs from the current one " +
				std::to_string( f_k ) ) );
 check_vars( vars , {} , where );
 sort_terms( terms );
 check_terms( terms , k , vars.size() , where );
 if( ( ! g.empty() ) && ( g.size() != k ) )
  throw( std::invalid_argument( where + ": g has size " +
				std::to_string( g.size() ) + ", not " +
				std::to_string( k ) ) );

 // the Modification first, as it allocates
 auto mod = make_mod( this , issueMod , ConeConstraintMod::eChgMap ,
		      INFRange );

 // a Variable both old and new is in the active stuff twice in between
 register_with( vars , this );
 for( auto var : v_var )
  var->remove_active( this );

 v_var = std::move( vars );
 v_F = std::move( terms );
 v_g = std::move( g );
 f_k = k;

 if( mod )
  send( this , issueMod , std::move( mod ) );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::set_rows( v_term_type && terms , Subset && rows ,
			       bool ordered , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 static const std::string where = "ConeConstraint::set_rows";
 if( ! ordered )
  std::sort( rows.begin() , rows.end() );
 for( auto r : rows )
  if( r >= f_k )
   throw( std::invalid_argument( where + ": row " + std::to_string( r ) +
				 " is not smaller than the dimension " +
				 std::to_string( f_k ) ) );

 sort_terms( terms );
 check_terms( terms , f_k , v_var.size() , where );
 for( const auto & t : terms )
  if( ! std::binary_search( rows.begin() , rows.end() , t.row ) )
   throw( std::invalid_argument( where + ": the row " +
				 std::to_string( t.row ) + " of a Term is "
				 "not among those changed" ) );

 // all that allocates first: the new F, then the Modification, which
 // takes the rows
 v_term_type F;
 F.reserve( v_F.size() + terms.size() );
 for( const auto & t : v_F )
  if( ! std::binary_search( rows.begin() , rows.end() , t.row ) )
   F.push_back( t );
 F.insert( F.end() , terms.begin() , terms.end() );
 sort_terms( F );

 std::shared_ptr< Modification > mod;
 if( issue( this , issueMod ,
	    ConeConstraintMod::changes_of( ConeConstraintMod::eChgRows ) ) )
  mod = std::make_shared< ConeConstraintMod >(
		     this , ConeConstraintMod::eChgRows , std::move( rows ) ,
		     Observer::par2concern( issueMod ) );

 v_F = std::move( F );

 if( mod )
  send( this , issueMod , std::move( mod ) );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::set_rows( v_term_type && terms , Range range ,
			       ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 static const std::string where = "ConeConstraint::set_rows";
 range.second = std::min( range.second , f_k );
 if( range.first > range.second )
  range.first = range.second;

 sort_terms( terms );
 check_terms( terms , f_k , v_var.size() , where );
 for( const auto & t : terms )
  if( ( t.row < range.first ) || ( t.row >= range.second ) )
   throw( std::invalid_argument( where + ": the row " +
				 std::to_string( t.row ) + " of a Term is "
				 "not among those changed" ) );

 // all that allocates first
 v_term_type F;
 F.reserve( v_F.size() + terms.size() );
 for( const auto & t : v_F )
  if( ( t.row < range.first ) || ( t.row >= range.second ) )
   F.push_back( t );
 F.insert( F.end() , terms.begin() , terms.end() );
 sort_terms( F );
 auto mod = make_mod( this , issueMod , ConeConstraintMod::eChgRows ,
		      range );

 v_F = std::move( F );

 if( mod )
  send( this , issueMod , std::move( mod ) );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::set_constant_term( v_value_type && values ,
					Subset && rows , bool ordered ,
					ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 static const std::string where = "ConeConstraint::set_constant_term";
 if( values.size() != rows.size() )
  throw( std::invalid_argument( where + ": " + std::to_string(
				 values.size() ) + " values for " +
				std::to_string( rows.size() ) + " rows" ) );
 for( auto r : rows )
  if( r >= f_k )
   throw( std::invalid_argument( where + ": row " + std::to_string( r ) +
				 " is not smaller than the dimension " +
				 std::to_string( f_k ) ) );

 // all that allocates first: g, if it is 0, then the Modification
 v_value_type g;
 if( v_g.empty() )
  g.assign( f_k , 0 );

 Subset sorted;
 std::shared_ptr< Modification > mod;
 if( issue( this , issueMod ,
	    ConeConstraintMod::changes_of( ConeConstraintMod::eChgConst ) ) ) {
  sorted = rows;
  if( ! ordered )
   std::sort( sorted.begin() , sorted.end() );
  mod = std::make_shared< ConeConstraintMod >(
		     this , ConeConstraintMod::eChgConst ,
		     std::move( sorted ) , Observer::par2concern( issueMod ) );
  }

 if( v_g.empty() )
  v_g.swap( g );
 for( Index i = 0 ; i < rows.size() ; ++i )
  v_g[ rows[ i ] ] = values[ i ];

 if( mod )
  send( this , issueMod , std::move( mod ) );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::set_constant_term( v_value_type && values ,
					Range range , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 static const std::string where = "ConeConstraint::set_constant_term";
 range.second = std::min( range.second , f_k );
 if( range.first > range.second )
  range.first = range.second;

 const bool zero = ( range.first == 0 ) && ( range.second == f_k ) &&
                   values.empty();  // all of g, to zero
 if( ( ! zero ) && ( values.size() != range.second - range.first ) )
  throw( std::invalid_argument( where + ": " + std::to_string(
				 values.size() ) + " values for " +
				std::to_string( range.second - range.first )
				+ " rows" ) );

 // all that allocates first: g, if it is 0, then the Modification
 v_value_type g;
 if( ( ! zero ) && v_g.empty() )
  g.assign( f_k , 0 );
 auto mod = make_mod( this , issueMod , ConeConstraintMod::eChgConst ,
		      range );

 if( zero )
  v_g.clear();
 else {
  if( v_g.empty() )
   v_g.swap( g );
  std::copy( values.begin() , values.end() , v_g.begin() + range.first );
  }

 if( mod )
  send( this , issueMod , std::move( mod ) );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::add_variables( v_var_type && vars , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( vars.empty() )
  return;

 check_vars( vars , v_var , "ConeConstraint::add_variables" );

 // all that allocates first, then the registration, which is undone if it
 // throws, then what cannot throw
 const Index first = v_var.size();
 std::shared_ptr< Modification > mod;
 if( issue( this , issueMod ,
	    ConeConstraintMod::changes_of( ConeConstraintMod::eAddVars ) ) )
  mod = std::make_shared< ConeConstraintModVarsAddd >(
		     this , Vec_p_Var( vars.begin() , vars.end() ) , first ,
		     Observer::par2concern( issueMod ) );
 v_var.reserve( first + vars.size() );

 register_with( vars , this );
 v_var.insert( v_var.end() , vars.begin() , vars.end() );

 if( mod )
  send( this , issueMod , std::move( mod ) );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::remove_variable( Index i , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( i >= v_var.size() )
  throw( std::invalid_argument( "ConeConstraint::remove_variable: index " +
				std::to_string( i ) + " is not smaller than "
				"the number of active Variable " +
				std::to_string( v_var.size() ) ) );

 remove_variables( Range( i , i + 1 ) , issueMod );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::remove_variables( Range range , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 range.second = std::min( range.second , Index( v_var.size() ) );
 if( range.second <= range.first )
  return;

 // the new F, Variable and Modification first, as they allocate
 const Index nr = range.second - range.first;
 v_term_type F;
 F.reserve( v_F.size() );
 for( auto t : v_F ) {
  if( ( t.var >= range.first ) && ( t.var < range.second ) )
   continue;
  if( t.var >= range.second )
   t.var -= nr;
  F.push_back( t );
  }

 v_var_type kept;
 kept.reserve( v_var.size() - nr );
 kept.insert( kept.end() , v_var.begin() , v_var.begin() + range.first );
 kept.insert( kept.end() , v_var.begin() + range.second , v_var.end() );

 std::shared_ptr< Modification > mod;
 if( issue( this , issueMod ,
	    ConeConstraintMod::changes_of( ConeConstraintMod::eRmvVars ) ) )
  mod = std::make_shared< ConeConstraintModVarsRngd >(
		     this , Vec_p_Var( v_var.begin() + range.first ,
				       v_var.begin() + range.second ) ,
		     range , Observer::par2concern( issueMod ) );

 // then the active stuff, last: unregistering does not allocate
 for( Index i = range.first ; i < range.second ; ++i )
  v_var[ i ]->remove_active( this );

 v_F = std::move( F );
 v_var = std::move( kept );

 if( mod )
  send( this , issueMod , std::move( mod ) );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::remove_variables( Subset && nms , bool ordered ,
				       ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( nms.empty() ) {  // all of them
  nms.resize( v_var.size() );
  std::iota( nms.begin() , nms.end() , 0 );
  }
 else {
  if( ! ordered )
   std::sort( nms.begin() , nms.end() );
  nms.erase( std::unique( nms.begin() , nms.end() ) , nms.end() );
  if( nms.back() >= v_var.size() )
   throw( std::invalid_argument( "ConeConstraint::remove_variables: index "
				 + std::to_string( nms.back() ) + " is not "
				 "smaller than the number of active Variable "
				 + std::to_string( v_var.size() ) ) );
  }
 if( nms.empty() )
  return;

 // the new F, Variable and Modification first, as they allocate: the new
 // index of each old Variable, Inf for a removed one
 std::vector< Index > map( v_var.size() );
 Vec_p_Var removed;
 removed.reserve( nms.size() );
 v_var_type kept;
 kept.reserve( v_var.size() - nms.size() );
 auto it = nms.begin();
 for( Index i = 0 ; i < v_var.size() ; ++i )
  if( ( it != nms.end() ) && ( *it == i ) ) {
   map[ i ] = Inf< Index >();
   removed.push_back( v_var[ i ] );
   ++it;
   }
  else {
   map[ i ] = kept.size();
   kept.push_back( v_var[ i ] );
   }

 v_term_type F;
 F.reserve( v_F.size() );
 for( auto t : v_F )
  if( map[ t.var ] < Inf< Index >() ) {
   t.var = map[ t.var ];
   F.push_back( t );
   }

 std::shared_ptr< Modification > mod;
 if( issue( this , issueMod ,
	    ConeConstraintMod::changes_of( ConeConstraintMod::eRmvVars ) ) )
  mod = std::make_shared< ConeConstraintModVarsSbst >(
		     this , Vec_p_Var( removed ) , Subset( nms ) ,
		     Observer::par2concern( issueMod ) );

 // then the active stuff, last: unregistering does not allocate
 for( auto var : removed )
  var->remove_active( this );

 v_F = std::move( F );
 v_var = std::move( kept );

 if( mod )
  send( this , issueMod , std::move( mod ) );
 }

/*--------------------------------------------------------------------------*/

ConeConstraint::Range ConeConstraint::get_row( Index i ) const
{
 if( i >= f_k )
  throw( std::invalid_argument( "ConeConstraint::get_row: row " +
				std::to_string( i ) + " is not smaller than "
				"the dimension " + std::to_string( f_k ) ) );

 const auto first = std::lower_bound( v_F.begin() , v_F.end() , i ,
				      []( const Term & t , Index r ) {
				       return( t.row < r ); } );
 auto last = first;
 while( ( last != v_F.end() ) && ( last->row == i ) )
  ++last;
 return( Range( first - v_F.begin() , last - v_F.begin() ) );
 }

/*--------------------------------------------------------------------------*/

void ConeConstraint::evaluate( ConeValue * y ) const
{
 if( v_g.empty() )
  std::fill( y , y + f_k , 0 );
 else
  std::copy( v_g.begin() , v_g.end() , y );
 for( const auto & t : v_F )
  y[ t.row ] += t.coeff * v_var[ t.var ]->get_value();
 }

/*--------------------------------------------------------------------------*/

int ConeConstraint::compute( bool changedvars )
{
 if( ! valid_dimension( f_k ) )
  return( kError );

 ConeValue stack[ StackSize ];
 auto y = scratch( stack , f_k );
 evaluate( y );
 f_viol = violation( y );
 f_rel_viol = relative_violation( f_viol , y , f_k );
 return( kOK );
 }

/*--------------------------------------------------------------------------*/

ConeValue ConeConstraint::relative_violation( ConeValue viol ,
					      const ConeValue * y , Index k )
{
 if( ! ( viol > 0 ) )
  return( 0 );
 ConeValue ny = 1;
 for( Index i = 0 ; i < k ; ++i )
  ny = std::max( ny , std::abs( y[ i ] ) );
 if( std::isinf( ny ) )
  return( Inf< ConeValue >() );
 return( viol / ny );
 }

/*--------------------------------------------------------------------------*/

bool ConeConstraint::separate( LinearFunction::v_coeff_pair & coeffs ,
			       FunctionValue & lhs , ConeValue eps ) const
{
 if( ! valid_dimension( f_k ) )
  return( false );

 return( separate( v_F , v_g , v_var , f_k ,
		   [ this ]( const ConeValue * y , ConeValue * a ) {
		    return( cut( y , a ) ); } ,
		   coeffs , lhs , eps ) );
 }

/*--------------------------------------------------------------------------*/

bool ConeConstraint::separate( const v_term_type & terms ,
			       const v_value_type & g ,
			       const v_var_type & vars , Index k ,
			       const std::function< bool( const ConeValue * ,
						 ConeValue * ) > & cut ,
			       LinearFunction::v_coeff_pair & coeffs ,
			       FunctionValue & lhs , ConeValue eps )
{
 if( ! k )
  return( false );

 // y, a and F^T a in one space, taken before any pointer into it
 ConeValue stack[ StackSize ];
 auto y = scratch( stack , 2 * std::size_t( k ) + vars.size() );
 auto a = y + k;
 auto fta = a + k;

 if( g.empty() )
  std::fill( y , y + k , 0 );
 else
  std::copy( g.begin() , g.end() , y );
 for( const auto & t : terms )
  y[ t.row ] += t.coeff * vars[ t.var ]->get_value();

 if( ! cut( y , a ) )
  return( false );

 ConeValue aty = 0;
 for( Index i = 0 ; i < k ; ++i )
  aty += a[ i ] * y[ i ];
 if( ! ( aty < - eps ) )
  return( false );

 std::fill( fta , fta + vars.size() , 0 );
 for( const auto & t : terms )
  fta[ t.var ] += t.coeff * a[ t.row ];

 coeffs.clear();
 for( Index j = 0 ; j < vars.size() ; ++j )
  if( fta[ j ] != 0 )
   coeffs.emplace_back( vars[ j ] , fta[ j ] );

 lhs = 0;
 if( ! g.empty() )
  for( Index i = 0 ; i < k ; ++i )
   lhs -= a[ i ] * g[ i ];

 return( true );
 }

/*--------------------------------------------------------------------------*/
/*---------------------- METHODS OF VectorConeConstraint -------------------*/
/*--------------------------------------------------------------------------*/

void VectorConeConstraint::set_dual( const ConeValue * dual )
{
 if( ! f_k )
  return;

 if( ! dual ) {
  std::fill( v_dual.begin() , v_dual.end() , 0 );
  return;
  }

 if( v_dual.size() != f_k )
  v_dual.resize( f_k );
 std::copy( dual , dual + f_k , v_dual.begin() );
 }

/*--------------------------------------------------------------------------*/

void VectorConeConstraint::set_dual( const v_value_type & dual )
{
 if( dual.empty() ) {
  set_dual( static_cast< const ConeValue * >( nullptr ) );
  return;
  }

 if( dual.size() != f_k )
  throw( std::invalid_argument( "VectorConeConstraint::set_dual: " +
				std::to_string( dual.size() ) + " values for "
				"dimension " + std::to_string( f_k ) ) );
 set_dual( dual.data() );
 }

/*--------------------------------------------------------------------------*/
/*------------------------ METHODS OF SOConeConstraint ---------------------*/
/*--------------------------------------------------------------------------*/

ConeValue SOConeConstraint::cone_viol( const ConeValue * y , Index k )
{
 if( has_nan( y , k ) )
  return( 0 );
 return( std::max( ConeValue( 0 ) , scaled_norm( y + 1 , k - 1 ) - y[ 0 ] ) );
 }

/*--------------------------------------------------------------------------*/

bool SOConeConstraint::dual_cut( const ConeValue * y , ConeValue * a ,
				 Index k )
{
 const ConeValue nw = scaled_norm( y + 1 , k - 1 );
 if( ! ( nw > y[ 0 ] ) )
  return( false );

 a[ 0 ] = 1;
 if( nw == 0 )  // t < 0: the cut t >= 0
  std::fill( a + 1 , a + k , 0 );
 else  // - w / || w ||, right also where || w || overflows
  minus_unit( y + 1 , k - 1 , 1 , a + 1 );
 return( all_finite( a , k ) );
 }

/*--------------------------------------------------------------------------*/

QuadFunction * SOConeConstraint::quadratic_form( v_var_type && vars ,
						 v_value_type && scale ,
						 v_value_type && g_w ,
						 FunctionValue * rhs )
{
 static const std::string where = "SOConeConstraint::quadratic_form";
 check_vars( vars , {} , where );
 if( vars.empty() )
  throw( std::invalid_argument( where + ": no Variable" ) );
 if( scale.empty() )
  scale.assign( vars.size() , 1 );
 if( scale.size() != vars.size() )
  throw( std::invalid_argument( where + ": " +
				std::to_string( scale.size() ) + " scales for "
				+ std::to_string( vars.size() ) +
				" Variable" ) );
 if( std::find( scale.begin() , scale.end() , 0 ) != scale.end() )
  throw( std::invalid_argument( where + ": a scale is zero" ) );

 DQuadFunction::v_coeff_triple terms;
 terms.reserve( vars.size() );
 terms.emplace_back( vars[ 0 ] , 0 , - scale[ 0 ] * scale[ 0 ] );
 for( Index i = 1 ; i < vars.size() ; ++i )
  terms.emplace_back( vars[ i ] , 0 , scale[ i ] * scale[ i ] );

 if( rhs ) {
  FunctionValue sq = 0;
  for( auto gi : g_w )
   sq += gi * gi;
  *rhs = - sq;
  }

 return( new QuadFunction( std::move( terms ) ) );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- METHODS OF RotatedSOConeConstraint ------------------*/
/*--------------------------------------------------------------------------*/

ConeValue RotatedSOConeConstraint::cone_viol( const ConeValue * y ,
					      Index k )
{
 if( has_nan( y , k ) )
  return( 0 );

 // the second-order cone of ( u + v , u - v , sqrt( 2 ) w ), everything
 // divided by the largest absolute entry m of y, so that neither the norm
 // nor u + v overflows when they are both near the largest double
 ConeValue m = 0;
 for( Index i = 0 ; i < k ; ++i )
  m = std::max( m , std::abs( y[ i ] ) );
 if( m == 0 )
  return( 0 );
 if( std::isinf( m ) ) {  // the norm is infinite
  // a negative u or v first: u + v may be infinite as well, and the
  // difference below NaN
  if( ( y[ 0 ] < 0 ) || ( y[ 1 ] < 0 ) )
   return( std::max( - y[ 0 ] , - y[ 1 ] ) );
  return( std::max( ConeValue( 0 ) , m - ( y[ 0 ] + y[ 1 ] ) ) );
  }

 const ConeValue u = y[ 0 ] / m;
 const ConeValue v = y[ 1 ] / m;
 ConeValue s = ( u - v ) * ( u - v );
 for( Index i = 2 ; i < k ; ++i ) {
  const ConeValue r = Sqrt2 * ( y[ i ] / m );
  s += r * r;
  }
 return( m * std::max( ConeValue( 0 ) , std::sqrt( s ) - ( u + v ) ) );
 }

/*--------------------------------------------------------------------------*/

bool RotatedSOConeConstraint::dual_cut( const ConeValue * y , ConeValue * a ,
					Index k )
{
 if( ! ( cone_viol( y , k ) > 0 ) )
  return( false );

 const ConeValue v = y[ 1 ];
 const Index n = k - 2;
 const ConeValue * w = y + 2;

 if( v < 0 ) {  // the cut v >= 0
  std::fill( a , a + k , 0 );
  a[ 1 ] = 1;
  return( true );
  }

 // u < 0 with an infinite entry: the cut u >= 0, the others giving no
 // finite violated cut there
 if( ( y[ 0 ] < 0 ) && std::any_of( y , y + k , []( ConeValue yi ) {
				       return( std::isinf( yi ) ); } ) ) {
  std::fill( a , a + k , 0 );
  a[ 0 ] = 1;
  return( true );
  }

 if( v == 0 ) {  // the cut of ( u + v , u - v , sqrt( 2 ) w ), mapped back
  ConeValue stack[ StackSize ];
  std::vector< ConeValue > heap;
  ConeValue * yp = stack;
  if( 2 * std::size_t( k ) > StackSize ) {
   heap.resize( 2 * std::size_t( k ) );
   yp = heap.data();
   }
  ConeValue * ap = yp + k;
  // y divided by its largest absolute entry m, the cut being the same for
  // any positive multiple of y, so that sqrt( 2 ) w does not overflow
  ConeValue m = 0;
  for( Index i = 0 ; i < k ; ++i )
   m = std::max( m , std::abs( y[ i ] ) );
  if( std::isinf( m ) )
   m = 1;  // an infinite entry: no cut, as all_finite() will say
  yp[ 0 ] = ( y[ 0 ] + y[ 1 ] ) / m;
  yp[ 1 ] = ( y[ 0 ] - y[ 1 ] ) / m;
  for( Index i = 0 ; i < n ; ++i )
   yp[ 2 + i ] = Sqrt2 * ( w[ i ] / m );
  if( ! SOConeConstraint::dual_cut( yp , ap , k ) )
   return( false );
  a[ 0 ] = ap[ 0 ] + ap[ 1 ];
  a[ 1 ] = ap[ 0 ] - ap[ 1 ];
  for( Index i = 0 ; i < n ; ++i )
   a[ 2 + i ] = Sqrt2 * ap[ 2 + i ];
  return( true );
  }

 // v > 0: a = ( 1 , || w ||^2 / ( 2 v^2 ) , - w / v ), in logarithms
 const ConeValue nw = scaled_norm( w , n );
 if( nw == 0 ) {  // u < 0: the cut u >= 0
  std::fill( a , a + k , 0 );
  a[ 0 ] = 1;
  return( true );
  }

 // the logarithm of || w || from scaled entries, as || w || may overflow
 const ConeValue lr = log_norm( w , n ) - std::log( v );
 const ConeValue la2 = 2 * lr - std::log( 2.0 );
 if( ( std::max( la2 , lr ) <= LogMax ) && ( la2 >= LogMin ) ) {
  // || w || / v, through its logarithm where || w || alone overflows
  const ConeValue r = std::isinf( nw ) ? std::exp( lr ) : nw / v;
  a[ 0 ] = 1;
  a[ 1 ] = r * r / 2;
  for( Index i = 0 ; i < n ; ++i )
   a[ 2 + i ] = - w[ i ] / v;
  return( true );
  }

 finish_cut( 0 , la2 , w , lr , n , a );
 return( all_finite( a , k ) );
 }

/*--------------------------------------------------------------------------*/

QuadFunction * RotatedSOConeConstraint::quadratic_form( v_var_type && vars ,
							v_value_type && scale ,
							v_value_type && g_w ,
							FunctionValue * rhs )
{
 static const std::string where = "RotatedSOConeConstraint::quadratic_form";
 check_vars( vars , {} , where );
 if( vars.size() < 2 )
  throw( std::invalid_argument( where + ": fewer than 2 Variable" ) );
 if( scale.empty() )
  scale.assign( vars.size() , 1 );
 if( scale.size() != vars.size() )
  throw( std::invalid_argument( where + ": " +
				std::to_string( scale.size() ) + " scales for "
				+ std::to_string( vars.size() ) +
				" Variable" ) );
 if( std::find( scale.begin() , scale.end() , 0 ) != scale.end() )
  throw( std::invalid_argument( where + ": a scale is zero" ) );

 DQuadFunction::v_coeff_triple terms;
 terms.reserve( vars.size() );
 terms.emplace_back( vars[ 0 ] , 0 , 0 );
 terms.emplace_back( vars[ 1 ] , 0 , 0 );
 for( Index i = 2 ; i < vars.size() ; ++i )
  terms.emplace_back( vars[ i ] , 0 , scale[ i ] * scale[ i ] );

 QuadFunction::v_off_diag_term nd;
 nd.emplace_back( 1 , 0 , - 2 * scale[ 0 ] * scale[ 1 ] );

 if( rhs ) {
  FunctionValue sq = 0;
  for( auto gi : g_w )
   sq += gi * gi;
  *rhs = - sq;
  }

 return( new QuadFunction( std::move( terms ) , std::move( nd ) ) );
 }

/*--------------------------------------------------------------------------*/
/*------------------- METHODS OF ExponentialConeConstraint -----------------*/
/*--------------------------------------------------------------------------*/

ConeValue ExponentialConeConstraint::cone_viol( const ConeValue * y ,
						Index k )
{
 const ConeValue t = y[ 0 ];
 const ConeValue s = y[ 1 ];
 const ConeValue r = y[ 2 ];

 if( has_nan( y , 3 ) )  // the tests below would take it as a violation
  return( 0 );

 if( s <= 0 ) {  // the closure
  ConeValue v = std::max( ConeValue( 0 ) , - s ) +
                std::max( ConeValue( 0 ) , - t );
  if( s == 0 )
   v += std::max( ConeValue( 0 ) , r );
  return( v );
  }

 const ConeValue lambda = std::log( s ) + r / s;
 if( lambda <= LogMax )
  return( std::max( ConeValue( 0 ) , std::exp( lambda ) - t ) );
 if( t > 0 )
  return( std::max( ConeValue( 0 ) ,
		    r - s * ( std::log( t ) - std::log( s ) ) ) );
 return( std::exp( LogMax ) - t );
 }

/*--------------------------------------------------------------------------*/

bool ExponentialConeConstraint::dual_cut( const ConeValue * y ,
					  ConeValue * a , Index k )
{
 if( ! ( cone_viol( y ) > 0 ) )
  return( false );

 const ConeValue t = y[ 0 ];
 const ConeValue s = y[ 1 ];
 const ConeValue r = y[ 2 ];

 if( s < 0 ) {  // the cut s >= 0
  a[ 0 ] = 0; a[ 1 ] = 1; a[ 2 ] = 0;
  return( true );
  }

 // s = 0, or r / s overflowing to + infinity: the cut of the closure;
 // r / s overflowing to - infinity is the cut t >= 0 below, as e^rho = 0
 const ConeValue rho = ( s > 0 ) ? r / s : 0;
 if( std::isnan( rho ) )
  return( false );
 if( ( s == 0 ) || ( rho == Inf< ConeValue >() ) ) {
  if( t < 0 ) {  // the cut t >= 0
   a[ 0 ] = 1; a[ 1 ] = 0; a[ 2 ] = 0;
   return( true );
   }
  // t >= 0 and r > 0: the cut r <= beta s + e^{-beta-1} t
  const ConeValue beta = ( t > 0 ) ?
                         std::max( ConeValue( 0 ) ,
				   std::log( t ) - std::log( r ) ) : 0;
  a[ 0 ] = std::max( beta > 0 ? r / ( std::numbers::e * t )
		              : std::exp( - 1.0 ) , DBL_MIN );
  a[ 1 ] = beta;
  a[ 2 ] = -1;
  return( all_finite( a , 3 ) );  // beta is infinite for t = + infinity
  }

 if( rho > 0 ) {
  a[ 0 ] = std::max( std::exp( - rho ) , DBL_MIN );
  a[ 1 ] = rho - 1;
  a[ 2 ] = -1;
  return( true );
  }

 const ConeValue e = std::exp( rho );
 if( e < DBL_MIN ) {  // the cut t >= 0
  a[ 0 ] = 1; a[ 1 ] = 0; a[ 2 ] = 0;
  return( true );
  }
 a[ 0 ] = 1;
 a[ 1 ] = ( rho - 1 ) * e;
 a[ 2 ] = - e;
 return( true );
 }

/*--------------------------------------------------------------------------*/
/*---------------------- METHODS OF PowerConeConstraint --------------------*/
/*--------------------------------------------------------------------------*/

void PowerConeConstraint::set_alpha( ConeValue alpha , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 check_alpha( alpha , "PowerConeConstraint::set_alpha" );
 if( alpha == f_alpha )
  return;

 // the Modification first, as it allocates
 auto mod = make_mod( this , issueMod , ConeConstraintMod::eChgPar ,
		      INFRange );
 f_alpha = alpha;

 if( mod )
  send( this , issueMod , std::move( mod ) );
 }

/*--------------------------------------------------------------------------*/

ConeValue PowerConeConstraint::cone_viol( const ConeValue * y , Index k ,
					  ConeValue alpha )
{
 if( has_nan( y , k ) )
  return( 0 );

 const ConeValue x1 = y[ 0 ];
 const ConeValue x2 = y[ 1 ];
 const ConeValue nw = scaled_norm( y + 2 , k - 2 );

 if( ( x1 < 0 ) || ( x2 < 0 ) )  // the power is taken as 0
  return( std::max( { - x1 , - x2 , nw } ) );

 const ConeValue g = std::exp( alpha * std::log( x1 ) +
			       ( 1 - alpha ) * std::log( x2 ) );
 return( std::max( ConeValue( 0 ) , nw - g ) );
 }

/*--------------------------------------------------------------------------*/

bool PowerConeConstraint::dual_cut( const ConeValue * y , ConeValue * a ,
				    Index k , ConeValue alpha )
{
 if( ! ( cone_viol( y , k , alpha ) > 0 ) )
  return( false );

 const ConeValue x1 = y[ 0 ];
 const ConeValue x2 = y[ 1 ];
 const Index n = k - 2;
 const ConeValue * w = y + 2;

 if( x1 < 0 ) {  // the cut x1 >= 0
  std::fill( a , a + k , 0 );
  a[ 0 ] = 1;
  return( true );
  }
 if( x2 < 0 ) {  // the cut x2 >= 0
  std::fill( a , a + k , 0 );
  a[ 1 ] = 1;
  return( true );
  }

 // x1 , x2 >= 0 and the point violates, hence w != 0; log || w || is
 // taken from scaled entries, as || w || may overflow
 const ConeValue lnw = log_norm( w , n );
 const ConeValue la = std::log( alpha );
 const ConeValue l1a = std::log( 1 - alpha );

 if( ( x1 > 0 ) && ( x2 > 0 ) ) {
  // a_1 = alpha ( x2 / x1 )^{1 - alpha}, a_2 = ( 1 - alpha ) ( x1 / x2 )^alpha
  const ConeValue ld = std::log( x2 ) - std::log( x1 );
  finish_cut( la + ( 1 - alpha ) * ld , l1a - alpha * ld , w , 0 , n ,
	      a );
  return( all_finite( a , k ) );
  }

 if( x1 == 0 ) {
  // tau = || w || / ( 2 ( 1 - alpha ) x2 ), 1 if x2 = 0
  const ConeValue ltau = ( x2 > 0 ) ?
   lnw - std::log( 2.0 ) - l1a - std::log( x2 ) : 0;
  finish_cut( la - ( ( 1 - alpha ) / alpha ) * ltau , l1a + ltau , w , 0 ,
	      n , a );
  return( all_finite( a , k ) );
  }

 // x2 == 0 < x1: tau = || w || / ( 2 alpha x1 )
 const ConeValue ltau = lnw - std::log( 2.0 ) - la -
                        std::log( x1 );
 finish_cut( la + ltau , l1a - ( alpha / ( 1 - alpha ) ) * ltau , w , 0 ,
	     n , a );
 return( all_finite( a , k ) );
 }

/*--------------------------------------------------------------------------*/
/*---------------------- End File ConeConstraint.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
