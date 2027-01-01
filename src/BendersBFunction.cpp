/*--------------------------------------------------------------------------*/
/*---------------------- File BendersBFunction.cpp -------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the BendersBFunction class.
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

#include "AbstractBlock.h"
#include "AbstractPath.h"
#include "BendersBFunction.h"
#include "BlockSolverConfig.h"
#include "ConeConstraint.h"
#include "FRealObjective.h"
#include "FRowConstraint.h"
#include "LinearFunction.h"
#include "Objective.h"
#include "Observer.h"
#include "OneVarConstraint.h"
#include "RBlockConfig.h"
#include "RowConstraint.h"
#include "SMSTypedefs.h"
#include "Solution.h"

#include <cmath>
#include <functional>
#include <memory>
#include <queue>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*-------------------------- LOCAL FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// tells which RowConstraint of type C a Modification says have been removed
/** Writes in cell the address of the cell of the group of dynamic Constraint
 * they were removed from and in positions the positions they had in it, with
 * all telling that the whole cell went. Returns false if the Modification is
 * not one that removes RowConstraint of type C saying which ones. */

template< class C >
bool rmvd_rows_of( const Modification * mod , const void * & cell ,
		   Block::Subset & positions , bool & all )
{
 if( const auto tmod = memo_cast< const BlockModRmvRngd< C > * >( mod ) ) {
  cell = static_cast< const void * >( & tmod->whc() );
  const auto & rng = tmod->range();
  positions.clear();
  for( Block::Index i = rng.first ; i < rng.second ; ++i )
   positions.push_back( i );
  all = false;
  return( true );
  }

 if( const auto tmod = memo_cast< const BlockModRmvSbst< C > * >( mod ) ) {
  cell = static_cast< const void * >( & tmod->whc() );
  positions = tmod->subset();
  all = positions.empty();   // an empty subset means all of them
  return( true );
  }

 return( false );
 }

/*--------------------------------------------------------------------------*/
/// as rmvd_rows_of(), for each concrete :RowConstraint of the core

bool rmvd_rows( const Modification * mod , const void * & cell ,
		Block::Subset & positions , bool & all )
{
 return( rmvd_rows_of< FRowConstraint >( mod , cell , positions , all ) ||
	 rmvd_rows_of< BoxConstraint >( mod , cell , positions , all ) ||
	 rmvd_rows_of< LB0Constraint >( mod , cell , positions , all ) ||
	 rmvd_rows_of< UB0Constraint >( mod , cell , positions , all ) ||
	 rmvd_rows_of< LBConstraint >( mod , cell , positions , all ) ||
	 rmvd_rows_of< UBConstraint >( mod , cell , positions , all ) ||
	 rmvd_rows_of< NNConstraint >( mod , cell , positions , all ) ||
	 rmvd_rows_of< NPConstraint >( mod , cell , positions , all ) ||
	 rmvd_rows_of< ZOConstraint >( mod , cell , positions , all ) );
 }

/*--------------------------------------------------------------------------*/
/// the value of the parameter with the given name (or index) in a list of
/// pairs, nullptr if it is not there

template< class K , class T >
const T * find_par( const std::vector< std::pair< K , T > > & pars ,
		    const K & name )
{
 for( const auto & [ n , v ] : pars )
  if( n == name )
   return( & v );
 return( nullptr );
 }

/*--------------------------------------------------------------------------*/
/// sets a flag for as long as it lives, and gives it back its value after

class FlagGuard {
 public:
 FlagGuard( bool & flag , bool value ) : f_flag( flag ) , f_saved( flag ) {
  f_flag = value;
  }
 ~FlagGuard() { f_flag = f_saved; }
 FlagGuard( const FlagGuard & ) = delete;
 FlagGuard & operator=( const FlagGuard & ) = delete;
 private:
 bool & f_flag;
 bool f_saved;
 };

constexpr double NaNval = std::numeric_limits< double >::quiet_NaN();

/// whether a Modification of the sub-Block with a +-INF shift keeps the pool
/** When true, a Modification of the sub-Block that changes more than the
 * sides is issued with the shift that FunctionMod::shift_of() gives, and a
 * +INF one (-INF for a concave function) keeps the global pool [see
 * BendersBFunction::add_Modification()]. It is false until the meaning of
 * a non-finite shift for the Solver of the function is settled: such a
 * Modification gives the NaN shift, as it always did. */
constexpr bool c_INF_shift_keeps_pool = false;

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register BendersBFunction to the Block factory

SMSpp_insert_in_factory_cpp_1( BendersBFunction );
SMSpp_insert_in_factory_cpp_1( BendersBFunctionState );

/*--------------------------------------------------------------------------*/
/*------------- CONSTRUCTING AND DESTRUCTING BendersBFunction --------------*/
/*--------------------------------------------------------------------------*/

BendersBFunction::BendersBFunction( Block * inner_block , VarVector && x ,
				    MultiVector && A , RealVector && b ,
				    ConstraintVector && constraints ,
				    ConstraintSideVector && sides ,
				    Observer * const observer )
 : C05Function( observer ) , f_constraints_are_updated( false ) ,
   f_solver_status( kUnEval ) , f_diagonal_linearization_required( false ) ,
   f_id( this )
{
 set_inner_block( inner_block );
 set_variables( std::move( x ) );
 set_mapping( std::move( A ) , std::move( b ) , std::move( constraints ) ,
              std::move( sides ) , eNoMod );

 // the parameters of the Solver of the sub-Block are kept differential,
 // and relaxed for those of CDASolver that another Solver does not have
 f_CC.set_diff( true );
 f_CC.set_relax( true );

 // default parameter values
 LinComp = get_dflt_int_par( intLinComp );
 AAccMlt = get_dflt_dbl_par( dblAAccMlt );
 f_inner_solver_index = get_dflt_int_par( intSolverIndex );
 set_par( intGPMaxSz , C05Function::get_dflt_int_par( intGPMaxSz ) );
 }

/*--------------------------------------------------------------------------*/

BendersBFunction::~BendersBFunction()
{
 // remove the Solver that this BendersBFunction registered in the inner Block
 unconfigure_inner_Block_Solver();

 if( ! v_Block.empty() ) {
  assert( v_Block.size() == 1 );
  delete v_Block.front();
  }

 delete f_get_dual_solution_partial_config;
 delete f_get_dual_direction_partial_config;
 delete f_get_dual_solution_config;
 delete f_get_dual_direction_config;
 }

/*--------------------------------------------------------------------------*/
/*      IMPORTANT NOTE ON THE DESERIALIZATION OF THE BendersBFunction
 *
 * The BendersBFunction maintains a vector of pointers to the Constraint that
 * are affected by its active Variable. Each of these Constraint is identified
 * by an AbstractPath having the inner Block of this BendersBFunction as the
 * reference Block (see AbstractPath for more details about the reference
 * Block). When a BendersBFunction is deserialized, the paths to these
 * Constraint are provided in the netCDF file. The issue is that after the
 * inner Block is constructed, it is very likely that its abstract
 * representation has not been generated yet, so that it is not possible to
 * retrieve the pointers to the Constraint (because these Constraint still do
 * not exist). After the inner Block is constructed, the BendersBFunction
 * could ask the inner Block to generate its abstract representation, so that
 * the BendersBFunction would then be able to retrieve the pointers to the
 * Constraint. The issue is that the abstract representation can be generated
 * only once. If one were to generate the abstract representation of the inner
 * Block at a later stage, after the BendersBFunction is deserialized (and,
 * therefore, after the abstract representation of the inner Block has been
 * generated), it would take no effect. This is particularly serious because
 * one may want to use a Configuration to generate the abstract representation
 * of the inner Block. This means that the abstract representation of the
 * inner Block may not be the desired one if it is generated during the
 * deserialization of the BendersBFunction (and, thus, without the appropriate
 * Configuration). In order to deal with this situation, the abstract
 * representation of the inner Block is not generated during the
 * deserialization of the BendersBFunction. Instead, the BendersBFunction asks
 * the inner Block to generate its abstract representation at the first time
 * the BendersBFunction needs access to the Constraint. Doing this, gives
 * someone a chance to generate the abstract representation of the inner Block
 * after the deserialization of the inner Block.
 *
 * Therefore, the vector of pointers to the affected Constraint (namely,
 * v_constraints) is lazy initialized and, thus,
 *
 *      THE CURRENT (VERY INCONVENIENT) SOLUTION REQUIRES THE METHOD
 *      retrieve_constraints() TO BE INVOKED RIGHT BEFORE THE
 *      POINTER TO A Constraint IS NEEDED.
 */

void BendersBFunction::deserialize( const netCDF::NcGroup & group ,
                                    ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;


 auto ncDim_NumVar = group.getDim( "NumVar" );

 if( ncDim_NumVar.isNull() )
  throw( std::logic_error( "BendersBFunction::deserialize: "
                           "NumVar dimension is required." ) );

 // with no active Variable, their number is the one the group says, and
 // set_variables() will have to give as many; otherwise, the two must agree
 const Index nvar = v_x.empty() ? ncDim_NumVar.getSize()
                                : get_num_active_var();

 if( ncDim_NumVar.getSize() != nvar )
  throw( std::invalid_argument( "BendersBFunction::deserialize: matrix A has "
                                "a wrong number of columns in the given "
                                "netCDF::NcGroup." ) );

 MultiVector tA;
 RealVector tb;

 auto ncDim_NumRow = group.getDim( "NumRow" );

 if( ( ! ncDim_NumRow.isNull() ) && ( ncDim_NumRow.getSize() != 0 ) ) {

  auto nrow = ncDim_NumRow.getSize();

  tA.resize( nrow );
  for( Index i = 0 ; i < tA.size() ; ++i ) {
   tA[ i ].resize( nvar , 0 );
  }

  if( ! ::deserialize( group , "b" , nrow , tb , true , false ) ) {
   tb.resize( nrow );
   tb.assign( tb.size() , 0 );
  }

  auto ncDim_NumNonZero = group.getDim( "NumNonzero" );

  if( ncDim_NumNonZero.isNull() ) {
   // A is given in dense format

   netCDF::NcVar ncVar_A = group.getVar( "A" );
   if( ncVar_A.isNull() )
    throw( std::logic_error( "BendersBFunction::deserialize: The 'A' matrix "
                             "was not found." ) );

   if( ncVar_A.getDimCount() != 2 )
    throw( std::logic_error( "BendersBFunction::deserialize: The 'A' matrix "
                             "must be given as a two-dimensional array." ) );

   auto A_dims = ncVar_A.getDims();

   if( A_dims[ 0 ].getSize() != nrow || A_dims[ 1 ].getSize() != nvar )
    throw( std::logic_error(
      "BendersBFunction::deserialize: The 'A' matrix "
      "must have 'NumRow' rows and 'NumVar' columns." ) );

   for( Index i = 0 ; i < tA.size() ; ++i )
    ncVar_A.getVar( { i , 0 } , { 1 , nvar } , tA[ i ].data() );
  }
  else {

   auto nnz = ncDim_NumNonZero.getSize();

   if( group.getVar( "NumNonzeroAtRow" ).isNull() ) {
    // A is the identity matrix

    if( ( nrow != nvar ) && ( nrow != nnz ) )
     throw( std::logic_error( "BendersBFunction::deserialize: The 'A' matrix "
                              "is given as the identity matrix but either "
                              "'NumRow' != 'NumVar' or 'NumRow' != "
                              "'NumNonzero'." ) );

    for( Index i = 0 ; i < tA.size() ; ++i ) {
     tA[ i ][ i ] = 1;
    }
   }
   else {

    // A is given in sparse row-major format

    std::vector< Index > num_nonzero_at_row;
    ::deserialize( group , "NumNonzeroAtRow" , nrow , num_nonzero_at_row ,
                   false , false );

    std::vector< Index > column;
    ::deserialize( group , "Column" , nnz , column , false , false );

    netCDF::NcVar ncVar_A = group.getVar( "A" );
    if( ncVar_A.isNull() )
     throw( std::logic_error( "BendersBFunction::deserialize: The 'A' matrix "
                              "was not found." ) );

    if( ncVar_A.getDimCount() != 1 )
     throw( std::logic_error(
       "BendersBFunction::deserialize: The 'A' variable "
       "was expected to be a one-dimensional array." ) );

    if( ncVar_A.getDims()[ 0 ].getSize() != nnz )
     throw( std::logic_error(
       "BendersBFunction::deserialize: The 'A' variable "
       "was expected to be indexed over the 'NumNonzero' "
       "dimension." ) );

    Index k = 0;
    for( Index i = 0 ; i < nrow ; ++i ) {
     for( Index l = 0 ; l < num_nonzero_at_row[ i ] ; ++l , ++k ) {
      if( k >= nnz )
       throw( std::logic_error( "BendersBFunction::deserialize: "
                                "'NumNonzeroAtRow' adds up to more than "
                                "'NumNonzero'." ) );
      auto j = column[ k ];
      if( j >= nvar )
       throw( std::logic_error( "BendersBFunction::deserialize: 'Column' "
                                "has an entry larger than 'NumVar'." ) );
      ncVar_A.getVar( { k } , & tA[ i ][ j ] );
     }
    }
   }
  }
 }

 auto inner_block_group = group.getGroup( BLOCK_NAME );
 if( inner_block_group.isNull() )
  throw( std::logic_error( "BendersBFunction::deserialize: the '" +
                           BLOCK_NAME + "' group must be present." ) );

 auto inner_block = new_Block( inner_block_group , this );
 if( ! inner_block )
  throw( std::logic_error( "BendersBFunction::deserialize: the '" +
                           BLOCK_NAME + "' group is present but its " +
                           "description is incomplete." ) );

 set_inner_block( inner_block );

 std::vector< ConstraintSide > sides;
 if( ! ::deserialize( group , "ConstraintSide" , tb.size() , sides , true ) ) {
  sides.resize( tb.size() );
  sides.assign( sides.size() , eBoth );
 }

 if( tA.size() != sides.size() )
  throw( std::invalid_argument( "BendersBFunction::deserialize: The size of "
                                "the 'ConstraintSide' vector  must be equal "
                                "to the number of rows of the A matrix." ) );

 auto path_group = group.getGroup( "AbstractPath" );

 if( ! path_group.isNull() )
  AbstractPath::vector_deserialize( path_group , v_paths_to_constraints );
 else if( sides.size() > 0 )
  throw( std::invalid_argument( "BendersBFunction::deserialize: The group "
                                "'AbstractPath' was not found." ) );

 if( v_paths_to_constraints.size() != sides.size() )
  throw( std::invalid_argument( "BendersBFunction::deserialize: The number of "
                                "AbstractPath to Constraint must be equal to "
                                "the size of the 'ConstraintSide' vector." ) );

 // The pointers to the affected RowConstraint are retrieved at the first time
 // they are needed, so as to give someone a chance to generate the abstract
 // representation of the inner Block.
 std::vector< RowConstraint * > constraints;
 constraints.resize( v_paths_to_constraints.size() , nullptr );

 if( v_x.empty() && ( nvar > 0 ) && ( ! tA.empty() ) ) {
  // the mapping is there before the Variable it is on, which set_mapping()
  // does not accept: it is stored as set_mapping() would store it
  v_A = std::move( tA );
  v_b = std::move( tb );
  v_constraints = std::move( constraints );
  v_sides = std::move( sides );
  f_constraints_are_updated = false;

  if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFValues ) )
   f_Observer->add_Modification( std::make_shared< FunctionMod >(
                                  this , FunctionMod::NaNshift ,
                                  Observer::par2concern( issueMod ) ) ,
                                 Observer::par2chnl( issueMod ) );
  }
 else
  set_mapping( std::move( tA ) , std::move( tb ) ,
               std::move( constraints ) , std::move( sides ) , issueMod );

 Block::deserialize( group );

}  // end( BendersBFunction::deserialize )

/*--------------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/

void BendersBFunction::set_variables( VarVector && x )
{
 if( ( ! v_A.empty() ) && ( v_A[ 0 ].size() != x.size() ) )
  throw( std::logic_error( "BendersBFunction::set_variables: matrix A has "
			   + std::to_string( v_A[ 0 ].size() ) +
			   " row(s), but x has size " +
			   std::to_string( x.size() ) ) );
 #ifndef NDEBUG
  // check that all the variables are distinct 
  if( x.size() > 1 ) {
   std::vector< Index > sorted( x.size() );
   std::iota( sorted.begin() , sorted.end() , 0 );
   std::sort( sorted.begin() , sorted.end() ,
	      [ & x ]( Index i , Index j ) {
	       return( std::less< ColVariable * >{}( x[ i ] , x[ j ] ) );
	       } );
   for( Index i = 0 ; i < x.size() - 1 ; ++i )
    if( x[ sorted[ i ] ] == x[ sorted[ i + 1 ] ] )
     throw( std::invalid_argument( "BendersBFunction::set_variables: "
				   "repeated ColVariable in x[ "
				   + std::to_string( sorted[ i ] ) +
				   " ] and x[ "
				   + std::to_string( sorted[ i + 1 ] ) + " ]"
				   ) );
   }
 #endif

 v_x = std::move( x );
 global_pool.drop_coefficients();  // the columns change
 global_pool.delete_explicit();    // and so do the no-good cuts

 f_constraints_are_updated = false;

 }  // end( BendersBFunction::set_variables )

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_par( const idx_type par , const int value ) {
 switch( par ) {
  case( intLPMaxSz ):
   if( value < 1 )
    throw( std::invalid_argument( "BendersBFunction::set_par: intLPMaxSz "
                                  "must be positive" ) );
   break;

  case( intGPMaxSz ): {
   if( value < 0 )
    throw( std::invalid_argument( "BendersBFunction::set_par: intGPMaxSz "
                                  "must be non-negative" ) );

   auto old_size = global_pool.size();

   global_pool.resize( value );

   if( f_Observer && ( decltype( old_size )( value ) < old_size ) ) {
    // The size of the global pool is being reduced. We store in "which" the
    // indices of the deleted linearizations.
    Subset which( old_size - value );
    std::iota( which.begin() , which.end() , value );
    f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
     this , C05FunctionMod::GlobalPoolRemoved , std::move( which ) , 0 ) );
   }

   return;
  }

  case( intLinComp ):
   LinComp = value;
   return;

  case( intSolverIndex ):
   // the parameters kept for the Solver are given to the new one by the
   // next compute() [see push_parameters()]
   f_inner_solver_index = value;
   forget_dual_solution();  // the dual solution is that of another Solver
   f_solver_changed = true;
   return;

  case( intNoGood ):
   if( ( value < 0 ) || ( value > 3 ) )
    throw( std::invalid_argument( "BendersBFunction::set_par: intNoGood "
                                  "must be in [ 0 , 3 ]" ) );
   f_no_good = value;
   return;
 }

 // a parameter of the Solver of the sub-Block, which a reset leaves to its
 // BlockSolverConfig [see set_ComputeConfig()]
 if( const auto ipar = inner_int_par( par ) ; ipar < Inf< idx_type >() ) {
  if( f_reset )
   return;
  if( ( par >= intLastBendersBFPar ) && ( ! get_solver() ) )
   keep_idx_par( v_pnd_int , par , int( value ) );
  else
   add_par( inner_int_name( par , ipar ) , value );
  return;
  }

 C05Function::set_par( par , value );

}  // end( BendersBFunction::set_par( int ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_par( const idx_type par , const double value ) {
 switch( par ) {
  case( dblAZeroAbs ):
  case( dblAZeroRel ):
   set_zero_threshold( par , value );
   return;
  case( dblAAccMlt ):
   AAccMlt = value;
   return;
  // given to the Solver in its units by compute(), none before they are
  // set, and a reset leaves the Solver with its own; a NaN cutoff is none
  case( dblAbsAcc ):
   f_abs_acc = f_reset ? NaNval : value;
   return;
  case( dblUpCutOff ):
   f_up_cut = f_reset ? NaNval : std::isnan( value ) ? Inf< double >()
                                                     : value;
   return;
  case( dblLwCutOff ):
   f_lw_cut = f_reset ? NaNval : std::isnan( value ) ? - Inf< double >()
                                                     : value;
   return;
  }

 if( const auto ipar = inner_dbl_par( par ) ; ipar < Inf< idx_type >() ) {
  if( f_reset )
   return;
  if( ( par >= dblLastBendersBFPar ) && ( ! get_solver() ) )
   keep_idx_par( v_pnd_dbl , par , double( value ) );
  else
   add_par( inner_dbl_name( par , ipar ) , value );
  return;
  }

 C05Function::set_par( par , value );

}  // end( BendersBFunction::set_par( double ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_par( const idx_type par , std::string && value )
{
 if( const auto ipar = inner_str_par( par ) ; ipar < Inf< idx_type >() ) {
  if( f_reset )
   return;
  if( ! get_solver() )
   keep_idx_par( v_pnd_str , par , std::move( value ) );
  else
   add_par( inner_par_name( ipar , 's' ) , std::move( value ) );
  return;
  }

 C05Function::set_par( par , std::move( value ) );
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_par( const idx_type par ,
				std::vector< int > && value )
{
 if( const auto ipar = inner_vint_par( par ) ; ipar < Inf< idx_type >() ) {
  if( f_reset )
   return;
  if( ! get_solver() )
   keep_idx_par( v_pnd_vint , par , std::move( value ) );
  else
   add_par( inner_par_name( ipar , 'I' ) , std::move( value ) );
  return;
  }

 C05Function::set_par( par , std::move( value ) );
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_par( const idx_type par ,
				std::vector< double > && value )
{
 if( const auto ipar = inner_vdbl_par( par ) ; ipar < Inf< idx_type >() ) {
  if( f_reset )
   return;
  if( ! get_solver() )
   keep_idx_par( v_pnd_vdbl , par , std::move( value ) );
  else
   add_par( inner_par_name( ipar , 'D' ) , std::move( value ) );
  return;
  }

 C05Function::set_par( par , std::move( value ) );
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_par( const idx_type par ,
				std::vector< std::string > && value )
{
 if( const auto ipar = inner_vstr_par( par ) ; ipar < Inf< idx_type >() ) {
  if( f_reset )
   return;
  if( ! get_solver() )
   keep_idx_par( v_pnd_vstr , par , std::move( value ) );
  else
   add_par( inner_par_name( ipar , 'S' ) , std::move( value ) );
  return;
  }

 C05Function::set_par( par , std::move( value ) );
 }

/*--------------------------------------------------------------------------*/
/*------------------- METHODS FOR HANDLING THE PARAMETERS ------------------*/
/*--------------------------------------------------------------------------*/

ThinComputeInterface::idx_type
BendersBFunction::inner_int_par( idx_type par )
{
 if( par < intLastAlgParTCI )
  return( par );
 if( par == intLPMaxSz )
  return( CDASolver::intMaxDSol );
 if( ( par >= intLastBendersBFPar ) && ( par < Inf< idx_type >() ) )
  return( par - intLastBendersBFPar + Solver::intLastAlgPar );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type
BendersBFunction::inner_dbl_par( idx_type par )
{
 if( par < dblLastAlgParTCI )
  return( par );
 switch( par ) {
  case( dblRelAcc ):  return( Solver::dblRelAcc );
  case( dblRAccLin ): return( CDASolver::dblRAccDSol );
  case( dblAAccLin ): return( CDASolver::dblAAccDSol );
  }
 if( ( par >= dblLastBendersBFPar ) && ( par < Inf< idx_type >() ) )
  return( par - dblLastBendersBFPar + Solver::dblLastAlgPar );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type
BendersBFunction::inner_str_par( idx_type par )
{
 if( ( par >= strLastParC05F ) && ( par < Inf< idx_type >() ) )
  return( par - strLastParC05F + Solver::strLastAlgPar );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type
BendersBFunction::inner_vint_par( idx_type par )
{
 if( ( par >= vintLastParC05F ) && ( par < Inf< idx_type >() ) )
  return( par - vintLastParC05F + Solver::vintLastAlgPar );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type
BendersBFunction::inner_vdbl_par( idx_type par )
{
 if( ( par >= vdblLastParC05F ) && ( par < Inf< idx_type >() ) )
  return( par - vdblLastParC05F + Solver::vdblLastAlgPar );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type
BendersBFunction::inner_vstr_par( idx_type par )
{
 if( ( par >= vstrLastParC05F ) && ( par < Inf< idx_type >() ) )
  return( par - vstrLastParC05F + Solver::vstrLastAlgPar );
 return( Inf< idx_type >() );
 }

/*--------------------------------------------------------------------------*/

std::string BendersBFunction::inner_int_name( idx_type par ,
					      idx_type ipar ) const
{
 if( par < intLastAlgParTCI )
  return( C05Function::int_par_idx2str( par ) );
 if( par == intLPMaxSz )
  return( "intMaxDSol" );
 return( inner_par_name( ipar , 'i' ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

std::string BendersBFunction::inner_dbl_name( idx_type par ,
					      idx_type ipar ) const
{
 if( par < dblLastAlgParTCI )
  return( C05Function::dbl_par_idx2str( par ) );
 switch( par ) {
  case( dblRelAcc ):  return( "dblRelAcc" );
  case( dblRAccLin ): return( "dblRAccDSol" );
  case( dblAAccLin ): return( "dblAAccDSol" );
  }
 return( inner_par_name( ipar , 'd' ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

std::string BendersBFunction::inner_par_name( idx_type ipar , char type )
 const
{
 const auto solver = get_solver();
 if( ! solver )
  throw( std::invalid_argument( "BendersBFunction::set_par: the parameter "
				"is one of the Solver of the sub-Block, which "
				"has none" ) );
 switch( type ) {
  case( 'i' ): return( solver->int_par_idx2str( ipar ) );
  case( 'd' ): return( solver->dbl_par_idx2str( ipar ) );
  case( 's' ): return( solver->str_par_idx2str( ipar ) );
  case( 'I' ): return( solver->vint_par_idx2str( ipar ) );
  case( 'D' ): return( solver->vdbl_par_idx2str( ipar ) );
  }
 return( solver->vstr_par_idx2str( ipar ) );
 }

/*--------------------------------------------------------------------------*/
/* The number of the parameters of each type grows with those that the
 * :Solver of the sub-Block adds to the ones of Solver. */

ThinComputeInterface::idx_type BendersBFunction::get_num_int_par( void )
 const
{
 const auto solver = get_solver();
 if( solver && ( solver->get_num_int_par() > Solver::intLastAlgPar ) )
  return( solver->get_num_int_par() - Solver::intLastAlgPar +
	  intLastBendersBFPar );
 return( intLastBendersBFPar );
 }

ThinComputeInterface::idx_type BendersBFunction::get_num_dbl_par( void )
 const
{
 const auto solver = get_solver();
 if( solver && ( solver->get_num_dbl_par() > Solver::dblLastAlgPar ) )
  return( solver->get_num_dbl_par() - Solver::dblLastAlgPar +
	  dblLastBendersBFPar );
 return( dblLastBendersBFPar );
 }

ThinComputeInterface::idx_type BendersBFunction::get_num_str_par( void )
 const
{
 const auto solver = get_solver();
 if( solver && ( solver->get_num_str_par() > Solver::strLastAlgPar ) )
  return( solver->get_num_str_par() - Solver::strLastAlgPar +
	  strLastParC05F );
 return( strLastParC05F );
 }

ThinComputeInterface::idx_type BendersBFunction::get_num_vint_par( void )
 const
{
 const auto solver = get_solver();
 if( solver && ( solver->get_num_vint_par() > Solver::vintLastAlgPar ) )
  return( solver->get_num_vint_par() - Solver::vintLastAlgPar +
	  vintLastParC05F );
 return( vintLastParC05F );
 }

ThinComputeInterface::idx_type BendersBFunction::get_num_vdbl_par( void )
 const
{
 const auto solver = get_solver();
 if( solver && ( solver->get_num_vdbl_par() > Solver::vdblLastAlgPar ) )
  return( solver->get_num_vdbl_par() - Solver::vdblLastAlgPar +
	  vdblLastParC05F );
 return( vdblLastParC05F );
 }

ThinComputeInterface::idx_type BendersBFunction::get_num_vstr_par( void )
 const
{
 const auto solver = get_solver();
 if( solver && ( solver->get_num_vstr_par() > Solver::vstrLastAlgPar ) )
  return( solver->get_num_vstr_par() - Solver::vstrLastAlgPar +
	  vstrLastParC05F );
 return( vstrLastParC05F );
 }

/*--------------------------------------------------------------------------*/
/* A parameter of the Solver of the sub-Block is the value it has been given,
 * kept in f_CC, or else that of the Solver, or else the default; the name
 * of one of the :Solver itself is known only with the Solver, and those of
 * CDASolver are the default with a Solver that is not one. */

int BendersBFunction::get_int_par( idx_type par ) const
{
 switch( par ) {
  case( intGPMaxSz ):     return( global_pool.size() );
  case( intLinComp ):     return( LinComp );
  case( intSolverIndex ): return( f_inner_solver_index );
  case( intNoGood ):      return( f_no_good );
  }

 if( const auto ipar = inner_int_par( par ) ; ipar < Inf< idx_type >() ) {
  if( const auto v = find_par( v_pnd_int , par ) )
   return( *v );
  const auto solver = get_solver();
  if( ( ! solver ) && ( par >= intLastBendersBFPar ) )
   return( get_dflt_int_par( par ) );
  if( ( par == intLPMaxSz ) && solver && ( ! get_solver< CDASolver >() ) )
   return( get_dflt_int_par( par ) );
  if( const auto v = find_par( f_CC.int_pars , inner_int_name( par , ipar ) ) )
   return( *v );
  return( solver ? solver->get_int_par( ipar ) : get_dflt_int_par( par ) );
  }

 return( C05Function::get_int_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

double BendersBFunction::get_dbl_par( idx_type par ) const
{
 // the accuracy and the cutoffs as they have been given, or else those of
 // the Solver in the units of this BendersBFunction, or else the default
 const auto scaled = [ this , par ]( double given ) -> double {
  if( ! std::isnan( given ) )
   return( given );
  const auto solver = get_solver();
  const auto w = inner_weight();
  if( ( ! solver ) || ( w == 0 ) )
   return( get_dflt_dbl_par( par ) );
  if( par == dblAbsAcc )
   return( std::abs( w ) * solver->get_dbl_par( Solver::dblAbsAcc ) );
  return( w * solver->get_dbl_par( ( ( par == dblUpCutOff ) == ( w > 0 ) ) ?
				   Solver::dblUpCutOff :
				   Solver::dblLwCutOff ) );
  };

 switch( par ) {
  case( dblAAccMlt ):  return( AAccMlt );
  case( dblAZeroAbs ): return( AZeroAbs );
  case( dblAZeroRel ): return( AZeroRel );
  case( dblAbsAcc ):   return( scaled( f_abs_acc ) );
  case( dblUpCutOff ): return( scaled( f_up_cut ) );
  case( dblLwCutOff ): return( scaled( f_lw_cut ) );
  }

 if( const auto ipar = inner_dbl_par( par ) ; ipar < Inf< idx_type >() ) {
  if( const auto v = find_par( v_pnd_dbl , par ) )
   return( *v );
  const auto solver = get_solver();
  if( ( ! solver ) && ( par >= dblLastBendersBFPar ) )
   return( get_dflt_dbl_par( par ) );
  if( ( ( par == dblRAccLin ) || ( par == dblAAccLin ) ) && solver &&
      ( ! get_solver< CDASolver >() ) )
   return( get_dflt_dbl_par( par ) );
  if( const auto v = find_par( f_CC.dbl_pars , inner_dbl_name( par , ipar ) ) )
   return( *v );
  return( solver ? solver->get_dbl_par( ipar ) : get_dflt_dbl_par( par ) );
  }

 return( C05Function::get_dbl_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::string & BendersBFunction::get_str_par( idx_type par ) const
{
 if( const auto ipar = inner_str_par( par ) ; ipar < Inf< idx_type >() ) {
  if( const auto v = find_par( v_pnd_str , par ) )
   return( *v );
  const auto solver = get_solver();
  if( ! solver )
   return( get_dflt_str_par( par ) );
  if( const auto v = find_par( f_CC.str_pars , inner_par_name( ipar , 's' ) ) )
   return( *v );
  return( solver->get_str_par( ipar ) );
  }

 return( C05Function::get_str_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::vector< int > & BendersBFunction::get_vint_par( idx_type par )
 const
{
 if( const auto ipar = inner_vint_par( par ) ; ipar < Inf< idx_type >() ) {
  if( const auto v = find_par( v_pnd_vint , par ) )
   return( *v );
  const auto solver = get_solver();
  if( ! solver )
   return( get_dflt_vint_par( par ) );
  if( const auto v = find_par( f_CC.vint_pars ,
			       inner_par_name( ipar , 'I' ) ) )
   return( *v );
  return( solver->get_vint_par( ipar ) );
  }

 return( C05Function::get_vint_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::vector< double > & BendersBFunction::get_vdbl_par( idx_type par )
 const
{
 if( const auto ipar = inner_vdbl_par( par ) ; ipar < Inf< idx_type >() ) {
  if( const auto v = find_par( v_pnd_vdbl , par ) )
   return( *v );
  const auto solver = get_solver();
  if( ! solver )
   return( get_dflt_vdbl_par( par ) );
  if( const auto v = find_par( f_CC.vdbl_pars ,
			       inner_par_name( ipar , 'D' ) ) )
   return( *v );
  return( solver->get_vdbl_par( ipar ) );
  }

 return( C05Function::get_vdbl_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::vector< std::string > & BendersBFunction::get_vstr_par(
						     idx_type par ) const
{
 if( const auto ipar = inner_vstr_par( par ) ; ipar < Inf< idx_type >() ) {
  if( const auto v = find_par( v_pnd_vstr , par ) )
   return( *v );
  const auto solver = get_solver();
  if( ! solver )
   return( get_dflt_vstr_par( par ) );
  if( const auto v = find_par( f_CC.vstr_pars ,
			       inner_par_name( ipar , 'S' ) ) )
   return( *v );
  return( solver->get_vstr_par( ipar ) );
  }

 return( C05Function::get_vstr_par( par ) );
 }

/*--------------------------------------------------------------------------*/
/* The default of a parameter of the Solver of the sub-Block is that of the
 * Solver, if there is one: the one it has before being given anything, by
 * its BlockSolverConfig or by this BendersBFunction. */

int BendersBFunction::get_dflt_int_par( idx_type par ) const
{
 switch( par ) {
  case( intLinComp ):     return( 7 );
  case( intSolverIndex ): return( 0 );
  case( intNoGood ):      return( 2 );
  }
 if( const auto ipar = inner_int_par( par ) ; ipar < Inf< idx_type >() )
  if( const auto solver = get_solver() ;
      solver && ( ( par != intLPMaxSz ) || get_solver< CDASolver >() ) )
   return( solver->get_dflt_int_par( ipar ) );
 return( C05Function::get_dflt_int_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

double BendersBFunction::get_dflt_dbl_par( idx_type par ) const
{
 if( ( par == dblAZeroAbs ) || ( par == dblAZeroRel ) )
  return( 0 );
 if( const auto ipar = inner_dbl_par( par ) ; ipar < Inf< idx_type >() )
  if( const auto solver = get_solver() ;
      solver && ( ( ( par != dblRAccLin ) && ( par != dblAAccLin ) ) ||
		  get_solver< CDASolver >() ) )
   return( solver->get_dflt_dbl_par( ipar ) );
 return( C05Function::get_dflt_dbl_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::string & BendersBFunction::get_dflt_str_par( idx_type par ) const
{
 if( const auto ipar = inner_str_par( par ) ; ipar < Inf< idx_type >() )
  if( const auto solver = get_solver() )
   return( solver->get_dflt_str_par( ipar ) );
 return( C05Function::get_dflt_str_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::vector< int > & BendersBFunction::get_dflt_vint_par(
						     idx_type par ) const
{
 if( const auto ipar = inner_vint_par( par ) ; ipar < Inf< idx_type >() )
  if( const auto solver = get_solver() )
   return( solver->get_dflt_vint_par( ipar ) );
 return( C05Function::get_dflt_vint_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::vector< double > & BendersBFunction::get_dflt_vdbl_par(
						     idx_type par ) const
{
 if( const auto ipar = inner_vdbl_par( par ) ; ipar < Inf< idx_type >() )
  if( const auto solver = get_solver() )
   return( solver->get_dflt_vdbl_par( ipar ) );
 return( C05Function::get_dflt_vdbl_par( par ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::vector< std::string > & BendersBFunction::get_dflt_vstr_par(
						     idx_type par ) const
{
 if( const auto ipar = inner_vstr_par( par ) ; ipar < Inf< idx_type >() )
  if( const auto solver = get_solver() )
   return( solver->get_dflt_vstr_par( ipar ) );
 return( C05Function::get_dflt_vstr_par( par ) );
 }

/*--------------------------------------------------------------------------*/
/* A name that is neither one of the BendersBFunction nor one of C05Function
 * (those of ThinComputeInterface included) is looked for among those that
 * the :Solver of the sub-Block adds to the ones of Solver, whose index is
 * translated [see set_par()]. */

ThinComputeInterface::idx_type BendersBFunction::int_par_str2idx(
					const std::string & name ) const
{
 if( name == "intLinComp" )
  return( intLinComp );
 if( name == "intSolverIndex" )
  return( intSolverIndex );
 if( name == "intNoGood" )
  return( intNoGood );
 if( const auto par = C05Function::int_par_str2idx( name ) ;
     par < Inf< idx_type >() )
  return( par );
 if( const auto solver = get_solver() )
  if( const auto ipar = solver->int_par_str2idx( name ) ;
      ( ipar >= Solver::intLastAlgPar ) && ( ipar < Inf< idx_type >() ) )
   return( ipar - Solver::intLastAlgPar + intLastBendersBFPar );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type BendersBFunction::dbl_par_str2idx(
					const std::string & name ) const
{
 if( name == "dblAZeroAbs" )
  return( dblAZeroAbs );
 if( name == "dblAZeroRel" )
  return( dblAZeroRel );
 if( const auto par = C05Function::dbl_par_str2idx( name ) ;
     par < Inf< idx_type >() )
  return( par );
 if( const auto solver = get_solver() )
  if( const auto ipar = solver->dbl_par_str2idx( name ) ;
      ( ipar >= Solver::dblLastAlgPar ) && ( ipar < Inf< idx_type >() ) )
   return( ipar - Solver::dblLastAlgPar + dblLastBendersBFPar );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type BendersBFunction::str_par_str2idx(
					const std::string & name ) const
{
 if( const auto par = C05Function::str_par_str2idx( name ) ;
     par < Inf< idx_type >() )
  return( par );
 if( const auto solver = get_solver() )
  if( const auto ipar = solver->str_par_str2idx( name ) ;
      ( ipar >= Solver::strLastAlgPar ) && ( ipar < Inf< idx_type >() ) )
   return( ipar - Solver::strLastAlgPar + strLastParC05F );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type BendersBFunction::vint_par_str2idx(
					const std::string & name ) const
{
 if( const auto par = C05Function::vint_par_str2idx( name ) ;
     par < Inf< idx_type >() )
  return( par );
 if( const auto solver = get_solver() )
  if( const auto ipar = solver->vint_par_str2idx( name ) ;
      ( ipar >= Solver::vintLastAlgPar ) && ( ipar < Inf< idx_type >() ) )
   return( ipar - Solver::vintLastAlgPar + vintLastParC05F );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type BendersBFunction::vdbl_par_str2idx(
					const std::string & name ) const
{
 if( const auto par = C05Function::vdbl_par_str2idx( name ) ;
     par < Inf< idx_type >() )
  return( par );
 if( const auto solver = get_solver() )
  if( const auto ipar = solver->vdbl_par_str2idx( name ) ;
      ( ipar >= Solver::vdblLastAlgPar ) && ( ipar < Inf< idx_type >() ) )
   return( ipar - Solver::vdblLastAlgPar + vdblLastParC05F );
 return( Inf< idx_type >() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

ThinComputeInterface::idx_type BendersBFunction::vstr_par_str2idx(
					const std::string & name ) const
{
 if( const auto par = C05Function::vstr_par_str2idx( name ) ;
     par < Inf< idx_type >() )
  return( par );
 if( const auto solver = get_solver() )
  if( const auto ipar = solver->vstr_par_str2idx( name ) ;
      ( ipar >= Solver::vstrLastAlgPar ) && ( ipar < Inf< idx_type >() ) )
   return( ipar - Solver::vstrLastAlgPar + vstrLastParC05F );
 return( Inf< idx_type >() );
 }

/*--------------------------------------------------------------------------*/

const std::string & BendersBFunction::int_par_idx2str( idx_type idx ) const
{
 static const std::vector< std::string > pars =
  { "intLinComp" , "intSolverIndex" , "intNoGood" };

 if( ( idx >= intLastParC05F ) && ( idx < intLastBendersBFPar ) )
  return( pars[ idx - intLastParC05F ] );
 if( ( idx >= intLastBendersBFPar ) && ( idx < Inf< idx_type >() ) )
  if( const auto solver = get_solver() )
   return( solver->int_par_idx2str( inner_int_par( idx ) ) );
 return( C05Function::int_par_idx2str( idx ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::string & BendersBFunction::dbl_par_idx2str( idx_type idx ) const
{
 static const std::vector< std::string > pars =
  { "dblAZeroAbs" , "dblAZeroRel" };

 if( ( idx >= dblLastParC05F ) && ( idx < dblLastBendersBFPar ) )
  return( pars[ idx - dblLastParC05F ] );
 if( ( idx >= dblLastBendersBFPar ) && ( idx < Inf< idx_type >() ) )
  if( const auto solver = get_solver() )
   return( solver->dbl_par_idx2str( inner_dbl_par( idx ) ) );
 return( C05Function::dbl_par_idx2str( idx ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::string & BendersBFunction::str_par_idx2str( idx_type idx ) const
{
 if( ( idx >= strLastParC05F ) && ( idx < Inf< idx_type >() ) )
  if( const auto solver = get_solver() )
   return( solver->str_par_idx2str( inner_str_par( idx ) ) );
 return( C05Function::str_par_idx2str( idx ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::string & BendersBFunction::vint_par_idx2str( idx_type idx ) const
{
 if( ( idx >= vintLastParC05F ) && ( idx < Inf< idx_type >() ) )
  if( const auto solver = get_solver() )
   return( solver->vint_par_idx2str( inner_vint_par( idx ) ) );
 return( C05Function::vint_par_idx2str( idx ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::string & BendersBFunction::vdbl_par_idx2str( idx_type idx ) const
{
 if( ( idx >= vdblLastParC05F ) && ( idx < Inf< idx_type >() ) )
  if( const auto solver = get_solver() )
   return( solver->vdbl_par_idx2str( inner_vdbl_par( idx ) ) );
 return( C05Function::vdbl_par_idx2str( idx ) );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

const std::string & BendersBFunction::vstr_par_idx2str( idx_type idx ) const
{
 if( ( idx >= vstrLastParC05F ) && ( idx < Inf< idx_type >() ) )
  if( const auto solver = get_solver() )
   return( solver->vstr_par_idx2str( inner_vstr_par( idx ) ) );
 return( C05Function::vstr_par_idx2str( idx ) );
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::add_scaled_parameters( void )
{
 // the value of this BendersBFunction is inner_weight() times that of the
 // sub-Block, hence the absolute accuracy and the cutoffs, which are in the
 // units of the former, are divided by it for the Solver, and a negative
 // weight makes the upper cutoff the lower one and vice versa
 const auto w = inner_weight();
 if( w == 0 )
  return;
 if( ! std::isnan( f_abs_acc ) )
  add_par( "dblAbsAcc" , f_abs_acc / std::abs( w ) );
 if( std::isnan( f_up_cut ) && std::isnan( f_lw_cut ) )
  return;
 // both, so that a weight that changes sign leaves no old cutoff behind
 const double up = std::isnan( f_up_cut ) ? Inf< double >() : f_up_cut;
 const double lw = std::isnan( f_lw_cut ) ? - Inf< double >() : f_lw_cut;
 add_par( w > 0 ? "dblUpCutOff" : "dblLwCutOff" , up / w );
 add_par( w > 0 ? "dblLwCutOff" : "dblUpCutOff" , lw / w );
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::push_parameters( Solver * solver )
{
 // first those given while there was no Solver [see v_pnd_int]
 if( has_idx_pars() )
  name_idx_pars( solver );

 // the log before the parameters, which may name another one
 // [see set_inner_log()]
 if( f_inner_log_set && ( ! same_solver( solver ) ) )
  solver->set_log( f_inner_log );

 add_scaled_parameters();

 // a new Solver gets them all, the same one only what has changed: f_CC is
 // differential, so that what it does not have is left as it is
 if( f_CC_changed || ( ! same_solver( solver ) ) ) {
  if( ! f_CC.empty() )
   solver->set_ComputeConfig( & f_CC );
  f_CC_changed = false;
  }
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::name_idx_pars( Solver * solver )
{
 // moved out first, since add_par() would come back here
 auto pint = std::move( v_pnd_int );
 auto pdbl = std::move( v_pnd_dbl );
 auto pstr = std::move( v_pnd_str );
 auto pvint = std::move( v_pnd_vint );
 auto pvdbl = std::move( v_pnd_vdbl );
 auto pvstr = std::move( v_pnd_vstr );
 auto pchk = std::move( v_pnd_chk );
 clear_idx_pars();

 for( auto & [ par , value ] : pint )
  add_par( std::string( solver->int_par_idx2str( inner_int_par( par ) ) ) ,
	   value );
 for( auto & [ par , value ] : pdbl )
  add_par( std::string( solver->dbl_par_idx2str( inner_dbl_par( par ) ) ) ,
	   value );
 for( auto & [ par , value ] : pstr )
  add_par( std::string( solver->str_par_idx2str( inner_str_par( par ) ) ) ,
	   std::move( value ) );
 for( auto & [ par , value ] : pvint )
  add_par( std::string( solver->vint_par_idx2str( inner_vint_par( par ) ) ) ,
	   std::move( value ) );
 for( auto & [ par , value ] : pvdbl )
  add_par( std::string( solver->vdbl_par_idx2str( inner_vdbl_par( par ) ) ) ,
	   std::move( value ) );
 for( auto & [ par , value ] : pvstr )
  add_par( std::string( solver->vstr_par_idx2str( inner_vstr_par( par ) ) ) ,
	   std::move( value ) );

 // the names of a ComputeConfig not relaxed must be known to it
 for( const auto & [ name , kind ] : pchk ) {
  idx_type idx = Inf< idx_type >();
  switch( kind ) {
   case( par_kind::eInt ):  idx = solver->int_par_str2idx( name ); break;
   case( par_kind::eDbl ):  idx = solver->dbl_par_str2idx( name ); break;
   case( par_kind::eStr ):  idx = solver->str_par_str2idx( name ); break;
   case( par_kind::eVInt ): idx = solver->vint_par_str2idx( name ); break;
   case( par_kind::eVDbl ): idx = solver->vdbl_par_str2idx( name ); break;
   case( par_kind::eVStr ): idx = solver->vstr_par_str2idx( name ); break;
   }
  if( idx == Inf< idx_type >() )
   throw( std::invalid_argument( "BendersBFunction::name_idx_pars: invalid "
				 + std::string( par_kind_name( kind ) ) +
				 " parameter name " + name ) );
  }
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_value_estimate( double lo , double up )
{
 // in the units of the Solver, as the cutoffs [see set_par()]; with no
 // Solver, or a weight of 0, the estimate is dropped
 auto solver = get_solver();
 const auto w = inner_weight();
 if( ( ! solver ) || ( ! w ) )
  return;
 if( w > 0 )
  solver->set_value_estimate( lo / w , up / w );
 else
  solver->set_value_estimate( up / w , lo / w );

 }  // end( BendersBFunction::set_value_estimate )

/*--------------------------------------------------------------------------*/
/*--------- METHODS FOR HANDLING THE State OF THE BendersBFunction ---------*/
/*--------------------------------------------------------------------------*/

State * BendersBFunction::get_State( void ) const {
 return( new BendersBFunctionState( this ) );
}  // end( BendersBFunction::get_State )

/*--------------------------------------------------------------------------*/

void BendersBFunction::put_State( const State & state ) {

 const auto & s = dynamic_cast< const BendersBFunctionState & >( state );

 const bool global_pool_was_empty = global_pool.empty();

 global_pool.clone( s.global_pool );

 f_last_solution = Inf< Index >();  // the pool is not the one it was

 if( ! f_Observer )
  return;

 // If the global pool was not initially empty, issue a Modification telling
 // that all previous linearizations have been removed.

 if( ! global_pool_was_empty )
  f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
   this , C05FunctionMod::GlobalPoolRemoved , Subset() , 0 , 0 ) );

 // Collect the indices of all linearizations that were added and issue the
 // Modification.

 Subset added;
 added.reserve( global_pool.size() );
 for( Index i = 0 ; i < global_pool.size() ; ++i )
  if( global_pool.get_solution( i ) || global_pool.is_explicit( i ) )
   added.push_back( i );

 if( ! added.empty() )
  f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
   this , C05FunctionMod::GlobalPoolAdded , std::move( added ) , 0 , 0 ) );

}  // end( BendersBFunction::put_State )

/*--------------------------------------------------------------------------*/

void BendersBFunction::put_State( State && state ) {

 // the cast is to an lvalue reference, so that state itself is moved from
 auto & s = dynamic_cast< BendersBFunctionState & >( state );

 const bool global_pool_was_empty = global_pool.empty();

 global_pool.clone( std::move( s.global_pool ) );

 f_last_solution = Inf< Index >();  // the pool is not the one it was

 if( ! f_Observer )
  return;

 // If the global pool was not initially empty, issue a Modification telling
 // that all previous linearizations have been removed.

 if( ! global_pool_was_empty )
  f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
   this , C05FunctionMod::GlobalPoolRemoved , Subset() , 0 , 0 ) );

 // Collect the indices of all linearizations that were added and issue the
 // Modification.

 Subset added;
 added.reserve( global_pool.size() );
 for( Index i = 0 ; i < global_pool.size() ; ++i )
  if( global_pool.get_solution( i ) || global_pool.is_explicit( i ) )
   added.push_back( i );

 if( ! added.empty() )
  f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
   this , C05FunctionMod::GlobalPoolAdded , std::move( added ) , 0 , 0 ) );
}  // end( BendersBFunction::put_State )

/*--------------------------------------------------------------------------*/

void BendersBFunction::serialize_State
( netCDF::NcGroup & group , const std::string & sub_group_name ) const {

 if( ! sub_group_name.empty() ) {
  auto g = group.addGroup( sub_group_name );
  serialize_State( g );
  return;
 }

 group.putAtt( "type" , "BendersBFunctionState" );
 global_pool.serialize( group );

}  // end( BendersBFunction::serialize_State )

/*--------------------------------------------------------------------------*/
/*---- METHODS FOR HANDLING "ACTIVE" Variable IN THE BendersBFunction ------*/
/*--------------------------------------------------------------------------*/

void BendersBFunction::map_active( c_Vec_p_Var & vars , Subset & map ,
                                   const bool ordered ) const {
 if( v_x.empty() )
  return;

 if( map.size() < vars.size() )
  map.resize( vars.size() );

 if( ordered ) {
  Index found = 0;
  for( Index i = 0 ; i < v_x.size() ; ++i ) {
   auto itvi = std::lower_bound( vars.begin() , vars.end() , v_x[ i ] );
   if( itvi != vars.end() ) {
    map[ std::distance( vars.begin() , itvi ) ] = i;
    ++found;
   }
  }
  if( found < vars.size() )
   throw( std::invalid_argument( "BendersBFunction::map_active: some Variable "
                                 "is not active." ) );
 }
 else {
  auto it = map.begin();
  for( auto var : vars ) {
   auto i = this->is_active( var );
   if( i >= v_x.size() )
    throw( std::invalid_argument(
      "BendersBFunction::map_active: some Variable "
      "is not active" ) );
   *(it++) = i;
  }
 }
}  // end( BendersBFunction::map_active )

/*--------------------------------------------------------------------------*/
/*-------------- METHODS FOR MODIFYING THE BendersBFunction ----------------*/
/*--------------------------------------------------------------------------*/

void BendersBFunction::set_mapping( MultiVector && A , RealVector && b ,
                                    ConstraintVector && constraints ,
                                    ConstraintSideVector && sides ,
                                    ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;


 if( constraints.size() != b.size() )
  throw( std::invalid_argument( "BendersBFunction::set_mapping: the number of "
                                "affected constraints must be equal to the "
                                "size of b." ) );

 if( sides.size() != constraints.size() )
  throw( std::invalid_argument(
    "BendersBFunction::set_mapping: the number of "
    "affected sides must be equal to the number of "
    "affected constraints." ) );

 if( A.size() != b.size() )
  throw( std::invalid_argument( "BendersBFunction::set_mapping: A has " +
                                std::to_string( A.size() ) + " rows and b " +
                                "has " + std::to_string( b.size() ) + ", but "
                                "they must have the same number of rows." ) );
 if( ! A.empty() ) {
  if( v_x.size() != A[ 0 ].size() )
   throw( std::invalid_argument( "BendersBFunction::set_mapping: A and x must "
                                 "have the same number of columns." ) );

  const auto m = A[ 0 ].size();
  for( const auto & a : A )
   if( a.size() != m )
    throw( std::invalid_argument( "BendersBFunction::set_mapping: all rows of "
                                  "A must have the same size." ) );
 }

 for( auto & a : A )
  zero_small_entries( a );

 v_A = std::move( A );
 v_b = std::move( b );
 v_constraints = std::move( constraints );
 v_sides = std::move( sides );

 f_constraints_are_updated = false;

 // the no-good cuts are those of another function [see intNoGood]
 global_pool.delete_explicit();
 // the others are computed again out of their Solution
 global_pool.reset_linearization_constants();
 global_pool.drop_coefficients();

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 // "nuclear modification" for Function: everything changed
 f_Observer->add_Modification( std::make_shared< FunctionMod >(
                                this , FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::set_mapping )

/*--------------------------------------------------------------------------*/

void BendersBFunction::add_variables( VarVector && nx , MultiVector && nA ,
                                      ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 const auto nn = nx.size();
 if( ! nn )  // actually nothing to add
  return;    // cowardly (and silently) return

 if( ( ! nA.empty() ) && ( ! v_A.empty() ) && ( nA.size() != v_A.size() ) )
  throw( std::invalid_argument( "BendersBFunction::add_variables: current A "
                                "matrix has " + std::to_string( v_A.size() ) +
                                "row(s), but provided new columns have " +
                                std::to_string( nA.size() ) + " row(s). They "
                                "must have the same number of rows." ) );

 for( const auto & a : nA )
  if( a.size() != nn )
   throw( std::invalid_argument(
     "BendersBFunction::add_variables: all columns "
     "of nA must have the size of nx." ) );

 if( v_A.empty() )
  v_A.resize( nA.size() );

 const auto n = v_x.size();

 if( ! n ) {    // very easy case: adding to nothing
  v_x = std::move( nx );
  global_pool.drop_coefficients();  // the columns change
  assert( v_A.empty() );
  if( ! nA.empty() )
   v_A = std::move( nA );
 }
 else {         // not much more difficult: append at the end
  v_x.insert( v_x.end() , nx.begin() , nx.end() );
  global_pool.drop_coefficients();  // the columns change
  if( ! nA.empty() )
   for( Index i = 0 ; i < v_A.size() ; ++i )
    v_A[ i ].insert( v_A[ i ].end() , nA[ i ].begin() , nA[ i ].end() );
 }

 for( auto & a : v_A )  // the new entries, against the whole row
  zero_small_entries( a , n );

 f_constraints_are_updated = false;

 // a no-good cut says nothing of the new Variable [see intNoGood]
 delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFVars ) ) )
  return;  // noone is listening: all done

 Vec_p_Var vars( nn );
 std::copy( v_x.begin() + n , v_x.end() , vars.begin() );

 // now issue the C05FunctionModVarsAddd
 f_Observer->add_Modification( std::make_shared< C05FunctionModVarsAddd >(
                                         this , std::move( vars ) , n , 0 ,
                                         Observer::par2concern( issueMod ) ) ,
                                 Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::add_variables )

/*--------------------------------------------------------------------------*/

void BendersBFunction::add_variable( ColVariable * const var ,
                                     c_RealVector & Aj , ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( var == nullptr )  // actually nothing to add
  return;              // cowardly (and silently) return

 if( v_A.empty() )
  v_A.resize( Aj.size() );
 else if( ! Aj.empty() && Aj.size() != v_A.size() )
  throw( std::invalid_argument(
    "BendersBFunction::add_variable: The size of Aj"
    " must be equal to the number of rows of the A"
    " matrix." ) );

 if( ! Aj.empty() )
  for( Index j = 0 ; j < v_A.size() ; ++j ) {
   v_A[ j ].push_back( Aj[ j ] );
   zero_small_entries( v_A[ j ] , v_A[ j ].size() - 1 );
   }

 v_x.push_back( var );
 global_pool.drop_coefficients();  // the columns change

 f_constraints_are_updated = false;

 // a no-good cut says nothing of the new Variable [see intNoGood]
 delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFVars ) ) )
  return;

 // now issue the Modification
 // a Benders function is strongly quasi-additive
 f_Observer->add_Modification( std::make_shared< C05FunctionModVarsAddd >(
                                         this , Vec_p_Var( { var } ) ,
                                         v_x.size() - 1 , 0 ,
                                         Observer::par2concern( issueMod ) ) ,
                                 Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::add_variable )

/*--------------------------------------------------------------------------*/

void BendersBFunction::remove_variable( Index i , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( i >= v_x.size() )
  throw( std::logic_error( "BendersBFunction::remove_variable: invalid "
                           "Variable index " + std::to_string( i ) + "." ) );

 auto var = v_x[ i ];
 v_x.erase( v_x.begin() + i );    // erase it in v_x
 global_pool.drop_coefficients();  // the columns change
 for( auto & ai : v_A )           // erase the column in A
  ai.erase( ai.begin() + i );

 // the no-good cuts stay valid without the Variable [see intNoGood]
 global_pool.remove_coefficients( Range( i , i + 1 ) );

 f_constraints_are_updated = false;

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFVars ) ) )
  return;

 // now issue the Modification
 // a Benders function is strongly quasi-additive
 f_Observer->add_Modification( std::make_shared< C05FunctionModVarsRngd >(
                                    this , Vec_p_Var( { var } ) ,
                                    Range( i , i + 1 ) , 0 ,
                                    Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::remove_variable( index ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::remove_variables( Range range , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 range.second = std::min( range.second , Index( v_x.size() ) );
 if( range.second <= range.first )
  return;

 f_constraints_are_updated = false;

 /* A Variable that is removed is one that the function no longer depends
  * on, i.e., as if it were 0: a no-good cut stays valid without its term,
  * the cut being satisfied by any point at which it is 0 if it was 1 at the
  * point of the cut, and having its term vanish if it was 0 there [see
  * intNoGood]. */

 global_pool.remove_coefficients( range );

 if( ( range.first == 0 ) && ( range.second == Index( v_x.size() ) ) ) {
  // removing *all* Variables
  // the Variable are kept for the Modification, if any
  Vec_p_Var vars( v_x.begin() , v_x.end() );
  v_x.clear();            // clear v_x
  global_pool.drop_coefficients();  // the columns change
  for( auto & ai : v_A )  // erase all v_A
   ai.clear();

  // now issue the Modification
  // a Benders function is strongly quasi-additive
  if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFVars ) )
   f_Observer->add_Modification( std::make_shared< C05FunctionModVarsRngd >(
				      this , std::move( vars ) , range , 0 ,
				      Observer::par2concern( issueMod ) ) ,
				 Observer::par2chnl( issueMod ) );
  return;
  }

 // removing *some* Variables

 // erase the columns in v_A
 for( auto & ai : v_A )
  ai.erase( ai.begin() + range.first , ai.begin() + range.second );

 // erase the elements in v_x
 const auto strtit = v_x.begin() + range.first;
 const auto stopit = v_x.begin() + range.second;

 if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFVars ) ) {
  // somebody is there: meanwhile, prepare data for the Modification

  Vec_p_Var vars( range.second - range.first );
  std::copy( strtit , stopit , vars.begin() );
  v_x.erase( strtit , stopit );
  global_pool.drop_coefficients();  // the columns change

  // now issue the Modification
  // a Benders function is strongly quasi-additive
  f_Observer->add_Modification( std::make_shared< C05FunctionModVarsRngd >(
                                    this , std::move( vars ) , range , 0 ,
                                    Observer::par2concern( issueMod ) ) ,
                                Observer::par2chnl( issueMod ) );
 }
 else {  // noone is there: just do it
  v_x.erase( strtit , stopit );
  global_pool.drop_coefficients();  // the columns change
 }

}  // end( BendersBFunction::remove_variables( range ) )

/*--------------------------------------------------------------------------*/

template< class T >
static void compact( std::vector< T > & x ,
                     const BendersBFunction::Subset & nms )
{
 BendersBFunction::Index i = nms.front();
 auto xit = x.begin() + (i++);
 for( auto nit = ++(nms.begin()) ; nit != nms.end() ; ++i )
  if( *nit == i )
   ++nit;
  else
   *(xit++) = std::move( x[ i ] );

 for( ; i < x.size() ; ++i )
  *(xit++) = std::move( x[ i ] );

 x.resize( x.size() - nms.size() );
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::remove_variables( Subset && nms , bool ordered ,
                                         ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( nms.empty() ) {      // removing *all* Variables

  if( v_x.empty() )       // there is no Variable to be removed
   return;                // cowardly (and silently) return

  // the no-good cuts stay valid without them [see remove_variables()]
  global_pool.remove_coefficients( nms );

  // the Variable are kept for the Modification, if any
  Vec_p_Var vars( v_x.begin() , v_x.end() );
  v_x.clear();            // clear v_x
  global_pool.drop_coefficients();  // the columns change
  for( auto & ai : v_A )  // erase all v_A
   ai.clear();

  f_constraints_are_updated = false;

  // now issue the Modification: note that the subset is empty
  // a BendersBFunction is strongly quasi-additive, and nms is ordered
  if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFVars ) )
   f_Observer->add_Modification( std::make_shared< C05FunctionModVarsSbst >(
				 this , std::move( vars ) , Subset() , true ,
				 0 , Observer::par2concern( issueMod ) ) ,
				 Observer::par2chnl( issueMod ) );
  return;
 }

 // removing *some* Variables

 if( ! ordered )
  std::sort( nms.begin() , nms.end() );

 if( nms.back() >= v_x.size() )  // the last name is wrong
  throw( std::invalid_argument( "BendersBFunction::remove_variables: wrong "
                                "Variable index in the Subset nms." ) );

 for( auto & ai : v_A )          // erase the columns in A
  compact( ai , nms );

 // the no-good cuts stay valid without them [see remove_variables()]
 global_pool.remove_coefficients( nms );

 f_constraints_are_updated = false;

 if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFVars ) ) {
  Vec_p_Var vars( nms.size() );
  auto its = vars.begin();
  for( auto nm : nms )
   *(its++) = v_x[ nm ];

  compact( v_x , nms );

  // now issue the Modification
  // a Benders function is strongly quasi-additive, and nms is ordered
  f_Observer->add_Modification( std::make_shared< C05FunctionModVarsSbst >(
                             this , std::move( vars ) , std::move( nms ) ,
                             true , 0 , Observer::par2concern( issueMod ) ) ,
                                Observer::par2chnl( issueMod ) );
 }
 else  // noone is there: just do it
  compact( v_x , nms );

}  // end( BendersBFunction::remove_variables( subset ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::modify_rows( MultiVector && nA , c_RealVector & nb ,
                                    Range range , ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 range.second = std::min( range.second , Index( v_A.size() ) );
 if( range.second <= range.first )
  return;

 if( nb.size() != range.second - range.first )
  throw( std::invalid_argument( "BendersBFunction::modify_rows: range and nb "
                                "sizes do not match." ) );

 if( nA.size() != range.second - range.first )
  throw( std::invalid_argument( "BendersBFunction::modify_rows: range and nA "
                                "sizes do not match." ) );

 // copy rows
 for( Index i = 0 ; i < nA.size() ; ++i ) {
  if( nA[ i ].size() != v_x.size() )
   throw( std::invalid_argument( "BendersBFunction::modify_rows: given row " +
                                 std::to_string( i ) + " (associated with " +
                                 "row " + std::to_string( range.first + i ) +
                                 " of the A matrix) has wrong size." ) );

  v_A[ range.first + i ] = std::move( nA[ i ] );
  zero_small_entries( v_A[ range.first + i ] );
  v_b[ range.first + i ] = nb[ i ];
 }

 f_constraints_are_updated = false;

 // Dual solutions are still feasible. Linearizations need only to be
 // recomputed.

 delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );
 global_pool.reset_linearization_constants();
 global_pool.drop_coefficients();  // A has changed

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModRngd
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModRngd >(
                                this ,
                                C05FunctionMod::AllLinearizationChanged ,
                                BendersBFunctionMod::ModifyRows , range ,
                                Subset( {} ) , C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::modify_rows( range ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::modify_rows( MultiVector && nA , c_RealVector & nb ,
                                    Subset && rows , bool ordered ,
                                    ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( rows.empty() )  // actually nothing to modify
  return;            // cowardly (and silently) return

 if( nb.size() != rows.size() )
  throw( std::invalid_argument( "BendersBFunction::modify_rows: rows and nb "
                                "sizes do not match." ) );

 if( nA.size() != rows.size() )
  throw( std::invalid_argument( "BendersBFunction::modify_row: rows and nA "
                                "sizes do not match." ) );

 for( Index i = 0 ; i < rows.size() ; ++i ) {
  if( rows[ i ] >= v_A.size() )
   throw( std::invalid_argument( "BendersBFunction::modify_row: row " +
                                 std::to_string( rows[ i ] ) +
                                 " does not exist." ) );
  if( nA[ i ].size() != v_x.size() )
   throw( std::invalid_argument( "BendersBFunction::modify_row: given row " +
                                 std::to_string( i ) + " (associated with " +
                                 "row " + std::to_string( rows[ i ] ) +
                                 " of the A matrix) has wrong size." ) );

  v_A[ rows[ i ] ] = std::move( nA[ i ] );
  zero_small_entries( v_A[ rows[ i ] ] );
  v_b[ rows[ i ] ] = nb[ i ];
 }

 f_constraints_are_updated = false;

 // Dual solutions are still feasible. Linearizations need only to be
 // recomputed.

 delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );
 global_pool.reset_linearization_constants();
 global_pool.drop_coefficients();  // A has changed

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModSbst; note that rows is ordered
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModSbst >(
                                this ,
                                C05FunctionMod::AllLinearizationChanged ,
                                BendersBFunctionMod::ModifyRows ,
                                std::move( rows ) , ordered ,
                                Subset( {} ) , C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::modify_rows( subset ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::modify_row( c_Index i , RealVector && Ai ,
                                   c_FunctionValue bi ,
                                   ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( i >= v_A.size() )
  throw( std::invalid_argument( "BendersBFunction::modify_row: row " +
                                std::to_string( i ) + " does not exist." ) );

 if( Ai.size() != v_x.size() )
  throw( std::invalid_argument( "BendersBFunction::modify_row: given row has "
                                "size different from that of x." ) );

 // actually change things
 v_A[ i ] = std::move( Ai );
 zero_small_entries( v_A[ i ] );
 v_b[ i ] = bi;

 f_constraints_are_updated = false;

 // Dual solutions are still feasible. Linearizations need only to be
 // recomputed.

 delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );
 global_pool.reset_linearization_constants();
 global_pool.drop_coefficients();  // A has changed

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModRngd
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModRngd >(
                                this ,
                                C05FunctionMod::AllLinearizationChanged ,
                                BendersBFunctionMod::ModifyRows ,
                                Range( i , i + 1 ) , Subset( {} ) ,
                                C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::modify_row )

/*--------------------------------------------------------------------------*/

void BendersBFunction::modify_constants( MF_dbl_sp nb , Range range ,
					 c_ModParam issuePMod ,
					 c_ModParam issueAMod ) {
 if( ! Observer::not_dry_run( issueAMod ) )  // a dry run changes nothing
  return;

 range.second = std::min( range.second , Index( v_b.size() ) );
 if( range.second <= range.first )
  return;

 if( nb.size() < range.second - range.first )
  throw( std::invalid_argument( "BendersBFunction::modify_constants: the "
                                "span is shorter than the Range" ) );

 bool changed = false;
 for( Index i = 0 ; i < range.second - range.first ; ++i ) {
  const auto new_b = nb[ i ];
  if( v_b[ range.first + i ] != new_b ) {
   v_b[ range.first + i ] = new_b;
   changed = true;
  }
 }

 if( ! changed )
  return;

 f_constraints_are_updated = false;

 // Dual solutions are still feasible. The g part of the linearizations are
 // still valid and only the linearization constants must be recomputed.

 delete_explicit_linearizations( issueAMod , Observer::par2chnl( issueAMod ) );
 global_pool.reset_linearization_constants();

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueAMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModRngd
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModRngd >(
                                this , C05FunctionMod::AlphaChanged ,
                                BendersBFunctionMod::ModifyCnst ,
                                range , Subset( {} ) ,
                                C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueAMod ) ) ,
                               Observer::par2chnl( issueAMod ) );

}  // end( BendersBFunction::modify_constants( range ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::modify_constants( c_RealVector & nb , Range range ,
                                         ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 modify_constants( MF_dbl_sp( nb ) , range , issueMod , issueMod );
}  // end( BendersBFunction::modify_constants( range ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::modify_constants( MF_dbl_sp nb , Subset && rows ,
					 const bool ordered ,
					 c_ModParam issuePMod ,
					 c_ModParam issueAMod )
{
 if( ! Observer::not_dry_run( issueAMod ) )  // a dry run changes nothing
  return;

 if( rows.empty() )  // actually nothing to modify
  return;            // cowardly (and silently) return

 if( nb.size() < rows.size() )
  throw( std::invalid_argument( "BendersBFunction::modify_constants: the "
                                "span is shorter than the Subset" ) );

 for( const auto i : rows )
  if( i >= v_A.size() )
   throw( std::invalid_argument( "BendersBFunction::modify_constants: row " +
                                 std::to_string( i ) + " does not exist." ) );

 bool changed = false;
 for( Index i = 0 ; i < rows.size() ; ++i ) {
  const auto new_b = nb[ i ];
  if( v_b[ rows[ i ] ] != new_b ) {
   v_b[ rows[ i ] ] = new_b;
   changed = true;
  }
 }

 if( ! changed )
  return;

 f_constraints_are_updated = false;

 // Dual solutions are still feasible. The g part of the linearizations are
 // still valid and only the linearization constants must be recomputed.

 delete_explicit_linearizations( issueAMod , Observer::par2chnl( issueAMod ) );
 global_pool.reset_linearization_constants();

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueAMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModSbst: note that ordered is unmodified
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModSbst >(
                                this , C05FunctionMod::AlphaChanged ,
                                BendersBFunctionMod::ModifyCnst ,
                                std::move( rows ) , ordered ,
                                Subset( {} ) ,
                                C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueAMod ) ) ,
                               Observer::par2chnl( issueAMod ) );

}  // end( BendersBFunction::modify_constants )

/*--------------------------------------------------------------------------*/

void BendersBFunction::modify_constants( c_RealVector & nb , Subset && rows ,
					 bool ordered , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 modify_constants( MF_dbl_sp( nb ) , std::move( rows ) , ordered ,
                   issueMod , issueMod );
}  // end( BendersBFunction::modify_constants )

/*--------------------------------------------------------------------------*/

void BendersBFunction::modify_constant( c_Index i , c_FunctionValue bi ,
                                        ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( i >= v_A.size() )
  throw( std::invalid_argument( "BendersBFunction::modify_constant: row " +
                                std::to_string( i ) + " does not exist." ) );

 if( bi == v_b[ i ] )  // actually nothing is changing
  return;              // cowardly (and silently) return

 // actually change the constant
 v_b[ i ] = bi;

 f_constraints_are_updated = false;

 // Dual solutions are still feasible. The g part of the linearizations are
 // still valid and only the linearization constants must be recomputed.

 delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );
 global_pool.reset_linearization_constants();

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModRngd
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModRngd >(
                                this , C05FunctionMod::AlphaChanged ,
                                BendersBFunctionMod::ModifyCnst ,
                                Range( i , i + 1 ) ,
                                Subset( {} ) ,
                                C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::modify_constant )

/*--------------------------------------------------------------------------*/

void BendersBFunction::add_rows( MultiVector && nA , c_RealVector & nb ,
                                 const ConstraintVector & nc ,
                                 const ConstraintSideVector & ns ,
                                 ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 const auto k = nA.size();
 if( k != nb.size() )
  throw( std::invalid_argument( "BendersBFunction::add_rows: nA and nb must "
                                "have the same size." ) );

 if( ns.size() != nc.size() )
  throw( std::invalid_argument( "BendersBFunction::add_rows: nc and ns must "
                                "have the same size." ) );

 if( k != nc.size() )
  throw( std::invalid_argument( "BendersBFunction::add_rows: nA and nc must "
                                "have the same size." ) );

 const auto n = v_x.size();
 for( const auto & a : nA )
  if( a.size() != n )
   throw( std::invalid_argument( "BendersBFunction::add_rows: some row of nA "
                                 "has a wrong size." ) );

 for( const auto & c : nc )
  if( c == nullptr )
   throw( std::invalid_argument( "BendersBFunction::add_rows: the pointer to "
                                 "the RowConstraint must be non-null." ) );

 for( auto & a : nA )
  zero_small_entries( a );

 v_A.insert( v_A.end() , std::make_move_iterator( nA.begin() ) ,
                         std::make_move_iterator( nA.end() ) );

 v_b.insert( v_b.end() , nb.begin(), nb.end() );

 add_constraints( nc );

 v_sides.insert( v_sides.end() , ns.begin(), ns.end() );

 f_constraints_are_updated = false;

 // Dual solutions are still feasible. Linearizations need only to be
 // recomputed.

 auto mod_type = C05FunctionMod::AllLinearizationChanged;
 if( std::all_of( nb.cbegin(), nb.cend(),
                  []( FunctionValue i ) {
                   return( i == FunctionValue( 0 ) ); } ) ) {
  // The new part nb of b is zero. So, the linearization constants (alpha) do
  // not change.
  mod_type = C05FunctionMod::AllEntriesChanged;
 }
 else {
  delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );
  global_pool.reset_linearization_constants();
  global_pool.drop_coefficients();  // A has changed
 }

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModAddd

 f_Observer->add_Modification( std::make_shared< BendersBFunctionModAddd >(
                                this , mod_type , k ,
                                C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::add_rows )

/*--------------------------------------------------------------------------*/

void BendersBFunction::add_row( RealVector && Ai , FunctionValue bi ,
                                RowConstraint * ci , ConstraintSide si ,
                                ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( Ai.size() != v_x.size() )
  throw( std::invalid_argument( "BendersBFunction::add_row: given row Ai "
                                "has wrong size." ) );

 if( ci == nullptr )
  throw( std::invalid_argument( "BendersBFunction::add_row: the pointer to "
                                "the RowConstraint must be non-null." ) );

 zero_small_entries( Ai );
 v_A.push_back( std::move( Ai ) );
 v_b.push_back( bi );
 v_sides.push_back( si );
 add_constraint( ci );

 f_constraints_are_updated = false;

 // Dual solutions are still feasible. Linearizations need only to be
 // recomputed.

 auto mod_type = C05FunctionMod::AllLinearizationChanged;
 if( bi == FunctionValue( 0 ) ) {
  // The new entry bi of b is zero. So, the linearization constants (alpha) do
  // not change.
  mod_type = C05FunctionMod::AllEntriesChanged;
 }
 else {
  delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );
  global_pool.reset_linearization_constants();
  global_pool.drop_coefficients();  // A has changed
 }

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModAddd
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModAddd >(
                                this , mod_type , 1 ,
                                C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::add_row )

/*--------------------------------------------------------------------------*/

void BendersBFunction::delete_rows( Range range , ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 range.second = std::min( range.second , Index( v_b.size() ) );
 if( range.second <= range.first )
  return;

 if( range.second - range.first == 1 ) {
  delete_row( range.first , issueMod );
  return;
 }

 // Dual solutions are still feasible. Linearizations need only to be
 // recomputed.

 auto mod_type = C05FunctionMod::AllLinearizationChanged;
 if( std::all_of( v_b.cbegin() + range.first , v_b.cbegin() + range.second ,
                  []( FunctionValue i ) {
                   return( i == FunctionValue( 0 ) ); } ) ) {
  // The entries of b to be deleted are all zero. So, the linearization
  // constants (alpha) do not change.
  mod_type = C05FunctionMod::AllEntriesChanged;
 }
 else {
  delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );
  global_pool.reset_linearization_constants();
 }
 global_pool.drop_coefficients();  // the rows of A change

 v_A.erase( v_A.begin() + range.first , range.second < v_A.size() ?
                                        v_A.begin() + range.second :
                                        v_A.end() );

 v_b.erase( v_b.begin() + range.first , v_b.begin() + range.second );

 remove_constraints( range );

 v_sides.erase( v_sides.begin() + range.first ,
                v_sides.begin() + range.second );

 f_constraints_are_updated = false;

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModRngd
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModRngd >(
                                this , mod_type ,
                                BendersBFunctionMod::DeleteRows , range ,
                                Subset( {} ) , C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::delete_rows( range ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::delete_rows( Subset && rows , bool ordered ,
                                    ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( rows.empty() )  // actually nothing to remove
  return;            // cowardly (and silently) returning

 if( rows.size() == 1 ) {
  delete_row( rows.front() , issueMod );
  return;
 }

 if( ! ordered )
  std::sort( rows.begin() , rows.end() );

 if( rows.back() >= v_b.size() )
  throw( std::invalid_argument( "BendersBFunction::delete_rows: given row "
                                "index " + std::to_string( rows.back() ) +
                                " does not exist." ) );

 // Dual solutions are still feasible. Linearizations need only to be
 // recomputed.

 auto mod_type = C05FunctionMod::AllEntriesChanged;

 // mark stuff to be killed in v_b[]
 for( auto idx : rows ) {
  if( v_b[ idx ] != FunctionValue( 0 ) )
    mod_type = C05FunctionMod::AllLinearizationChanged;

  v_b[ idx ] = std::numeric_limits< FunctionValue >::quiet_NaN();
  v_constraints[ idx ] = nullptr;
  v_sides[ idx ] = ConstraintSide::eNone;
 }

 // kill stuff in v_A[]: the rows are found by position, since with no
 // active Variable every row of A is empty
 {
  auto rit = rows.begin();
  Index k = rows.front();
  for( Index i = rows.front() ; i < v_A.size() ; ++i ) {
   if( ( rit != rows.end() ) && ( *rit == i ) ) {
    while( ( rit != rows.end() ) && ( *rit == i ) )  // repeated indices
     ++rit;
    continue;
    }
   if( k != i )
    v_A[ k ] = std::move( v_A[ i ] );
   ++k;
   }
  v_A.resize( k );
 }

 // kill stuff in v_b[]
 v_b.erase( std::remove_if( v_b.begin() + rows.front() , v_b.end() ,
                            []( FunctionValue bi ) {
                             return( std::isnan( bi ) ); } ) ,
            v_b.end() );

 // kill stuff in v_constraints[]
 remove_constraints( rows );

 // kill stuff in v_sides[]
 v_sides.erase
  ( std::remove_if( v_sides.begin() + rows.front() , v_sides.end() ,
                    []( ConstraintSide si ) {
                     return( si == ConstraintSide::eNone ); } ) ,
    v_sides.end() );

 if( mod_type == C05FunctionMod::AllLinearizationChanged ) {
  delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );
  global_pool.reset_linearization_constants();
  }
 global_pool.drop_coefficients();  // the rows of A change

 f_constraints_are_updated = false;

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModSbst; rows is ordered
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModSbst >(
                                this , mod_type ,
                                BendersBFunctionMod::DeleteRows ,
                                std::move( rows ) , true , Subset( {} ) ,
                                C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::delete_rows( subset ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::delete_row( c_Index i , ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( i >= v_b.size() )
  throw( std::invalid_argument( "BendersBFunction::delete_row: given row " +
                                std::to_string( i ) + " does not exist." ) );

 // Dual solutions are still feasible. Linearizations need only to be
 // recomputed.

 auto mod_type = C05FunctionMod::AllLinearizationChanged;
 if( v_b[ i ] == FunctionValue( 0 ) ) {
  // The i-th entry of b is zero. So, the linearization constants (alpha) do
  // not change.
  mod_type = C05FunctionMod::AllEntriesChanged;
 }
 else {
  delete_explicit_linearizations( issueMod , Observer::par2chnl( issueMod ) );
  global_pool.reset_linearization_constants();
 }
 global_pool.drop_coefficients();  // the rows of A change

 v_A.erase( v_A.begin() + i );                     // kill i in v_A[]
 v_b.erase( v_b.begin() + i );                     // kill i in v_b[]
 remove_constraint( i );                           // kill i in v_constraints[]
 v_sides.erase( v_sides.begin() + i );             // kill i in v_sides[]

 f_constraints_are_updated = false;

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // issue the BendersBFunctionModRngd
 f_Observer->add_Modification( std::make_shared< BendersBFunctionModRngd >(
                                this , mod_type ,
                                BendersBFunctionMod::DeleteRows ,
                                Range( i , i + 1 ) , Subset( {} ) ,
                                C05FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::delete_row )

/*--------------------------------------------------------------------------*/

void BendersBFunction::delete_rows( ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 v_A.clear();   // delete original rows
 v_b.clear();
 remove_constraints();
 v_sides.clear();

 global_pool.invalidate();
 f_constraints_are_updated = false;

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 // "nuclear modification" for Function: everything changed
 f_Observer->add_Modification( std::make_shared< FunctionMod >(
                                this , FunctionMod::NaNshift ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::delete_rows( all ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_default_inner_Block_BlockConfig() {
 if( auto inner_block = get_inner_block() ) {
  auto config = new OCRBlockConfig( inner_block );
  config->clear();
  config->apply( inner_block );
  delete config;
 }
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_default_inner_Block_BlockSolverConfig() {
 unconfigure_inner_Block_Solver();
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::unconfigure_inner_Block_Solver() {
 if( auto inner_block = get_inner_block() ) {
  if( f_BSC )
   f_BSC->apply( inner_block );
  }

 delete f_BSC;
 f_BSC = nullptr;

 // a Solver registered later is a new one, even if it has the address of
 // one deleted here [see push_parameters()]
 f_last_solver = nullptr;
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_ComputeConfig( const ComputeConfig * scfg )
{
 // the Solver of the sub-Block, or its parameters, may be changed here
 f_solver_changed = true;

 // what the dual values in the sub-Block are depends on the Configuration
 // they have been asked with, which may be changed here
 forget_dual_solution();

 // first the sub-Block and its Solver, then the parameters, which may be
 // kept for the new Solver
 if( auto inner_block = get_inner_block() ) {
  if( ( ! scfg ) || ( ! scfg->f_extra_Configuration ) ) {
   if( ( ! scfg ) || ( ! scfg->diff() ) )
    set_default_inner_Block_configuration();
   }
  else
   configure_inner_Block( scfg , inner_block );
  }
 else
  if( scfg && scfg->f_extra_Configuration &&
      ( ! dynamic_cast< SimpleConfiguration<
	   std::map< std::string , Configuration * > > * >(
				       scfg->f_extra_Configuration ) ) )
   throw( std::invalid_argument( "BendersBFunction::set_ComputeConfig: "
				 "invalid extra_Configuration." ) );

 // finally, the parameters of the BendersBFunction itself, as in
 // LagBFunction: last, since some of them are kept for the Solver of the
 // sub-Block, whose names need it. A reset forgets those kept, leaving the
 // Solver with the ones of its BlockSolverConfig, and sets the others to
 // their default [see f_reset]; the parameters of scfg are then set one by
 // one, by name, as ThinComputeInterface::set_ComputeConfig() does
 if( ( ! scfg ) || ( ! scfg->diff() ) ) {
  f_CC.clear();
  f_CC.set_diff( true );
  f_CC.set_relax( true );
  f_CC_changed = false;
  clear_idx_pars();
  FlagGuard reset( f_reset , true );
  ThinComputeInterface::set_ComputeConfig();
  }

 if( ! scfg )
  return;

 // a name unknown while there is no Solver may be one of its parameters,
 // and it is kept for it as one given by index [see add_par()], to be
 // checked against it if scfg is not relaxed [see v_pnd_chk]
 const auto give = [ this , scfg ]( const auto & pars , par_kind kind ) {
  for( const auto & [ name , value ] : pars ) {
   if( set_par( name , value ) )
    continue;
   if( ! get_solver() ) {
    add_par( std::string( name ) ,
	     std::decay_t< decltype( value ) >( value ) );
    if( ! scfg->relax() )
     v_pnd_chk.emplace_back( name , kind );
    }
   else if( ! scfg->relax() )
    throw( std::invalid_argument( "BendersBFunction::set_ComputeConfig: "
				  "invalid " +
				  std::string( par_kind_name( kind ) ) +
				  " parameter name " + name ) );
   }
  };

 give( scfg->int_pars , par_kind::eInt );
 give( scfg->dbl_pars , par_kind::eDbl );
 give( scfg->str_pars , par_kind::eStr );
 give( scfg->vint_pars , par_kind::eVInt );
 give( scfg->vdbl_pars , par_kind::eVDbl );
 give( scfg->vstr_pars , par_kind::eVStr );

}  // end( BendersBFunction::set_ComputeConfig )

/*--------------------------------------------------------------------------*/

void BendersBFunction::configure_inner_Block( const ComputeConfig * scfg ,
					      Block * inner_block )
{
 auto config_map = dynamic_cast
  < SimpleConfiguration< std::map< std::string , Configuration * > > * >
  ( scfg->f_extra_Configuration );

 if( ! config_map )
  // An invalid extra Configuration has not been provided.
  throw( std::invalid_argument( "BendersBFunction::set_ComputeConfig: "
                                "invalid extra_Configuration." ) );

 for( const auto & [ key , config ] : config_map->f_value ) {

  if( key == "BlockConfig" ) {
   if( ! config ) {
    if( ! scfg->diff() )
     // A BlockConfig for the inner Block was not provided. The inner Block is
     // configured to its default configuration.
     set_default_inner_Block_BlockConfig();
   }
   else if( auto block_config = dynamic_cast< BlockConfig * >( config ) )
    // A BlockConfig for the inner Block has been provided. Apply it.
    block_config->apply( inner_block );
   else
    // An invalid Configuration has been provided.
    throw( std::invalid_argument
           ( "BendersBFunction::set_ComputeConfig: the Configuration "
             "associated with key \"BlockConfig\" is not a BlockConfig." ) );
  }
  else if( key == "BlockSolverConfig" ) {
   if( ! config ) {
    if( ! scfg->diff() )
     // A BlockSolverConfig for the inner Block was not provided. The Solver
     // that this BendersBFunction has registered in the inner Block (and in
     // its sub-Block) are unregistered and deleted, any other one is left
     // alone [see unconfigure_inner_Block_Solver()].
     set_default_inner_Block_BlockSolverConfig();
   }
   else if( auto bsc = dynamic_cast< BlockSolverConfig * >( config ) ) {
    // A BlockSolverConfig for the inner Block has been provided. Apply it
    // through a private clone, which then remains, clear()-ed, as the
    // cleanup object: having done the apply() itself, it records the
    // registered Solver and its cleared apply() removes exactly them
    // [see BlockSolverConfig::apply()]
    unconfigure_inner_Block_Solver();   // clean up for the new arrival
    f_BSC = bsc->clone();
    f_BSC->apply( inner_block );
    f_BSC->clear();
    }
   else
    // An invalid Configuration has been provided.
    throw( std::invalid_argument
           ( "BendersBFunction::set_ComputeConfig: the Configuration "
             "associated with key \"BlockSolverConfig\" is not a "
             "BlockSolverConfig." ) );
  }
  else if( key == "get_dual_solution" ) {
   delete f_get_dual_solution_config;
   f_get_dual_solution_config = config->clone();
  }
  else if( key == "get_dual_direction" ) {
   delete f_get_dual_direction_config;
   f_get_dual_direction_config = config->clone();
  }
  else if( key == "get_dual" ) {
   delete f_get_dual_solution_config;
   delete f_get_dual_direction_config;
   f_get_dual_solution_config = config->clone();
   f_get_dual_direction_config = config->clone();
  }
  else if( key == "get_dual_solution_partial" ) {
   delete f_get_dual_solution_partial_config;
   f_get_dual_solution_partial_config = config->clone();
  }
  else if( key == "get_dual_direction_partial" ) {
   delete f_get_dual_direction_partial_config;
   f_get_dual_direction_partial_config = config->clone();
  }
  else if( key == "get_dual_partial" ) {
   delete f_get_dual_solution_partial_config;
   delete f_get_dual_direction_partial_config;
   f_get_dual_solution_partial_config = config->clone();
   f_get_dual_direction_partial_config = config->clone();
  }
  else {
   // An invalid key has been provided.
   throw( std::invalid_argument( "BendersBFunction::set_ComputeConfig: "
                                 "invalid key: " + key ) );
  }
 }
}  // end( BendersBFunction::configure_inner_Block )

/*--------------------------------------------------------------------------*/
/*-------------------- Methods for handling Modification -------------------*/
/*--------------------------------------------------------------------------*/

void BendersBFunction::add_Modification( sp_Mod mod ,
                                         Observer::ChnlName chnl )
{

 if( f_ignore_modifications )
  return;

 // whatever changes, what the sub-Block holds is no longer known to be the
 // linearization of the global pool that was written in it, nor the dual
 // solution of the last compute(), and the next compute() solves it again
 f_last_solution = Inf< Index >();
 forget_dual_solution();
 f_solver_changed = true;

 // GroupModification - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 if( const auto tmod =
     memo_pointer_cast< GroupModification >( mod ) ) {
  for( const auto & submod : tmod->sub_Modifications() )
   this->add_Modification( submod , chnl );
  return;
  }

 // the Constraint handled by this BendersBFunction - - - - - - - - - - - - -
 /* These are in the abstract representation of the sub-Block, and their
  * sides are written by the BendersBFunction itself: a change of their sides
  * only means that they have to be written again, the removal of Variable
  * from them keeps the dual solutions feasible but changes the value, and
  * any other change of them may take away the feasibility of the dual
  * solutions in the global pool. */

 Constraint * cnst = nullptr;
 if( const auto tmod = memo_pointer_cast< ConstraintMod >( mod ) )
  cnst = tmod->constraint();
 else
  if( const auto tmod = memo_pointer_cast< FunctionMod >( mod ) )
   cnst = memo_cast< Constraint * >( tmod->function()->get_Observer() );
  else
   if( const auto tmod = memo_pointer_cast< FunctionModVars >( mod ) )
    cnst = memo_cast< Constraint * >( tmod->function()->get_Observer() );

 if( cnst && has_constraint( cnst ) ) {
  if( const auto tmod = memo_pointer_cast< RowConstraintMod >( mod ) )
   if( ( tmod->type() == RowConstraintMod::eChgRHS ) ||
       ( tmod->type() == RowConstraintMod::eChgLHS ) ||
       ( tmod->type() == RowConstraintMod::eChgBTS ) ) {
    f_constraints_are_updated = false;
    return;
    }

  if( const auto tmod = memo_pointer_cast< FunctionModVars >( mod ) )
   if( ! tmod->added() ) {
    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< FunctionMod >(
				    this , FunctionMod::NaNshift ) , chnl );
    return;
    }

  send_nuclear_modification( chnl );
  return;
  }

 // BlockModAD- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 if( const auto tmod = memo_pointer_cast< BlockModAD >( mod ) ) {
  if( tmod->is_variable() ) {
   if( tmod->is_added() )
    // Variables were added. This BendersBFunction may change unpredictably.
    send_nuclear_modification( chnl );
   else
    /* Variables were removed. Dual solutions are still feasible. But the
     * value of this BendersBFunction may change unpredictably. */
    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< FunctionMod >(
                                    this , FunctionMod::NaNshift ) ,
                                   chnl );
   }
  else {
   /* Constraints were added to or removed from the sub-Block, and they are
    * none of those this BendersBFunction handles. Adding one adds a dual
    * variable, which is dual feasible at zero, hence the dual solutions in
    * the global pool survive it. Removing one takes a dual variable away,
    * and what is left of a dual solution satisfies the dual constraints only
    * if the multiplier of that row was zero: the row is still alive inside
    * the Modification while it is being processed, hence the entries of the
    * pool that have a zero there are kept, dropping the multiplier that is
    * gone, and only the others are deleted; if this cannot be done at all,
    * the pool goes whole, as it used to. The value of the Function changes
    * as get_behaviour() says in either case. */

   auto behaviour = get_behaviour( tmod );

   if( ! tmod->is_added() ) {
    Subset which;   // the entries of the pool that do not survive

    if( ! keep_pool_after_removal( mod.get() , which ) )
     global_pool.invalidate();
    else
     if( ( ! which.empty() ) && f_Observer &&
	 f_Observer->issue_mod( eModBlck ) )
      f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
		       this , C05FunctionMod::GlobalPoolRemoved ,
		       std::move( which ) , 0 ,
		       Observer::par2concern( eModBlck ) ) , chnl );
    }

   if( behaviour == function_value_behaviour::unknown )
    send_nuclear_modification( chnl );
   else
    if( behaviour == function_value_behaviour::increase && f_Observer )
    f_Observer->add_Modification( std::make_shared< FunctionMod >(
                                   this , Inf< FunctionValue >() ) ,
                                  chnl );
    else
     if( behaviour == function_value_behaviour::decrease && f_Observer )
      f_Observer->add_Modification( std::make_shared< FunctionMod >(
                                     this , -Inf< FunctionValue >() ) ,
                                    chnl );
  }

  return;
  }

 // any other Modification - - - - - - - - - - - - - - - - - - - - - - - - -
 /* What any other Modification does to the sub-Block is what it says of
  * itself [see Modification::changes()], whatever it is and whether or not
  * the sub-Block has an abstract representation of what it changes. If, of
  * the model of the sub-Block, it only changes the sides of some Constraint
  * (a physical Modification saying so, and a Constraint relaxed or
  * enforced, included), the dual solutions of the global pool stay
  * feasible [see sides_changed()]; any other change may take away their
  * feasibility, and a "nuclear Function Modification" is sent. */

 if( mod->changes_only_sides() ) {
  sides_changed( *mod , chnl );
  return;
  }

 const auto w = inner_weight();
 if( v_Block.empty() || ( ! v_Block.front() ) || ( w == 0 ) ) {
  send_nuclear_modification( chnl );
  return;
  }

 /* A changed constant of an Objective inside (the FunctionMod of its
  * Function with a finite shift) moves the value by an exact shift: the
  * dual solutions stay optimal, the diagonal linearizations move by it, the
  * vertical ones stay as they are, and the no-good cuts, made of the value
  * at a point, go. */

 if( const auto shift = exact_shift( *mod ) ; ! std::isnan( shift ) ) {
  if( shift == 0 )
   return;
  delete_explicit_linearizations( eModBlck , chnl );
  auto names = global_pool.shift_diagonal( shift );
  if( f_Observer && f_Observer->issue_mod( eModBlck ) ) {
   const bool none = names.empty();
   f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
				  this , none ? C05FunctionMod::NothingChanged
					      : C05FunctionMod::AlphaChanged ,
				  std::move( names ) , shift ) , chnl );
   }
  return;
  }

 /* Otherwise the value moves as the optimal value of the sub-Block does,
  * as LagBFunction has it [see FunctionMod::shift_of()], and opposite to it
  * if inner_weight() < 0. A value that can only go up (+INF) leaves valid
  * the linearizations of a convex BendersBFunction, which are below it,
  * and also its vertical ones, since the domain cannot grow; one that can
  * only go down does the same for a concave one. The dual solutions they
  * are made of, though, need not be dual feasible any longer (a cost that
  * has grown, say), hence each is kept as it is now, its coefficients and
  * its constant, as the no-good cuts are, and deleted at the next change
  * of the function rather than computed again out of its Solution [see
  * GlobalPool::freeze()]. In any other case the global pool is emptied. */

 /* SWITCHED OFF [see c_INF_shift_keeps_pool]: until the meaning of a
  * non-finite shift for a BundleSolver is settled (it resets a component
  * only on a NaN shift or an empty which()), any such Modification still
  * gives the NaN shift and empties the pool, as it always did. */
 if( ! c_INF_shift_keeps_pool ) {
  send_nuclear_modification( chnl );
  return;
  }

 const bool maximum =
  ( v_Block.front()->get_objective_sense() == Objective::eMax );
 auto shift = FunctionMod::shift_of( *mod , maximum );
 if( std::isnan( shift ) ) {
  send_nuclear_modification( chnl );
  return;
  }
 if( w < 0 )
  shift = - shift;

 f_constraints_are_updated = false;
 const bool below = ( maximum == ( w < 0 ) );
 if( below ? ( shift > 0 ) : ( shift < 0 ) ) {
  auto which = global_pool.freeze( w , v_x.size() );
  if( f_Observer && f_Observer->issue_mod( eModBlck ) ) {
   const bool none = which.empty();
   f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
				  this , none ? C05FunctionMod::NothingChanged
					      : C05FunctionMod::GlobalPoolRemoved ,
				  std::move( which ) , shift ) , chnl );
   }
  return;
  }

 global_pool.invalidate();
 if( f_Observer && f_Observer->issue_mod( eModBlck ) )
  f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
				 this , C05FunctionMod::GlobalPoolRemoved ,
				 Subset() , shift ) , chnl );

 }  // end( BendersBFunction::add_Modification )

/*--------------------------------------------------------------------------*/

Function::FunctionValue BendersBFunction::exact_shift(
					   const Modification & mod ) const
{
 const auto fmod = dynamic_cast< const FunctionMod * >( & mod );
 if( ( ! fmod ) || ( ! fmod->function() ) ||
     ( ! ( std::abs( fmod->shift() ) < Inf< FunctionValue >() ) ) )
  return( NaNval );

 const auto objective = dynamic_cast< const Objective * >(
					 fmod->function()->get_Observer() );
 if( ! objective )
  return( NaNval );

 // the weights from the Block of the Objective up to the sub-Block, both
 // included, as the Solver of the sub-Block counts them [see
 // Block::get_objective_weight()]; a Block inside the Function of an
 // Objective is not reached that way
 const auto inner = v_Block.front();
 const auto block = objective->get_Block();
 for( const Block * b = block ; b ; b = b->get_f_Block() ) {
  if( b == inner )
   return( inner_weight() * block->get_objective_weight( inner ) *
	   fmod->shift() );
  if( dynamic_cast< const Function * >( b->get_f_Block() ) )
   return( NaNval );
  }

 return( NaNval );

}  // end( BendersBFunction::exact_shift )

/*--------------------------------------------------------------------------*/

void BendersBFunction::sides_changed( const Modification & mod ,
				      const Observer::ChnlName chnl )
{
 // the dual solutions stay dual feasible: only the constants of the
 // linearizations have to be computed again
 delete_explicit_linearizations( eModBlck , chnl );
 global_pool.reset_linearization_constants();

 if( ! f_Observer )
  return;

 // the value moves the way the region does, if it moves one way only
 auto shift = C05FunctionMod::NaNshift;
 if( mod.may_shrink_region() != mod.may_grow_region() ) {
  const auto blck = mod.get_Block();
  const auto sense = blck ? Objective::of_type( blck->get_objective_sense() )
                          : Objective::eUndef;
  if( sense != Objective::eUndef ) {
   const auto behaviour = get_behaviour( sense , mod.may_shrink_region() );
   if( behaviour == function_value_behaviour::increase )
    shift = Inf< FunctionValue >();
   else
    if( behaviour == function_value_behaviour::decrease )
     shift = - Inf< FunctionValue >();
   }
  }

 f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
				this , C05FunctionMod::AlphaChanged ,
				Subset() , shift ) , chnl );

 }  // end( BendersBFunction::sides_changed )

/*--------------------------------------------------------------------------*/
/*------------ METHODS FOR Saving THE DATA OF THE BendersBFunction ---------*/
/*--------------------------------------------------------------------------*/

void BendersBFunction::serialize( netCDF::NcGroup & group ) const {

 Block::serialize( group );

 c_Index nvar = get_num_active_var();

 auto NcDim_NumVar = group.addDim( "NumVar" , nvar );

 if( v_A.size() ) {
  auto NcDim_NumRow = group.addDim( "NumRow" , v_A.size() );

  BendersBFunction::SparseMatrix< FunctionValue > sparse_A( v_A.size() );
  if( is_A_sparse( sparse_A ) ) {
   // Store A in sparse format
   sparse_A.serialize( group , NcDim_NumRow );
  }
  else {
   // Store A in dense format

   auto NcVar_A = group.addVar( "A" , netCDF::NcDouble() ,
                                { NcDim_NumRow , NcDim_NumVar } );

   for( Index i = 0 ; i < v_A.size() ; ++i )
    NcVar_A.putVar( { i , 0 } , { 1 , nvar } , v_A[ i ].data() );
  }

  ::serialize( group , "b" , netCDF::NcDouble() , NcDim_NumRow , v_b );

  ::serialize( group , "ConstraintSide" , netCDF::NcChar() ,
               NcDim_NumRow , v_sides );
 }

 auto abstract_path_group = group.addGroup( "AbstractPath" );

 if( v_paths_to_constraints.empty() ) {
  // Construct the paths to the Constraint
  std::vector< AbstractPath > paths;
  paths.reserve( v_constraints.size() );
  for( const auto constraint : v_constraints ) {
   paths.emplace_back( constraint , get_inner_block() );
  }
  AbstractPath::serialize( paths , abstract_path_group );
 }
 else {
  // Use the paths we have
  AbstractPath::serialize( v_paths_to_constraints , abstract_path_group );
 }

 if( auto inner_block = get_inner_block() ) {
  auto inner_block_group = group.addGroup( BLOCK_NAME );
  inner_block->serialize( inner_block_group );
 }
}

/*--------------------------------------------------------------------------*/
/*--------- METHODS DESCRIBING THE BEHAVIOR OF THE BendersBFunction --------*/
/*--------------------------------------------------------------------------*/

int BendersBFunction::compute( bool changedvars ) {

 // solving the sub-Block changes what it holds without any Modification
 // being issued, hence whatever linearization of the global pool was written
 // in it is no longer what it holds, and neither is any dual solution
 f_last_solution = Inf< Index >();
 forget_dual_solution();

 if( v_Block.size() != 1 )
  throw( std::logic_error( "BendersBFunction::compute: there must be exactly "
                           "one sub-Block, but there is (are) " +
                           std::to_string( v_Block.size() ) + "." ) );

 auto solver = get_solver();

 if( ! solver )
  throw( std::logic_error(
             "BendersBFunction::compute: no Solver attached to sub-Block" ) );

 // the estimate given to the Solver [see set_value_estimate()] serves this
 // compute() only: whatever way out it takes, the Solver is left with none,
 // which changes nothing after its compute()
 struct Forget {
  Solver * s;
  ~Forget() { s->set_value_estimate(); }
  } forget_estimate{ solver };

 // with nothing changed since the last solve, neither the point, nor the
 // sub-Block, nor its Solver or the parameters of the latter (an accuracy,
 // a cutoff, a time), the status of the last solve is the answer only if
 // it is a final one: after a stop on a limit, or an error, the Solver is
 // asked again, so that it can go on from where it stopped
 if( ( ! changedvars ) && f_constraints_are_updated && ( ! f_solver_changed )
     && same_solver( solver ) &&
     ( ( f_solver_status == Solver::kOK ) ||
       ( f_solver_status == Solver::kUnbounded ) ||
       ( f_solver_status == Solver::kInfeasible ) ) ) {
  add_scaled_parameters();
  if( ! f_CC_changed )
   return( f_solver_status );
  }

 if( changedvars || ( ! f_constraints_are_updated ) ) {
  // update the constraints

  // try to lock the inner Block: if this does not work, that's clearly
  // an error; it is unlocked also if updating the constraints throws
  BlockLock lck( v_Block.front() , f_id );
  if( ! lck )
   return( kError );

  update_constraints();

  lck.unlock();  // unlock the inner Block
 }

 // the phase one is asked anew at the new point [see phase_one_cut()], and
 // so are the Pareto-optimal cut [see pareto_cut()] and the no-good ones
 // [see no_good_cut()]
 f_p1_tried = f_p1_cut = f_p1_ok = false;
 drop_pareto_cut();
 f_par_tried = false;
 f_ng_cut = false;
 f_ng_given = 0;
 f_dir_bad = false;

 // the parameters given to this BendersBFunction for the Solver, the
 // accuracy and the cutoffs in its units among them, as in LagBFunction
 push_parameters( solver );

 // TODO can we assume that the variables of the sub-Block haven't changed?
 f_solver_status = solver->compute( true );
 f_last_solver = solver;
 f_last_solver_version = v_Block.front()->get_Solver_version();
 f_solver_changed = false;

 // an "unbounded" inner Block that the phase one finds infeasible is so
 if( ( f_solver_status == Solver::kUnbounded ) && f_phase_one &&
     phase_one_cut() )
  f_solver_status = Solver::kInfeasible;

 /* The dual values that a linearization reads are asked here, in the
  * thread that ran compute(), with NaN written before in all of them [see
  * forget_inner_duals()]: a Solver that leaves some of them unwritten (a
  * LagrangianDualSolver whose components are solved by a dynamic
  * programming or a MILP) gives no linearization, and rather than one made
  * of the dual values of another evaluation the answer is kError, as in
  * InvestmentFunction. A dual direction with some of them unwritten is no
  * dual direction, and the vertical linearization is asked to the other
  * ways [see has_linearization()]; kError only if there is none. */

 auto cda = dynamic_cast< CDASolver * >( solver );
 if( ! cda )
  return( f_solver_status );

 if( ( ( ( f_solver_status >= Solver::kOK ) &&
	 ( f_solver_status < Solver::kError ) ) ||
       ( f_solver_status == Solver::kLowPrecision ) ) &&
     cda->has_dual_solution() ) {
  if( ! prefetch_diagonal_linearization( cda ) )
   f_solver_status = kError;
  return( f_solver_status );
  }

 if( ( f_solver_status == Solver::kInfeasible ) && ( ! f_p1_cut ) &&
     ( ! ( f_no_good & 1 ) ) && ( ! ( f_p1_first && f_phase_one ) ) &&
     cda->has_dual_direction() &&
     ( ! direction_usable( cda ) ) && ( ! f_phase_one ) &&
     ( ! ( f_no_good & 2 ) ) && ( ! has_inverted_row() ) )
  f_solver_status = kError;

 return( f_solver_status );

 }  // end( BendersBFunction::compute )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::prefetch_diagonal_linearization( CDASolver * solver )
{
 try {
  fetch_dual_solution( solver , true );  // as store_linearization() does
  if( ! diagonal_usable() )
   return( false );
  // the diagonal linearization, if the last one asked was, is asked next
  if( f_diagonal_linearization_required ) {
   diagonal_coefficients();
   if( is_linearization_constant_computed_from_bound() )
    compute_linearization_constant_from_bound();
   }
  }
 catch( ... ) {  // asked again, and thrown again, by whoever asks it
  forget_dual_solution();
  }
 return( true );
 }  // end( BendersBFunction::prefetch_diagonal_linearization )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::diagonal_usable( void ) const
{
 // the coefficients need the dual values of the rows of the mapping, and a
 // constant computed out of the dual values all the others
 return( ( ! ( f_dual_nan & 1 ) ) &&
	 ( ( ! ( f_dual_nan & 2 ) ) ||
	   is_linearization_constant_computed_from_bound() ) );
 }

/*--------------------------------------------------------------------------*/

bool BendersBFunction::direction_usable( CDASolver * solver )
{
 if( f_dir_bad || ( ! solver->has_dual_direction() ) )
  return( false );
 fetch_dual_direction( solver , true );
 // the constant of a vertical linearization is always computed out of all
 // the dual values
 if( f_dual_nan ) {
  f_dir_bad = true;
  return( false );
  }
 return( true );
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::vertical_duals( CDASolver * solver , bool full )
{
 if( f_p1_cut )  // the sub-Block holds those of the phase one already
  return;

 if( ( ! f_dir_bad ) && solver->has_dual_direction() ) {
  fetch_dual_direction( solver , full );
  return;
  }

 // the vertical linearization out of the rows with lhs > rhs [see
 // has_linearization()] reads no dual value of the Solver: those of the
 // other rows are 0, rather than whatever the sub-Block holds
 if( f_constraints_are_updated && ( f_dir_fetched == 3 ) )
  return;
 forget_inner_duals( 0 );
 f_last_solution = Inf< Index >();
 f_dual_fetched = 0;
 f_dual_nan = 0;
 f_dir_fetched = 3;
 }

/*--------------------------------------------------------------------------*/

// the constant terms of the Objective of blck and of its sub-Block, those
// of blck multiplied by w and those of each sub-Block by w times its weight
static RealObjective::OFValue get_recours_obj( const Block * blck , double w )
{
 RealObjective::OFValue rv = 0;
 if( auto obj = memo_cast< RealObjective * >( blck->get_objective() ) )
  rv = w * obj->get_constant_term();
 for( const auto bk : blck->get_nested_Blocks() )
  rv += get_recours_obj( bk , w * bk->get_objective_weight() );

 return( rv );
 };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

Function::FunctionValue BendersBFunction::get_constant_term( void ) const
{
 if( auto bk = get_inner_block() )
  return( get_recours_obj( bk , inner_weight() ) );
 else
  return( 0 );
 }

/*--------------------------------------------------------------------------*/

bool BendersBFunction::is_convex( void ) {
 if( v_Block.empty() ) return( false );
 return( v_Block.front()->get_objective_sense() == Objective::eMin );
}

/*--------------------------------------------------------------------------*/

bool BendersBFunction::is_concave( void ) {
 if( v_Block.empty() )
  return( false );
 return( v_Block.front()->get_objective_sense() == Objective::eMax );
}

/*--------------------------------------------------------------------------*/

bool BendersBFunction::has_inverted_row( void ) {
 retrieve_constraints();
 for( auto * c : v_constraints )
  if( c && ( c->get_lhs() > c->get_rhs() ) )
   return( true );
 return( false );
}  // end ( BendersBFunction::has_inverted_row )

/*--------------------------------------------------------------------------*/

Function::FunctionValue BendersBFunction::effective_dual_for_cut
( RowConstraint * c , Block::Index j , int obj_sign ) {
 if( c && ( c->get_lhs() > c->get_rhs() ) ) {
  if( v_sides[ j ] == eLHS ) return(  FunctionValue( obj_sign ) );
  if( v_sides[ j ] == eRHS ) return( -FunctionValue( obj_sign ) );
  return( 0 );  // eBoth cannot be inverted (set_both implies lhs == rhs)
  }
 return( c ? c->get_dual() : 0 );
}  // end ( BendersBFunction::effective_dual_for_cut )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::has_linearization( const bool diagonal ) {

 auto solver = get_solver< CDASolver >();

 drop_pareto_cut();
 f_ng_cut = false;
 f_p1_cut = false;
 f_diagonal_linearization_required = diagonal;

 if( diagonal ) {
  // a dual solution already fetched since the last compute() is there,
  // unless the Solver has not written all the dual values it needs
  if( solver && f_constraints_are_updated && ( f_dual_fetched == 2 ) )
   return( diagonal_usable() );
  if( solver && ( ( f_constraints_are_updated && f_dual_fetched ) ||
                  solver->has_dual_solution() ) )
   return( true );
  // and lacking it, the cut of the integer L-shaped method [see intNoGood]
  return( ( f_no_good & 2 ) && no_good_cut( true , false ) );
  }

 // the no-good cut alone, if it is asked to be [see intNoGood]
 if( f_no_good & 1 )
  return( no_good_cut( false , true ) );

 if( solver ) {
  // the phase one first, if it is asked to be [see set_phase_one()]
  if( f_p1_first && phase_one_cut() )
   return( true );
  // a dual direction of which the Solver has not written all the dual
  // values is no dual direction
  if( direction_usable( solver ) )
   return( true );
  // Fallback: when the inner solver detects infeasibility via a row with
  // lhs > rhs and cannot or will not synthesize a Farkas certificate
  // (typical when the infeasibility is exposed by presolve before the
  // simplex / barrier iterations that would produce a dual basis), we can
  // still produce a vertical linearization on the spot from the row data.
  // The cut is computed directly in get_linearization_coefficients() and
  // compute_linearization_constant() by giving each side of an inverted
  // row a synthetic, side-aware dual value.
  if( has_inverted_row() )
   return( true );
  // and lacking both, the phase one [see set_phase_one()]
  if( phase_one_cut() )
   return( true );
  }

 // and lacking all of them, the no-good cut [see intNoGood]
 return( ( f_no_good & 2 ) && no_good_cut( false , false ) );

}  // end( BendersBFunction::has_linearization )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::compute_new_linearization( const bool diagonal ) {
 auto solver = get_solver< CDASolver >();
 f_p1_cut = false;
 drop_pareto_cut();
 f_ng_cut = false;
 if( diagonal ) {
  if( solver ) {
   if( solver->new_dual_solution() ) {
    forget_dual_solution();  // the dual solution is a new one
    // which gives no linearization if the Solver has not written all the
    // dual values it needs [see compute()]
    fetch_dual_solution( solver , true );
    if( diagonal_usable() )
     return( true );
    forget_dual_solution();
    return( false );
    }
   // and lacking another one, the Pareto-optimal cut [see set_pareto()],
   // which is one of a dual solution
   if( solver->has_dual_solution() && pareto_cut() )
    return( true );
   }
  // the cut of the integer L-shaped method, once at each point, if there is
  // no dual solution [see intNoGood]
  return( ( f_no_good & 2 ) && ( ! ( f_ng_given & 2 ) ) &&
          ( ( ! solver ) || ( ! solver->has_dual_solution() ) ) &&
          no_good_cut( true , false ) );
  }
 // the no-good cut alone, once at each point [see intNoGood]
 if( f_no_good & 1 )
  return( ( ! ( f_ng_given & 1 ) ) && no_good_cut( false , true ) );
 if( solver ) {
  if( f_p1_first && ( ! f_p1_tried ) && phase_one_cut() )
   return( true );
  if( solver->new_dual_direction() ) {
   f_dir_fetched = 0;  // the dual direction is a new one
   f_dir_bad = false;
   if( direction_usable( solver ) )
    return( true );
   }
  // Fallback: synthesize a vertical linearization from inverted-bound rows.
  // See has_linearization() for the rationale.
  if( has_inverted_row() )
   return( true );
  // the phase one gives one linearization at each point
  if( ( ! f_p1_tried ) && phase_one_cut() )
   return( true );
  // and there is no need of the no-good cut if anything else was there
  if( ( ( ! f_dir_bad ) && solver->has_dual_direction() ) || f_p1_ok )
   return( false );
  }
 // the no-good cut, once at each point [see intNoGood]
 return( ( f_no_good & 2 ) && ( ! ( f_ng_given & 1 ) ) &&
         no_good_cut( false , false ) );
}  // end ( BendersBFunction::compute_new_linearization )

/*--------------------------------------------------------------------------*/

// how far from 0 or 1 an active Variable can be for the no-good cuts
static constexpr double NoGoodIntTol = 1e-6;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

bool BendersBFunction::no_good_cut( const bool diagonal , const bool asked )
{
 f_ng_cut = false;
 if( v_Block.empty() )
  return( false );

 // a vertical cut only where the inner Block is infeasible, a diagonal one
 // only where it has been solved
 if( diagonal ? ( ( f_solver_status != Solver::kOK ) &&
                  ( f_solver_status != Solver::kLowPrecision ) )
              : ( f_solver_status != Solver::kInfeasible ) )
  return( false );

 const auto w = inner_weight();
 if( ! w )  // the function is zero wherever it is finite
  return( false );

 // which way the inequalities go [see C05Function]
 const bool convex =
  ( ( v_Block.front()->get_objective_sense() == Objective::eMin ) ==
    ( w > 0 ) );

 /* The value depends only on the active Variable with a nonzero column in A,
  * hence the cut is written on them alone. With S the set of those that are
  * 1 at the current point, d( x ) = sum_{i in S} x_i - sum_{i not in S} x_i
  * - | S | + 1 = g' x + 1 - | S | is 1 there and nonpositive at any other
  * binary point. */

 const Index n = v_x.size();
 std::vector< bool > in( n , false );
 for( const auto & a : v_A )
  for( Index i = 0 ; i < n ; ++i )
   if( a[ i ] != 0 )
    in[ i ] = true;

 v_ng_g.assign( n , 0 );
 FunctionValue ones = 0;
 for( Index i = 0 ; i < n ; ++i ) {
  if( ! in[ i ] )
   continue;

  const auto x = v_x[ i ];
  if( ( ! x->is_integer() ) || ( x->get_lb() < 0 ) || ( x->get_ub() > 1 ) ) {
   if( asked )
    throw( std::logic_error( "BendersBFunction::no_good_cut: the no-good "
                             "cut needs the active Variable that appear in "
                             "the mapping to be binary, and active Variable "
                             + std::to_string( i ) + " is not" ) );
   return( false );
   }

  const auto v = x->get_value();
  if( std::min( std::abs( v ) , std::abs( v - 1 ) ) > NoGoodIntTol )
   throw( std::logic_error( "BendersBFunction::no_good_cut: active Variable "
                            + std::to_string( i ) + " is " +
                            std::to_string( v ) + ", while the no-good cuts "
                            "are valid only at the binary points: whoever "
                            "uses this BendersBFunction has to keep the "
                            "active Variable binary (say, a BundleSolver "
                            "with intIntVars == 1)" ) );
  if( v > 0.5 ) {
   v_ng_g[ i ] = 1;
   ++ones;
   }
  else
   v_ng_g[ i ] = -1;
  }

 const FunctionValue d0 = 1 - ones;  // the constant of d( x )

 if( ! diagonal ) {
  // d( x ) <= 0, i.e., g' x + alpha <= 0 for a convex function and
  // g' x + alpha >= 0 for a concave one
  if( convex )
   f_ng_alpha = d0;
  else {
   for( auto & g : v_ng_g )
    g = - g;
   f_ng_alpha = - d0;
   }
  }
 else {
  /* The cut of the integer L-shaped method, f( x ) >= ( beta - L ) d( x ) +
   * L, with L the global lower bound and beta <= f( \bar{x} ), reversed for
   * a concave function, with L the global upper bound and beta >= f(
   * \bar{x} ). */

  const FunctionValue L = convex ? get_global_lower_bound()
                                 : get_global_upper_bound();
  if( ( L == Inf< FunctionValue >() ) || ( L == - Inf< FunctionValue >() ) )
   throw( std::logic_error( "BendersBFunction::no_good_cut: the Solver of "
                            "the inner Block gives no dual solution, and the "
                            "cut of the integer L-shaped method that takes "
                            "the place of the linearization needs a finite "
                            "global bound of the BendersBFunction [see "
                            "set_global_lower_bound()]" ) );

  auto est = convex ? get_lower_estimate() : get_upper_estimate();
  if( std::isnan( est ) )
   est = L;
  const FunctionValue c = ( convex ? std::max( est , L )
                                   : std::min( est , L ) ) - L;
  for( auto & g : v_ng_g )
   g *= c;
  f_ng_alpha = c * d0 + L;
  }

 f_diagonal_linearization_required = diagonal;
 f_ng_given |= diagonal ? 2 : 1;
 return( f_ng_cut = true );

 }  // end( BendersBFunction::no_good_cut )

/*--------------------------------------------------------------------------*/

void BendersBFunction::delete_explicit_linearizations(
                         const ModParam issueMod , Observer::ChnlName chnl )
{
 auto which = global_pool.delete_explicit();
 if( which.empty() || ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
                                this , C05FunctionMod::GlobalPoolRemoved ,
                                std::move( which ) , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               chnl );

 }  // end( BendersBFunction::delete_explicit_linearizations )

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_phase_one( BendersBFunction * f1 , bool first )
{
 if( f1 ) {
  auto rep = dynamic_cast< AbstractBlock * >( f1->get_inner_block() );
  if( ( ! rep ) || ( ! get_inner_block() ) ||
      ( rep->get_mirrored() != get_inner_block() ) )
   throw( std::invalid_argument( "BendersBFunction::set_phase_one: the "
                                 "inner Block of the phase one is not a copy "
                                 "of the inner Block" ) );

  if( f1->get_num_active_var() != get_num_active_var() )
   throw( std::invalid_argument( "BendersBFunction::set_phase_one: the "
                                 "phase one has not the same active "
                                 "Variable" ) );
  }

 f_phase_one = f1;
 f_p1_first = first;
 f_p1_tried = f_p1_cut = f_p1_ok = false;

 }  // end( BendersBFunction::set_phase_one )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::phase_one_cut( void )
{
 f_p1_cut = false;
 if( f_p1_tried )  // the one already given at this point, if any
  return( f_p1_cut = f_p1_ok );

 if( ( ! f_phase_one ) || v_Block.empty() ||
     ( v_Block.front()->get_objective_sense() != Objective::eMin ) )
  return( false );

 f_p1_tried = true;

 const int st = f_phase_one->compute();
 if( ( st != Solver::kOK ) && ( st != Solver::kLowPrecision ) )
  return( false );

 if( ! ( f_phase_one->has_linearization( true ) ||
         f_phase_one->compute_new_linearization( true ) ) )
  return( false );

 const Index nx = v_x.size();
 std::vector< FunctionValue > g( nx );
 f_phase_one->get_linearization_coefficients( g.data() , Range( 0 , nx ) );
 const auto alpha = f_phase_one->get_linearization_constant();

 // the linearization is the least violation at the current point, which is
 // positive only if the inner Block is infeasible there
 FunctionValue viol = alpha;
 for( Index i = 0 ; i < nx ; ++i )
  viol += g[ i ] * v_x[ i ]->get_value();
 if( ! ( viol > 0 ) )
  return( false );

 /* The dual solution of the phase one, of all its Constraint, is written in
  * those of the inner Block of which they are the copies, where it gives the
  * same coefficients up to the ratio of the weights; the constant is the
  * one of the phase one, which accounts for whatever bounds the Constraint
  * of the copy do not represent. */

 auto s1 = f_phase_one->get_solver< CDASolver >();
 if( ( ! s1 ) || ( ! s1->has_dual_solution() ) )
  return( false );
 s1->get_dual_solution();

 duals_from_copy( static_cast< AbstractBlock * >(
                                         f_phase_one->get_inner_block() ) );

 f_last_solution = Inf< Index >();  // the inner Block holds none of the pool
 f_dual_fetched = f_dir_fetched = 0;  // nor the dual values of its Solver
 f_dual_nan = 0;
 f_p1_alpha = alpha * inner_weight() / f_phase_one->inner_weight();
 f_p1_cut = f_p1_ok = true;
 return( true );

 }  // end( BendersBFunction::phase_one_cut )

/*--------------------------------------------------------------------------*/

void BendersBFunction::duals_from_copy( AbstractBlock * rep )
{
 auto copy = [ rep ]( auto & c ) {
  auto m = rep->mirror_of( static_cast< const RowConstraint * >( & c ) );
  c.set_dual( m ? m->get_dual() : 0 );
  };

 std::queue< Block * > Q;
 Q.push( v_Block.front() );
 while( ! Q.empty() ) {
  auto block = Q.front();
  Q.pop();
  for( auto * sub_block : block->get_nested_Blocks() )
   Q.push( sub_block );

  block->for_each_constraint_group( [ & copy ]( const BaseGroup & group ) {
    for_each_as_any_of< FRowConstraint , BoxConstraint , ZOConstraint ,
                        LB0Constraint , UB0Constraint , LBConstraint ,
                        UBConstraint , NNConstraint , NPConstraint >(
                                                       group , copy ); } );
  }
 }  // end( BendersBFunction::duals_from_copy )

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_pareto( BendersBFunction * fc , double move )
{
 if( fc ) {
  auto rep = dynamic_cast< AbstractBlock * >( fc->get_inner_block() );
  if( ( ! rep ) || ( ! get_inner_block() ) ||
      ( rep->get_mirrored() != get_inner_block() ) )
   throw( std::invalid_argument( "BendersBFunction::set_pareto: the inner "
                                 "Block of the replica is not a copy of the "
                                 "inner Block" ) );

  if( fc->get_num_active_var() != get_num_active_var() )
   throw( std::invalid_argument( "BendersBFunction::set_pareto: the replica "
                                 "has not as many active Variable" ) );
  }

 drop_pareto_cut();
 f_pareto = fc;
 f_pareto_move = move;
 f_par_tried = false;

 }  // end( BendersBFunction::set_pareto )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::pareto_cut( void )
{
 if( f_par_tried || ( ! f_pareto ) || v_Block.empty() )
  return( false );
 f_par_tried = true;

 const int st = f_pareto->compute( true );
 if( ( st != Solver::kOK ) && ( st != Solver::kLowPrecision ) )
  return( false );

 if( ! ( f_pareto->has_linearization( true ) ||
         f_pareto->compute_new_linearization( true ) ) )
  return( false );

 const Index nx = v_x.size();
 std::vector< FunctionValue > g( nx );
 f_pareto->get_linearization_coefficients( g.data() , Range( 0 , nx ) );
 const auto alpha = f_pareto->get_linearization_constant();

 auto s1 = f_pareto->get_solver< CDASolver >();
 if( ( ! s1 ) || ( ! s1->has_dual_solution() ) )
  return( false );
 s1->get_dual_solution();

 /* The dual solution of the replica is written in the Constraint of the
  * inner Block of which those of the replica are the copies, which is what
  * the global pool stores of the cut, and the coefficients and the constant
  * are those of the replica, up to the ratio of the weights. */

 duals_from_copy( static_cast< AbstractBlock * >(
                                            f_pareto->get_inner_block() ) );

 const double ratio = inner_weight() / f_pareto->inner_weight();
 f_last_solution = Inf< Index >();  // the inner Block holds none of the pool
 f_dual_fetched = f_dir_fetched = 0;  // nor the dual values of its Solver
 f_dual_nan = 0;
 v_lin_g.resize( nx );
 for( Index i = 0 ; i < nx ; ++i )
  v_lin_g[ i ] = ratio * g[ i ];
 f_lin_weight = inner_weight();
 f_lin_cached = true;
 f_lin_alpha_cached = false;
 f_par_alpha = ratio * alpha;
 f_par_cut = true;

 // the core point moves towards the current point
 if( f_pareto_move > 0 )
  for( Index i = 0 ; i < nx ; ++i ) {
   auto c = static_cast< ColVariable * >( f_pareto->get_active_var( i ) );
   auto x = static_cast< ColVariable * >( get_active_var( i ) );
   c->set_value( c->get_value() +
                 f_pareto_move * ( x->get_value() - c->get_value() ) );
   }

 return( true );

 }  // end( BendersBFunction::pareto_cut )

/*--------------------------------------------------------------------------*/

Function::FunctionValue BendersBFunction::get_value( void ) {
 if( v_Block.size() != 1 )
  throw( std::logic_error(
    "BendersBFunction::get_value: there must be exactly "
    "one sub-Block, but there is (are) " +
    std::to_string( v_Block.size() ) + "." ) );

 auto solver = get_solver();

 if( ! solver )
  throw( std::logic_error(
    "BendersBFunction::get_value: It is not possible to "
    "get the value. The sub-Block has no Solver "
    "attached to it." ) );

 if( f_solver_status == Solver::kInfeasible )
  return( v_Block.front()->get_objective_sense() == Objective::eMin ?
          inner_weight() * Inf< FunctionValue >() :
          - inner_weight() * Inf< FunctionValue >() );

 if( v_Block.front()->get_objective_sense() == Objective::eMin )
  return( inner_weight() * solver->get_ub() );
 return( inner_weight() * solver->get_lb() );

} // end ( BendersBFunction::get_value )

/*--------------------------------------------------------------------------*/

/* The last linearization that was computed by calling
 * compute_new_linearization() (which returned true) can be permanently stored
 * in the global pool of linearizations by calling this method. */

void BendersBFunction::store_linearization( Index name , ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( name >= global_pool.size() )
  throw( std::invalid_argument( "BendersBFunction::store_linearization: "
                                "invalid global pool name: " +
                                std::to_string( name ) ) );

 auto issue = [ & ]( void ) {
  if( ( ! f_Observer ) ||
      ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
   return;

  f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
                                 this , C05FunctionMod::GlobalPoolAdded ,
                                 Subset( { name } ) , 0 ,
                                 Observer::par2concern( issueMod ) ) ,
                                Observer::par2chnl( issueMod ) );
  };

 // a no-good cut is stored with its coefficients, there being no dual
 // solution it is computed out of [see intNoGood]
 if( f_ng_cut ) {
  global_pool.store( f_ng_alpha , std::vector< FunctionValue >( v_ng_g ) ,
                     name , f_diagonal_linearization_required );
  if( name == f_last_solution )    // the entry the sub-Block held is gone
   f_last_solution = Inf< Index >();
  issue();
  return;
  }

 auto solver = get_solver< CDASolver >();

 if( ! solver )
  throw( std::logic_error( "BendersBFunction::store_linearization: It is not "
                           "possible to store the linearization. The sub-Block"
                           " (if present) has no Solver attached to it." ) );

 // The dual solution is not asked again if the sub-Block holds it already,
 // and the sub-Block holds the dual solution of the replica already, if the
 // cut is the Pareto-optimal one [see pareto_cut()]. A dual solution with
 // only the dual values of the mapping written (the others NaN) gives the
 // cut when its constant is computed from the bound, which is then stored
 // with its coefficients, its Solution being of no use to compute it again
 bool keep_explicit = false;
 if( f_diagonal_linearization_required ) {
  if( ! f_par_cut ) {
   if( ( f_constraints_are_updated && ( f_dual_fetched == 2 ) ) ||
       solver->has_dual_solution() )
    fetch_dual_solution( solver , true );
   else
    throw( std::logic_error( "BendersBFunction::store_linearization: the "
			     "Solver of the sub-Block gives no dual "
			     "solution" ) );
   keep_explicit = ( f_dual_nan & 2 ) &&
                   is_linearization_constant_computed_from_bound();
   require_inner_duals( ! keep_explicit , "store_linearization" );
   }
  }
 else {
  // the sub-Block holds the dual solution of the phase one already, if the
  // cut is its own [see phase_one_cut()]; without a dual direction, the
  // cut is the one of the rows with lhs > rhs [see vertical_duals()]
  vertical_duals( solver , true );
  require_inner_duals( true , "store_linearization" );
  }

 if( keep_explicit ) {
  std::vector< FunctionValue > g( v_x.size() );
  if( ! v_x.empty() )
   coefficients_from_duals( g.data() , Range( 0 , v_x.size() ) );
  global_pool.store( compute_linearization_constant_from_bound() ,
		     std::move( g ) , name , true );
  if( name == f_last_solution )    // the entry the sub-Block held is gone
   f_last_solution = Inf< Index >();
  issue();
  return;
  }

 Solution * solution = nullptr;

 if( ! solution )
  solution = v_Block.front()->get_Solution();
 solution->read( v_Block.front() );

 // Lazy computation of the linearization constant

 // TODO If the linearization constant has just been computed, use this
 // computed value instead of Inf.

 // the constant of the phase one is not that of its dual solution, nor is
 // that of the Pareto-optimal cut, the replica being at the core point
 FunctionValue alpha = Inf< FunctionValue >();
 if( f_diagonal_linearization_required ) {
  if( f_par_cut )
   alpha = f_par_alpha;
  }
 else
  if( f_p1_cut )
   alpha = f_p1_alpha;
 global_pool.store( alpha , solution , name ,
                    f_diagonal_linearization_required );

 // the linearization is kept as it is now, the constant being the one of
 // get_linearization_constant(), since the Solution need not hold the dual
 // values [see intGPMaxSz]
 if( global_pool.get_linearization_constant( name ) == Inf< FunctionValue >() )
  global_pool.set_linearization_constant(
   ( f_diagonal_linearization_required &&
     is_linearization_constant_computed_from_bound() ) ?
   compute_linearization_constant_from_bound() :
   inner_weight() *
   compute_linearization_constant( f_diagonal_linearization_required ) ,
   name );
 if( const auto w = inner_weight() ; ( ! v_x.empty() ) && ( w != 0 ) ) {
  std::vector< FunctionValue > g( v_x.size() );
  coefficients_from_duals( g.data() , Range( 0 , v_x.size() ) );
  for( auto & gi : g )
   gi /= w;
  global_pool.set_coefficients( name , std::move( g ) );
  }

 // the sub-Block holds what has just been stored under this name
 f_last_solution = name;

 issue();

} // end BendersBFunction::store_linearization( Index )

/*--------------------------------------------------------------------------*/

void BendersBFunction::store_combination_of_linearizations(
		            c_LinearCombination & coefficients , Index name ,
			    ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 /* A combination with a linearization stored with its coefficients [see
  * intNoGood] has no dual solution to be stored with, hence it is stored
  * with its coefficients and its constant, as each of the linearizations
  * gives them. */

 if( std::any_of( coefficients.begin() , coefficients.end() ,
                  [ this ]( const auto & c ) {
                   return( global_pool.is_explicit( c.first ) ); } ) ) {
  if( name >= global_pool.size() )
   throw( std::invalid_argument( "BendersBFunction::store_combination_of_"
                                 "linearizations: invalid global pool "
                                 "name." ) );

  const Index n = v_x.size();
  std::vector< FunctionValue > g( n , 0 );
  std::vector< FunctionValue > gi( n );
  FunctionValue alpha = 0;
  FunctionValue sum_diagonal = 0;
  bool diagonal = false;
  for( const auto & [ nm , c ] : coefficients ) {
   if( ! global_pool.is_linearization_there( nm ) )
    throw( std::invalid_argument( "BendersBFunction::store_combination_of_"
                                  "linearizations: linearization with name "
                                  + std::to_string( nm ) + ", given in the "
                                  "coefficients parameter, does not "
                                  "exist." ) );
   if( c < - AAccMlt )
    throw( std::invalid_argument( "BendersBFunction::store_combination_of_"
                                  "linearizations: invalid coefficient for "
                                  "linearization with name " +
                                  std::to_string( nm ) + ": " +
                                  std::to_string( c ) ) );

   get_linearization_coefficients( gi.data() , Range( 0 , n ) , nm );
   for( Index i = 0 ; i < n ; ++i )
    g[ i ] += c * gi[ i ];
   alpha += c * get_linearization_constant( nm );
   if( ! global_pool.is_linearization_vertical( nm ) ) {
    diagonal = true;
    sum_diagonal += c;
    }
   }

  if( diagonal && ( std::abs( FunctionValue( 1 ) - sum_diagonal ) >
                    AAccMlt * coefficients.size() ) )
   throw( std::invalid_argument( "BendersBFunction::store_combination_of_"
                                 "linearizations: a non-convex combination "
                                 "of diagonal linearizations has been "
                                 "provided." ) );

  global_pool.store( alpha , std::move( g ) , name , diagonal );
  }
 else
  global_pool.store_combination_of_linearizations( coefficients , name ,
                                                   AAccMlt );

 if( name == f_last_solution )    // the entry the sub-Block held is gone
  f_last_solution = Inf< Index >();

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
                                this , C05FunctionMod::GlobalPoolAdded ,
                                Subset( { name } ) , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

}  // end( BendersBFunction::store_combination_of_linearizations )

/*--------------------------------------------------------------------------*/

void BendersBFunction::delete_linearization( const Index name ,
                                             ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 global_pool.delete_linearization( name );

 if( name == f_last_solution )    // the entry the sub-Block held is gone
  f_last_solution = Inf< Index >();

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
                                this , C05FunctionMod::GlobalPoolRemoved ,
                                Subset( { name } ) , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );
}  // end( BendersBFunction::delete_linearization )

/*--------------------------------------------------------------------------*/

void BendersBFunction::delete_linearizations( Subset && which , bool ordered ,
                                              ModParam issueMod ) {
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 global_pool.delete_linearizations( which , ordered );

 // the entry the sub-Block held may be among those gone
 if( which.empty() ||
     ( std::find( which.begin() , which.end() , f_last_solution ) !=
       which.end() ) )
  f_last_solution = Inf< Index >();

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 f_Observer->add_Modification( std::make_shared< BendersBFunctionMod >(
                                this , C05FunctionMod::GlobalPoolRemoved ,
                                std::move( which ) , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::write_dual_solution( Index name ) {

 auto solver = get_solver< CDASolver >();

 if( ! solver )
  throw( std::logic_error( "BendersBFunction::write_dual_solution: The sub-Blo"
                           "ck (if present) has no Solver attached to it." ) );

 if( name == Inf< Index >() ) {
  // Last computed linearization. Notice that only the dual solution
  // associated with the Constraint handled by this BendersBFunction are being
  // required.

  // what the Solver writes in the sub-Block is its own dual solution, hence
  // no linearization of the global pool is there any longer
  f_last_solution = Inf< Index >();

  // Guard each call: if the Solver cannot provide the requested dual info
  // (typical when infeasibility was detected without producing a dual
  // basis), do not call the corresponding getter -- it would throw. The
  // caller falls back to synthesizing the cut from inverted-bound rows.
  // A diagonal linearization with no dual solution is not there [see
  // has_linearization()], and one with the dual values of the mapping not
  // all written is refused: compute() has returned kError
  if( f_diagonal_linearization_required ) {
   if( ! f_par_cut ) {
    if( ( f_constraints_are_updated && f_dual_fetched ) ||
	solver->has_dual_solution() )
     fetch_dual_solution( solver , false );
    else
     throw( std::logic_error( "BendersBFunction::write_dual_solution: the "
			      "Solver of the sub-Block gives no dual "
			      "solution" ) );
    require_inner_duals( false , "get_linearization_coefficients" );
    }
   }
  else {
   vertical_duals( solver , false );
   require_inner_duals( false , "get_linearization_coefficients" );
   }
 }
 else
  // Linearization stored in the global pool
  write_dual_solution_from_global_pool( name );
}  // end( BendersBFunction::write_dual_solution )

/*--------------------------------------------------------------------------*/

bool ignore_constraint( RowConstraint * constraint ) {
 if( constraint->is_relaxed() )
  return( true );
 if( constraint->get_lhs() == -Inf< RowConstraint::RHSValue >() &&
     constraint->get_rhs() ==  Inf< RowConstraint::RHSValue >() )
  return( true );
 return( false );
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::fetch_dual_solution( CDASolver * solver ,
                                            const bool full )
{
 // the sub-Block may hold them already since the last compute()
 if( f_constraints_are_updated && ( f_dual_fetched >= ( full ? 2 : 1 ) ) )
  return;

 auto config = full ? f_get_dual_solution_config
                    : f_get_dual_solution_partial_config;

 // a linearization is made of the dual values of the Constraint in which
 // the Variable of the mapping appear, and its constant, unless it is
 // computed from the bound, of those of all the Constraint of the sub-Block:
 // a Solver that gives the dual solution of only a part of the sub-Block
 // (say, a LagrangianDualSolver whose components are solved by a dynamic
 // programming) leaves some of them with whatever value they had, and the
 // linearization would not be valid. All of them are therefore NaN before,
 // and those left so are recorded [see check_inner_duals()]
 forget_inner_duals();
 f_last_solution = Inf< Index >();   // what the sub-Block held is gone
 f_dual_fetched = f_dir_fetched = 0;
 f_dual_nan = 0;
 solver->get_dual_solution( config );

 // without a Configuration both ask for all the dual values
 const bool all = full || ( ( ! f_get_dual_solution_partial_config ) &&
			    ( ! f_get_dual_solution_config ) );
 f_dual_nan = check_inner_duals( all );
 f_dual_fetched = all ? 2 : 1;

 }  // end( BendersBFunction::fetch_dual_solution )

/*--------------------------------------------------------------------------*/

void BendersBFunction::fetch_dual_direction( CDASolver * solver ,
					     const bool full )
{
 // the sub-Block may hold it already since the last compute()
 if( f_constraints_are_updated && ( f_dir_fetched < 3 ) &&
     ( f_dir_fetched >= ( full ? 2 : 1 ) ) )
  return;

 auto config = full ? f_get_dual_direction_config
                    : f_get_dual_direction_partial_config;

 // as for the dual solution [see fetch_dual_solution()]
 forget_inner_duals();
 f_last_solution = Inf< Index >();
 f_dual_fetched = f_dir_fetched = 0;
 f_dual_nan = 0;
 solver->get_dual_direction( config );

 const bool all = full || ( ( ! f_get_dual_direction_partial_config ) &&
			    ( ! f_get_dual_direction_config ) );
 f_dual_nan = check_inner_duals( all );
 f_dir_fetched = all ? 2 : 1;

 }  // end( BendersBFunction::fetch_dual_direction )

/*--------------------------------------------------------------------------*/

void BendersBFunction::forget_inner_duals( double value )
{
 if( v_Block.empty() || ( ! v_Block.front() ) )
  return;

 auto forget = [ value ]( auto & c ) {
  if( ! c.is_relaxed() )
   c.set_dual( value );
  };

 std::queue< Block * > Q;
 Q.push( v_Block.front() );
 while( ! Q.empty() ) {
  auto block = Q.front();
  Q.pop();
  for( auto * sub_block : block->get_nested_Blocks() )
   Q.push( sub_block );

  block->for_each_constraint_group( [ & forget ]( const BaseGroup & group ) {
    for_each_as_any_of< FRowConstraint , BoxConstraint , ZOConstraint ,
			LB0Constraint , UB0Constraint , LBConstraint ,
			UBConstraint , NNConstraint , NPConstraint >(
							group , forget ); } );
  }
 }  // end( BendersBFunction::forget_inner_duals )

/*--------------------------------------------------------------------------*/

char BendersBFunction::check_inner_duals( bool all )
{
 // a row with lhs > rhs, whose dual value is not read [see
 // effective_dual_for_cut()], and one that is ignored, do not count
 const auto unwritten = []( RowConstraint & c ) {
  return( ( ! ignore_constraint( & c ) ) &&
	  ( ! ( c.get_lhs() > c.get_rhs() ) ) && std::isnan( c.get_dual() ) );
  };

 char nan = 0;
 for( auto c : v_constraints )
  if( c && unwritten( *c ) ) {
   nan = 1;
   break;
   }

 if( ( ! all ) || v_Block.empty() || ( ! v_Block.front() ) )
  return( nan );

 bool other = false;
 auto check = [ & other , & unwritten ]( auto & c ) {
  if( ( ! other ) && unwritten( c ) )
   other = true;
  };

 std::queue< Block * > Q;
 Q.push( v_Block.front() );
 while( ( ! Q.empty() ) && ( ! other ) ) {
  auto block = Q.front();
  Q.pop();
  for( auto * sub_block : block->get_nested_Blocks() )
   Q.push( sub_block );

  block->for_each_constraint_group( [ & check ]( const BaseGroup & group ) {
    for_each_as_any_of< FRowConstraint , BoxConstraint , ZOConstraint ,
			LB0Constraint , UB0Constraint , LBConstraint ,
			UBConstraint , NNConstraint , NPConstraint >(
							 group , check ); } );
  }

 return( other ? char( nan | 2 ) : nan );

 }  // end( BendersBFunction::check_inner_duals )

/*--------------------------------------------------------------------------*/

void BendersBFunction::require_inner_duals( bool constant ,
					    const char * where ) const
{
 if( ( f_dual_nan & 1 ) || ( constant && ( f_dual_nan & 2 ) ) )
  throw( std::logic_error( std::string( "BendersBFunction::" ) + where +
			   ": the Solver of the sub-Block gives no dual value "
			   "of a Constraint that the linearization reads (as "
			   "a LagrangianDualSolver does when that Constraint "
			   "is inside a component solved by a dynamic "
			   "programming or a MILP), hence no valid "
			   "linearization; compute() returned kError" ) );
 }

/*--------------------------------------------------------------------------*/

void BendersBFunction::get_linearization_coefficients
( FunctionValue * g , Range range , Index name ) {

 range.second = std::min( range.second , Index( v_x.size() ) );
 if( range.second <= range.first )
  return;

 // a no-good cut is given by its coefficients [see intNoGood]
 if( const auto eg = explicit_coefficients( name ) ) {
  std::copy( eg->begin() + range.first , eg->begin() + range.second , g );
  return;
  }

 if( ( name == Inf< Index >() ) && diagonal_coefficients() ) {
  std::copy( v_lin_g.begin() + range.first , v_lin_g.begin() + range.second ,
             g );
  return;
  }

 if( const auto kg = kept_coefficients( name ) ) {
  const auto w = inner_weight();
  for( Index i = range.first ; i < range.second ; ++i )
   g[ i - range.first ] = w * ( *kg )[ i ];
  return;
  }

 write_dual_solution( name );
 coefficients_from_duals( g , range );

}  // end( BendersBFunction::get_linearization_coefficients( * , range ) )


/*--------------------------------------------------------------------------*/

bool BendersBFunction::diagonal_coefficients( void )
{
 if( ! f_diagonal_linearization_required )
  return( false );

 if( f_lin_cached && f_constraints_are_updated &&
     ( f_lin_weight == inner_weight() ) && ( v_lin_g.size() == v_x.size() ) )
  return( true );

 v_lin_g.resize( v_x.size() );
 write_dual_solution( Inf< Index >() );
 if( ! v_lin_g.empty() )
  coefficients_from_duals( v_lin_g.data() , Range( 0 , v_x.size() ) );
 f_lin_weight = inner_weight();

 // only a dual solution actually given by the Solver is worth keeping
 f_lin_cached = ( f_dual_fetched > 0 );
 return( true );

 }  // end( BendersBFunction::diagonal_coefficients )

/*--------------------------------------------------------------------------*/

void BendersBFunction::coefficients_from_duals( FunctionValue * g ,
                                                Range range )
{
 const auto obj_sign =
  ( v_Block.front()->get_objective_sense() == Objective::eMin ) ? - 1 : 1;

 std::fill_n( g , range.second - range.first , 0 );

 for( Index j = 0 ; j < v_constraints.size() ; ++j ) {

  const auto constraint = get_constraint( j );
  if( ignore_constraint( constraint ) )
   continue;

  // of the BendersBFunction, the weight of the inner Block comprised
  const auto dual_value =
   inner_weight() * effective_dual_for_cut( constraint , j , obj_sign );

  if( dual_value == 0 )
   continue;

  if( obj_sign * dual_value >= 0 && v_sides[ j ] == eRHS )
   continue;

  if( obj_sign * dual_value <= 0 && v_sides[ j ] == eLHS )
   continue;

  for( Index i = range.first ; i < range.second ; ++i ) {
   g[ i - range.first ] += - dual_value * v_A[ j ][ i ];
  }
 }
}  // end( BendersBFunction::coefficients_from_duals )

/*--------------------------------------------------------------------------*/

void BendersBFunction::get_linearization_coefficients
( SparseVector & g , Range range , Index name ) {

 range.second = std::min( range.second , Index( v_x.size() ) );
 if( range.second <= range.first )
  return;

 // a no-good cut is given by its coefficients [see intNoGood], a
 // linearization of the global pool by those kept with it, if any
 const auto eg = explicit_coefficients( name );
 const auto kg = kept_coefficients( name );
 const bool cached = ( ! eg ) && ( ! kg ) && ( name == Inf< Index >() ) &&
                     diagonal_coefficients();
 if( ( ! eg ) && ( ! kg ) && ( ! cached ) )
  write_dual_solution( name );

 const auto obj_sign =
  ( v_Block.front()->get_objective_sense() == Objective::eMin ) ? - 1 : 1;

 if( g.nonZeros() == 0 ) {  // g contains no non-zero element
  g.resize( v_x.size() );
  g.reserve( range.second - range.first );
  for( Index i = range.first ; i < range.second ; ++i )
   g.insert( i ) = 0;
 }
 else {                     // g contains some non-zero elements
  if( static_cast< decltype( v_x.size() ) >( g.size() ) != v_x.size() )
   throw( std::invalid_argument( "BendersBFunction::get_linearization_"
                                 "coefficients: invalid SparseVector size" ) );

  for( Index i = range.first ; i < range.second ; ++i )
   g.coeffRef( i ) = 0;
 }

 if( eg ) {
  for( Index i = range.first ; i < range.second ; ++i )
   g.coeffRef( i ) = ( *eg )[ i ];
  return;
  }

 if( kg ) {
  const auto w = inner_weight();
  for( Index i = range.first ; i < range.second ; ++i )
   g.coeffRef( i ) = w * ( *kg )[ i ];
  return;
  }

 if( cached ) {
  for( Index i = range.first ; i < range.second ; ++i )
   g.coeffRef( i ) = v_lin_g[ i ];
  return;
  }

 for( Index j = 0; j < v_constraints.size(); ++j ) {

  const auto constraint = get_constraint( j );
  if( ignore_constraint( constraint ) )
   continue;

  // of the BendersBFunction, the weight of the inner Block comprised
  const auto dual_value =
   inner_weight() * effective_dual_for_cut( constraint , j , obj_sign );

  if( dual_value == 0 )
   continue;

  if( obj_sign * dual_value >= 0 && v_sides[ j ] == eRHS )
   continue;

  if( obj_sign * dual_value <= 0 && v_sides[ j ] == eLHS )
   continue;

  for( Index i = range.first ; i < range.second ; ++i )
   g.coeffRef( i ) += - dual_value * v_A[ j ][ i ];
 }
}  // end( BendersBFunction::get_linearization_coefficients( sv , range ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::get_linearization_coefficients
( FunctionValue * g , c_Subset & subset , const bool ordered , Index name ) {

 for( auto i : subset ) {
  if( i >= v_x.size() )
   throw( std::invalid_argument( "BendersBFunction::get_linearization_"
                                 "coefficients: invalid index: " +
                                 std::to_string( i ) + "." ) );
 }

 // a no-good cut is given by its coefficients [see intNoGood]
 if( const auto eg = explicit_coefficients( name ) ) {
  for( auto i : subset )
   *(g++) = ( *eg )[ i ];
  return;
  }

 if( const auto kg = kept_coefficients( name ) ) {
  const auto w = inner_weight();
  for( auto i : subset )
   *(g++) = w * ( *kg )[ i ];
  return;
  }

 if( ( name == Inf< Index >() ) && diagonal_coefficients() ) {
  for( auto i : subset )
   *(g++) = v_lin_g[ i ];
  return;
  }

 write_dual_solution( name );

 const auto obj_sign =
  ( v_Block.front()->get_objective_sense() == Objective::eMin ) ? - 1 : 1;

 std::fill_n( g , subset.size() , 0 );

 for( Index j = 0; j < v_constraints.size(); ++j ) {

  const auto constraint = get_constraint( j );
  if( ignore_constraint( constraint ) )
   continue;

  // of the BendersBFunction, the weight of the inner Block comprised
  const auto dual_value =
   inner_weight() * effective_dual_for_cut( constraint , j , obj_sign );

  if( dual_value == 0 )
   continue;

  if( obj_sign * dual_value >= 0 && v_sides[ j ] == eRHS )
   continue;

  if( obj_sign * dual_value <= 0 && v_sides[ j ] == eLHS )
   continue;

  Index k = 0;
  for( auto i : subset )
   g[ k++ ] += - dual_value * v_A[ j ][ i ];
 }
}  // end( BendersBFunction::get_linearization_coefficients( * , subset ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::get_linearization_coefficients
( SparseVector & g , c_Subset & subset , const bool ordered , Index name ) {

 // a no-good cut is given by its coefficients [see intNoGood], a
 // linearization of the global pool by those kept with it, if any
 const auto eg = explicit_coefficients( name );
 const auto kg = kept_coefficients( name );
 const bool cached = ( ! eg ) && ( ! kg ) && ( name == Inf< Index >() ) &&
                     diagonal_coefficients();
 if( ( ! eg ) && ( ! kg ) && ( ! cached ) )
  write_dual_solution( name );

 const auto obj_sign =
  ( v_Block.front()->get_objective_sense() == Objective::eMin ) ? - 1 : 1;

 if( g.nonZeros() == 0 ) {  // g contains no non-zero element
  g.resize( v_x.size() );
  g.reserve( subset.size() );
  for( auto i : subset ) {
   if( i >= v_x.size() )
    throw( std::invalid_argument( "BendersBFunction::get_linearization_"
                                  "coefficients: wrong index in subset: " +
                                  std::to_string( i ) ) );
   g.insert( i ) = 0;
  }
 }
 else {                     // g contains some non-zero elements
  if( static_cast< decltype( v_x.size() ) >( g.size() ) != v_x.size() )
   throw( std::invalid_argument( "BendersBFunction::get_linearization_"
                                 "coefficients: invalid SparseVector size" ) );

  for( auto i : subset ) {
   if( i >= v_x.size() )
    throw( std::invalid_argument( "BendersBFunction::get_linearization_"
                                  "coefficients: wrong index in subset: " +
                                  std::to_string( i ) ) );
   g.coeffRef( i ) = 0;
  }
 }

 if( eg ) {
  for( auto i : subset )
   g.coeffRef( i ) = ( *eg )[ i ];
  return;
  }

 if( kg ) {
  const auto w = inner_weight();
  for( auto i : subset )
   g.coeffRef( i ) = w * ( *kg )[ i ];
  return;
  }

 if( cached ) {
  for( auto i : subset )
   g.coeffRef( i ) = v_lin_g[ i ];
  return;
  }

 for( Index j = 0; j < v_constraints.size(); ++j ) {

  const auto constraint = get_constraint( j );
  if( ignore_constraint( constraint ) )
   continue;

  // of the BendersBFunction, the weight of the inner Block comprised
  const auto dual_value =
   inner_weight() * effective_dual_for_cut( constraint , j , obj_sign );

  if( dual_value == 0 )
   continue;

  if( obj_sign * dual_value >= 0 && v_sides[ j ] == eRHS )
   continue;

  if( obj_sign * dual_value <= 0 && v_sides[ j ] == eLHS )
   continue;

  for( auto i : subset )
   g.coeffRef( i ) += - dual_value * v_A[ j ][ i ];
 }
}  // end( BendersBFunction::get_linearization_coefficients( sv, subset ) )

/*--------------------------------------------------------------------------*/

Function::FunctionValue
BendersBFunction::compute_linearization_constant_from_bound() {

 // Since a diagonal linearization has been required, the sub-Block must be
 // feasible and, therefore, we can compute the linearization constant as
 // f(x) - g'x, where x are the active Variables of this BendersBFunction
 // and g are the coefficients of the linearization.

 // the coefficients of the diagonal linearization, computed only once
 std::vector< FunctionValue > gv;
 const bool cached = diagonal_coefficients() && f_lin_cached;
 const FunctionValue * g = v_lin_g.data();  // after it may have moved
 if( ! cached ) {
  gv.resize( v_x.size() );
  get_linearization_coefficients( gv.data() );
  g = gv.data();
  }
 else
  // and so is the constant, at the same point
  if( f_lin_alpha_cached && ( v_lin_x.size() == v_x.size() ) &&
      std::equal( v_x.begin() , v_x.end() , v_lin_x.begin() ,
                  []( ColVariable * x , FunctionValue v ) {
                   return( x->get_value() == v );
                   } ) )
   return( f_lin_alpha );

 auto solver = get_solver< CDASolver >();

 if( ! solver )
  throw( std::logic_error( "BendersBFunction::compute_linearization_constant_"
                           "from_bound: The sub-Block (if present) has no "
                           "Solver attached to it." ) );

 // g is that of the BendersBFunction, the bound is multiplied by the weight
 // of the inner Block [see inner_weight()] as the value is
 FunctionValue linearization_constant = 0;
 if( v_Block.front()->get_objective_sense() == Objective::eMin )
  linearization_constant = inner_weight() * solver->get_lb();
 else
  linearization_constant = inner_weight() * solver->get_ub();

 // a Solver that knows no finite bound, as a bundle-type one may not, gives
 // no linearization this way
 if( ! std::isfinite( linearization_constant ) )
  throw( std::logic_error( "BendersBFunction::compute_linearization_constant_"
                           "from_bound: the bound of the Solver of the "
                           "sub-Block is not finite" ) );

 for( Index i = 0 ; i < v_x.size() ; ++i )
  linearization_constant -= g[ i ] * v_x[ i ]->get_value();

 if( cached ) {
  v_lin_x.resize( v_x.size() );
  for( Index i = 0 ; i < v_x.size() ; ++i )
   v_lin_x[ i ] = v_x[ i ]->get_value();
  f_lin_alpha = linearization_constant;
  f_lin_alpha_cached = true;
  }

 return( linearization_constant );
}

/*--------------------------------------------------------------------------*/

Function::FunctionValue BendersBFunction::compute_linearization_constant(
                                                          bool diagonal ) {

 Function::FunctionValue alpha = 0;

 // The given dual value is associated with either the lower bound or the
 // upper bound constraint. This will help determine to which bound the given
 // dual is associated with.
 const auto obj_sign =
  ( v_Block.front()->get_objective_sense() == Objective::eMin ) ? - 1 : 1;

 auto update_alpha =
  [ &alpha , this , obj_sign ]( auto & c ) {

   if( ignore_constraint( & c ) )
    return;

   // Inverted row (lhs > rhs): synthesize the Farkas-equivalent cut term
   // directly, using both LHS and RHS handled by this BendersBFunction
   // with side-aware synthetic duals (see has_inverted_row()).
   if( c.get_lhs() > c.get_rhs() ) {
    auto idx_lhs = get_constraint_index( &c , eLHS );
    if( idx_lhs < Inf< Index >() ) {
     // synthetic dual = obj_sign on LHS side
     alpha += - FunctionValue( obj_sign ) * v_b[ idx_lhs ];
    }
    auto idx_rhs = get_constraint_index( &c , eRHS );
    if( idx_rhs < Inf< Index >() ) {
     // synthetic dual = -obj_sign on RHS side
     alpha += FunctionValue( obj_sign ) * v_b[ idx_rhs ];
    }
    return;
   }

   const auto dual_value = c.get_dual();

   if( dual_value == 0 )
    return;

   if( c.get_lhs() == c.get_rhs() ) { // Equality constraint

    auto b = c.get_lhs();

    Index index = Inf< Index >();
    if( obj_sign * dual_value > 0 )
     index = get_constraint_index( &c , eLHS );
    if( obj_sign * dual_value < 0 )
     index = get_constraint_index( &c , eRHS );
    if( index == Inf< Index >() )
     index = get_constraint_index( &c );

    if( index < Inf< Index >() ) {
     // This is a RowConstraint that is handled by this BendersBFunction
     b = v_b[ index ];
    }

    alpha += - dual_value * b;
    return;
   }
   else if( c.get_lhs() > -Inf< RowConstraint::RHSValue >() &&
            c.get_rhs() <  Inf< RowConstraint::RHSValue >() ) {
    // Two constraints (lower and upper bound).

    RowConstraint::RHSValue b = 0;
    if( obj_sign * dual_value >= 0 ) { // lower bound constraint
     auto index = get_constraint_index( &c , eLHS );
     if( index < Inf< Index >() )
      // Constraint handled by the BendersBFunction
      b = v_b[ index ];
     else
      b = c.get_lhs();
    }
    else { // upper bound constraint
     auto index = get_constraint_index( &c , eRHS );
     if( index < Inf< Index >() )
      // Constraint handled by the BendersBFunction
      b = v_b[ index ];
     else
      b = c.get_rhs();
    }

    alpha += - dual_value * b;
    return;
   }
   else { // Single inequality constraint
    const auto side = ( c.get_rhs() < Inf< RowConstraint::RHSValue >() ) ?
     eRHS : eLHS;

    RowConstraint::RHSValue b;
    const auto index = get_constraint_index( &c , side );
    if( index < Inf< Index >() )
     // Constraint handled by the BendersBFunction
     b = v_b[ index ];
    else
     b = ( side == eRHS ) ? c.get_rhs() : c.get_lhs();

    alpha += - dual_value * b;
    return;
   }
  };

 // how the dual of a cone enters the constant of the cut is an open point,
 // hence a cone that is not relaxed is refused rather than left out
 auto refuse_cone = []( ConeConstraint & c ) {
  if( ! c.is_relaxed() )
   throw( std::invalid_argument( "BendersBFunction::compute_linearization_"
				 "constant: the sub-Block has a " +
				 c.cone_name() + " (a ConeConstraint), whose"
				 " dual is not taken in a Benders cut" ) );
  };

 std::queue< Block * > Q;
 Q.push( v_Block.front() );
 while( ! Q.empty() ) {
  auto block = Q.front();
  Q.pop();
  for( auto * sub_block : block->get_nested_Blocks() )
   Q.push( sub_block );

  block->for_each_constraint_group( [ & update_alpha , & refuse_cone ]
				   ( const BaseGroup & group ) {
    for_each_as_any_of< FRowConstraint , BoxConstraint , ZOConstraint ,
			LB0Constraint , UB0Constraint , LBConstraint ,
			UBConstraint , NNConstraint , NPConstraint >(
						   group , update_alpha ) ||
     group.for_each_as< ConeConstraint >( refuse_cone ); } );
 }

 // the bounds implied by the type of a ColVariable, or its fixed value, have
 // no dual value stored anywhere: their part of the reduced cost is d, that
 // left by the rows and the OneVarConstraint [see reduced_cost()], and the
 // bound at which the column sits (the lower one if d > 0 in a minimization
 // or d < 0 in a maximization) adds d times it to the constant, a bound that
 // is 0 adding nothing; a vertical linearization has the multipliers of a
 // direction, whose d has no part of the Objective, hence the empty one
 const auto blck = v_Block.front();
 std::unique_ptr< FRealObjective > no_obj;
 if( ! diagonal )
  no_obj = std::make_unique< FRealObjective >( nullptr ,
					       new LinearFunction() );
 const auto min = ( blck->get_objective_sense() != Objective::eMax );

 auto type_bound = [ & alpha , & no_obj , blck , min ]( ColVariable & x ) {
  double bnd_l , bnd_u;
  if( x.is_fixed() )
   bnd_l = bnd_u = x.get_value();
  else {
   bnd_l = x.get_lb();
   bnd_u = x.get_ub();
   }
  // only a finite nonzero bound adds anything, an infinite one being the
  // side that d cannot point to at a dual feasible solution
  const auto nz = []( double b ) { return( std::isfinite( b ) && ( b != 0 ) );
                                   };
  if( ! ( nz( bnd_l ) || nz( bnd_u ) ) )
   return;

  double d;
  try {
   d = reduced_cost( x , no_obj.get() , true , blck );
   }
  catch( std::logic_error & e ) {
   throw( std::logic_error( "BendersBFunction::compute_linearization_"
			    "constant: the reduced cost of a Variable with a "
			    "nonzero bound of its type is needed, but " +
			    std::string( e.what() ) ) );
   }
  if( d == 0 )
   return;

  const double bnd = ( ( d > 0 ) == min ) ? bnd_l : bnd_u;
  if( nz( bnd ) )
   alpha += d * bnd;
  };

 Q.push( blck );
 while( ! Q.empty() ) {
  auto block = Q.front();
  Q.pop();
  for( auto * sub_block : block->get_nested_Blocks() )
   Q.push( sub_block );

  block->for_each_variable_group( [ & type_bound ]( const BaseGroup & g ) {
    g.for_each_as< ColVariable >( type_bound ); } );
  }

 return( alpha );
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::write_dual_solution_from_global_pool( Index name ) {

 // Take the dual solution from the global pool and write it into the
 // sub-Block.

 auto solution = global_pool.get_solution( name );

 if( name >= global_pool.size() || solution == nullptr )
  throw( std::invalid_argument( "BendersBFunction::write_dual_solution_from_"
                                "global_pool: linearization with name " +
                                std::to_string( name ) + " was not found." ) );

 if( name == f_last_solution )  // the sub-Block holds it already
  return;                       // nothing to do

 // the Solution holds the dual values [see intGPMaxSz]
 solution->write( v_Block.front() );
 f_last_solution = name;        // and recall what it holds
 f_dual_fetched = 0;            // which is not the dual solution of compute()
 f_dir_fetched = 0;             // nor its dual direction
 f_dual_nan = 0;
}  // end( BendersBFunction::write_dual_solution_from_global_pool )

/*--------------------------------------------------------------------------*/

Function::FunctionValue BendersBFunction::get_linearization_constant(
                                                                 Index name ) {

 if( name == Inf< Index >() ) {
  // Linearization just computed and not in the global pool yet.

  if( f_ng_cut )   // a no-good cut [see no_good_cut()]
   return( f_ng_alpha );

  auto solver = get_solver< CDASolver >();

  if( ! solver )
   throw( std::logic_error( "BendersBFunction::get_linearization_constant: "
                            "The sub-Block (if present) has no Solver "
                            "attached to it." ) );

  // TODO Maybe store the linearization computed below in case this
  // linearization is later inserted into the global pool

  if( f_diagonal_linearization_required ) {
   if( f_par_cut )   // the one of the replica [see pareto_cut()]
    return( f_par_alpha );
   if( is_linearization_constant_computed_from_bound() ) {
    // Compute the linearization constant from the linearization coefficients
    return( compute_linearization_constant_from_bound() );
   }
   else {
    // Compute the linearization constant from the dual solution, unless
    // the sub-Block holds it already, which must have all its dual values
    if( ( f_constraints_are_updated && f_dual_fetched ) ||
	solver->has_dual_solution() )
     fetch_dual_solution( solver , true );
    else
     throw( std::logic_error( "BendersBFunction::get_linearization_"
			      "constant: the Solver of the sub-Block gives "
			      "no dual solution" ) );
    require_inner_duals( true , "get_linearization_constant" );
    return( inner_weight() * compute_linearization_constant() );
   }
  }
  else {
   // "vertical" linearization
   if( f_p1_cut )   // the one of the phase one [see phase_one_cut()]
    return( f_p1_alpha );
   vertical_duals( solver , true );
   require_inner_duals( true , "get_linearization_constant" );
   return( inner_weight() * compute_linearization_constant( false ) );
  }
 }
 else {
  auto constant = global_pool.get_linearization_constant( name );
  if( constant == Inf< FunctionValue >() ) {
   // the linearization constant must be recomputed
   write_dual_solution_from_global_pool( name );
   constant = inner_weight() * compute_linearization_constant(
                          ! global_pool.is_linearization_vertical( name ) );
   global_pool.set_linearization_constant( constant , name );
  }
  return( constant );
 }
}  // end( BendersBFunction::get_linearization_constant )

/*--------------------------------------------------------------------------*/

ComputeConfig * BendersBFunction::get_ComputeConfig
( bool all , ComputeConfig * ocfg ) const {

 bool default_config = false;

 auto ccfg = ThinComputeInterface::get_ComputeConfig( all , ocfg );

 if( ! ccfg ) {
  default_config = true;
  ccfg = new ComputeConfig();
  ccfg->set_diff( ! all );
 }

 auto extra_config = dynamic_cast< SimpleConfiguration<
  std::map< std::string , Configuration * > > * >
  ( ccfg->f_extra_Configuration );

 if( ! extra_config ) {
  // The given extra Configuration pointer is either nullptr or does not have
  // the right type. Replace the extra Configuration with an appropriate one.
  delete ccfg->f_extra_Configuration;
  extra_config =
   new SimpleConfiguration< std::map< std::string , Configuration * > >;
  ccfg->f_extra_Configuration = extra_config;
 }

 auto inner_block = get_inner_block();

 // Retrieve the BlockConfig of the inner Block

 BlockConfig * bc = nullptr;

 auto bc_it = extra_config->f_value.find( "BlockConfig" );
 if( bc_it != extra_config->f_value.end() ) {
  // The map has a "BlockConfig" key. Try to cast the corresponding value.
  if( ( bc = dynamic_cast< BlockConfig * >( bc_it->second ) ) ) {
   bc->get( inner_block ); // use the given BlockConfig
  }
  else {
   // Whatever value is there, it is not a pointer to a BlockConfig.
   // Delete it.
   delete bc_it->second;
   bc_it->second = nullptr;
   if( inner_block ) {
    // If this BendersBFunction has an inner Block, extract a BlockConfig
    // from it.
    bc = OCRBlockConfig::get_right_BlockConfig( inner_block );
    bc_it->second = bc;
   }
  }
 }
 else {
  // The map has no "BlockConfig" key.
  if( inner_block ) {
   // If this BendersBFunction has an inner Block, extract a BlockConfig
   // from it and add it to the map.
   if( ( bc = OCRBlockConfig::get_right_BlockConfig( inner_block ) ) )
    extra_config->f_value[ "BlockConfig" ] = bc;
  }
 }

 // Retrieve the BlockSolverConfig of the inner Block

 BlockSolverConfig * bsc = nullptr;

 auto bsc_it = extra_config->f_value.find( "BlockSolverConfig" );
 if( bsc_it != extra_config->f_value.end() ) {
  // The map has a "BlockSolverConfig" key. Try to cast the corresponding
  // value.
  if( ( bsc = dynamic_cast< BlockSolverConfig * >( bsc_it->second ) ) ) {
   bsc->get( inner_block ); // use the given BlockSolverConfig
  }
  else {
   // Whatever value is there, it is not a pointer to a BlockSolverConfig.
   // Delete it.
   delete bsc_it->second;
   bsc_it->second = nullptr;
   if( inner_block ) {
    // If this BendersBFunction has an inner Block, extract a
    // BlockSolverConfig from it.
    bsc = RBlockSolverConfig::get_right_BlockSolverConfig( inner_block ,
							   ! all );
    bsc_it->second = bsc;
   }
  }
 }
 else {
  // The map has no "BlockSolverConfig" key.
  if( inner_block ) {
   // If this BendersBFunction has an inner Block, extract a BlockSolverConfig
   // from it and add it to the map.
   bsc = RBlockSolverConfig::get_right_BlockSolverConfig( inner_block ,
							  ! all );
   if( bsc )
    extra_config->f_value[ "BlockSolverConfig" ] = bsc;
  }
 }

 // Configuration for dual solution/direction

 if( f_get_dual_solution_config )
  extra_config->f_value[ "get_dual_solution" ] =
   f_get_dual_solution_config->clone();

 if( f_get_dual_direction_config )
  extra_config->f_value[ "get_dual_direction" ] =
   f_get_dual_direction_config->clone();

 if( f_get_dual_solution_partial_config )
  extra_config->f_value[ "get_dual_solution_partial" ] =
   f_get_dual_solution_partial_config->clone();

 if( f_get_dual_direction_partial_config )
  extra_config->f_value[ "get_dual_direction_partial" ] =
   f_get_dual_direction_partial_config->clone();

 // If this is the default Configuration, return nullptr

 if( default_config && extra_config->f_value.empty() ) {
  delete ccfg;
  ccfg = nullptr;
 }

 return( ccfg );
}  // end( BendersBFunction::get_ComputeConfig )

/*--------------------------------------------------------------------------*/
/*-------------------------- PRIVATE METHODS -------------------------------*/
/*--------------------------------------------------------------------------*/

bool BendersBFunction::zero_small_entries( RealVector & row , Index first )
 const {
 if( ( AZeroAbs <= 0 ) && ( AZeroRel <= 0 ) )
  return( false );  // only the zeros are small: nothing to do

 auto t = AZeroAbs;
 if( AZeroRel > 0 ) {
  FunctionValue max = 0;
  for( auto a : row )
   max = std::max( max , std::abs( a ) );
  t = std::max( t , AZeroRel * max );
  }

 bool changed = false;
 for( auto it = row.begin() + std::min( Index( row.size() ) , first ) ;
      it != row.end() ; ++it )
  if( ( *it != 0 ) && ( std::abs( *it ) <= t ) ) {
   *it = 0;
   changed = true;
   }

 return( changed );

}  // end( BendersBFunction::zero_small_entries )

/*--------------------------------------------------------------------------*/

void BendersBFunction::set_zero_threshold( idx_type par , double value )
{
 if( par == dblAZeroAbs ) {
  if( ! ( value >= 0 ) )
   throw( std::invalid_argument( "BendersBFunction::set_zero_threshold: "
                                 "dblAZeroAbs must be non-negative" ) );
  AZeroAbs = value;
  }
 else {
  if( ! ( ( value >= 0 ) && ( value < 1 ) ) )
   throw( std::invalid_argument( "BendersBFunction::set_zero_threshold: "
                                 "dblAZeroRel must be in [ 0 , 1 )" ) );
  AZeroRel = value;
  }

 Subset rows;
 for( Index i = 0 ; i < v_A.size() ; ++i )
  if( zero_small_entries( v_A[ i ] ) )
   rows.push_back( i );

 if( rows.empty() )
  return;

 // the rows of A have changed as if modify_rows() had been called on them

 f_constraints_are_updated = false;
 delete_explicit_linearizations( eModBlck , Observer::par2chnl( eModBlck ) );
 global_pool.reset_linearization_constants();
 global_pool.drop_coefficients();  // A has changed

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( eModBlck , Function::eModFValues ) ) )
  return;                  // noone is there: all done

 f_Observer->add_Modification( std::make_shared< BendersBFunctionModSbst >(
                                this ,
                                C05FunctionMod::AllLinearizationChanged ,
                                BendersBFunctionMod::ModifyRows ,
                                std::move( rows ) , true ,
                                Subset( {} ) , C05FunctionMod::NaNshift ,
                                Observer::par2concern( eModBlck ) ) ,
                               Observer::par2chnl( eModBlck ) );

}  // end( BendersBFunction::set_zero_threshold )

/*--------------------------------------------------------------------------*/

void BendersBFunction::update_constraints() {

 // the Modification of the sides are ignored until the end, also if an
 // exception crosses it
 FlagGuard ignore_modifications( f_ignore_modifications , true );

 for( Index i = 0 ; i < v_A.size() ; ++i ) {
  auto value = std::inner_product( v_x.begin() , v_x.end() , v_A[ i ].begin() ,
                                   v_b[ i ] , std::plus<>() ,
                                   []( ColVariable * var ,
                                       FunctionValue val ) {
                                    return( var->get_value() * val );
                                   } );
  if( v_sides[ i ] == eLHS )
   get_constraint( i )->set_lhs( value );
  else if( v_sides[ i ] == eRHS )
   get_constraint( i )->set_rhs( value );
  else
   get_constraint( i )->set_both( value );
 }

 f_constraints_are_updated = true;
}  // end( BendersBFunction::update_constraints )

/*--------------------------------------------------------------------------*/

BendersBFunction::function_value_behaviour
BendersBFunction::get_behaviour( Objective::of_type sense ,
                                 bool added_or_enforced_constraint ) const {

 if( sense == Objective::eMin ) { // minimization problem
  if( added_or_enforced_constraint ) // function value increases
   return( function_value_behaviour::increase );
  else // constraint was removed or relaxed: function value decreases
   return( function_value_behaviour::decrease );
 }
 else { // maximization problem
  if( added_or_enforced_constraint ) // function value increases
   return( function_value_behaviour::decrease );
  else // constraint was removed or relaxed: function value increases
   return( function_value_behaviour::increase );
 }
}  // end( BendersBFunction::get_behaviour )

/*--------------------------------------------------------------------------*/

BendersBFunction::function_value_behaviour
BendersBFunction::get_behaviour( std::shared_ptr< BlockModAD > mod ) {

 auto behaviour = function_value_behaviour::unchanged;

 retrieve_constraints();

 std::vector< Constraint * > affected_constraints;
 mod->get_elements( affected_constraints );

 for( auto affected_constraint : affected_constraints ) {
  for( const auto constraint : v_constraints ) {

   // Check whether the removed Constraint is still present in this
   // BendersBFunction.
   if( constraint == affected_constraint )
    throw( std::logic_error( "BendersBFunction::add_Modification(): "
                             "Some Constraint of the sub-Block was removed "
                             "from its own Block without firstly being "
                             "removed from this BendersBFunction." ) );

   if( behaviour == function_value_behaviour::unknown )
    continue; // We already know that the behaviour is unknown. Now, we only
              // check consistency, i.e., if this BendersBFunction has some of
              // the removed Constraints.

   auto new_behaviour = get_behaviour
    ( Objective::of_type
      ( affected_constraint->get_Block()->get_objective_sense() ) ,
      mod->is_added() );

   if( behaviour != function_value_behaviour::unchanged &&
       behaviour != new_behaviour )
    behaviour = function_value_behaviour::unknown;
   else
    behaviour = new_behaviour;
  }
 }
 return( behaviour );
}  // end( BendersBFunction::get_behaviour )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::keep_pool_after_removal( const Modification * mod ,
						Subset & which )
{
 const void * cell = nullptr;
 Subset positions;
 bool all = false;

 if( ! rmvd_rows( mod , cell , positions , all ) )
  return( false );   // the Modification does not say which rows went

 if( ( ! all ) && positions.empty() )
  return( true );    // no row went, the pool is untouched

 if( v_Block.empty() )
  return( false );

 for( Index i = 0 ; i < global_pool.size() ; ++i ) {
  if( ! global_pool.is_linearization_there( i ) )
   continue;

  // removing a row may make the sub-Block feasible, or its value smaller,
  // where a no-good cut says otherwise [see intNoGood]
  if( global_pool.is_explicit( i ) ) {
   global_pool.delete_linearization( i );
   which.push_back( i );
   continue;
   }

  auto solution = global_pool.get_solution( i );
  if( ! solution )
   continue;

  // the Solution drops what it held for those rows [see Solution::adapt()];
  // one that holds no dual values cannot say what they were
  std::vector< double > dropped;
  if( solution->adapt( v_Block.front() , *mod , dropped ) !=
      Solution::kAdapted )
   return( false );

  /* The dual variable of a removed row is gone: what is left satisfies the
   * dual constraints only if the multiplier of that row was zero, which is
   * what a simplex basis gives exactly. Anything else, a multiplier that a
   * barrier leaves small but nonzero included, is taken for nonzero, and the
   * entry goes. */
  if( std::any_of( dropped.begin() , dropped.end() ,
		   []( double d ) { return( d != 0 ); } ) ) {
   global_pool.delete_linearization( i );
   which.push_back( i );
   }
  }

 return( true );

 }  // end( BendersBFunction::keep_pool_after_removal )

/*--------------------------------------------------------------------------*/

void BendersBFunction::send_nuclear_modification
( const Observer::ChnlName chnl ) {
 // "nuclear modification" for Function: everything changed
 global_pool.invalidate();
 f_constraints_are_updated = false;
 if( f_Observer )
  f_Observer->add_Modification( std::make_shared< FunctionMod >(
                                 this , FunctionMod::NaNshift ) ,
                                chnl );
}  // end( BendersBFunction::send_nuclear_modification )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::has_constraint( Constraint * constraint ) {
 retrieve_constraints();
 if( std::find( std::begin( v_constraints ) , std::end( v_constraints ) ,
                constraint ) != std::end( v_constraints ) )
  return( true );
 return( false );
}  // end( BendersBFunction::has_constraint )

/*--------------------------------------------------------------------------*/

template< class T >
bool BendersBFunction::is_A_sparse( SparseMatrix< T > & matrix ) const {
 matrix.clear();
 if( v_A.empty() ) {
  return( true );
 }
 Index nnz = 0;
 auto max_nnz_for_sparsity = ( v_A.size() * v_A[ 0 ].size() ) / 4;
 matrix.reserve( max_nnz_for_sparsity );
 for( Index i = 0 ; i < v_A.size() ; ++i ) {
  for( Index j = 0 ; j < v_A[ i ].size() ; ++j ) {
   if( v_A[ i ][ j ] != T( 0 ) ) {
    ++nnz;
    matrix.insert( i , j , v_A[ i ][ j ] );
    if( nnz > max_nnz_for_sparsity ) {
     matrix.clear();
     return( false );
    }
   }
  }
 }
 return( true );
}  // end( BendersBFunction::is_A_sparse )

/*--------------------------------------------------------------------------*/

void BendersBFunction::retrieve_constraints() {
 if( v_paths_to_constraints.empty() )
  return; // no Constraint needs to be retrieved

 auto inner_block = get_inner_block();

 assert( inner_block );

 inner_block->generate_abstract_variables();
 inner_block->generate_abstract_constraints();

 v_constraints.resize( v_paths_to_constraints.size() );

 for( Index i = 0 ; i < v_sides.size() ; ++i ) {

  RowConstraint * constraint = nullptr;

  if( v_paths_to_constraints[ i ] )
   constraint = v_paths_to_constraints[ i ]->
    get_element< RowConstraint >( inner_block );

  if( ! constraint )
   throw( std::logic_error( "BendersBFunction::retrieve_constraints: "
                            "Constraint " + std::to_string( i ) +
                            " was not found." ) );

  v_constraints[ i ] = constraint;
 }

 v_paths_to_constraints.clear(); // paths are no longer needed
 f_constraints_are_updated = false;
}   // end( BendersBFunction::retrieve_constraints )

/*--------------------------------------------------------------------------*/

void BendersBFunction::add_constraints( const ConstraintVector & nc ) {
 if( v_paths_to_constraints.empty() ) {
  // There is no path to Constraint. We can add the given pointers to
  // Constraint directly.
  v_constraints.insert( v_constraints.end() , nc.begin() , nc.end() );
 }
 else {
  // This BendersBFunction still holds paths to Constraint.
  v_paths_to_constraints.reserve( v_paths_to_constraints.size() + nc.size() );
  for( auto & constraint : nc )
   v_paths_to_constraints.push_back
    ( std::make_unique< AbstractPath >( constraint , get_inner_block() ) );
  v_constraints.resize( v_paths_to_constraints.size() , nullptr );
 }
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::add_constraint( RowConstraint * constraint ) {
 add_constraints( std::vector< RowConstraint * >{ constraint } );
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::remove_constraints( Range range ) {
 if( v_paths_to_constraints.empty() ) {
  // There is no path to Constraint. We can remove the given pointers to
  // Constraint directly.
  v_constraints.erase( v_constraints.begin() + range.first ,
                       v_constraints.begin() + range.second );
 }
 else {
  // This BendersBFunction still holds paths to Constraint.
  v_paths_to_constraints.erase
   ( v_paths_to_constraints.begin() + range.first ,
     v_paths_to_constraints.begin() + range.second );
  v_constraints.resize( v_paths_to_constraints.size() );
 }
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::remove_constraints( const Subset & rows ) {

 // Assumption: "rows" is ordered

 if( ( ! rows.empty() ) && rows.back() >
     std::max( v_paths_to_constraints.size() , v_constraints.size() ) )
  throw( std::invalid_argument( "BendersBFunction::remove_constraints: "
                                "invalid constraint index " +
                                std::to_string( rows.back() ) + "." ) );

 auto remove = [ &rows ]( auto & v ) {
                auto it = v.begin();
                Index curr_index = 0;
                for( Subset::size_type i = 0 ; i < rows.size() ; ++i ) {
                 if( i > 0 && rows[ i ] == rows[ i - 1 ] )
                  continue; // already removed
                 it = v.erase( std::next( it , rows[ i ] - curr_index ) );
                 curr_index = rows[ i ] + 1;
                }
               };

 if( v_paths_to_constraints.empty() ) {
  // There is no path to Constraint. We can remove the pointers to the given
  // set of Constraint directly.
  remove( v_constraints );
 }
 else {
  // This BendersBFunction still holds paths to Constraint.
  remove( v_paths_to_constraints );
  v_constraints.resize( v_paths_to_constraints.size() );
 }
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::remove_constraints() {
 v_constraints.clear();
 v_paths_to_constraints.clear();
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::remove_constraint( Block::Index index ) {
 remove_constraints( Range( index , index + 1 ) );
}

/*--------------------------------------------------------------------------*/
/*----------------------------- GlobalPool ---------------------------------*/
/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::resize( Index size ) {
 if( size < this->size() ) {
  for( auto it = solutions.begin() + size ; it != solutions.end() ; ++it ) {
   delete *it;
   *it = nullptr;
  }
 }
 solutions.resize( size , nullptr );
 linearization_constants.resize( size , NaN );
 is_diagonal.resize( size );
 v_is_explicit.resize( size , false );
 v_coefficients.resize( size );
}  // end( BendersBFunction::GlobalPool::resize )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::store(
                                   FunctionValue linearization_constant ,
                                   Solution * solution , Index name ,
                                   bool diagonal_linearization ) {
 if( name >= size() )
  throw( std::invalid_argument( "BendersBFunction::GlobalPool::store: "
                                "invalid linearization name." ) );
 delete solutions[ name ];
 solutions[ name ] = solution;
 linearization_constants[ name ] = linearization_constant;
 is_diagonal[ name ] = diagonal_linearization;
 v_is_explicit[ name ] = false;
 std::vector< FunctionValue >().swap( v_coefficients[ name ] );
}  // end( BendersBFunction::GlobalPool::store )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::store(
                              FunctionValue linearization_constant ,
                              std::vector< FunctionValue > && coefficients ,
                              Index name , bool diagonal_linearization ) {
 if( name >= size() )
  throw( std::invalid_argument( "BendersBFunction::GlobalPool::store: "
                                "invalid linearization name." ) );
 delete solutions[ name ];
 solutions[ name ] = nullptr;
 linearization_constants[ name ] = linearization_constant;
 is_diagonal[ name ] = diagonal_linearization;
 v_is_explicit[ name ] = true;
 v_coefficients[ name ] = std::move( coefficients );
}  // end( BendersBFunction::GlobalPool::store( coefficients ) )

/*--------------------------------------------------------------------------*/

BendersBFunction::Subset BendersBFunction::GlobalPool::delete_explicit( void )
{
 Subset which;
 for( Index i = 0 ; i < size() ; ++i )
  if( is_explicit( i ) ) {
   delete_linearization( i );
   which.push_back( i );
   }
 return( which );
}  // end( BendersBFunction::GlobalPool::delete_explicit )

/*--------------------------------------------------------------------------*/

BendersBFunction::Subset BendersBFunction::GlobalPool::freeze(
					     FunctionValue w , Index n )
{
 Subset gone;
 for( Index i = 0 ; i < size() ; ++i ) {
  if( ( ! is_linearization_there( i ) ) || v_is_explicit[ i ] )
   continue;
  auto & g = v_coefficients[ i ];
  if( ( ! ( linearization_constants[ i ] < Inf< FunctionValue >() ) ) ||
      ( ( n > 0 ) && ( g.size() != n ) ) ) {
   delete_linearization( i );
   gone.push_back( i );
   continue;
   }
  for( auto & gi : g )
   gi *= w;
  delete solutions[ i ];
  solutions[ i ] = nullptr;
  v_is_explicit[ i ] = true;
  }
 return( gone );
}  // end( BendersBFunction::GlobalPool::freeze )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::remove_coefficients( Range range )
{
 for( Index i = 0 ; i < size() ; ++i )
  if( is_explicit( i ) ) {
   auto & g = v_coefficients[ i ];
   const auto stop = std::min( range.second , Index( g.size() ) );
   if( range.first < stop )
    g.erase( g.begin() + range.first , g.begin() + stop );
   }
}  // end( BendersBFunction::GlobalPool::remove_coefficients( range ) )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::remove_coefficients( const Subset & nms )
{
 for( Index i = 0 ; i < size() ; ++i )
  if( is_explicit( i ) ) {
   auto & g = v_coefficients[ i ];
   if( nms.empty() ) {
    g.clear();
    continue;
    }
   Index k = 0;
   auto nit = nms.begin();
   for( Index j = 0 ; j < g.size() ; ++j )
    if( ( nit != nms.end() ) && ( *nit == j ) )
     ++nit;
    else
     g[ k++ ] = g[ j ];
   g.resize( k );
   }
}  // end( BendersBFunction::GlobalPool::remove_coefficients( subset ) )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::GlobalPool::is_linearization_there( Index name ) const {
 if( name >= size() || std::isnan( linearization_constants[ name ] ) )
  return( false );
 return( true );
}  // end( BendersBFunction::GlobalPool::is_linearization_there )

/*--------------------------------------------------------------------------*/

bool BendersBFunction::GlobalPool::is_linearization_vertical( Index name )
 const {
 if( name >= size() || std::isnan( linearization_constants[ name ] ) )
  return( false );
 return( ! is_diagonal[ name ] );
}  // end( BendersBFunction::GlobalPool::is_linearization_vertical )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::store_combination_of_linearizations(
                                         c_LinearCombination & coefficients ,
			                 Index name , FunctionValue AAccMlt )
{
 if( name >= size() )
  throw( std::invalid_argument( "BendersBFunction::GlobalPool::store_combinati"
                                "on_of_linearizations: invalid global pool "
                                "name." ) );

 if( coefficients.empty() )
  throw( std::invalid_argument( "BendersBFunction::GlobalPool::store_combinati"
                                "on_of_linearizations: coefficients is "
                                "empty." ) );

 auto it = coefficients.begin();
 auto linearization_name = it->first;
 auto coeff = it->second;

 if( coeff < - AAccMlt )
  throw( std::invalid_argument( "BendersBFunction::GlobalPool::store_combinati"
                                "on_of_linearizations: invalid coefficient for"
                                " linearization with name " +
                                std::to_string( linearization_name ) +
                                ": " + std::to_string( coeff ) ) );

 auto first_solution = get_solution( linearization_name );
 if( ! first_solution )
  throw( std::invalid_argument( "BendersBFunction::GlobalPool::store_combinati"
                                "on_of_linearizations: linearization with "
                                "name " +
                                std::to_string( linearization_name ) +
                                ", given in the coefficients parameter, "
                                "does not exist." ) );

 auto solution = first_solution->scale( coeff );
 auto constant = coeff * linearization_constants[ linearization_name ];

 // the coefficients kept are combined as well, if all have them
 std::vector< FunctionValue > g = v_coefficients[ linearization_name ];
 for( auto & gi : g )
  gi *= coeff;
 bool keep_g = ! g.empty();

 FunctionValue coeff_sum_diagonal = 0;
 bool diagonal_linearization = is_diagonal[ linearization_name ];
 if( diagonal_linearization )
  coeff_sum_diagonal = coeff;

 for( ++it ; it != coefficients.end() ; ++it ) {
  linearization_name = it->first;
  coeff = it->second;

  auto next_solution = get_solution( linearization_name );
  if( ! next_solution ) {
   delete solution;
   throw( std::invalid_argument( "BendersBFunction::store_combination_of_"
                                 "linearizations: linearization with name " +
                                 std::to_string( linearization_name ) +
                                 ", given in the coefficients parameter, "
                                 "does not exist." ) );
  }

  if( coeff < - AAccMlt ) {
   delete solution;
   throw( std::invalid_argument(
     "BendersBFunction::GlobalPool::store_combinati"
     "on_of_linearizations: invalid coefficient for"
     " linearization with name " +
     std::to_string( linearization_name ) +
     ": " + std::to_string( coeff ) ) );
  }

  solution->sum( next_solution , coeff );
  constant += coeff * linearization_constants[ linearization_name ];

  const auto & gn = v_coefficients[ linearization_name ];
  if( keep_g && ( gn.size() == g.size() ) )
   for( Index i = 0 ; i < g.size() ; ++i )
    g[ i ] += coeff * gn[ i ];
  else
   keep_g = false;

  if( is_diagonal[ linearization_name ] ) {
   coeff_sum_diagonal += coeff;
   diagonal_linearization = true;
  }
 }

 if( diagonal_linearization &&
     std::abs( FunctionValue( 1 ) - coeff_sum_diagonal ) >
     AAccMlt * coefficients.size() ) {

  delete solution;
  throw( std::invalid_argument( "BendersBFunction::GlobalPool::store_combinati"
                                "on_of_linearizations: a non-convex "
                                "combination of diagonal linearizations has "
                                "been provided." ) );
 }

 this->store( constant , solution , name , diagonal_linearization );
 if( keep_g )
  v_coefficients[ name ] = std::move( g );

}  // end( BendersBFunction::GlobalPool::store_combination_of_linearizations )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::delete_linearization( const Index name ) {
 if( name >= size() )
  throw( std::invalid_argument( "GlobalPool::delete_linearization: invalid "
                                "linearization name: " +
                                std::to_string( name ) ) );

 linearization_constants[ name ] = NaN;
 delete solutions[ name ];
 solutions[ name ] = nullptr;
 v_is_explicit[ name ] = false;
 std::vector< FunctionValue >().swap( v_coefficients[ name ] );
}  // end( BendersBFunction::GlobalPool::delete_linearization )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::delete_linearizations( Subset & which ,
                                                          bool ordered )
{
 if( which.empty() ) {  // delete them all
  for( Index i = 0 ; i < size() ; ++i )
   if( is_linearization_there( i ) )
    delete_linearization( i );
  }
 else {                 // delete the given subset
  if( ! ordered )
   std::sort( which.begin() , which.end() );

  if( which.back() >= size() )
   throw( std::invalid_argument( "BendersBFunction::GlobalPool::delete_linea"
                                 "rizations: invalid linearization name." ) );

  for( auto i : which )
   if( is_linearization_there( i ) )
    delete_linearization( i );
  }
 }

/*--------------------------------------------------------------------------*/

BendersBFunction::GlobalPool::~GlobalPool() {
 for( auto solution : solutions )
  delete solution;
}

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::deserialize
( const netCDF::NcGroup & group ) {

 auto gs = group.getDim( "BendersBFunction_MaxGlob" );
 const auto global_pool_size = gs.isNull() ? 0 : gs.getSize();

 for( auto & solution : solutions )
  delete solution;

 solutions.assign( global_pool_size , nullptr );
 linearization_constants.assign( global_pool_size , NaN );
 is_diagonal.assign( global_pool_size , true );
 v_is_explicit.assign( global_pool_size , false );
 v_coefficients.assign( global_pool_size , {} );

 if( global_pool_size ) {

  ::deserialize( group , "BendersBFunction_Constants" , global_pool_size ,
                 linearization_constants , false , false );

  auto nct = group.getVar( "BendersBFunction_Type" );
  if( nct.isNull() )
   throw( std::logic_error( "BendersBFunction::GlobalPool::deserialize: "
                            "BendersBFunction_Type was not found." ) );

  for( Index i = 0 ; i < global_pool_size ; ++i ) {
   int type;
   nct.getVar( { i } , &type );
   is_diagonal[ i ] = ( type != 0 );

   auto gi = group.getGroup( "BendersBFunction_Sol_" + std::to_string( i ) );
   if( ! gi.isNull() )
    solutions[ i ] = Solution::new_Solution( gi );

   // a linearization stored with its coefficients [see store()]
   auto ci = group.getVar( "BendersBFunction_Coef_" + std::to_string( i ) );
   if( ! ci.isNull() ) {
    auto nc = group.getDim( "BendersBFunction_NumCoef" );
    if( nc.isNull() )
     throw( std::logic_error( "BendersBFunction::GlobalPool::deserialize: "
                              "BendersBFunction_NumCoef was not found." ) );
    v_coefficients[ i ].resize( nc.getSize() );
    if( nc.getSize() )
     ci.getVar( v_coefficients[ i ].data() );
    v_is_explicit[ i ] = true;
    }
  }
 }

 auto nic = group.getDim( "BendersBFunction_ImpCoeffNum" );
 if( ( ! nic.isNull() ) && ( nic.getSize() ) ) {
  important_linearization_lin_comb.resize( nic.getSize() );

  auto ncCI = group.getVar( "BendersBFunction_ImpCoeffInd" );
  if( ncCI.isNull() )
   throw( std::logic_error( "BendersBFunction::GlobalPool::deserialize: "
                            "BendersBFunction_ImpCoeffInd was not found." ) );

  auto ncCV = group.getVar( "BendersBFunction_ImpCoeffVal" );
  if( ncCV.isNull() )
   throw( std::logic_error( "BendersBFunction::GlobalPool::deserialize: "
                            "BendersBFunction_ImpCoeffVal was not found." ) );

  for( Index i = 0 ; i < important_linearization_lin_comb.size() ; ++i ) {
   ncCI.getVar( { i } , &( important_linearization_lin_comb[ i ].first ) );
   ncCV.getVar( { i } , &( important_linearization_lin_comb[ i ].second ) );
  }
 }
 else
  important_linearization_lin_comb.clear();

}  // end( BendersBFunction::GlobalPool::deserialize )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::serialize( netCDF::NcGroup & group ) const {

 const auto global_pool_size = size();

 if( global_pool_size ) {
  auto size_dim = group.addDim( "BendersBFunction_MaxGlob" ,
				global_pool_size );

  std::vector< int > type( global_pool_size );
  for( Index i = 0 ; i < global_pool_size ; ++i )
   type[ i ] = is_diagonal[ i ] ? 1 : 0;

  group.addVar( "BendersBFunction_Type" , netCDF::NcByte() , size_dim )
   .putVar( { 0 } , { global_pool_size } , type.data() );

  group.addVar( "BendersBFunction_Constants" , netCDF::NcDouble() , size_dim )
   .putVar( { 0 } , { global_pool_size } , linearization_constants.data() );

  for( Index i = 0 ; i < global_pool_size ; ++i ) {
   if( ! solutions[ i ] )
    continue;

   auto gi = group.addGroup( "BendersBFunction_Sol_" + std::to_string( i ) );
   solutions[ i ]->serialize( gi );
  }

  // the linearizations stored with their coefficients [see store()], all
  // of them having one per active Variable
  netCDF::NcDim coef_dim;
  for( Index i = 0 ; i < global_pool_size ; ++i ) {
   if( ! is_explicit( i ) )
    continue;

   if( coef_dim.isNull() )
    coef_dim = group.addDim( "BendersBFunction_NumCoef" ,
                             v_coefficients[ i ].size() );
   auto ci = group.addVar( "BendersBFunction_Coef_" + std::to_string( i ) ,
                           netCDF::NcDouble() , coef_dim );
   if( ! v_coefficients[ i ].empty() )
    ci.putVar( v_coefficients[ i ].data() );
  }
 }

 if( ! important_linearization_lin_comb.empty() ) {
  auto linearization_dim = group.addDim
   ( "BendersBFunction_ImpCoeffNum" ,
     important_linearization_lin_comb.size() );

  auto linearization_coeff_index = group.addVar
   ( "BendersBFunction_ImpCoeffInd" , netCDF::NcInt() , linearization_dim );

  auto linearization_coeff_value = group.addVar
   ( "BendersBFunction_ImpCoeffVal" , netCDF::NcDouble() , linearization_dim );

  for( Index i = 0 ; i < important_linearization_lin_comb.size() ; ++i ) {
   linearization_coeff_index.putVar
    ( { i } , important_linearization_lin_comb[ i ].first );
   linearization_coeff_value.putVar
    ( { i } , important_linearization_lin_comb[ i ].second );
  }
 }
}  // end( BendersBFunction::GlobalPool::serialize )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::clone( const GlobalPool & global_pool ) {

 for( auto & solution : solutions ) {
  delete solution;
  solution = nullptr;
 }

 if( this->size() < global_pool.size() ) {
  // resize this GlobalPool to accomodate the given elements
  this->resize( global_pool.size() );
 }

 std::copy( global_pool.is_diagonal.cbegin() ,
            global_pool.is_diagonal.cend() ,
            is_diagonal.begin() );

 std::copy( global_pool.v_is_explicit.cbegin() ,
            global_pool.v_is_explicit.cend() ,
            v_is_explicit.begin() );
 std::fill( v_is_explicit.begin() + global_pool.size() ,
            v_is_explicit.end() , false );

 std::copy( global_pool.v_coefficients.cbegin() ,
            global_pool.v_coefficients.cend() ,
            v_coefficients.begin() );
 for( auto it = v_coefficients.begin() + global_pool.size() ;
      it != v_coefficients.end() ; ++it )
  std::vector< FunctionValue >().swap( *it );

 std::copy( global_pool.linearization_constants.cbegin() ,
            global_pool.linearization_constants.cend() ,
            linearization_constants.begin() );

 // the places past those of the given GlobalPool hold no linearization
 std::fill( linearization_constants.begin() + global_pool.size() ,
            linearization_constants.end() , NaN );

 important_linearization_lin_comb =
  global_pool.important_linearization_lin_comb;

 auto this_solution = solutions.begin();
 for( const auto & given_solution : global_pool.solutions ) {
  if( given_solution )
   *this_solution = given_solution->clone();
  else
   *this_solution = nullptr;
  ++this_solution;
 }
}  // end( BendersBFunction::GlobalPool::clone )

/*--------------------------------------------------------------------------*/

void BendersBFunction::GlobalPool::clone( GlobalPool && global_pool ) {

 for( auto & solution : solutions ) {
  delete solution;
  solution = nullptr;
 }

 // The size of the GlobalPool will be at least the size it currently has.
 const auto size = std::max( this->size() , global_pool.size() );

 is_diagonal = std::move( global_pool.is_diagonal );

 v_is_explicit = std::move( global_pool.v_is_explicit );

 v_coefficients = std::move( global_pool.v_coefficients );

 linearization_constants = std::move( global_pool.linearization_constants );

 important_linearization_lin_comb =
  std::move( global_pool.important_linearization_lin_comb );

 solutions = std::move( global_pool.solutions );
 global_pool.solutions.clear();

 // Possibly resize this GlobalPool so that it has at least the same size it
 // had before.

 this->resize( size );

}  // end( BendersBFunction::GlobalPool::clone )

/*--------------------------------------------------------------------------*/
/*------------------------- BendersBFunctionState --------------------------*/
/*--------------------------------------------------------------------------*/

void BendersBFunctionState::deserialize( const netCDF::NcGroup & group ) {
 global_pool.deserialize( group );
}

/*--------------------------------------------------------------------------*/

void BendersBFunctionState::serialize( netCDF::NcGroup & group ) const {
 State::serialize( group );
 global_pool.serialize( group );
}

/*--------------------------------------------------------------------------*/

BendersBFunctionState::BendersBFunctionState( const BendersBFunction * f ) {
 if( ! f )
  return;

 global_pool.clone( f->global_pool );
}

/*--------------------------------------------------------------------------*/
/*-------------------- End File BendersBFunction.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
