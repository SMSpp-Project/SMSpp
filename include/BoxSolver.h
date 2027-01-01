/*--------------------------------------------------------------------------*/
/*-------------------------- File BoxSolver.h ------------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the BoxSolver class, which implements a CDASolver for
 * problems (or relaxations thereof) with an extremely simple structure:
 * only bound (box) Constraint on the ColVariable and a separable Objective
 * (a FRealObjective with either a LinearFunction or a DQuadFunction inside).
 * This only rarely is a significant problem in itself (although it may
 * indeed appear in the context of relaxation methods where everything else
 * has been relaxed), but it can be used to quickly obtain (hopefully,
 * finite) bounds on the optimal value of more complex problems that may be
 * useful during algorithmic approaches. For this reason, BoxSolver has an
 * uncommon "lax" attitude w.r.t. all the Constraint in the Block that are
 * not box ones: rather than protesting for their existance and refusing to
 * load, it plainly ignores them. This means that the computed optimal value
 * possibly is a(n hopefully finite) valid bound (lower or upper, according
 * to the sense of the original Objective) on the true optimal value. Yet,
 * this bound is obtained quickly.
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Antonio Frangioni
 */
/*--------------------------------------------------------------------------*/
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __BoxSolver
 #define __BoxSolver  /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "Block.h"

#include "CDASolver.h"

#include "ColVariable.h"

#include <unordered_map>
#include <utility>
#include <vector>

/*--------------------------------------------------------------------------*/
/*----------------------------- NAMESPACE ----------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
 class Function;          // forward declaration of Function

 class OneVarConstraint;  // forward declaration of OneVarConstraint

/*--------------------------------------------------------------------------*/
/*-------------------------- CLASS BoxSolver -------------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// Solver for "extremely simple" Block, or relaxations thereof
/** The BoxSolver class implements the CDASolver interface for problems (or
 * relaxations of problems) with an extremely simple structure:
 *
 * - only ColVariable
 *
 * - only bound (box) Constraint on the ColVariable, i.e., either those that
 *   are "inherent" in the ColVariable or :OneVarConstraint;
 *
 * - a separable Objective, i.e., a FRealObjective with either a
 *   LinearFunction or a DQuadFunction inside, not a QuadFunction, which
 *   std::invalid_argument refuses since its off-diagonal terms are not
 *   separable.
 *
 * This only rarely is a significant problem in itself (although it may
 * indeed appear in the context of relaxation methods where everything else
 * has been relaxed), but it can be used to quickly obtain (hopefully,
 * finite) bounds on the optimal value of more complex problems that may be
 * useful during algorithmic approaches. For this reason, BoxSolver has an
 * uncommon "lax" attitude w.r.t. all the Constraint in the Block that are
 * not box ones: rather than protesting for their existance and refusing to
 * load, it plainly ignores them. This means that the computed optimal value
 * possibly is a(n hopefully finite) valid bound (lower or upper, according
 * to the sense of the original Objective) on the true optimal value. Yet,
 * this bound is obtained quickly.
 *
 * In fact, for the problems solved by BoxSolver have the very uncommon
 * property that it is basically as costly to compute either the min or the
 * max of the Objective, and to compute *both* the min and the max. So, this
 * is what BoxSolver does: each time compute() is called, it computes and
 * makes it available both the minimum and the maximum of the objective,
 * (almost) regardless to what the original sense was.
 *
 * Note that, albeit very simple due to separability, the problem is not
 * necessarily convex: the ColVariable may have integrality constraints, and
 * a quadratic function is not equivalent to minimize or maximise as it is a
 * linear one. Thus, while BoxSolver derives from CDASolver,
 *
 *    IT WILL ONLY REPORT DUAL SOLUTIONS FOR THOSE ColVariable WHOSE
 *    OPTIMIZATION LEADS TO EXACT DUALITY (a linear objective, whose
 *    optimum over a box with integer extremes is integer, or the
 *    minimization of a convex / maximization of a concave quadratic one
 *    on a continuous ColVariable).
 *
 * The reduced cost of a ColVariable goes in the OneVarConstraint whose side
 * is the active bound, as the opposite of its dual value, if there is one;
 * otherwise the active bound is one of the "built-in" bounds of the
 * ColVariable (the OneVarConstraint being looser, or not being there at
 * all), and the reduced cost goes in the ColVariable itself [see
 * ColVariable::set_reduced_cost()]. It is only lost when the ColVariable is
 * fixed at a value that is not one of its "built-in" bounds and no
 * OneVarConstraint has that value as its side. */

class BoxSolver : public CDASolver
{
/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

public:

/*--------------------------------------------------------------------------*/
/*---------------------------- PUBLIC TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Public Types
    @{ */

 /// public enum "extending" int_par_type_CDAS to BoxSolver

 enum int_par_type_BoxS {
  intPDSol = intLastParCDAS ,   ///< what is computed besides the bound
  /**< Bit-wise: bit 0 writes the primal solution, bit 1 the dual values of
   * the OneVarConstraint, bit 2 zero dual values for all the other
   * Constraint, during compute(); default 0 [see set_sol()]. */

  intLastParBoxS    ///< first allowed parameter value for derived classes
                    /**< convenience value for easily allow derived classes
                     * to further extend the set of types of return codes */
  };

/*--------------------------------------------------------------------------*/
/*----------------- CONSTRUCTING AND DESTRUCTING BoxSolver -----------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructing and destructing BoxSolver
 *  @{ */

 /// empty constructor

 BoxSolver( void ) : CDASolver() , f_sol( 0 ) , f_sol_comp( 0 ) ,
  f_state( kUnEval ) , f_max_val( - Inf< OFValue >() ) ,
  f_min_val( Inf< OFValue >() ) , f_feas( false ) , f_sense( -1 ) ,
  f_altobj( nullptr ) {}

/*--------------------------------------------------------------------------*/
 /// destructor: it really does nothing since v_mod is empty

 virtual ~BoxSolver() {}

/** @} ---------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Other initializations
 *  @{ */

 void set_Block( Block * block ) override;

/*--------------------------------------------------------------------------*/
 /// set an alternative Function as the (unique) Objective of the problem
 /** This method instructs BoxSolver to temporarily ignore all the Objective
  * in the Block and rather do its computation using the provided Function as
  * if it were the only Objective. Currently, the only accepted Function are
  *
  * - LinearFunction
  *
  * - DQuadFunction (not a QuadFunction, which is not separable)
  *
  * Note that since all the other Objective are disregarded, each Variable in
  * the Block that is not active un \p newf does not contribute to the
  * computation of the optimal values and solutions.
  *
  * By passing nullptr the BoxSolver is instructed to return considering the
  * Objective in the Block (and all its sub-Block, recursively). */

 void set_Objective_Function( Function * newf ) {
  if( newf != f_altobj ) {
   f_altobj = newf;
   f_state = kUnEval;
   }
  }

/*--------------------------------------------------------------------------*/
 using CDASolver::set_par;  // restore the hidden overloaded methods
 using CDASolver::get_int_par;

 /// set the (unique) integer parameter of BoxSolver, see set_sol()

 void set_par( idx_type par , int value ) override {
  if( par == intPDSol ) {
   set_sol( char( value ) );
   return;
   }
  CDASolver::set_par( par , value );
  }

/*--------------------------------------------------------------------------*/
 /// set what is computed (primal/dual solution)
 /** Decides what is computed besides the optimal value: the primal and/or
  * dual solution.
  *
  * Since computing solutions has the same cost as producing the bound(s), it
  * is better done inside compute(); in this case the optimal primal and / or
  * dual solution is immediately written in the ColVariable / dual values of
  * the :OneVarConstraint.
  *
  * @param sol is a char, coded bit-wise, that decides what is computed:
  *
  *        - bit 0: the primal solution is produced
  *
  *        - bit 1: the reduced costs are produced, in the dual values of
  *          the OneVarConstraint and in the ColVariable (this is the only
  *          "real" part, since only the bounds are really taken into
  *          account during optimization)
  *
  *        - bit 2: the dual solution of all the other FRowConstraint is
  *          "produced", in the sense that it is set to 0 (to reflect the
  *          fact that the other constraint have been relaxed), and so is
  *          that of every VectorConeConstraint, its k values set to zero
  *          [see VectorConeConstraint::set_dual()]
  *
  * If one of the "inherent" bounds of a ColVariable has a nonzero dual
  * value but there is no :OneVarConstraint with the same bound, the reduced
  * cost is stored in the ColVariable [see ColVariable::set_reduced_cost()],
  * which moves its value on that bound; since ColVariable::set_value()
  * cancels it, get_var_solution() called after get_dual_solution() does
  * too, hence the primal solution is asked for first.
  *
  * However, doing this is a "minor" breach of the CDASolver interface, in
  * that primal / dual solutions should ony be written when
  * get_var_solution() and get_dual_solution() are called. This is why the
  * default is 0. If the primal / dual solution has not been written during
  * compute() it can still be required "normally" by calling
  * get_var_solution() / get_dual_solution() as per the normal interface.
  * This has roughly the same cost as solving the problem in the first place,
  * but there you go (anyway the cost cannot reasonably be painted as
  * "large"). */

 void set_sol( char sol = 0 ) { f_sol = sol & 7; }

/** @} ---------------------------------------------------------------------*/
/*--------------------- METHODS FOR SOLVING THE MODEL ----------------------*/
/*--------------------------------------------------------------------------*/
/** @name Solving the model encoded by the current Block
 *  @{ */

 /// solve the model encoded in the Block
 /** BoxSolver not only solves the model encoded in the Block (or a
  * relaxation thereof if there are other Constraint save the "box" ones),
  * but at the same time computes the maximum and the minimum of the
  * Objective over the feasible region. Of course the two can be infinite.
  * Also, compute() immediately writes the primal/dual optimal solution in
  * the ColVariable / dual values of the :OneVarConstraint, if so
  * instructed [see set_sol()]. Hence, the Block is lock()-ed for the
  * whole call, unless the identity of the Solver owns it already [see
  * Block::is_owned_by()]: kBlockLocked is returned if it cannot be. */

 int compute( bool changedvars = true ) override;

/*--------------------------------------------------------------------------*/
 /// BoxSolver sees no Constraint outside of a Block but its bounds, hence
 /// the constraints weights [see Block::set_constraints_weight()] change
 /// nothing of its problem

 [[nodiscard]] bool handles_constraints_weight( void ) const override {
  return( true );
  }

/** @} ---------------------------------------------------------------------*/
/*---------------------- METHODS FOR READING RESULTS -----------------------*/
/*--------------------------------------------------------------------------*/

 [[nodiscard]] OFValue get_lb( void ) override {
  if( f_state == kUnEval )
   throw( std::logic_error( "BoxSolver: compute() not called" ) );

  return( f_sense == 1 ? f_max_val : f_min_val );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] OFValue get_ub( void ) override {
  if( f_state == kUnEval )
   throw( std::logic_error( "BoxSolver: compute() not called" ) );

  return( f_sense == 1 ? f_max_val : f_min_val );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] bool has_var_solution( void ) override {
  return( ( f_state == kOK ) || ( f_state == kUnbounded ) );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 [[nodiscard]] bool has_dual_solution( void ) override {
  return( ( f_state == kOK ) || ( f_state == kInfeasible ) );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] OFValue get_var_value( void ) override {
  if( f_state == kUnEval )
   throw( std::logic_error( "BoxSolver: compute() not called" ) );

  return( f_sense == 1 ? f_max_val : f_min_val );
  }

/*--------------------------------------------------------------------------*/

 void get_var_solution( Configuration *solc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 void get_dual_solution( Configuration *solc = nullptr ) override;

/*--------------------------------------------------------------------------*/

 [[nodiscard]] bool has_var_direction( void ) override {
  return( f_state == kUnbounded );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 /// one day perhaps we will implement it

 [[nodiscard]] bool has_dual_direction( void ) override {
  return( f_state == kInfeasible );
  }

----------------------------------------------------------------------------*/

 void get_var_direction( Configuration * dirc = nullptr ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - ---
 /// one day perhaps we will implement it

 void get_dual_direction( Configuration * dirc = nullptr ) override;

----------------------------------------------------------------------------*/
 /// return the "opposite" bound w.r.t. get_var_value()
 /** While get_var_value() returns the value corresponding to the optimization
  * with the sense specified by the Objective, get_opposite_value() returns
  * the value corresponding to the optimization with the opposite sense. */

 OFValue get_opposite_value( void ) const {
  if( f_state == kUnEval )
   throw( std::logic_error( "BoxSolver: compute() not called" ) );

  return( f_sense == 0 ? f_max_val : f_min_val );
  }

/*--------------------------------------------------------------------------*/
 /// the box of a ColVariable in a Block
 /** Returns in l and u the tightest bounds on var that the Block blck, or
  * any of its sub-Block (recursively), says: those of var itself [see
  * ColVariable::get_lb() and ColVariable::get_ub()], or its value if var is
  * fixed, intersected with those of every OneVarConstraint on var that
  * belongs to blck and is not relaxed, the extremes made integer if var is
  * and integer is true. The set of the values that var takes in the
  * feasible solutions of blck is contained in [ l , u ], which is empty
  * (l > u) if the bounds contradict each other; with integer false, so is
  * the set of those it takes in the feasible solutions of the continuous
  * relaxation of blck, which is what an inner Solver may solve. With
  * zero_duals, the dual value of every
  * OneVarConstraint on var that belongs to blck is set to 0. This is what
  * BoxSolver reads of each ColVariable, and anyone else can read the same,
  * e.g., to bound how much a linear Objective of blck can change when its
  * coefficients do. */

 static void get_box( ColVariable & var , Block * blck ,
		      ColVariable::VarValue & l , ColVariable::VarValue & u ,
		      bool zero_duals = false , bool integer = true );

/** @} ---------------------------------------------------------------------*/
/*------------------- METHODS FOR HANDLING THE PARAMETERS ------------------*/
/*--------------------------------------------------------------------------*/
/** @name Handling the parameters of the Solver
 *  @{ */

 /// returns the current value controlling what is computed

 [[nodiscard]] char get_sol( void ) const { return( f_sol ); }

/*--------------------------------------------------------------------------*/


 [[nodiscard]] idx_type get_num_int_par( void ) const override {
  return( CDASolver::get_num_int_par() + 1 );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] int get_dflt_int_par( idx_type par ) const override {
  return( par == intPDSol ? 0 : CDASolver::get_dflt_int_par( par ) );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] int get_int_par( idx_type par ) const override {
  return( par == intPDSol ? f_sol : CDASolver::get_int_par( par ) );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] idx_type int_par_str2idx( const std::string & name )
  const override {
  return( name == "intPDSol" ? intPDSol
	                     : CDASolver::int_par_str2idx( name ) );
  }

/*--------------------------------------------------------------------------*/

 [[nodiscard]] const std::string & int_par_idx2str( idx_type idx )
  const override {
  static std::string _parnm( "intPDSol" );
  return( idx == intPDSol ? _parnm : CDASolver::int_par_idx2str( idx ) );
  }

/** @} ---------------------------------------------------------------------*/
/*------------- METHODS FOR ADDING / REMOVING / CHANGING DATA --------------*/
/*--------------------------------------------------------------------------*/
/** @name Changing the data of the model
 *  @{ */

 void add_Modification( sp_Mod & mod ) override;

/*--------------------------------------------------------------------------*/
/*--------------------- PRIVATE PART OF THE CLASS --------------------------*/
/*--------------------------------------------------------------------------*/

 private:

/*--------------------------------------------------------------------------*/
/*-------------------------- PRIVATE METHODS -------------------------------*/
/*--------------------------------------------------------------------------*/

 void check_sense( Block * blck );

/*--------------------------------------------------------------------------*/

 void reset( void ) { f_state = kUnEval; }

 void resetf( void ) { reset(); f_feas = false; }

/*--------------------------------------------------------------------------*/
 // the position of var among the active Variable of the Function f of an
 // Objective, as f->is_active( var ) gives it, in O( log n ) time

 Block::Index obj_pos( Function * f , const Variable * var );

/*--------------------------------------------------------------------------*/
 // returns true if var belongs to f_Block

 bool is_mine( ColVariable & var ) {
  for( auto bk = var.get_Block() ; bk ; bk = bk->get_f_Block() )
   if( bk == f_Block )
    return( true );

  return( false );
  }

/*--------------------------------------------------------------------------*/

 using VarValue = ColVariable::VarValue;

 /// get the bounds l and u of var
 void get_var_data( ColVariable & var , VarValue & l , VarValue & u );

 /// get the bounds l and u and the coefficients a and b of var
 void get_var_data( ColVariable & var , VarValue & l , VarValue & u ,
		    OFValue & a , OFValue & b );

 /// get the bounds l and u and their pointers of var
 void get_var_data( ColVariable & var , VarValue & l , VarValue & u ,
		    OneVarConstraint * & cl , OneVarConstraint * & cu );

 /// get the bounds l and u, their pointers and the coefficients a and b of var
 void get_var_data( ColVariable & var , VarValue & l , VarValue & u ,
		    OFValue & a , OFValue & b ,
		    OneVarConstraint * & cl , OneVarConstraint * & cu );

 /// solve a "linear" variable
 void sol_variable( ColVariable & var , VarValue l , VarValue u ,
		    OFValue b );

 /// solve a "quadratic" variable
 void sol_variable( ColVariable & var , VarValue l , VarValue u ,
		    OFValue a , OFValue b );

 /// solve a "linear" variable with bounds pointers
 void sol_variable( ColVariable & var , VarValue l , VarValue u ,
		    OFValue b ,
		    OneVarConstraint * cl , OneVarConstraint * cu );

 /// solve a "quadratic" variable with bounds pointers
 void sol_variable( ColVariable & var , VarValue l , VarValue u ,
		    OFValue a , OFValue b ,
		    OneVarConstraint * cl , OneVarConstraint * cu );

 /// just set any finite value to var, if any
 void process_variable_bnds( ColVariable & var );

 /// solve var getting all of its data
 void process_variable( ColVariable & var );

 /// produce a primal scolution for var getting all of its data
 void process_variable_sol( ColVariable & var );

 /// produce a primal solution to a  "linear" variable
 void process_var_sol( ColVariable & var , VarValue l , VarValue u ,
		       OFValue b );

 /// produce a primal solution to a  "quadratic" variable
 void process_var_sol( ColVariable & var , VarValue l , VarValue u ,
		       OFValue a , OFValue b );

 /// produce a primal direction for var getting all of its data
 void process_variable_dir( ColVariable & var );

 /// produce a primal direction to a  "linear" variable
 void process_var_dir_l( ColVariable & var , VarValue l , VarValue u ,
			 OFValue b );

 /// produce a primal direction to a  "quadratic" variable
 void process_var_dir_q( ColVariable & var , VarValue l , VarValue u ,
			 OFValue a );

 /// produce a dual scolution for var getting all of its data
 void process_variable_dual( ColVariable & var );

 /// write the reduced cost d of var: - d in c if any, else in var itself
 void write_rc( ColVariable & var , OFValue d , OneVarConstraint * c );

 /// produce a dual solution to a  "linear" variable
 void process_var_dual( ColVariable & var , VarValue l , VarValue u ,
			OFValue b ,
			OneVarConstraint * cl , OneVarConstraint * cu );

 /// produce a dual solution to a  "quadratic" variable
 void process_var_dual( ColVariable & var , VarValue l , VarValue u ,
			OFValue a , OFValue b ,
			OneVarConstraint * cl , OneVarConstraint * cu );

/*--------------------------------------------------------------------------*/
/*--------------------------- PRIVATE FIELDS -------------------------------*/
/*--------------------------------------------------------------------------*/

 char f_sol;        ///< whether the primal and/or dual solution is computed

 char f_sol_comp;   ///< the value of f_sol in the last call to compute()

 int f_state;       ///< the return status

 OFValue f_max_val;    ///< maximum of the Objective over the box

 OFValue f_min_val;    ///< minimum of the Objective over the box

 bool f_feas;       ///< if a feasible solution exists (and is loaded)

 signed char f_sense;
 ///< 1 if the Objective is max, 0 if it is min, -1 if it has to be computed

 Function * f_altobj;  ///< a possible alternative Function for the Objective

 Vec_Block f_desc;     ///< the Block and all its sub-Block, recursively

 std::unordered_map< const Block * , double > f_desc_w;
 ///< the weight of the Objective [see Block::set_objective_weight()] of the
 ///< Block in f_desc whose weight in f_Block is not 1, i.e., the product of
 ///< the weights from it up to f_Block, the latter excluded

 /// the weight in f_Block of the Objective obj, 1 if it is not in f_desc_w
 double objective_weight( const Objective * obj ) const;
 std::unordered_map<
   const Function * ,
   std::vector< std::pair< const Variable * , Block::Index > > >
   f_obj_pos;
 ///< the position of each active Variable of the
 ///< Function of an Objective [see obj_pos()]

/*--------------------------------------------------------------------------*/

 SMSpp_insert_in_factory_h;

/*--------------------------------------------------------------------------*/

 };   // end( class BoxSolver )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* BoxSolver.h included */

/*--------------------------------------------------------------------------*/
/*------------------------- End File BoxSolver.h ---------------------------*/
/*--------------------------------------------------------------------------*/
