/*--------------------------------------------------------------------------*/
/*------------------------ File DQuadFunction.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the class QuadFunction, which implements
 * C15Function with a non-diagonal quadratic function.
 *
 * \author Wim van Ackooij \n
 *         EDF Lab Paris-Saclay \n
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 *
 * \copyright &copy; by Wim van Ackooij, Antonio Frangioni
 */
/*--------------------------------------------------------------------------*/
/*---------------------------- IMPLEMENTATION ------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "QuadFunction.h"

#include <algorithm>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*--------- METHODS DESCRIBING THE BEHAVIOR OF THE QuadFunction ------------*/
/*--------------------------------------------------------------------------*/

int QuadFunction::compute( bool changedvars ) {
 if( ! ( changedvars || f_dirty ) )  // the value of the last compute()
  return( kOK );                     // is still the right one

 // the diagonal part, which also clears f_dirty, then the off-diagonal one
 DQuadFunction::compute( true );
 for( int k = 0 ; k < mat_nd.outerSize() ; ++k )
  for( Qmat::InnerIterator it( mat_nd , k ) ; it ; ++it ) {
   auto variable_value1 = std::get< 0 >( v_triples[ it.row() ] )->get_value();
   auto variable_value2 = std::get< 0 >( v_triples[ it.col() ] )->get_value();
   f_value += variable_value1 * variable_value2 * it.value();
   }

 return( kOK );
 }

/*--------------------------------------------------------------------------*/

std::vector< Function::FunctionValue > QuadFunction::offdiagonal_gradient(
								       void )
{
 // og[ i ] = sum_{j != i} q_ij x_j = ( ( mat_nd + mat_nd^T ) x )_i, with
 // mat_nd holding the (off-diagonal) lower half; each stored entry ( r , c )
 // contributes symmetrically to both row r and row c

 std::vector< FunctionValue > og( DQuadFunction::get_num_active_var() , 0 );

 for( int k = 0 ; k < mat_nd.outerSize() ; ++k )
  for( Qmat::InnerIterator it( mat_nd , k ) ; it ; ++it ) {
   auto r = it.row() , c = it.col();
   auto q = it.value();
   auto xr = std::get< 0 >( v_triples[ r ] )->get_value();
   auto xc = std::get< 0 >( v_triples[ c ] )->get_value();
   og[ r ] += q * xc;
   if( r != c )
    og[ c ] += q * xr;
   }

 return( og );
 }

/*--------------------------------------------------------------------------*/

void QuadFunction::get_linearization_coefficients( FunctionValue * g ,
						   Range range , Index name )
{
 range.second = std::min( range.second , DQuadFunction::get_num_active_var() );
 if( range.second <= range.first )
  return;

 // diagonal + linear part, then add the off-diagonal contribution
 DQuadFunction::get_linearization_coefficients( g , range , name );

 auto og = offdiagonal_gradient();
 for( Index i = range.first ; i < range.second ; ++i )
  *(g++) += og[ i ];
 }

/*--------------------------------------------------------------------------*/

void QuadFunction::get_linearization_coefficients( SparseVector & g ,
						   Range range , Index name )
{
 Index nav = DQuadFunction::get_num_active_var();
 range.second = std::min( range.second , nav );
 if( range.second <= range.first )
  return;

 auto og = offdiagonal_gradient();

 if( g.nonZeros() == 0 ) {
  if( g.size() < nav )
   g.resize( nav );
  g.reserve( range.second - range.first );
  for( Index i = range.first ; i < range.second ; ++i ) {
   FunctionValue gi = get_linearization_coefficient( i ) + og[ i ];
   if( gi )
    g.insert( i ) = gi;
   }
  }
 else {
  if( g.size() != nav )
   throw( std::invalid_argument( "QuadFunction::get_linearization_"
				 "coefficients: wrong size of nonempty "
				 "SparseVector g" ) );
  for( Index i = range.first ; i < range.second ; ++i )
   g.coeffRef( i ) = get_linearization_coefficient( i ) + og[ i ];
  g.prune( 0 , 0 );
  }
 }

/*--------------------------------------------------------------------------*/

void QuadFunction::get_linearization_coefficients( FunctionValue * g ,
						   c_Subset & subset ,
						   const bool ordered ,
						   Index name )
{
 // diagonal + linear part (also validates the indices), then off-diagonal
 DQuadFunction::get_linearization_coefficients( g , subset , ordered , name );

 auto og = offdiagonal_gradient();
 for( const auto & i : subset )
  *(g++) += og[ i ];
 }

/*--------------------------------------------------------------------------*/

void QuadFunction::get_linearization_coefficients( SparseVector & g ,
						   c_Subset & subset ,
						   const bool ordered ,
						   Index name )
{
 Index nav = DQuadFunction::get_num_active_var();
 auto og = offdiagonal_gradient();

 if( g.nonZeros() == 0 ) {
  if( g.size() < nav )
   g.resize( nav );
  g.reserve( subset.size() );
  for( const auto & i : subset ) {
   if( i >= nav )
    throw( std::invalid_argument( "QuadFunction::get_linearization_"
				  "coefficients: wrong index in subset" ) );
   FunctionValue gi = get_linearization_coefficient( i ) + og[ i ];
   if( gi )
    g.insert( i ) = gi;
   }
  }
 else {
  if( g.size() != nav )
   throw( std::invalid_argument( "QuadFunction::get_linearization_"
				 "coefficients: wrong size of nonempty "
				 "SparseVector g" ) );
  for( const auto & i : subset ) {
   if( i >= nav )
    throw( std::invalid_argument( "QuadFunction::get_linearization_"
				  "coefficients: wrong index in subset" ) );
   g.coeffRef( i ) = get_linearization_coefficient( i ) + og[ i ];
   }
  g.prune( 0 , 0 );
  }
 }

/*--------------------------------------------------------------------------*/

bool QuadFunction::is_convex( void ) {
 identify_convexity();
 switch( my_convexity ) {
 case Convex :
  return( true );
  break;
 case Concave :
  return( false );
  break;
 case NotConvex :
  return( false );
  break;
 case Unknown :
  throw( std::logic_error(
   "At this stage we should know what function this is" ) );
  break;
 default :
  throw( std::logic_error( "We can not be in this state" ) );
  break;
 }
}

/*--------------------------------------------------------------------------*/

bool QuadFunction::is_concave( void ) {
 identify_convexity();
 switch( my_convexity ) {
 case Convex :
  return( false );
  break;
 case Concave :
  return( true );
  break;
 case NotConvex :
  return( false );
  break;
 case Unknown :
  throw( std::logic_error(
   "At this stage we should know what function this is" ) );
  break;
 default :
  throw( std::logic_error( "We can not be in this state" ) );
  break;
 }
}

/*--------------------------------------------------------------------------*/

bool QuadFunction::is_linear( void ) {
 return( DQuadFunction::is_linear() && ( mat_nd.nonZeros() == 0 ) );
}

/*--------------------------------------------------------------------------*/

void QuadFunction::get_hessian_approximation( SparseHessian & hessian ) const {
 int num_active_var = DQuadFunction::get_num_active_var();

 std::vector< Eigen::Triplet< FunctionValue > > tripletList;
 tripletList.reserve( num_active_var + 2 * mat_nd.nonZeros() );
 int index = 0;
 for( const auto & triple : v_triples ) {
  tripletList.push_back(
   Eigen::Triplet< FunctionValue >( index , index , 2 * std::get< 2 >( triple )
   ) );
  ++index;
 }

 // now shove in the off_diagonal terms
 for( int k = 0 ; k < mat_nd.outerSize() ; ++k ) {
  for( Qmat::InnerIterator it( mat_nd , k ) ; it ; ++it ) {
   tripletList.push_back(
    Eigen::Triplet< FunctionValue >( it.row() , it.col() , it.value() ) );

   tripletList.push_back(
    Eigen::Triplet< FunctionValue >( it.col() , it.row() , it.value() ) );
  }
 }
 hessian.resize( num_active_var , num_active_var );  // also zeroes it
 hessian.reserve(
  Eigen::VectorXi::Constant( num_active_var + 2 * mat_nd.nonZeros() , 1 ) );
 hessian.setFromTriplets( tripletList.begin() , tripletList.end() );
}

/*--------------------------------------------------------------------------*/

void QuadFunction::get_hessian_approximation( DenseHessian & hessian ) const {
 int num_active_var = DQuadFunction::get_num_active_var();
 hessian.setZero( num_active_var , num_active_var );
 int index = 0;
 for( const auto & triple : v_triples ) {
  hessian( index , index ) = 2 * std::get< 2 >( triple );
  index++;
 }
 //
 for( int k = 0 ; k < mat_nd.outerSize() ; ++k ) {
  for( Qmat::InnerIterator it( mat_nd , k ) ; it ; ++it ) {
   hessian( it.row() , it.col() ) = it.value();
   hessian( it.col() , it.row() ) = it.value();
  }
 }
}

/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/*----- METHODS FOR HANDLING "ACTIVE" Variable IN THE QuadFunction ---------*/
/*--------------------------------------------------------------------------*/


/*--------------------------------------------------------------------------*/
/*-------------- METHODS FOR MODIFYING THE QuadFunction --------------------*/
/*--------------------------------------------------------------------------*/

void QuadFunction::add_variables( v_coeff_triple && vars ,
                                  v_off_diag_term && v_nd_var ,
                                  ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 // It is probably best to manage adding of variable all at this level and
 // not rely too much on parent functionalities
 if( vars.empty() && v_nd_var.empty() ) // actually nothing to add
  return; // cowardly (and silently) return

 // Variables that have to be added
 auto added = &vars;
 Index k = DQuadFunction::get_num_active_var();
 if( k ) // adding to a nonempty set
  v_triples.insert( v_triples.end() , vars.begin() , vars.end() );
 else { // adding to nothing
  v_triples = std::move( vars );
  added = &v_triples;
 }

 // Upgrade the dimensions of the matrix
 int new_sz = k + added->size();
 mat_nd.conservativeResize( new_sz , new_sz );
 if( ! v_nd_var.empty() ) {
  mat_nd.makeCompressed();
  mat_nd.reserve( mat_nd.nonZeros() + v_nd_var.size() );
 }

 // Now working with the non-diagonal terms
 for( boost::multi_array_types::size_type i = 0 ;
      i < v_nd_var.size() ; ++i ) {
  auto ir = std::get< 0 >( v_nd_var[ i ] );
  auto ic = std::get< 1 >( v_nd_var[ i ] );

  if( std::max( ir , ic ) >= Index( new_sz ) )
   throw( std::logic_error(
    "Cross terms must belong to the set of variables" ) );
  if( ic == ir )
   throw( std::logic_error(
    "Diagonal terms are not to be specified in this way" ) );

  // Insert in the lower diagonal only ;
  // Double specification will lead to an error, likely thrown by Eigen
  mat_nd.insert( std::max( ir , ic ) , std::min( ir , ic ) ) =
   std::get< 2 >( v_nd_var[ i ] );
 }

 // if noone is there or not listening
 if( ( ! f_Observer ) || ( ! f_Observer->issue_mod( issueMod , eModFVars ) ) )
  return;

 // Firstly prepare the diagonal terms for modification
 Vec_p_Var vptr( added->size() );
 v_coeff_pair vcoef( added->size() );
 for( Index i = 0 ; i < added->size() ; ++i ) {
  vptr[ i ] = std::get< 0 >( ( *added )[ i ] );
  vcoef[ i ].first = std::get< 1 >( ( *added )[ i ] );
  vcoef[ i ].second = std::get< 2 >( ( *added )[ i ] );
 }

 // a diagonal quadratic function is additive ==> strongly quasi-additive
 f_Observer->add_Modification(
  std::make_shared< QuadFunctionModVarsAddd >(
   this , std::move( v_nd_var ) , std::move( vcoef ) ,
   std::move( vptr ) , k , 0 , Observer::par2concern( issueMod ) ) ,
  Observer::par2chnl( issueMod ) );

 my_convexity = Unknown;
} // end( QuadFunction::add_variables )

/*--------------------------------------------------------------------------*/

void QuadFunction::add_nd_term( ColVariable * var1 , ColVariable * var2 ,
                                Coefficient quad_coeff , ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 // We will check if both variables exists in which case the coefficient gets
 // added. (Maybe we want a numeric zero check...)

 // Begin by sizing up the off diagonal matrix
 Index ksz = DQuadFunction::get_num_active_var();
 mat_nd.conservativeResize( ksz , ksz );
 if( quad_coeff != 0.0 ) {
  Index i = DQuadFunction::is_active( var1 );
  Index j = DQuadFunction::is_active( var2 );

  if( ( std::min( i , j ) < 0 ) || ( i == j ) ||
   ( std::max( i , j ) >= DQuadFunction::get_num_active_var() ) ) {
   throw( std::logic_error( "Only non-diagonal coefficients of existing "
    "variables can be specified" ) );
  }

  // Observe that this insertion is highly inefficient if done one coeff at
  // a time
  mat_nd.insert( std::max( i , j ) , std::min( i , j ) ) = quad_coeff;

  if( ( ! f_Observer ) ||
      ( ! f_Observer->issue_mod( issueMod , eModFValues ) ) )
   return; // noone is there: all done

  Coefficient od_term = quad_coeff;
  // the Subset is said to be ordered, hence it is increasing, and vars[ k ]
  // is the Variable of var_idxs[ k ]
  Subset var_idxs = { std::min( i , j ) , std::max( i , j ) };
  Vec_p_Var vars = { i < j ? var1 : var2 , i < j ? var2 : var1 };

  f_Observer->add_Modification(
   std::make_shared< QuadFunctionModSbst >(
    this , C05FunctionMod::AllLinearizationChanged ,
    std::move( od_term ) , true ,
    std::move( vars ) , std::move( var_idxs ) ,
    true , Subset( {} ) , FunctionMod::NaNshift ,
    Observer::par2concern( issueMod ) ) ,
   Observer::par2chnl( issueMod ) );

  my_convexity = Unknown;
 }
}

/*--------------------------------------------------------------------------*/

void QuadFunction::modify_term( Index i , Index j ,
                                Coefficient quad_nd_coeff ,
                                ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( ( std::min( i , j ) < 0 ) ||
  ( std::max( i , j ) >= DQuadFunction::get_num_active_var() ) ) {
  throw( std::invalid_argument( "QuadFunction::modify_term: invalid "
   "index: " + std::to_string( i ) + " , " +
   std::to_string( j ) ) );
 }
 if( i == j )  // the diagonal belongs to DQuadFunction::modify_term()
  throw( std::invalid_argument( "QuadFunction::modify_term: i == j == " +
                                std::to_string( i ) +
                                " is not a non-diagonal term" ) );
 // Observe that this insertion is highly inefficient if done one coeff at a
 // time
 auto & coeff = mat_nd.coeffRef( std::max( i , j ) , std::min( i , j ) );
 const Coefficient old_coeff = coeff;
 coeff = quad_nd_coeff;

 my_convexity = Unknown;

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , eModFValues ) ) )
  return; // noone is there: all done

 // the Modification carries the difference, which is what its readers add
 Coefficient od_term = quad_nd_coeff - old_coeff;
 // the Subset is said to be ordered, hence it is increasing
 Subset var_idxs = { std::min( i , j ) , std::max( i , j ) };
 Vec_p_Var vars = {
  std::get< 0 >( v_triples[ std::min( i , j ) ] ) ,
  std::get< 0 >( v_triples[ std::max( i , j ) ] )
 };

 f_Observer->add_Modification(
  std::make_shared< QuadFunctionModSbst >(
   this , C05FunctionMod::AllLinearizationChanged ,
   std::move( od_term ) , false ,
   std::move( vars ) , std::move( var_idxs ) ,
   true , Subset( {} ) , FunctionMod::NaNshift ,
   Observer::par2concern( issueMod ) ) ,
  Observer::par2chnl( issueMod ) );
} // end( QuadFunction::modify_term )

/*--------------------------------------------------------------------------*/

void QuadFunction::issue_nd_removal( const std::vector< bool > & gone ,
                                     ModParam issueMod )
{
 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , eModFValues ) ) )
  return;

 for( int k = 0 ; k < mat_nd.outerSize() ; ++k )
  for( Qmat::InnerIterator it( mat_nd , k ) ; it ; ++it ) {
   // only the lower triangle is stored, hence col() < row() always
   const Index c = it.col();
   const Index r = it.row();
   if( ( ! gone[ r ] ) && ( ! gone[ c ] ) )
    continue;

   Coefficient od_term = - it.value();
   // the Subset is said to be ordered, hence it is increasing
   Subset var_idxs = { c , r };
   Vec_p_Var vars = { std::get< 0 >( v_triples[ c ] ) ,
                      std::get< 0 >( v_triples[ r ] ) };

   f_Observer->add_Modification(
    std::make_shared< QuadFunctionModSbst >(
     this , C05FunctionMod::AllLinearizationChanged ,
     std::move( od_term ) , false , std::move( vars ) ,
     std::move( var_idxs ) , true , Subset( {} ) , 0 ,
     Observer::par2concern( issueMod ) ) ,
    Observer::par2chnl( issueMod ) );
   }
 }  // end( QuadFunction::issue_nd_removal )

/*--------------------------------------------------------------------------*/

void QuadFunction::remove_variable( Index i , ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( DQuadFunction::get_num_active_var() <= i )
  throw( std::logic_error( "less than i Variable are active" ) );

 { std::vector< bool > gone( DQuadFunction::get_num_active_var() , false );
   gone[ i ] = true;
   issue_nd_removal( gone , issueMod );
   }

 Qmat mat_nd_tmp( DQuadFunction::get_num_active_var() - 1 ,
                  DQuadFunction::get_num_active_var() - 1 );
 mat_nd_tmp.reserve( mat_nd.nonZeros() );

 for( int k = 0 ; k < mat_nd.outerSize() ; ++k ) {
  for( Qmat::InnerIterator it( mat_nd , k ) ; it ; ++it ) {
   if( it.row() < i ) {
    // We are storing the lower diagonal only so always it.col() < it.row() !
    mat_nd_tmp.insert( it.row() , it.col() ) = it.value();
   }
   else if( it.row() > i ) {
    if( it.col() < i ) {
     mat_nd_tmp.insert( it.row() - 1 , it.col() ) = it.value();
    }
    else if( it.col() > i ) {
     mat_nd_tmp.insert( it.row() - 1 , it.col() - 1 ) = it.value();
    }
   }
  }
 }
 // We Squeez every bit of memory out of the beast before reallocating the
 // whole deal
 mat_nd.setZero();
 mat_nd.data().squeeze();

 mat_nd.resize( DQuadFunction::get_num_active_var() - 1 ,
                DQuadFunction::get_num_active_var() - 1 );
 mat_nd.reserve( mat_nd_tmp.nonZeros() );

 // Copy the beast around:
 mat_nd = mat_nd_tmp;

 my_convexity = Unknown;

 // Now gun down the diagonal term
 DQuadFunction::remove_variable( i , issueMod );
} // end( QuadFunction::remove_variable( index ) )

/*--------------------------------------------------------------------------*/

void QuadFunction::remove_variables( Range range , ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 range.second = std::min( range.second , Index( v_triples.size() ) );
 if( range.second <= range.first )
  return;

 my_convexity = Unknown;

 { std::vector< bool > gone( v_triples.size() , false );
   std::fill( gone.begin() + range.first , gone.begin() + range.second ,
	      true );
   issue_nd_removal( gone , issueMod );
   }

 if( ( range.first == 0 ) && ( range.second >= v_triples.size() ) ) {
  // removing *all* the Variable: the non-diagonal terms all go
  mat_nd.setZero();
  mat_nd.data().squeeze();
  }
 else
  /* The non-diagonal terms of the Variable that stay are kept, and
   * re-indexed by how many removed ones precede them; those involving a
   * removed one go. */
  compact_nd( [ & ]( Index i ) -> Index {
   if( i < range.first )
    return( i );
   if( i < range.second )
    return( Inf< Index >() );
   return( i - ( range.second - range.first ) );
   } , v_triples.size() - ( range.second - range.first ) );

 // the diagonal terms, and the Modification, are the business of the base
 DQuadFunction::remove_variables( range , issueMod );

} // end( QuadFunction::remove_variables( range ) )

/*--------------------------------------------------------------------------*/

void QuadFunction::remove_variables( Subset && nms , bool ordered ,
                                     ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_dirty = true;  // the value has to be computed anew

 if( nms.empty() ) {   // removing *all* the Variable
  my_convexity = Unknown;
  issue_nd_removal( std::vector< bool >( v_triples.size() , true ) ,
                    issueMod );
  mat_nd.setZero();
  mat_nd.data().squeeze();
  DQuadFunction::remove_variables( std::move( nms ) , true , issueMod );
  return;
  }

 if( ! ordered )
  std::sort( nms.begin() , nms.end() );

 if( nms.back() >= v_triples.size() )
  throw( std::invalid_argument(
	  "QuadFunction::remove_variables: wrong Variable index in nms" ) );

 my_convexity = Unknown;

 /* Where each Variable ends up: Inf< Index >() for one that is removed, and
  * its index less the number of removed ones that precede it for one that
  * stays. */

 Subset where( v_triples.size() );
 { Index rmvd = 0;
   auto it = nms.begin();
   for( Index i = 0 ; i < where.size() ; ++i )
    if( ( it != nms.end() ) && ( *it == i ) ) {
     where[ i ] = Inf< Index >();
     ++rmvd;
     ++it;
     }
    else
     where[ i ] = i - rmvd;
   }

 { std::vector< bool > gone( where.size() );
   for( Index i = 0 ; i < where.size() ; ++i )
    gone[ i ] = ( where[ i ] == Inf< Index >() );
   issue_nd_removal( gone , issueMod );
   }

 compact_nd( [ & where ]( Index i ) { return( where[ i ] ); } ,
             v_triples.size() - nms.size() );

 // the diagonal terms, and the Modification, are the business of the base
 DQuadFunction::remove_variables( std::move( nms ) , true , issueMod );

} // end( QuadFunction::remove_variables( subset ) )

/*--------------------------------------------------------------------------*/

void QuadFunction::identify_convexity( void ) {
 /**
    *
    *  We need to perform the costly computation and figure out what kind of
    *  function this is
    *
   */
 if( my_convexity == Unknown ) {
  int sze = DQuadFunction::get_num_active_var();
  Eigen::MatrixXd Q( sze , sze );
  Q.setZero();
  for( int k = 0 ; k < mat_nd.outerSize() ; ++k ) {
   for( Qmat::InnerIterator it( mat_nd , k ) ; it ; ++it ) {
    Q( it.row() , it.col() ) = it.value();
    Q( it.col() , it.row() ) = it.value();
   }
  }
  for( int i = 0 ; i < sze ; ++i ) {
   Q( i , i ) = DQuadFunction::get_quadratic_coefficient( i ) * 2.0;
  }
  const auto ldlt = Q.ldlt();
  if( ( ldlt.info() != Eigen::NumericalIssue ) && ldlt.isPositive() ) {
   my_convexity = Convex;
  }
  else if( ( ldlt.info() != Eigen::NumericalIssue ) && ldlt.isNegative() ) {
   my_convexity = Concave;
  }
  else if( ( ldlt.info() == Eigen::NumericalIssue ) ||
           ( ( ! ldlt.isPositive() ) && ( ! ldlt.isNegative() ) ) ) {
   my_convexity = NotConvex;
  }
  else {
   throw( std::logic_error(
    "Symmetric matrices can not be something other than PSD, NSD or "
    "indefinite ... yet ..." ) );
  }
 }
}

/*--------------------------------------------------------------------------*/
/*----------------------- End File QuadFunction.cpp ------------------------*/
/*--------------------------------------------------------------------------*/
