/*--------------------------------------------------------------------------*/
/*------------------------ File LagBFunction.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the LagBFunction class, which is derived from both a
 * C05Function and a Block and implements the concept of the Lagrangian
 * function of some Block (the unique sub-Block of LagBFunction when "seen"
 * as a Block) w.r.t. a given set of linear terms.
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Enrico Gorgone \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Antonio Frangioni, Enrico Gorgone, Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*---------------------------- IMPLEMENTATION ------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------- MACROS -----------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef NDEBUG
 #define CHECK_SOLUTIONS 0
 /* CHECK_SOLUTIONS, coded bit-wise, activates some checks about the solutions
  * that are generated and used to compute linearizations. This should not be
  * necessary, and it's costly, but it may be useful to catch some bugs in the
  * inner Block and/or its Solver.
  *
  * - bit 0: the feasibility of the solutions is checked
  *
  * - bit 1: the objective value returned by the Solver is compared with the
  *          value as computed by FRealObjective
  *
  * - bit 2: during store_combination_of_linearizations(), all the Solution
  *          are printed together with their coefficients, and the combined
  *          final solution is printed as well
  */
#else
 #define CHECK_SOLUTIONS 0
 // never change this
#endif

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <algorithm>
#include <functional>
#include <numeric>
#include <queue>
#include <utility>

#include "BlockSolverConfig.h"

#include "BoxSolver.h"

#include "FRowConstraint.h"

#include "LagBFunction.h"

#include "AbstractPath.h"

#include "RBlockConfig.h"

#include "RowConstraintSolution.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*-------------------------- LOCAL FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// runs a cleanup when it goes out of scope, also when an exception crosses it
/** Used to give back the locks that LagBFunction takes on the inner Block
 * and to stop ignoring Modification [see f_play_dumb], so that an exception
 * (say, a std::bad_alloc while a Modification is built) does not leave the
 * inner Block locked by f_id; dismiss() cancels the cleanup when the caller
 * takes it over. */

template< class F > class OnExit {
 public:
  explicit OnExit( F f ) : f_f( std::move( f ) ) {}
  ~OnExit() { if( f_on ) f_f(); }
  void dismiss( void ) { f_on = false; }
  OnExit( const OnExit & ) = delete;
  OnExit & operator=( const OnExit & ) = delete;
 private:
  F f_f;
  bool f_on = true;
 };

/*--------------------------------------------------------------------------*/
/// true if mod, or a Modification nested in it, adds or removes elements
/** True if the Modification, or any of those nested in it at any depth if
 * it is a GroupModification, adds or removes Variable or Constraint, be it
 * an abstract one or a physical one that says so [see
 * Modification::changes_structure()]: those that a Solution may have to be
 * adapted to [see Solution::adapt()]. */

bool changes_structure_within( const Modification * mod )
{
 if( const auto gmod = memo_cast< const GroupModification * >( mod ) ) {
  for( const auto & sub : gmod->sub_Modifications() )
   if( changes_structure_within( sub.get() ) )
    return( true );
  return( false );
  }

 return( Modification::changes_structure( mod->changes() ) );
 }

/*--------------------------------------------------------------------------*/
/// adapts sol to the Modification in mod that add or remove elements
/** Passes to Solution::adapt() each Modification in mod, at any depth of
 * the GroupModification and in the order they have been issued, that adds
 * or removes Variable or Constraint [see changes_structure_within()], so
 * that sol fits block after each of them; the others are not passed, since
 * a physical one that changes the data only would get kInvalid from a
 * Solution that reads the physical Modification without dropping anything
 * for it. The answer is kInvalid as soon as one is, kAdapted if one is and
 * kUnchanged otherwise, as that of Solution::adapt(). */

Solution::adapt_result adapt_to_structure( Solution * sol ,
					   const Block * block ,
					   const Modification * mod )
{
 if( const auto gmod = memo_cast< const GroupModification * >( mod ) ) {
  auto res = Solution::kUnchanged;
  for( const auto & sub : gmod->sub_Modifications() ) {
   const auto r = adapt_to_structure( sol , block , sub.get() );
   if( r == Solution::kInvalid )
    return( r );
   if( r == Solution::kAdapted )
    res = r;
   }
  return( res );
  }

 if( ! Modification::changes_structure( mod->changes() ) )
  return( Solution::kUnchanged );

 std::vector< double > dropped;
 return( sol->adapt( block , *mod , dropped ) );
 }

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register LagBFunctionState to the State factory

SMSpp_insert_in_factory_cpp_0( LagBFunctionState );

/*--------------------------------------------------------------------------*/
/*------------------------------ LOCAL TYPES -------------------------------*/
/*--------------------------------------------------------------------------*/

using p_LF = LinearFunction *;

using p_QF = DQuadFunction *;

using SConf_p_p = SimpleConfiguration< std::pair< Configuration * ,
						  Configuration * > >;

/*--------------------------------------------------------------------------*/
/*----------------------- LOCAL const AND constexpr ------------------------*/
/*--------------------------------------------------------------------------*/

static constexpr Function::FunctionValue NaN = FunctionMod::NaNshift;

static constexpr Function::FunctionValue INF = FunctionMod::INFshift;

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/
/// orders the pairs ( Variable , value ) of gpool_el::quad_sq by Variable

static bool by_variable( const std::pair< const Variable * , double > & a ,
			 const std::pair< const Variable * , double > & b )
{
 return( std::less< const Variable * >()( a.first , b.first ) );
 }

/*--------------------------------------------------------------------------*/
/// the nonzero changes of the quadratic coefficients that mod carries
/** The pairs ( x_j , \f$ \Delta q_j \f$ ) of a DQuadFunctionModRngd or
 * DQuadFunctionModSbst whose \f$ \Delta q_j \f$ is nonzero; empty for any
 * other Modification. */

static std::vector< std::pair< const Variable * , double > > quad_deltas(
					       const Modification * mod )
{
 std::vector< std::pair< const Variable * , double > > qd;
 auto add = [ & qd ]( const auto & vars , const auto & delta ) {
  if( vars.size() == delta.size() )
   for( std::size_t i = 0 ; i < vars.size() ; ++i )
    if( delta[ i ].second != 0 )
     qd.emplace_back( vars[ i ] , delta[ i ].second );
  };

 if( const auto qm = memo_cast< const DQuadFunctionModRngd * >( mod ) )
  add( qm->vars() , qm->delta() );
 else
  if( const auto qm = memo_cast< const DQuadFunctionModSbst * >( mod ) )
   add( qm->vars() , qm->delta() );

 return( qd );
 }

/*--------------------------------------------------------------------------*/
/// the nonzero changes of the quadratic coefficients of removed Variable
/** The pairs ( x_j , \f$ - q_j \f$ ) of a DQuadFunctionModVarsRngd or
 * DQuadFunctionModVarsSbst whose q_j is nonzero; known is set to false if
 * mod is neither, and then the quadratic coefficients are not known. */

static std::vector< std::pair< const Variable * , double > > quad_removal(
				      const Modification * mod , bool & known )
{
 std::vector< std::pair< const Variable * , double > > qd;
 auto add = [ & qd ]( const auto & vars , const auto & delta ) {
  for( std::size_t i = 0 ; i < vars.size() ; ++i )
   if( delta[ i ] != 0 )
    qd.emplace_back( vars[ i ] , delta[ i ] );
  };

 known = true;
 if( const auto qm = memo_cast< const DQuadFunctionModVarsRngd * >( mod ) )
  add( qm->vars() , qm->quadratic_delta() );
 else
  if( const auto qm = memo_cast< const DQuadFunctionModVarsSbst * >( mod ) )
   add( qm->vars() , qm->quadratic_delta() );
  else
   known = false;

 return( qd );
 }

/*--------------------------------------------------------------------------*/

template< typename T >
static void Compact( std::vector< T > & g , Function::c_Subset & B )
{
 // takes a "dense" n-vector g and "compacts" it deleting the elements whose
 // indices are in B; all elements of B must be in the range 0 .. n, B must
 // be ordered in increasing sense
 // the remaining entries in g are shifted left of the minimum possible
 // amount in order to fill the holes left by the deleted ones
 // g is *not* resized in here
 //
 // since T may be a "large" type, elements of T are moved rather than copied
 //
 // g is finally resized to the final size

 auto Bit = B.begin();
 auto i = *( Bit++ );
 auto git = g.begin() + ( i++ );

 for( ; Bit != B.end() ; ++i ) {
  auto h = *( Bit++ );
  while( i < h )
   *( git++ ) = std::move( g[ i++ ] );
  }

 std::copy( std::make_move_iterator( g.begin() + i ) ,
	    std::make_move_iterator( g.end() ) , git );

 g.resize( g.size() - B.size() );

 }  // end( Compact )

/*--------------------------------------------------------------------------*/
/*--------------------------- class LagBFunction ---------------------------*/
/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register LagBFunction to the Block factory
SMSpp_insert_in_factory_cpp_1( LagBFunction );

/*--------------------------------------------------------------------------*/
/*--------------------- CONSTRUCTOR AND DESTRUCTOR -------------------------*/
/*--------------------------------------------------------------------------*/

LagBFunction::LagBFunction( Block * innerblock , Observer * observer )
 : C05Function() , IsConvex( true ) , InnrSlvr( 0 ) , NoSol( false ) ,
   ChkState( false ) , PushCostToOwner( true ) , f_cost_tol( 1e-12 ) ,
   f_active_dirty( true ) , f_lazy_eval( false ) , f_quad_mem( false ) ,
   f_max_glob( 0 ) ,
   LastSolution( 0 ) , VarSol( true ) , f_yb( -INF ) ,
   f_play_dumb( false ) , f_dirty_Lc( false ) , f_c_changed( false ) ,
   f_Lc( -1 ) , LPMaxSz( 1 ) , f_BSC( nullptr ) , f_lBSC( nullptr ) ,
   f_lBSC_on( false ) , f_CC( nullptr ) ,
   f_CC_changed( false ) , f_allCC( nullptr ) , f_BS( nullptr ) ,
   f_id( this )
{
 // set the pointer to the sub-Block (B) - - - - - - - - - - - - - - - - - - -
 if( innerblock )
  set_inner_block( innerblock );

 // set the observer pointer - - - - - - - - - - - - - - - - - - - - - - - - -
 if( observer )
  register_Observer( observer );

 init_CC();

 }  // end( LagBFunction::LagBFunction )

/*--------------------------------------------------------------------------*/

LagBFunction::~LagBFunction( void )
{
 guts_of_destructor();
 delete f_BS;
 delete f_chk_cfg;
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::clear( void )
{
 // delete all the Lagrangian terms (and the ColVariable with them)
 clear_lp();
 v_readA.clear();
 v_readb.clear();

 // delete the auxiliary data structure for computing the Lagrangian costs
 CostMatrix.clear();
 v_tmpCP.clear();

 // delete the global pool (do not issue any Modification because clear()
 // is only meant to be called right before destroying the Function, any
 // Solver attached to it should have been done with long ago
 if( ! NoSol )  // ... if there is anything to delete
  for( Index i = 0 ; i < f_max_glob ; ++i )
   delete g_pool[ i ].sol;
 g_pool.clear();
 f_max_glob = 0;
 f_yb = -INF;  // since b is empty, there are no nonzeros
 }

/*--------------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/

void LagBFunction::set_inner_block( Block * innerblock , bool deleteold )
{
 // the inner Block given again is not deleted: it is left as it is, or
 // with deleteold == false only its costs are read again [see
 // switch_PushCostToOwner()]
 const bool again = ( ! v_Block.empty() ) &&
                    ( innerblock == v_Block.front() );
 if( again && deleteold )
  return;

 // the terms deserialize() has read are on the Variable of the old one
 v_readA.clear();
 v_readb.clear();

 // an existing inner Block different from the new one is cleaned up, and
 // deleted if so asked
 if( ( ! v_Block.empty() ) && ( ! again ) )
  guts_of_destructor( deleteold );

 if( ! innerblock )  // the LagBFunction is left with no inner Block
  return;

 v_Block.resize( 1 );
 v_Block.front() = innerblock;
 innerblock->set_f_Block( this );

 // the LagBFunction "is always listening" [see anyone_there()]: tell it to
 // the inner Block, which otherwise issues no Modification until a Solver
 // is registered to it
 innerblock->anyone_there( true );

 // ensure the Objective of the inner Block is defined (and therefore the
 // Variable need to) because LagBFunction checks it
 innerblock->generate_abstract_variables();
 innerblock->generate_objective();

 const auto frobj = innerblock->get_objective< FRealObjective >();
 if( ! frobj )
  throw( std::invalid_argument(
			   "inner Block Objective not a FRealObjective" ) );

 IsConvex = ( frobj->get_sense() == Objective::eMax );

 if( PushCostToOwner ) {
  // Clear data structures (in case of reuse)
  v_Obj.clear();
  v_ObjIsQuad.clear();
  v_ObjW.clear();
  v_BlockBFS.clear();
  Block2Idx.clear();
  CostMatrix.clear();

  // BFS traversal of Block tree starting from innerblock
  // each Block with the weight of its Objective in the LagBFunction
  std::queue< std::pair< Block * , double > > q;
  q.push( { innerblock , innerblock->get_objective_weight() } );

  while( ! q.empty() ) {
   auto [ curr , w ] = q.front(); q.pop();

   Index h = v_BlockBFS.size();
   v_BlockBFS.push_back( curr );
   Block2Idx[ curr ] = h;

   FRealObjective * obj = memo_cast< FRealObjective * >(
						     curr->get_objective() );
   // the Lagrangian costs are written in the linear coefficients of the
   // Objective of each Block: a Function that has none, e.g., the
   // PolyhedralFunction of a PolyhedralFunctionBlock in its natural
   // representation, has to be linearized by the BlockConfig of the Block
   if( ( ! obj ) ||
       ( ( ! dynamic_cast< const p_LF >( obj->get_function() ) ) &&
         ( ! dynamic_cast< const p_QF >( obj->get_function() ) ) ) )
    throw( std::invalid_argument(
	       "LagBFunction::set_inner_block: the Objective of a " +
	       curr->classname() + " in the inner Block is neither a linear "
	       "nor a quadratic FRealObjective (a PolyhedralFunctionBlock has "
	       "to be in its linearized representation)" ) );
   v_Obj.push_back( obj );
   v_ObjW.push_back( w );

   bool isQuad = dynamic_cast< const p_QF >( obj->get_function() ) != nullptr;
   v_ObjIsQuad.push_back( isQuad );

   // Init CostMatrix for each Block's objective
   if( ! isQuad ) {
    const auto & rp = static_cast< p_LF >( obj->get_function() )->get_v_var();
    m_column cm( rp.size() );
    for( Index i = 0 ; i < rp.size() ; ++i )
     cm[ i ].first = rp[ i ].second;
    CostMatrix.emplace_back( std::move( cm ) );
    }
   else {
    const auto & rp = static_cast< p_QF >( obj->get_function() )->get_v_var();
    m_column cm( rp.size() );
    for( Index i = 0 ; i < rp.size() ; ++i )
     cm[ i ].first = std::get< 1 >( rp[ i ] );
    CostMatrix.emplace_back( std::move( cm ) );
    }

   for( Index i = 0 ; i < curr->get_number_nested_Blocks() ; ++i )
    q.push( { curr->get_nested_Block( i ) ,
              w * curr->get_nested_Block( i )->get_objective_weight() } );
   }
  }
 else {
  // if we are not pushing the cost to the owner, build a single CostMatrix
  CostMatrix.clear();  // ensure empty

  m_column cm;
  auto * fn = frobj->get_function();

  if( auto * lf = dynamic_cast< p_LF >( fn ) ) {
   const auto & rp = lf->get_v_var();
   cm.resize( rp.size() );
   for( Index i = 0 ; i < rp.size() ; ++i )
    cm[ i ].first = rp[ i ].second;
   }
  else
   if( auto * qf = dynamic_cast< p_QF >( fn ) ) {
    const auto & rp = qf->get_v_var();
    cm.resize( rp.size() );
    for( Index i = 0 ; i < rp.size() ; ++i )
     cm[ i ].first = std::get< 1 >( rp[ i ] );
    }
   else
    throw( std::invalid_argument( "Unsupported objective function type" ) );

  CostMatrix.emplace_back( std::move( cm ) );

  // Also fill BFS metadata to keep the structure coherent
  v_Obj.clear();
  v_ObjIsQuad.clear();
  v_ObjW.clear();
  v_BlockBFS.clear();
  Block2Idx.clear();

  v_Obj.push_back( frobj );
  v_ObjW.push_back( innerblock->get_objective_weight() );
  v_ObjIsQuad.push_back( dynamic_cast< const p_QF >( fn ) != nullptr );
  v_BlockBFS.push_back( innerblock );
  Block2Idx[ innerblock ] = 0;
  }

 v_tmpCP.clear();                // no terms to be stealthily added to obj yet
 v_tmpCP.resize( v_Obj.size() ); // one entry per objective block

 f_c_changed = false;  // Lagrangian costs are still == to original costs
 f_dirty_Lc = ! LagPairs.empty();  // ... hence they have to be updated,
                                   // unless the Lagrangian term is empty
 f_Lc = -1;            // the Lipschitz constant must be computed

 }  // end( LagBFunction::set_inner_block )

/*--------------------------------------------------------------------------*/

void LagBFunction::set_dual_pairs( v_dual_pair && dp )
{
 clear_lp();       // ensure we are starting from a "tabula rasa"
 v_readA.clear();  // what deserialize() has read is replaced as well
 v_readb.clear();
 for( auto & tmp : v_tmpCP )
  tmp.clear();     // no terms to be stealthily added to obj yet

 #ifndef NDEBUG
  // check that all the pairs in dp have distinct variables
  if( dp.size() > 1 ) {
   std::vector< Index > sorted( dp.size() );
   std::iota( sorted.begin() , sorted.end() , 0 );
   std::sort( sorted.begin() , sorted.end() ,
	      [ dp ]( Index i , Index j ) {
	       return( std::less< ColVariable * >{}( dp[ i ].first ,
						     dp[ j ].first ) );
	       } );
   for( Index i = 0 ; i < dp.size() - 1 ; ++i )
    if( dp[ sorted[ i ] ].first == dp[ sorted[ i + 1 ] ].first )
     throw( std::invalid_argument( "LagBFunction::set_dual_pairs: repeated "
				   "ColVariable in dp[ " +
				   std::to_string( sorted[ i ] ) +
				   " ] and dp[ "
				   + std::to_string( sorted[ i + 1 ] ) + " ]"
				   ) );
   }
 #endif

 // construct the auxiliary structure CostMatrix which is used to update the
 // Lagrangian cost vector
 //
 // CostMatrix is a vector of pairs < c_j , A_j > indexed like the primal
 // variable x_j = obj->get_active_var( j ). c_j is the original cost (which
 // would no longer be available in obj and therefore need to be stored
 // somewhere, and A_j is v_coeff_pair: a vector of pairs < i , a_{ij} >
 // (index of the ColVariable among the active ones in the LagBFunction, real
 // coefficient) describing the linear function y A^j required to compute the
 // Lagrangian cost c_j - y A^j

 add_to_CostMatrix( dp );

 // save the dual pairs in the LagPairs data structure
 LagPairs = std::move( dp );
 f_lp_idx.clear();
 update_lp_idx();

 // ensure that LagBFunction is the Observer of the LinearFunction
 for( auto & p : LagPairs )
  p.second->register_Observer( this );

 f_yb = -INF;                       // b == 0
 for( auto const & lp : LagPairs )  // ... unless otherwise proven
  if( static_cast< p_LF >( lp.second )->get_constant_term() ) {
   f_yb = NaN; break;               // if so, yb has to be computed
   }

 // Lagrangian costs have to be updated unless by chance they are still the
 // original ones and the newly set Lagrangian term is actually empty
 f_dirty_Lc = f_c_changed || ( ! LagPairs.empty() );

 }  // end( LagBFunction::set_dual_pairs )

/*--------------------------------------------------------------------------*/

void LagBFunction::set_variables( std::vector< ColVariable * > && y )
{
 if( y.size() != v_readA.size() )
  throw( std::invalid_argument( "LagBFunction::set_variables: " +
				std::to_string( y.size() ) + " ColVariable "
				"for " + std::to_string( v_readA.size() ) +
				" Lagrangian terms read by deserialize()" ) );
 if( y.empty() )
  return;

 v_dual_pair dp;
 dp.reserve( y.size() );
 for( Index i = 0 ; i < y.size() ; ++i )
  dp.emplace_back( y[ i ] , new LinearFunction( std::move( v_readA[ i ] ) ,
						v_readb[ i ] ) );

 set_dual_pairs( std::move( dp ) );  // which clears v_readA and v_readb

 }  // end( LagBFunction::set_variables )

/*--------------------------------------------------------------------------*/

void LagBFunction::set_ComputeConfig( const ComputeConfig * scfg )
{
 auto inner_block = get_inner_block();
 if( ! inner_block )
  throw( std::logic_error( "incomplete LagBFunction configured" ) );

 if( scfg )
  if( scfg->f_extra_Configuration ) {
   BlockConfig * BC = nullptr;
   BlockSolverConfig * BSC = nullptr;

   if( auto scpp = dynamic_cast< SConf_p_p * >(
			                   scfg->f_extra_Configuration ) ) {
    if( scpp->f_value.first ) {
     BSC = dynamic_cast< BlockSolverConfig * >( scpp->f_value.first );
     if( ! BSC ) throw( std::invalid_argument(
      "LagBFunction::set_ComputeConfig: invalid extra_Configuration.fist" ) );
     }
    else
     if( ! scfg->diff() )  // if not in differential mode
      set_default_inner_BlockSolverConfig();  // reset the BlockSolverConfig

    if( scpp->f_value.second ) {
     BC = dynamic_cast< BlockConfig * >( scpp->f_value.second );
     if( ! BC ) throw( std::invalid_argument(
     "LagBFunction::set_ComputeConfig: invalid extra_Configuration.second" ) );
     }
    else
     if( ! scfg->diff() )  // if not in differential mode
      set_default_inner_BlockConfig();  // reset the BlockConfig
    }
   else
    if( ! ( BC = dynamic_cast< BlockConfig * >(
				            scfg->f_extra_Configuration ) ) )
     if( ! ( BSC = dynamic_cast< BlockSolverConfig * >(
				            scfg->f_extra_Configuration ) ) )
      throw( std::invalid_argument(
	   "LagBFunction::set_ComputeConfig: invalid extra_Configuration" ) );

   if( BC )     // set the BlockConfig of the inner Block, if any
    BC->apply( inner_block );

   if( BSC ) {  // set the BlockSolverConfig of the inner Block, if any
    if( f_BSC ) {
     // if a previous clear()-ed BSC is present, apply() it so as to "clean"
     // the Block for the arrival of the new one
     // BlockSolverConfig is in "set mode", since this would reset everything
     f_BSC->apply( inner_block );
     delete f_BSC;                     // delete the old one
     }

    // apply the new BlockSolverConfig through a private copy, which then
    // remains, clear()-ed, as the cleanup object: having done the apply()
    // itself, it records the registered Solver and its cleared apply()
    // removes exactly them [see BlockSolverConfig::apply()]
    const auto nslv = inner_block->get_registered_solvers().size();
    f_BSC = BSC->clone();
    f_BSC->apply( inner_block );
    f_BSC->clear();
    f_last_slv = nullptr;  // the inner Solver may be a new one

    // a LagBFunction told that it has no inner Solver [see intInnrSlvr]
    // uses the first of those that this BlockSolverConfig has added, if any
    if( ( InnrSlvr == Inf< Index >() ) &&
	( inner_block->get_registered_solvers().size() > nslv ) )
     set_par( intInnrSlvr , int( nslv ) );
    }
   }
  else {  // scfg->f_extra_Configuration is nullptr
   if( ! scfg->diff() )  // if not in differential mode
    set_default_inner_Block_configuration();  // reset everything
   }
 else     // scfg == nullptr
  set_default_inner_Block_configuration();  // reset everything

 // finally, set the parameters of LagBFunction itself: this needs to be
 // done last because it may change some of the parameters of the Solver
 // used to solve the inner Block, that may not exist before the
 // extra Configuration is apply()-ed to the inner Block
 //
 // note that the inner Solver may be changing and some other parameters
 // actually are parameters of the inner Solver; thus, ensure that the
 // change in InnrSlvr is acted upon first
 if( scfg )
  for( const auto & pair : scfg->int_pars )
   if( pair.first == "intInnrSlvr" )
    set_par( intInnrSlvr , pair.second );

 // a "factory reset" forgets the parameters given before; the defaults
 // reach the current inner Solver, but they are not kept for a new one,
 // which keeps those of its BlockSolverConfig [see f_allCC]
 if( ( ! scfg ) || ( ! scfg->diff() ) ) {
  f_allCC->clear();
  f_allCC->set_diff( true );
  f_allCC->set_relax( true );
  clear_idx_pars();
  f_keep_pars = false;
  OnExit keep( [ this ]() { f_keep_pars = true; } );
  ThinComputeInterface::set_ComputeConfig( nullptr );
  }

 if( ! scfg )
  return;

 // now do all the rest, as the differential ComputeConfig it is now; a
 // name unknown while there is no inner Solver, or while the one of a lazy
 // BlockSolverConfig is still to come, may be one of its parameters, and it
 // is kept for it as one given by index [see add_par()], to be checked
 // against it if scfg is not relaxed [see v_pnd_chk]
 const auto give = [ this , scfg ]( const auto & pars , par_kind kind ) {
  for( const auto & pair : pars ) {
   if( set_par( pair.first , pair.second ) )
    continue;
   if( ! naming_Solver() ) {
    add_par( std::string( pair.first ) ,
	     std::decay_t< decltype( pair.second ) >( pair.second ) );
    if( ! scfg->relax() )
     v_pnd_chk.emplace_back( pair.first , kind );
    }
   else if( ! scfg->relax() )
    throw( std::invalid_argument( "LagBFunction::set_ComputeConfig: invalid "
				  + std::string( par_kind_name( kind ) ) +
				  " parameter name " + pair.first ) );
   }
  };
 give( scfg->int_pars , par_kind::eInt );
 give( scfg->dbl_pars , par_kind::eDbl );
 give( scfg->str_pars , par_kind::eStr );
 give( scfg->vint_pars , par_kind::eVInt );
 give( scfg->vdbl_pars , par_kind::eVDbl );
 give( scfg->vstr_pars , par_kind::eVStr );

 }  // end( LagBFunction::set_ComputeConfig )

/*--------------------------------------------------------------------------*/

void LagBFunction::set_lazy_inner_BlockSolverConfig( BlockSolverConfig * bsc )
{
 if( f_lBSC ) {
  // if it has been applied, the clear()-ed copy removes the Solver it has
  // registered to the inner Block
  if( f_lBSC_on && ( ! v_Block.empty() ) )
   f_lBSC->apply( v_Block.front() );
  delete f_lBSC;
  }

 f_lBSC = bsc;
 f_lBSC_on = false;
 f_last_slv = nullptr;  // the inner Solver may be a new one

 }  // end( LagBFunction::set_lazy_inner_BlockSolverConfig )

/*--------------------------------------------------------------------------*/

void LagBFunction::apply_lazy_inner_BlockSolverConfig( void )
{
 if( ( ! lazy_inner_BlockSolverConfig_pending() ) || v_Block.empty() )
  return;

 auto inner = v_Block.front();
 const auto nslv = inner->get_registered_solvers().size();
 f_lBSC->set_diff( BlockSolverConfig::eAddMode );
 f_lBSC->apply( inner );
 f_lBSC->clear();
 f_lBSC_on = true;
 f_last_slv = nullptr;  // the inner Solver may be a new one
 if( inner->get_registered_solvers().size() > nslv )
  set_par( intInnrSlvr , int( nslv ) );

 }  // end( LagBFunction::apply_lazy_inner_BlockSolverConfig )

/*--------------------------------------------------------------------------*/

void LagBFunction::set_par( idx_type par , int value )
{
 if( par < intLastAlgParTCI ) {
  add_par( int_par_idx2str( par ) , value );
  return;
  }

 if( par >= intLastLagBFPar ) {
  if( auto is = naming_Solver() )
   add_par( is->int_par_idx2str( int_par_lbf( par ) ) , value );
  else  // kept until the inner Solver can give its name [see naming_Solver()]
   set_idx_par( v_pnd_int , par , int( value ) );
  return;
  }

 switch( par ) {
  case( intLPMaxSz ):  // intLPMaxSz- - - - - - - - - - - - - - - - - - - - -
   if( value < 1 )
    throw( std::invalid_argument( "LagBFunction::set_par: intLPMaxSz "
                                  "must be positive" ) );
   if( LPMaxSz != value ) {
    LPMaxSz = value;
    add_par( "intMaxSol" , value );
    }
   break;
  case( intGPMaxSz ):  // intGPMaxSz- - - - - - - - - - - - - - - - - - - - -
   if( value < 0 )
    throw( std::invalid_argument( "LagBFunction::set_par: intGPMaxSz "
                                  "must be non-negative" ) );
   if( ( LastSolution< Inf< Index >() ) && ( LastSolution >= g_pool.size() ) )
    // LastSolution is undefined: ensure it remains so even if
    LastSolution = value;         // the global pool grows
   // note: if the global pool shrinks and LastSolution is one of the deleted
   //       ones it is >= value, which automatically means "undefined"
   if( g_pool.size() > Index( value ) ) {
    if( ! NoSol )  // ... if there are Solution a all
     for( auto it = g_pool.begin() + value ; it != g_pool.end() ; ++it  )
      delete it->sol;

    if( f_max_glob > Index( value ) ) {
     f_max_glob = value;
     update_f_max_glob();
     }
    }
   g_pool.resize( value );
   break;
  case( intInnrSlvr ): { // intInnrSlvr - - - - - - - - - - - - - - - - - -
   // a negative value means no inner Solver at all [see intInnrSlvr]
   const Index nis = ( value < 0 ) ? Inf< Index >() : Index( value );
   if( nis != InnrSlvr ) {
    InnrSlvr = nis;
    f_last_slv = nullptr;  // the new one gets all the parameters
    }
   break;
   }
  case( intNoSol ):  // intNoSol - - - - - - - - - - - - - - - - - - - - - -
   if( ( value > 0 ) && ( NoSol == false ) ) {
    NoSol = true;
    // setting NoSol == true when it was false: throw away all Solution
    // currently stored in the global pool
    for( Index i = 0 ; i < f_max_glob ; ++i )
     if( g_pool[ i ].sol ) {
      delete g_pool[ i ].sol;
      // any surely nonzero address
      g_pool[ i ].sol = reinterpret_cast < Solution * >( this );
      }
    break;
    }
   if( ( value == 0 ) && ( NoSol == true ) ) {
    NoSol = false;
    // setting NoSol == false when it was true: has to cleanup all the
    // global pool since the information there is not reliable (no
    // Solution is a real Solution)
    for( Index i = 0 ; i < f_max_glob ; ++i )
     g_pool[ i ].sol = nullptr;
    f_max_glob = 0;

    // if somebody is listening (assuming issueMod == eModBlck)
    if( f_Observer && ( f_Observer->issue_mod( eModBlck ) ) )
     // issue a LagBFunctionMod with type() == GlobalPoolRemoved and
     // which().empty(); however, shift() == 0 since the function itself
     // has not really changed
     f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                    this , C05FunctionMod::GlobalPoolRemoved ,
                                    Subset() , 64 , 0 , true ) ,
                                   eModBlck );
    }
   break;
  case( intChkState ):  // intChkState - - - - - - - - - - - - - - - - - - -
   ChkState = ( value > 0 );
   break;
  case( intPoolExtMem ):  // intPoolExtMem - - - - - - - - - - - - - - - - - -
   f_lazy_eval = ( value != 0 );  // 1 = re-read via sol->write (lazy)
   break;
  case( intPoolQuadMem ):  // intPoolQuadMem - - - - - - - - - - - - - - - - -
   // the entries stored before keep no squares, those stored after do
   f_quad_mem = ( value != 0 );
   if( ! f_quad_mem )
    for( auto & el : g_pool )
     el.quad_sq = {};
   break;
  case( intPoolSides ):  // intPoolSides - - - - - - - - - - - - - - - - - - -
   f_pool_sides = ( value != 0 );
   break;
  case( intPushCostToOwner ): // intPushCostToOwner - - - - - - - - - - - - -
   if( const bool new_val = ( value != 0 ) ; PushCostToOwner != new_val ) {
    if( get_inner_block() && ( ! v_Obj.empty() ) )
     switch_PushCostToOwner( new_val );
    else
     PushCostToOwner = new_val;
    }
  }
 }  // end( LagBFunction::set_par( int ) )

/*--------------------------------------------------------------------------*/

void LagBFunction::switch_PushCostToOwner( bool push )
{
 auto inner = get_inner_block();

 // the Lagrangian costs are written where the current choice says, which is
 // where they have to be taken away from: the Objective is given back its
 // original costs before CostMatrix is rebuilt out of it
 cleanup_inner_objective();

 // set_inner_block() forgets the terms that deserialize() has read and are
 // still waiting for their y [see set_variables()], which are still good
 auto readA = std::move( v_readA );
 auto readb = std::move( v_readb );

 // CostMatrix for the new choice, with the original costs and then the
 // columns A_j of LagPairs; add_to_CostMatrix() names y_i as
 // LagPairs.size() + i, hence LagPairs is moved out while it works
 const auto rebuild = [ & ]( bool p ) {
  PushCostToOwner = p;
  set_inner_block( inner , false );
  v_dual_pair lp;
  lp.swap( LagPairs );
  OnExit back( [ & ]() { LagPairs.swap( lp ); } );
  add_to_CostMatrix( lp );
  };

 try {
  rebuild( push );
  }
 catch( ... ) {  // e.g., an Objective of a sub-Block that is not linear
  rebuild( ! push );
  v_readA = std::move( readA );
  v_readb = std::move( readb );
  throw;
  }

 v_readA = std::move( readA );
 v_readb = std::move( readb );

 // v_active, rebuilt out of the new CostMatrix, and the Lagrangian costs
 // are written by the next compute(); the function is the same, hence the
 // global pool and the Observer are not affected
 f_active_dirty = true;
 f_dirty_Lc = ! LagPairs.empty();

 }  // end( LagBFunction::switch_PushCostToOwner )

/*--------------------------------------------------------------------------*/

void LagBFunction::set_par( idx_type par , double value )
{
 if( par == dblCostTol ) {
  f_cost_tol = value;
  return;
  }

 if( par < dblLastAlgParTCI ) {
  add_par( dbl_par_idx2str( par ) , value );
  return;
  }

 if( par >= dblLastLagBFPar ) {
  if( auto is = naming_Solver() )
   add_par( is->dbl_par_idx2str( dbl_par_lbf( par ) ) , value );
  else  // kept until the inner Solver can give its name [see naming_Solver()]
   set_idx_par( v_pnd_dbl , par , double( value ) );
  return;
  }

 switch( par ) {
  case( dblRelAcc ):   add_par( "dblRelAcc"   , value ); break;
  // given to the Solver of the inner Block in its scale by compute()
  // a NaN is "not given", and given after a value it gives back to the
  // inner Solver the default, i.e., no cutoff and no absolute accuracy
  case( dblAbsAcc ):
   f_abs_acc = ( std::isnan( value ) && ( ! std::isnan( f_abs_acc ) ) ) ?
               INF : value;
   break;
  case( dblUpCutOff ):
   f_up_cut = ( std::isnan( value ) && ( ! std::isnan( f_up_cut ) ) ) ?
              INF : value;
   break;
  case( dblLwCutOff ):
   f_lw_cut = ( std::isnan( value ) && ( ! std::isnan( f_lw_cut ) ) ) ?
              - INF : value;
   break;
  case( dblRAccLin ):  add_par( "dblRAccSol"  , value ); break;
  case( dblAAccLin ):  add_par( "dblAAccSol"  , value );
  }
 }  // end( LagBFunction::set_par( double ) )

/*--------------------------------------------------------------------------*/

void LagBFunction::set_value_estimate( double lo , double up )
{
 // the inner Solver may yet change, or there is none, or the inner Block
 // counts for nothing: the estimate is dropped
 if( lazy_inner_BlockSolverConfig_pending() )
  return;
 auto is = inner_Solver();
 const double w = inner_weight();
 if( ( ! is ) || ( ! ( w > 0 ) ) )
  return;

 // y b at the current value of the multipliers, as compute() makes it
 double yb = 0;
 if( f_yb != -INF )  // b may have nonzeros (f_yb may be NaN or INF)
  for( const auto & lp : LagPairs )
   yb += static_cast< p_LF >( lp.second )->get_constant_term() *
         lp.first->get_value();

 const auto to_inner = [ w , yb ]( double c ) {
  return( ( std::abs( c ) < INF ) ? ( c - yb ) / w : c );
  };
 is->set_value_estimate( to_inner( lo ) , to_inner( up ) );

 }  // end( LagBFunction::set_value_estimate )

/*--------------------------------------------------------------------------*/

void LagBFunction::deserialize( const netCDF::NcGroup & group )
{
 guts_of_destructor();  // cleanup whatever is there now

 // ensure f_CC is there (it is deleted in guts_of)
 init_CC();

 // now the inner Block - - - - - - - - - - - - - - - - - - - - - - - - - - -

 netCDF::NcGroup sb = group.getGroup( "Block" );
 if( sb.isNull() )
  throw( std::invalid_argument( "LagBFunction::deserialize: the group Block "
				"is missing" ) );

 auto inner = new_Block( sb , this );
 if( ! inner )
  throw( std::invalid_argument( "LagBFunction::deserialize: the group Block "
				"does not describe a Block" ) );

 set_inner_block( inner );

 // now the Lagrangian term < y , g( x ) > = < y , A x + b > - - - - - - - - -
 // the g_i( x ) wait for their y [see set_variables()]

 auto nvd = group.getDim( "NumVar" );
 const Index n = nvd.isNull() ? 0 : nvd.getSize();
 auto nzd = group.getDim( "NumNonzero" );
 const Index nnz = nzd.isNull() ? 0 : nzd.getSize();

 std::vector< Index > nnz_at_row( n , 0 );
 std::vector< double > A;
 std::vector< AbstractPath > paths;
 if( nnz ) {
  SMSpp_di_unipi_it::deserialize( group , "NumNonzeroAtRow" , n , nnz_at_row ,
				  false );
  SMSpp_di_unipi_it::deserialize( group , "A" , nnz , A , false );
  paths = AbstractPath::vector_deserialize( group.getGroup( "AbstractPath" ) );
  if( paths.size() != nnz )
   throw( std::invalid_argument( "LagBFunction::deserialize: the group "
				 "AbstractPath does not have NumNonzero "
				 "paths" ) );
  if( std::accumulate( nnz_at_row.begin() , nnz_at_row.end() , Index( 0 ) )
      != nnz )
   throw( std::invalid_argument( "LagBFunction::deserialize: "
				 "NumNonzeroAtRow does not add up to "
				 "NumNonzero" ) );
  }

 std::vector< double > b;
 if( ! SMSpp_di_unipi_it::deserialize( group , "b" , n , b ) )
  b.assign( n , 0 );

 v_readA.assign( n , {} );
 for( Index i = 0 , k = 0 ; i < n ; ++i ) {
  v_readA[ i ].reserve( nnz_at_row[ i ] );
  for( Index l = 0 ; l < nnz_at_row[ i ] ; ++l , ++k ) {
   auto x = paths[ k ].get_element< ColVariable >( inner );
   if( ! x )
    throw( std::invalid_argument( "LagBFunction::deserialize: the path " +
				  std::to_string( k ) + " does not lead to a "
				  "ColVariable of the inner Block" ) );
   v_readA[ i ].emplace_back( x , A[ k ] );
   }
  }
 v_readb = std::move( b );

 // the name, as Block::deserialize() reads it- - - - - - - - - - - - - - - -
 // Block::deserialize() is not called since it issues an NBModification,
 // which a LagBFunction does not take from itself: as set_inner_block() and
 // set_dual_pairs(), this is supposed to be called before the LagBFunction
 // gets an Observer

 netCDF::NcGroupAtt gname = group.getAtt( "name" );
 if( gname.isNull() )
  f_name.clear();
 else
  gname.getValues( f_name );

 }  // end( LagBFunction::deserialize )

/*--------------------------------------------------------------------------*/
/*-------------------- Methods for handling Modification -------------------*/
/*--------------------------------------------------------------------------*/

void LagBFunction::add_dual_pairs( v_dual_pair && dp , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( dp.empty() )  // adding nothing
  return;          // cowardly (and silently) return

 // update CostMatrix- - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 add_to_CostMatrix( dp );

 // if b == 0, check if this remains true- - - - - - - - - - - - - - - - - - -
 if( f_yb == -INF )
  for( auto const & el : dp )
   if( static_cast< p_LF >( el.second )->get_constant_term() ) {
    f_yb = NaN; break;  // if not, yb has to be computed
    }

 f_dirty_Lc = true;  // Lagrangian costs have to be updated
 f_Lc = -1;          // the Lipschitz constant must be computed

 // ensure that LagBFunction is the Observer of the new LinearFunction
 for( auto & p : dp )
  p.second->register_Observer( this );

 // merge the list of dual Lagrangian pairs  - - - - - - - - - - - - - - - - -
 // be sure to use std::make_move_iterator() to have the contents of lp moved
 // into LagPairs rather than copied

 Index k = LagPairs.size();
 LagPairs.insert( LagPairs.end() , std::make_move_iterator( dp.begin() ) ,
		                   std::make_move_iterator( dp.end() ) );
 update_lp_idx( k );

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFVars ) ) )
  return;

 // construct the set of added Variable for the C05FunctionModVarsAddd
 Vec_p_Var vars( LagPairs.size() - k );
 for( Index i = k ; i < LagPairs.size() ; ++i )
  vars[ i - k ] = LagPairs[ i ].first;

 // a Lagrangian function is strongly quasi-additive: shift() == 0
 f_Observer->add_Modification( std::make_shared< C05FunctionModVarsAddd >(
                                this , std::move( vars ) , k , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LagBFunction::add_dual_pairs )

/*--------------------------------------------------------------------------*/

void LagBFunction::remove_variable( Index i , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( i >= LagPairs.size() )
  throw( std::invalid_argument( "LagBFunction::remove_variable: wrong index"
				) );

 drop_latent( LagPairs[ i ].first );

 // update CostMatrix - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 for( Index h = 0 ; h < CostMatrix.size() ; ++h ) {
  auto & CMh = CostMatrix[ h ];

  for( auto & col : CMh ) {
   auto & Aj = col.second;  // ordered vector of mon_pair < y_name , a_{ij} >

   // search < i , * >
   auto it_i = std::lower_bound( Aj.begin() , Aj.end() ,
                                 mon_pair( i , 0 ) ,
                                 []( const auto & a , const auto & b )
                                 { return( a.first < b.first ); } );

   if( ( it_i != Aj.end() ) && ( it_i->first == i ) ) {
    // decrement all subsequent names
    for( auto jt = it_i + 1 ; jt != Aj.end() ; ++jt )
     --( jt->first );

    // and remove exactly < i , a_{ij} >
    Aj.erase( it_i );
    }
   else {
    // no < i , * >: shift only names > i
    auto jt = std::lower_bound( Aj.begin() , Aj.end() ,
                                mon_pair( i + 1 , 0 ) ,
                                []( const auto & a , const auto & b )
                                { return( a.first < b.first ); } );
    for( ; jt != Aj.end() ; ++jt )
     --( jt->first );
    }
   // NOTE: do not delete columns even if they become empty: objective
   // alignment
   }
  }

 // if b != 0 but we are eliminating a nonzero, it may have become 0 - - - - -
 if( ( f_yb > -INF ) &&
     ( static_cast< p_LF >( LagPairs[ i ].second )->get_constant_term() ) )
  f_yb = INF;  // if so, signal to check if b == 0 or not

 f_Lc = -1;    // the Lipschitz constant must be computed

 // now actually eliminate the row from LagPairs - - - - - - - - - - - - - - -
 auto itv = LagPairs.begin() + i;
 auto var = itv->first;

 if( itv->second->get_num_active_var() > 0 )
  f_dirty_Lc = true;
 // Lagrangian costs have to be updated unless in the strange case where the
 // removed variable had an empty corresponding Lagrangian term

 // delete the LinearFunction in the to-be-deleted LagPairs[ i ]
 delete itv->second;
 f_lp_idx.erase( var );
 LagPairs.erase( itv );       // now erase it
 update_lp_idx( i );

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFVars ) ) )
  return;

 // a Lagrangian function is strongly quasi-additive: shift() == 0
 f_Observer->add_Modification( std::make_shared< C05FunctionModVarsRngd >(
                                this , Vec_p_Var( { var } ) ,
                                Range( i , i + 1 ) , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LagBFunction::remove_variable )

/*--------------------------------------------------------------------------*/

void LagBFunction::remove_variables( Range range , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 range.second = std::min( range.second , Index( LagPairs.size() ) );
 if( range.second <= range.first )  // actually nothing to remove
  return;                           // cowardly (and silently) return

 for( Index i = range.first ; i < range.second ; ++i )
  drop_latent( LagPairs[ i ].first );

 if( ( ! range.first ) && ( range.second >= LagPairs.size() ) ) {
  // removing *all* variables
  if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFVars ) ) {
   // an Observer is there: copy the names of deleted Variables (all of them)
   Vec_p_Var vars( LagPairs.size() );

   for( Index i = 0 ; i < LagPairs.size() ; ++i )
    vars[ i ] = LagPairs[ i ].first;

   clear_lp();  // then clear the LagBFunction

   // now issue the Modification: note that the subset is empty
   // a LagBFunction is strongly quasi-additive
   f_Observer->add_Modification( std::make_shared< C05FunctionModVarsSbst >(
                                  this , std::move( vars ) , Subset() , true ,
                                  0 , Observer::par2concern( issueMod ) ) ,
                                 Observer::par2chnl( issueMod ) );
  }
  else          // no-one is listening
   clear_lp();  // just do it

  f_dirty_Lc = f_c_changed;  // since the Lagrangian term is now empty, the
                             // Lagrangian costs should be the original costs,
                             // so they will have to be modified unless by
                             // chance they already are so

  f_yb = -INF;  // b is empty, hence there are no nonzeros
  return;
 }

 // this is not a complete reset
 // update CostMatrix - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 {
  const Index delt = range.second - range.first;

  // for each Block/Objective, for each column A_j: remove all the pairs
  // < y_k , a_{kj} > with k in [range.first , range.second) and decrement by
  // 'delt' all the names k >= range.second
  for( Index h = 0 ; h < CostMatrix.size() ; ++h ) {
   auto & CMh = CostMatrix[ h ];
   for( auto & col : CMh ) {
    auto & Aj = col.second;  // ordered vector of mon_pair < y_name , a_{ij} >

    // first k >= range.first
    auto iit = std::lower_bound( Aj.begin() , Aj.end() ,
                                 mon_pair( range.first , 0 ) ,
                                 []( const auto & a , const auto & b )
                                 { return( a.first < b.first ); } );

    if( iit == Aj.end() )
     continue;

    // first k >= range.second
    auto eit = std::lower_bound( iit , Aj.end() ,
                                 mon_pair( range.second , 0 ) ,
                                 []( const auto & a , const auto & b )
                                 { return( a.first < b.first ); } );

    // shift subsequent names
    for( auto jt = eit ; jt != Aj.end() ; ++jt )
     ( jt->first ) -= delt;

    // delete the block [range.first , range.second)
    if( eit != iit )
     Aj.erase( iit , eit );

    // NOTE: do not delete the column from CostMatrix[ h ] even if now empty,
    // because the Objective still exists and we want to keep the alignment
    }
   }
  }

 // if b != 0 but we are eliminating nonzeros, it may have become 0- - - - - -
 const auto strtit = LagPairs.begin() + range.first;
 const auto stopit = LagPairs.begin() + range.second;

 if( f_yb > -INF )
  for( auto lpit = strtit ; lpit != stopit ; ++lpit )
   if( static_cast< p_LF >( lpit->second )->get_constant_term() ) {
    f_yb = INF; break;  // if so, signal to check if b == 0 or not
   }

 f_Lc = -1;  // the Lipschitz constant must be computed

 // now actually eliminate the rows from LagPairs - - - - - - - - - - - - - -
 if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFVars ) ) {
  // somebody is there: meanwhile, prepare data for the Modification

  Vec_p_Var vars( range.second - range.first );
  auto vpit = vars.begin();
  for( auto tmpit = strtit ; tmpit < stopit ; ) {
   // if any of the removed Lagrangian terms is nonempty, Lagrangian costs
   // will have to be updated
   if( tmpit->second->get_num_active_var() > 0 )
    f_dirty_Lc = true;
   *( vpit++ ) = ( tmpit++ )->first;
   }

  // delete the LinearFunction(s) in the to-be-deleted LagPairs[ i ]
  for( auto LPi = strtit ; LPi < stopit ; ++LPi ) {
   delete LPi->second;
   f_lp_idx.erase( LPi->first );
   }

  LagPairs.erase( strtit , stopit );  // now erase them
  update_lp_idx( range.first );

  // a Lagrangian function is strongly quasi-additive: shift() == 0
  f_Observer->add_Modification( std::make_shared< C05FunctionModVarsRngd >(
                                 this , std::move( vars ) , range , 0 ,
                                 Observer::par2concern( issueMod ) ) ,
                                Observer::par2chnl( issueMod ) );
  }
 else {  // noone is there: just do it
  // if any of the removed Lagrangian terms is nonempty, Lagrangian costs
  // will have to be updated
  if( ! f_dirty_Lc )
   for( auto tmpit = strtit ; tmpit != stopit ; ++tmpit )
    if( tmpit->second->get_num_active_var() > 0 ) {
     f_dirty_Lc = true;
     break;
    }

  // delete the LinearFunction(s) in the to-be-deleted LagPairs[ i ]
  for( auto LPi = strtit ; LPi < stopit ; ++LPi ) {
   delete LPi->second;
   f_lp_idx.erase( LPi->first );
   }

  LagPairs.erase( strtit , stopit );  // now erase them
  update_lp_idx( range.first );
  }
 }  // end( LagBFunction::remove_variables( range ) )

/*--------------------------------------------------------------------------*/

void LagBFunction::remove_variables( Subset && nms , bool ordered ,
				     ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 for( auto i : nms )
  if( i < LagPairs.size() )
   drop_latent( LagPairs[ i ].first );

 if( nms.empty() ) {  // removing all Variables
  if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFVars ) ) {
   // an Observer is there: copy the names of deleted Variables (all of them)
   Vec_p_Var vars( LagPairs.size() );

   for( Index i = 0 ; i < LagPairs.size() ; ++i )
    vars[ i ] = LagPairs[ i ].first;

   clear_lp();  // then clear the LagBFunction

   // now issue the Modification: note that the subset is empty
   // a LagBFunction is strongly quasi-additive
   f_Observer->add_Modification( std::make_shared< C05FunctionModVarsSbst >(
                                  this , std::move( vars ) , Subset() , true ,
                                  0 , Observer::par2concern( issueMod ) ) ,
                                 Observer::par2chnl( issueMod ) );
   }
  else          // no-one is listening
   clear_lp();  // just do it

  f_dirty_Lc = f_c_changed;  // since the Lagrangian term is now empty, the
                             // Lagrangian costs should be the original costs,
                             // so they will have to be modified unless by
                             // chance they already are so
  f_yb = -INF;  // b is empty, hence there are no nonzeros
  return;
  }

 f_Lc = -1;     // the Lipschitz constant must be computed

 // this is not a complete reset
 if( ! ordered )
  std::sort( nms.begin() , nms.end() );

 if( nms.back() >= LagPairs.size() )
  throw( std::invalid_argument( "LagBFunction::remove_variables: wrong index"
				) );

 // update CostMatrix - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // for each Block/Objective, for each column A_j:
 //   - delete all pairs < y_k , a_{kj} > with k in nms
 //   - decrement the name k by how many entries of nms are < k
 {
  if( ! nms.empty() )
   for( Index h = 0 ; h < CostMatrix.size() ; ++h ) {
    auto & CMh = CostMatrix[ h ];
    for( auto & col : CMh ) {
     auto & Aj = col.second;  // ordered vector of mon_pair < y_name , a_{ij} >
     if( Aj.empty() )
      continue;

     auto nit   = nms.begin();       // iterates over indices to remove
     Index cnt  = 0;                 // how many removals seen so far (< k)
     auto wit   = Aj.begin();        // compact write position

     for( auto itp = Aj.begin() ; itp != Aj.end() ; ++itp ) {
      // advance nms while it removes indices < itp->first (only shift)
      while( ( nit != nms.end() ) && ( *nit < itp->first ) ) { ++nit; ++cnt; }

      if( ( nit != nms.end() ) && ( *nit == itp->first ) ) {
       // this term has y_k to delete: skip (and count this removal too)
       ++nit; ++cnt;
      }
      else {
       // keep the term, but shift the y_k index by the number of removals
       // seen
       wit->first  = itp->first  - cnt;
       wit->second = itp->second;
       ++wit;
      }
     }

     // erase the now-unused tail
     if( wit != Aj.end() )
      Aj.erase( wit , Aj.end() );

     // NOTE: do not delete the column from CostMatrix[ h ] even if now empty,
     // because the Objective still exists and we want to keep the alignment
    }
   }
  }

 // if b != 0 but we are eliminating nonzeros, it may have become 0 - - - - -
 if( f_yb > -INF )
  for( Index i : nms )
   if( static_cast< p_LF >( LagPairs[ i ].second )->get_constant_term() ) {
    f_yb = INF; break;  // if so, signal to check if b == 0 or not
   }

 // if any of the removed Lagrangian terms is nonempty, Lagrangian costs
 // will have to be updated
 if( ! f_dirty_Lc )
  for( auto i : nms )
   if( LagPairs[ i ].second->get_num_active_var() > 0 ) {
    f_dirty_Lc = true;
    break;
    }

 // now actually eliminate the rows from LagPairs - - - - - - - - - - - - - -
 // first of all delete the affected LinearFunction
 for( auto idx : nms )
  delete LagPairs[ idx ].second;

 // the removed Variable leave the index, which the others keep from the
 // first removed position on
 const Index frst = nms.front();
 for( auto idx : nms )
  f_lp_idx.erase( LagPairs[ idx ].first );

 if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFVars ) ) {
  // somebody is there: meanwhile, prepare data for the Modification
  // (as it will be destroyed during the process)

  auto it = nms.begin();
  auto vi = *it;    // first element to be eliminated
  auto curr = LagPairs.begin() + vi;   // position where to move stuff
  Vec_p_Var vars( nms.size() );
  auto its = vars.begin();

  *( its++ ) = LagPairs[ *( it++ ) ].first;
  ++vi;              // skip the first element, it will be overwritten

  for( ; it < nms.end() ; ++vi )
   if( *it == vi )                // one element to be eliminated
    // skip it, but keep the Variable
    *( its++ ) = LagPairs[ *( it++ ) ].first;
   else
    *( curr++ ) = std::move( LagPairs[ vi ] );  // move in the current position

  // copy the last part after the last of nms[]
  std::copy( std::make_move_iterator( LagPairs.begin() + vi ) ,
	     std::make_move_iterator( LagPairs.end() ) , curr );

  LagPairs.resize( LagPairs.size() - nms.size() );  // erase the last part
  update_lp_idx( frst );

  // a Lagrangian function is strongly quasi-additive: shift() == 0
  f_Observer->add_Modification( std::make_shared< C05FunctionModVarsSbst >(
                                 this , std::move( vars ) ,
                                 std::move( nms ) , ordered , 0 ,
                                 Observer::par2concern( issueMod ) ) ,
                                Observer::par2chnl( issueMod ) );
  }
 else {  // noone is there: just do it
  Compact( LagPairs , nms );
  update_lp_idx( frst );
  }

 }  // end( LagBFunction::remove_variables( subset ) )

/*--------------------------------------------------------------------------*/

void LagBFunction::cleanup_inner_objective( void )
{
 if( ! f_c_changed )  // Lagrangian costs are already == to original costs
  return;             // nothing to do

 // the inner Block is written owned, unless another entity of this thread
 // owns it already, which therefore cannot be changing it now [see
 // Block::lock()], and the Modification are ignored until the end, also if
 // an exception crosses it
 auto inner = v_Block.front();
 const bool tounlock = ( ! inner->is_owned_by( f_id ) ) &&
                       inner->lock( f_id );
 f_play_dumb = true;  // ignore any ensuing Modification
 OnExit not_dumb( [ & ]() {
  f_play_dumb = false;  // back to normal operations
  if( tounlock )
   inner->unlock( f_id );
  } );

 // for each Block's objective
 for( Index h = 0 ; h < CostMatrix.size() ; ++h ) {
  const auto & CMh = CostMatrix[ h ];
  auto fn = v_Obj[ h ]->get_function();
  auto lf = v_ObjIsQuad[ h ] ? nullptr : static_cast< p_LF >( fn );
  auto qf = v_ObjIsQuad[ h ] ? static_cast< p_QF >( fn ) : nullptr;

  // collect the coefficients that are not the original ones already: writing
  // the whole vector would be a Range spanning every variable of the inner
  // Block, and a :Block is entitled to refuse a change on some of its own
  // [see e.g. ThermalUnitBlock and the schedule-deviation variables, whose
  // coefficient is fixed], which it does on the range and not on the value,
  // so restoring what is already there would be refused. This mirrors what
  // the Lagrangian costs are written with, which is sparse as well
  // the columns after those of the Objective are of the Variable that are
  // not in it yet [see v_tmpCP], which have nothing to restore
  Subset chgidx;
  Vec_FunctionValue chgval;
  const Index nv = std::min( Index( CMh.size() ) ,
			     Index( fn->get_num_active_var() ) );
  for( Index i = 0 ; i < nv ; ++i ) {
   const auto orig = CMh[ i ].first;
   if( ( lf ? lf->get_coefficient( i ) : qf->get_linear_coefficient( i ) )
       != orig ) {
    chgidx.push_back( i );
    chgval.push_back( orig );
    }
   }

  if( chgidx.empty() )  // nothing of this objective was changed
   continue;

  // a contiguous set is written as a Range, which spares the index vector
  const bool is_range =
   ( chgidx.back() - chgidx.front() + 1 == Index( chgidx.size() ) );

  if( lf ) {
   if( is_range )
    lf->modify_coefficients( std::move( chgval ) ,
			     Range( chgidx.front() , chgidx.back() + 1 ) );
   else
    lf->modify_coefficients( std::move( chgval ) , std::move( chgidx ) );
   }
  else {
   if( is_range )
    qf->modify_linear_coefficients( std::move( chgval ) ,
				    Range( chgidx.front() ,
					   chgidx.back() + 1 ) );
   else
    qf->modify_linear_coefficients( std::move( chgval ) ,
				    std::move( chgidx ) );
   }
  }

 f_c_changed = false;  // Lagrangian costs are now == to original costs
 f_dirty_Lc = ! LagPairs.empty();  // ... hence they have to be updated,
 // unless the Lagrangian term is empty

 }  // end( LagBFunction::cleanup_inner_objective() )

/*--------------------------------------------------------------------------*/

void LagBFunction::add_Modification( sp_Mod mod , ChnlName chnl )
{
 // if f_play_dumb == true, ignore any Modification coming directly from the
 // inner Block because that's a "self-inflicted Modification" that
 // LagBFunction caused by modifying the Objective of the inner Block
 // THESE Modification ARE ALSO NOT FORWARDED TO THE f_Block OF THE
 // LagBFunction, IF IT HAS BEEN SET, THE IDEA BEING THAT THEY ARE "TEMPORARY"
 // AND THEY WILL BE UNDONE BY THE NEXT TIME ANYTHING ELSE WILL BE ALLOWED TO
 // LOOK AT THE sub-Block (cf. cleanup_inner_objective())
 if( f_play_dumb && ( std::find( v_BlockBFS.begin() ,
                                 v_BlockBFS.end() ,
                                 mod->get_Block() ) != v_BlockBFS.end() ) )
  return;

 // if the Modification requires it, now check all the Solution in the global
 // pool for feasibility; any one found to be unfeasible is deleted, and if
 // this happen an appropriate C05FunctionMod is issued- - - - - - - - - - - -

 const auto what = guts_of_add_Modification( mod.get() , chnl );

 /* If Variable or Constraint of the inner Block have been added or removed,
  * by this Modification or by one nested in it at any depth if it is a
  * GroupModification, abstract or physical alike, each Solution of the
  * global pool is adapted to each of them in the order they have been
  * issued [see Solution::adapt()]: the values of the removed Variable would
  * otherwise be written on the Variable that have taken their place, and
  * the check would be made on a point that is nobody's. A Solution that
  * cannot be adapted is not checked but deleted, since what it holds only
  * fits the inner Block as it was. This is done even if the Modification
  * does not require the check, as the removal of a Constraint, which only
  * grows the feasible region, does not: the values that a Solution holds of
  * the Constraint have to follow them all the same. */
 const bool adapt = ( ! NoSol ) && changes_structure_within( mod.get() );
 if( adapt )
  ++f_struct_epoch;  // what an entry out of the pool misses [see gpool_el]

 if( what || adapt ) {
  if( what )
   f_Lc = -1;     // the Lipschitz constant must be computed
  Index cnt = 0;  // how many linearizations are there
  Subset which;   // which ones get eliminated
  Subset moved;   // which ones are moved to the new sides [see intPoolSides]
  const bool sides = mod->changes_only_sides();
  const bool follow = f_pool_sides && sides;

  // only run the elimination loop if Solution are there, otherwise assume
  // the worst and remove everything, which the Solver above has to be told
  // as such [see flushed below]
  bool flushed = false;
  if( NoSol ) {
   for( Index i = 0 ; i < f_max_glob ; ++i )
    if( g_pool[ i ].sol ) {
     g_pool[ i ].sol = nullptr;
     flushed = true;
     ++f_pool_purged;
     }
   f_max_glob = 0;
   }
  else {
   for( Index i = 0 ; i < f_max_glob ; ++i ) {
    if( g_pool[ i ].sol ) {  // a Solution is there
     ++cnt;

     // the Solution follows the Variable and the Constraint added or
     // removed, and an entry that cannot does not fit the inner Block any
     // more [see adapt_to_structure()]
     bool feas = true;
     if( adapt )
      feas = ( adapt_to_structure( g_pool[ i ].sol , v_Block.front() ,
				   mod.get() ) != Solution::kInvalid );

     // with intPoolSides, the Solution is asked for a copy moved to the new
     // sides; if feasible it replaces the original, which is deleted only
     // once the entry is recomputed, and is put back otherwise, so that the
     // handlers of eColumnPurged below always get the original point
     if( feas && follow )
      if( auto moved_sol = g_pool[ i ].sol->follow_sides( v_Block.front() ,
							   *mod ) ) {
       if( check_Solution( moved_sol ) ) {
	std::swap( g_pool[ i ].sol , moved_sol );  // moved_sol is the original
	if( refresh_pool_entry( i ) ) {
	 delete moved_sol;
	 moved.push_back( i );
	 continue;
	 }
	std::swap( g_pool[ i ].sol , moved_sol );  // the original back
	}
       delete moved_sol;
       }

     // check it's still a feasible solution/direction: the Solution says
     // which of the two it is and the Block answers with one method
     if( feas && what )
      feas = check_Solution( g_pool[ i ].sol );
     if( ! feas ) {              // if not
      // the handlers of eColumnPurged may take the Solution before it is
      // eliminated [see release_current_purged_solution()]
      f_purged = std::exchange( g_pool[ i ] , gpool_el{} );
      f_purged.cost_epoch = f_cost_epoch;
      f_purged.struct_epoch = f_struct_epoch;
      for( auto & handler : v_purged_handlers )
       if( handler )
	handler();
      delete f_purged.sol;     // eliminate it (if still there)
      f_purged = gpool_el{};
      which.push_back( i );      // recall its name
      LastSolution = g_pool.size();
      // say that no Solution is saved in the Block, since the name is now
      // available again for a different Solution
      }
     }
    }
   update_f_max_glob();
   }

  f_pool_moved += moved.size();
  f_pool_purged += which.size();

  // if some entries have been moved, issue a LagBFunctionMod of type
  // AllLinearizationChanged naming them, with shift() NaN since the value of
  // the function has changed, and, if some entries have been deleted, the
  // GlobalPoolRemoved naming them, the two in one GroupModification
  if( ( ! moved.empty() ) && f_Observer &&
      f_Observer->issue_mod( eModBlck ) ) {
   const bool removed = ! which.empty();
   auto nchnl = removed ? f_Observer->open_channel( chnl ) : chnl;
   f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
		     this , C05FunctionMod::AllLinearizationChanged ,
		     std::move( moved ) , what , C05FunctionMod::NaNshift ,
		     true ) , nchnl );
   if( removed ) {
    f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
		      this , C05FunctionMod::GlobalPoolRemoved ,
		      std::move( which ) , what , C05FunctionMod::NaNshift ,
		      true ) , nchnl );
    f_Observer->close_channel( nchnl );
    }
   }
  else
   // otherwise, if somebody is listening (assuming issueMod == eModBlck),
   // issue a LagBFunctionMod; the Modification is forwarded to the father
   // anyway. If the Modification did not require the check, what it
   // changes has already been told [see guts_of_guts_of_add_Modification()],
   // and only the entries that could not be adapted, if any, are: the
   // LagBFunctionMod says that the structure of the inner Block has changed
   // (32), with no shift
   if( f_Observer && f_Observer->issue_mod( eModBlck ) &&
       ( what || ( ! which.empty() ) ) ) {
   // issue a LagBFunctionMod: if some linearizations have been removed it has
   // type() == GlobalPoolRemoved, otherwise it has type() == NothingChanged
   // note: the explicit definition of type here was originally avoided by
   //       having the ? expression directly in the constructor, but this
   //       meant that the same expression had a check if which was nonempty
   //       and a std-move of which that could make it empty, i.e., the
   //       perfect example of an expression with side-effects whose result
   //       depended on the order of the sub-expressions and therefore was
   //       compiler-dependent, meaning extremely-hard-to-find errors
   auto type = ( which.empty() && ( ! flushed ) )
               ? C05FunctionMod::NothingChanged
               : C05FunctionMod::GlobalPoolRemoved;

   // in both cases it has the shift() that FunctionMod::shift_of() gives,
   // since even if by chance none of the existing linearizations is
   // affected (but this may simply be because there is none) the value of
   // the function in general has changed; if all linearizations have been
   // removed, then pass an empty Subset
   if( cnt == which.size() )
    which.clear();

   f_Observer->add_Modification(
     std::make_shared< LagBFunctionMod >( this , type , std::move( which ) ,
					  what ? what : char( 32 ) ,
					  what ? FunctionMod::shift_of( *mod ,
								IsConvex )
					       : 0 ,
					  true ) ,
     chnl );
   }

  }  // end( if( checking or adapting is required ) )

 // finally, if the father Block of LagBFunction is defined, forward the
 // Modification there; this is done, e.g., for the case where the sub-Block
 // (B) in the LagBFunction was actually a sub-Block of some other Block and
 // it has been "stolen" from it, but one still wants the Modification to
 // reach the original father. hence, this is done only for Modification
 // that actually come from the inner Block (or one of its sub-Block,
 // recursively, i.e., avoiding those coming from the LagBFunction itself,
 // which are those corresponding to changes in the linking constraints

 if( mod->get_Block() != this )
  if( auto fthr = get_f_Block() )
   fthr->add_Modification( mod , chnl );

 }  // end( LagBFunction::add_Modification() )

/*--------------------------------------------------------------------------*/
/*--------- METHODS FOR PRINTING/SAVING THE DATA OF THE LagBFunction -------*/
/*--------------------------------------------------------------------------*/

void LagBFunction::print( std::ostream & output , char vlvl ) const
{
 output << "LagBFunction [" << this << "]" << " with "
	<< get_num_active_var() << " active variables" << std::endl;

 }  // end( LagBFunction::print )

/*--------------------------------------------------------------------------*/

void LagBFunction::serialize( netCDF::NcGroup & group ) const
{
 if( v_Block.size() != 1 )
  throw( std::logic_error( "LagBFunction::serialize: exactly one inner Block "
			   "expected" ) );

 // call the method of Block- - - - - - - - - - - - - - - - - - - - - - - - -

 Block::serialize( group );

 // now the Lagrangian term < y , g( x ) > = < y , A x + b > - - - - - - - - -
 // the one of LagPairs, or else the one read and waiting for its y

 const auto inner = v_Block.front();
 std::vector< Index > nnz_at_row;
 std::vector< double > A;
 std::vector< double > b;
 std::vector< AbstractPath > paths;

 auto add_row = [ & ]( const LinearFunction::v_coeff_pair & terms ,
		       double constant ) {
  nnz_at_row.push_back( terms.size() );
  for( const auto & [ x , a ] : terms ) {
   A.push_back( a );
   paths.emplace_back( x , inner );
   }
  b.push_back( constant );
  };

 if( ! LagPairs.empty() )
  for( const auto & dp : LagPairs ) {
   const auto lf = static_cast< p_LF >( dp.second );
   add_row( lf->get_v_var() , lf->get_constant_term() );
   }
 else
  for( Index i = 0 ; i < v_readA.size() ; ++i )
   add_row( v_readA[ i ] , v_readb[ i ] );

 auto nvd = group.addDim( "NumVar" , b.size() );
 SMSpp_di_unipi_it::serialize( group , "b" , netCDF::NcDouble() , nvd , b );

 if( ! A.empty() ) {
  auto nzd = group.addDim( "NumNonzero" , A.size() );
  SMSpp_di_unipi_it::serialize( group , "NumNonzeroAtRow" , netCDF::NcUint() ,
				nvd , nnz_at_row );
  SMSpp_di_unipi_it::serialize( group , "A" , netCDF::NcDouble() , nzd , A );
  auto pg = group.addGroup( "AbstractPath" );
  AbstractPath::serialize( paths , pg );
  }

 // now the inner Block - - - - - - - - - - - - - - - - - - - - - - - - - - -

 netCDF::NcGroup sb = group.addGroup( "Block" );

 if( ! f_c_changed ) {  // if the costs are still the original ones
  v_Block.front()->serialize( sb );  // just do it
  return;                            // nothing else to do
  }

 // temporarily put back the original costs into the Objective of the
 // inner Block before deserializing, and then restore the current one,
 // which requires locking it
 // note: one could be tempted to run modify_coefficients() with eNoMod, so
 //       that no Modification at all is issued. this would be OK if the
 //       inner Block only had the abstract representation, since then
 //       changing it is all it is needed to put its state back to the
 //       original one prior serialization. however, doing so would not
 //       update any physical representation of the inner Block, which
 //       would therefore not be serialised correctly
 // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 bool owned = v_Block.front()->is_owned_by( f_id );
 if( ( ! owned ) && ( ! v_Block.front()->lock( f_id ) ) )
  throw( std::logic_error( "LagBFunction::serialize: cannot lock the inner "
			   "Block" ) );

 // give the lock back and stop ignoring Modification however this ends
 OnExit restore( [ & ]() {
  const_cast< LagBFunction * >( this )->f_play_dumb = false;
  if( ! owned )
   v_Block.front()->unlock( f_id );
  } );

 // The costs saved in (obj_B) are the Lagrangian ones. Hence, we need
 // to restore the original ones before serializing (B).
 // ignore any ensuing Modification: note the horribly dirty trick of
 // explicitly const_casting away const-ness from this in order to be able
 // to (temporarily) change a field of the class inside a const method
 const_cast< LagBFunction * >( this )->f_play_dumb = true;

 // the Lagrangian costs of each Objective, to be put back afterwards
 std::vector< Vec_FunctionValue > LagCoef( v_Obj.size() );

 for( Index h = 0 ; h < v_Obj.size() ; ++h ) {
  auto * f = v_Obj[ h ]->get_function();

  Vec_FunctionValue NCoef1;
  auto & NCoef2 = LagCoef[ h ];

  if( auto * lf = dynamic_cast< p_LF >( f ) ) {
   const auto & ov_pair = lf->get_v_var();
   const auto nv = lf->get_num_active_var();
   NCoef1.resize( nv );
   NCoef2.resize( nv );
   for( Index i = 0 ; i < nv ; ++i ) {
    NCoef1[ i ] = CostMatrix[ h ][ i ].first;
    NCoef2[ i ] = ov_pair[ i ].second;
   }

   lf->modify_coefficients( std::move( NCoef1 ) );
   }
  else
   if( auto * qf = dynamic_cast< p_QF >( f ) ) {
    const auto & ov_triples = qf->get_v_var();
    const auto nv = qf->get_num_active_var();
    NCoef1.resize( nv );
    NCoef2.resize( nv );
    for( Index i = 0 ; i < nv ; ++i ) {
     NCoef1[ i ] = CostMatrix[ h ][ i ].first;
     NCoef2[ i ] = std::get< 1 >( ov_triples[ i ] );
     }

    qf->modify_linear_coefficients( std::move( NCoef1 ) );
    }
   else
    throw( std::logic_error(
		    "LagBFunction::serialize: unsupported Function type" ) );
  }

 // serialize the sub-block
 v_Block.front()->serialize( sb );

 // put back the Lagrangian costs
 for( Index h = 0 ; h < v_Obj.size() ; ++h ) {
  auto * f = v_Obj[ h ]->get_function();

  if( auto * lf = dynamic_cast< p_LF >( f ) )
   lf->modify_coefficients( std::move( LagCoef[ h ] ) );
  else
   if( auto * qf = dynamic_cast< p_QF >( f ) )
    qf->modify_linear_coefficients( std::move( LagCoef[ h ] ) );
  }

 // back to normal operations, and unlock the inner Block if it was locked
 // here [see restore]

 }  // end( LagBFunction::serialize )

/*--------------------------------------------------------------------------*/
/*----------- METHODS FOR HANDLING THE State OF THE LagBFunction -----------*/
/*--------------------------------------------------------------------------*/

State * LagBFunction::get_State( void ) const {
 return( new LagBFunctionState( this ) );
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::put_State( const State & state )
{
 // restores gpool_el::sol/::varsol AND ::value/::convexified (eager/lazy);
 // ::conv_active is a rebuildable cache and is reset to empty (the restored
 // entries fall back to sol->write until re-stored).

 // if state is not a LagBFunctionState &, exception will be thrown
 const auto & s = dynamic_cast< const LagBFunctionState & >( state );

 // ensure g_pool is large enough
 if( s.f_max_glob > g_pool.size() )
  g_pool.resize( s.f_max_glob );

 // an entry of the global pool is not one of those that are put in it, and
 // an undefined LastSolution stays so in a global pool that has grown [see
 // set_par( intGPMaxSz )]: either way, the Block holds no entry of it
 if( LastSolution < Inf< Index >() )
  LastSolution = g_pool.size();

 // copy the important linearization information
 zLC = s.zLC;

 bool gpempty = ( f_max_glob == 0 );
 Subset Addd;

 // first void the current global pool
 if( NoSol ) {
  std::fill( g_pool.begin() , g_pool.end() , gpool_el() );
  f_max_glob = 0;
  }
 else {
  for( auto & el : g_pool ) {
   delete el.sol;
   el.sol = nullptr;
   el.varsol = true;
   el.value = 0;               // clear stale eager/lazy data on voided slots
   el.convexified = false;
   el.conv_active.clear();
   el.quad_sq.clear();
   }

  // now add back all the Solution in the State (possibly after a check)
  auto gpit = g_pool.begin();

  if( ChkState )  // if Solutions are checked
   for( Index i = 0 ; i < s.g_pool.size() ; ++i ) {
    if( s.g_pool[ i ].sol ) {
     // if it's still a feasible solution/direction, copy it: the Block is
     // told which of the two it is being handed and answers with one method
     if( check_Solution( s.g_pool[ i ].sol ) ) {
      gpit->sol = s.g_pool[ i ].sol->clone();  // clone() the Solution in
      gpit->varsol = s.g_pool[ i ].varsol;
      gpit->sol->is_direction( ! gpit->varsol );
      gpit->value = s.g_pool[ i ].value;            // eager/lazy constant
      gpit->convexified = s.g_pool[ i ].convexified;
      gpit->conv_active.clear();                    // cache: rebuilt lazily
      gpit->quad_sq.clear();                        // not in the State
      Addd.push_back( i );
      f_max_glob = i + 1;
      }
     }
    ++gpit;
    }
  else {        // it is trusted that Solution are correct
   for( Index i = 0 ; i < s.g_pool.size() ; ++i ) {
    if( s.g_pool[ i ].sol ) {
     gpit->sol = s.g_pool[ i ].sol->clone();  // clone() the Solution in
     gpit->varsol = s.g_pool[ i ].varsol;
     gpit->sol->is_direction( ! gpit->varsol );
     gpit->value = s.g_pool[ i ].value;            // eager/lazy constant
     gpit->convexified = s.g_pool[ i ].convexified;
     gpit->conv_active.clear();                    // cache: rebuilt lazily
     gpit->quad_sq.clear();                        // not in the State
     Addd.push_back( i );
     }
    ++gpit;
    }

   f_max_glob = s.f_max_glob;
   }
  }  // end( else( NoSol ) )

 // if there is no Observer, no-one is looking at what just happened
 if( ! f_Observer )
  return;

 // but if there is an Observer the Modification have to be issued *after*
 // the data change; first tell that all previous linearizations have been
 // removed, provided there was any
 // note that the GlobalPoolRemoved Modification is issued with
 // what == 0, i.e., nothing really has changed in the inner Block
 if( ! gpempty )
  f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
   this , C05FunctionMod::GlobalPoolRemoved , std::move( Subset() ) , 0 , 0 )
				);

 // then tell about additions (if there is anything to add), so that the
 // aggregated linearizations are substituted with the new ones
 if( ! Addd.empty() )
  f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
   this , C05FunctionMod::GlobalPoolAdded , std::move( Addd ) , 0 , 0 ) );

 }  // end( LagBFunction::put_State( const & ) )

/*--------------------------------------------------------------------------*/

void LagBFunction::put_State( State && state )
{
 // if state is not a LagBFunctionState, exception will be thrown; the cast
 // is to an lvalue reference, so that the Solution are moved out of state
 // itself and never out of a temporary copy of it
 auto & s = dynamic_cast< LagBFunctionState & >( state );

 // ensure g_pool is large enough
 if( s.f_max_glob > g_pool.size() )
  g_pool.resize( s.f_max_glob );

 // an entry of the global pool is not one of those that are put in it, and
 // an undefined LastSolution stays so in a global pool that has grown [see
 // set_par( intGPMaxSz )]: either way, the Block holds no entry of it
 if( LastSolution < Inf< Index >() )
  LastSolution = g_pool.size();

 // move the important linearization information
 zLC = std::move( s.zLC );

 bool gpempty = ( f_max_glob == 0 );
 Subset Addd;

 // first void the current global pool
 if( NoSol ) {
  std::fill( g_pool.begin() , g_pool.end() , gpool_el() );
  f_max_glob = 0;
  }
 else {
  for( auto & el : g_pool ) {
   delete el.sol;
   el.sol = nullptr;
   el.varsol = true;
   el.value = 0;               // clear stale eager/lazy data on voided slots
   el.convexified = false;
   el.conv_active.clear();
   el.quad_sq.clear();
   }

  // now add back all the Solution in the State (possibly after a check)
  auto gpit = g_pool.begin();

  if( ChkState )  // if Solutions are checked
   for( Index i = 0 ; i < s.g_pool.size() ; ++i ) {
    if( s.g_pool[ i ].sol ) {
     // if it's still a feasible solution/direction, copy it: the Block is
     // told which of the two it is being handed and answers with one method
     if( check_Solution( s.g_pool[ i ].sol ) ) {
      gpit->sol = s.g_pool[ i ].sol;  // move the Solution in
      s.g_pool[ i ].sol = nullptr;      // delete it from the State
      gpit->varsol = s.g_pool[ i ].varsol;
      gpit->sol->is_direction( ! gpit->varsol );
      gpit->value = s.g_pool[ i ].value;            // eager/lazy constant
      gpit->convexified = s.g_pool[ i ].convexified;
      gpit->conv_active.clear();                    // cache: rebuilt lazily
      gpit->quad_sq.clear();                        // not in the State
      Addd.push_back( i );
      f_max_glob = i + 1;
      }
     }
    ++gpit;
    }
  else {        // it is trusted that Solution are correct
   for( Index i = 0 ; i < s.g_pool.size() ; ++i ) {
    if( s.g_pool[ i ].sol ) {
     gpit->sol = s.g_pool[ i ].sol;  // move the Solution in
     s.g_pool[ i ].sol = nullptr;      // delete it from the State
     gpit->varsol = s.g_pool[ i ].varsol;
     gpit->sol->is_direction( ! gpit->varsol );
     gpit->value = s.g_pool[ i ].value;            // eager/lazy constant
     gpit->convexified = s.g_pool[ i ].convexified;
     gpit->conv_active.clear();                    // cache: rebuilt lazily
     gpit->quad_sq.clear();                        // not in the State
     Addd.push_back( i );
     }
    ++gpit;
    }

   f_max_glob = s.f_max_glob;
   }
  }  // end( else( NoSol ) )

 // if there is no Observer, no-one is looking at what just happened
 if( ! f_Observer )
  return;

 // but if there is an Observer the Modification have to be issued *after*
 // the data change; first tell that all previous linearizations have been
 // removed, provided there was any
 // note that the GlobalPoolRemoved Modification is issued with
 // what == 0, i.e., nothing really has changed in the inner Block
 if( ! gpempty )
  f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
   this , C05FunctionMod::GlobalPoolRemoved , std::move( Subset() ) , 0 , 0 )
				);

 // then tell about additions (if there is anything to add), so that the
 // aggregated linearizations are substituted with the new ones
 if( ! Addd.empty() )
  f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
   this , C05FunctionMod::GlobalPoolAdded , std::move( Addd ) , 0 , 0 ) );

 }  // end( LagBFunction::put_State( && ) )

/*--------------------------------------------------------------------------*/

void LagBFunction::serialize_State( netCDF::NcGroup & group ,
				    const std::string & sub_group_name ) const
{
 if( ! sub_group_name.empty() ) {
  auto gr = group.addGroup( sub_group_name );
  serialize_State( gr );
  return;
  }

 // do it "by hand" since there is no LagBFunctionState available
 // to call State::serialize() from
 group.putAtt( "type", "LagBFunctionState" );

 if( f_max_glob ) {
  netCDF::NcDim gs = group.addDim( "LagBFunction_MaxGlob" , f_max_glob );

  std::vector< int > typ( f_max_glob );
  for( Index i = 0 ; i < f_max_glob ; ++i )
   typ[ i ] = g_pool[ i ].varsol ? 1 : 0;

  ( group.addVar( "LagBFunction_Type" , netCDF::NcByte() , gs )
    ).putVar( { 0 } , {  f_max_glob } , typ.data() );

  // the constant and the convexified flag of each entry, as
  // LagBFunctionState::serialize() writes them: 0 and false for an empty one
  std::vector< double > val( f_max_glob );
  std::vector< int > cvx( f_max_glob );
  for( Index i = 0 ; i < f_max_glob ; ++i ) {
   val[ i ] = g_pool[ i ].sol ? g_pool[ i ].value : 0;
   cvx[ i ] = ( g_pool[ i ].sol && g_pool[ i ].convexified ) ? 1 : 0;
   }
  ( group.addVar( "LagBFunction_Value" , netCDF::NcDouble() , gs ) ).putVar(
				      { 0 } , { f_max_glob } , val.data() );
  ( group.addVar( "LagBFunction_Convexified" , netCDF::NcByte() , gs )
    ).putVar( { 0 } , { f_max_glob } , cvx.data() );

  for( Index i = 0 ; i < f_max_glob ; ++i ) {
   if( ! g_pool[ i ].sol )
    continue;

   auto gi = group.addGroup( "LagBFunction_Sol_" + std::to_string( i ) );
   g_pool[ i ].sol->serialize( gi );
   }
  }

 if( ! zLC.empty() ) {
  netCDF::NcDim cn = group.addDim( "LagBFunction_ImpCoeffNum" , zLC.size() );

  auto ncCI = group.addVar( "LagBFunction_ImpCoeffInd" , netCDF::NcInt() ,
			    cn );

  auto ncCV = group.addVar( "LagBFunction_ImpCoeffVal" , netCDF::NcDouble() ,
			    cn );

  for( Index i = 0 ; i < zLC.size() ; ++i ) {
   ncCI.putVar( { i } , zLC[ i ].first );
   ncCV.putVar( { i } , zLC[ i ].second );
   }
  }
 }  // end( LagBFunction::serialize_State )

/*--------------------------------------------------------------------------*/
/*--------- METHODS DESCRIBING THE BEHAVIOR OF THE LagBFunction ------------*/
/*--------------------------------------------------------------------------*/

bool LagBFunction::has_linearization( bool diagonal )
{
 auto is = inner_Solver();
 if( ! is )
  throw( std::logic_error(
		 "LagBFunction::has_linearization called with no Solver" ) );
 // true if the first linearization of the related type exists; a diagonal
 // one needs a feasible solution x^*, since c x^* + y ( A x^* + b ) bounds
 // the Lagrangian function only for x^* in the feasible set of the inner
 // Block, which the solution of an inner Solver that stops early (say, a
 // Lagrangian Dual at a target) need not be
 bool newlin = diagonal ? ( is->has_var_solution() && is->is_var_feasible() )
                        : is->has_var_direction();

 if( newlin ) {                  // the Solver has the desired stuff
  VarSol = diagonal;             // set the type of the Solution
  LastSolution = g_pool.size();  // signal it has to be read in the Block
  }

 return( newlin );

 }  // end( LagBFunction::has_linearization )

/*--------------------------------------------------------------------------*/

bool LagBFunction::compute_new_linearization( const bool diagonal )
{
 auto is = inner_Solver();
 if( ! is )
  throw( std::logic_error(
	 "LagBFunction::compute_new_linearization called with no Solver" ) );

 // true if another linearization of the related type exists
 bool newlin = diagonal ? is->new_var_solution() : is->new_var_direction();

 if( newlin ) {                  // the Solver has the desired stuff
  VarSol = diagonal;             // set the type of the Solution
  LastSolution = g_pool.size();  // signal it has to be read in the Block
  }

 return( newlin );

 }  // end( LagBFunction::compute_new_linearization )

/*--------------------------------------------------------------------------*/

void LagBFunction::restore_purged_solutions( v_gpool_el && sols ,
					     ModParam issueMod )
{
 Subset added;
 Index pos = 0;
 for( auto & el : sols ) {
  if( ! el.sol )
   continue;

  // the first free position of the global pool
  while( ( pos < g_pool.size() ) && g_pool[ pos ].sol )
   ++pos;
  if( pos == g_pool.size() )
   throw( std::logic_error( "LagBFunction::restore_purged_solutions: the "
			    "global pool is full" ) );

  g_pool[ pos ] = std::move( el );
  el = gpool_el{};

  // while out of the pool the entry has followed none of the Modification
  // of the inner Block: one that has missed a change of the structure holds
  // a Solution that no longer fits it and is deleted; a point is written in
  // the inner Block, which a Variable fixed at another value stops, and its
  // constant and subgradient caches are computed again there [see
  // refresh_pool_entry()]; a convexified entry, whose constant is not that
  // of the point it holds, is kept as it is only if no constant of the pool
  // has changed meanwhile and its point can be written, the Block holding
  // no entry of the pool afterwards. Feasibility is not checked otherwise,
  // the region being as it was when the entry left the pool once the
  // fixings made since are undone, as with LIFO fixings and unfixings
  auto & gp = g_pool[ pos ];
  bool keep = ( gp.struct_epoch == f_struct_epoch );
  if( keep ) {
   if( ! gp.convexified )
    keep = refresh_pool_entry( pos );
   else {
    keep = ( gp.cost_epoch == f_cost_epoch ) && write_pool_entry( pos );
    LastSolution = g_pool.size();
    gp.conv_active.clear();  // rebuilt from the point when needed
    }
   }
  if( ! keep ) {
   delete gp.sol;
   gp = gpool_el{};
   continue;
   }
  gp.cost_epoch = gp.struct_epoch = 0;

  added.push_back( pos );
  if( pos + 1 > f_max_glob )
   f_max_glob = pos + 1;
  ++pos;
  }

 // tell the Observer (if any) about all of them at once
 if( added.empty() || ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
  this , C05FunctionMod::GlobalPoolAdded , std::move( added ) , 0 , 0 ) ,
			       Observer::par2chnl( issueMod ) );

 }  // end( LagBFunction::restore_purged_solutions )

/*--------------------------------------------------------------------------*/

void LagBFunction::set_latent_terms( ColVariable * y ,
                     std::vector< std::pair< Index , double > > && coeffs )
{
 drop_latent( y );
 if( coeffs.empty() )
  return;
 for( const auto & [ j , a ] : coeffs )
  m_latent_inv[ j ].emplace_back( y , a );
 m_latent[ y ] = std::move( coeffs );
 f_latent_seen = true;
 f_dirty_Lc = true;  // the costs of the latent entities are to be given

 }  // end( LagBFunction::set_latent_terms )

/*--------------------------------------------------------------------------*/

void LagBFunction::grow_CostMatrix( void )
{
 // a Variable that the Objective has got without this LagBFunction seeing
 // it (e.g., from its inner Block in the master problem of a bundle method)
 // has no term yet, and its original cost is the coefficient it has there
 for( Index h = 0 ; h < CostMatrix.size() ; ++h ) {
  auto * fn = v_Obj[ h ]->get_function();
  const Index nv = ! v_ObjIsQuad[ h ]
                    ? static_cast< p_LF >( fn )->get_num_active_var()
                    : static_cast< p_QF >( fn )->get_num_active_var();
  if( CostMatrix[ h ].size() >= nv )
   continue;
  CostMatrix[ h ].reserve( nv );
  for( Index j = CostMatrix[ h ].size() ; j < nv ; ++j ) {
   CostMatrix[ h ].emplace_back();
   CostMatrix[ h ].back().first = ! v_ObjIsQuad[ h ]
    ? static_cast< p_LF >( fn )->get_v_var()[ j ].second
    : std::get< 1 >( static_cast< p_QF >( fn )->get_v_var()[ j ] );
   }
  f_active_dirty = true;
  }
 }  // end( LagBFunction::grow_CostMatrix )

/*--------------------------------------------------------------------------*/

void LagBFunction::drop_latent( ColVariable * y )
{
 const auto it = m_latent.find( y );
 if( it == m_latent.end() )
  return;

 for( const auto & el : it->second ) {
  const auto iit = m_latent_inv.find( el.first );
  if( iit == m_latent_inv.end() )
   continue;
  auto & v = iit->second;
  v.erase( std::remove_if( v.begin() , v.end() ,
                           [ y ]( const auto & p ) { return( p.first == y ); }
                           ) , v.end() );
  if( v.empty() )
   m_latent_inv.erase( iit );
  }

 m_latent.erase( it );
 f_dirty_Lc = true;  // the latent costs of its entities change

 }  // end( LagBFunction::drop_latent )

/*--------------------------------------------------------------------------*/

std::vector< ColVariable * > LagBFunction::latent_to_terms( void )
{
 std::vector< ColVariable * > chgd;
 if( m_latent_inv.empty() )
  return( chgd );

 std::vector< std::pair< Index , ColVariable * > > opened;
 v_Block.front()->get_latent_opened( opened );
 if( opened.empty() )
  return( chgd );

 // the new terms of each multiplier, j leaving the latent lists
 std::unordered_map< ColVariable * , LinearFunction::v_coeff_pair > add;
 for( const auto & [ j , x ] : opened ) {
  const auto iit = m_latent_inv.find( j );
  if( iit == m_latent_inv.end() )
   continue;
  for( const auto & [ y , a ] : iit->second ) {
   add[ y ].emplace_back( x , a );
   const auto lit = m_latent.find( y );
   if( lit == m_latent.end() )
    continue;
   auto & l = lit->second;
   const auto pos = std::lower_bound( l.begin() , l.end() , j ,
                                      []( const auto & p , Index k ) {
                                       return( p.first < k ); } );
   if( ( pos != l.end() ) && ( pos->first == j ) )
    l.erase( pos );
   if( l.empty() )
    m_latent.erase( lit );
   }
  m_latent_inv.erase( iit );
  }

 // the terms get them as any other addition, whose Modification updates
 // CostMatrix [see guts_of_this_add_Modification()], which has first to
 // have the new Variable of the Objective
 grow_CostMatrix();
 for( auto & [ y , terms ] : add ) {
  const auto it = std::find_if( LagPairs.begin() , LagPairs.end() ,
                                [ y ]( const auto & p ) {
                                 return( p.first == y ); } );
  if( it == LagPairs.end() )
   continue;
  static_cast< p_LF >( it->second )->add_variables( std::move( terms ) ,
                                                    eModBlck );
  chgd.push_back( y );
  }

 std::sort( chgd.begin() , chgd.end() );
 f_dirty_Lc = true;
 return( chgd );

 }  // end( LagBFunction::latent_to_terms )

/*--------------------------------------------------------------------------*/

void LagBFunction::store_linearization( Index name , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( name >= g_pool.size() )
  throw( std::logic_error(
	 "LagBFunction::store_linearization: invalid linearization name" ) );

 // throw exception if the solution does not exist or has been already stored
 if( LastSolution< Inf< Index >() )
  throw( std::logic_error( "LagBFunction: unavailable linearization" ) );

 // get the current Solution from the Solver - - - - - - - - - - - - - - - - -

 if( NoSol )
  // put there any non-nullptr to mark the slot as taken
  g_pool[ name ].sol = reinterpret_cast< Solution * >( this );
 else {
  delete g_pool[ name ].sol;  // delete the Solution already there (if any)

  // get a "fully loaded" Solution out of the inner Block, using the default
  // f_solution_Configuration in the BlockConfig of the inner Block
  g_pool[ name ].sol = v_Block.front()->get_Solution( nullptr , false );
  if( ! g_pool[ name ].sol )
   throw( std::logic_error( "LagBFunction: no Solution provided by Block" ) );
  }

 g_pool[ name ].varsol = VarSol;  // record the Solution type
 if( ! NoSol )                    // and the Solution is told what it holds
  g_pool[ name ].sol->is_direction( ! VarSol );
 // reset the slot in case it previously held a convexified linearization; the
 // epigraphic correction (if any) is computed right below
 g_pool[ name ].convexified = false;
 g_pool[ name ].value = 0;
 g_pool[ name ].conv_active.clear();
 // stale subgradient cache (repopulated below)
 g_pool[ name ].quad_sq.clear();
 LastSolution = name;             // record that the Solution has been stored

 // the stored x* need not be a genuine subproblem solution: when it is a
 // *convex combination* of subproblem solutions, re-evaluating the objective
 // then gives the value at the (fractional) combination point, f(conv),
 // rather than the value the dual actually attains, Sum_k mult_k f(x_k); the
 // two coincide only when the objective is affine. The latter (epigraphic)
 // value is the exact constant of the linearization and equals
 // value - < lambda , G > , where "value" is get_value(), provided it is the
 // value of Fi, i.e., the inner Solver has closed its gap [see
 // inner_value_exact()]: a bound short of it (an inner Solver stopped at a
 // cutoff) would put the linearization on the wrong side of Fi, while
 // f(conv) is always valid, conv being feasible. Store the difference
 // delta_na = epigraphic - f(conv) as the (cost-independent) correction, so
 // that later re-evaluations f(conv) + value reconstruct the exact constant.
 // For a genuine extreme point delta_na is ~0. EAGER (default): instead store
 // the full epigraphic constant itself in value (= epigraphic when
 // convexified, else c·conv), so that get_linearization_constant() can
 // return it without re-reading the Solution; it is maintained on cost
 // changes by update_CostMatrix_*().
 if( ( ! NoSol ) && VarSol && inner_Solver() && ( ! std::isnan( f_yb ) ) ) {
  double fv = get_value();                          // = (lb|ub) + f_yb
  if( ( fv > - Inf< FunctionValue >() ) && ( fv < Inf< FunctionValue >() ) &&
      inner_value_exact( fv ) ) {
   double cx = get_linearization_constant( name );  // = f(conv) (value is 0)
   double lG = 0;                                   // = <lambda,G>
   for( auto & lp : LagPairs ) {
    lp.second->compute();
    lG += lp.first->get_value() * lp.second->get_value();
    }
   double epigraphic = fv - lG;
   bool cvx = ( std::abs( epigraphic - cx ) >
                1e-9 * std::max( double( 1 ) , std::abs( epigraphic ) ) );
   g_pool[ name ].convexified = cvx;
   g_pool[ name ].value = f_lazy_eval ? ( epigraphic - cx )        // delta_na
                                      : ( cvx ? epigraphic : cx ); // const
   }
  else
   if( ! f_lazy_eval )   // fv not finite, or not Fi: store the bare c·conv
    g_pool[ name ].value = get_linearization_constant( name );
  }
 else
  if( ( ! f_lazy_eval ) && ( ! NoSol ) )  // EAGER needs a stored constant
   g_pool[ name ].value = get_linearization_constant( name );  // = c·conv

 // EAGER (phase 2): cache x*_k on the dual-pair coords (v_active) so the
 // subgradient can later be rebuilt without writing the Solution into the
 // Block. The Block still holds x*_k here (the fresh solution).
 populate_conv_active( name );

 // the squares of a genuine point, for the changes of the quadratic costs;
 // those of a convexified one are not those of the point it holds
 if( ! g_pool[ name ].convexified )
  populate_quad_sq( name );

 if( name >= f_max_glob )         // update f_max_glob
  f_max_glob = name + 1;

 // if necessary, issue the Modification - - - - - - - - - - - - - - - - - - -

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
                                this , C05FunctionMod::GlobalPoolAdded ,
                                Subset( { name } ) , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LagBFunction::store_linearization( Index ) )

/*--------------------------------------------------------------------------*/

void LagBFunction::store_combination_of_linearizations(
	c_LinearCombination & coefficients , Index name , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( name >= g_pool.size() )
  throw( std::logic_error( "max size of global pool already exceed" ) );

 if( coefficients.empty() )
  throw( std::invalid_argument( "the convex combination is empty" ) );

 if( name >= f_max_glob )      // update f_max_glob
  f_max_glob = name + 1;

 if( NoSol ) {  // only pretend you are doing it
  g_pool[ name ].sol = reinterpret_cast< Solution * >( this );
  g_pool[ name ].varsol = true;
  return;
  }

 #if CHECK_SOLUTIONS & 4
  std::cout << "LagBFunction " << this << ": computing "
	    << coefficients.size() << "-combination in "
	    << name << std::endl;
 #endif

 // get a scaled version of the first Solution
 auto first = coefficients[ 0 ].first;
 auto convex_combination = ( g_pool[ first ].sol
			     )->scale( coefficients[ 0 ].second );
 // the combination is diagonal as soon as one of its constituents is, the
 // vertical ones entering it with conic multipliers; it is vertical only if
 // all of them are
 bool type = g_pool[ first ].varsol;

 // for all other Solutions in the pool
 for( Index i = 1 ; i < coefficients.size() ; ++i ) {
  auto pos = coefficients[ i ].first;
  if( pos == first )
   continue;
  auto mult = coefficients[ i ].second;

  #if CHECK_SOLUTIONS & 4
   std::cout << "pos = " << pos << ", mult = " << mult << ", sol = "
             << * g_pool[ pos ].sol;
  #endif

  // add the new term to the convex combination
  convex_combination->sum( g_pool[ pos ].sol , mult );

  if( g_pool[ pos ].varsol )
   type = true;
  }

 // BEFORE overwriting slot 'name' (it may itself be one of the constituents),
 // compute the EPIGRAPHIC value of the combination from the constituents:
 // each get_linearization_constant() returns f( x_k ) plus the constituent's
 // own correction, i.e. its epigraphic value, so this sum is sum_k lambda_k
 // f(x_k)
 double agg = 0;
 for( const auto & cf : coefficients )
  agg += cf.second * get_linearization_constant( cf.first );

 delete g_pool[ name ].sol;  // delete the current Solution (if any)

 g_pool[ name ].sol = convex_combination;  // store the Solution

 // EAGER subgradient for the combination: the coupled-coord values of the
 // combined Solution are the same linear combination of the
 // constituents' values, so conv_active combines element-wise exactly like
 // the Solution does (scale the first, then sum the rest, skipping a repeated
 // 'first' index as the Solution loop above). This gives the aggregate a
 // write-free subgradient too. Needs external mode, a current v_active and
 // every constituent to carry a shape-matching conv_active; otherwise leave
 // empty -> sol->write fallback. NB: read the constituents from the OLD pool
 // state (name itself may be one of them); g_pool[ name ].conv_active is not
 // overwritten until the assignment below, mirroring how agg and the Solution
 // sum read the old constituents.
 std::vector< Vec_FunctionValue > comb_ca;
 if( ( ! f_lazy_eval ) && ( ! f_active_dirty ) &&
     ( v_active.size() == CostMatrix.size() ) ) {
  bool ok = true;
  for( const auto & cf : coefficients ) {
   const auto & cca = g_pool[ cf.first ].conv_active;
   if( cca.size() != v_active.size() ) { ok = false; break; }
   for( Index h = 0 ; ok && ( h < cca.size() ) ; ++h )
    if( cca[ h ].size() != v_active[ h ].size() ) { ok = false; break; }
   if( ! ok ) break;
   }
  if( ok ) {
   comb_ca.assign( v_active.size() , Vec_FunctionValue() );
   const auto & c0 = g_pool[ first ].conv_active;
   const double m0 = coefficients[ 0 ].second;
   for( Index h = 0 ; h < v_active.size() ; ++h ) {
    comb_ca[ h ].resize( v_active[ h ].size() );
    for( Index t = 0 ; t < comb_ca[ h ].size() ; ++t )
     comb_ca[ h ][ t ] = m0 * c0[ h ][ t ];
    }
   for( Index i = 1 ; i < coefficients.size() ; ++i ) {
    const auto pos = coefficients[ i ].first;
    if( pos == first )
     continue;
    const double mult = coefficients[ i ].second;
    const auto & cc = g_pool[ pos ].conv_active;
    for( Index h = 0 ; h < v_active.size() ; ++h )
     for( Index t = 0 ; t < comb_ca[ h ].size() ; ++t )
      comb_ca[ h ][ t ] += mult * cc[ h ][ t ];
    }
   }
  }

 // the squares of the values of the Variable of the DQuadFunction combine
 // as the Solution do [see intPoolQuadMem], provided that every constituent
 // has them, on the same Variable; read from the old pool state as well
 std::vector< std::pair< const Variable * , double > > comb_sq;
 if( f_quad_mem ) {
  const auto & s0 = g_pool[ first ].quad_sq;
  bool ok = ! s0.empty();
  for( const auto & cf : coefficients ) {
   const auto & sk = g_pool[ cf.first ].quad_sq;
   if( ( sk.size() != s0.size() ) ||
       ( ! std::equal( sk.begin() , sk.end() , s0.begin() ,
		       []( const auto & a , const auto & b ) {
			return( a.first == b.first ); } ) ) ) {
    ok = false;
    break;
    }
   }
  if( ok ) {
   comb_sq = s0;
   for( auto & el : comb_sq )
    el.second *= coefficients[ 0 ].second;
   for( Index i = 1 ; i < coefficients.size() ; ++i ) {
    const auto pos = coefficients[ i ].first;
    if( pos == first )
     continue;
    const auto & sk = g_pool[ pos ].quad_sq;
    for( Index t = 0 ; t < comb_sq.size() ; ++t )
     comb_sq[ t ].second += coefficients[ i ].second * sk[ t ].second;
    }
   }
  }

 g_pool[ name ].varsol = type;             // store the type
 if( g_pool[ name ].sol )                  // and the Solution is told it
  g_pool[ name ].sol->is_direction( ! type );
 g_pool[ name ].conv_active = std::move( comb_ca );  // empty if not combinable
 g_pool[ name ].quad_sq = std::move( comb_sq );      // empty if not combinable

 if( name == LastSolution )    // if this was the Solution in the inner Block
  LastSolution = g_pool.size();  // it is no longer valid

 // EAGER (default): store the full epigraphic constant agg directly; under
 // eager get_linearization_constant( cf.first ) above already returned each
 // constituent's full constant, so agg is the exact combination constant and
 // is returned as-is (no f(conv) re-read). LAZY: store the correction
 // delta_na = agg - f(conv); with value == 0 / convexified == false, the call
 // returns the bare f(conv), so afterwards f(conv) + value == agg.
 if( ! f_lazy_eval ) {
  g_pool[ name ].value = agg;
  g_pool[ name ].convexified = true;
  }
 else {
  g_pool[ name ].convexified = false;
  g_pool[ name ].value = 0;
  g_pool[ name ].value = agg - get_linearization_constant( name );
  g_pool[ name ].convexified = true;
  }

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
                                this , C05FunctionMod::GlobalPoolAdded ,
                                Subset( { name } ) , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LagBFunction::store_convex_combination_of_linearizations )

/*--------------------------------------------------------------------------*/

void LagBFunction::delete_linearization( Index name , ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( ( name >= g_pool.size() ) || ( ! g_pool[ name ].sol ) )
  throw( std::invalid_argument(
	 "LagBFunction::delete_linearization: invalid linearization name" ) );

 if( ! NoSol )                    // if the Solution is there
  delete g_pool[ name ].sol;    // delete it
 g_pool[ name ].sol = nullptr;  // mark that the position is empty

 if( name == LastSolution )    // if this was the Solution in the inner Block
  LastSolution = g_pool.size();  // it is no longer valid

 update_f_max_glob();

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
                                this , C05FunctionMod::GlobalPoolRemoved ,
                                Subset( { name } ) , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LagBFunction::delete_linearization )

/*--------------------------------------------------------------------------*/

void LagBFunction::delete_linearizations( Subset && which , bool ordered ,
					  ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 if( which.empty() ) {  // delete them all
  if( NoSol )
   for( Index i = 0 ; i < f_max_glob ; ++i )
    g_pool[ i ].sol = nullptr;
  else
   for( Index i = 0 ; i < f_max_glob ; ++i )
    if( g_pool[ i ].sol ) {
     delete g_pool[ i ].sol;
     g_pool[ i ].sol = nullptr;
     }

  f_max_glob = 0;
  if( LastSolution< Inf< Index >() )  // LastSolution was in the global pool
   LastSolution = g_pool.size();     // it is no longer valid

  if( f_Observer && f_Observer->issue_mod( issueMod , Function::eModFValues ) )
   f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
                                  this , C05FunctionMod::GlobalPoolRemoved ,
                                  std::move( which ) , 0 ,
                                  Observer::par2concern( issueMod ) ) ,
                                 Observer::par2chnl( issueMod ) );
  return;  // all done
  }

 // here, which is not empty, so we have to delete the given subset
 if( ! ordered )
  std::sort( which.begin() , which.end() );

 if( which.back() >= g_pool.size() )
  throw( std::invalid_argument(
       "LagBFunction::delete_linearizations: invalid linearization name" ) );

 for( auto i : which ) {
  if( ! g_pool[ i ].sol )
   throw( std::invalid_argument(
       "LagBFunction::delete_linearizations: invalid linearization name" ) );

  if( i == LastSolution )    // if this was the Solution in the inner Block
   LastSolution = g_pool.size();  // it is no longer valid

  if( ! NoSol )               // if a Solution really is there
   delete g_pool[ i ].sol;  // delete it
  g_pool[ i ].sol = nullptr;
  }

 update_f_max_glob();

 if( ( ! f_Observer ) ||
     ( ! f_Observer->issue_mod( issueMod , Function::eModFValues ) ) )
  return;

 f_Observer->add_Modification( std::make_shared< C05FunctionMod >(
                                this , C05FunctionMod::GlobalPoolRemoved ,
                                std::move( which ) , 0 ,
                                Observer::par2concern( issueMod ) ) ,
                               Observer::par2chnl( issueMod ) );

 }  // end( LagBFunction::delete_linearizations )

/*--------------------------------------------------------------------------*/

int LagBFunction::compute( bool changedvars )
{
 // if a BlockSolverConfig is waiting for the first compute(), apply it now
 // [see set_lazy_inner_BlockSolverConfig()]
 apply_lazy_inner_BlockSolverConfig();

 auto is = inner_Solver();
 if( ! is )  // there is no inner Solver [see intInnrSlvr]
  throw( std::logic_error( "LagBFunction::compute: no inner Solver" ) );

 // the estimate given to the inner Solver [see set_value_estimate()]
 // serves this compute() only: whatever way out it takes, the inner Solver
 // is left with none, which changes nothing after its compute()
 OnExit forget_estimate( [ is ]() { is->set_value_estimate(); } );

 // the parameters given by index when there was no inner Solver
 if( has_idx_pars() )
  name_idx_pars( is );

 // a new inner Solver gets all the parameters given [see f_allCC]
 const bool new_slv = ! same_slv( is );

 // if required, check if b == 0 or not- - - - - - - - - - - - - - - - - - - -
 if( f_yb == INF ) {
  f_yb = -INF;  // b == 0 until otherwise proven
  for( auto const & lp : LagPairs )
   if( static_cast< p_LF >( lp.second )->get_constant_term() ) {
    f_yb = NaN; break;  // if b has nonzeros, yb need be recomputed
    }
  }

 // check what needs be updated- - - - - - - - - - - - - - - - - - - - - - - -
 if( changedvars && ( ! ( LagPairs.empty() && ( ! f_c_changed ) ) ) ) {
  // if the Lagrangian variables have changed, then Lagrangian costs
  // c^y = c + yA need to be recomputed; however, this is unless there are
  // actually no Lagrangian variables and the costs are still the original
  // ones, because then c^y = c
  f_dirty_Lc = true;
  if( ( ! std::isnan( f_yb ) ) && ( f_yb > -INF ) )
                      // unless b is known to be all-0
   f_yb = NaN;        // force to recompute the linear term yb
  }

 // see if entries of the inner obj have to be "stealthily" added- - - - - - -
 // this requires locking the inner Block, which we do only once
 bool tounlock = false;

 // if there are pending additions to the inner objective, flush them now
 bool had_pending = false;
 for( const auto & bucket : v_tmpCP )
  if( ! bucket.empty() ) { had_pending = true; break; }

 if( had_pending )
  tounlock = flush_v_tmpCP();

 // if the inner Block was locked for this, it is unlocked below, or here if
 // an exception comes first
 OnExit unlock_inner( [ & ]() {
  if( tounlock )
   v_Block.front()->unlock( f_id );
  } );

 // flushing new variables into the objective changes costs, so mark dirty
 if( had_pending )
  f_dirty_Lc = true;

 // ensure CostMatrix has at least as many columns as the current #active var
 // in each objective (do not shrink here; we will use min(cm,nv) below)
 grow_CostMatrix();

 // if necessary, recompute the Lagrangian costs c^y = c + yA- - - - - - - - -
 if( f_dirty_Lc ) {
  // temp array of y values, more cache friendly
  Vec_FunctionValue y( LagPairs.size() );
  for( Index i = 0 ; i < LagPairs.size() ; ++i )
   y[ i ] = LagPairs[ i ].first->get_value();

  // (re)build v_active if the dual-pair / variable structure changed: per
  // objective, the sorted positions j coupled to a multiplier (non-empty
  // CostMatrix[h][j].second). Cached; rebuilt only on f_active_dirty, so the
  // per-compute loop below iterates O(|coupled|) and not O(#vars).
  // A position that has lost its last multiplier [see remove_variable()]
  // still carries in the Objective the Lagrangian cost last written there:
  // it is kept until the loop below has put its original cost back, which
  // the next rebuild sees, dropping it
  if( f_active_dirty ) {
   v_active.assign( CostMatrix.size() , Subset() );
   for( Index h = 0 ; h < CostMatrix.size() ; ++h ) {
    const auto & cm = CostMatrix[ h ];
    auto * fn = v_Obj[ h ]->get_function();
    const Index nv = ! v_ObjIsQuad[ h ]
                      ? static_cast< p_LF >( fn )->get_num_active_var()
                      : static_cast< p_QF >( fn )->get_num_active_var();
    for( Index i = 0 ; i < cm.size() ; ++i )
     if( ( ! cm[ i ].second.empty() ) ||
         ( ( i < nv ) &&
           ( ( ! v_ObjIsQuad[ h ]
               ? static_cast< p_LF >( fn )->get_v_var()[ i ].second
               : std::get< 1 >( static_cast< p_QF >( fn )->get_v_var()[ i ] ) )
             != cm[ i ].first ) ) )
      v_active[ h ].push_back( i );
    }
   f_active_dirty = false;
   // v_active changed shape: any conv_active stored against the old structure
   // is now misaligned. Drop them so get_linearization_coefficients() falls
   // back to sol->write() until those entries are re-stored against the new
   // v_active. Structural changes are rare, so the scan is cheap amortised.
   for( auto & el : g_pool )
    el.conv_active.clear();
   }

  // the costs are no longer the original ones as soon as the first is
  // written, so that cleanup_inner_objective() puts them back also if an
  // exception stops the loop half-way
  f_c_changed = true;

  // the inner Block is locked for the whole loop, and with it every Block of
  // v_BlockBFS: Modification are ignored while one of them is written [see
  // f_play_dumb], and one of another Block, by another thread, would be
  // lost if that Block were not locked as well
  if( ( ! tounlock ) && ( ! v_Block.front()->is_owned_by( f_id ) ) ) {
   if( ! v_Block.front()->lock( f_id ) )
    return( kError );
   tounlock = true;  // [see unlock_inner]
   }

  // loop over all Blocks in BFS order
  for( Index h = 0 ; h < CostMatrix.size() ; ++h ) {
   const auto & cm = CostMatrix[ h ];

   // compute how many coefficients we can safely write (objective may have
   // grown)
   auto * fn = v_Obj[ h ]->get_function();
   Index nv = ! v_ObjIsQuad[ h ]
               ? static_cast< p_LF >( fn )->get_num_active_var()
               : static_cast< p_QF >( fn )->get_num_active_var();
   const Index m = std::min< Index >( nv , static_cast< Index >( cm.size() ) );

   // sparse Lagrangian-cost update
   // recompute c^y = c + yA only for coords coupled to a multiplier
   // (non-empty A_j; the rest keep c_j, already loaded), and among those
   // write only the ones that actually changed since the last write. The
   // current (last-written) value is read straight from the objective via
   // get_v_var() -- no mirror, no extra memory. COSTTOL filters numerical
   // noise; comparing against the loaded value (not the last computed) lets
   // sub-tolerance changes accumulate and so bounds the drift.
   const double tol = f_cost_tol;     // dblCostTol

   // if the Block has not been locked yet and it is not owned
   bool block_locked = false;
   Block * blk = v_BlockBFS[ h ];
   if( ! blk->is_owned_by( f_id ) ) {
    if( ! blk->lock( f_id ) )  // try to lock it; failure
     return( kError );         // clearly is an error
    block_locked = true;       // it'll have to be unlocked
    }

   // ... at the end of this iteration, also if an exception crosses it
   OnExit unlock_blk( [ & ]() {
    if( block_locked )
     blk->unlock( f_id );
    } );

   // collect the coords whose c^y actually changes (reading the current
   // loaded coefficient under the lock)
   Subset chgidx;
   Vec_FunctionValue chgval;
   for( Index i : v_active[ h ] ) {  // only coords coupled to a multiplier
    if( i >= m )                     // beyond current objective (shrunk): skip
     continue;
    // the Lagrangian term is divided by the weight of the Objective, which
    // the Solver of the inner Block multiplies it by [see v_ObjW]
    // a value within the rounding of its own terms, i.e., not above
    // (n + 1) eps ( |c_i| + \sum_k | y_k a_{ki} | / w ) for n terms, is a
    // cancellation and is written as 0
    double lag = 0;
    double mag = 0;
    for( const auto & el : cm[ i ].second ) {
     const double term = y[ el.first ] * el.second;
     lag += term;
     mag += std::abs( term );
     }
    double newval = cm[ i ].first + lag / obj_w( h );
    if( std::abs( newval ) <=
        double( cm[ i ].second.size() + 1 ) *
        std::numeric_limits< double >::epsilon() *
        ( std::abs( cm[ i ].first ) + mag / std::abs( obj_w( h ) ) ) )
     newval = 0;
    double oldval = ! v_ObjIsQuad[ h ]
       ? static_cast< p_LF >( fn )->get_v_var()[ i ].second
       : std::get< 1 >( static_cast< p_QF >( fn )->get_v_var()[ i ] );
    if( ( std::abs( newval - oldval ) >
	  tol * std::max( double( 1 ) , std::abs( newval ) ) ) ||
        ( ( newval == 0 ) && ( oldval != 0 ) ) ) {
     chgidx.push_back( i );
     chgval.push_back( newval );
     }
    }

   if( ! chgidx.empty() ) {
    f_play_dumb = true;         // ignore any ensuing Modification
    OnExit not_dumb( [ this ]() { f_play_dumb = false; } );

    // The Modification is issued on the standard channel, and therefore with
    // concerns_Block() == true: the inner Block must see it as any other
    // Objective change, so that it can fold it into its physical
    // representation and re-issue it in its own physical language to the
    // Solver registered on it (e.g. ThermalUnitBlock translating the new
    // Lagrangian costs for its DP solvers, which never look at the abstract
    // representation). On its way up it then reaches this LagBFunction,
    // which is the f_Block of the inner Block and, f_play_dumb being set,
    // drops it without forwarding it [see add_Modification()]: hence no
    // enclosing LagBFunction ever sees the write, and none can take it for a
    // change of the original costs.
    //
    // chgidx is sorted with distinct entries (it is a subset of the sorted
    // v_active[h] pushed in order), so it represents a contiguous run iff
    // back - front + 1 == size -- an O(1) test. In that (very common) case
    // the changed set IS a Range: issue the Range overload, which avoids
    // building / carrying the O(k) index vector in the Modification (this is
    // also the original pre-sparse write path). Otherwise fall back to the
    // Subset form.
    const bool is_range =
     ( chgidx.back() - chgidx.front() + 1 == Index( chgidx.size() ) );
    if( ! v_ObjIsQuad[ h ] ) {
     auto * lf = static_cast< p_LF >( fn );
     if( is_range )
      lf->modify_coefficients( std::move( chgval ) ,
			       Range( chgidx.front() , chgidx.back() + 1 ) );
     else
      lf->modify_coefficients( std::move( chgval ) , std::move( chgidx ) );
     }
    else {
     auto * qf = static_cast< p_QF >( fn );
     if( is_range )
      qf->modify_linear_coefficients( std::move( chgval ) ,
				      Range( chgidx.front() ,
					     chgidx.back() + 1 ) );
     else
      qf->modify_linear_coefficients( std::move( chgval ) ,
				      std::move( chgidx ) );
     }

    }  // back to normal operations [see not_dumb]

   // if the Block had to be locked, for whatever reason, it is unlocked
   // here [see unlock_blk]
   }

  // the inner Block gets the Lagrangian costs of its latent entities
  if( ( ! m_latent.empty() ) || f_latent_sent ) {
   std::vector< std::pair< Index , double > > lc;
   for( Index i = 0 ; i < LagPairs.size() ; ++i )
    if( auto it = m_latent.find( LagPairs[ i ].first ) ;
        it != m_latent.end() )
     for( const auto & [ j , a ] : it->second )
      lc.emplace_back( j , y[ i ] * a / obj_w( 0 ) );
   std::sort( lc.begin() , lc.end() ,
              []( const auto & a , const auto & b ) {
               return( a.first < b.first ); } );
   Index k = 0;  // merge the costs of the same entity
   for( Index h = 0 ; h < lc.size() ; ++h )
    if( k && ( lc[ k - 1 ].first == lc[ h ].first ) )
     lc[ k - 1 ].second += lc[ h ].second;
    else
     lc[ k++ ] = lc[ h ];
   lc.resize( k );

   Block * blk = v_Block.front();
   bool block_locked = false;
   if( ! blk->is_owned_by( f_id ) ) {
    if( ! blk->lock( f_id ) )
     return( kError );
    block_locked = true;
    }
   blk->set_latent_costs( lc );
   f_latent_sent = ! lc.empty();
   if( block_locked )
    blk->unlock( f_id );
   }

  f_dirty_Lc = false;           // Lagrangian costs are current
  }

 // if the inner Block had to be locked, for whatever reason
 if( tounlock ) {
  v_Block.front()->unlock( f_id );  // unlock it
  tounlock = false;                 // [see unlock_inner]
  }

 // if necessary, recompute the linear term- - - - - - - - - - - - - - - - - -
 if( std::isnan( f_yb ) ) {
  f_yb = 0;
  for( const auto & lp : LagPairs )
   f_yb += static_cast< p_LF >( lp.second )->get_constant_term() *
           lp.first->get_value();
  }

 // the cutoffs and the absolute accuracy of the LagBFunction are given to
 // the Solver of the inner Block, which sees neither the weight W of its
 // Objective [see v_ObjW] nor the linear term y b: the value being
 // W v + y b, with v that of the Solver, a cutoff c is ( c - y b ) / W for
 // it, and the accuracy is divided by W
 {
  // with a weight of 0 the inner Block counts for nothing, and its Solver
  // has no cutoff and no accuracy of the value to be told of; with W < 0 an
  // upper bound c on W v + y b is the lower bound ( c - y b ) / W on v, and
  // vice versa, and + INF (no cutoff) for one is - INF for the other
  const double w = inner_weight();
  // f_yb is finite, or - INF for b == 0, since it has been computed above
  const double yb = f_yb > -INF ? f_yb : 0;
  const auto to_inner = [ w , yb ]( double c ) {
   return( ( std::abs( c ) < INF ) ? ( c - yb ) / w : ( w > 0 ? c : - c ) );
   };
  if( w != 0 ) {
   if( ! std::isnan( f_up_cut ) )
    add_scaled_par( w > 0 ? "dblUpCutOff" : "dblLwCutOff" ,
		    to_inner( f_up_cut ) );
   if( ! std::isnan( f_lw_cut ) )
    add_scaled_par( w > 0 ? "dblLwCutOff" : "dblUpCutOff" ,
		    to_inner( f_lw_cut ) );
   if( ! std::isnan( f_abs_acc ) )
    add_scaled_par( "dblAbsAcc" , f_abs_acc / std::abs( w ) );
   }
  }

 // a new inner Solver gets all the parameters, then what has changed since
 // the last compute() as for the same one - - - - - - - - - - - - - - - - -
 if( new_slv ) {
  if( f_inner_log_set )  // the log first [see set_inner_log()]
   is->set_log( f_inner_log );
  if( ! f_allCC->empty() )
   is->set_ComputeConfig( f_allCC );
  f_last_slv = is;
  f_last_slv_version = v_Block.front()->get_Solver_version();
  }

 // if some parameters have been changed, set them - - - - - - - - - - - - - -
 if( f_CC_changed ) {
  is->set_ComputeConfig( f_CC );  // push the changes
  f_CC->clear();                  // clear the ComputeConfig
  f_CC->set_diff( true );         // but keep it in "diff mode"
  f_CC->set_relax( true );        // and "relax mode" [see init_CC()]
  f_CC_changed = false;           // no changes so far
  }

 // if the solution in the Block was the one out of the last call to
 // compute(), signal that it is no longer correct; this is done by
 // has_linearization(), but it is possible that get_linearization_*() is
 // called (on "old" linearizations) without calling it
 if( LastSolution == Inf< Index >() )
  LastSolution = g_pool.size();

 // finally, compute() the inner Block - - - - - - - - - - - - - - - - - - - -
 // it is assumed that the inner Block (B) does not have Variable defined in
 // other Blocks: then, the re-optimization of (B) can be performed starting
 // from the old solution, i.e., compute( false ) can be called; this means
 // that in fact the Solver may not have to do anything because the inner
 // Block may not have changed (say, only b has), but this is left to the
 // Solver to properly check to avoid doing useless work

 // recall the point where the inner Block is solved
 v_y_computed.resize( LagPairs.size() );
 for( Index i = 0 ; i < LagPairs.size() ; ++i )
  v_y_computed[ i ] = { LagPairs[ i ].first ,
                        LagPairs[ i ].first->get_value() };

 // return the status of the Solver as the status of the LagBFunction
 return( is->compute( false ) );

 }  // end( LagBFunction::compute )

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
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

Function::FunctionValue LagBFunction::get_constant_term( void ) const
{
 if( auto bk = get_inner_block() )
  return( get_recours_obj( bk , inner_weight() ) );
 return( 0 );
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::last_solution_to_block( const char * caller )
{
 // a solution outside the formulation of the inner Block has no Variable
 // to read the linearization from [see set_latent_terms()]
 if( ! m_latent.empty() ) {
  std::vector< std::pair< Index , double > > ls;
  v_Block.front()->get_latent_solution( ls );
  if( ! ls.empty() )
   throw( std::logic_error( std::string( "LagBFunction::" ) + caller +
                            ": the solution has latent entities" ) );
  }

 if( LastSolution != Inf< Index >() ) {  // the Block does not hold it yet
  auto is = inner_Solver();
  if( ! is )
   throw( std::logic_error( std::string( "LagBFunction::" ) + caller +
                           ": called with no Solver" ) );
  if( VarSol ) {
   is->get_var_solution();
   #if CHECK_SOLUTIONS
    auto blck = v_Block.front();
    #if CHECK_SOLUTIONS & 1
     SimpleConfiguration< double > sc( 1e-6 );
     if( ! blck->is_feasible( true , & sc ) )
      std::cout << "Error: solution infeasible " << std::endl;
    #endif
    #if CHECK_SOLUTIONS & 2
     auto ov = cptobj( blck );
     auto iv = is->get_var_value();
     if( std::abs( ov - iv ) >
	  1e-6 * std::max( double( 1 ) , std::abs( iv ) ) )
      std::cout << "Error: objval = " << ov << " != isval = " << iv
		 << std::endl;
    #endif
   #endif
   }
  else
   is->get_var_direction();

  LastSolution = Inf< Index >();
  }
 }  // end( LagBFunction::last_solution_to_block )

/*--------------------------------------------------------------------------*/

#if CHECK_SOLUTIONS & 2

// the value of the Objective of blck and of its sub-Block as the Solver of
// blck sees it, that of each sub-Block multiplied by its weight times w
static double cptobj( Block * blck , double w = 1 )
{
 double ov = 0;
 if( auto obj = memo_cast< FRealObjective * >( blck->get_objective() ) ) {
  obj->compute();
  ov = w * obj->value();
  }
 for( auto bk : blck->get_nested_Blocks() )
  ov += cptobj( bk , w * bk->get_objective_weight() );
 return( ov );
 }

#endif

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
// is the cached conv_active of g_pool[ name ] usable to rebuild the
// subgradient without writing the Solution? It is when the external (eager)
// mode is on and conv_active was stored against the *current* v_active
// structure (same shape). Structural changes invalidate it (compute() clears
// conv_active when it rebuilds v_active, so a shape mismatch here only guards
// against an interleaving).

void LagBFunction::populate_conv_active( Index name )
{
 // read x*_name at the dual-pair coords (v_active) from the CURRENT
 // inner-Block state (caller guarantees the Block holds x*_name) into
 // conv_active. No-op, leaving it EMPTY (=> sol->write fallback), under lazy
 // / NoSol, or while v_active is not current (f_active_dirty), or on a stale
 // out-of-range pos.

 auto & ca = g_pool[ name ].conv_active;
 if( f_lazy_eval || NoSol || f_active_dirty ||
     ( v_active.size() != CostMatrix.size() ) ) {
  ca.clear();
  return;
  }
 ca.assign( v_active.size() , Vec_FunctionValue() );
 bool ok = true;
 for( Index h = 0 ; ok && ( h < v_active.size() ) ; ++h ) {
  auto * fn = v_Obj[ h ]->get_function();
  ca[ h ].reserve( v_active[ h ].size() );
  if( ! v_ObjIsQuad[ h ] ) {
   const auto & rp = static_cast< p_LF >( fn )->get_v_var();
   for( Index j : v_active[ h ] ) {
    if( j >= rp.size() ) { ok = false; break; }   // v_active stale vs obj
    ca[ h ].push_back( rp[ j ].first->get_value() );
    }
   }
  else {
   const auto & rp = static_cast< p_QF >( fn )->get_v_var();
   for( Index j : v_active[ h ] ) {
    if( j >= rp.size() ) { ok = false; break; }
    ca[ h ].push_back( std::get< 0 >( rp[ j ] )->get_value() );
    }
   }
  }
 if( ! ok )                       // give up -> empty -> sol->write fallback
  ca.clear();
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

void LagBFunction::populate_quad_sq( Index name )
{
 auto & sq = g_pool[ name ].quad_sq;
 sq.clear();
 if( ( ! f_quad_mem ) || NoSol )
  return;

 for( Index h = 0 ; h < v_Obj.size() ; ++h )
  if( v_ObjIsQuad[ h ] )
   for( const auto & t : static_cast< p_QF >( v_Obj[ h ]->get_function()
					      )->get_v_var() ) {
    const auto xj = std::get< 0 >( t )->get_value();
    sq.emplace_back( std::get< 0 >( t ) , xj * xj );
    }

 std::sort( sq.begin() , sq.end() , by_variable );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

bool LagBFunction::conv_active_usable( Index name ) const
{
 if( f_lazy_eval )
  return( false );
 // v_active is rebuilt lazily in compute() when f_active_dirty; between a
 // structural Modification (variable/dual-pair add/remove, which updates
 // CostMatrix and sets f_active_dirty) and that rebuild, v_active and the
 // stored conv_active still hold the OLD positions while CostMatrix is
 // already the new one. Their sizes may even still match, so the shape check
 // below is not enough: using conv_active here would index the new CostMatrix
 // with stale positions and produce a wrong subgradient. Fall back to
 // sol->write until the rebuild (which also clears conv_active) has run and
 // the entries are re-stored.
 if( f_active_dirty )
  return( false );
 const auto & CA = g_pool[ name ].conv_active;
 if( ( CA.size() != v_active.size() ) || ( CA.size() != CostMatrix.size() ) )
  return( false );
 for( Index h = 0 ; h < CA.size() ; ++h )
  if( CA[ h ].size() != v_active[ h ].size() )
   return( false );
 return( true );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

bool LagBFunction::coeff_from_conv_active( FunctionValue * g , Range range ,
					   Index name )
{
 if( ! conv_active_usable( name ) )
  return( false );
 const auto & CA = g_pool[ name ].conv_active;

 // g_i = const_i + sum_{j coupled} a_{ij} x*_j: const_i is the constant term
 // of the relaxed-constraint LinearFunction (what get_value() adds), the
 // a_{ij} come from CostMatrix (the transpose of the dual pairs) and x*_j
 // from conv_active. This reproduces exactly LagPairs[ i
 // ].second->get_value() at x*.
 for( Index i = range.first ; i < range.second ; ++i )
  g[ i - range.first ] =
   static_cast< p_LF >( LagPairs[ i ].second )->get_constant_term();

 for( Index h = 0 ; h < CA.size() ; ++h ) {
  const auto & cm = CostMatrix[ h ];
  const auto & va = v_active[ h ];
  const auto & ca = CA[ h ];
  for( Index idx = 0 ; idx < va.size() ; ++idx ) {
   const FunctionValue xv = ca[ idx ];
   if( xv == 0 )
    continue;
   for( const auto & mon : cm[ va[ idx ] ].second ) {
    const Index i = mon.first;
    if( ( i >= range.first ) && ( i < range.second ) )
     g[ i - range.first ] += mon.second * xv;
    }
   }
  }
 return( true );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

bool LagBFunction::coeff_from_conv_active( FunctionValue * g ,
					   c_Subset & subset , Index name )
{
 if( ! conv_active_usable( name ) )
  return( false );
 const auto & CA = g_pool[ name ].conv_active;

 // map each requested multiplier to its output position, seed with const_i
 std::unordered_map< Index , Index > pos;
 pos.reserve( subset.size() );
 for( Index k = 0 ; k < subset.size() ; ++k ) {
  if( subset[ k ] >= get_num_active_var() )
   throw( std::invalid_argument( "wrong index in subset" ) );
  pos[ subset[ k ] ] = k;
  g[ k ] = static_cast< p_LF >( LagPairs[ subset[ k ] ].second
				)->get_constant_term();
  }

 for( Index h = 0 ; h < CA.size() ; ++h ) {
  const auto & cm = CostMatrix[ h ];
  const auto & va = v_active[ h ];
  const auto & ca = CA[ h ];
  for( Index idx = 0 ; idx < va.size() ; ++idx ) {
   const FunctionValue xv = ca[ idx ];
   if( xv == 0 )
    continue;
   for( const auto & mon : cm[ va[ idx ] ].second ) {
    auto it = pos.find( mon.first );
    if( it != pos.end() )
     g[ it->second ] += mon.second * xv;
    }
   }
  }
 return( true );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

void LagBFunction::get_linearization_coefficients( FunctionValue * g ,
						   Range range , Index name )
{
 range.second = std::min( range.second , get_num_active_var() );
 if( range.second <= range.first )
  return;

 // the solution shall be written in the Variable of the Block - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 if( name == Inf< Index >() ) {  // the last computed linearization- - - - - -

  last_solution_to_block( "get_linearization_coefficients" );
  }
 else {  // a linearization of the global pool - - - - - - - - - - - - - - - -
  if( NoSol )
   throw( std::logic_error( "LagBFunction: Solutions are not stored" ) );

  // assign Solution to the sub-Block in such a way the linearization
  // associated with the given name will be retrieved from the global pool

  if( ! g_pool[ name ].sol )
   throw( std::logic_error(
   "LagBFunction::get_linearization_coefficients: invalid linearization name"
			   ) );

  // EAGER (external subgradient): rebuild g from the stored conv_active
  // without writing the Solution into the inner Block (see
  // sparse_costs_design.md §4.4); fall back to the write below if conv_active
  // is unavailable/inconsistent.
  if( coeff_from_conv_active( g , range , name ) )
   return;

  if( LastSolution != name ) {
   g_pool[ name ].sol->write( v_Block.front() );
   LastSolution = name;
   }

  // populate-on-miss: the Block now holds x*_name; cache it so subsequent
  // subgradient queries for this entry skip the write. This self-heals the
  // conv_active cache after a structural change dropped it (one write per
  // entry instead of one per query). No-op under lazy / while v_active not
  // current.
  populate_conv_active( name );
  }  // end else - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 // for each Lagrangian multiplier y_i, the objective value of the relaxed
 // constraint (RCs)_i is the corresponding entry of the linearization
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 for( Index i = range.first ; i < range.second ; ++i ) {
  LagPairs[ i ].second->compute();
  *( g++ ) = LagPairs[ i ].second->get_value();
  }
 }  // end( LagBFunction::get_linearization_coefficients( * , range ) )

/*--------------------------------------------------------------------------*/

void LagBFunction::get_linearization_coefficients( FunctionValue * g ,
			      c_Subset & subset , bool ordered , Index name )
{
 // the solution shall be written in the Variable of the Block - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 if( name == Inf< Index >() ) {  // the last computed linearization- - - - - -
  last_solution_to_block( "get_linearization_coefficients" );
  }
 else {  // a linearization of the global pool - - - - - - - - - - - - - - - -
  if( NoSol )
   throw( std::logic_error( "LagBFunction: Solutions are not stored" ) );

  // assign Solution to the sub-Block in such a way the linearization
  // associated with the given name will be retrieved from the global pool

  if( ! g_pool[ name ].sol )
   throw( std::logic_error(
   "LagBFunction::get_linearization_coefficients: invalid linearization name"
			   ) );

  // EAGER (external subgradient): rebuild g from the stored conv_active
  // without writing the Solution into the inner Block; fall back to the
  // write below if conv_active is unavailable/inconsistent.
  if( coeff_from_conv_active( g , subset , name ) )
   return;

  if( LastSolution != name ) {
   g_pool[ name ].sol->write( v_Block.front() );
   LastSolution = name;
   }

  // populate-on-miss (#4); see the Range overload above.
  populate_conv_active( name );
  }  // end else - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 // for each Lagrangian multiplier y_i, the objective value of the relaxed
 // constraint (RCs)_i is the corresponding entry of the linearization - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 for( const auto i : subset ) {
  if( i >= get_num_active_var() )
   throw( std::invalid_argument( "wrong index in subset" ) );
  LagPairs[ i ].second->compute();
  *( g++ ) = LagPairs[ i ].second->get_value();
  }
 }  // end( LagBFunction::get_linearization_coefficients( * , subset ) )

/*--------------------------------------------------------------------------*/

Function::FunctionValue LagBFunction::get_linearization_constant( Index name )
{
 if( f_play_dumb )
  return( 0 );

 if( name == Inf< Index >() ) {  // the last computed linearization- - - - - -

  last_solution_to_block( "get_linearization_constant" );
  }
 else {  // a linearization of the global pool - - - - - - - - - - - - - - - -
  if( NoSol )
   throw( std::logic_error( "LagBFunction: Solutions are not stored" ) );

  if( ! g_pool[ name ].sol )  // if no such linearization
   return( NaN );               // return NaN

  // EAGER (intPoolExtMem == 0, default): the full epigraphic constant is kept
  // up-to-date in g_pool[ name ].value (set at store time, maintained on cost
  // changes). Return it directly WITHOUT writing the stored Solution into the
  // inner Block: this query is hot (the enclosing Solver asks for the
  // constant of every linearization at every iteration), so avoiding the
  // write is also a performance win. The store-time call has name ==
  // LastSolution and falls through to recompute c·conv as the basis for the
  // stored value.
  if( ( ! f_lazy_eval ) && ( name != LastSolution ) )
   return( g_pool[ name ].value );

  // assign Solution to the sub-Block in such a way the linearization
  // associated with the given name will be recovered from the global pool
  if( name != LastSolution ) {
   g_pool[ name ].sol->write( v_Block.front() );
   LastSolution = name;
   }
  }  // end else - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 // return the c x^* for the chosen solution x^*, where c are the *original*
 // costs. this corresponds to the value of the Lagrangian function
 // c x^* + y ( A x^* + b ) = c x^* + y g( x^* ) in y = 0 (in fact, the
 // linear term b is not involved)
 // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 // compute the value of the original Objective function (excluding any
 // Lagrangian terms) this includes both the Objective of the root Block and
 // those of all sub-Blocks recursively
 OFValue alpha = 0;

 // if PushCostToOwner == 0, only the root Block's Objective is modified,
 // so we can safely rely on get_objective_value() to collect the *original*
 // values of all sub-Block Objectives recursively
 if( ! PushCostToOwner )
  alpha += get_objective_value( get_inner_block() , inner_weight() );

 // for the root Block (and for all other Objectives when PushCostToOwner ==
 // 1), we need to compute the value "by hand" using the original coefficients
 // stored in CostMatrix, since their internal Objective may be modified
 for( Index h = 0 ; h < v_Obj.size() ; ++h )
  alpha += obj_w( h ) * own_objective_value( h );

 // epigraphic correction for a stored linearization. Under LAZY, value is the
 // cost-independent correction delta_na (0 for an original linearization,
 // epigraphic - f(conv) for a convexified one), ADDED to the re-evaluated
 // f(conv) so that f(conv) + value is the exact epigraphic constant (see
 // store_linearization()).
 if( ( name < Inf< Index >() ) && f_lazy_eval )
  // LAZY: value holds the cost-independent correction delta_na, to be ADDED
  // to the re-evaluated f(conv). (EAGER stores the FULL constant in value and
  // returns it via the early-return above; the only EAGER fall-through here
  // is the store-time call name == LastSolution, where alpha = f(conv)
  // recomputed above is exactly the basis store_linearization() wants --
  // adding value, the full constant, would double-count it.)
  alpha += g_pool[ name ].value;
 else
  if( name == Inf< Index >() ) {
   // the last computed linearization (name == Inf) has no global-pool entry,
   // so its correction (if any) is computed here. When the inner Solver is
   // itself a Lagrangian dual, x* is a convex combination of subproblem
   // solutions, and the alpha = f( conv ) computed above is the value at the
   // (fractional) combination point rather than the epigraphic value Sum_k
   // mult_k f( x_k ) the dual attains; the two coincide only when the
   // objective is affine. The exact constant equals value - <lambda,G> ,
   // where "value" is get_value(), provided it is the value of Fi, i.e., the
   // inner Solver has closed its gap [see inner_value_exact()]: a bound short
   // of it (an inner Solver stopped at a cutoff) would put the linearization
   // on the wrong side of Fi, while f( conv ) is always valid, conv being
   // feasible, and is then kept. Correct alpha by the difference when it is
   // significant (for a genuine extreme point get_value() == c x*, and the
   // stable c x* computed above is kept).
   if( VarSol && inner_Solver() && ( ! std::isnan( f_yb ) ) ) {
    double fv = get_value();                          // = (lb|ub) + f_yb
    if( ( fv > - Inf< FunctionValue >() ) && ( fv < Inf< FunctionValue >() )
	&& inner_value_exact( fv ) ) {
     double lG = 0;                                   // = <lambda,G>
     for( auto & lp : LagPairs ) {
      lp.second->compute();
      lG += lp.first->get_value() * lp.second->get_value();
      }
     double epigraphic = fv - lG;
     if( std::abs( epigraphic - alpha ) >
	 1e-9 * std::max( double( 1 ) , std::abs( epigraphic ) ) )
      alpha = epigraphic;
     }
    }
   }

 return( alpha );

 }  // end( LagBFunction::get_linearization_constant )

/*--------------------------------------------------------------------------*/
/*------------------- METHODS FOR HANDLING THE PARAMETERS ------------------*/
/*--------------------------------------------------------------------------*/

ComputeConfig * LagBFunction::get_ComputeConfig( bool all ,
					         ComputeConfig * ocfg ) const
{
 // get the "standard" part of the ComputeConfig - - - - - - - - - - - - - - -

 ComputeConfig * ccfg = C05Function::get_ComputeConfig( all , ocfg );

 if( ccfg && ccfg->f_extra_Configuration ) {
  // if an extra configuration is there (must have been in ocfg) - - - - - - -
  auto cc = dynamic_cast< SimpleConfig_p_p * >( ccfg->f_extra_Configuration );
  if( ! cc )
   throw( std::invalid_argument( "ocfg extra_Configuration is not a"
				 "SimpleConfiguration< pair< Cfg * > >" ) );

  auto bsc = dynamic_cast< BlockSolverConfig * >( cc->f_value.first );
  if( ! bsc )
   throw( std::invalid_argument(
	     "ocfg extra_Configuration first is not a BlockSolverConfig" ) );
  bsc->get( v_Block.front() , ! all );

  auto bc = dynamic_cast< BlockConfig * >( cc->f_value.second );
  if( ! bc )
   throw( std::invalid_argument(
	          "ocfg extra_Configuration second is not a BlockConfig" ) );
  bc->get( v_Block.front() );
  }
 else {  // else (the extra Configuration has to be constructed) - - - - - - -
  auto bsc = RBlockSolverConfig::get_right_BlockSolverConfig(
						   v_Block.front() , ! all );

  auto bc = OCRBlockConfig::get_right_BlockConfig( v_Block.front() );

  if( bsc || bc ) {
   auto cc = new SimpleConfig_p_p;

   cc->f_value.first = bsc;
   cc->f_value.second = bc;
   if( ! ccfg )
    ccfg = new ComputeConfig;
   ccfg->f_extra_Configuration = cc;
   }

  if( ccfg && ccfg->empty() ) {
   delete ccfg;
   ccfg = nullptr;
   }
  }

 return( ccfg );

 }  // end( LagBFunction::get_ComputeConfig )

/*--------------------------------------------------------------------------*/

int LagBFunction::get_A_nz( void )
{
 Index count = 0;
 for( const auto & CM : CostMatrix )
  for( const auto & col : CM )
   count += col.second.size();

 return( count );
}

/*--------------------------------------------------------------------------*/

void LagBFunction::get_MatDesc( int * Abeg , int * Aind , double * Aval ,
                                 int strt , int stp )
{
 // important note: the order of the variables in CostMatrix is *not* the
 // original order of the columns, which is how A here need be provided,
 // but rather the order of which they are in obj; not all of the variable
 // may be in obj, which means they do not appear in A anywhere (for
 // otherwise they would have been forcibly added to obj), which means
 // that the corresponding column in A is empty

 Index count = 0;
 Index j = 0;

 for( const auto & CM : CostMatrix )
  for( const auto & col : CM ) {
   Abeg[ j ] = count;

   for( const auto & CMjs : col.second )
    if( ( CMjs.first >= Index( strt ) ) && ( CMjs.first < Index( stp ) ) ) {
     Aind[ count ] = CMjs.first;
     Aval[ count++ ] = CMjs.second;
    }

   ++j;
  }

 Abeg[ j ] = count;

 }  // end( LagBFunction::get_MatDesc )

/*--------------------------------------------------------------------------*/
/*----- METHODS FOR HANDLING "ACTIVE" Variable IN THE LagBFunction ---------*/
/*--------------------------------------------------------------------------*/

ThinVarDepInterface::Index LagBFunction::is_active( const Variable * var )
 const {
 // few pairs are looked through, many are found by the index that the
 // methods changing LagPairs keep: this only reads, and hence it can be
 // called by any number of threads at once
 if( LagPairs.size() <= LP_IDX_MIN ) {
  auto idx = std::find_if( LagPairs.begin() , LagPairs.end() ,
			   [ & var ]( const auto & p )
			            { return( p.first == var ); } );

  return( idx != LagPairs.end() ? std::distance( LagPairs.begin() , idx )
                                : Inf< Index >() );
  }

 const auto it = f_lp_idx.find( var );
 return( it != f_lp_idx.end() ? it->second : Inf< Index >() );

 }  // end( LagBFunction::is_active )

/*--------------------------------------------------------------------------*/

void LagBFunction::update_lp_idx( Index from )
{
 if( LagPairs.size() <= LP_IDX_MIN ) {
  f_lp_idx.clear();
  return;
  }

 if( f_lp_idx.empty() ) {  // just over LP_IDX_MIN: the whole index is built
  from = 0;
  f_lp_idx.reserve( LagPairs.size() );
  }

 for( Index i = from ; i < LagPairs.size() ; ++i )
  f_lp_idx.insert_or_assign( LagPairs[ i ].first , i );

 }  // end( LagBFunction::update_lp_idx )

/*--------------------------------------------------------------------------*/

void LagBFunction::map_active( c_Vec_p_Var & vars , Subset & map ,
			       bool ordered ) const
{
 if( vars.empty() )
  return;

 if( map.size() < vars.size() )
  map.resize( vars.size() );

 if( ordered ) {
  // each of vars has to be found among the active ones, which may be more
  std::vector< bool > found( vars.size() , false );
  Index nfound = 0;
  for( Index i = 0 ; i < LagPairs.size() ; ++i ) {
   auto itvi = std::lower_bound( vars.begin() , vars.end() ,
                                 LagPairs[ i ].first );
   if( ( itvi != vars.end() ) && ( *itvi == LagPairs[ i ].first ) ) {
    const auto k = std::distance( vars.begin() , itvi );
    map[ k ] = i;
    if( ! found[ k ] ) {
     found[ k ] = true;
     ++nfound;
     }
    }
   }
  if( nfound < vars.size() )
   throw( std::invalid_argument( "map_active: some Variable not active" ) );
  }
 else {
  auto it = map.begin();
  for( auto var : vars ) {
   Index i = LagBFunction::is_active( var );
   if( i >= LagPairs.size() )
    throw( std::invalid_argument( "map_active: some Variable not active" ) );
   *( it++ ) = i;
   }
  }
 }  // end( LagBFunction::map_active )

/*--------------------------------------------------------------------------*/
/*--------------------------- PROTECTED METHODS ----------------------------*/
/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/*-------------------------- PRIVATE METHODS -------------------------------*/
/*--------------------------------------------------------------------------*/

bool LagBFunction::flush_v_tmpCP( void )
{
 bool tounlock = false;

 if( ! v_Block.front()->is_owned_by( f_id ) ) {  // if the inner Block is free
  if( ! v_Block.front()->lock( f_id ) )          // try to lock it
   throw( std::logic_error( "LagBFunction: cannot lock inner Block" ) );
  tounlock = true;                               // it'll have to be unlocked
  }

 f_play_dumb = true;                // ignore any ensuing Modification

 // if an exception comes before the end, go back to normal operations and
 // give the lock back here, since the caller never learns it was taken
 OnExit on_throw( [ & ]() {
  f_play_dumb = false;
  if( tounlock )
   v_Block.front()->unlock( f_id );
  } );

 // work on each Objective (inner block) — linear or quadratic
 bool all_flushed = true;
 for( Index h = 0 ; h < v_Obj.size() ; ++h ) {
  if( ! v_ObjIsQuad[ h ] ) {  // the linear case
   auto * lf = static_cast< p_LF >( v_Obj[ h ]->get_function() );
   const Index cur  = lf->get_num_active_var();
   const Index pend = v_tmpCP[ h ].size();

   // ensure CostMatrix has at least 'cur' columns even if there is nothing to
   // flush
   if( CostMatrix[ h ].size() < cur ) {
    CostMatrix[ h ].reserve( cur );
    while( CostMatrix[ h ].size() < cur )
     CostMatrix[ h ].emplace_back();  // default column (0.0, {})
   }
   // if there are pending variables, pre-grow columns up to cur + pend
   if( pend && CostMatrix[ h ].size() < cur + pend ) {
    const Index target = cur + pend;
    CostMatrix[ h ].reserve( target );
    while( CostMatrix[ h ].size() < target )
     CostMatrix[ h ].emplace_back();  // default column (0.0, {})
   }

   const Index cm_sz = CostMatrix[ h ].size();
   const Index can   = ( cm_sz > cur ) ?
                       std::min< Index >( pend , cm_sz - cur ) : 0;

   // use eNoBlck: the inner Block need not mirror the abstract change,
   // because LagBFunction manages the consistency externally (the added
   // variable carries no immediate cost contribution: linear coeff is set
   // when the Lagrangian costs are later updated via set_linear_term).
   // Without this, leaf Blocks whose add_Modification dispatcher does not
   // recognise FunctionModVarsAddd (e.g. ThermalUnitBlock) would throw.
   if( can == 1 )
    lf->add_variable( v_tmpCP[ h ].front().first ,
                      v_tmpCP[ h ].front().second , eNoBlck );
   else if( can > 1 ) {
    v_coeff_pair to_add( v_tmpCP[ h ].begin() , v_tmpCP[ h ].begin() + can );
    lf->add_variables( std::move( to_add ) , eNoBlck );
    }

   if( can )
    v_tmpCP[ h ].erase( v_tmpCP[ h ].begin() , v_tmpCP[ h ].begin() + can );

   // after add, ensure columns cover the new number of active variables
   {
    const Index new_cur = lf->get_num_active_var();
    if( CostMatrix[ h ].size() < new_cur ) {
     CostMatrix[ h ].reserve( new_cur );
     while( CostMatrix[ h ].size() < new_cur )
      CostMatrix[ h ].emplace_back();  // default column (0.0, {})
    }
   }

   if( ! v_tmpCP[ h ].empty() )
    all_flushed = false;
   }
  else {                      // the quadratic case
   auto * qf = static_cast< p_QF >( v_Obj[ h ]->get_function() );
   const Index cur  = qf->get_num_active_var();
   const Index pend = v_tmpCP[ h ].size();

   // ensure CostMatrix has at least 'cur' columns even if there is nothing to
   // flush
   if( CostMatrix[ h ].size() < cur ) {
    CostMatrix[ h ].reserve( cur );
    while( CostMatrix[ h ].size() < cur )
     CostMatrix[ h ].emplace_back();  // default column (0.0, {})
   }
   // if there are pending variables, pre-grow columns up to cur + pend
   if( pend && CostMatrix[ h ].size() < cur + pend ) {
    const Index target = cur + pend;
    CostMatrix[ h ].reserve( target );
    while( CostMatrix[ h ].size() < target )
     CostMatrix[ h ].emplace_back();  // default column (0.0, {})
   }

   const Index cm_sz = CostMatrix[ h ].size();
   const Index can   = ( cm_sz > cur ) ?
                       std::min< Index >( pend , cm_sz - cur ) : 0;

   // see comment in the LinearFunction branch above for why eNoBlck
   if( can == 1 )
    qf->add_variable( v_tmpCP[ h ].front().first ,
                      v_tmpCP[ h ].front().second , 0 , eNoBlck );
   else if( can > 1 ) {
    v_coeff_triple vars( can , coeff_triple( nullptr , 0 , 0 ) );
    for( Index i = 0 ; i < can ; ++i ) {
     std::get< 0 >( vars[ i ] ) = v_tmpCP[ h ][ i ].first;
     std::get< 1 >( vars[ i ] ) = v_tmpCP[ h ][ i ].second;
     }
    qf->add_variables( std::move( vars ) , eNoBlck );
    }

   if( can )
    v_tmpCP[ h ].erase( v_tmpCP[ h ].begin() , v_tmpCP[ h ].begin() + can );

   // after add, ensure columns cover the new number of active variables
   {
    const Index new_cur = qf->get_num_active_var();
    if( CostMatrix[ h ].size() < new_cur ) {
     CostMatrix[ h ].reserve( new_cur );
     while( CostMatrix[ h ].size() < new_cur )
      CostMatrix[ h ].emplace_back();  // default column (0.0, {})
    }
   }

   if( ! v_tmpCP[ h ].empty() )
    all_flushed = false;
   }
  }
 if( all_flushed )
  for( auto & bucket : v_tmpCP )
   bucket.clear();

 on_throw.dismiss();                // the caller unlocks [see return]
 f_play_dumb = false;               // back to normal operations

 return( tounlock );

 }  // end( LagBFunction::flush_v_tmpCP )

/*--------------------------------------------------------------------------*/

void LagBFunction::add_to_CostMatrix( v_c_dual_pair & newdp )
{
 f_active_dirty = true;  // dual-pair coupling changes -> v_active must rebuild

 // given a new vector of pairs < y_i , g_i( x ) >, that were not a part of
 // LagPairs already, update CostMatrix, which provides the information used
 // to compute the Lagrangian costs. the new g_i( x ) may contain some
 // Variable x_j that is not in the Objective of the inner Block already, in
 // which case this is added (and CostMatrix grows by one row)

 for( Index i = 0 ; i < newdp.size() ; ++i ) {  // for each < y_i , g_i( x ) >
  const auto gi = dynamic_cast< p_LF >( newdp[ i ].second );
  if( ! gi )
   throw( std::invalid_argument( "Lagrangian term not a LinearFunction" ) );

  const auto & rp = gi->get_v_var();
  for( const auto & rpj : rp ) {
   // for each Variable x_j in g_i( x ), add the pair < y_i , a_{ij} > to
   // CMh[ j ] (if it exists, otherwise create it)

   // construct the pair < y_i , a_{ij} > to be added to CMh[ j ]
   // note that we assume that auto contains new columns that will be added
   // after the current ones in LagPairs, hence the name that the ColVariable
   // newdp[ i ].first will get is LagPairs.size() + i
   const auto y_pair = mon_pair( LagPairs.size() + i , rpj.second );

   // identify the owning Block of the variable
   Index h;
   if( v_Obj.size() == 1 )
    h = 0;
   else {
    Block * bj = rpj.first->get_Block();
    auto it = Block2Idx.find( bj );
    if( it == Block2Idx.end() )
     throw( std::logic_error( "add_to_CostMatrix: variable block not found" )
	    );
    h = it->second;
    }

   // get the Function and active index
   auto * fobj = v_Obj[ h ];
   auto * fn = fobj->get_function();
   Index nv, j;
   if( ! v_ObjIsQuad[ h ] ) {
    auto * lf = static_cast< p_LF >( fn );
    nv = lf->get_num_active_var();
    j = lf->is_active( rpj.first );
    }
   else {
    auto * qf = static_cast< p_QF >( fn );
    nv = qf->get_num_active_var();
    j = qf->is_active( rpj.first );
    }

   // ensure CostMatrix has at least nv columns for this Objective
   if( CostMatrix[ h ].size() < nv ) {
    CostMatrix[ h ].reserve( nv );
    while( CostMatrix[ h ].size() < nv )
     CostMatrix[ h ].emplace_back();  // default column (0.0, {})
    }

   if( j >= nv ) {
    // x_j is not (yet) in obj, but it may be in v_tmpCP[ h ] already
    auto itv = std::find_if( v_tmpCP[ h ].begin() , v_tmpCP[ h ].end() ,
			     [ & ]( const auto & el )
			     { return( el.first == rpj.first ); } );
    if( itv == v_tmpCP[ h ].end() ) {
     // it was not in v_tmpCP[ h ], it has to be added now
     v_tmpCP[ h ].push_back( coeff_pair( rpj.first , 0 ) );
     CostMatrix[ h ].push_back( col_pair() );
     CostMatrix[ h ].back().first = 0;                  // c_j = 0
     CostMatrix[ h ].back().second.push_back( y_pair ); // add < y_i , a_{ij} >
     j = Inf< Index >();
     }
    else
     j = nv + std::distance( v_tmpCP[ h ].begin() , itv );
    }

   if( j < Inf< Index >() ) {
    // x_j was there already in CostMatrix, although possibly not in obj
    // find the place of < y_i , a_{ij} > in A_j; again, recall that the
    // name of y_i is LagPairs.size() + i
    auto & CMh = CostMatrix[ h ][ j ];
    auto itp = std::lower_bound( CMh.second.begin() , CMh.second.end() ,
                                 mon_pair( LagPairs.size() + i , 0 ) ,
                                 []( const auto & a , const auto & b )
                                 { return( a.first < b.first ); } );
    // add < y_i , a_{ij} > to A_j
    CMh.second.insert( itp , y_pair );
    }
   }  // end( for( each monomial in g_i( x ) ) )
  }  // end( for( each Lagrangian pair < y_i , g_i( x ) > ) )

 // if needed, immediately flush the set of variables to be re-added to obj;
 // if the inner Block had to be locked for this, unlock it
 bool pend = false;
 for( const auto & bucket : v_tmpCP )
  if( ! bucket.empty() ) { pend = true; break; }

 if( pend && flush_v_tmpCP() )
  v_Block.front()->unlock( f_id );

 }  // end( LagBFunction::add_to_CostMatrix )

/*--------------------------------------------------------------------------*/

void LagBFunction::mod_CostMatrix( Index i , Index first )
{
 // in the existing Lagrangian term < y_i , g_i( x ) >, new monomials have
 // been added to g_i( x ) at position first and following: update
 // CostMatrix, which provides the information used to compute the Lagrangian
 // costs. the new monomials in g_i( x ) may contain some Variable x_j that
 // is not in the Objective of the inner Block already, in which case this
 // is added (and CostMatrix grows by one row)

 const auto gi = static_cast< p_LF >( LagPairs[ i ].second );
 const auto & rp = gi->get_v_var();

 #ifndef NDEBUG
  if( first >= rp.size() )
   throw( std::logic_error( "inconsistent first in add_columns()" ) );
 #endif

 for( Index h = first ; h < rp.size() ; ++h ) {
  // for each Variable x_j in g_i( x ) in a monomial with index >= first, add
  // the pair < y_i , a_{ij} > to CMh[ j ] (if it exists, otherwise
  // create it)

  // construct the pair < y_i , a_{ij} > to be added to CMh[ j ]
  const auto y_pair = mon_pair( i , rp[ h ].second );

  // identify the owning Block of the variable
  Index k;
  if( v_Obj.size() == 1 )
   k = 0;
  else {
   Block * bj = rp[ h ].first->get_Block();
   auto it = Block2Idx.find( bj );
   if( it == Block2Idx.end() )
    throw( std::logic_error( "mod_CostMatrix: variable block not found" ) );
   k = it->second;
   }

  // get the Function and active index
  auto * fobj = v_Obj[ k ];
  auto * fn = fobj->get_function();
  Index nv, j;
  if( ! v_ObjIsQuad[ k ] ) {
   auto * lf = static_cast< p_LF >( fn );
   nv = lf->get_num_active_var();
   j = lf->is_active( rp[ h ].first );
   }
  else {
   auto * qf = static_cast< p_QF >( fn );
   nv = qf->get_num_active_var();
   j = qf->is_active( rp[ h ].first );
   }

  if( j >= nv ) {
   // x_j is not (yet) in obj, but it may be in v_tmpCP[ k ] already
   auto itv = std::find_if( v_tmpCP[ k ].begin() , v_tmpCP[ k ].end() ,
			    [ & ]( const auto & el )
			    { return( el.first == rp[ h ].first ); } );
   if( itv == v_tmpCP[ k ].end() ) {
    // it was not in v_tmpCP[k], it has to be added now
    v_tmpCP[ k ].push_back( coeff_pair( rp[ h ].first , 0 ) );
    CostMatrix[ k ].push_back( col_pair() );
    CostMatrix[ k ].back().first = 0;                  // c_j = 0
    CostMatrix[ k ].back().second.push_back( y_pair ); // add < y_i , a_{ij} >
    j = Inf< Index >();
    }
   else
    j = nv + std::distance( v_tmpCP[ k ].begin() , itv );
   }

  if( j < Inf< Index >() ) {
   // x_j was there already in CostMatrix, although possibly not in obj
   // find the place of < y_i , a_{ij} > in A_j
   auto & CMj = CostMatrix[ k ][ j ];
   auto itp = std::lower_bound( CMj.second.begin() , CMj.second.end() ,
                                mon_pair( i , 0 ) ,
                                []( const auto & a , const auto & b )
                                { return( a.first < b.first ); } );
   // add < y_i , a_{ij} > to A_j
   CMj.second.insert( itp , y_pair );
   }
  }  // end( for( each monomial in g_i( x ) ) )
 }  // end( LagBFunction::mod_CostMatrix )

/*--------------------------------------------------------------------------*/

void LagBFunction::init_CC( void )
{
 f_CC = new ComputeConfig;  // create a new empty one
 f_CC->set_diff( true );    // set it in "diff mode"
 // a parameter is in there because the inner Solver of the moment has
 // given its name, but the inner Solver may change before compute()
 f_CC->set_relax( true );
 f_CC_changed = false;

 // all those given, which a new inner Solver may not know all of
 f_allCC = new ComputeConfig;
 f_allCC->set_diff( true );
 f_allCC->set_relax( true );
 f_last_slv = nullptr;
 clear_idx_pars();
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::guts_of_destructor( bool deleteinner )
{
 // clear() all the LagBFunction - - - - - - - - - - - - - - - - - - - - - - -

 clear();

 // remove the Solver registered by the BlockSolverConfig given with
 // set_lazy_inner_BlockSolverConfig(), if any, before those of f_BSC
 set_lazy_inner_BlockSolverConfig( nullptr );

 // cleanup and possibly delete the inner Block - - - - - - - - - - - - - - -

 if( ! v_Block.empty() ) {  // ... if any
  // the inner Block is orphan
  v_Block.front()->set_f_Block( nullptr );

  // use the clear()-ed BlockSolverConfig to delete all the Solver that were
  // registered by it (hence, be sure it is in diff() == true mode)
  if( f_BSC )
   f_BSC->apply( v_Block.front() );

  // now finally the inner Block can be deleted
  if( deleteinner )
   delete v_Block.front();
  }

 v_Block.clear();
 delete f_BSC;
 f_BSC = nullptr;
 delete f_CC;
 f_CC = nullptr;
 delete f_allCC;
 f_allCC = nullptr;
 f_last_slv = nullptr;

 }  // end( LagBFunction::guts_of_destructor )

/*--------------------------------------------------------------------------*/

char LagBFunction::guts_of_add_Modification( p_Mod mod , ChnlName chnl )
{
 const auto tmod = memo_cast< GroupModification * >( mod );
 if( tmod ) {
  // process every Modification inside the GroupModification, returning true
  // if any one of those returned true
  char what = 0;
  for( auto & ttmod : tmod->sub_Modifications() )
   what |= guts_of_add_Modification( ttmod.get() , chnl );
  return( what );
  }
 else
  return( guts_of_guts_of_add_Modification( mod , chnl ) );

 }  // end( guts_of_add_Modification )

/*--------------------------------------------------------------------------*/

char LagBFunction::guts_of_guts_of_add_Modification( p_Mod mod ,
						     ChnlName chnl )
{
 // process Modification - - - - - - - - - - - - - - - - - - - - - - - - - - -
 /* This requires to patiently sift through the possible Modification types
  * to find what this Modification exactly is and appropriately react.
  * However, fro Modification coming directly from the LagBFunction this is
  * immediately deferred to guts_of_this_add_Modification(). */

 if( mod->get_Block() == this )
  return( guts_of_this_add_Modification( mod , chnl ) );

 // all that follows may change the constants of the entries of the global
 // pool, which an entry out of it misses [see gpool_el], but for what only
 // changes the feasible region, at the end, which gives the count back
 const auto cost_epoch = f_cost_epoch++;

 // BlockWeightMod - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 /* A change of the weights of a Block of the inner Block. The weight of the
  * Objective changes the weights of the Objective in the LagBFunction [see
  * v_ObjW], which are computed again: the Lagrangian costs are written
  * again with them [see f_dirty_Lc], and the constants of the
  * linearizations are computed again, the value of a point changing while
  * its gradient, the Lagrangian term that enters with no weight, does not;
  * so are the constants kept in the global pool [see pool_weight_change()],
  * which the Solver of the LagBFunction reads again.
  * The constraints weight changes the coefficients of the Constraint of the
  * inner Block, which is what the Modification says of itself, as any other
  * one below. */

 if( const auto wmod = memo_cast< const BlockWeightMod * >( mod ) ) {
  if( wmod->which() & BlockWeightMod::eObjective ) {
   // the father of each Block is the one among whose nested Block it is, as
   // in set_inner_block(), not its get_f_Block(), which a Solver of the
   // father may have changed meanwhile, e.g., by moving its sub-Block under
   // a Block of its own while it computes
   const auto old_w = v_ObjW;
   if( ! v_BlockBFS.empty() )
    v_ObjW[ 0 ] = v_BlockBFS[ 0 ]->get_objective_weight();
   for( Index h = 0 ; h < v_BlockBFS.size() ; ++h )
    for( auto son : v_BlockBFS[ h ]->get_nested_Blocks() ) {
     const auto it = Block2Idx.find( son );
     if( it != Block2Idx.end() )  // the father comes before in the BFS
      v_ObjW[ it->second ] = v_ObjW[ h ] * son->get_objective_weight();
     }
   f_dirty_Lc = ! LagPairs.empty();

   // the constants of the global pool follow the weights, the entries
   // that cannot being deleted [see pool_weight_change()]
   auto drop = pool_weight_change( old_w ,
				   Block2Idx.count( mod->get_Block() ) > 0 );
   if( ! drop.empty() )
    purge_linearizations( std::move( drop ) , chnl );

   if( f_Observer )
    f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                    this , C05FunctionMod::AlphaChanged ,
                                    Subset() , 1 , NaN , true ) ,
				  chnl );
   }

  if( ! ( wmod->which() & BlockWeightMod::eConstraints ) )
   return( 0 );
  }

 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // C05FunctionModLin: the "linear part" of a Function has been changed
 // C05FunctionModLin can have a special treatment, and therefore need be
 // checked before FunctionMod (because C05FunctionModLin is a FunctionMod)
 // in case they come from:
 //
 // - the (LinearFunction or DQuadFunction inside the) Objective of the inner
 //   Block;
 //
 // There are two types of C05FunctionModLin, according to if the
 // coefficients of the LinearFunction that change are a Range or a Subset.
 // Hence, two almost identical pieces of code follow, one for each of them.
 //
 // IMPORTANT NOTE: Modification coming from obj can be "arbitrarily
 //                 delayed", since (say) they can be stored in a
 // GroupModification and only processed a lot later. In particular, the
 // indices in delta() may NO LONGER CORRESPOND TO THE CURRENT POSITION OF
 // THE ColVariable IN obj, SINCE "ACTIVE" Variable MAY HAVE BEEN ADDED OR
 // DELETED. However, if this happens it is signalled by a Modification to be
 // found *after* the current one. CostMatrix is kept parallel to obj as these
 // Modification happen, which means that the current status of CostMatrix is
 // exactly parallel to the status of obj at the time in which the
 // Modification was issued, which allows directly using range().
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 Index h = 0;
 Block * block;
 if( PushCostToOwner ) {
  block = mod->get_Block();
  auto it = Block2Idx.find( block );
  if( it == Block2Idx.end() )
   throw( std::logic_error( "LagBFunction::add_Modification: mod is from "
			    "unknown Block" ) );
  h = it->second;
  }
 else
  block = v_Block.front();

 auto * CMh_f = v_Obj[ h ]->get_function();

 // C05FunctionModLinRngd- - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 if( const auto tmod = memo_cast< const C05FunctionModLinRngd * >( mod )
     ) {
  if( const auto lf = dynamic_cast< p_LF >( tmod->function() ) ) {
   // only deal with C05FunctionModLinRngd coming from LinearFunction ...
   if( lf == CMh_f ) {  // ... inside the Objective of the inner Block - - - -

    shift_interval dv;
    update_CostMatrix_ModLinRngd( h , lf->get_v_var() , tmod->vars() ,
				  tmod->range() , dv );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), but by an amount within the interval of the change
    // of the costs over the box of the Variable, and the constant terms
    // \alpha = c x^* of the linearizations ( g , \alpha ) have to be
    // computed again since c has changed (while g remains unchanged)
    issue_alpha_changed( dv , chnl );
    return( 0 );  // all done

    }  // end( coming from obj )
   }  // end( coming from a LinearFunction )

  if( const auto qf = dynamic_cast< p_QF >( tmod->function() ) )
   // only deal with C05FunctionModLinRngd coming from DQuadFunction ...
   if( qf == CMh_f ) {  // ... inside the Objective of the inner Block- - - -
    v_coeff_pair rc;
    triple_to_pair( qf->get_v_var() , rc );
    shift_interval dv;
    update_CostMatrix_ModLinRngd( h , rc , tmod->vars() , tmod->range() ,
				  dv );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), but by an amount within the interval of the change
    // of the costs over the box of the Variable, and the constant terms
    // \alpha = c x^* of the linearizations ( g , \alpha ) have to be
    // computed again since c has changed (while g remains unchanged)
    issue_alpha_changed( dv , chnl );
    return( 0 );  // all done

    }  // end( coming from qobj )

  // note: since we do know this is a C05FunctionModLinRngd we should now
  //       avoid checking for all clearly incompatible types like
  //       C05FunctionModLinSbst, but this would mess up too much with the
  //       code flow, so the hell with it
  }  // end( C05FunctionModLinRngd )

 // C05FunctionModLinSbst- - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // same comments and IMPORTANT NOTESs as for C05FunctionModLinRngd, except
 // of course there is a Subset rather than a Range
 if( const auto tmod = memo_cast< const C05FunctionModLinSbst * >( mod )
     ) {
  if( const auto lf = dynamic_cast< p_LF >( tmod->function() ) ) {
   // only deal with C05FunctionModLinSbst coming from LinearFunction ...
   if( lf == CMh_f ) {  // ... inside the Objective of the inner Block - - - -
    shift_interval dv;
    update_CostMatrix_ModLinSbst( h , lf->get_v_var() , tmod->vars() ,
				  tmod->subset() , dv );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), but by an amount within the interval of the change
    // of the costs over the box of the Variable, and the constant terms
    // \alpha = c x^* of the linearizations ( g , \alpha ) have to be
    // computed again since c has changed (while g remains unchanged)
    issue_alpha_changed( dv , chnl );
    return( 0 );  // all done

    }  // end( coming from obj )
   }  // end( coming from a LinearFunction )

  if( const auto qf = dynamic_cast< p_QF >( tmod->function() ) )
   // only deal with C05FunctionModLinSbst coming from DQuadFunction ...
   if( qf == CMh_f ) {  // ... inside the Objective of the inner Block- - - -
    v_coeff_pair rc;
    triple_to_pair( qf->get_v_var() , rc );
    shift_interval dv;
    update_CostMatrix_ModLinSbst( h , rc , tmod->vars() , tmod->subset() ,
				  dv );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), but by an amount within the interval of the change
    // of the costs over the box of the Variable, and the constant terms
    // \alpha = c x^* of the linearizations ( g , \alpha ) have to be
    // computed again since c has changed (while g remains unchanged)
    issue_alpha_changed( dv , chnl );
    return( 0 );  // all done

    }  // end( coming from qobj )

  }  // end( C05FunctionModLinSbst )

 // C05FunctionModRngd - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // the interesting case for a C05FunctionModRngd is when it signals the
 // changes the *quadratic* coefficients (and, possibly the linear ones as
 // well) in the DQuadFunction inside the Objective of the inner Block
 if( const auto tmod = memo_cast< const C05FunctionModRngd * >( mod ) )
  if( const auto qf = dynamic_cast< p_QF >( tmod->function() ) )
   if( qf == CMh_f ) {
    v_coeff_pair rc;
    triple_to_pair( qf->get_v_var() , rc );
    shift_interval dv;
    auto drop = update_CostMatrix_ModLinRngd( h , rc , tmod->vars() ,
					      tmod->range() , dv ,
					      quad_deltas( mod ) );

    // the linearizations whose constant cannot follow the change of the
    // quadratic coefficients are deleted [see intPoolQuadMem]
    if( ! drop.empty() )
     purge_linearizations( std::move( drop ) , chnl );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), by an amount within dv, which is infinite if the
    // quadratic coefficients change, and the constant terms \alpha = c x^*
    // of the linearizations ( g , \alpha ) have to be computed again since
    // c has changed (while g remains unchanged)
    issue_alpha_changed( dv , chnl );
    return( 0 );  // all done
    }

 // C05FunctionModSbst - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // the interesting case for a C05FunctionModSbst is when it signals the
 // changes the *quadratic* coefficients (and, possibly the linear ones as
 // well) in the DQuadFunction inside the Objective of the inner Block
 if( const auto tmod = memo_cast< const C05FunctionModSbst * >( mod ) )
  if( const auto qf = dynamic_cast< p_QF >( tmod->function() ) )
   if( qf == CMh_f ) {
    v_coeff_pair rc;
    triple_to_pair( qf->get_v_var() , rc );
    shift_interval dv;
    auto drop = update_CostMatrix_ModLinSbst( h , rc , tmod->vars() ,
					      tmod->subset() , dv ,
					      quad_deltas( mod ) );

    // the linearizations whose constant cannot follow the change of the
    // quadratic coefficients are deleted [see intPoolQuadMem]
    if( ! drop.empty() )
     purge_linearizations( std::move( drop ) , chnl );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), by an amount within dv, which is infinite if the
    // quadratic coefficients change, and the constant terms \alpha = c x^*
    // of the linearizations ( g , \alpha ) have to be computed again since
    // c has changed (while g remains unchanged)
    issue_alpha_changed( dv , chnl );
    return( 0 );  // all done
    }

 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // FunctionMod: a Function has been changed
 // changes in a Function can come from three different components:
 //
 // - the (LinearFunction or DQuadFunction inside the) Objective of the inner
 //   Block, or any of its sub-Block (recursively); if it is obj, the only
 //   remaining FunctionMod is the C05FunctionMod with type() ==
 //   NothingChanged corresponding to the change of the constant term
 //
 // - the LinearFunction that defines a Lagrangian term < y_i , g_i( x ) >;
 //   also in this case, the only remaining FunctionMod is the C05FunctionMod
 //   with type() == NothingChanged corresponding to the change of the
 //   constant term - but this case is considered elsewhere
 //
 // - any Constraint in the inner Block, or any of its sub-Block (recursively)
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 if( const auto tmod = memo_cast< const FunctionMod * >( mod ) ) {
  auto f = tmod->function();  // the Function it comes from

  if( f == CMh_f ) {  // if it is obj- - - - - - - - - - - - - - - - - - - - -
   // the only remaining FunctionMod is the C05FunctionMod with type() ==
   // NothingChanged corresponding to the change of the constant term from
   // c_0 to c'_0; hence the whole Lagrangian function is shifted by the
   // same amount times the weight of obj in it, i.e., issue a
   // LagBFunctionMod with type() == NothingChanged, what() == 1 and
   // shift() == obj_w( h ) * ( c'_0 - c_0 ); the constants of the global
   // pool are shifted with it
   const auto sh = obj_w( h ) * tmod->shift();
   eager_pool_shift( sh );

   if( f_Observer )
    f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                    this , C05FunctionMod::NothingChanged ,
                                    Subset() , 1 , sh , true ) ,
				  chnl );
   return( 0 );  // all done

   }  // end( if( from obj ) )

  if( memo_cast< Objective * >( f->get_Observer() ) ) {
   //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
   // if it is not obj, it may still be the Function inside the Objective of a
   // further sub-Block of the inner Block
   // note that this cannot possibly happen if PushCostToOwner == true since
   // the case in which the Modification comes from the Objective has already
   // been completely dealt with previously
   assert( ! PushCostToOwner );

   // a finite shift() == a predictable change == the whole Objective has
   // changed by shift(), and the LagBFunction by it times the weight of the
   // Objective in the LagBFunction, unless the walk up from its Block does
   // not meet the inner Block (a sub-Block moved under another father), in
   // which case that weight is not known and the change is unpredictable
   double sh = NaN;
   if( ( ! std::isnan( tmod->shift() ) ) &&
       ( tmod->shift() < INF ) && ( tmod->shift() > -INF ) ) {
    double w = inner_weight();
    auto b = memo_cast< Objective * >( f->get_Observer() )->get_Block();
    for( ; b && ( b != v_Block.front() ) ; b = b->get_f_Block() )
     w *= b->get_objective_weight();
    if( b )
     sh = w * tmod->shift();
    }

   if( ! std::isnan( sh ) ) {
    // like in the case of obj, issue a LagBFunctionMod with type() ==
    // NothingChanged, what() == 1 and that shift, and shift the constants
    // of the global pool by it
    eager_pool_shift( sh );

    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                     this , C05FunctionMod::NothingChanged ,
                                     Subset() , 1 , sh , true ) ,
				   chnl );
    }
   else {  // an unpredictable change in an Objective
    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), and the constant terms \alpha = c x^* of the
    // linearizations ( g , \alpha ) have to be computed again since
    // c has changed (while g remains unchanged)
    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                     this , C05FunctionMod::AlphaChanged ,
                                     Subset() , 1 , NaN , true ) ,
				   chnl );
    }

   return( 0 );  // in either case, all is done

   }  // end( if( from the Objective of a further sub-Block ) )

  // what remains is the Function of some Constraint, which is dealt with
  // below as any other Modification that does not come from an Objective
  // [see Modification::changes()], since the abstract representation of
  // the Constraint of the inner Block may well not be there

  }  // end( FunctionMod )

 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // FunctionModVars: some Variable have been added/removed from a Function
 // C05FunctionModVars can have a special treatment, and therefore need be
 // checked before FunctionModVars (because C05FunctionModVars is a
 // FunctionModVars) in case they come from  the (LinearFunction or
 // DQuadFunction inside the) Objective of the inner Block
 //
 // There are three types of C05FunctionModVars, according to if the
 // Variable are added or deleted, and in the latter case if what is
 // deleted is a Range or a Subset. Hence, three similar pieces of code
 // follow, two almost being identical.
 //
 // IMPORTANT NOTE: see IMPORTANT NOTE for the C05FunctionModLin, which
 //                 apply verbatim here as well
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 // C05FunctionModVarsAddd - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // this is: [Col]Variable are being added
 if( const auto tmod = memo_cast< const C05FunctionModVarsAddd * >( mod )
     ) {
  if( const auto lf = dynamic_cast< const p_LF >( tmod->function() ) ) {
   // only deal with C05FunctionModVarsAddd coming from LinearFunction ...
   if( lf == CMh_f ) {  // ... inside the Objective of the inner Block - - - -
    // update CostMatrix accordingly
    update_CostMatrix_ModVarsAddd( h , tmod->vars() , tmod->first() );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), and the constant terms \alpha = c x^* of the
    // linearizations ( g , \alpha ) have to be computed again since
    // c has changed (while g remains unchanged)
    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
			                 this , C05FunctionMod::AlphaChanged ,
					 Subset() , 1 , NaN , true ) ,
				   chnl );
    return( 0 );  // all done

    }  // end( coming from obj )
   }  // end( coming from a LinearFunction )

  if( const auto qf = dynamic_cast< const p_QF >( tmod->function() ) )
   // only deal with C05FunctionModVarsAddd coming from DQuadFunction ...
   if( qf == CMh_f ) {  // ... inside the Objective of the inner Block- - - -
    // update CostMatrix accordingly
    update_CostMatrix_ModVarsAddd( h , tmod->vars() , tmod->first() );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), and the constant terms \alpha = c x^* of the
    // linearizations ( g , \alpha ) have to be computed again since
    // c has changed (while g remains unchanged)
    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                      this , C05FunctionMod::AlphaChanged ,
				      Subset() , 1 , NaN , true ) ,
				   chnl );
    return( 0 );  // all done

     }  // end( coming from qobj )

  // note: since we do know this is a C05FunctionModVarsAddd we should now
  //       avoid checking for all clearly incompatible types like
  //       C05FunctionModVarsRngd and C05FunctionModVarsSbst, but this would
  //       mess up too much with the code flow, so the hell with it
  }  // end( C05FunctionModVarsAddd )

 // C05FunctionModVarsRngd - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // this is: a Range of [Col]Variable are being removed
 if( const auto tmod = memo_cast< const C05FunctionModVarsRngd * >( mod )
     ) {
  if( const auto lf = dynamic_cast< p_LF >( tmod->function() ) ) {
   // only deal with C05FunctionModVarsRngd coming from LinearFunction ...
   if( lf == CMh_f ) {  // ... inside the Objective of the inner Block - - - -
    // remove the range of rows from CostMatrix accordingly
    update_CostMatrix_ModVarsRngd( h , tmod->vars() , tmod->range() );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), and the constant terms \alpha = c x^* of the
    // linearizations ( g , \alpha ) have to be computed again since c has
    // changed (while g remains unchanged)
    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                     this , C05FunctionMod::AlphaChanged ,
                                     Subset() , 1 , NaN , true ) ,
				   chnl );
    return( 0 );  // all done

    }  // end( coming from obj )
   }  // end( coming from a LinearFunction )

  if( const auto qf = dynamic_cast< p_QF >( tmod->function() ) )
   // only deal with C05FunctionModVarsRngd coming from DQuadFunction ...
   if( qf == CMh_f ) {  // ... inside the Objective of the inner Block- - - -
    // remove the range of rows from CostMatrix accordingly
    bool known;
    const auto qd = quad_removal( mod , known );
    auto drop = update_CostMatrix_ModVarsRngd( h , tmod->vars() ,
					      tmod->range() , qd , known );

    // the linearizations whose constant cannot follow the removal of the
    // quadratic terms are deleted [see intPoolQuadMem]
    if( ! drop.empty() )
     purge_linearizations( std::move( drop ) , chnl );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), and the constant terms \alpha = c x^* of the
    // linearizations ( g , \alpha ) have to be computed again since c has
    // changed (while g remains unchanged)
    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                      this , C05FunctionMod::AlphaChanged ,
                                      Subset() , 1 , NaN , true ) ,
				   chnl );
    return( 0 );  // all done

    }  // end( coming from qobj )

  // note: we should now avoid checking for C05FunctionModVarsSbst, but
  // the hell with it
  }  // end( C05FunctionModVarsRngd )

 // C05FunctionModVarsSbst - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // this is: a Subset of [Col]Variable are being removed
 if( const auto tmod = memo_cast< const C05FunctionModVarsSbst * >( mod )
     ) {
  if( const auto lf = dynamic_cast< p_LF >( tmod->function() ) ) {
   // only deal with C05FunctionModVarsSbst coming from LinearFunction ...
   if( lf == CMh_f ) {  // ... inside the Objective of the inner Block - - - -
    // remove the range of subset from CostMatrix accordingly
    update_CostMatrix_ModVarsSbst( h , tmod->vars() , tmod->subset() );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), and the constant terms \alpha = c x^* of the
    // linearizations ( g , \alpha ) have to be computed again since
    // c has changed (while g remains unchanged)
    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                     this , C05FunctionMod::AlphaChanged ,
                                     Subset() , 1 , NaN , true ) ,
				   chnl );
    return( 0 );  // all done

    }  // end( coming from obj )
   }  // end( coming from a LinearFunction )

  if( const auto qf = dynamic_cast< p_QF >( tmod->function() ) )
   // only deal with C05FunctionModVarsSbst coming from DQuadFunction ...
   if( qf == CMh_f ) {  // ... inside the Objective of the inner Block- - - -
    // remove the range of subset from CostMatrix accordingly
    bool known;
    const auto qd = quad_removal( mod , known );
    auto drop = update_CostMatrix_ModVarsSbst( h , tmod->vars() ,
					      tmod->subset() , qd , known );

    // the linearizations whose constant cannot follow the removal of the
    // quadratic terms are deleted [see intPoolQuadMem]
    if( ! drop.empty() )
     purge_linearizations( std::move( drop ) , chnl );

    // issue a LagBFunctionMod modification of the type AlphaChanged and
    // with what() == 1: the Lagrangian function unpredictably changes
    // (f_shift == NaN), and the constant terms \alpha = c x^* of the
    // linearizations ( g , \alpha ) have to be computed again since
    // c has changed (while g remains unchanged)
    if( f_Observer )
     f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                      this , C05FunctionMod::AlphaChanged ,
                                      Subset() , 1 , NaN , true ) ,
				   chnl );
    return( 0 );  // all done

    }  // end( coming from qobj )

  }  // end( C05FunctionModVarsSbst )

 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // FunctionModVars: some Variable have been added/removed from a Function
 //
 // The Function can *not* be the (LinearFunction or DQuadFunction inside
 // the) Objective of the inner Block since these have been dealt with
 // already. What remains is the Objective of some sub-Block of the inner
 // Block, or a Constraint in the inner Block (or any of its sub-Block,
 // recursively)
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 if( const auto tmod = memo_cast< const FunctionModVars * >( mod ) ) {
  auto f = tmod->function();  // the Function it comes from

  if( memo_cast< Objective * >( f->get_Observer() ) ) {
   //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
   // the Function inside the Objective of a sub-Block of the inner Block
   // note that this cannot possibly happen if PushCostToOwner == true since
   // the case in which the Modification comes from the Objective has already
   // been completely dealt with previously
   assert( ! PushCostToOwner );

   // issue a LagBFunctionMod modification of the type AlphaChanged and
   // with what() == 1: the Lagrangian function unpredictably changes
   // (f_shift == NaN), and the constant terms \alpha =  c x^* of the
   // linearizations ( g , \alpha ) have to be computed again since
   // c has changed (while g remains unchanged)
   if( f_Observer )
    f_Observer->add_Modification( std::make_shared< LagBFunctionMod >(
                                    this , C05FunctionMod::AlphaChanged ,
                                    Subset() , 1 , NaN , true ) ,
				  chnl );
   return( 0 );  // all done

   }  // end( if( from the Objective of a further sub-Block ) )

  // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
  // what remains is the Function of some Constraint, dealt with below as
  // for FunctionMod

  }  // end( FunctionModVars )

 // any other Modification - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // What any Modification that does not come from an Objective does to the
 // inner Block is what it says of itself [see Modification::changes()]:
 // this holds for the physical ones and for the abstract ones of the
 // Variable and of the Constraint alike, the latter possibly not being
 // there at all since the inner Block may have no abstract representation
 // of its Constraint. One that changes the feasible region changes the
 // Lipschitz constant, which has then to be computed again. One that may
 // shrink the region may take away the feasibility of the Solution in the
 // global pool, which have then to be checked; the returned value says what
 // has changed with the encoding of LagBFunctionMod::what(), a physical
 // one, one that says all the abstract kinds (as a BlockMod) and one that
 // says nothing more being reported as an arbitrary one (64). An abstract
 // Modification that changes the Objective in a way not dealt with above is
 // reported as unknown (128), the pool being checked anyway; the Objective
 // changed by a physical one is seen through the abstract Objective, which
 // the inner Block keeps in step and whose Modification are dealt with
 // above. One that may only grow the region cannot take away the
 // feasibility of the pool, but it changes the value of the function all
 // the same (which does not increase if the inner Block is a minimization
 // one), and so a LagBFunctionMod with the shift() that
 // FunctionMod::shift_of() gives is issued right away, as it is for one
 // that removes linearizations, lest the Solver of the LagBFunction keep
 // the value it had found; any other has nothing to do.

 const bool shrink = mod->may_shrink_region();
 const bool grow = mod->may_grow_region();
 if( shrink || grow )
  f_Lc = -1;

 const char other =
   mod->is_abstract() && mod->changes_objective() ? char( 128 ) : 0;
 if( ! other )
  f_cost_epoch = cost_epoch;
 if( ! ( shrink || grow ) )
  return( other );

 char what = 0;
 const auto abst = Modification::eModAbst;
 if( mod->is_physical() || ( ( mod->changes() & abst ) == abst ) )
  what = 64;
 else {
  if( mod->changes_structure() )
   what |= 32;
  else {
   if( mod->changes_variables() )
    what |= 8;
   if( mod->changes_constraints() )
    what |= mod->changes_only_sides() ? 2 : 4;
   }
  if( ! what )
   what = 64;
  }

 if( shrink )
  return( what );

 if( f_Observer && f_Observer->issue_mod( eModBlck ) )
  f_Observer->add_Modification(
    std::make_shared< LagBFunctionMod >( this ,
					 C05FunctionMod::NothingChanged ,
					 Subset() , what ,
					 FunctionMod::shift_of( *mod ,
								IsConvex ) ,
					 true ) ,
    chnl );
 return( other );

 }  // end( LagBFunction::guts_of_guts_of_add_Modification )

/*--------------------------------------------------------------------------*/

char LagBFunction::guts_of_this_add_Modification( p_Mod mod , ChnlName chnl )
{
 // process a Modification coming directly from the LagBFunction - - - - - - -
 /* This requires to patiently sift through the possible Modification types
  * to find what this Modification exactly is and appropriately react, but
  * the list is shorter since the Modification can only come from the
  * the LinearFunction that defines one of the Lagrangian terms
  *  < y_i , g_i( x ) = A_i x + b_i >
  * where g_i is a LinearFunction, which is checked immediately. */

 p_LF lf = nullptr;
 if( auto fmod = memo_cast< const FunctionMod * >( mod ) )
  lf = dynamic_cast< p_LF >( fmod->function() );
 else
  if( auto fmodv = memo_cast< const FunctionModVars * >( mod ) )
   lf = dynamic_cast< p_LF >( fmodv->function() );
  else
   throw( std::logic_error( "LagBFunction::add_Modification: unexpected "
			    "non-FunctionMod[Vars] from this" ) );
 if( ! lf )
  throw( std::logic_error( "LagBFunction::add_Modification: mod from "
			   "Lagrangian term which is not LinearFunction" ) );

 // keep information about the current Block to which the "current
 // ColVariable being looked at" belongs to: while it may change (if
 // PushCostToOwner == true), it's likely pretty stable so that we can
 // avoid repeated searches. initialization is to the Block being the
 // inner Block of the LagBFunction, which is always right when
 // PushCostToOwner == false
 Block * block = v_Block.front();            // current block
 Index b = 0;                                // its index
 auto * CMb = & CostMatrix[ b ];             // its CostMatrix[]
 auto * CMb_f = v_Obj[ b ]->get_function();  // its Objective and ...
 Index nv = CMb_f->get_num_active_var();     // its number of variables

 // small local lambda to keep the stuff above updated when a new variable
 // x is looked at; only needs be called if PushCostToOwner == true
 auto updatestuff =
  [ & block , & b , & CMb , & CMb_f , & nv , this ] ( Variable * x )
  -> void {
  if( auto cb = x->get_Block() ; cb != block ) {
   // find the sub-Block to which x belongs
   auto it = Block2Idx.find( cb );
   if( ( it == Block2Idx.end() ) || ( it->second >= v_Obj.size() ) )
    throw( std::logic_error( "Variable not found in any objective" ) );
   b = it->second;
   block = cb;
   CMb = & CostMatrix[ b ];
   CMb_f = v_Obj[ b ]->get_function();
   nv = CMb_f->get_num_active_var();
   }
  };

 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // IMPORTANT NOTE: unlike the general case, Modification coming from
 //                 Lagrangian terms "immediately reach" the LagBFunction,
 // since they do not pass from any other Block before and therefore they
 // cannot ever be packed in a GroupModification and delayed (before getting
 // here, this can happen for Block further up the tree and for Solver)
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // C05FunctionModLin: the "linear part" of a Function has been changed
 // C05FunctionModLin can have a special treatment, and therefore need be
 // checked before FunctionMod (because C05FunctionModLin is a FunctionMod)
 //
 // There are two types of C05FunctionModLin, according to if the
 // coefficients of the LinearFunction that change are a Range or a Subset.
 // Hence, two almost identical pieces of code follow, one for each of them.
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 // C05FunctionModLinRngd- - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 if( const auto tmod = memo_cast< const C05FunctionModLinRngd * >( mod )
     ) {
  // the corresponding entry of all the linearizations changes

  // search for the Lagrangian term which has changed
  auto it = std::find_if( LagPairs.begin() , LagPairs.end() ,
			  [ lf ]( auto & p ) { return( p.second == lf ); }
			  );
  #ifndef NDEBUG
   if( it == LagPairs.end() )
    throw( std::logic_error( "LagBFunction::add_Modification: Lagrangian "
			     "term not found" ) );
  #endif

  Index i = std::distance( LagPairs.begin() , it );
  const auto & rc = lf->get_v_var();
  auto dit = tmod->delta().begin();

  // for all the coefficients a_{ij} in A_j that have changed
  for( Index h = tmod->range().first ; h < tmod->range().second ; ++h ) {
   if( PushCostToOwner )
    updatestuff( rc[ h ].first );

   auto j = CMb_f->is_active( rc[ h ].first ); // find x_j

   // find the place of < y_i , a_{ij} > in A_j (has to be there)
   auto ajit = std::lower_bound( ( *CMb )[ j ].second.begin() ,
				 ( *CMb )[ j ].second.end() ,
				 mon_pair( i , 0 ) ,
				 []( const auto & a , const auto & b ) {
				  return( a.first < b.first ); } );
   #ifndef NDEBUG
    if( ajit == ( *CMb )[ j ].second.end() )
     throw( std::logic_error( "LagBFunction::add_Modification: "
			      "inconsistent CostMatrix" ) );
   #endif

   ajit->second += *( dit++ );  // update a_{ij}

   }  // end( for( all the changed a_{ij} ) )

  f_dirty_Lc = true;  // Lagrangian costs will have to be recomputed
  f_Lc = -1;          // the Lipschitz constant must be computed

  // issue a C05FunctionModRngd saying that the entry i of all
  // the linearizations in the global pool has changed (the value of
  // the function has changed unpredictably, i.e., shift() == NaN)
  if( f_Observer )
   f_Observer->add_Modification( std::make_shared< C05FunctionModRngd >(
			       this , C05FunctionMod::AllEntriesChanged ,
			       Vec_p_Var( { it->first } ) ,
			       Range( i , i + 1 ) , Subset() , NaN , true ) ,
				 chnl );

  return( 0 );  // all done

  // note: since we do know this is a C05FunctionModLinRngd we should now
  //       avoid checking for all clearly incompatible types like
  //       C05FunctionModLinSbst, but this would mess up too much with the
  //       code flow, so the hell with it
  }  // end( C05FunctionModLinRngd )

 // C05FunctionModLinSbst- - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // same comments and IMPORTANT NOTESs as for C05FunctionModLinRngd, except
 // of course there is a Subset rather than a Range
 if( const auto tmod = memo_cast< const C05FunctionModLinSbst * >( mod )
     ) {
  // the corresponding entry of all the linearizations changes

  // search for the Lagrangian term which has changed
  auto it = std::find_if( LagPairs.begin() , LagPairs.end() ,
			  [ lf ]( auto & p ) { return( p.second == lf ); } );
  #ifndef NDEBUG
   if( it == LagPairs.end() )
    throw( std::logic_error( "LagBFunction::add_Modification: Lagrangian "
			     "term not found" ) );
  #endif

  Index i = std::distance( LagPairs.begin() , it );
  const auto & rc = lf->get_v_var();
  auto dit = tmod->delta().begin();

  // for all the coefficients a_{ij} in A_j that have changed
  for( auto h : tmod->subset() ) {
   if( PushCostToOwner )
    updatestuff( rc[ h ].first );

   auto j = CMb_f->is_active( rc[ h ].first ); // find x_j

   // find the place of < y_i , a_{ij} > in A_j (has to be there)
   auto ajit = std::lower_bound( ( *CMb )[ j ].second.begin() ,
				 ( *CMb )[ j ].second.end() ,
				 mon_pair( i , 0 ) ,
				 []( const auto & a , const auto & b ) {
				  return( a.first < b.first ); } );
   #ifndef NDEBUG
    if( ajit == ( *CMb )[ j ].second.end() )
     throw( std::logic_error( "LagBFunction::add_Modification: "
			      "inconsistent CostMatrix" ) );
   #endif

   ajit->second += *( dit++ );  // update a_{ij}

   }  // end( for( all the changed a_{ij} ) )

  f_dirty_Lc = true;  // Lagrangian costs will have to be recomputed
  f_Lc = -1;          // the Lipschitz constant must be computed

  // issue a C05FunctionModRngd (yes, it is Rngd, even if the originating
  // C05FunctionModLin was a Sbst one) saying that the entry i of all
  // the linearizations in the global pool has changed (the value of
  // the function has changed unpredictably, i.e., shift() == NaN)
  if( f_Observer )
   f_Observer->add_Modification( std::make_shared< C05FunctionModRngd >(
				this , C05FunctionMod::AllEntriesChanged ,
				Vec_p_Var( { it->first } ) ,
				Range( i , i + 1 ) , Subset() , NaN , true ) ,
				 chnl );
  return( 0 );  // all done

  }  // end( C05FunctionModLinSbst )

 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // generic FunctionMod: the only remaining FunctionMod is the C05FunctionMod
 // with type() == NothingChanged corresponding to the change of the constant
 // term. that is, the constant term b_i of the LinearFunction g_i( x ) =
 // A_i x + b_i has changed to b'_i. hence, the i-th entry of all
 // linearizations changes by shift() == b'_i - b_i, which is the perfect
 // case for a C05FunctionModLinRngd with range() == ( i , i + 1 ) and
 // delta() == { shift() }

 if( const auto tmod = memo_cast< const FunctionMod * >( mod ) ) {
  // since b_i has changed, b may no longer be all-0 if it previously was,
  // and the linear term has to be recomputed (or b == 0 checked first)
  f_yb = f_yb == -INF ? INF : NaN;
  f_Lc = -1;  // the Lipschitz constant must be computed
  // in fact there could be better ways to react to this if one were to
  // keep more disaggregated information about the Lipschitz constant, but
  // this does not look to be a common occurrence so we don't bother yet

  if( f_Observer ) {
   // search for the Lagrangian term which has changed
   auto it = std::find_if( LagPairs.begin() , LagPairs.end() ,
			   [ lf ]( auto & p ) { return( p.second == lf );
			   } );
   #ifndef NDEBUG
    if( it == LagPairs.end() )
     throw( std::logic_error( "LagBFunction::add_Modification: Lagrangian "
			      "term not found" ) );
   #endif

   Index i = std::distance( LagPairs.begin() , it );
   f_Observer->add_Modification( std::make_shared< C05FunctionModLinRngd >(
			    this , Vec_FunctionValue( { tmod->shift() } ) ,
			    Vec_p_Var( { it->first } ) ,
			    Range( i , i + 1 ) , NaN , true ) ,
				 chnl );
   }

  return( 0 );

  }  // end( FunctionMod )

 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // FunctionModVars: some Variable have been added/removed from a Function
 // C05FunctionModVars can have a special treatment, and therefore need be
 // checked before FunctionModVars (because C05FunctionModVars is a
 // FunctionModVars)
 //
 // There are three types of C05FunctionModVars, according to if the
 // Variable are added or deleted, and in the latter case if what is
 // deleted is a Range or a Subset. Hence, three similar pieces of code
 // follow, two almost being identical.
 //
 // IMPORTANT NOTE: see IMPORTANT NOTE for the C05FunctionModLin, which
 //                 apply verbatim here as well
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 // C05FunctionModVarsAddd - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // this is: [Col]Variable are being added
 if( const auto tmod = memo_cast< const C05FunctionModVarsAddd * >( mod )
     ) {
  // add the corresponding terms to CostMatrix

  // search for the Lagrangian term which has changed
  auto it = std::find_if( LagPairs.begin() , LagPairs.end() ,
			  [ lf ]( auto & p ) { return( p.second == lf ); } );
  #ifndef NDEBUG
   if( it == LagPairs.end() )
    throw( std::logic_error( "LagBFunction::add_Modification: Lagrangian "
			     "term not found" ) );
  #endif

  Index i = std::distance( LagPairs.begin() , it );
  mod_CostMatrix( i , tmod->first() );

  // issue a C05FunctionModRngd saying that the entry i of all
  // the linearizations in the global pool has changed (the value of
  // the function has changed unpredictably, i.e., shift() == NaN)
  if( f_Observer )
   f_Observer->add_Modification( std::make_shared< C05FunctionModRngd >(
			      this , C05FunctionMod::AllEntriesChanged ,
			      Vec_p_Var( { it->first } ) ,
			      Range( i , i + 1 ) , Subset() , NaN , true ) ,
				 chnl );

  f_Lc = -1;    // the Lipschitz constant must be computed
  return( 0 );  // all done

  // note: since we do know this is a C05FunctionModVarsAddd we should now
  //       avoid checking for all clearly incompatible types like
  //       C05FunctionModVarsRngd and C05FunctionModVarsSbst, but this would
  //       mess up too much with the code flow, so the hell with it
  }  // end( C05FunctionModVarsAddd )

 // C05FunctionModVarsRngd - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // this is: a Range of [Col]Variable are being removed
 if( const auto tmod = memo_cast< const C05FunctionModVarsRngd * >( mod )
     ) {
  // remove the corresponding terms from CostMatrix

  // search for the Lagrangian term which has changed
  auto it = std::find_if( LagPairs.begin() , LagPairs.end() ,
			  [ lf ]( auto & p ) { return( p.second == lf ); } );
  #ifndef NDEBUG
   if( it == LagPairs.end() )
    throw( std::logic_error( "Lagrangian term not found" ) );
  #endif

  Index i = std::distance( LagPairs.begin() , it );

  // for all the Variable that have been eliminated
  for( auto xj : tmod->vars() ) {
   if( PushCostToOwner )
    updatestuff( xj );

   auto j = CMb_f->is_active( xj );
   if( j >= nv ) {
    // the deleted variable is not in obj yet, but it may be in v_tmpCP
    // waiting to be added to obj
    Index h;
    if( v_Obj.size() == 1 )
     h = 0;
    else {
     auto itb = Block2Idx.find( xj->get_Block() );
     if( ( itb == Block2Idx.end() ) || ( itb->second >= v_Obj.size() ) )
      throw( std::logic_error( "LagBFunction::add_Modification: deleted "
			       "variable not found in Block2Idx" ) );
     h = itb->second;
     }

    auto tCPit = std::find_if( v_tmpCP[ h ].begin() , v_tmpCP[ h ].end() ,
			       [ & xj ]( const auto & p ) {
				return( p.first == xj ); } );
    if( tCPit == v_tmpCP[ h ].end() )
     throw( std::logic_error( "LagBFunction::add_Modification: deleted "
			      "variable not found" ) );
    j = nv + std::distance( v_tmpCP[ h ].begin() , tCPit );
    }

   auto ajit = std::lower_bound( ( *CMb )[ j ].second.begin() ,
				 ( *CMb )[ j ].second.end() ,
				 mon_pair( i , 0 ) ,
				 []( const auto & a , const auto & b ) {
				  return( a.first < b.first ); } );
   #ifndef NDEBUG
    if( ajit == ( *CMb )[ j ].second.end() )
     throw( std::logic_error( "LagBFunction::add_Modification: a_{ij} "
			      "term not found in CostMatrix" ) );
   #endif

   // remove < y_i , a_{ij} > from A_j
   ( *CMb )[ j ].second.erase( ajit );

   // if this leaves the term empty and the term actually was of some
   // variable that still had to be added to obj, just don't do that:
   // rather, erase the row of CostMatrix and the corresponding one in
   // v_tmpCP
   if( ( *CMb )[ j ].second.empty() && ( j >= nv ) ) {
    CMb->erase( CMb->begin() + j );
    v_tmpCP[ b ].erase( v_tmpCP[ b ].begin() + ( j - nv ) );
    }
   }

  // issue a C05FunctionModRngd saying that the entry i of all
  // the linearizations in the global pool has changed (the value of
  // the function has changed unpredictably, i.e., shift() == NaN)
  if( f_Observer )
   f_Observer->add_Modification( std::make_shared< C05FunctionModRngd >(
			     this , C05FunctionMod::AllEntriesChanged ,
			     Vec_p_Var( { it->first } ) ,
			     Range( i , i + 1 ) , Subset() , NaN , true ) ,
				 chnl );

  f_Lc = -1;    // the Lipschitz constant must be computed
  return( 0 );  // all done

  // note: we should now avoid checking for C05FunctionModVarsSbst, but
  // the hell with it
  }  // end( C05FunctionModVarsRngd )

 // C05FunctionModVarsSbst - - - - - - - - - - - - - - - - - - - - - - - - - -
 //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // this is: a Subset of [Col]Variable are being removed
 if( const auto tmod = memo_cast< const C05FunctionModVarsSbst * >( mod )
     ) {
  // remove the corresponding terms from CostMatrix

  // search for the Lagrangian term which has changed
  auto it = std::find_if( LagPairs.begin() , LagPairs.end() ,
			  [ lf ]( auto & p ) { return( p.second == lf ); } );
  #ifndef NDEBUG
   if( it == LagPairs.end() )
    throw( std::logic_error( "Lagrangian term not found" ) );
  #endif

  Index i = std::distance( LagPairs.begin() , it );

  // for all the Variable that have been eliminated
  for( auto xj : tmod->vars() ) {
   if( PushCostToOwner )
     updatestuff( xj );

   auto j = CMb_f->is_active( xj );
   if( j >= nv ) {
    // the deleted variable is not in obj yet, but it may be in v_tmpCP[h]
    Index h;
    if( v_Obj.size() == 1 )
     h = 0;
    else {
     auto itb = Block2Idx.find( xj->get_Block() );
     if( ( itb == Block2Idx.end() ) || ( itb->second >= v_Obj.size() ) )
      throw( std::logic_error( "LagBFunction::add_Modification: deleted "
			       "variable not found in Block2Idx" ) );
     h = itb->second;
     }

    auto tCPit = std::find_if( v_tmpCP[ h ].begin() , v_tmpCP[ h ].end() ,
			       [ & xj ]( const auto & p ) {
				return( p.first == xj ); } );
    if( tCPit == v_tmpCP[ h ].end() )
     throw( std::logic_error( "LagBFunction::add_Modification: deleted "
			      "variable not found" ) );
    j = nv + std::distance( v_tmpCP[ h ].begin() , tCPit );
    }

   auto ajit = std::lower_bound( ( *CMb )[ j ].second.begin() ,
				 ( *CMb )[ j ].second.end() ,
				 std::make_pair( i , 0 ) ,
				 []( const auto & a , const auto & b ) {
				  return( a.first < b.first ); } );
   #ifndef NDEBUG
    if( ajit == ( *CMb )[ j ].second.end() )
     throw( std::logic_error( "LagBFunction::add_Modification: a_{ij} "
			      "term not found in CostMatrix" ) );
   #endif

   // remove < y_i , a_{ij} > from A_j
   ( *CMb )[ j ].second.erase( ajit );

   // if this leaves the term empty and the term actually was of some
   // variable that still had to be added to obj, just don't do that:
   // rather, erase the row of CostMatrix and the corresponding one in
   // v_tmpCP
   if( ( *CMb )[ j ].second.empty() && ( j >= nv ) ) {
    CMb->erase( CMb->begin() + j );
    v_tmpCP[ b ].erase( v_tmpCP[ b ].begin() + ( j - nv ) );
    }
   }

  // issue a C05FunctionModRngd saying that the entry i of all
  // the linearizations in the global pool has changed (the value of
  // the function has changed unpredictably, i.e., shift() == NaN)
  if( f_Observer )
   f_Observer->add_Modification( std::make_shared< C05FunctionModRngd >(
			       this , C05FunctionMod::AllEntriesChanged ,
			       Vec_p_Var( { it->first } ) ,
			       Range( i , i + 1 ) , Subset() , NaN , true ) ,
				 chnl );

  f_Lc = -1;    // the Lipschitz constant must be computed
  return( 0 );  // all done

  }  // end( C05FunctionModVarsSbst )

 // this should never happen, but just in case ...
 return( 0 );  // all done

 }  // end( LagBFunction::guts_of_this_add_Modification )

/*--------------------------------------------------------------------------*/

LagBFunction::Subset LagBFunction::update_CostMatrix_ModLinRngd(
				   Index h , const v_coeff_pair & rc ,
				   c_Vec_p_Var & vars , c_Range & rng ,
				   shift_interval & dv ,
				   const v_quad_delta & qd )
{
 // note that one may think to update the corresponding Range of original
 // costs by adding delta(), but this would be wrong because delta() is
 // computed w.r.t. the last value of the costs, which is in general a
 // Lagrangian one. one may alternatively think to just mark the cost as in
 // need for refreshing and do it later (say, in compute()), but this would
 // be wrong as well because the costs that have *not* been changed are the
 // Lagrangian ones, and one would end up "fixing" them as the true costs.
 // hence, the only option is to read the costs now (since the Modification
 // is the only place where the information about which costs have actually
 // changed is), although reading the costs from obj is nontrivial since the
 // Range may not be current if Variable have been added/deleted

 f_dirty_Lc = true;  // Lagrangian costs will have to be recomputed

 // the index of the modified Objective is provided by the caller: it cannot
 // be recovered here from the Variable in the Modification, since an inner
 // Objective may well reference Variable owned by other nested sub-Block
 cost_change cc( *this , h , rc );

 if( vars.empty() || ( rng.second <= rng.first ) ) {
  dv = cc.interval( qd );
  return( Subset() );
  }

 // first check if by chance the Range is still current
 bool current = true;
 auto it = vars.begin();
 for( Index j = rng.first ; j < rng.second ; ++j )
  if( ( j >= rc.size() ) || ( rc[ j ].first != *( it++ ) ) ) {
   current = false;
   break;
   }

 if( current ) {  // if Range is still current, it's easy
  for( Index j = rng.first ; j < rng.second ; ++j )
   cc.change( j , j );
  dv = cc.interval( qd );
  return( cc.finish( qd ) );
  }

 // if Range is no longer current, it's complicated
 // however, note that CostMatrix is still "aligned" with the indices
 // found in the Modification, since if Variable have been added/removed
 // in obj by changes occurring prior to this the corresponding
 // Modification have been already "seen" before this and acted upon
 it = vars.begin();
 for( Index j = rng.first ; j < rng.second ; ++j ) {
  auto vi = *( it++ );          // the Variable whose cost has changed
  // otherwise, do nothing: the changed Variable is no longer in obj at this
  // point, which means that the corresponding Modification is waiting in
  // the queue to be discovered and acted upon
  if( const auto k = cc.find( vi , j ) ; k < rc.size() )
   cc.change( j , k );
  }

 dv = cc.interval( qd );
 return( cc.finish( qd ) );

 }  // end( LagBFunction::update_CostMatrix_ModLinRngd )

/*--------------------------------------------------------------------------*/

LagBFunction::Subset LagBFunction::update_CostMatrix_ModLinSbst(
				   Index h , const v_coeff_pair & rc ,
				   c_Vec_p_Var & vars , c_Subset & sbst ,
				   shift_interval & dv ,
				   const v_quad_delta & qd )
{
 // same comments as in update_CostMatrix_ModLinRngd(), with a Subset in
 // place of the Range

 f_dirty_Lc = true;  // Lagrangian costs will have to be recomputed

 // the index of the modified Objective is provided by the caller: it cannot
 // be recovered here from the Variable in the Modification, since an inner
 // Objective may well reference Variable owned by other nested sub-Block
 cost_change cc( *this , h , rc );

 if( vars.empty() || sbst.empty() ) {
  dv = cc.interval( qd );
  return( Subset() );
  }

 // first check if by chance the Subset is still current
 bool current = true;
 auto it = vars.begin();
 for( Index j : sbst )
  if( ( j >= rc.size() ) || ( rc[ j ].first != *( it++ ) ) ) {
   current = false;
   break;
   }

 if( current ) {  // if Subset is still current, it's easy
  for( Index j : sbst )
   cc.change( j , j );
  dv = cc.interval( qd );
  return( cc.finish( qd ) );
  }

 // if Subset is no longer current, it's complicated, see above
 it = vars.begin();
 for( Index j : sbst ) {
  auto vi = *( it++ );          // the Variable whose cost has changed
  if( const auto k = cc.find( vi , j ) ; k < rc.size() )
   cc.change( j , k );
  }

 dv = cc.interval( qd );
 return( cc.finish( qd ) );

 }  // end( LagBFunction::update_CostMatrix_ModLinSbst )

/*--------------------------------------------------------------------------*/

LagBFunction::cost_change::cost_change( LagBFunction & lbf , Index h ,
                                        const v_coeff_pair & rc )
 : f_lbf( lbf ) , f_h( h ) , f_rc( rc ) , f_CM( lbf.CostMatrix[ h ] ) ,
   f_lo( 0 ) , f_hi( 0 ) {}


/*--------------------------------------------------------------------------*/

LagBFunction::Index LagBFunction::cost_change::find( Variable * vi ,
                                                     Index j ) const
{
 // start looking up before j, since it's where it most likely is
 for( Index k = std::min( j + 1 , Index( f_rc.size() ) ) ; k-- ; )
  if( f_rc[ k ].first == vi )
   return( k );

 // look up after j, it still could be there
 for( Index k = j + 1 ; k < f_rc.size() ; ++k )
  if( f_rc[ k ].first == vi )
   return( k );

 return( Inf< Index >() );
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::cost_change::change( Index j , Index k )
{
 const double d = f_rc[ k ].second - f_CM[ j ].first;
 f_CM[ j ].first = f_rc[ k ].second;
 if( d == 0 )
  return;

 if( ! f_lbf.f_lazy_eval )
  f_jdeltas.emplace_back( k , d );

 // the term d x_j of the change of the Objective ranges in d times the box
 // of x_j in the inner Block, i.e., from d l to d u if d > 0 and from d u
 // to d l if d < 0; the box is not made integer, since the inner Solver
 // may solve the continuous relaxation of the inner Block
 ColVariable::VarValue l , u;
 auto inner = f_lbf.get_inner_block();
 BoxSolver::get_box( *f_rc[ k ].first , inner , l , u , false , false );
 const double lo = d > 0 ? d * l : d * u;
 const double hi = d > 0 ? d * u : d * l;
 f_lo = ( ( f_lo == - INF ) || ( lo == - INF ) ) ? - INF : f_lo + lo;
 f_hi = ( ( f_hi == INF ) || ( hi == INF ) ) ? INF : f_hi + hi;
 }

/*--------------------------------------------------------------------------*/

LagBFunction::shift_interval LagBFunction::cost_change::interval(
					      const v_quad_delta & qd ) const
{
 // the interval only bounds the linear terms
 if( ! qd.empty() )
  return( shift_interval( - INF , INF ) );

 // the change of the LagBFunction is w times that of the Objective, w the
 // weight of the Objective [see obj_w()]
 const double w = f_lbf.obj_w( f_h );
 if( w == 0 )
  return( shift_interval( 0 , 0 ) );
 if( w > 0 )
  return( shift_interval( w * f_lo , w * f_hi ) );
 return( shift_interval( w * f_hi , w * f_lo ) );
 }

/*--------------------------------------------------------------------------*/

LagBFunction::Subset LagBFunction::cost_change::finish(
						   const v_quad_delta & qd )
{
 // the eager constants of the global pool follow the original costs
 auto drop = f_lbf.eager_pool_cost_delta( f_rc , f_jdeltas ,
					  f_lbf.obj_w( f_h ) , qd );
 f_jdeltas.clear();
 return( drop );
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::issue_alpha_changed( shift_interval dv , ChnlName chnl )
{
 if( ! f_Observer )
  return;

 // the Lagrangian function changes unpredictably (shift() == NaN), but by
 // an amount in dv at every point [see FunctionMod::shift_lower()]
 auto mod = std::make_shared< LagBFunctionMod >( this ,
                                                 C05FunctionMod::AlphaChanged ,
                                                 Subset() , 1 , NaN , true );
 if( ( dv.first > - INF ) || ( dv.second < INF ) )
  mod->set_shift_interval( dv.first , dv.second );

 f_Observer->add_Modification( mod , chnl );
 }

/*--------------------------------------------------------------------------*/

bool LagBFunction::own_objective_value( Index h , OFValue & ah ,
					const v_quad_delta * sq ) const
{
 // the value of v_Obj[ h ] at the point the inner Block holds, computed by
 // hand with the original costs of CostMatrix, the Objective holding the
 // Lagrangian ones; with sq, the square of each Variable of a quadratic term
 // is the one in sq, if it is there
 const auto * obj = v_Obj[ h ];
 const auto & cm = CostMatrix[ h ];
 const auto & tp = v_tmpCP[ h ];
 Index nrp = 0;  // the Variable of obj, those in tp coming after them
 ah = obj->get_constant_term();

 if( ! v_ObjIsQuad[ h ] ) {
  const auto & rp = static_cast< p_LF >( obj->get_function() )->get_v_var();

  #ifndef NDEBUG
   if( cm.size() < ( rp.size() + tp.size() ) )
    throw( std::logic_error( "CostMatrix inconsistent with linear objective"
			     ) );
  #endif

  nrp = rp.size();
  for( Index i = 0 ; i < nrp ; ++i )
   ah += rp[ i ].first->get_value() * cm[ i ].first;
  }
 else {
  const auto & rp = static_cast< p_QF >( obj->get_function() )->get_v_var();

  #ifndef NDEBUG
   if( cm.size() < ( rp.size() + tp.size() ) )
    throw( std::logic_error(
		      "CostMatrix inconsistent with quadratic objective" ) );
  #endif

  nrp = rp.size();
  for( Index i = 0 ; i < nrp ; ++i ) {
   const auto var = std::get< 0 >( rp[ i ] );
   const auto val = var->get_value();
   ah += cm[ i ].first * val;
   const auto q = std::get< 2 >( rp[ i ] );
   if( q == 0 )
    continue;
   if( ! sq ) {
    ah += q * ( val * val );
    continue;
    }
   const auto key = std::make_pair( static_cast< const Variable * >( var ) ,
				    0.0 );
   const auto it = std::lower_bound( sq->begin() , sq->end() , key ,
				     by_variable );
   if( ( it == sq->end() ) || ( it->first != var ) )
    return( false );
   ah += q * it->second;
   }
  }

 for( Index i = 0 ; i < tp.size() ; ++i )
  ah += tp[ i ].first->get_value() * cm[ nrp + i ].first;

 return( true );
 }

/*--------------------------------------------------------------------------*/

LagBFunction::Subset LagBFunction::eager_pool_cost_delta(
		 const v_coeff_pair & rc ,
		 const std::vector< std::pair< Index , double > > & jdeltas ,
		 double w , const v_quad_delta & qd )
{
 // under lazy the constants are evaluated again but for the correction of
 // the convexified entries, which only the quadratic coefficients change
 const bool lin = ( ! f_lazy_eval ) && ( ! jdeltas.empty() );
 if( NoSol || ( ( ! lin ) && qd.empty() ) )
  return( Subset() );

 // for each stored linearization, write its Solution into the inner Block so
 // that the changed Variables hold x*_k, then add < Delta_c , x*_k > to the
 // (full epigraphic) constant kept in value. delta_na, being
 // cost-independent, is left untouched. The write is done at this
 // Modification-handling point (not at query time, which would disturb the
 // Block state and the cost propagation -- the very bug eager fixes).
 Subset drop;
 for( Index k = 0 ; k < f_max_glob ; ++k ) {
  auto & el = g_pool[ k ];
  if( ! el.sol )
   continue;
  if( f_lazy_eval && ( ! el.convexified ) )
   continue;
  // a convexified entry needs the combination of the squares of its points
  if( ( ! qd.empty() ) && el.convexified &&
      ( ( ! f_quad_mem ) || el.quad_sq.empty() ) ) {
   drop.push_back( k );
   continue;
   }
  if( ! write_pool_entry( k ) )
   continue;

  double dv = 0;
  if( lin )
   for( const auto & jd : jdeltas )
    dv += jd.second * rc[ jd.first ].first->get_value();

  // the quadratic term: the square of x*_j for a point, the combination of
  // the squares for a convexified entry, minus the square of the combination
  // under lazy; a direction stays one only if the changes leave it alone
  bool ok = true;
  for( const auto & [ var , dq ] : qd ) {
   const double xj = static_cast< const ColVariable * >( var )->get_value();
   double sj = xj * xj;
   if( el.convexified ) {
    const auto it = std::lower_bound( el.quad_sq.begin() , el.quad_sq.end() ,
				      std::make_pair( var , 0.0 ) ,
				      by_variable );
    if( ( it == el.quad_sq.end() ) || ( it->first != var ) ) {
     ok = false;
     break;
     }
    sj = it->second;
    }
   if( ! el.varsol ) {
    if( sj != 0 ) {
     ok = false;
     break;
     }
    continue;
    }
   if( f_lazy_eval )
    sj -= xj * xj;
   dv += dq * sj;
   }

  if( ok )
   el.value += w * dv;
  else
   drop.push_back( k );
  }

 // the inner Block now holds the last pool Solution; mark that no pool entry
 // is "the current one" so later queries take the eager fast path
 LastSolution = g_pool.size();

 return( drop );

 }  // end( LagBFunction::eager_pool_cost_delta )

/*--------------------------------------------------------------------------*/

void LagBFunction::eager_pool_shift( double s )
{
 if( f_lazy_eval || NoSol || ( s == 0 ) || ( ! std::isfinite( s ) ) )
  return;

 for( Index k = 0 ; k < f_max_glob ; ++k )
  if( g_pool[ k ].sol )
   g_pool[ k ].value += s;

 }  // end( LagBFunction::eager_pool_shift )

/*--------------------------------------------------------------------------*/

LagBFunction::Subset LagBFunction::pool_weight_change(
				    const std::vector< double > & old_w ,
				    bool known )
{
 if( NoSol )
  return( Subset() );

 // the ratio of the new weights to the old ones, if it is one for all the
 // Objective, as when the weight of the inner Block changes
 double r = NaN;
 bool uniform = known;
 for( Index h = 0 ; uniform && ( h < v_ObjW.size() ) ; ++h ) {
  if( old_w[ h ] == 0 ) {
   uniform = ( v_ObjW[ h ] == 0 );
   continue;
   }
  const double rh = v_ObjW[ h ] / old_w[ h ];
  if( std::isnan( r ) )
   r = rh;
  else
   uniform = ( std::abs( rh - r ) <= 1e-12 * std::abs( r ) );
  }

 /* The constant of every entry, the full one under eager and the
  * correction delta_na under lazy, is sum_h obj_w( h ) a_h of the values
  * a_h of the Objective at its point, or at the points it combines: it
  * follows a common ratio exactly. */
 if( uniform ) {
  if( ( ! std::isnan( r ) ) && ( r != 1 ) )
   for( Index k = 0 ; k < f_max_glob ; ++k )
    if( g_pool[ k ].sol )
     g_pool[ k ].value *= r;
  return( Subset() );
  }

 // the change of the weight of each Objective in the LagBFunction
 std::vector< double > dw( v_ObjW.size() );
 bool quad = false;  // if that of a quadratic Objective changes
 for( Index h = 0 ; h < v_ObjW.size() ; ++h ) {
  dw[ h ] = get_objective_weight() * ( v_ObjW[ h ] - old_w[ h ] );
  quad |= ( dw[ h ] != 0 ) && v_ObjIsQuad[ h ];
  }

 /* An entry that is a point of the inner Block has its constant computed
  * again there, which is exact whatever has changed. One that combines
  * points [see store_combination_of_linearizations()] changes by
  * sum_h dw_h a_h, a_h being the value of the Objective at the combined
  * point, the squares of the quadratic terms being the combined ones [see
  * gpool_el::quad_sq]; under lazy its correction only changes in these
  * squares. An entry for which this cannot be done, i.e., a combined one
  * without the squares, or any combined one when the weight that has
  * changed is that of a Block whose Objective is not in v_Obj, is deleted
  * by the caller. */
 Subset drop;
 for( Index k = 0 ; k < f_max_glob ; ++k ) {
  auto & el = g_pool[ k ];
  if( ! el.sol )
   continue;
  if( ( ! el.convexified ) && f_lazy_eval )
   continue;
  if( el.convexified && ( ( ! known ) ||
			  ( quad && ( ( ! f_quad_mem ) || ( ! el.varsol ) ||
				      el.quad_sq.empty() ) ) ) ) {
   drop.push_back( k );
   continue;
   }
  if( ! write_pool_entry( k ) )
   continue;

  if( ! el.convexified ) {
   LastSolution = k;  // the constant is that of the point the Block holds
   el.value = get_linearization_constant( k );
   continue;
   }

  double dv = 0;
  bool ok = true;
  for( Index h = 0 ; ok && ( h < v_ObjW.size() ) ; ++h ) {
   if( dw[ h ] == 0 )
    continue;
   OFValue ah;
   ok = own_objective_value( h , ah ,
			     v_ObjIsQuad[ h ] ? & el.quad_sq : nullptr );
   if( ok && f_lazy_eval ) {
    OFValue ap;
    own_objective_value( h , ap );
    ah -= ap;
    }
   dv += dw[ h ] * ah;
   }

  if( ok )
   el.value += dv;
  else
   drop.push_back( k );
  }

 // no pool entry is "the current one" any more [see eager_pool_cost_delta()]
 LastSolution = g_pool.size();

 return( drop );

 }  // end( LagBFunction::pool_weight_change )

/*--------------------------------------------------------------------------*/

void LagBFunction::global_pool_to_block( Index i )
{
 if( NoSol )
  throw( std::invalid_argument( "LagBFunction: Solution not stored" ) );
 if( ( i >= f_max_glob ) || ( !  g_pool[ i ].sol ) )
  throw( std::invalid_argument( "global_pool_to_block: invalid index" ) );

 // the entry is written even if LastSolution says it is the one the Block
 // holds: what LastSolution records is the last entry this LagBFunction has
 // written there, and the Variable of the inner Block can have been written
 // by anyone else in the meantime (another Solver attached to an ancestor,
 // a heuristic, whoever reads a solution), none of which the LagBFunction
 // is told about; skipping the write on that ground leaves in the Block a
 // point that is not the one asked for, and a caller reconstructing a
 // solution out of the components gets a mixture of two

 write_keeping_duals( i );

 }  // end( LagBFunction::global_pool_to_block )

/*--------------------------------------------------------------------------*/

void LagBFunction::write_keeping_duals( Index i )
{
 // the dual values the Block holds are kept [see the comments in the .h]
 auto blck = v_Block.front();
 RowConstraintSolution duals;
 bool keep = true;
 try {
  duals.read( blck );
  }
 catch( const std::logic_error & ) {
  keep = false;  // a Constraint that RowConstraintSolution cannot read
  }

 g_pool[ i ].sol->write( blck );
 LastSolution = i;  // and recall what's there

 if( keep )
  duals.write( blck );

 }  // end( LagBFunction::write_keeping_duals )

/*--------------------------------------------------------------------------*/

bool LagBFunction::refresh_pool_entry( Index i )
{
 // the point is written with the dual values of the Block kept, which may
 // be those a Solver attached to an ancestor has left there; a fixed
 // Variable at another value stops the write, as in write_pool_entry(),
 // and the rest of the entry, which is still that of the original point the
 // caller puts back, is left as it is
 try {
  write_keeping_duals( i );
  }
 catch( const std::domain_error & ) {
  LastSolution = g_pool.size();  // what the Block holds is nobody's
  return( false );
  }

 auto & el = g_pool[ i ];
 el.convexified = false;  // the moved point is a genuine one
 el.value = 0;
 el.conv_active.clear();
 el.quad_sq.clear();

 // the Block holds the point of entry i: the constant (c x' with the
 // original costs) and the subgradient cache are read from there
 if( ! f_lazy_eval )
  el.value = get_linearization_constant( i );
 populate_conv_active( i );
 populate_quad_sq( i );
 return( true );

 }  // end( LagBFunction::refresh_pool_entry )

/*--------------------------------------------------------------------------*/

bool LagBFunction::write_pool_entry( Index k )
{
 if( ! g_pool[ k ].sol )
  return( false );

 // the inner Block may be already past the Modification being handled, a
 // Variable having been fixed after it at a value other than that of the
 // entry: the write stops there, and the entry, no longer feasible, is
 // deleted when the Modification of the fixing is handled
 try {
  g_pool[ k ].sol->write( v_Block.front() );
  }
 catch( const std::domain_error & ) {
  return( false );
  }
 return( true );

 }  // end( LagBFunction::write_pool_entry )

/*--------------------------------------------------------------------------*/

void LagBFunction::eager_pool_cost_removal(
                                    c_Vec_p_Var & vars ,
                                    c_Vec_FunctionValue & costs , double w )
{
 if( f_lazy_eval || NoSol || vars.empty() )
  return;

 if( vars.size() != costs.size() )
  throw( std::logic_error(
             "LagBFunction::eager_pool_cost_removal: inconsistent sizes" ) );

 for( Index k = 0 ; k < f_max_glob ; ++k ) {
  if( ! write_pool_entry( k ) )
   continue;
  double dv = 0;
  for( Index j = 0 ; j < vars.size() ; ++j )
   dv -= costs[ j ] * static_cast< ColVariable * >( vars[ j ] )->get_value();
  g_pool[ k ].value += w * dv;
  }

 // As in eager_pool_cost_delta(), the Block contains the last pool Solution,
 // but no entry must be treated as current: subsequent queries should use the
 // eager values just updated above.
 LastSolution = g_pool.size();

 }  // end( LagBFunction::eager_pool_cost_removal )

/*--------------------------------------------------------------------------*/

void LagBFunction::drop_quad_sq( c_Vec_p_Var & vars )
{
 std::vector< const Variable * > rmvd( vars.begin() , vars.end() );
 std::sort( rmvd.begin() , rmvd.end() , std::less< const Variable * >() );
 for( auto & el : g_pool )
  if( ! el.quad_sq.empty() )
   el.quad_sq.erase( std::remove_if( el.quad_sq.begin() , el.quad_sq.end() ,
				     [ & rmvd ]( const auto & p ) {
				      return( std::binary_search(
				       rmvd.begin() , rmvd.end() , p.first ,
				       std::less< const Variable * >() ) );
				      } ) , el.quad_sq.end() );
 }

/*--------------------------------------------------------------------------*/

LagBFunction::Subset LagBFunction::eager_pool_quad_removal(
				 c_Vec_p_Var & vars , c_Vec_FunctionValue & costs ,
				 double w , const v_quad_delta & qd ,
				 bool quad_known )
{
 if( NoSol )
  return( Subset() );

 // the quadratic coefficients are not known: no constant can be updated,
 // but under lazy only the correction of the convexified entries depends
 // on them
 if( ! quad_known ) {
  Subset drop;
  for( Index k = 0 ; k < f_max_glob ; ++k )
   if( g_pool[ k ].sol && ( ( ! f_lazy_eval ) || g_pool[ k ].convexified ) )
    drop.push_back( k );
  return( drop );
  }

 // the removal is the change of the costs of vars to 0
 v_coeff_pair rc;
 rc.reserve( vars.size() );
 std::vector< std::pair< Index , double > > jdeltas;
 for( Index i = 0 ; i < vars.size() ; ++i ) {
  rc.emplace_back( static_cast< ColVariable * >( vars[ i ] ) , 0 );
  if( costs[ i ] != 0 )
   jdeltas.emplace_back( i , - costs[ i ] );
  }

 return( eager_pool_cost_delta( rc , jdeltas , w , qd ) );
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::update_CostMatrix_ModVarsAddd( Index h ,
                                                  c_Vec_p_Var & vars ,
                                                  Index first )
{
 f_active_dirty = true;  // variable structure changes -> v_active must rebuild

 // update CostMatrix for the addition of new variables. note that the new
 // rows are empty, because if a new term is added, it means it was not
 // there before
 // IN FACT WE ARE SHIFTING ON WHO IS DOING THE BURDEN OF NOT
 // INTERFERING WITH THE "AUTOMATIC" ADDITION OF Variable TO obj

 if( vars.empty() )
  return;

 // the index of the modified Objective is provided by the caller: it cannot
 // be recovered here from the Variable in the Modification, since an inner
 // Objective may well reference Variable owned by other nested sub-Block

 m_column & CM = CostMatrix[ h ];
 std::vector< bool > stealthy( vars.size() , false );

 if( v_tmpCP.empty() || v_tmpCP[ h ].empty() ) {
  // there are no variables to be "stealthily" added to obj, hence
  // CostMatrix.size() == [q]obj->gen_num_active_var()

  #ifndef NDEBUG
   if( first != CM.size() )
    throw( std::logic_error( "inconsistent CostMatrix[" +
			     std::to_string( h ) + "]" ) );
  #endif

  CM.resize( CM.size() + vars.size() );
  }
 else {
  // some variables must be "stealthily" added to obj: thus, the entries
  // of CostMatrix have not to be added at the end, and we have to check
  // that the thusly added variables are not among these, because in case
  // the list of variables to be added has to be changed, and CostMatrix
  // has to be changed accordingly

  c_Index nv = vars.size();
  CM.insert( CM.begin() + first , nv , col_pair() );

  auto & tmpCP = v_tmpCP[ h ];
  for( Index i = 0 ; i < tmpCP.size() ; ++i )
   for( Index j = 0 ; j < nv ; ++j )
    if( vars[ j ] == tmpCP[ i ].first ) {
     tmpCP.erase( tmpCP.begin() + i );
     CM[ first + j ] = std::move( CM[ first + nv + j ] );
     CM.erase( CM.begin() + first + nv + i );
     stealthy[ j ] = true;
     break;
    }
 }

 // the original cost of each new variable is the coefficient it has entered
 // the Objective with, but for those the LagBFunction itself has added
 const auto fn = v_Obj[ h ]->get_function();
 for( Index j = 0 ; j < vars.size() ; ++j ) {
  if( stealthy[ j ] )
   continue;
  if( v_ObjIsQuad[ h ] ) {
   const auto qf = static_cast< p_QF >( fn );
   const auto k = qf->is_active( vars[ j ] );
   if( k < qf->get_num_active_var() )
    CM[ first + j ].first = qf->get_linear_coefficient( k );
   }
  else {
   const auto lf = static_cast< p_LF >( fn );
   const auto k = lf->is_active( vars[ j ] );
   if( k < lf->get_num_active_var() )
    CM[ first + j ].first = lf->get_coefficient( k );
   }
  }
}  // end( LagBFunction::update_CostMatrix_ModVarsAddd )

/*--------------------------------------------------------------------------*/

LagBFunction::Subset LagBFunction::update_CostMatrix_ModVarsRngd(
				       Index h , c_Vec_p_Var & vars ,
				       c_Range & rng , const v_quad_delta & qd ,
				       bool quad_known )
{
 f_active_dirty = true;  // variable structure changes -> v_active must rebuild

 // remove the range of rows from CostMatrix corresponding to receiving a
 // C05FunctionModVarsRngd; however, if the Lagrangian term y A^j in a
 // removed CostMatrix entry is not empty, then the corresponding variable
 // x_j is immediately re-added, with 0 coefficient, at the back of the
 // objective of the inner Block, and therefore the corresponding row of
 // CostMatrix shares the same fate
 //
 // note that there is no need to check if the variables being deleted are
 // those in the part of CostMatrix holding information about the variables
 // still to be added, because if they are still to be added they cannot
 // have been deleted

 if( vars.empty() || ( rng.second <= rng.first ) )
  return( Subset() );

 // the index of the modified Objective is provided by the caller: it cannot
 // be recovered here from the Variable in the Modification, since an inner
 // Objective may well reference Variable owned by other nested sub-Block

 m_column & CM = CostMatrix[ h ];

 #ifndef NDEBUG
  if( rng.second > CM.size() )
   throw( std::logic_error( "inconsistent CostMatrix" ) );
 #endif

 // The Variable are already absent from obj, but CostMatrix still carries
 // their old original costs. Keep the pool constants aligned before those
 // columns are erased/moved: for a DQuadFunction the removed quadratic
 // terms come with the Modification [see quad_removal()].
 Subset drop;
 Vec_FunctionValue costs( vars.size() );
 for( Index i = 0 ; i < vars.size() ; ++i )
  costs[ i ] = CM[ rng.first + i ].first;
 if( ! v_ObjIsQuad[ h ] )
  eager_pool_cost_removal( vars , costs , obj_w( h ) );
 else {
  drop = eager_pool_quad_removal( vars , costs , obj_w( h ) , qd ,
				  quad_known );
  drop_quad_sq( vars );
  }
 m_column tempCM;     // CostMatrix elements to be re-added

 // check if are nonempty elements of CostMatrix are being deleted, if so
 // save the corresponding information to sneakily add them back
 auto strtit = CM.begin() + rng.first;
 auto stpit = CM.begin() + rng.second;
 for( auto it = strtit ; it != stpit ; ++it )
  if( ! it->second.empty() ) {
   tempCM.push_back( std::move( *it ) );
   tempCM.back().first = 0;
   v_tmpCP[ h ].push_back( coeff_pair(
     static_cast< ColVariable * >( vars[ std::distance( strtit , it ) ] ) ,
     Coefficient( 0 ) ) );
  }

 CM.erase( strtit , stpit );

 if( ! tempCM.empty() )  // some nonempty elements have been deleted
                         // add them back at the end
  CM.insert( CM.end() ,
             std::make_move_iterator( tempCM.begin() ),
             std::make_move_iterator( tempCM.end() ) );

 return( drop );

}  // end( LagBFunction::update_CostMatrix_ModVarsRngd )

/*--------------------------------------------------------------------------*/

LagBFunction::Subset LagBFunction::update_CostMatrix_ModVarsSbst(
				       Index h , c_Vec_p_Var & vars ,
				       c_Subset & sbst , const v_quad_delta & qd ,
				       bool quad_known )
{
 f_active_dirty = true;  // variable structure changes -> v_active must rebuild

 // remove the range of rows from CostMatrix corresponding to receiving a
 // C05FunctionModVarsSbst; however, if the Lagrangian term y A^j in a
 // removed CostMatrix entry is not empty, then the corresponding variable
 // x_j is immediately re-added, with 0 coefficient, at the back of the
 // objective of the inner Block, and therefore the corresponding row of
 // CostMatrix shares the same fate
 //
 // note that there is no need to check if the variables being deleted are
 // those in the part of CostMatrix holding information about the variables
 // still to be added, because if they are still to be added they cannot
 // have been deleted

 if( vars.empty() )
  return( Subset() );

 // an empty subset means that all the Variable have been removed, the i-th
 // of vars() having been the i-th of the Objective [see FunctionModVarsSbst],
 // which is the range version with the whole range
 if( sbst.empty() )
  return( update_CostMatrix_ModVarsRngd( h , vars , Range( 0 , vars.size() ) ,
					 qd , quad_known ) );

 // the index of the modified Objective is provided by the caller: it cannot
 // be recovered here from the Variable in the Modification, since an inner
 // Objective may well reference Variable owned by other nested sub-Block

 m_column & CM = CostMatrix[ h ];

 #ifndef NDEBUG
  if( sbst.back() >= CM.size() )
   throw( std::logic_error( "inconsistent CostMatrix" ) );
 #endif

 // See the range version above. subset() and vars() have positional
 // correspondence, so retain that order while collecting the old costs.
 Subset drop;
 Vec_FunctionValue costs( vars.size() );
 for( Index i = 0 ; i < vars.size() ; ++i )
  costs[ i ] = CM[ sbst[ i ] ].first;
 if( ! v_ObjIsQuad[ h ] )
  eager_pool_cost_removal( vars , costs , obj_w( h ) );
 else {
  drop = eager_pool_quad_removal( vars , costs , obj_w( h ) , qd ,
				  quad_known );
  drop_quad_sq( vars );
  }
 m_column tempCM;     // CostMatrix elements to be re-added

 // check if are nonempty elements of CostMatrix are being deleted, if so
 // save the corresponding information to sneakily add them back
 for( Index i = 0 ; i < sbst.size() ; ++i )
  if( ! CM[ sbst[ i ] ].second.empty() ) {
   tempCM.push_back( std::move( CM[ sbst[ i ] ] ) );
   tempCM.back().first = 0;
   v_tmpCP[ h ].push_back( coeff_pair(
     static_cast< ColVariable * >( vars[ i ] ) , Coefficient( 0 ) ) );
  }

 Compact( CM , sbst );

 if( ! tempCM.empty() )  // some nonempty elements have been deleted
                         // add them back at the end
  CM.insert( CM.end() ,
             std::make_move_iterator( tempCM.begin() ),
             std::make_move_iterator( tempCM.end() ) );

 return( drop );

}  // end( LagBFunction::update_CostMatrix_ModVarsSbst )

/*--------------------------------------------------------------------------*/

void LagBFunction::set_default_inner_BlockConfig( void )
{
 if( auto ib = get_inner_block() ) {
  OCRBlockConfig config( ib );
  config.clear();
  config.apply( ib );
  }
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::set_default_inner_BlockSolverConfig( void )
{
 // f_BSC is the clear()-ed copy of the BlockSolverConfig of the last
 // set_ComputeConfig(), whose apply() un-registers and deletes exactly the
 // Solver that it had registered [see set_ComputeConfig()]
 if( f_BSC ) {
  if( auto ib = get_inner_block() )
   f_BSC->apply( ib );
  delete f_BSC;
  f_BSC = nullptr;
  f_last_slv = nullptr;  // the inner Solver may be a new one
  }
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::compute_Lipschitz_constant( void )
{
 auto ib = get_inner_block();
 if( ! ib ) {                     // if there is no inner Block
  f_Lc = Inf< FunctionValue >();  // there is no finite constant
  return;
  }

 if( ! f_BS )                     // if the BoxSolver is not there yet
  f_BS = new BoxSolver;           // do it now

 // the BoxSolver comes and goes, and the inner Solver stays the same one
 // [see same_slv()]
 const bool same = same_slv( inner_Solver() );

 ib->register_Solver( f_BS );     // register the BoxSolver to the inner Block
 // with the identity of the LagBFunction, which may own the inner Block,
 // since its compute() lock()s the Block unless its identity owns it
 Solver::LentId lent( f_BS , f_id );

 // now start a loop: for each LinearFunction in the vector of Lagrangian
 // pairs compute (an upper/lower estimate of) the maximum and minimum of
 // its value on the feasible region of the inner Block, take the max of
 // the absolute values of the two, and take the sum of the squares of
 // these: this is an upper estimate of the (square of) the Lipschitz constant
 f_Lc = 0;
 for( auto el : LagPairs ) {
  f_BS->set_Objective_Function( el.second );
  f_BS->compute();
  auto vv = std::abs( f_BS->get_var_value() );
  if( vv == Inf< FunctionValue >() ) {
   f_Lc = Inf< FunctionValue >();
   break;
   }
  auto ivv = std::abs( f_BS->get_opposite_value() );
  if( ivv == Inf< FunctionValue >() ) {
   f_Lc = Inf< FunctionValue >();
   break;
   }
  auto mx = std::max( vv , ivv );
  f_Lc += mx * mx;
  }

 if( f_Lc < Inf< FunctionValue >() )
  f_Lc = std::sqrt( f_Lc );          // the true Lipschitz constant

 // unregister the BoxSolver from the inner Block
 lent.give_back();
 ib->unregister_Solver( f_BS );
 if( same )
  f_last_slv_version = ib->get_Solver_version();

 }  // end( LagBFunction::compute_Lipschitz_constant )

/*--------------------------------------------------------------------------*/

template< typename par_type >
void LagBFunction::add_par( std::string && name , par_type && value )
{
 // those given by index before have been given before this one, unless the
 // inner Solver is still to come [see naming_Solver()]
 if( has_idx_pars() )
  if( auto is = naming_Solver() )
   name_idx_pars( is );

 if( f_keep_pars )
  (void) f_allCC->set_par( std::string( name ) ,
			   std::decay_t< par_type >( value ) );
 if( f_CC->set_par( std::move( name ) , std::move( value ) ) )
  f_CC_changed = true;
 }

/*--------------------------------------------------------------------------*/

void LagBFunction::name_idx_pars( Solver * is )
{
 // moved out first, since add_par() calls this again
 auto pint = std::move( v_pnd_int );
 auto pdbl = std::move( v_pnd_dbl );
 auto pstr = std::move( v_pnd_str );
 auto pvint = std::move( v_pnd_vint );
 auto pvdbl = std::move( v_pnd_vdbl );
 auto pvstr = std::move( v_pnd_vstr );
 auto pchk = std::move( v_pnd_chk );
 clear_idx_pars();

 for( auto & el : pint )
  add_par( is->int_par_idx2str( int_par_lbf( el.first ) ) ,
	   std::move( el.second ) );
 for( auto & el : pdbl )
  add_par( is->dbl_par_idx2str( dbl_par_lbf( el.first ) ) ,
	   std::move( el.second ) );
 for( auto & el : pstr )
  add_par( is->str_par_idx2str( str_par_lbf( el.first ) ) ,
	   std::move( el.second ) );
 for( auto & el : pvint )
  add_par( is->vint_par_idx2str( vint_par_lbf( el.first ) ) ,
	   std::move( el.second ) );
 for( auto & el : pvdbl )
  add_par( is->vdbl_par_idx2str( vdbl_par_lbf( el.first ) ) ,
	   std::move( el.second ) );
 for( auto & el : pvstr )
  add_par( is->vstr_par_idx2str( vstr_par_lbf( el.first ) ) ,
	   std::move( el.second ) );

 // the names of a ComputeConfig not relaxed must be known to it
 for( const auto & [ name , kind ] : pchk ) {
  idx_type idx = Inf< idx_type >();
  switch( kind ) {
   case( par_kind::eInt ):  idx = is->int_par_str2idx( name ); break;
   case( par_kind::eDbl ):  idx = is->dbl_par_str2idx( name ); break;
   case( par_kind::eStr ):  idx = is->str_par_str2idx( name ); break;
   case( par_kind::eVInt ): idx = is->vint_par_str2idx( name ); break;
   case( par_kind::eVDbl ): idx = is->vdbl_par_str2idx( name ); break;
   case( par_kind::eVStr ): idx = is->vstr_par_str2idx( name ); break;
   }
  if( idx == Inf< idx_type >() )
   throw( std::invalid_argument( "LagBFunction::name_idx_pars: invalid " +
				 std::string( par_kind_name( kind ) ) +
				 " parameter name " + name ) );
  }

 }  // end( LagBFunction::name_idx_pars )

/*--------------------------------------------------------------------------*/
/*------------------------ CLASS LagBFunctionState -------------------------*/
/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

void LagBFunctionState::deserialize( const netCDF::NcGroup & group )
{
 auto gs = group.getDim( "LagBFunction_MaxGlob" );
 f_max_glob = gs.isNull() ? 0 : gs.getSize();

 g_pool.resize( f_max_glob );

 if( f_max_glob ) {
  auto nct = group.getVar( "LagBFunction_Type" );
  if( nct.isNull() )
   throw( std::logic_error( "LagBFunction_Type not found" ) );

  // eager/lazy constant and convexified flag; both optional for backward
  // compatibility with States written before they were serialized (default
  // value = 0, convexified = false, matching the old behaviour)
  auto ncv = group.getVar( "LagBFunction_Value" );
  auto ncc = group.getVar( "LagBFunction_Convexified" );

  for( Index i = 0 ; i < f_max_glob ; ++i ) {
   int ti;
   nct.getVar( { i } , &ti );
   g_pool[ i ].varsol = ( ti != 0 );
   if( g_pool[ i ].sol )  // a State written before the Solution carried it
    g_pool[ i ].sol->is_direction( ti == 0 );

   if( ! ncv.isNull() )
    ncv.getVar( { i } , &( g_pool[ i ].value ) );
   else
    g_pool[ i ].value = 0;

   if( ! ncc.isNull() ) {
    int ci;
    ncc.getVar( { i } , &ci );
    g_pool[ i ].convexified = ( ci != 0 );
    }
   else
    g_pool[ i ].convexified = false;

   g_pool[ i ].conv_active.clear();  // cache, not serialized -> rebuilt lazily

   auto gi = group.getGroup( "LagBFunction_Sol_" + std::to_string( i ) );
   if( gi.isNull() )
    g_pool[ i ].sol = nullptr;
   else
    g_pool[ i ].sol = Solution::new_Solution( gi );
   }
  }

 auto nic = group.getDim( "LagBFunction_ImpCoeffNum" );
 if( ( ! nic.isNull() ) && ( nic.getSize() ) ) {
  zLC.resize( nic.getSize() );

  auto ncCI = group.getVar( "LagBFunction_ImpCoeffInd" );
  if( ncCI.isNull() )
   throw( std::logic_error( "LagBFunction_ImpCoeffInd not found" ) );

  auto ncCV = group.getVar( "LagBFunction_ImpCoeffVal" );
  if( ncCV.isNull() )
   throw( std::logic_error( "LagBFunction_ImpCoeffVal not found" ) );

  for( LagBFunction::Index i = 0 ; i < zLC.size() ; ++i ) {
   ncCI.getVar( { i } , &(zLC[ i ].first) );
   ncCV.getVar( { i } , &(zLC[ i ].second) );
   }
  }
 else
  zLC.clear();

 }  // end( LagBFunctionState::deserialize )

/*--------------------------------------------------------------------------*/

void LagBFunctionState::serialize( netCDF::NcGroup & group ) const
{
 // always call the method of the base class first
 State::serialize( group );

 if( f_max_glob ) {
  netCDF::NcDim gs = group.addDim( "LagBFunction_MaxGlob" , f_max_glob );

  std::vector< int > typ( f_max_glob );
  for( Index i = 0 ; i < f_max_glob ; ++i )
   typ[ i ] = g_pool[ i ].varsol ? 1 : 0;

  ( group.addVar( "LagBFunction_Type" , netCDF::NcByte() , gs ) ).putVar(
				      { 0 } , {  f_max_glob } , typ.data() );

  // the eager/lazy linearization constant (gpool_el::value) and the
  // convexified flag, indexed over LagBFunction_MaxGlob (conv_active is a
  // cache, not saved). Empty slots (no Solution) are written as 0/false:
  // their value/convexified are meaningless (never read while sol == nullptr)
  // and may carry stale data left by delete_linearization, so canonicalising
  // them keeps the round-trip exact.
  std::vector< double > val( f_max_glob );
  std::vector< int > cvx( f_max_glob );
  for( Index i = 0 ; i < f_max_glob ; ++i ) {
   val[ i ] = g_pool[ i ].sol ? g_pool[ i ].value : 0;
   cvx[ i ] = ( g_pool[ i ].sol && g_pool[ i ].convexified ) ? 1 : 0;
   }
  ( group.addVar( "LagBFunction_Value" , netCDF::NcDouble() , gs ) ).putVar(
				      { 0 } , { f_max_glob } , val.data() );
  ( group.addVar( "LagBFunction_Convexified" , netCDF::NcByte() , gs ) )
   .putVar(
				      { 0 } , { f_max_glob } , cvx.data() );

  for( Index i = 0 ; i < f_max_glob ; ++i ) {
   if( ! g_pool[ i ].sol )
    continue;

   auto gi = group.addGroup( "LagBFunction_Sol_" + std::to_string( i ) );
   g_pool[ i ].sol->serialize( gi );
   }
  }

 if( ! zLC.empty() ) {
  netCDF::NcDim cn = group.addDim( "LagBFunction_ImpCoeffNum" , zLC.size() );

  auto ncCI = group.addVar( "LagBFunction_ImpCoeffInd" , netCDF::NcInt() ,
			    cn );

  auto ncCV = group.addVar( "LagBFunction_ImpCoeffVal" , netCDF::NcDouble() ,
			    cn );

  for( Index i = 0 ; i < zLC.size() ; ++i ) {
   ncCI.putVar( { i } , zLC[ i ].first );
   ncCV.putVar( { i } , zLC[ i ].second );
   }
  }
 }  // end( LagBFunctionState::serialize )

/*--------------------------------------------------------------------------*/
/*---------------------- End File LagBFunction.cpp -------------------------*/
/*--------------------------------------------------------------------------*/
