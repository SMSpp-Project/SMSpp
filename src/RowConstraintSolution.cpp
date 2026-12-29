/*--------------------------------------------------------------------------*/
/*-------------------- File RowConstraintSolution.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the RowConstraintSolution class.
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

#include "BlockInspection.h"
#include "FRowConstraint.h"
#include "OneVarConstraint.h"
#include "RowConstraintSolution.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*-------------------------------- FUNCTIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// calls f() on each element of a group of RowConstraint, typed on its class
/** The elements of the group are all of one of the concrete :RowConstraint
 * of the core, which on_group() has checked: the type is matched exactly,
 * and the loop runs on it. */

template< class F >
void for_each_row( const BaseGroup & group , F f )
{
 auto type = group.get_element_type();
 if( type == typeid( FRowConstraint ) )
  group.for_each_as< FRowConstraint >( f );
 else if( type == typeid( BoxConstraint ) )
  group.for_each_as< BoxConstraint >( f );
 else if( type == typeid( LB0Constraint ) )
  group.for_each_as< LB0Constraint >( f );
 else if( type == typeid( UB0Constraint ) )
  group.for_each_as< UB0Constraint >( f );
 else if( type == typeid( LBConstraint ) )
  group.for_each_as< LBConstraint >( f );
 else if( type == typeid( UBConstraint ) )
  group.for_each_as< UBConstraint >( f );
 else if( type == typeid( NNConstraint ) )
  group.for_each_as< NNConstraint >( f );
 else if( type == typeid( NPConstraint ) )
  group.for_each_as< NPConstraint >( f );
 else if( type == typeid( ZOConstraint ) )
  group.for_each_as< ZOConstraint >( f );
 }

/*--------------------------------------------------------------------------*/
/// calls f( c , cell ) on each cell of a group of RowConstraint
/** The counterpart of for_each_row() for the groups whose cells are
 * collections. */

template< class F >
void for_each_row_cell( const BaseGroup & group , F f )
{
 auto type = group.get_element_type();
 if( type == typeid( FRowConstraint ) )
  group.for_each_cell_as< FRowConstraint >( f );
 else if( type == typeid( BoxConstraint ) )
  group.for_each_cell_as< BoxConstraint >( f );
 else if( type == typeid( LB0Constraint ) )
  group.for_each_cell_as< LB0Constraint >( f );
 else if( type == typeid( UB0Constraint ) )
  group.for_each_cell_as< UB0Constraint >( f );
 else if( type == typeid( LBConstraint ) )
  group.for_each_cell_as< LBConstraint >( f );
 else if( type == typeid( UBConstraint ) )
  group.for_each_cell_as< UBConstraint >( f );
 else if( type == typeid( NNConstraint ) )
  group.for_each_cell_as< NNConstraint >( f );
 else if( type == typeid( NPConstraint ) )
  group.for_each_cell_as< NPConstraint >( f );
 else if( type == typeid( ZOConstraint ) )
  group.for_each_cell_as< ZOConstraint >( f );
 }

/*--------------------------------------------------------------------------*/
/// calls f() on a group, returning false if it is not one for_each_row() reads

template< class F >
bool on_group( const std::unique_ptr< BaseGroup > & group , F f )
{
 if( ! group )
  return( false );
 auto type = group->get_element_type();
 if( ( type != typeid( FRowConstraint ) ) &&
     ( type != typeid( BoxConstraint ) ) &&
     ( type != typeid( LB0Constraint ) ) &&
     ( type != typeid( UB0Constraint ) ) &&
     ( type != typeid( LBConstraint ) ) &&
     ( type != typeid( UBConstraint ) ) &&
     ( type != typeid( NNConstraint ) ) &&
     ( type != typeid( NPConstraint ) ) &&
     ( type != typeid( ZOConstraint ) ) )
  return( false );
 f( std::as_const( *group ) );
 return( true );
 }

/*--------------------------------------------------------------------------*/
/// calls f() on each cone of a group whose cone_kind_of() is >= 0
/** Typed on the cone of the core that the elements are, or derive from [see
 * inspection::for_each_cone()], and otherwise on VectorConeConstraint, which
 * keeps the dual values; throws std::logic_error, naming \p where (the
 * "RowConstraintSolution::<method>" calling it), if the elements are
 * neither. */

template< class F >
void for_each_cone_in( const std::string & where , const BaseGroup & group ,
		       F f )
{
 if( ! ( inspection::for_each_cone( group , f ) ||
	 group.for_each_as< VectorConeConstraint >( f ) ) )
  throw( std::logic_error( where + ": the cones of a group of type " +
			   std::string(
			    group.get_element_type().name() ) +
			   " are no VectorConeConstraint" ) );
 }

/*--------------------------------------------------------------------------*/
/// calls f( c , cell ) on each cell of a group whose cone_kind_of() is >= 0
/** The cells are walked with their own type, which must be exactly one of
 * the cones of the core: the cells of a class derived from one cannot be
 * reached through BaseGroup, and std::logic_error is thrown for them,
 * naming \p where as above. */

template< class F >
void for_each_cone_cell( const std::string & where ,
			 const BaseGroup & group , F f )
{
 if( ! ( group.for_each_cell_as< SOConeConstraint >( f ) ||
	 group.for_each_cell_as< RotatedSOConeConstraint >( f ) ||
	 group.for_each_cell_as< ExponentialConeConstraint >( f ) ||
	 group.for_each_cell_as< PowerConeConstraint >( f ) ) )
  throw( std::logic_error( where + ": the cells of a dynamic group of "
			   "type " + std::string(
			    group.get_element_type().name() ) +
			   " are not of a cone of the core" ) );
 }

/*--------------------------------------------------------------------------*/
/// the kind of group i in kinds, -1 (rows) if kinds does not say

int kind_of( const std::vector< int > & kinds , std::size_t i )
{
 return( i < kinds.size() ? kinds[ i ] : -1 );
 }

/*--------------------------------------------------------------------------*/
/// the number of cones that the offsets off say, empty meaning none

std::size_t cones_in( const std::vector< int > & off )
{
 return( off.empty() ? 0 : off.size() - 1 );
 }

/*--------------------------------------------------------------------------*/
/// true if the offsets a and b agree on the cones held by both

bool agree( const std::vector< int > & a , const std::vector< int > & b )
{
 const auto n = std::min( cones_in( a ) , cones_in( b ) );
 for( std::size_t i = 1 ; i <= n ; ++i )
  if( a[ i ] != b[ i ] )
   return( false );
 return( true );
 }

/*--------------------------------------------------------------------------*/
/// true if the offsets a and b say the same cones

bool same( const std::vector< int > & a , const std::vector< int > & b )
{
 return( ( cones_in( a ) == cones_in( b ) ) && agree( a , b ) );
 }

/*--------------------------------------------------------------------------*/
/// appends to off the offsets of the cones of a range of items

template< class R >
void offsets_of( const R & cell , std::vector< int > & off )
{
 off.assign( 1 , 0 );
 for( auto & item : cell )
  off.push_back( off.back() + int( group_element( item ).get_dimension() ) );
 }

/*--------------------------------------------------------------------------*/
/// writes in v the k duals of a cone, zeros if it has none

void read_cone( const VectorConeConstraint & c , double * v )
{
 const auto & d = c.get_dual();
 if( d.empty() )
  std::fill( v , v + c.get_dimension() , 0 );
 else
  std::copy( d.begin() , d.end() , v );
 }

/*--------------------------------------------------------------------------*/
/// sets the k duals of a cone from v, with set_dual( nullptr ) if all zero
/** set_dual( nullptr ) sets the k values to zero if the cone has them and
 * allocates nothing if it has none [see VectorConeConstraint::set_dual()]. */

void write_cone( VectorConeConstraint & c , const double * v )
{
 const auto k = c.get_dimension();
 if( std::all_of( v , v + k , []( double x ) { return( x == 0 ); } ) )
  c.set_dual( static_cast< const double * >( nullptr ) );
 else
  c.set_dual( v );
 }

/*--------------------------------------------------------------------------*/
/// the message of a group whose kind differs in the Block and the Solution

std::string kind_message( const std::string & where , const char * what ,
			  std::size_t i , int bk , int sk )
{
 std::string m = where + ": " + what + " Constraint group " +
                 std::to_string( i );
 if( ( bk >= 0 ) && ( sk < 0 ) )
  return( m + " is a group of ConeConstraint in the Block and not in the "
	  "Solution" );
 if( ( bk < 0 ) && ( sk >= 0 ) )
  return( m + " is a group of ConeConstraint in the Solution and not in "
	  "the Block" );
 return( m + " holds cones of kind " + std::to_string( bk ) + " in the "
	 "Block and of kind " + std::to_string( sk ) + " in the Solution" );
 }

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register RowConstraintSolution to the Solution factory

SMSpp_insert_in_factory_cpp_0( RowConstraintSolution );

/*--------------------------------------------------------------------------*/
/*--------------------------------- METHODS --------------------------------*/
/*--------------------------------------------------------------------------*/

void RowConstraintSolution::deserialize( const netCDF::NcGroup & group ) {
 // the inverse of serialize(): what is not there is read as nothing, so a
 // Solution that holds no Constraint of one kind deserializes into an empty
 // one rather than into an error
 static_constraint_dual_values.clear();
 dynamic_constraint_dual_values.clear();
 nested_solutions.clear();

 static_cone_kinds.clear();
 dynamic_cone_kinds.clear();
 static_cone_offsets.clear();
 dynamic_cone_offsets.clear();

 ::deserialize< double >( group , "StaticDuals" , "StaticDualsStart" ,
			  static_constraint_dual_values );

 // the kinds and offsets of the cones are there only if a group is of
 // cones: a file without them has none, every group being of rows
 auto read_kinds = [ & group ]( const std::string & name ,
				std::vector< int > & kinds ) {
  auto var = group.getVar( name );
  if( var.isNull() )
   return;
  kinds.resize( var.getDim( 0 ).getSize() );
  var.getVar( kinds.data() );
  };
 read_kinds( "StaticConeKinds" , static_cone_kinds );
 read_kinds( "DynamicConeKinds" , dynamic_cone_kinds );
 ::deserialize< int >( group , "StaticConeOffsets" , "StaticConeOffsetsStart" ,
		       static_cone_offsets );
 std::vector< std::vector< int > > cell_offsets;
 ::deserialize< int >( group , "DynamicConeOffsets" ,
		       "DynamicConeOffsetsStart" , cell_offsets );

 // the groups are said by DynamicCellsStart, which is there as soon as
 // there is a group: DynamicDuals is not there when no group has a cell
 std::vector< std::vector< double > > cells;
 const bool any = ::deserialize< double >( group , "DynamicDuals" ,
					   "DynamicDualsStart" , cells );
 auto ncVar = group.getVar( "DynamicCellsStart" );
 if( ncVar.isNull() ) {
  if( any )
   throw( std::invalid_argument( "RowConstraintSolution::deserialize: "
				 "DynamicDuals without DynamicCellsStart" ) );
  }
 else {

  std::vector< int > group_start( ncVar.getDim( 0 ).getSize() );
  ncVar.getVar( group_start.data() );

  dynamic_constraint_dual_values.resize( group_start.size() );
  for( std::size_t g = 0 ; g < group_start.size() ; ++g ) {
   const auto begin = std::size_t( group_start[ g ] );
   const auto end = ( g + 1 < group_start.size() )
                    ? std::size_t( group_start[ g + 1 ] ) : cells.size();
   if( ( begin > end ) || ( end > cells.size() ) )
    throw( std::invalid_argument( "RowConstraintSolution::deserialize: "
				  "wrong indices in DynamicCellsStart" ) );
   dynamic_constraint_dual_values[ g ].assign( cells.begin() + begin ,
					       cells.begin() + end );
   }

  // the offsets of the cells, when there are, are split as the values
  if( ! cell_offsets.empty() ) {
   if( cell_offsets.size() != cells.size() )
    throw( std::invalid_argument( "RowConstraintSolution::deserialize: "
				  "DynamicConeOffsets and DynamicDuals have "
				  "a different number of cells" ) );
   dynamic_cone_offsets.resize( group_start.size() );
   for( std::size_t g = 0 ; g < group_start.size() ; ++g ) {
    const auto begin = std::size_t( group_start[ g ] );
    const auto end = ( g + 1 < group_start.size() )
                     ? std::size_t( group_start[ g + 1 ] ) : cells.size();
    dynamic_cone_offsets[ g ].assign( cell_offsets.begin() + begin ,
				      cell_offsets.begin() + end );
    }
   }
  }

 std::size_t n = 0;
 while( ! group.getGroup( "NestedSolution_" + std::to_string( n ) ).isNull() )
  ++n;

 nested_solutions.resize( n );
 for( std::size_t i = 0 ; i < n ; ++i )
  nested_solutions[ i ].deserialize(
		   group.getGroup( "NestedSolution_" + std::to_string( i ) ) );
}

/*--------------------------------------------------------------------------*/

RowConstraintSolution::~RowConstraintSolution() {
 delete_vectors();
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::delete_vectors() {
 static_constraint_dual_values.resize( 0 );
 dynamic_constraint_dual_values.resize( 0 );
 static_cone_kinds.resize( 0 );
 dynamic_cone_kinds.resize( 0 );
 static_cone_offsets.resize( 0 );
 dynamic_cone_offsets.resize( 0 );
 nested_solutions.resize( 0 );
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::initialize( const Block * const block ,
					bool read ) {
 this->delete_vectors();
 this->initialize_static_constraint_dual_values( block , read );
 this->initialize_dynamic_constraint_dual_values( block , read );

 // Initialize the Solutions of the nested Blocks

 auto & nested_blocks = block->get_nested_Blocks();
 this->nested_solutions.resize( nested_blocks.size() );
 auto nested_solution_it = this->nested_solutions.begin();
 auto nested_block_it = nested_blocks.begin();
 for( ; nested_solution_it != this->nested_solutions.end() ;
      ++nested_solution_it , ++nested_block_it )
  ( * nested_solution_it ).initialize( *nested_block_it , read );
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::initialize_static_constraint_dual_values
( const Block * const block , bool read ) {

 static const std::string where =
  "RowConstraintSolution::initialize_static_constraint_dual_values";

 const auto & groups = block->get_static_constraint_groups();
 static_constraint_dual_values.resize( groups.size() );
 static_cone_kinds.assign( groups.size() , -1 );
 static_cone_offsets.assign( groups.size() , {} );

 for( Vec_Group::size_type i = 0 ; i < static_constraint_dual_values.size() ;
      ++i ) {
  auto & values = static_constraint_dual_values[ i ];

  // a group of cones: k values per cone, where the offsets say
  if( groups[ i ] && ( inspection::cone_kind_of( *groups[ i ] ) >= 0 ) ) {
   static_cone_kinds[ i ] = inspection::cone_kind_of( *groups[ i ] );
   auto & off = static_cone_offsets[ i ];
   off.assign( 1 , 0 );
   for_each_cone_in( where , *groups[ i ] , [ & off ]( auto & c ) {
     off.push_back( off.back() + int( c.get_dimension() ) ); } );
   values.assign( off.back() , 0 );
   if( read ) {
    auto value = values.data();
    for_each_cone_in( where , *groups[ i ] , [ & value ]( auto & c ) {
      read_cone( c , value );
      value += c.get_dimension(); } );
    }
   continue;
   }

  if( ! on_group( groups[ i ] ,
                 [ & values , read ]( const BaseGroup & group ) {
       values.assign( group.get_num_elements() , 0 );
       if( read ) {
	auto value = values.data();
	for_each_row( group , [ & value ]( auto & con ) {
	  *(value++) = con.get_dual(); } );
	}
       } ) )
   throw( std::logic_error
    ( "RowConstraintSolution::initialize_static_constraint_dual_values: "
      "invalid constraint group: " +
      std::string( ( groups[ i ] ? groups[ i ]->get_element_type().name()
                           : "an empty group" ) ) ) );
  }
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::initialize_dynamic_constraint_dual_values
( const Block * const block , bool read ) {

 static const std::string where =
  "RowConstraintSolution::initialize_dynamic_constraint_dual_values";

 const auto & groups = block->get_dynamic_constraint_groups();
 dynamic_constraint_dual_values.resize( groups.size() );
 dynamic_cone_kinds.assign( groups.size() , -1 );
 dynamic_cone_offsets.assign( groups.size() , {} );

 for( Vec_Group::size_type i = 0 ; i < dynamic_constraint_dual_values.size() ;
      ++i ) {
  auto & values = dynamic_constraint_dual_values[ i ];

  // a group of cones: values and offsets per cell
  if( groups[ i ] && ( inspection::cone_kind_of( *groups[ i ] ) >= 0 ) ) {
   const auto & group = *groups[ i ];
   dynamic_cone_kinds[ i ] = inspection::cone_kind_of( group );
   auto & offsets = dynamic_cone_offsets[ i ];
   values.assign( group.get_num_cells() , {} );
   offsets.assign( group.get_num_cells() , {} );
   if( read )
    for_each_cone_cell( where , group ,
			[ & ]( BaseGroup::Index c , auto & cell ) {
      offsets_of( cell , offsets[ c ] );
      values[ c ].assign( offsets[ c ].back() , 0 );
      auto value = values[ c ].data();
      for( auto & item : cell ) {
       read_cone( group_element( item ) , value );
       value += group_element( item ).get_dimension();
       }
      } );
   continue;
   }

  if( ! on_group( groups[ i ] ,
                 [ & values , read ]( const BaseGroup & group ) {
       values.assign( group.get_num_cells() , {} );
       if( read )
	for_each_row_cell( group ,
			   [ & values ]( BaseGroup::Index c , auto & cell ) {
	  values[ c ].resize( cell.size() );
	  auto value = values[ c ].data();
	  for( auto & item : cell )
	   *(value++) = group_element( item ).get_dual();
	  } );
       } ) )
   throw( std::logic_error(
    "RowConstraintSolution::initialize_dynamic_constraint_dual_values: "
    "invalid constraint group: " +
    std::string( ( groups[ i ] ? groups[ i ]->get_element_type().name()
                           : "an empty group" ) ) ) );
  }
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::apply_static( const Block * const block ,
                                          const bool read ) {

 const auto & groups = block->get_static_constraint_groups();

 if( groups.size() != static_constraint_dual_values.size() )
  throw( std::logic_error
   ( "RowConstraintSolution::apply_static: number of static "
     "Constraint groups of this RowConstraintSolution ("
     + std::to_string( static_constraint_dual_values.size() )
     + ") is different from that of the Block ("
     + std::to_string( groups.size() ) + ")" ) );

 for( Vec_Group::size_type i = 0 ; i < static_constraint_dual_values.size() ;
      ++i ) {
  auto & values = static_constraint_dual_values[ i ];
  const int bk = groups[ i ] ? inspection::cone_kind_of( *groups[ i ] ) : -1;
  const int sk = kind_of( static_cone_kinds , i );
  if( bk != sk )
   throw( std::logic_error( kind_message(
		     "RowConstraintSolution::apply_static" , "static" , i ,
		     bk , sk ) ) );

  if( bk >= 0 ) {  // a group of cones
   std::vector< int > off;
   off.assign( 1 , 0 );
   for_each_cone_in( "RowConstraintSolution::apply_static" ,
			*groups[ i ] , [ & off ]( auto & c ) {
     off.push_back( off.back() + int( c.get_dimension() ) ); } );
   if( ( ! same( off , i < static_cone_offsets.size() ?
		 static_cone_offsets[ i ] : std::vector< int >() ) ) ||
       ( values.size() != std::size_t( off.back() ) ) )
    throw( std::logic_error( "RowConstraintSolution::apply_static: the "
			     "offsets of static Constraint group " +
			     std::to_string( i ) + " differ from those of "
			     "the Block" ) );
   auto value = values.data();
   if( read )
    for_each_cone_in( "RowConstraintSolution::apply_static" ,
			*groups[ i ] , [ & value ]( auto & c ) {
      read_cone( c , value );
      value += c.get_dimension(); } );
   else
    for_each_cone_in( "RowConstraintSolution::apply_static" ,
			*groups[ i ] , [ & value ]( auto & c ) {
      write_cone( c , value );
      value += c.get_dimension(); } );
   continue;
   }

  bool conforming = true;
  if( ! on_group( groups[ i ] ,
                 [ & ]( const BaseGroup & group ) {
       if( group.get_num_elements() != values.size() ) {
	conforming = false;
	return;
	}
       auto value = values.data();
       if( read )
	for_each_row( group , [ & value ]( auto & con ) {
	  *(value++) = con.get_dual(); } );
       else
	for_each_row( group , [ & value ]( auto & con ) {
	  con.set_dual( *(value++) ); } );
       } ) )
   throw( std::logic_error( "RowConstraintSolution::apply_static: "
                            "invalid types" ) );
  if( ! conforming )
   throw( std::logic_error( "RowConstraintSolution::apply_static: the size "
			    "of static Constraint group " +
			    std::to_string( i ) +
			    " is different from that of the Block" ) );
  }
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::apply_dynamic
( const Block * const block , const bool read ,
  const RowConstraint::RHSValue default_dual_value ) {

 const auto & groups = block->get_dynamic_constraint_groups();

 if( groups.size() != dynamic_constraint_dual_values.size() )
  throw( std::logic_error
   ( "RowConstraintSolution::apply_dynamic(): number of dynamic Constraint "
     "groups of this RowConstraintSolution (" +
     std::to_string( dynamic_constraint_dual_values.size() ) +
     ") is different from that of the Block (" +
     std::to_string( groups.size() ) + ")" ) );

 for( Vec_Group::size_type i = 0 ; i < dynamic_constraint_dual_values.size() ;
      ++i ) {
  auto & values = dynamic_constraint_dual_values[ i ];
  const int bk = groups[ i ] ? inspection::cone_kind_of( *groups[ i ] ) : -1;
  const int sk = kind_of( dynamic_cone_kinds , i );
  if( bk != sk )
   throw( std::logic_error( kind_message(
		     "RowConstraintSolution::apply_dynamic" , "dynamic" , i ,
		     bk , sk ) ) );

  if( bk >= 0 ) {  // a group of cones, cell by cell
   const auto & group = *groups[ i ];
   if( group.get_num_cells() != values.size() )
    throw( std::logic_error( "RowConstraintSolution::apply_dynamic: the "
			     "number of cells of dynamic Constraint group " +
			     std::to_string( i ) +
			     " is different from that of the Block" ) );
   if( dynamic_cone_offsets.size() < dynamic_constraint_dual_values.size() )
    dynamic_cone_offsets.resize( dynamic_constraint_dual_values.size() );
   auto & offsets = dynamic_cone_offsets[ i ];
   offsets.resize( values.size() );
   for_each_cone_cell( "RowConstraintSolution::apply_dynamic" ,
			group , [ & ]( BaseGroup::Index c , auto & cell ) {
     auto & cell_values = values[ c ];
     auto & cell_off = offsets[ c ];
     std::vector< int > off;
     offsets_of( cell , off );
     if( ! agree( off , cell_off ) )
      throw( std::logic_error( "RowConstraintSolution::apply_dynamic: the "
			       "offsets of dynamic Constraint group " +
			       std::to_string( i ) + " differ on the cones "
			       "held by both" ) );
     if( read ) {
      // the values and the offsets of a cell only grow, as for rows
      for( auto j = cones_in( off ) + 1 ; j < cell_off.size() ; ++j )
       off.push_back( cell_off[ j ] );
      cell_off = std::move( off );
      if( cell_values.size() < std::size_t( cell_off.back() ) )
       cell_values.resize( cell_off.back() , 0 );
      auto value = cell_values.data();
      for( auto & item : cell ) {
       read_cone( group_element( item ) , value );
       value += group_element( item ).get_dimension();
       }
      }
     else {
      // the cones beyond the stored ones get a zero dual
      const auto held = cones_in( cell_off );
      std::size_t j = 0;
      for( auto & item : cell ) {
       auto & cone = group_element( item );
       if( ( j < held ) &&
	   ( std::size_t( cell_off[ j + 1 ] ) <= cell_values.size() ) )
	write_cone( cone , cell_values.data() + cell_off[ j ] );
       else
	cone.set_dual( static_cast< const double * >( nullptr ) );
       ++j;
       }
      }
     } );
   continue;
   }

  bool conforming = true;
  if( ! on_group( groups[ i ] ,
                 [ & ]( const BaseGroup & group ) {
       if( group.get_num_cells() != values.size() ) {
	conforming = false;
	return;
	}
       for_each_row_cell( group ,
			  [ & values , read , default_dual_value ]
			  ( BaseGroup::Index c , auto & cell ) {
	auto & cell_values = values[ c ];
	if( read ) {
	 // the values of a cell may outlive the Constraint they were read
	 // from, hence the vector only grows
	 if( cell_values.size() < cell.size() )
	  cell_values.resize( cell.size() );
	 auto value = cell_values.data();
	 for( auto & item : cell )
	  *(value++) = group_element( item ).get_dual();
	 }
	else {
	 // Constraint beyond the stored values get the default dual value
	 auto value = cell_values.begin();
	 for( auto & item : cell )
	  group_element( item ).set_dual( value != cell_values.end() ?
					  *(value++) : default_dual_value );
	 }
	} );
       } ) )
   throw( std::logic_error(
    "RowConstraintSolution::apply_dynamic: invalid types" ) );
  if( ! conforming )
   throw( std::logic_error( "RowConstraintSolution::apply_dynamic: the "
			    "number of cells of dynamic Constraint group " +
			    std::to_string( i ) +
			    " is different from that of the Block" ) );
  }
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::read( const Block * const block ) {

 // what the Block holds, a solution or a direction, is what this Solution
 // holds from now on
 f_direction = block->is_direction();

 if( ( static_constraint_dual_values.size() !=
       block->get_static_constraint_groups().size() ) ||
     ( dynamic_constraint_dual_values.size() !=
       block->get_dynamic_constraint_groups().size() ) ||
     ( nested_solutions.size() != block->get_nested_Blocks().size() ) ) {
  // This RowConstraintSolution does not have the same structure as
  // that of the Constraints of the Block: initialize it and read the
  // solution from the Block.
  this->initialize( block , true );
  return;
 }

 try {
  apply_static( block , true );
  apply_dynamic( block , true );
 }
 catch( std::exception & e ) {
  // The given Block and this RowConstraintSolution do not have the
  // same structure. Initialize this RowConstraintSolution so that it
  // is compatible with the given Block and read it.
  this->initialize( block , true );
  return;
 }

 // Read the solutions of the nested Blocks

 auto & sub_blocks = block->get_nested_Blocks();

 if( sub_blocks.size() != nested_solutions.size() )
  throw( std::logic_error( "RowConstraintSolution::read(): "
                           "number of nested Blocks (" +
                           std::to_string( sub_blocks.size() ) +
                           ") is different from the "
                           "number of nested Solutions (" +
                           std::to_string( nested_solutions.size() ) + ")" ) );

 auto sub_solution_iterator = nested_solutions.begin();
 for( auto & sub_block : sub_blocks ) {
  ( *sub_solution_iterator++ ).read( sub_block );
 }
}

/*--------------------------------------------------------------------------*/

bool RowConstraintSolution::drop_dynamic_values
( const Block * const block , const void * cell ,
  const Block::Subset & positions , std::vector< double > & dropped )
{
 // look for the cell among the groups of dynamic Constraint of this Block

 const auto & groups = block->get_dynamic_constraint_groups();

 if( groups.size() == dynamic_constraint_dual_values.size() )
  for( Block::Index i = 0 ; i < groups.size() ; ++i ) {
   auto & values = dynamic_constraint_dual_values[ i ];
   bool found = false;

   // a group of cones: k values per removed position, by the offsets,
   // none for a position beyond what is held (the cones are gone, and their
   // k is not read)
   if( groups[ i ] && ( inspection::cone_kind_of( *groups[ i ] ) >= 0 ) ) {
    for_each_cone_cell( "RowConstraintSolution::drop_dynamic_values" ,
			*groups[ i ] ,
			[ & ]( BaseGroup::Index c , auto & cll ) {
      if( found || ( static_cast< const void * >( & cll ) != cell ) )
       return;
      found = true;
      dropped.clear();
      if( ( c >= values.size() ) || ( i >= dynamic_cone_offsets.size() ) ||
	  ( c >= dynamic_cone_offsets[ i ].size() ) )
       return;
      auto & cell_values = values[ c ];
      auto & off = dynamic_cone_offsets[ i ][ c ];

      if( positions.empty() ) {  // the whole cell is gone
       dropped.assign( cell_values.begin() , cell_values.end() );
       cell_values.clear();
       off.clear();
       return;
       }

      // the cones whose values are all held, as write() takes them: the
      // offsets may say more cones than the values have (e.g., read from a
      // file), and those beyond count as having a zero dual
      std::size_t held = 0;
      while( ( held < cones_in( off ) ) &&
	     ( std::size_t( off[ held + 1 ] ) <= cell_values.size() ) )
       ++held;
      dropped.clear();
      for( auto p : positions )
       if( p < held )
	dropped.insert( dropped.end() , cell_values.begin() + off[ p ] ,
			cell_values.begin() + off[ p + 1 ] );

      // the kept cones, in order, with their new offsets
      std::vector< bool > gone( held , false );
      for( auto p : positions )
       if( p < held )
	gone[ p ] = true;
      std::vector< double > kept_values;
      std::vector< int > kept_off( 1 , 0 );
      for( std::size_t j = 0 ; j < held ; ++j )
       if( ! gone[ j ] ) {
	kept_values.insert( kept_values.end() ,
			    cell_values.begin() + off[ j ] ,
			    cell_values.begin() + off[ j + 1 ] );
	kept_off.push_back( int( kept_values.size() ) );
	}
      cell_values = std::move( kept_values );
      off = std::move( kept_off );
      } );
    if( found )
     return( true );
    continue;
    }

   on_group( groups[ i ] , [ & ]( const BaseGroup & group ) {
     for_each_row_cell( group , [ & ]( BaseGroup::Index c , auto & cll ) {
       if( found || ( static_cast< const void * >( & cll ) != cell ) )
	return;
       found = true;
       if( c >= values.size() )  // nothing is held for this cell
	return;
       auto & cell_values = values[ c ];

       if( positions.empty() ) {  // the whole cell is gone
	dropped.assign( cell_values.begin() , cell_values.end() );
	cell_values.clear();
	return;
	}

       dropped.assign( positions.size() , 0 );
       for( Block::Index k = 0 ; k < positions.size() ; ++k )
	if( positions[ k ] < cell_values.size() )
	 dropped[ k ] = cell_values[ positions[ k ] ];

       // erase from the back, so that the positions keep their meaning
       auto sorted = positions;
       std::sort( sorted.begin() , sorted.end() , std::greater<>() );
       for( auto p : sorted )
	if( p < cell_values.size() )
	 cell_values.erase( cell_values.begin() + p );
       } );
     } );

   if( found )
    return( true );
   }

 // it is not in this Block: look in the nested ones

 const auto & sub_blocks = block->get_nested_Blocks();

 if( sub_blocks.size() != nested_solutions.size() )
  return( false );

 for( Block::Index i = 0 ; i < sub_blocks.size() ; ++i )
  if( nested_solutions[ i ].drop_dynamic_values( sub_blocks[ i ] , cell ,
						 positions , dropped ) )
   return( true );

 return( false );

 }  // end( RowConstraintSolution::drop_dynamic_values )

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::write( Block * const block ) {

 RowConstraint::RHSValue default_dual_value = 0;

 apply_static( block , false );
 apply_dynamic( block , false , default_dual_value );

 // Write the solutions of the nested Blocks

 auto & sub_blocks = block->get_nested_Blocks();

 if( sub_blocks.size() != nested_solutions.size() )
  throw( std::logic_error( "RowConstraintSolution::write(): "
                           "number of nested Blocks (" +
                           std::to_string( sub_blocks.size() ) +
                           ") is different from the "
                           "number of nested Solutions (" +
                           std::to_string( nested_solutions.size() ) +
                           ")" ) );

 auto sub_solution_iterator = nested_solutions.begin();
 for( auto & sub_block : sub_blocks ) {
  ( *sub_solution_iterator++ ).write( sub_block );
 }
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::serialize( netCDF::NcGroup & group ) const
{
 // always call the method of the base class first
 Solution::serialize( group );

 /* The dual values of the static Constraint are a matrix with rows of
  * different length, one row per group [see serialize() in SMSTypedefs.h];
  * those of the dynamic ones have one level more, the cells of all the
  * groups going in one such matrix and DynamicCellsStart saying which of
  * those cells each group begins at. */

 if( ! static_constraint_dual_values.empty() )
  ::serialize< double >( group , "StaticDuals" , netCDF::NcDouble() ,
			 "StaticDualsStart" , static_constraint_dual_values );

 if( ! dynamic_constraint_dual_values.empty() ) {
  std::vector< std::vector< double > > cells;
  std::vector< int > group_start;
  group_start.reserve( dynamic_constraint_dual_values.size() );

  for( const auto & grp : dynamic_constraint_dual_values ) {
   group_start.push_back( int( cells.size() ) );
   for( const auto & cell : grp )
    cells.push_back( cell );
   }

  ::serialize< double >( group , "DynamicDuals" , netCDF::NcDouble() ,
			 "DynamicDualsStart" , cells );

  auto ncDim = group.addDim( "NumberDynamicGroups" , group_start.size() );
  auto ncVar = group.addVar( "DynamicCellsStart" , netCDF::NcInt() , ncDim );
  ncVar.putVar( group_start.data() );
  }

 // the kinds and offsets of the cones, only if some group is of cones, so
 // that a Solution with no cone is written as before
 const auto is_cone = []( int k ) { return( k >= 0 ); };
 const bool s_cones = std::any_of( static_cone_kinds.begin() ,
				   static_cone_kinds.end() , is_cone );
 const bool d_cones = std::any_of( dynamic_cone_kinds.begin() ,
				   dynamic_cone_kinds.end() , is_cone );
 if( s_cones || d_cones ) {
  if( ! static_constraint_dual_values.empty() ) {
   const auto n = static_constraint_dual_values.size();
   std::vector< int > kinds( n , -1 );
   std::copy_n( static_cone_kinds.begin() ,
		std::min( n , static_cone_kinds.size() ) , kinds.begin() );
   auto ncDim = group.addDim( "NumberStaticGroups" , n );
   group.addVar( "StaticConeKinds" , netCDF::NcInt() ,
		 ncDim ).putVar( kinds.data() );
   if( s_cones ) {
    std::vector< std::vector< int > > off( n );
    for( std::size_t i = 0 ; i < n ; ++i )
     if( kinds[ i ] >= 0 ) {
      if( ( i < static_cone_offsets.size() ) &&
	  ( ! static_cone_offsets[ i ].empty() ) )
       off[ i ] = static_cone_offsets[ i ];
      else
       off[ i ].assign( 1 , 0 );
      }
    ::serialize< int >( group , "StaticConeOffsets" , netCDF::NcInt() ,
			"StaticConeOffsetsStart" , off );
    }
   }

  if( ! dynamic_constraint_dual_values.empty() ) {
   const auto n = dynamic_constraint_dual_values.size();
   std::vector< int > kinds( n , -1 );
   std::copy_n( dynamic_cone_kinds.begin() ,
		std::min( n , dynamic_cone_kinds.size() ) , kinds.begin() );
   group.addVar( "DynamicConeKinds" , netCDF::NcInt() ,
		 group.getDim( "NumberDynamicGroups" ) ).putVar(
							     kinds.data() );
   // one vector per cell, in the order of DynamicDuals
   std::vector< std::vector< int > > off;
   std::size_t total = 0;
   for( std::size_t g = 0 ; g < n ; ++g )
    for( std::size_t c = 0 ;
	 c < dynamic_constraint_dual_values[ g ].size() ; ++c ) {
     off.emplace_back();
     if( kinds[ g ] < 0 )
      continue;
     if( ( g < dynamic_cone_offsets.size() ) &&
	 ( c < dynamic_cone_offsets[ g ].size() ) &&
	 ( ! dynamic_cone_offsets[ g ][ c ].empty() ) )
      off.back() = dynamic_cone_offsets[ g ][ c ];
     else
      off.back().assign( 1 , 0 );
     total += off.back().size();
     }
   if( total )
    ::serialize< int >( group , "DynamicConeOffsets" , netCDF::NcInt() ,
			"DynamicConeOffsetsStart" , off );
   }
  }

 if( ! nested_solutions.empty() ) {
  group.addDim( "NumberNestedSolutions" , nested_solutions.size() );
  for( std::size_t i = 0 ; i < nested_solutions.size() ; ++i ) {
   auto sg = group.addGroup( "NestedSolution_" + std::to_string( i ) );
   nested_solutions[ i ].serialize( sg );
   }
  }
 }

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::sum( const Solution * solution,
                                 double multiplier ) {

 auto other_solution =
  dynamic_cast< const RowConstraintSolution * >( solution );

 if( ! other_solution )
  throw( std::invalid_argument( "RowConstraintSolution::sum: given Solution "
                                "must be a RowConstraintSolution" ) );

 // the whole tree of Solutions is checked first, so that a throw leaves it
 // as it was, then summed
 check_sum( *other_solution );
 add( *other_solution , multiplier );
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::check_sum( const RowConstraintSolution & other )
 const {

 if( empty() )  // it will be the scaled other one: nothing to check
  return;

 const auto other_solution = & other;

 if( this->static_constraint_dual_values.size() !=
     other_solution->static_constraint_dual_values.size() )

  throw( std::logic_error
   ( "RowConstraintSolution::sum() "
     "number of constraint groups of this Solution (" +
     std::to_string( this->static_constraint_dual_values.size() ) +
     ") is different from the number of constraint groups (" +
     std::to_string( other_solution->static_constraint_dual_values.size() ) +
     ") of the given Solution" ) );

 if( this->dynamic_constraint_dual_values.size() !=
     other_solution->dynamic_constraint_dual_values.size() )

  throw( std::logic_error
   ( "RowConstraintSolution::sum() "
     "number of dynamic constraint groups of this Solution (" +
     std::to_string( this->dynamic_constraint_dual_values.size() ) +
     ") is different from the number of dynamic constraint groups (" +
     std::to_string( other_solution->dynamic_constraint_dual_values.size() ) +
     ") of the given Solution" ) );

 // the kind of every group must be the same, and the offsets of the cones
 // of a static group too
 for( Vec_Group::size_type i = 0 ; i < static_constraint_dual_values.size() ;
      ++i ) {
  const int k = kind_of( static_cone_kinds , i );
  if( k != kind_of( other_solution->static_cone_kinds , i ) )
   throw( std::logic_error( "RowConstraintSolution::sum: static constraint "
			    "group " + std::to_string( i ) + " is of a "
			    "different kind in the given Solution" ) );
  if( ( k >= 0 ) &&
      ( ! same( i < static_cone_offsets.size() ?
		static_cone_offsets[ i ] : std::vector< int >() ,
		i < other_solution->static_cone_offsets.size() ?
		other_solution->static_cone_offsets[ i ] :
		std::vector< int >() ) ) )
   throw( std::logic_error( "RowConstraintSolution::sum: the offsets of "
			    "static constraint group " + std::to_string( i ) +
			    " differ in the given Solution" ) );
  }
 for( Vec_Group::size_type i = 0 ; i < dynamic_constraint_dual_values.size() ;
      ++i )
  if( kind_of( dynamic_cone_kinds , i ) !=
      kind_of( other_solution->dynamic_cone_kinds , i ) )
   throw( std::logic_error( "RowConstraintSolution::sum: dynamic "
			    "constraint group " + std::to_string( i ) +
			    " is of a different kind in the given "
			    "Solution" ) );

 // the sizes of the groups and of the cells, the offsets of the cones of
 // a dynamic cell and the number of nested Solutions

 for( Vec_Group::size_type i = 0 ; i < static_constraint_dual_values.size() ;
      ++i ) {
  const auto n = static_constraint_dual_values[ i ].size();
  const auto on = other_solution->static_constraint_dual_values[ i ].size();
  if( n != on )
   throw( std::logic_error( "RowConstraintSolution::sum: static constraint "
			    "group " + std::to_string( i ) + " has " +
			    std::to_string( n ) + " values here and " +
			    std::to_string( on ) + " in the given "
			    "Solution" ) );
  }

 const auto & oo = other_solution->dynamic_cone_offsets;
 const std::vector< int > none;
 // the offsets of cell c of group i here and in the given Solution
 auto off_of = [ & none ]( const decltype( dynamic_cone_offsets ) & o ,
			   std::size_t i , std::size_t c )
  -> const std::vector< int > & {
  return( ( i < o.size() ) && ( c < o[ i ].size() ) ? o[ i ][ c ] : none );
  };

 for( Vec_Group::size_type i = 0 ; i < dynamic_constraint_dual_values.size() ;
      ++i ) {
  const auto n = dynamic_constraint_dual_values[ i ].size();
  const auto on = other_solution->dynamic_constraint_dual_values[ i ].size();
  if( n != on )
   throw( std::logic_error( "RowConstraintSolution::sum: dynamic constraint "
			    "group " + std::to_string( i ) + " has " +
			    std::to_string( n ) + " cells here and " +
			    std::to_string( on ) + " in the given "
			    "Solution" ) );
  if( kind_of( dynamic_cone_kinds , i ) >= 0 )
   for( std::size_t c = 0 ; c < n ; ++c )
    if( ! agree( off_of( dynamic_cone_offsets , i , c ) ,
		 off_of( oo , i , c ) ) )
     throw( std::logic_error( "RowConstraintSolution::sum: the offsets of "
			      "dynamic constraint group " +
			      std::to_string( i ) + " differ on the cones "
			      "held by both" ) );
  }

 if( this->nested_solutions.size() != other_solution->nested_solutions.size() )

  throw( std::logic_error( "RowConstraintSolution::sum(): "
                           "number of nested Solutions (" +
                           std::to_string( this->nested_solutions.size() ) +
                           ") of this Solution is different from the "
                           "number of nested Solutions (" +
                           std::to_string( other_solution->
                            nested_solutions.size() ) +
                           ") of the given Solution" ) );

 // the nested Solutions, recursively

 auto i1 = this->nested_solutions.begin();
 auto i2 = other_solution->nested_solutions.begin();
 for( ; i1 != this->nested_solutions.end() ; ++i1 , ++i2 )
  i1->check_sum( *i2 );
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::add( const RowConstraintSolution & other ,
                                 double multiplier ) {

 const auto other_solution = & other;

 // the sum is a direction only if every Solution in it is one
 f_direction = f_direction && other_solution->f_direction;

 if( empty() ) {
  scale( other_solution , multiplier );
  return;
  }

 const auto & oo = other_solution->dynamic_cone_offsets;
 const std::vector< int > none;
 // the offsets of cell c of group i here and in the given Solution
 auto off_of = [ & none ]( const decltype( dynamic_cone_offsets ) & o ,
			   std::size_t i , std::size_t c )
  -> const std::vector< int > & {
  return( ( i < o.size() ) && ( c < o[ i ].size() ) ? o[ i ][ c ] : none );
  };

 // Sum the values of the static Constraints

 for( Vec_Group::size_type i = 0 ; i < static_constraint_dual_values.size() ;
      ++i ) {
  auto & values = static_constraint_dual_values[ i ];
  const auto & other_values =
    other_solution->static_constraint_dual_values[ i ];
  for( std::size_t k = 0 ; k < values.size() ; ++k )
   values[ k ] += multiplier * other_values[ k ];
  }

 // Sum the values of the dynamic Constraints: a value missing on either side
 // counts as zero; the cells of cones are padded per cone, through their
 // offsets, and their values to as many as the offsets say

 for( Vec_Group::size_type i = 0 ; i < dynamic_constraint_dual_values.size() ;
      ++i ) {
  auto & cells = dynamic_constraint_dual_values[ i ];
  const auto & other_cells =
   other_solution->dynamic_constraint_dual_values[ i ];
  std::vector< std::vector< int > > * offs = nullptr;
  if( kind_of( dynamic_cone_kinds , i ) >= 0 ) {
   if( dynamic_cone_offsets.size() <= i )
    dynamic_cone_offsets.resize( i + 1 );
   offs = & dynamic_cone_offsets[ i ];
   offs->resize( cells.size() );
   }

  for( std::size_t c = 0 ; c < cells.size() ; ++c ) {
   std::size_t size = other_cells[ c ].size();
   if( offs ) {
    const auto & other_off = off_of( oo , i , c );
    if( cones_in( ( *offs )[ c ] ) < cones_in( other_off ) )
     ( *offs )[ c ] = other_off;
    if( ! ( *offs )[ c ].empty() )
     size = std::max( size , std::size_t( ( *offs )[ c ].back() ) );
    }
   if( cells[ c ].size() < size )
    cells[ c ].resize( size , 0 );
   for( std::size_t k = 0 ; k < other_cells[ c ].size() ; ++k )
    cells[ c ][ k ] += multiplier * other_cells[ c ][ k ];
   }
  }

 // Sum the solutions of the nested Blocks

 auto i1 = this->nested_solutions.begin();
 auto i2 = other_solution->nested_solutions.begin();

 for( ; i1 != this->nested_solutions.end() ; ++i1 , ++i2 )
  i1->add( *i2 , multiplier );
}

/*--------------------------------------------------------------------------*/

RowConstraintSolution * RowConstraintSolution::scale( double factor ) const {
 auto scaled_solution = new RowConstraintSolution();
 scaled_solution->scale( this , factor );
 return( scaled_solution );
}

/*--------------------------------------------------------------------------*/

RowConstraintSolution * RowConstraintSolution::clone( bool empty ) const {
 auto cloned_solution = new RowConstraintSolution();

 if( ! empty )
  cloned_solution->scale( this , 1.0 );
 else  // an empty clone says what this holds all the same
  cloned_solution->is_direction( f_direction );

 return( cloned_solution );
}

/*--------------------------------------------------------------------------*/

void RowConstraintSolution::scale( const RowConstraintSolution *
				   const solution , const double factor ) {

 f_direction = solution->f_direction;  // scaling a direction gives one


 this->delete_vectors();

 static_constraint_dual_values = solution->static_constraint_dual_values;
 for( auto & values : static_constraint_dual_values )
  for( auto & value : values )
   value *= factor;

 static_cone_kinds = solution->static_cone_kinds;
 dynamic_cone_kinds = solution->dynamic_cone_kinds;
 static_cone_offsets = solution->static_cone_offsets;
 dynamic_cone_offsets = solution->dynamic_cone_offsets;

 dynamic_constraint_dual_values = solution->dynamic_constraint_dual_values;
 for( auto & cells : dynamic_constraint_dual_values )
  for( auto & values : cells )
   for( auto & value : values )
    value *= factor;

 // Scale the solutions of the nested Blocks

 this->nested_solutions.resize( solution->nested_solutions.size() );

 auto i1 = this->nested_solutions.begin();
 auto i2 = solution->nested_solutions.begin();

 for( ; i1 != this->nested_solutions.end() ; ++i1 , ++i2 )
  ( *i1 ).scale( &( *i2 ) , factor );
}

/*--------------------------------------------------------------------------*/
/*---------------- End File RowConstraintSolution.cpp ----------------------*/
/*--------------------------------------------------------------------------*/
