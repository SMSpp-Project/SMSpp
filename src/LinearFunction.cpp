/*--------------------------------------------------------------------------*/
/*----------------------- File LinearFunction.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the LinearFunction class.
 *
 * \author Rafael Durbano Lobato \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Rafael Durbano Lobato, Antonio Frangioni
 */
/*--------------------------------------------------------------------------*/
/*---------------------------- IMPLEMENTATION ------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <cmath>

#include "SMSTypedefs.h"
#include "LinearFunction.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*--------- METHODS DESCRIBING THE BEHAVIOR OF THE LinearFunction ----------*/
/*--------------------------------------------------------------------------*/

int LinearFunction::compute( bool changedvars )
{
 if( changedvars || f_dirty ) {
  f_value = f_constant_term;  // value of the function
  for( const auto & el : v_pairs )
   f_value += el.first->get_value() * el.second;
  f_dirty = false;
  }

 return( kOK );
 }

/*--------------------------------------------------------------------------*/

Function::FunctionValue LinearFunction::get_Lipschitz_constant( void )
{
 FunctionValue L = 0;
 for( const auto & el : v_pairs )
  L += el.second * el.second;

 return( sqrt( double( L ) ) );
 }

/*--------------------------------------------------------------------------*/

void LinearFunction::get_hessian_approximation( SparseHessian & hessian )
 const {
 hessian.setZero();
 }

/*--------------------------------------------------------------------------*/

void LinearFunction::get_hessian_approximation( DenseHessian & hessian ) const{
 const Eigen::Index num_active_var = get_num_active_var();
 hessian.setZero( num_active_var , num_active_var );
 }

/*--------------------------------------------------------------------------*/

void LinearFunction::get_linearization_coefficients( FunctionValue * g ,
                                                     Range range ,
                                                     Index name )
{
 range.second = std::min( range.second , get_num_active_var() );
 if( range.second <= range.first )
  return;

 for( Index i = range.first ; i < range.second ; i++ )
  *( g++ ) = v_pairs[ i ].second;

 }  // end( :get_linearization_coefficients( FunctionValue * , Range ) )

/*--------------------------------------------------------------------------*/

void LinearFunction::get_linearization_coefficients( SparseVector & g ,
                                                     Range range ,
                                                     Index name )
{
 c_Index num_active_var = get_num_active_var();
 range.second = std::min( range.second , num_active_var );
 if( range.second <= range.first )
  return;

 if( g.nonZeros() == 0 ) {  // g contains no non-zero element
  if( g.size() < num_active_var )
   g.resize( num_active_var );

  g.reserve( range.second - range.first );

  for( Index i = range.first ; i < range.second ; ++i )
   if( v_pairs[ i ].second )
    g.insert( i ) = v_pairs[ i ].second;
  }
 else {                  // g contains some non-zero elements
  if( g.size() != num_active_var )
   throw( std::invalid_argument( "LinearFunction::get_linearization_"
                                 "coefficients: wrong size of nonempty "
                                 "SparseVector g: g has size " +
                                 std::to_string( g.size() ) +
				 " but there are " +
                                 std::to_string( num_active_var ) +
                                 " active Variables" ) );

  for( Index i = range.first ; i < range.second ; ++i )
   g.coeffRef( i ) = v_pairs[ i ].second;

  g.prune( 0 , 0 );
  }
 } // end( get_linearization_coefficients( SparseVector & , Range ) )

/*--------------------------------------------------------------------------*/

void LinearFunction::get_linearization_coefficients( FunctionValue * g ,
                                                     c_Subset & subset ,
                                                     bool ordered ,
                                                     Index name )
{
 c_Index num_active_var = get_num_active_var();
 for( const auto & i : subset ) {
  if( i >= num_active_var )
   throw( std::invalid_argument( "LinearFunction::get_linearization_"
                                 "coefficients: wrong index in subset: " +
                                 std::to_string( i ) ) );
  *( g++ ) = v_pairs[ i ].second;
  }
 }  // end( get_linearization_coefficients( FunctionValue * , Subset )

/*--------------------------------------------------------------------------*/

void LinearFunction::get_linearization_coefficients( SparseVector & g ,
                                                     c_Subset & subset ,
                                                     const bool ordered ,
                                                     Index name )
{
 c_Index num_active_var = get_num_active_var();

 if( g.nonZeros() == 0 ) {  // g contains no non-zero element
  if( g.size() < num_active_var )
   g.resize( num_active_var );

  g.reserve( subset.size() );

  for( const auto & i : subset ) {
   if( i >= num_active_var )
    throw( std::invalid_argument( "LinearFunction::get_linearization_"
                                  "coefficients: wrong index in subset: " +
                                  std::to_string( i ) ) );
   if( v_pairs[ i ].second )
    g.insert( i ) = v_pairs[ i ].second;
   }
  }
 else {                  // g contains some non-zero elements
  if( g.size() != num_active_var )
   throw( std::invalid_argument( "LinearFunction::get_linearization_"
                                 "coefficients: wrong size of nonempty "
                                 "SparseVector g: g has size " +
                                 std::to_string( g.size() ) +
				 " but there are " +
                                 std::to_string( num_active_var ) +
                                 " active Variables" ) );

  for( const auto & i : subset ) {
   if( i >= num_active_var )
    throw( std::invalid_argument( "LinearFunction::get_linearization_"
                                  "coefficients: wrong index in subset: " +
                                  std::to_string( i ) ) );
   g.coeffRef( i ) = v_pairs[ i ].second;
   }

  g.prune( 0 , 0 );
  }
 }  // end( get_linearization_coefficients( SparseVector & , Subset ) )

/*--------------------------------------------------------------------------*/
/*----- METHODS FOR HANDLING "ACTIVE" Variable IN THE LinearFunction -------*/
/*--------------------------------------------------------------------------*/

void LinearFunction::map_active( c_Vec_p_Var & vars , Subset & map ,
                                 const bool ordered ) const
{
 if( vars.empty() )
  return;

 if( map.size() < vars.size() )
  map.resize( vars.size() );

 if( ordered ) {
  // each of vars has to be found among the "active" ones, which may be more
  std::vector< bool > found( vars.size() , false );
  Index nfound = 0;
  for( Index i = 0 ; i < v_pairs.size() ; ++i ) {
   auto itvi = std::lower_bound( vars.begin() , vars.end() ,
                                 v_pairs[ i ].first );
   if( ( itvi != vars.end() ) && ( *itvi == v_pairs[ i ].first ) ) {
    const auto k = std::distance( vars.begin() , itvi );
    map[ k ] = i;
    if( ! found[ k ] ) {
     found[ k ] = true;
     ++nfound;
     }
    }
   }
  if( nfound < vars.size() )
   throw( std::invalid_argument( "LinearFunction::map_active: "
                                 "some Variable is not active" ) );
  }
 else {
  auto it = map.begin();
  for( auto var : vars ) {
   Index i = LinearFunction::is_active( var );
   if( i >= v_pairs.size() )
    throw( std::invalid_argument( "LinearFunction::map_active: "
                                  "some Variable is not active" ) );
   *( it++ ) = i;
   }
  }
 }  // end( LinearFunction::map_active )

/*--------------------------------------------------------------------------*/
/*-------------- METHODS FOR MODIFYING THE LinearFunction ------------------*/
/*--------------------------------------------------------------------------*/

void LinearFunction::add_variables( v_coeff_pair && vars ,
				    ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( vars.empty() )  // actually nothing to add
  return;            // cowardly (and silently) return

 auto added = & vars;
 Index k = v_pairs.size();
 if( k )  // adding to a nonempty set
  v_pairs.insert( v_pairs.end() , vars.begin() , vars.end() );
 else {   // adding to nothing
  v_pairs = std::move( vars );
  added = &v_pairs;
  }

 // if noone is there or not listening
 if( ( ! f_Observer ) || ( ! f_Observer->issue_mod( issueMod , eModFVars ) ) )
  return;  // all done

 Vec_p_Var vptr( added->size() );
 v_coeff vcoef( added->size() );
 for( Index i = 0 ; i < added->size() ; ++i ) {
  vptr[ i ] = ( *added )[ i ].first;
  vcoef[ i ] = ( *added )[ i ].second;
  }

 // a linear function is additive ==> strongly quasi-additive
 f_Observer->add_Modification( std::make_shared< LinearFunctionModVarsAddd >(
			        this , std::move( vcoef ) ,
				std::move( vptr ) , k , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LinearFunction::add_variables )

/*--------------------------------------------------------------------------*/

void LinearFunction::add_variable( ColVariable * var , Coefficient coeff ,
                                   ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( var == nullptr )  // actually nothing to add
  return;              // cowardly (and silently) return

 v_pairs.push_back( std::make_pair( var , coeff ) );

 // if noone is there or not listening
 if( ( ! f_Observer ) || ( ! f_Observer->issue_mod( issueMod , eModFVars ) ) )
  return;  // all done

 // a linear function is additive ==> strongly quasi-additive
 f_Observer->add_Modification( std::make_shared< LinearFunctionModVarsAddd >(
				this , v_coeff( { coeff } ) ,
				Vec_p_Var( { var } ) , v_pairs.size() - 1 ,
				0 , Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LinearFunction::add_variable )

/*--------------------------------------------------------------------------*/

void LinearFunction::modify_coefficient( Index i , Coefficient coeff ,
                                         ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( i >= v_pairs.size() )
  throw( std::invalid_argument( "LinearFunction::modify_coefficient: invalid"
                                " index: " + std::to_string( i ) ) );

 if( v_pairs[ i ].second == coeff )  // actually nothing to modify
  return;                            // cowardly (and silently) return

 auto diff = coeff - v_pairs[ i ].second;
 v_pairs[ i ].second = coeff;

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , eModFValues ) ) )
  return; // no one is there: all done

 f_Observer->add_Modification( std::make_shared< C05FunctionModLinRngd >(
                                this , Vec_FunctionValue( { diff } ) ,
                                Vec_p_Var( { v_pairs[ i ].first } ) ,
                                Range( i , i + 1 ) , FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LinearFunction::modify_coefficient )

/*--------------------------------------------------------------------------*/

void LinearFunction::modify_coefficients( Vec_FunctionValue && NCoef ,
                                          Subset && nms , bool ordered ,
                                          ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( nms.empty() )
  return;

 if( NCoef.size() < nms.size() )
  throw( std::invalid_argument( "LinearFunction::modify_coefficients: NCoef"
                                ".size < nms.size" ) );

 // all the indices are checked before anything is changed
 for( auto i : nms )
  if( i >= v_pairs.size() )
   throw( std::invalid_argument( "LinearFunction::modify_coefficients: "
                                 "invalid index: " + std::to_string( i ) ) );

 // the part of NCoef past nms is not used, and the one used becomes the
 // vector of the changes in the Modification
 NCoef.resize( nms.size() );

 auto NCit = NCoef.begin();

 if( f_Observer && f_Observer->issue_mod( issueMod , eModFValues ) ) {
  // somebody is there: meanwhile, prepare data for the Modification

  Vec_p_Var vp( nms.size() );
  auto vpit = vp.begin();

  for( auto i : nms ) {
   *( vpit++ ) = v_pairs[ i ].first;
   auto di = *NCit - v_pairs[ i ].second;
   v_pairs[ i ].second = *NCit;
   *( NCit++ ) = di;
   }

  // now issue the Modification
  f_Observer->add_Modification( std::make_shared< C05FunctionModLinSbst >(
                                 this , std::move( NCoef ) ,
                                 std::move( vp ) , std::move( nms ) ,
                                 ordered , FunctionMod::NaNshift ,
                                 Observer::par2concern( issueMod ) ) ,
                                Observer::par2chnl( issueMod ) );
  }
 else  // noone is there: just do it
  for( auto i : nms )
   v_pairs[ i ].second = *( NCit++ );

 }  // end( LinearFunction::modify_coefficients( subset ) )

/*--------------------------------------------------------------------------*/

void LinearFunction::modify_coefficients( Vec_FunctionValue && NCoef ,
                                          Range range , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 range.second = std::min( range.second , c_Index( v_pairs.size() ) );
 if( range.second <= range.first )
  return;

 if( NCoef.size() < range.second - range.first )
  throw( std::invalid_argument( "LinearFunction::modify_coefficients: NCoef"
                                ".size is too small" ) );

 // the part of NCoef past the (cut) range is not used, and the one used
 // becomes the vector of the changes in the Modification
 NCoef.resize( range.second - range.first );

 auto NCit = NCoef.begin();
 auto strtit = v_pairs.begin() + range.first;
 const auto stopit = v_pairs.begin() + range.second;

 if( f_Observer && f_Observer->issue_mod( issueMod , eModFValues ) ) {
  // somebody is there: meanwhile, prepare data for the Modification

  Vec_p_Var vp( range.second - range.first );
  auto vpit = vp.begin();

  while( strtit < stopit ) {
   *( vpit++ ) = strtit->first;
   auto di = *NCit - strtit->second;
   ( strtit++ )->second = *NCit;
   *( NCit++ ) = di;
   }

  // now issue the Modification
  f_Observer->add_Modification( std::make_shared< C05FunctionModLinRngd >(
                                 this , std::move( NCoef ) ,
                                 std::move( vp ) , range ,
                                 FunctionMod::NaNshift ,
                                 Observer::par2concern( issueMod ) ) ,
                                Observer::par2chnl( issueMod ) );
  }
 else  // noone is there: just do it
  while( strtit < stopit )
   ( *( strtit++ ) ).second = *( NCit++ );

 }  // end( LinearFunction::modify_coefficients( range ) )

/*--------------------------------------------------------------------------*/

void LinearFunction::remove_variable( Index i , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( v_pairs.size() <= i )
  throw( std::logic_error( "LinearFunction::remove_variable: there is no "
                           "Variable with index " + std::to_string( i ) ) );

 auto itv = v_pairs.begin() + i;
 auto var = ( *itv ).first;
 const auto delta = -( *itv ).second;
 v_pairs.erase( itv );       // erase it

 if( ( ! f_Observer ) || ( ! f_Observer->issue_mod( issueMod , eModFVars ) ) )
  return;

 // a linear function is additive ==> strongly quasi-additive
 f_Observer->add_Modification( std::make_shared< C05FunctionModVarsRngd >(
                                this , Vec_p_Var( { var } ) ,
                                Range( i , i + 1 ) , 0 ,
                                Observer::par2concern( issueMod ) ,
                                Vec_FunctionValue( { delta } ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LinearFunction::remove_variable( index ) )

/*--------------------------------------------------------------------------*/

void LinearFunction::remove_variables( Range range , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 range.second = std::min( range.second , Index( v_pairs.size() ) );
 if( range.second <= range.first )
  return;

 if( ( range.first == 0 ) && ( range.second >= v_pairs.size() ) ) {
  // removing *all* variable
  if( f_Observer && f_Observer->issue_mod( issueMod , eModFVars ) ) {
   // record all Variable and their coefficient changes before clearing them
   Vec_p_Var vars( v_pairs.size() );
   Vec_FunctionValue delta( v_pairs.size() );

   for( Index i = 0 ; i < v_pairs.size() ; ++i ) {
    vars[ i ] = v_pairs[ i ].first;
    delta[ i ] = -v_pairs[ i ].second;
    }

   clear();  // then clear the LinearFunction

   // now issue the Modification: note that the subset is empty
   // a linear function is additive ==> strongly quasi-additive
   f_Observer->add_Modification( std::make_shared< C05FunctionModVarsSbst >(
                                  this , std::move( vars ) , Subset() ,
                                  true , 0 ,
                                  Observer::par2concern( issueMod ) ,
                                  std::move( delta ) ) ,
                                 Observer::par2chnl( issueMod ) );
   }
  else       // no-one is listening
   clear();  // just do it

  return;    // all done
  }

 // this is not a complete reset
 const auto strtit = v_pairs.begin() + range.first;
 const auto stopit = v_pairs.begin() + range.second;

 if( f_Observer && f_Observer->issue_mod( issueMod , eModFVars ) ) {
  // somebody is there: meanwhile, prepare data for the Modification

  Vec_p_Var vars( range.second - range.first );
  Vec_FunctionValue delta( vars.size() );
  auto vpit = vars.begin();
  auto dit = delta.begin();
  for( auto tmpit = strtit ; tmpit < stopit ; ++tmpit ) {
   *( vpit++ ) = tmpit->first;
   *( dit++ ) = -tmpit->second;
   }

  v_pairs.erase( strtit , stopit );

  // now issue the Modification
  // a linear function is additive ==> strongly quasi-additive
  f_Observer->add_Modification( std::make_shared< C05FunctionModVarsRngd >(
                                 this , std::move( vars ) , range , 0 ,
                                 Observer::par2concern( issueMod ) ,
                                 std::move( delta ) ) ,
                                Observer::par2chnl( issueMod ) );
  }
 else  // noone is there: just do it
  v_pairs.erase( strtit , stopit );

 }  // end( LinearFunction::remove_variables( range ) )

/*--------------------------------------------------------------------------*/

void LinearFunction::remove_variables( Subset && nms , bool ordered ,
                                       ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( nms.empty() ) {      // removing *all* variable
  if( f_Observer && f_Observer->issue_mod( issueMod , eModFVars ) ) {
   // record all Variable and their coefficient changes before clearing them
   Vec_p_Var vars( v_pairs.size() );
   Vec_FunctionValue delta( v_pairs.size() );

   for( Index i = 0 ; i < v_pairs.size() ; ++i ) {
    vars[ i ] = v_pairs[ i ].first;
    delta[ i ] = -v_pairs[ i ].second;
    }

   clear();  // then clear the LinearFunction

   // now issue the Modification: note that the subset is empty
   // a linear function is additive ==> strongly quasi-additive
   f_Observer->add_Modification( std::make_shared< C05FunctionModVarsSbst >(
                                  this , std::move( vars ) , Subset() ,
                                  true , 0 ,
                                  Observer::par2concern( issueMod ) ,
                                  std::move( delta ) ) ,
                                 Observer::par2chnl( issueMod ) );
   }
  else       // no-one is listening
   clear();  // just do it

  return;    // all done
  }

 // this is not a complete reset
 if( ! ordered )
  std::sort( nms.begin() , nms.end() );

 if( nms.back() >= v_pairs.size() )  // the last name is wrong
  throw( std::invalid_argument( "LinearFunction::remove_variables: wrong "
                                "Variable index in nms" ) );

 auto it = nms.begin();
 auto vi = *it;    // first element to be eliminated
 auto curr = v_pairs.begin() + vi;   // position where to move stuff

 if( f_Observer && f_Observer->issue_mod( issueMod , eModFVars ) ) {
  // somebody is there: meanwhile, prepare data for the Modification
  // (as it will be destroyed during the process)

  Vec_p_Var vars( nms.size() );
  Vec_FunctionValue delta( nms.size() );
  auto its = vars.begin();
  auto dit = delta.begin();

  *( its++ ) = v_pairs[ *it ].first;
  *( dit++ ) = -v_pairs[ *( it++ ) ].second;
  ++vi;              // skip the first element, it will be overwritten

  for( ; it < nms.end() ; ++vi )
   if( *it == vi ) {              // record the Variable and its old
				  // coefficient
    *( its++ ) = v_pairs[ *it ].first;
    *( dit++ ) = -v_pairs[ *( it++ ) ].second;
    }
   else
    *( curr++ ) = v_pairs[ vi ];  // move in the current position

  auto itv = v_pairs.begin() + vi;
  for( ; itv < v_pairs.end() ; )  // copy the last part
   *( curr++ ) = *( itv++ );      // after the last of nms[]

  v_pairs.erase( curr , itv );    // erase the last part

  // now issue the Modification
  // a linear function is additive ==> strongly quasi-additive
  f_Observer->add_Modification( std::make_shared< C05FunctionModVarsSbst >(
                                 this , std::move( vars ) ,
                                 std::move( nms ) , ordered , 0 ,
                                 Observer::par2concern( issueMod ) ,
                                 std::move( delta ) ) ,
                                Observer::par2chnl( issueMod ) );
  }
 else  {  // noone is there: just do it
  ++it;   // skip the first element
  ++vi;   // as it will be overwritten

  for( ; it < nms.end() ; ++vi )
   if( *it == vi )                // one element to be eliminated
    ++it;                         // skip it
   else
    *( curr++ ) = v_pairs[ vi ];  // move in the current position

  auto itv = v_pairs.begin() + vi;
  for( ; itv < v_pairs.end() ; )  // copy the last part
   *( curr++ ) = *( itv++ );      // after the last of v_var

  v_pairs.erase( curr , itv );    // erase the last part
  }
 }  // end( LinearFunction::remove_variables( subset ) )

/*--------------------------------------------------------------------------*/

void LinearFunction::set_constant_term( FunctionValue constant_term ,
                                        ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( f_constant_term == constant_term )  // actually nothing to change
  return;                                // cowardly (and silently) return

 if( f_Observer && f_Observer->issue_mod( issueMod , eModFValues ) ) {
  const FunctionValue delta = constant_term - f_constant_term;
  f_constant_term = constant_term;

  f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
                                 this , C05FunctionMod::NothingChanged ,
				 Subset( {} ) , delta ,
                                 Observer::par2concern( issueMod ) ) ,
                                Observer::par2chnl( issueMod ) );
  }
 else
  f_constant_term = constant_term;
 }

/*--------------------------------------------------------------------------*/
/*---------------------- End File LinearFunction.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
