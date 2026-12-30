/*--------------------------------------------------------------------------*/
/*------------------------ File AbstractBlock.h ----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the class AbstractBlock, which implements the Block
 * concept in two relevant cases:
 *
 * 1) THE Block ONLY HAVE THE ABSTRACT REPRESENTATION, WHICH IS EXTERNALLY
 *    PROVIDED, I.E., IT IS PROGRAMMATICALLY CONSTRUCTED BY SOME PIECE OF
 *    CODE OUTSIDE THE Block ITSELF.
 *
 *    This means that a lot of Block mechanisms do not apply, but on the
 *    other hand a few mechanisms that are usually thought to be implemented
 *    by derived classes, and therefore are protected, need to be made
 *    public.
 *
 * 2) THE Block HAS "PARTLY" A SPECIFIC STRUCTURE, BUT THEN A (MORE OR LESS)
 *    ARBITRARY SET OF Variable AND Constraint CAN BE ADDED WITH BASICALLY
 *    ANY STRUCTURE.
 *
 *    The idea is that any such Block can then be implemented into a derived
 *    class PartiallyStructuredBlock : AbstractBlock, where the derived class
 *    manages the "specific structure" part and AbstractBlock the "arbitrary"
 *    one. For this purpose, AbstractBlock has a few methods that allow
 *    derived classes to "reserve for themselves a part of the abstract
 *    representation", ensuring that AbstractBlock will not mess up with it
 *    (but, on the other hand, completely making the derived class' job to
 *    handle all its aspects).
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

#ifndef __AbstractBlock
 #define __AbstractBlock
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <list>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>

#include "Block.h"

#include "LinearFunction.h"

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
 class ColVariable;     // forward declaration, only pointers are needed here

 class RowConstraint;   // forward declaration, only pointers are needed here

 class FRowConstraint;  // forward declaration, only pointers are needed here

 class Function;        // forward declaration, only pointers are needed here

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS AbstractBlock ----------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// implementation of the Block concept for the "purely abstract" case
/** The class AbstractBlock implements the Block concept for the case for 
 * two relevant cases:
 *
 * 1) THE Block ONLY HAVE THE ABSTRACT REPRESENTATION, WHICH IS EXTERNALLY
 *    PROVIDED, I.E., IT IS PROGRAMMATICALLY CONSTRUCTED BY SOME PIECE OF
 *    CODE OUTSIDE THE Block ITSELF.
 *
 *    This means that a lot of Block mechanisms do not apply, but on the
 *    other hand a few mechanisms that are usually thought to be implemented
 *    by derived classes, and therefore are protected, need to be made
 *    public.
 *
 * 2) THE Block HAS "PARTLY" A SPECIFIC STRUCTURE, BUT THEN A (MORE OR LESS)
 *    ARBITRARY SET OF Variable AND Constraint CAN BE ADDED WITH BASICALLY
 *    ANY STRUCTURE.
 *
 *    The idea is that any such Block can then be implemented into a derived
 *    class PartiallyStructuredBlock : AbstractBlock, where the derived class
 *    manages the "specific structure" part and AbstractBlock the "arbitrary"
 *    one. For this purpose, AbstractBlock has a few methods that allow
 *    derived classes to "reserve for themselves a part of the abstract
 *    representation", ensuring that AbstractBlock will not mess up with it
 *    (but, on the other hand, completely making the derived class' job to
 *    handle all its aspects).
 *
 * The current implementation of AbstractBlock requires (for the "arbitrary"
 * part, as any specific part need necessarily be handled by a derived class):
 *
 * - all Variable to be ColVariable;
 *
 * - all Constraint to be either FRowConstraint or (any concrete class
 *   derived from the abstract) OneVarConstraint;
 *
 * - the Objective to be a FRealObjective.
 *
 * These are to be constructed outside and passed to the object via the
 * corresponding add_[static/dynamic]_[constraint/variable]() methods, that
 * for this reason *are made public* (while they are protected in the base
 * Block class), together with the other ones for handling the corresponding
 * data structures. Similarly, AbstractBlock allows unfettered access to the
 * list of inner Block by returning a non-const reference to the
 * corresponding vector of pointers (unlike Block). Of course, changes in
 * the size of these vectors are *not* supposed to happen "in flight", i.e.,
 * when there is any Solver attached to the AbstractBlock, but only during
 * the initial construction phase. Yet, during the destructor of
 * AbstractBlock, the corresponding Variable / Constraint / Objective have
 * to be destroyed. This is done through their groups, each of which has
 * been told how to dispose of its container when it was registered, so
 * that the destructor need not know the type of any of them.
 *
 * Note that, conversely, add_dynamic_constraint*s*() and
 * add_dynamic_variable*s*() (the methods for adding/removing stuff from an
 * existing list, rather than for creating a new group of constraint, which
 * in the dynamic case entails one or more lists), are already public in the
 * base class. While "concrete" Block may want to redefine them, the
 * implementations in the base class do all that is needed here.
 *
 * In AbstractBlock, *the abstract representation is the physical
 * representation*: there is no other reference to the Variable/Constraint
 * save that in those data structures. Hence, the destructor of AbstractBlock
 * (unlike that of Block) takes care of (clear()-ing first, and) destroying
 * (then) all the "abstract" Constraint/Variable whose groups have been told
 * how to dispose of their container [see BaseGroup::set_storage_deleter()],
 * and the Objective if it made it itself [see f_own_obj]. A container given
 * to add_static_variable() and its siblings with no deleter, and an
 * Objective given to set_objective(), belong to whoever made them, who
 * deletes them, the Objective after the AbstractBlock has clear()-ed it.
 * Similarly, the pointers to the inner Block in the v_Block vector are
 * likely the only live references to these Block, and therefore they are
 * destroyed in the AbstractBlock destructor.
 *
 * Among other things, AbstractBlock can be a useful target for the
 * construction of some R3Block for some "concrete" Block, and when its
 * abstract representation is a Linear Program it gives the LP dual of it as
 * an R3 Block of its own [see get_R3_Block()].
 *
 * However, AbstractBlock also has a mechanism that allows to indicate that
 * some static/dynamic Variable/Constraint, inner Block, and the (only)
 * Objective, are "reserved for the derived class use". The "reserved" ones
 * are the first groups/inner Block, and therefore they are specified by the
 * following 6 protected fields
 *
 * - f_1st_stat_var: the first groups of static Variable;
 *
 * - f_1st_dyn_var: the first groups of dynamic Variable;
 *
 * - f_1st_stat_cnst: the first groups of static Constraint;
 *
 * - f_1st_dyn_cnst: the first groups of dynamic Constraint;
 *
 * - f_res_obj: the (only) Objective;
 *
 * - f_1st_sub_block: the first inner Block;
 *
 * are "reserved". These fields are set to 0/false by AbstractBlock, and
 * therefore have to be set to the proper value (if nonzero/true) by
 * derived classes, *before* generate_[abstract_*,objective]() are called,
 * so that the base AbstractBlock will not ever touch these elements.
 *
 * One may wonder why using protected fields rather than virtual methods.
 * The point is that this information has to be available during the
 * destructor of AbstractBlock, but virtual functions do not properly work
 * in there (the method of AbstractBlock is called, rather than the method
 * of the derived class); hence, the data has to be stored in a place where it
 * can be safely accessed by AbstractBlock. In fact, the "reserved" part of
 * AbstractBlock (not handled by the base class) must be directly handled by
 * the derived, which means that it must be completely destroyed in the
 * destructor of the derived class, which by definition is executed *before*
 * that of AbstractBlock; thus, the destructor of AbstractBlock must not
 * touch that part, and hence it has to know what the part is.
 *
 * It should also be noted that, to conform to the standard, the "abstract"
 * representation of an AbstractBlock has to be constructed within
 * generate_[abstract_*,objective](). Yet, when an AbstractBlock is
 * deserialize()-d, its "abstract" representation is
 *
 *     OR, BETTER, WILL WHEN deserialize() WILL BE PROPERLY IMPLEMENTED
 *
 * be constructed right away. This creates a potential issue, since
 *
 *     WHAT GROUPS OF Variable/Constraint, sub-Block AND Objective ARE
 *     AVAILABLE DEPEND ON HOW THE "ABSTRACT" REPRESENTATION OF THE
 *     AbstractBlock IS CONSTRUCTED, AND THEREFORE ON THE Configuration
 *     PARAMETERS PASSED TO generate_[abstract_*,objective](). THUS, THE
 *     VALUES OF f_1st_*_* AND f_res_obj ARE ONLY EXPECTED TO BE SIGNIFICANT
 *     INSIDE THE CALL TO generate_[abstract_*,objective]()
 *
 * This means that if AbstractBlock::generate_[abstract_*,objective]()
 * should be called inside the generate_[abstract_*,objective]() of any
 * derived class only after that the information on the reserved part has
 * been constructed. However, this still creates problem is the abstract
 * representation of the AbstractBlock actually has been loaded during
 * deserialize(). However, the add_X_Y() and set_X_Y() methods of Block
 * allow the derived class to "slip its group before the already present
 * ones", and therefore the derived class can ensure that the right set of
 * groups is reserved. Note that, unlike the vectors of groups of Variable
 * and Constraint, that are private, the v_Block vector of the
 * sub-Block is protected and therefore can be freely manipulated by
 * derived classes. Yet, doing all this right is entirely the responsibility
 * of the derived classes themselves. */

class AbstractBlock : public Block
{
/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

/*--------------------------------------------------------------------------*/
/*--------------------- PUBLIC METHODS OF THE CLASS ------------------------*/
/*--------------------------------------------------------------------------*/
/*-------------- CONSTRUCTING AND DESTRUCTING AbstractBlock ----------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructing and destructing AbstractBlock
 *  @{ */

 /// constructor of AbstractBlock, taking a pointer to the father Block
 /** Constructor of AbstractBlock. It accepts a pointer to the father Block
  * (defaulting to nullptr, both because the root Block has no father and so
  * that this can also be used as the void constructor), passes it to the
  * Block constructor, and does little else except initializing all the
  * fields to default values. */

 explicit AbstractBlock( Block * father = nullptr ) : Block( father ) ,
  f_ub( Inf< double >() ) , f_lb( - Inf< double >() ) , f_ub_cond( false ) ,
  f_lb_cond( false ) , f_1st_stat_var( 0 ) , f_1st_dyn_var( 0 ) ,
  f_1st_stat_cnst( 0 ) , f_1st_dyn_cnst( 0 ) , f_res_obj( false ) ,
  f_1st_sub_block( 0 ) , f_mirrored( nullptr ) {}

/*--------------------------------------------------------------------------*/
 /// load the AbstractBlock out of an istream
 /** Method to deserialize the AbstractBlock out of an istream. It currently
  * supports two formats:
  *
  * - by default (frmt == 0 or frmt == 'M') the standard MPS (Mathematical
  *   Programming System) file format;
  *
  * - frmt == 'L' is the CPLEX LP file format (although this is not fully
  *   implemented yet). */

 void load( std::istream & input , char frmt = 0 ) override;

/*--------------------------------------------------------------------------*/
 /// de-serialize the current AbstractBlock out of netCDF::NcGroup
 /** The AbstractBlock de-serializes itself out of a .lp/.mps representation
  * stored in a netCDF::NcGroup. The method of the base AbstractBlock class 
  * only handles the "arbitrary" part, i.e., that after the "reserved" one
  * as dictated by the get_first_*_*() methods.
  * 
  * In the current, partial implementation of the method, besides what is
  * managed by the serialize() method of the base Block class, the group
  * should contain the following:
  * 
  * - a string netCDF::Ncvar "Model", storing inside the .lp/.mps 
  *   representation of the Block. This variable can also contain
  *   a "ModelType" char attribute, used to determine the extension of the
  *   model ('M' for .mps and 'L' for .lp). NOTE: for the moment, this is the
  *   only option to actually deserialize the AbstractBlock.
  *
  * - the dimension "NumberInnerBlock", containing the number of the
  *   inner Block. The dimension is optional, it is not provided 0 is
  *   assumed.
  *
  * - if NumberInnerBlock > 0, and in particular it is
  *   > get_first_inner_Block(), then the groups "Block_<i>", for i = 0,. ...
  *   get_first_inner_Block() - 1; each one must contain the deserialization
  *   of the i-th inner Block.
  *
  * The method dispatches the protected guts_of_deserialize(), and then the
  * method of the base class, in this order. The read of the model from the 
  * .lp/.mps representation is only performed inside the guts_of_deserialize()
  * method. This is done so that the necessary NBModification is issued last, 
  * while allowing derived classes to call the (equivalent to) 
  * AbstractBlock::deserialize() at any point in their deserialize() is they 
  * so need; see comments to Block::deserialize() for a complete discussion. */

 void deserialize( const netCDF::NcGroup & group ) override {
  guts_of_deserialize( group );
  Block::deserialize( group );
  }

/*--------------------------------------------------------------------------*/

 /// extends Block::expected_dims()

 std::vector< std::string > expected_dims( void ) const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// extends Block::expected_vars()

 virtual std::vector< std::string > expected_vars( void ) const override;

/*--------------------------------------------------------------------------*/
 /// destructor of AbstractBlock, destroys the abstract representation
 /** The destructor of AbstractBlock (unlike that of Block) takes care of
  * (clear()-ing first, and) destroying (then) all the "abstract"
  * Constraint/Variable whose groups have been told how to dispose of their
  * container [see BaseGroup::set_storage_deleter()], and the Objective if
  * it made it itself [see f_own_obj]. Similarly, the pointers to the
  * inner Block in the v_Block vector are likely the only live references to
  * these Block, and therefore they are destroyed in the AbstractBlock
  * destructor.
  *
  * Derived classes which specific structures will have to (but, anyway, they
  * necessarily have to) define their destructor to take care of them, which
  * is executed before that of AbstractBlock; this therefore assumes that all
  * specific structures have been dealt with and happily proceeds with
  * deleting the "arbitrary part". */

 ~AbstractBlock() override;

/** @} ---------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Other initializations
 *  @{ */

 /// set a (either globally valid or conditionally valid) upper bound
 /** Upper bounds (either globally valid or conditionally valid ones) cannot
  * reasonably be computed by the AbstractBlock itself; so, if any is known
  * "from the outside", it has to be explicitly passed to the AbstractBlock
  * so that the latter can rely it to any attached Solver. Only one of the
  * two kinds of bounds makes sense at any given time (if a globally valid
  * upper bound is known then the problem is not unbounded above and there
  * is no point in checking for a conditionally valid one), so the method
  * sets the globally valid bound if the conditional parameter is false, and
  * the conditionally valid one otherwise, with the other being automatically
  * set to + infinity. */

 void set_valid_upper_bound( double newub = Inf< double >() ,
                             bool conditional = false ) {
  f_ub = newub;
  f_ub_cond = conditional;
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// set a (either globally valid or conditionally valid) lower bound
 /** Lower bounds (either globally valid or conditionally valid ones) cannot
  * reasonably be computed by the AbstractBlock itself; so, if any is known
  * "from the outside", it has to be explicitly passed to the AbstractBlock
  * so that the latter can rely it to any attached Solver. Only one of the
  * two kinds of bounds makes sense at any given time (if a globally valid
  * lower bound is known then the problem is not unbounded below and there
  * is no point in checking for a conditionally valid one), so the method
  * sets the globally valid bound if the conditional parameter is false, and
  * the conditionally valid one otherwise, with the other being automatically
  * set to - infinity. */

 void set_valid_lower_bound( double newlb = - Inf< double >() ,
                             bool conditional = false ) {
  f_lb = newlb;
  f_lb_cond = conditional;
  }

/** @} ---------------------------------------------------------------------*/
/*------------- Methods for reading the data of the AbstractBlock ----------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for reading the data of the AbstractBlock
 *  @{ */

 /// returns the index of the first group of "available" static Constraint
 /** This method returns the index of the first group of static Constraint in
  * the "arbitrary" part of the AbstractBlock, by just returning the value of
  * the corresponding field. Setting which, however, is responsibility of
  * the derived classes. */

 Index get_first_static_Constraint( void ) const {
  return( f_1st_stat_cnst );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the index of the first group of "available" dynamic Constraint
 /** This method returns the index of the first group of dynamic Constraint in
  * the "arbitrary" part of the AbstractBlock, by just returning the value of
  * the corresponding field. Setting which, however, is responsibility of
  * the derived classes. */

 Index get_first_dynamic_Constraint( void ) const {
  return( f_1st_dyn_cnst );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the index of the first group of "available" static Variable
 /** This method returns the index of the first group of static Variable in
  * the "arbitrary" part of the AbstractBlock, by just returning the value of
  * the corresponding field. Setting which, however, is responsibility of
  * the derived classes. */

 Index get_first_static_Variable( void ) const { return( f_1st_stat_var ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the index of the first group of "available" dynamic Variable
 /** This method returns the index of the first group of dynamic Variable in
  * the "arbitrary" part of the AbstractBlock, by just returning the value of
  * the corresponding field. Setting which, however, is responsibility of
  * the derived classes. */

 Index get_first_dynamic_Variable( void ) const { return( f_1st_dyn_var ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the index of the first "available" inner Block
 /** This method returns the index of the first inner Block in the
  * "arbitrary" part of the AbstractBlock, by just returning the value of
  * the corresponding field. Setting which, however, is responsibility of
  * the derived classes. */

 Index get_first_inner_Block( void ) const { return( f_1st_sub_block ); }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// tells if the Objective is reserved
 /** This method returns true if the Objective is handled by the derived
  * class, i.e., it is not in the "arbitrary" part of the AbstractBlock, by
  * just returning the value of the corresponding field. Setting which,
  * however, is responsibility of the derived classes. */

 bool is_Objective_reserved( void ) const { return( f_res_obj ); }

/*--------------------------------------------------------------------------*/
 /// allow unfettered access to nested Block
 /** Returns a non-const reference to the vector of pointers of inner Block,
  * so that it can be freely modified. Of course, this has to be done with
  * great care, and *not* as soon as there is any solver attached to the
  * AbstractBlock. */

 Vec_Block & access_nested_Blocks() { return( v_Block ); }

/*--------------------------------------------------------------------------*/

 double get_valid_upper_bound( bool conditional = false ) override {
  return( f_ub_cond == conditional ? f_ub : Inf< double >() );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 double get_valid_lower_bound( bool conditional = false ) override {
  return( f_lb_cond == conditional ? f_lb : - Inf< double >() );
  }

/*--------------------------------------------------------------------------*/
 /// the kinds of Modification read by anyone listening to the AbstractBlock
 /** As Block::concerned(), except that whoever reads the physical
  * Modification also reads all the abstract ones: in AbstractBlock the
  * abstract representation is the physical representation, hence a change
  * of its Variable, Constraint or Objective only shows as an abstract
  * Modification. Note that the sub-Block of an AbstractBlock see the
  * result as what is read by anyone listening to their father [see
  * Block::concerned()]. */

 [[nodiscard]] Modification::ModConcern concerned( void ) const override {
  auto c = Block::concerned();
  if( c & Modification::eModPhys )
   c |= Modification::eModAbst;
  return( c );
  }

/** @} ---------------------------------------------------------------------*/
/*----- Methods for adding/removing (dynamic) Variables and Constraints ----*/
/*--------------------------------------------------------------------------*/
/** @name Methods for changing Variables, Constraints and Objective
 *
 * The protected methods of the base Block class
 *
 * - reset_nested_Block
 *
 * - add_nested_Block
 *
 * - reset_static_constraints
 *
 * - reset_static_variables
 *
 * - reset_dynamic_constraints
 *
 * - reset_dynamic_variables
 *
 * - reset_objective
 *
 * - add_static_constraint (all versions)
 *
 * - add_static_variable (all versions)
 *
 * - add_dynamic_constraint (all versions)
 *
 * - add_dynamic_constraints (all versions)
 *
 * - add_dynamic_variable (all versions)
 *
 * - set_static_constraint (all versions)
 *
 * - set_static_variable (all versions)
 *
 * - set_dynamic_constraint (all versions)
 *
 * - set_dynamic_variable (all versions)
 *
 * - remove_dynamic_constraint (all versions)
 *
 * are made public in AbstractBlock, so that they can be used "from outside"
 * the AbstractBlock to manage its abstract representation;
 *  @{ */

 using Block::reset_nested_Block;

 using Block::add_nested_Block;

 using Block::reset_static_constraints;

 using Block::reset_static_variables;

 using Block::reset_dynamic_constraints;

 using Block::reset_dynamic_variables;

 using Block::reset_objective;

 using Block::add_static_constraint;

 using Block::add_static_variable;

 using Block::add_dynamic_constraint;

 using Block::add_dynamic_constraints;

 using Block::add_dynamic_variable;

 using Block::set_static_constraint;

 using Block::set_static_variable;

 using Block::set_dynamic_constraint;

 using Block::set_dynamic_variable;

 using Block::remove_dynamic_constraint;

/** @} ---------------------------------------------------------------------*/
/*-------------------- Mirroring the abstract representation ---------------*/
/*--------------------------------------------------------------------------*/
/** @name Mirroring the abstract representation of another Block
 *
 * An AbstractBlock can build itself as a copy of the abstract representation
 * of any other Block, which is what makes a copy of a Block available to
 * whoever needs one without that Block having to provide it: see mirror().
 * Since the copy is an AbstractBlock, whatever is done to it is done to the
 * abstract representation alone and the original Block is not touched.
 *
 * The copy knows which object of the original each of its own corresponds
 * to [see mirror_of()], which is what makes it possible to move solution
 * information in both directions [see mirror_read() and mirror_write()] and
 * to keep the copy in sync with the original [see
 * mirror_forward_Modification()]. The base Block class dispatches
 * map_back_solution(), map_forward_solution() and map_forward_Modification()
 * to these whenever the R3 Block it is given is a mirror of itself, so that
 * a mirror is a R3 Block of the original Block without the latter having to
 * implement anything.
 *  @{ */

 /// builds this AbstractBlock as a copy of the abstract representation of B
 /** Builds this AbstractBlock as a copy of the abstract representation of
  * \p blck: one ColVariable per ColVariable, one Constraint per Constraint,
  * an Objective if \p blck has one, and one inner AbstractBlock per inner
  * Block of \p blck, recursively. The groups keep their shape and their
  * order, hence the i-th group of the copy is the copy of the i-th group of
  * the original and the position of an object inside its group is the same,
  * which is what allows the two to be told apart by position rather than by
  * name.
  *
  * A Constraint of the copy is expressed in the Variable of the copy. A
  * Variable that lives outside the mirrored subtree, which is what a
  * Constraint coupling \p blck to something else is written in, has no copy
  * and is therefore used as it is: the copy then shares that Variable with
  * the original, which is the only thing that keeps the two Constraint the
  * same constraint.
  *
  * What can be copied is what the abstract representation is made of, i.e.,
  * ColVariable, the OneVarConstraint family, FRowConstraint whose Function
  * is a LinearFunction or a DQuadFunction, and FRealObjective over the same
  * two Function. Anything else cannot be reproduced, since a Function cannot
  * be copied onto different Variable in general: the object is skipped and
  * recorded, so that the copy is a *relaxation* of the feasible region of
  * the original (and of the problem, if the Objective has been copied: a
  * copy with no Objective gives no bound) and the caller can see what is
  * missing [see get_mirror_issues()]. Note that a
  * relaxation is not always an acceptable answer, which is why the list is
  * there rather than silently empty. A group of ConeConstraint, empty or
  * not, is not copied: an empty group takes its place in the copy, and an
  * issue records it. An empty group of a class derived from a cone cannot
  * be told from a group of another Constraint, its type alone not saying
  * it and there being no element to ask, hence it is copied as an empty
  * group with no issue, there being nothing to lose; a cone added to it
  * later makes mirror_forward_Modification() return false (through
  * mirror_added()), as for any cone added to the mirrored Block. The
  * weights of the Objective and the constraints weights [see
  * Block::set_objective_weight() and Block::set_constraints_weight()] of \p
  * blck and of its sub-Block are those of the copy and of its sub-Block.
  *
  * The size Variable of \p blck [see Block::get_size_variable() and
  * set_size_variable()], if any, stays what it is in the copy: one that \p
  * blck owns has its copy here, which becomes the one this AbstractBlock
  * owns, and one that \p blck has been given [see
  * Block::get_given_size_variable()] lives outside of the mirrored subtree,
  * hence it is used as it is, the copy having the rows of \p blck already
  * sized by it; in both cases the copy takes no other size Variable. A copy
  * of a Block that has none can be given one afterwards, which is then the
  * copy's own and need not be the one of any other copy of the same Block.
  *
  * The inner Block of \p blck whose indices are in \p flat are not copied
  * into inner AbstractBlock but into this one itself, together with all
  * their own inner Block: their groups come after those of \p blck, in the
  * order of \p flat and of the tree, and their Objective is summed into the
  * one of the copy, each multiplied by the product of the weights of the
  * Objective along the path to \p blck [see
  * Block::get_objective_weight()]. This is what a Solver that reads a
  * Block as its root and one component per inner Block needs when some of
  * the inner Block are part of the root instead, as the BundleSolver does
  * [see BundleSolver::set_excluded_blocks()]. The copy of one of them is
  * this AbstractBlock [see mirror_of_Block()], the other inner Block of the
  * copy being in the order of those of \p blck that are not in \p flat. An
  * Objective that is not a FRealObjective over a LinearFunction, or whose
  * sense is not that of the Objective of the copy, cannot be summed, and a
  * constraints weight [see Block::get_constraints_weight()] other than 1
  * along the path cannot be carried by the copy, as the coefficients of the
  * Variable in the rows outside of their Block would have to be scaled:
  * both are issues. Since the Objective of the copy is then the sum of
  * several ones, a change of any of them is not followed [see
  * mirror_forward_Modification()], nor can a size Variable be given [see
  * set_size_variable()].
  *
  * The AbstractBlock must be empty, and it is an error to mirror twice. */

 void mirror( Block * blck , const std::vector< Index > & flat = {} );

/*--------------------------------------------------------------------------*/
 /// the copy of the Block \p src of the mirrored tree, nullptr if none
 /** For an inner Block that mirror() was told to copy into an ancestor [see
  * mirror()], the copy of that ancestor. */

 [[nodiscard]] AbstractBlock * mirror_of_Block( const Block * src ) const {
  auto it = f_b_map.find( src );
  return( it == f_b_map.end() ? nullptr : it->second );
  }

/*--------------------------------------------------------------------------*/
 /// the Block this AbstractBlock is a copy of, nullptr if it is a copy of none

 [[nodiscard]] Block * get_mirrored( void ) const { return( f_mirrored ); }

/*--------------------------------------------------------------------------*/
 /// the copy of \p var, nullptr if \p var has none

 [[nodiscard]] ColVariable * mirror_of( const ColVariable * var ) const {
  auto it = f_v_map.find( var );
  return( it == f_v_map.end() ? nullptr : it->second );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the copy of \p cns, nullptr if \p cns has none

 [[nodiscard]] RowConstraint * mirror_of( const RowConstraint * cns ) const {
  auto it = f_c_map.find( cns );
  return( it == f_c_map.end() ? nullptr : it->second );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the object of the mirrored Block \p var is the copy of, nullptr if none

 [[nodiscard]] const ColVariable * mirrored_of( const ColVariable * var )
  const {
  auto it = f_v_rmap.find( var );
  return( it == f_v_rmap.end() ? nullptr : it->second );
  }

/*--------------------------------------------------------------------------*/
 /// what mirror() could not reproduce
 /** The objects of the mirrored Block that mirror() could not reproduce, one
  * string each saying which object and why. An empty vector means that the
  * copy is faithful; a nonempty one means that it is a relaxation of the
  * feasible region, and of the problem if the Objective has been copied,
  * and the caller decides whether that is of any use. */

 [[nodiscard]] const std::vector< std::string > & get_mirror_issues( void )
  const { return( v_issues ); }

/*--------------------------------------------------------------------------*/
 /// copies the value of the Variable of the mirrored Block into the copy

 void mirror_read( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// copies the value of the Variable of the copy into the mirrored Block

 void mirror_write( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// copies the dual values of the copy into the mirrored Block
 /** Writes into each RowConstraint of the mirrored Block the dual value of
  * its copy; under a size Variable [see set_size_variable()] the dual value
  * of a bound, or of a ranged row, is the sum of those of the rows it has
  * become. */

 void mirror_write_duals( void );

/*--------------------------------------------------------------------------*/
 /// applies to the copy a Modification issued by the mirrored Block
 /** Applies to the copy the change that \p mod describes, so that the two
  * stay the same problem, and returns true if it could. Returns false if it
  * could not, which the caller has to take as "the copy is stale", the
  * alternative being a copy that is silently a different problem.
  *
  * What is handled is the coefficients of a LinearFunction, or of a
  * DQuadFunction, the Variable it has (FunctionMod and FunctionModVars), the
  * sides of a RowConstraint and the Variable of a OneVarConstraint, the
  * relaxing and enforcing of a Constraint, the type and the fixing of a
  * ColVariable, the sense of an Objective, the weights of a Block of the
  * subtree [see Block::set_objective_weight() and
  * Block::set_constraints_weight()], which are set to the copy of the Block
  * issuing a BlockWeightMod of its own, and dynamic Constraint added to or
  * removed from a std::list, as well as dynamic ColVariable added to one.
  * The weights of an inner Block copied into an ancestor [see mirror()] are
  * not, being in the coefficients of the copy, nor are those of a copy a
  * Solver of which cannot take the change [see
  * Solver::handles_weight_change()].
  * A dynamic Variable removed is not, since the copy of it may be used
  * outside of the copy, nor are a group made of a boost::multi_array or the
  * "nuclear" NBModification: mirror() has to be called again. A
  * Modification that is not an abstract one says nothing about the abstract
  * representation, and there is nothing to do for it.
  *
  * Under a size Variable the copy is changed in its sized form [see
  * set_size_variable()]. \p issueMod says how the copy issues the
  * Modification of its own changes: the default eNoMod is for a copy that
  * nobody solves while it changes, eModBlck for one that a Solver has
  * loaded, as when the copy is part of a bigger problem. */

 bool mirror_forward_Modification( c_p_Mod mod , ModParam issueMod = eNoMod );

/*--------------------------------------------------------------------------*/
 /// gives this AbstractBlock the Variable of its size parameter
 /** A mirror [see mirror()] takes the size Variable v, a ColVariable of
  * another Block, and writes into itself the mirrored Block scaled by v:
  * every row l <= a x <= u becomes l v <= a x <= u v, i.e., a x - u v <= 0
  * and a x - l v >= 0 (the two being one row when l == u or a side is
  * infinite, and a second row being added when they are not), every finite
  * nonzero side of a OneVarConstraint becomes such a row and the copy has
  * it infinite, its sides 0 staying as they are (and if that would leave
  * it with no finite side, or its type does not let one change the side,
  * the copy is on a ColVariable of its own that nothing else uses, and all
  * its finite sides are rows), the
  * bounds -1 / 1 of a unitary ColVariable become rows and the ColVariable
  * takes the type without them, a ColVariable fixed to c is unfixed and
  * given the row x - c v = 0, and the constant c0 of an Objective becomes
  * the term c0 v. The added rows are in the last dynamic group of
  * Constraint of the copy of the Block of the object they stand for (this
  * AbstractBlock or one of its sub-Block), so that a constraints weight of
  * a sub-Block [see Block::set_constraints_weight()], which the copy has
  * [see mirror()] and which only concerns the rows outside of the Block,
  * does not multiply their terms; the added ColVariable are in the last
  * dynamic group of Variable of this AbstractBlock. The mirrored Block
  * is not touched, and its Modification are written in the copy in this
  * form [see mirror_forward_Modification()]. Calling it again with the same
  * Variable changes nothing, and nullptr takes the Variable away, the copy
  * becoming the plain copy of the mirrored Block again.
  *
  * It returns false, changing nothing, if \p size_var is not a ColVariable,
  * if this AbstractBlock is not a mirror, if it already has another size
  * Variable, given or kept from the mirrored Block [see mirror()], or owns
  * one, if mirror() has left
  * issues, or if the mirrored Block has something that cannot be scaled:
  * a row or an Objective whose Function is not a LinearFunction, or an
  * integer ColVariable. An AbstractBlock that is not a
  * mirror refuses, its Constraint being the data that whoever holds them
  * changes with setters that compare the new value with the current one,
  * which in a sized form would be the scaled one: whoever wants it sized
  * sizes a mirror of it. \p issueAMod says which Modification are issued. */

 bool set_size_variable( Variable * size_var ,
                         c_ModParam issueAMod = eNoBlck ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the size Variable given to this AbstractBlock, nullptr if none
 /** The one given by set_size_variable(), or the one the mirrored Block had
  * been given and the copy keeps [see mirror()]. */

 [[nodiscard]] ColVariable * get_given_size_variable( void ) const override {
  return( f_size_var ? f_size_var : f_size_kept );
  }

/** @} ---------------------------------------------------------------------*/
/*------------------ The dual of the abstract representation ---------------*/
/*--------------------------------------------------------------------------*/
/** @name The LP dual of the AbstractBlock as one of its R3 Block
 *
 * An AbstractBlock whose abstract representation, together with that of
 * its sub-Block, is a Linear Program produces the dual of that Linear
 * Program as an R3 Block of its own, a Reformulation of it, which is asked
 * to get_R3_Block() by a SimpleConfiguration< int > whose value is
 * kDualR3B. Since any Block has a mirror [see mirror()], this gives the
 * dual of the abstract representation of any Block. The dual is made from
 * the current state of the AbstractBlock, and it follows the changes of
 * the costs and of the sides of the AbstractBlock, which by LP duality are
 * the sides and the costs of the dual [see map_forward_Modification()];
 * after any other change it has to be made again.
 *  @{ */

 /// the value of the SimpleConfiguration< int > that asks for the dual
 static constexpr int kDualR3B = 1;

/*--------------------------------------------------------------------------*/
 /// produces the LP dual of this AbstractBlock, or what Block produces
 /** If \p r3bc is a SimpleConfiguration< int > whose value is kDualR3B,
  * returns the LP dual of the problem that this AbstractBlock and its
  * sub-Block encode, an AbstractBlock with no sub-Block; otherwise, it
  * returns what Block::get_R3_Block() does. The dual is written into \p
  * base if this is not nullptr, which must then be an empty AbstractBlock
  * (std::invalid_argument is thrown otherwise), or into a new AbstractBlock
  * whose father is \p father.
  *
  * The problem is that of the whole subtree, as a Solver attached to this
  * AbstractBlock sees it: the Objective of each Block is multiplied by its
  * weight [see Block::get_objective_weight( const Block * )], the
  * coefficient of a Variable in a Constraint of another Block by the
  * constraints weight [see Block::get_constraints_weight( const Block * )],
  * and the relaxed Constraint are not there. Writing it as
  * \f[
  *   (P) \quad \min \{ c x + c_0 : l_i \le a_i x \le u_i \;
  *                     i \in I \}
  * \f]
  * where the rows \f$ I \f$ are the FRowConstraint, the OneVarConstraint
  * (as \f$ a_i x = x_j \f$) and, for each ColVariable \f$ x_j \f$ whose
  * type has a finite bound [see ColVariable::get_lb() and
  * ColVariable::get_ub()] or that is fixed at \f$ v \f$, the row
  * \f$ lb_j \le x_j \le ub_j \f$, respectively \f$ v \le x_j \le v \f$,
  * which belongs to no Constraint, the dual is
  * \f[
  *   (D) \quad \max \{ \sum_{i \in I} ( l_i w_i + u_i z_i ) + c_0 :
  *                     \sum_{i \in I} a_{ij} ( w_i + z_i ) = c_j \;
  *                     \forall j \,,\, w \ge 0 \,,\, z \le 0 \}
  * \f]
  * with \f$ w_i \f$ only for a finite \f$ l_i \f$, \f$ z_i \f$ only for a
  * finite \f$ u_i \f$, and a single free \f$ w_i \f$ for an equality row
  * (\f$ l_i = u_i \f$), so that a row with no finite side has no dual
  * Variable. A maximization (P) has the minimization (D) with the signs
  * \f$ w \le 0 \f$ and \f$ z \ge 0 \f$. The dual AbstractBlock has one
  * static group of ColVariable, those of (D) in the order of the rows of
  * (P) (the FRowConstraint and the OneVarConstraint of each Block, the Block
  * in breadth-first order from this one, then the rows of the ColVariable),
  * one static group of FRowConstraint, the row of (D) of each ColVariable of
  * (P) in the same order, and an FRealObjective in which every dual
  * Variable is, with coefficient 0 if its side is; it knows what it is the
  * dual of [see get_dualized()].
  *
  * A Variable that is outside of the subtree, which a Constraint or an
  * Objective coupling this AbstractBlock to something else is written in,
  * is a constant of (P): its term, with the value that the Variable has
  * when the dual is made, moves to the sides of the row, or to \f$ c_0 \f$
  * for an Objective, as the constant term of the LinearFunction of a row
  * does. The value \f$ v \f$ of a fixed ColVariable is read in the same
  * way. Since changing the value of a Variable issues no Modification, a
  * later change of either value is not followed by the dual, which then has
  * to be made again.
  *
  * std::logic_error is thrown, and nothing is made, if (P) is not a Linear
  * Program: an integer ColVariable, a Variable group that is not of
  * ColVariable, a Constraint group that is neither of FRowConstraint nor of
  * OneVarConstraint, a FRowConstraint or an Objective whose Function is not
  * a LinearFunction, an Objective that is not a FRealObjective, or two
  * Objective of opposite sense. A group of ConeConstraint is skipped if it
  * is empty or all its cones are relaxed, as a relaxed row is; otherwise it
  * is refused, the message naming the cone of the first one that is not
  * relaxed. */

 Block * get_R3_Block( Configuration * r3bc = nullptr ,
                       Block * base = nullptr ,
                       Block * father = nullptr ) override;

/*--------------------------------------------------------------------------*/
 /// maps back the solution of the dual, or what Block does
 /** If \p R3B is the dual of this AbstractBlock [see get_R3_Block()],
  * writes into each RowConstraint of (P) the dual value that the solution
  * of (D) gives it, \f$ - ( w_i + z_i ) \f$ with the sign convention of
  * RowConstraint, and into each ColVariable \f$ x_j \f$ that is not fixed
  * minus the dual value of its row in (D), the two problems being each the
  * dual of the other; a RowConstraint with no finite side has dual value 0.
  * Otherwise, it does what Block::map_back_solution() does. \p r3bc and
  * \p solc are not used for the dual, which is told by \p R3B alone.
  *
  * The dual Variable of the rows of the bounds of the ColVariable have no
  * Constraint to be written into, and they are lost. For a ColVariable with
  * a single finite bound, such as the sign condition \f$ x_j \ge 0 \f$, or
  * a fixed one, this loses nothing, as their value is the reduced cost
  * \f$ c_j - \sum_i a_{ij} ( w_i + z_i ) \f$ that the dual values of the
  * RowConstraint give anyway; what is lost is how the reduced cost of a
  * ColVariable with both bounds finite, i.e., with an upper bound, splits
  * between its lower and its upper bound. */

 void map_back_solution( Block * R3B , Configuration * r3bc = nullptr ,
                         Configuration * solc = nullptr ) override;

/*--------------------------------------------------------------------------*/
 /// maps forward the solution to the dual, or what Block does
 /** If \p R3B is the dual of this AbstractBlock [see get_R3_Block()], it is
  * the reverse of map_back_solution(): the value \f$ y_i \f$ minus the dual
  * value of the RowConstraint goes to the dual Variable of its row whose
  * sign admits it (\f$ w_i \f$ or \f$ z_i \f$, the other one being 0, or 0
  * for both if neither does), the rows of the ColVariable take what is left
  * of the equality of (D), and the dual value of the row of (D) of each
  * \f$ x_j \f$ is \f$ - x_j \f$. Otherwise, it does what
  * Block::map_forward_solution() does. \p r3bc and \p solc are not used for
  * the dual. */

 void map_forward_solution( Block * R3B , Configuration * r3bc = nullptr ,
                            Configuration * solc = nullptr ) override;

/*--------------------------------------------------------------------------*/
 /// maps forward a Modification to the dual, or what Block does
 /** If \p R3B is the dual of this AbstractBlock [see get_R3_Block()], maps
  * \p mod to it, issuing the Modification of the dual as \p issueAMod
  * says, and returns true if it can; \p r3bc and \p issuePMod are not used
  * for the dual. By LP duality the costs of (P) are the sides of the rows
  * of (D) and the sides of (P) are the costs of (D), hence what is mapped
  * is
  *
  * - a change of the coefficients of the LinearFunction of the Objective
  *   of a Block of the subtree [see C05FunctionModLin], i.e., of
  *   \f$ c_j \f$, which becomes a change of the sides of the row of (D) of
  *   \f$ x_j \f$ (or of \f$ c_0 \f$, for a Variable outside of the
  *   subtree);
  *
  * - a change of the constant term of that LinearFunction, i.e., of
  *   \f$ c_0 \f$, which becomes one of the constant of the Objective of
  *   (D), and a change of the constant term of the LinearFunction of a
  *   FRowConstraint, which moves its sides;
  *
  * - a change of the sides of a FRowConstraint or of a OneVarConstraint
  *   [see RowConstraintMod], i.e., of \f$ l_i \f$ and \f$ u_i \f$, which
  *   becomes a change of the coefficients of \f$ w_i \f$ and \f$ z_i \f$
  *   in the Objective of (D), provided that the finite sides stay finite,
  *   the infinite ones infinite, and an equality does not become a range;
  *   otherwise a dual Variable should appear, or go, which the static group
  *   of the dual Variable cannot do, and false is returned (a range that
  *   becomes an equality is mapped, \f$ w_i + z_i \f$ then being its free
  *   dual Variable); the sides of a relaxed RowConstraint, which is not in
  *   (P), need no mapping;
  *
  * - a physical Modification other than a NBModification, which the
  *   abstract representation is not concerned with, and a
  *   GroupModification whose sub-Modification are all mapped.
  *
  * Any other change, i.e., of the coefficients of a row, of the type, the
  * bounds or the fixing of a ColVariable, of the sense or the Function of
  * an Objective, of the weights, of the relaxing of a Constraint, the
  * Variable and Constraint that come and go, or a NBModification, which
  * says that everything has changed, is not mapped and false is
  * returned: the dual is then out of date, and it has to be made again. The
  * sides are read from this AbstractBlock when \p mod is mapped, hence
  * \p mod is to be mapped as soon as it is issued, as R3BSolver and
  * UpdateSolver do. Otherwise, it does what Block::map_forward_Modification()
  * does. */

 bool map_forward_Modification( Block * R3B , c_p_Mod mod ,
                                Configuration * r3bc = nullptr ,
                                ModParam issuePMod = eNoBlck ,
                                ModParam issueAMod = eModBlck ) override;

/*--------------------------------------------------------------------------*/
 /// the Block this AbstractBlock is the dual of, nullptr if none

 [[nodiscard]] Block * get_dualized( void ) const { return( f_dualized ); }

/** @} ---------------------------------------------------------------------*/
/*----------------- Methods for checking the AbstractBlock -----------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for checking solution information in the AbstractBlock
 *  @{ */

 /// returns true if the current solution is (approximately) feasible
 /** Returns true if the solution encoded in the current value of the Variable
  * of the Block is approximately feasible within the given tolerance. The
  * method works by basically calling ColVariable::is_feasible() on all the
  * [Col]Variable and checking the violation (relative or absolute) of each
  * [Row]Constraint of the abstract representation, for there clearly is no
  * other possible way to do this. Each ConeConstraint that is not relaxed
  * is checked as well, with ConeConstraint::abs_viol() or rel_viol(); if
  * the Variable hold a direction [see is_direction()], it is checked as
  * \f$ F d \in K \f$, the constant g left out, F d being computed from
  * the nonzeros of F. This holds for the cones of the core and for the
  * classes derived from them; a group of any other ConeConstraint, and an
  * empty group of a class derived from a cone of the core (which, having
  * no element, cannot be told from a group of another Constraint), make
  * this throw std::logic_error, as a group of a Constraint that is neither
  * a RowConstraint nor a ConeConstraint does.
  *
  * The parameters for deciding what "approximately feasible" exactly means
  * are a double and an int (representing a boolean) value. The double value
  * represents the tolerance for satisfaction of all [FRow/OneVar]Constraint,
  * and domain restrictions for [Col]Variable. The int value indicates whether
  * the tolerance is with respect to the relative or the absolute violation of
  * the RowConstraint (see RowConstraint::rel_viol() and
  * RowConstraint::abs_viol()). These values are to be found as:
  *
  * - If \p fsbc is not nullptr and it is a SimpleConfiguration< double >,
  *   then the tolerance is fsbc->f_value and the relative violation is
  *   considered;
  *
  * - If \p fsbc is not nullptr and it is a SimpleConfiguration<
  *   std::pair< double, int > >, then the tolerance is fsbc->f_value.first and
  *   the type of violation is fsbc->f_value.second (any nonzero number for
  *   relative and zero for absolute violation);
  *
  * - Otherwise, if #f_BlockConfig is not nullptr,
  *   `f_BlockConfig->f_is_feasible_Configuration` is not nullptr and it is
  *   a pointer to either a SimpleConfiguration< double > or to a
  *   SimpleConfiguration< std::pair< double , int > >, then the values of the
  *   parameters are obtained analogously as above;
  *
  * - Otherwise, the tolerance is Block::DefaultFeasTol and the relative
  *   violation is considered. */

 bool is_feasible( bool useabstract = false ,
                   Configuration * fsbc = nullptr ) override;

/*--------------------------------------------------------------------------*/
 /// tells whether the Variable hold a solution or a direction

 [[nodiscard]] bool is_direction( void ) const override {
  return( f_is_direction );
  }

/*--------------------------------------------------------------------------*/
 /// tells the AbstractBlock that its Variable hold a direction
 /** An AbstractBlock can be given a direction: what its Variable hold is
  * then checked against the homogeneous version of the Constraint, which
  * is why is_feasible() only accepts linear ones while the flag is up. */

 void is_direction( bool yesno ) override { f_is_direction = yesno; }

/*--------------------------------------------------------------------------*/
 /// an AbstractBlock can be given a direction, so it can be asked about one

 [[nodiscard]] bool has_directions( void ) const override { return( true ); }

/*--------------------------------------------------------------------------*/
 /// several sanity checks
 /** This debug method implements a bunch of sanity checks on the "abstract"
  * (which is the only) representation of the AbstractBlock, such as:
  *
  * - every Variable and Constraint of the AbstractBlock belongs to the
  *   AbstractBlock;
  *
  * - every sub-Block of the AbstractBlock belongs to the AbstractBlock;
  *
  * - for any Variable of the AbstractBlock, and for any of the "active stuff"
  *   of that Variable, the Variable is found among the list of "active"
  *   Variable of that stuff;
  *
  * - for each Constraint and for the Objective, and for each of the "active"
  *   Variable in that, the Constraint / Objective if found among the "active
  *   stuff" of that Variable;
  *
  * - ...
  *
  * These are very generic checks, that only use the interface of Variable,
  * Constraint and Objective, and that could be done at the level of Block,
  * since a group hands out its elements as Variable or Constraint whatever
  * their actual type [see BaseGroup::for_each_as()]. Here they also check
  * that the Variable and Constraint are of the types that AbstractBlock
  * handles, throwing if they are not. */

 void is_correct( void );

/** @} ---------------------------------------------------------------------*/
/*----------------------- Methods for handling Solution --------------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for handling Solution
 *  @{ */

 /// returns a Solution representing the current solution of this Block
 /** This method must construct and return a (pointer to a) Solution object
  * representing the current "solution state" of this Block. For an
  * AbstractBlock, the "only reasonable" Solution are ColVariableSolution,
  * RowConstraintSolution, and ColRowSolution.
  *
  * The parameter for deciding which kind of Solution must be returned is a
  * single int value. If this value is
  *
  * - 1, then a RowConstraintSolution is returned;
  *
  * - 2, then a ColRowSolution is returned;
  *
  * - any other value, then a ColVariable Solution is returned.
  *
  * This value is to be found as:
  *
  * - if solc is not nullptr and it is a SimpleConfiguration< int >, then it is
  *   solc->f_value;
  *
  * - otherwise, if f_BlockConfig is not nullptr,
  *   f_BlockConfig->f_solution_Configuration is not nullptr and it is a
  *   SimpleConfiguration< int >, then it is
  *   f_BlockConfig->f_solution_Configuration->f_value;
  *
  * - otherwise, it is 0. */

 Solution * get_Solution( Configuration * solc = nullptr ,
                          bool emptys = true ) override;

/** @} ---------------------------------------------------------------------*/
/*------------ METHODS FOR PRINTING & SAVING THE AbstractBlock -------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for printing & saving the AbstractBlock
 * @{ */

 /// print information about the AbstractBlock on an ostream 
 /** Prints information about the AbstractBlock.
  *
  * With default verbosity (vlvl == 0) prints some basic statistics.
  *
  * vlvl == 'M' and vlvl == 'L' write the model in MPS and LP format, as
  * load() reads it [see write_mps() and write_lp()], and vlvl == 'I' the
  * rows a dual ray says cannot hold together [see write_is()]; nothing
  * else is printed then.
  *
  * With any other verbosity goes over all the abstract representation
  * (static and dynamic Variable and Constraint, Objective, and inner Block)
  * and asks everyone to print itself. */

 void print( std::ostream & output , char vlvl = 0 ) const override;

/*--------------------------------------------------------------------------*/
 /// writes the model in the LP format read_lp() reads
 /** Writes what the Block holds as an LP file: the Objective, the rows that
  * are FRowConstraint on a LinearFunction, the bounds the ColVariable have of
  * their own and those the :OneVarConstraint put on them, and the columns
  * that are integer. Each column and each row is named after the group it
  * sits in and where it sits in it [see inspection::name_of()], with the
  * indices joined by underscores so that the name is one the format accepts.
  *
  * What travels is the model and not the way it is grouped: an LP file has
  * no notion of groups, so reading back what this writes gives one group of
  * columns and one of rows, as read_lp() builds them.
  *
  * A column with an upper bound and no lower bound is written as
  * -infinity <= x <= u, since a lower bound that is not written is 0 to the
  * format, and every column is written in the Objective with its cost, even
  * when this is zero, so that read_lp(), which numbers the columns in the
  * order it first meets them, gives them back in the order they have in the
  * Block. The constant term of the Objective, and that of a row, is written
  * after the terms, where read_lp() reads it: in the Objective it stays, in
  * a row it is moved to the sides.
  *
  * A ConeConstraint has no form in the format: if a group of Constraint
  * holds one (an empty group of cones does not count), std::invalid_argument
  * is thrown, naming the cone, and nothing is written. */

 void write_lp( std::ostream & output ) const;

/*--------------------------------------------------------------------------*/
 /// writes the model in the MPS format read_mps() reads
 /** Writes what the Block holds as an MPS file, saying the same things
  * write_lp() says and in the same names, with the two differences the
  * format makes: a row with both sides finite and different is one row with
  * its second side in RANGES rather than two rows, and a row whose two sides
  * are both infinite is left out, the format having no way of saying it.
  * The constant term of a row is moved to its sides, and that of the
  * Objective is written as minus the right-hand side of the objective row,
  * which is how the solvers write it and how read_mps() reads it.
  *
  * What travels is the model and not the way it is grouped, and a
  * ConeConstraint is refused, exactly as with write_lp(). */

 void write_mps( std::ostream & output ) const;

/*--------------------------------------------------------------------------*/
 /// writes the rows a dual ray of this Block says cannot hold together
 /** When a CDASolver answers kInfeasible it can be asked for the unbounded
  * dual direction that proves it, and get_dual_direction() writes that ray
  * into this Block, each Constraint holding its own multiplier [see
  * CDASolver::get_dual_direction() and RowConstraint::get_dual()]. This
  * writes the rows whose multiplier is larger than \p eps in absolute value,
  * each with its multiplier and with the name its group gives it: the
  * combination of them the multipliers give is the one that says something
  * that cannot be, which is what one wants to look at when a model comes
  * back unfeasible and the question is which rows are fighting each other.
  * The bounds of a column are written the same way, a model being able to be
  * unfeasible because of what a column is allowed to be with no row of it
  * saying anything.
  *
  * What is written is the certificate the Solver has left, not the smallest
  * set of rows with that property: the rows named here are unfeasible
  * together, but they need not be irreducibly so. Calling this before a ray
  * has been written in the Block says so rather than writing a wrong
  * answer. A ConeConstraint is refused as by write_lp(). */

 void write_is( std::ostream & output , double eps = 0 ) const;

/*--------------------------------------------------------------------------*/
 /// serialize the AbstractBlock (recursively) to a netCDF NcGroup
 /** The AbstractBlock serializes itself out of a netCDF::NcGroup. Besides
  * what is managed by the serialize() method of the base Block class, the
  * method of the base AbstractBlock class only handles
  *
  *      OR, BETTER, WILL HANDLE WHEN THIS METHOD WILL BE IMPLEMENTED
  *
  * the "arbitrary" part, i.e., that after the "reserved" one as dictated
  * by the get_first_*_*() methods; all the rest must be handled by the
  * derived classes (if any).
  *
  * For the format of the produced netCDF::NcGroup, see
  * AbstractBlock::deserialize(). As soon as some part is not reserved,
  * the model is written as by write_lp(), hence any ConeConstraint of the
  * AbstractBlock, also in a reserved group, makes this throw
  * std::invalid_argument, the message naming serialize() and the cone. */

 void serialize( netCDF::NcGroup & group ) const override;

/** @} ---------------------------------------------------------------------*/
/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 protected:

/*--------------------------------------------------------------------------*/
 /// do all the dirty work for deserialize()

 void guts_of_deserialize( const netCDF::NcGroup & group );

/*--------------------------------------------------------------------------*/

 void check_Variable( Variable * var );

 void check_Constraint( Constraint * cnst );

 void check_Objective( Objective * obj );

/*--------------------------------------------------------------------------*/
 /// the copy of \p fnct written on the Variable of the copy, nullptr if none
 /** The copy of \p fnct written on the Variable of the mirror, and nullptr
  * if \p fnct is of a kind that cannot be written on other Variable. A
  * Variable that has no copy, i.e., one living outside the mirrored subtree,
  * is used as it is. */

 Function * mirror_Function( const Function * fnct );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// records an issue if the copy of a group holds fewer objects than it does
 /** Always returns true, the group having been of the type that was tried:
  * what it says is only whether the copy of it is complete. */

 bool check_count( std::size_t src , std::size_t dst ,
                   const std::string & what );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the first pass of mirror(): the Variable of the subtree of \p src

 /** With \p flat, \p src is an inner Block copied into the copy \p dst of
  * one of its ancestors [see mirror()], as are all its inner Block. */

 void mirror_variables( Block * src , AbstractBlock * dst ,
                        bool flat = false );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the second pass of mirror(): the Constraint and the Objective

 /** With \p flat as for mirror_variables(), \p w being the weight of the
  * Objective of \p src in that of \p dst. */

 void mirror_constraints( Block * src , AbstractBlock * dst ,
                          bool flat = false , double w = 1 );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// sums w times the Objective \p obj of \p src into that of \p dst
 /** The Objective of dst is made, with the sense of \p obj, if there is
  * none; what cannot be summed is an issue [see mirror()]. */

 void flat_objective( const Block * src , Objective * obj ,
                      AbstractBlock * dst , double w );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// clears and deletes the Objective this Block made, if any

 void delete_own_obj( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// writes the copy of a Constraint of the mirrored Block, sized if v is
 /** Writes the copy of \p src as it has to be, i.e., the plain copy without
  * a size Variable and the sized form with it [see set_size_variable()],
  * changing only what differs and issuing the Modification as \p par says;
  * false if \p src has no copy or cannot be written. */

 bool size_constraint( const Constraint * src , ModParam par );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// as size_constraint(), for a ColVariable of the mirrored Block

 bool size_variable( const ColVariable * src , ModParam par );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// as size_constraint(), for the Objective of a Block of the mirrored tree

 bool size_objective( const Block * src , ModParam par );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// as size_constraint(), for the whole mirrored Block

 bool size_all( ModParam par );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// writes the rows that stand for \p key in the size group of \p where
 /** Each element of \p rows is the LinearFunction of a row, as pairs of a
  * ColVariable of the copy (or the size Variable) and a coefficient, with
  * its two sides; the rows of \p key in the size group of \p where, the
  * copy of the Block that \p key belongs to, become those, the ones that
  * are there being changed in place, the others added or removed, and all
  * of them relaxed if \p relaxed. */

 void size_rows(
   const void * key , AbstractBlock * where ,
   std::vector< std::tuple< LinearFunction::v_coeff_pair , double ,
			    double > > &&
     rows ,
   bool relaxed , ModParam par );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the ColVariable of the size group that the copy of a bound is on
 /** Under a size Variable the copy of a bound that cannot stay on the copy
  * of the ColVariable it bounds [see size_constraint()] bounds one of its
  * own, which nothing else uses, its sides being rows of the size group.
  * With \p want it gives the one of \p key, made if there is none; without
  * it removes it, and returns nullptr. */

 ColVariable * size_dummy( const void * key , bool want , ModParam par );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// writes \p want into the LinearFunction \p lf of \p owner, in place
 /** Removes, changes and adds the terms of \p lf so that they are \p want
  * and its constant term is \p cnst, issuing the Modification as \p par
  * says, and keeps \p owner registered in the active Variable of \p lf
  * whatever \p par is. */

 static void sync_linear( LinearFunction * lf , ThinVarDepInterface * owner ,
                          const LinearFunction::v_coeff_pair & want ,
                          double cnst , ModParam par );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// the terms of \p lf written on the Variable of the copy

 LinearFunction::v_coeff_pair mirror_terms( const LinearFunction * lf );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// writes in the copy a Constraint or Variable added to the mirrored Block

 bool mirror_added( const BlockModAD * mod , ModParam par );

/*--------------------------------------------------------------------------*/
 /// writes the solution of this dual into the Block it is the dual of

 void dual_write( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// writes the solution of the Block this one is the dual of into this one

 void dual_read( void );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// maps to this dual a Modification of the Block it is the dual of

 bool dual_forward_Modification( c_p_Mod mod , ModParam issueMod );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// writes in the Objective of this dual the sides of the i-th row

 bool dual_sides( Index i , ModParam issueMod );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// adds \p delta to the constant of the Objective of this dual

 void dual_shift( double delta , ModParam issueMod );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// one past the last dual Variable of the i-th row

 [[nodiscard]] Index dual_last( Index i ) const {
  return( i + 1 < f_dual_rows.size() ? f_dual_rows[ i + 1 ].f_first
	                             : Index( f_dual_y->size() ) );
  }

/*--------------------------------------------------------------------------*/
/*--------------------------- PROTECTED FIELDS  ----------------------------*/
/*--------------------------------------------------------------------------*/

 double f_ub;             ///< the global upper bound
 double f_lb;             ///< the global lower bound

 bool f_ub_cond;          ///< whether f_ub is only conditionally valid
 bool f_lb_cond;          ///< whether f_lb is only conditionally valid

 Index f_1st_stat_var;    ///< the first available group of static Variable
 Index f_1st_dyn_var;     ///< the first available group of dynamic Variable
 Index f_1st_stat_cnst;   ///< the first available group of static Constraint
 Index f_1st_dyn_cnst;    ///< the first available group of dynamic Constraint

 bool f_res_obj;          ///< if the Objective is not available

 Objective * f_own_obj = nullptr;  ///< the Objective it made, which it deletes

 bool f_is_direction = false;  ///< if the Variable hold a direction

 Index f_1st_sub_block;   ///< the first available inner Block;

 Block * f_mirrored;      ///< the Block this one is a copy of, if any

 /// the copy of each ColVariable of the mirrored Block, and the way back
 std::map< const ColVariable * , ColVariable * > f_v_map;
 std::map< const ColVariable * , const ColVariable * > f_v_rmap;

 /// the copy of each RowConstraint of the mirrored Block
 std::map< const RowConstraint * , RowConstraint * > f_c_map;

 /// the copy of each Block of the mirrored tree, the root included
 std::map< const Block * , AbstractBlock * > f_b_map;

 /// the inner Block of the mirrored tree copied into an ancestor
 std::set< const Block * > f_flat;

 /// the indices of the inner Block of the mirrored one given to mirror()
 std::vector< Index > v_flat;

 ColVariable * f_size_var = nullptr;  ///< the size Variable, if any

 ColVariable * f_size_kept = nullptr;
 ///< the size Variable the mirrored AbstractBlock had been given, with which
 ///< its rows, and hence those of the copy, are sized [see mirror()]

 /// the rows the size Variable adds to this Block, the copy of a Block of
 /// the mirrored tree [see set_size_variable()]
 std::list< FRowConstraint > * f_size_list = nullptr;

 /// the rows of the f_size_list of the copies that stand for each object
 /// of the mirrored Block
 std::map< const void * , std::vector< FRowConstraint * > > f_size_help;

 /// the ColVariable that the copies of the bounds are on [see size_dummy()]
 std::list< ColVariable > * f_size_vars = nullptr;

 /// the ColVariable of f_size_vars of each bound of the mirrored Block
 std::map< const void * , ColVariable * > f_size_dummy;

 /// the bounds of the mirrored Block whose sized copy is on the copy of
 /// their ColVariable [see size_constraint()]
 std::set< const void * > f_size_onx;

 std::vector< std::string > v_issues;  ///< what mirror() could not reproduce

 Block * f_dualized = nullptr;  ///< the Block this one is the dual of, if any

 /// a row of the Block this one is the dual of [see get_R3_Block()]
 struct dual_row {
  RowConstraint * f_cns;  ///< its RowConstraint, nullptr for that of a column
  Index f_first;          ///< the first of its dual Variable
  Index f_col;            ///< the column of a row that has no RowConstraint
  double f_shift;         ///< the constant of the row, out of its sides
  };

 /// the rows of the Block this one is the dual of, in the order of the dual
 /// Variable, which those of each row are f_first to the next one's f_first
 std::vector< dual_row > f_dual_rows;

 /// the ColVariable of the Block this one is the dual of, one per row here
 std::vector< ColVariable * > f_dual_cols;

 std::vector< ColVariable > * f_dual_y = nullptr;  ///< the dual Variable

 std::vector< FRowConstraint > * f_dual_c = nullptr;  ///< the dual rows

 /// the column of each ColVariable of the Block this one is the dual of
 std::unordered_map< const Variable * , Index > f_dual_col_of;

 /// the row of each RowConstraint of the Block this one is the dual of
 std::unordered_map< const RowConstraint * , Index > f_dual_row_of;

/*--------------------------------------------------------------------------*/
/*--------------------- PRIVATE PART OF THE CLASS --------------------------*/
/*--------------------------------------------------------------------------*/

 private:

/*--------------------------------------------------------------------------*/
/*----------------------- WHAT THE TWO WRITERS SHARE -----------------------*/
/*--------------------------------------------------------------------------*/
 /// a column of a model file: the ColVariable and the name it goes by
 using f_column = std::pair< ColVariable * , std::string >;

 /// a row of a model file: the FRowConstraint and the name it goes by
 using f_row = std::pair< FRowConstraint * , std::string >;

 /// the two bounds a column of a model file has
 using f_bound = std::pair< double , double >;

/*--------------------------------------------------------------------------*/
 /// the columns and the rows of the model, named and in storage order
 /** Fills \p columns with every ColVariable of this Block and \p rows with
  * every FRowConstraint of it, each with the name its group gives it written
  * the way a model file takes it, the indices joined by underscores. Both
  * come in storage order, so that writing the same Block twice gives the
  * same file. It first calls refuse_cones( \p where ), \p where being the
  * method that writes the file. */

 void file_model( std::vector< f_column > & columns ,
		  std::vector< f_row > & rows ,
		  const std::string & where ) const;

/*--------------------------------------------------------------------------*/
 /// throws if this Block has a ConeConstraint, which no model file can say
 /** Throws std::invalid_argument, its message beginning with \p where (the
  * "AbstractBlock::<method>" that writes the file) and naming the cone, if
  * a group of Constraint of this Block holds a ConeConstraint: leaving it
  * out would write another model. An empty group of cones changes nothing
  * and is let through. */

 void refuse_cones( const std::string & where ) const;

/*--------------------------------------------------------------------------*/
 /// the bounds of each of \p columns, in the same order
 /** Fills \p bounds with the two bounds of each of \p columns: the ones the
  * ColVariable has of its own, tightened by every :OneVarConstraint of this
  * Block that is written on it. */

 void file_bounds( const std::vector< f_column > & columns ,
		   std::vector< f_bound > & bounds ) const;

/*--------------------------------------------------------------------------*/
/*------------------------------ MPS READER --------------------------------*/
/*--------------------------------------------------------------------------*/

 /// Loads the block from a MPS file
 /** Loads the block from a MPS file in free format. The comment lines,
  * which start with '*', are skipped wherever a line starts, before the
  * sections and among the lines of each of them (since SMS++ 0.9.0; before,
  * only those before NAME were, while Gurobi 14 writes one in BOUNDS). */
 void read_mps( std::istream & file );

/*--------------------------------------------------------------------------*/
/*------------------------------ LP READER ---------------------------------*/
/*--------------------------------------------------------------------------*/

 // An enumeration of all the possible sections of a .lp file
 enum LP_sections {
   LP_LINOBJECTIVE ,
   LP_QUADOBJECTIVE ,
   LP_ROW ,
   LP_BOUND ,
   LP_GENERAL ,
   LP_BINARY ,
   LP_SEMI_CON ,
   LP_SOS ,
   LP_END
 };

 // Function used to update the current section analyzed in the .lp file
 void sec_reached( int * actual_sec , std::string word );

 /// Loads the block from an LP file
 /** Reads the linear or quadratic Objective, the rows, the Bounds, Generals
  * and Binaries sections of an LP file; the columns are numbered in the
  * order they are first met, a column may be named in the Bounds, Generals
  * or Binaries section alone, and a number with no column after it is a
  * constant (of the Objective, or moved to the side of a row). A column
  * that has no line in the Bounds section has the default bounds of the
  * format, 0 <= x <= +inf. Anything the reader does not expect where it
  * is, and the end of the file before the End section, throws
  * std::invalid_argument. */
 void read_lp( std::istream & file );

/*--------------------------------------------------------------------------*/
/*---------------------------- PRIVATE FIELDS ------------------------------*/
/*--------------------------------------------------------------------------*/

 SMSpp_insert_in_factory_h;

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

};  // end( class( AbstractBlock ) )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* AbstractBlock.h included */

/*--------------------------------------------------------------------------*/
/*------------------------ End File AbstractBlock.h ------------------------*/
/*--------------------------------------------------------------------------*/
