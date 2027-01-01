/*--------------------------------------------------------------------------*/
/*--------------------------- File BoxSolver.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the BoxSolver class, which implements a CDASolver for
 * problems (or relaxations thereof) with an extremely simple structure:
 * only bound (box) Constraint on the ColVariable and a separable Objective
 * (a FRealObjective with either a LinearFunction or a DQuadFunction inside).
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

#include "BoxSolver.h"

#include "ConeConstraint.h"

#include "FRealObjective.h"

#include "FRowConstraint.h"

#include "DQuadFunction.h"

#include "QuadFunction.h"

#include "LinearFunction.h"

#include "OneVarConstraint.h"

#include <algorithm>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*------------------------------- CONSTANTS --------------------------------*/
/*--------------------------------------------------------------------------*/

static constexpr auto INF = Inf< BoxSolver::OFValue >();

/*--------------------------------------------------------------------------*/
/*------------------------------- FUNCTIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/*--------------------------------------------------------------------------*/
/// throws for a group of Variable that are not ColVariable

[[noreturn]] void throw_not_ColVariable( const BaseGroup & group )
{
 throw( std::invalid_argument( std::string( "BoxSolver: " ) +
			       ( group.is_dynamic() ? "dynamic" : "static" ) +
			       " variable not a ColVariable" ) );
 }

/*--------------------------------------------------------------------------*/
/// the DQuadFunction in \p f, if any; a QuadFunction is not separable

DQuadFunction * separable_quad( Function * f )
{
 auto qf = memo_cast< DQuadFunction * >( f );
 if( qf && dynamic_cast< QuadFunction * >( qf ) )
  throw( std::invalid_argument( "BoxSolver: a QuadFunction is not separable"
				) );
 return( qf );
 }

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register BoxSolver to the Solver factory

SMSpp_insert_in_factory_cpp_0( BoxSolver );

/*--------------------------------------------------------------------------*/
/*--------------------------- METHODS of BoxSolver -------------------------*/
/*--------------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/

void BoxSolver::set_Block( Block * block )
{
 CDASolver::set_Block( block );
 f_sense = -1;
 f_desc.clear();
 f_desc_w.clear();
 f_obj_pos.clear();
 resetf();

 if( ! f_Block )
  return;

 // compute the set of all involved (sub-)Block
 // with the weight of their Objective, going down the tree
 f_desc.push_back( f_Block );
 std::vector< double > w( 1 , 1.0 );
 for( Block::Index i = 0 ; i < f_desc.size() ; ++i ) {
  if( auto obj = f_desc[ i ]->get_objective() )
   if( ! memo_cast< FRealObjective * >( obj ) )
    throw( std::invalid_argument(
			  "BoxSolver::set_Block: unsupported Objective" ) );
  for( auto el : f_desc[ i ]->get_nested_Blocks() ) {
   f_desc.push_back( el );
   w.push_back( w[ i ] * el->get_objective_weight() );
   }
  if( w[ i ] != 1 )
   f_desc_w[ f_desc[ i ] ] = w[ i ];
  }

 f_desc.shrink_to_fit();
 }

/*--------------------------------------------------------------------------*/

double BoxSolver::objective_weight( const Objective * obj ) const
{
 if( f_desc_w.empty() )
  return( 1 );
 auto it = f_desc_w.find( obj->get_Block() );
 return( it == f_desc_w.end() ? 1 : it->second );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- METHODS FOR SOLVING THE MODEL ----------------------*/
/*--------------------------------------------------------------------------*/

int BoxSolver::compute( bool changedvars )
{
 // lock the mutex, given back however this ends, the exceptions included
 std::lock_guard< BoxSolver > held( *this );

 if( ! f_Block )                // no Block
  return( f_state = kError );   // that's an error

 // the Block is lock()-ed, since its Variable may take values below, unless
 // the identity of this Solver owns it already, and given back however
 // this ends; one that cannot be locked is reported by the return value
 BlockLock lck( f_Block , f_id );
 if( ! lck )
  return( kBlockLocked );

 if( f_sense < 0 )     // have to compute/update the sense
  check_sense( f_Block );

 if( f_sense < 0 )     // the sense is (still) undefined
  throw( std::invalid_argument(
	                  "BoxSolver::compute: undefined Objective sense" ) );

 if( f_state != kUnEval )  // all compute()-d already
  goto Return_state;       // all done

 f_max_val = f_min_val = 0;

 if( f_altobj ) {  // do it for an alternative Objective - - - - - - - - - - -
  if( ! f_feas ) {
   // first phase: if feasibility is not guaranteed already, look at all
   // [Col]Variable, check they are feasible and if required give them any
   // feasible value

   const auto f = [ this ]( ColVariable & var ) {
    process_variable_bnds( var ); };

   for( auto bk : f_desc )
    bk->for_each_variable_group( [ this , & f ]( const BaseGroup & g ) {
      if( ! g.for_each_as< ColVariable >( f ) )
       throw_not_ColVariable( g );
      } );

   if( f_state != kUnEval )  // infeasible
    goto endgame;
   }  // end( ! f_feas )

  // second phase: look at only the ColVariable active in the alternative
  // Objective Function and do the actual optimization

  VarValue l , u;
  if( auto lf = memo_cast< LinearFunction * >( f_altobj ) ) {
   f_max_val = f_min_val = lf->get_constant_term();
   
   if( f_sol & 2 ) {
    for( auto el : lf->get_v_var() ) {
     if( el.second == 0 )
      continue;

     OneVarConstraint * cl = nullptr;
     OneVarConstraint * cu = nullptr;
     get_var_data( *(el.first) , l , u , cl , cu );
     sol_variable( *(el.first) , l , u , el.second , cl , cu );
     }
    }
   else {
    for( auto el : lf->get_v_var() ) {
     if( el.second == 0 )
      continue;

     get_var_data( *(el.first) , l , u );
     sol_variable( *(el.first) , l , u , el.second );
     }
    }
   }
  else
   if( auto qf = separable_quad( f_altobj ) ) {
    f_max_val = f_min_val = qf->get_constant_term();

    if( f_sol & 2 ) {
     for( auto el : qf->get_v_var() ) {
      if( ( std::get< 1 >( el ) == 0 ) && ( std::get< 2 >( el ) == 0 ) )
       continue;

      OneVarConstraint * cl = nullptr;
      OneVarConstraint * cu = nullptr;
      get_var_data( *std::get< 0 >( el ) , l , u , cl , cu );

      if( std::get< 2 >( el ) == 0 )
       sol_variable( *std::get< 0 >( el ) , l , u ,
		     std::get< 1 >( el ) , cl , cu );
      else
       sol_variable( *std::get< 0 >( el ) , l , u ,
		     std::get< 2 >( el ) , std::get< 1 >( el ) , cl , cu );
       }
      }
     else {
      for( auto el : qf->get_v_var() ) {
       if( ( std::get< 1 >( el ) == 0 ) && ( std::get< 2 >( el ) == 0 ) )
	continue;

       get_var_data( *std::get< 0 >( el ) , l , u );

      if( std::get< 2 >( el ) == 0 )
       sol_variable( *std::get< 0 >( el ) , l , u , std::get< 1 >( el ) );
      else
       sol_variable( *std::get< 0 >( el ) , l , u ,
		     std::get< 2 >( el ) , std::get< 1 >( el ) );
      }
     }
    }
   else
    throw( std::invalid_argument(
	   "BoxSolver: alternative Objective Function type not supported" ) );
  }
 else {            // do it for the standard Objective - - - - - - - - - - - -
  const auto f = [ this ]( ColVariable & var ) { process_variable( var ); };

  for( auto bk : f_desc ) {
   // deal with the constant in the Objective
   if( auto obj = static_cast< RealObjective * >( bk->get_objective() ) ) {
    double ct = objective_weight( obj ) * obj->get_constant_term();
    f_max_val += ct;
    f_min_val += ct;
    }

   bk->for_each_variable_group( [ this , & f ]( const BaseGroup & g ) {
     if( ! g.for_each_as< ColVariable >( f ) )
      throw_not_ColVariable( g );
     } );

   if( f_state != kUnEval )  // infeasible
    goto endgame;
   }  // end( for( all involved Block ) )
  }  // end( else( do it for the standard Objective )- - - - - - - - - - - - -

 endgame:
 // now see what value must be returned
 if( f_state != kInfeasible ) {
  f_feas = true;
  if( f_sense )  // maximization
   if( f_max_val == INF )
    f_state = kUnbounded;
   else
    f_state = kOK;
  else           // minimization
   if( f_min_val == -INF )
    f_state = kUnbounded;
   else
    f_state = kOK;

  // depending on the value of f_sol, the primal and/or reduced cost part
  // of the solution is already computed
  f_sol_comp = f_sol & 3;
  }
 else {
  f_max_val = -INF;  // the max over an empty set
  f_min_val = INF;   // the min over an empty set
  f_feas = false;
  f_sol_comp = 0;  // no solution available
  }

 Return_state:
 return( f_state );

 }  // end( BoxSolver::compute )

/*--------------------------------------------------------------------------*/
/*---------------------- METHODS FOR READING RESULTS -----------------------*/
/*--------------------------------------------------------------------------*/

void BoxSolver::get_var_solution( Configuration *solc )
{
 if( ! has_var_solution() )
  throw( std::logic_error( "BoxSolver: Variable solution not available" ) );

 // the solution is written each time it is asked for, even if compute()
 // wrote it already, since something else may have written the ColVariable
 // since then

 if( f_altobj ) {  // do it for an alternative Objective - - - - - - - - - - -
  if( ! f_feas ) {
   // first phase: if a feasible solution is not already there, look at all
   // [Col]Variable and give them any feasible value
   const auto f = [ this ]( ColVariable & var ) {
    process_variable_bnds( var ); };

   for( auto bk : f_desc ) {
    bk->for_each_variable_group( [ & f ]( const BaseGroup & g ) {
      g.for_each_as< ColVariable >( f ); } );
    }  // end( for( all involved Block ) )

   f_feas = true;  // now this is done
   }

  // second phase: look at only the ColVariable active in the alternative
  // Objective Function and do the actual optimization

  if( auto lf = memo_cast< LinearFunction * >( f_altobj ) ) {
   for( auto el : lf->get_v_var() ) {
    if( el.second == 0 )
     continue;
    
    if( ! is_mine( *(el.first) ) )
     continue;
 
    VarValue l , u;
    get_var_data( *(el.first) , l , u );
    process_var_sol( *(el.first) , l , u , el.second );
    }
   }
  else
   if( auto qf = separable_quad( f_altobj ) ) {
    for( auto el : qf->get_v_var() ) {
     if( ( std::get< 1 >( el ) == 0 ) && ( std::get< 2 >( el ) == 0 ) )
      continue;

     if( ! is_mine( *std::get< 0 >( el ) ) )
      continue;

     VarValue l , u;
     get_var_data( *std::get< 0 >( el ) , l , u );

     if( std::get< 2 >( el ) == 0 )
      process_var_sol( *std::get< 0 >( el ) , l , u , std::get< 1 >( el ) );
     else
      process_var_sol( *std::get< 0 >( el ) , l , u ,
		       std::get< 2 >( el ) , std::get< 1 >( el ) );
     }
    }
   else
    throw( std::invalid_argument(
		"BoxSolver: alternative Objective Function not supported" ) );
  }
 else {            // do it for the standard Objective - - - - - - - - - - - -
  const auto f = [ this ]( ColVariable & var ) {
   process_variable_sol( var ); };

  for( auto bk : f_desc ) {
   bk->for_each_variable_group( [ & f ]( const BaseGroup & g ) {
     g.for_each_as< ColVariable >( f ); } );
   }  // end( for( all involved Block ) )

  f_feas = true;  // a feasible solution is there
  
  }  // end( else( do it for the standard Objective )- - - - - - - - - - - - -

 f_sol_comp |= 1;  // the primal solution is now there

 }  // end( BoxSolver::get_var_solution )

/*--------------------------------------------------------------------------*/

void BoxSolver::get_dual_solution( Configuration *solc )
{
 if( ! has_dual_solution() )
  throw( std::logic_error( "BoxSolver: dual solution not available" ) );

 // produce reduced costs - - - - - - - - - - - - - - - - - - - - - - - - - -
 // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // the dual values are written each time they are asked for, whatever
 // intPDSol says compute() writes, since something else may have written
 // the dual values of the Constraint since then
 {
  const auto f = []( OneVarConstraint & c ) { c.set_dual( 0 ); };

  if( f_altobj ) {  // do it for an alternative Objective - - - - - - - - - -
   // first phase: zero-out all reduced costs, those in the OneVarConstraint
   // and those in the ColVariable

   for( auto bk : f_desc )
    bk->for_each_constraint_group( [ & f ]( const BaseGroup & g ) {
      for_each_as_any_of< BoxConstraint , LB0Constraint , UB0Constraint ,
			  LBConstraint , UBConstraint , NNConstraint ,
			  NPConstraint , ZOConstraint >( g , f ); } );

   const auto fv = []( ColVariable & var ) { var.set_reduced_cost( 0 ); };
   for( auto bk : f_desc )
    bk->for_each_variable_group( [ & fv ]( const BaseGroup & g ) {
      g.for_each_as< ColVariable >( fv ); } );

   // second phase: look at only the ColVariable active in the alternative
   // Objective Function and do the actual reduced cost computation
   VarValue l , u;
   if( auto lf = memo_cast< LinearFunction * >( f_altobj ) ) {
    for( auto el : lf->get_v_var() ) {
     if( el.second == 0 )
      continue;

     if( ! is_mine( *(el.first) ) )
      continue;
 
     OneVarConstraint * cl = nullptr;
     OneVarConstraint * cu = nullptr;
     get_var_data( *(el.first) , l , u , cl , cu );
     process_var_dual( *(el.first) , l , u , el.second , cl , cu );
     }
    }
   else
    if( auto qf = separable_quad( f_altobj ) ) {
     for( auto el : qf->get_v_var() ) {
      if( ( std::get< 1 >( el ) == 0 ) && ( std::get< 2 >( el ) == 0 ) )
       continue;

      if( ! is_mine( *std::get< 0 >( el ) ) )
       continue;

      OneVarConstraint * cl = nullptr;
      OneVarConstraint * cu = nullptr;
      get_var_data( *std::get< 0 >( el ) , l , u , cl , cu );

      if( std::get< 2 >( el ) == 0 )
       process_var_dual( *std::get< 0 >( el ) , l , u ,
			 std::get< 1 >( el ) , cl , cu );
      else
       process_var_dual( *std::get< 0 >( el ) , l , u ,
			 std::get< 2 >( el ) , std::get< 1 >( el ) ,
			 cl , cu );
      }
     }
    else
     throw( std::invalid_argument(
		"BoxSolver: alternative Objective Functionnot supported" ) );
   }
  else {            // do it for the standard Objective- - - - - - - - - - - -
   const auto f = [ this ]( ColVariable & var ) {
    process_variable_dual( var ); };

   for( auto bk : f_desc ) {
    bk->for_each_variable_group( [ & f ]( const BaseGroup & g ) {
      g.for_each_as< ColVariable >( f ); } );
    }  // end( for( all involved Block ) )
   }  // end( else( do it for the standard Objective )- - - - - - - - - - - -

  f_sol_comp |= 2;
  }

 // produce other dual values - - - - - - - - - - - - - - - - - - - - - - - -
 // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // the Constraint that are not box ones are ignored, i.e., relaxed, hence
 // their dual value is 0, all its k values for a cone
 {
  const auto f = []( FRowConstraint & c ) { c.set_dual( 0 ); };
  const auto fc = []( VectorConeConstraint & c ) {
   c.set_dual( static_cast< const double * >( nullptr ) ); };

  for( auto bk : f_desc )
   bk->for_each_constraint_group( [ & f , & fc ]( const BaseGroup & g ) {
     g.for_each_as< FRowConstraint >( f ) ||
      g.for_each_as< VectorConeConstraint >( fc ); } );

  f_sol_comp |= 4;
  } 
 }  // end( BoxSolver::get_dual_solution )

/*--------------------------------------------------------------------------*/

void BoxSolver::get_var_direction( Configuration * dirc )
{
 // note: unlike get_var_solution(), there is no mechanism so that the second
 //       consecutive call to get_var_direction() does nothing because the
 //       direction is already there. this looks rather unlikely to happen
 //       anyway

 if( ! has_var_direction() )
  throw( std::logic_error( "BoxSolver: Variable direction not available" ) );

 if( f_altobj ) {  // do it for an alternative Objective - - - - - - - - - - -
  // first phase: look at all [Col]Variable and give them value 0
  const auto f = []( ColVariable & var ) { var.set_value( 0 ); };

  for( auto bk : f_desc ) {
   bk->for_each_variable_group( [ & f ]( const BaseGroup & g ) {
     g.for_each_as< ColVariable >( f ); } );
   }  // end( for( all involved Block ) )

  // second phase: look at only the ColVariable active in the alternative
  // Objective Function and do the actual optimization

  if( auto lf = memo_cast< LinearFunction * >( f_altobj ) ) {
   for( auto el : lf->get_v_var() ) {
    if( el.second == 0 )
     continue;
    
    if( ! is_mine( *(el.first) ) )
     continue;

    VarValue l , u;
    get_var_data( *(el.first) , l , u );
    process_var_dir_l( *(el.first) , l , u , el.second );
    }
   }
  else
   if( auto qf = separable_quad( f_altobj ) ) {
    for( auto el : qf->get_v_var() ) {
     if( ( std::get< 1 >( el ) == 0 ) && ( std::get< 2 >( el ) == 0 ) )
      continue;

     if( ! is_mine( *std::get< 0 >( el ) ) )
      continue;

     VarValue l , u;
     get_var_data( *std::get< 0 >( el ) , l , u );

     if( std::get< 2 >( el ) == 0 )
      process_var_dir_l( *std::get< 0 >( el ) , l , u ,
			 std::get< 1 >( el ) );
     else
      process_var_dir_q( *std::get< 0 >( el ) , l , u ,
			 std::get< 2 >( el ) );
     }
    }
   else
    throw( std::invalid_argument(
		"BoxSolver: alternative Objective Function not supported" ) );
  }
 else {            // do it for the standard Objective - - - - - - - - - - - -
  const auto f = [ this ]( ColVariable & var ) {
   process_variable_dir( var ); };

  for( auto bk : f_desc ) {
   bk->for_each_variable_group( [ & f ]( const BaseGroup & g ) {
     g.for_each_as< ColVariable >( f ); } );
   }  // end( for( all involved Block ) )
  }  // end( else( do it for the standard Objective )- - - - - - - - - - - - -

 f_sol_comp &= ~1;  // the primal solution is no longer there
 f_feas = false;    // no feasible solution available

 }  // end( BoxSolver::get_var_direction )

/*--------------------------------------------------------------------------*/
/*------------- METHODS FOR ADDING / REMOVING / CHANGING DATA --------------*/
/*--------------------------------------------------------------------------*/

void BoxSolver::add_Modification( sp_Mod & mod )
{
 if( f_no_Mod || ( ! f_Block ) )
  return;

 // Batched edits carry the same changes as individual notifications.
 // In particular a grouped rate-bound update invalidates both senses
 // of the box objective used to certify Lagrangian infeasibility.
 if( const auto group =
       std::dynamic_pointer_cast< const GroupModification >( mod ) ) {
  for( auto child : group->sub_Modifications() )
   add_Modification( child );
  return;
 }

 // changing the sense
 if( memo_pointer_cast< const ObjectiveMod >( mod ) ) {
  f_sense = -1;  // check it has to be set
  reset();       // and the solution of the other sense is no longer there
  return;
  }

 // changes in a Variable
 if( memo_pointer_cast< const VariableMod >( mod ) ) {
  resetf();  // this may change feasibility
  return;
  }

 // changes in a Constraint
 if( auto tmod = memo_pointer_cast< const ConstraintMod >( mod ) ) {
  // the Constraint is a box one
  if( memo_cast< OneVarConstraint * >( tmod->constraint() ) )
   resetf();  // this may change feasibility

  // else ignore it, since non-box Constraint themselves are ignored
  return;
  }

 // changes in a Function
 if( auto tmod = memo_pointer_cast< const FunctionMod >( mod ) ) {
  // the Function is inside an Objective
  if( memo_cast< Objective * >( tmod->function()->get_Observer() ) )
   reset();  // but it will not change feasibility

  // else ignore it, the Function is in a Constraint that is ignored
  return;
  }

 // changes in the active Variables of a Function
 if( auto tmod = memo_pointer_cast< const FunctionModVars >( mod )
     ) {
  // the Function is inside an Objective
  if( memo_cast< Objective * >( tmod->function()->get_Observer() ) )
   reset();  // but it will not change feasibility

  // else ignore it, the Function is in a Constraint that is ignored
  return;
  }

 // changes in the Block (changing the Objective)
 if( memo_pointer_cast< const BlockMod >( mod ) ) {
  reset();  // but it will not change feasibility
  return;
  }

 // additions/deletions in the Block; note that adding OneVarConstraint
 // may change feasibility so we err on the safe side, a few more if()s
 // would be enough to check it
 if( memo_pointer_cast< const BlockModAD >( mod ) )
  resetf();

 // if anything else remains, ignore it: it's not a change that impacts
 // on the parts of the Block that BoxSolver looks at

 }  // end( BoxSolver::add_Modification )

/*--------------------------------------------------------------------------*/
/*-------------------------- PRIVATE METHODS -------------------------------*/
/*--------------------------------------------------------------------------*/

Block::Index BoxSolver::obj_pos( Function * f , const Variable * var )
{
 // the active Variable of f sorted by address, each with its first
 // position; it is (re)built when it does not give the right answer, as
 // the Variable of f may have changed since it was built
 auto & pos = f_obj_pos[ f ];
 const auto less = []( const auto & a , const Variable * v ) {
  return( a.first < v );
  };
 auto it = std::lower_bound( pos.begin() , pos.end() , var , less );
 if( ( it != pos.end() ) && ( it->first == var ) &&
     ( it->second < f->get_num_active_var() ) &&
     ( f->get_active_var( it->second ) == var ) )
  return( it->second );

 pos.clear();
 const auto n = f->get_num_active_var();
 pos.reserve( n );
 for( Block::Index i = 0 ; i < n ; ++i )
  pos.emplace_back( f->get_active_var( i ) , i );
 std::sort( pos.begin() , pos.end() );
 pos.erase( std::unique( pos.begin() , pos.end() ,
			 []( const auto & a , const auto & b ) {
			  return( a.first == b.first );
			  } ) ,
	    pos.end() );
 it = std::lower_bound( pos.begin() , pos.end() , var , less );
 return( ( it != pos.end() ) && ( it->first == var )
	    ? it->second
	    : Inf< Block::Index >() );
 }

/*--------------------------------------------------------------------------*/

void BoxSolver::check_sense( Block * blck )
{
 auto sense = blck->get_objective_sense();
 if( sense != Objective::eUndef ) {
  sense = ( sense == Objective::eMax ? 1 : 0 );
  if( f_sense < 0 )
   f_sense = sense;
  else
   if( f_sense != sense )
    throw( std::invalid_argument(
		     "BoxSolver: Block with non-uniform Objective sense" ) );
  }

 for( auto b : blck->get_nested_Blocks() )
  check_sense( b );
 }

/*--------------------------------------------------------------------------*/

void BoxSolver::get_box( ColVariable & var , Block * blck ,
			 ColVariable::VarValue & l ,
			 ColVariable::VarValue & u ,
			 bool zero_duals , bool integer )
{
 // initialize upper and lower bound
 if( var.is_fixed() )
  l = u = var.get_value();
 else {
  l = var.get_lb();
  u = var.get_ub();
  }

 // scan through all active stuff: compute in l and u the tightest lower
 // and upper bounds
 for( Block::Index i = 0 ; i < var.get_num_active() ; ++i ) {
  auto ai = var.get_active( i );

  // check that the ThinVarDepInterface belongs to the Block (or any of
  // its sub-Block, recursively)
  auto b = ai->get_Block();
  while( b && ( b != blck ) )
   b = b->get_f_Block();

  if( ! b )     // if not
   continue;    // ignore it: it must be defined in a Block enclosing blck,
                // which means it is not something that blck "says"

  // a OneVarConstraint, which bounds var only if it is not relaxed
  if( auto ovr = memo_cast< OneVarConstraint * >( ai ) ) {
   if( ! ovr->is_relaxed() ) {
    if( auto lhs = ovr->get_lhs() ; lhs > l )
     l = lhs;
    if( auto rhs = ovr->get_rhs() ; rhs < u )
     u = rhs;
    }

   if( zero_duals )       // the dual solution is required
    ovr->set_dual( 0 );   // it is 0 unless otherwise proven
   }

  // anything else (different Constraint and Objective) is ignored

  }  // end( for( i ) )

 // if the variable is integer, appropriately shrink the interval by making
 // the extremes integer; note that if, say, l == u == a fractional number,
 // this immediately makes the interval empty, as it should be
 if( integer && var.is_integer() ) {
  l = std::ceil( l );
  u = std::floor( u );
  }
 }  // end( BoxSolver::get_box )

/*--------------------------------------------------------------------------*/

void BoxSolver::get_var_data( ColVariable & var ,
			      VarValue & l , VarValue & u )
{
 get_box( var , f_Block , l , u , f_sol & 2 );
 }

/*--------------------------------------------------------------------------*/

void BoxSolver::get_var_data( ColVariable & var ,
			      VarValue & l , VarValue & u ,
			      OFValue & a , OFValue & b )
{
 // this is only called when f_sol & 2 == false
 // initialize upper and lower bound
 if( var.is_fixed() )
  l = u = var.get_value();
 else {
  l = var.get_lb();
  u = var.get_ub();
  }

 // scan through all active stuff: compute in l and u the tightest lower
 // and upper bounds, in a and b the total (sum of) quadratic and linear
 // coefficients, and in cl, cu the pointer to the OneVarConstraint that
 // correspond to the "tight" cl / cu (if any)
 for( Block::Index i = 0 ; i < var.get_num_active() ; ++i ) {
  auto ai = var.get_active( i );

  // check that the ThinVarDepInterface belongs to the Block (or any of
  // its sub-Block, recursively)
  auto blck = ai->get_Block();
  while( blck && ( blck != f_Block ) )
   blck = blck->get_f_Block();

  if( ! blck )  // if not
   continue;    // ignore it: it must be defined in a Block enclosing the
                // one to which BoxSolver is registered, which means it is
                // not something that BoxSolver "sees"
  // Constraint
  if( auto ci = memo_cast< Constraint * >( ai ) ) {
   // a OneVarConstraint bounds var only if it is not relaxed
   if( auto ovr = memo_cast< OneVarConstraint * >( ci ) ;
       ovr && ( ! ovr->is_relaxed() ) ) {
    if( auto lhs = ovr->get_lhs() ; lhs > l )
     l = lhs;
    if( auto rhs = ovr->get_rhs() ; rhs < u )
     u = rhs;
    }

   continue;              // any other Constraint is ignored
   }

  // Objective
  if( auto oi = memo_cast< Objective * >( ai ) ) {
   auto fro = static_cast< FRealObjective * >( oi );
   const double w = objective_weight( oi );

   if( auto lf = memo_cast< LinearFunction * >( fro->get_function() ) ) {
    b += w * lf->get_coefficient( obj_pos( lf , &var ) );
    continue;
    }

   if( auto qf = separable_quad( fro->get_function() ) ) {
    auto p = obj_pos( qf , &var );
    b += w * qf->get_linear_coefficient( p );
    a += w * qf->get_quadratic_coefficient( p );
    continue;
    }
   
   throw( std::invalid_argument(
	       "BoxSolver: invalid Function inside the FRealObjective" ) );
   }

  throw( std::invalid_argument( "BoxSolver: invalid ThinVarDepInterface" ) );
  
  }  // end( for( i ) )

 // if the variable is integer, appropriately shrink the interval by making
 // the extremes integer; note that if, say, l == u == a fractional number,
 // this immediately makes the interval empty, as it should be
 if( var.is_integer() ) {
  l = std::ceil( l );
  u = std::floor( u );
  }
 }  // end( BoxSolver::get_var_data( a, b ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::get_var_data( ColVariable & var ,
			      VarValue & l , VarValue & u ,
			      OneVarConstraint * & cl ,
			      OneVarConstraint * & cu )
{
 // this is only called when f_sol & 2 == true
 // initialize upper and lower bound
 if( var.is_fixed() )
  l = u = var.get_value();
 else {
  l = var.get_lb();
  u = var.get_ub();
  }

 // scan through all active stuff: compute in l and u the tightest lower
 // and upper bounds, and in cl, cu the pointer to the OneVarConstraint that
 // correspond to the "tight" l / u (if any)
 for( Block::Index i = 0 ; i < var.get_num_active() ; ++i ) {
  auto ai = var.get_active( i );

  // check that the ThinVarDepInterface belongs to the Block (or any of
  // its sub-Block, recursively)
  auto blck = ai->get_Block();
  while( blck && ( blck != f_Block ) )
   blck = blck->get_f_Block();

  if( ! blck )  // if not
   continue;    // ignore it: it must be defined in a Block enclosing the
                // one to which BoxSolver is registered, which means it is
                // not something that BoxSolver "sees"

  // a OneVarConstraint, which bounds var only if it is not relaxed; the
  // first one whose side is the tightest bound takes its dual value, also
  // when the type of var implies the same bound
  if( auto ovr = memo_cast< OneVarConstraint * >( ai ) ) {
   const bool rlx = ovr->is_relaxed();
   auto lhs = ovr->get_lhs();
   if( ( ! rlx ) && ( lhs > -INF ) &&
       ( ( lhs > l ) || ( ( lhs == l ) && ( ! cl ) ) ) ) {
    l = lhs;
    cl = ovr;
    }
   auto rhs = ovr->get_rhs();
   if( ( ! rlx ) && ( rhs < INF ) &&
       ( ( rhs < u ) || ( ( rhs == u ) && ( ! cu ) ) ) ) {
    u = rhs;
    cu = ovr;
    }

   ovr->set_dual( 0 );  // it is 0 unless otherwise proven
   }

  // anything else (different Constraint and Objective) is ignored
  
  }  // end( for( i ) )

 // if the variable is integer, appropriately shrink the interval by making
 // the extremes integer; note that if, say, l == u == a fractional number,
 // this immediately makes the interval empty, as it should be
 if( var.is_integer() ) {
  l = std::ceil( l );
  u = std::floor( u );
  }
 }  // end( BoxSolver::get_var_data( cl , cu ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::get_var_data( ColVariable & var ,
			      VarValue & l , VarValue & u ,
			      OFValue & a , OFValue & b ,
			      OneVarConstraint * & cl ,
			      OneVarConstraint * & cu )
{
 // this is only called when f_sol & 2 == true
 // initialize upper and lower bound
 if( var.is_fixed() )
  l = u = var.get_value();
 else {
  l = var.get_lb();
  u = var.get_ub();
  }

 // scan through all active stuff: compute in l and u the tightest lower
 // and upper bounds, in a and b the total (sum of) quadratic and linear
 // coefficients, and in cl, cu the pointer to the OneVarConstraint that
 // correspond to the "tight" cl / cu (if any)
 for( Block::Index i = 0 ; i < var.get_num_active() ; ++i ) {
  auto ai = var.get_active( i );

  // check that the ThinVarDepInterface belongs to the Block (or any of
  // its sub-Block, recursively)
  auto blck = ai->get_Block();
  while( blck && ( blck != f_Block ) )
   blck = blck->get_f_Block();

  if( ! blck )  // if not
   continue;    // ignore it: it must be defined in a Block enclosing the
                // one to which BoxSolver is registered, which means it is
                // not something that BoxSolver "sees"

  // Constraint
  if( auto ci = memo_cast< Constraint * >( ai ) ) {
   // a OneVarConstraint, which bounds var only if it is not relaxed; the
   // first one whose side is the tightest bound takes its dual value, also
   // when the type of var implies the same bound
   if( auto ovr = memo_cast< OneVarConstraint * >( ci ) ) {
    const bool rlx = ovr->is_relaxed();
    auto lhs = ovr->get_lhs();
    if( ( ! rlx ) && ( lhs > -INF ) &&
       ( ( lhs > l ) || ( ( lhs == l ) && ( ! cl ) ) ) ) {
     l = lhs;
     cl = ovr;
     }
    auto rhs = ovr->get_rhs();
    if( ( ! rlx ) && ( rhs < INF ) &&
       ( ( rhs < u ) || ( ( rhs == u ) && ( ! cu ) ) ) ) {
     u = rhs;
     cu = ovr;
     }

    ovr->set_dual( 0 );   // it is 0 unless otherwise proven
    }

   continue;              // any other Constraint is ignored
   }

  // Objective
  if( auto oi = memo_cast< Objective * >( ai ) ) {
   auto fro = static_cast< FRealObjective * >( oi );
   const double w = objective_weight( oi );

   if( auto lf = memo_cast< LinearFunction * >( fro->get_function() ) ) {
    b += w * lf->get_coefficient( obj_pos( lf , &var ) );
    continue;
    }

   if( auto qf = separable_quad( fro->get_function() ) ) {
    auto p = obj_pos( qf , &var );
    b += w * qf->get_linear_coefficient( p );
    a += w * qf->get_quadratic_coefficient( p );
    continue;
    }
   
   throw( std::invalid_argument(
	       "BoxSolver: invalid Function inside the FRealObjective" ) );
   }

  throw( std::invalid_argument( "BoxSolver: invalid ThinVarDepInterface" ) );
  
  }  // end( for( i ) )

 // if the variable is integer, appropriately shrink the interval by making
 // the extremes integer; note that if, say, l == u == a fractional number,
 // this immediately makes the interval empty, as it should be
 if( var.is_integer() ) {
  l = std::ceil( l );
  u = std::floor( u );
  }
 }  // end( BoxSolver::get_var_data( a, b , cl , cu ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::sol_variable( ColVariable & var , VarValue l ,
			      VarValue u ,  OFValue b )
{
 // this is only called when f_sol & 2 == false
 // the problem is
 //
 //    min / max { b x : l <= x <= u }
 //
 // even if the problem is unbounded, a feasible solution is provided

 if( f_sense == 1 ) {               // maximization
  if( b > 0 ) {                     // with b > 0
   // the original problem
   if( u == INF ) {                 // if the upper bound is +INF
    f_max_val = INF;                // max is unbounded above
    if( f_sol & 1 )
     var.set_value( std::max( l , double( 0 ) ) );
    }
   else {                           // if the upper bound is finite
    if( f_max_val < INF )           // problem not unbounded already
     f_max_val += b * u;            // add the contribution
    if( f_sol & 1 )
     var.set_value( u );            // primal solution
    }
   // the opposite problem
   if( l == -INF )                  // if the lower bound is -INF
    f_min_val = -INF;               // min is unbounded below
   else                             // if the lower bound is finite
    if( f_min_val > -INF )          // problem not unbounded already
     f_min_val += b * l;            // add the contribution
   }
  else {                            // [maximization] with b < 0
   // the original problem
   if( l == -INF ) {                // if the lower bound is -INF
    f_max_val = INF;                // max is unbounded above
    if( f_sol & 1 )
     var.set_value( std::min( u , double( 0 ) ) );
    }
   else {                           // if the lower bound is finite
    if( f_max_val < INF )           // problem not unbounded already
     f_max_val += b * l;            // add the contribution
    if( f_sol & 1 )
     var.set_value( l );            // primal solution
    }
   // the opposite problem
   if( u == INF )                   // if the upper bound is INF
    f_min_val = -INF;               // min is unbounded below
   else                             // if the upper bound is finite
    if( f_min_val > -INF )          // problem is unbounded already
     f_min_val += b * u;            // add the contribution
   }
  }
 else {                             // minimization
  if( b > 0 ) {                     // with b > 0
   // the original problem
   if( l == -INF ) {                // if the lower bound is -INF
    f_min_val = -INF;               // min is unbounded below
    if( f_sol & 1 )
     var.set_value( std::min( u , double( 0 ) ) );
    }
   else {                           // if the lower bound is finite
    if( f_min_val > -INF )          // problem not unbounded already
     f_min_val += b * l;            // add the contribution
    if( f_sol & 1 )
     var.set_value( l );            // primal solution
    }
   // the opposite problem
   if( u == INF )                   // if the upper bound is INF
    f_max_val = INF;                // max is unbounded below
   else                             // if the lower bound is finite
    if( f_max_val < INF )           // problem not unbounded already
     f_max_val += b * u;            // add the contribution
   }
  else {                            // [minimization] with b < 0
   // the original problem
   if( u == INF ) {                 // if the upper bound is INF
    f_min_val = -INF;               // min is unbounded below
    if( f_sol & 1 )
     var.set_value( std::max( l , double( 0 ) ) );
    }
   else {                           // if the upper bound is finite
    if( f_min_val > -INF )          // problem not unbounded already
     f_min_val += b * u;            // add the contribution
    if( f_sol & 1 )
     var.set_value( u );            // primal solution
    }
   // the opposite problem
   if( l == -INF )                  // if the lower bound is -INF
    f_max_val = INF;                // max is unbounded above
   else                             // if the lower bound is finite
    if( f_max_val < INF )           // problem is unbounded already
     f_max_val += b * l;            // add the contribution
   }
  }
 }  // end( BoxSolver::sol_variable( b ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::sol_variable( ColVariable & var , VarValue l ,
			      VarValue u , OFValue a , OFValue b )
{
 // this is only called when f_sol & 2 == false and a != 0
 // the problem is
 //
 //    min / max { a x^2 + b x : l <= x <= u }
 //
 // even if the problem is unbounded, a feasible solution is provided
 //
 // the unique stationary point (max or min depending on the sign of a)
 // of a x^2 + b is at x = - b / ( 2 * a );
 auto q = [ & ]( OFValue y ) -> OFValue { return( ( a * y + b ) * y ); };
 OFValue x = - b / ( 2 * a );
 
 if( f_sense == 1 ) {               // maximization
  if( a < 0 ) {                     // with a < 0
   OFValue vxmax;

   // the original problem
   if( var.is_integer() ) {         // on an integer variable
    x = std::max( l , std::min( u , x ) );
    OFValue xm = std::floor( x );
    OFValue vxm = q( xm );
    OFValue xp = std::ceil( x );
    OFValue vxp = q( xp );
    if( vxm > vxp ) { x = xm; vxmax = vxm; }
    else            { x = xp; vxmax = vxp; }
    }
   else {                           // on a continuous variable
    if( x > u )
     x = u;
    else
     if( x < l )
      x = l;

    vxmax = q( x );
    }

   if( f_sol & 1 )
    var.set_value( x );
   f_max_val += vxmax;

   // the opposite problem
   if( ( l == -INF ) || ( u == INF ) )
    f_min_val = -INF;
   else
    f_min_val += std::min( q( l ) , q( u ) );
   }
  else {                            // [maximization] with a > 0
   // the original problem
   if( ( l == -INF ) || ( u == INF ) ) {
    f_max_val = INF;
    if( f_sol & 1 )
     var.set_value( std::max( l , std::min( u , double( 0 ) ) ) );
    }
   else {
    OFValue vl = q( l );
    OFValue vu = q( u );
    f_max_val += std::max( vl , vu );
    if( f_sol & 1 )
     var.set_value( vl > vu ? l : u );
    }

   // the opposite problem
   x = std::min( u , std::max( l , x ) );

   if( var.is_integer() )           // on an integer variable
    f_min_val += std::min( q( std::floor( x ) ) , q( std::ceil( x ) ) );
   else                             // on a continuous variable
    f_min_val += q( x );
   }

  return;  // the quadratic maximization case has been dealt with
  }

 // deal with the quadratic minimization case
 if( a > 0 ) {                     // with a > 0
  OFValue vxmin;

  // the original problem
  if( var.is_integer() ) {         // on an integer variable
   x = std::max( l , std::min( u , x ) );
   OFValue xm = std::floor( x );
   OFValue vxm = q( xm );
   OFValue xp = std::ceil( x );
   OFValue vxp = q( xp );
   if( vxm < vxp ) { x = xm; vxmin = vxm; }
   else            { x = xp; vxmin = vxp; }
   }
  else {                           // on a continuous variable
   if( x > u )
    x = u;
   else
    if( x < l )
     x = l;

   vxmin = q( x );
   }

  if( f_sol & 1 )
   var.set_value( x );
  f_min_val += vxmin;

  // the opposite problem
  if( ( l == -INF ) || ( u == INF ) )
   f_max_val = INF;
  else
   f_max_val += std::max( q( l ) , q( u ) );
  }
 else {                            // [minimization] with a < 0
  // the original problem
  if( ( l == -INF ) || ( u == INF ) ) {
   f_min_val = -INF;
   if( f_sol & 1 )
    var.set_value( std::max( l , std::min( u , double( 0 ) ) ) );
   }
  else {
   OFValue vl = q( l );
   OFValue vu = q( u );
   f_min_val += std::min( vl , vu );
   if( f_sol & 1 )
    var.set_value( vl < vu ? l : u );
   }

  // the opposite problem
  x = std::min( u , std::max( l , x ) );

  if( var.is_integer() )           // on an integer variable
   f_max_val += std::max( q( std::floor( x ) ) , q( std::ceil( x ) ) );
  else                             // on a continuous variable
   f_max_val += q( x );
  }
 }  // end( BoxSolver::sol_variable( a , b ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::sol_variable( ColVariable & var , VarValue l ,
			      VarValue u ,  OFValue b ,
			      OneVarConstraint * cl , OneVarConstraint * cu )
{
 // this is only called when f_sol & 2 == true
 // the problem is
 //
 //    min / max { b x : l <= x <= u }
 //
 // the reduced cost of var is 0 unless otherwise proven, as the dual values
 // of the OneVarConstraint are [see get_var_data()]

 var.set_reduced_cost( 0 );

 if( f_sense == 1 ) {               // maximization
  if( b > 0 ) {                     // with b > 0
   // the original problem
   if( u == INF ) {                 // if the upper bound is +INF
    f_max_val = INF;                // max is unbounded above
    if( f_sol & 1 )
     var.set_value( std::max( l , double( 0 ) ) );
    }
   else {                           // if the upper bound is finite
    if( f_max_val < INF )           // problem not unbounded already
     f_max_val += b * u;            // add the contribution
    if( f_sol & 1 )
     var.set_value( u );            // primal solution
    write_rc( var , b , cu );  // dual solution
    }
   // the opposite problem
   if( l == -INF )                  // if the lower bound is -INF
    f_min_val = -INF;               // min is unbounded below
   else                             // if the lower bound is finite
    if( f_min_val > -INF )          // problem not unbounded already
     f_min_val += b * l;            // add the contribution
   }
  else {                            // [maximization] with b < 0
   // the original problem
   if( l == -INF ) {                // if the lower bound is -INF
    f_max_val = INF;                // max is unbounded above
    if( f_sol & 1 )
     var.set_value( std::min( u , double( 0 ) ) );
    }
   else {                           // if the lower bound is finite
    if( f_max_val < INF )           // problem not unbounded already
     f_max_val += b * l;            // add the contribution
    if( f_sol & 1 )
     var.set_value( l );            // primal solution
    write_rc( var , b , cl );  // dual solution
    }
   // the opposite problem
   if( u == INF )                   // if the upper bound is INF
    f_min_val = -INF;               // min is unbounded below
   else                             // if the upper bound is finite
    if( f_min_val > -INF )          // problem is unbounded already
     f_min_val += b * u;            // add the contribution
   }
  }
 else {                             // minimization
  if( b > 0 ) {                     // with b > 0
   // the original problem
   if( l == -INF ) {                // if the lower bound is -INF
    f_min_val = -INF;               // min is unbounded below
    if( f_sol & 1 )
     var.set_value( std::min( u , double( 0 ) ) );
    }
   else {                           // if the lower bound is finite
    if( f_min_val > -INF )          // problem not unbounded already
     f_min_val += b * l;            // add the contribution
    if( f_sol & 1 )
     var.set_value( l );            // primal solution
    write_rc( var , b , cl );  // dual solution
    }
   // the opposite problem
   if( u == INF )                   // if the upper bound is INF
    f_max_val = INF;                // max is unbounded below
   else                             // if the lower bound is finite
    if( f_max_val < INF )           // problem not unbounded already
     f_max_val += b * u;            // add the contribution
   }
  else {                            // [minimization] with b < 0
   // the original problem
   if( u == INF ) {                 // if the upper bound is INF
    f_min_val = -INF;               // min is unbounded below
    if( f_sol & 1 )
     var.set_value( std::max( l , double( 0 ) ) );
    }
   else {                           // if the upper bound is finite
    if( f_min_val > -INF )          // problem not unbounded already
     f_min_val += b * u;            // add the contribution
    if( f_sol & 1 )
     var.set_value( u );            // primal solution
    write_rc( var , b , cu );  // dual solution
    }
   // the opposite problem
   if( l == -INF )                  // if the lower bound is -INF
    f_max_val = INF;                // max is unbounded above
   else                             // if the lower bound is finite
    if( f_max_val < INF )           // problem is unbounded already
     f_max_val += b * l;            // add the contribution
   }
  }
 }  // end( BoxSolver::sol_variable( b , cl , cu ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::sol_variable( ColVariable & var , VarValue l ,
			      VarValue u , OFValue a , OFValue b ,
			      OneVarConstraint * cl , OneVarConstraint * cu )
{
 // this is only called when f_sol & 2 == true and a != 0
 // the problem is
 //
 //    min / max { a x^2 + b x : l <= x <= u }
 //
 // note that the gradient of the objective is g( x ) = a x + b, while the
 // gradients of the constraints are +1 and -1. when a constraint is "tight"
 // (active and determining the optimal solution), its dual multiplier y >= 0
 // must therefore satisfy the KKT condition
 //
 //    y ( +/- 1 ) + ( a x + b ) = 0
 //
 // with the only delicate choice, as usual, being the sign; the reduced
 // cost of var is 0 unless otherwise proven, as the dual values of the
 // OneVarConstraint are [see get_var_data()]

 var.set_reduced_cost( 0 );

 // the unique stationary point (max or min depending on the sign of a)
 // of a x^2 + b is at x = - b / ( 2 * a );
 auto q = [ & ]( OFValue y ) -> OFValue { return( ( a * y + b ) * y ); };
 OFValue x = - b / ( 2 * a );
 
 if( f_sense == 1 ) {               // maximization
  if( a < 0 ) {                     // with a < 0
   OFValue vxmax;

   // the original problem
   if( var.is_integer() ) {         // on an integer variable
    x = std::max( l , std::min( u , x ) );
    OFValue xm = std::floor( x );
    OFValue vxm = q( xm );
    OFValue xp = std::ceil( x );
    OFValue vxp = q( xp );
    if( vxm > vxp ) { x = xm; vxmax = vxm; }
    else            { x = xp; vxmax = vxp; }
    // note: no dual solution since it's integer
    }
   else {                           // on a continuous variable
    if( x > u ) {
     x = u;
     write_rc( var , 2 * a * x + b , cu );  // dual solution
     }
    else
     if( x < l ) {
      x = l;
      write_rc( var , 2 * a * x + b , cl );  // dual solution
      }

    vxmax = q( x );
    }

   if( f_sol & 1 )
    var.set_value( x );
   f_max_val += vxmax;

   // the opposite problem
   if( ( l == -INF ) || ( u == INF ) )
    f_min_val = -INF;
   else
    f_min_val += std::min( q( l ) , q( u ) );
   }
  else {                            // [maximization] with a > 0
   // the original problem
   // note: no dual solution since it's convex maximization
   if( ( l == -INF ) || ( u == INF ) ) {
    f_max_val = INF;
    if( f_sol & 1 )
     var.set_value( std::max( l , std::min( u , double( 0 ) ) ) );
    }
   else {
    OFValue vl = q( l );
    OFValue vu = q( u );
    f_max_val += std::max( vl , vu );
    if( f_sol & 1 )
     var.set_value( vl > vu ? l : u );
    }

   // the opposite problem
   x = std::min( u , std::max( l , x ) );

   if( var.is_integer() )           // on an integer variable
    f_min_val += std::min( q( std::floor( x ) ) , q( std::ceil( x ) ) );
   else                             // on a continuous variable
    f_min_val += q( x );
   }

  return;  // the quadratic maximization case has been dealt with
  }

 // deal with the quadratic minimization case
 if( a > 0 ) {                     // with a > 0
  OFValue vxmin;

  // the original problem
  if( var.is_integer() ) {         // on an integer variable
   x = std::max( l , std::min( u , x ) );
   OFValue xm = std::floor( x );
   OFValue vxm = q( xm );
   OFValue xp = std::ceil( x );
   OFValue vxp = q( xp );
   if( vxm < vxp ) { x = xm; vxmin = vxm; }
   else            { x = xp; vxmin = vxp; }
   // note: no dual solution since it's integer
   }
  else {                           // on a continuous variable
   if( x > u ) {
    x = u;
    write_rc( var , 2 * a * x + b , cu );  // dual solution
    }
   else
    if( x < l ) {
     x = l;
     write_rc( var , 2 * a * x + b , cl );  // dual solution
     }

   vxmin = q( x );
   }

  if( f_sol & 1 )
   var.set_value( x );
  f_min_val += vxmin;

  // the opposite problem
  if( ( l == -INF ) || ( u == INF ) )
   f_max_val = INF;
  else
   f_max_val += std::max( q( l ) , q( u ) );
  }
 else {                            // [minimization] with a < 0
  // the original problem
  // note: no dual solution since it's concave minimization
  if( ( l == -INF ) || ( u == INF ) ) {
   f_min_val = -INF;
   if( f_sol & 1 )
    var.set_value( std::max( l , std::min( u , double( 0 ) ) ) );
   }
  else {
   OFValue vl = q( l );
   OFValue vu = q( u );
   f_min_val += std::min( vl , vu );
   if( f_sol & 1 )
    var.set_value( vl < vu ? l : u );
   }

  // the opposite problem
  x = std::min( u , std::max( l , x ) );

  if( var.is_integer() )           // on an integer variable
   f_max_val += std::max( q( std::floor( x ) ) , q( std::ceil( x ) ) );
  else                             // on a continuous variable
   f_max_val += q( x );
  }
 }  // end( BoxSolver::sol_variable( a , b , cl , cu ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_variable_bnds( ColVariable & var )
{
 if( ! is_mine( var ) )
  return;

 VarValue l , u;  // lower and upper bound
 get_var_data( var , l , u );

 // now check unfeasibility: if l > u then the whole problem is unfeasible,
 // and it is so for both senses
 if( l > u ) {
  f_state = kInfeasible;
  return;
  }

 // now give the ColVariable a value, if required
 // any finite value is fine, take it "close to 0"
 // the dual solution, if required, is already set to 0, which is OK
 if( f_sol & 1 )
  var.set_value( std::min( u , std::max( l , VarValue( 0 ) ) ) );

 }  // end( BoxSolver::process_variable_bnds )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_variable( ColVariable & var )
{
 OFValue a = 0;   // quadratic term
 OFValue b = 0;   // linear term
 VarValue l , u;  // lower and upper bound

 if( f_sol & 2 ) {  // meanwhile compute the dual solution- - - - - - - - - -
  OneVarConstraint * cl = nullptr;
  OneVarConstraint * cu = nullptr;

  // get all the data about the ColVariable
  get_var_data( var , l , u , a , b , cl , cu );

  // variables not belonging to f_Block are fixed
  if( ! is_mine( var ) ) {
   auto x = var.get_value();
   auto dv = x * ( a * x + b );
   f_max_val += dv;
   f_min_val += dv;
   return;
   }

  // now check unfeasibility: if l > u then the whole problem is unfeasible,
  // and it is so for both senses
  if( l > u ) {
   f_state = kInfeasible;
   return;
   }

  // now perform the minimization / maximization

  if( a == 0 )     // linear case
   if( b == 0 ) {  // linear and trivial: b == 0
    // any finite value is optimal, take it "close to 0"
    // the dual solution is already set to 0, which is OK, and so is the
    // reduced cost of var
    if( f_sol & 1 )
     var.set_value( std::min( u , std::max( l , VarValue( 0 ) ) ) );
    else
     var.set_reduced_cost( 0 );
    }
   else            //  linear but nontrivial: b != 0
    sol_variable( var , l , u , b , cl , cu );
  else             // the quadratic case
   sol_variable( var , l , u , a , b , cl , cu );
  }
 else {             // the dual solution is not required- - - - - - - - - - -
  // get all the data about the ColVariable
  get_var_data( var , l , u , a , b );

  // variables not belonging to f_Block are fixed
  if( ! is_mine( var ) ) {
   auto x = var.get_value();
   auto dv = x * ( a * x + b );
   f_max_val += dv;
   f_min_val += dv;
   return;
   }

  // now check unfeasibility: if l > u then the whole problem is unfeasible,
  // and it is so for both senses
  if( l > u ) {
   f_state = kInfeasible;
   return;
   }

  // now perform the minimization / maximization

  if( a == 0 )     // linear case
   if( b == 0 ) {  // linear and trivial: b == 0
    // any finite value is optimal, take it "close to 0"
    if( f_sol & 1 )
     var.set_value( std::min( u , std::max( l , VarValue( 0 ) ) ) );
    }
   else            // linear but nontrivial: b != 0
    sol_variable( var , l , u , b );
  else             // quadratic case
   sol_variable( var , l , u , a , b );

  }  // end( else( no dual solution )
 }  // end( BoxSolver::process_variable )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_variable_sol( ColVariable & var )
{
 if( ! is_mine( var ) )  // variables not belonging to f_Block are fixed
  return;

 OFValue a = 0;   // quadratic term
 OFValue b = 0;   // linear term
 VarValue l , u;  // lower and upper bound

 // get all the data about the ColVariable
 get_var_data( var , l , u , a , b );

 if( ( a == 0 ) && ( b == 0 ) ) {  // the easy-easy-case: constant obj
  // any finite value is fine, take it "close to 0"
  var.set_value( std::min( u , std::max( l , VarValue( 0 ) ) ) );
  return;
  }

 if( a == 0 )
  process_var_sol( var , l , u , b );
 else
  process_var_sol( var , l , u , a , b );

 }  // end( BoxSolver::process_variable_sol )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_var_sol( ColVariable & var , VarValue l ,
				 VarValue u , OFValue b )
{
 // on an unbounded variable any feasible value is given, "close to 0", as
 // compute() does: the problem is then kUnbounded, which is when a solution
 // is still there [see has_var_solution()]
 if( f_sense == 1 ) {               // maximization
  if( b > 0 )                       // with b > 0
   var.set_value( u == INF ? std::max( l , VarValue( 0 ) ) : u );
  else                              // [maximization] with b < 0
   var.set_value( l == -INF ? std::min( u , VarValue( 0 ) ) : l );
  return;
  }

 // minimization
 if( b > 0 )                       // with b > 0
  var.set_value( l == -INF ? std::min( u , VarValue( 0 ) ) : l );
 else                              // [minimization] with b < 0
  var.set_value( u == INF ? std::max( l , VarValue( 0 ) ) : u );
 }  // end( BoxSolver::process_var_sol( b ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_var_sol( ColVariable & var , VarValue l , VarValue u ,
				 OFValue a , OFValue b )
{
 // the unique stationary point (max or min depending on the sign of a)
 // of a x^2 + b is at x = - b / ( 2 * a );
 auto q = [ & ]( OFValue y ) -> OFValue { return( ( a * y + b ) * y ); };
 
 if( f_sense == 1 ) {               // maximization
  if( a < 0 ) {                     // with a < 0
   OFValue x = std::max( l , std::min( u , - b / ( 2 * a ) ) );
 
   if( var.is_integer() ) {         // on an integer variable
    OFValue xm = std::floor( x );
    OFValue xp = std::ceil( x );
    if( q( xm ) > q( xp ) )
     x = xm;
    else
     x = xp;
    }

   var.set_value( x );
   }
  else {                            // [maximization] with a > 0
   if( ( l == -INF ) || ( u == INF ) )  // unbounded: any feasible value
    var.set_value( std::max( l , std::min( u , VarValue( 0 ) ) ) );
   else
    var.set_value( q( l ) > q( u ) ? l : u );
   }

  return;  // the quadratic maximization case has been dealt with
  }

 // deal with the quadratic minimization case
 if( a > 0 ) {                     // with a > 0
  OFValue x = std::max( l , std::min( u , - b / ( 2 * a ) ) );
 
  if( var.is_integer() ) {         // on an integer variable
   OFValue xm = std::floor( x );
   OFValue xp = std::ceil( x );
   if( q( xm ) < q( xp ) )
    x = xm;
   else
    x = xp;
   }

  var.set_value( x );
  }
 else {                            // [minimization] with a < 0
  if( ( l == -INF ) || ( u == INF ) )  // unbounded: any feasible value
   var.set_value( std::max( l , std::min( u , VarValue( 0 ) ) ) );
  else
   var.set_value( q( l ) < q( u ) ? l : u );
  }
 }  // end( BoxSolver::process_var_sol( a , b ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_variable_dir( ColVariable & var )
{
 if( ! is_mine( var ) )  // variables not belonging to f_Block are fixed
  return;

 OFValue a = 0;   // quadratic term
 OFValue b = 0;   // linear term
 VarValue l , u;  // lower and upper bound

 // get all the data about the ColVariable
 get_var_data( var , l , u , a , b );

 if( a == 0 )
  if( b == 0 )
   var.set_value( 0 );
  else
   process_var_dir_l( var , l , u , b );
 else
  process_var_dir_q( var , l , u , a );

 }  // end( BoxSolver::process_variable_dir )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_var_dir_l( ColVariable & var , VarValue l ,
				   VarValue u , OFValue b )
{
 if( f_sense == 1 )                 // maximization
  if( b > 0 )                       // with b > 0 
   var.set_value( u == INF ? 1 : 0 ); 
  else                              // with b < 0
   var.set_value( l == -INF ? -1 : 0 );
 else                              // minimization
  if( b > 0 )                      // with b > 0
   var.set_value( l == -INF ? -1 : 0 );
  else                              // with b < 0
   var.set_value( u == INF ? 1 : 0 ); 

 }  // end( BoxSolver::process_var_dir_l )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_var_dir_q( ColVariable & var , VarValue l ,
				   VarValue u , OFValue a  )
{
 if( ( ( f_sense == 1 ) && ( a < 0 ) ) ||
     ( ( f_sense == 0 ) && ( a > 0 ) ) )
  var.set_value( 0 );
 else
  var.set_value( u == INF ? 1 : ( l == -INF ? -1 : 0 ) );

 }  // end( BoxSolver::process_var_dir_q )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_variable_dual( ColVariable & var )
{
 if( ! is_mine( var ) )  // variables not belonging to f_Block are fixed
  return;

 OFValue a = 0;   // quadratic term
 OFValue b = 0;   // linear term
 VarValue l , u;  // lower and upper bound
 OneVarConstraint * cl = nullptr;  // constraint of active lower bound
 OneVarConstraint * cu = nullptr;  // constraint of active upper bound

 // get all the data about the ColVariable
 get_var_data( var , l , u , a , b , cl , cu );

 // the easy-easy-case of a constant objective, and the quadratic one of an
 // integer variable, which has no dual: the dual values of the
 // OneVarConstraint are already set to 0, and so is the reduced cost of
 // var. a linear objective on a box with integer extremes has integer
 // optimal solutions, hence the dual values of the continuous relaxation
 // are exact also for an integer variable, as in compute()
 if( ( ( a == 0 ) && ( b == 0 ) ) || ( ( a != 0 ) && var.is_integer() ) ) {
  var.set_reduced_cost( 0 );
  return;
  }

 if( a == 0 )
  process_var_dual( var , l , u , b , cl , cu );
 else
  process_var_dual( var , l , u , a , b , cl , cu );

 }  // end( BoxSolver::process_variable_dual )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_var_dual( ColVariable & var ,
				  VarValue l , VarValue u , OFValue b ,
				  OneVarConstraint * cl ,
				  OneVarConstraint * cu )
{
 // a bound that is not tight at the optimum has dual value 0, and so have
 // both when the cost is 0, and so has the reduced cost of var: the tight
 // one, if any, is written below
 if( cl )
  cl->set_dual( 0 );
 if( cu )
  cu->set_dual( 0 );
 var.set_reduced_cost( 0 );
 if( b == 0 )
  return;

 if( f_sense == 1 ) {               // maximization
  if( b > 0 ) {                     // with b > 0
   if( u == INF )                   // if the upper bound is +INF
    throw( std::invalid_argument(
	       "BoxSolver::get_dual_solution: unexpected unboundedness" ) );
   write_rc( var , b , cu );  // dual solution
   }
  else {                            // [maximization] with b < 0
   if( l == -INF )                  // if the lower bound is -INF
    throw( std::invalid_argument(
	       "BoxSolver::get_dual_solution: unexpected unboundedness" ) );
   write_rc( var , b , cl );  // dual solution
   }
  return;  // the linear maximization case has been dealt with
  }

 // minimization
 if( b > 0 ) {                     // with b > 0
  if( l == -INF )                  // if the lower bound is -INF
   throw( std::invalid_argument(
	       "BoxSolver::get_dual_solution: unexpected unboundedness" ) );
  write_rc( var , b , cl );  // dual solution
  }
 else {                            // [minimization] with b < 0
  if( u == INF )                   // if the upper bound is INF
   throw( std::invalid_argument(
	       "BoxSolver::get_dual_solution: unexpected unboundedness" ) );
  write_rc( var , b , cu );  // dual solution
  }
 }  // end( BoxSolver::process_var_dual( b ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::process_var_dual( ColVariable & var ,
				  VarValue l , VarValue u ,
				  OFValue a , OFValue b ,
				  OneVarConstraint * cl ,
				  OneVarConstraint * cu  )
{
 // the unique stationary point (max or min depending on the sign of a)
 // of a x^2 + b is at x = - b / ( 2 * a );
 OFValue x = - b / ( 2 * a );
 
 // a bound that is not tight at the optimum has dual value 0: in the convex
 // cases below both are set so, and the tight one, if any, is written after,
 // while in the other ones nothing is; the reduced cost of var is 0 in all
 auto zero_duals = [ & ]() {
  if( cl )
   cl->set_dual( 0 );
  if( cu )
   cu->set_dual( 0 );
  };
 var.set_reduced_cost( 0 );

 if( f_sense == 1 ) {               // maximization
  if( a < 0 ) {                     // with a < 0
    zero_duals();
    if( x > u ) {
     x = u;
     write_rc( var , 2 * a * x + b , cu );  // dual solution
     }
    else
     if( x < l ) {
      x = l;
      write_rc( var , 2 * a * x + b , cl );  // dual solution
      }
   }

  // oherwise no dual solution since it's convex maximization
  return;  // the quadratic maximization case has been dealt with
  }

 // deal with the quadratic minimization case
 if( a > 0 ) {                        // with a > 0
  zero_duals();
  if( x > u ) {
   x = u;
   write_rc( var , 2 * a * x + b , cu );  // dual solution
   }
  else
   if( x < l ) {
    x = l;
    write_rc( var , 2 * a * x + b , cl );  // dual solution
    }
  }

 // else no dual solution since it's concave minimization

 }  // end( BoxSolver::process_var_dual( a , b ) )

/*--------------------------------------------------------------------------*/

void BoxSolver::write_rc( ColVariable & var , OFValue d ,
			  OneVarConstraint * c )
{
 // the OneVarConstraint whose side is the active bound takes the reduced
 // cost [see get_var_data()]; if there is none the bound is implied by the
 // type of var, or it is the value at which var is fixed, and the reduced
 // cost goes in var, if it has a place there [see
 // ColVariable::set_reduced_cost()]
 if( c )
  c->set_dual( - d );
 else
  var.set_reduced_cost( d , f_sense == 0 );
 }

/*--------------------------------------------------------------------------*/
/*----------------------- End File BoxSolver.cpp ---------------------------*/
/*--------------------------------------------------------------------------*/
