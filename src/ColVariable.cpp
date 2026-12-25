/*--------------------------------------------------------------------------*/
/*------------------------- File ColVariable.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the ColVariable class and of reduced_cost().
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Antonio Frangioni
 */
/*--------------------------------------------------------------------------*/
/*---------------------------- IMPLEMENTATION ------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "Block.h"
#include "ColVariable.h"
#include "ConeConstraint.h"
#include "DQuadFunction.h"
#include "FRealObjective.h"
#include "FRowConstraint.h"
#include "LinearFunction.h"
#include "OneVarConstraint.h"
#include "QuadFunction.h"

#include <stdexcept>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*--------------------------------- METHODS --------------------------------*/
/*--------------------------------------------------------------------------*/

void ColVariable::set_type( var_type type , c_ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( type == get_type() )  // actually doing nothing
  return;                  // cowardly (and silently) return

 auto old_state = f_state;
 f_state &= var_type( 1 );  // clear all bits except the LSB
 f_state |= type * 2;       // set the type, leaving the LSB unchanged

 if( ( ! get_Block() ) ||
     ( ! get_Block()->issue_mod( issueMod ,
				  state_changes( old_state , f_state ) ) ) )
  return;

 get_Block()->add_Modification( std::make_shared< VariableMod >(
                             this , old_state , f_state ,
                             Observer::par2concern( issueMod ) ) ,
                            Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

void ColVariable::is_integer( bool yn , c_ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( yn == is_integer() )  // actually doing nothing
  return;                  // cowardly (and silently) return

 auto old_state = f_state;
 if( yn )
  f_state |= var_type( 2 );
 else
  f_state &= ~var_type( 2 );

 if( ( ! get_Block() ) ||
     ( ! get_Block()->issue_mod( issueMod ,
				  state_changes( old_state , f_state ) ) ) )
  return;

 get_Block()->add_Modification( std::make_shared< VariableMod >(
                             this , old_state , f_state ,
                             Observer::par2concern( issueMod ) ) ,
                            Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

void ColVariable::is_positive( bool yn, c_ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( yn == is_positive() )  // actually doing nothing
  return;                   // cowardly (and silently) return

 auto old_state = f_state;
 if( yn )
  f_state |= var_type( 4 );
 else
  f_state &= ~var_type( 4 );

 if( ( ! get_Block() ) ||
     ( ! get_Block()->issue_mod( issueMod ,
				  state_changes( old_state , f_state ) ) ) )
  return;

 get_Block()->add_Modification( std::make_shared< VariableMod >(
                             this , old_state , f_state ,
                             Observer::par2concern( issueMod ) ) ,
                            Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

void ColVariable::is_negative( bool yn , c_ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( yn == is_negative() )  // actually doing nothing
  return;                   // cowardly (and silently) return

 auto old_state = f_state;
 if( yn )
  f_state |= var_type( 8 );
 else
  f_state &= ~var_type( 8 );

 if( ( ! get_Block() ) ||
     ( ! get_Block()->issue_mod( issueMod ,
				  state_changes( old_state , f_state ) ) ) )
  return;

 get_Block()->add_Modification( std::make_shared< VariableMod >(
                             this , old_state , f_state ,
                             Observer::par2concern( issueMod ) ) ,
                            Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

void ColVariable::is_unitary( bool yn , c_ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( yn == is_unitary() )  // actually doing nothing
  return;                  // cowardly (and silently) return

 auto old_state = f_state;
 if( yn )
  f_state |= var_type( 16 );
 else
  f_state &= ~var_type( 16 );

 if( ( ! get_Block() ) ||
     ( ! get_Block()->issue_mod( issueMod ,
				  state_changes( old_state , f_state ) ) ) )
  return;

 get_Block()->add_Modification( std::make_shared< VariableMod >(
                             this , old_state , f_state ,
                             Observer::par2concern( issueMod ) ) ,
                            Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

ColVariable::VarValue ColVariable::get_lb( void ) const {
 return( is_positive() ? VarValue( 0 ) :
         ( is_unitary() ? VarValue( -1 ) : -Inf< VarValue >() ) );
 }

/*--------------------------------------------------------------------------*/

ColVariable::VarValue ColVariable::get_ub( void ) const {
 return( is_negative() ? VarValue( 0 ) :
         ( is_unitary() ? VarValue( 1 ) : Inf< VarValue >() ) );
 }

/*--------------------------------------------------------------------------*/

ColVariable::Index ColVariable::is_active(
                                 const ThinVarDepInterface * stuff ) const {
 auto idx = std::lower_bound( v_active.begin(), v_active.end(), stuff );

 // lower_bound() gives where stuff would be: it is there only if it is found
 if( ( idx != v_active.end() ) && ( *idx == stuff ) )
  return( std::distance( v_active.begin() , idx ) );
 else
  return( Inf< Index >() );
 }

/*--------------------------------------------------------------------------*/
/*------------------------------- FUNCTIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

// the derivative of f with respect to x at the current value of x, summed
// over all the positions of x in f
double derivative( const Function * f , const ColVariable & x )
{
 double d = 0;

 if( auto lf = memo_cast< const LinearFunction * >( f ) ) {
  for( const auto & el : lf->get_v_var() )
   if( el.first == & x )
    d += el.second;
  return( d );
  }

 // a QuadFunction is a DQuadFunction whose off-diagonal terms are not
 // counted by the derivative of the diagonal part
 if( memo_cast< const QuadFunction * >( f ) )
  throw( std::logic_error( "reduced_cost: a Function is a QuadFunction" ) );

 if( auto qf = memo_cast< const DQuadFunction * >( f ) ) {
  for( const auto & el : qf->get_v_var() )
   if( std::get< 0 >( el ) == & x )
    d += 2 * std::get< 2 >( el ) * x.get_value() + std::get< 1 >( el );
  return( d );
  }

 throw( std::logic_error( "reduced_cost: a Function is neither a "
			  "LinearFunction nor a DQuadFunction" ) );
 }

/*--------------------------------------------------------------------------*/

// the derivative of the Function of obj with respect to x
double derivative( const Objective * obj , const ColVariable & x )
{
 auto fo = memo_cast< const FRealObjective * >( obj );
 if( ! fo )
  throw( std::logic_error(
		 "reduced_cost: an Objective is not an FRealObjective" ) );

 return( derivative( fo->get_function() , x ) );
 }

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/

double SMSpp_di_unipi_it::reduced_cost( const ColVariable & x ,
					const Objective * obj , bool bounds ,
					const Block * block )
{
 // whether b is block or one of its descendants, always true without block
 const auto seen = [ block ]( const Block * b ) {
  if( ! block )
   return( true );
  for( ; b ; b = b->get_f_Block() )
   if( b == block )
    return( true );
  return( false );
  };

 // the root of the tree of b
 const auto root = []( const Block * b ) {
  while( b->get_f_Block() )
   b = b->get_f_Block();
  return( b );
  };

 double d = obj ? derivative( obj , x ) : 0;
 int sense = 0;  // the sense of the Objective counted so far, 0 if none

 // the active stuff is sorted, hence the same one is counted once by
 // skipping it when it equals the previous one
 const auto & act = x.active_stuff();
 for( auto it = act.begin() ; it != act.end() ; ++it ) {
  if( ( it != act.begin() ) && ( *it == *( it - 1 ) ) )
   continue;

  if( auto oi = memo_cast< Objective * >( *it ) ) {
   if( obj || ( ! seen( oi->get_Block() ) ) )
    continue;
   if( sense && ( oi->get_sense() != sense ) )
    throw( std::logic_error(
		 "reduced_cost: Objective with different senses" ) );
   sense = oi->get_sense();

   double w = 1;
   if( auto ob = oi->get_Block() )
    w = ob->get_objective_weight( block ? block : root( ob ) );
   d += w * derivative( oi , x );
   continue;
   }

  auto ci = memo_cast< Constraint * >( *it );
  if( ! ci )
   throw( std::logic_error( "reduced_cost: an active stuff is neither a "
			    "Constraint nor an Objective" ) );
  if( ci->is_relaxed() || ( ! seen( ci->get_Block() ) ) )
   continue;

  // how the dual of a cone enters the reduced cost is an open point
  if( auto ki = memo_cast< ConeConstraint * >( ci ) )
   throw( std::logic_error( "reduced_cost: the Variable is active in a "
			    "ConeConstraint (a " + ki->cone_name() + "), "
			    "whose dual is not taken" ) );

  auto ri = memo_cast< RowConstraint * >( ci );
  if( ! ri )
   throw( std::logic_error(
		     "reduced_cost: a Constraint is not a RowConstraint" ) );
  const double pi = ri->get_dual();
  if( pi == 0 )
   continue;

  if( memo_cast< OneVarConstraint * >( ri ) ) {
   if( bounds )
    d += pi;  // the coefficient of x in its bound is 1
   continue;
   }

  auto fi = memo_cast< FRowConstraint * >( ri );
  if( ! fi )
   throw( std::logic_error( "reduced_cost: a RowConstraint is neither an "
			    "FRowConstraint nor a OneVarConstraint" ) );

  double s = 1;
  if( x.get_Block() && fi->get_Block() )
   s = x.get_Block()->get_constraints_weight( fi->get_Block() );
  d += s * pi * derivative( fi->get_function() , x );
  }

 return( d );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- End File ColVariable.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
