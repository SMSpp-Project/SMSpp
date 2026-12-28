/*--------------------------------------------------------------------------*/
/*------------------------ File AbstractBlock.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the AbstractBlock class.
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

#include <boost/algorithm/string.hpp> // Used in read()

#include "AbstractBlock.h"

#include "BlockInspection.h"

#include <algorithm>
#include <iomanip>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>


#include "ColVariable.h"

#include "LinearFunction.h"
#include "QuadFunction.h"
#include "FRowConstraint.h"
#include "OneVarConstraint.h"

#include "FRealObjective.h"

#include "ColVariableSolution.h"
#include "RowConstraintSolution.h"
#include "ColRowSolution.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

using v_coeff_pair = LinearFunction::v_coeff_pair;
using v_coeff_triple = DQuadFunction::v_coeff_triple;
using v_off_diag_term = QuadFunction::v_off_diag_term;

/*--------------------------------------------------------------------------*/
/*------------------------------- FUNCTIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// says that the container a group views belongs to the Block, and how it goes

template< class C >
static void own_storage( const std::unique_ptr< BaseGroup > & group , C * c )
{
 if( group )
  group->set_storage_deleter( [ c ]( void ) { delete c; } );
 }

/*--------------------------------------------------------------------------*/
/// calls the right function on each element of a group of :RowConstraint
/** Calls frow() on each element of the group if these are FRowConstraint, and
 * onevar() on each of them if these are one of the concrete
 * :OneVarConstraint of the core; returns false, having done nothing, if the
 * elements are of none of those types. */

template< class FR , class FO >
bool for_each_RowConstraint( const BaseGroup & group , FR frow , FO onevar )
{
 return( group.for_each_as< FRowConstraint >( frow ) ||
	 for_each_as_any_of< BoxConstraint , LB0Constraint , UB0Constraint ,
			     LBConstraint , UBConstraint , NNConstraint ,
			     NPConstraint , ZOConstraint >( group , onevar ) );
 }

/*--------------------------------------------------------------------------*/
/// as for_each_RowConstraint(), with the name of each element beside it
/** Calls frow( name , element ) or onevar( name , element ), the name being
 * the one the group gives the element [see inspection::name_of()]. */

template< class FR , class FO >
bool for_each_named_RowConstraint( const BaseGroup & group , FR frow ,
				   FO onevar )
{
 return( inspection::for_each_named_as< FRowConstraint >( group , frow ) ||
	 inspection::for_each_named_as_any_of<
	  BoxConstraint , LB0Constraint , UB0Constraint , LBConstraint ,
	  UBConstraint , NNConstraint , NPConstraint ,
	  ZOConstraint >( group , onevar ) );
 }

/*--------------------------------------------------------------------------*/
/// as for_each_named_as_any_of() on the cones of the core, for any layout
/** for_each_named_as() finds the cells of a group whose cells are
 * collections by their exact type, which a class derived from a cone of
 * the core is not; such a group is walked by for_each_cone(), in storage
 * order, the sizes of the cells telling the cell and the position of each
 * cone, hence its name. */

template< class F >
bool for_each_named_cone( const BaseGroup & group , F f )
{
 if( inspection::for_each_named_as_any_of<
      SOConeConstraint , RotatedSOConeConstraint , ExponentialConeConstraint ,
      PowerConeConstraint >( group , f ) )
  return( true );

 BaseGroup::Index c = 0;
 BaseGroup::Index p = 0;
 return( inspection::for_each_cone( group , [ & ]( auto & cone ) {
   while( p >= group.get_cell_size( c ) ) {
    ++c;
    p = 0;
    }
   f( inspection::name_of_cell( group , c , p++ ) , cone );
   } ) );
 }

/*--------------------------------------------------------------------------*/
/// the message of \p where for a group of Constraint it cannot take
/** A group of a ConeConstraint that is none of the cones of the core (its
 * class derives from ConeConstraint or VectorConeConstraint directly) is
 * said to be one, naming the cone; any other group is said to be of none
 * of the classes taken. */

std::string unknown_group( const std::string & where ,
			   const BaseGroup & group )
{
 const std::string which = group.is_dynamic() ? "dynamic" : "static";
 if( group.get_num_elements() && group.elements_are< ConeConstraint >() )
  return( where + ": some " + which + " ConeConstraint is a " +
	  static_cast< const ConeConstraint * >(
				    group.get_Constraint( 0 ) )->cone_name()
	  + ", which is not one of the cones of the core" );
 return( where + ": some " + which + " Constraint not FRowConstraint, "
	 ":OneVarConstraint or ConeConstraint" );
 }

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register AbstractBlock to the Block factory

SMSpp_insert_in_factory_cpp_1( AbstractBlock );

/*--------------------------------------------------------------------------*/
/*---------------------- METHODS of AbstractBlock --------------------------*/
/*--------------------------------------------------------------------------*/

AbstractBlock::~AbstractBlock()
{
 // first, clear() all Constraint: each group says what it holds, hence no
 // type has to be enumerated here
 auto clear_them = [ this ]( const Vec_Group & groups , Index first ) {
  for( auto & group : groups )
   if( group && ( ! group->is_indirect() ) &&
       ( group->get_index() >= first ) )
    group->for_each( []( Constraint & cnst ) { cnst.clear(); } );
  };

 clear_them( get_static_constraint_groups() , get_first_static_Constraint() );
 clear_them( get_dynamic_constraint_groups() ,
	     get_first_dynamic_Constraint() );

 // then clear the Objective
 if( ( ! is_Objective_reserved() ) && get_objective() )
  get_objective()->clear();

 // and delete the one this Block made, by read_lp(), read_mps() or
 // mirror(), even if it has been replaced since: one given to it with
 // set_objective() is deleted by whoever made it [see Block::set_objective()]
 delete_own_obj();

 // now delete all the inner Block
 for( Index i = get_first_inner_Block() ; i < v_Block.size() ; ++i )
  delete v_Block[ i ];

 v_Block.clear();

 // now delete the containers this Block owns: each of them was registered
 // here, and its group was told then how to dispose of it, so nothing has to
 // be said here about their types. A container somebody else owns has no
 // deleter and is left alone
 auto dispose_of = []( const Vec_Group & groups , Index first ) {
  for( auto & group : groups )
   if( group && ( group->get_index() >= first ) )
    group->delete_storage();
  };

 dispose_of( get_static_constraint_groups() , get_first_static_Constraint() );
 dispose_of( get_dynamic_constraint_groups() ,
	     get_first_dynamic_Constraint() );
 dispose_of( get_static_variable_groups() , get_first_static_Variable() );
 dispose_of( get_dynamic_variable_groups() , get_first_dynamic_Variable() );

 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::delete_own_obj( void )
{
 if( ! f_own_obj )
  return;

 // cleared first, as the Objective of the Block is in the destructor, so
 // that deleting it does not touch Variable that may be gone already
 f_own_obj->clear();
 delete f_own_obj;
 f_own_obj = nullptr;
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::load( std::istream & input , char frmt )
{
 if( ( ! frmt ) || ( frmt == 'M' ) ) {
  read_mps( input );
  return;
  }

 if( frmt == 'L' ) {
  read_lp( input );
  return;
  }

 throw( std::invalid_argument( "AbstractBlock::read: unsupported file format"
                               ) );
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::is_feasible( bool useabstract , Configuration * fsbc )
{
 // compute the accuracy parameter- - - - - - - - - - - - - - - - - - - - - -
 double eps = DefaultFeasTol;
 bool rel_viol = true;

 // Try to extract, from "c", the parameters that determine feasibility.
 // If it succeeds, it sets the values of the parameters and returns
 // true. Otherwise, it returns false.
 auto extract_parameters = [ & eps , & rel_viol ]( Configuration * c )
  -> bool {
  if( auto tc = dynamic_cast< SimpleConfiguration< double > * >( c ) ) {
   eps = tc->f_value;
   return( true );
   }
  if( auto tc = dynamic_cast< SimpleConfiguration<
      std::pair< double , int > > * >( c ) ) {
   eps = tc->f_value.first;
   rel_viol = tc->f_value.second;
   return( true );
   }
  return( false );
  };

 if( ( ! extract_parameters( fsbc ) ) && f_BlockConfig )
  // if the given Configuration is not valid, try the one from the BlockConfig
  extract_parameters( f_BlockConfig->f_is_feasible_Configuration );

 bool feas = true;

 // a direction is feasible if it satisfies the homogeneous version of the
 // Constraint: with a finite right-hand side the row must not grow along the
 // ray, with a finite left-hand side it must not shrink, and an infinite
 // side asks nothing at all
 auto check_direction = [ & feas , eps ]( const RowConstraint & cnst ,
                                          double value ) {
                         double viol = 0;
                         if( cnst.get_rhs() < RowConstraint::RHSINF )
                          viol = value;
                         if( cnst.get_lhs() > - RowConstraint::RHSINF )
                          viol = std::max( viol , - value );
                         feas = ( viol <= eps ); };

 // check if a OneVarConstraint is satisfied, but without computing it; the
 // row of a OneVarConstraint is the Variable itself, hence its homogeneous
 // version is the value of the Variable
 auto check_feasibility = [ & feas , eps , rel_viol , this ,
                            & check_direction ]( auto & cnst ) {
                           if( ( ! feas ) || cnst.is_relaxed() )
                            return;
                           if( f_is_direction ) {
                            check_direction( cnst ,
                             static_cast< ColVariable * >(
                              cnst.get_active_var( 0 ) )->get_value() );
                            return;
                            }
                           feas = ( ( rel_viol ? cnst.rel_viol() :
                                      cnst.abs_viol() ) <= eps ); };

 // a direction is checked against the homogeneous version of the row. For a
 // linear one that is the row without its constant term. For a quadratic one
 // the row is worth ( q . d ) alpha + ( d^T Q d ) alpha^2 along the ray, hence
 // the sign of d^T Q d decides: negative, the row goes to minus infinity and
 // only an infinite left-hand side survives it; positive, it goes to plus
 // infinity and only an infinite right-hand side does; zero, what is left is
 // the linear term and the rule is the linear one. Anything else has no
 // homogeneous version to be checked against
 auto check_direction_frow = [ & feas , eps , & check_direction ]
                             ( FRowConstraint & cnst ) {
  auto f = cnst.get_function();

  if( auto lf = memo_cast< LinearFunction * >( f ) ) {
   check_direction( cnst , lf->get_value() - lf->get_constant_term() );
   return;
   }

  if( auto qf = memo_cast< DQuadFunction * >( f ) ) {
   double quad = 0;
   double lin = 0;
   for( Index i = 0 ; i < qf->get_num_active_var() ; ++i ) {
    const double di = static_cast< const ColVariable * >(
                                    qf->get_active_var( i ) )->get_value();
    quad += qf->get_quadratic_coefficient( i ) * di * di;
    lin += qf->get_linear_coefficient( i ) * di;
    }

   if( quad < - eps ) {
    feas = ( cnst.get_lhs() <= - RowConstraint::RHSINF );
    return;
    }
   if( quad > eps ) {
    feas = ( cnst.get_rhs() >= RowConstraint::RHSINF );
    return;
    }

   check_direction( cnst , lin );
   return;
   }

  throw( std::logic_error( "AbstractBlock::is_feasible: a direction is only "
                           "checked against linear or diagonal quadratic "
                           "Constraint" ) );
  };

 // check if a FRowConstraint is satisfied
 auto check_frow = [ & feas , eps , rel_viol , this ,
                     & check_direction_frow ]
                   ( FRowConstraint & cnst ) {
                    if( ( ! feas ) || cnst.is_relaxed() )
                     return;
                    if( auto ret = cnst.compute() ;
                        ( ret <= FRowConstraint::kUnEval ) ||
                        ( ret > FRowConstraint::kOK ) ) {
                     feas = false;
                     return;
                     }
                    if( f_is_direction ) {
                     check_direction_frow( cnst );
                     return;
                     }
                    feas = ( ( rel_viol ? cnst.rel_viol() :
                               cnst.abs_viol() ) <= eps ); };

 // check if a ConeConstraint is satisfied; a direction is checked against
 // the homogeneous version of the cone, F d in K, since the recession cone
 // of a closed convex cone is the cone itself
 auto check_cone = [ & feas , eps , rel_viol , this ]( auto & cnst ) {
  if( ( ! feas ) || cnst.is_relaxed() )
   return;
  using T = std::decay_t< decltype( cnst ) >;
  if( ! f_is_direction ) {
   feas = ConeConstraint::is_feasible( cnst , eps , rel_viol );
   return;
   }
  const auto k = cnst.get_dimension();
  if( ! T::valid( k ) ) {
   feas = false;
   return;
   }
  // F d from the nonzeros of F, never as ( F d + g ) - g, which would lose
  // the entries of F d below the ulp of g
  std::vector< double > y( k , 0 );
  const auto & vars = cnst.get_variables();
  for( const auto & t : cnst.get_terms() )
   y[ t.row ] += t.coeff * vars[ t.var ]->get_value();
  double viol;
  if constexpr( std::is_same_v< T , PowerConeConstraint > )
   viol = T::cone_viol( y.data() , k , cnst.get_alpha() );
  else
   viol = T::cone_viol( y.data() , k );
  if( rel_viol )
   viol = ConeConstraint::relative_violation( viol , y.data() , k );
  feas = ( viol <= eps );
  };

 // the static Constraints of the Block - - - - - - - - - - - - - - - - - - -
 // note: AbstractBlock::is_feasible() is now checking *all* the abstract
 //       representation, both the "reserved" part and all the rest. another
 //       approach would be to leave the "reserved" part to derived classes
 //       and only test here the "non reserved" part. This might be
 //       fractionally more efficient but it would require every derived
 //       class to implement is_feasible(); so far we prefer the general
 //       even if possibly slower solution
 for( const auto & group : get_static_constraint_groups() ) {
  if( ! group )
   continue;
  if( ( ! for_each_RowConstraint( *group , check_frow , check_feasibility ) )
      && ( ! inspection::for_each_cone( *group , check_cone ) ) )
   throw( std::logic_error( unknown_group( "AbstractBlock::is_feasible" ,
					   *group ) ) );
  if( ! feas )
   return( false );
  }

 // the static Variables of the Block - - - - - - - - - - - - - - - - - - - -
 // see above for comments
 auto check_variable = [ & feas , eps ]( ColVariable & var ) {
  feas = feas && var.is_feasible( eps ); };

 for( const auto & group : get_static_variable_groups() ) {
  if( ! group )
   continue;
  if( ! group->for_each_as< ColVariable >( check_variable ) )
   throw( std::logic_error( "some static Variable not ColVariable" ) );
  if( ! feas )
   return( false );
  }

 // the dynamic Constraints of the Block-  - - - - - - - - - - - - - - - - - -
 // see above for comments
 for( const auto & group : get_dynamic_constraint_groups() ) {
  if( ! group )
   continue;
  if( ( ! for_each_RowConstraint( *group , check_frow , check_feasibility ) )
      && ( ! inspection::for_each_cone( *group , check_cone ) ) )
   throw( std::logic_error( unknown_group( "AbstractBlock::is_feasible" ,
					   *group ) ) );
  if( ! feas )
   return( false );
  }

 // the dynamic Variables of the Block- - - - - - - - - - - - - - - - - - - -
 // see above for comments
 for( const auto & group : get_dynamic_variable_groups() ) {
  if( ! group )
   continue;
  if( ! group->for_each_as< ColVariable >( check_variable ) )
   throw( std::logic_error( "some dynamic Variable not ColVariable" ) );
  if( ! feas )
   return( false );
  }

 // the inner Blocks - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 //!! for( Index i = get_first_inner_Block() ; i < v_Block.size() ; ++i )
 // see above for comments
 for( auto bi : v_Block )
  if( ! bi->is_feasible( useabstract ) )
   return( false );

 return( true );

 }  // end( AbstractBlock::is_feasible )

/*--------------------------------------------------------------------------*/

void AbstractBlock::check_Variable( Variable * var )
{
 if( var->get_Block() != this )
  std::cout << std::endl << "Variable " << var
            << " not of the right Block";

 for( Index as = 0 ; as < var->get_num_active() ; ++as ) {
  auto tvdi = var->get_active( as );
  if( tvdi->is_active( var ) >= tvdi->get_num_active_var() )
   std::cout << std::endl << "Variable " << var
             << " not active in its " << as << "-th active stuff";
  }
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::check_Constraint( Constraint * cnst )
{
 if( cnst->get_Block() != this )
  std::cout << std::endl << "Constraint " << cnst
            << " not of the right Block";

 for( Index av = 0 ; av < cnst->get_num_active_var() ; ++av ) {
  auto var = cnst->get_active_var( av );
  if( var->is_active( cnst ) >= var->get_num_active() )
   std::cout << std::endl << "Constraint " << cnst
             << " not active in its " << av << "-th active Variable";
  }
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::check_Objective( Objective * obj )
{
 if( obj->get_Block() != this )
  std::cout << std::endl << "Objective " << obj << " not of the right Block";

 for( Index av = 0 ; av < obj->get_num_active_var() ; ++av ) {
  auto var = obj->get_active_var( av );
  if( var->is_active( obj ) >= var->get_num_active() )
   std::cout << std::endl << "Objective " << obj
             << " not active in its " << av << "-th active Variable";
  }
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::is_correct( void )
{
 auto check_var = [ this ]( ColVariable & var ) { check_Variable( & var ); };

 auto check_cnst = [ this ]( auto & cnst ) { check_Constraint( & cnst ); };

 // the Variables of the Block- - - - - - - - - - - - - - - - - - - - - - - -
 for_each_variable_group( [ & check_var ]( const BaseGroup & group ) {
   if( ! group.for_each_as< ColVariable >( check_var ) )
    throw( std::logic_error( std::string( "some " ) +
			     ( group.is_dynamic() ? "dynamic" : "static" ) +
			     " Variable not ColVariable" ) );
   } );

 // the Constraints of the Block- - - - - - - - - - - - - - - - - - - - - - -
 for_each_constraint_group( [ & check_cnst ]( const BaseGroup & group ) {
   if( ( ! for_each_RowConstraint( group , check_cnst , check_cnst ) ) &&
       ( ! inspection::for_each_cone( group , check_cnst ) ) )
    throw( std::logic_error( unknown_group( "AbstractBlock::is_correct" ,
					    group ) ) );
   } );

 // the Objective of the Block- - - - - - - - - - - - - - - - - - - - - - - -
 if( auto obj = get_objective() )
  check_Objective( obj );

 // check every sub-Block of AbstractBlock - - - - - - - - - - - - - - - - -

 for( Index i = 0 ; i < get_number_nested_Blocks() ; ++i ) {
  auto sb = get_nested_Block( i );
  if( sb->get_f_Block() != this )
   std::cout << std::endl << "sub-Block " << i << " has wrong father";
  if( auto asb = dynamic_cast< AbstractBlock * >( sb ) )
   asb->is_correct();
  }
 }  // end( AbstractBlock::is_correct )

/*--------------------------------------------------------------------------*/

Solution * AbstractBlock::get_Solution( Configuration * csolc, bool emptys )
{

 auto config = dynamic_cast< SimpleConfiguration< int > * >( csolc );

 if( ( ! config ) && f_BlockConfig )
  config = dynamic_cast< SimpleConfiguration< int > * >(
   f_BlockConfig->f_solution_Configuration );

 auto solution_type = config ? config->f_value : 0;

 Solution * sol = nullptr;
 switch( solution_type ) {
  case 1:
   sol = new RowConstraintSolution;
   break;
  case 2:
   sol = new ColRowSolution;
   break;
  default:
   sol = new ColVariableSolution;
  }

 if( ! emptys )
  sol->read( this );
 
 return( sol );
 }

/*--------------------------------------------------------------------------*/

/* Writes v with the fewest digits that read back as v: a model file is read
 * by somebody else, so a number in it has to be the number that was written
 * and not the six digits the default precision of a stream gives. */

static void put_double( std::ostream & output , double v )
{
 std::ostringstream s;
 for( int p = 15 ; p <= 17 ; ++p ) {
  s.str( std::string() );
  s.clear();
  s << std::setprecision( p ) << v;
  if( std::stod( s.str() ) == v )
   break;
  }
 output << s.str();
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::refuse_cones( const std::string & where ) const
{
 // a cone has no form in an LP or MPS file, and leaving it out would write
 // another model; an empty group of cones changes nothing
 auto check = [ & where ]( const Vec_Group & groups ) {
  for( const auto & group : groups )
   if( group && group->get_num_elements() &&
       ( inspection::cone_kind_of( *group ) >= 0 ) )
    throw( std::invalid_argument( where + ": the " +
				  static_cast< const ConeConstraint * >(
				   group->get_Constraint( 0 ) )->cone_name()
				  + " of a ConeConstraint cannot be "
				  "written in LP/MPS format" ) );
  };
 check( get_static_constraint_groups() );
 check( get_dynamic_constraint_groups() );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::file_model( std::vector< f_column > & columns ,
				std::vector< f_row > & rows ,
				const std::string & where ) const
{
 refuse_cones( where );

 /* A model file has no notion of groups: every column and every row is one
  * of a list, and what says which is which is its name. The names are those
  * the groups give [see inspection::name_of()], with the indices joined by
  * underscores, since neither format takes brackets or spaces inside a name.
  * The order is the order the elements are stored in, so that writing the
  * same Block twice gives the same file and reading one back gives the
  * columns in the order they had. */

 /* A group that has no name is named after its index, and a group of
  * columns and one of rows can well have the same index: the marker of the
  * two is therefore not the same, or a file would have a row and a column
  * both called g0_1 and no reader could tell which of them a name means. */

 const inspection::name_format cfmt = { "_" , "" , "v" , "" };
 const inspection::name_format rfmt = { "_" , "" , "c" , "" };

 auto do_columns = [ & columns , & cfmt ]( const Vec_Group & groups ) {
  for( const auto & group : groups ) {
   if( ! group )
    continue;
   inspection::for_each_named_as< ColVariable >( *group ,
    [ & columns ]( const std::string & n , ColVariable & v ) {
     columns.emplace_back( & v , n ); } , cfmt );
   }
  };

 do_columns( get_static_variable_groups() );
 do_columns( get_dynamic_variable_groups() );

 auto do_rows = [ & rows , & rfmt ]( const Vec_Group & groups ) {
  for( const auto & group : groups ) {
   if( ! group )
    continue;
   inspection::for_each_named_as< FRowConstraint >( *group ,
    [ & rows ]( const std::string & n , FRowConstraint & c ) {
     rows.emplace_back( & c , n ); } , rfmt );
   }
  };

 do_rows( get_static_constraint_groups() );
 do_rows( get_dynamic_constraint_groups() );

 }  // end( AbstractBlock::file_model )

/*--------------------------------------------------------------------------*/

void AbstractBlock::file_bounds( const std::vector< f_column > & columns ,
				 std::vector< f_bound > & bounds ) const
{
 /* What a column has of its own, tightened by the :OneVarConstraint that are
  * written on it: both formats say the bounds of a column in one place of
  * their own, and not as a row. */

 std::map< const ColVariable * , Index > where;
 bounds.resize( columns.size() );

 for( Index i = 0 ; i < columns.size() ; ++i ) {
  where[ columns[ i ].first ] = i;
  bounds[ i ] = { columns[ i ].first->get_lb() ,
		  columns[ i ].first->get_ub() };
  }

 auto tighten = [ & where , & bounds ]( const Vec_Group & groups ) {
  for( const auto & group : groups ) {
   if( ! group )
    continue;
   for_each_as_any_of< BoxConstraint , LB0Constraint , UB0Constraint ,
		       LBConstraint , UBConstraint , NNConstraint ,
		       NPConstraint , ZOConstraint >( *group ,
    [ & where , & bounds ]( OneVarConstraint & c ) {
     auto it = where.find( static_cast< const ColVariable * >(
					       c.get_active_var( 0 ) ) );
     if( it == where.end() )
      return;
     auto & b = bounds[ it->second ];
     b.first = std::max( b.first , double( c.get_lhs() ) );
     b.second = std::min( b.second , double( c.get_rhs() ) );
     } );
   }
  };

 tighten( get_static_constraint_groups() );
 tighten( get_dynamic_constraint_groups() );

 }  // end( AbstractBlock::file_bounds )

/*--------------------------------------------------------------------------*/

/* The LinearFunction a row or the Objective is written on, refusing anything
 * else: what the two formats can say is a linear expression, so a Function
 * that is not one has to be reported rather than silently written wrong. */

static const LinearFunction * linear_of( const Function * f ,
					 const std::string & what )
{
 auto lf = memo_cast< const LinearFunction * >( f );
 if( ! lf )
  throw( std::invalid_argument( "AbstractBlock::write: " + what +
				" is not written on a LinearFunction" ) );
 return( lf );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::write_lp( std::ostream & output ) const
{
 std::vector< f_column > columns;
 std::vector< f_row > rows;
 file_model( columns , rows , "AbstractBlock::write_lp" );

 std::map< const ColVariable * , const std::string * > name;
 for( const auto & [ var , n ] : columns )
  name[ var ] = & n;

 using term = std::pair< const ColVariable * , double >;

 // the nonzero terms of lf, each on a column of the model
 auto terms_of = [ & name ]( const LinearFunction * lf ) {
  std::vector< term > terms;
  for( const auto & [ var , coeff ] : lf->get_v_var() ) {
   if( coeff == 0 )
    continue;
   if( name.find( var ) == name.end() )
    throw( std::logic_error( "AbstractBlock::write_lp: a Variable of the "
			     "model is not in any group of this Block" ) );
   terms.emplace_back( var , coeff );
   }
  return( terms );
  };

 // the terms as they are given, a zero coefficient being written as 0, a
 // few of them on each line
 auto write_terms = [ & output , & name ]( const std::vector< term > & t ) {
  bool first = true;
  Index k = 0;
  for( const auto & [ var , coeff ] : t ) {
   if( first ) {
    output << ( coeff < 0 ? "- " : "" );
    first = false;
    }
   else {
    if( ! ( k % 8 ) )
     output << std::endl << "   ";
    output << ( coeff < 0 ? " - " : " + " );
    }
   ++k;
   const auto a = std::abs( coeff );
   if( a != 1 ) {
    put_double( output , a );
    output << " ";
    }
   output << *( name.at( var ) );
   }
  if( first )       // no term at all: the expression is empty, and the
   output << "0";   // format wants something there, the constant 0
  };

 // the constant term of a LinearFunction after its terms, if it is not 0
 auto write_constant = [ & output ]( const LinearFunction * f ) {
  const double c = f->get_constant_term();
  if( c == 0 )
   return;
  output << ( c < 0 ? " - " : " + " );
  put_double( output , std::abs( c ) );
  };

 auto write_linear = [ & write_terms , & terms_of , & write_constant ](
					       const LinearFunction * f ) {
  write_terms( terms_of( f ) );
  write_constant( f );
  };

 // the Objective - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 /* Every column is written in the Objective, in the order of the columns and
  * with its cost even when this is zero: read_lp() numbers the columns in
  * the order it first meets them, so this is what gives them back in the
  * order they have here (which an AbstractPath to one of them relies on),
  * and a column that is in no row is then not in the Bounds section alone.
  */

 output << "\\ written by AbstractBlock::write_lp()" << std::endl;

 auto obj = memo_cast< const FRealObjective * >( get_objective() );
 output << ( ( obj && ( obj->get_sense() == Objective::eMax ) )
	     ? "Maximize" : "Minimize" ) << std::endl << " obj: ";
 {
  std::map< const ColVariable * , double > cost;
  if( obj )
   for( const auto & [ var , coeff ] :
	  terms_of( linear_of( obj->get_function() , "the Objective" ) ) )
    cost[ var ] += coeff;

  std::vector< term > terms;
  terms.reserve( columns.size() );
  for( const auto & [ var , n ] : columns ) {
   const auto it = cost.find( var );
   terms.emplace_back( var , ( it == cost.end() ) ? 0 : it->second );
   }
  write_terms( terms );
  if( obj )
   write_constant( linear_of( obj->get_function() , "the Objective" ) );
  }
 output << std::endl;

 // the rows - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // a row with both sides finite and different is written twice, since the
 // format has no two-sided row; one with both sides equal is an equality

 output << "Subject To" << std::endl;

 for( const auto & [ row , n ] : rows ) {
  auto lf = linear_of( row->get_function() , "the row " + n );
  const auto lhs = row->get_lhs();
  const auto rhs = row->get_rhs();
  if( lhs == rhs ) {
   output << " " << n << ": ";
   write_linear( lf );
   output << " = ";
   put_double( output , rhs );
   output << std::endl;
   continue;
   }
  if( rhs < RowConstraint::RHSINF ) {
   output << " " << n << "_up: ";
   write_linear( lf );
   output << " <= ";
   put_double( output , rhs );
   output << std::endl;
   }
  if( lhs > - RowConstraint::RHSINF ) {
   output << " " << n << "_lo: ";
   write_linear( lf );
   output << " >= ";
   put_double( output , lhs );
   output << std::endl;
   }
  }

 // the bounds - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

 std::vector< f_bound > bnd;
 file_bounds( columns , bnd );

 output << "Bounds" << std::endl;
 for( Index i = 0 ; i < columns.size() ; ++i ) {
  const auto [ lb , ub ] = bnd[ i ];
  const auto & n = columns[ i ].second;
  if( ( lb <= - Inf< double >() ) && ( ub >= Inf< double >() ) ) {
   output << " " << n << " free" << std::endl;
   continue;
   }
  // a missing lower bound is 0 to the format, so an infinite one is said
  // whenever there is an upper bound; a missing upper bound is +inf
  output << " ";
  if( lb > - Inf< double >() ) {
   put_double( output , lb );
   output << " <= ";
   }
  else
   output << "-infinity <= ";
  output << n;
  if( ub < Inf< double >() ) {
   output << " <= ";
   put_double( output , ub );
   }
  output << std::endl;
  }

 // the integer columns- - - - - - - - - - - - - - - - - - - - - - - - - - -

 bool any_integer = false;
 for( const auto & [ var , n ] : columns )
  if( var->is_integer() ) {
   if( ! any_integer ) {
    output << "Generals" << std::endl;
    any_integer = true;
    }
   output << " " << n << std::endl;
   }

 output << "End" << std::endl;

 }  // end( AbstractBlock::write_lp )

/*--------------------------------------------------------------------------*/

void AbstractBlock::write_mps( std::ostream & output ) const
{
 std::vector< f_column > columns;
 std::vector< f_row > rows;
 file_model( columns , rows , "AbstractBlock::write_mps" );

 std::vector< f_bound > bnd;
 file_bounds( columns , bnd );

 /* The MPS file is written by column, which is the opposite of how a Block
  * holds the model: a row knows the columns it is written on, a column knows
  * nothing. So the rows are walked once and what each column appears in is
  * collected, the entries of a column staying together as the format wants.
  * The name of a row is its position here, the objective being -1. */

 std::map< const ColVariable * , std::vector< std::pair< int , double > > >
  entries;
 for( const auto & [ var , n ] : columns )
  entries[ var ];   // a column with no entry at all is still a column

 auto collect = [ & entries ]( const LinearFunction * lf , int r ,
			       const std::string & what ) {
  for( const auto & [ var , coeff ] : lf->get_v_var() ) {
   if( coeff == 0 )
    continue;
   auto it = entries.find( var );
   if( it == entries.end() )
    throw( std::logic_error( "AbstractBlock::write_mps: a Variable of " +
			     what + " is not in any group of this Block" ) );
   it->second.emplace_back( r , coeff );
   }
  };

 auto obj = memo_cast< const FRealObjective * >( get_objective() );
 if( obj )
  collect( linear_of( obj->get_function() , "the Objective" ) , -1 ,
	   "the Objective" );

 /* A row whose two sides are both infinite constrains nothing, and the
  * format has no way of saying it other than a second objective row, so it
  * is left out: what goes is the row, not anything the model says. */

 std::vector< Index > kept;
 for( Index r = 0 ; r < rows.size() ; ++r ) {
  const auto lhs = rows[ r ].first->get_lhs();
  const auto rhs = rows[ r ].first->get_rhs();
  if( ( lhs <= - RowConstraint::RHSINF ) && ( rhs >= RowConstraint::RHSINF ) )
   continue;
  collect( linear_of( rows[ r ].first->get_function() ,
		      "the row " + rows[ r ].second ) , int( kept.size() ) ,
	   "the row " + rows[ r ].second );
  kept.push_back( r );
  }

 auto row_name = [ & rows , & kept ]( int r ) -> const std::string & {
  static const std::string objective = "obj";
  return( r < 0 ? objective : rows[ kept[ r ] ].second );
  };

 // the header and the rows- - - - - - - - - - - - - - - - - - - - - - - - -
 // G means rhs <= f(), L means f() <= rhs, E means both, and the second side
 // of a two-sided row travels in RANGES

 output << "NAME" << std::endl;
 output << "OBJSENSE" << std::endl << "    "
	<< ( ( obj && ( obj->get_sense() == Objective::eMax ) )
	     ? "MAX" : "MIN" ) << std::endl;

 output << "ROWS" << std::endl;
 output << " N  obj" << std::endl;

 auto sense_of = []( const FRowConstraint * row ) {
  const auto lhs = row->get_lhs();
  const auto rhs = row->get_rhs();
  if( lhs == rhs )
   return( 'E' );
  return( rhs < RowConstraint::RHSINF ? 'L' : 'G' );
  };

 for( auto r : kept )
  output << " " << sense_of( rows[ r ].first ) << "  " << rows[ r ].second
	 << std::endl;

 // the columns- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // the integer ones are the ones between an INTORG marker and an INTEND one,
 // and a column that is in no row at all is given a zero cost so that it is
 // in the file, the format having no place where a column is just named

 output << "COLUMNS" << std::endl;

 bool integer = false;
 int marker = 0;
 for( const auto & [ var , n ] : columns ) {
  if( var->is_integer() != integer ) {
   integer = ! integer;
   output << "    M" << marker++ << "  'MARKER'  '"
	  << ( integer ? "INTORG" : "INTEND" ) << "'" << std::endl;
   }

  auto & mine = entries[ var ];
  if( mine.empty() )
   mine.emplace_back( -1 , 0.0 );

  for( Index k = 0 ; k < mine.size() ; k += 2 ) {
   output << "    " << n;
   output << "  " << row_name( mine[ k ].first ) << "  ";
   put_double( output , mine[ k ].second );
   if( k + 1 < mine.size() ) {
    output << "  " << row_name( mine[ k + 1 ].first ) << "  ";
    put_double( output , mine[ k + 1 ].second );
    }
   output << std::endl;
   }
  }

 if( integer )
  output << "    M" << marker << "  'MARKER'  'INTEND'" << std::endl;

 // the right-hand sides and the ranges- - - - - - - - - - - - - - - - - - -

 // the constant term of a row is moved to its sides, and that of the
 // Objective is written as minus the right-hand side of the objective row,
 // as the solvers write and read it

 output << "RHS" << std::endl;
 if( obj ) {
  const double c0 = linear_of( obj->get_function() , "the Objective" )
				       ->get_constant_term();
  if( c0 != 0 ) {
   output << "    RHS  " << row_name( -1 ) << "  ";
   put_double( output , - c0 );
   output << std::endl;
   }
  }
 for( Index r = 0 ; r < kept.size() ; ++r ) {
  const auto * row = rows[ kept[ r ] ].first;
  const double c = linear_of( row->get_function() , "the row " +
			      rows[ kept[ r ] ].second )->get_constant_term();
  const double value = ( sense_of( row ) == 'G' ) ? double( row->get_lhs() )
						  : double( row->get_rhs() );
  output << "    RHS  " << rows[ kept[ r ] ].second << "  ";
  put_double( output , value - c );
  output << std::endl;
  }

 bool any_range = false;
 for( Index r = 0 ; r < kept.size() ; ++r ) {
  const auto * row = rows[ kept[ r ] ].first;
  const auto lhs = row->get_lhs();
  const auto rhs = row->get_rhs();
  if( ( lhs == rhs ) || ( lhs <= - RowConstraint::RHSINF ) ||
      ( rhs >= RowConstraint::RHSINF ) )
   continue;
  if( ! any_range ) {
   output << "RANGES" << std::endl;
   any_range = true;
   }
  output << "    RNG  " << rows[ kept[ r ] ].second << "  ";
  put_double( output , double( rhs ) - double( lhs ) );
  output << std::endl;
  }

 // the bounds - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
 // the default of the format is 0 <= x < +infinity, so only what differs is
 // written; MI is not used, as what it means has changed over time, and a
 // column with no lower bound is freed and then given its upper one

 bool any_bound = false;
 auto bound_line = [ & output , & any_bound ]( const char * type ,
					       const std::string & n ) {
  if( ! any_bound ) {
   output << "BOUNDS" << std::endl;
   any_bound = true;
   }
  output << " " << type << " BND  " << n;
  };

 for( Index i = 0 ; i < columns.size() ; ++i ) {
  const auto [ lb , ub ] = bnd[ i ];
  const auto & n = columns[ i ].second;
  const auto * var = columns[ i ].first;

  if( var->is_fixed() ) {
   bound_line( "FX" , n );
   output << "  ";
   put_double( output , var->get_value() );
   output << std::endl;
   continue;
   }

  if( ( lb == 0 ) && ( ub >= Inf< double >() ) )
   continue;

  if( lb == ub ) {
   bound_line( "FX" , n );
   output << "  ";
   put_double( output , lb );
   output << std::endl;
   continue;
   }

  if( lb <= - Inf< double >() ) {
   bound_line( "FR" , n );
   output << std::endl;
   }
  else
   if( lb != 0 ) {
    bound_line( "LO" , n );
    output << "  ";
    put_double( output , lb );
    output << std::endl;
    }

  if( ub < Inf< double >() ) {
   bound_line( "UP" , n );
   output << "  ";
   put_double( output , ub );
   output << std::endl;
   }
  }

 output << "ENDATA" << std::endl;

 }  // end( AbstractBlock::write_mps )

/*--------------------------------------------------------------------------*/

void AbstractBlock::write_is( std::ostream & output , double eps ) const
{
 /* What is written here is the certificate the Solver has left in the Block,
  * not a search for the smallest set of rows that cannot hold together: the
  * rows with a non-zero multiplier are the ones the certificate names, and
  * they are a set that is unfeasible, though not necessarily a minimal one.
  * That is the thing one wants in front of them when a model comes back
  * unfeasible and the question is which rows are fighting each other. */

 std::vector< f_column > columns;
 std::vector< f_row > rows;
 file_model( columns , rows , "AbstractBlock::write_is" );

 std::map< const ColVariable * , const std::string * > name;
 for( const auto & [ var , n ] : columns )
  name[ var ] = & n;

 auto write_linear = [ & output , & name ]( const LinearFunction * lf ) {
  bool first = true;
  for( const auto & [ var , coeff ] : lf->get_v_var() ) {
   if( coeff == 0 )
    continue;
   const auto it = name.find( var );
   if( it == name.end() )
    continue;
   if( first ) {
    output << ( coeff < 0 ? "- " : "" );
    first = false;
    }
   else
    output << ( coeff < 0 ? " - " : " + " );
   const auto a = std::abs( coeff );
   if( a != 1 ) {
    put_double( output , a );
    output << " ";
    }
   output << *( it->second );
   }
  if( first )
   output << "0";
  };

 output << "\\ the rows a dual ray of this Block says cannot hold together"
	<< std::endl;

 Index said = 0;

 for( const auto & [ row , n ] : rows ) {
  const double mult = row->get_dual();
  if( std::abs( mult ) <= eps )
   continue;
  auto lf = memo_cast< const LinearFunction * >( row->get_function() );
  if( ! lf )               // a row that is not linear has no place in a
   continue;               // certificate written this way

  ++said;
  const auto lhs = row->get_lhs();
  const auto rhs = row->get_rhs();

  output << " ";
  put_double( output , mult );
  output << " * ( " << n << ": ";

  if( lhs == rhs ) {
   write_linear( lf );
   output << " = ";
   put_double( output , rhs );
   }
  else {
   if( lhs > - RowConstraint::RHSINF ) {
    put_double( output , lhs );
    output << " <= ";
    }
   write_linear( lf );
   if( rhs < RowConstraint::RHSINF ) {
    output << " <= ";
    put_double( output , rhs );
    }
   }
  output << " )" << std::endl;
  }

 /* A bound is a row of the certificate like any other: a model can be
  * unfeasible because of what a column is allowed to be, with no row of the
  * model saying anything about it. */

 auto bounds_of = [ & output , & name , & said , eps ]
                  ( const Vec_Group & groups ) {
  for( const auto & group : groups ) {
   if( ! group )
    continue;
   for_each_as_any_of< BoxConstraint , LB0Constraint , UB0Constraint ,
		       LBConstraint , UBConstraint , NNConstraint ,
		       NPConstraint , ZOConstraint >( *group ,
    [ & output , & name , & said , eps ]( OneVarConstraint & c ) {
     const double mult = c.get_dual();
     if( std::abs( mult ) <= eps )
      return;
     const auto it = name.find( static_cast< const ColVariable * >(
					       c.get_active_var( 0 ) ) );
     if( it == name.end() )
      return;
     ++said;
     output << " ";
     put_double( output , mult );
     output << " * ( ";
     if( c.get_lhs() > - RowConstraint::RHSINF ) {
      put_double( output , double( c.get_lhs() ) );
      output << " <= ";
      }
     output << *( it->second );
     if( c.get_rhs() < RowConstraint::RHSINF ) {
      output << " <= ";
      put_double( output , double( c.get_rhs() ) );
      }
     output << " )" << std::endl;
     } );
   }
  };

 bounds_of( get_static_constraint_groups() );
 bounds_of( get_dynamic_constraint_groups() );

 if( ! said )
  output << "\\ no multiplier of the ray is larger than eps: either no ray "
	 << "was written in this Block, or it is zero" << std::endl;

 }  // end( AbstractBlock::write_is )

/*--------------------------------------------------------------------------*/

void AbstractBlock::print( std::ostream & output , char vlvl ) const
{
 if( vlvl == 'M' ) {
  write_mps( output );
  return;
  }

 if( vlvl == 'I' ) {
  write_is( output );
  return;
  }

 if( vlvl == 'L' ) {
  write_lp( output );
  return;
  }
 
 output << std::endl << "AbstractBlock with: ";
 output << std::endl << get_static_variable_groups().size()
        << " types of static Variables, "
        << get_dynamic_variable_groups().size()
        << " types of dynamic Variables, "
        << std::endl << get_static_constraint_groups().size()
        << " types of static Constraints, "
        << get_dynamic_constraint_groups().size()
        << " types of dynamic Constraints, "
        << std::endl << v_Block.size() << " inner Blocks" << std::endl;

 if( vlvl ) {
  auto header = [ & output ]( const BaseGroup & group ) {
   output << group.get_index();
   if( group.get_name().empty() )
    output << ": ";
   else
    output << " (" << group.get_name() << "): ";
   };

  auto print_it = [ & output ]( const std::string & name , auto & element ) {
   output << name << ": " << element << std::endl; };

  auto print_constraints = [ & output , & header , & print_it ]
			   ( const Vec_Group & groups , Index first ) {
   for( const auto & group : groups ) {
    if( ( ! group ) || ( group->get_index() < first ) )
     continue;
    header( *group );
    output << std::endl;
    if( ( ! for_each_named_RowConstraint( *group , print_it , print_it ) )
	&& ( ! for_each_named_cone( *group , print_it ) ) )
     throw( std::logic_error( unknown_group( "AbstractBlock::print" ,
					     *group ) ) );
    }
   };

  // each Variable is printed with the name its group gives it, which is
  // what tells which one of them a row of the model is written on
  auto print_named = [ & output ]( const std::string & name ,
				   ColVariable & variable ) {
   output << name << ": " << variable << std::endl; };

  auto print_variables = [ & output , & header , & print_named ]
			 ( const Vec_Group & groups , Index first ) {
   for( const auto & group : groups ) {
    if( ( ! group ) || ( group->get_index() < first ) )
     continue;
    header( *group );
    output << std::endl;
    if( ! inspection::for_each_named_as< ColVariable >( *group ,
						       print_named ) )
     throw( std::logic_error( std::string( "some " ) +
			      ( group->is_dynamic() ? "dynamic" : "static" ) +
			      " Variable not ColVariable" ) );
    }
   };

  // the static Constraints of the Block- - - - - - - - - - - - - - - - - - -
  output << "Static Constraints:" << std::endl;
  print_constraints( get_static_constraint_groups() ,
		     get_first_static_Constraint() );

  // the static Variables of the Block- - - - - - - - - - - - - - - - - - - -
  output << "Static Variables:" << std::endl;
  print_variables( get_static_variable_groups() ,
		   get_first_static_Variable() );

  // the dynamic Constraints of the Block- - - - - - - - - - - - - - - - - -
  output << "Dynamic Constraints:" << std::endl;
  print_constraints( get_dynamic_constraint_groups() ,
		     get_first_dynamic_Constraint() );

  // the dynamic Variables of the Block - - - - - - - - - - - - - - - - - - -
  output << "Dynamic Variables:" << std::endl;
  print_variables( get_dynamic_variable_groups() ,
		   get_first_dynamic_Variable() );

  // the Objective of the Block - - - - - - - - - - - - - - - - - - - - - - -
  if( ( ! is_Objective_reserved() ) && get_objective() )
   output << "Objective:" << *get_objective() << std::endl;

  // the inner Blocks - - - - - - - - - - - - - - - - - - - - - - - - - - - -
  output << std::endl << "Nested Blocks:" << std::endl;
  for( auto i = get_first_inner_Block() ; i < v_Block.size() ; ++i )
   output << *v_Block[ i ];
  }
 }  // end( AbstractBlock::print )

/*--------------------------------------------------------------------------*/

void AbstractBlock::serialize( netCDF::NcGroup & group ) const
{
 // call the method of Block- - - - - - - - - - - - - - - - - - - - - - - - -

 Block::serialize( group );

 // now the AbstractBlock data- - - - - - - - - - - - - - - - - - - - - - - -

 auto & sc = get_static_constraint_groups();
 auto & sv = get_static_variable_groups();
 auto & dc = get_dynamic_constraint_groups();
 auto & dv = get_dynamic_variable_groups();

 /* What is not reserved to a derived class is written as the LP file
  * deserialize() reads back out of Model, with ModelType saying which of the
  * two formats it is [see guts_of_deserialize()]. An LP file has no notion
  * of groups, so what travels is the model and not the way it is grouped:
  * reading it back gives one group of columns and one of rows, as read_lp()
  * builds them. */

 if( ( sc.size() > get_first_static_Constraint() ) ||
     ( dc.size() > get_first_dynamic_Constraint() ) ||
     ( sv.size() > get_first_static_Variable() ) ||
     ( dv.size() > get_first_dynamic_Variable() ) ||
     ( get_objective() && ( ! is_Objective_reserved() ) ) ) {
  refuse_cones( "AbstractBlock::serialize" );  // named as serialize()
  std::ostringstream model;
  write_lp( model );
  const auto str = model.str();
  const char * c_str = str.c_str();

  auto ncVar = group.addVar( "Model" , netCDF::NcString() );
  ncVar.putVar( & c_str );
  ncVar.putAtt( "ModelType" , netCDF::NcChar() , 1 , "L" );
  }

 if( v_Block.size() > get_first_inner_Block() ) {
  group.addDim( "NumberInnerBlock", v_Block.size() );

  for( auto i = get_first_inner_Block() ; i < v_Block.size() ; ++i ) {
   auto gi = group.addGroup( "Block_" + std::to_string( i ) );
   v_Block[ i ]->serialize( gi );
   }
  }
 }  // end( AbstractBlock::serialize )

/*--------------------------------------------------------------------------*/

void AbstractBlock::read_mps( std::istream & file )
{
 auto dbl_val = []( std::string & s ) {
  assert( ! s.empty() );
  if( s[ 0 ] == '.' )
   s.insert( 0 , "0" );
  else
   if( ( s[ 0 ] == '-' ) && ( s[ 1 ] == '.' ) )
    s.insert( 1 , "0" );

  if( s.back() == '.' )
   s.pop_back();

  return( std::stod( s ) );
  };

 std::string problem_name;
 int num_rows = 0;
 int num_cols = 0;

 auto * of = new FRealObjective();
 std::string of_name;

 std::vector< FRowConstraint > * rows;
 std::vector< std::string > row_names;
 std::vector< char > row_type;

 std::unordered_map< std::string , Index > row_index;  // the index of a row

 std::vector< ColVariable > * cols;
 std::vector< std::string > col_names;
 std::unordered_map< std::string , Index > col_index;  // that of a column
 std::vector< BoxConstraint > * bounds;

 std::string rhs_name; // Only one RHS vector is supported
 std::string rng_name; // Only one RANGES vector is supported
 std::string bnd_name; // Only one BOUNDS vector is supported
 std::vector< double > rhs;
 std::vector< double > rng;
 double of_const = 0;  // the constant of the Objective

 std::string word;
 auto max = std::numeric_limits< std::streamsize >::max();

 // the comment lines, which start with '*', may be anywhere: before the
 // sections and among the lines of any of them (e.g., Gurobi writes one
 // in BOUNDS), and they are skipped wherever a line starts
 auto comments = [ & file , max ]() {
  while( file.peek() == file.widen( '*' ) )
   file.ignore( max, '\n' );
  };

 // whether a line of the current section follows, i.e., one that starts
 // with a blank after the comment lines, if any
 auto entry = [ & file , & comments ]() {
  comments();
  return( file.peek() == file.widen( ' ' ) );
  };

 comments();

 auto trim = []( std::string & s ) {
  s.erase( 0 , s.find_first_not_of( " \t\r" ) );
  s.erase( s.find_last_not_of( " \t\r" ) + 1 );
  };

 // Read NAME; the problem name, which may well be empty, is whatever
 // remains on the same line
 file >> word;
 if( word != "NAME" ) {
  throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
 }
 std::getline( file , problem_name );
 trim( problem_name );

 comments();
 file >> word;

 // Read the optional OBJSENSE section; the sense is found either on the
 // same line (as Gurobi and HiGHS write it) or on the following one, and
 // it defaults to minimization
 int of_sense = Objective::eMin;
 if( word == "OBJSENSE" ) {
  std::string sense;
  std::getline( file , sense );
  trim( sense );
  if( sense.empty() ) {
   comments();
   file >> sense;
   }
  if( ( sense == "MAX" ) || ( sense == "MAXIMIZE" ) )
   of_sense = Objective::eMax;
  else
   if( ( sense != "MIN" ) && ( sense != "MINIMIZE" ) )
    throw( std::invalid_argument( "Invalid OBJSENSE in MPS file" ) );
  comments();
  file >> word;
 }

 /*
  * First pass: get rows and columns number
  */

 // Read ROWS
 if( word != "ROWS" ) {
  throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
 }
 file.ignore( max, '\n' );
 auto pos = file.tellg(); // Save it for later
 while( entry() ) {
  file >> word;
  if( word == "E" || word == "L" || word == "G" ) {
   ++num_rows;
   file.ignore( max, '\n' ); // Skip row name for now
  } else if( word == "N" ) {
   file.ignore( max, '\n' ); // Skip row name for now
  } else {
   throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
  }
 }

 // Read COLUMNS
 file >> word;
 if( word != "COLUMNS" ) {
  throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
 }
 file.ignore( max, '\n' );
 std::string tmp;
 while( entry() ) {
  std::string row;

  file >> word;
  file >> row;

  if( row == "\'MARKER\'" ) {
   file.ignore( max, '\n' );
   continue; // Skip integrality markers for now
  }

  if( word != tmp ) {
   tmp = word;
   ++num_cols;
  }
  file.ignore( max, '\n' );
 }

 /*
  * Initialize stuff
  */

 row_names.resize( num_rows );
 row_type.resize( num_rows );
 rows = new std::vector< FRowConstraint >( num_rows );

 for( auto & r: *rows ) {
  r.set_function( new LinearFunction(), eNoMod );
  r.set_Block( this );
 }
 of->set_function( new LinearFunction(), eNoMod );

 cols = new std::vector< ColVariable >( num_cols );
 col_names.resize( num_cols );
 bounds = new std::vector< BoxConstraint >( num_cols );

 for( int i = 0; i < num_cols; ++i ) {
  ( *bounds )[ i ].set_variable( &( *cols )[ i ], eNoMod );
  ( *bounds )[ i ].set_Block( this );
  ( *cols )[ i ].set_Block( this );
 }

 rhs.resize( num_rows, 0 );
 rng.resize( num_rows, Inf< double >() );

 /*
  * Second pass: fill data
  */

 // Read ROWS
 file.seekg( pos, file.beg ); // Go back to line after "ROWS"
 int i = 0;
 while( entry() ) {

  file >> word;
  if( word == "E" || word == "L" || word == "G" ) {
   row_type[ i ] = word[ 0 ];
   file >> row_names[ i ];
   row_index.emplace( row_names[ i ] , i );
   ++i;
   file.ignore( max, '\n' );
  } else if( word == "N" ) {
   if( of_name.empty() ) {
    file >> of_name;
   }
   // FIXME: Other N rows are ignored
   file.ignore( max, '\n' );
  } else {
   throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
  }
 }

 // Read COLUMNS
 file.ignore( max, '\n' ); // Ignore "COLUMNS" line
 i = 0;
 bool marker = false;
 tmp.clear();
 ColVariable * v = nullptr;
 LinearFunction * f;
 while( entry() ) {
  std::string row;
  std::string value;

  file >> word;
  file >> row;
  file >> value;

  // Check integrality marker
  if( row == "\'MARKER\'" ) {
   if( value == "\'INTORG\'" ) {
    marker = true;
   } else if( value == "\'INTEND\'" ) {
    marker = false;
   } else {
    throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
   }
   file.ignore( max, '\n' );
   continue;
  }

  // Column name
  if( word != tmp ) {
   tmp = word;
   col_names[ i ] = tmp;
   col_index.emplace( tmp , i );
   v = &( *cols )[ i ];
   if( marker ) {
    v->set_type( ColVariable::kInteger, eNoMod );
   }
   ++i;
  }

  // First name/value pair
  if( row == of_name ) {
   f = static_cast< LinearFunction * >(of->get_function());
  } else {
   auto it = row_index.find( row );
   if( it != row_index.end() ) {
    auto j = it->second;
    f = static_cast< LinearFunction * >(( *rows )[ j ].get_function());
   } else {
    throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
   }
  }
  f->add_variable( v, dbl_val( value ) );

  // Optional second name/value pair
  if( file.peek() != file.widen( '\n' ) ) {
   file >> row;
   file >> value;
   if( row == of_name ) {
    // Will add to OF
    f = static_cast< LinearFunction * >(of->get_function());
   } else {
    // Will add to a constraint
    auto it = row_index.find( row );
    if( it != row_index.end() ) {
     auto j = it->second;
     f = static_cast< LinearFunction * >(( *rows )[ j ].get_function());
    } else {
     throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
    }
   }
   f->add_variable( v, dbl_val( value ) );
  }
  file.ignore( max, '\n' );
 }

 /*
  * Continue with RHS and RANGES
  */

 // Read RHS
 file >> word;
 if( word != "RHS" ) {
  throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
 }
 file.ignore( max, '\n' );
 while( entry() ) {

  // RHS name
  file >> word;
  if( rhs_name.empty() ) {
   rhs_name = word;
  } else if( word != rhs_name ) {
   throw( std::invalid_argument( "Only one RHS vector is supported" ) );
  }

  std::string row;
  std::string value;

  // the right-hand side of the objective row is minus the constant of the
  // Objective, as the solvers write and read it
  auto set_rhs = [ & ]( const std::string & row , std::string & value ) {
   if( row == of_name ) {
    of_const = - dbl_val( value );
    return;
    }
   auto it = row_index.find( row );
   if( it == row_index.end() )
    throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
   rhs[ it->second ] = dbl_val( value );
   };

  // First name/value pair
  file >> row;
  file >> value;
  set_rhs( row , value );

  // Optional second name/value pair
  if( file.peek() != file.widen( '\n' ) ) {
   file >> row;
   file >> value;
   set_rhs( row , value );
  }
  file.ignore( max, '\n' );
 }

 // Read RANGES (optional)
 file >> word;
 if( word == "RANGES" ) {
  file.ignore( max, '\n' );
  while( entry() ) {

   // RANGES name
   file >> word;
   if( rng_name.empty() ) {
    rng_name = word;
   } else if( word != rng_name ) {
    throw( std::invalid_argument( "Only one RANGE vector is supported" ) );
   }

   std::string row;
   std::string value;

   // First name/value pair
   file >> row;
   file >> value;
   auto it = row_index.find( row );
   if( it != row_index.end() ) {
    auto j = it->second;
    rng[ j ] = dbl_val( value );
   } else {
    throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
   }

   // Optional second name/value pair
   if( file.peek() != file.widen( '\n' ) ) {
    file >> row;
    file >> value;
    it = row_index.find( row );
    if( it != row_index.end() ) {
     auto j = it->second;
     rng[ j ] = dbl_val( value );
    } else {
     throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
    }
   }
   file.ignore( max, '\n' );
  }
  file >> word;
 }

 // Process RHS and ranges
 for( int r = 0; r < num_rows; ++r ) {
  auto & row = ( *rows )[ r ];

  switch( row_type[ r ] ) {
   case 'G' :
    // G: rhs =< f() =< rhs + |rng|
    row.set_lhs( rhs[ r ], eNoMod );
    if( rng[ r ] == Inf< double >() ) {
     row.set_rhs( Inf< double >(), eNoMod );
    } else {
     row.set_rhs( rhs[ r ] + std::abs( rng[ r ] ), eNoMod );
    }
    break;

   case 'L' :
    // L: rhs - |rng| =< f() =< rhs
    row.set_rhs( rhs[ r ], eNoMod );
    if( rng[ r ] == Inf< double >() ) {
     row.set_lhs( -Inf< double >(), eNoMod );
    } else {
     row.set_lhs( rhs[ r ] - std::abs( rng[ r ] ), eNoMod );
    }
    break;

   case 'E' :
    if( rng[ r ] == Inf< double >() || rng[ r ] == 0 ) {
     // E (no range): rhs =< f() =< rhs
     row.set_both( rhs[ r ], eNoMod );
    } else if( rng[ r ] > 0 ) {
     // E+: rhs + rng =< f() =< rhs
     row.set_lhs( rhs[ r ] + rng[ r ], eNoMod );
     row.set_rhs( rhs[ r ], eNoMod );
    } else {
     // E-: rhs =< f() =< rhs + rng
     row.set_lhs( rhs[ r ], eNoMod );
     row.set_rhs( rhs[ r ] + rng[ r ], eNoMod );
    }
    break;
   default:;
  }
 }

 /*
  * Continue with BOUNDS
  */
 if( word == "BOUNDS" ) {
  file.ignore( max, '\n' );
  while( entry() ) {

   std::string type;
   file >> type;

   // BOUNDS name
   file >> word;
   if( bnd_name.empty() ) {
    bnd_name = word;
   } else if( word != bnd_name ) {
    throw( std::invalid_argument( "Only one BOUNDS vector is supported" ) );
   }

   std::string col;
   std::string value;
   file >> col;

   auto it = col_index.find( col );
   if( it != col_index.end() ) {
    auto j = it->second;
    auto & b = ( *bounds )[ j ];
    auto & c = ( *cols )[ j ];
    if( type == "LO" ) {        // Lower bound
     file >> value;
     b.set_lhs( dbl_val( value ), eNoMod );
    } else if( type == "UP" ) { // Upper bound
     file >> value;
     b.set_rhs( dbl_val( value ), eNoMod );
    } else if( type == "FX" ) { // Fixed variable
     file >> value;
     b.set_both( dbl_val( value ), eNoMod );
     c.set_value( dbl_val( value ) );
     c.is_fixed( true, eNoMod );
    } else if( type == "FR" ) { // Free variable
     b.set_lhs( -Inf< double >(), eNoMod );
     b.set_rhs( Inf< double >(), eNoMod );
    } else if( type == "MI" ) { // Lower bound -inf
     b.set_lhs( -Inf< double >(), eNoMod );
     b.set_rhs( 0, eNoMod );
    } else if( type == "PL" ) { // Upper bound +inf
     b.set_lhs( 0, eNoMod );
     b.set_rhs( Inf< double >(), eNoMod );
    } else if( type == "BV" ) { // Binary variable
     c.set_type( ColVariable::kBinary, eNoMod );
    } else if( type == "LI" ) { // Integer variable
     file >> value;
     c.set_type( ColVariable::kInteger, eNoMod );
     b.set_lhs( dbl_val( value ), eNoMod );
    } else if( type == "UI" ) { // Integer variable
     file >> value;
     c.set_type( ColVariable::kInteger, eNoMod );
     b.set_rhs( dbl_val( value ), eNoMod );
    } else {
     throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
    }
   } else {
    throw( std::invalid_argument( "Invalid syntax in MPS file" ) );
   }
   file.ignore( max, '\n' );
  }
  file >> word;
 }

 if( word != "ENDATA" )
  throw( std::invalid_argument( "Invalid syntax in MPS file" ) );

 of->set_sense( of_sense , eNoMod );
 if( of_const != 0 )
  static_cast< LinearFunction * >( of->get_function() )->set_constant_term(
							 of_const , eNoMod );

 // Reset and set abstract representation: the Objective and the
 // containers that a model read before this one made go with it
 delete_own_obj();
 reset_static_constraints( true );
 reset_static_variables( true );
 reset_objective();

 set_objective( of, eNoMod );
 f_own_obj = of;
 add_static_variable( *cols );
 add_static_constraint( *rows );
 add_static_constraint( *bounds );

 // these three containers are ours, and the groups are told how to dispose
 // of them, so that the destructor does not have to know their type
 own_storage( get_static_variable_groups().back() , cols );
 own_storage( get_static_constraint_groups()[
			  get_static_constraint_groups().size() - 2 ] , rows );
 own_storage( get_static_constraint_groups().back() , bounds );

 // Issue the NBModification
 if( anyone_there() )
  add_Modification( std::make_shared< NBModification >( this ) );

 }  // end( AbstractBlock::read_mps )

/*--------------------------------------------------------------------------*/

void AbstractBlock::read_lp( std::istream & file )
{
 /* The file is read twice: the first scan counts the rows and names the
  * columns, in the order they are met, in the Objective, in the rows and in
  * the Bounds, Generals and Binaries sections (a column may well be in these
  * alone); the second one reads the coefficients, the sides, the bounds and
  * the types. Every read that finds the end of the file before the End
  * section, and every word that has no place where it is, throws. */

 auto syntax = []( const std::string & what ) {
  return( std::invalid_argument( "AbstractBlock::read_lp: " + what ) );
  };

 // the blanks up to the next word or to the end of the line
 auto blanks = [ & file ]() {
  while( ( file.peek() == ' ' ) || ( file.peek() == '\t' ) ||
	 ( file.peek() == '\r' ) )
   file.get();
  };

 // the next word of the file, which has to be there, followed by its
 // blanks; a power belongs to the word of its column, so that x ^2 and
 // x ^ 2 are read as x^2
 auto next = [ & file , & syntax , & blanks ]( std::string & w ) {
  if( ! ( file >> w ) )
   throw( syntax( "the file ends before its End section" ) );
  blanks();
  if( file.peek() == '^' ) {
   std::string p;
   file >> p;
   w += p;
   blanks();
   }
  if( ( w.length() > 1 ) && ( w.back() == '^' ) ) {
   std::string e;
   if( ! ( file >> e ) )
    throw( syntax( "the file ends before its End section" ) );
   w += e;
   blanks();
   }
  };

 // function to convert a float value written in a string in a double
 auto dbl_val = [ & syntax ]( std::string & s ) {
  if( boost::iequals( s , "-infinity" ) || boost::iequals( s , "-inf" ) )
   return( -Inf< double >() );
  if( boost::iequals( s , "infinity" ) || boost::iequals( s , "inf" ) ||
      boost::iequals( s , "+infinity" ) || boost::iequals( s , "+inf" ) )
   return( Inf< double >() );

  if( s.empty() )
   throw( syntax( "a number is missing" ) );

  if( s[ 0 ] == '.' )
   s.insert( 0 , "0" );
  else
   if( ( s[ 0 ] == '-' ) && ( s.size() > 1 ) && ( s[ 1 ] == '.' ) )
    s.insert( 1 , "0" );

  if( s.back() == '.' )
   s.pop_back();

  std::size_t used = 0;
  double v;
  try {
   v = std::stod( s , & used );
   }
  catch( const std::exception & ) {
   throw( syntax( "\"" + s + "\" is not a number" ) );
   }
  if( used != s.size() )
   throw( syntax( "\"" + s + "\" is not a number" ) );
  return( v );
  };

 // true if w is the sense of a row, and which one: '<', '>' or '='
 auto is_sense = []( const std::string & w ) {
  return( ( ! w.empty() ) &&
	  ( ( w[ 0 ] == '<' ) || ( w[ 0 ] == '>' ) || ( w[ 0 ] == '=' ) ) );
  };
 
 auto sense_of = []( const std::string & w ) {
  if( w.find( '<' ) != std::string::npos )
   return( '<' );
  if( w.find( '>' ) != std::string::npos )
   return( '>' );
  return( '=' );
  };

 auto is_sign = []( const std::string & w ) {
  return( ( w == "+" ) || ( w == "-" ) );
  };

 // true if w can be the name of a column: the format does not let a name
 // begin with a digit or a period, and the other characters here are those
 // of the expressions
 auto is_name = []( const std::string & w ) {
  return( ( ! w.empty() ) && ( ! std::isdigit( w[ 0 ] ) ) &&
	  ( std::string( ".+-<>=[]*^:" ).find( w[ 0 ] ) == std::string::npos )
	  && ( ! boost::iequals( w , "free" ) ) &&
	  ( ! boost::iequals( w , "inf" ) ) &&
	  ( ! boost::iequals( w , "infinity" ) ) );
  };

 int current_section;

 // true if w begins a section coming after the current one
 auto is_section = [ this , & current_section ]( const std::string & w ) {
  int s = current_section;
  sec_reached( & s , w );
  return( s != current_section );
  };

 std::string problem_name;
 int num_rows = 0;
 int num_cols = 0;

 // what is built, until it is given to the Block; if a throw comes first,
 // what is on the columns goes before them
 std::unique_ptr< std::vector< ColVariable > > cols;
 std::unique_ptr< FRealObjective > of( new FRealObjective() );
 std::unique_ptr< std::vector< FRowConstraint > > rows;
 std::unique_ptr< std::vector< BoxConstraint > > bounds;

 std::string of_name;
 int of_sense = 0;
 double of_const = 0;
 bool is_qp = 0;

 std::vector< std::string > row_names;
 std::vector< char > row_type;
 std::vector< bool > is_row_q;

 std::vector< std::string > col_names;

 // the index of the column called c, which has to be one
 auto column_index = [ & col_names , & syntax ]( const std::string & c ) {
  auto it = std::find( col_names.begin() , col_names.end() , c );
  if( it == col_names.end() )
   throw( syntax( "\"" + c + "\" is not a column" ) );
  return( std::distance( col_names.begin() , it ) );
  };

 // names c as a column, if it is not one yet
 auto add_column = [ & col_names , & num_cols , & is_name , & syntax ](
					       const std::string & c ) {
  if( ! is_name( c ) )
   throw( syntax( "\"" + c + "\" cannot be the name of a column" ) );
  if( std::find( col_names.begin() , col_names.end() , c ) ==
      col_names.end() ) {
   col_names.push_back( c );
   ++num_cols;
   }
  };

 std::string rhs_name; // Only one RHS vector is supported
 std::string rng_name; // Only one RANGES vector is supported
 std::string bnd_name; // Only one BOUNDS vector is supported

 std::string word;
 auto max = std::numeric_limits< std::streamsize >::max();

 /*-------------------------------------------------------------------------*/
 /*----------------- HERE WE ARE STARTING TO READ THE FILE -----------------*/
 /*-------------------------------------------------------------------------*/
  
  // Eat initial comments
 while( file.peek() == file.widen( '\\' )  || 
            file.peek() ==  '\n' ) {
  file.ignore( max, '\n' );
 }

 /*-------------------------------------------------------------------------*/
 /*---------------------------- READ OBJECTIVE -----------------------------*/
 /*-------------------------------------------------------------------------*/
 
 // Read Objective sense
 next( word );
 if( boost::iequals(word, "maximize") || boost::iequals(word, "max") )
    of_sense = 1;
 else if( boost::iequals(word, "minimize") || boost::iequals(word, "min") )
    of_sense = -1;
 else
    throw( syntax( "invalid objective sense \"" + word + "\"" ) );
  
 // Get objective function data
 next( word );
 int pos = word.find( ":" );
 of_name = word.substr( 0 , pos );

 // Function name and row name should always end with a ":" in
 // .lp format. Thus, if no ":" has been found, it means we
 // are already reading the formula. Otherwise, we can skip to the next
 // next word.
 if( pos != -1 )
  next( word );

 std::string first_obj_word = word;

 current_section = LP_sections::LP_LINOBJECTIVE;
 sec_reached( &current_section , word );
 auto pos_start_objective = file.tellg(); // Save it for later

 /*-------------------------------------------------------------------------*/
 /*------------------------------ FIRST SCAN -------------------------------*/
 /*-------------------------------------------------------------------------*/

 // First pass: just get number of columns and rows

 while( current_section == LP_sections::LP_LINOBJECTIVE ) {
  std::string column;
  bool number = false;
  
  char first_char = word[0];
  int len_word = word.length();
  bool read_sign = ( first_char == '-'  || first_char == '+' );
  
  // we can either read the sign, the coefficient or directly the 
  // variable ( i.e., the coefficient is 1). In Highs usually the
  // coefficient and the sign are grouped.
  // NOTE: in the QP formulation, we have also the possibility to
  // read a * or ^, but we expect to find a [ at the beginning of the
  // quadratic part.
  blanks();
  if( file.peek() !=  '[' ) {
    if( len_word == 1 && read_sign ) {
    next( word ); // reading the coefficient
    if( std::isdigit( word[0] ) ) {
      // we read the coefficient
      number = true;
      next( column ); // reading the variable name
      }
    else
      column = word;
    }
    else if( std::isdigit( first_char ) || read_sign ) {
      // we already read the coefficient
      number = true;
      next( column ); // reading the variable name
    }
    else{ // the only possibility left is that we read the variable name
      column = word;
    }
  
    // a number followed by a sign or by a new section is a constant
    if( is_sign( column ) || is_section( column ) ) {
     if( ! number )
      throw( syntax( "a sign with no term after it in the Objective" ) );
     word = column;
     sec_reached( &current_section , word );
     continue;
     }

    add_column( column );
  }
  
  next( word );
  sec_reached( &current_section , word );
 }

 /*-------------------------------------------------------------------------*/
 /*----------------------- READ QUADRATIC OBJECTIVE ------------------------*/
 /*-------------------------------------------------------------------------*/

 while( current_section == LP_sections::LP_QUADOBJECTIVE ) {
  next( word );

  if( is_qp == 0)
    is_qp = 1;

  std::string column;
  
  char first_char = word[0];
  int len_word = word.length();
  bool read_sign = ( first_char == '-'  || first_char == '+' );

  if( first_char == ']' ) {
    // we reached the end of the quadratic section.
    file.ignore( max, '\n' );

    next( word );
    sec_reached( &current_section , word );

    break;
  }
  
  // we can either read the sign, the coefficient or directly the 
  // variable ( i.e., the coefficient is 1 or we are reading the 
  // second variable in term x_i*x_j). In Highs usually the
  // coefficient and the sign are grouped.

  if( len_word == 1 && read_sign ) {
   next( word ); // reading the coefficient
   if( std::isdigit( word[0] ) )
      // we read the coefficient
      next( column ); // reading the variable name
    else
      column = word;
  }
  else if( std::isdigit( first_char ) || read_sign ) {
    // we already read the coefficient
    next( column ); // reading the variable name
  }
  else{ // the only possibility left is that we read the variable name
    column = word;
  }

  blanks();
  if( ( column.length() > 1 ) && ( column[ column.length() - 2 ] == '^' ) ) {
    // We are reading the quadratic term x^2. Thus the real name of the
    // variable is obtained by removing the last two character
    column = column.substr( 0 , column.length() - 2 );
  }
  else if( file.peek() == '*' ) {
    // We read only the first term. In this first scan, simply skip to
    // the second
    next( word );
  }
  
  // Now we have to check if the variable considered has been already found
  // in the linear objective function or in a precedent quadratic term
  add_column( column );
 }

 if( current_section == LP_sections::LP_LINOBJECTIVE ||
     current_section == LP_sections::LP_QUADOBJECTIVE )
  throw( syntax( "the Subject To section is missing" ) );
 
 /*-------------------------------------------------------------------------*/
 /*------------------------------- READ ROWS -------------------------------*/
 /*-------------------------------------------------------------------------*/

 file.ignore( max, '\n' );

 next( word );
 sec_reached( &current_section , word );
 
 while( current_section == LP_sections::LP_ROW ) {
  // All row name must end with a ":"
  pos = word.find( ":" );
  
  if( pos == -1 )
   throw( syntax( "a row with no name, or \"" + word + "\" out of place" ) );
 
  is_row_q.push_back( false );
  ++num_rows;
  row_names.push_back( word.substr( 0 , pos ) );

  next( word );
  char first_char = word[0];

  // we can read symbols until we get to the sign, i.e., we are reading
  // variables and coefficients
  while( ! is_sense( word ) ) {
   std::string column;
   bool number = false;
   int len_word = word.length();
   bool read_sign = ( first_char == '-'  || first_char == '+' );

   // we can either read the sign, the coefficient or directly the 
   // variable ( i.e., the coefficient is 1)

   if( ( len_word == 1 && read_sign ) || word[0] == '[' ) {
    // We take into account the strange case where we don't have any linear
    // coefficient. Thus, no sign will be found before the quadratic part as
    // we expected.
    if( word[0] != '[' )
      next( word ); // Read next word after the sign
    
    if( word[0] == '[' ) {
      // we reached the quadratic part of the row.
      is_row_q[ num_rows - 1 ] = true; // Update row type
      
      next( word );
      first_char = word[0];
      read_sign = ( first_char == '-'  || first_char == '+' );
      len_word = word.length();
      if( len_word == 1 && read_sign )
        next( word ); // Read next word after the sign
    }

    if( std::isdigit( word[0] ) ) {
      // we read the coefficient
      number = true;
      next( column ); // reading the variable name
      }
    else
      column = word;
    }  
   else if( std::isdigit( first_char ) || read_sign ) {
    // we already read the coefficient
    number = true;
    next( column ); // reading the variable name
    }
   else{ // the only possibility left is that we read the variable name
    column = word;
    }

   // a number followed by a sign or by the sense of the row is a constant
   if( is_sign( column ) || is_sense( column ) ) {
    if( ! number )
     throw( syntax( "a sign with no term after it in the row " +
		    row_names.back() ) );
    word = column;
    first_char = word[0];
    continue;
    }

   // Options to check if we are in the quadratic part
   blanks();
   if( ( column.length() > 1 ) && ( column[ column.length() - 2 ] == '^' ) ) {
    // We are reading the quadratic term x^2. Thus the real name of the
    // variable is obtained by removing the last two character
    column = column.substr( 0 , column.length() - 2 );
   }
   else if( file.peek() == '*' ) {
    // We read only the first term. In this first scan, simply skip to
    // the second
    next( word );
   }

   // Now we have to check if the variable considered has been already found
   // in the objective function or in a precedent row
   add_column( column );

   next( word );
   first_char = word[0];

   // Check if we reached the end of the quadratic part
   if( first_char == ']'){
    //Simply skip to the sense
    next( word );
    first_char = word[0];
   }
  }

  // Now skip sense and rhs
  next( word );
  next( word );
  sec_reached( &current_section , word );
 }

 /*-------------------------------------------------------------------------*/
 /*------------------- COLUMNS OF BOUNDS AND TYPES ALONE -------------------*/
 /*-------------------------------------------------------------------------*/
 // a name in the Bounds, Generals or Binaries section that has not been
 // met in the Objective or in a row is a column all the same

 while( current_section == LP_sections::LP_BOUND ||
        current_section == LP_sections::LP_GENERAL ||
        current_section == LP_sections::LP_BINARY ) {
  next( word );
  if( is_section( word ) )
   sec_reached( &current_section , word );
  else
   if( is_name( word ) )
    add_column( word );
  }

 /*-------------------------------------------------------------------------*/
 /*--------------------------- INITIALIZE STUFF ----------------------------*/
 /*-------------------------------------------------------------------------*/

 v_coeff_pair lin_var;    // vector of (var-coeff) used to declare
                          // the linear function
 v_coeff_triple qd_var;  // vector of (var-lincoeff-quadcoeff) used 
                          // to declare a quadratic function with diagonal
                          // terms
 v_off_diag_term qod_var; // vector of (var-var-qcoeff) used to declare 
                          // a quadratic function with off diagonal terms
 
 // Vector used to store local active var in a certain constrain/objective
 std::vector< std::string > local_active_var; 

 rows.reset( new std::vector< FRowConstraint >( num_rows ) );

 cols.reset( new std::vector< ColVariable >( num_cols ) );
 bounds.reset( new std::vector< BoxConstraint >( num_cols ) );

 // a column in no line of the Bounds section has the bounds the format
 // gives by default, those of a new BoxConstraint: 0 <= x <= +inf
 for( int i = 0; i < num_cols; ++i ) {
  ( *bounds )[ i ].set_variable( &( *cols )[ i ], eNoMod );
  ( *bounds )[ i ].set_Block( this );
  ( *cols )[ i ].set_Block( this );
 }

 /*-------------------------------------------------------------------------*/
 /*------------------------------ SECOND SCAN ------------------------------*/
 /*-------------------------------------------------------------------------*/
 
 file.clear();
 file.seekg( pos_start_objective, file.beg ); // Go back to objective section
 current_section = LP_sections::LP_LINOBJECTIVE;
 word = first_obj_word;
 sec_reached( &current_section , word );

 while( current_section == LP_sections::LP_LINOBJECTIVE ) {
  std::string column;
  std::string value = "1";
  std::string value_sense = "+";
  ColVariable * v;
  
  char first_char = word[0];
  int len_word = word.length();
  bool read_sign = ( first_char == '-'  || first_char == '+' );

  // we can either read the sign, the coefficient or directly the 
  // variable ( i.e., the coefficient is 1). In Highs usually the
  // coefficient and the sign are grouped
  blanks();
  if( file.peek() !=  '[' ) {
    if( len_word == 1 && read_sign ) {
    value_sense = word;
    next( word ); // reading the coefficient
    if( std::isdigit( word[0] ) ) {
      // we read the coefficient
      value = word;
      next( column ); // reading the variable name
    }
    else
      column = word;

    value = value_sense + value;
    }
    else if( std::isdigit( first_char ) || read_sign ) {
      // we already read the coefficient
      value = word;
      next( column ); // reading the variable name
    }
    else{ // the only possibility left is that we read the variable name
      value = std::to_string( 1 );
      column = word;
    }

    // a constant [see the first scan]
    if( is_sign( column ) || is_section( column ) ) {
     of_const += dbl_val( value );
     word = column;
     sec_reached( &current_section , word );
     continue;
     }

    // Update active variable in the objective function
    local_active_var.push_back( column );

    v = &( *cols )[ column_index( column ) ];
    
    if( ! is_qp ) {
      // LinearFunction Modification: a zero coefficient only says that
      // the column is there
      const double c = dbl_val( value );
      if( c != 0 )
       lin_var.push_back( std::make_pair( v , c ) );
    }
    else{
      // DQuadFunction Modification (also consider a 
      // quadratic coefficient equal to 0)
      qd_var.push_back( std::make_tuple( v , dbl_val( value ) , 0 ) );
    }
  }
  next( word );
  sec_reached( &current_section , word );
 }

 /*-------------------------------------------------------------------------*/
 /*----------------------- READ QUADRATIC OBJECTIVE ------------------------*/
 /*-------------------------------------------------------------------------*/

 while( current_section == LP_sections::LP_QUADOBJECTIVE ) {
  next( word );

  std::string column;
  std::string column2;
  std::string value = "1";
  std::string value_sense = "+";
  ColVariable * v;
  ColVariable * v2;
  
  char first_char = word[0];
  int len_word = word.length();
  bool read_sign = ( first_char == '-'  || first_char == '+' );

  if( first_char == ']' ) {
    // we reached the end of the quadratic section.
    file.ignore( max, '\n' );

    next( word );
    sec_reached( &current_section , word );

    break;
  }
  
  // we can either read the sign, the coefficient or directly the 
  // variable ( i.e., the coefficient is 1). In Highs usually the
  // coefficient and the sign are grouped.

  if( len_word == 1 && read_sign ) {
   value_sense = word;
   next( word ); // reading the coefficient
   if( std::isdigit( word[0] ) ) {
      // we read the coefficient
      value = word;
      next( column ); // reading the variable name
    }
    else
      column = word;
  
   value = value_sense + value;
  }
  else if( std::isdigit( first_char ) || read_sign ) {
    // we already read the coefficient
    value = word;
    next( column ); // reading the variable name
  }
  else{ // the only possibility left is that we read the variable name
    value = std::to_string( 1 );
    column = word;
  }

  blanks();
  if( ( column.length() > 1 ) && ( column[ column.length() - 2 ] == '^' ) ) {
    // We are reading the quadratic term x^2. Thus the real name of the
    // variable is obtained by removing the last two character
    column = column.substr( 0 , column.length() - 2 );

    // Map locally the column in the active variable for the objective
    auto it_local = std::find( local_active_var.begin() ,
                               local_active_var.end() , column );
    auto idx_local = std::distance( local_active_var.begin(), it_local );

    v = &( *cols )[ column_index( column ) ];

    if( it_local != local_active_var.end() ) {
      // Var v had already a linear coefficient set
      // DQuadFunction modification (nothing to be done on the linear term)
      std::get<2>( qd_var[idx_local] ) = dbl_val( value )/2;
    }
    else{
      // Var v doesn't have a linear coefficient
      // DQuadFunction modification (nothing to be done on the linear term)
      local_active_var.push_back( column );
      qd_var.push_back( std::make_tuple( v , 0 , dbl_val( value )/2 ) );
    }
  }
  else if( file.peek() == '*' ) {
    // We read only the first term. Now skip the * and read the second
    next( word ); // *
    next( column2 );

    // We have to check that both variables are active locally (first var)
    auto it_local1 = std::find( local_active_var.begin() ,
                                local_active_var.end() , column );
    auto idx_local1 = std::distance( local_active_var.begin(), it_local1 );

    // If one of the variable is not active locally, we have to insert it in
    // the set of active var of the constraint
    if( it_local1 == local_active_var.end() ) {
      // Map globally the column in the set of all the variable  
      v = &( *cols )[ column_index( column ) ];

      local_active_var.push_back( column );
      qd_var.push_back( std::make_tuple( v , 0 , 0 ) );
    }
    
    // We have to check that both variables are active locally (second var)
    auto it_local2 = std::find( local_active_var.begin() ,
                                local_active_var.end() , column2 );
    auto idx_local2 = std::distance( local_active_var.begin(), it_local2 );

    // If one of the variable is not active locally, we have to insert it in
    // the set of active var of the constraint
    if( it_local2 == local_active_var.end() ) {
      // Map globally the column in the set of all the variable  
      v2 = &( *cols )[ column_index( column2 ) ];

      local_active_var.push_back( column2 );
      qd_var.push_back( std::make_tuple( v2 , 0 , 0 ) );
    }

    // NOTE: we store the indexes in a way that we are actually preserving only
    // the lower triangular part of the matrix
    qod_var.push_back( std::make_tuple( std::max( idx_local1 , idx_local2 ) ,
                          std::min( idx_local1 , idx_local2 ) ,
                          dbl_val( value ) / 2 ) );
  }
  else
    throw( syntax( "a term of the quadratic part of the Objective is neither "
		   "x ^ 2 nor x * y" ) );
 }

 // Intizialize objective function
 if( is_qp == 0 ) {
  // Linear Function
  of->set_function( new LinearFunction( std::move( lin_var ) , of_const ) ,
		    eNoMod );
 }
 else{
  // Quadratic Function
  if( qod_var.size() == 0 )
    of->set_function( new DQuadFunction( std::move( qd_var ) , of_const ) ,
		      eNoMod );
  else
    of->set_function( new QuadFunction( std::move( qd_var ) ,
					std::move( qod_var ) , of_const ) ,
		      eNoMod );
 }

 of->set_sense( of_sense, eNoMod );
 
 /*-------------------------------------------------------------------------*/
 /*------------------------------- READ ROWS -------------------------------*/
 /*-------------------------------------------------------------------------*/

 file.ignore( max, '\n' );

 next( word );
 sec_reached( &current_section , word );
 
 for( int r = 0 ; current_section == LP_sections::LP_ROW ; ++r ) {
  std::string rhs;
  double row_const = 0;  // a constant on the side of the terms

  // Reset vectors to store constraint information
  lin_var.clear();    // vector of (var-coeff) used to declare
                          // the linear function
  qd_var.clear();  // vector of (var-lincoeff-quadcoeff) used 
                          // to declare a quadratic function with diagonal
                          // terms
  qod_var.clear(); // vector of (var-var-qcoeff) used to declare 
                          // a quadratic function with off diagonal terms

  // Vector to map the active variable in a specific row
  local_active_var.clear();

  next( word );
  char first_char = word[0];

  // we can read symbols until we get to the sign, i.e., we are reading
  // variables and coefficients
  while( ! is_sense( word ) ) {
   std::string column;
   std::string column2;
   std::string value = "1";
   std::string value_sense = "+";
   ColVariable * v;
   ColVariable * v2;

   int len_word = word.length();
   bool read_sign = ( first_char == '-'  || first_char == '+' );

   // we can either read the sign, the coefficient or directly the 
   // variable ( i.e., the coefficient is 1)

   if( ( len_word == 1 && read_sign ) || word[0] == '[' ) {
    // We take into account the strange case where we don't have any linear
    // coefficient. Thus, no sign will be found before the quadratic part as
    // we expected.
    if( word[0] != '[' ) {
      value_sense = word;
      next( word ); // Read next word after the sign
    }

    if( word[0] == '[' ) {
      // we reached the quadratic part of the row.
      next( word );
      first_char = word[0];
      read_sign = ( first_char == '-'  || first_char == '+' );
      len_word = word.length();
      if( len_word == 1 && read_sign ) {
        value_sense = word;
        next( word ); // Read next word after the sign
      }
    }

    if( std::isdigit( word[0] ) ) {
      // we read the coefficient
      value = word;
      next( column ); // reading the variable name
    }
    else
      column = word;

    value = value_sense + value;
   }  
   else if( std::isdigit( first_char ) || read_sign ) {
    // we already read the coefficient
    value = word;
    next( column ); // reading the variable name
   }
   else{ // the only possibility left is that we read the variable name
    value = std::to_string( 1 );
    column = word;
   }

   // a constant [see the first scan]
   if( is_sign( column ) || is_sense( column ) ) {
    row_const += dbl_val( value );
    word = column;
    first_char = word[0];
    continue;
    }

   // Check if we are in the quadratic part!
   blanks();
   if( ( column.length() > 1 ) && ( column[ column.length() - 2 ] == '^' ) ) {
    // We are reading the quadratic term x^2. Thus the real name of the
    // variable is obtained by removing the last two character
    column = column.substr( 0 , column.length() - 2 );
    
    // Map locally the column in the active variable for the row
    auto it_local = std::find( local_active_var.begin() ,
                               local_active_var.end() , column );
    auto idx_local = std::distance( local_active_var.begin(), it_local );

    if( it_local != local_active_var.end() ) {
      // Var v had already a linear coefficient set
      // DQuadFunction modification (nothing to be done on the linear term)
      std::get<2>( qd_var[idx_local] ) = dbl_val( value );
    }
    else{
      // Var v doesn't have a linear coefficient
      // DQuadFunction modification (nothing to be done on the linear term)
      // Map globally the column in the set of all the variable  
      v = &( *cols )[ column_index( column ) ];

      local_active_var.push_back( column ); // Update set of local active var
      qd_var.push_back( std::make_tuple( v , 0 , dbl_val( value ) ) );
    }
   }
   else if( file.peek() == '*' ) {
    // We read only the first term. Now skip the * and read the second
    next( word ); // *
    next( column2 );

    // We have to check that both variables are active locally (first var)
    auto it_local1 = std::find( local_active_var.begin() ,
                                local_active_var.end() , column );
    auto idx_local1 = std::distance( local_active_var.begin(), it_local1 );

    // If one of the variable is not active locally, we have to insert it in
    // the set of active var of the constraint
    if( it_local1 == local_active_var.end() ) {
      // Map globally the column in the set of all the variable  
      v = &( *cols )[ column_index( column ) ];

      local_active_var.push_back( column );
      qd_var.push_back( std::make_tuple( v , 0 , 0 ) );
    }
    
    // We have to check that both variables are active locally (second var)
    auto it_local2 = std::find( local_active_var.begin() ,
                                local_active_var.end() , column2 );
    auto idx_local2 = std::distance( local_active_var.begin(), it_local2 );

    // If one of the variable is not active locally, we have to insert it in
    // the set of active var of the constraint
    if( it_local2 == local_active_var.end() ) {
      // Map globally the column in the set of all the variable  
      v2 = &( *cols )[ column_index( column2 ) ];

      local_active_var.push_back( column2 );
      qd_var.push_back( std::make_tuple( v2 , 0 , 0 ) );
    }

    // QuadFunction modification NOTE: we store the indexes in a way that we
    // are actually preserving only the lower triangular part of the matrix
    qod_var.push_back( std::make_tuple( std::max( idx_local1 , idx_local2 ) ,
                          std::min( idx_local1 , idx_local2 ) ,
                          dbl_val( value ) ) );
   }
   else{
    // We read a simple linear coefficient

    // In the linear part we expect never to find a variable that was already
    // active in the scanned constraint.
    local_active_var.push_back( column );

    v = &( *cols )[ column_index( column ) ];

    if( ! is_row_q[ r ] ) {
      // LinearFunction Modification
      lin_var.push_back( std::make_pair( v , dbl_val( value ) ) );
    }
    else{
      // DQuadFunction Modification (also consider a 
      // quadratic coefficient equal to 0)
      qd_var.push_back( std::make_tuple( v , dbl_val( value ) , 0 ) );
    }
   }

   next( word );
   first_char = word[0];

   // Check if we reached the end of the quadratic part
   if( first_char == ']'){
    //Simply skip to the sense
    next( word );
    first_char = word[0];
   }
  }
  
  // Now we should be reading the rhs
  next( rhs );
  const double side = dbl_val( rhs ) - row_const;
  auto & row = (*rows)[ r ];

  // Initialize row with data collected
  if( ! is_row_q[ r ] )
    row.set_function( new LinearFunction( std::move( lin_var ) ) , eNoMod );
  else
    row.set_function( new QuadFunction( std::move( qd_var ) ,
					std::move( qod_var ) ) , eNoMod );
  
  row.set_Block( this );

  switch( sense_of( word ) ) {
   case '<' :
    // G: -inf =< f() =< rhs
    row.set_lhs( - Inf< double >(), eNoMod );
    row.set_rhs( side , eNoMod );
    break;

   case '>' :
    // L: rhs =< f() =< +inf
    row.set_lhs( side , eNoMod );
    row.set_rhs( Inf< double >(), eNoMod );
    break;

   default :
    // E (no range): rhs =< f() =< rhs
    row.set_both( side , eNoMod );
   }

  next( word );
  sec_reached( &current_section , word );
  }

 /*-------------------------------------------------------------------------*/
 /*------------------------------ READ BOUNDS ------------------------------*/
 /*-------------------------------------------------------------------------*/
 
 if( current_section == LP_sections::LP_BOUND ) {
  next( word );
  sec_reached( &current_section , word );
 }
 
 // each line is one of "l <= x <= u", "l <= x", "x <= u", "x >= l",
 // "x = v", "x free", where <= may also be >= and then l and u swap
 while( current_section == LP_sections::LP_BOUND ) {
  
  std::string column;
  std::string lhs_value = "0"; // default lhs value in .lp file
  std::string rhs_value = "infinity"; // default rhs value in .lp file
  
  char first_char = word[0];
  
  if( std::isdigit( first_char ) || first_char == '-' ||
      first_char == '+' || first_char == '.' ||
      boost::iequals( word , "inf" ) || boost::iequals( word , "infinity" ) ) {
   // we read the value before the column
   std::string value = word;
   next( word ); // the sense
   if( ! is_sense( word ) )
    throw( syntax( "\"" + word + "\" in place of the sense of a bound" ) );
   switch( sense_of( word ) ) {
    case '<' : lhs_value = value; break;
    case '>' : rhs_value = value; break;
    default :  lhs_value = rhs_value = value;
    }
   next( column );
   }
  else // we should have found the variable
   column = word;

  const auto j = column_index( column );
  
  next( word ); // We expect to be reading the sense

  if( is_sense( word ) ) {
   switch( sense_of( word ) ) {
    case '<' : next( rhs_value ); break;
    case '>' : next( lhs_value ); break;
    default :  next( rhs_value ); lhs_value = rhs_value;
    }
   next( word );
   }
  else if( boost::iequals( word , "free" ) ) { // free variable
   lhs_value = "-infinity";
   rhs_value = "infinity";
   next( word );
   }
  // else what was read is already the next line

  auto & b = ( *bounds )[ j ];
  const double lb = dbl_val( lhs_value );
  const double ub = dbl_val( rhs_value );
  b.set_lhs( lb , eNoMod );
  b.set_rhs( ub , eNoMod );
   
  if( lb == ub ) {  // a fixed column has its value
   ( *cols )[ j ].set_value( lb );
   ( *cols )[ j ].is_fixed( true, eNoMod );
   }

  sec_reached( &current_section , word );
  }

 /*-------------------------------------------------------------------------*/
 /*------------------------------ READ TYPES -------------------------------*/
 /*-------------------------------------------------------------------------*/

 while( current_section == LP_sections::LP_GENERAL || 
         current_section == LP_sections::LP_BINARY ) {
  next( word );
  if( is_section( word ) ) {
   sec_reached( &current_section , word );
   continue;
   }
   
  auto & c = ( *cols )[ column_index( word ) ];
  if( current_section == LP_sections::LP_GENERAL )
   c.set_type( ColVariable::kInteger, eNoMod );
  else // Binary
   c.set_type( ColVariable::kBinary, eNoMod );
  }

 /*-------------------------------------------------------------------------*/
 /*------------------------ READ REMAINING SECTIONS ------------------------*/
 /*-------------------------------------------------------------------------*/

 if( current_section == LP_sections::LP_SEMI_CON ) {
  // TODO
 }
 else if( current_section == LP_sections::LP_SOS ) {
  // TODO
 }
 else if( current_section == LP_sections::LP_END ) {
   // Nothing to do
 }
 else
  throw( syntax( "\"" + word + "\" out of place" ) );

 // Reset and set abstract representation: the Objective and the
 // containers that a model read before this one made go with it
 delete_own_obj();
 reset_static_constraints( true );
 reset_static_variables( true );
 reset_objective();

 f_own_obj = of.release();
 set_objective( f_own_obj , eNoMod );
 add_static_variable( *cols );
 add_static_constraint( *rows );
 add_static_constraint( *bounds );

 // these three containers are ours, and the groups are told how to dispose
 // of them, so that the destructor does not have to know their type
 own_storage( get_static_variable_groups().back() , cols.release() );
 own_storage( get_static_constraint_groups()[
			  get_static_constraint_groups().size() - 2 ] ,
	      rows.release() );
 own_storage( get_static_constraint_groups().back() , bounds.release() );

 // Issue the NBModification
 if( anyone_there() )
   add_Modification( std::make_shared< NBModification >( this ) );

 }  // end( AbstractBlock::read_lp )

/*--------------------------------------------------------------------------*/

 void AbstractBlock::sec_reached( int * actual_sec , std::string word ) {

  /* Here are listed all of the possible names of each section of a .lp
     file. */
 const std::vector< std::string > QOBJ_SECTION = { "[" };

 const std::vector< std::string > ROW_SECTION = { "subject" , "such" , 
                              "st" , "S.T." , "ST." };
 
 const std::vector< std::string > BOUND_SECTION = { "bounds" , "bound" };

 const std::vector< std::string > GENERAL_SECTION = { "general" , "generals" ,
                              "gen" };

 const std::vector< std::string > BINARY_SECTION = { "binary" , "binaries" ,
                              "bin" };

 const std::vector< std::string > SEMI_CON_SECTION = { "semi-continuos" ,
                                                     "semi" , "semis" };

 const std::vector< std::string > SOS_SECTION = { "sos" }; 

 const std::vector< std::string > END_SECTION = { "end" };

 // Struct used to return true if the actual word read is in the specific 
 // following section.
 struct compare_section
 {
    std::string key_s;
    compare_section(std::string const &s): key_s(s) {}
 
    bool operator()(std::string const &s) {
        return( boost::iequals( s , key_s) );
    }
 };

 assert( *actual_sec <= LP_sections::LP_END );
 
 switch( *actual_sec ) {
   case( LP_sections::LP_LINOBJECTIVE ) :
    if( std::any_of( QOBJ_SECTION.begin() , QOBJ_SECTION.end() ,
                     compare_section( word ) ) ) {
      // we reached the quadratic objective section
      *actual_sec = LP_sections::LP_QUADOBJECTIVE;
      return;
    }
    case( LP_sections::LP_QUADOBJECTIVE ) :
     if( std::any_of( ROW_SECTION.begin() , ROW_SECTION.end() ,
                      compare_section( word ) ) ) {
      // we reached the row section
      *actual_sec = LP_sections::LP_ROW;
      return;
    }
    // In any case, there is no reason to continue searching because 
    // the row section is mandatory
    break;
   case( LP_sections::LP_ROW ) :
    if( std::any_of( BOUND_SECTION.begin() , BOUND_SECTION.end() ,
                     compare_section( word ) ) ) {
      // we reached the bound section
      *actual_sec = LP_sections::LP_BOUND;
      return;
    }
   case( LP_sections::LP_BOUND ) :
   case( LP_sections::LP_GENERAL ) :
   case( LP_sections::LP_BINARY ) :
    if( std::any_of( GENERAL_SECTION.begin() , GENERAL_SECTION.end() ,
                     compare_section( word ) ) ) {
      // we reached the general section
      *actual_sec = LP_sections::LP_GENERAL;
      return;
    }
    if( std::any_of( BINARY_SECTION.begin() , BINARY_SECTION.end() ,
                     compare_section( word ) ) ) {
      // we reached the general section
      *actual_sec = LP_sections::LP_BINARY;
      return;
    }
    if( std::any_of( SEMI_CON_SECTION.begin() , SEMI_CON_SECTION.end() ,
                     compare_section( word ) ) ) {
      // we reached the semi-continuous section
      *actual_sec = LP_sections::LP_SEMI_CON;
      return;
    }
   case( LP_sections::LP_SEMI_CON ) :
    if( std::any_of( SOS_SECTION.begin() , SOS_SECTION.end() ,
                     compare_section( word ) ) ) {
      // we reached the sos section
      *actual_sec = LP_sections::LP_SOS;
      return;
    }
   case( LP_sections::LP_SOS ) :
    if( std::any_of( END_SECTION.begin() , END_SECTION.end() ,
                     compare_section( word ) ) ) {
      // we reached the sos section
      *actual_sec = LP_sections::LP_END;
      return;
    }
    break;
   case( LP_sections::LP_END ) :
    break; // nothing to do
   default : 
    throw( std::logic_error(
       "Error in reading LP file" ) );
  }

 // No new section has been reached. Nothing to do.
 return;
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::guts_of_deserialize( const netCDF::NcGroup & group )
{
 // first deserialise the abstract representation out of a LP or MPS file
 auto mod = group.getVar( "Model" );
 
 // check if the LP/MPS representation of the block is provided 
 if( ! mod.isNull() ) {
  // Prepare the stream of the file to be read
  std::string str;
  get_var_values( mod , &str , { 0 } , { 1 } );
  std::istringstream file( str );

  /* Get the format of the file provided. Possible values for this attribute
  *  are:
  *    'L' if we have to read the file from an .lp file; 
  *    'M' if we have to read the file from an .mps file;
  *  
  *  If no format is provided, we suppose that the file is provided in a .lp 
  *  format. */
  char type;
  auto gtype = mod.getAtt( "ModelType" );
  if( gtype.isNull() )
   type = 'L';
  else
   gtype.getValues( &type );

  if( type == 'L' )
   read_lp( file ); // read the .lp file
  else
   read_mps( file ); // read the .mps file
  }

 // deserialize the "abstract only inner Block"
 netCDF::NcDim nib = group.getDim( "NumberInnerBlock" );
 if( nib.isNull() )
  return;

 auto nibs = nib.getSize();

 if( v_Block.size() < nibs )
  v_Block.resize( nibs, nullptr );

 for( auto i = get_first_inner_Block() ; i < nibs ; ++i ) {
  auto bi = group.getGroup( "Block_" + std::to_string( i ) );
  if( bi.isNull() )
   throw( std::invalid_argument( "inner Block not found" ) );
  v_Block[ i ] = new_Block( bi , this );
  }
 }  // end( AbstractBlock::guts_of_deserialize )

/*--------------------------------------------------------------------------*/

std::vector< std::string > AbstractBlock::expected_dims( void ) const {
 auto ret = Block::expected_dims();
 ret.push_back( "NumberInnerBlock" );

 return( ret );
 }

/*--------------------------------------------------------------------------*/

std::vector< std::string > AbstractBlock::expected_vars( void ) const {
 auto ret = Block::expected_vars();
 ret.push_back( "Model" );

 return( ret );
 }


/*--------------------------------------------------------------------------*/
/*--------------------- MIRRORING ANOTHER Block ----------------------------*/
/*--------------------------------------------------------------------------*/

/* The copy of a group is made by the group itself, which knows the type of
 * the container it views and can therefore say how to build another one of
 * the same shape in the copy; what is left to do here is to pair the objects
 * of the two, which come in the same order, the storage order being what a
 * group promises [see BaseGroup]. */

template< class C , class F >
static bool mirror_elements( const BaseGroup & src , const BaseGroup & dst ,
                             F f )
{
 if( ! src.elements_are< C >() )
  return( false );  // the group is of another type, the caller tries on

 std::vector< C * > copy;
 copy.reserve( dst.get_num_elements() );
 dst.for_each_as< C >( [ & copy ]( C & d ) { copy.push_back( & d ); } );

 Block::Index i = 0;
 src.for_each_as< C >( [ & f , & copy , & i ]( C & o ) {
   if( i < copy.size() )
    f( o , * copy[ i ] );
   ++i;
   } );

 return( true );
 }

/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/

bool AbstractBlock::check_count( std::size_t src , std::size_t dst ,
                                 const std::string & what )
{
 if( src == dst )
  return( true );

 v_issues.push_back( what + " holds " + std::to_string( src ) +
                     " objects and its copy " + std::to_string( dst ) +
                     ": the shape of the group is one the copy does not "
                     "reproduce" );
 return( true );   // the group was of that type all the same
 }

/*--------------------------------------------------------------------------*/

Function * AbstractBlock::mirror_Function( const Function * fnct )
{
 if( ! fnct )
  return( nullptr );

 auto var_of = [ this ]( ColVariable * v ) -> ColVariable * {
  auto it = f_v_map.find( v );
  return( it != f_v_map.end() ? it->second : v );
  };

 if( auto lf = memo_cast< const LinearFunction * >( fnct ) ) {
  LinearFunction::v_coeff_pair cp;
  cp.reserve( lf->get_v_var().size() );
  for( auto & p : lf->get_v_var() )
   cp.emplace_back( var_of( p.first ) , p.second );
  return( new LinearFunction( std::move( cp ) , lf->get_constant_term() ) );
  }

 auto qf = memo_cast< const DQuadFunction * >( fnct );
 if( ! qf )
  return( nullptr );   // a Function that cannot be written on other Variable

 DQuadFunction::v_coeff_triple ct;
 ct.reserve( qf->get_v_var().size() );
 for( auto & tr : qf->get_v_var() )
  ct.emplace_back( var_of( std::get< 0 >( tr ) ) , std::get< 1 >( tr ) ,
                   std::get< 2 >( tr ) );

 // a QuadFunction is also a DQuadFunction; its off-diagonal terms are by
 // index of the active Variable, which the copy keeps in the same order
 if( auto nqf = memo_cast< const QuadFunction * >( fnct ) ) {
  QuadFunction::v_off_diag_term od;
  nqf->get_v_nd_var( od );
  return( new QuadFunction( std::move( ct ) , std::move( od ) ,
                            nqf->get_constant_term() ) );
  }

 return( new DQuadFunction( std::move( ct ) , qf->get_constant_term() ) );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::mirror_variables( Block * src , AbstractBlock * dst ,
                                      bool flat )
{
 f_b_map[ src ] = dst;

 // the copy of an inner Block copied into that of an ancestor has the
 // Variable of the ancestor, whose coefficients in the rows outside of src
 // are not scaled [see mirror()]
 if( flat ) {
  f_flat.insert( src );
  if( src->get_constraints_weight() != 1 )
   v_issues.push_back( src->name() + " has a constraints weight, which "
                       "the copy of an ancestor cannot carry" );
  }

 /* The type of a ColVariable carries everything about it but the fixing,
  * which is a state of its own and goes with the value it fixes it at. */

 auto take = [ this , dst ]( ColVariable & s , ColVariable & d ) {
  d.set_Block( dst );
  d.set_type( s.get_type() , eNoMod );
  d.set_value( s.get_value() );
  if( s.is_fixed() )
   d.is_fixed( true , eNoMod );
  f_v_map[ & s ] = & d;
  f_v_rmap[ & d ] = & s;
  };

 // each group of the original makes a group of the copy, of the same type
 // and shape, and the objects are paired in storage order
 auto mirror_group = [ & ]( const BaseGroup & group , bool dynamic ) {
  const std::string what = std::string( dynamic ? "dynamic" : "static" ) +
                           " Variable group " +
                           std::to_string( group.get_index() ) + " of " +
                           src->name();

  // in the copy of an ancestor the name says which Block the group is of
  std::string name( group.get_name() );
  if( flat && ( ! name.empty() ) && ( ! src->name().empty() ) )
   name = src->name() + "." + name;

  if( ! group.clone_into( dst , std::move( name ) ) ) {
   v_issues.push_back( what + " is one the copy cannot make, it is empty "
                       "in the copy" );
   dynamic ? dst->add_dynamic_variable() : dst->add_static_variable();
   return;
   }

  const auto & copy = dynamic ? dst->get_dynamic_variable_groups().back()
                              : dst->get_static_variable_groups().back();

  if( ! mirror_elements< ColVariable >( group , *copy , take ) )
   v_issues.push_back( what + " is not made of ColVariable" );
  else
   check_count( group.get_num_elements() , copy->get_num_elements() , what );
  };

 for( const auto & group : src->get_static_variable_groups() )
  if( group )
   mirror_group( *group , false );
  else
   dst->add_static_variable();

 for( const auto & group : src->get_dynamic_variable_groups() )
  if( group )
   mirror_group( *group , true );
  else
   dst->add_dynamic_variable();

 // the inner Block: a Constraint of any of them may use their Variable;
 // those copied into an ancestor go into dst, as all the inner Block of one
 // of them do
 for( Index i = 0 ; i < src->get_number_nested_Blocks() ; ++i ) {
  if( flat || ( ( src == f_mirrored ) &&
                ( std::find( v_flat.begin() , v_flat.end() , i ) !=
                  v_flat.end() ) ) ) {
   mirror_variables( src->get_nested_Block( i ) , dst , true );
   continue;
   }
  auto inner = new AbstractBlock( dst );
  inner->set_name( std::string( src->get_nested_Block( i )->name() ) );
  // the weight of the Objective and the constraints weight, those of the
  // original [see Block::set_objective_weight() and
  // Block::set_constraints_weight()], are set before anybody can listen
  inner->f_objective_weight =
   src->get_nested_Block( i )->get_objective_weight();
  inner->f_constraints_weight =
   src->get_nested_Block( i )->get_constraints_weight();
  dst->add_nested_Block( inner );
  mirror_variables( src->get_nested_Block( i ) , inner );
  }
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::mirror_constraints( Block * src , AbstractBlock * dst ,
                                        bool flat , double w )
{
 auto var_of = [ this ]( ColVariable * v ) -> ColVariable * {
  auto it = f_v_map.find( v );
  return( it != f_v_map.end() ? it->second : v );
  };

 /* A FRowConstraint whose Function cannot be written on the Variable of the
  * copy is left there with an empty Function and free sides, i.e., as the
  * row that says nothing: the copy is then a relaxation of the original, and
  * the issue says which row made it one. */

 auto take_frow = [ & ]( FRowConstraint & s , FRowConstraint & d ) {
  d.set_Block( dst );
  auto nf = mirror_Function( s.get_function() );
  if( ! nf ) {
   v_issues.push_back( "the Function of a FRowConstraint of " + src->name() +
                       " cannot be written on other Variable, the row is "
                       "relaxed" );
   d.set_function( new LinearFunction() , eNoMod );
   d.set_lhs( -Inf< RowConstraint::RHSValue >() , eNoMod );
   d.set_rhs( Inf< RowConstraint::RHSValue >() , eNoMod );
   return;
   }
  d.set_function( nf , eNoMod );
  d.set_lhs( s.get_lhs() , eNoMod );
  d.set_rhs( s.get_rhs() , eNoMod );
  if( s.is_relaxed() )
   d.relax( true , eNoMod );
  f_c_map[ & s ] = & d;
  };

 /* The OneVarConstraint family: the concrete type is what says which sides
  * the constraint has, so the copy is of the very same type and only the
  * sides that the type does not fix are set. */

 auto take_one = [ & ]( OneVarConstraint & s , OneVarConstraint & d ) {
  d.set_Block( dst );
  d.set_variable( var_of( static_cast< ColVariable * >(
                                         s.get_active_var( 0 ) ) ) , eNoMod );
  if( s.is_relaxed() )
   d.relax( true , eNoMod );
  f_c_map[ & s ] = & d;
  };

 auto box = [ & ]( BoxConstraint & s , BoxConstraint & d ) {
  take_one( s , d );
  d.set_lhs( s.get_lhs() , eNoMod );
  d.set_rhs( s.get_rhs() , eNoMod );
  };
 auto lb0 = [ & ]( LB0Constraint & s , LB0Constraint & d ) {
  take_one( s , d ); d.set_rhs( s.get_rhs() , eNoMod ); };
 auto ub0 = [ & ]( UB0Constraint & s , UB0Constraint & d ) {
  take_one( s , d ); d.set_lhs( s.get_lhs() , eNoMod ); };
 auto lbc = [ & ]( LBConstraint & s , LBConstraint & d ) {
  take_one( s , d ); d.set_lhs( s.get_lhs() , eNoMod ); };
 auto ubc = [ & ]( UBConstraint & s , UBConstraint & d ) {
  take_one( s , d ); d.set_rhs( s.get_rhs() , eNoMod ); };
 auto nnc = [ & ]( NNConstraint & s , NNConstraint & d ) {
  take_one( s , d ); };
 auto npc = [ & ]( NPConstraint & s , NPConstraint & d ) {
  take_one( s , d ); };
 auto zoc = [ & ]( ZOConstraint & s , ZOConstraint & d ) {
  take_one( s , d ); };

 // the concrete type of a group says which of the lambdas above applies to
 // it; the first that claims it is the one, as the group is homogeneous
 auto copy_rows = [ & ]( const BaseGroup & s , const BaseGroup & d ) {
  return( mirror_elements< FRowConstraint >( s , d , take_frow ) ||
	  mirror_elements< BoxConstraint >( s , d , box ) ||
	  mirror_elements< LB0Constraint >( s , d , lb0 ) ||
	  mirror_elements< UB0Constraint >( s , d , ub0 ) ||
	  mirror_elements< LBConstraint >( s , d , lbc ) ||
	  mirror_elements< UBConstraint >( s , d , ubc ) ||
	  mirror_elements< NNConstraint >( s , d , nnc ) ||
	  mirror_elements< NPConstraint >( s , d , npc ) ||
	  mirror_elements< ZOConstraint >( s , d , zoc ) );
  };

 auto mirror_group = [ & ]( const BaseGroup & group , bool dynamic ) {
  const std::string what = std::string( dynamic ? "dynamic" : "static" ) +
                           " Constraint group " +
                           std::to_string( group.get_index() ) + " of " +
                           src->name();

  // a group of cones is not cloned: the copy would hold cones built by the
  // void constructor, with dimension 0, that it cannot fill
  if( inspection::cone_kind_of( group ) >= 0 ) {
   v_issues.push_back( what + " is a group of ConeConstraint, which the "
                       "mirror cannot copy, it is empty in the copy" );
   dynamic ? dst->add_dynamic_constraint() : dst->add_static_constraint();
   return;
   }

  std::string name( group.get_name() );
  if( flat && ( ! name.empty() ) && ( ! src->name().empty() ) )
   name = src->name() + "." + name;

  if( ! group.clone_into( dst , std::move( name ) ) ) {
   v_issues.push_back( what + " is one the copy cannot make, it is empty "
                       "in the copy" );
   dynamic ? dst->add_dynamic_constraint() : dst->add_static_constraint();
   return;
   }

  const auto & copy = dynamic ? dst->get_dynamic_constraint_groups().back()
                              : dst->get_static_constraint_groups().back();

  if( ! copy_rows( group , *copy ) )
   v_issues.push_back( what + " is of a type the mirror does not know, the "
                       "group is empty in the copy" );
  else
   check_count( group.get_num_elements() , copy->get_num_elements() , what );
  };

 for( const auto & group : src->get_static_constraint_groups() )
  if( group )
   mirror_group( *group , false );
  else
   dst->add_static_constraint();

 for( const auto & group : src->get_dynamic_constraint_groups() )
  if( group )
   mirror_group( *group , true );
  else
   dst->add_dynamic_constraint();

 // the Objective, which the copy has only if the original has one; that of
 // a Block copied into an ancestor is summed into the one of the latter
 if( flat ) {
  if( auto obj = src->get_objective() )
   flat_objective( src , obj , dst , w );
  }
 else
  if( auto obj = src->get_objective() ) {
  auto fobj = memo_cast< FRealObjective * >( obj );
  Function * nf = fobj ? mirror_Function( fobj->get_function() ) : nullptr;
  if( nf ) {
   auto nobj = new FRealObjective( dst , nf );
   nobj->set_sense( obj->get_sense() , eNoMod );
   dst->set_objective( nobj , eNoMod );
   dst->f_own_obj = nobj;
   }
  else
   v_issues.push_back( "the Objective of " + src->name() + " cannot be "
                       "written on other Variable, the copy has none" );
  }

 for( Index i = 0 ; i < src->get_number_nested_Blocks() ; ++i ) {
  auto inner = src->get_nested_Block( i );
  if( f_flat.contains( inner ) )
   mirror_constraints( inner , dst , true ,
                       w * inner->get_objective_weight() );
  else
   mirror_constraints( inner , mirror_of_Block( inner ) );
  }
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::flat_objective( const Block * src , Objective * obj ,
                                    AbstractBlock * dst , double w )
{
 auto fobj = memo_cast< FRealObjective * >( obj );
 auto slf = fobj ? memo_cast< const LinearFunction * >( fobj->get_function() )
                 : nullptr;
 if( ! slf ) {
  v_issues.push_back( "the Objective of " + src->name() + " is not linear, "
                      "it cannot be summed into that of the copy of an "
                      "ancestor" );
  return;
  }

 auto dfo = memo_cast< FRealObjective * >( dst->get_objective() );
 if( ! dst->get_objective() ) {
  dfo = new FRealObjective( dst , new LinearFunction() );
  dfo->set_sense( obj->get_sense() , eNoMod );
  dst->set_objective( dfo , eNoMod );
  dst->f_own_obj = dfo;
  }
 auto dlf = dfo ? memo_cast< LinearFunction * >( dfo->get_function() )
                : nullptr;
 if( ! dlf ) {
  v_issues.push_back( "the Objective of the copy is not linear, that of " +
                      src->name() + " cannot be summed into it" );
  return;
  }
 if( dfo->get_sense() != obj->get_sense() ) {
  v_issues.push_back( "the Objective of " + src->name() + " has the "
                      "opposite sense of that of the copy" );
  return;
  }

 auto terms = dlf->get_v_var();
 for( auto & [ x , a ] : mirror_terms( slf ) )
  terms.emplace_back( x , w * a );
 sync_linear( dlf , dfo , terms ,
              dlf->get_constant_term() + w * slf->get_constant_term() ,
              eNoMod );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::mirror( Block * blck , const std::vector< Index > & flat )
{
 static const std::string _prfx = "AbstractBlock::mirror: ";

 if( ! blck )
  throw( std::invalid_argument( _prfx + "no Block to mirror" ) );

 if( f_mirrored )
  throw( std::logic_error( _prfx +
			   "this AbstractBlock mirrors one already" ) );

 if( get_number_static_variables() || get_number_dynamic_variables() ||
     get_number_static_constraints() || get_number_dynamic_constraints() ||
     get_number_nested_Blocks() || get_objective() )
  throw( std::logic_error( _prfx + "the AbstractBlock is not empty" ) );

 for( auto i : flat )
  if( i >= blck->get_number_nested_Blocks() )
   throw( std::invalid_argument( _prfx + "no inner Block " +
                                 std::to_string( i ) + " to copy" ) );

 f_mirrored = blck;
 v_flat = flat;
 f_objective_weight = blck->get_objective_weight();
 f_constraints_weight = blck->get_constraints_weight();

 /* Two passes over the subtree: a Constraint of any of its Block can be
  * written in the Variable of any other, hence every Variable has to have
  * its copy before the first Constraint is copied. */

 mirror_variables( blck , this );
 mirror_constraints( blck , this );

 // the size Variable of blck stays what it is: one it owns has its copy
 // here, one it has been given is outside of the subtree and used as it is
 if( auto sv = memo_cast< ColVariable * >( blck->get_size_variable() ) ) {
  if( auto cv = mirror_of( sv ) )
   set_owned_size_variable( cv );
  }
 else
  f_size_kept = memo_cast< ColVariable * >(
				       blck->get_given_size_variable() );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::mirror_read( void )
{
 for( auto & el : f_v_map )
  el.second->set_value( el.first->get_value() );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::mirror_write( void )
{
 for( auto & el : f_v_map )
  const_cast< ColVariable * >( el.first )->set_value( el.second->get_value() );
 }

/*--------------------------------------------------------------------------*/
/*---------------------- SIZING THE COPY OF A BLOCK ------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

using RHSValue = RowConstraint::RHSValue;

const RHSValue RINF = Inf< RHSValue >();

/*--------------------------------------------------------------------------*/
// whether the type of a OneVarConstraint lets one set its lower / upper side

bool lower_settable( const OneVarConstraint * c )
{
 return( memo_cast< const BoxConstraint * >( c ) ||
         memo_cast< const LBConstraint * >( c ) ||
         memo_cast< const UB0Constraint * >( c ) );
 }

bool upper_settable( const OneVarConstraint * c )
{
 return( memo_cast< const BoxConstraint * >( c ) ||
         memo_cast< const UBConstraint * >( c ) ||
         memo_cast< const LB0Constraint * >( c ) );
 }

/*--------------------------------------------------------------------------*/
// sets the two sides of a RowConstraint in the order that never has the
// lower above the upper in between

void set_sides( RowConstraint * c , RHSValue l , RHSValue u , ModParam par )
{
 if( ( c->get_lhs() == l ) && ( c->get_rhs() == u ) )
  return;
 if( l == u )
  c->set_both( l , par );
 else
  if( l <= c->get_rhs() ) {
   c->set_lhs( l , par );
   c->set_rhs( u , par );
   }
  else {
   c->set_rhs( u , par );
   c->set_lhs( l , par );
   }
 }

/*--------------------------------------------------------------------------*/
// sets the sides of a OneVarConstraint that its type lets one set

void set_bound_sides( OneVarConstraint * c , RHSValue l , RHSValue u ,
                      ModParam par )
{
 const bool ls = lower_settable( c );
 const bool us = upper_settable( c );
 if( ls && us )
  set_sides( c , l , u , par );
 else
  if( ls ) {
   if( c->get_lhs() != l )
    c->set_lhs( l , par );
   }
  else
   if( us && ( c->get_rhs() != u ) )
    c->set_rhs( u , par );
 }

/*--------------------------------------------------------------------------*/
// true if the sized copy of a bound has to be on a ColVariable of its own:
// with its sides 0 kept and the others infinite it would have no finite side
// left, which some Solver take as a side all the same, or it has a nonzero
// side that its type does not let one change

bool needs_own_variable( const OneVarConstraint * c )
{
 const RHSValue l = c->get_lhs();
 const RHSValue u = c->get_rhs();
 if( ( ( l != 0 ) && ( l > -RINF ) && ( ! lower_settable( c ) ) ) ||
     ( ( u != 0 ) && ( u < RINF ) && ( ! upper_settable( c ) ) ) )
  return( true );
 return( ( l != 0 ) && ( u != 0 ) );
 }

/*--------------------------------------------------------------------------*/

void set_relaxed( Constraint * c , bool relaxed , ModParam par )
{
 if( c->is_relaxed() != relaxed )
  c->relax( relaxed , par );
 }

/*--------------------------------------------------------------------------*/

bool is_registered( ColVariable * x , ThinVarDepInterface * owner )
{
 const auto & act = x->active_stuff();
 return( std::binary_search( act.begin() , act.end() , owner ) );
 }

}  // end( namespace )

/*--------------------------------------------------------------------------*/

LinearFunction::v_coeff_pair AbstractBlock::mirror_terms(
                                                  const LinearFunction * lf )
{
 LinearFunction::v_coeff_pair terms;
 terms.reserve( lf->get_v_var().size() + 1 );
 for( auto & [ x , a ] : lf->get_v_var() ) {
  auto it = f_v_map.find( x );
  terms.emplace_back( it != f_v_map.end() ? it->second : x , a );
  }
 return( terms );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::sync_linear( LinearFunction * lf ,
                                 ThinVarDepInterface * owner ,
                                 const LinearFunction::v_coeff_pair & want ,
                                 double cnst , ModParam par )
{
 std::map< ColVariable * , double > w;
 for( auto & [ x , a ] : want )
  w[ x ] += a;

 auto var = [ lf ]( Index i ) {
  return( static_cast< ColVariable * >( lf->get_active_var( i ) ) );
  };

 // first the terms that go
 Subset rmv;
 std::vector< ColVariable * > gone;
 for( Index i = 0 ; i < lf->get_num_active_var() ; ++i )
  if( w.find( var( i ) ) == w.end() ) {
   rmv.push_back( i );
   gone.push_back( var( i ) );
   }
 if( ! rmv.empty() ) {
  if( auto row = memo_cast< FRowConstraint * >( owner ) )
   row->remove_variables( std::move( rmv ) , true , par );
  else
   lf->remove_variables( std::move( rmv ) , true , par );
  }

 // then the coefficients that change
 Subset idx;
 LinearFunction::Vec_FunctionValue cf;
 for( Index i = 0 ; i < lf->get_num_active_var() ; ++i ) {
  const double a = w[ var( i ) ];
  if( lf->get_coefficient( i ) != a ) {
   idx.push_back( i );
   cf.push_back( a );
   }
  }
 if( ! idx.empty() )
  lf->modify_coefficients( std::move( cf ) , std::move( idx ) , true , par );

 // then the terms that come
 auto active = [ lf , &var ]( void ) {
  std::unordered_set< const Variable * > act;
  act.reserve( lf->get_num_active_var() );
  for( Index i = 0 ; i < lf->get_num_active_var() ; ++i )
   act.insert( var( i ) );
  return( act );
  };
 LinearFunction::v_coeff_pair add;
 {
  const auto act = active();
  for( auto & [ x , a ] : w )
   if( ! act.contains( x ) )
    add.emplace_back( x , a );
  }
 if( ! add.empty() )
  lf->add_variables( std::move( add ) , par );

 if( lf->get_constant_term() != cnst )
  lf->set_constant_term( cnst , par );

 // the owner registers itself with a Variable coming in, or going away,
 // only when it receives the Modification, which par may not ask for
 if( owner ) {
  const auto act = active();
  for( auto x : gone )
   if( ( ! act.contains( x ) ) && is_registered( x , owner ) )
    x->remove_active( owner );
  for( Index i = 0 ; i < lf->get_num_active_var() ; ++i )
   if( ! is_registered( var( i ) , owner ) )
    var( i )->add_active( owner );
  }
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::size_rows(
  const void * key , AbstractBlock * where ,
  std::vector< std::tuple< LinearFunction::v_coeff_pair , double ,
			   double > > &&
    rows ,
  bool relaxed , ModParam par )
{
 auto hit = f_size_help.find( key );
 if( ( hit == f_size_help.end() ) && rows.empty() )
  return;

 auto & have = f_size_help[ key ];
 auto list = where->f_size_list;

 // the rows that are there too many go
 if( have.size() > rows.size() ) {
  std::vector< std::list< FRowConstraint >::iterator > its;
  for( auto i = rows.size() ; i < have.size() ; ++i )
   for( auto it = list->begin() ; it != list->end() ; ++it )
    if( & *it == have[ i ] ) {
     its.push_back( it );
     break;
     }
  have.resize( rows.size() );
  where->remove_dynamic_constraints( *list , its , par );
  }

 // the rows that are there are written in place
 for( std::size_t i = 0 ; i < have.size() ; ++i ) {
  auto row = have[ i ];
  auto & [ terms , l , u ] = rows[ i ];
  sync_linear( static_cast< LinearFunction * >( row->get_function() ) ,
               row , terms , 0 , par );
  set_sides( row , l , u , par );
  set_relaxed( row , relaxed , par );
  }

 // the rows that are missing come
 if( rows.size() > have.size() ) {
  std::list< FRowConstraint > tmp;
  for( auto i = have.size() ; i < rows.size() ; ++i ) {
   auto & [ terms , l , u ] = rows[ i ];
   tmp.emplace_back();
   auto & row = tmp.back();
   row.set_function( new LinearFunction( std::move( terms ) ) , eNoMod );
   row.set_lhs( l , eNoMod );
   row.set_rhs( u , eNoMod );
   if( relaxed )
    row.relax( true , eNoMod );
   }
  for( auto & row : tmp )
   have.push_back( & row );
  where->add_dynamic_constraints( *list , tmp , par );
  }

 if( have.empty() )
  f_size_help.erase( key );
 }

/*--------------------------------------------------------------------------*/

ColVariable * AbstractBlock::size_dummy( const void * key , bool want ,
                                        ModParam par )
{
 auto it = f_size_dummy.find( key );
 if( want ) {
  if( it != f_size_dummy.end() )
   return( it->second );
  std::list< ColVariable > tmp( 1 );
  auto d = & tmp.front();
  add_dynamic_variables( *f_size_vars , tmp , par );
  f_size_dummy[ key ] = d;
  return( d );
  }

 if( it == f_size_dummy.end() )
  return( nullptr );
 for( auto vit = f_size_vars->begin() ; vit != f_size_vars->end() ; ++vit )
  if( & *vit == it->second ) {
   remove_dynamic_variable( *f_size_vars , vit , par , par );
   break;
   }
 f_size_dummy.erase( it );
 return( nullptr );
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::size_constraint( const Constraint * src , ModParam par )
{
 auto srow = memo_cast< const RowConstraint * >( src );
 if( ! srow )
  return( false );
 auto cit = f_c_map.find( srow );
 if( cit == f_c_map.end() )
  return( false );

 auto * v = f_size_var;
 using Rows = std::vector< std::tuple< LinearFunction::v_coeff_pair ,
                                       double , double > >;

 // a bound: in the sized form its sides 0 stay, being the same at any
 // size, while the others are rows of the size group; the copy keeps the
 // sides 0 and has the others infinite, unless that leaves it with no
 // finite side or with a nonzero side its type does not let one change, in
 // which case it is on a ColVariable of its own, which nothing else uses
 // [see size_dummy()], and all its finite sides are rows. Where it is is
 // decided the first time, a Solver not being told of a OneVarConstraint
 // that changes its ColVariable
 if( auto sb = memo_cast< const OneVarConstraint * >( src ) ) {
  auto db = static_cast< OneVarConstraint * >( cit->second );
  auto where = static_cast< AbstractBlock * >( db->get_Block() );
  auto sx = static_cast< ColVariable * >( sb->get_active_var( 0 ) );
  auto xit = f_v_map.find( sx );
  auto x = xit != f_v_map.end() ? xit->second : sx;

  if( ! v ) {
   if( db->get_active_var( 0 ) != x )
    db->set_variable( x , par );
   size_dummy( src , false , par );
   f_size_onx.erase( src );
   set_bound_sides( db , sb->get_lhs() , sb->get_rhs() , par );
   set_relaxed( db , sb->is_relaxed() , par );
   size_rows( src , where , {} , false , par );
   return( true );
   }

  const RHSValue l = sb->get_lhs();
  const RHSValue u = sb->get_rhs();
  bool own = f_size_dummy.count( src );
  if( ( ! own ) && ( ! f_size_onx.count( src ) ) ) {
   own = needs_own_variable( sb );
   if( ! own )
    f_size_onx.insert( src );
   }

  if( own ) {
   auto dummy = size_dummy( src , true , par );
   if( db->get_active_var( 0 ) != dummy )
    db->set_variable( dummy , par );
   set_bound_sides( db , l , u , par );
   }
  else
   set_bound_sides( db , ( l == 0 ) ? 0 : -RINF , ( u == 0 ) ? 0 : RINF ,
                    par );
  set_relaxed( db , sb->is_relaxed() , par );

  // the rows of the sides, the sides 0 only if the copy is not on x
  const bool lr = ( l > -RINF ) && ( own || ( l != 0 ) );
  const bool ur = ( u < RINF ) && ( own || ( u != 0 ) );
  Rows rows;
  if( lr && ur && ( l == u ) )
   rows.emplace_back( LinearFunction::v_coeff_pair( { { x , 1 } ,
                                                       { v , - l } } ) ,
                      0 , 0 );
  else {
   if( lr )
    rows.emplace_back( LinearFunction::v_coeff_pair( { { x , 1 } ,
                                                        { v , - l } } ) ,
                       0 , RINF );
   if( ur )
    rows.emplace_back( LinearFunction::v_coeff_pair( { { x , 1 } ,
                                                        { v , - u } } ) ,
                       -RINF , 0 );
   }
  size_rows( src , where , std::move( rows ) , sb->is_relaxed() , par );
  return( true );
  }

 auto sr = memo_cast< const FRowConstraint * >( src );
 auto dr = memo_cast< FRowConstraint * >( cit->second );
 if( ( ! sr ) || ( ! dr ) )
  return( false );

 auto slf = memo_cast< const LinearFunction * >( sr->get_function() );
 auto dlf = memo_cast< LinearFunction * >( dr->get_function() );
 if( ( ! slf ) || ( ! dlf ) ) {
  // a row that is not linear is written again whole, which no Solver of
  // the copy hears of, and it cannot be sized
  if( v || ( Observer::par2mod( par ) != eNoMod ) )
   return( false );
  auto nf = mirror_Function( sr->get_function() );
  if( ! nf )
   return( false );
  dr->set_function( nf , eNoMod , true );
  set_sides( dr , sr->get_lhs() , sr->get_rhs() , eNoMod );
  set_relaxed( dr , sr->is_relaxed() , eNoMod );
  return( true );
  }

 auto terms = mirror_terms( slf );
 auto where = static_cast< AbstractBlock * >( dr->get_Block() );

 if( ! v ) {
  sync_linear( dlf , dr , terms , slf->get_constant_term() , par );
  set_sides( dr , sr->get_lhs() , sr->get_rhs() , par );
  set_relaxed( dr , sr->is_relaxed() , par );
  size_rows( src , where , {} , false , par );
  return( true );
  }

 // l <= a x + c <= u is ( l - c ) v <= a x <= ( u - c ) v
 const double c = slf->get_constant_term();
 const RHSValue l = sr->get_lhs() > -RINF ? sr->get_lhs() - c : -RINF;
 const RHSValue u = sr->get_rhs() < RINF ? sr->get_rhs() - c : RINF;

 Rows rows;
 RHSValue ml = -RINF;
 RHSValue mu = RINF;
 if( ( l > -RINF ) && ( u < RINF ) ) {
  if( l != u ) {  // a ranged row: the lower side is a row of the size group
   auto lower = terms;
   lower.emplace_back( v , - l );
   rows.emplace_back( std::move( lower ) , 0 , RINF );
   }
  terms.emplace_back( v , - u );
  ml = l == u ? 0 : -RINF;
  mu = 0;
  }
 else
  if( u < RINF ) {
   terms.emplace_back( v , - u );
   mu = 0;
   }
  else
   if( l > -RINF ) {
    terms.emplace_back( v , - l );
    ml = 0;
    }

 sync_linear( dlf , dr , terms , 0 , par );
 set_sides( dr , ml , mu , par );
 set_relaxed( dr , sr->is_relaxed() , par );
 size_rows( src , where , std::move( rows ) , sr->is_relaxed() , par );
 return( true );
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::size_variable( const ColVariable * src , ModParam par )
{
 auto it = f_v_map.find( src );
 if( it == f_v_map.end() )
  return( false );
 auto dst = it->second;
 auto where = static_cast< AbstractBlock * >( dst->get_Block() );
 auto * v = f_size_var;
 const auto t = src->get_type();

 if( ! v ) {
  if( dst->get_type() != t )
   dst->set_type( t , par );
  if( src->is_fixed() ) {
   dst->set_value( src->get_value() );
   if( ! dst->is_fixed() )
    dst->is_fixed( true , par );
   }
  else
   if( dst->is_fixed() )
    dst->is_fixed( false , par );
  size_rows( src , where , {} , false , par );
  return( true );
  }

 if( src->is_integer() )
  return( false );

 // the bounds -1 / 1 of a unitary type are rows, and the copy has the type
 // without them; a fixed value c is the row x - c v = 0
 const auto st = ColVariable::var_type( t & ~ ColVariable::var_type( 8 ) );
 if( dst->get_type() != st )
  dst->set_type( st , par );
 if( dst->is_fixed() )
  dst->is_fixed( false , par );

 std::vector< std::tuple< LinearFunction::v_coeff_pair , double , double > >
  rows;
 if( src->is_fixed() )
  rows.emplace_back( LinearFunction::v_coeff_pair(
                      { { dst , 1 } , { v , - src->get_value() } } ) , 0 , 0 );
 else
  if( t & 8 ) {
   if( ! ( t & 2 ) )
    rows.emplace_back( LinearFunction::v_coeff_pair( { { dst , 1 } ,
                                                        { v , 1 } } ) ,
                       0 , RINF );
   if( ! ( t & 4 ) )
    rows.emplace_back( LinearFunction::v_coeff_pair( { { dst , 1 } ,
                                                        { v , -1 } } ) ,
                       -RINF , 0 );
   }
 size_rows( src , where , std::move( rows ) , false , par );
 return( true );
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::size_objective( const Block * src , ModParam par )
{
 // an Objective that is the sum of several ones is not rewritten from one
 if( ! f_flat.empty() )
  return( false );

 auto dst = mirror_of_Block( src );
 if( ! dst )
  return( false );
 auto sobj = src->get_objective();
 if( ! sobj )
  return( true );

 auto sfo = memo_cast< const FRealObjective * >( sobj );
 auto dfo = memo_cast< FRealObjective * >( dst->get_objective() );
 if( ( ! sfo ) || ( ! dfo ) )
  return( false );

 if( dfo->get_sense() != sfo->get_sense() )
  dfo->set_sense( sfo->get_sense() , par );

 auto slf = memo_cast< const LinearFunction * >( sfo->get_function() );
 auto dlf = memo_cast< LinearFunction * >( dfo->get_function() );
 if( ( ! slf ) || ( ! dlf ) ) {
  if( f_size_var || ( Observer::par2mod( par ) != eNoMod ) )
   return( false );
  auto nf = mirror_Function( sfo->get_function() );
  if( ! nf )
   return( false );
  dfo->set_function( nf , eNoMod , true );
  return( true );
  }

 // the constant term c0 is the term c0 v
 auto terms = mirror_terms( slf );
 double c0 = slf->get_constant_term();
 if( f_size_var ) {
  terms.emplace_back( f_size_var , c0 );
  c0 = 0;
  }
 sync_linear( dlf , dfo , terms , c0 , par );
 return( true );
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::size_all( ModParam par )
{
 for( auto & el : f_c_map )
  if( ! size_constraint( el.first , par ) )
   return( false );
 for( auto & el : f_v_map )
  if( ! size_variable( el.first , par ) )
   return( false );
 for( auto & el : f_b_map )
  if( ! size_objective( el.first , par ) )
   return( false );
 return( true );
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::set_size_variable( Variable * size_var ,
                                       c_ModParam issueAMod )
{
 auto v = memo_cast< ColVariable * >( size_var );
 if( size_var && ( ! v ) )
  return( false );
 if( ! f_mirrored )
  return( false );

 // the size Variable kept from the mirrored Block, or owned, is the only
 // one [see mirror()]
 if( get_size_variable() )
  return( false );
 if( f_size_kept )
  return( v == f_size_kept );
 if( v == f_size_var )
  return( v != nullptr );
 if( v && f_size_var )
  return( false );

 if( v ) {
  // check first that everything can be scaled, so that a refusal changes
  // nothing
  if( ( ! v_issues.empty() ) || ( ! f_flat.empty() ) )
   return( false );
  for( auto & el : f_c_map ) {
   if( auto sr = memo_cast< const FRowConstraint * >( el.first ) )
    if( ! memo_cast< const LinearFunction * >( sr->get_function() ) )
     return( false );
   }
  for( auto & el : f_v_map )
   if( el.first->is_integer() )
    return( false );
  for( auto & el : f_b_map )
   if( auto obj = el.first->get_objective() ) {
    auto fo = memo_cast< const FRealObjective * >( obj );
    if( ( ! fo ) ||
        ( ! memo_cast< const LinearFunction * >( fo->get_function() ) ) )
     return( false );
    }

  // the rows of an object go in the copy of its Block, so that a Solver
  // does not multiply the terms by the constraints weight of the Block,
  // which only concerns the rows outside of it [see mirror()]
  for( auto & el : f_b_map ) {
   auto b = el.second;
   if( b->f_size_list )
    continue;
   b->f_size_list = new std::list< FRowConstraint >;
   b->add_dynamic_constraint( *b->f_size_list , "size" );
   own_storage( b->get_dynamic_constraint_groups().back() , b->f_size_list );
   }
  if( ! f_size_vars ) {
   f_size_vars = new std::list< ColVariable >;
   add_dynamic_variable( *f_size_vars , "size" );
   own_storage( get_dynamic_variable_groups().back() , f_size_vars );
   }
  }

 f_size_var = v;
 if( ! size_all( issueAMod ) )
  throw( std::logic_error( "AbstractBlock::set_size_variable: the copy "
                           "cannot be written in the form it has checked" ) );
 return( true );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::mirror_write_duals( void )
{
 for( auto & [ src , dst ] : f_c_map ) {
  double dual = dst->get_dual();
  auto it = f_size_help.find( src );
  if( it != f_size_help.end() )
   for( auto row : it->second )
    dual += row->get_dual();
  const_cast< RowConstraint * >( src )->set_dual( dual );
  }
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::mirror_added( const BlockModAD * mod , ModParam par )
{
 if( mod->is_variable() ) {
  std::vector< Variable * > vars;
  mod->get_elements( vars );

  // a Variable of the copy that goes may be used outside of the copy, hence
  // it stays; the one of the original is gone, and is forgotten by comparing
  // its address alone
  if( ! mod->is_added() ) {
   for( auto var : vars )
    for( auto it = f_v_map.begin() ; it != f_v_map.end() ; ++it )
     if( static_cast< const Variable * >( it->first ) == var ) {
      f_v_rmap.erase( it->second );
      f_v_map.erase( it );
      break;
      }
   return( false );
   }

  for( auto var : vars ) {
   auto s = memo_cast< ColVariable * >( var );
   if( ! s )
    return( false );
   if( f_v_map.count( s ) )
    continue;
   auto db = mirror_of_Block( s->get_Block() );
   auto group = s->get_Group();
   if( ( ! db ) || ( ! group ) )
    return( false );
   auto list = db->get_dynamic_variable< ColVariable >( group->get_index() );
   if( ! list )
    return( false );

   std::list< ColVariable > tmp( 1 );
   auto d = & tmp.front();
   d->set_type( s->get_type() , eNoMod );
   d->set_value( s->get_value() );
   db->add_dynamic_variables( *list , tmp , par );
   f_v_map[ s ] = d;
   f_v_rmap[ d ] = s;
   if( ! size_variable( s , par ) )
    return( false );
   }
  return( true );
  }

 std::vector< Constraint * > cnsts;
 mod->get_elements( cnsts );

 // the concrete type of a Constraint says which std::list it is in
 auto by_type = [ & ]( Constraint * c , auto && f ) -> int {
  auto tryt = [ & ]( auto tag ) -> int {
   using T = typename decltype( tag )::type;
   auto t = dynamic_cast< T * >( c );
   return( t ? f( t ) : 0 );
   };
  int r;
  if( ( r = tryt( std::type_identity< FRowConstraint >{} ) ) ||
      ( r = tryt( std::type_identity< BoxConstraint >{} ) ) ||
      ( r = tryt( std::type_identity< LB0Constraint >{} ) ) ||
      ( r = tryt( std::type_identity< UB0Constraint >{} ) ) ||
      ( r = tryt( std::type_identity< LBConstraint >{} ) ) ||
      ( r = tryt( std::type_identity< UBConstraint >{} ) ) ||
      ( r = tryt( std::type_identity< NNConstraint >{} ) ) ||
      ( r = tryt( std::type_identity< NPConstraint >{} ) ) ||
      ( r = tryt( std::type_identity< ZOConstraint >{} ) ) )
   return( r );
  return( -1 );
  };

 if( mod->is_added() ) {
  for( auto c : cnsts ) {
   if( memo_cast< ConeConstraint * >( c ) )  // the mirror takes no cone
    return( false );
   auto rc = memo_cast< RowConstraint * >( c );
   if( ( ! rc ) || f_c_map.count( rc ) )
    continue;
   auto db = mirror_of_Block( c->get_Block() );
   auto group = c->get_Group();
   if( ( ! db ) || ( ! group ) )
    return( false );

   const int r = by_type( c , [ & ]( auto s ) -> int {
    using T = std::remove_pointer_t< decltype( s ) >;
    auto list = db->get_dynamic_constraint< T >( group->get_index() );
    if( ! list )
     return( -1 );
    std::list< T > tmp( 1 );
    auto d = & tmp.front();
    if constexpr( std::is_same_v< T , FRowConstraint > ) {
     auto nf = mirror_Function( s->get_function() );
     if( ! nf )
      return( -1 );
     d->set_function( nf , eNoMod );
     d->set_lhs( s->get_lhs() , eNoMod );
     d->set_rhs( s->get_rhs() , eNoMod );
     }
    else {
     // under a size Variable the copy goes on its own ColVariable from
     // the start [see size_constraint()]
     auto sx = static_cast< ColVariable * >( s->get_active_var( 0 ) );
     auto xit = f_v_map.find( sx );
     auto x = xit != f_v_map.end() ? xit->second : sx;
     if( f_size_var ) {
      if( needs_own_variable( s ) )
       x = size_dummy( s , true , par );
      else
       f_size_onx.insert( s );
      }
     d->set_variable( x , eNoMod );
     set_bound_sides( d , s->get_lhs() , s->get_rhs() , eNoMod );
     }
    if( s->is_relaxed() )
     d->relax( true , eNoMod );
    db->add_dynamic_constraints( *list , tmp , par );
    f_c_map[ s ] = d;
    return( 1 );
    } );
   if( ( r <= 0 ) || ( ! size_constraint( c , par ) ) )
    return( false );
   }
  return( true );
  }

 // removed: the copy goes, with the rows of the size group it has
 for( auto c : cnsts ) {
  auto rc = memo_cast< RowConstraint * >( c );
  auto cit = rc ? f_c_map.find( rc ) : f_c_map.end();
  if( cit == f_c_map.end() )
   return( false );
  auto dst = cit->second;
  auto db = dynamic_cast< AbstractBlock * >( dst->get_Block() );
  auto group = dst->get_Group();
  if( ( ! db ) || ( ! group ) )
   return( false );
  size_rows( rc , db , {} , false , par );
  f_c_map.erase( cit );

  const int r = by_type( dst , [ & ]( auto d ) -> int {
   using T = std::remove_pointer_t< decltype( d ) >;
   auto list = db->get_dynamic_constraint< T >( group->get_index() );
   if( ! list )
    return( -1 );
   for( auto it = list->begin() ; it != list->end() ; ++it )
    if( & *it == d ) {
     db->remove_dynamic_constraint( *list , it , par );
     return( 1 );
     }
   return( -1 );
   } );
  if( r <= 0 )
   return( false );
  size_dummy( rc , false , par );
  f_size_onx.erase( rc );
  }
 return( true );
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::mirror_forward_Modification( c_p_Mod mod ,
                                                 ModParam issueMod )
{
 if( ( ! f_mirrored ) || ( ! mod ) )
  return( false );

 if( auto gm = memo_cast< const GroupModification * >( mod ) ) {
  for( auto & sm : gm->sub_Modifications() )
   if( ! mirror_forward_Modification( sm.get() , issueMod ) )
    return( false );
  return( true );
  }

 // everything changed, which only mirror() can follow
 if( memo_cast< const NBModification * >( mod ) )
  return( false );

 // a physical Modification says nothing about the abstract representation
 if( ! memo_cast< const AModification * >( mod ) )
  return( true );

 // the coefficients of a Function, or its Variable: the Constraint or the
 // Objective it belongs to is the Observer of the Function
 const Function * fnct = nullptr;
 if( auto fm = memo_cast< const FunctionMod * >( mod ) )
  fnct = fm->function();
 else
  if( auto fvm = memo_cast< const FunctionModVars * >( mod ) )
   fnct = fvm->function();
 if( fnct ) {
  auto obs = fnct->get_Observer();
  if( auto cns = memo_cast< const FRowConstraint * >( obs ) )
   return( size_constraint( cns , issueMod ) );
  if( auto obj = memo_cast< const FRealObjective * >( obs ) )
   return( size_objective( obj->get_Block() , issueMod ) );
  return( false );
  }

 // the sides, the relaxing or the Variable of a Constraint
 if( auto cm = memo_cast< const ConstraintMod * >( mod ) )
  return( size_constraint( cm->constraint() , issueMod ) );

 // the type or the fixing of a ColVariable
 if( auto vm = memo_cast< const VariableMod * >( mod ) ) {
  auto src = memo_cast< const ColVariable * >( vm->variable() );
  return( src && size_variable( src , issueMod ) );
  }

 // the sense of the Objective
 if( auto om = memo_cast< const ObjectiveMod * >( mod ) )
  return( om->of() && size_objective( om->of()->get_Block() , issueMod ) );

 // dynamic Constraint or Variable
 if( auto am = memo_cast< const BlockModAD * >( mod ) )
  return( mirror_added( am , issueMod ) );

 // the weights of a Block, which are those of its copy; those of a Block
 // copied into an ancestor are in the coefficients of the copy [see
 // mirror()], and a Solver of the copy that cannot take the change leaves
 // it stale
 if( auto wm = memo_cast< const BlockWeightMod * >( mod ) ) {
  const Block * src = wm->get_Block();
  auto dst = mirror_of_Block( src );
  if( ( ! dst ) || f_flat.contains( src ) )
   return( false );
  const double wo = src->get_objective_weight();
  const double wc = src->get_constraints_weight();
  try {
   if( ( wm->which() == BlockWeightMod::eBoth ) && ( wo == wc ) )
    dst->set_weight( wo , issueMod );
   else {
    if( wm->which() & BlockWeightMod::eObjective )
     dst->set_objective_weight( wo , issueMod );
    if( wm->which() & BlockWeightMod::eConstraints )
     dst->set_constraints_weight( wc , issueMod );
    }
   }
  catch( std::logic_error & ) {
   return( false );
   }
  return( true );
  }

 return( false );   // one this does not know
 }

/*--------------------------------------------------------------------------*/
/*---------------------- THE DUAL OF THE AbstractBlock ---------------------*/
/*--------------------------------------------------------------------------*/

// a side of a row out of which the constant k is moved, an infinite side
// staying as it is

static RowConstraint::RHSValue moved( RowConstraint::RHSValue side ,
				      double k )
{
 const auto INF = Inf< RowConstraint::RHSValue >();
 return( ( side == - INF ) || ( side == INF ) ? side : side - k );
 }

/*--------------------------------------------------------------------------*/

Block * AbstractBlock::get_R3_Block( Configuration * r3bc , Block * base ,
				     Block * father )
{
 auto ic = dynamic_cast< SimpleConfiguration< int > * >( r3bc );
 if( ( ! ic ) || ( ic->f_value != kDualR3B ) )
  return( Block::get_R3_Block( r3bc , base , father ) );

 static const std::string _prfx = "AbstractBlock::get_R3_Block: ";
 using RHSValue = RowConstraint::RHSValue;
 const RHSValue INF = Inf< RHSValue >();

 AbstractBlock * dual = nullptr;
 if( base ) {
  dual = dynamic_cast< AbstractBlock * >( base );
  if( ! dual )
   throw( std::invalid_argument( _prfx + "base is not an AbstractBlock" ) );
  if( dual->get_number_static_variables() ||
      dual->get_number_dynamic_variables() ||
      dual->get_number_static_constraints() ||
      dual->get_number_dynamic_constraints() ||
      dual->get_number_nested_Blocks() || dual->get_objective() ||
      dual->f_mirrored || dual->f_dualized )
   throw( std::invalid_argument( _prfx + "base is not empty" ) );
  }

 // the Block of the subtree, breadth-first from this one- - - - - - - - - -

 std::vector< Block * > tree( 1 , this );
 for( Index k = 0 ; k < tree.size() ; ++k )
  for( Index i = 0 ; i < tree[ k ]->get_number_nested_Blocks() ; ++i )
   tree.push_back( tree[ k ]->get_nested_Block( i ) );

 // the columns: the ColVariable of each Block, static groups first - - - -

 std::vector< ColVariable * > cols;
 std::unordered_map< const Variable * , Index > col_of;

 for( auto b : tree ) {
  auto take = [ & ]( const Vec_Group & groups ) {
   for( const auto & group : groups ) {
    if( ( ! group ) || ( ! group->get_num_elements() ) )
     continue;
    if( ! group->for_each_as< ColVariable >( [ & ]( ColVariable & v ) {
	  if( v.is_integer() )
	   throw( std::logic_error( _prfx + "an integer ColVariable of " +
				    b->name() + " has no LP dual" ) );
	  col_of[ & v ] = cols.size();
	  cols.push_back( & v );
	  } ) )
     throw( std::logic_error( _prfx + "a Variable group of " + b->name() +
			      " is not made of ColVariable" ) );
    }
   };
  take( b->get_static_variable_groups() );
  take( b->get_dynamic_variable_groups() );
  }

 // the column of a Variable, Inf< Index >() for one outside of the
 // subtree, which is a constant of (P)
 auto column = [ & ]( const Variable * v ) {
  auto it = col_of.find( v );
  return( it == col_of.end() ? Inf< Index >() : it->second );
  };

 // the constraints weight of a Variable in a row of b [see
 // Block::get_constraints_weight( const Block * )], 1 for one of another
 // tree
 auto root_of = []( const Block * c ) {
  while( c->get_f_Block() )
   c = c->get_f_Block();
  return( c );
  };
 auto weight = [ & ]( const Variable * v , const Block * b ) -> double {
  const Block * vb = v->get_Block();
  if( ( ! vb ) || ( vb == b ) || ( root_of( vb ) != root_of( b ) ) )
   return( 1 );
  return( vb->get_constraints_weight( b ) );
  };

 // the rows: those of the Constraint, then those of the columns - - - - - -

 struct p_row {
  RowConstraint * cns;
  RHSValue lhs , rhs;
  double shift;  // the constant of the row, out of its sides
  std::vector< std::pair< Index , double > > terms;
  };
 std::vector< p_row > rows;

 for( auto b : tree ) {
  auto frow = [ & ]( FRowConstraint & c ) {
   if( c.is_relaxed() )
    return;
   p_row r{ & c , c.get_lhs() , c.get_rhs() , 0 , {} };
   if( auto f = c.get_function() ) {
    auto lf = memo_cast< const LinearFunction * >( f );
    if( ! lf )
     throw( std::logic_error( _prfx + "a FRowConstraint of " + b->name() +
			      " is not written on a LinearFunction" ) );
    r.shift = lf->get_constant_term();
    for( const auto & [ var , coeff ] : lf->get_v_var() ) {
     if( coeff == 0 )
      continue;
     const double a = weight( var , b ) * coeff;
     const Index j = column( var );
     if( j < Inf< Index >() )
      r.terms.emplace_back( j , a );
     else
      r.shift += a * var->get_value();
     }
    }
   rows.push_back( std::move( r ) );
   };

  auto onevar = [ & ]( OneVarConstraint & c ) {
   if( c.is_relaxed() )
    return;
   p_row r{ & c , c.get_lhs() , c.get_rhs() , 0 , {} };
   auto var = static_cast< const ColVariable * >( c.get_active_var( 0 ) );
   const Index j = column( var );
   if( j < Inf< Index >() )
    r.terms.emplace_back( j , 1 );
   else
    r.shift = var->get_value();
   rows.push_back( std::move( r ) );
   };

  auto take = [ & ]( const Vec_Group & groups ) {
   for( const auto & group : groups ) {
    if( ( ! group ) || ( ! group->get_num_elements() ) )
     continue;
    if( inspection::cone_kind_of( *group ) >= 0 ) {
     // relaxed cones are skipped, as relaxed rows are; the first enforced
     // one is refused, naming its cone
     const ConeConstraint * enforced = nullptr;
     group->for_each( [ & enforced ]( Constraint & c ) {
       if( ( ! enforced ) && ( ! c.is_relaxed() ) )
	enforced = static_cast< const ConeConstraint * >( & c ); } );
     if( enforced )
      throw( std::logic_error( _prfx + "a Constraint group of " + b->name()
			       + " holds a " + enforced->cone_name() +
			       " (a ConeConstraint) that is not relaxed, "
			       "which the dual cannot take" ) );
     continue;
     }
    if( ! for_each_RowConstraint( *group , frow , onevar ) )
     throw( std::logic_error( _prfx + "a Constraint group of " + b->name() +
			      " is neither of FRowConstraint nor of "
			      "OneVarConstraint" ) );
    }
   };
  take( b->get_static_constraint_groups() );
  take( b->get_dynamic_constraint_groups() );
  }

 for( Index j = 0 ; j < cols.size() ; ++j ) {
  const auto v = cols[ j ];
  RHSValue lb = v->get_lb();
  RHSValue ub = v->get_ub();
  if( v->is_fixed() )
   lb = ub = v->get_value();
  if( ( lb > - INF ) || ( ub < INF ) )
   rows.push_back( { nullptr , lb , ub , 0 , { { j , 1 } } } );
  }

 // the costs, each Objective with its weight - - - - - - - - - - - - - - -

 std::vector< double > cost( cols.size() , 0 );
 double c0 = 0;
 int sense = 0;

 for( auto b : tree ) {
  auto obj = b->get_objective();
  if( ! obj )
   continue;
  auto fobj = memo_cast< FRealObjective * >( obj );
  if( ! fobj )
   throw( std::logic_error( _prfx + "the Objective of " + b->name() +
			    " is not a FRealObjective" ) );
  if( ! sense )
   sense = fobj->get_sense();
  else
   if( fobj->get_sense() != sense )
    throw( std::logic_error( _prfx + "the Objective of " + b->name() +
			     " has the opposite sense" ) );
  auto f = fobj->get_function();
  if( ! f )
   continue;
  auto lf = memo_cast< const LinearFunction * >( f );
  if( ! lf )
   throw( std::logic_error( _prfx + "the Objective of " + b->name() +
			    " is not written on a LinearFunction" ) );
  const double w = b->get_objective_weight( this );
  for( const auto & [ var , coeff ] : lf->get_v_var() ) {
   const Index j = column( var );
   if( j < Inf< Index >() )
    cost[ j ] += w * coeff;
   else
    c0 += w * coeff * var->get_value();
   }
  c0 += w * lf->get_constant_term();
  }

 const bool is_min = ( sense != Objective::eMax );

 // the dual Variable, one or two per row - - - - - - - - - - - - - - - - -
 /* A row l <= a x <= u has w >= 0 for l and z <= 0 for u when (P) is a
  * minimization, the opposite signs when it is a maximization, and a single
  * free one when l == u; a row with no finite side has none. The sides are
  * those out of which the constant of the row is moved. */

 std::vector< dual_row > drows;
 std::vector< std::pair< ColVariable::col_var_type , double > > dvars;
 drows.reserve( rows.size() );
 for( const auto & r : rows ) {
  drows.push_back( { r.cns , Index( dvars.size() ) ,
		     r.cns ? Inf< Index >() : r.terms.front().first ,
		     r.shift } );
  const RHSValue l = moved( r.lhs , r.shift );
  const RHSValue u = moved( r.rhs , r.shift );
  if( ( l == u ) && ( l > - INF ) && ( l < INF ) ) {
   dvars.emplace_back( ColVariable::kContinuous , l );
   continue;
   }
  if( l > - INF )
   dvars.emplace_back( is_min ? ColVariable::kNonNegative
			      : ColVariable::kNonPositive , l );
  if( u < INF )
   dvars.emplace_back( is_min ? ColVariable::kNonPositive
			      : ColVariable::kNonNegative , u );
  }

 // all is known: now the dual is made - - - - - - - - - - - - - - - - - - -

 if( ! dual )
  dual = new AbstractBlock( father );

 auto y = new std::vector< ColVariable >( dvars.size() );
 LinearFunction::v_coeff_pair dobj;
 for( Index k = 0 ; k < dvars.size() ; ++k ) {
  ( *y )[ k ].set_Block( dual );
  ( *y )[ k ].set_type( dvars[ k ].first , eNoMod );
  // every dual Variable is in the Objective, so that a side of (P) that
  // changes from 0 has its coefficient there [see dual_sides()]
  dobj.emplace_back( & ( *y )[ k ] , dvars[ k ].second );
  }

 // the row of (D) of each column: sum_i a_ij ( w_i + z_i ) = c_j
 std::vector< LinearFunction::v_coeff_pair > dcols( cols.size() );
 for( Index i = 0 ; i < rows.size() ; ++i ) {
  const Index last = ( i + 1 < rows.size() ) ? drows[ i + 1 ].f_first
                                              : Index( dvars.size() );
  // the terms on the same column are summed, a LinearFunction having a
  // Variable once
  std::map< Index , double > a;
  for( const auto & [ j , coeff ] : rows[ i ].terms )
   a[ j ] += coeff;
  for( const auto & [ j , coeff ] : a )
   if( coeff != 0 )
    for( Index k = drows[ i ].f_first ; k < last ; ++k )
     dcols[ j ].emplace_back( & ( *y )[ k ] , coeff );
  }

 auto c = new std::vector< FRowConstraint >( cols.size() );
 for( Index j = 0 ; j < cols.size() ; ++j ) {
  ( *c )[ j ].set_Block( dual );
  ( *c )[ j ].set_function( new LinearFunction( std::move( dcols[ j ] ) ) ,
			    eNoMod );
  ( *c )[ j ].set_both( cost[ j ] , eNoMod );
  }

 auto dfo = new FRealObjective( dual ,
				new LinearFunction( std::move( dobj ) , c0 ) );
 dfo->set_sense( is_min ? Objective::eMax : Objective::eMin , eNoMod );

 dual->add_static_variable( *y , "y" );
 own_storage( dual->get_static_variable_groups().back() , y );
 dual->add_static_constraint( *c , "x" );
 own_storage( dual->get_static_constraint_groups().back() , c );
 dual->set_objective( dfo , eNoMod );
 dual->f_own_obj = dfo;

 dual->f_dualized = this;
 for( Index i = 0 ; i < drows.size() ; ++i )
  if( drows[ i ].f_cns )
   dual->f_dual_row_of[ drows[ i ].f_cns ] = i;
 dual->f_dual_rows = std::move( drows );
 dual->f_dual_cols = std::move( cols );
 dual->f_dual_col_of = std::move( col_of );
 dual->f_dual_y = y;
 dual->f_dual_c = c;

 return( dual );

 }  // end( AbstractBlock::get_R3_Block )

/*--------------------------------------------------------------------------*/

void AbstractBlock::map_back_solution( Block * R3B , Configuration * r3bc ,
				       Configuration * solc )
{
 auto dual = dynamic_cast< AbstractBlock * >( R3B );
 if( dual && ( dual->f_dualized == this ) )
  dual->dual_write();
 else
  Block::map_back_solution( R3B , r3bc , solc );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::map_forward_solution( Block * R3B , Configuration * r3bc ,
					  Configuration * solc )
{
 auto dual = dynamic_cast< AbstractBlock * >( R3B );
 if( dual && ( dual->f_dualized == this ) )
  dual->dual_read();
 else
  Block::map_forward_solution( R3B , r3bc , solc );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::dual_write( void )
{
 auto & y = *f_dual_y;
 for( Index i = 0 ; i < f_dual_rows.size() ; ++i ) {
  if( ! f_dual_rows[ i ].f_cns )
   continue;
  double v = 0;
  for( Index k = f_dual_rows[ i ].f_first ; k < dual_last( i ) ; ++k )
   v += y[ k ].get_value();
  f_dual_rows[ i ].f_cns->set_dual( - v );
  }

 for( Index j = 0 ; j < f_dual_cols.size() ; ++j )
  if( ! f_dual_cols[ j ]->is_fixed() )
   f_dual_cols[ j ]->set_value( - ( *f_dual_c )[ j ].get_dual() );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::dual_read( void )
{
 auto & y = *f_dual_y;

 // v goes to the first dual Variable of [ first , last ) whose sign admits
 // it, the others being 0
 auto put = [ & y ]( Index first , Index last , double v ) {
  bool done = false;
  for( Index k = first ; k < last ; ++k ) {
   const bool fits = ( ! done ) &&
                     ( ( v >= 0 ) || ( ! y[ k ].is_positive() ) ) &&
                     ( ( v <= 0 ) || ( ! y[ k ].is_negative() ) );
   y[ k ].set_value( fits ? v : 0 );
   done = done || fits;
   }
  };

 // the rows of the Constraint first, those of the columns at 0
 for( Index i = 0 ; i < f_dual_rows.size() ; ++i ) {
  const auto & r = f_dual_rows[ i ];
  put( r.f_first , dual_last( i ) , r.f_cns ? - r.f_cns->get_dual() : 0 );
  }

 // then the row of each column takes what the equality of (D) leaves
 for( Index i = 0 ; i < f_dual_rows.size() ; ++i ) {
  const auto & r = f_dual_rows[ i ];
  if( r.f_cns )
   continue;
  const auto & row = ( *f_dual_c )[ r.f_col ];
  auto lf = static_cast< const LinearFunction * >( row.get_function() );
  double v = row.get_rhs();
  for( const auto & [ var , coeff ] : lf->get_v_var() )
   v -= coeff * var->get_value();
  put( r.f_first , dual_last( i ) , v );
  }

 for( Index j = 0 ; j < f_dual_cols.size() ; ++j )
  ( *f_dual_c )[ j ].set_dual( - f_dual_cols[ j ]->get_value() );
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::map_forward_Modification( Block * R3B , c_p_Mod mod ,
					      Configuration * r3bc ,
					      ModParam issuePMod ,
					      ModParam issueAMod )
{
 auto dual = dynamic_cast< AbstractBlock * >( R3B );
 if( dual && ( dual->f_dualized == this ) )
  return( dual->dual_forward_Modification( mod , issueAMod ) );

 return( Block::map_forward_Modification( R3B , mod , r3bc , issuePMod ,
					  issueAMod ) );
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::dual_forward_Modification( c_p_Mod mod ,
					       ModParam issueMod )
{
 if( ! mod )
  return( false );

 if( auto gm = memo_cast< const GroupModification * >( mod ) ) {
  bool all = true;
  for( auto & sm : gm->sub_Modifications() )
   all = dual_forward_Modification( sm.get() , issueMod ) && all;
  return( all );
  }

 // everything changed, which only get_R3_Block() can follow
 if( memo_cast< const NBModification * >( mod ) )
  return( false );

 // a physical Modification says nothing about the abstract representation
 if( ! memo_cast< const AModification * >( mod ) )
  return( true );

 // the weight of the Objective of the Block of an Objective
 auto weight = [ & ]( const FRealObjective * obj ) {
  return( obj->get_Block()->get_objective_weight( f_dualized ) );
  };

 // the costs: the sides of the rows of (D), or the constant for a Variable
 // outside of the subtree; a coefficient of a row is not mapped
 if( auto lm = memo_cast< const C05FunctionModLin * >( mod ) ) {
  auto obj = memo_cast< const FRealObjective * >(
					   lm->function()->get_Observer() );
  if( ! obj )
   return( false );
  const double w = weight( obj );
  double shift = 0;
  for( Index k = 0 ; k < lm->vars().size() ; ++k ) {
   const auto var = lm->vars()[ k ];
   const double d = w * lm->delta()[ k ];
   auto it = f_dual_col_of.find( var );
   if( it == f_dual_col_of.end() )
    shift += d * static_cast< const ColVariable * >( var )->get_value();
   else {
    auto & row = ( *f_dual_c )[ it->second ];
    row.set_both( row.get_rhs() + d , issueMod );
    }
   }
  dual_shift( shift , issueMod );
  return( true );
  }

 // the constant term of a LinearFunction: that of the Objective of (D),
 // or the sides of a row
 if( auto cm = memo_cast< const C05FunctionMod * >( mod ) ) {
  auto lf = memo_cast< const LinearFunction * >( cm->function() );
  if( ( ! lf ) || ( cm->type() != C05FunctionMod::NothingChanged ) )
   return( false );
  auto obs = lf->get_Observer();
  if( auto obj = memo_cast< const FRealObjective * >( obs ) ) {
   dual_shift( weight( obj ) * cm->shift() , issueMod );
   return( true );
   }
  auto cns = memo_cast< const RowConstraint * >( obs );
  if( ! cns )
   return( false );
  auto it = f_dual_row_of.find( cns );
  if( it == f_dual_row_of.end() )
   return( cns->is_relaxed() );
  f_dual_rows[ it->second ].f_shift += cm->shift();
  return( dual_sides( it->second , issueMod ) );
  }

 // the sides of a RowConstraint: the costs of (D)
 if( auto rm = memo_cast< const RowConstraintMod * >( mod ) ) {
  const int t = rm->type();
  if( ( t != RowConstraintMod::eChgLHS ) &&
      ( t != RowConstraintMod::eChgRHS ) &&
      ( t != RowConstraintMod::eChgBTS ) )
   return( false );
  auto cns = static_cast< const RowConstraint * >( rm->constraint() );
  auto it = f_dual_row_of.find( cns );
  if( it == f_dual_row_of.end() )
   return( cns->is_relaxed() );
  return( dual_sides( it->second , issueMod ) );
  }

 return( false );   // one this does not map
 }

/*--------------------------------------------------------------------------*/

bool AbstractBlock::dual_sides( Index i , ModParam issueMod )
{
 using RHSValue = RowConstraint::RHSValue;
 const RHSValue INF = Inf< RHSValue >();
 auto & y = *f_dual_y;
 const auto & r = f_dual_rows[ i ];
 const RHSValue l = moved( r.f_cns->get_lhs() , r.f_shift );
 const RHSValue u = moved( r.f_cns->get_rhs() , r.f_shift );

 // the side that each dual Variable of the row has as its cost, which of
 // l and u being told by its sign [see get_R3_Block()]
 const bool is_min = ( get_objective()->get_sense() == Objective::eMax );
 std::vector< std::pair< Index , RHSValue > > costs;
 bool has_l = false;
 bool has_u = false;
 for( Index k = r.f_first ; k < dual_last( i ) ; ++k ) {
  if( ( ! y[ k ].is_positive() ) && ( ! y[ k ].is_negative() ) ) {
   // the free one of an equality, which stays one
   if( ( l != u ) || ( l == - INF ) || ( l == INF ) )
    return( false );
   has_l = has_u = true;
   costs.emplace_back( k , l );
   continue;
   }
  const bool of_l = ( y[ k ].is_positive() == is_min );
  ( of_l ? has_l : has_u ) = true;
  costs.emplace_back( k , of_l ? l : u );
  }

 // a side that becomes finite, or infinite, has no dual Variable, or one
 // too many
 if( ( has_l != ( l > - INF ) ) || ( has_u != ( u < INF ) ) )
  return( false );

 auto lf = static_cast< LinearFunction * >(
	     static_cast< FRealObjective * >( get_objective() )->get_function()
	     );
 const auto & vv = lf->get_v_var();
 for( const auto & [ k , c ] : costs ) {
  // the k-th dual Variable is the k-th of the Objective, unless something
  // else has changed the Objective
  Index p = k;
  if( ( p >= vv.size() ) || ( vv[ p ].first != & y[ k ] ) )
   p = lf->is_active( & y[ k ] );
  if( p >= vv.size() )
   return( false );
  lf->modify_coefficient( p , c , issueMod );
  }

 return( true );
 }

/*--------------------------------------------------------------------------*/

void AbstractBlock::dual_shift( double delta , ModParam issueMod )
{
 if( delta == 0 )
  return;

 auto lf = static_cast< LinearFunction * >(
	     static_cast< FRealObjective * >( get_objective() )->get_function()
	     );
 lf->set_constant_term( lf->get_constant_term() + delta , issueMod );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File AbstractBlock.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
