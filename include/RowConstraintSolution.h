/*--------------------------------------------------------------------------*/
/*---------------------- File RowConstraintSolution.h ----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the RowConstraintSolution class. A RowConstraintSolution
 * represents a dual solution of a Block whose Constraint are all
 * RowConstraint. Usually, this RowConstraintSolution is constructed by the
 * Block whose solution it represents. A RowConstraintSolution stores the dual
 * values of the static and dynamic RowConstraint of a Block as well as the
 * RowConstraintSolutions of the nested Blocks.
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
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __RowConstraintSolution
 #define __RowConstraintSolution
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "RowConstraint.h"
#include "Solution.h"

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{

 class RowConstraintSolution; ///< forward definition of RowConstraintSolution

/*--------------------------------------------------------------------------*/
/*----------------- RowConstraintSolution-RELATED TYPES --------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup RowConstraintSolution_TYPES RowConstraintSolution-related types
 *  @{ */

 using Vec_RowConstraintSolution = std::vector< RowConstraintSolution >;
 ///< a vector of RowConstraintSolution

 using c_Vec_RowConstraintSolution =
   const std::vector< RowConstraintSolution >;
 ///< a const vector of RowConstraintSolution

/** @}  end( group( RowConstraintSolution_TYPES ) ) */
/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup RowConstraintSolution_CLASSES Classes in RowConstraintSolution.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*--------------------- CLASS RowConstraintSolution ------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// a solution (dual values of the RowConstraint) of a Block
/** The RowConstraintSolution class represents a dual solution of a Block
 * whose Constraint are all RowConstraint. It is able to store the dual values
 * of the static and dynamic RowConstraint of a Block. The main characteristic
 * of RowConstraintSolution is that of entirely relying on the "abstract
 * representation" of the Block to work, which means that it can in principle
 * be used with any Block, and in particular with those that only have the
 * "abstract representation", like AbstractBlock.
 *
 * Conversely, this may not necessarily play well with Block that rely on
 * a "physical representation" of the solution information, since the
 * information saved here may not be enough to fully reconstruct it
 * (although it well may).
 *
 * A group of the cones of vectors of the core [see VectorConeConstraint] keeps
 * its slot among the groups, with k values per cone instead of one: its values
 * are the duals of its cones one after the other, and its offsets [see
 * get_static_cone_offsets()] say where each cone starts, the last one being
 * the number of values (k may differ from cone to cone). A static group has
 * one vector of offsets, a dynamic group one per cell. Each group also has its
 * kind [see get_static_cone_kinds()], -1 for a group of RowConstraint and the
 * ConeConstraint::cone_kind of its cones otherwise [see
 * inspection::cone_kind_of()], read from the type of the group (hence known
 * also for an empty one) if the cones are exactly of a class of the core. A
 * static group of a class derived from one is taken as well, its kind read
 * from its first cone; an empty such group, whose type says nothing, and the
 * cells of a dynamic group of such a class, which cannot be walked without
 * their type, are refused with std::logic_error, as a group of an unknown type
 * is. write() compares the kind of every group with that of the Block, the
 * offsets of a static group exactly and those of a dynamic cell on the cones
 * held by both, and throws std::logic_error on a difference, while read()
 * re-initializes this Solution from the Block on it; a dynamic cell of cones
 * is padded as one of rows is, the cones beyond the stored ones getting a zero
 * dual. The kinds and offsets are serialized only if some group is of cones,
 * as StaticConeKinds and DynamicConeKinds (int, over NumberStaticGroups and
 * NumberDynamicGroups) and StaticConeOffsets / StaticConeOffsetsStart and
 * DynamicConeOffsets / DynamicConeOffsetsStart (int, one vector per static
 * group and per dynamic cell, as StaticDuals and DynamicDuals), so that a
 * Solution with no cone is written as before, and a file without them has no
 * group of cones. */

class RowConstraintSolution : public Solution {

/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

public:

/*--------------------------------------------------------------------------*/
/*---------------------------- CONSTRUCTOR ---------------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructor and destructor
 *  @{ */

  /// constructor of RowConstraintSolution, does nothing

 RowConstraintSolution() : Solution() { }

/*--------------------------------------------------------------------------*/

 RowConstraintSolution( const RowConstraintSolution & ) : Solution() {
  throw( std::invalid_argument( "Trying to copy RowConstraintSolution" ) );
 }
 ///< copy constructor, so that it cannot be used
 /**< inhibit copy constructor */

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 virtual void deserialize( const netCDF::NcGroup & group ) override final;

/*--------------------------------------------------------------------------*/

 virtual ~RowConstraintSolution();  ///< destructor

/** @} ---------------------------------------------------------------------*/
/*------- METHODS DESCRIBING THE BEHAVIOR OF A RowConstraintSolution -------*/
/*--------------------------------------------------------------------------*/
 /// a RowConstraintSolution holds values of the Constraint [see adapts()]
 [[nodiscard]] Modification::ModConcern adapts( void ) const override {
  return( Modification::eModCnsSet );
  }

/*--------------------------------------------------------------------------*/
/** @name Methods describing the behavior of a RowConstraintSolution
 *  @{ */

 /// read the RowConstraintSolution from the given Block
 /** This method reads the dual solution of the given Block and stores it in
  * this RowConstraintSolution. For this method to be used, it is required
  * that:
  *
  * 1) the abstract representation of the RowConstraint of the Block has been
  *    generated; and
  *
  * 2) this RowConstraintSolution has been initialized to represent a dual
  *    solution of the given Block. This should normally mean that this
  *    RowConstraintSolution was obtained from a call to the method
  *    get_Solution() of the Block associated with this RowConstraintSolution.
  */

 virtual void read( const Block * const block ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// write the RowConstraintSolution in the given Block
 /** This method writes the solution currently stored in this
  * RowConstraintSolution into the given Block. For this method to be used, it
  * is required that:
  *
  * 1) the abstract representation of the RowConstraint of the Block has been
  *    generated; and
  *
  * 2) this RowConstraintSolution has been initialized to represent a solution
  *    of the given Block. This should normally mean that this
  *    RowConstraintSolution was obtained from a call to the method
  *    get_Solution() of the Block associated with this RowConstraintSolution.
  */

 virtual void write( Block * const block ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// serialize a RowConstraintSolution into a netCDF::NcGroup
 /** Serialize a RowConstraintSolution into a netCDF::NcGroup, with the
  * following format:
  *
  * - The dimension "xxx" containing ... The dimension
  *   is optional, if it is not specified then the corresponding variable
  *   "yyy" is not read
  *
  *
  * - The variable "yyy", of type double and indexed over the
  *   dimension xxx. The variable is optional, if it is not specified
  *   then ...
  */

 virtual void serialize( netCDF::NcGroup & group ) const override final;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns a scaled version of this RowConstraintSolution
 /** This method constructs and returns a scaled version of this
  * RowConstraintSolution. The new RowConstraintSolution will have the same
  * structure of this RowConstraintSolution. This means that the newly created
  * RowConstraintSolution will be equal to this RowConstraintSolution except
  * for the dual value of the RowConstraint. For each RowConstraint whose dual
  * value "v" is stored in this RowConstraintSolution, the newly created
  * RowConstraintSolution will store the value "factor * v". */

 virtual RowConstraintSolution * scale( double factor ) const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// stores a scaled version of the given RowConstraintSolution
 /** This method stores a scaled version of the RowConstraintSolution provided
  * as argument into this RowConstraintSolution. This RowConstraintSolution is
  * completely destroyed and its structure is reconstructed to be the same as
  * that of the given RowConstraintSolution. This RowConstraintSolution will
  * then be equal to the given RowConstraintSolution except for the dual
  * values of the RowConstraint. For each RowConstraint whose dual value "v"
  * is stored in the RowConstraintSolution provided as argument, this
  * RowConstraintSolution will store the value "factor * v". */

 virtual void scale( const RowConstraintSolution * const solution ,
                     const double factor );

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// drops the dual values of dynamic RowConstraint that have been removed
 /** Drops the dual values of the RowConstraint that were in the given
  * positions of the given cell of a group of dynamic Constraint of the given
  * Block, which is the Block of this RowConstraintSolution or one nested in
  * it: the cell is searched for by its address, in this Solution and then in
  * the nested ones, and what is left of the values of that cell keeps
  * matching the RowConstraint that are left in it
  * [see Solution::drop_dynamic_values()]. */

 bool drop_dynamic_values( const Block * const block , const void * cell ,
			  const Block::Subset & positions ,
			  std::vector< double > & dropped ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// adds a multiple of the given Solution to this Solution
 /** This method adds a multiple of the dual values of the RowConstraint
  * stored in the Solution provided as argument to the values stored in this
  * Solution. The Solution provided as argument must have the same structure
  * as this Solution. If the dual value associated with a RowConstraint is "v"
  * in this Solution and "v2" in the Solution provided as argument, then it
  * will become "v + multiplier * v2" in this Solution. The structure is
  * checked on the whole tree of nested Solutions before any value is
  * changed: if it differs, std::logic_error is thrown and this Solution is
  * as it was. */

 virtual void sum( const Solution * solution , double multiplier ) override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/

 virtual RowConstraintSolution * clone( bool empty = false ) const override;

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the dual values of the *static* Constraint
 /** Method for reading the dual values of the *static* Constraint of the
  * Block associated with this Solution. The i-th entry of the returned vector
  * corresponds to the i-th group of static Constraint of the Block, and holds
  * the dual values of its RowConstraint in storage order: for a
  * boost::multi_array this is the order of its data(), and for a group whose
  * cells are std::vector it is cell by cell. The group may hold the
  * RowConstraint or pointers to them. A group of ConeConstraint has k
  * values per cone, where get_static_cone_offsets() says. */

 const std::vector< std::vector< double > > &
 get_static_constraint_dual_values( void ) const {
  return( static_constraint_dual_values );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the dual values of the *dynamic* Constraint
 /** Method for reading the dual values of the *dynamic* Constraint of the
  * Block associated with this Solution. The i-th entry of the returned vector
  * corresponds to the i-th group of dynamic Constraint of the Block, and has
  * one std::vector of double per cell of its grid, in storage order, holding
  * the dual values of the RowConstraint of the std::list of that cell in list
  * order. The vector of a cell may be longer than the list, if the list was
  * longer when the values were read. A group of ConeConstraint has k values
  * per cone, where get_dynamic_cone_offsets() says. */

 const std::vector< std::vector< std::vector< double > > > &
 get_dynamic_constraint_dual_values( void ) const {
  return( dynamic_constraint_dual_values );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the kind of each group of static Constraint
 /** -1 for a group of RowConstraint, the ConeConstraint::cone_kind of its
  * cones for a group of ConeConstraint; empty, or shorter than the number
  * of groups, means -1 for the groups not there. */

 const std::vector< int > & get_static_cone_kinds( void ) const {
  return( static_cone_kinds );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the kind of each group of dynamic Constraint
 /** As get_static_cone_kinds(), for the dynamic groups. */

 const std::vector< int > & get_dynamic_cone_kinds( void ) const {
  return( dynamic_cone_kinds );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the offsets of the cones of each group of static Constraint
 /** For a group of ConeConstraint, the position in its values of the first
  * dual of each cone, and one past the last; empty for a group of
  * RowConstraint (and for a group of cones read as nothing, meaning no
  * cone). */

 const std::vector< std::vector< int > > &
 get_static_cone_offsets( void ) const {
  return( static_cone_offsets );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the offsets of the cones of each cell of each dynamic group
 /** As get_static_cone_offsets(), with one vector per cell. */

 const std::vector< std::vector< std::vector< int > > > &
 get_dynamic_cone_offsets( void ) const {
  return( dynamic_cone_offsets );
  }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// returns the vector of inner sub-Solutions of this RowConstraintSolution
 /** Method for reading the vector of inner sub-Solutions of this
  * Solution. */

 c_Vec_RowConstraintSolution & get_nested_solutions( void ) const {
  return( nested_solutions );
  }

/** @} ---------------------------------------------------------------------*/
/*---- METHODS FOR LOADING, PRINTING & SAVING THE RowConstraintSolution ----*/
/*--------------------------------------------------------------------------*/
/** @name Methods for printing the RowConstraintSolution
 *  @{ */

 /// friend operator<<(), dispatching to virtual protected print()
 /** Not really a method, but a friend operator<<() that just dispatches the
  * ostream to the protected virtual method print(). This way the
  * operator<<() is defined for each RowConstraintSolution, but its behavior
  * can be customized by derived classes. */

 friend std::ostream& operator<< ( std::ostream& out ,
                                   const RowConstraintSolution &o ) {
  o.print( out );
  return( out );
  }

/** @} ---------------------------------------------------------------------*/
/*-------------------- PROTECTED PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

protected:

/*--------------------------------------------------------------------------*/
/*-------------------------- PROTECTED METHODS -----------------------------*/
/*--------------------------------------------------------------------------*/

 /// throws std::logic_error if \p other cannot be summed to this Solution
 /** All that sum() checks, at this level and in every nested Solution,
  * changing nothing; an empty Solution takes any \p other. */

 void check_sum( const RowConstraintSolution & other ) const;

/*--------------------------------------------------------------------------*/

 /// adds \p multiplier times \p other, which check_sum() has accepted

 void add( const RowConstraintSolution & other , double multiplier );

/*--------------------------------------------------------------------------*/

 /// reads (if read) or writes the dual values of the static Constraint

 void apply_static( const Block * const block , const bool read );

/*--------------------------------------------------------------------------*/

 /// reads (if read) or writes the dual values of the dynamic Constraint

 void apply_dynamic
 ( const Block * const block , const bool read ,
   const RowConstraint::RHSValue default_dual_value = 0 );

/*--------------------------------------------------------------------------*/

 /// initialize the solution from the given Block
 /** This method initializes this RowConstraintSolution in order for it
  * to be ready to store a solution of that Block. If "read" is true,
  * the current solution of the Block is also read and stored into
  * this Solution. */

 void initialize( const Block * const block , bool read );

/*--------------------------------------------------------------------------*/

 void initialize_static_constraint_dual_values( const Block * const block ,
                                                bool read );

/*--------------------------------------------------------------------------*/

 void initialize_dynamic_constraint_dual_values( const Block * const block ,
                                                 bool read );

/*--------------------------------------------------------------------------*/

 /// empties the structure of this Solution
 /** This method resizes to 0 the vectors static_constraint_dual_values,
  * dynamic_constraint_dual_values and nested_solutions. */

 void delete_vectors();

/*--------------------------------------------------------------------------*/

 /// returns true if and only if this RowConstraintSolution is empty
 /** A RowConstraintSolution is empty if and only if its structure is empty.
  * That is, it is empty if and only if the vectors returned by
  * get_static_constraint_dual_values(), get_dynamic_constraint_dual_values()
  * and get_nested_solutions() are all empty.
  *
  * @return true if and only if this RowConstraintSolution is empty. */

 bool empty() const {
  return( ( nested_solutions.empty() ) &&
          ( static_constraint_dual_values.empty() ) &&
          ( dynamic_constraint_dual_values.empty() ) );
  }

/*--------------------------------------------------------------------------*/

/** @name Protected methods for printing and serializing
    @{ */

 /// print information about the RowConstraintSolution on an ostream
 /** Protected method intended to print information about the
  * RowConstraintSolution; it is virtual so that derived classes can
  * print their specific information in the format they choose. */

 virtual void print( std::ostream &output ) const override {
  output << "RowConstraintSolution [" << this << "]";
  }

/** @} ---------------------------------------------------------------------*/
/*---------------------------- PRIVATE FIELDS ------------------------------*/
/*--------------------------------------------------------------------------*/

 std::vector< std::vector< double > > static_constraint_dual_values;
 ///< the dual values of the static Constraint, one vector per group

 std::vector< std::vector< std::vector< double > > >
  dynamic_constraint_dual_values;
 ///< the dual values of the dynamic Constraint, one vector per cell per group

 std::vector< int > static_cone_kinds;
 ///< the kind of each static group, -1 for one of RowConstraint

 std::vector< int > dynamic_cone_kinds;
 ///< the kind of each dynamic group, -1 for one of RowConstraint

 std::vector< std::vector< int > > static_cone_offsets;
 ///< the offsets of the cones of each static group

 std::vector< std::vector< std::vector< int > > > dynamic_cone_offsets;
 ///< the offsets of the cones of each cell of each dynamic group

 Vec_RowConstraintSolution nested_solutions;
 ///< vector of RowConstraintSolutions of the nested Blocks

/*--------------------------------------------------------------------------*/

 SMSpp_insert_in_factory_h;

/*--------------------------------------------------------------------------*/

};  // end( class( RowConstraintSolution ) )

/** @} end( group( RowConstraintSolution_CLASSES ) ) -----------------------*/
/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* RowConstraintSolution.h included */

/*--------------------------------------------------------------------------*/
/*-------------------- End File RowConstraintSolution.h --------------------*/
/*--------------------------------------------------------------------------*/
