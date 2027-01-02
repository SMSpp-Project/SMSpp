/*--------------------------------------------------------------------------*/
/*------------------- File MasterProblemBlock.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the MasterProblemBlock class.
 *
 * MasterProblemBlock generates, on demand, either the primal or the dual
 * form of the master problem of a stabilized method as an SMS++ Block tree,
 * so that any [MILP]Solver can be attached on top of it through a standard
 * BlockSolverConfig. See CreatePrimalMP() and CreateDualMP() for the
 * actual construction of the static Variable, Constraint and Objective.
 *
 * \author Enrico Calandrini \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Enrico Calandrini, Antonio Frangioni, Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "MasterProblemBlock.h"

#include <cstdlib>
#include <cstdio>
#include <iostream>

#include "BendersBFunction.h"
#include "BlockSolverConfig.h"
#include "ColRowSolution.h"
#include "Configuration.h"
#include "DQuadFunction.h"
#include "FRealObjective.h"
#include "LagBFunction.h"
#include "LinearFunction.h"
#include "Modification.h"
#include "PolyhedralFunctionBlock.h"
#include "QuadFunction.h"
#include "Solver.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <utility>

/*--------------------------------------------------------------------------*/
/*-------------------------- NAMESPACE & USING -----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*------------------------------- FUNCTIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

// the rows of a hard component below which find_identical_cut() compares
// them one by one rather than keeping their table [see cut_index]: on a
// small bundle hashing every new and changed row costs more than the few
// comparisons it saves

constexpr std::size_t CutIndexMinRows = 32;

// the hash of a row as it is stored, from seed 1 if it is vertical and 0 if
// it is not, each value combined as by boost::hash_combine(); -0 hashes as
// +0, to which it compares equal

std::size_t row_hash( const std::vector< double > & row , bool is_vert )
{
 std::size_t h = is_vert ? 1 : 0;
 for( const double x : row )
  h ^= std::hash< double >()( x == 0 ? 0.0 : x ) + 0x9e3779b9 + ( h << 6 ) +
       ( h >> 2 );
 return( h );
 }

// a + b = s + e exactly, s the rounded sum [Knuth, TwoSum]

void two_sum( double a , double b , double & s , double & e )
{
 s = a + b;
 const double z = s - a;
 e = ( a - ( s - z ) ) + ( b - z );
 }

// sum_j a_j b_j = hi + lo with the error of the result computed in twice
// the working precision [Ogita, Rump and Oishi 2005, Dot2]: TwoProd by the
// fused multiply-add, TwoSum on the partial sums

void dot2( const std::vector< double > & a , const std::vector< double > & b ,
           double & hi , double & lo )
{
 hi = lo = 0.0;
 const std::size_t n = std::min( a.size() , b.size() );
 for( std::size_t j = 0 ; j < n ; ++j ) {
  const double h = a[ j ] * b[ j ];
  const double r = std::fma( a[ j ] , b[ j ] , - h );
  double e;
  two_sum( hi , h , hi , e );
  lo += e + r;
  }
 }

// the value of the Objective of block and of those of its sub-Block, each
// multiplied by its weight as the Solver of the master multiplies it: the
// product of the weights from block down, that of block included, w being
// the one of its father in the master [see Block::get_objective_weight()].
// The weights are read going down rather than up, since the father of an
// easy inner Block is the master that registered it last, which may not be
// this one

double weighted_objective_value( Block * block , double w = 1 )
{
 if( ! block )
  return( 0 );

 w *= block->get_objective_weight();
 double value = 0;
 if( auto * obj = memo_cast< RealObjective * >( block->get_objective() ) ) {
  obj->compute();
  value += w * obj->value();
  }

 for( auto * sub_block : block->get_nested_Blocks() )
  value += weighted_objective_value( sub_block , w );
 return( value );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/
/*------------------------- FACTORY REGISTRATION ---------------------------*/
/*--------------------------------------------------------------------------*/

SMSpp_insert_in_factory_cpp_1( MasterProblemBlock );

// register MasterProblemBlockSolution to the Solution factory
SMSpp_insert_in_factory_cpp_0( MasterProblemBlockSolution );

/*--------------------------------------------------------------------------*/
/*-------------------- ABSTRACT REPRESENTATION FLAGS -----------------------*/
/*--------------------------------------------------------------------------*/

// Same convention used by PolyhedralFunctionBlock: the low bits are left free
// for representation choices, while these bits track which generated slices
// are already available.
static constexpr char k_mpb_built_var  = 0x04;
static constexpr char k_mpb_built_cnst = 0x08;
static constexpr char k_mpb_built_obj  = 0x10;
static constexpr char k_mpb_built_mask =
 k_mpb_built_var | k_mpb_built_cnst | k_mpb_built_obj;

static char mpb_built_stage( Configuration * cfg )
{
 auto * scfg = dynamic_cast< SimpleConfiguration< int > * >( cfg );
 return( scfg ? char( scfg->f_value & k_mpb_built_mask ) : 0 );
}

template< class T , class Inserter >
static void append_indexed_group( std::list< T > & additions ,
                                  std::vector< T * > & index ,
                                  Inserter && insert )
{
 if( additions.empty() )
  return;

 // Reserve both vectors before publishing anything to the Block. The
 // pointers remain valid after the list splice performed by the SMS++ API.
 index.reserve( index.size() + additions.size() );
 std::vector< T * > added;
 added.reserve( additions.size() );
 for( auto & element : additions )
  added.push_back( & element );

 insert( additions );
 index.insert( index.end() , added.begin() , added.end() );
}

/*--------------------------------------------------------------------------*/
/*----------------------- CLEAR / REINITIALIZE -----------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::clear()
{
 // Drop the links while the borrowed size variables and Var_lambda still
 // exist; the easy inner Blocks remain owned by their Function Blocks.
 EasySizeCns.clear();
 EasySizeVars.clear();

 // the hosted Block, as the easy ones below, is only registered
 unhost_Block();

 // Easy-component inner Blocks are only registered, not owned, by MPB. Remove
 // each registration and give the inner Block back the father it had when
 // it was registered before dropping the bookkeeping. Each pointer
 // deliberately remains in its owner's v_Block throughout the period in
 // which MPB is its father.
 const auto num_registered =
  std::min( EasyCmps_Father.size() , EasyCmps_SB.size() );
 for( Index i = 0 ; i < num_registered ; ++i ) {
  auto * father = EasyCmps_Father[ i ];
  auto * inner = EasyCmps_SB[ i ];
  if( ! inner )
   continue;

  // the father changes under the lock [see configure()]
  BlockLock lck( inner , this );

  auto it = std::find( v_Block.begin() , v_Block.end() , inner );
  if( it != v_Block.end() )
   v_Block.erase( it );

  if( inner->get_f_Block() != this ) {
   // the master problem of another Solver has registered inner after this
   // one, and passes the Modification of inner to the father it found,
   // i.e., to this one or to one registered in between: the one that
   // passes them to this one has to pass them to its father instead
   for( auto * b = inner->get_f_Block() ; b ; ) {
    auto * mpb = memo_cast< MasterProblemBlock * >( b );
    if( ! mpb )
     break;
    auto jt = std::find( mpb->EasyCmps_SB.begin() , mpb->EasyCmps_SB.end() ,
                         inner );
    if( jt == mpb->EasyCmps_SB.end() )
     break;
    auto & next = mpb->EasyCmps_Father[ std::distance(
                                         mpb->EasyCmps_SB.begin() , jt ) ];
    if( next == this ) {
     next = father;
     break;
     }
    b = next;
    }
   continue;
   }

  // Drop the listener inherited from MPB, or set when a copy of it was in
  // the master [see mirror_easy()], then establish the one inherited from
  // the father (if any). A Solver registered directly on inner keeps
  // anyone_there() true independently of these inherited flags.
  if( anyone_there() || ( ( i < EasyMirror.size() ) && EasyMirror[ i ] ) )
   inner->anyone_there( false );
  inner->set_f_Block( father );
  if( father && father->anyone_there() )
   inner->anyone_there( true );
  }

 // The copies of the easy inner Blocks [see EasyMirror] go as the Block of
 // the hard components below
 for( auto * mirror : EasyMirror ) {
  if( ! mirror )
   continue;
  auto it = std::find( v_Block.begin() , v_Block.end() , mirror );
  if( it != v_Block.end() )
   v_Block.erase( it );
  v_stale_hard.push_back( mirror );
  }
 EasyMirror.clear();

 // The PolyhedralFunctionBlock of the hard components are allocated here
 // [see CreatePrimalMP() / CreateDualMP()], so they go with the rest. They
 // leave v_Block now and are handed to v_stale_hard at the end of the
 // method, the destructor being the only place that can release them
 // [see v_stale_hard]. Forgetting the pointers
 // alone would leave the Block in the master, where the next
 // CreateEmptyMP() adds the new ones beside them: the stale ones carry no
 // linearization, and their row sum_i theta^k_i + gamma^k = lambda, with
 // gamma^k fixed to 0, forces lambda = 0 and makes the master infeasible
 // from the second time it is built on.
 auto stale_hard = HardCmps;
 for( auto * hard : stale_hard ) {
  if( ! hard )
   continue;
  auto it = std::find( v_Block.begin() , v_Block.end() , hard );
  if( it != v_Block.end() )
   v_Block.erase( it );
  }

 // Forget all per-component lookup tables. Easy inner Blocks remain owned by
 // their LagBFunction or BendersBFunction.
 EasyCmps.clear();
 EasyCmps_Father.clear();
 EasyCmps_SB.clear();
 EasyGivenLambda.clear();
 EasyObjVars.clear();
 EasyObjCoeffs.clear();
 HardCmps.clear();

 // absorbed BendersBFunction RowConstraints live as static_constraint
 // on *this* and are owned by the base Block; just drop the bookkeeping
 EasyBBFRows.clear();
 EasyLBFCns.clear();

 // reset every size / structural field
 MaxBSize   = 0;
 MaxSGLen   = 0;
 NumVars    = 0;
 NoTotCmps  = 0;
 NoEasyCmps = 0;
 NoHardCmps = 0;
 DoEasy     = 0;
 IsEasyCmp.clear();
 EasyLocal2Global.clear();
 HardLocal2Global.clear();

 // back to the "default" MP type
 IsPrimal      = false;
 StblType      = kDoublyStabilized;
 HardCmpScaling = 0;
 t_stab        = 1.0;
 f_lev         = 0.0;

 // the data given per coordinate go with the coordinates, so that the next
 // master does not start with them [see set_zeroth_quadratic() and
 // set_integer(), which do nothing if given what they already have]
 f_rho.clear();
 f_integer.clear();
 f_has_integer = false;

 d_obj_idx.clear();
 level_d_idx.clear();
 z_obj_idx.clear();
 s_plus_obj_idx.clear();
 s_minus_obj_idx.clear();
 r_obj_idx     = -1;
 omega_obj_idx = -1;
 easy_obj_idx.clear();
 level_model_obj_idx = -1;
 level_model_obj_num = 0;
 f_dual_level_probe_active = false;
 f_abs_rep = 0;

 // drop the dynamically-sized variable / constraint groups (primal d /
 // v^k / Bounds_v_hard, dual z / CouplingCns); the scalar members
 // (Var_lambda, Var_r, Var_omega, NormalizationCns, LevelCns) keep
 // their default state and are released by their own destructors when
 // *this is destroyed
 // the rows go before the columns they are written on: destroying a
 // Constraint hands its Function back, and the Function tells each Variable
 // it is active in that it is not any more, which the Variable has to be
 // there to hear. The two rows that are members of *this outlive clear(),
 // so they are the ones that have to give their Function up by hand
 CouplingCns.clear();
 Bounds_d_idx.clear();
 Bounds_d.clear();
 Bounds_v_hard.clear();
 LinCns.clear();
 HostCns.clear();
 LBranchCns.clear();
 RevLBranchCns.clear();
 f_lbranch_x_bar.clear();
 f_lc_A.clear();
 f_lc_l.clear();
 f_lc_u.clear();
 NormalizationCns.set_function( nullptr , eNoMod );
 LevelCns.set_function( nullptr , eNoMod );
 // so does the Objective, which is also written on the ColVariable of the
 // easy components, that are not of *this and outlive it: they would keep
 // it among those active in them
 if( auto * obj = memo_cast< FRealObjective * >( get_objective() ) )
  obj->set_function( nullptr , eNoMod );

 Var_d_idx.clear();
 Var_d.clear();
 Var_v_hard.clear();
 Var_z_idx.clear();
 Var_z.clear();
 Var_lambda.is_fixed( false , eNoMod );
 Var_lambda.set_value( 0.0 );
 Var_s_plus_idx.clear();
 Var_s_plus.clear();
 Var_s_minus_idx.clear();
 Var_s_minus.clear();
 Var_mu_plus.clear();
 Var_mu_minus.clear();
 slot_owner.clear();
 slot_local.clear();
 f_raw_alpha.clear();
 local_to_slot.clear();
 cut_index_drop();

 /* The containers are empty now, but the Block still has a group registered
  * for each of them, and those groups view storage that is not there any
  * more. They go too: generate_abstract_variables() and its two fellows
  * register them anew when the master is built again. Without this the
  * groups pile up, one set per rebuild, and what the inner Solver is handed
  * grows a copy of itself every time. */
 reset_static_constraints();
 reset_static_variables();
 reset_dynamic_constraints();
 reset_dynamic_variables();

 // no row, no objective term and no group of the master views them any more,
 // but a Solver registered on the master still holds the Variable of the
 // rows it has loaded, and reads them again when it reloads the problem:
 // the Block of the hard components therefore wait for the destructor
 // [see v_stale_hard]
 v_stale_hard.insert( v_stale_hard.end() , stale_hard.begin() ,
                      stale_hard.end() );

 }  // end( MasterProblemBlock::clear )

/*--------------------------------------------------------------------------*/

FRealObjective * MasterProblemBlock::objective_for_rebuild( void )
{
 if( auto * obj = memo_cast< FRealObjective * >( get_objective() ) )
  return( obj );

 auto * obj = new FRealObjective( this );
 set_objective( obj , eNoMod );
 return( obj );

 }  // end( MasterProblemBlock::objective_for_rebuild )

/*--------------------------------------------------------------------------*/
/*---------------------- MODIFICATION ROUTING ------------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::add_Modification( sp_Mod mod , ChnlName chnl )
{
 // Return the father that the inner Block of the easy-component subtree
 // containing origin had when it was registered: its Function Block, or the
 // master problem of another Solver that registered it before. Walking the
 // father chain finds the inner Block even when the Modification originates
 // in a deeper descendant of it, and even when the inner Block has been
 // registered after this one by another master problem, which then passes
 // the Modification here.
 const auto easy_owner = [ this ]( Block * origin ) -> Block * {
  for( auto * root = origin ; root && root != this ;
       root = root->get_f_Block() ) {
   if( root == f_host )
    return( f_host_father );
   const auto it = std::find( EasyCmps_SB.begin() , EasyCmps_SB.end() ,
                              root );
   if( it != EasyCmps_SB.end() ) {
    const auto i = std::distance( EasyCmps_SB.begin() , it );
    return( i < std::distance( EasyCmps_Father.begin() ,
                               EasyCmps_Father.end() )
            ? EasyCmps_Father[ i ] : nullptr );
    }
   }
  return( nullptr );
  };

 // A group can arrive here when a channel defined below MPB is closed. Keep
 // such a group intact when all its atomic descendants belong to one owner.
 // Empty subgroups do not affect the classification.
 struct OwnerInfo {
  Block * owner = nullptr;
  bool has_origin = false;
  bool homogeneous = true;
  };

 const auto classify = [ & easy_owner ]( auto && self ,
                                         const sp_Mod & current )
                                         -> OwnerInfo {
  if( ! current )
   return( OwnerInfo{} );

  const auto group =
   memo_pointer_cast< GroupModification >( current );
  if( ! group )
   return( OwnerInfo{ easy_owner( current->get_Block() ) ,
                      current->get_Block() != nullptr , true } );

  OwnerInfo result;
  for( const auto & submod : group->sub_Modifications() ) {
   const auto sub = self( self , submod );
   if( ! sub.has_origin )
    continue;
   if( ! sub.homogeneous )
    return( OwnerInfo{ nullptr , true , false } );
   if( ! result.has_origin ) {
    result.owner = sub.owner;
    result.has_origin = true;
    }
   else if( result.owner != sub.owner )
    return( OwnerInfo{ nullptr , true , false } );
   }
  return( result );
  };

 // Notify a homogeneous owner once, preserving GroupModification aggregation.
 // For a mixed group recurse until homogeneous subgroups / atomic
 // Modifications are reached. The original object is never changed.
 const auto notify_owner = [ & classify ]( auto && self ,
                                           const sp_Mod & current ) -> void {
  const auto info = classify( classify , current );
  if( info.homogeneous ) {
   if( info.owner )
    info.owner->add_Modification( current );
   return;
   }

  const auto group =
   memo_pointer_cast< GroupModification >( current );
  if( ! group )
   return;
  for( const auto & submod : group->sub_Modifications() )
   self( self , submod );
  };

 notify_owner( notify_owner , mod );

 // An easy inner Block that has a copy in the master is not known to the
 // Solver of the master: its Modification are written in the copy, whose
 // own Modification come here and go on [see EasyMirror]
 if( std::any_of( EasyMirror.begin() , EasyMirror.end() ,
                  []( auto * m ) { return( m != nullptr ); } ) ) {
  mod = forward_to_mirrors( mod , chnl );
  if( ! mod )
   return;
  }

 // Independently preserve the standard master-tree channel and Solver
 // dispatch. In particular, the owner notification above must not consume the
 // original Modification needed by the Solver attached to MPB.
 Block::add_Modification( std::move( mod ) , chnl );

 }  // end( MasterProblemBlock::add_Modification )

/*--------------------------------------------------------------------------*/
/*-------------------------- DIMENSION SETUP -------------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::SetDim( int MxBSz , int NVars ,
                                 int NrFi , int NrFiEasy )
{
 if( ( MxBSz < 0 ) || ( NVars < 0 ) || ( NrFi < 0 ) || ( NrFiEasy < 0 ) ||
     ( NrFiEasy > NrFi ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::SetDim: invalid dimensions" ) );

 // a SetDim() call always starts from a clean slate, since the structure of
 // the master problem may change from one call to the next (different
 // number of components, different number of variables, ...). The actual
 // building of the abstract representation is delegated to a subsequent
 // call to CreateEmptyMP().
 clear();

 MaxBSize   = MxBSz;
 MaxSGLen   = NVars;
 NumVars    = NVars;
 NoTotCmps  = NrFi;
 NoEasyCmps = NrFiEasy;
 NoHardCmps = NrFi - NrFiEasy;

 // by default no component is "easy"; the actual map is established by
 // CreateEmptyMP()
 IsEasyCmp.assign( NoTotCmps , false );

 // reserve the slots for the per-component sub-Blocks; the actual
 // PolyhedralFunctionBlock / easy-cmp Block objects are allocated by
 // CreateEmptyMP() once the formulation is known. The per-hard-cmp LB
 // multipliers gamma^k live inside each PolyhedralFunctionBlock sub-Block
 // (its own f_gamma) and are therefore *not* materialized here.
 EasyCmps.reserve( NoEasyCmps );
 EasyCmps_Father.reserve( NoEasyCmps );
 EasyCmps_SB.reserve( NoEasyCmps );
 EasyLocal2Global.reserve( NoEasyCmps );
 HardCmps.reserve( NoHardCmps );

 // pre-allocate the slot <-> local-row mapping: MaxBSize slots, all
 // initially empty (encoded as -1), and no rows in any hard component
 slot_owner.assign( MaxBSize , -1 );
 slot_local.assign( MaxBSize , -1 );
 f_raw_alpha.assign( MaxBSize , std::numeric_limits< double >::quiet_NaN() );
 local_to_slot.assign( NoHardCmps , std::vector< int >() );
 cut_index_drop();

 // per-hard-component cache of F_k( x_bar ); default 0 until the
 // caller feeds the actual reference values via set_F_at_x_bar
 f_F_at_x_bar.assign( NoHardCmps , 0.0 );

 // gradient of the linear 0-th component; default 0 until the caller
 // installs the actual coefficients via set_linear_part()
 f_linear_part.assign( NumVars , 0.0 );

 // The initial master is built around the zero stability centre. Keeping
 // the correctly-sized vector from the start also lets the first
 // set_reference() translate cuts that were inserted before F(x_bar) became
 // known, instead of mistaking that update for an uninitialised reference.
 f_x_bar.assign( NumVars , 0.0 );

 // and the lazy reference starts there too, at the first set_reference()
 f_x_ref.clear();

 // the box of the previous master, possibly of another size, does not
 // apply to this one: empty, it is the infinite box until set_box()
 f_L.clear();
 f_U.clear();

 // per-hard-component cache of the raw native lower bound LB^k;
 // -INFshift = "no bound" by default until set_LB() is called
 f_LB_raw.assign( NoHardCmps , - Inf< double >() );

 }  // end( MasterProblemBlock::SetDim )

/*--------------------------------------------------------------------------*/
/*--------------------------- SOLVER REGISTRATION --------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::register_Solver( std::string && solv_cfg_filename )
{
 // no default backend is hard-wired into MasterProblemBlock: the choice of
 // the actual [MILP]Solver must always be expressed by the caller through
 // a BlockSolverConfig and resolved by the SMS++ Solver factory
 if( solv_cfg_filename.empty() )
  throw( std::invalid_argument(
       "MasterProblemBlock::register_Solver: empty configuration filename; a "
       "BlockSolverConfig is required to attach a Solver to the "
       "MasterProblemBlock" ) );

 auto cfg = Configuration::deserialize( solv_cfg_filename );
 auto MPBSC = dynamic_cast< BlockSolverConfig * >( cfg );
 if( ! MPBSC ) {
  delete cfg;
  throw( std::invalid_argument(
       "MasterProblemBlock::register_Solver: the provided Configuration "
       "file is not a BlockSolverConfig" ) );
  }

 // forward the exclusion list (if any) as the second argument of apply():
 // BlockSolverConfig::apply will install it on the freshly-created Solver
 // via Solver::set_excluded_blocks() BEFORE registering it to *this*, so
 // load_problem() already sees the right exclusion set
 const std::unordered_set< Block * > * ignored = f_ignored_blocks.empty()
                                            ? nullptr : & f_ignored_blocks;
 MPBSC->apply( this , ignored );
 MPBSC->clear();
 delete MPBSC;

 // and the Objective of the hosted Block, if any, is not of the MP
 if( f_host )
  send_exclusions();

 }  // end( MasterProblemBlock::register_Solver )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::register_Solver(
                          std::string && solv_cfg_filename ,
                          std::unordered_set< Block * > && ignored_blocks )
{
 // remember the exclusion list so that register_Solver() and configure()
 // can be called in any order: whichever lands last picks up the list
 // and forwards it to the inner Solver via BlockSolverConfig::apply()
 f_ignored_blocks = std::move( ignored_blocks );
 register_Solver( std::move( solv_cfg_filename ) );

 }  // end( MasterProblemBlock::register_Solver( + ignored_blocks ) )

/*--------------------------------------------------------------------------*/
/*----------------------------- CONFIGURE ----------------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::configure(
                          bool primal ,
                          int max_cuts_per_cmp ,
                          int num_vars ,
                          int num_hard_cmps ,
                          const std::vector< C05Function * > &
                                                            easy_components ,
                          std::unordered_set< Block * > ignored_blocks ,
                          stabilization_type reg ,
                          bool convex ,
                          const std::vector< bool > & is_easy ,
                          int hard_cmp_scaling ,
                          const std::vector< std::vector< Index > > &
                                                          easy_local2global ,
                          const std::vector< std::vector< Index > > &
                                                          hard_local2global )
{
 // - - - sanity checks - - - - - - - - - - - - - - - - - - - - - - - - - -
 if( max_cuts_per_cmp < 0 || num_vars < 0 || num_hard_cmps < 0 )
  throw( std::invalid_argument(
       "MasterProblemBlock::configure: negative size" ) );
 if( hard_cmp_scaling < 0 || hard_cmp_scaling > 3 )
  throw( std::invalid_argument(
       "MasterProblemBlock::configure: hard_cmp_scaling must be between "
       "0 and 3" ) );

 const int n_easy  = int( easy_components.size() );
 const int n_total = num_hard_cmps + n_easy;

 // - - - sizes / form / stabilisation - - - - - - - - - - - - - - - - - - -
 // SetDim() starts from a clean slate (it calls clear()) and re-initialises
 // MaxBSize / NumVars / NoTotCmps / NoEasyCmps / NoHardCmps
 SetDim( max_cuts_per_cmp , num_vars , n_total , n_easy );
 EasyLBFCns.resize( n_total );

 // record the per-global-k easy/hard flag so the per-cmp getters
 // (get_FiBLambda, get_aggregated_alpha, ...) can dispatch the EASY
 // branch. SetDim() above already initialised IsEasyCmp to all-false;
 // we overwrite it here when the caller supplies a flag vector of the
 // right size. The default empty vector gives the all-hard behaviour,
 // for callers that do not keep such a flag vector
 if( ! is_easy.empty() && int( is_easy.size() ) == n_total ){
  IsEasyCmp = is_easy;
  EasyLocal2Global = easy_local2global;
 }

 // the supports of the hard components, without the Inf< Index >() that
 // may end them; all full ones are the same as none
 if( ! hard_local2global.empty() ) {
  if( int( hard_local2global.size() ) != num_hard_cmps )
   throw( std::invalid_argument( "MasterProblemBlock::configure: "
                                 "hard_local2global has not one entry per "
                                 "hard component" ) );
  HardLocal2Global = hard_local2global;
  bool all_full = true;
  std::vector< bool > in( num_vars );
  for( auto & map : HardLocal2Global ) {
   if( ( ! map.empty() ) && ( map.back() == Inf< Index >() ) )
    map.pop_back();
   in.assign( num_vars , false );
   for( auto j : map ) {
    if( ( j >= Index( num_vars ) ) || in[ j ] )
     throw( std::invalid_argument( "MasterProblemBlock::configure: a "
                                   "support in hard_local2global has an "
                                   "index out of [ 0 , num_vars ) or twice"
                                   ) );
    in[ j ] = true;
    }
   // a full support in another order is not the identity
   for( std::size_t i = 0 ; all_full && ( i < map.size() ) ; ++i )
    if( map[ i ] != Index( i ) )
     all_full = false;
   if( int( map.size() ) != num_vars )
    all_full = false;
   }
  if( all_full )
   HardLocal2Global.clear();
  }

 IsPrimal = primal;
 IsConvex = convex;
 StblType = reg;
 HardCmpScaling = hard_cmp_scaling;

 // - - - dispatch each easy component into the master - - - - - - - - - - -
 // The MP-side embedding of an easy component is asymmetric on two axes:
 //
 //   axis 1: kind of C05Function (LagBFunction vs BendersBFunction);
 //   axis 2: form of the master problem (primal vs dual).
 //
 // Only two of the four combinations have a "natural" closed-form
 // embedding that does not require dualizing a Block:
 //
 //  - LagBFunction in the *dual* MP: take the inner Block (the primal of
 //    the dualized problem) and the linear map A coupling its variables
 //    to the LagBFunction's active y. The coupling is absorbed into the
 //    z-row equations of the dual MP via set_conjugate_constraint().
 //
 //  - BendersBFunction in the *primal* MP: the inner Block carries the
 //    fixed-rhs constraints  g_i( y ) [<=, =, >=] bar{d}_i. The embedding
 //    requires relaxing those constraints in the inner Block and
 //    re-installing them in the master as  g_i( y ) [<=, =, >=] ( A x +
 //    b )_i, where x are the active variables of the BendersBFunction
 //    and A, b come from get_A() / get_b(). This step requires casting
 //    g_i to a concrete Function type (LinearFunction, DQuadFunction,
 //    QuadFunction) and so is type-specific.
 //
 // The other two combinations (LagBFunction in primal, BendersBFunction
 // in dual) would require an explicit Block dualization, which is not
 // currently available in SMS++; they are reported as "unsupported".
 // Any C05Function type other than LagBFunction / BendersBFunction (for
 // instance a PolyhedralFunction, which is a hard component by design)
 // is also reported as "unsupported": such a component should never be
 // marked easy.
 int next_global_easy = 0;
 for( int k = 0 ; k < n_easy ; ++k ) {
  if( int( is_easy.size() ) == n_total ) {
   while( next_global_easy < n_total && ! is_easy[ next_global_easy ] )
    ++next_global_easy;
   if( next_global_easy >= n_total )
    throw( std::invalid_argument(
         "MasterProblemBlock::configure: inconsistent easy-component "
         "flags" ) );
   ++next_global_easy;
   }

  auto * c05 = easy_components[ k ];
  if( ! c05 )
   throw( std::invalid_argument(
        "MasterProblemBlock::configure: easy component " +
        std::to_string( k ) + " has a null C05Function" ) );

  if( auto * lbf = memo_cast< LagBFunction * >( c05 ) ) {
   if( primal )
    throw( std::invalid_argument(
         "MasterProblemBlock::configure: easy component " +
         std::to_string( k ) + " is a LagBFunction in the primal MP; "
         "this requires explicit dualization of the inner Block, which "
         "is not currently available in SMS++" ) );
   auto * inner = lbf->get_inner_block();
   if( ! inner )
    throw( std::invalid_argument(
         "MasterProblemBlock::configure: easy component " +
         std::to_string( k ) + " is a LagBFunction with no inner Block" ) );

   // The inner Block owns its scaling representation. During dual
   // generation, the size variable it owns is linked to Var_lambda, or it
   // is given Var_lambda itself; if one easy Block takes neither, lambda
   // stays fixed to 1.

   // Register inner in the MPB tree and make MPB its father, but deliberately
   // keep the pointer in LagBFunction::v_Block. This lets the master Solver
   // see the inner model and makes inner Modification propagate through MPB
   // while LagBFunction retains ownership and direct access to its inner
   // Block. The father inner has now is recorded, and add_Modification()
   // passes it the Modification: it is LagBFunction, or the master problem
   // of another Solver that has registered inner before, which then passes
   // them to its own recorded father, so that each master Solver sees them.
   // The father of inner is written under its lock, as it is read by
   // add_Modification() of whoever changes inner in another thread, who
   // owns it meanwhile: if lck fails, inner is held in this thread
   // already, e.g., read_lock()-ed by the Solver of the master, and no
   // other thread can be changing it
   BlockLock lck( inner , this );
   auto * father = inner->get_f_Block();
   const bool father_was_listening = father && father->anyone_there();
   if( father_was_listening )
    inner->anyone_there( false );
   add_nested_Block( inner );
   if( father_was_listening )
    inner->anyone_there( true );

   EasyCmps.push_back( lbf );
   EasyCmps_Father.push_back( father );
   EasyCmps_SB.push_back( inner );
   continue;
   }

  if( auto * bbf = memo_cast< BendersBFunction * >( c05 ) ) {
   if( ! primal )
    throw( std::invalid_argument(
         "MasterProblemBlock::configure: easy component " +
         std::to_string( k ) + " is a BendersBFunction in the dual MP; "
         "this requires explicit dualization of the inner Block, which "
         "is not currently available in SMS++" ) );
   auto * inner = bbf->get_inner_block();
   if( ! inner )
    throw( std::invalid_argument(
         "MasterProblemBlock::configure: easy component " +
         std::to_string( k ) +
         " is a BendersBFunction with no inner Block" ) );
   absorb_BBF_into_primal_MP( bbf );

   // As for LagBFunction, register inner in the MPB tree without removing it
   // from BendersBFunction::v_Block. BendersBFunction retains ownership and
   // direct access while inner Modifications propagate through MPB to the
   // father inner had, BendersBFunction or another master problem.
   // the father changes under the lock [see configure()]
   BlockLock lck( inner , this );
   auto * father = inner->get_f_Block();
   const bool father_was_listening = father && father->anyone_there();
   if( father_was_listening )
    inner->anyone_there( false );
   add_nested_Block( inner );
   if( father_was_listening )
    inner->anyone_there( true );

   EasyCmps_Father.push_back( father );
   EasyCmps_SB.push_back( inner );
   continue;
   }

  throw( std::invalid_argument(
       "MasterProblemBlock::configure: easy component " +
       std::to_string( k ) + " has an unsupported C05Function type; "
       "supported are LagBFunction (in the dual MP) and "
       "BendersBFunction (in the primal MP)" ) );
  }

 for( int k = 0 ; k < n_total ; ++k )
  if( ! EasyLBFCns[ k ].empty() )
   add_static_constraint( EasyLBFCns[ k ] ,
                          "MPB_LBF_easy_" + std::to_string( k ) );

 // - - - stash ignored sub-Blocks until a Solver is registered - - - - - -
 // configure() and register_Solver() can be called in any order; whichever
 // lands last forwards the set to the inner Solver via
 // Solver::set_excluded_blocks(). If a Solver is already attached, we
 // refresh its exclusion list directly here (any subsequent reload of the
 // model picks it up)
 f_ignored_blocks = std::move( ignored_blocks );
 if( ! f_ignored_blocks.empty() && ! get_registered_solvers().empty() )
  get_registered_solvers().front()->set_excluded_blocks( & f_ignored_blocks );

 // - - - build the static MP - - - - - - - - - - - - - - - - - - - - - - -
 // CreatePrimalMP / CreateDualMP populate the static abstract
 // representation of the master (the variables d / z / r / omega / v^k,
 // the coupling rows and the master Objective) according to the chosen
 // form; the per-hard-component PolyhedralFunctionBlock sub-Blocks are
 // allocated here and the caller then feeds the linearizations into
 // them through add_cut(), which issues the Modification
 if( IsPrimal )
  CreatePrimalMP( StblType );
 else
  CreateDualMP( StblType );

 // - - - alert attached Solvers that the Block has been (re)built - - - - -
 // configure() is typically called *after* register_Solver(), which means
 // the inner Solver was attached to an empty Block and load_problem()
 // saw 0 variables / 0 rows. add_static_variable / add_static_constraint
 // do NOT emit any Modification, so the only way to force a full reload
 // from the inner Solver is the "nuclear option": an NBModification on
 // this Block, which process_modifications() will translate into a fresh
 // load_problem() call
 if( anyone_there() )
  add_Modification( std::make_shared< NBModification >( this ) );

 }  // end( MasterProblemBlock::configure )

/*--------------------------------------------------------------------------*/
/*-------------------------- CREATE EMPTY MP -------------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::CreateEmptyMP( stabilization_type Stbl , int NoCmps ,
                                        int DoEasyCmp , int NoEasy ,
                                        std::vector< bool > IsEasy )
{
 // SetDim() must have been called first with consistent values
 if( ( NoCmps != NoTotCmps ) || ( NoEasy != NoEasyCmps ) ||
     ( int( IsEasy.size() ) != NoCmps ) )
  throw( std::logic_error(
       "MasterProblemBlock::CreateEmptyMP: dimensions inconsistent "
       "with the last SetDim() call" ) );

 StblType  = Stbl;
 DoEasy    = DoEasyCmp;
 f_use_easy_size = ! ( DoEasy & 8 );
 f_use_easy_mirror = DoEasy & 16;
 IsEasyCmp = std::move( IsEasy );

 // the dual form is the only viable choice as soon as there is at least
 // one "easy" component to be inserted as-is; otherwise the primal form
 // is preferred since it directly minimizes on the step d, which is the
 // natural variable space of a stabilized method
 IsPrimal = ( NoEasyCmps == 0 );

 if( IsPrimal )
  CreatePrimalMP( StblType );
 else
  CreateDualMP( StblType );

 }  // end( MasterProblemBlock::CreateEmptyMP )

/*--------------------------------------------------------------------------*/
/*------------------ Abstract representation methods------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::generate_abstract_variables( Configuration * stvv )
{
 Configuration * cfg = stvv;
 if( ( ! cfg ) && f_BlockConfig )
  cfg = f_BlockConfig->f_static_variables_Configuration;
 f_abs_rep |= mpb_built_stage( cfg );

 if( f_abs_rep & k_mpb_built_var )
  return;

 if( IsPrimal )
  generate_primal_abstract_variables();
 else
  generate_dual_abstract_variables();

 f_abs_rep |= k_mpb_built_var;
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::generate_abstract_constraints( Configuration * stcc )
{
 Configuration * cfg = stcc;
 if( ( ! cfg ) && f_BlockConfig )
  cfg = f_BlockConfig->f_static_constraints_Configuration;
 f_abs_rep |= mpb_built_stage( cfg );

 if( f_abs_rep & k_mpb_built_cnst )
  return;

 if( ! ( f_abs_rep & k_mpb_built_var ) )
  throw( std::logic_error(
       "MasterProblemBlock::generate_abstract_constraints: variables "
       "must be generated first" ) );

 if( IsPrimal )
  generate_primal_abstract_constraints();
 else
  generate_dual_abstract_constraints();

 f_abs_rep |= k_mpb_built_cnst;

 add_dual_linear_constraints( eNoMod );
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::generate_objective( Configuration * objc )
{
 Configuration * cfg = objc;
 if( ( ! cfg ) && f_BlockConfig )
  cfg = f_BlockConfig->f_objective_Configuration;
 f_abs_rep |= mpb_built_stage( cfg );

 if( f_abs_rep & k_mpb_built_obj )
  return;

 if( ! ( f_abs_rep & k_mpb_built_var ) )
  throw( std::logic_error(
       "MasterProblemBlock::generate_objective: variables must be "
       "generated first" ) );

 if( IsPrimal )
  generate_primal_objective();
 else
  generate_dual_objective();

 f_abs_rep |= k_mpb_built_obj;

 add_dual_linear_constraints( eNoMod );
}

/*--------------------------------------------------------------------------*/
/*------------------------------ PRIMAL MP ---------------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::CreatePrimalMP( stabilization_type Stbl )
{
 // kUpperLower is a reserved enumerator of stabilization_type; kNone is
 // the trust region with an infinite radius [see has_trust_region()]
 if( Stbl == kUpperLower )
  throw( std::logic_error(
       "MasterProblemBlock::CreatePrimalMP: stabilization type " +
       std::to_string( int( Stbl ) ) +
       " is reserved but not yet implemented" ) );

 // a quadratic 0-th component given before is not carried by the level
 // row [see set_zeroth_quadratic()]
 if( ( ( Stbl == kLevel ) || ( Stbl == kDoublyStabilized ) ) &&
     std::any_of( f_rho.begin() , f_rho.end() ,
                  []( double r ) { return( r > 0 ); } ) )
  throw( std::logic_error(
       "MasterProblemBlock::CreatePrimalMP: the level row is linear in the "
       "model, hence it cannot carry the quadratic 0-th component" ) );

 StblType = Stbl;
 IsPrimal = true;
 f_dual_level_probe_active = false;

 // ---- one PolyhedralFunctionBlock sub-Block per "hard" component ---------
 //
 // The PFB is wired in its *linearized primal* representation (rep == 1).
 // Each PFB's variables are bound to Var_d. In raw form these are the
 // absolute x variables; in translated form they are the step d.
 // We do NOT call set_lambda() here: that is dual-form specific
 // and would introduce an extra slack in the normalization of the model;
 // the linearized-primal rep does not have a lambda at all (no dual
 // normalization row).
 //
 // The PolyhedralFunction has no rows here: the caller feeds rows
 // (g, alpha) into each f_polyf through add_cut() as new linearizations
 // are produced

 HardCmps.clear();
 HardCmps.reserve( NoHardCmps );
 cut_index_drop();
 // PFB stvv bits 2 and 3 enable local and global scaling, respectively.
 // Keep bit 0 set so this remains the linearized-primal representation:
 // no scaling / local / global / both map to 1 / 5 / 9 / 13.
 const int scaling_cfg = ( ( HardCmpScaling & 1 ) ? 4 : 0 ) |
                         ( ( HardCmpScaling & 2 ) ? 8 : 0 );

 // PFB stvv bit 4 disables the objective function. This is needed in the
 // pure level case because the model terms are managed by the root
 // objective during the one-shot proximal probe.
 const int built_obj_cfg = ( Stbl == kLevel ) ? 0x10 : 0;

 const SimpleConfiguration< int > rep_lin_primal( 1 | scaling_cfg |
                                   built_obj_cfg );
 for( int k = 0 ; k < NoHardCmps ; ++k ) {
  auto * pfb = new PolyhedralFunctionBlock( this );

  /* Even tough in this phase we are creating the physical representation
   * of the MP, we already call the method for generating the abstract
   * variables of each PFB. This is needed because currently SMS++ writes
   * solution vectors inside the Block variables, which therefore should be
   * initialized. Hopefully, this will go away someday. */
  pfb->generate_abstract_variables(
            const_cast< SimpleConfiguration< int > * >( & rep_lin_primal ) );

  HardCmps.push_back( pfb );
  add_nested_Block( pfb );
  }

 // bookkeeping fields: Bounds_v_hard / Var_v_hard are *unused* in this
 // refactor; we keep them clean so the dual MP code path (which still
 // owns them) stays unaffected
 Bounds_v_hard.clear();
 Var_v_hard.clear();

 }  // end( MasterProblemBlock::CreatePrimalMP )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::generate_primal_abstract_variables( void )
{
 // ---- static Variable: the step d ---------------------------------------
 //
 // NOTE: The epigraph variable v^k of each hard component is NOT a static
 // master-side ColVariable here: it is the f_v of the per-component
 // PolyhedralFunctionBlock allocated below in the linearized-primal
 // representation (is_linearized() == true). The PFB also owns:
 //  - its f_bcv box constraint on f_v (loaded with the PolyhedralFunction
 //    global LB / UB)
 //  - its f_const dynamic FRowConstraint group, holding the
 //    v_k >= a_i^k . d + b_i^k cuts as they are pushed by
 //    PolyhedralFunction::add_row (i.e. by MasterProblemBlock::add_cut
 //    on this side); the cuts share the master-side Var_d as the
 //    "x" variables of the PolyhedralFunction.

 Var_d.clear();
 Var_d_idx.clear();
 // Register the empty group first: all insertions then follow the same
 // SMS++ dynamic-group path, including the initial construction.
 add_dynamic_variable( Var_d , f_v2_form ? "MPB_x" : "MPB_d" );
 std::list< ColVariable > new_d( NumVars );

 // the integer coordinates [see set_integer()], only there in raw form
 if( f_has_integer && ( int( f_integer.size() ) == NumVars ) ) {
  auto it = new_d.begin();
  for( int j = 0 ; j < NumVars ; ++j , ++it )
   if( f_integer[ j ] )
    it->is_integer( true , eNoMod );
  }

 append_indexed_group( new_d , Var_d_idx , [ this ]( auto & additions ) {
  add_dynamic_variables( Var_d , additions , eNoMod );
  } );


 // Now handle each hard component
 for( int k = 0 ; k < NoHardCmps ; ++k ) {
  auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );

  // wire the "x" variables of f_polyf to the master-side Var_d, so every
  // cut v_k >= a . d + b pushed via add_row lands on the right columns
  PolyhedralFunction::VarVector vv;
  vv.reserve( hard_size( k ) );
  for( Index i = 0 ; i < hard_size( k ) ; ++i )
   vv.push_back( Var_d_idx[ hard_glob( k , i ) ] );
  pfb->get_PolyhedralFunction().set_variables( std::move( vv ) );

  // abstract variables have already been generated in the CreatePrimal method
 }

}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::generate_primal_abstract_constraints( void )
{
 // Initialize the possible bounds on the step d
 Bounds_d.clear();
 Bounds_d_idx.clear();
 // As for Var_d, register the group before inserting its initial elements.
 add_dynamic_constraint( Bounds_d , "MPB_box" );
 std::list< BoxConstraint > new_bounds( NumVars );
 int j = 0;
 for( auto & bound : new_bounds ) {
  bound.set_variable( Var_d_idx[ j ] , eNoMod );

  // set_box() can be called before the abstract constraints are generated.
  // Materialize its cached bounds now, since a later identical set_box()
  // call correctly returns without refreshing the abstract representation.
  double lhs , rhs;
  primal_box( Index( j ) , lhs , rhs );

  bound.set_lhs( lhs , eNoMod );
  bound.set_rhs( rhs , eNoMod );
  ++j;
  }
 append_indexed_group( new_bounds , Bounds_d_idx ,
                       [ this ]( auto & additions ) {
  add_dynamic_constraints( Bounds_d , additions , eNoMod );
  } );

 // the local branching on the binary coordinates [see set_local_branching()]
 LBranchCns.clear();
 RevLBranchCns.clear();
 f_lbranch_x_bar.clear();
 add_dynamic_constraint( LBranchCns , "MPB_lbranch" );
 add_dynamic_constraint( RevLBranchCns , "MPB_rev_lbranch" );
 refresh_local_branching( eNoMod , true );

 // the linear constraints [see set_linear_constraints()]
 LinCns.clear();
 add_dynamic_constraint( LinCns , "MPB_lin" );
 build_linear_constraints( eNoMod );

 // the rows binding the hosted Block [see set_hosted_Block()]
 HostCns.clear();
 add_dynamic_constraint( HostCns , "MPB_host" );
 build_host_constraints( eNoMod );

 // Now handle each hard component
 for( int k = 0 ; k < NoHardCmps ; ++k ) {
  auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );

  // ensure f_polyf has NO global lower bound (for the default convex
  // case, f_bound defaults to +INF which would translate the linearized
  // primal box-constraint f_bcv to "+INF <= f_v <= +INF" -> infeasible
  // master; we want f_v to be free). modify_bound is called with eNoMod
  // because we are still in setup phase and no Solver is attached yet
  pfb->get_PolyhedralFunction().modify_bound(
                  - Inf< Function::FunctionValue >() , eNoMod );

  // Now generate the abstract constraints of each PFB
  pfb->generate_abstract_constraints();
 }

 // ---- value row LB <= b*d + sum_k v^k <= f_lev ---------------------------
 //
 // The row of the level and of the global lower bound, whatever the
 // stabilization: each side is infinite as long as it is not given [see
 // set_f_lev() and set_global_LB()], and since LB < f_lev at most one of
 // them is active, the sign of the dual value telling which. The first
 // NumVars coefficients are reserved for the linear component b;
 // set_linear_part() refreshes them after construction. The remaining terms
 // reference each PFB's f_v directly via get_v(). LevelCns is a master-side
 // static FRowConstraint so the inner Solver picks it up.

 if( NoHardCmps > 0 ) {
  LinearFunction::v_coeff_pair lvl_terms;
  lvl_terms.reserve( NumVars + NoHardCmps );
  level_d_idx.clear();
  level_d_idx.reserve( NumVars );
  for( int j = 0 ; j < NumVars ; ++j ) {
   const double coeff = ( j < int( f_linear_part.size() ) )
                        ? f_linear_part[ j ] : 0.0;
   level_d_idx.push_back( int( lvl_terms.size() ) );
   lvl_terms.emplace_back( Var_d_idx[ j ] , coeff );
   }

  for( int k = 0 ; k < NoHardCmps ; ++k ) {
   auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
   if( pfb )
    lvl_terms.emplace_back( pfb->get_v() , 1.0 );
   }

  const bool uses_level =
   ( StblType == kLevel || StblType == kDoublyStabilized );
  LevelCns.set_lhs( std::isfinite( f_global_LB_xbar ) ?
                    f_global_LB_xbar - f_C : - Inf< double >() , eNoMod );
  LevelCns.set_rhs( uses_level ? f_lev : Inf< double >() , eNoMod );
  LevelCns.set_function(
     new LinearFunction( std::move( lvl_terms ) ) , eNoMod );
  add_static_constraint( LevelCns , "MPB_level" );
  }

 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::generate_primal_objective( void )
{
 // Generate the objective of each hard component
 for( int k = 0 ; k < NoHardCmps ; ++k ) {
  auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );

  pfb->generate_objective();
 }

 // ---- Objective ---------------------------------------------------------
 //
 // kProximal / kDoublyStabilized:
 //   translated: min b*d + sum_k f_v[k] + (1/(2t)) ||d||^2
 //   raw:        min b*x + sum_k f_v[k] + (1/(2t)) ||x-x_bar||^2
 //
 // kLevel:
 //   first non-empty solve:
 //     translated: min b*d + sum_k f_v[k] + (1/(2t)) ||d||^2
 //     raw:        min b*x + sum_k f_v[k] + (1/(2t)) ||x-x_bar||^2
 //   later solves:
 //     translated: min (1/2) ||d||^2
 //     raw:        min (1/2) ||x-x_bar||^2
 //   subject to the level row b*d + sum_k f_v[k] <= f_lev
 //
 // Each hard PolyhedralFunctionBlock contributes +f_v[k] through its own
 // Objective in the SMS++ objective scan, except in pure kLevel where that
 // nested Objective is suppressed. The one-shot proximal probe therefore
 // places the f_v[k] terms in the root Objective, then removes them.

 // the pure level starts from the proximal probe, whose model terms come
 // right after those of the coordinates
 level_model_obj_idx = ( StblType == kLevel ) ? NumVars : -1;
 level_model_obj_num = 0;
 const bool level_probe = has_initial_level_objective();

 DQuadFunction::v_coeff_triple triples;
 triples.reserve( NumVars + ( level_probe ? NoHardCmps : 0 ) );
 d_obj_idx.clear();
 d_obj_idx.reserve( NumVars );

 for( int i = 0 ; i < NumVars ; ++i ) {
  const auto [ lin , quad ] = primal_objective_term( Index( i ) );
  d_obj_idx.push_back( i );
  triples.emplace_back( Var_d_idx[ i ] , lin , quad );
  }

 if( level_probe )
  for( int k = 0 ; k < NoHardCmps ; ++k ) {
   auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
   if( pfb ) {
    triples.emplace_back( pfb->get_v() , 1.0 , 0.0 );
    ++level_model_obj_num;
    }
   }

 // Keep the root Function dynamically extensible even when it is initially
 // empty (NumVars == 0 and there is no level-probe term).
 auto * obj = objective_for_rebuild();
 obj->set_function( new DQuadFunction( std::move( triples ) ) , eNoMod );
 obj->set_sense( Objective::eMin , eNoMod );
}

/*--------------------------------------------------------------------------*/
/*------------------------------ DUAL MP -----------------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::CreateDualMP( stabilization_type Stbl )
{
 // kUpperLower is a reserved enumerator with no implementation yet.
 // kTrustRegion is handled below, its radius only moving the sides of the
 // box [see primal_box()], and kNone is the trust region with an infinite
 // radius [see has_trust_region()], i.e., the box [ L , U ] only.
 if( Stbl == kUpperLower )
  throw( std::logic_error(
       "MasterProblemBlock::CreateDualMP: stabilization type " +
       std::to_string( int( Stbl ) ) +
       " is reserved but not yet implemented" ) );

 StblType = Stbl;
 IsPrimal = false;
 if( has_trust_region() )  // no lazy reference [see set_xref_tol()]
  f_xref_tol = 0.0;
 // Pure level starts with the same proximal seed used by the primal form. The
 // flag is cleared by remove_initial_level_objective() once a level is known.
 f_dual_level_probe_active = ( Stbl == kLevel );

 // ---- one PolyhedralFunctionBlock sub-Block per "hard" component ---------
 //
 // The PFB is wired in its *linearised dual* representation (rep == 3):
 //
 //  - f_gamma >= 0 is the per-component LB^k multiplier;
 //  - f_theta (dynamic) is the list of theta^k_i multipliers of the cuts;
 //  - the per-PFB normalization row sum_i theta^k_i + gamma^k = 1 is
 //    later augmented with the master-side lambda via set_lambda(), so
 //    that it becomes sum_i theta^k_i + gamma^k - lambda = 0, i.e., the
 //    paper's normalization sum_i theta^k_i + gamma^k = lambda;
 //  - the per-PFB Objective contributes sum_i theta^k_i * b^k_i +
 //    gamma^k * LB^k (the latter is 0 unless f_polyf carries an explicit
 //    lower bound), which is precisely the per-component piece of the
 //    dual objective in (D);
 //  - the per-PFB contribution to the master-side z coupling rows is
 //    installed via set_conjugate_constraint(CouplingCns), which augments
 //    every CouplingCns[j] with the terms +theta^k_i * a^k_{i,j}.
 //
 // The PolyhedralFunction has no rows here: the caller feeds rows
 // (g, alpha) into each f_polyf through add_cut() as new linearizations
 // are produced.

 HardCmps.clear();
 HardCmps.reserve( NoHardCmps );
 cut_index_drop();
 // Keep bits 0 and 1 set so this remains the linearized-dual
 // representation: no scaling / local / global / both map to 3 / 7 / 11 / 15.
 const int scaling_cfg = ( ( HardCmpScaling & 1 ) ? 4 : 0 ) |
                         ( ( HardCmpScaling & 2 ) ? 8 : 0 );
 const SimpleConfiguration< int > rep_dual( 3 | scaling_cfg );

 for( int k = 0 ; k < NoHardCmps ; ++k ) {
  auto * pfb = new PolyhedralFunctionBlock( this );

  // Align the PFB's PolyhedralFunction sense to IsConvex so that
  // generate_objective() emits the same eMin/eMax of the surrounding
  // master MP and of any easy sub-Block grafted under *this* by the
  // configure() dispatch. Specifically (cf. PolyhedralFunctionBlock.cpp:215
  // — `dual_min = !convex`):
  //  - C05Function convex  ⇒ master MP is min ⇒ PFB needs eMin
  //                          ⇒ PolyhedralFunction must be "concave"
  //  - C05Function concave ⇒ master MP is max ⇒ PFB needs eMax
  //                          ⇒ PolyhedralFunction stays "convex" (default)
  pfb->get_PolyhedralFunction().set_is_convex( ! IsConvex , eNoMod );

  /* Even tough in this phase we are creating the physical representation
   * of the MP, we already call the method for generating the abstract
   * variables of each PFB. This is needed because currently SMS++ writes
   * solution vectors inside the Block variables, which therefore should be
   * initialized. Hopefully, this will go away someday. */
  pfb->generate_abstract_variables(
               const_cast< SimpleConfiguration< int > * >( & rep_dual ) );

  HardCmps.push_back( pfb );
  add_nested_Block( pfb );
  }

 }  // end( MasterProblemBlock::CreateDualMP )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::generate_dual_abstract_variables( void )
{
 // ---- static dual multipliers: lambda (global), r, omega -----------------
 //
 // lambda is the *single* global non-negative multiplier paired with the
 // model-value equation
 //
 //     v = d b + sum_E pi^k e^k + sum_H v_x^k
 //
 // of the lower model and the stationarity condition (ii) at
 //
 //     v_x^k: lambda = sum_i theta^k_i + gamma^k for every k in H.
 //
 // Hence the same lambda enters the simplex (= normalization) row of *every*
 // hard component PFB sub-Block with coefficient -1 and right-hand side 0
 // (cf. PolyhedralFunctionBlock::set_lambda, called below with a single
 // shared pointer), so each per-PFB row reads
 //
 //     sum_i theta^k_i + gamma^k = lambda.
 //
 // r is the non-negative multiplier of the global lower bound v >= LB;
 // omega is the non-negative multiplier of the level row Lvl >= v,
 // live only under #kLevel / #kDoublyStabilized. The master-side
 // stationarity at v then reads
 //
 //     lambda + r - omega = 1      (proximal / doubly stabilized)
 //     lambda + r - omega = 0      (pure level)
 //
 // The corresponding row becomes the single static "normalization" constraint
 // installed below; the per-PFB rows are owned by the PFB sub-Blocks
 // themselves.
 //
 // An easy component is scaled by lambda either through a size variable
 // tau_k its inner Block owns, linked to lambda in
 // generate_dual_abstract_constraints(), or by giving its inner Block
 // lambda itself, which the Block writes into its rows, or else, if asked,
 // by putting in the master a copy of the inner Block sized by lambda [see
 // configure()]. The last two are not tried if the scaling is not wanted.
 // If any easy
 // component is not scaled, keep the unit-mass fallback: lambda = 1, hence
 // r - omega = 0 in proximal / doubly stabilized mode, and r - omega = -1
 // in pure level. The available tau_k are then 1 too, and so is lambda in
 // the rows of the inner Blocks that have taken it. LagBFunction has
 // already generated its inner abstract variables, so the rows exist and
 // are rewritten; the master is reloaded as a whole after configure(),
 // hence no Modification.
 EasySizeVars.clear();
 EasySizeVars.reserve( EasyCmps_SB.size() );
 EasyMirror.assign( EasyCmps_SB.size() , nullptr );
 EasyGivenLambda.assign( EasyCmps_SB.size() , false );
 std::size_t n_scaled = 0;
 for( Index k = 0 ; k < EasyCmps_SB.size() ; ++k ) {
  auto * inner = EasyCmps_SB[ k ];
  if( auto * size_var = inner->get_size_variable() ) {
   auto * tau = memo_cast< ColVariable * >( size_var );
   if( ! tau )
    throw( std::invalid_argument(
         "MasterProblemBlock::generate_dual_abstract_variables: "
         "easy size variable is not a ColVariable" ) );
   EasySizeVars.push_back( tau );
   ++n_scaled;
   }
  else {
   // an inner Block that writes lambda in its rows belongs to the master of
   // one Solver only: the column of one master cannot be in the rows the
   // master of another Solver solves, and Block::set_size_variable() has
   // no way of taking it back. Hence, lambda is not given to an inner Block
   // that the master of another Solver has registered too, and the inner
   // Block that the master of another Solver has given its lambda cannot be
   // used here at all
   auto * shared = memo_cast< MasterProblemBlock * >(
                                                    EasyCmps_Father[ k ] );
   if( shared ) {
    const auto it = std::find( shared->EasyCmps_SB.begin() ,
                               shared->EasyCmps_SB.end() , inner );
    const auto j = std::distance( shared->EasyCmps_SB.begin() , it );
    if( ( it != shared->EasyCmps_SB.end() ) &&
        ( j < std::ptrdiff_t( shared->EasyGivenLambda.size() ) ) &&
        shared->EasyGivenLambda[ j ] )
     throw( std::logic_error(
         "MasterProblemBlock::generate_dual_abstract_variables: the inner "
         "Block of an easy component has taken lambda of the master of "
         "another Solver as its size Variable, and cannot be shared: an "
         "easy component that the masters of more Solvers register cannot "
         "be scaled by any of them (set bit 3 of intDoEasy in all of "
         "them)" ) );
    }
   if( f_use_easy_size && ( ! shared ) &&
       inner->set_size_variable( & Var_lambda , eNoMod ) ) {
    EasyGivenLambda[ k ] = true;
    ++n_scaled;
    }
   else
    if( f_use_easy_size && f_use_easy_mirror && mirror_easy( k ) )
     ++n_scaled;
   }
  }

 Var_lambda.is_fixed( false , eNoMod );
 Var_lambda.is_positive( true , eNoMod );
 if( ( NoEasyCmps > 0 ) &&
     ( ( ! f_use_easy_size ) || ( n_scaled != std::size_t( NoEasyCmps ) ) ) ) {
  Var_lambda.set_value( 1.0 );
  Var_lambda.is_fixed( true , eNoMod );
  }

 // Var_r is the dual multiplier of the global LB row. It is structurally
 // present in every stabilization type, but only carries an objective
 // contribution when set_global_LB() is called with a finite LB; until
 // then we pin it to 0 so the proximal/doubly stabilized master normalization
 //     lambda + r - omega = 1
 // collapses to  lambda = 1 , and the per-PFB
 //     sum_i theta^k_i + gamma^k = lambda
 // gives every hard component its full convexity mass. Leaving r free
 // with a 0 objective coefficient would allow it to pick any value in
 // [ 0 , 1 ], pushing lambda below 1 / K and shrinking the simplex to
 // mass < 1 ; the master would still be bounded but Sigma would be a
 // scaled version of the classical aggregated linearization error, and
 // a stopping test built on it would fire prematurely on the scaled value.
 // set_global_LB() flips is_fixed dynamically once a finite LB is
 // provided (and back to 0 otherwise)
 Var_r.is_positive( true , eNoMod );
 Var_r.set_value( 0 );
 Var_r.is_fixed( true , eNoMod );

 // Var_omega is the dual multiplier of the level row. Under #kProximal
 // it is structurally absent and stays fixed to 0; under #kLevel /
 // #kDoublyStabilized it is meaningful only once set_f_lev() installs
 // a finite level target, so it starts pinned to 0 as well and gets
 // unfixed by set_f_lev() the moment a finite f_lev is provided
 // (symmetrically to how set_global_LB() handles Var_r). Without this
 // pin, the lambda + r - omega normalization would let omega drift to
 // +infinity, pulling lambda along the same direction, with the same
 // gamma^k unboundedness consequence described above for Var_r
 Var_omega.is_positive( true , eNoMod );
 Var_omega.set_value( 0 );
 Var_omega.is_fixed( true , eNoMod );
 add_static_variable( Var_lambda , "MPB_lambda" );
 add_static_variable( Var_r      , "MPB_r"      );
 add_static_variable( Var_omega  , "MPB_omega"  );

 // ---- z auxiliary variables (free, one per coordinate) -------------------

 Var_z.clear();
 Var_z_idx.clear();
 add_dynamic_variable( Var_z , "MPB_z" );
 // with the trust region there is no term in z to bound it, and a free z
 // would make the coupling rows void: z is fixed to 0, and the coupling rows
 // then ask the multipliers s^+ / s^- of the box, which the trust region is
 // part of, to balance the aggregate [see get_z_vector()]
 std::list< ColVariable > new_z( NumVars );
 if( has_trust_region() )
  for( auto & zj : new_z ) {
   zj.set_value( 0.0 );
   zj.is_fixed( true , eNoMod );
   }
 append_indexed_group( new_z , Var_z_idx , [ this ]( auto & additions ) {
  add_dynamic_variables( Var_z , additions , eNoMod );
  } );

 // ---- s^+ / s^- non-negative slack multipliers (box) ---------------------
 // One per coordinate; the slack is meaningful only when the matching
 // box side is finite (L_t - (x_bar)_t for s^+, U_t - (x_bar)_t for s^-).
 // The box belongs to the physical representation and may already have been
 // stored in f_L / f_U before abstract variables are generated, so initialize
 // the fixed status from that state, intersected with the trust region if
 // any [see primal_box()]. Missing sides stay fixed to 0.
 Var_s_plus.clear();
 Var_s_plus_idx.clear();
 Var_s_minus.clear();
 Var_s_minus_idx.clear();
 add_dynamic_variable( Var_s_plus  , "MPB_s_plus"  );
 add_dynamic_variable( Var_s_minus , "MPB_s_minus" );

 std::list< ColVariable > new_s_plus( NumVars );
 std::list< ColVariable > new_s_minus( NumVars );
 auto plus_it = new_s_plus.begin();
 auto minus_it = new_s_minus.begin();
 for( int j = 0 ; j < NumVars ; ++j ) {
  double lhs , rhs;
  primal_box( Index( j ) , lhs , rhs );
  const bool has_L = std::isfinite( lhs );
  const bool has_U = std::isfinite( rhs );

  plus_it->is_positive( true , eNoMod );
  plus_it->set_value( 0.0 );
  plus_it->is_fixed( ! has_L , eNoMod );
  minus_it->is_positive( true , eNoMod );
  minus_it->set_value( 0.0 );
  minus_it->is_fixed( ! has_U , eNoMod );
  ++plus_it;
  ++minus_it;
  }
 append_indexed_group( new_s_plus , Var_s_plus_idx ,
                       [ this ]( auto & additions ) {
  add_dynamic_variables( Var_s_plus , additions , eNoMod );
  } );
 append_indexed_group( new_s_minus , Var_s_minus_idx ,
                       [ this ]( auto & additions ) {
  add_dynamic_variables( Var_s_minus , additions , eNoMod );
  } );

 // ---- mu^+ / mu^- multipliers of the linear constraints -------------------
 // Filled when the representation is complete [see
 // add_dual_linear_constraints()]

 Var_mu_plus.clear();
 Var_mu_minus.clear();
 add_dynamic_variable( Var_mu_plus  , "MPB_mu_plus"  );
 add_dynamic_variable( Var_mu_minus , "MPB_mu_minus" );

 // Now handle each hard component
 for( int k = 0 ; k < NoHardCmps ; ++k ) {
  auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );

  // wire the "x" variables of f_polyf to the master-side Var_d, so every
  // cut v_k >= a . d + b pushed via add_row lands on the right columns
  PolyhedralFunction::VarVector vv;
  vv.reserve( hard_size( k ) );
  for( Index i = 0 ; i < hard_size( k ) ; ++i )
   vv.push_back( Var_z_idx[ hard_glob( k , i ) ] );
  pfb->get_PolyhedralFunction().set_variables( std::move( vv ) );

  // abstract variables have already been generated in the CreatePrimal method
 }

}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::generate_dual_abstract_constraints( void )
{
 // ---- global normalization row: lambda + r - omega = rhs ---------------
 // The disaggregated proximal dual stationarity in v_k (the per-component
 // model decrease) reads
 //     dL/dv_k = 1 - sum_i theta^k_i - gamma^k - r + omega = 0
 // hence per component sum_i theta^k_i + gamma^k = 1 - r + omega =: lambda.
 // In pure level there is no +v_k term in the primal objective: the level
 // multiplier omega is the only multiplier of the model-value row, so the
 // same stationarity loses the constant 1 and gives
 //     sum_i theta^k_i + gamma^k = omega - r =: lambda.
 // The per-PFB simplex row enforces sum_i theta^k_i + gamma^k = lambda for
 // every hard k, so this global row only has to pin lambda + r - omega = rhs.
 // The one-shot level probe is proximal and keeps rhs = 1; true pure level
 // switches to rhs = 0 when remove_initial_level_objective() is called
 // (coefficient 1 on lambda, NOT NoHardCmps): the dual aggregates the
 // *sum* of the K components f = sum_k f_k, and each one carries unit
 // convexity mass independently. A K factor here would instead force
 // lambda = 1 / K when r = omega = 0, i.e. it would average the components
 // rather than sum them, shrinking the aggregate subgradient z = sum theta g
 // by 1 / K and the proximal step d = - t z with it.
 {
  const bool pure_level =
   ( StblType == kLevel ) && ( ! has_initial_level_objective() );
  const double norm_rhs = pure_level ? 0.0 : 1.0;
  LinearFunction::v_coeff_pair norm_terms;
  norm_terms.reserve( 3 );
  norm_terms.emplace_back( & Var_lambda , 1.0 );
  norm_terms.emplace_back( & Var_r      ,  1.0 );
  norm_terms.emplace_back( & Var_omega  , -1.0 );

  NormalizationCns.set_lhs( norm_rhs , eNoMod );
  NormalizationCns.set_rhs( norm_rhs , eNoMod );
  NormalizationCns.set_function(
     new LinearFunction( std::move( norm_terms ) ) , eNoMod );
  add_static_constraint( NormalizationCns , "MPB_norm" );
  }

 // ---- easy-component size links: tau_k - lambda = 0 -------------------
 // Keep these links also in the unit-mass fallback, so that every scalable
 // easy component is evaluated at the same unit scale as the unscaled ones.
 EasySizeCns.resize( EasySizeVars.size() );
 for( std::size_t k = 0 ; k < EasySizeVars.size() ; ++k ) {
  auto & row = EasySizeCns[ k ];
  row.set_both( 0.0 , eNoMod );
  row.set_function( new LinearFunction( {
                       { EasySizeVars[ k ] , 1.0 } ,
                       { & Var_lambda , -1.0 } } ) , eNoMod );
  }
 if( ! EasySizeCns.empty() )
  add_static_constraint( EasySizeCns , "MPB_easy_size" );

 // ---- coupling rows ) -----------------
 //
 //   z_j - lambda * b_j + s^+_j - s^-_j - sum_{k in E} ( u^k A^k )_j
 //         - sum_{k in H, i in beta_SG^k} theta^k_i g^k_{i,j}
 //         - sum_{k in H, h in beta_F^k}  theta^k_h g^k_{h,j}        = 0
 //
 // The lambda*b_j coefficient is filled in by set_linear_part() once
 // the caller gives the linear part b of the original sum-function;
 // the theta-side terms are appended by PolyhedralFunctionBlock::set_-
 // conjugate_constraint() called below for every hard component; the
 // u^k A^k terms (easy components in the dual MP) must be set explicity
 // using the mapping provided by the LagBFunction class.
 // CouplingCns is exposed as a *dynamic* group: its list can grow without
 // moving existing rows, and the reference retained by each
 // PolyhedralFunctionBlock::set_conjugate_constraint remains valid.
 //
 // The fixed entries on Var_lambda / Var_s_plus[ j ] / Var_s_minus[ j ]
 // are inserted *now* (with a 0 coefficient on Var_lambda, which
 // set_linear_part will later refresh to -b_j) so that the positions
 // 1..3 of every CouplingCns[ j ] LinearFunction are stable; subsequent
 // calls to PolyhedralFunctionBlock::set_conjugate_constraint append
 // their theta-terms in tail without disturbing them.

 CouplingCns.clear();
 CouplingCns.resize( NumVars );
 {
  // Prepare a vector that will contain the pairs of (var,coeff) for each
  // coupling constraint.
  std::vector< LinearFunction::v_coeff_pair > vp_Cns( NumVars );
  for( int j = 0 ; j < NumVars ; ++j ) {
   LinearFunction::v_coeff_pair vp;
   vp.reserve( 4 );
   // pos 0, 1 / sqrt( t ) if Var_z is z' [see set_fixed_curvature()]
   vp.emplace_back( Var_z_idx[ j ]      ,  1.0 / z_scale() );
   vp.emplace_back( & Var_lambda        ,  0.0 );  // pos 1, set_linear_part
   vp.emplace_back( Var_s_plus_idx[ j ] ,  1.0 );  // pos 2
   vp.emplace_back( Var_s_minus_idx[ j ], -1.0 );  // pos 3

   vp_Cns[ j ] = vp;
  }

  // Now append easy-component terms to the vectors
  if( NoEasyCmps > 0 )
   add_LBF_to_coupling_rows( vp_Cns );

  // Finally, initialize the Linear function with each prepared list
  auto it = CouplingCns.begin();
  for( int j = 0 ; j < NumVars ; ++j , ++it ) {
   it->set_function( new LinearFunction( std::move( vp_Cns[ j ] ) , 0.0 ) ,
                     eNoMod );
   it->set_lhs( 0.0 , eNoMod );
   it->set_rhs( 0.0 , eNoMod );
  }
 }

 // Register the group even when empty: it must be able to grow later.
 add_dynamic_constraint( CouplingCns , "MPB_coupling" );

 // Now handle each hard component
 for( int k = 0 ; k < NoHardCmps ; ++k ) {
  auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );

  // Now generate the abstract constraints of each PFB
  pfb->generate_abstract_constraints();

  // inject the lambda multiplier into the normalization constraint
  pfb->set_lambda( & Var_lambda );

  // add the PFB coupling terms to the MPB coupling rows, only to those of
  // the support of the component if it is not full
  if( HardLocal2Global.empty() )
   pfb->set_conjugate_constraint( CouplingCns );
  else
   pfb->set_conjugate_constraint( CouplingCns , HardLocal2Global[ k ] );
 }

 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::generate_dual_objective( void )
{
 // Generate the objective of each hard component
 for( int k = 0 ; k < NoHardCmps ; ++k ) {
  auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );

  pfb->generate_objective();
 }

 // ---- master-side FRealObjective: quadratic z term + omega * f_lev --------
 //
 // The cut-summing terms theta^k_i b^k_i + gamma^k LB^k of every hard
 // component already live in the sub-PFB Objectives and are accumulated by
 // the SMS++ engine when the master is solved. Here we only need to add
 // the master-side stabilization terms:
 //
 //  - the quadratic stabilization is -(t/2) || z ||^2_2 under #kProximal and
 //    #kDoublyStabilized, and -1/2 || z ||^2_2 under pure #kLevel because
 //    the primal level master minimizes 1/2 || d ||^2;
 //
 //  - the level/X linear coefficient on omega (i.e. + omega * f_lev) is
 //    present under #kLevel / #kDoublyStabilized; under #kProximal omega
 //    is fixed to 0 and the term vanishes.
 //
 // The other linear part x_bar * z is left at 0 here: set_x_bar() injects
 // it through LinearFunction::modify_coefficient as the stability centre
 // changes.

 // Initial triple layout in the DQuadFunction:
 //
 //   triples[ 0 .. NumVars - 1 ]   :  z_j with (linear = 0, quad = -t/2
 //                                   for proximal/doubly and for the one-shot
 //                                   level probe, -1/2 for true level,
 //                                   else 0);
 //                                   set_x_bar moves the linear coefficient to
 //                                   x_bar[j]
 //   triples[ NumVars ]            :  r with (linear = 0, quad = 0);
 //                                   set_global_LB moves the linear
 //                                   coefficient to LB
 //   triples[ NumVars + 1 ]        :  omega with (linear = f_lev, quad = 0)
 //                                   IF has_omega_lin; set_f_lev refreshes
 //                                   the linear coefficient
 //
 // Dynamic coordinates are appended rather than inserted into this layout.
 // The explicit *_obj_idx vectors below therefore remain the authoritative
 // mapping between a master coordinate and its objective terms.
 const bool pure_level = ( StblType == kLevel );
 const bool level_probe = has_initial_level_objective();
 const bool true_level = pure_level && ( ! level_probe );
 const bool has_quad =
  pure_level || ( StblType == kProximal ) || ( StblType == kDoublyStabilized );
 const bool has_omega_lin =
  ( StblType == kLevel ) || ( StblType == kDoublyStabilized );

 // The dual MP is written in the same sense as the C05Function (= eMax
 // for concave/max, eMin for convex/min) so it composes with the easy
 // sub-Blocks grafted under *this* by configure() and with the hard PFB
 // sub-Blocks (set_is_convex above) without triggering the mixed max/min
 // check in [MILP]Solver::load_problem. The textbook form is
 //   max  Σ θ α − t/2 ‖z‖² + x̄·z − f_lev·ω + LB·r
 // when the C05Function is concave; the convex case is the negation of
 // every coefficient with set_sense flipped to eMin. The sign factor
 // sgn collapses both cases into a single expression below.
 const double sgn = IsConvex ? -1.0 : 1.0;

 DQuadFunction::v_coeff_triple triples;
 triples.reserve( 3 * NumVars + 1 + ( has_omega_lin ? 1 : 0 ) );

 z_obj_idx.clear();
 z_obj_idx.reserve( NumVars );
 const double quad_coeff = has_quad ? - sgn * ( ( ( true_level &&
                                                    ! is_lambda_fixed() ) ||
                                                  z_scaled() )
                                                ? 0.5 : t_stab / 2.0 )
                                      : 0.0;
 for( int j = 0 ; j < NumVars ; ++j ) {
  z_obj_idx.push_back( int( triples.size() ) );
  triples.emplace_back( Var_z_idx[ j ] , 0.0 , quad_coeff );
  }

 r_obj_idx = int( triples.size() );
 triples.emplace_back( & Var_r , 0.0 , 0.0 );

 omega_obj_idx = -1;
 if( has_omega_lin ) {
  omega_obj_idx = int( triples.size() );
  // The one-shot level probe is proximal and has no active level multiplier;
  // omega becomes meaningful only after remove_initial_level_objective().
  const double omega_lin =
   ( ( ! level_probe ) && std::isfinite( f_lev ) )
   ? - sgn * ( f_lev + f_C ) : 0.0;
  triples.emplace_back( & Var_omega , omega_lin , 0.0 );
  }

 // : the box slacks s^+ / s^- contribute
 //     + s^+ ( L - x_bar ) - s^- ( U - x_bar )
 // in the textbook eMax form, where under #kTrustRegion the box is
 // intersected with the trust region [see primal_box()], whose radius is
 // then the only stabilization of the master. Coefficients are initialized
 // from the physical box state f_L / f_U if already available, and
 // set_box() / set_x_bar() / set_t() refresh them later.
 s_plus_obj_idx.clear();
 s_minus_obj_idx.clear();
 s_plus_obj_idx.reserve( NumVars );
 s_minus_obj_idx.reserve( NumVars );
 if( NumVars > 0 ) {
  std::vector< double > lower( NumVars ) , upper( NumVars );
  for( int j = 0 ; j < NumVars ; ++j )
   primal_box( Index( j ) , lower[ j ] , upper[ j ] );
  for( int j = 0 ; j < NumVars ; ++j ) {
   const bool has_L = std::isfinite( lower[ j ] );
   s_plus_obj_idx.push_back( int( triples.size() ) );
   triples.emplace_back( Var_s_plus_idx[ j ] ,
                         has_L ? sgn * lower[ j ] : 0.0 , 0.0 );
   }
  for( int j = 0 ; j < NumVars ; ++j ) {
   const bool has_U = std::isfinite( upper[ j ] );
   s_minus_obj_idx.push_back( int( triples.size() ) );
   triples.emplace_back( Var_s_minus_idx[ j ] ,
                         has_U ? - sgn * upper[ j ] : 0.0 , 0.0 );
   }
  }

 // In iterate form, x_bar * z already contains x_bar * g^k(u^k) for every
 // exact easy component through the coupling equations. Displacement form
 // has no x_bar * z term, so carry the equivalent contribution explicitly:
 //
 //     sum_k sum_j x_bar_j g^k_j(u^k).
 //
 // Register each involved inner variable once. set_x_bar() will update only
 // these linear coefficients when the stability centre changes.
 EasyObjVars.clear();
 EasyObjCoeffs.clear();
 easy_obj_idx.clear();
 if( ! f_v2_form ) {
  for( Index easy_id = 0 ; easy_id < EasyCmps.size() ; ++easy_id ) {
   auto * lbf = EasyCmps[ easy_id ];
   for( Index i = 0 ; i < lbf->get_num_active_var() ; ++i ) {
    const Index j = easy_local_to_global( easy_id , i );
    auto * gi = memo_cast< LinearFunction * >(
                                      lbf->get_Lagrangian_term( i ) );
    if( ! gi )
     throw( std::logic_error(
          "MasterProblemBlock::CreateDualMP: LagBFunction term is not "
          "a LinearFunction" ) );

    for( Function::Index h = 0 ; h < gi->get_num_active_var() ; ++h ) {
     auto * u = easy_var( easy_id , static_cast< ColVariable * >(
                                                  gi->get_active_var( h ) ) );
     auto it = std::find( EasyObjVars.begin() , EasyObjVars.end() , u );
     std::size_t pos;
     if( it == EasyObjVars.end() ) {
      pos = EasyObjVars.size();
      EasyObjVars.push_back( u );
      EasyObjCoeffs.emplace_back();
      }
     else
      pos = std::size_t( std::distance( EasyObjVars.begin() , it ) );

     EasyObjCoeffs[ pos ].emplace_back( j , gi->get_coefficient( h ) );
     }
    }
   }

  for( auto * u : EasyObjVars ) {
   easy_obj_idx.push_back( int( triples.size() ) );
   triples.emplace_back( u , 0.0 , 0.0 );
   }
  }

 auto * obj = objective_for_rebuild();
 obj->set_function( new DQuadFunction( std::move( triples ) ) , eNoMod );
 obj->set_sense( IsConvex ? Objective::eMin : Objective::eMax , eNoMod );

 // Easy components are not allocated here: they are registered one by one
 // by configure(), which adds the easy-cmp sub-Block and augments every
 // CouplingCns[j] with the +A^k_{i,j} u^k_i terms produced by that
 // component.

 // Two coefficients are intentionally left unset by generate_duaò_objective
 // and must be filled in by the caller as soon as
 // the corresponding pieces of the sum-function become known:
 //  - the omega * h coefficient on the level row, whenever X is a
 //    polyhedron with explicit right-hand side h;
 //  - the constant term b_j on every CouplingCns[j] rhs, coming from the
 //    linear part of the original sum-function.
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::absorb_BBF_into_primal_MP( BendersBFunction * bbf )
{
 if( ! bbf )
  throw( std::invalid_argument(
       "MasterProblemBlock::absorb_BBF_into_primal_MP: null "
       "BendersBFunction" ) );

 // sanity: the BendersBFunction must have as many active variables as
 // the primal MP step (one entry of Var_d per active x of the BBF), so
 // that the coupling -A_i . d makes sense
 if( int( bbf->get_num_active_var() ) != NumVars )
  throw( std::invalid_argument(
       "MasterProblemBlock::absorb_BBF_into_primal_MP: BendersBFunction "
       "has " + std::to_string( bbf->get_num_active_var() ) +
       " active variables but the primal MP has " +
       std::to_string( NumVars ) + " step variables" ) );

 const auto & A = bbf->get_A();
 const auto & b = bbf->get_b();
 const auto & C = bbf->get_constraints();
 const auto & S = bbf->get_sides();

 const std::size_t m = A.size();
 if( b.size() != m || C.size() != m || S.size() != m )
  throw( std::logic_error(
       "MasterProblemBlock::absorb_BBF_into_primal_MP: inconsistent "
       "BendersBFunction mapping sizes" ) );

 EasyBBFRows.reserve( EasyBBFRows.size() + m );

 for( std::size_t i = 0 ; i < m ; ++i ) {
  RowConstraint * ci = C[ i ];
  if( ! ci )
   throw( std::invalid_argument(
        "MasterProblemBlock::absorb_BBF_into_primal_MP: null RowConstraint "
        "in BendersBFunction mapping at row " + std::to_string( i ) ) );

  auto * fci = memo_cast< FRowConstraint * >( ci );
  if( ! fci )
   throw( std::invalid_argument(
        "MasterProblemBlock::absorb_BBF_into_primal_MP: RowConstraint at "
        "row " + std::to_string( i ) + " is not a FRowConstraint" ) );

  auto * fun = fci->get_function();
  auto * qf  = memo_cast< QuadFunction   * >( fun );
  // QuadFunction derives from DQuadFunction, so test the most-derived
  // type first; DQuadFunction is the diagonal-only specialisation and
  // LinearFunction is the further linear specialisation
  auto * dqf = qf ? nullptr : memo_cast< DQuadFunction * >( fun );
  auto * lf  = ( qf || dqf ) ? nullptr
                             : memo_cast< LinearFunction * >( fun );
  if( ! lf && ! dqf && ! qf )
   throw( std::logic_error(
        "MasterProblemBlock::absorb_BBF_into_primal_MP: row " +
        std::to_string( i ) + " has a Function of unsupported type; "
        "currently only LinearFunction, DQuadFunction and QuadFunction "
        "are supported" ) );

  // 1. snapshot the original (lhs, rhs) of C_i and relax it on the inner
  //    Block: from this point on the constraint lives only on *this*
  const double orig_lhs = fci->get_lhs();
  const double orig_rhs = fci->get_rhs();
  fci->set_lhs( - Inf< double >() , eNoMod );
  fci->set_rhs(   Inf< double >() , eNoMod );

  // 2. build the master-side function g_i( y ) - A_i . d as a fresh
  //    Function of the same concrete type as the original, with a copy
  //    of the y-side coefficients plus the -A_i[ j ] coupling on every
  //    Var_d[ j ] (the coupling is *linear*; its quadratic contribution
  //    is zero by construction)
  Function * new_fun = nullptr;
  if( lf ) {
   LinearFunction::v_coeff_pair pairs;
   pairs.reserve( lf->get_num_active_var() + NumVars );
   for( Function::Index j = 0 ; j < lf->get_num_active_var() ; ++j )
    pairs.emplace_back(
         static_cast< ColVariable * >( lf->get_active_var( j ) ) ,
         lf->get_coefficient( j ) );
   for( int j = 0 ; j < NumVars ; ++j )
    pairs.emplace_back( Var_d_idx[ j ] , - A[ i ][ j ] );
   new_fun = new LinearFunction( std::move( pairs ) );
   }
  else if( dqf ) {
   DQuadFunction::v_coeff_triple triples;
   triples.reserve( dqf->get_num_active_var() + NumVars );
   for( Function::Index j = 0 ; j < dqf->get_num_active_var() ; ++j )
    triples.emplace_back(
         static_cast< ColVariable * >( dqf->get_active_var( j ) ) ,
         dqf->get_linear_coefficient( j ) ,
         dqf->get_quadratic_coefficient( j ) );
   for( int j = 0 ; j < NumVars ; ++j )
    triples.emplace_back( Var_d_idx[ j ] , - A[ i ][ j ] , 0.0 );
   new_fun = new DQuadFunction( std::move( triples ) );
   }
  else {  // QuadFunction
   // copy the diagonal triples ( y_j, linear, diag-quad ) and the
   // off-diagonal terms ( i_y, j_y, off-diag-quad ) verbatim; the
   // off-diagonal matrix indices remain valid because the appended
   // Var_d[ j ] are placed *after* the original y_j entries.
   DQuadFunction::v_coeff_triple triples;
   triples.reserve( qf->get_num_active_var() + NumVars );
   for( Function::Index j = 0 ; j < qf->get_num_active_var() ; ++j )
    triples.emplace_back(
         static_cast< ColVariable * >( qf->get_active_var( j ) ) ,
         qf->get_linear_coefficient( j ) ,
         qf->DQuadFunction::get_quadratic_coefficient( j ) );
   for( int j = 0 ; j < NumVars ; ++j )
    triples.emplace_back( Var_d_idx[ j ] , - A[ i ][ j ] , 0.0 );
   QuadFunction::v_off_diag_term off_diag;
   qf->get_v_nd_var( off_diag );
   new_fun = new QuadFunction( std::move( triples ) , std::move( off_diag ) );
   }

  // 3. allocate the master-side FRowConstraint with the cloned function;
  //    LHS/RHS are temporarily set assuming x_bar == 0, set_x_bar() will
  //    refresh them on every change of the stability centre
  auto * new_cns = new FRowConstraint();
  new_cns->set_function( new_fun , eNoMod );
  const double base_side = b[ i ];  // == A_i . 0 + b_i
  switch( S[ i ] ) {
   case( BendersBFunction::eLHS ):
    new_cns->set_lhs( base_side , eNoMod );
    new_cns->set_rhs( orig_rhs  , eNoMod );
    break;
   case( BendersBFunction::eRHS ):
    new_cns->set_lhs( orig_lhs  , eNoMod );
    new_cns->set_rhs( base_side , eNoMod );
    break;
   case( BendersBFunction::eBoth ):
    new_cns->set_lhs( base_side , eNoMod );
    new_cns->set_rhs( base_side , eNoMod );
    break;
   default:
    throw( std::invalid_argument(
         "MasterProblemBlock::absorb_BBF_into_primal_MP: unknown "
         "BendersBFunction::ConstraintSide at row " +
         std::to_string( i ) ) );
   }

  // 4. attach the new RowConstraint to *this* (as a static one, named
  //    after the absorbed component for diagnostic purposes)
  add_static_constraint( *new_cns , "MPB_BBF_easy" );

  // 5. record metadata for set_x_bar() to keep the absorbed sides in
  //    sync with the stability centre
  EasyBBFRow row;
  row.cns      = new_cns;
  row.A_row    = A[ i ];
  row.b_i      = b[ i ];
  row.side     = static_cast< char >( S[ i ] );
  row.orig_lhs = orig_lhs;
  row.orig_rhs = orig_rhs;
  EasyBBFRows.emplace_back( std::move( row ) );
  }
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::add_LBF_to_coupling_rows(
     std::vector< LinearFunction::v_coeff_pair > & vp_Cns , Index first )
{
 if( EasyCmps.empty() )
  throw( std::invalid_argument(
       "MasterProblemBlock::add_LBF_to_coupling_rows: there are no "
       "easy components" ) );

 if( first > Index( NumVars ) ||
     vp_Cns.size() > Index( NumVars ) - first )
  throw( std::invalid_argument(
       "MasterProblemBlock::add_LBF_to_coupling_rows: invalid range" ) );

 const Index last = first + vp_Cns.size();

 for( Index easy_id = 0 ; easy_id < EasyCmps.size() ; ++easy_id ) {
  // Retrieve specific easy component
  auto * lbf = EasyCmps[ easy_id ];

  for( Index i = 0 ; i < lbf->get_num_active_var() ; ++i ){
   // Retrieve global index of i-th local variable
   const Index j = easy_local_to_global( easy_id , i );

   if( j >= Index( NumVars ) )
    throw( std::logic_error(
        "MasterProblemBlock::add_LBF_to_coupling_rows: "
        "global index outside master dimension" ) );

   if( j < first || j >= last )
    continue;

   // Collect lagrangian terms associated with the variable
   auto * gi = memo_cast< LinearFunction * >(
     lbf->get_Lagrangian_term( i ) );

   if( ! gi )
    throw( std::logic_error(
        "MasterProblemBlock::add_LBF_to_coupling_rows: "
        "LagBFunction term is not a LinearFunction" ) );

   // Coupling convention:
   //
   //   z_j - lambda b_j + s+_j - s-_j
   //       - sign(F_internal) g_i(u) - hard_terms = 0.
   //
   // For a convex minimisation F_internal = F, hence append -g_i(u).
   // For a concave maximisation F_internal = -F,
   // hence the easy-component subgradient is -g_i(u) and we append +g_i(u).
   const double easy_sign = IsConvex ? 1.0 : -1.0;
   for( Function::Index h = 0 ; h < gi->get_num_active_var() ; ++h ) {
    auto * u = easy_var( easy_id , static_cast< ColVariable * >(
                                                  gi->get_active_var( h ) ) );
    const double a = easy_row_coeff( easy_id , u ,
                                     gi->get_coefficient( h ) );

    // Append the new term to the coupling constraint terms associated
    // with the j-th global variable
    vp_Cns[ j - first ].emplace_back( u , easy_sign * a );
   }

   /*
   const double cst = gi->get_constant_term();
   if( cst != 0.0 ) {
    // Since the row receives -g_i(u), it also receives -cst.
    row_lf->modify_constant( row_lf->get_constant_term() - cst , eNoMod );
   }*/
  }
 }
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::drop_easy_coupling( Index easy_id , Index j )
{
 if( easy_id >= EasyCmps.size() )
  throw( std::logic_error( "MasterProblemBlock::drop_easy_coupling: invalid "
                           "easy component index" ) );
 if( j >= CouplingCns.size() )
  throw( std::logic_error( "MasterProblemBlock::drop_easy_coupling: global "
                           "index outside master dimension" ) );

 // true if var belongs to the Block of the easy component in the master
 const Block * inner = easy_block( easy_id );
 const auto of_the_component = [ inner ]( const Variable * var ) {
  for( auto b = var->get_Block() ; b ; b = b->get_f_Block() )
   if( b == inner )
    return( true );
  return( false );
  };

 // zero the terms of the component in the coupling row of j
 auto row = std::next( CouplingCns.begin() , j );
 auto lf = static_cast< LinearFunction * >( row->get_function() );
 Subset idx;
 for( Index h = 0 ; h < lf->get_num_active_var() ; ++h )
  if( ( lf->get_coefficient( h ) != 0 ) &&
      of_the_component( lf->get_active_var( h ) ) )
   idx.push_back( h );
 if( ! idx.empty() ) {
  LinearFunction::Vec_FunctionValue zeros( idx.size() , 0.0 );
  lf->modify_coefficients( std::move( zeros ) , std::move( idx ) , true );
  }

 // in the displacement form, drop j from the Objective coefficients of the
 // same Variable, and write them again with the current x_bar
 if( ( f_v2_form == 0 ) && ( ! easy_obj_idx.empty() ) ) {
  auto obj = get_objective< FRealObjective >();
  auto dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                 : nullptr;
  for( std::size_t h = 0 ; h < EasyObjVars.size() ; ++h ) {
   if( ! of_the_component( EasyObjVars[ h ] ) )
    continue;
   auto & coeffs = EasyObjCoeffs[ h ];
   const auto sz = coeffs.size();
   coeffs.erase( std::remove_if( coeffs.begin() , coeffs.end() ,
                                 [ j ]( const auto & el ) {
                                  return( el.first == j ); } ) ,
                 coeffs.end() );
   if( dqf && ( coeffs.size() != sz ) )
    dqf->modify_term( DQuadFunction::Index( easy_obj_idx[ h ] ) ,
                      easy_obj_coeff( h ) , 0.0 );
   }
  }
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::add_easy_coupling( Index easy_id , Index j ,
                                            Index local_i )
{
 if( easy_id >= EasyCmps.size() )
  throw( std::logic_error( "MasterProblemBlock::add_easy_coupling: invalid "
                           "easy component index" ) );
 if( j >= CouplingCns.size() )
  throw( std::logic_error( "MasterProblemBlock::add_easy_coupling: global "
                           "index outside master dimension" ) );

 auto * gi = memo_cast< LinearFunction * >(
                         EasyCmps[ easy_id ]->get_Lagrangian_term( local_i ) );
 if( ! gi )
  throw( std::logic_error( "MasterProblemBlock::add_easy_coupling: "
                           "LagBFunction term is not a LinearFunction" ) );

 // the terms of the component in the coupling row of j, with the sign of
 // add_LBF_to_coupling_rows(): those still in the row with the 0 left by
 // drop_easy_coupling() get their coefficient back, the others are added
 const double easy_sign = IsConvex ? 1.0 : -1.0;
 auto row = std::next( CouplingCns.begin() , j );
 auto lf = static_cast< LinearFunction * >( row->get_function() );
 const auto chnl = open_channel();
 const auto cpar = make_par( eModBlck , chnl );
 try {
  LinearFunction::v_coeff_pair added;
  for( Function::Index h = 0 ; h < gi->get_num_active_var() ; ++h ) {
   auto * u = easy_var( easy_id , static_cast< ColVariable * >(
                                                  gi->get_active_var( h ) ) );
   const double a = easy_sign * easy_row_coeff( easy_id , u ,
                                                gi->get_coefficient( h ) );
   const auto idx = lf->is_active( u );
   if( idx < lf->get_num_active_var() )
    lf->modify_coefficient( idx , a , cpar );
   else
    added.emplace_back( u , a );
   }
  if( ! added.empty() )
   lf->add_variables( std::move( added ) , cpar );

  add_easy_objective_terms( easy_id , j , local_i , cpar );
  }
 catch( ... ) {
  close_channel( chnl );
  throw;
  }
 close_channel( chnl );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::add_easy_objective_terms( Index easy_id , Index j ,
                                                   Index local_i ,
                                                   ModParam issueMod )
{
 if( IsPrimal || f_v2_form || ! ( f_abs_rep & k_mpb_built_obj ) )
  return;

 auto obj = get_objective< FRealObjective >();
 auto dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                : nullptr;
 auto * gi = memo_cast< LinearFunction * >(
                         EasyCmps[ easy_id ]->get_Lagrangian_term( local_i ) );
 if( ( ! dqf ) || ( ! gi ) )
  throw( std::logic_error( "MasterProblemBlock::add_easy_objective_terms: "
                           "expected DQuadFunction and LinearFunction" ) );

 for( Function::Index h = 0 ; h < gi->get_num_active_var() ; ++h ) {
  auto * u = easy_var( easy_id , static_cast< ColVariable * >(
                                                  gi->get_active_var( h ) ) );
  auto it = std::find( EasyObjVars.begin() , EasyObjVars.end() , u );
  const auto pos = std::size_t( std::distance( EasyObjVars.begin() , it ) );
  if( it == EasyObjVars.end() ) {  // a Variable with no correction yet
   EasyObjVars.push_back( u );
   EasyObjCoeffs.emplace_back();
   easy_obj_idx.push_back( int( dqf->get_num_active_var() ) );
   dqf->add_variable( u , 0.0 , 0.0 , issueMod );
   }

  // the coefficient on j replaces the one that was there, if any
  auto & coeffs = EasyObjCoeffs[ pos ];
  auto cit =
    std::find_if( coeffs.begin() , coeffs.end() ,
		  [ j ]( const auto & el ) { return( el.first == j ); } );
  if( cit == coeffs.end() )
   coeffs.emplace_back( j , gi->get_coefficient( h ) );
  else
   cit->second = gi->get_coefficient( h );
  dqf->modify_term( DQuadFunction::Index( easy_obj_idx[ pos ] ) ,
                    easy_obj_coeff( pos ) , 0.0 , issueMod );
  }
 }

/*--------------------------------------------------------------------------*/

Index MasterProblemBlock::easy_local_to_global(
    Index easy_id,
    Index local_i ) const
{
 // Dense case: no sparse map provided.
 if( EasyLocal2Global.empty() )
  return( local_i );

 if( easy_id >= EasyLocal2Global.size() )
  throw( std::logic_error(
     "easy_local_to_global: invalid easy component index" ) );

 // Retrieve easy components specific map
 const auto & map = EasyLocal2Global[ easy_id ];

 if( local_i >= map.size() )
  throw( std::logic_error( "easy_local_to_global: invalid local variable "
     "index" ) );
 // return global index
 return( map[ local_i ] );
}

/*--------------------------------------------------------------------------*/

Block * MasterProblemBlock::get_hard_component( int k ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( nullptr );
 return( HardCmps[ k ] );
 }

/*--------------------------------------------------------------------------*/

Block * MasterProblemBlock::get_easy_component( int k ) const
{
 if( k < 0 || k >= int( EasyCmps_SB.size() ) )
  return( nullptr );
 return( EasyCmps_SB[ k ] );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::easy_term_value( Index k , Index i ) const
{
 auto gi = EasyCmps[ k ]->get_Lagrangian_term( i );
 if( auto lf = memo_cast< LinearFunction * >( gi ) ) {
  double value = lf->get_constant_term();
  for( const auto & [ u , a ] : lf->get_v_var() )
   value += a * easy_var( k , u )->get_value();
  return( value );
  }

 // the dual MP only has linear terms, the primal one no such component
 gi->compute();
 return( gi->get_value() );
 }

/*--------------------------------------------------------------------------*/

Solution * MasterProblemBlock::get_Solution( Configuration * solc ,
                                             bool emptys )
{
 if( ( ! solc ) && f_BlockConfig )
  solc = f_BlockConfig->f_solution_Configuration;

 int what = MasterProblemBlockSolution::kAll;
 const Configuration * cfg = nullptr;
 if( auto c = dynamic_cast< SimpleConfiguration<
                          std::pair< int , Configuration * > > * >( solc ) ) {
  what = c->f_value.first;
  cfg = c->f_value.second;
  }
 else
  if( auto c = dynamic_cast< SimpleConfiguration< int > * >( solc ) )
   what = c->f_value;
  else
   if( solc )
    throw( std::invalid_argument( "MasterProblemBlock::get_Solution: "
                                  "unexpected type of Configuration" ) );

 auto sol = std::make_unique< MasterProblemBlockSolution >( what , cfg );
 if( ! emptys )
  sol->read( this );
 return( sol.release() );
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::mirror_easy( Index k )
{
 auto * inner = EasyCmps_SB[ k ];
 auto * mirror = new AbstractBlock( this );
 mirror->set_name( "sized copy of " + std::string( inner->name() ) );
 mirror->mirror( inner );
 if( ! mirror->set_size_variable( & Var_lambda , eNoMod ) ) {
  delete mirror;
  return( false );
  }

 // the copy takes the place of the inner Block in the master, the inner
 // Block keeping the master as father, so that its Modification come here
 auto it = std::find( v_Block.begin() , v_Block.end() , inner );
 if( it != v_Block.end() )
  *it = mirror;
 else
  v_Block.push_back( mirror );
 EasyMirror[ k ] = mirror;

 // the copy is listened to as the master is, while every Modification of
 // the inner Block has to come here, the copy having to follow it
 if( anyone_there() )
  mirror->anyone_there( true );
 inner->anyone_there( true );
 return( true );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::mirror_fallback( Index k )
{
 auto * mirror = EasyMirror[ k ];
 auto * inner = EasyCmps_SB[ k ];
 if( ! mirror )
  return;
 EasyMirror[ k ] = nullptr;

 // the inner Block is in the master again; the copy stays there too, as the
 // master has terms on its ColVariable, but bounds nothing and costs nothing
 v_Block.push_back( inner );

 std::function< void( Block * ) > mute = [ & mute ]( Block * b ) {
  auto relax_all = []( const auto & groups ) {
   for( auto & group : groups )
    if( group )
     group->for_each( []( Constraint & c ) {
      if( memo_cast< FRowConstraint * >( & c ) )
       c.relax( true , eNoMod );
      } );
   };
  relax_all( b->get_static_constraint_groups() );
  relax_all( b->get_dynamic_constraint_groups() );
  if( auto fo = memo_cast< FRealObjective * >( b->get_objective() ) )
   if( auto lf = memo_cast< LinearFunction * >( fo->get_function() ) ) {
    LinearFunction::Vec_FunctionValue zeros( lf->get_num_active_var() , 0 );
    lf->modify_coefficients( std::move( zeros ) ,
                             Range( 0 , lf->get_num_active_var() ) ,
                             eNoMod );
    lf->set_constant_term( 0 , eNoMod );
    }
  for( auto * sb : b->get_nested_Blocks() )
   mute( sb );
  };
 mute( mirror );

 // the ColVariable of the inner Block that a ColVariable of the copy is
 // the copy of, nullptr if it is not one
 auto back = [ mirror ]( Variable * x ) -> ColVariable * {
  auto o = mirror->mirrored_of( static_cast< ColVariable * >( x ) );
  return( const_cast< ColVariable * >( o ) );
  };

 // the terms of the coupling rows on the copy are zeroed, and written on
 // the inner Block
 for( auto & row : CouplingCns ) {
  auto lf = static_cast< LinearFunction * >( row.get_function() );
  LinearFunction::v_coeff_pair added;
  Subset idx;
  for( Index h = 0 ; h < lf->get_num_active_var() ; ++h )
   if( auto o = back( lf->get_active_var( h ) ) ) {
    const double a = lf->get_coefficient( h );
    if( a == 0 )
     continue;
    idx.push_back( h );
    const auto i = lf->is_active( o );
    if( i < lf->get_num_active_var() )
     lf->modify_coefficient( i , lf->get_coefficient( i ) + a , eNoMod );
    else
     added.emplace_back( o , a );
    }
  if( ! idx.empty() ) {
   LinearFunction::Vec_FunctionValue zeros( idx.size() , 0 );
   lf->modify_coefficients( std::move( zeros ) , std::move( idx ) , true ,
                            eNoMod );
   }
  for( auto & [ o , a ] : added ) {
   lf->add_variable( o , a , eNoMod );
   o->add_active( & row );
   }
  }

 // as are the terms of the Objective in the displacement form, which are
 // added at the end so that the positions of the others do not change
 if( ! easy_obj_idx.empty() ) {
  auto obj = memo_cast< FRealObjective * >( get_objective() );
  auto dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                 : nullptr;
  for( std::size_t h = 0 ; dqf && ( h < EasyObjVars.size() ) ; ++h )
   if( auto o = back( EasyObjVars[ h ] ) ) {
    const auto old = DQuadFunction::Index( easy_obj_idx[ h ] );
    const double lin = dqf->get_linear_coefficient( old );
    dqf->modify_term( old , 0.0 , 0.0 , eNoMod );
    EasyObjVars[ h ] = o;
    easy_obj_idx[ h ] = int( dqf->get_num_active_var() );
    dqf->add_variable( o , lin , 0.0 , eNoMod );
    o->add_active( obj );
    }
  }

 // the inner Block is not sized, hence lambda cannot be free any longer
 Var_lambda.set_value( 1.0 );
 Var_lambda.is_fixed( true , eNoMod );

 if( anyone_there() )
  Block::add_Modification( std::make_shared< NBModification >( this ) );
 }

/*--------------------------------------------------------------------------*/

sp_Mod MasterProblemBlock::forward_to_mirrors(
                                         const sp_Mod & mod , ChnlName chnl )
{
 static constexpr Index none = std::numeric_limits< Index >::max();

 // the copy, if any, of the easy inner Block a Modification comes from: the
 // inner Block is looked for all along the fathers, as the last of them is
 // not this master if that of another Solver has registered it after this
 const auto copy_of = [ this ]( const Block * origin ) -> Index {
  for( auto b = origin ; b && ( b != this ) ; b = b->get_f_Block() )
   for( Index k = 0 ; k < EasyCmps_SB.size() ; ++k )
    if( EasyCmps_SB[ k ] == b )
     return( ( k < EasyMirror.size() ) && EasyMirror[ k ] ? k : none );
  return( none );
  };

 const auto group = memo_pointer_cast< GroupModification >( mod );
 if( ! group ) {
  const auto k = copy_of( mod->get_Block() );
  if( k == none )
   return( mod );
  if( ! EasyMirror[ k ]->mirror_forward_Modification( mod.get() ,
                                              make_par( eModBlck , chnl ) ) )
   mirror_fallback( k );
  return( nullptr );
  }

 // what of a group is not for a copy goes on piece by piece
 std::vector< sp_Mod > rest;
 bool all = true;
 for( const auto & submod : group->sub_Modifications() ) {
  auto r = forward_to_mirrors( submod , chnl );
  if( r != submod )
   all = false;
  if( r )
   rest.push_back( std::move( r ) );
  }
 if( all )
  return( mod );
 for( auto & r : rest )
  Block::add_Modification( r , chnl );
 return( nullptr );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_dual_norm_squared( void ) const
{
 const auto z = get_z_vector();
 return( std::transform_reduce(
            z.cbegin() , z.cend() , 0.0 , std::plus<>() ,
            []( double zj ) {
             return( zj * zj );
             } ) );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_conjugate_stabilization( double t ) const
{
 const auto z = get_z_vector();

 // the conjugate of the indicator of the inf-norm ball of radius t, which
 // is 0 at z = 0 also when t is infinite
 if( has_trust_region() ) {
  const double nz = std::transform_reduce(
                 z.cbegin() , z.cend() , 0.0 , std::plus<>() ,
                 []( double zj ) {
                  return( std::abs( zj ) );
                  } );
  return( nz > 0.0 ? t * nz : 0.0 );
  }

 return( t / 2.0 * std::transform_reduce(
                      z.cbegin() , z.cend() , 0.0 , std::plus<>() ,
                      []( double zj ) {
                       return( zj * zj );
                       } ) );
 }

/*--------------------------------------------------------------------------*/

int MasterProblemBlock::add_cut( int k , int slot ,
                                 std::vector< double > && g , double alpha ,
                                 bool is_vert )
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::add_cut: hard-component index out of range" ) );
 if( slot < 0 || slot >= int( slot_owner.size() ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::add_cut: slot out of range" ) );

 auto pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  throw( std::logic_error(
       "MasterProblemBlock::add_cut: HardCmps[k] is not a "
       "PolyhedralFunctionBlock" ) );

 const double incoming_b = get_stored_constant( k , g , alpha , is_vert );

 gather_cut( k , g , "add_cut" );

 if( ! IsPrimal )
  for( auto & gj : g )
   gj = - gj;

 // defensive eviction: the caller may treat `slot` as a *global* pool index
 // (one occupant across all k), and reassign `slot` to a new component
 // without an explicit remove_cut(k', slot) call. Silently re-claim the
 // slot regardless of who owned it (single-occupancy write-through)
 if( slot_owner[ slot ] >= 0 )
  remove_cut( slot_owner[ slot ] , slot );

 // the new cut is appended to the end of v_A/v_b of PolyhedralFunction;
 // record the resulting local index in slot_local. No NBModification
 // reload is needed in linearized-primal rep: the PolyhedralFunctionBlock
 // dispatcher reacts to PolyhedralFunctionModAddd with a single
 // add_dynamic_constraints(f_const, newc, eNoBlck) call, which surfaces
 // as a BlockModAdd<FRowConstraint> picked up by the attached Solver
 // via the standard dynamic_modification -> add_dynamic_constraint path
 //
 // The caller always passes the physical cut (g, alpha). MPB stores the row in
 // the active representation: primal raw keeps it as-is, while the dual stores
 // the row with the sign required by the coupling equations.
 const int new_local = int( pfb->get_PolyhedralFunction().get_nrows() );
 pfb->get_PolyhedralFunction().add_row( std::move( g ) , incoming_b ,
                                        eModBlck , is_vert );
 slot_owner[ slot ] = k;
 slot_local[ slot ] = new_local;
 f_raw_alpha[ slot ] = alpha;
 auto & lts = local_to_slot[ k ];
 if( int( lts.size() ) <= new_local )
  lts.resize( new_local + 1 , -1 );
 lts[ new_local ] = slot;
 cut_index_add( k , slot ,
		pfb->get_PolyhedralFunction().get_A()[ new_local ] , is_vert );
 return( kCutInserted );
 }

/*--------------------------------------------------------------------------*/

int MasterProblemBlock::add_cut( int k , std::vector< double > && g ,
                                 double alpha , bool is_vert )
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( -1 );

 // pick the first slot not holding a cut of HardCmps[k]
 for( int slot = 0 ; slot < int( slot_owner.size() ) ; ++slot )
  if( slot_owner[ slot ] != k ) {
   add_cut( k , slot , std::move( g ) , alpha , is_vert );
   return( slot );
   }
 return( -1 );
 }

/*--------------------------------------------------------------------------*/

int MasterProblemBlock::get_bundle_size( int k ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( 0 );
 auto pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( 0 );
 return( int( pfb->get_PolyhedralFunction().get_nrows() ) );
 }

/*--------------------------------------------------------------------------*/

int MasterProblemBlock::get_diagonal_count( int k ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( 0 );
 const auto pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( 0 );
 auto & pf = const_cast< PolyhedralFunctionBlock * >( pfb )
                 ->get_PolyhedralFunction();
 const auto n = pf.get_nrows();
 int total = 0;
 for( PolyhedralFunction::Index i = 0 ; i < n ; ++i )
  if( ! pf.is_row_vertical( i ) )
   ++total;
 return( total );
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::is_bundle_empty( void ) const
{
 /* Every row counts here, vertical ones included: this answers "is there
  * anything at all in some B^k", which is what decides whether the master
  * is worth solving, and a vertical row does constrain d even though it
  * carries no convexity mass [cf. get_diagonal_count()]. */

 return( std::all_of( HardCmps.cbegin() , HardCmps.cend() ,
                      []( const Block * b ) {
                       const auto pfb =
                        memo_cast< const PolyhedralFunctionBlock * >( b );
                       return( ! pfb ||
                               const_cast< PolyhedralFunctionBlock * >( pfb )
                               ->get_PolyhedralFunction().get_nrows() == 0 );
                       } ) );
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::has_pinned_empty_cmp( void ) const
{
 // detect a hard component whose per-cmp simplex row
 //     sum_i theta^k_i + gamma^k = lambda
 // forces lambda = 0: gamma^k is fixed to 0 (no individual lower bound
 // LB^k installed on this PFB) *and* B^k has no diagonal row. With r and
 // omega fixed to 0 this contradicts lambda + r - omega = 1 and a solve
 // would be reported as kError / kInfeasible by the inner Solver; with a
 // finite global lower bound, r being free, lambda = 0 is admissible, but
 // the component is reported all the same. A caller of the master can use
 // this hook to give cuts of the component before solving
 for( int k = 0 ; k < int( HardCmps.size() ) ; ++k ) {
  auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
  if( ! pfb )
   continue;
  // only the diagonal rows carry the convexity mass: a B^k of vertical
  // rows alone leaves the simplex row as empty as no rows at all
  if( get_diagonal_count( k ) > 0 )
   continue;  // B^k non-empty for this cmp, row is satisfiable

  // B^k empty for this cmp: check gamma^k
  auto * gv = pfb->get_static_variable< ColVariable >( "PolyF_gamma" );
  if( gv && gv->is_fixed() )
   return( true );
  }
 return( false );
 }

/*--------------------------------------------------------------------------*/

PolyhedralFunctionBlock *
MasterProblemBlock::pfb_at( const std::vector< Block * > & HardCmps ,
                            int k , const char * fn )
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  throw( std::invalid_argument(
       std::string( "MasterProblemBlock::" ) + fn +
       ": hard-component index out of range" ) );
 auto pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  throw( std::logic_error(
       std::string( "MasterProblemBlock::" ) + fn +
       ": HardCmps[k] is not a PolyhedralFunctionBlock" ) );
 return( pfb );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::remove_cut( int k , int slot )
{
 auto pfb = pfb_at( HardCmps , k , "remove_cut" );
 if( slot < 0 || slot >= int( slot_owner.size() ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::remove_cut: slot out of range" ) );

 const int loc = local_of( k , slot );
 if( loc < 0 )
  return;  // already empty

 // remove the row from PolyhedralFunction and patch the slot<->local maps:
 // every row of HardCmps[k] past loc shifts down by one, the slot itself
 // becomes empty
 pfb->get_PolyhedralFunction().delete_row(
                                       PolyhedralFunction::Index( loc ) );
 slot_owner[ slot ] = -1;
 slot_local[ slot ] = -1;
 auto & lts = local_to_slot[ k ];
 if( loc < int( lts.size() ) ) {
  lts.erase( lts.begin() + loc );
  for( int i = loc ; i < int( lts.size() ) ; ++i )
   if( lts[ i ] >= 0 )
    slot_local[ lts[ i ] ] = i;
  }
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::remove_cuts( int k ,
				      const std::vector< int > & slots )
{
 auto pfb = pfb_at( HardCmps , k , "remove_cuts" );
 Subset rows;
 rows.reserve( slots.size() );
 for( auto slot : slots ) {
  if( slot < 0 || slot >= int( slot_owner.size() ) )
   throw( std::invalid_argument(
     "MasterProblemBlock::remove_cuts: slot out of range" ) );
  const int loc = local_of( k , slot );
  if( loc >= 0 )
   rows.push_back( Index( loc ) );
  }
 std::sort( rows.begin() , rows.end() );
 rows.erase( std::unique( rows.begin() , rows.end() ) , rows.end() );

 if( rows.size() <= 1 ) {  // one row: the same as remove_cut()
  for( auto slot : slots )
   remove_cut( k , slot );
  return;
  }

 // the slots become empty, and their rows are marked in local_to_slot
 auto & lts = local_to_slot[ k ];
 for( auto slot : slots ) {
  const int loc = local_of( k , slot );
  if( loc < 0 )
   continue;
  slot_owner[ slot ] = -1;
  slot_local[ slot ] = -1;
  if( loc < int( lts.size() ) )
   lts[ loc ] = -2;
  }

 pfb->get_PolyhedralFunction().delete_rows( std::move( rows ) , true );

 // compact local_to_slot over the rows that are left, renumbering them
 int i = 0;
 for( int j = 0 ; j < int( lts.size() ) ; ++j )
  if( lts[ j ] != -2 ) {
   if( ( lts[ i ] = lts[ j ] ) >= 0 )
    slot_local[ lts[ i ] ] = i;
   ++i;
   }
 lts.resize( i );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::modify_cut( int k , int slot ,
                                     std::vector< double > && g ,
                                     double alpha )
{
 auto pfb = pfb_at( HardCmps , k , "modify_cut" );
 const int loc = local_of( k , slot );
 if( loc < 0 )
  throw( std::invalid_argument(
       "MasterProblemBlock::modify_cut: slot empty or out of range" ) );

 // mirror the on-insert conversion done in add_cut(): callers pass the
 // physical cut (g, alpha), MPB stores the active primal/dual representation.
 auto & poly = pfb->get_PolyhedralFunction();
 const bool is_vert = poly.is_row_vertical( PolyhedralFunction::Index( loc ) );

 const double b_store = get_stored_constant( k , g , alpha , is_vert );
 gather_cut( k , g , "modify_cut" );
 if( ! IsPrimal )
  for( auto & gj : g )
   gj = - gj;

 poly.modify_row( PolyhedralFunction::Index( loc ),
                 std::move( g ), b_store,
                 eModBlck, is_vert );
 f_raw_alpha[ slot ] = alpha;
 cut_index_add( k , slot , poly.get_A()[ loc ] , is_vert );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::modify_alpha( int k , int slot , double alpha )
{
 auto pfb = pfb_at( HardCmps , k , "modify_alpha" );
 const int loc = local_of( k , slot );
 if( loc < 0 )
  throw( std::invalid_argument(
       "MasterProblemBlock::modify_alpha: slot empty or out of range" ) );

 // mirror the on-insert conversion. The stored row may be dual-signed, so
 // recover the physical g before converting the new physical alpha.
 auto & poly = pfb->get_PolyhedralFunction();
 const bool is_vert = poly.is_row_vertical( PolyhedralFunction::Index( loc ) );

 std::vector< double > physical_g;
 const auto & A = poly.get_A();
 if( loc >= 0 && loc < int( A.size() ) ) {
  physical_g = A[ loc ];
  if( ! IsPrimal )
   for( auto & gj : physical_g )
    gj = - gj;
  }
 const double b_store =
  get_stored_constant( k , physical_g , alpha , is_vert );

 poly.modify_constant( PolyhedralFunction::Index( loc ) , b_store );
 f_raw_alpha[ slot ] = alpha;
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::shift_cuts( int k , const std::vector< int > & slots ,
                                     const std::vector< double > & delta )
{
 auto pfb = pfb_at( HardCmps , k , "shift_cuts" );
 auto & poly = pfb->get_PolyhedralFunction();

 for( auto slot : slots ) {
  const int loc = local_of( k , slot );
  if( loc < 0 )
   continue;

  const auto li = PolyhedralFunction::Index( loc );
  if( poly.is_row_vertical( li ) )
   continue;   // the domain does not move with the linear part

  // the row as it is stored, back into the space the caller speaks
  std::vector< double > g = poly.get_A()[ loc ];
  if( ! IsPrimal )
   for( auto & gj : g )
    gj = - gj;

  /* The constant moves with the subgradient wherever it depends on it.
   * Rather than recovering the raw alpha out of what is stored, which asks
   * for undoing a different expression in each of the four representations,
   * the shift of the stored constant is read off get_stored_constant()
   * itself: that function is affine in ( g , alpha ), so evaluating it on
   * the two subgradients with alpha = 0 leaves exactly the term that
   * depends on g, whatever the representation is, and the alpha of the cut
   * cancels out. */
  const double b_old_g = get_stored_constant( k , g , 0.0 , false );

  // g is local to the support of k, delta is in the master space
  for( Index i = 0 ; i < g.size() ; ++i ) {
   const auto j = hard_glob( k , i );
   if( j < delta.size() )
    g[ i ] += delta[ j ];
   }

  const double b_new_g = get_stored_constant( k , g , 0.0 , false );
  const double b_store = poly.get_b()[ loc ] + ( b_new_g - b_old_g );

  if( ! IsPrimal )
   for( auto & gj : g )
    gj = - gj;

  poly.modify_row( li , std::move( g ) , b_store , eModBlck , false );
  cut_index_add( k , slot , poly.get_A()[ loc ] , false );
  }
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_theta( int k , int slot ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( 0.0 );
 const int loc = local_of( k , slot );
 if( loc < 0 )
  return( 0.0 );

 const auto * pfb =
     memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( 0.0 );

 return( pfb->get_row_multiplier(
          PolyhedralFunctionBlock::Index( loc ) ) );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_gamma( int k ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( 0.0 );

 const auto * pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( 0.0 );

 if( IsPrimal ) {
  auto * mpfb = const_cast< PolyhedralFunctionBlock * >( pfb );
  auto & poly = mpfb->get_PolyhedralFunction();

  // gamma is the multiplier of the bound of v^k, hence it is zero where the
  // bound is not active: there the rest of the masses below is the error of
  // the dual values, which times F_k( x_bar ) - LB^k would weaken the
  // constant of the aggregate [see get_raw_aggregated_alpha_with_LB()]
  if( ! poly.is_bound_set() )
   return( 0.0 );
  const double bound = poly.get_global_bound();
  const double v = mpfb->get_v()->get_value();
  const double slack = poly.is_convex() ? v - bound : bound - v;
  if( slack > 1e-6 * std::max( { 1.0 , std::abs( bound ) , std::abs( v ) } ) )
   return( 0.0 );

  double diagonal_mass = 0.0;
  for( PolyhedralFunction::Index i = 0 ; i < poly.get_nrows() ; ++i )
   if( ! poly.is_row_vertical( i ) )
    diagonal_mass += pfb->get_row_multiplier( i );

  // the mass of the rows of each component is lambda, i.e., that of the
  // proximal term and of the level row less the multiplier r of the global
  // lower bound row, and in pure level that of the level row less r
  const double gamma = get_lambda() - diagonal_mass;
  return( gamma > 0.0 ? gamma : 0.0 );
  }

 auto * gamma =
  const_cast< PolyhedralFunctionBlock * >( pfb )
    ->get_static_variable< ColVariable >( "PolyF_gamma" );
 if( ! gamma )
  return( 0.0 );

 return( pfb->get_v_scale() * gamma->get_value() );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_component_mass( int k ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( 0.0 );

 const auto * pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( 0.0 );

 auto & poly =
  const_cast< PolyhedralFunctionBlock * >( pfb )->get_PolyhedralFunction();
 double mass = get_gamma( k );
 for( PolyhedralFunction::Index i = 0 ; i < poly.get_nrows() ; ++i )
  if( ! poly.is_row_vertical( i ) )
   mass += pfb->get_row_multiplier( i );

 return( mass > 0.0 ? mass : 0.0 );
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::get_aggregate_combination(
                    int k , std::vector< std::pair< int , double > > & comb ,
                    double eps , bool all_rows ) const
{
 comb.clear();
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( false );

 const auto * pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( false );

 auto & poly =
  const_cast< PolyhedralFunctionBlock * >( pfb )->get_PolyhedralFunction();

 // the rows with a positive multiplier, by slot, and the masses of the
 // diagonal and of the vertical ones
 std::vector< bool > vert;
 double diag_mass = 0.0;
 double vert_mass = 0.0;
 for( int s = 0 ; s < int( slot_owner.size() ) ; ++s ) {
  if( slot_owner[ s ] != k )
   continue;
  const auto loc = PolyhedralFunction::Index( slot_local[ s ] );
  const double th = pfb->get_row_multiplier( loc );
  if( ! ( th > 0.0 ) )
   continue;
  const bool v = poly.is_row_vertical( loc );
  ( v ? vert_mass : diag_mass ) += th;
  comb.emplace_back( s , th );
  vert.push_back( v );
  }

 // a convex combination of the diagonal rows, with the vertical ones on the
 // same scale if all_rows; else a convex one of the vertical rows
 const bool vertical = ! ( diag_mass > eps );
 const double mass = vertical ? vert_mass : diag_mass;
 if( ! ( mass > eps ) ) {
  comb.clear();
  return( vertical );
  }

 std::size_t j = 0;
 for( std::size_t i = 0 ; i < comb.size() ; ++i )
  if( vertical ? vert[ i ] : ( all_rows || ! vert[ i ] ) )
   comb[ j++ ] = { comb[ i ].first , comb[ i ].second / mass };
 comb.resize( j );

 return( vertical );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_alpha( int k , int slot ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( 0.0 );
 const int loc = local_of( k , slot );
 if( loc < 0 )
  return( 0.0 );

 const auto pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( 0.0 );
 const auto & b = const_cast< PolyhedralFunctionBlock * >( pfb )
                       ->get_PolyhedralFunction().get_b();
 if( loc >= int( b.size() ) )
  return( 0.0 );
 return( b[ loc ] );
 }

/*--------------------------------------------------------------------------*/

int MasterProblemBlock::find_identical_cut(
                         int k , const std::vector< double > & gin ,
                         bool is_vert ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( -1 );

 // the rows are local to the support of k: a dense g is compared on it, and
 // it is a copy of none of them if it is not 0 out of it
 std::vector< double > gl;
 const bool dense = ( ! HardLocal2Global.empty() ) &&
                    ( gin.size() == std::size_t( NumVars ) ) &&
                    ( gin.size() != HardLocal2Global[ k ].size() );
 if( dense && ( ! gather_dense( k , gin , gl ) ) )
  return( -1 );
 const auto & g = dense ? gl : gin;

 const auto pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( -1 );

 auto & poly = const_cast< PolyhedralFunctionBlock * >( pfb )
                    ->get_PolyhedralFunction();
 const auto & A = poly.get_A();

 // the table of the rows of HardCmps[ k ], built if it is not there or if
 // it has too many stale slots
 if( cut_index.size() != HardCmps.size() ) {
  cut_index.clear();
  cut_index.resize( HardCmps.size() );
  cut_index_n.assign( HardCmps.size() , Inf< std::size_t >() );
  }
 // with few rows they are compared one by one, which costs less than
 // keeping their table, which is then not kept [see cut_index]
 if( A.size() < CutIndexMinRows ) {
  cut_index[ k ].clear();
  cut_index_n[ k ] = Inf< std::size_t >();
  int found = -1;
  const auto & lts = local_to_slot[ k ];
  const int nr = std::min( int( lts.size() ) , int( A.size() ) );
  for( int loc = 0 ; loc < nr ; ++loc ) {
   const int slot = lts[ loc ];
   if( ( slot < 0 ) || ( ( found >= 0 ) && ( slot > found ) ) )
    continue;
   if( poly.is_row_vertical( PolyhedralFunction::Index( loc ) ) != is_vert )
    continue;
   if( A[ loc ].size() != g.size() )
    continue;
   bool same = true;
   for( std::size_t j = 0 ; j < g.size() ; ++j )
    if( A[ loc ][ j ] != ( IsPrimal ? g[ j ] : - g[ j ] ) ) {
     same = false;
     break;
     }
   if( same )
    found = slot;
   }
  return( found );
  }

 if( cut_index_n[ k ] > 2 * A.size() + 64 ) {
  cut_index[ k ].clear();
  cut_index_n[ k ] = 0;
  const auto & lts = local_to_slot[ k ];
  const int nr = std::min( int( lts.size() ) , int( A.size() ) );
  for( int loc = 0 ; loc < nr ; ++loc )
   if( lts[ loc ] >= 0 )
    cut_index_add( k , lts[ loc ] , A[ loc ] ,
		   poly.is_row_vertical( PolyhedralFunction::Index( loc ) ) );
  }

 // g as it is stored [see add_cut()]
 std::vector< double > neg;
 if( ! IsPrimal ) {
  neg.resize( g.size() );
  for( std::size_t j = 0 ; j < g.size() ; ++j )
   neg[ j ] = - g[ j ];
  }
 const auto & row = IsPrimal ? g : neg;

 // the rows of the slots with the hash of g are compared with it,
 // and the smallest slot holding a copy is returned
 const auto it = cut_index[ k ].find( row_hash( row , is_vert ) );
 if( it == cut_index[ k ].end() )
  return( -1 );

 int found = -1;
 for( const int slot : it->second ) {
  if( ( found >= 0 ) && ( slot >= found ) )
   continue;
  const int loc = local_of( k , slot );
  if( ( loc < 0 ) || ( loc >= int( A.size() ) ) )
   continue;
  if( poly.is_row_vertical( PolyhedralFunction::Index( loc ) ) != is_vert )
   continue;
  if( ( A[ loc ].size() == row.size() ) &&
      std::equal( row.begin() , row.end() , A[ loc ].begin() ) )
   found = slot;
  }

 return( found );
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::cut_index_add( int k , int slot ,
					const std::vector< double > & row ,
					bool is_vert ) const
{
 if( ( k >= int( cut_index.size() ) ) ||
     ( cut_index_n[ k ] == Inf< std::size_t >() ) )
  return;
 cut_index[ k ][ row_hash( row , is_vert ) ].push_back( slot );
 ++cut_index_n[ k ];
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::gather_cut( int k , std::vector< double > & g ,
                                     const char * who ) const
{
 // a dense g is gathered on the support of k, out of which it must be 0
 if( ( ! HardLocal2Global.empty() ) && ( g.size() == std::size_t( NumVars ) )
     && ( g.size() != HardLocal2Global[ k ].size() ) ) {
  std::vector< double > gl;
  if( ! gather_dense( k , g , gl ) )
   throw( std::invalid_argument( std::string( "MasterProblemBlock::" ) +
                                 who + ": the cut has a nonzero "
                                 "coefficient out of the support of its "
                                 "component" ) );
  g = std::move( gl );
  }
 if( g.size() != hard_size( k ) )
  throw( std::invalid_argument( std::string( "MasterProblemBlock::" ) + who +
                                ": the cut has neither NumVars entries nor "
                                "those of the support of its component" ) );
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::gather_dense( int k ,
                                       const std::vector< double > & g ,
                                       std::vector< double > & gl ) const
{
 // S_k has distinct entries, hence g is 0 out of it iff it has there as
 // many nonzeros as in all
 const auto & map = HardLocal2Global[ k ];
 gl.resize( map.size() );
 std::size_t nz = 0;
 for( std::size_t i = 0 ; i < map.size() ; ++i )
  if( ( gl[ i ] = g[ map[ i ] ] ) != 0 )
   ++nz;
 return( std::size_t( std::count_if( g.begin() , g.end() ,
                                     []( double gj ) { return( gj != 0 ); } )
                      ) == nz );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::hard_dot( int k , const std::vector< double > & g ,
                                    const std::vector< double > & x ) const
{
 double dot = 0.0;
 if( ( ! HardLocal2Global.empty() ) && ( k >= 0 ) &&
     ( k < int( HardLocal2Global.size() ) ) &&
     ( g.size() == HardLocal2Global[ k ].size() ) ) {
  const auto & map = HardLocal2Global[ k ];
  for( std::size_t i = 0 ; i < g.size() ; ++i )
   if( map[ i ] < x.size() )
    dot += g[ i ] * x[ map[ i ] ];
  return( dot );
  }

 const std::size_t n = std::min( g.size() , x.size() );
 for( std::size_t j = 0 ; j < n ; ++j )
  dot += g[ j ] * x[ j ];
 return( dot );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_stored_constant(
                         int k , const std::vector< double > & g ,
                         double alpha , bool is_vert ) const
{
 double stored = alpha;
 if( is_vert ) {
  // A vertical cut is reference-independent in the absolute x-space, but in
  // displacement coordinates x = x_ref + d its constant is
  //     alpha + g . x_ref .
  // Unlike a diagonal cut, it carries no F_k( x_bar ) term. Iterate form uses
  // the absolute x and therefore keeps the raw alpha unchanged.
  if( ! f_v2_form )
   stored += hard_dot( k , g , IsPrimal ? f_x_bar : cut_ref() );
  /* Unlike a diagonal row, a vertical one keeps its constant as it is: the
   * dual storage negates the g of every row [see add_cut()], and negating
   * the constant along with it would turn A x + b <= 0 into A x + b >= 0,
   * i.e., into the opposite half-space. What it does share with a diagonal
   * row is the sense of the function, and with the opposite sign: the v
   * coefficient, which is what orients a diagonal row, is zero here, so it
   * is the sense of the master that decides on which side the constant has
   * to stand. Getting this wrong does not make the master unsolvable, it
   * makes the multiplier of the row unattractive, so the cut sits there and
   * is never taken and the stability centre stops moving. */

  if( ( ! IsPrimal ) && IsConvex )
   stored = - stored;

  return( stored );
  }

 if( IsPrimal ) {
  if( f_v2_form || k < 0 || k >= int( f_F_at_x_bar.size() ) )
   return( stored );

  return( stored + hard_dot( k , g , f_x_bar ) - f_F_at_x_bar[ k ] );
  }

 if( k < 0 || k >= int( f_F_at_x_bar.size() ) )
  return( stored );

 if( f_v2_form )   // iterate form: g . x_bar lives in the linear z term
  stored = - alpha + f_F_at_x_bar[ k ];
 else {
  stored = f_F_at_x_bar[ k ] - alpha - hard_dot( k , g , cut_ref() );
  }

 if( ! IsConvex )
  stored = - stored;

 return( stored );
}

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::refreshed_constant(
                         int k , const std::vector< double > & Ai ,
                         double raw , bool is_vert ) const
{
 // the same affine expression of get_stored_constant(), with g . x as
 // hi + lo [see dot2()] and the terms summed by two_sum(); the dual MP
 // stores - g
 const double gsgn = IsPrimal ? 1.0 : -1.0;
 const bool has_F = ( ! is_vert ) && ( k >= 0 ) &&
                    ( k < int( f_F_at_x_bar.size() ) );
 const bool has_dot = ( ! f_v2_form ) && ( is_vert || has_F );
 double hi = 0.0 , lo = 0.0;
 if( has_dot ) {
  const auto & x = IsPrimal ? f_x_bar : cut_ref();
  if( HardLocal2Global.empty() || ( k < 0 ) ||
      ( Ai.size() != HardLocal2Global[ k ].size() ) )
   dot2( Ai , x , hi , lo );
  else {  // Ai is on the support of k
   const auto & S = HardLocal2Global[ k ];
   std::vector< double > xk( S.size() , 0.0 );
   for( std::size_t li = 0 ; li < S.size() ; ++li )
    if( S[ li ] < x.size() )
     xk[ li ] = x[ S[ li ] ];
   dot2( Ai , xk , hi , lo );
   }
  }
 hi *= gsgn;
 lo *= gsgn;

 // the stored constant is c_r raw + c_d ( g . x ) + c_F F_k
 double c_r = 1.0 , c_d = 0.0 , c_F = 0.0;
 if( is_vert )
  c_d = has_dot ? 1.0 : 0.0;
 else
  if( IsPrimal ) {
   if( has_F && ( ! f_v2_form ) ) {
    c_d = 1.0;
    c_F = -1.0;
    }
   }
  else
   if( has_F ) {
    c_r = -1.0;
    c_d = f_v2_form ? 0.0 : -1.0;
    c_F = 1.0;
    }

 double sum = c_r * raw , err = 0.0 , e;
 if( c_F != 0.0 ) {
  two_sum( sum , c_F * f_F_at_x_bar[ k ] , sum , e );
  err += e;
  }
 if( c_d != 0.0 ) {
  two_sum( sum , c_d * hi , sum , e );
  err += e + c_d * lo;
  }
 sum += err;

 if( is_vert )
  return( ( ( ! IsPrimal ) && IsConvex ) ? - sum : sum );

 return( ( ( ! IsPrimal ) && ( ! IsConvex ) && has_F ) ? - sum : sum );
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::is_stronger_constant(
                         int k , double old_constant , double new_constant ,
                         double tolerance ) const
{
 auto pfb = pfb_at( HardCmps , k , "is_stronger_constant" );
 auto & poly = pfb->get_PolyhedralFunction();

 if( poly.is_convex() )
  return( new_constant > old_constant + tolerance );

 return( new_constant < old_constant - tolerance );
}

/*--------------------------------------------------------------------------*/

const std::vector< double > &
                MasterProblemBlock::get_subgradient( int k , int slot ) const
{
 static const std::vector< double > empty_vec;

 if( k < 0 || k >= int( HardCmps.size() ) )
  return( empty_vec );
 const int loc = local_of( k , slot );
 if( loc < 0 )
  return( empty_vec );

 const auto pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( empty_vec );
 const auto & A = const_cast< PolyhedralFunctionBlock * >( pfb )
                       ->get_PolyhedralFunction().get_A();
 if( loc >= int( A.size() ) )
  return( empty_vec );
 return( A[ loc ] );
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::is_subgradient( int k , int slot ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( false );
 const int loc = local_of( k , slot );
 if( loc < 0 )
  return( false );

 const auto pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( false );
 return( ! const_cast< PolyhedralFunctionBlock * >( pfb )
              ->get_PolyhedralFunction().is_row_vertical(
                                        PolyhedralFunction::Index( loc ) ) );
 }

/*--------------------------------------------------------------------------*/

int MasterProblemBlock::get_vertical_count( int k ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( 0 );
 const auto pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( 0 );
 auto & pf = const_cast< PolyhedralFunctionBlock * >( pfb )
                 ->get_PolyhedralFunction();
 const auto n = pf.get_nrows();
 int total = 0;
 for( PolyhedralFunction::Index i = 0 ; i < n ; ++i )
  if( pf.is_row_vertical( i ) )
   ++total;
 return( total );
 }

/*--------------------------------------------------------------------------*/

int MasterProblemBlock::get_vertical_count( void ) const
{
 int total = 0;
 for( int k = 0 ; k < int( HardCmps.size() ) ; ++k )
  total += get_vertical_count( k );
 return( total );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::easy_value( int k ,
                                       const std::vector< double > & d )
 const
{
 const int easy_k = int( std::count( IsEasyCmp.cbegin() ,
                                    IsEasyCmp.cbegin() + k , true ) );
 if( easy_k >= int( EasyCmps.size() ) ||
     easy_k >= int( EasyCmps_SB.size() ) )
  return( Inf< double >() );

 // each Objective with its weight as seen from the master
 double value = weighted_objective_value( easy_block( easy_k ) );

 auto * lbf = EasyCmps[ easy_k ];
 for( Index i = 0 ; i < lbf->get_num_active_var() ; ++i ) {
  const Index j = easy_local_to_global( Index( easy_k ) , i );
  if( j >= f_x_bar.size() || j >= d.size() )
   return( Inf< double >() );

  if( ! lbf->get_Lagrangian_term( i ) )
   return( Inf< double >() );

  value += ( f_x_bar[ j ] + d[ j ] ) * easy_term_value( easy_k , i );
  }

 // For positive mass, the homogeneous inner solution gives lambda times
 // the original easy value. Recover its unit-size value without changing
 // the master solution.
 const double lambda_value = get_lambda();
 if( ! ( lambda_value > 0.0 ) )
  throw( std::logic_error(
       "MasterProblemBlock::easy_value: easy-component value "
       "reconstruction requires positive lambda" ) );
 value /= lambda_value;

 // A concave maximisation is represented as the minimisation of -F: return
 // the easy value in those same internal units.
 return( IsConvex ? - value : value );

 }  // end( MasterProblemBlock::easy_value )

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_FiBLambda( int k ) const
{
 // Easy components are represented exactly in the dual master. Therefore,
 // for a global easy-component index k, return its true value at the
 // tentative point x_bar + d*, rather than a translated model value.
 if( ( ! IsPrimal ) && k >= 0 && k < int( IsEasyCmp.size() ) &&
     IsEasyCmp[ k ] )
  return( easy_value( k , get_d_vector() ) );

 // k is the index among all the components, that of the hard ones is the
 // position among them [see configure()]
 if( ( k >= 0 ) && ( k < int( IsEasyCmp.size() ) ) )
  k = int( std::count( IsEasyCmp.cbegin() , IsEasyCmp.cbegin() + k ,
                       false ) );

 if( IsPrimal ) {
  // primal linearized rep: every hard component k owns its own epigraph
  // variable f_v inside the PolyhedralFunctionBlock; the master-side
  // Var_v_hard is unused. k in [0, NoHardCmps) returns v^k* of
  // that component; k == -1 (default) sums v^k* over every hard cmp.
  // The proximal/level stabilization terms on d / v are not subtracted
  // out: what is returned is the "model value" v*
  auto delta_v_of = [ this ]( int kk ) -> double {
   if( kk < 0 || kk >= int( HardCmps.size() ) )
    return( 0.0 );
   auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ kk ] );
   if( ! pfb )
    return( 0.0 );
   const auto * v = pfb->get_v();
   if( ! v )
    return( 0.0 );

   const double reference =
    ( f_v2_form && kk < int( f_F_at_x_bar.size() ) )
    ? f_F_at_x_bar[ kk ] : 0.0;
   return( v->get_value() - reference );
   };
  if( k >= 0 )
   return( delta_v_of( k ) );

  double sum = 0.0;
  for( int kk = 0 ; kk < int( HardCmps.size() ) ; ++kk )
   sum += delta_v_of( kk );

  const auto d = get_d_vector();
  const std::size_t n = std::min( d.size() , f_linear_part.size() );
  double bd = 0.0;
  for( std::size_t j = 0 ; j < n ; ++j )
   bd += f_linear_part[ j ] * d[ j ];
  sum += bd;

  /* What the 0-th component predicts is its own change from the stability
   * centre, and with a quadratic one that is not just b . d:
   *
   *   ( rho / 2 ) || x_bar + d ||^2 - ( rho / 2 ) || x_bar ||^2 =
   *   rho x_bar . d + ( rho / 2 ) || d ||^2 .
   *
   * The term is quadratic in the step, hence invisible where the steps are
   * small and decisive where they are not: leaving it out makes the master
   * promise a decrease the function does not deliver [see
   * set_zeroth_quadratic()]. */

  // the model is max{ f_B , LB }: a Solver of the master that gives the
  // v^k of the pieces alone, with the global lower bound row active above
  // them, leaves the value of the model at that of the row, which is a
  // lower bound whatever the sense, that of the dual master only; the row
  // does not carry the quadratic 0-th component, which is added after
  if( std::isfinite( f_global_LB_xbar ) )
   sum = std::max( sum , global_LB_displacement() );

  return( sum + zeroth_quadratic_change( d ) );
  }

 // dual MP: v*[k] is the cutting-plane model's *predicted decrease*,
 // not the aggregated linearization error Sigma_k; d* = - t~ z*, with z*
 // the normalized aggregate [see get_step_scale()]
 const double step_scale = get_step_scale();
 auto has_model_row = [ this ]( int kk ) -> bool {
  if( kk < 0 || kk >= int( HardCmps.size() ) )
   return( false );

  if( kk < int( f_LB_raw.size() ) && std::isfinite( f_LB_raw[ kk ] ) )
   return( true );

  const auto * pfb =
   memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ kk ] );
  if( ! pfb )
   return( false );

  auto & poly =
   const_cast< PolyhedralFunctionBlock * >( pfb )->get_PolyhedralFunction();
  const auto n = poly.get_nrows();
  for( PolyhedralFunction::Index i = 0 ; i < n ; ++i )
   if( ! poly.is_row_vertical( i ) )
    return( true );

  return( false );
  };

 if( k >= 0 ) {
  if( ! has_model_row( k ) )
   return( Inf< double >() );

  // v*[k] = < z*[k] , d* > - Sigma*[k]; with the trust region d* is not a
  // multiple of z*, and it is read as it is [see get_d_vector()]
  const double sigma_k = get_aggregated_alpha( k );
  const auto zk = get_aggregated_subgradient( k );
  const auto zt = has_trust_region() ? get_d_vector() : get_z_vector();
  double dot = 0.0;
  const std::size_t n = std::min( zk.size() , zt.size() );
  for( std::size_t j = 0 ; j < n ; ++j )
   dot += zk[ j ] * zt[ j ];
  return( has_trust_region() ? dot - sigma_k
                             : - sigma_k - step_scale * dot );
  }

 for( int kk = 0 ; kk < int( HardCmps.size() ) ; ++kk )
  if( ! has_model_row( kk ) )
   return( Inf< double >() );

 // total v* = -( Sigma + t~ ||z*||^2 ); with the trust region d* is not a
 // multiple of z*, and v* = < z* , d* > - Sigma, i.e., - ( Sigma +
 // t || z* ||_1 ) at the optimum [see get_conjugate_stabilization()]
 if( has_trust_region() )
  return( get_Gid_aggregate() - get_aggregated_alpha( -1 ) );

 return( - ( get_aggregated_alpha( -1 ) +
             step_scale * get_dual_norm_squared() ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::get_model_values( std::vector< double > & v ,
                                           const std::vector< double > & d )
 const
{
 const auto dstar = d.empty() ? get_d_vector() : std::vector< double >();
 const auto & dd = d.empty() ? dstar : d;

 const Index NC = IsEasyCmp.empty() ? Index( HardCmps.size() )
                                    : Index( IsEasyCmp.size() );
 v.assign( NC + 1 , - Inf< double >() );

 // the rows are  v_k >= A_i d + b_i  in the primal form, where the iterate
 // one has x_bar + d in place of d and is not translated by F_k( x_bar ); the
 // dual form has A_i = - g_i and as b_i the linearization error at the point
 // the rows are written at: x_bar, or the reference of the lazy form, or 0
 // in the iterate one, with the sign of the sense of the master
 const auto & xref = cut_ref();
 const bool iterate = ( f_v2_form != 0 );
 const bool lazy = ( ! IsPrimal ) && ( ! iterate ) && ( f_xref_tol > 0.0 ) &&
                   ( xref.size() == f_x_bar.size() ) &&
                   ( &xref != &f_x_bar );
 std::vector< double > x( dd );  // the point in the frame of the rows
 if( iterate || lazy )
  for( std::size_t j = 0 ; j < std::min( x.size() , f_x_bar.size() ) ; ++j )
   x[ j ] += f_x_bar[ j ] - ( lazy ? xref[ j ] : 0.0 );

 double sum = 0.0;
 for( Index k = 0 , h = 0 ; k < NC ; ++k ) {
  if( ( ! IsEasyCmp.empty() ) && IsEasyCmp[ k ] ) {
   v[ k ] = easy_value( int( k ) , dd );
   sum += v[ k ];
   continue;
   }

  const auto Fk = h < f_F_at_x_bar.size() ? f_F_at_x_bar[ h ] : 0.0;
  if( auto pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ h ] ) ) {
   auto & pf = pfb->get_PolyhedralFunction();
   const auto & A = pf.get_A();
   const auto & b = pf.get_b();
   for( std::size_t i = 0 ; i < std::min( A.size() , b.size() ) ; ++i ) {
    if( pf.is_row_vertical( PolyhedralFunction::Index( i ) ) )
     continue;
    const auto Ax = hard_dot( int( h ) , A[ i ] , x );
    const auto val = IsPrimal ? Ax + b[ i ] - ( iterate ? Fk : 0.0 )
                              : - Ax - ( IsConvex ? b[ i ] : - b[ i ] );
    v[ k ] = std::max( v[ k ] , val );
    }
   // a bound that is not that of set_LB() is that of set_fictitious_LB()
   if( ( h < f_LB_raw.size() ) && std::isfinite( f_LB_raw[ h ] ) )
    v[ k ] = std::max( v[ k ] , f_LB_raw[ h ] - Fk );
   else
    if( std::isfinite( pf.get_global_bound() ) )
     v[ k ] = std::max( v[ k ] , 0.0 );
   }

  sum += v[ k ];
  ++h;
  }

 // the change of the 0-th component from x_bar to x_bar + d
 for( std::size_t j = 0 ; j < std::min( dd.size() , f_linear_part.size() ) ;
      ++j )
  sum += f_linear_part[ j ] * dd[ j ];

 // the model is max{ f_B , LB } [see get_FiBLambda()], plus the quadratic
 // 0-th component, which the row of the bound does not carry
 if( std::isfinite( f_global_LB_xbar ) )
  sum = std::max( sum , global_LB_displacement() );
 sum += zeroth_quadratic_change( dd );

 v.back() = sum;
 }

/*--------------------------------------------------------------------------*/

std::vector< double > MasterProblemBlock::get_z_vector( void ) const
{
 if( uses_pure_level_aggregation() &&
     ( ! ( get_level_multiplier() > 0.0 ) ||
       ! std::isfinite( get_level_multiplier() ) ) )
  throw( std::domain_error(
    "MasterProblemBlock: no normalized level aggregate" ) );
 std::vector< double > out;
 if( IsPrimal && has_trust_region() ) {
  // The trust region has no term in z: what the master tells of the
  // aggregate on coordinate j is the part of the multiplier of the side of
  // the box d*_j lies on that belongs to the trust region [see
  // trust_region_side()], i.e., by stationarity, the aggregate of the rows
  // where the side is the one of the trust region, and 0 where it is the
  // one of [ L , U ], whose normal cone the aggregate then belongs to. Its
  // sign is the one of the side, d*_j on the lower side meaning that the
  // aggregate pushes it down, i.e., z*_j > 0 as in d* = - t z*.
  // The aggregate is b plus the aggregates of the B^k plus the absorbed
  // rows of the BendersBFunction, all from the dual values of rows: those
  // of the bounds of the Variable are not used, since a Solver may give
  // the reduced cost of a Variable whose bound is not the one d*_j is on.
  // A quadratic 0-th component adds its gradient rho * ( x_bar + d* ) at
  // the solution [see set_zeroth_quadratic()], with the coefficient 1 of
  // the objective, while b has the mass lambda of the rows.
  out = get_d_vector();
  const auto agg = primal_rows_aggregate();

  for( Index j = 0 ; j < Index( NumVars ) ; ++j ) {
   double lhs , rhs;
   primal_box( j , lhs , rhs );
   if( f_v2_form ) {  // the box is in the frame of x, d* is not
    lhs -= f_x_bar[ j ];
    rhs -= f_x_bar[ j ];
    }
   const double dj = out[ j ];
   const double tol = 1e-9 * std::max( { 1.0 , std::abs( lhs ) ,
                                         std::abs( rhs ) } );
   if( std::isfinite( lhs ) && ( dj <= lhs + tol ) )
    out[ j ] = trust_region_side( j , true ) ? std::abs( agg[ j ] ) : 0.0;
   else if( std::isfinite( rhs ) && ( dj >= rhs - tol ) )
    out[ j ] = trust_region_side( j , false ) ? - std::abs( agg[ j ] ) : 0.0;
   else  // inside the box the aggregate is 0 by stationarity
    out[ j ] = 0.0;
   }
  return( out );
  }

 if( IsPrimal ) {
  // In primal form, stationarity of the stabilized master gives
  // z* + d* / t~ = 0 [see get_step_scale()]. This recovers the complete
  // essential subgradient, including the linear part and active-domain/box
  // multipliers.
  out = get_d_vector();

  if( StblType == kLevel && ! has_initial_level_objective() ) {
   // For the pure level MP, min 1/2 ||d||^2 s.t. m(d) <= L, stationarity is
   // d* + eta z* = 0, where eta is the multiplier of the level row.
   const double eta = get_level_multiplier();
   if( eta > 0.0 )
    for( auto & zj : out )
     zj = - zj / eta;
   else
    std::fill( out.begin() , out.end() , 0.0 );
   return( out );
   }

  // with the level row too the rows have the mass 1 + eta, and z* is
  // normalized as in the dual form [see get_step_scale()]
  const double scale = get_step_scale();
  if( ( scale > 0.0 ) &&
      ( StblType == kProximal || StblType == kDoublyStabilized ||
        StblType == kLevel ) )
   for( auto & zj : out )
    zj = - zj / scale;
  else
   std::fill( out.begin() , out.end() , 0.0 );
  return( out );
  }
 // the rows share the mass lambda + r, which the level row makes larger
 // than one: what the caller of the master reads has to be the convex
 // combination, hence the division [see aggregate_mass()]
 const double eta = aggregate_mass();
 const bool normalize_level_z = ( eta != 1.0 );
 out.reserve( Var_z.size() );

 if( normalize_level_z && eta <= 0.0 ) {
  out.assign( Var_z.size() , 0.0 );
  return( out );
  }

 // Under the trust region Var_z is fixed to 0, and the coupling rows have
 // the multipliers s^+ - s^- of the box balance the aggregate: z* is the
 // part of them that belongs to the trust region [see trust_region_side()]
 if( has_trust_region() ) {
  for( Index j = 0 ; j < Var_z_idx.size() ; ++j ) {
   double zj = 0.0;
   if( trust_region_side( j , true ) )
    zj += Var_s_plus_idx[ j ]->get_value();
   if( trust_region_side( j , false ) )
    zj -= Var_s_minus_idx[ j ]->get_value();
   out.push_back( normalize_level_z ? zj / eta : zj );
   }
  return( out );
  }

 for( const auto & zj : Var_z )
  // In pure level the dual stationarity vector is eta z*, so expose the
  // normalized aggregate, i.e., a convex combination [see aggregate_mass()].
  out.push_back( normalize_level_z ? zj.get_value() / eta
                                    : zj.get_value() / z_scale() );
 return( out );
 }

/*--------------------------------------------------------------------------*/

std::vector< double > MasterProblemBlock::primal_rows_aggregate( void ) const
{
 // the raw combination of the rows of the primal MP, i.e., aggregate_mass()
 // times z* = - d* / t~ [see get_step_scale()]: b with the mass lambda of
 // the rows of each component (less than one when the global lower bound
 // row takes some of it), the gradient rho * ( x_bar + d* ) of a quadratic
 // 0-th component with the coefficient 1 of the objective, since the row
 // of the bound does not carry it, the aggregates of the B^k (which
 // get_aggregated_subgradient() divides by the mass of the rows of the
 // component [see get_component_mass()]), the absorbed rows of the
 // BendersBFunction, the linear constraints and the rows binding the hosted
 // Block
 const auto d = get_d_vector();
 std::vector< double > agg( NumVars , 0.0 );
 const double lambda = get_lambda();
 if( int( f_linear_part.size() ) == NumVars )
  for( int j = 0 ; j < NumVars ; ++j )
   agg[ j ] = lambda * f_linear_part[ j ];
 if( ( int( f_rho.size() ) == NumVars ) &&
     ( int( f_x_bar.size() ) == NumVars ) && ( int( d.size() ) == NumVars ) )
  for( int j = 0 ; j < NumVars ; ++j )
   agg[ j ] += f_rho[ j ] * ( f_x_bar[ j ] + d[ j ] );
 for( int k = 0 ; k < int( HardCmps.size() ) ; ++k ) {
  const double mk = get_component_mass( k );
  const double zk_mass = ( ( mk != 1.0 ) && ( mk > 0.0 ) ) ? mk : 1.0;
  const auto zk = get_aggregated_subgradient( k );
  for( int j = 0 ; j < std::min( NumVars , int( zk.size() ) ) ; ++j )
   agg[ j ] += zk_mass * zk[ j ];
  }
 // the dual value is the coefficient of the row in the Lagrangian of a
 // minimization, hence of the opposite sign in a maximization
 const double sgn = IsConvex ? 1.0 : -1.0;
 for( const auto & row : EasyBBFRows ) {
  const double pi = sgn * row.cns->get_dual();
  if( pi == 0.0 )
   continue;
  for( int j = 0 ; j < std::min( NumVars , int( row.A_row.size() ) ) ; ++j )
   agg[ j ] += pi * row.A_row[ j ];
  }
 // the linear constraints are rows of the feasible set, not of the model:
 // what is balanced against the box is the aggregate plus their part of
 // the normal cone, i.e., A_i times their multiplier
 if( LinCns.size() == f_lc_A.size() ) {
  Index i = 0;
  for( const auto & row : LinCns ) {
   const double pi = sgn * row.get_dual();
   if( pi != 0.0 )
    for( const auto & [ j , a ] : f_lc_A[ i ] )
     agg[ j ] += pi * a;
   ++i;
   }
  }
 // and so are the rows binding the hosted Block, where d_j has -1
 if( HostCns.size() == Index( NumVars ) ) {
  Index j = 0;
  for( const auto & row : HostCns )
   agg[ j++ ] -= sgn * row.get_dual();
  }
 return( agg );
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::get_box_multipliers( std::vector< double > & lo ,
                                              std::vector< double > & up )
 const
{
 lo.assign( NumVars , 0.0 );
 up.assign( NumVars , 0.0 );
 // the sides of [ L , U ], not those of the trust region
 const auto has_L = [ this ]( Index j ) {
  return( ( j < f_L.size() ) && std::isfinite( f_L[ j ] ) &&
          ( ! trust_region_side( j , true ) ) );
  };
 const auto has_U = [ this ]( Index j ) {
  return( ( j < f_U.size() ) && std::isfinite( f_U[ j ] ) &&
          ( ! trust_region_side( j , false ) ) );
  };

 if( ! IsPrimal ) {
  // z* - lambda b + s^+ - s^- - ... = 0 [see CreateDualMP()]: the rows are
  // z* + s^+ - s^-, divided by the mass as z* is [see get_z_vector()]
  const double mass = aggregate_mass();
  const double scale = ( mass != 1.0 ) ? mass : 1.0;
  if( ! ( ( scale > 0.0 ) && std::isfinite( scale ) ) )
   return( false );
  const auto n = std::min( { Index( NumVars ) ,
                             Index( Var_s_plus_idx.size() ) ,
                             Index( Var_s_minus_idx.size() ) } );
  for( Index j = 0 ; j < n ; ++j ) {
   if( has_L( j ) )
    lo[ j ] = std::max( 0.0 , Var_s_plus_idx[ j ]->get_value() ) / scale;
   if( has_U( j ) )
    up[ j ] = std::max( 0.0 , Var_s_minus_idx[ j ]->get_value() ) / scale;
   }
  return( true );
  }

 // primal form: the raw aggregate of the rows has the mass lambda + r = 1
 // under the proximal stabilization and under the trust region, and they
 // are the only cases done
 if( ! ( ( StblType == kTrustRegion ) ||
         ( ( StblType == kProximal ) && ( t_stab > 0.0 ) &&
           std::isfinite( t_stab ) ) ) )
  return( false );

 const auto d = get_d_vector();
 const auto z = get_z_vector();
 if( ( int( d.size() ) != NumVars ) || ( int( z.size() ) != NumVars ) )
  return( false );
 const auto agg = primal_rows_aggregate();

 for( Index j = 0 ; j < Index( NumVars ) ; ++j ) {
  double lhs , rhs;
  primal_box( j , lhs , rhs );
  if( f_v2_form ) {  // the box is in the frame of x, d* is not
   lhs -= f_x_bar[ j ];
   rhs -= f_x_bar[ j ];
   }
  const double tol = 1e-9 * std::max( { 1.0 , std::abs( lhs ) ,
                                        std::abs( rhs ) } );
  // by stationarity the rows are z* plus minus the normal of the box
  const double w = agg[ j ] - z[ j ];
  if( std::isfinite( lhs ) && ( d[ j ] <= lhs + tol ) ) {
   if( has_L( j ) )
    lo[ j ] = std::max( 0.0 , w );
   }
  else
   if( std::isfinite( rhs ) && ( d[ j ] >= rhs - tol ) && has_U( j ) )
    up[ j ] = std::max( 0.0 , - w );
  }
 return( true );
 }

/*--------------------------------------------------------------------------*/

std::vector< double >
MasterProblemBlock::get_aggregated_subgradient( int k ) const
{
 if( uses_pure_level_aggregation() &&
     ( ! ( get_level_multiplier() > 0.0 ) ||
       ! std::isfinite( get_level_multiplier() ) ) )
  throw( std::domain_error(
    "MasterProblemBlock: no normalized level aggregate" ) );
 // The abstract multiplier is stored differently in the two linearized PFB
 // representations: as the dual value of a cut constraint in the primal one,
 // and as an explicit theta variable in the dual one.
 // PFB::get_row_multiplier() hides this distinction and also maps the value
 // back to the units of the original unscaled row. The dual PFB stores rows as
 // -g to satisfy its coupling equations; flip them back here so callers always
 // see the physical aggregate subgradient.
 std::vector< double > out( NumVars , 0.0 );

 if( k < 0 || k >= int( HardCmps.size() ) )
  return( out );

 const auto * pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( out );

 const auto & A =
  const_cast< PolyhedralFunctionBlock * >( pfb )
    ->get_PolyhedralFunction().get_A();
 const double row_sign = IsPrimal ? 1.0 : -1.0;

 // the combination is convex once divided by the mass of the rows of the
 // component, which is lambda, or the multiplier of the level row in pure
 // level, up to the errors of the multipliers [see get_component_mass()]
 const double level_eta = get_component_mass( k );
 const bool normalize_level_theta = ( level_eta != 1.0 );
 if( normalize_level_theta && level_eta <= 0.0 )
  return( out );

 for( std::size_t i = 0 ; i < A.size() ; ++i ) {
  double theta =
   pfb->get_row_multiplier( PolyhedralFunctionBlock::Index( i ) );

  if( normalize_level_theta )
   theta /= level_eta;

  if( theta == 0.0 )
   continue;

  // the row is local to the support of k
  const auto & gi = A[ i ];
  for( std::size_t li = 0 ; li < gi.size() ; ++li ) {
   const auto j = hard_glob( k , Index( li ) );
   if( j < out.size() )
    out[ j ] += row_sign * theta * gi[ li ];
   }
  }

 return( out );
}

/*--------------------------------------------------------------------------*/

std::vector< double > MasterProblemBlock::get_d_vector( void ) const
{
 std::vector< double > out;

 if( IsPrimal ) {
  out.reserve( Var_d.size() );
  for( std::size_t i = 0 ; i < Var_d_idx.size() ; ++i )
   out.push_back( Var_d_idx[ i ]->get_value() -
                  ( f_v2_form ? f_x_bar[ i ] : 0.0 ) );
  return( out );
  }

 out.reserve( Var_z.size() );

 if( uses_pure_level_aggregation() ) {
  // In pure level Var_z already stores eta z*, so the physical step is
  // d* = -eta z* = -Var_z rather than the proximal -t z* identity; with
  // lambda fixed the master is the proximal one with the step scale t eta
  // [see is_lambda_fixed()], whence d* = -t Var_z.
  const double ts = is_lambda_fixed() ? t_stab : 1.0;
  for( const auto & zj : Var_z )
   out.push_back( - ts * zj.get_value() );
  return( out );
  }

 // dual MP, trust region: d* is the dual value of the coupling rows, in
 // the frame of x in the iterate form; the dual value is the coefficient of
 // the row in the Lagrangian of a minimization, i.e., the opposite of d* if
 // the master is a maximization (a concave C05Function)
 if( has_trust_region() ) {
  const double sgn = IsConvex ? 1.0 : -1.0;
  Index j = 0;
  for( const auto & row : CouplingCns ) {
   out.push_back( sgn * row.get_dual() - ( f_v2_form ? f_x_bar[ j ] : 0.0 ) );
   ++j;
   }
  return( out );
  }

 // dual MP, proximal stabilization: d* = -t * z*
 for( const auto & zj : Var_z )
  out.push_back( - t_stab * zj.get_value() / z_scale() );
 return( out );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_level_multiplier( void ) const
{
 if( StblType != kLevel && StblType != kDoublyStabilized )
  return( 0.0 );

 if( ! IsPrimal ) {
  // In the dual master the level-row multiplier is represented explicitly by
  // omega, while in the primal master it is the dual value of LevelCns below.
  return( std::max( 0.0 , Var_omega.get_value() ) );
  }

 if( ! ( f_abs_rep & k_mpb_built_cnst ) )
  return( 0.0 );

 return( std::max( 0.0 , LevelCns.get_dual() ) );
}

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_r( void ) const
{
 if( ! IsPrimal )
  return( Var_r.get_value() );

 // in the primal master r is the dual value of the left-hand side of the
 // value row, the global lower bound one
 if( ( ! ( f_abs_rep & k_mpb_built_cnst ) ) || ( ! LevelCns.get_function() ) ||
     ( ! std::isfinite( f_global_LB_xbar ) ) )
  return( 0.0 );

 return( std::max( 0.0 , - LevelCns.get_dual() ) );
}

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::global_LB_displacement( void ) const
{
 if( ! std::isfinite( f_global_LB_xbar ) )
  return( 0.0 );

 // the raw primal form has the row in absolute terms: the displacement
 // frame subtracts the value of the model at x_bar, i.e., F( x_bar )
 if( IsPrimal && f_v2_form ) {
  double F = 0.0;
  for( auto Fk : f_F_at_x_bar )
   F += Fk;
  if( f_linear_part.size() == f_x_bar.size() )
   F += std::inner_product( f_linear_part.begin() , f_linear_part.end() ,
                            f_x_bar.begin() , 0.0 );
  return( f_global_LB_xbar - F );
  }

 return( f_global_LB_xbar );
}

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::zeroth_quadratic_change(
                                       const std::vector< double > & d ) const
{
 double sum = 0.0;
 const std::size_t n = std::min( { d.size() , f_x_bar.size() ,
                                   f_rho.size() } );
 for( std::size_t j = 0 ; j < n ; ++j )
  sum += f_rho[ j ] * d[ j ] * ( f_x_bar[ j ] + d[ j ] / 2.0 );
 return( sum );
}

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::aggregate_is_valid( double tolerance ) const
{
 if( ! uses_pure_level_aggregation() )
  return( true );
 const double eta = get_level_multiplier();
 if( ! ( eta > 0.0 ) || ! std::isfinite( eta ) ||
     ! std::isfinite( tolerance ) || tolerance < 0.0 )
  return( false );

 // Normalize before summing: eta itself may legitimately be very large.
 const double r = IsPrimal || Var_r.is_fixed() ? 0.0 : get_r() / eta;
 if( ! std::isfinite( r ) || r < - tolerance )
  return( false );
 for( int k = 0 ; k < int( HardCmps.size() ) ; ++k ) {
  const auto * pfb =
    memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
  if( ! pfb )
   return( false );
  auto & pf =
    const_cast< PolyhedralFunctionBlock * >( pfb )->get_PolyhedralFunction();
  double sum = r;
  for( PolyhedralFunction::Index i = 0 ; i < pf.get_nrows() ; ++i ) {
   const double weight = pfb->get_row_multiplier( i ) / eta;
   if( ! std::isfinite( weight ) || weight < - tolerance )
    return( false );
   if( ! pf.is_row_vertical( i ) )
    sum += weight;
   }
  // In primal form get_gamma() is inferred from the simplex identity. It
  // represents a real row only when the component has a horizontal bound.
  if( ! IsPrimal || std::isfinite( pf.get_global_bound() ) ) {
   const double gamma = get_gamma( k ) / eta;
   if( ! std::isfinite( gamma ) || gamma < - tolerance )
    return( false );
   sum += gamma;
   }
  if( ! std::isfinite( sum ) || std::abs( sum - 1.0 ) > tolerance )
   return( false );
  }
 const auto d = get_d_vector();
 for( const auto dj : d )
  if( ! std::isfinite( dj ) || ! std::isfinite( dj / eta ) )
   return( false );
 return( true );
}

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_Gid_aggregate( void ) const
{
 // Once get_z_vector() and get_d_vector() have translated the concrete master
 // representation into the physical quantities the caller reads, Gid is the
 // same scalar product in primal, dual, proximal, and level forms.
 const auto z = get_z_vector();
 const auto d = get_d_vector();
 if( z.empty() || d.empty() )
  return( 0.0 );

 const std::size_t n = std::min( z.size() , d.size() );
 double s = 0.0;
 for( std::size_t j = 0 ; j < n ; ++j )
  s += z[ j ] * d[ j ];
 return( s );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_Gid( int k , int slot ) const
{
 const auto & g = get_subgradient( k , slot );
 if( g.empty() )
  return( 0.0 );
 const auto d = get_d_vector();
 if( ( d.size() != std::size_t( NumVars ) ) || ( g.size() != hard_size( k ) ) )
  return( 0.0 );
 const double stored_dot = hard_dot( k , g , d );
 return( IsPrimal ? stored_dot : - stored_dot );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::sensitivity_analysis( Sensitivity & S ,
                                               int what ) const
{
 S = Sensitivity();
 S.what = what & ( Sensitivity::kV | Sensitivity::kT );

 // with no stabilization, or the level alone, nothing depends on t
 const bool fixed = ( StblType == kNone ) ||
                    ( uses_pure_level_aggregation() &&
                      ( ! is_lambda_fixed() ) );
 if( S.what & Sensitivity::kT ) {
  S.tMin = fixed ? 0 : t_stab;
  S.tMax = fixed ? Inf< double >() : t_stab;
  }
 if( ! ( S.what & Sensitivity::kV ) )
  return;

 // under the trust region v* is the value of a linear program with t in the
 // right-hand side, whose multipliers are z*
 S.v0 = get_FiBLambda();
 if( StblType == kTrustRegion ) {
  if( t_stab < Inf< double >() ) {
   S.v1 = - get_conjugate_stabilization( 1.0 );
   S.v0 -= S.v1 * t_stab;
   }
  return;
  }

 // the slope is written with d* and not with z*, which is normalized [see
 // get_z_vector()]: d* = - t z* does not hold with a level
 const auto d = get_d_vector();
 const double d2 = std::transform_reduce( d.cbegin() , d.cend() , d.cbegin() ,
                                          0.0 );
 if( fixed || ( t_stab >= Inf< double >() ) )
  S.v2 = d2;
 else {
  S.v1 = - d2 / ( t_stab * t_stab );
  S.v0 -= S.v1 * t_stab;
  }
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::invalidate_subgradients( int k )
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return;
 auto pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return;
 pfb->add_Modification( std::make_shared< NBModification >( pfb ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_alphas_bulk( int k ,
                                     const std::vector< double > & alphas )
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return;
 // the slots of HardCmps[k], in increasing order
 std::vector< int > slots;
 slots.reserve( local_to_slot[ k ].size() );
 for( auto slot : local_to_slot[ k ] )
  if( ( slot >= 0 ) && ( slot < int( alphas.size() ) ) )
   slots.push_back( slot );
 std::sort( slots.begin() , slots.end() );
 for( auto slot : slots )
  modify_alpha( k , slot , alphas[ slot ] );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_aggregated_alpha( int k ) const
{
 if( uses_pure_level_aggregation() &&
     ( ! ( get_level_multiplier() > 0.0 ) ||
       ! std::isfinite( get_level_multiplier() ) ) )
  throw( std::domain_error(
    "MasterProblemBlock: no normalized level aggregate" ) );
 if( IsPrimal ) {
  // The primal master directly provides d* and the model decrease v*. The
  // multipliers of the rows of component k sum to the mass lambda (that of
  // the lower bound gamma_k included), and by complementary slackness
  //     sum_i theta_i ( g_i d* - e_i ) - gamma_k ( F_k( x_bar ) - LB_k )
  //       = lambda v*[k] ,
  // i.e., < z*[k] , d* > = v*[k] + Sigma*[k] with z*[k] and Sigma*[k] both
  // divided by lambda, as get_aggregated_subgradient() is [see
  // aggregate_mass()]; this includes the mass of the lower bound and of the
  // vertical rows without reading their multipliers. In pure level the mass
  // is that of the level row, by which get_aggregated_subgradient() divides.
  const auto d = get_d_vector();
  const double mu = get_lambda();

  if( k >= 0 ) {
   const auto zk = get_aggregated_subgradient( k );
   const std::size_t n = std::min( zk.size() , d.size() );
   double zd = 0.0;
   for( std::size_t j = 0 ; j < n ; ++j )
    zd += zk[ j ] * d[ j ];
   return( zd - get_FiBLambda( k ) );
   }

  // the total is that of the combination of the rows with their
  // multipliers, < mass z* , d* > = lambda v* + r ( LB - F( x_bar ) ) +
  // mass Sigma*, divided by the mass of all of them as z* is [see
  // get_z_vector()]; the global lower bound row, LB <= b*d + sum_k v^k, is
  // the horizontal linearization at LB: no subgradient, the linearization
  // error F( x_bar ) - LB, i.e., minus LB in the frame of the stability
  // centre
  // A quadratic 0-th component, which only the objective carries, has the
  // coefficient 1 rather than lambda: its gradient at x_bar + d* is in z*,
  // and its change q from x_bar is subtracted with that coefficient, which
  // leaves its error ( rho / 2 ) || d* ||^2 at the centre in Sigma* [see
  // set_zeroth_quadratic()]
  const double mass = aggregate_mass();
  if( ! ( mass > 0.0 ) )
   return( 0.0 );
  const double q = zeroth_quadratic_change( d );
  return( get_Gid_aggregate() - mu * ( get_FiBLambda() - q ) / mass -
          get_r() * global_LB_displacement() / mass - q );
  }

 // b[i] is stored in the physical PolyhedralFunction units. The multiplier
 // must therefore also be expressed in physical units. get_row_multiplier()
 // hides both the active PFB representation and any internal row scaling.
 auto contrib = [ this ]( int kk , bool normalize = true ) -> double {
  if( kk < 0 || kk >= int( HardCmps.size() ) )
   return( 0.0 );

  const auto * pfb =
   memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ kk ] );
  if( ! pfb )
   return( 0.0 );

  auto & poly =
   const_cast< PolyhedralFunctionBlock * >( pfb )->get_PolyhedralFunction();
  const auto & b = poly.get_b();

  // recover the true physical linearization error Sigma_k = sum_i theta_i
  // ( the lin-error at x_bar ) from the objective-sense-signed stored b[ i ].
  //  iterate form: b omits g . x_bar entirely ( it rides in the +x_bar^T R
  //    lin-z ), so add back sum_i theta_i ( A_i . x_bar );
  //  displacement form with a lazy reference: b baked g . x_ref, so add back
  //    only the residual sum_i theta_i ( A_i . ( x_bar - x_ref ) );
  //  plain displacement ( f_xref_tol == 0 ): b is already the lin-error at
  //    x_bar, add nothing.
  const bool iterate = ( f_v2_form != 0 );
  const auto & xref = cut_ref();
  const bool lazy = ( ! iterate ) && ( f_xref_tol > 0.0 ) &&
                    ( xref.size() == f_x_bar.size() ) &&
                    ( &xref != &f_x_bar );
  const auto & A = poly.get_A();

  double s = 0.0;
  for( std::size_t i = 0 ; i < b.size() ; ++i ) {
   const double theta =
    pfb->get_row_multiplier( PolyhedralFunction::Index( i ) );
   if( theta == 0.0 )
    continue;
   s += theta * ( IsConvex ? b[ i ] : - b[ i ] );
   if( ( iterate || lazy ) && i < A.size() ) {
    // the row is local to the support of kk
    const auto & Ai = A[ i ];
    double add = 0.0;
    for( std::size_t li = 0 ; li < Ai.size() ; ++li ) {
     const auto j = hard_glob( kk , Index( li ) );
     if( j < f_x_bar.size() )
      add += Ai[ li ] * ( iterate ? f_x_bar[ j ]
                                  : ( f_x_bar[ j ] - xref[ j ] ) );
     }
    s += theta * add;
    }
   }

  // The component lower bound is a valid horizontal row. If gamma carries
  // mass, it contributes no subgradient, but it does contribute its
  // linearization error F_k(x_bar) - LB_k to Sigma_k.
  if( kk < int( f_LB_raw.size() ) && kk < int( f_F_at_x_bar.size() ) &&
      std::isfinite( f_LB_raw[ kk ] ) )
   s += get_gamma( kk ) * ( f_F_at_x_bar[ kk ] - f_LB_raw[ kk ] );

  if( ! normalize )
   return( s );

  if( const double mass = get_component_mass( kk ) ; mass != 1.0 )
   // the theta and gamma masses are scaled by the mass of the rows in the
   // dual form, so divide here to leave Sigma the normalized aggregated
   // linearization error
   s = ( mass > 0.0 ) ? s / mass : 0.0;

  return( s );
  };

 if( k >= 0 )
  return( contrib( k ) );

 // the total is summed as it is in the master and divided at the end by
 // the mass of all the rows [see aggregate_mass()]: those of the components
 // and the global lower bound row, which has no subgradient but has its
 // linearization error F( x_bar ) - LB, i.e., - LB_xbar
 const double mass = aggregate_mass();
 double total = 0.0;
 for( int kk = 0 ; kk < int( HardCmps.size() ) ; ++kk )
  total += contrib( kk , false );

 if( ( ! Var_r.is_fixed() ) && std::isfinite( f_global_LB_xbar ) )
  total -= get_r() * f_global_LB_xbar;

 if( ! EasyCmps.empty() ) {
  // The returned Sigma is meant to have the reference values of the easy
  // components at x_bar added by the caller: supply here the opposite
  // affine values at x_bar, evaluated at the current master solution.
  // They are normalized with the hard and box contributions.
  if( ! ( mass > 0.0 ) )
   throw( std::logic_error(
        "MasterProblemBlock::get_aggregated_alpha: easy-component "
        "contribution requires positive aggregate mass" ) );

  // each Objective with its weight as seen from the master
  double easy_value = 0.0;
  for( Index easy_k = 0 ; easy_k < EasyCmps.size() ; ++easy_k ) {
   if( easy_k >= EasyCmps_SB.size() )
    throw( std::logic_error(
         "MasterProblemBlock::get_aggregated_alpha: missing easy Block" ) );

   easy_value += weighted_objective_value( easy_block( easy_k ) );
   auto * lbf = EasyCmps[ easy_k ];
   for( Index i = 0 ; i < lbf->get_num_active_var() ; ++i ) {
    const Index j = easy_local_to_global( easy_k , i );
    if( j >= f_x_bar.size() || ( ! lbf->get_Lagrangian_term( i ) ) )
     throw( std::logic_error(
          "MasterProblemBlock::get_aggregated_alpha: invalid easy "
          "Lagrangian term" ) );

    easy_value += f_x_bar[ j ] * easy_term_value( easy_k , i );
    }
   }

  // Use the same internal minimization units as get_FiBLambda(k).
  total -= ( IsConvex ? - easy_value : easy_value );
  }

 // The aggregate residual includes the box normals, so its error at the
 // centre must include their slacks too. These belong only to the total
 // essential objective, not to any individual component's aggregate cut.
 // Omitting them can falsely certify optimality when a large t makes z
 // small even though the master step reaches a distant box boundary. Under
 // the trust region a multiplier may belong to it rather than to the box:
 // that part is z* [see get_z_vector()], and its term -t | z*_j | is the
 // stabilization, not an error [see get_conjugate_stabilization()].
 double box_error = 0.0;
 const auto n = std::min( { f_x_bar.size() , Var_s_plus.size() ,
                           Var_s_minus.size() } );
 for( std::size_t j = 0 ; j < n ; ++j ) {
  if( j < f_L.size() && std::isfinite( f_L[ j ] ) &&
      ( ! trust_region_side( Index( j ) , true ) ) )
   box_error += Var_s_plus_idx[ j ]->get_value() *
                ( f_x_bar[ j ] - f_L[ j ] );
  if( j < f_U.size() && std::isfinite( f_U[ j ] ) &&
      ( ! trust_region_side( Index( j ) , false ) ) )
   box_error += Var_s_minus_idx[ j ]->get_value() *
                ( f_U[ j ] - f_x_bar[ j ] );
  }

 // and so do the linear constraints, whose multipliers are those of a box
 // with A_i in place of e_j
 if( Var_mu_plus.size() == f_lc_A.size() ) {
  auto plus = Var_mu_plus.begin();
  auto minus = Var_mu_minus.begin();
  for( Index i = 0 ; i < f_lc_A.size() ; ++i , ++plus , ++minus ) {
   double ax = 0.0;
   for( const auto & [ j , a ] : f_lc_A[ i ] )
    if( j < f_x_bar.size() )
     ax += a * f_x_bar[ j ];
   if( std::isfinite( f_lc_l[ i ] ) )
    box_error += plus->get_value() * ( ax - f_lc_l[ i ] );
   if( std::isfinite( f_lc_u[ i ] ) )
    box_error += minus->get_value() * ( f_lc_u[ i ] - ax );
   }
  }

 total += box_error;
 if( mass != 1.0 )
  total = ( mass > 0.0 ) ? total / mass : 0.0;

 return( total );
}

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_raw_aggregated_alpha( int k ) const
{
 if( IsPrimal ) {
  auto contrib = [ this ]( int kk ) -> double {
   if( kk < 0 || kk >= int( HardCmps.size() ) )
    return( 0.0 );

   const auto * pfb =
    memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ kk ] );
   if( ! pfb )
    return( 0.0 );

   auto & poly =
    const_cast< PolyhedralFunctionBlock * >( pfb )->get_PolyhedralFunction();
   const auto & A = poly.get_A();
   const auto & b = poly.get_b();
   const double F_xb = kk < int( f_F_at_x_bar.size() )
                       ? f_F_at_x_bar[ kk ] : 0.0;

   double alpha = 0.0;
   for( PolyhedralFunction::Index i = 0 ; i < poly.get_nrows() ; ++i ) {
    // a vertical row enters the aggregate subgradient with its multiplier
    // [see get_aggregated_subgradient()], hence its constant must enter the
    // aggregate constant too; it is stored as alpha + g . x_bar in the
    // displacement form, and as alpha in the iterate one [see
    // get_stored_constant()]
    if( poly.is_row_vertical( i ) ) {
     double raw_b = b[ i ];
     if( ! f_v2_form && i < A.size() )
      raw_b -= hard_dot( kk , A[ i ] , f_x_bar );
     alpha += pfb->get_row_multiplier( i ) * raw_b;
     continue;
     }

    double raw_b = b[ i ];
    if( ! f_v2_form && i < A.size() )
     raw_b += F_xb - hard_dot( kk , A[ i ] , f_x_bar );

    alpha += pfb->get_row_multiplier( i ) * raw_b;
    }

   return( alpha );
   };

  if( k >= 0 )
   return( contrib( k ) );

  double total = 0.0;
  for( int kk = 0 ; kk < int( HardCmps.size() ) ; ++kk )
   total += contrib( kk );
  return( total );
  }

 // A[i] and b[i] are stored in the physical PolyhedralFunction units.
 // get_row_multiplier() returns the corresponding physical theta_i,
 // independently of the active PFB representation and internal scaling.
 auto contrib = [ this ]( int kk ) -> double {
  if( kk < 0 || kk >= int( HardCmps.size() ) )
   return( 0.0 );

  const auto * pfb =
   memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ kk ] );
  if( ! pfb )
   return( 0.0 );

  auto & poly =
   const_cast< PolyhedralFunctionBlock * >( pfb )
     ->get_PolyhedralFunction();

  const auto & b = poly.get_b();
  const auto & A = poly.get_A();

  // recover the raw alpha aggregate sum_i theta_i alpha_i from the stored b,
  // first mapping the objective-sense-signed b back to physical error units.
  // Only diagonal multipliers carry simplex mass and therefore multiply
  // F_k( x_bar ); vertical multipliers are conic and contribute to b_sum and,
  // in displacement form, to the x_ref dot product, but not to sum_th.
  //  displacement diagonal: b_i = F_k - alpha_i + g_i . x_ref;
  //  displacement vertical: b_i has the alpha_i + g_i . x_ref part only;
  //  iterate diagonal: b_i = F_k - alpha_i ( no g . x_bar ), hence
  //    sum theta alpha = F_k sum_th - b_sum, with NO z_dot term.
  const bool iterate = ( f_v2_form != 0 );

  double b_sum  = 0.0;
  double sum_th = 0.0;
  double z_dot  = 0.0;

  for( std::size_t i = 0 ; i < b.size() ; ++i ) {
   const double theta =
    pfb->get_row_multiplier( PolyhedralFunction::Index( i ) );

   const bool is_vert =
    poly.is_row_vertical( PolyhedralFunction::Index( i ) );
   b_sum  += theta * ( IsConvex ? b[ i ] : - b[ i ] );
   if( ! is_vert )
    sum_th += theta;

   if( ( ! iterate ) && i < A.size() ) {
    const auto & Ai = A[ i ];
    // reconstruct the raw alpha from b in its OWN stored frame: b baked
    // g . x_ref (= x_bar when not lazy), so the z . x term must use x_ref
    z_dot += theta * hard_dot( kk , Ai , cut_ref() );
    }
   }

  const double F_xb = ( kk < int( f_F_at_x_bar.size() ) )
                      ? f_F_at_x_bar[ kk ] : 0.0;

  return( F_xb * sum_th - b_sum + z_dot );
  };

 if( k >= 0 )
  return( contrib( k ) );

 double total = 0.0;
 for( int kk = 0 ; kk < int( HardCmps.size() ) ; ++kk )
  total += contrib( kk );

 return( total );
}

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_raw_aggregated_alpha_with_LB( int k ) const
{
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( 0.0 );

 double alpha = get_raw_aggregated_alpha( k );

 if( k < int( f_LB_raw.size() ) && std::isfinite( f_LB_raw[ k ] ) )
  alpha += get_gamma( k ) * f_LB_raw[ k ];

 return( alpha );
}

/*--------------------------------------------------------------------------*/

const std::vector< double > & MasterProblemBlock::get_alphas( int k ) const
{
 static const std::vector< double > empty_vec;

 if( k < 0 || k >= int( HardCmps.size() ) )
  return( empty_vec );
 const auto pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( empty_vec );
 return( const_cast< PolyhedralFunctionBlock * >( pfb )
              ->get_PolyhedralFunction().get_b() );
 }

/*--------------------------------------------------------------------------*/

std::vector< double > MasterProblemBlock::get_thetas( int k ) const
{
 std::vector< double > out;
 if( k < 0 || k >= int( HardCmps.size() ) )
  return( out );

 const auto * pfb =
  memo_cast< const PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return( out );

 const auto n = pfb->get_PolyhedralFunction().get_nrows();
 out.reserve( n );

 for( PolyhedralFunctionBlock::Index i = 0 ; i < n ; ++i )
  out.push_back( pfb->get_row_multiplier( i ) );

 return( out );
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_C( double C )
{
 // store the shift; the next call to set_global_LB / set_f_lev will
 // pick it up when committing the LB / Lvl coefficient to the dual
 // Objective. Note that we do *not* re-commit the existing coefficient
 // here: the caller is expected to drive the refresh by calling
 // set_global_LB / set_f_lev again with the up-to-date LB / Lvl, which
 // is the natural pattern when x_bar moves.
 f_C = C;
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::primal_box( Index j , double & lhs ,
                                     double & rhs ) const
{
 // a coordinate being appended may not have its box yet
 lhs = ( ( j >= f_L.size() ) || ( ! std::isfinite( f_L[ j ] ) ) )
       ? - Inf< double >() : f_L[ j ];
 rhs = ( ( j >= f_U.size() ) || ( ! std::isfinite( f_U[ j ] ) ) )
       ? Inf< double >() : f_U[ j ];
 // the box is written at x_ref under the lazy reference of the dual, which
 // is never there with the trust region [see set_xref_tol()]
 const auto & xa = dual_anchor();
 const double xj = j < xa.size() ? xa[ j ] : 0.0;

 // the trust region || x - x_bar ||_inf <= t [see #kTrustRegion], which
 // leaves the binary coordinates to the local branching if there is one
 if( ( StblType == kTrustRegion ) && std::isfinite( t_stab ) &&
     ( ! ( std::isfinite( f_kappa ) && is_binary( j ) ) ) ) {
  lhs = std::max( lhs , xj - t_stab );
  rhs = std::min( rhs , xj + t_stab );
  }

 if( ! f_v2_form ) {
  if( std::isfinite( lhs ) )
   lhs -= xj;
  if( std::isfinite( rhs ) )
   rhs -= xj;
  }
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::trust_region_side( Index j , bool lower ) const
{
 if( ( StblType != kTrustRegion ) || ( ! std::isfinite( t_stab ) ) )
  return( false );

 const double xj = j < f_x_bar.size() ? f_x_bar[ j ] : 0.0;
 if( lower )
  return( f_L.empty() || ( ! std::isfinite( f_L[ j ] ) ) ||
          ( xj - t_stab >= f_L[ j ] ) );

 return( f_U.empty() || ( ! std::isfinite( f_U[ j ] ) ) ||
         ( xj + t_stab <= f_U[ j ] ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_box_coordinate( Index j ,
                                                 DQuadFunction * dqf ,
                                                 ModParam issueMod )
{
 if( IsPrimal ) {
  if( int( Bounds_d.size() ) != NumVars )
   return;
  double lhs , rhs;
  primal_box( j , lhs , rhs );
  Bounds_d_idx[ j ]->set_lhs( lhs , issueMod );
  Bounds_d_idx[ j ]->set_rhs( rhs , issueMod );
  return;
  }

 if( ! dqf || j >= s_plus_obj_idx.size() ||
     j >= s_minus_obj_idx.size() )
  return;

 const double sgn = IsConvex ? -1.0 : 1.0;
 double lower , upper;
 primal_box( j , lower , upper );

 // a side turns finite or infinite when the box does or, under
 // #kTrustRegion, when t does, possibly after the master has been loaded:
 // only then the Solver has to be told
 auto set_side = [ issueMod ]( ColVariable * s , bool finite ) {
  if( s->is_fixed() != finite )
   return;
  if( ! finite )
   s->set_value( 0.0 );
  s->is_fixed( ! finite , issueMod );
  };

 const bool has_L = std::isfinite( lower );
 set_side( Var_s_plus_idx[ j ] , has_L );
 dqf->modify_term( DQuadFunction::Index( s_plus_obj_idx[ j ] ) ,
                   has_L ? sgn * lower : 0.0 , 0.0 , issueMod );

 const bool has_U = std::isfinite( upper );
 set_side( Var_s_minus_idx[ j ] , has_U );
 dqf->modify_term( DQuadFunction::Index( s_minus_obj_idx[ j ] ) ,
                   has_U ? - sgn * upper : 0.0 , 0.0 , issueMod );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_box( Range rng , DQuadFunction * dqf ,
                                      ModParam issueMod )
{
 rng.second = std::min( rng.second , Index( NumVars ) );
 if( rng.second <= rng.first )
  return;

 if( IsPrimal ) {
  for( Index j = rng.first ; j < rng.second ; ++j )
   refresh_box_coordinate( j , nullptr , issueMod );
  return;
  }

 if( ( ! dqf ) || ( s_plus_obj_idx.size() < rng.second ) ||
     ( s_minus_obj_idx.size() < rng.second ) )
  return;

 const double sgn = IsConvex ? -1.0 : 1.0;
 auto set_side = [ issueMod ]( ColVariable * s , bool finite ) {
  if( s->is_fixed() != finite )
   return;
  if( ! finite )
   s->set_value( 0.0 );
  s->is_fixed( ! finite , issueMod );
  };

 // the terms that change, in one Modification of the same family as the
 // one of refresh_box_coordinate(), the quadratic coefficient being 0
 std::vector< DQuadFunction::Coefficient > lin , quad;
 Subset nms;
 auto set_coeff = [ & ]( int i , double c ) {
  if( dqf->get_linear_coefficient( DQuadFunction::Index( i ) ) == c )
   return;
  lin.push_back( c );
  quad.push_back( 0.0 );
  nms.push_back( Index( i ) );
  };

 for( Index j = rng.first ; j < rng.second ; ++j ) {
  double lower , upper;
  primal_box( j , lower , upper );

  const bool has_L = std::isfinite( lower );
  set_side( Var_s_plus_idx[ j ] , has_L );
  set_coeff( s_plus_obj_idx[ j ] , has_L ? sgn * lower : 0.0 );

  const bool has_U = std::isfinite( upper );
  set_side( Var_s_minus_idx[ j ] , has_U );
  set_coeff( s_minus_obj_idx[ j ] , has_U ? - sgn * upper : 0.0 );
  }

 if( ! nms.empty() )
  dqf->modify_terms( quad.cbegin() , lin.cbegin() , std::move( nms ) ,
                     false , issueMod );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_box( const std::vector< double > & L ,
                                  const std::vector< double > & U )
{
 if( ! L.empty() && int( L.size() ) != NumVars )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_box: L must be empty or of size NumVars" ) );
 if( ! U.empty() && int( U.size() ) != NumVars )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_box: U must be empty or of size NumVars" ) );

 const std::vector< double > lower = L.empty()
  ? std::vector< double >( NumVars , - Inf< double >() ) : L;
 const std::vector< double > upper = U.empty()
  ? std::vector< double >( NumVars , Inf< double >() ) : U;

 // The caller may resubmit the complete box before every master solve.
 // Compare semantically so that an empty side and an explicit vector of
 // infinities are treated alike after a preceding partial update.
 bool lower_changed = false;
 bool upper_changed = false;
 for( Index j = 0 ; j < Index( NumVars ) ; ++j ) {
  const double old_L = f_L.empty() ? - Inf< double >() : f_L[ j ];
  const double old_U = f_U.empty() ? Inf< double >() : f_U[ j ];
  lower_changed = lower_changed || ( old_L != lower[ j ] );
  upper_changed = upper_changed || ( old_U != upper[ j ] );
  if( lower_changed && upper_changed )
   break;
  }
 if( ! lower_changed && ! upper_changed )
  return;

 f_L = L;
 f_U = U;

 auto issue_box_modifications = [ this , & lower , & upper ,
                                  lower_changed , upper_changed ]( void ) {
  if( ! anyone_there_for( Modification::eModPhys ) )
   return;
  const Range range( 0 , Index( NumVars ) );
  if( lower_changed )
   add_Modification( std::make_shared< MasterProblemRngdMod >(
                     this , MasterProblemMod::BoxLowerChanged , range ,
                     MasterProblemRngdMod::Values( lower ) ) );
  if( upper_changed )
   add_Modification( std::make_shared< MasterProblemRngdMod >(
                     this , MasterProblemMod::BoxUpperChanged , range ,
                     MasterProblemRngdMod::Values( upper ) ) );
  };

 /* One coordinate of the box is one Modification, and the box is refreshed
  * as a whole at every change of the stabilization: they travel in a channel
  * so that a Solver that has a batched form of the change [see
  * Solver::add_Modification()] executes them in one go. */

 if( IsPrimal ) {
  auto chnl = open_channel();
  refresh_box( Range( 0 , Index( NumVars ) ) , nullptr ,
               make_par( eModBlck , chnl ) );
  close_channel( chnl );
  issue_box_modifications();
  // which coordinates are binary may have changed
  refresh_local_branching( eModBlck );
  return;
  }

 auto obj = memo_cast< FRealObjective * >( get_objective() );
 auto dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                : nullptr;
 auto chnl = open_channel();
 refresh_box( Range( 0 , Index( NumVars ) ) , dqf ,
              make_par( eModBlck , chnl ) );
 close_channel( chnl );

 issue_box_modifications();
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_box( std::vector< double > L ,
                                  std::vector< double > U , Range range )
{
 if( range.second < range.first || range.second > Index( NumVars ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_box: invalid range" ) );
 const auto size = range.second - range.first;
 if( ! L.empty() && L.size() != size )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_box: L size does not match range" ) );
 if( ! U.empty() && U.size() != size )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_box: U size does not match range" ) );
 if( size == 0 )
  return;

 if( L.empty() )
  L.assign( size , - Inf< double >() );
 if( U.empty() )
  U.assign( size , Inf< double >() );

 bool lower_changed = false;
 bool upper_changed = false;
 for( Index i = 0 ; i < size ; ++i ) {
  const Index j = range.first + i;
  const double old_L = f_L.empty() ? - Inf< double >() : f_L[ j ];
  const double old_U = f_U.empty() ? Inf< double >() : f_U[ j ];
  lower_changed = lower_changed || ( old_L != L[ i ] );
  upper_changed = upper_changed || ( old_U != U[ i ] );
  if( lower_changed && upper_changed )
   break;
  }
 if( ! lower_changed && ! upper_changed )
  return;

 if( f_L.empty() )
  f_L.assign( NumVars , - Inf< double >() );
 if( f_U.empty() )
  f_U.assign( NumVars , Inf< double >() );
 std::copy( L.begin() , L.end() , f_L.begin() + range.first );
 std::copy( U.begin() , U.end() , f_U.begin() + range.first );

 DQuadFunction * dqf = nullptr;
 if( ! IsPrimal ) {
  auto obj = memo_cast< FRealObjective * >( get_objective() );
  dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
            : nullptr;
  }
 // see set_box() above for why the Modification travel in a channel
 auto chnl = open_channel();
 refresh_box( range , dqf , make_par( eModBlck , chnl ) );
 close_channel( chnl );

 if( anyone_there_for( Modification::eModPhys ) ) {
  if( lower_changed )
   add_Modification( std::make_shared< MasterProblemRngdMod >(
                     this , MasterProblemMod::BoxLowerChanged , range ,
                     std::move( L ) ) );
  if( upper_changed )
   add_Modification( std::make_shared< MasterProblemRngdMod >(
                     this , MasterProblemMod::BoxUpperChanged , range ,
                     std::move( U ) ) );
  }

 // which coordinates are binary may have changed
 if( IsPrimal )
  refresh_local_branching( eModBlck );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_box( std::vector< double > L ,
                                  std::vector< double > U , Subset subset ,
                                  bool ordered )
{
 const auto size = subset.size();
 if( ! L.empty() && L.size() != size )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_box: L size does not match subset" ) );
 if( ! U.empty() && U.size() != size )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_box: U size does not match subset" ) );
 if( size == 0 )
  return;

 if( L.empty() )
  L.assign( size , - Inf< double >() );
 if( U.empty() )
  U.assign( size , Inf< double >() );

 if( ( ! ordered ) && size > 1 ) {
  std::vector< std::size_t > order( size );
  std::iota( order.begin() , order.end() , std::size_t( 0 ) );
  std::sort( order.begin() , order.end() ,
             [ & subset ]( auto i , auto j )
             { return( subset[ i ] < subset[ j ] ); } );
  Subset sorted_subset( size );
  std::vector< double > sorted_L( size );
  std::vector< double > sorted_U( size );
  for( std::size_t i = 0 ; i < size ; ++i ) {
   sorted_subset[ i ] = subset[ order[ i ] ];
   sorted_L[ i ] = L[ order[ i ] ];
   sorted_U[ i ] = U[ order[ i ] ];
   }
  subset = std::move( sorted_subset );
  L = std::move( sorted_L );
  U = std::move( sorted_U );
  }

 if( subset.back() >= Index( NumVars ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_box: subset index out of range" ) );
 for( std::size_t i = 1 ; i < size ; ++i )
  if( subset[ i - 1 ] >= subset[ i ] )
   throw( std::invalid_argument(
        "MasterProblemBlock::set_box: unordered or repeated subset" ) );

 bool lower_changed = false;
 bool upper_changed = false;
 for( std::size_t i = 0 ; i < size ; ++i ) {
  const auto j = subset[ i ];
  const double old_L = f_L.empty() ? - Inf< double >() : f_L[ j ];
  const double old_U = f_U.empty() ? Inf< double >() : f_U[ j ];
  lower_changed = lower_changed || ( old_L != L[ i ] );
  upper_changed = upper_changed || ( old_U != U[ i ] );
  if( lower_changed && upper_changed )
   break;
  }
 if( ! lower_changed && ! upper_changed )
  return;

 if( f_L.empty() )
  f_L.assign( NumVars , - Inf< double >() );
 if( f_U.empty() )
  f_U.assign( NumVars , Inf< double >() );
 for( std::size_t i = 0 ; i < size ; ++i ) {
  f_L[ subset[ i ] ] = L[ i ];
  f_U[ subset[ i ] ] = U[ i ];
  }

 DQuadFunction * dqf = nullptr;
 if( ! IsPrimal ) {
  auto obj = memo_cast< FRealObjective * >( get_objective() );
  dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
            : nullptr;
  }
 // see set_box() above for why the Modification travel in a channel
 auto chnl = open_channel();
 for( auto j : subset )
  refresh_box_coordinate( j , dqf , make_par( eModBlck , chnl ) );
 close_channel( chnl );

 if( anyone_there_for( Modification::eModPhys ) ) {
  if( lower_changed ) {
   auto lower_subset = subset;
   add_Modification( std::make_shared< MasterProblemSbstMod >(
                     this , MasterProblemMod::BoxLowerChanged ,
                     std::move( lower_subset ) , std::move( L ) , true ) );
   }
  if( upper_changed )
   add_Modification( std::make_shared< MasterProblemSbstMod >(
                     this , MasterProblemMod::BoxUpperChanged ,
                     std::move( subset ) , std::move( U ) , true ) );
  }

 // which coordinates are binary may have changed
 if( IsPrimal )
  refresh_local_branching( eModBlck );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_global_LB( double LB )
{
 if( IsPrimal ) {
  // the left-hand side of the value row, i.e., LB <= b*d + sum_k v^k
  const bool finite = std::isfinite( LB );
  f_global_LB_xbar = finite ? ( LB + f_C )
                            : - Inf< Function::FunctionValue >();
  if( ( f_abs_rep & k_mpb_built_cnst ) && LevelCns.get_function() )
   LevelCns.set_lhs( finite ? LB : - Inf< double >() , eNoBlck );
  if( anyone_there_for( Modification::eModPhys ) )
   add_Modification( std::make_shared< MasterProblemLowerBoundMod >(
                     this , MasterProblemLowerBoundMod::GlobalLowerBound ,
                     LB ) );
  return;
  }

 if( r_obj_idx < 0 )
  return;

 auto obj = memo_cast< FRealObjective * >( get_objective() );
 if( ! obj )
  return;
 auto dqf = memo_cast< DQuadFunction * >( obj->get_function() );
 if( ! dqf )
  return;

 // dual master sense matches IsConvex; the +LB_xbar*r term of the
 // textbook max form is negated when IsConvex (the whole objective is
 // in min form). The shifted lower bound is  LB_xbar = LB + f_C
 // . A non-finite LB (= no global bound
 // known) collapses the LB*r term to zero rather than leaking Inf
 // into the Objective.
 const bool finite = std::isfinite( LB );
 const double sgn = IsConvex ? -1.0 : 1.0;
 const double coeff = finite ? sgn * ( LB + f_C ) : 0.0;
 dqf->modify_term( DQuadFunction::Index( r_obj_idx ) , coeff , 0.0 );

 // cache the translated global lower bound LB + f_C, the value that the
 // r-multiplier carries
 f_global_LB_xbar = finite ? ( LB + f_C ) : - Inf< Function::FunctionValue >();

 // Var_r is meaningful only when LB is finite: unfix it now (it was
 // pinned to 0 in CreateDualMP), or re-pin it to 0 if LB has gone
 // back to -infinity. See the matching comment in CreateDualMP for
 // the rationale on the master normalization. As for Var_omega in
 // set_f_lev(), the Solver of the master is told, as it may have loaded
 // the master with Var_r still pinned
 if( finite ) {
  if( Var_r.is_fixed() )
   Var_r.is_fixed( false , eNoBlck );
  }
 else {
  Var_r.set_value( 0 );
  if( ! Var_r.is_fixed() )
   Var_r.is_fixed( true , eNoBlck );
  }

 if( anyone_there_for( Modification::eModPhys ) )
  add_Modification( std::make_shared< MasterProblemLowerBoundMod >(
                    this , MasterProblemLowerBoundMod::GlobalLowerBound ,
                    LB ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_F_at_x_bar( int k , double value )
{
 if( k < 0 || k >= int( f_F_at_x_bar.size() ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_F_at_x_bar: k out of range" ) );
 f_F_at_x_bar[ k ] = value;
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_F_at_x_bar( int k ) const
{
 if( k < 0 || k >= int( f_F_at_x_bar.size() ) )
  return( 0.0 );
 return( f_F_at_x_bar[ k ] );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_reference(
                              const std::vector< double > & x_bar ,
                              const std::vector< double > & F_at_x_bar )
{
 if( int( F_at_x_bar.size() ) != int( f_F_at_x_bar.size() ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_reference: F_at_x_bar size != NoHardCmps" ) );
 if( int( x_bar.size() ) != NumVars )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_reference: x_bar size != NumVars" ) );

 // capture the old reference *before* writing the new one, so the per-cut
 // shift below can be expressed as a delta against the old state. Diagonal
 // cuts in the master store the linearization error at the current x_bar,
 // signed to match the master objective sense, not the raw cut constant: this
 // is an internal numerical-stability choice and the caller never sees it.
 // When the reference moves to ( x_bar_new , F_new ) the stored b[ i ] must be
 // refreshed to track the new x_bar
 const std::vector< double > old_x_bar = f_x_bar;
 const std::vector< double > old_F     = f_F_at_x_bar;

 // a value that is not finite is no reference: the component keeps the
 // old one, so that inf - inf never reaches a stored constant
 std::vector< double > F = F_at_x_bar;
 for( std::size_t k = 0 ; k < F.size() ; ++k )
  if( ! std::isfinite( F[ k ] ) )
   F[ k ] = ( k < old_F.size() ) && std::isfinite( old_F[ k ] )
            ? old_F[ k ] : 0.0;

 auto issue_reference_mod = [ this ]( void ) {
  if( anyone_there_for( Modification::eModPhys ) )
   add_Modification( std::make_shared< MasterProblemMod >(
                     this , MasterProblemMod::ReferenceChanged ) );
  };

 // the iterate form ( f_v2_form == 1 ) stores no g . x_bar in the cuts, so
 // their refresh is the uniform per-component dF alone ( no g-shift ); only
 // the displacement form carries a per-cut g-shift dxbar
 const bool with_gx = ( f_v2_form == 0 );

 // Decide the per-cut shift dxbar AND re-align the lazy storage reference
 // BEFORE refreshing x_bar, so set_x_bar() computes the final lin-z gap in a
 // single pass ( = 0 when re-aligning, since f_x_ref is moved to x_bar here ).
 //  - plain displacement ( f_xref_tol == 0 ): shift by g . ( x_bar -
 //    old_x_bar ) at every move of the centre;
 //  - lazy reference ( f_xref_tol > 0 ): shift by g . ( x_bar - x_ref ) and
 //    re-align x_ref to x_bar ONLY when || x_bar - x_ref ||_inf exceeds the
 //    tolerance, or when there is a linear part [see set_xref_tol()];
 //    otherwise defer the whole g . ( x_bar - x_ref ) to the lin-z and shift
 //    the cut constants by the uniform dF alone.
 // ( iterate form: with_gx is false, dxbar stays empty -> dF-only refresh. )
 std::vector< double > dxbar;
 if( ( ! IsPrimal ) && with_gx && old_x_bar.size() == x_bar.size() ) {
  if( f_xref_tol > 0.0 ) {
   if( f_x_ref.size() != x_bar.size() )
    f_x_ref = old_x_bar;
   double drift = 0.0;
   for( std::size_t j = 0 ; j < x_bar.size() ; ++j )
    drift = std::max( drift , std::abs( x_bar[ j ] - f_x_ref[ j ] ) );
   if( ( drift > f_xref_tol ) || ( ( drift > 0.0 ) && has_linear_part() ) ) {
    dxbar.resize( x_bar.size() );
    for( std::size_t j = 0 ; j < x_bar.size() ; ++j )
     dxbar[ j ] = x_bar[ j ] - f_x_ref[ j ];
    f_x_ref = x_bar;  // re-align now so set_x_bar's lin-z gap is 0
    }
   }
  else {
   dxbar.resize( x_bar.size() );
   for( std::size_t j = 0 ; j < x_bar.size() ; ++j )
    dxbar[ j ] = x_bar[ j ] - old_x_bar[ j ];
   }
  }

 // refresh x_bar via the regular setter (which also updates any state that
 // depends on it, e.g. the lin-z gap on Var_z and the box-slack
 // coefficients); the re-align decision is already baked into f_x_ref
 set_x_bar( x_bar );

 // first-contact init of the lazy storage reference ( harmless / unused when
 // f_xref_tol == 0, where dxbar shifts against old_x_bar )
 if( ( ! IsPrimal ) && f_x_ref.size() != f_x_bar.size() )
  f_x_ref = f_x_bar;

 // commit the new per-component reference values
 f_F_at_x_bar = F;

 // Shift every cut's stored constant to track the moving reference.
 //  displacement form ( f_v2_form == 0 ): the stored full lin-error
 //    b[ i ] = sense_sign * ( F_k - alpha + g . x_bar ) is refreshed by
 //    sense_sign * ( ( F_new - F_old ) +
 //                    A[ i ] . ( x_bar_new - x_bar_old ) ).
 //  A vertical row represents A_i x + b_i <=/>= 0. In displacement
 //  coordinates its constant is b_i + A_i x_ref, so it receives the same
 //  geometric A_i . delta-x shift but no F_new - F_old term.
 //  iterate form ( f_v2_form == 1 ): the stored constant is only the
 //    F_k-relative b[ i ] = F_k - alpha ( the g . x_bar cross-term lives in
 //    the explicit +x_bar^T R lin-z ), so its refresh is the UNIFORM
 //    per-component delta dF = F_new - F_old with NO per-cut dot product.
 // Vertical rows in iterate form remain raw and receive no shift. Every B^k
 // is walked once, and the update is invisible to the caller.
 /* The new constants of the rows of a component are written by one
  * Modification [see PolyhedralFunction::modify_constants()], and the
  * product with the move is skipped when the reference has not moved, as
  * after a null step. Every f_alpha_refresh moves they are recomputed from
  * the raw ones instead [see set_alpha_refresh()]. */
 const bool had_ref = ( old_x_bar.size() == f_x_bar.size() );
 if( IsPrimal ) {
  dxbar.clear();
  if( had_ref && ( ! f_v2_form ) && ( old_x_bar != f_x_bar ) ) {
   dxbar.resize( f_x_bar.size() );
   for( std::size_t j = 0 ; j < f_x_bar.size() ; ++j )
    dxbar[ j ] = f_x_bar[ j ] - old_x_bar[ j ];
   }
  }
 else
  if( std::all_of( dxbar.begin() , dxbar.end() ,
                   []( double v ) { return( v == 0.0 ); } ) )
   dxbar.clear();

 bool exact = false;
 if( had_ref && ( f_alpha_refresh > 0 ) &&
     ( ++f_ref_moves >= f_alpha_refresh ) ) {
  exact = true;
  f_ref_moves = 0;
  }

 // the shift of the stored constant of row i of component k: in the
 // displacement form A_i . dx plus, unless the row is vertical, - dF in
 // the primal MP and dF in the dual one, all times the sense of the dual
 // MP; in the iterate form only the dF of the dual MP
 const double sense = IsPrimal ? 1.0 : ( IsConvex ? 1.0 : -1.0 );
 auto new_constants = [ & ]( int k , PolyhedralFunction & poly ,
                             std::vector< double > & nb ) -> bool {
  const auto & A = poly.get_A();
  const auto & b = poly.get_b();
  nb.assign( b.begin() , b.end() );
  if( ! had_ref )
   return( false );

  const double dF = ( k < int( old_F.size() ) )
                    ? ( F[ k ] - old_F[ k ] ) : F[ k ];
  const bool with_dF = ( ! IsPrimal ) || ( ! f_v2_form );
  const auto & lts = local_to_slot[ k ];
  bool changed = false;
  for( std::size_t i = 0 ; i < nb.size() ; ++i ) {
   const bool is_vert =
    poly.is_row_vertical( PolyhedralFunction::Index( i ) );
   if( exact ) {
    const int slot = i < lts.size() ? lts[ i ] : -1;
    if( ( slot >= 0 ) && ( slot < int( f_raw_alpha.size() ) ) &&
        ( ! std::isnan( f_raw_alpha[ slot ] ) ) ) {
     nb[ i ] = refreshed_constant( k , A[ i ] , f_raw_alpha[ slot ] ,
                                   is_vert );
     changed |= ( nb[ i ] != b[ i ] );
     continue;
     }
    }
   double dx_dot = 0.0;
   if( ! dxbar.empty() ) {
    const auto & Ai = A[ i ];
    if( HardLocal2Global.empty() ) {
     const std::size_t n = std::min( Ai.size() , dxbar.size() );
     for( std::size_t j = 0 ; j < n ; ++j )
      dx_dot += Ai[ j ] * dxbar[ j ];
     }
    else {  // A[ i ] is on the support of k
     const auto & S = HardLocal2Global[ k ];
     const std::size_t n = std::min( Ai.size() , S.size() );
     for( std::size_t li = 0 ; li < n ; ++li )
      if( S[ li ] < dxbar.size() )
       dx_dot += Ai[ li ] * dxbar[ S[ li ] ];
     }
    }
   double delta = dx_dot;
   if( ! is_vert && with_dF )
    delta += IsPrimal ? - dF : dF;
   delta *= sense;
   if( delta == 0.0 )
    continue;
   nb[ i ] += delta;
   changed = true;
   }
  return( changed );
  };

 auto chnl = open_channel();
 const auto cpar = make_par( eModBlck , chnl );
 std::vector< double > nb;

 for( int k = 0 ; k < int( HardCmps.size() ) ; ++k ) {
  auto * pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
  if( ! pfb )
   continue;
  auto & poly = pfb->get_PolyhedralFunction();

  if( new_constants( k , poly , nb ) )
   poly.modify_constants( nb , Range( 0 , nb.size() ) , cpar );

  // the raw LB^k does not move with the reference, its stored form does
  // (the frame of set_LB() and of the diagonal cuts); an absent bound
  // (raw == -INF) may be a fictitious one the caller manages
  if( ( k < int( f_LB_raw.size() ) ) && std::isfinite( f_LB_raw[ k ] ) ) {
   if( IsPrimal )
    poly.modify_bound( get_stored_constant( k , {} , f_LB_raw[ k ] ,
                                            false ) );
   else
    if( had_ref )
     poly.modify_bound( ( IsConvex ? 1.0 : -1.0 ) *
                        ( F[ k ] - f_LB_raw[ k ] ) );
   }
  }

 close_channel( chnl );

 issue_reference_mod();
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_reference( const std::vector< double > & x_bar ,
                                const std::vector< double > & F_at_x_bar ,
                                        double t )
{
 if( t <= 0.0 )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_reference: t must be strictly positive" ) );
 if( ( int( F_at_x_bar.size() ) != int( f_F_at_x_bar.size() ) ) ||
     ( int( x_bar.size() ) != NumVars ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_reference: wrong size of the reference" ) );

 // what depends on both is written with the new t when the centre moves,
 // and set_t() only writes what has not changed yet
 t_stab = t;
 set_reference( x_bar , F_at_x_bar );
 set_t( t );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::align_reference( void )
{
 // the lin-z of a deferred residual would also move the linear part [see
 // set_xref_tol()]: set_reference() re-aligns x_ref when it is given the
 // reference that is already there
 if( IsPrimal || ( ! has_linear_part() ) || ( cut_ref() == f_x_bar ) )
  return;

 const auto x_bar = f_x_bar;
 const auto F = f_F_at_x_bar;
 set_reference( x_bar , F );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_x_bar( const std::vector< double > & x_bar )
{
 if( int( x_bar.size() ) != NumVars )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_x_bar: x_bar must have NumVars entries" ) );

 // record the new stability centre: every linearization-error translation
 // (add_cut / modify_cut / modify_alpha incoming_b, the set_reference cut
 // shift, get_aggregated_alpha's z . x_bar reconstruction) reads f_x_bar
 f_x_bar = x_bar;

 // refresh the absorbed BendersBFunction RowConstraints (primal MP):
 // their right-hand side(s) are  A_i . x_bar + b_i  for the side(s)
 // marked dynamic by the original ConstraintSide; the static side(s)
 // keep their snapshot from absorb_BBF_into_primal_MP()
 if( IsPrimal ) {
  // in raw form x_bar is in the linear part of ||x-x_bar||^2/(2t), in the
  // translated one in that of the quadratic 0-th component
  if( f_v2_form || ( ! f_rho.empty() ) )
   refresh_primal_objective();

  // the box moves with x_bar in translated form, and with the trust region:
  // two sides per coordinate, in one channel
  if( ( ( ! f_v2_form ) || ( StblType == kTrustRegion ) ) &&
      ( int( Bounds_d.size() ) == NumVars ) ) {
   auto chnl = open_channel();
   refresh_box( Range( 0 , Index( NumVars ) ) , nullptr ,
                make_par( eModBlck , chnl ) );
   close_channel( chnl );
   }

  // and so do the local branching, the linear constraints and the
  // absorbed BendersBFunction rows
  refresh_local_branching( eModBlck );
  refresh_linear_constraint_sides( eModBlck );
  refresh_host_sides( eModBlck );
  refresh_easy_BBF_sides( eModBlck );

  return;
  }

 if( int( z_obj_idx.size() ) != NumVars )
  return;

 auto obj = memo_cast< FRealObjective * >( get_objective() );
 if( ! obj )
  return;
 auto dqf = memo_cast< DQuadFunction * >( obj->get_function() );
 if( ! dqf )
  return;

 // Refresh the z quadratic consistently with generate_dual_objective().
 // The level probe is a proximal master and must keep the t-dependent
 // curvature; true pure level switches to the fixed 1/2 ||z||^2 curvature.
 // Dropping this term during set_x_bar() leaves the dual level master nearly
 // linear and can make the first non-empty QP numerically pathological.
 // The cuts are stored in the linearization-error frame b = F(x_bar) - alpha
 // - g . x_bar, which has already absorbed the stability centre into sigma:
 // the disaggregated proximal dual then reads max_theta [ - Sigma -
 // (t/2)||z||^2 ] with NO explicit x_bar . z term (the centre lives entirely
 // in d-space), so the linear z coefficient is normally left at 0.
 // EXCEPTIONS carrying an explicit linear z term:
 //  iterate form ( f_v2_form == 1 ): the cuts carry NO g . x_bar at all, so
 //   the master objective reproduces it as the explicit +x_bar^T z cross-term
 //   in the textbook max form, lin_coeff = sgn * x_bar_j;
 //  lazy reference ( displacement, f_xref_tol > 0 ): the master is the
 //   displacement one written at x_ref instead of x_bar, i.e., the iterate
 //   form with x_ref in place of 0. The cuts bake g . x_ref, and so do the
 //   box, the linear constraints and the easy components [see
 //   dual_anchor()], and the residual rides here, lin_coeff = sgn (x_bar_j -
 //   x_ref_j) ( = 0 when x_ref tracks x_bar, i.e. tol == 0 -> plain frame ).
 //   As z also has the slacks of the box and of the linear constraints and
 //   the easy components, whatever of them were left at x_bar would be
 //   moved by the residual as well, e.g., the box by x_bar - x_ref.
 // The sign convention ±t/2 follows the Objective sense (negated under
 // IsConvex).
 const double sgn = IsConvex ? -1.0 : 1.0;
 const bool level_probe = has_initial_level_objective();
 const bool true_level = ( StblType == kLevel ) && ( ! level_probe );
 const bool has_quad = ( StblType == kProximal ) ||
                       ( StblType == kDoublyStabilized ) ||
                       ( StblType == kLevel );
 const double quad_coeff = has_quad ? - sgn * ( ( ( true_level &&
                                                    ! is_lambda_fixed() ) ||
                                                  z_scaled() )
                                                ? 0.5 : t_stab / 2.0 )
                                    : 0.0;
 const bool iterate = ( f_v2_form != 0 );
 const bool lazy = ( ! iterate ) && ( f_xref_tol > 0.0 ) &&
                   ( int( f_x_ref.size() ) == NumVars );
 // the terms that change, in one Modification
 {
  std::vector< DQuadFunction::Coefficient > lin , quad;
  Subset nms;
  for( int j = 0 ; j < NumVars ; ++j ) {
   double lin_coeff = 0.0;
   if( iterate )
    lin_coeff = sgn * f_x_bar[ j ];
   else if( lazy )
    lin_coeff = sgn * ( f_x_bar[ j ] - f_x_ref[ j ] );
   lin_coeff /= z_scale();
   const auto i = DQuadFunction::Index( z_obj_idx[ j ] );
   if( ( dqf->get_linear_coefficient( i ) == lin_coeff ) &&
       ( dqf->get_quadratic_coefficient( i ) == quad_coeff ) )
    continue;
   lin.push_back( lin_coeff );
   quad.push_back( quad_coeff );
   nms.push_back( i );
   }
  if( ! nms.empty() )
   dqf->modify_terms( quad.cbegin() , lin.cbegin() , std::move( nms ) );
  }

 // refresh the Lambda-box slack coefficients: in the displacement form
 // s^+_j carries sgn*(L_j - x_bar_j) and s^-_j carries -sgn*(U_j - x_bar_j),
 // both moving with the stability centre ( with x_ref in place of x_bar
 // under the lazy reference [see dual_anchor()] ); in the iterate form the
 // box stays invariant ( s^+_j = sgn*L_j, s^-_j = -sgn*U_j ) because x_bar
 // lives in the Var_z linear coefficient instead, unless it is intersected
 // with the trust region, which moves with the centre in both forms. Entries
 // with a non-finite bound keep their fixed-to-0 slack and 0 coefficient
 if( ( int( s_plus_obj_idx.size() ) == NumVars ) &&
     ( int( s_minus_obj_idx.size() ) == NumVars ) &&
     ( ( ! f_L.empty() ) || ( ! f_U.empty() ) ||
       ( StblType == kTrustRegion ) ) ) {
  auto chnl = open_channel();
  refresh_box( Range( 0 , Index( NumVars ) ) , dqf ,
               make_par( eModBlck , chnl ) );
  close_channel( chnl );
  }

 // and so do the sides of the linear constraints
 refresh_linear_constraint_sides( eModBlck );

 // Displacement form has no explicit x_bar * z term. Restore its exact easy
 // component part directly as x_bar * g^k(u^k), using the cached sparse map
 // built in CreateDualMP(), x_ref * g^k(u^k) under the lazy reference, whose
 // lin-z gives the rest. Iterate form needs no such correction.
 if( ( ! iterate ) && ( ! easy_obj_idx.empty() ) )
  for( std::size_t h = 0 ; h < EasyObjCoeffs.size() ; ++h )
   dqf->modify_term( DQuadFunction::Index( easy_obj_idx[ h ] ) ,
                     easy_obj_coeff( h ) , 0.0 );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_u_bar( const std::vector< double > & )
{
 // skeleton: makes the upper-centre API available so callers can
 // be written against the final interface today, but the kUpperLower
 // stabilization is not yet implemented
 throw( std::logic_error(
      "MasterProblemBlock::set_u_bar: kUpperLower stabilization is not "
      "yet implemented" ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_l_bar( const std::vector< double > & )
{
 // skeleton: see set_u_bar; kUpperLower stabilization is not yet
 // implemented
 throw( std::logic_error(
      "MasterProblemBlock::set_l_bar: kUpperLower stabilization is not "
      "yet implemented" ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_linear_part( const std::vector< double > & b )
{
 if( int( b.size() ) != NumVars )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_linear_part: b must have NumVars entries" ) );

 if( f_linear_part == b )
  return;

 f_linear_part = b;

 // Under the primal MP the linear part belongs directly to the Objective.
 if( IsPrimal ) {
  set_b( b );
  }
 else {
  // Dual MP: the linear part b of the original sum-function enters the
 // j-th coupling row *scaled by the master multiplier lambda*
 //     z_j - lambda * b_j + s^+_j - s^-_j - sum_{k, i} theta^k_i a^k_{i,j} = 0
 // and is therefore NOT a constant RHS offset. The reason is the master
 // normalization: each hard component's simplex sum_i theta^k_i + gamma^k
 // equals lambda (with K * lambda + r - omega = 1), so the theta-side
 // terms are carried at "mass lambda". The linear part is the gradient of
 // the super-easy 0-th component and must ride at the *same* mass, i.e.
 // lambda * b_j, otherwise it would be over-weighted by a factor K = 1/lambda
 // relative to every f_k and the aggregate z* (= the search direction)
 // would be a wrong convex combination -- which, when b is comparable to
 // the component subgradients, can even flip the sign of z* and send the
 // step uphill. The lambda * b_j term lives as the coefficient -b_j on
 // Var_lambda, kept at position 1 of every coupling LinearFunction by
 // CreateDualMP; the RHS stays 0
  // one coefficient per coupling row: they all go into a single
  // GroupModification, so that a Solver able to write a whole set of them in
  // one operation does that instead of one call per row
  auto chnl = open_channel();
  const auto cpar = make_par( eModBlck , chnl );

  int j = 0;
  for( auto & cns : CouplingCns ) {
   auto * lf = static_cast< LinearFunction * >( cns.get_function() );
   lf->modify_coefficient( 1 , - b[ j ] , cpar );
   ++j;
   }

  close_channel( chnl );
  align_reference();
  }

 if( anyone_there_for( Modification::eModPhys ) )
  add_Modification( std::make_shared< MasterProblemRngdMod >(
                    this , MasterProblemMod::LinearPartChanged ,
                    Range( 0 , Index( NumVars ) ) ,
                    MasterProblemRngdMod::Values( b ) ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_linear_part( std::vector< double > b ,
                                          Range range )
{
 if( range.second < range.first || range.second > Index( NumVars ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_linear_part: invalid range" ) );
 const auto size = range.second - range.first;
 if( b.size() != size )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_linear_part: b size does not match range" ) );
 if( size == 0 )
  return;

 bool changed = false;
 for( Index i = 0 ; i < size ; ++i )
  if( f_linear_part[ range.first + i ] != b[ i ] ) {
   changed = true;
   break;
   }
 if( ! changed )
  return;

 std::copy( b.begin() , b.end() , f_linear_part.begin() + range.first );

 if( IsPrimal ) {
  if( ! Var_d.empty() ) {
   refresh_primal_objective();
   refresh_primal_level_linear_part( range );
   }
  }
 else {
  // see set_linear_part() above for why they travel in one group
  auto chnl = open_channel();
  const auto cpar = make_par( eModBlck , chnl );

  Index j = 0;
  for( auto & cns : CouplingCns ) {
   if( j >= range.second )
    break;
   if( j >= range.first ) {
    auto * lf = static_cast< LinearFunction * >( cns.get_function() );
    lf->modify_coefficient( 1 , - b[ j - range.first ] , cpar );
    }
   ++j;
   }

  close_channel( chnl );
  align_reference();
  }

 if( anyone_there_for( Modification::eModPhys ) )
  add_Modification( std::make_shared< MasterProblemRngdMod >(
                    this , MasterProblemMod::LinearPartChanged , range ,
                    std::move( b ) ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_linear_part( std::vector< double > b ,
                                          Subset subset , bool ordered )
{
 const auto size = subset.size();
 if( b.size() != size )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_linear_part: b size does not match subset" ) );
 if( size == 0 )
  return;

 if( ( ! ordered ) && size > 1 ) {
  std::vector< std::size_t > order( size );
  std::iota( order.begin() , order.end() , std::size_t( 0 ) );
  std::sort( order.begin() , order.end() ,
             [ & subset ]( auto i , auto j )
             { return( subset[ i ] < subset[ j ] ); } );
  Subset sorted_subset( size );
  std::vector< double > sorted_b( size );
  for( std::size_t i = 0 ; i < size ; ++i ) {
   sorted_subset[ i ] = subset[ order[ i ] ];
   sorted_b[ i ] = b[ order[ i ] ];
   }
  subset = std::move( sorted_subset );
  b = std::move( sorted_b );
  }

 if( subset.back() >= Index( NumVars ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_linear_part: subset index out of range" ) );
 for( std::size_t i = 1 ; i < size ; ++i )
  if( subset[ i - 1 ] >= subset[ i ] )
   throw( std::invalid_argument(
        "MasterProblemBlock::set_linear_part: unordered or repeated "
        "subset" ) );

 bool changed = false;
 for( std::size_t i = 0 ; i < size ; ++i )
  if( f_linear_part[ subset[ i ] ] != b[ i ] ) {
   changed = true;
   break;
   }
 if( ! changed )
  return;

 for( std::size_t i = 0 ; i < size ; ++i )
  f_linear_part[ subset[ i ] ] = b[ i ];

 if( IsPrimal ) {
  if( ! Var_d.empty() ) {
   refresh_primal_objective();
   refresh_primal_level_linear_part( subset );
   }
  }
 else {
  // see set_linear_part() above for why they travel in one group
  auto chnl = open_channel();
  const auto cpar = make_par( eModBlck , chnl );

  std::size_t i = 0;
  Index j = 0;
  for( auto & cns : CouplingCns ) {
   if( i == size )
    break;
   if( j == subset[ i ] ) {
    auto * lf = static_cast< LinearFunction * >( cns.get_function() );
    lf->modify_coefficient( 1 , - b[ i ] , cpar );
    ++i;
    }
   ++j;
   }

  close_channel( chnl );
  align_reference();
  }

 if( anyone_there_for( Modification::eModPhys ) )
  add_Modification( std::make_shared< MasterProblemSbstMod >(
                    this , MasterProblemMod::LinearPartChanged ,
                    std::move( subset ) , std::move( b ) , true ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::append_coordinate_state( int n , ModParam issueMod )
{
 if( n <= 0 )
  return;

 if( n > std::numeric_limits< int >::max() - NumVars )
  throw( std::overflow_error(
       "MasterProblemBlock::append_coordinate_state: dimension overflow" ) );

 const int old_n = NumVars;
 const int new_n = old_n + n;
 const bool vars_built = f_abs_rep & k_mpb_built_var;
 const bool cnst_built = f_abs_rep & k_mpb_built_cnst;

 if( cnst_built && ! vars_built )
  throw( std::logic_error(
       "MasterProblemBlock::append_coordinate_state: constraints built "
       "without variables" ) );

 auto wrong_optional_size = [ old_n ]( const std::vector< double > & values ) {
  return( ! values.empty() && int( values.size() ) != old_n );
  };

 if( int( f_x_bar.size() ) != old_n ||
     int( f_linear_part.size() ) != old_n ||
     wrong_optional_size( f_x_ref ) || wrong_optional_size( f_L ) ||
     wrong_optional_size( f_U ) || wrong_optional_size( f_rho ) )
  throw( std::logic_error(
       "MasterProblemBlock::append_coordinate_state: inconsistent caches" ) );

 if( vars_built ) {
  if( IsPrimal ) {
   if( int( Var_d.size() ) != old_n ||
       int( Var_d_idx.size() ) != old_n ||
       ( cnst_built && ( int( Bounds_d.size() ) != old_n ||
                         int( Bounds_d_idx.size() ) != old_n ) ) )
    throw( std::logic_error(
         "MasterProblemBlock::append_coordinate_state: inconsistent "
         "primal coordinate groups" ) );
   }
  else
   if( int( Var_z.size() ) != old_n ||
       int( Var_z_idx.size() ) != old_n ||
       int( Var_s_plus.size() ) != old_n ||
       int( Var_s_plus_idx.size() ) != old_n ||
       int( Var_s_minus.size() ) != old_n ||
       int( Var_s_minus_idx.size() ) != old_n )
    throw( std::logic_error(
         "MasterProblemBlock::append_coordinate_state: inconsistent "
         "dual coordinate groups" ) );
  }

 // A new coordinate is born at zero. Empty bound vectors retain their
 // compact meaning of an entirely infinite side of the box.
 f_x_bar.resize( new_n , 0.0 );
 f_linear_part.resize( new_n , 0.0 );
 if( ! f_x_ref.empty() )
  f_x_ref.resize( new_n , 0.0 );
 if( ! f_L.empty() )
  f_L.resize( new_n , - Inf< double >() );
 if( ! f_U.empty() )
  f_U.resize( new_n , Inf< double >() );
 if( ! f_rho.empty() )
  f_rho.resize( new_n , 0.0 );
 if( ! f_integer.empty() )  // a new coordinate is continuous
  f_integer.resize( new_n , false );

 if( vars_built ) {
  if( IsPrimal ) {
   std::list< ColVariable > new_d( n );
   append_indexed_group( new_d , Var_d_idx ,
                         [ this , issueMod ]( auto & additions ) {
    add_dynamic_variables( Var_d , additions , issueMod );
    } );

   if( cnst_built ) {
    std::list< BoxConstraint > new_bounds( n );
    auto bound = new_bounds.begin();
    for( int j = old_n ; j < new_n ; ++j , ++bound ) {
     bound->set_variable( Var_d_idx[ j ] , eNoMod );
     bound->set_lhs( - Inf< double >() , eNoMod );
     bound->set_rhs( Inf< double >() , eNoMod );
     }
    append_indexed_group( new_bounds , Bounds_d_idx ,
                          [ this , issueMod ]( auto & additions ) {
     add_dynamic_constraints( Bounds_d , additions , issueMod );
     } );
    }
   }
  else {
   // as in generate_dual_abstract_variables(): under the trust region z is
   // fixed to 0, and the box of the new coordinates is the trust region
   std::list< ColVariable > new_z( n );
   if( has_trust_region() )
    for( auto & zj : new_z ) {
     zj.set_value( 0.0 );
     zj.is_fixed( true , eNoMod );
     }
   append_indexed_group( new_z , Var_z_idx ,
                         [ this , issueMod ]( auto & additions ) {
    add_dynamic_variables( Var_z , additions , issueMod );
    } );

   std::list< ColVariable > new_s_plus( n );
   std::list< ColVariable > new_s_minus( n );
   auto plus = new_s_plus.begin();
   auto minus = new_s_minus.begin();
   for( int j = old_n ; j < new_n ; ++j , ++plus , ++minus ) {
    double lhs , rhs;
    primal_box( Index( j ) , lhs , rhs );
    plus->is_positive( true , eNoMod );
    plus->set_value( 0.0 );
    plus->is_fixed( ! std::isfinite( lhs ) , eNoMod );
    minus->is_positive( true , eNoMod );
    minus->set_value( 0.0 );
    minus->is_fixed( ! std::isfinite( rhs ) , eNoMod );
    }
   append_indexed_group( new_s_plus , Var_s_plus_idx ,
                         [ this , issueMod ]( auto & additions ) {
    add_dynamic_variables( Var_s_plus , additions , issueMod );
    } );
   append_indexed_group( new_s_minus , Var_s_minus_idx ,
                         [ this , issueMod ]( auto & additions ) {
    add_dynamic_variables( Var_s_minus , additions , issueMod );
    } );
   }
  }

 MaxSGLen = new_n;
 NumVars = new_n;
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::append_coupling_rows( int first , int n ,
                                               ModParam issueMod )
{
 if( n <= 0 || IsPrimal || ! ( f_abs_rep & k_mpb_built_cnst ) )
  return;

 if( first < 0 || first > NumVars || n > NumVars - first )
  throw( std::invalid_argument(
       "MasterProblemBlock::append_coupling_rows: invalid range" ) );

 const int last = first + n;
 if( int( CouplingCns.size() ) != first ||
     int( Var_z_idx.size() ) < last ||
     int( Var_s_plus_idx.size() ) < last ||
     int( Var_s_minus_idx.size() ) < last ||
     int( f_linear_part.size() ) < last )
  throw( std::logic_error(
       "MasterProblemBlock::append_coupling_rows: inconsistent coordinate "
       "state" ) );

 // Build every row completely before publishing it to the dynamic group.
 // Positions 0..3 deliberately match generate_dual_abstract_constraints(),
 // because set_linear_part() updates the lambda coefficient at position 1.
 std::vector< LinearFunction::v_coeff_pair > terms( n );
 for( int j = first ; j < last ; ++j ) {
  auto & row = terms[ j - first ];
  row.reserve( 4 );
  row.emplace_back( Var_z_idx[ j ]      ,  1.0 / z_scale() );
  row.emplace_back( & Var_lambda        , - f_linear_part[ j ] );
  row.emplace_back( Var_s_plus_idx[ j ] ,  1.0 );
  row.emplace_back( Var_s_minus_idx[ j ], -1.0 );
  }

 // In the sparse case the caller must publish the updated easy local-to-global
 // maps before this method: only easy variables mapped into [first, last) are
 // appended, while components that do not depend on a new coordinate add 0.
 if( NoEasyCmps > 0 )
  add_LBF_to_coupling_rows( terms , Index( first ) );

 std::list< FRowConstraint > new_rows( n );
 auto row = new_rows.begin();
 for( int i = 0 ; i < n ; ++i , ++row ) {
  row->set_function( new LinearFunction( std::move( terms[ i ] ) , 0.0 ) ,
                     eNoMod );
  row->set_lhs( 0.0 , eNoMod );
  row->set_rhs( 0.0 , eNoMod );
  }

 add_dynamic_constraints( CouplingCns , new_rows , issueMod );
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::append_primal_level_coordinates(
                                      int first , int n , ModParam issueMod )
{
 if( n <= 0 || ! IsPrimal || ! ( f_abs_rep & k_mpb_built_cnst ) ||
     ! LevelCns.get_function() )
  return;

 auto * lf = memo_cast< LinearFunction * >( LevelCns.get_function() );
 if( ! lf )
  return;

 if( first < 0 || first > NumVars || n > NumVars - first ||
     int( Var_d_idx.size() ) < first + n ||
     int( f_linear_part.size() ) < first + n ||
     int( level_d_idx.size() ) != first )
  throw( std::logic_error(
       "MasterProblemBlock::append_primal_level_coordinates: inconsistent "
       "coordinate state" ) );

 const int base = int( lf->get_num_active_var() );
 LinearFunction::v_coeff_pair terms;
 terms.reserve( n );
 for( int j = first ; j < first + n ; ++j )
  terms.emplace_back( Var_d_idx[ j ] , f_linear_part[ j ] );

 lf->add_variables( std::move( terms ) , issueMod );
 level_d_idx.reserve( first + n );
 for( int h = 0 ; h < n ; ++h )
  level_d_idx.push_back( base + h );
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::append_coordinate_objective( int first , int n ,
                                                       ModParam issueMod )
{
 if( n <= 0 || ! ( f_abs_rep & k_mpb_built_obj ) )
  return;

 if( first < 0 || first > NumVars || n > NumVars - first )
  throw( std::invalid_argument(
       "MasterProblemBlock::append_coordinate_objective: invalid range" ) );

 auto * obj = memo_cast< FRealObjective * >( get_objective() );
 auto * dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                  : nullptr;
 if( ! dqf )
  throw( std::logic_error(
       "MasterProblemBlock::append_coordinate_objective: expected "
       "DQuadFunction" ) );

 const int last = first + n;
 const int base = int( dqf->get_num_active_var() );
 DQuadFunction::v_coeff_triple triples;

 if( IsPrimal ) {
  if( int( Var_d_idx.size() ) < last || int( d_obj_idx.size() ) != first )
   throw( std::logic_error(
        "MasterProblemBlock::append_coordinate_objective: inconsistent "
        "primal objective state" ) );

  d_obj_idx.reserve( last );
  triples.reserve( n );

  for( int j = first ; j < last ; ++j ) {
   const auto [ lin , quad ] = primal_objective_term( Index( j ) );
   triples.emplace_back( Var_d_idx[ j ] , lin , quad );
   }

  dqf->add_variables( std::move( triples ) , issueMod );
  for( int i = 0 ; i < n ; ++i )
   d_obj_idx.push_back( base + i );
  return;
  }

 if( int( Var_z_idx.size() ) < last ||
     int( Var_s_plus_idx.size() ) < last ||
     int( Var_s_minus_idx.size() ) < last ||
     int( z_obj_idx.size() ) != first ||
     int( s_plus_obj_idx.size() ) != first ||
     int( s_minus_obj_idx.size() ) != first )
  throw( std::logic_error(
       "MasterProblemBlock::append_coordinate_objective: inconsistent "
       "dual objective state" ) );

 z_obj_idx.reserve( last );
 s_plus_obj_idx.reserve( last );
 s_minus_obj_idx.reserve( last );
 triples.reserve( 3 * n );

 const double sgn = IsConvex ? -1.0 : 1.0;
 const bool level_probe = has_initial_level_objective();
 const bool true_level = ( StblType == kLevel ) && ! level_probe;
 const bool has_quad = ( StblType == kProximal ) ||
                       ( StblType == kDoublyStabilized ) ||
                       ( StblType == kLevel );
 const double quad = has_quad ? - sgn * ( ( ( true_level &&
                                              ! is_lambda_fixed() ) ||
                                            z_scaled() )
                                          ? 0.5 : t_stab / 2.0 ) : 0.0;
 const bool iterate = ( f_v2_form != 0 );
 const bool lazy = ! iterate && ( f_xref_tol > 0.0 ) &&
                   ( int( f_x_ref.size() ) == NumVars );

 const int z_offset = int( triples.size() );
 for( int j = first ; j < last ; ++j ) {
  double linear = 0.0;
  if( iterate )
   linear = sgn * f_x_bar[ j ];
  else if( lazy )  // [see set_x_bar()]
   linear = sgn * ( f_x_bar[ j ] - f_x_ref[ j ] );
  triples.emplace_back( Var_z_idx[ j ] , linear / z_scale() , quad );
  }

 std::vector< double > lower( n ) , upper( n );
 for( int j = first ; j < last ; ++j )
  primal_box( Index( j ) , lower[ j - first ] , upper[ j - first ] );

 const int s_plus_offset = int( triples.size() );
 for( int j = first ; j < last ; ++j ) {
  const double lhs = lower[ j - first ];
  triples.emplace_back( Var_s_plus_idx[ j ] ,
                        std::isfinite( lhs ) ? sgn * lhs : 0.0 , 0.0 );
  }

 const int s_minus_offset = int( triples.size() );
 for( int j = first ; j < last ; ++j ) {
  const double rhs = upper[ j - first ];
  triples.emplace_back( Var_s_minus_idx[ j ] ,
                        std::isfinite( rhs ) ? - sgn * rhs : 0.0 , 0.0 );
  }

 dqf->add_variables( std::move( triples ) , issueMod );
 for( int i = 0 ; i < n ; ++i ) {
  z_obj_idx.push_back( base + z_offset + i );
  s_plus_obj_idx.push_back( base + s_plus_offset + i );
  s_minus_obj_idx.push_back( base + s_minus_offset + i );
  }
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::add_vars( int n )
{
 if( n <= 0 )
  return;

 for( int k = 0 ; k < int( HardCmps.size() ) ; ++k )
  if( get_bundle_size( k ) != 0 )
   throw( std::invalid_argument(
        "MasterProblemBlock::add_vars: coefficients of existing cuts are "
        "required" ) );

 add_vars( n , AddedCutCoefficients( HardCmps.size() ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::add_vars( int n ,
                                   AddedCutCoefficients coefficients ,
                                   const std::vector< std::vector< Index > > &
                                                                  new_support )
{
 if( n <= 0 )
  return;
 cut_index_drop();  // the rows get longer
 if( coefficients.size() != HardCmps.size() )
  throw( std::invalid_argument(
       "MasterProblemBlock::add_vars: wrong number of hard components" ) );
 if( ( ! HardLocal2Global.empty() ) && ( ! new_support.empty() ) &&
     ( new_support.size() != HardCmps.size() ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::add_vars: new_support has not one entry per "
       "hard component" ) );

 const int first = NumVars;
 const bool vars_built = f_abs_rep & k_mpb_built_var;

 // Validate all caller-owned data before changing the master. The matrices
 // are indexed by persistent cut slot; PolyhedralFunction rows, instead,
 // are compact and are reconstructed below through slot_local.
 for( int k = 0 ; k < int( HardCmps.size() ) ; ++k ) {
  auto * pfb = pfb_at( HardCmps , k , "MasterProblemBlock::add_vars" );
  auto & pf = pfb->get_PolyhedralFunction();
  const int nr = int( pf.get_nrows() );

  if( ! vars_built && nr != 0 )
   throw( std::logic_error(
        "MasterProblemBlock::add_vars: cuts exist before the master "
        "variables have been generated" ) );
  if( vars_built && ( pf.get_num_active_var() != hard_size( k ) ) )
   throw( std::logic_error(
        "MasterProblemBlock::add_vars: inconsistent PFB dimension" ) );

  std::vector< bool > seen( nr , false );
  const int nslots = int( slot_owner.size() );
  const auto & supplied = coefficients[ k ];
  for( int slot = 0 ; slot < nslots ; ++slot ) {
   const int loc = local_of( k , slot );
   if( loc < 0 ) {
    if( slot < int( supplied.size() ) && ! supplied[ slot ].empty() )
     throw( std::invalid_argument(
          "MasterProblemBlock::add_vars: coefficients supplied for an "
          "empty cut slot" ) );
    continue;
    }
   if( loc >= nr || seen[ loc ] )
    throw( std::logic_error(
         "MasterProblemBlock::add_vars: invalid slot-to-row map" ) );
   if( slot >= int( supplied.size() ) ||
       int( supplied[ slot ].size() ) != n )
    throw( std::invalid_argument(
         "MasterProblemBlock::add_vars: missing or wrongly sized cut "
         "coefficients" ) );
   seen[ loc ] = true;
   }
  if( std::find( seen.begin() , seen.end() , false ) != seen.end() )
   throw( std::logic_error(
        "MasterProblemBlock::add_vars: incomplete slot-to-row map" ) );
  for( int slot = nslots ; slot < int( supplied.size() ) ; ++slot )
   if( ! supplied[ slot ].empty() )
    throw( std::invalid_argument(
         "MasterProblemBlock::add_vars: cut slot out of range" ) );
  }

 const auto chnl = open_channel();
 const auto cpar = make_par( eModBlck , chnl );
 try {
  append_coordinate_state( n , cpar );
  append_coupling_rows( first , n , cpar );
  append_primal_level_coordinates( first , n , cpar );

  // without the abstract representation only the supports grow
  if( ( ! vars_built ) && ( ! HardLocal2Global.empty() ) )
   for( int k = 0 ; k < int( HardCmps.size() ) ; ++k )
    if( new_support.empty() )
     for( int j = first ; j < first + n ; ++j )
      HardLocal2Global[ k ].push_back( Index( j ) );
    else
     for( auto j : new_support[ k ] )
      HardLocal2Global[ k ].push_back( j );

  if( vars_built )
   for( int k = 0 ; k < int( HardCmps.size() ) ; ++k ) {
    auto * pfb = pfb_at( HardCmps , k , "MasterProblemBlock::add_vars" );
    auto & pf = pfb->get_PolyhedralFunction();
    // the new coordinates entering the support of k, as offsets from first
    std::vector< Index > in;
    if( HardLocal2Global.empty() || new_support.empty() ) {
     in.resize( n );
     std::iota( in.begin() , in.end() , 0 );
     }
    else
     for( auto j : new_support[ k ] ) {
      if( ( j < Index( first ) ) || ( j >= Index( first + n ) ) ||
          ( std::find( in.begin() , in.end() , j - first ) != in.end() ) )
       throw( std::invalid_argument( "MasterProblemBlock::add_vars: "
                                     "new_support has an index out of "
                                     "[ NumVars , NumVars + n ) or twice" ) );
      in.push_back( j - first );
      }

    PolyhedralFunction::MultiVector added(
     pf.get_nrows() , PolyhedralFunction::RealVector( in.size() , 0.0 ) );

    for( int slot = 0 ; slot < int( slot_owner.size() ) ; ++slot ) {
     const int loc = local_of( k , slot );
     if( loc < 0 )
      continue;
     auto & c = coefficients[ k ][ slot ];
     if( ( in.size() == std::size_t( n ) ) &&
         std::is_sorted( in.begin() , in.end() ) )
      added[ loc ] = std::move( c );  // all of them, in their order
     else {
      // the entries of in are distinct, hence c is 0 out of them iff it
      // has there as many nonzeros as in all
      std::size_t nz = 0;
      for( std::size_t h = 0 ; h < in.size() ; ++h )
       if( ( added[ loc ][ h ] = c[ in[ h ] ] ) != 0 )
        ++nz;
      if( std::size_t( std::count_if( c.begin() , c.end() ,
                                      []( double cj ) { return( cj != 0 ); }
                                      ) ) != nz )
       throw( std::invalid_argument( "MasterProblemBlock::add_vars: a cut "
                                     "has a nonzero coefficient on a new "
                                     "coordinate out of the support of its "
                                     "component" ) );
      }
     }

    if( ! IsPrimal )
     for( auto & row : added )
      for( auto & value : row )
       value = - value;

    // the support grows before the variables are given to PF(), so that in
    // the dual the coupling rows of the new ones are known [see
    // PolyhedralFunctionBlock::set_coupling_rows()]
    if( ! HardLocal2Global.empty() ) {
     for( auto o : in )
      HardLocal2Global[ k ].push_back( Index( first ) + o );
     if( ! IsPrimal )
      pfb->set_coupling_rows( HardLocal2Global[ k ] );
     }

    PolyhedralFunction::VarVector variables;
    variables.reserve( in.size() );
    for( auto o : in )
     variables.push_back( IsPrimal ? Var_d_idx[ first + o ]
                                   : Var_z_idx[ first + o ] );
    pf.add_variables( std::move( variables ) , std::move( added ) , cpar );
    }

  append_coordinate_objective( first , n , cpar );

  // in the displacement form the easy components also need the x_bar part
  // of the new coordinates in the Objective [see CreateDualMP()]
  for( Index easy_id = 0 ; easy_id < EasyCmps.size() ; ++easy_id )
   for( Index i = 0 ; i < EasyCmps[ easy_id ]->get_num_active_var() ; ++i ) {
    const Index j = easy_local_to_global( easy_id , i );
    if( ( j >= Index( first ) ) && ( j < Index( first + n ) ) )
     add_easy_objective_terms( easy_id , j , i , cpar );
    }
  }
 catch( ... ) {
  close_channel( chnl );
  throw;
  }
 close_channel( chnl );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::shift_support_constants( int k ,
                                const std::vector< Index > & vars ,
                        const std::vector< std::vector< double > > & delta ,
                                                  ModParam issueMod )
{
 if( f_v2_form || vars.empty() )
  return;

 auto & pf = pfb_at( HardCmps , k , "shift_support_constants" )
              ->get_PolyhedralFunction();
 const auto & ref = IsPrimal ? f_x_bar : cut_ref();
 const double sign = ( IsPrimal || IsConvex ) ? 1.0 : -1.0;
 const auto & b = pf.get_b();
 std::vector< double > nb( b.begin() , b.end() );
 bool changed = false;
 for( std::size_t i = 0 ; i < nb.size() ; ++i ) {
  double d = 0.0;
  for( std::size_t h = 0 ; h < vars.size() ; ++h )
   if( vars[ h ] < ref.size() )
    d += delta[ i ][ h ] * ref[ vars[ h ] ];
  if( d != 0.0 ) {
   nb[ i ] += sign * d;
   changed = true;
   }
  }
 if( changed )
  pf.modify_constants( nb , Range( 0 , nb.size() ) , issueMod );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::remove_from_support( int k ,
                                         const std::vector< Index > & vars )
{
 auto * pfb = pfb_at( HardCmps , k , "remove_from_support" );
 if( HardLocal2Global.empty() )
  throw( std::logic_error( "MasterProblemBlock::remove_from_support: the "
                           "hard components have no supports" ) );
 auto & S = HardLocal2Global[ k ];

 // the positions of vars in S_k, increasing
 Subset loc;
 loc.reserve( vars.size() );
 for( auto j : vars ) {
  const auto it = std::find( S.begin() , S.end() , j );
  if( it == S.end() )
   throw( std::invalid_argument( "MasterProblemBlock::remove_from_support: "
                                 "a variable is not in the support" ) );
  loc.push_back( Index( it - S.begin() ) );
  }
 std::sort( loc.begin() , loc.end() );
 if( std::adjacent_find( loc.begin() , loc.end() ) != loc.end() )
  throw( std::invalid_argument( "MasterProblemBlock::remove_from_support: "
                                "a variable is given twice" ) );
 if( loc.empty() )
  return;

 std::vector< Index > gone;     // vars in the order of loc
 std::vector< Index > left;     // S_k without them
 gone.reserve( loc.size() );
 left.reserve( S.size() - loc.size() );
 for( Index i = 0 , h = 0 ; i < S.size() ; ++i )
  if( ( h < loc.size() ) && ( loc[ h ] == i ) ) {
   gone.push_back( S[ i ] );
   ++h;
   }
  else
   left.push_back( S[ i ] );

 // without the abstract representation there are no rows yet
 if( ! ( f_abs_rep & k_mpb_built_var ) ) {
  S = std::move( left );
  return;
  }

 cut_index_drop();  // the rows get shorter
 auto & pf = pfb->get_PolyhedralFunction();
 const auto & A = pf.get_A();
 const auto nloc = pf.get_num_active_var();

 const auto chnl = open_channel();
 const auto cpar = make_par( eModBlck , chnl );
 try {
  // the columns go with their part of the stored constants
  PolyhedralFunction::MultiVector delta( A.size() ,
                              PolyhedralFunction::RealVector( loc.size() ) );
  for( std::size_t i = 0 ; i < A.size() ; ++i )
   for( std::size_t h = 0 ; h < loc.size() ; ++h )
    delta[ i ][ h ] = - A[ i ][ loc[ h ] ];
  shift_support_constants( k , gone , delta , cpar );

  // in the dual the coupling rows stay, those of the other components
  // being there, and lose the terms of k; then the PolyhedralFunctionBlock
  // is told the coupling rows of what is left before its Variable go [see
  // PolyhedralFunctionBlock::set_coupling_rows()]
  if( ( ! IsPrimal ) && ( f_abs_rep & k_mpb_built_cnst ) ) {
   pfb->remove_coupling_terms( loc , cpar );
   pfb->set_coupling_rows( left );
   }

  if( loc.size() == nloc )
   pf.remove_variables( Range( 0 , nloc ) , cpar );
  else
   pf.remove_variables( std::move( loc ) , true , cpar );

  S = std::move( left );
  }
 catch( ... ) {
  close_channel( chnl );
  throw;
  }
 close_channel( chnl );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::add_to_support( int k ,
                                         const std::vector< Index > & vars ,
                        std::vector< std::vector< double > > coefficients )
{
 auto * pfb = pfb_at( HardCmps , k , "add_to_support" );
 if( HardLocal2Global.empty() )
  throw( std::logic_error( "MasterProblemBlock::add_to_support: the hard "
                           "components have no supports" ) );
 auto & S = HardLocal2Global[ k ];

 for( std::size_t h = 0 ; h < vars.size() ; ++h )
  if( ( vars[ h ] >= Index( NumVars ) ) ||
      ( std::find( S.begin() , S.end() , vars[ h ] ) != S.end() ) ||
      ( std::find( vars.begin() , vars.begin() + h , vars[ h ] ) !=
        vars.begin() + h ) )
   throw( std::invalid_argument( "MasterProblemBlock::add_to_support: a "
                                 "variable is not in the master, is "
                                 "already in the support or is given "
                                 "twice" ) );
 if( vars.empty() )
  return;

 // without the abstract representation there are no rows yet
 if( ! ( f_abs_rep & k_mpb_built_var ) ) {
  S.insert( S.end() , vars.begin() , vars.end() );
  return;
  }

 // the new columns, by local row, as they are stored
 auto & pf = pfb->get_PolyhedralFunction();
 const Index n = vars.size();
 PolyhedralFunction::MultiVector added( pf.get_nrows() ,
                                        PolyhedralFunction::RealVector( n ) );
 std::vector< bool > seen( pf.get_nrows() , false );
 for( int slot = 0 ; slot < int( slot_owner.size() ) ; ++slot ) {
  const int loc = local_of( k , slot );
  if( loc < 0 )  // not a slot of k
   continue;
  if( ( slot >= int( coefficients.size() ) ) ||
      ( coefficients[ slot ].size() != n ) )
   throw( std::invalid_argument( "MasterProblemBlock::add_to_support: "
                                 "missing or wrongly sized coefficients" ) );
  auto & row = added[ loc ];
  row = std::move( coefficients[ slot ] );
  if( ! IsPrimal )
   for( auto & a : row )
    a = - a;
  seen[ loc ] = true;
  }
 if( std::find( seen.begin() , seen.end() , false ) != seen.end() )
  throw( std::logic_error( "MasterProblemBlock::add_to_support: incomplete "
                           "slot-to-row map" ) );

 cut_index_drop();  // the rows get longer
 const auto chnl = open_channel();
 const auto cpar = make_par( eModBlck , chnl );
 try {
  // the columns come with their part of the stored constants
  shift_support_constants( k , vars , added , cpar );

  // the support grows before the Variable are given to PF(), so that in
  // the dual the (existing) coupling rows of the new ones are known [see
  // PolyhedralFunctionBlock::set_coupling_rows()]
  S.insert( S.end() , vars.begin() , vars.end() );
  if( ( ! IsPrimal ) && ( f_abs_rep & k_mpb_built_cnst ) )
   pfb->set_coupling_rows( S );

  PolyhedralFunction::VarVector variables;
  variables.reserve( n );
  for( auto j : vars )
   variables.push_back( IsPrimal ? Var_d_idx[ j ] : Var_z_idx[ j ] );
  pf.add_variables( std::move( variables ) , std::move( added ) , cpar );
  }
 catch( ... ) {
  close_channel( chnl );
  throw;
  }
 close_channel( chnl );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::remove_vars( const int * subset , int sz )
{
 cut_index_drop();  // the rows get shorter
 if( sz < 0 || sz > NumVars ||
     ( ! subset && sz != 0 && sz != NumVars ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::remove_vars: invalid subset size" ) );

 // All indices refer to the old space. A null subset means remove all.
 if( subset ) {
  for( int i = 0 ; i < sz ; ++i )
   if( subset[ i ] < 0 || subset[ i ] >= NumVars ||
       ( i > 0 && subset[ i - 1 ] >= subset[ i ] ) )
    throw( std::invalid_argument(
         "MasterProblemBlock::remove_vars: subset must be strictly "
         "increasing, unique and within the old coordinate space" ) );
  }

 if( NumVars == 0 || ( subset && sz == 0 ) )
  return;

 const int old_n = NumVars;
 std::vector< int > removed;
 removed.reserve( subset ? sz : old_n );
 if( subset )
  removed.assign( subset , subset + sz );
 else {
  removed.resize( old_n );
  std::iota( removed.begin() , removed.end() , 0 );
  }
 const int new_n = old_n - int( removed.size() );
 const bool vars_built = f_abs_rep & k_mpb_built_var;
 const bool cnst_built = f_abs_rep & k_mpb_built_cnst;
 const bool obj_built = f_abs_rep & k_mpb_built_obj;

 // The same old-coordinate subset is used by all the indexed groups. Keep
 // it explicit even for a complete removal: an empty SMS++ Subset means
 // "remove all", whereas an empty *coordinate* subset means "do nothing".
 auto names = [ &removed ]() {
  return( Subset( removed.begin() , removed.end() ) );
  };
 auto compact = [ &removed ]( auto & values ) {
  if( values.empty() )
   return;
  std::size_t dst = 0;
  std::size_t r = 0;
  for( std::size_t j = 0 ; j < values.size() ; ++j ) {
   if( r < removed.size() && j == std::size_t( removed[ r ] ) ) {
    ++r;
    continue;
    }
   if( dst != j )
    values[ dst ] = std::move( values[ j ] );
   ++dst;
   }
  values.resize( dst );
  };

 auto check_size = [ this ]( const std::vector< double > & values ,
                             bool optional , const char * name ) {
  if( int( values.size() ) != NumVars &&
      ( ! optional || ! values.empty() ) )
   throw( std::logic_error( std::string(
             "MasterProblemBlock::remove_vars: inconsistent " ) + name ) );
  };
 check_size( f_x_bar , false , "reference point" );
 check_size( f_linear_part , false , "linear part" );
 check_size( f_x_ref , true , "cut reference" );
 check_size( f_L , true , "lower bounds" );
 check_size( f_U , true , "upper bounds" );
 check_size( f_rho , true , "quadratic coefficients" );

 // a linear constraint on a coordinate that goes would lose a term, i.e.,
 // be a different constraint, which only its owner can write
 for( const auto & row : f_lc_A )
  for( const auto & term : row )
   if( std::binary_search( removed.begin() , removed.end() ,
                           int( term.first ) ) )
    throw( std::logic_error( "MasterProblemBlock::remove_vars: coordinate " +
                             std::to_string( term.first ) + " is in a "
                             "linear constraint" ) );

 // the rows binding the hosted Block are the caller's to remove first
 // [see set_hosted_Block()]
 if( ! HostCns.empty() )
  throw( std::logic_error( "MasterProblemBlock::remove_vars: the hosted "
                           "Block is bound to the coordinates" ) );

 if( ( cnst_built || obj_built ) && ! vars_built )
  throw( std::logic_error(
       "MasterProblemBlock::remove_vars: built constraints or objective "
       "without variables" ) );

 if( vars_built ) {
  if( IsPrimal ) {
   if( int( Var_d.size() ) != old_n ||
       int( Var_d_idx.size() ) != old_n ||
       ( cnst_built && ( int( Bounds_d.size() ) != old_n ||
                         int( Bounds_d_idx.size() ) != old_n ) ) )
    throw( std::logic_error(
         "MasterProblemBlock::remove_vars: inconsistent primal groups" ) );
   }
  else if( int( Var_z.size() ) != old_n ||
           int( Var_z_idx.size() ) != old_n ||
           int( Var_s_plus.size() ) != old_n ||
           int( Var_s_plus_idx.size() ) != old_n ||
           int( Var_s_minus.size() ) != old_n ||
           int( Var_s_minus_idx.size() ) != old_n ||
           ( cnst_built && int( CouplingCns.size() ) != old_n ) )
   throw( std::logic_error(
        "MasterProblemBlock::remove_vars: inconsistent dual groups" ) );
  }

 for( int k = 0 ; vars_built && k < int( HardCmps.size() ) ; ++k ) {
  const auto & pf = pfb_at( HardCmps , k ,
                           "MasterProblemBlock::remove_vars" )
                    ->get_PolyhedralFunction();
  if( pf.get_num_active_var() != hard_size( k ) )
   throw( std::logic_error(
        "MasterProblemBlock::remove_vars: inconsistent hard-component "
        "coordinate count" ) );
  const auto & A = pf.get_A();
  if( A.size() != pf.get_b().size() )
   throw( std::logic_error(
        "MasterProblemBlock::remove_vars: inconsistent hard-component "
        "cuts" ) );
  for( const auto & row : A )
   if( row.size() != hard_size( k ) )
    throw( std::logic_error(
         "MasterProblemBlock::remove_vars: inconsistent cut dimension" ) );
  }

 auto * obj = obj_built ? memo_cast< FRealObjective * >( get_objective() )
                        : nullptr;
 auto * dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                  : nullptr;
 if( obj_built && ! dqf )
  throw( std::logic_error(
       "MasterProblemBlock::remove_vars: expected DQuadFunction" ) );

 Subset objective_positions;
 if( dqf ) {
  const auto nterms = dqf->get_num_active_var();
  auto collect = [ & ]( const std::vector< int > & positions ,
                        const std::vector< ColVariable * > & variables ) {
   if( int( positions.size() ) != old_n ||
       int( variables.size() ) != old_n )
    throw( std::logic_error(
         "MasterProblemBlock::remove_vars: inconsistent objective map" ) );
   for( auto j : removed ) {
    const auto p = positions[ j ];
    if( p < 0 || DQuadFunction::Index( p ) >= nterms ||
        dqf->get_active_var( DQuadFunction::Index( p ) ) != variables[ j ] )
     throw( std::logic_error(
          "MasterProblemBlock::remove_vars: incorrect objective term" ) );
    objective_positions.push_back( DQuadFunction::Index( p ) );
    }
   };
  if( IsPrimal )
   collect( d_obj_idx , Var_d_idx );
  else {
   collect( z_obj_idx , Var_z_idx );
   collect( s_plus_obj_idx , Var_s_plus_idx );
   collect( s_minus_obj_idx , Var_s_minus_idx );
   }
  std::sort( objective_positions.begin() , objective_positions.end() );
  if( std::adjacent_find( objective_positions.begin() ,
                          objective_positions.end() ) !=
      objective_positions.end() )
   throw( std::logic_error(
        "MasterProblemBlock::remove_vars: duplicate objective term" ) );
  }

 auto * level_lf = IsPrimal && cnst_built
                  ? memo_cast< LinearFunction * >( LevelCns.get_function() )
                  : nullptr;
 Subset level_positions;
 if( level_lf ) {
  if( int( level_d_idx.size() ) != old_n )
   throw( std::logic_error(
        "MasterProblemBlock::remove_vars: inconsistent level row" ) );
  for( auto j : removed ) {
   const auto p = level_d_idx[ j ];
   if( p < 0 || LinearFunction::Index( p ) >=
       level_lf->get_num_active_var() ||
       level_lf->get_active_var( LinearFunction::Index( p ) ) !=
                                                            Var_d_idx[ j ] )
    throw( std::logic_error(
         "MasterProblemBlock::remove_vars: incorrect level term" ) );
   level_positions.push_back( LinearFunction::Index( p ) );
   }
  std::sort( level_positions.begin() , level_positions.end() );
  if( std::adjacent_find( level_positions.begin() ,
                          level_positions.end() ) != level_positions.end() )
   throw( std::logic_error(
        "MasterProblemBlock::remove_vars: duplicate level term" ) );
  }

 for( const auto & row : EasyBBFRows ) {
  if( ! IsPrimal || ! vars_built || ! row.cns ||
      int( row.A_row.size() ) != old_n )
   throw( std::logic_error(
        "MasterProblemBlock::remove_vars: inconsistent easy BBF row" ) );
  for( auto j : removed )
   if( row.cns->is_active( Var_d_idx[ j ] ) == Inf< Index >() )
    throw( std::logic_error(
         "MasterProblemBlock::remove_vars: missing easy BBF term" ) );
  }
 for( const auto & coeffs : EasyObjCoeffs )
  for( const auto & term : coeffs )
   if( term.first >= Index( old_n ) )
    throw( std::logic_error(
         "MasterProblemBlock::remove_vars: incorrect easy objective map" ) );

 // for each hard component, the local positions of the removed coordinates
 // in its support and the support that is left, renumbered; without
 // supports these are the removed coordinates themselves
 std::vector< Subset > rem_loc( HardCmps.size() );
 std::vector< std::vector< Index > > new_map;
 if( ! HardLocal2Global.empty() )
  new_map.resize( HardCmps.size() );
 for( int k = 0 ; k < int( HardCmps.size() ) ; ++k ) {
  if( HardLocal2Global.empty() ) {
   rem_loc[ k ].assign( removed.begin() , removed.end() );
   continue;
   }
  // S_k is in any order, removed is increasing
  const auto & map = HardLocal2Global[ k ];
  for( Index i = 0 ; i < map.size() ; ++i ) {
   const auto it = std::lower_bound( removed.begin() , removed.end() ,
                                     int( map[ i ] ) );
   if( ( it != removed.end() ) && ( Index( *it ) == map[ i ] ) )
    rem_loc[ k ].push_back( i );
   else
    new_map[ k ].push_back( map[ i ] - Index( it - removed.begin() ) );
   }
  }

 const auto chnl = open_channel();
 const auto cpar = make_par( eModBlck , chnl );
 try {
  // With the old reference still available, project the stored affine rows
  // onto the surviving coordinates. In iterate form their constants do not
  // depend on the reference and need no adjustment.
  if( vars_built && ! f_v2_form ) {
   const auto & ref = IsPrimal ? f_x_bar : cut_ref();
   const double sign = ( IsPrimal || IsConvex ) ? 1.0 : -1.0;
   for( int k = 0 ; k < int( HardCmps.size() ) ; ++k ) {
    auto & pf = pfb_at( HardCmps , k ,
                       "MasterProblemBlock::remove_vars" )
                ->get_PolyhedralFunction();
    const auto & A = pf.get_A();
    for( PolyhedralFunction::Index i = 0 ; i < A.size() ; ++i ) {
     double delta = 0.0;
     for( auto li : rem_loc[ k ] )
      delta += A[ i ][ li ] * ref[ hard_glob( k , li ) ];
     if( delta != 0.0 )
      pf.modify_constant( i , pf.get_b()[ i ] - sign * delta , cpar );
     }
    }
   }

  // A dual PFB uses CouplingCns externally; it expects the row group to
  // have its new size when the PF announces removed active variables.
  if( ! IsPrimal && cnst_built )
   remove_dynamic_constraints( CouplingCns , names() , true , cpar );

  if( vars_built )
   for( int k = 0 ; k < int( HardCmps.size() ) ; ++k ) {
    auto * pfb = pfb_at( HardCmps , k , "MasterProblemBlock::remove_vars" );
    auto & pf = pfb->get_PolyhedralFunction();
    const auto nloc = pf.get_num_active_var();
    // in the dual the coupling rows of what is left are told to the
    // PolyhedralFunctionBlock before its Variable go [see
    // PolyhedralFunctionBlock::set_coupling_rows()]
    if( ( ! HardLocal2Global.empty() ) && ( ! IsPrimal ) && cnst_built )
     pfb->set_coupling_rows( new_map[ k ] );
    if( rem_loc[ k ].empty() )
     continue;
    if( rem_loc[ k ].size() == nloc )
     pf.remove_variables( Range( 0 , nloc ) , cpar );
    else
     pf.remove_variables( Subset( rem_loc[ k ] ) , true , cpar );
    }

  if( ! HardLocal2Global.empty() )
   HardLocal2Global = std::move( new_map );

  // the local branching constraints speak of the coordinates being removed:
  // all of them go, and the one around the centre is written again below
  // for the coordinates that are left
  if( IsPrimal && cnst_built ) {
   if( ! LBranchCns.empty() )
    remove_dynamic_constraints( LBranchCns ,
                                Range( 0 , Index( LBranchCns.size() ) ) ,
                                cpar );
   if( ! RevLBranchCns.empty() )
    remove_dynamic_constraints( RevLBranchCns ,
                                Range( 0 , Index( RevLBranchCns.size() ) ) ,
                                cpar );
   f_lbranch_x_bar.clear();
   }

  if( IsPrimal && cnst_built ) {
   if( level_lf ) {
    if( level_positions.size() == level_lf->get_num_active_var() )
     LevelCns.remove_variables(
                         Range( 0 , level_lf->get_num_active_var() ) , cpar );
    else
     LevelCns.remove_variables( Subset( level_positions ) , true , cpar );
    }
   for( auto & row : EasyBBFRows ) {
    Subset positions;
    positions.reserve( removed.size() );
    for( auto j : removed )
     positions.push_back( row.cns->is_active( Var_d_idx[ j ] ) );
    std::sort( positions.begin() , positions.end() );
    if( positions.size() == row.cns->get_num_active_var() )
     row.cns->remove_variables(
                        Range( 0 , row.cns->get_num_active_var() ) , cpar );
    else
     row.cns->remove_variables( std::move( positions ) , true , cpar );
    compact( row.A_row );
    }
   remove_dynamic_constraints( Bounds_d , names() , true , cpar );
   compact( Bounds_d_idx );
   }

  if( dqf )
   dqf->remove_variables( Subset( objective_positions ) , true , cpar );

  // Every positional map below still contains old objective/level indices.
  // Subtract the number of deleted terms preceding each surviving one.
  auto reindex = []( int p , const Subset & removed_positions ) {
   return( p < 0 ? p :
     p - int( std::lower_bound( removed_positions.begin() ,
                               removed_positions.end() ,
                               Index( p ) ) - removed_positions.begin() ) );
   };
  if( dqf ) {
   compact( d_obj_idx );
   compact( z_obj_idx );
   compact( s_plus_obj_idx );
   compact( s_minus_obj_idx );
   for( auto & p : d_obj_idx ) p = reindex( p , objective_positions );
   for( auto & p : z_obj_idx ) p = reindex( p , objective_positions );
   for( auto & p : s_plus_obj_idx ) p = reindex( p , objective_positions );
   for( auto & p : s_minus_obj_idx ) p = reindex( p , objective_positions );
   r_obj_idx = reindex( r_obj_idx , objective_positions );
   omega_obj_idx = reindex( omega_obj_idx , objective_positions );
   for( auto & p : easy_obj_idx ) p = reindex( p , objective_positions );
   level_model_obj_idx = reindex( level_model_obj_idx , objective_positions );
   }
  if( level_lf ) {
   compact( level_d_idx );
   for( auto & p : level_d_idx ) p = reindex( p , level_positions );
   }

  if( vars_built ) {
   if( IsPrimal ) {
    remove_dynamic_variables( Var_d , names() , true , cpar );
    compact( Var_d_idx );
    }
   else {
    remove_dynamic_variables( Var_z , names() , true , cpar );
    remove_dynamic_variables( Var_s_plus , names() , true , cpar );
    remove_dynamic_variables( Var_s_minus , names() , true , cpar );
    compact( Var_z_idx );
    compact( Var_s_plus_idx );
    compact( Var_s_minus_idx );
    }
   }

  compact( f_x_bar );
  compact( f_x_ref );
  compact( f_linear_part );
  compact( f_L );
  compact( f_U );
  compact( f_rho );
  if( ! f_integer.empty() ) {
   compact( f_integer );
   f_has_integer = std::find( f_integer.begin() , f_integer.end() , true ) !=
                   f_integer.end();
   }
  NumVars = MaxSGLen = new_n;

  for( auto & map : EasyLocal2Global ) {
   map.erase( std::remove_if( map.begin() , map.end() ,
              [ &removed , old_n ]( Index j ) {
               return( j < Index( old_n ) &&
                       std::binary_search( removed.begin() , removed.end() ,
                                           int( j ) ) );
               } ) , map.end() );
   for( auto & j : map )
    if( j < Index( old_n ) )
     j -= Index( std::lower_bound( removed.begin() , removed.end() ,
                                  int( j ) ) - removed.begin() );
   }
  for( auto & coeffs : EasyObjCoeffs ) {
   coeffs.erase( std::remove_if( coeffs.begin() , coeffs.end() ,
                 [ &removed ]( const auto & term ) {
                  return( std::binary_search( removed.begin() , removed.end() ,
                                              int( term.first ) ) );
                  } ) , coeffs.end() );
   for( auto & term : coeffs )
    term.first -= Index( std::lower_bound( removed.begin() , removed.end() ,
                                          int( term.first ) ) -
                         removed.begin() );
   }

  // the linear constraints have none of the removed coordinates (see
  // above), so their rows and sides stay: only the names of the others move
  for( auto & row : f_lc_A )
   for( auto & term : row )
    term.first -= Index( std::lower_bound( removed.begin() , removed.end() ,
                                          int( term.first ) ) -
                         removed.begin() );

  // Refresh only the easy rows/objective coefficients that depend on the
  // projected reference; all other surviving objective terms retain theirs.
  refresh_easy_BBF_sides( cpar );
  if( dqf && ( ! easy_obj_idx.empty() ) )
   for( std::size_t h = 0 ; h < EasyObjCoeffs.size() ; ++h )
    dqf->modify_term( DQuadFunction::Index( easy_obj_idx[ h ] ) ,
                      easy_obj_coeff( h ) , 0.0 , cpar );

  refresh_local_branching( cpar );
  }
 catch( ... ) {
  close_channel( chnl );
  throw;
  }
 close_channel( chnl );
 }

/*--------------------------------------------------------------------------*/

double MasterProblemBlock::get_objective_shift( void ) const
{
 if( ( ! IsPrimal ) ||
     ( ( StblType == kLevel ) && ( ! has_initial_level_objective() ) ) )
  return( std::numeric_limits< double >::quiet_NaN() );

 double shift = 0;
 if( f_v2_form ) {
  // || x - x_bar ||^2 / ( 2 t ) is written without its constant
  if( ( StblType != kTrustRegion ) && ( StblType != kNone ) ) {
   for( auto xj : f_x_bar )
    shift -= xj * xj;
   shift /= 2 * t_stab;
   }
  return( shift );
  }

 // the linear part and the quadratic 0-th component are written without
 // their value at x_bar, and the v_k are measured from F_k( x_bar )
 for( std::size_t j = 0 ; j < f_x_bar.size() ; ++j ) {
  shift -= f_linear_part[ j ] * f_x_bar[ j ];
  if( ! f_rho.empty() )
   shift -= f_rho[ j ] / 2 * f_x_bar[ j ] * f_x_bar[ j ];
  }
 for( auto Fk : f_F_at_x_bar )
  shift -= Fk;

 return( shift );

 }  // end( MasterProblemBlock::get_objective_shift )

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::has_initial_level_objective( void ) const
{
 if( StblType != kLevel )
  return( false );

 return( IsPrimal ? level_model_obj_idx >= 0 : f_dual_level_probe_active );
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::remove_initial_level_objective( void )
{
 if( ! has_initial_level_objective() )
  return;

 auto * obj = memo_cast< FRealObjective * >( get_objective() );
 auto * dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                  : nullptr;

 if( ! IsPrimal ) {
  // The dual probe was a proximal master: lambda + r - omega = 1, omega fixed,
  // and z quadratic -t/2 ||z||^2. Switch it to true level: lambda + r - omega
  // = 0, omega active when the level is finite, and z quadratic -1/2 ||z||^2.
  f_dual_level_probe_active = false;

  if( f_abs_rep & k_mpb_built_cnst ) {
   NormalizationCns.set_lhs( 0.0 , eNoBlck );
   NormalizationCns.set_rhs( 0.0 , eNoBlck );
   }

  if( f_abs_rep & k_mpb_built_var ) {
   const bool finite = std::isfinite( f_lev );
   if( finite ) {
    if( Var_omega.is_fixed() )
     Var_omega.is_fixed( false , eNoBlck );
    }
   else {
    Var_omega.set_value( 0 );
    if( ! Var_omega.is_fixed() )
     Var_omega.is_fixed( true , eNoBlck );
    }
   }

  if( dqf ) {
   if( int( z_obj_idx.size() ) != NumVars )
    throw( std::logic_error(
         "MasterProblemBlock::remove_initial_level_objective: inconsistent "
         "coordinate-to-objective map" ) );
   const double sgn = IsConvex ? -1.0 : 1.0;
   for( int j = 0 ; j < NumVars ; ++j ) {
    const double lin_coeff = dqf->get_linear_coefficient(
                                      DQuadFunction::Index( z_obj_idx[ j ] ) );
    dqf->modify_term( DQuadFunction::Index( z_obj_idx[ j ] ) ,
                      lin_coeff , - sgn * ( is_lambda_fixed() ?
                                            t_stab / 2.0 : 0.5 ) ,
                      eNoBlck );
    }

   if( omega_obj_idx >= 0 ) {
    const double coeff = std::isfinite( f_lev )
                         ? - sgn * ( f_lev + f_C ) : 0.0;
    dqf->modify_term( DQuadFunction::Index( omega_obj_idx ) ,
                      coeff , 0.0 , eNoBlck );
    }
   }

  return;
  }

 if( ! dqf )
  return;

 if( int( d_obj_idx.size() ) != NumVars )
  throw( std::logic_error(
       "MasterProblemBlock::remove_initial_level_objective: inconsistent "
       "coordinate-to-objective map" ) );

 if( level_model_obj_num > 0 ) {
  std::vector< double > linear( level_model_obj_num , 0.0 );
  std::vector< double > quadratic( level_model_obj_num , 0.0 );
  dqf->modify_terms( quadratic.cbegin() , linear.cbegin() ,
                     Range( DQuadFunction::Index( level_model_obj_idx ) ,
                            DQuadFunction::Index( level_model_obj_idx +
                                                  level_model_obj_num ) ) );
  }

 // without the model terms this is the true level [see
 // has_initial_level_objective()]
 level_model_obj_idx = -1;
 level_model_obj_num = 0;
 refresh_primal_objective();
}

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::restore_initial_level_objective( void )
{
 if( StblType != kLevel || has_initial_level_objective() )
  return;

 if( ! IsPrimal ) {
  // Reverse the transition to the projection master. With no level row,
  // zero normalization would otherwise admit lambda = omega = 0, from
  // which no normalized aggregate (especially an easy one) can be read.
  f_dual_level_probe_active = true;
  if( f_abs_rep & k_mpb_built_cnst ) {
   NormalizationCns.set_lhs( 1.0 , eNoBlck );
   NormalizationCns.set_rhs( 1.0 , eNoBlck );
   }
  set_f_lev( f_lev );  // fix omega and remove its objective coefficient
  set_t( t_stab );    // restore the proximal quadratic in the current frame
  return;
  }

 auto * obj = memo_cast< FRealObjective * >( get_objective() );
 auto * dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                  : nullptr;
 if( ! dqf )
  return;  // generate_primal_objective() will create the initial probe

 // Removing the probe zeros, rather than deletes, its model terms. Locate
 // them by variable: coordinate additions/removals may have moved them.
 level_model_obj_idx = int( dqf->get_num_active_var() );
 level_model_obj_num = 0;
 for( auto * block : HardCmps ) {
  auto * pfb = memo_cast< PolyhedralFunctionBlock * >( block );
  if( ! pfb )
   continue;
  const auto idx = dqf->is_active( pfb->get_v() );
  if( idx >= dqf->get_num_active_var() )
   throw( std::logic_error(
       "MasterProblemBlock::restore_initial_level_objective: missing "
       "model objective term" ) );
  if( level_model_obj_num == 0 )
   level_model_obj_idx = int( idx );
  ++level_model_obj_num;
  dqf->modify_term( idx , 1.0 , 0.0 , eNoBlck );
  }
 refresh_primal_objective();
}

/*--------------------------------------------------------------------------*/

std::pair< double , double > MasterProblemBlock::primal_objective_term(
                                                             Index j ) const
{
 const bool level_probe = has_initial_level_objective();
 const bool pure_level = ( StblType == kLevel ) && ( ! level_probe );
 const bool prox = level_probe || ( StblType == kProximal ) ||
                   ( StblType == kDoublyStabilized );

 // with the pure level the linear part is in the level row, and the term is
 // 1/2 || x - x_bar ||^2
 double lin = pure_level ? 0.0 : f_linear_part[ j ];
 double quad = pure_level ? 0.5 : prox ? 1.0 / ( 2.0 * t_stab ) : 0.0;

 if( f_v2_form ) {
  if( pure_level )
   lin -= f_x_bar[ j ];
  else
   if( prox )
    lin -= f_x_bar[ j ] / t_stab;
  }

 /* The quadratic 0-th component is absorbed into the stabilization
  * [see set_zeroth_quadratic()]: the quadratic coefficient of coordinate j
  * becomes 1 / ( 2 t'_j ) with t'_j = t / ( 1 + rho_j t ), or rho_j / 2
  * under the trust region and with no stabilization, and in the translated
  * form the linear one is shifted by rho_j * x_bar_j, the term
  * ( rho_j / 2 ) x_bar_j^2 being a constant that only the value sees. */
 if( ! f_rho.empty() ) {
  quad += f_rho[ j ] / 2.0;
  if( ! f_v2_form )
   lin += f_rho[ j ] * f_x_bar[ j ];
  }

 if( is_binary( j ) ) {  // x_j^2 = x_j [see is_binary()]
  lin += quad;
  quad = 0;
  }

 return( std::make_pair( lin , quad ) );

 }  // end( MasterProblemBlock::primal_objective_term )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_primal_objective( ModParam issueMod )
{
 // before the Objective is there, generate_primal_objective() reads all of
 // this when it writes it; while coordinates are being added or removed,
 // add_vars() and remove_vars() write the terms
 if( ( ! IsPrimal ) || ( ! ( f_abs_rep & k_mpb_built_obj ) ) ||
     ( int( d_obj_idx.size() ) != NumVars ) || ( NumVars == 0 ) )
  return;

 auto * obj = memo_cast< FRealObjective * >( get_objective() );
 auto * dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                  : nullptr;
 if( ! dqf )
  throw( std::logic_error(
       "MasterProblemBlock::refresh_primal_objective: expected "
       "DQuadFunction" ) );

 std::vector< double > linear( NumVars );
 std::vector< double > quadratic( NumVars );
 bool changed = false;

 for( int j = 0 ; j < NumVars ; ++j ) {
  const auto [ lin , quad ] = primal_objective_term( Index( j ) );
  linear[ j ] = lin;
  quadratic[ j ] = quad;
  const auto i = DQuadFunction::Index( d_obj_idx[ j ] );
  changed = changed || ( lin != dqf->get_linear_coefficient( i ) ) ||
            ( quad != dqf->get_quadratic_coefficient( i ) );
  }

 if( ! changed )
  return;

 Subset terms;
 terms.reserve( NumVars );
 for( const auto idx : d_obj_idx )
  terms.push_back( DQuadFunction::Index( idx ) );
 dqf->modify_terms( quadratic.cbegin() , linear.cbegin() ,
                    std::move( terms ) , true , issueMod );

 }  // end( MasterProblemBlock::refresh_primal_objective )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_primal_level_linear_part( void )
{
 refresh_primal_level_linear_part( Range( 0 , Index( NumVars ) ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_primal_level_linear_part( Range range )
{
 if( ! IsPrimal )
  return;
 if( range.second <= range.first )
  return;

 auto * lf = memo_cast< LinearFunction * >( LevelCns.get_function() );
 if( ! lf )
  return;
 if( level_d_idx.size() != std::size_t( NumVars ) )
  throw( std::logic_error(
       "MasterProblemBlock::refresh_primal_level_linear_part: inconsistent "
       "coordinate index" ) );

 LinearFunction::Vec_FunctionValue coeff;
 Subset terms;
 coeff.reserve( range.second - range.first );
 terms.reserve( range.second - range.first );
 for( Index j = range.first ; j < range.second ; ++j ) {
  coeff.push_back( f_linear_part[ j ] );
  terms.push_back( Index( level_d_idx[ j ] ) );
  }

 lf->modify_coefficients( std::move( coeff ) , std::move( terms ) , true ,
                          eModBlck );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_primal_level_linear_part(
                                               const Subset & subset )
{
 if( ! IsPrimal )
  return;
 if( subset.empty() )
  return;

 auto * lf = memo_cast< LinearFunction * >( LevelCns.get_function() );
 if( ! lf )
  return;
 if( level_d_idx.size() != std::size_t( NumVars ) )
  throw( std::logic_error(
       "MasterProblemBlock::refresh_primal_level_linear_part: inconsistent "
       "coordinate index" ) );

 LinearFunction::Vec_FunctionValue coeff;
 Subset terms;
 coeff.reserve( subset.size() );
 terms.reserve( subset.size() );
 for( auto j : subset ) {
  coeff.push_back( f_linear_part[ j ] );
  terms.push_back( Index( level_d_idx[ j ] ) );
  }
 lf->modify_coefficients( std::move( coeff ) , std::move( terms ) , true ,
                          eModBlck );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- STABILIZATION PARAMETER ------------------------*/
/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_zeroth_quadratic( const std::vector< double > &
                                              rho )
{
 if( ( ! rho.empty() ) && ( int( rho.size() ) != NumVars ) )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_zeroth_quadratic: rho must have NumVars "
       "entries" ) );

 bool any = false;
 for( auto rj : rho ) {
  if( rj < 0.0 )
   throw( std::invalid_argument(
     "MasterProblemBlock::set_zeroth_quadratic: rho must be nonnegative" ) );
  any = any || ( rj > 0.0 );
  }

 if( rho == f_rho )
  return;

 if( any ) {
  if( ! IsPrimal )
   throw( std::logic_error(
    "MasterProblemBlock::set_zeroth_quadratic: only the primal MP carries "
    "the quadratic 0-th component, the dual one would need it dualized" ) );

  if( ( StblType == kLevel ) || ( StblType == kDoublyStabilized ) )
   throw( std::logic_error(
        "MasterProblemBlock::set_zeroth_quadratic: the level row is linear in "
        "the model, hence it cannot carry the quadratic 0-th component" ) );

  if( ( StblType != kProximal ) && ( StblType != kTrustRegion ) &&
      ( StblType != kNone ) )
   throw( std::logic_error(
        "MasterProblemBlock::set_zeroth_quadratic: only the proximal, the "
        "trust-region and the cutting-plane stabilization carry the "
        "quadratic 0-th component" ) );
  }

 f_rho = rho;

 // the term is absorbed into the stabilization: both the quadratic
 // coefficient, which becomes 1 / ( 2 t' ), and the linear one, which is
 // shifted by rho * x_bar, change [see primal_objective_term()]
 refresh_primal_objective();

 }  // end( MasterProblemBlock::set_zeroth_quadratic )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_integer( std::vector< bool > integer )
{
 const bool any = std::any_of( integer.begin() , integer.end() ,
                               []( bool b ) { return( b ); } );

 if( any ) {
  if( int( integer.size() ) != NumVars )
   throw( std::logic_error( "MasterProblemBlock::set_integer: integer must "
                            "have NumVars entries" ) );

  if( ( ! IsPrimal ) || ( ! f_v2_form ) )
   throw( std::logic_error( "MasterProblemBlock::set_integer: only the "
                            "primal MP in raw form has the x as Variable" ) );
  }
 else
  integer.clear();

 if( integer == f_integer )
  return;

 // the Variable already there change type, with a Modification if anyone
 // reads it, so that the master Solver sees the change
 if( f_abs_rep & k_mpb_built_var ) {
  const auto mod = eNoBlck;
  for( int j = 0 ; j < int( Var_d.size() ) ; ++j ) {
   const bool yn = ( j < int( integer.size() ) ) && integer[ j ];
   if( Var_d_idx[ j ]->is_integer() != yn )
    Var_d_idx[ j ]->is_integer( yn , mod );
   }
  }

 f_integer = std::move( integer );
 f_has_integer = any;

 // which coordinates are binary may have changed, comprised that none is
 refresh_primal_objective( eNoBlck );
 refresh_local_branching( eNoBlck );

 }  // end( MasterProblemBlock::set_integer )

/*--------------------------------------------------------------------------*/

bool MasterProblemBlock::is_binary( Index j ) const
{
 return( ( j < f_integer.size() ) && f_integer[ j ] &&
         ( j < f_L.size() ) && ( f_L[ j ] == 0 ) &&
         ( j < f_U.size() ) && ( f_U[ j ] == 1 ) );
 }

/*--------------------------------------------------------------------------*/

MasterProblemBlock::Index MasterProblemBlock::get_num_binary( void ) const
{
 Index n = 0;
 for( Index j = 0 ; j < Index( NumVars ) ; ++j )
  if( is_binary( j ) )
   ++n;
 return( n );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::local_branching_row( FRowConstraint & row ,
                                              bool reverse )
{
 // Delta( x , x_bar ) = sum_{x_bar_j = 1} ( 1 - x_j ) + sum_{x_bar_j = 0} x_j
 LinearFunction::v_coeff_pair terms;
 double ones = 0;
 for( Index j = 0 ; j < Index( NumVars ) ; ++j ) {
  if( ! is_binary( j ) )
   continue;
  if( ( j < f_x_bar.size() ) && ( f_x_bar[ j ] >= 0.5 ) ) {
   terms.emplace_back( Var_d_idx[ j ] , -1.0 );
   ++ones;
   }
  else
   terms.emplace_back( Var_d_idx[ j ] , 1.0 );
  }

 row.set_function( new LinearFunction( std::move( terms ) , ones ) ,
                   eNoMod );
 if( reverse ) {
  row.set_lhs( f_kappa + 1 , eNoMod );
  row.set_rhs( Inf< double >() , eNoMod );
  }
 else {
  row.set_lhs( - Inf< double >() , eNoMod );
  row.set_rhs( f_kappa , eNoMod );
  }
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_local_branching( ModParam issueMod ,
                                                  bool building )
{
 // which coordinates are binary, and so have a linear proximal term, may
 // have changed [see is_binary()]
 if( f_has_integer )
  refresh_primal_objective( issueMod );

 if( ( ! IsPrimal ) ||
     ( ( ! building ) && ( ! ( f_abs_rep & k_mpb_built_cnst ) ) ) )
  return;

 // the binary part of the centre the constraint is written for
 std::vector< double > xb( NumVars , -1 );
 bool any = false;
 for( Index j = 0 ; j < Index( NumVars ) ; ++j )
  if( is_binary( j ) ) {
   xb[ j ] = ( ( j < f_x_bar.size() ) && ( f_x_bar[ j ] >= 0.5 ) ) ? 1 : 0;
   any = true;
   }

 const bool want = std::isfinite( f_kappa ) && any;

 // the coefficients change with the centre: the old constraint goes
 if( ( ! LBranchCns.empty() ) &&
     ( ( ! want ) || ( xb != f_lbranch_x_bar ) ) ) {
  remove_dynamic_constraints( LBranchCns , Range( 0 , 1 ) , issueMod );
  f_lbranch_x_bar.clear();
  }

 if( ! want )
  return;

 if( LBranchCns.empty() ) {
  std::list< FRowConstraint > row( 1 );
  local_branching_row( row.front() , false );
  add_dynamic_constraints( LBranchCns , row , issueMod );
  f_lbranch_x_bar = std::move( xb );
  }
 else
  LBranchCns.front().set_rhs( f_kappa , issueMod );

 }  // end( MasterProblemBlock::refresh_local_branching )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_local_branching( double kappa )
{
 if( std::isfinite( kappa ) && ( ( ! IsPrimal ) || ( ! f_v2_form ) ) )
  throw( std::logic_error( "MasterProblemBlock::set_local_branching: only "
                           "the primal MP in raw form has the x as "
                           "Variable" ) );

 if( kappa == f_kappa )
  return;

 const bool was = std::isfinite( f_kappa );
 f_kappa = kappa;
 const auto mod = eNoBlck;

 // the trust region leaves the binary coordinates to the local branching
 // only while there is one [see primal_box()]
 if( ( was != std::isfinite( kappa ) ) && ( StblType == kTrustRegion ) &&
     ( int( Bounds_d.size() ) == NumVars ) )
  for( Index j = 0 ; j < Index( NumVars ) ; ++j )
   if( is_binary( j ) )
    refresh_box_coordinate( j , nullptr , mod );

 refresh_local_branching( mod );

 }  // end( MasterProblemBlock::set_local_branching )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::add_reverse_local_branching( void )
{
 if( ( ! IsPrimal ) || ( ! ( f_abs_rep & k_mpb_built_cnst ) ) ||
     ( ! std::isfinite( f_kappa ) ) || ( get_num_binary() == 0 ) )
  return;

 std::list< FRowConstraint > row( 1 );
 local_branching_row( row.front() , true );
 add_dynamic_constraints( RevLBranchCns , row ,
                          eNoBlck );

 }  // end( MasterProblemBlock::add_reverse_local_branching )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::clear_reverse_local_branching( void )
{
 if( RevLBranchCns.empty() )
  return;

 remove_dynamic_constraints( RevLBranchCns ,
                             Range( 0 , Index( RevLBranchCns.size() ) ) ,
                             eNoBlck );

 }  // end( MasterProblemBlock::clear_reverse_local_branching )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_linear_constraints( std::vector< LinearRow > A ,
                                                 std::vector< double > l ,
                                                 std::vector< double > u )
{
 static const std::string _prfx =
                         "MasterProblemBlock::set_linear_constraints: ";

 if( ( l.size() != A.size() ) || ( u.size() != A.size() ) )
  throw( std::invalid_argument( _prfx + "A, l and u must have the same "
                                "number of rows" ) );

 for( auto & row : A ) {
  std::sort( row.begin() , row.end() );
  for( Index h = 0 ; h < row.size() ; ++h ) {
   if( row[ h ].first >= Index( NumVars ) )
    throw( std::invalid_argument( _prfx + "coordinate " +
                                  std::to_string( row[ h ].first ) +
                                  " out of range" ) );
   if( h && ( row[ h ].first == row[ h - 1 ].first ) )
    throw( std::invalid_argument( _prfx + "coordinate " +
                                  std::to_string( row[ h ].first ) +
                                  " twice in the same row" ) );
   }
  }

 const ModParam issueMod = eNoBlck;

 // the multipliers of the old rows go first, while f_lc_A still says where
 // they are
 if( ! IsPrimal )
  remove_dual_linear_constraints( issueMod );

 f_lc_A = std::move( A );
 f_lc_l = std::move( l );
 f_lc_u = std::move( u );

 if( IsPrimal ) {
  if( f_abs_rep & k_mpb_built_cnst )
   build_linear_constraints( issueMod );
  }
 else
  add_dual_linear_constraints( issueMod );

 }  // end( MasterProblemBlock::set_linear_constraints )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::linear_constraint_sides( Index i , double & lhs ,
                                                  double & rhs ) const
{
 lhs = f_lc_l[ i ];
 rhs = f_lc_u[ i ];

 // in raw form the Variable is x, in displacement form it is x - x_bar
 // ( x - x_ref under the lazy reference of the dual [see dual_anchor()] )
 if( f_v2_form )
  return;

 const auto & xa = dual_anchor();
 double ax = 0;
 for( const auto & [ j , a ] : f_lc_A[ i ] )
  if( j < xa.size() )
   ax += a * xa[ j ];

 if( lhs > - Inf< double >() )
  lhs -= ax;
 if( rhs < Inf< double >() )
  rhs -= ax;

 }  // end( MasterProblemBlock::linear_constraint_sides )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::build_linear_constraints( ModParam issueMod )
{
 if( ! LinCns.empty() )
  remove_dynamic_constraints( LinCns , Range( 0 , Index( LinCns.size() ) ) ,
                              issueMod );

 if( f_lc_A.empty() )
  return;

 std::list< FRowConstraint > rows( f_lc_A.size() );
 Index i = 0;
 for( auto & row : rows ) {
  LinearFunction::v_coeff_pair terms;
  terms.reserve( f_lc_A[ i ].size() );
  for( const auto & [ j , a ] : f_lc_A[ i ] )
   terms.emplace_back( Var_d_idx[ j ] , a );
  row.set_function( new LinearFunction( std::move( terms ) ) , eNoMod );

  double lhs , rhs;
  linear_constraint_sides( i++ , lhs , rhs );
  row.set_lhs( lhs , eNoMod );
  row.set_rhs( rhs , eNoMod );
  }

 add_dynamic_constraints( LinCns , rows , issueMod );

 }  // end( MasterProblemBlock::build_linear_constraints )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_linear_constraint_sides( ModParam issueMod )
{
 if( f_v2_form )
  return;

 if( ! IsPrimal ) {
  if( Var_mu_plus.size() != f_lc_A.size() )
   return;
  auto * obj = memo_cast< FRealObjective * >( get_objective() );
  auto * dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                   : nullptr;
  if( ! dqf )
   return;

  const double sgn = IsConvex ? -1.0 : 1.0;
  auto plus = Var_mu_plus.begin();
  auto minus = Var_mu_minus.begin();
  for( Index i = 0 ; i < f_lc_A.size() ; ++i , ++plus , ++minus ) {
   double lhs , rhs;
   linear_constraint_sides( i , lhs , rhs );
   if( std::isfinite( lhs ) )
    dqf->modify_term( dqf->is_active( & *plus ) , sgn * lhs , 0.0 ,
                      issueMod );
   if( std::isfinite( rhs ) )
    dqf->modify_term( dqf->is_active( & *minus ) , - sgn * rhs , 0.0 ,
                      issueMod );
   }
  return;
  }

 if( LinCns.size() != f_lc_A.size() )
  return;

 Index i = 0;
 for( auto & row : LinCns ) {
  double lhs , rhs;
  linear_constraint_sides( i++ , lhs , rhs );
  if( lhs == rhs ) {
   if( ( row.get_lhs() != lhs ) || ( row.get_rhs() != rhs ) )
    row.set_both( lhs , issueMod );
   continue;
   }

  // the side moving towards the other one goes second, so that the row is
  // never seen with lhs > rhs
  if( lhs > row.get_rhs() ) {
   row.set_rhs( rhs , issueMod );
   row.set_lhs( lhs , issueMod );
   continue;
   }
  if( row.get_lhs() != lhs )
   row.set_lhs( lhs , issueMod );
  if( row.get_rhs() != rhs )
   row.set_rhs( rhs , issueMod );
  }

 }  // end( MasterProblemBlock::refresh_linear_constraint_sides )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_hosted_Block( Block * block ,
                                           std::vector< ColVariable * > x )
{
 static const std::string _prfx = "MasterProblemBlock::set_hosted_Block: ";

 if( block && ( ! IsPrimal ) )
  throw( std::logic_error( _prfx + "only the primal MP can host a Block" ) );
 if( block && ( ! x.empty() ) && ( int( x.size() ) != NumVars ) )
  throw( std::invalid_argument( _prfx + "x must have NumVars entries, or "
                                "none" ) );
 if( std::find( x.begin() , x.end() , nullptr ) != x.end() )
  throw( std::invalid_argument( _prfx + "a coordinate has no ColVariable" ) );
 if( ( ! block ) && ( ! x.empty() ) )
  throw( std::invalid_argument( _prfx + "coordinates without a Block" ) );

 const ModParam issueMod = eNoBlck;

 // the old rows go first, while the Variable they have are still there
 f_host_x.clear();
 build_host_constraints( issueMod );

 if( block != f_host ) {
  unhost_Block();

  if( block ) {
   // as for an easy component [see configure()], block is registered in
   // the tree of the MP and keeps being owned by whoever owns it, and the
   // father it has is recorded, to which add_Modification() passes its
   // Modification
   // the father changes under the lock [see configure()]
   BlockLock lck( block , this );
   auto * father = block->get_f_Block();
   const bool father_was_listening = father && father->anyone_there();
   if( father_was_listening )
    block->anyone_there( false );
   add_nested_Block( block );
   if( father_was_listening )
    block->anyone_there( true );

   f_host = block;
   f_host_father = father;
   f_host_obj.insert( block );
   for( auto * sb : block->get_nested_Blocks() )
    if( f_ignored_blocks.insert( sb ).second )
     f_host_ignored.push_back( sb );
   }

  send_exclusions();

  // what the MP is made of has changed under its Solver
  if( anyone_there() )
   Block::add_Modification( std::make_shared< NBModification >( this ) );
  }

 f_host_x = std::move( x );
 if( f_abs_rep & k_mpb_built_cnst )
  build_host_constraints( issueMod );

 }  // end( MasterProblemBlock::set_hosted_Block )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::build_host_constraints( ModParam issueMod )
{
 if( ! HostCns.empty() )
  remove_dynamic_constraints( HostCns , Range( 0 , Index( HostCns.size() ) ) ,
                              issueMod );

 if( ( ! f_host ) || f_host_x.empty() ||
     ( int( Var_d_idx.size() ) != NumVars ) )
  return;

 std::list< FRowConstraint > rows( f_host_x.size() );
 Index j = 0;
 for( auto & row : rows ) {
  LinearFunction::v_coeff_pair terms;
  terms.reserve( 2 );
  terms.emplace_back( f_host_x[ j ] , 1.0 );
  terms.emplace_back( Var_d_idx[ j ] , -1.0 );
  row.set_function( new LinearFunction( std::move( terms ) ) , eNoMod );
  row.set_both( ( f_v2_form || ( j >= f_x_bar.size() ) ) ? 0.0
                                                          : f_x_bar[ j ] ,
                eNoMod );
  ++j;
  }

 add_dynamic_constraints( HostCns , rows , issueMod );

 }  // end( MasterProblemBlock::build_host_constraints )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_host_sides( ModParam issueMod )
{
 if( f_v2_form || ( HostCns.size() != f_x_bar.size() ) )
  return;

 Index j = 0;
 for( auto & row : HostCns ) {
  if( row.get_rhs() != f_x_bar[ j ] )
   row.set_both( f_x_bar[ j ] , issueMod );
  ++j;
  }

 }  // end( MasterProblemBlock::refresh_host_sides )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::unhost_Block( void )
{
 if( ! f_host )
  return;

 // the father changes under the lock [see configure()]
 BlockLock lck( f_host , this );
 auto it = std::find( v_Block.begin() , v_Block.end() , f_host );
 if( it != v_Block.end() )
  v_Block.erase( it );

 if( f_host->get_f_Block() != this ) {
  // the MP of another Solver has hosted it after this one, and passes its
  // Modification to the father it found, i.e., to this one or to one
  // hosting it in between: the one that passes them to this one has to
  // pass them to the father of this one instead
  for( auto * b = f_host->get_f_Block() ; b ; ) {
   auto * mpb = memo_cast< MasterProblemBlock * >( b );
   if( ( ! mpb ) || ( mpb->f_host != f_host ) )
    break;
   if( mpb->f_host_father == this ) {
    mpb->f_host_father = f_host_father;
    break;
    }
   b = mpb->f_host_father;
   }
  }
 else {
  // the listener inherited from the MP goes, the one of the father comes
  // back; a Solver registered on the Block keeps it listening anyway
  if( anyone_there() )
   f_host->anyone_there( false );
  f_host->set_f_Block( f_host_father );
  if( f_host_father && f_host_father->anyone_there() )
   f_host->anyone_there( true );
  }

 for( auto * sb : f_host_ignored )
  f_ignored_blocks.erase( sb );
 f_host_ignored.clear();
 f_host_obj.clear();
 f_host_x.clear();
 f_host = nullptr;
 f_host_father = nullptr;

 }  // end( MasterProblemBlock::unhost_Block )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::send_exclusions( void )
{
 for( auto * solver : get_registered_solvers() ) {
  solver->set_excluded_blocks( f_ignored_blocks.empty() ? nullptr
                                                        : & f_ignored_blocks );
  solver->set_excluded_objectives( f_host_obj.empty() ? nullptr
                                                      : & f_host_obj );
  }

 }  // end( MasterProblemBlock::send_exclusions )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::add_dual_linear_constraints( ModParam issueMod )
{
 if( IsPrimal || f_lc_A.empty() || ( ! Var_mu_plus.empty() ) ||
     ( ( f_abs_rep & k_mpb_built_mask ) != k_mpb_built_mask ) )
  return;

 auto * obj = memo_cast< FRealObjective * >( get_objective() );
 auto * dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                  : nullptr;
 if( ( ! dqf ) || ( int( CouplingCns.size() ) != NumVars ) )
  throw( std::logic_error( "MasterProblemBlock::add_dual_linear_constraints:"
                           " inconsistent dual MP" ) );

 // the multiplier of an infinite side is fixed to 0
 const Index m = f_lc_A.size();
 std::vector< double > lhs( m ) , rhs( m );
 std::list< ColVariable > plus( m ) , minus( m );
 auto pit = plus.begin();
 auto mit = minus.begin();
 for( Index i = 0 ; i < m ; ++i , ++pit , ++mit ) {
  linear_constraint_sides( i , lhs[ i ] , rhs[ i ] );
  for( auto [ mu , finite ] : { std::pair( & *pit ,
                                           std::isfinite( lhs[ i ] ) ) ,
                                std::pair( & *mit ,
                                           std::isfinite( rhs[ i ] ) ) } ) {
   mu->is_positive( true , eNoMod );
   mu->set_value( 0.0 );
   mu->is_fixed( ! finite , eNoMod );
   }
  }
 add_dynamic_variables( Var_mu_plus , plus , issueMod );
 add_dynamic_variables( Var_mu_minus , minus , issueMod );

 // row i is the box with A_i in place of e_j: mu^+_i and mu^-_i enter the
 // coupling rows as s^+_j and s^-_j do, times A_i, and the objective with
 // the sides as they do with the bounds
 std::vector< LinearFunction::v_coeff_pair > terms( NumVars );
 DQuadFunction::v_coeff_triple triples;
 triples.reserve( 2 * m );
 const double sgn = IsConvex ? -1.0 : 1.0;
 pit = Var_mu_plus.begin();
 mit = Var_mu_minus.begin();
 for( Index i = 0 ; i < m ; ++i , ++pit , ++mit ) {
  for( const auto & [ j , a ] : f_lc_A[ i ] ) {
   terms[ j ].emplace_back( & *pit , a );
   terms[ j ].emplace_back( & *mit , - a );
   }
  triples.emplace_back( & *pit , std::isfinite( lhs[ i ] ) ? sgn * lhs[ i ]
                                                          : 0.0 , 0.0 );
  triples.emplace_back( & *mit , std::isfinite( rhs[ i ] ) ? - sgn * rhs[ i ]
                                                          : 0.0 , 0.0 );
  }

 // without a Modification the row would not know of the new Variable, its
 // LinearFunction is then replaced [see
 // PolyhedralFunctionBlock::set_conjugate_constraint()]
 auto cpl = CouplingCns.begin();
 for( int j = 0 ; j < NumVars ; ++j , ++cpl ) {
  if( terms[ j ].empty() )
   continue;
  auto * lf = static_cast< LinearFunction * >( cpl->get_function() );
  if( issueMod != eNoMod ) {
   lf->add_variables( std::move( terms[ j ] ) , issueMod );
   continue;
   }
  const auto & old = lf->get_v_var();
  LinearFunction::v_coeff_pair merged( old.begin() , old.end() );
  merged.insert( merged.end() , terms[ j ].begin() , terms[ j ].end() );
  const auto cst = lf->get_constant_term();
  cpl->set_function( new LinearFunction( std::move( merged ) , cst ) ,
                     eNoMod );
  }

 dqf->add_variables( std::move( triples ) , issueMod );

 // the Objective registers its new Variable when it gets the Modification;
 // without it, it is done here, or their removal would find them unknown to
 // it [see remove_dual_linear_constraints()]
 if( issueMod == eNoMod )
  for( auto * mus : { & Var_mu_plus , & Var_mu_minus } )
   for( auto & mu : *mus )
    mu.add_active( obj );

 }  // end( MasterProblemBlock::add_dual_linear_constraints )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::remove_dual_linear_constraints( ModParam issueMod )
{
 if( IsPrimal || Var_mu_plus.empty() )
  return;

 auto * obj = memo_cast< FRealObjective * >( get_objective() );
 auto * dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                  : nullptr;
 if( ( ! dqf ) || ( int( CouplingCns.size() ) != NumVars ) ||
     ( Var_mu_plus.size() != f_lc_A.size() ) )
  throw( std::logic_error( "MasterProblemBlock::"
                           "remove_dual_linear_constraints: inconsistent "
                           "dual MP" ) );

 // the positions of the multipliers in the coupling rows of the coordinates
 // of each row, and in the objective
 std::vector< Subset > in_row( NumVars );
 Subset in_obj;
 in_obj.reserve( 2 * f_lc_A.size() );
 std::vector< LinearFunction * > cpl_of;
 cpl_of.reserve( NumVars );
 for( auto & row : CouplingCns )
  cpl_of.push_back( static_cast< LinearFunction * >( row.get_function() ) );
 auto plus = Var_mu_plus.begin();
 auto minus = Var_mu_minus.begin();
 for( Index i = 0 ; i < f_lc_A.size() ; ++i , ++plus , ++minus )
  for( auto * mu : { & *plus , & *minus } ) {
   in_obj.push_back( dqf->is_active( mu ) );
   for( const auto & term : f_lc_A[ i ] )
    in_row[ term.first ].push_back( cpl_of[ term.first ]->is_active( mu ) );
   }

 // without a Modification the row would not know that the Variable have
 // gone, its LinearFunction is then replaced [see
 // add_dual_linear_constraints()]
 auto cpl = CouplingCns.begin();
 for( int j = 0 ; j < NumVars ; ++j , ++cpl ) {
  auto & pos = in_row[ j ];
  if( pos.empty() )
   continue;
  std::sort( pos.begin() , pos.end() );
  auto * lf = static_cast< LinearFunction * >( cpl->get_function() );
  if( issueMod != eNoMod ) {
   lf->remove_variables( std::move( pos ) , true , issueMod );
   continue;
   }
  const auto & old = lf->get_v_var();
  LinearFunction::v_coeff_pair kept;
  kept.reserve( old.size() - pos.size() );
  for( Index h = 0 , p = 0 ; h < old.size() ; ++h )
   if( ( p < pos.size() ) && ( pos[ p ] == h ) )
    ++p;
   else
    kept.push_back( old[ h ] );
  const auto cst = lf->get_constant_term();
  cpl->set_function( new LinearFunction( std::move( kept ) , cst ) ,
                     eNoMod );
  }

 std::sort( in_obj.begin() , in_obj.end() );
 dqf->remove_variables( std::move( in_obj ) , true , issueMod );

 // they are in nothing any more, which the Block need not check
 remove_dynamic_variables( Var_mu_plus ,
                           Range( 0 , Index( Var_mu_plus.size() ) ) ,
                           issueMod , eDryRun );
 remove_dynamic_variables( Var_mu_minus ,
                           Range( 0 , Index( Var_mu_minus.size() ) ) ,
                           issueMod , eDryRun );

 }  // end( MasterProblemBlock::remove_dual_linear_constraints )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::refresh_easy_BBF_sides( ModParam issueMod )
{
 // in iterate form the Variable is x and the side is b_i, in displacement
 // form it is x - x_bar and the side is A_i x_bar + b_i
 for( auto & row : EasyBBFRows ) {
  double side = row.b_i;
  if( ! f_v2_form )
   for( std::size_t j = 0 ;
        j < std::min( row.A_row.size() , f_x_bar.size() ) ; ++j )
    side += row.A_row[ j ] * f_x_bar[ j ];

  switch( row.side ) {
   case( BendersBFunction::eLHS ):
    if( row.cns->get_lhs() != side )
     row.cns->set_lhs( side , issueMod );
    break;
   case( BendersBFunction::eRHS ):
    if( row.cns->get_rhs() != side )
     row.cns->set_rhs( side , issueMod );
    break;
   case( BendersBFunction::eBoth ):
    if( ( row.cns->get_lhs() != side ) || ( row.cns->get_rhs() != side ) )
     row.cns->set_both( side , issueMod );
    break;
   }
  }

 }  // end( MasterProblemBlock::refresh_easy_BBF_sides )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_t( double t )
{
 if( t <= 0.0 )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_t: t must be strictly positive" ) );

 const double old_t = t_stab;
 t_stab = t;

 auto issue_t_mod = [ this ]( void ) {
  if( anyone_there_for( Modification::eModPhys ) )
   add_Modification( std::make_shared< MasterProblemParamMod >(
                    this , MasterProblemMod::TChanged , t_stab ) );
  };

 // with z' = sqrt( t ) z in Var_z, t is in the coefficient of z'_j in the
 // j-th coupling row, and in the linear coefficient of z'_j, if any, which
 // is rescaled from the old sqrt( t ) to the new one; the quadratic term is
 // fixed [see set_fixed_curvature()]
 if( z_scaled() ) {
  const double nscale = std::sqrt( t_stab );
  const double rscale = std::sqrt( old_t ) / nscale;  // 1 if t is the same
  if( ( int( CouplingCns.size() ) == NumVars ) &&
      ( NumVars > 0 ) && CouplingCns.front().get_function() ) {
   auto cpar = open_if_needed( eNoBlck , NumVars );
   for( auto & row : CouplingCns )
    static_cast< LinearFunction * >( row.get_function() )->modify_coefficient(
                                                    0 , 1.0 / nscale , cpar );
   close_if_needed( cpar , NumVars );
   }
  auto obj = ( f_abs_rep & k_mpb_built_obj )
             ? memo_cast< FRealObjective * >( get_objective() ) : nullptr;
  auto dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                 : nullptr;
  if( dqf && ( int( z_obj_idx.size() ) == NumVars ) ) {
   bool lin = false;
   for( int i = 0 ; ( ! lin ) && ( i < NumVars ) ; ++i )
    lin = ( dqf->get_linear_coefficient(
                        DQuadFunction::Index( z_obj_idx[ i ] ) ) != 0.0 );
   if( lin ) {
    auto lpar = open_if_needed( eNoBlck , NumVars );
    for( int i = 0 ; i < NumVars ; ++i ) {
     const auto k = DQuadFunction::Index( z_obj_idx[ i ] );
     dqf->modify_term( k , dqf->get_linear_coefficient( k ) * rscale ,
                       dqf->get_quadratic_coefficient( k ) , lpar );
     }
    close_if_needed( lpar , NumVars );
    }
   }
  issue_t_mod();
  return;
  }

 if( ! ( f_abs_rep & k_mpb_built_obj ) ) {
  issue_t_mod();
  return;
  }

 if( IsPrimal ) {
  refresh_primal_objective();
  // t is the radius of the trust region, which lives in the box
  if( ( StblType == kTrustRegion ) && ( int( Bounds_d.size() ) == NumVars ) )
   for( int j = 0 ; j < NumVars ; ++j )
    refresh_box_coordinate( Index( j ) , nullptr , eModBlck );
  issue_t_mod();
  return;
  }

 // From here on only the dual MP is handled. Pure #kNone has no
 // stabilization; true pure #kLevel uses no t, but the one-shot level probe is
 // proximal and must keep the z quadratic synchronized with t_stab, and so
 // does the pure #kLevel with lambda fixed, a proximal master as well [see
 // is_lambda_fixed()].
 if( StblType == kNone ) {
  issue_t_mod();
  return;
  }
 if( StblType == kLevel && ! has_initial_level_objective() &&
     ! is_lambda_fixed() ) {
  issue_t_mod();
  return;
  }

 if( z_obj_idx.empty() || int( z_obj_idx.size() ) != NumVars ) {
  issue_t_mod();
  return;
  }

 auto obj = memo_cast< FRealObjective * >( get_objective() );
 if( ! obj ) {
  issue_t_mod();
  return;
  }
 auto dqf = memo_cast< DQuadFunction * >( obj->get_function() );
 if( ! dqf ) {
  issue_t_mod();
  return;
  }

 // t is the radius of the trust region, which lives in the coefficients of
 // the box multipliers: two per variable, in one channel as below
 if( StblType == kTrustRegion ) {
  if( ( int( s_plus_obj_idx.size() ) == NumVars ) &&
      ( int( s_minus_obj_idx.size() ) == NumVars ) ) {
   auto tpar = open_if_needed( eNoBlck , 2 * NumVars );
   refresh_box( Range( 0 , Index( NumVars ) ) , dqf , tpar );
   close_if_needed( tpar , 2 * NumVars );
   }
  issue_t_mod();
  return;
  }

 // Refresh only the quadratic coefficient; the linear coefficient carries
 // the centre-dependent z term installed by set_x_bar().
 const double sgn = IsConvex ? -1.0 : 1.0;
 const double quad_coeff = - sgn * t_stab / 2.0;

 // one term of the Objective per variable, and t may change at every
 // iteration of the caller: they go in one channel, so that a Solver able to
 // write a whole set of them in one operation does that instead of one call
 // per variable
 auto tpar = open_if_needed( eNoBlck , NumVars );

 for( int i = 0 ; i < NumVars ; ++i ) {
  const double lin_coeff = dqf->get_linear_coefficient(
                                  DQuadFunction::Index( z_obj_idx[ i ] ) );
  dqf->modify_term( DQuadFunction::Index( z_obj_idx[ i ] ) ,
                    lin_coeff , quad_coeff ,
                    tpar );
  }

 close_if_needed( tpar , NumVars );

 issue_t_mod();

 }  // end( MasterProblemBlock::set_t )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_f_lev( double f )
{
 f_lev = f;

 const bool uses_level =
  ( StblType == kLevel || StblType == kDoublyStabilized );

 if( IsPrimal ) {
  // primal MP: f_lev is the RHS of the level constraint sum_k v^k <= f_lev,
  // present only under #kLevel / #kDoublyStabilized and only after the
  // abstract constraints have been generated.
  if( ( f_abs_rep & k_mpb_built_cnst ) && uses_level )
   LevelCns.set_rhs( f_lev , eNoBlck );
  }
 else if( uses_level ) {
  // dual MP: f_lev controls the omega side. The variable state belongs to
  // the abstract variables stage, while the omega coefficient belongs to the
  // abstract objective stage.
  const bool finite = std::isfinite( f_lev );

  if( f_abs_rep & k_mpb_built_var ) {
   // During the one-shot level probe the dual master is proximal, so omega is
   // not part of the active normalization even if the caller installs a
   // temporary level value before the probe is removed.
   if( has_initial_level_objective() ) {
    Var_omega.set_value( 0 );
    if( ! Var_omega.is_fixed() )
     Var_omega.is_fixed( true , eNoBlck );
    }
   else if( finite ) {
    if( Var_omega.is_fixed() )
     Var_omega.is_fixed( false , eNoBlck );
    }
   else {
    Var_omega.set_value( 0 );
    if( ! Var_omega.is_fixed() )
     Var_omega.is_fixed( true , eNoBlck );
    }
   }

  if( ( f_abs_rep & k_mpb_built_obj ) && omega_obj_idx >= 0 ) {
   auto obj = memo_cast< FRealObjective * >( get_objective() );
   auto dqf = obj ? memo_cast< DQuadFunction * >( obj->get_function() )
                  : nullptr;
   if( dqf ) {
    // The omega-side contribution to the dual objective is
    //     -omega * Lvl_xbar  ,    Lvl_xbar = Lvl + f_C
    // in the textbook eMax form; the convex case flips the whole row sign.
    // A non-finite f_lev (= no level set yet) collapses the term to zero
    // rather than leaking Inf into the Objective.
    const double sgn = IsConvex ? -1.0 : 1.0;
    const double coeff = ( finite && ( ! has_initial_level_objective() ) )
                         ? - sgn * ( f_lev + f_C ) : 0.0;
    dqf->modify_term( DQuadFunction::Index( omega_obj_idx ) , coeff , 0.0 ,
                      eNoBlck );
    }
   }
  }

 if( anyone_there_for( Modification::eModPhys ) )
  add_Modification( std::make_shared< MasterProblemParamMod >(
                    this , MasterProblemMod::LevelChanged , f_lev ) );

 }  // end( MasterProblemBlock::set_f_lev )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_b( const std::vector< double > & b )
{
 if( int( b.size() ) != NumVars )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_b: b must have NumVars entries" ) );

 f_linear_part = b;

 // Only the primal MP exposes a linear b*d / b*x term: in the dual MP the
 // contribution x_bar*b lives in the x_bar*z linear part, which is
 // updated through set_x_bar().
 if( ! IsPrimal || Var_d.empty() )
  return;

 refresh_primal_objective();
 refresh_primal_level_linear_part();

 }  // end( MasterProblemBlock::set_b )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_LB( int k , double LB )
{
 if( k < 0 || k >= NoHardCmps )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_LB: hard-component index out of range" ) );

 if( k >= int( HardCmps.size() ) || ! HardCmps[ k ] )
  return;
 auto pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return;

 if( k < int( f_LB_raw.size() ) )
  f_LB_raw[ k ] = LB;

 auto issue_lower_bound_mod = [ this , k , LB ]( void ) {
  if( anyone_there_for( Modification::eModPhys ) )
   add_Modification( std::make_shared< MasterProblemLowerBoundMod >(
                     this , k , LB ) );
  };

 auto & poly = pfb->get_PolyhedralFunction();
 const double no_bound = poly.is_convex()
                         ? - Inf< Function::FunctionValue >()
                         :   Inf< Function::FunctionValue >();

 // Primal MP: route the native lower bound through the same storage-frame
 // conversion used by diagonal cuts. In iterate form v^k is the physical value
 // and the bound stays LB^k; in displacement form v^k is relative to
 // F_k(x_bar), hence the bound is LB^k - F_k(x_bar).
 if( IsPrimal ) {
  const double primal_bound = std::isfinite( LB )
                              ? get_stored_constant( k , {} , LB , false )
                              : no_bound;
  poly.modify_bound( primal_bound );
  issue_lower_bound_mod();
  return;
  }

 // Dual MP: LB^k is the *raw* native lower bound of F_k handed over by
 // the caller. MPB caches it (so subsequent set_reference() calls can
 // refresh the translated form without the caller having to re-call
 // set_LB), then propagates the linearization-error form
 //   LB^k - F_k( x_bar )
 // to the per-PFB gamma * (.) contribution in the dual Objective via
 // PolyhedralFunction::modify_bound(). When LB^k is at -INFshift the
 // bound is genuinely absent and gamma stays fixed to 0
 const double F_xb = ( k < int( f_F_at_x_bar.size() ) )
                     ? f_F_at_x_bar[ k ] : 0.0;

 // PolyhedralFunction::modify_bound() accepts a finite value or the
 // *correct* infinity sentinel (-Inf for convex / max representation,
 // +Inf for concave / min representation): any other infinity is
 // rejected with "wrong INF value to global bound". Route a non-finite
 // LB through the side-appropriate "no bound" sentinel: this collapses
 // the gamma^k * LB^k term in the dual Objective to zero, the same
 // effect as set_global_LB() under !isfinite(LB)
 if( std::isfinite( LB ) )
  // the lower bound LB^k is a *horizontal* cut ( g = 0, constant = LB ): its
  // master-side stored value is therefore the same linearization-error form
  // add_cut() uses for the diagonal cuts ( incoming_b = F_k(x_bar) - alpha +
  // g . x_bar, here with g = 0 and alpha = LB ), i.e. F_k(x_bar) - LB >= 0.
  // The per-PFB dual Objective carries the error with the sign of the master
  // sense: +error in the convex/min representation, -error in the concave/max
  // representation. Thus a slack bound is unattractive in either sense and
  // gamma^k can grow only when the bound is tight ( F_k = LB ), as required by
  // complementary slackness.
  poly.modify_bound( ( IsConvex ? 1.0 : -1.0 ) * ( F_xb - LB ) );
 else {
  poly.modify_bound( no_bound );
  }

 issue_lower_bound_mod();

 }  // end( MasterProblemBlock::set_LB )

/*--------------------------------------------------------------------------*/

void MasterProblemBlock::set_fictitious_LB( int k , bool on )
{
 if( k < 0 || k >= NoHardCmps )
  throw( std::invalid_argument(
       "MasterProblemBlock::set_fictitious_LB: index out of range" ) );

 // A component k whose B^k is empty models F_k as the max over an
 // empty set of affine pieces, i.e. the improper constant -infinity:
 // the primal master is then unbounded below and the dual master
 // infeasible (the per-PFB simplex row sum_i theta^k_i + gamma^k =
 // lambda collapses to gamma^k = lambda with gamma^k fixed to 0).
 // In this transient state the caller installs a *fictitious* model
 // lower bound  v_k >= 0  which makes the empty
 // component "disappear": v_k is pinned to 0, gamma^k becomes a free
 // multiplier with a zero objective coefficient that absorbs the
 // simplex mass lambda, and the master regains feasibility. The
 // bound is *fictitious* in the sense that 0 is expressed directly
 // in the d-space / linearization-error frame (no F_k(x_bar) shift,
 // unlike a genuine native bound routed through set_LB): the model
 // value v_k lives in that frame already. The caller is responsible
 // for removing it (on == false) as soon as the component receives
 // a real cut, restoring the gamma^k-fixed "no bound" state

 if( k >= int( HardCmps.size() ) || ! HardCmps[ k ] )
  return;
 auto pfb = memo_cast< PolyhedralFunctionBlock * >( HardCmps[ k ] );
 if( ! pfb )
  return;
 auto & poly = pfb->get_PolyhedralFunction();
 const double no_bound = poly.is_convex()
                         ? - Inf< Function::FunctionValue >()
                         :   Inf< Function::FunctionValue >();

 if( IsPrimal ) {
  // In the translated primal frame v_k is already relative to F_k(x_bar), so
  // the empty component disappears with v_k >= 0. In the raw frame v_k is
  // the physical function value instead: use F_k(x_bar), which again gives
  // zero after get_FiBLambda() subtracts the reference, or 0 while it is
  // not known (e.g., before the first evaluation), since the value of the
  // bound only moves the constant of the objective and not d.
  const double primal_fict =
   ( f_v2_form && k < int( f_F_at_x_bar.size() ) &&
     std::isfinite( f_F_at_x_bar[ k ] ) ) ? f_F_at_x_bar[ k ] : 0.0;
  poly.modify_bound( on ? primal_fict : no_bound );
  }
 else
  poly.modify_bound( on ? 0.0 : no_bound );
 }  // end( MasterProblemBlock::set_fictitious_LB )

/*--------------------------------------------------------------------------*/
/*----------------- METHODS of MasterProblemBlockSolution ------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/*--------------------------------------------------------------------------*/
// calls f( value , element ) for each ColVariable, or RowConstraint, of the
// Block itself, sub-Block excluded, always in the same order

template< class T , class F >
void for_each_own( const Block * block , F && f )
{
 auto visit = [ & f ]( const auto & groups ) {
  for( const auto & group : groups )
   if( group )
    group->for_each( [ & f ]( std::conditional_t<
                 std::is_base_of_v< Variable , T > , Variable , Constraint >
                              & el ) {
     if( auto t = memo_cast< T * >( & el ) )
      f( *t );
     } );
  };

 if constexpr( std::is_base_of_v< Variable , T > ) {
  visit( block->get_static_variable_groups() );
  visit( block->get_dynamic_variable_groups() );
  }
 else {
  visit( block->get_static_constraint_groups() );
  visit( block->get_dynamic_constraint_groups() );
  }
 }

/*--------------------------------------------------------------------------*/

void read_own( const Block * block , bool dual , std::vector< double > & v )
{
 v.clear();
 if( dual )
  for_each_own< RowConstraint >( block , [ & v ]( RowConstraint & c ) {
   v.push_back( c.get_dual() ); } );
 else
  for_each_own< ColVariable >( block , [ & v ]( ColVariable & x ) {
   v.push_back( x.get_value() ); } );
 }

/*--------------------------------------------------------------------------*/

void write_own( const Block * block , bool dual ,
                const std::vector< double > & v )
{
 // count first, so that either all is written or nothing is
 std::size_t n = 0;
 if( dual )
  for_each_own< RowConstraint >( block , [ & n ]( RowConstraint & ) {
   ++n; } );
 else
  for_each_own< ColVariable >( block , [ & n ]( ColVariable & ) { ++n; } );

 if( n != v.size() )
  throw( std::invalid_argument( "MasterProblemBlockSolution::write: " +
                                std::to_string( v.size() ) +
                                " values saved for " + std::to_string( n ) +
                                ( dual ? " RowConstraint" : " ColVariable" )
                                ) );

 auto it = v.begin();
 if( dual )
  for_each_own< RowConstraint >( block , [ & it ]( RowConstraint & c ) {
   c.set_dual( *(it++) ); } );
 else
  for_each_own< ColVariable >( block , [ & it ]( ColVariable & x ) {
   x.set_value( *(it++) ); } );
 }

/*--------------------------------------------------------------------------*/

void add_to( std::vector< std::vector< double > > & v ,
             const std::vector< std::vector< double > > & w , double m )
{
 if( v.size() != w.size() )
  throw( std::invalid_argument( "MasterProblemBlockSolution::sum: the two "
                                "Solution do not hold the same parts" ) );
 for( std::size_t i = 0 ; i < v.size() ; ++i ) {
  if( v[ i ].size() != w[ i ].size() )
   throw( std::invalid_argument( "MasterProblemBlockSolution::sum: the two "
                                 "Solution have different sizes" ) );
  for( std::size_t j = 0 ; j < v[ i ].size() ; ++j )
   v[ i ][ j ] += m * w[ i ][ j ];
  }
 }

/*--------------------------------------------------------------------------*/

/// the Configuration in \p to, a clone of \p from, that is where \p c is in
/// \p from: \p from itself, or one of the list or of the map of the
/// Configuration of MasterProblemBlock::get_Solution()
const Configuration * twin( const Configuration * from ,
			    const Configuration * to ,
			    const Configuration * c )
{
 using VCfg =
   SimpleConfiguration< std::vector< std::pair< int , Configuration * > > >;
 using MCfg = SimpleConfiguration< std::map< std::string , Configuration * > >;
 if( ! c )
  return( nullptr );
 if( c == from )
  return( to );

 if( auto list = dynamic_cast< const VCfg * >( from ) ) {
  const auto & other = static_cast< const VCfg * >( to )->f_value;
  for( std::size_t i = 0 ; i < list->f_value.size() ; ++i )
   if( list->f_value[ i ].second == c )
    return( other[ i ].second );
  }
 else if( auto map = dynamic_cast< const MCfg * >( from ) ) {
  auto jt = static_cast< const MCfg * >( to )->f_value.begin();
  for( auto it = map->f_value.begin() ; it != map->f_value.end() ; ++it ,
       ++jt )
   if( it->second == c )
    return( jt->second );
  }

 throw( std::logic_error( "MasterProblemBlockSolution::clone: a "
			  "Configuration that is not in its own" ) );
 }

/*--------------------------------------------------------------------------*/

 }  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/

MasterProblemBlockSolution::~MasterProblemBlockSolution()
{
 for( auto s : v_easy_sol )
  delete s;
 delete f_cfg;
 }

/*--------------------------------------------------------------------------*/

bool MasterProblemBlockSolution::fits( const MasterProblemBlock * mpb ) const
{
 if( ( ! f_num ) || ( f_num != mpb->num_components() ) ||
     ( f_num_easy != mpb->EasyCmps.size() ) )
  return( false );

 auto easy = [ mpb ]( int k ) { return( mpb->is_easy_component( k ) ); };
 return( std::all_of( v_easy.begin() , v_easy.end() , easy ) &&
         std::none_of( v_hard.begin() , v_hard.end() , easy ) );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::choose( const MasterProblemBlock * mpb )
{
 using VCfg = SimpleConfiguration< std::vector< std::pair< int ,
                                                       Configuration * > > >;
 using MCfg = SimpleConfiguration< std::map< std::string ,
                                             Configuration * > >;

 for( auto s : v_easy_sol )
  delete s;
 v_easy_sol.clear();
 v_easy.clear();
 v_easy_cfg.clear();
 v_hard.clear();
 v_primal.clear();
 v_dual.clear();

 const bool hard = f_what & ( kPrimal | kDual );
 const bool easy = f_what & ( kEasyPrimal | kEasyDual );
 const Index n = mpb->num_components();

 auto add = [ & ]( Index k , const Configuration * cfg ) {
  if( mpb->is_easy_component( k ) ) {
   if( easy ) {
    v_easy.push_back( int( k ) );
    v_easy_cfg.push_back( cfg );
    }
   }
  else
   if( hard )
    v_hard.push_back( int( k ) );
  };

 if( auto list = dynamic_cast< const VCfg * >( f_cfg ) ) {
  std::vector< bool > there( n , false );
  for( const auto & [ k , cfg ] : list->f_value ) {
   if( ( k < 0 ) || ( Index( k ) >= n ) || there[ k ] )
    throw( std::invalid_argument( "MasterProblemBlockSolution: wrong or "
                                  "repeated component " +
                                  std::to_string( k ) ) );
   there[ k ] = true;
   add( Index( k ) , cfg );
   }
  }
 else {
  auto map = dynamic_cast< const MCfg * >( f_cfg );
  for( Index k = 0 ; k < n ; ++k ) {
   if( ( ! map ) || ( ! mpb->is_easy_component( k ) ) ) {
    add( k , f_cfg );
    continue;
    }
   auto it = map->f_value.find(
           mpb->EasyCmps_SB[ mpb->component_position( k ) ]->classname() );
   if( it == map->f_value.end() )
    it = map->f_value.find( "*" );
   if( it != map->f_value.end() )
    add( k , it->second );
   }
  }

 v_easy_sol.assign( v_easy.size() , nullptr );
 f_num = n;
 f_num_easy = mpb->EasyCmps.size();

 }  // end( MasterProblemBlockSolution::choose )

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::read_easy( const MasterProblemBlock * mpb ,
                                            std::size_t h )
{
 const auto pos = mpb->component_position( Index( v_easy[ h ] ) );
 auto inner = mpb->EasyCmps_SB[ pos ];
 const auto cfg = h < v_easy_cfg.size() ? v_easy_cfg[ h ] : nullptr;

 // the solution is that of the inner Block, also if the master has a copy;
 // what a Configuration of the inner Block asks for is only known to it
 if( auto mirror = pos < mpb->EasyMirror.size() ? mpb->EasyMirror[ pos ]
                                                : nullptr ) {
  if( cfg || ( f_what & kEasyPrimal ) )
   mirror->mirror_write();
  if( cfg || ( f_what & kEasyDual ) )
   mirror->mirror_write_duals();
  }

 auto & sol = v_easy_sol[ h ];
 if( cfg ) {
  if( sol )
   sol->read( inner );
  else {
   // get_Solution() does not change the Configuration
   sol = inner->get_Solution( const_cast< Configuration * >( cfg ) , false );
   if( ! sol )
    throw( std::invalid_argument( "MasterProblemBlockSolution::read: " +
                                  inner->classname() + " has no Solution" ) );
   }
  }
 else {
  if( ! sol )
   switch( f_what & ( kEasyPrimal | kEasyDual ) ) {
    case( kEasyPrimal ): sol = new ColVariableSolution(); break;
    case( kEasyDual ):   sol = new RowConstraintSolution(); break;
    default:             sol = new ColRowSolution();
    }
  sol->read( inner );
  }

 // under kEasyUnit the Variable of the inner Block, lambda u^k, are divided
 // by lambda for the reading and then put back as they were: whatever the
 // Solution, only its primal part changes, and the master does not
 if( ( f_mass != 1 ) && ( cfg || ( f_what & kEasyPrimal ) ) ) {
  ColVariableSolution sized;
  sized.read( inner );
  std::unique_ptr< ColVariableSolution > unit( sized.scale( 1 / f_mass ) );
  unit->write( inner );
  sol->read( inner );
  sized.write( inner );
  }

 }  // end( MasterProblemBlockSolution::read_easy )

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::write_easy( MasterProblemBlock * mpb ,
                                             std::size_t h ) const
{
 if( ! v_easy_sol[ h ] )
  return;

 const auto pos = mpb->component_position( Index( v_easy[ h ] ) );
 v_easy_sol[ h ]->write( mpb->EasyCmps_SB[ pos ] );

 // the results of the master are read from its copy, if there is one,
 // which holds lambda u^k when u^k has been saved [see kEasyUnit]
 if( ( pos < mpb->EasyMirror.size() ) && mpb->EasyMirror[ pos ] ) {
  auto mirror = mpb->EasyMirror[ pos ];
  mirror->mirror_read();
  const auto cfg = h < v_easy_cfg.size() ? v_easy_cfg[ h ] : nullptr;
  if( ( f_mass != 1 ) && ( cfg || ( f_what & kEasyPrimal ) ) ) {
   ColVariableSolution unit;
   unit.read( mirror );
   std::unique_ptr< ColVariableSolution > sized( unit.scale( f_mass ) );
   sized->write( mirror );
   }
  }
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::read( const Block * block )
{
 auto mpb = dynamic_cast< const MasterProblemBlock * >( block );
 if( ! mpb )
  throw( std::invalid_argument( "MasterProblemBlockSolution::read: block is "
                                "not a MasterProblemBlock" ) );

 f_direction = mpb->is_direction();
 if( ! fits( mpb ) )
  choose( mpb );

 // the mass by which the primal of the easy components is divided, if any
 f_mass = 1;
 if( ( f_what & kEasyUnit ) && ( ! mpb->is_primal() ) && ( ! v_easy.empty() ) )
  if( const double lambda = mpb->get_lambda() ; lambda > 0 )
   f_mass = lambda;

 for( bool dual : { false , true } ) {
  if( ! ( f_what & ( dual ? kDual : kPrimal ) ) )
   continue;
  auto & v = dual ? v_dual : v_primal;
  v.resize( v_hard.size() + 1 );
  read_own( mpb , dual , v[ 0 ] );
  for( std::size_t h = 0 ; h < v_hard.size() ; ++h )
   read_own( mpb->HardCmps[ mpb->component_position( v_hard[ h ] ) ] , dual ,
             v[ h + 1 ] );
  }

 for( std::size_t h = 0 ; h < v_easy.size() ; ++h )
  read_easy( mpb , h );

 }  // end( MasterProblemBlockSolution::read )

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::write( Block * block )
{
 auto mpb = dynamic_cast< MasterProblemBlock * >( block );
 if( ! mpb )
  throw( std::invalid_argument( "MasterProblemBlockSolution::write: block is "
                                "not a MasterProblemBlock" ) );
 if( ! f_num )  // nothing has ever been read
  return;
 if( ! fits( mpb ) )
  throw( std::invalid_argument( "MasterProblemBlockSolution::write: not "
                                "the components of the Solution" ) );

 for( bool dual : { false , true } ) {
  const auto & v = dual ? v_dual : v_primal;
  if( ! v.empty() )
   write_own( mpb , dual , v.front() );
  }

 for( auto k : v_hard )
  write( mpb , Index( k ) );
 for( std::size_t h = 0 ; h < v_easy.size() ; ++h )
  write_easy( mpb , h );

 }  // end( MasterProblemBlockSolution::write )

/*--------------------------------------------------------------------------*/

bool MasterProblemBlockSolution::write( MasterProblemBlock * block , Index k )
{
 if( ( ! fits( block ) ) || ( k >= f_num ) )
  return( false );

 const bool easy = block->is_easy_component( k );
 const auto & names = easy ? v_easy : v_hard;
 const auto it = std::find( names.begin() , names.end() , int( k ) );
 if( it == names.end() )
  return( false );
 const auto h = std::size_t( std::distance( names.begin() , it ) );

 if( easy ) {
  write_easy( block , h );
  return( v_easy_sol[ h ] != nullptr );
  }

 const auto pfb = block->HardCmps[ block->component_position( k ) ];
 if( ! v_primal.empty() )
  write_own( pfb , false , v_primal[ h + 1 ] );
 if( ! v_dual.empty() )
  write_own( pfb , true , v_dual[ h + 1 ] );
 return( true );

 }  // end( MasterProblemBlockSolution::write( component ) )

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::write_sized( MasterProblemBlock * block )
 const
{
 if( ( f_mass == 1 ) || ( ! fits( block ) ) )
  return;

 for( std::size_t h = 0 ; h < v_easy.size() ; ++h ) {
  const auto cfg = h < v_easy_cfg.size() ? v_easy_cfg[ h ] : nullptr;
  const auto pos = block->component_position( Index( v_easy[ h ] ) );
  if( ( ! v_easy_sol[ h ] ) || ( ! ( cfg || ( f_what & kEasyPrimal ) ) ) ||
      ( ( pos < block->EasyMirror.size() ) && block->EasyMirror[ pos ] ) )
   continue;

  auto inner = block->EasyCmps_SB[ pos ];
  v_easy_sol[ h ]->write( inner );
  ColVariableSolution unit;
  unit.read( inner );
  std::unique_ptr< ColVariableSolution > sized( unit.scale( f_mass ) );
  sized->write( inner );
  }
 }

/*--------------------------------------------------------------------------*/

const Solution * MasterProblemBlockSolution::get_easy_Solution( Index k )
 const
{
 const auto it = std::find( v_easy.begin() , v_easy.end() , int( k ) );
 if( it == v_easy.end() )
  return( nullptr );
 return( v_easy_sol[ std::distance( v_easy.begin() , it ) ] );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::serialize( netCDF::NcGroup & group ) const
{
 Solution::serialize( group );

 if( ! f_num )  // nothing has ever been read
  return;

 group.addDim( "MPBS_NumberComponents" , f_num );
 group.addDim( "MPBS_NumberEasyOfAll" , f_num_easy );

 auto names = [ & group ]( const std::string & what ,
                           const std::vector< int > & v ) {
  if( v.empty() )
   return;
  auto dim = group.addDim( "MPBS_Number" + what , v.size() );
  group.addVar( "MPBS_" + what , netCDF::NcInt() , dim ).putVar( v.data() );
  };
 names( "Hard" , v_hard );
 names( "Easy" , v_easy );
 if( f_what & kEasyUnit )
  group.putAtt( "MPBS_EasyMass" , netCDF::NcDouble() , f_mass );

 if( ! v_primal.empty() )
  ::serialize< double >( group , "MPBS_Primal" , netCDF::NcDouble() ,
                         "MPBS_PrimalStart" , v_primal );
 if( ! v_dual.empty() )
  ::serialize< double >( group , "MPBS_Dual" , netCDF::NcDouble() ,
                         "MPBS_DualStart" , v_dual );

 for( std::size_t h = 0 ; h < v_easy_sol.size() ; ++h )
  if( v_easy_sol[ h ] ) {
   auto sg = group.addGroup( "MPBS_EasySolution_" + std::to_string( h ) );
   v_easy_sol[ h ]->serialize( sg );
   }

 }  // end( MasterProblemBlockSolution::serialize )

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::deserialize( const netCDF::NcGroup & group )
{
 for( auto s : v_easy_sol )
  delete s;
 v_easy_sol.clear();
 v_easy_cfg.clear();
 v_hard.clear();
 v_easy.clear();
 v_primal.clear();
 v_dual.clear();
 delete f_cfg;
 f_cfg = nullptr;
 f_what = 0;
 f_num = f_num_easy = 0;

 deserialize_dim( group , "MPBS_NumberComponents" , f_num , true );
 if( ! f_num )
  return;
 deserialize_dim( group , "MPBS_NumberEasyOfAll" , f_num_easy , true );

 auto names = [ & ]( const std::string & what , std::vector< int > & v ) {
  auto var = group.getVar( "MPBS_" + what );
  if( var.isNull() )
   return;
  v.resize( var.getDim( 0 ).getSize() );
  var.getVar( v.data() );
  for( auto k : v )
   if( ( k < 0 ) || ( Index( k ) >= f_num ) )
    throw( std::invalid_argument( "MasterProblemBlockSolution::deserialize: "
                                  "wrong component in MPBS_" + what ) );
  };
 names( "Hard" , v_hard );
 names( "Easy" , v_easy );
 f_mass = 1;
 if( auto att = group.getAtt( "MPBS_EasyMass" ) ; ! att.isNull() ) {
  att.getValues( & f_mass );
  f_what |= kEasyUnit;
  }

 if( ::deserialize< double >( group , "MPBS_Primal" , "MPBS_PrimalStart" ,
                              v_primal ) )
  f_what |= kPrimal;
 if( ::deserialize< double >( group , "MPBS_Dual" , "MPBS_DualStart" ,
                              v_dual ) )
  f_what |= kDual;
 for( const auto * v : { & v_primal , & v_dual } )
  if( ( ! v->empty() ) && ( v->size() != v_hard.size() + 1 ) )
   throw( std::invalid_argument( "MasterProblemBlockSolution::deserialize: "
                                 "wrong number of rows of values" ) );

 v_easy_sol.assign( v_easy.size() , nullptr );
 for( std::size_t h = 0 ; h < v_easy.size() ; ++h ) {
  auto sg = group.getGroup( "MPBS_EasySolution_" + std::to_string( h ) );
  if( ! sg.isNull() )
   v_easy_sol[ h ] = Solution::new_Solution( sg );
  if( ! v_easy_sol[ h ] )
   throw( std::invalid_argument( "MasterProblemBlockSolution::deserialize: "
                                 "no Solution of easy component " +
                                 std::to_string( v_easy[ h ] ) ) );
  const auto a = v_easy_sol[ h ]->adapts();
  if( a & Modification::eModVarSet )
   f_what |= kEasyPrimal;
  if( a & Modification::eModCnsSet )
   f_what |= kEasyDual;
  }

 }  // end( MasterProblemBlockSolution::deserialize )

/*--------------------------------------------------------------------------*/

MasterProblemBlockSolution * MasterProblemBlockSolution::clone( bool empty )
 const
{
 auto sol = std::make_unique< MasterProblemBlockSolution >( f_what , f_cfg );
 sol->f_direction = f_direction;
 if( empty || ( ! f_num ) )
  return( sol.release() );

 sol->f_num = f_num;
 sol->f_num_easy = f_num_easy;
 sol->f_mass = f_mass;
 sol->v_hard = v_hard;
 sol->v_easy = v_easy;
 // the Configuration of each easy component is the one in the copy of f_cfg
 sol->v_easy_cfg.reserve( v_easy_cfg.size() );
 for( auto cfg : v_easy_cfg )
  sol->v_easy_cfg.push_back( twin( f_cfg , sol->f_cfg , cfg ) );
 sol->v_primal = v_primal;
 sol->v_dual = v_dual;
 sol->v_easy_sol.assign( v_easy_sol.size() , nullptr );
 for( std::size_t h = 0 ; h < v_easy_sol.size() ; ++h )
  if( v_easy_sol[ h ] )
   sol->v_easy_sol[ h ] = v_easy_sol[ h ]->clone();
 return( sol.release() );
 }

/*--------------------------------------------------------------------------*/

MasterProblemBlockSolution * MasterProblemBlockSolution::scale(
                                                      double factor ) const
{
 std::unique_ptr< MasterProblemBlockSolution > sol( clone() );
 for( auto * v : { & sol->v_primal , & sol->v_dual } )
  for( auto & row : *v )
   for( auto & el : row )
    el *= factor;
 for( auto & s : sol->v_easy_sol )
  if( s ) {
   auto scaled = s->scale( factor );
   delete s;
   s = scaled;
   }
 return( sol.release() );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::sum( const Solution * solution ,
                                      double multiplier )
{
 auto other = dynamic_cast< const MasterProblemBlockSolution * >( solution );
 if( ! other )
  throw( std::invalid_argument( "MasterProblemBlockSolution::sum: solution "
                                "is not a MasterProblemBlockSolution" ) );
 if( ( v_hard != other->v_hard ) || ( v_easy != other->v_easy ) )
  throw( std::invalid_argument( "MasterProblemBlockSolution::sum: the two "
                                "Solution have different components" ) );

 add_to( v_primal , other->v_primal , multiplier );
 add_to( v_dual , other->v_dual , multiplier );
 for( std::size_t h = 0 ; h < v_easy_sol.size() ; ++h )
  if( v_easy_sol[ h ] && other->v_easy_sol[ h ] )
   v_easy_sol[ h ]->sum( other->v_easy_sol[ h ] , multiplier );
 }

/*--------------------------------------------------------------------------*/

void MasterProblemBlockSolution::print( std::ostream & output ) const
{
 output << "MasterProblemBlockSolution [" << this << "]: what " << f_what
        << ", " << v_hard.size() << " hard and " << v_easy.size()
        << " easy components of " << f_num;
 }

/*--------------------------------------------------------------------------*/
/*----------------------- End File MasterProblemBlock.cpp ------------------*/
/*--------------------------------------------------------------------------*/
