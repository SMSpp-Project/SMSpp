/*--------------------------------------------------------------------------*/
/*---------------------------- File Block.cpp ------------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the Block class.
 *
 * \author Rafael Durbano Lobato \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Kostas Tavlaridis-Gyparakis \n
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
#include "Block.h"
#include "Constraint.h"
#include "Function.h"
#include "Objective.h"
#include "SMSnetCDF.h"
#include "Solution.h"
#include "Solver.h"
#include "Variable.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*------------------------ STATIC MEMBERS OF Observer ----------------------*/
/*--------------------------------------------------------------------------*/

std::atomic_flag Observer::f_ch_lock;

Observer::ChnlName Observer::f_next_chnl = 1;

std::set< Observer::ChnlName > Observer::v_free_chnl;

/*--------------------------------------------------------------------------*/
/*------------------------- STATIC MEMBERS OF Block ------------------------*/
/*--------------------------------------------------------------------------*/

// register BlockConfig to the Configuration factory

SMSpp_insert_in_factory_cpp_0( BlockConfig );

/*--------------------------------------------------------------------------*/
/*------------------------------- FUNCTIONS --------------------------------*/
/*--------------------------------------------------------------------------*/
// Auxiliary functions for Block.cpp not exported as methods of the class


/*--------------------------------------------------------------------------*/
/*-------------------------- METHODS of Block ------------------------------*/
/*--------------------------------------------------------------------------*/

// out of the header, so that the static members of Observer that
// release_channel_name() touches are reached only from the library that
// defines them (a DLL exports no data on Windows)

Block::~Block()
{
 set_BlockConfig();
 for( auto & el : v_GroupMod ) {
  auto root = el.second;
  while( root->father() )
   root = root->father();
  delete root;
  Observer::release_channel_name( el.first );
  }
 }

/*--------------------------------------------------------------------------*/

Block * Block::deserialize( const std::string & filename , Block * father ,
                            std::function< void( Block * ) > * f )
{
 try {
  if( ( filename.size() > 4 ) &&
      ( filename.substr( filename.size() - 4 , 4 ) == ".txt" ) ) {
   std::ifstream file( get_filename_prefix() + filename , std::fstream::in );
   if( ! file.is_open() ) {
    std::cerr << "Error: cannot open text file "
	      << get_filename_prefix() + filename << std::endl;
    return( nullptr );
    }
   return( Block::deserialize( file , father , f ) );
   }
  else {
   int idx = 0;
   std::string fn = get_filename_prefix() + filename;
   if( fn.back() == ']' ) {
    auto pos = fn.find_last_of( '[' );
    if( pos != std::string::npos ) {
     try {
      idx = std::stoi( fn.substr( pos + 1 ) );
      fn.erase( pos );
      }
     catch( ... ) { idx = 0; }
     }
    }
   NcLock lock;
   netCDF::NcFile file( fn , netCDF::NcFile::read );
   return( Block::deserialize( file , idx , father , f ) );
   }
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what() << " in deserialize( string )"
	    << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in deserialize( string )"
	    << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in deserialize( string )" << std::endl;
  }

 return( nullptr );

 }  // end( Block::deserialize( const std::string ) )

/*--------------------------------------------------------------------------*/

std::pair< netCDF::NcGroup , Block * >
Block::almost_deserialize( const std::string & filename , Block * father )
{
 if( ( filename.size() > 4 ) &&
     ( filename.substr( filename.size() - 4 , 4 ) == ".txt" ) )
  throw( std::invalid_argument( "almost_deserialize called with text file" )
	 );
 try {
  int idx = 0;
  std::string fn = get_filename_prefix() + filename;
  if( fn.back() == ']' ) {
   auto pos = fn.find_last_of( '[' );
   if( pos != std::string::npos ) {
    try {
     idx = std::stoi( fn.substr( pos + 1 ) );
     fn.erase( pos );
     }
    catch( ... ) { idx = 0; }
    }
   }
  NcLock lock;
  netCDF::NcFile f( fn , netCDF::NcFile::read );
  return( Block::almost_deserialize( f , idx , father ) );
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what()
	    << " in almost_deserialize( string )" << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in almost_deserialize( string )"
	    << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in almost_deserialize( string )" << std::endl;
  }

 return( std::pair( netCDF::NcGroup() , nullptr )  );

 }  // end( Block::almost_deserialize( const std::string ) )

/*--------------------------------------------------------------------------*/

Block * Block::deserialize( const netCDF::NcFile & file , unsigned int idx ,
                            Block * father ,
                            std::function< void( Block * ) > * f )
{
 try {
  netCDF::NcGroupAtt gtype = file.getAtt( "SMS++_file_type" );
  if( gtype.isNull() )
   return( nullptr );

  int type;
  gtype.getValues( & type );

  if( ( type != eProbFile ) && ( type != eBlockFile ) )
   return( nullptr );

  netCDF::NcGroup bg;
  if( type == eProbFile ) {
   netCDF::NcGroup dg = file.getGroup( "Prob_" + std::to_string( idx ) );
   if( dg.isNull() )
    return( nullptr );

   bg = dg.getGroup( "Block" );
   }
  else
   bg = file.getGroup( "Block_" + std::to_string( idx ) );

  return( new_Block( bg , father , f ) );
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what() << " in deserialize( file )"
	    << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in deserialize( file )" << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in deserialize( file )" << std::endl;
  }

 return( nullptr );

 }  // end( Block::deserialize( netCDF::NcFile ) )

/*--------------------------------------------------------------------------*/

std::pair< netCDF::NcGroup , Block * >
Block::almost_deserialize( const netCDF::NcFile & f , unsigned int idx ,
			   Block * father )
{
 try {
  netCDF::NcGroupAtt gtype = f.getAtt( "SMS++_file_type" );
  if( gtype.isNull() )
   return( std::pair( netCDF::NcGroup() , nullptr )  );

  int type;
  gtype.getValues( & type );

  if( ( type != eProbFile ) && ( type != eBlockFile ) )
   return( std::pair( netCDF::NcGroup() , nullptr )  );

  netCDF::NcGroup bg;
  if( type == eProbFile ) {
   netCDF::NcGroup dg = f.getGroup( "Prob_" + std::to_string( idx ) );
   if( dg.isNull() )
    return( std::pair( netCDF::NcGroup() , nullptr )  );

   bg = dg.getGroup( "Block" );
   }
  else
   bg = f.getGroup( "Block_" + std::to_string( idx ) );

  return( almost_new_Block( bg , father ) );
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what()
	    << " in almost_deserialize( file )" << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in almost_deserialize( file )"
	    << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in almost_deserialize( file )" << std::endl;
  }

 return( std::pair( netCDF::NcGroup() , nullptr )  );

 }  // end( Block::almost_deserialize( netCDF::NcFile ) )

/*--------------------------------------------------------------------------*/

Block * Block::deserialize( std::span< const unsigned char > image ,
			    unsigned int idx , Block * father ,
			    std::function< void( Block * ) > * f )
{
 try {
  NcMemFile file( image );
  return( Block::deserialize( file , idx , father , f ) );
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what() << " in deserialize( image )"
	    << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in deserialize( image )"
	    << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in deserialize( image )" << std::endl;
  }

 return( nullptr );

 }  // end( Block::deserialize( image ) )

/*--------------------------------------------------------------------------*/

void Block::serialize( std::vector< unsigned char > & image , int type )
 const
{
 if( ( type != eProbFile ) && ( type != eBlockFile ) )
  throw( std::invalid_argument(
		     "Block::serialize: invalid SMS++ netCDF file type" ) );

 NcMemFile f;
 f.putAtt( "SMS++_file_type" , netCDF::NcInt() , type );
 serialize( f , type );
 f.close( image );
 }  // end( Block::serialize( image ) )

/*--------------------------------------------------------------------------*/

Block * Block::new_Block( const netCDF::NcGroup & group , Block * father ,
                          std::function< void( Block * ) > * f )
{
 try {
  if( group.isNull() )
   return( nullptr );

  std::string tmp;
  auto gtype = group.getAtt( "type" );
  if( gtype.isNull() ) {
   auto gfile = group.getAtt( "filename" );
   if( gfile.isNull() )
    return( nullptr );

   gfile.getValues( tmp );

   return( deserialize( tmp , father , f ) );
   }

  gtype.getValues( tmp );
  std::unique_ptr< Block > result( new_Block( tmp , father ) );
  if( f )
   std::invoke( *f , result.get() );
  result->deserialize( group );
  return( result.release() );
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what() << " in new_Block( group )"
	    << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in new_Block( group )" << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in new_Block( group )" << std::endl;
  }

 return( nullptr );

 }  // end( Block::new_Block( netCDF::NcGroup ) )

/*--------------------------------------------------------------------------*/

std::pair< netCDF::NcGroup , Block * >
Block::almost_new_Block( const netCDF::NcGroup & group , Block * father )
{
 try {
  if( group.isNull() )
   return( std::pair( netCDF::NcGroup() , nullptr ) );

  std::string tmp;
  auto gtype = group.getAtt( "type" );
  if( gtype.isNull() ) {
   auto gfile = group.getAtt( "filename" );
   if( gfile.isNull() )
    return( std::pair( netCDF::NcGroup() , nullptr ) );

   gfile.getValues( tmp );

   return( almost_deserialize( tmp , father ) );
   }

  gtype.getValues( tmp );
  return( std::pair( group , new_Block( tmp , father ) ) );
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what() << " in almost_new_Block( group )"
	    << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in almost_new_Block( group )"
	    << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in almost_new_Block( group )" << std::endl;
  }

 return( std::pair( netCDF::NcGroup() , nullptr ) );

 }  // end( Block::almost_new_Block( netCDF::NcGroup ) )

/*--------------------------------------------------------------------------*/

Block * Block::deserialize( std::istream & input , Block * father ,
                            std::function< void( Block * ) > * f )
{
 input >> eatcomments;
 if( input.eof() )
  return( nullptr );
 
 static std::string sre( "Block::deserialize: stream read error" );

 if( input.fail() )
  throw( std::invalid_argument( sre ) );

 std::string tmp;
 if( input.peek() == input.widen( '*' ) ) {
  input.get();

  if( input.eof() )
   return( nullptr );

  if( input.fail() )
   throw( std::invalid_argument( sre ) );

  if( std::isspace( input.peek() ) )
   return( nullptr );

  input >> tmp;
  if( input.fail() )
    throw( std::invalid_argument( sre ) );

  return( Block::deserialize( tmp , father , f ) );
  }
 else {
  input >> tmp;
  if( input.fail() )
    throw( std::invalid_argument( sre ) );

  auto block = Block::new_Block( tmp , father );
  // note: block surely is not nullptr, as new_Block() throws exception
  // on failure

  if( f )
   std::invoke( *f , block );

  char frmt = 0;
  input >> eatcomments;
  if( input.fail() )
    throw( std::invalid_argument( sre ) );

  if( input.peek() == input.widen( '[' ) ) {
   input >> tmp;
   if( tmp.size() > 1 )
    frmt = tmp[ 1 ];
   input >> eatcomments;
   if( input.fail() )
    throw( std::invalid_argument( sre ) );
   }

  if( input.peek() == input.widen( '*' ) ) {
   input.get();

   if( input.eof() || input.fail() )
    throw( std::invalid_argument( sre ) );

   input >> eatcomments;
   if( input.eof() || input.fail() )
    throw( std::invalid_argument( sre ) );

   input >> tmp;
   if( input.eof() || input.fail() )
    throw( std::invalid_argument( sre ) );

   block->load( tmp , frmt );
   }
  else
   block->load( input , frmt );

  return( block );
  }
 }  // end( Block::deserialize( std::istream ) )

/*--------------------------------------------------------------------------*/
/*----------------- Methods for reading the data of the Block --------------*/
/*--------------------------------------------------------------------------*/

int Block::get_objective_sense( void ) const
{
 return( f_Objective ? f_Objective->get_sense() : Objective::eUndef );
 }

/*--------------------------------------------------------------------------*/

double Block::get_objective_weight( const Block * ancestor ) const
{
 double w = 1;
 for( auto b = this ; b != ancestor ; b = b->get_f_Block() ) {
  if( ! b ) {
   if( ancestor )
    throw( std::invalid_argument( "Block::get_objective_weight: the "
                                  "Block is not an ancestor" ) );
   break;
   }
  w *= b->get_objective_weight();
  }

 return( w );
 }

/*--------------------------------------------------------------------------*/

// throws if a Solver attached to an ancestor of b cannot handle a change of
// the weights of b [see Solver::handles_weight_change()]; one attached to b
// itself does not see them
static void check_weight_change( const Block * b , const char * who )
{
 for( auto a = b->get_f_Block() ; a ; a = a->get_f_Block() ) {
  for( auto s : a->get_registered_solvers() )
   if( s && ( ! s->handles_weight_change() ) )
    throw( std::logic_error( std::string( "Block::" ) + who + ": the " +
                             s->classname() + " attached to an ancestor "
                             "cannot handle a change of the weights" ) );

  // a Function with an inner Block tells those above it of the change as
  // a change of itself, which is no change of the weights for them
  if( memo_cast< const Function * >( a ) )
   break;
  }
 }

/*--------------------------------------------------------------------------*/

// the common part of the setters of the weights: \p which says which of
// them change [see BlockWeightMod]
void Block::change_weights( double w , int which , c_ModParam issueMod ,
                            const char * who )
{
 if( ( ! std::isfinite( w ) ) || ( w < 0 ) )
  throw( std::invalid_argument( std::string( "Block::" ) + who +
                                ": the weight must be finite and not "
                                "negative" ) );

 if( ( which & BlockWeightMod::eObjective ) && ( f_objective_weight == w ) )
  which &= ~int( BlockWeightMod::eObjective );
 if( ( which & BlockWeightMod::eConstraints ) &&
     ( f_constraints_weight == w ) )
  which &= ~int( BlockWeightMod::eConstraints );
 if( ! which )  // nothing changes
  return;

 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 // the Solver that are told have to handle it; with no Modification the
 // caller answers for those that are not told, as everywhere
 const bool issue = issue_mod( issueMod , Modification::eModAbst );
 if( issue )
  check_weight_change( this , who );

 if( which & BlockWeightMod::eObjective )
  f_objective_weight = w;
 if( which & BlockWeightMod::eConstraints )
  f_constraints_weight = w;

 if( issue )
  add_Modification( std::make_shared< BlockWeightMod >(
                     this , which , Observer::par2concern( issueMod ) ) ,
                    Observer::par2chnl( issueMod ) );
 }

/*--------------------------------------------------------------------------*/

void Block::set_objective_weight( double w , c_ModParam issueMod )
{
 change_weights( w , BlockWeightMod::eObjective , issueMod ,
                 "set_objective_weight" );
 }

/*--------------------------------------------------------------------------*/

void Block::set_constraints_weight( double s , c_ModParam issueMod )
{
 change_weights( s , BlockWeightMod::eConstraints , issueMod ,
                 "set_constraints_weight" );
 }

/*--------------------------------------------------------------------------*/

void Block::set_weight( double k , c_ModParam issueMod )
{
 change_weights( k , BlockWeightMod::eBoth , issueMod , "set_weight" );
 }

/*--------------------------------------------------------------------------*/

double Block::get_constraints_weight( const Block * cblock ) const
{
 // the ancestors of cblock, itself comprised, where the path from this
 // Block stops: the first of them met going up is the closest Block that
 // contains both
 std::vector< const Block * > up;
 for( auto c = cblock ; c ; c = c->get_f_Block() )
  up.push_back( c );

 double s = 1;
 for( auto b = this ; b ; b = b->get_f_Block() ) {
  if( std::find( up.begin() , up.end() , b ) != up.end() )
   return( s );
  s *= b->get_constraints_weight();
  }

 if( cblock )
  throw( std::invalid_argument( "Block::get_constraints_weight: the Block "
                                "are not in the same tree" ) );
 return( s );
 }

/*--------------------------------------------------------------------------*/

void Block::set_objective( Objective * newOF , c_ModParam issueMod )
{
 if( ! Observer::not_dry_run( issueMod ) )  // a dry run changes nothing
  return;

 f_Objective = newOF;
 newOF->set_Block( this );

 if( issue_mod( issueMod , Modification::eModAbst ) )
  add_Modification( std::make_shared< BlockMod >(
   this , Observer::par2concern( issueMod ) ) ,
		    Observer::par2chnl( issueMod ) );
}

/*--------------------------------------------------------------------------*/
/*------------------ Methods for checking the Block ------------------------*/
/*--------------------------------------------------------------------------*/

// a Solution can only be checked against the Constraint through the Variable
// they are written on: the values have to be put there, and what was there
// has to be put back, so that the state of the Block is left as it was; what
// is saved is the part of the state that sol writes, read by a copy of sol,
// which has its configuration: the Solution of the BlockConfig [see
// get_Solution()] may hold less than sol, which would then leave in the
// Block what it does not hold, and an empty clone may hold nothing at all

template< typename Check >
static bool check_Solution( Block * blck , Solution * sol , Check && check )
{
 if( ! sol )
  return( false );

 // a direction can only be checked as one, and only a Block that knows what
 // a direction of its own is can be told that its Variable hold one: one
 // that does not cannot tell, and what cannot be told is not declared
 // feasible [see Block::has_directions()]
 if( sol->is_direction() && ( ! blck->has_directions() ) )
  return( false );

 auto current = sol->clone( false );
 if( ! current )
  throw( std::logic_error( "Block::check_Solution: the state of the Block "
                           "cannot be saved, and writing the Solution in it "
                           "to check it would lose what it holds" ) );
 try {
  current->read( blck );
  }
 catch( ... ) {
  delete current;
  throw;
  }

 // a Solution that holds a direction has to be checked as one; the Block
 // may have been told so already by whoever has the two apart, which is why
 // the flag is only ever raised here and put back as it was found
 const bool wasdir = blck->is_direction();
 if( sol->is_direction() && ( ! wasdir ) )
  blck->is_direction( true );

 // what the Block held is put back however the check ends, also when it
 // throws, and then the exception is passed on
 const auto restore = [ blck , current , wasdir ]() {
  std::unique_ptr< Solution > held( current );
  if( blck->is_direction() != wasdir )
   blck->is_direction( wasdir );
  held->write( blck );
  };

 // a Solution that gives a fixed Variable another value than the one it is
 // fixed at is not feasible, and writing it stops there [see
 // ColVariable::set_value()]: what has been written is put back all the same
 bool answer = false;
 try {
  sol->write( blck );
  answer = check();
  }
 catch( const std::domain_error & ) {
  answer = false;
  }
 catch( ... ) {
  restore();
  throw;
  }

 restore();
 return( answer );
 }

/*--------------------------------------------------------------------------*/

bool Block::is_sol_feasible( Solution * sol , Configuration * fsbc )
{
 return( check_Solution( this , sol ,
                         [ this , fsbc ]() {
                          return( is_feasible( true , fsbc ) );
                          } ) );
 }

/*--------------------------------------------------------------------------*/

bool Block::is_sol_optimal( Solution * sol , Configuration * optc )
{
 return( check_Solution( this , sol ,
                         [ this , optc ]() {
                          return( is_optimal( true , optc ) );
                          } ) );
 }

/*--------------------------------------------------------------------------*/
/*------------- METHODS DESCRIBING THE BEHAVIOR OF AN Observer -------------*/
/*--------------------------------------------------------------------------*/

void Block::anyone_there( bool isthere )
{
 // the flag and the sons change under the lock of the registered Solver,
 // so that a Solver registered meanwhile sees them [see register_Solver()]
 std::scoped_lock lck( f_Solver_mutex );

 if( isthere ) {              // somebody is listening to father now
  if( f_at.exchange( true ) ) // it was already so (now I know it anyway)
   return;                    // nothing changes
  if( ! v_Solver.empty() )    // but my sons don't care because there
   return;                    // was already someone listening to me
  for( auto el : v_Block )    // now someone is listening to all my sons
   el->anyone_there( true );
  }
 else {                       // nobody is listening to father now
  if( ! f_at.exchange( false ) )  // it was already so (now I know it)
   return;                    // nothing changes
  if( ! v_Solver.empty() )    // but my sons don't care because there
   return;                    // is still someone listening to me
  sons_not_there();           // now no one is listening to my sons
  }
 }  // end( Block::anyone_there )

/*--------------------------------------------------------------------------*/

Modification::ModConcern Block::concerned( void ) const
{
 Modification::ModConcern c = concerned_by();
 if( f_any_Solver.load( std::memory_order_acquire ) ) {
  std::shared_lock lck( f_Solver_mutex );
  for( auto slvr : v_Solver )
   c |= slvr->concerned_by();
  }
 if( f_Block )
  c |= f_Block->concerned();
 return( c );

 }  // end( Block::concerned )

/*--------------------------------------------------------------------------*/

bool Block::variable_ops_taken_whole( void ) const
{
 // who does not read the deletion of Variable does not get the
 // VariableGroupMod, hence it has no use for what is inside either
 const auto whole = []( Modification::ModConcern c ) {
  return( ( ! ( c & Modification::eModVarSet ) ) ||
          ( c & Modification::eVariableOp ) );
  };

 if( ! whole( concerned_by() ) )
  return( false );
 if( f_any_Solver.load( std::memory_order_acquire ) ) {
  std::shared_lock lck( f_Solver_mutex );
  for( auto slvr : v_Solver )
   if( ! whole( slvr->concerned_by() ) )
    return( false );
  }
 return( f_Block ? f_Block->variable_ops_taken_whole() : true );

 }  // end( Block::variable_ops_taken_whole )

/*--------------------------------------------------------------------------*/

Block * Block::resolve_sub_Block_path( const std::string & path )
{
 if( path.empty() )
  return( this );

 Block * cur = this;
 std::size_t pos = 0;
 while( pos < path.size() ) {
  auto slash = path.find( '/' , pos );
  if( slash == std::string::npos )
   slash = path.size();

  const auto seg = path.substr( pos , slash - pos );
  if( seg.empty() )
   throw( std::invalid_argument(
      "Block::resolve_sub_Block_path: empty segment in '" + path + "'" ) );

  Index idx;
  try {
   idx = static_cast< Index >( std::stoul( seg ) );
   }
  catch( ... ) {
   throw( std::invalid_argument(
      "Block::resolve_sub_Block_path: non-numeric segment '" + seg +
      "' in '" + path + "'" ) );
   }

  if( idx >= cur->v_Block.size() )
   throw( std::out_of_range(
      "Block::resolve_sub_Block_path: index " + seg +
      " out of range in '" + path + "'" ) );

  cur = cur->v_Block[ idx ];
  pos = ( slash == path.size() ) ? slash : ( slash + 1 );
  }

 return( cur );

 }  // end( Block::resolve_sub_Block_path )

/*--------------------------------------------------------------------------*/

void Block::add_Modification( sp_Mod mod , ChnlName chnl )
{
 // Modification should generally not even be issued if ! anyone_there(), but
 // there is an exception: "abstract" Modification under the default eModBlck
 // mode are still issued in order to keep the "abstract" representation in
 // sync with the "physical" one. This is supposed to happen in the
 // :Block::add_Modification(), that then should call this method. Without
 // the following check this would result in the Modification being uselessly
 // passed up to all the chain of ancestors of the Block, the check avoids it
 if( ! anyone_there() )
  return;

 if( ! chnl )                           // the default channel
  chnl = f_channel;                     // possibly silently hijack it

 if( chnl ) {                           // a channel is specified
  if( ! v_GroupMod.empty() ) {
   // check if it is one of the "local channels"
   auto GMit = std::find_if( v_GroupMod.begin() , v_GroupMod.end() ,
			     [ chnl ] ( auto & a ) -> bool {
			      return( a.first == chnl );
			      } );

   if( GMit != v_GroupMod.end() ) {     // if so
    GMit->second->add( mod );           // add it to the GroupModification
    return;                             // all done
    }
   }

  // it is an error if it is not a "local" channel and there is no father,
  // since it cannot be a channel of the father (any ancestor) too
  if( ! f_Block )
   throw( std::invalid_argument( "wrong channel name" ) );
  }

 if( f_Block )                                // if there is a father
  f_Block->add_Modification( mod , chnl );    // pass it above (on chnl)

 // the Solver, if any, that read the kind of the Modification are passed
 // it as well [see Solver::concerned_by()], under the lock of the list, so
 // that a Solver unregistered meanwhile by another thread is not passed it
 // once out of the list [see register_Solver()], and one at a time [see
 // f_Mod_mutex]
 if( f_any_Solver.load( std::memory_order_acquire ) ) {
  std::shared_lock lck( f_Solver_mutex );
  std::unique_lock one( f_Mod_mutex , std::defer_lock );
  for( Solver * slv : v_Solver )
   if( mod->is_of_concern_to( slv->concerned_by() ) ) {
    if( ! one )
     one.lock();
    slv->add_Modification( mod );
    }
  }

 }  // end( Block::add_Modification )

/*--------------------------------------------------------------------------*/

Observer::ChnlName Block::open_channel( ChnlName chnl ,
					GroupModification * gmpmod )
{
 // if a GroupModification is not provided create one, which is owned
 // here until it is given to a channel, so that an error does not leak it
 std::unique_ptr< GroupModification > own;
 if( ! gmpmod ) {
  own.reset( new GroupModification );
  gmpmod = own.get();
  }

 if( ! chnl ) {  // opening a new channel
  chnl = Observer::new_channel_name();
  v_GroupMod.push_back( std::pair( chnl , gmpmod ) );
  own.release();
  return( chnl );
  }

 // nesting into an existing channel
 if( ! v_GroupMod.empty() ) {      // if there are "local channels"
  auto GMit = std::find_if( v_GroupMod.begin() , v_GroupMod.end() ,
			    [ chnl ]( auto & a ) -> bool {
			     return( a.first == chnl );
			     } );

  if( GMit != v_GroupMod.end() ) {  // if it's one of them
   // set the father of the GroupModification to the current channel
   gmpmod->set_father( GMit->second );

   // add the new GroupModification to the current channel
   GMit->second->add( std::shared_ptr< GroupModification >( gmpmod ) );
   own.release();

   // the current channel becomes the new GroupModification
   GMit->second = gmpmod;

   return( chnl );
   }
  }

 // it is an error if it is not a "local" channel and there is no father,
 // since it cannot be a channel of the father (any ancestor) too
 if( ! f_Block )
  throw( std::invalid_argument( "open_channel: " + std::to_string( chnl ) +
				" not found" ) );

 f_Block->open_channel( chnl , gmpmod );  // try to find it in the father
 own.release();

 return( chnl );  // unless exception is thrown, it has been found

 }  // end( Block::open_channel )

/*--------------------------------------------------------------------------*/

void Block::close_channel( ChnlName chnl , bool force , bool discard )
{
 if( ! chnl )
  throw( std::invalid_argument( "cannot close default channel" ) );

 if( ! v_GroupMod.empty() ) {  // if there are "local channels"
  auto GMit = std::find_if( v_GroupMod.begin() , v_GroupMod.end() ,
			    [ chnl ] ( auto & a ) -> bool {
			     return( a.first == chnl );
			     } );

  if( GMit != v_GroupMod.end() ) {  // if chnl is one of them

   auto father = GMit->second->father();
   if( ( ! father ) || force ) {
    // if either the channel is in "root mode", or closure is forced
    if( chnl == f_channel )  // if it was the default channel
     f_channel = 0;          // reset it

    // the outermost GroupModification of the channel is the one shipped:
    // the nested ones are already owned by the one they are nested into
    auto root = GMit->second;

    // if concerns_Block() of the current GroupModification is true, ensure
    // that the concerns_Block() of its ancestors is also true up until the
    // top; what it changes goes up as well, each level adding what it
    // changes itself
    const bool concerns = root->concerns_Block();
    while( root->father() ) {
     const auto changes = root->changes();
     root = root->father();
     if( concerns )
      root->concerns_Block( true );
     root->set_changes( root->changes() | changes );
     }

    Observer::release_channel_name( chnl );  // give back the channel name
    v_GroupMod.erase( GMit );                // delete the local channel

    // finally pass the GroupModification to the Block, on the (possibly
    // freshly reset) default channel, or delete it (with all the tree)
    if( discard )
     delete root;
    else
     Block::add_Modification( std::shared_ptr< GroupModification >( root ) );
    }
   else {
    // the channel is not in "root mode" and closure is not forced, just
    // un-nest the GroupModification by one level
    if( discard ) {
     // the current GroupModification is the last element of its father,
     // since after it has been nested only it has been added to
     auto & subs = father->v_sub_Modifications;
     if( ( ! subs.empty() ) && ( subs.back().get() == GMit->second ) )
      subs.pop_back();
     }
    else {
     // if concerns_Block() of the current GroupModification is true, ensure
     // that the concerns_Block() of father is also true; and what it
     // changes is changed by the father
     if( GMit->second->concerns_Block() )
      father->concerns_Block( true );
     father->set_changes( father->changes() | GMit->second->changes() );
     }

    GMit->second = father; // move back the channel to being the father
    }

   return;
   }
  }

 // it is an error if it is not a "local" channel and there is no father,
 // since it cannot be a channel of the father (any ancestor), too
 if( ! f_Block )
  throw( std::invalid_argument( "close_channel: " + std::to_string( chnl ) +
				" not found" ) );

 // pass the message up to the father
 f_Block->close_channel( chnl , force , discard );

 }  // end( Block::close_channel )

/*--------------------------------------------------------------------------*/

void Block::clear_channel( ChnlName chnl )
{
 if( ! chnl )
  throw( std::invalid_argument( "Block::clear_channel: cannot clear the "
				"default channel" ) );

 for( Block * blck = this ; blck ; blck = blck->f_Block ) {
  auto GMit = std::find_if( blck->v_GroupMod.begin() , blck->v_GroupMod.end() ,
			    [ chnl ]( auto & a ) {
			     return( a.first == chnl ); } );
  if( GMit != blck->v_GroupMod.end() ) {
   GMit->second->clear();
   return;
   }
  }

 throw( std::invalid_argument( "Block::clear_channel: " +
			       std::to_string( chnl ) + " not found" ) );

 }  // end( Block::clear_channel )

/*--------------------------------------------------------------------------*/

void Block::set_default_channel( ChnlName chnl )
{
 // 0 is always fine, any other name has to be an open channel of this Block
 // or of an ancestor, the only ones a Modification of this Block can reach
 if( chnl )
  for( const Block * blck = this ; ; blck = blck->f_Block ) {
   if( ! blck )
    throw( std::invalid_argument( "Block::set_default_channel: " +
				  std::to_string( chnl ) +
				  " is not an open channel" ) );
   if( std::any_of( blck->v_GroupMod.begin() , blck->v_GroupMod.end() ,
		    [ chnl ]( auto & a ) { return( a.first == chnl ); } ) )
    break;
   }

 f_channel = chnl;

 }  // end( Block::set_default_channel )

/*--------------------------------------------------------------------------*/
/*------------ METHODS FOR LOADING, PRINTING & SAVING THE Block ------------*/
/*--------------------------------------------------------------------------*/

void Block::set_BlockConfig( BlockConfig * newBC, bool deleteold )
{
 if( f_BlockConfig == newBC )
  return;

 if( ! newBC ) {
  if( deleteold )
   delete f_BlockConfig;
  f_BlockConfig = nullptr;
  return;
  }

 if( newBC->is_diff() ) {  // "differential mode"
  if( ! f_BlockConfig )
   f_BlockConfig = newBC;
  else {
   newBC->move_non_null_configuration_to( f_BlockConfig, deleteold );
   delete newBC;
   }
  }
 else {                    // "setting mode"
  if( deleteold )
   delete f_BlockConfig;
  f_BlockConfig = newBC;
  }

 /* The structure comes before everything else, and this is the moment at
  * which it is decided: the BlockConfig has just been digested, nothing of
  * the abstract representation has been generated out of it yet and no
  * Solver has been attached, which is what applying a BlockSolverConfig
  * does. A :Block with no structure to choose does nothing here. */
 set_structure();

 }  // end( set_BlockConfig )

/*--------------------------------------------------------------------------*/

void Block::set_structure( Configuration * strc )
{
 if( ( ! strc ) && f_BlockConfig )
  strc = f_BlockConfig->f_structure_Configuration;

 if( strc )
  throw( std::invalid_argument( "Block::set_structure: this :Block has no "
                                "structure to choose" ) );

 }  // end( Block::set_structure )

/*--------------------------------------------------------------------------*/

void Block::print( std::ostream & output , char vlvl ) const
{
 // the base Block class cannot save itself completely, so 'C' is ignored
 // (rather than raising an exception) for the case that a derived class
 // decides to call the base class method
 if( vlvl == 'C' )
  return;

 output << std::endl << classname() << " with: ";
 output << std::endl << v_s_Variable_groups.size()
        << " groups of static Variable, "
        << v_d_Variable_groups.size() << " groups of dynamic Variable, "
        << std::endl << v_s_Constraint_groups.size()
	<< " groups of static Constraint, "
        << v_d_Constraint_groups.size() << " groups of dynamic Constraint, "
        << std::endl << v_Block.size() << " nested Blocks, and "
        << v_Solver.size() << " registered Solvers"
        << std::endl;

 if( ! vlvl ) {
  // what a Block holds of its own is printed by whoever knows what it is:
  // the groups say the type and the shape of the Variable and of the
  // Constraint, and AbstractBlock::print() walks them

  // the inner Blocks - - - - - - - - - - - - - - - - - - - - - - - - - - - -
  output << std::endl << "Nested Blocks:" << std::endl;
  for( auto blk : v_Block )
   blk->print( output , vlvl );
  }
 }  // end( Block::print )

/*--------------------------------------------------------------------------*/

Block::BlockFactoryMap & Block::f_factory( void )
{
 static BlockFactoryMap s_factory;
 return( s_factory );
 }

/*--------------------------------------------------------------------------*/
/* A methods factory owns the functions in it [see register_method()]: the
 * replaced ones are deleted when they are replaced, the others at the end of
 * the program, when the factory is destroyed. */

namespace {

template< class M >
struct OwningMethodsFactory : public M {
 ~OwningMethodsFactory() {
  for( auto & el : this->left )
   delete el.second;
  }
 };

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/

Block::MF_rngd_map & Block::methods_rngd_factory( void )
{
 static OwningMethodsFactory< MF_rngd_map > f;
 return( f );
 }

Block::MF_sbst_map & Block::methods_sbst_factory( void )
{
 static OwningMethodsFactory< MF_sbst_map > f;
 return( f );
 }

Block::MF_sp_dbl_rngd_map & Block::methods_sp_dbl_rngd_factory( void )
{
 static OwningMethodsFactory< MF_sp_dbl_rngd_map > f;
 return( f );
 }

Block::MF_sp_int_rngd_map & Block::methods_sp_int_rngd_factory( void )
{
 static OwningMethodsFactory< MF_sp_int_rngd_map > f;
 return( f );
 }

Block::MF_sp_dbl_sbst_map & Block::methods_sp_dbl_sbst_factory( void )
{
 static OwningMethodsFactory< MF_sp_dbl_sbst_map > f;
 return( f );
 }

Block::MF_sp_int_sbst_map & Block::methods_sp_int_sbst_factory( void )
{
 static OwningMethodsFactory< MF_sp_int_sbst_map > f;
 return( f );
 }

Block::MF_sp_dbl2_rngd_map & Block::methods_sp_dbl2_rngd_factory( void )
{
 static OwningMethodsFactory< MF_sp_dbl2_rngd_map > f;
 return( f );
 }

Block::MF_sp_dbl2_sbst_map & Block::methods_sp_dbl2_sbst_factory( void )
{
 static OwningMethodsFactory< MF_sp_dbl2_sbst_map > f;
 return( f );
 }

Block::MF_qry_dbl_rngd_map & Block::queries_dbl_rngd_factory( void )
{
 static OwningMethodsFactory< MF_qry_dbl_rngd_map > f;
 return( f );
 }

Block::MF_qry_dbl_sbst_map & Block::queries_dbl_sbst_factory( void )
{
 static OwningMethodsFactory< MF_qry_dbl_sbst_map > f;
 return( f );
 }

Block::MF_qry_int_rngd_map & Block::queries_int_rngd_factory( void )
{
 static OwningMethodsFactory< MF_qry_int_rngd_map > f;
 return( f );
 }

Block::MF_qry_int_sbst_map & Block::queries_int_sbst_factory( void )
{
 static OwningMethodsFactory< MF_qry_int_sbst_map > f;
 return( f );
 }

Block::MF_qry_dbl2_rngd_map & Block::queries_dbl2_rngd_factory( void )
{
 static OwningMethodsFactory< MF_qry_dbl2_rngd_map > f;
 return( f );
 }

Block::MF_qry_dbl2_sbst_map & Block::queries_dbl2_sbst_factory( void )
{
 static OwningMethodsFactory< MF_qry_dbl2_sbst_map > f;
 return( f );
 }

Block::MF_dbl_map & Block::methods_dbl_factory( void )
{
 static OwningMethodsFactory< MF_dbl_map > f;
 return( f );
 }

Block::MF_dbl2_map & Block::methods_dbl2_factory( void )
{
 static OwningMethodsFactory< MF_dbl2_map > f;
 return( f );
 }

Block::MF_qry_dbl_map & Block::queries_dbl_factory( void )
{
 static OwningMethodsFactory< MF_qry_dbl_map > f;
 return( f );
 }

Block::MF_qry_dbl2_map & Block::queries_dbl2_factory( void )
{
 static OwningMethodsFactory< MF_qry_dbl2_map > f;
 return( f );
 }

/*--------------------------------------------------------------------------*/

// the prefix, set and read from any thread [see FilenamePrefix]

static FilenamePrefix & block_filename_prefix( void )
{
 static FilenamePrefix prefix;
 return( prefix );
 }

void Block::set_filename_prefix( std::string && prefix )
{
 block_filename_prefix().set( std::move( prefix ) );
 }

const std::string & Block::get_filename_prefix( void )
{
 return( block_filename_prefix().get() );
 }

/*--------------------------------------------------------------------------*/
/*------------------- METHODS FOR KEEPING THE GROUPS -----------------------*/
/*--------------------------------------------------------------------------*/
/*-------------------------- PRIVATE METHODS -------------------------------*/
/*--------------------------------------------------------------------------*/

void Block::remove_constraint_from_variables( Constraint * constraint )
{
 for( Constraint::Index i = 0 ; i < constraint->get_num_active_var() ; )
  constraint->get_active_var( i++ )->remove_active( constraint );

 constraint->set_Group( nullptr );
 }

/*--------------------------------------------------------------------------*/

void Block::remove_variable_from_stuff( Variable * const variable ,
                                        int issueindMod )
{
 // removing the Variable from a stuff takes that stuff out of the active
 // list of the Variable, which is the list being walked: the position only
 // moves on when the stuff has stayed in it
 for( Variable::Index i = 0 ; i < variable->get_num_active() ; ) {
  const auto n = variable->get_num_active();
  auto si = variable->get_active( i );
  auto ivar = si->is_active( variable );
  if( ivar >= si->get_num_active_var() )
   throw( std::logic_error( "inconsistency between active lists" ) );

  si->remove_variable( ivar , issueindMod );
  if( variable->get_num_active() == n )
   ++i;
  }

 variable->set_Group( nullptr );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- METHODS of BlockConfig -------------------------*/
/*--------------------------------------------------------------------------*/

BlockConfig::BlockConfig( const BlockConfig & old ) : BlockConfig()
{
 f_diff = old.f_diff;
 clone_sub_Configuration( old );
 }

/*--------------------------------------------------------------------------*/

BlockConfig::BlockConfig( BlockConfig && old ) : BlockConfig()
{
 f_diff = old.f_diff;
 f_structure_Configuration = old.f_structure_Configuration;
 old.f_structure_Configuration = nullptr;

 f_static_constraints_Configuration = old.f_static_constraints_Configuration;
 old.f_static_constraints_Configuration = nullptr;

 f_dynamic_constraints_Configuration =
  old.f_dynamic_constraints_Configuration;
 old.f_dynamic_constraints_Configuration = nullptr;

 f_static_variables_Configuration = old.f_static_variables_Configuration;
 old.f_static_variables_Configuration = nullptr;

 f_dynamic_variables_Configuration = old.f_dynamic_variables_Configuration;
 old.f_dynamic_variables_Configuration = nullptr;

 f_objective_Configuration = old.f_objective_Configuration;
 old.f_objective_Configuration = nullptr;

 f_is_feasible_Configuration = old.f_is_feasible_Configuration;
 old.f_is_feasible_Configuration = nullptr;

 f_is_optimal_Configuration = old.f_is_optimal_Configuration;
 old.f_is_optimal_Configuration = nullptr;

 f_solution_Configuration = old.f_solution_Configuration;
 old.f_solution_Configuration = nullptr;

 f_extra_Configuration = old.f_extra_Configuration;
 old.f_extra_Configuration = nullptr;
 }

/*--------------------------------------------------------------------------*/

void BlockConfig::get( Block * block )
{
 // clear this BlockConfig
 delete_sub_Configuration();

 if( ! block )
  return;

 if( auto block_config = block->get_BlockConfig() ) {
  set_diff( block_config->is_diff() );
  // clone the Configuration from Block
  clone_sub_Configuration( *block_config );
  }
 }  // end( BlockConfig::get )

/*--------------------------------------------------------------------------*/

void BlockConfig::serialize( netCDF::NcFile & f , int type ) const
{
 if( type != eProbFile ) {
  Configuration::serialize( f , type );
  return;
  }

 auto cg = add_Prob_group( f , "BlockConfig" );
 serialize( cg );

 }  // end( BlockConfig::serialize( file ) )

/*--------------------------------------------------------------------------*/

/// print one slot of a BlockConfig as BlockConfig::load() reads it

static void print_slot( std::ostream & output , const Configuration * config ,
			const char * name )
{
 if( config )
  output << config->classname() << " " << *config;
 else
  output << "*";
 output << "  # " << name << std::endl;
 }

/*--------------------------------------------------------------------------*/

void BlockConfig::print( std::ostream & output ) const
{
 // the format that load() reads, each slot on a line with its name as a
 // comment, a '*' for the empty ones
 output << f_diff << " " << f_txt_version
	<< "  # differential, version of the format" << std::endl;
 print_slot( output , f_structure_Configuration , "structure" );
 print_slot( output , f_static_constraints_Configuration ,
	     "static constraints" );
 print_slot( output , f_dynamic_constraints_Configuration ,
	     "dynamic constraints" );
 print_slot( output , f_static_variables_Configuration ,
	     "static variables" );
 print_slot( output , f_dynamic_variables_Configuration ,
	     "dynamic variables" );
 print_slot( output , f_objective_Configuration , "objective" );
 print_slot( output , f_is_feasible_Configuration , "is_feasible" );
 print_slot( output , f_is_optimal_Configuration , "is_optimal" );
 print_slot( output , f_solution_Configuration , "solution" );
 print_slot( output , f_extra_Configuration , "extra" );

 }  // end( BlockConfig::print )

/*--------------------------------------------------------------------------*/

void BlockConfig::load( std::istream & input )
{
 if( ! empty() )
  clear();

 input >> eatcomments;
 if( input.eof() )
  return;

 input >> f_diff;
 if( input.fail() )
  throw( std::invalid_argument( "BlockConfig::load: stream read error" ) );

 /* The version of the format, which a file written for the previous one does
  * not have: there the next token is the first Configuration, hence a name or
  * a '*' and never a number, so the failure to read one is what tells the two
  * apart. The check is here, and not left to the slots being read shifted by
  * one, because a silently misread BlockConfig is a nightmare to debug. */
 unsigned int version = 0;
 input >> eatcomments >> version;
 if( input.fail() )
  throw( std::invalid_argument( "BlockConfig::load: this is a BlockConfig in "
                                "the old format, which had no version number "
                                "after the differential flag; the structure "
                                "Configuration is now the first one, see "
                                "BlockConfig" ) );

 if( version != f_txt_version )
  throw( std::invalid_argument( "BlockConfig::load: unsupported format "
                                "version " + std::to_string( version ) ) );

 input >> eatcomments;
 if( input.eof() )
  return;

 f_structure_Configuration = Configuration::deserialize( input );
 input >> eatcomments;
 if( input.eof() )
  return;

 f_static_constraints_Configuration = Configuration::deserialize( input );
 input >> eatcomments;
 if( input.eof() )
  return;

 f_dynamic_constraints_Configuration = Configuration::deserialize( input );
 input >> eatcomments;
 if( input.eof() )
  return;

 f_static_variables_Configuration = Configuration::deserialize( input );
 input >> eatcomments;
 if( input.eof() )
  return;

 f_dynamic_variables_Configuration = Configuration::deserialize( input );
 input >> eatcomments;
 if( input.eof() )
  return;

 f_objective_Configuration = Configuration::deserialize( input );
 input >> eatcomments;
 if( input.eof() )
  return;

 f_is_feasible_Configuration = Configuration::deserialize( input );
 input >> eatcomments;
 if( input.eof() )
  return;

 f_is_optimal_Configuration = Configuration::deserialize( input );
 input >> eatcomments;
 if( input.eof() )
  return;

 f_solution_Configuration = Configuration::deserialize( input );
 input >> eatcomments;
 if( input.eof() )
  return;

 f_extra_Configuration = Configuration::deserialize( input );

 }  // end( BlockConfig::load )

/*--------------------------------------------------------------------------*/

void BlockConfig::merge_overrides( std::istream & input )
{
 static const std::string sre(
                    "BlockConfig::merge_overrides: stream read error" );

 // an empty body at the end of the stream changes nothing, as for the
 // meta-configuration
 input >> eatcomments;
 if( input.eof() )
  return;

 long k = 0;
 input >> k;
 if( input.fail() || ( k < 0 ) )
  throw( std::invalid_argument( sre ) );

 while( k-- ) {
  std::string name;
  input >> eatcomments >> name;
  if( input.fail() )
   throw( std::invalid_argument( sre ) );

  Configuration * BlockConfig::* slot;
  if( name == "structure" )
   slot = & BlockConfig::f_structure_Configuration;
  else if( name == "static_constraints" )
   slot = & BlockConfig::f_static_constraints_Configuration;
  else if( name == "dynamic_constraints" )
   slot = & BlockConfig::f_dynamic_constraints_Configuration;
  else if( name == "static_variables" )
   slot = & BlockConfig::f_static_variables_Configuration;
  else if( name == "dynamic_variables" )
   slot = & BlockConfig::f_dynamic_variables_Configuration;
  else if( name == "objective" )
   slot = & BlockConfig::f_objective_Configuration;
  else if( name == "is_feasible" )
   slot = & BlockConfig::f_is_feasible_Configuration;
  else if( name == "is_optimal" )
   slot = & BlockConfig::f_is_optimal_Configuration;
  else if( name == "solution" )
   slot = & BlockConfig::f_solution_Configuration;
  else if( name == "extra" )
   slot = & BlockConfig::f_extra_Configuration;
  else
   throw( std::invalid_argument( "BlockConfig::merge_overrides: unknown "
                                 "slot " + name ) );

  // a slot without its Configuration is a truncated body, not a nullptr
  input >> eatcomments;
  if( input.eof() )
   throw( std::invalid_argument( "BlockConfig::merge_overrides: slot " +
                                 name + " without its Configuration" ) );

  auto cfg = Configuration::deserialize( input );
  delete ( this->*slot );
  this->*slot = cfg;
  }
 }  // end( BlockConfig::merge_overrides )

/*--------------------------------------------------------------------------*/

void BlockConfig::serialize( netCDF::NcGroup & group ) const
{
 Configuration::serialize( group );

 group.putAtt( "diff", netCDF::NcInt() , int( f_diff ) );

 if( f_structure_Configuration ) {
  auto cg = group.addGroup( "structure" );
  f_structure_Configuration->serialize( cg );
  }

 if( f_static_constraints_Configuration ) {
  auto cg = group.addGroup( "static_constraints" );
  f_static_constraints_Configuration->serialize( cg );
  }

 if( f_dynamic_constraints_Configuration ) {
  auto cg = group.addGroup( "dynamic_constraints" );
  f_dynamic_constraints_Configuration->serialize( cg );
  }

 if( f_static_variables_Configuration ) {
  auto cg = group.addGroup( "static_variables" );
  f_static_variables_Configuration->serialize( cg );
  }

 if( f_dynamic_variables_Configuration ) {
  auto cg = group.addGroup( "dynamic_variables" );
  f_dynamic_variables_Configuration->serialize( cg );
  }

 if( f_objective_Configuration ) {
  auto cg = group.addGroup( "objective" );
  f_objective_Configuration->serialize( cg );
  }

 if( f_is_feasible_Configuration ) {
  auto cg = group.addGroup( "is_feasible" );
  f_is_feasible_Configuration->serialize( cg );
  }

 if( f_is_optimal_Configuration ) {
  auto cg = group.addGroup( "is_optimal" );
  f_is_optimal_Configuration->serialize( cg );
  }

 if( f_solution_Configuration ) {
  auto cg = group.addGroup( "solution" );
  f_solution_Configuration->serialize( cg );
  }

 if( f_extra_Configuration ) {
  auto cg = group.addGroup( "extra" );
  f_extra_Configuration->serialize( cg );
  }
 }  // end( BlockConfig::serialize( group ) )

/*--------------------------------------------------------------------------*/

void BlockConfig::deserialize( const netCDF::NcGroup & group )
{
 if( ! empty() )
  throw( std::logic_error( "deserializing a non-empty BlockConfig" ) );

 netCDF::NcGroupAtt diff = group.getAtt( "diff" );
 if( diff.isNull() )
  f_diff = true;
 else {
  int diffint;
  diff.getValues( &diffint );
  f_diff = ( diffint > 0 );
 }

 auto cg = group.getGroup( "structure" );
 f_structure_Configuration = new_Configuration( cg );

 cg = group.getGroup( "static_constraints" );
 f_static_constraints_Configuration = new_Configuration( cg );

 cg = group.getGroup( "dynamic_constraints" );
 f_dynamic_constraints_Configuration = new_Configuration( cg );

 cg = group.getGroup( "static_variables" );
 f_static_variables_Configuration = new_Configuration( cg );

 cg = group.getGroup( "dynamic_variables" );
 f_dynamic_variables_Configuration = new_Configuration( cg );

 cg = group.getGroup( "objective" );
 f_objective_Configuration = new_Configuration( cg );

 cg = group.getGroup( "is_feasible" );
 f_is_feasible_Configuration = new_Configuration( cg );

 cg = group.getGroup( "is_optimal" );
 f_is_optimal_Configuration = new_Configuration( cg );

 cg = group.getGroup( "solution" );
 f_solution_Configuration = new_Configuration( cg );

 cg = group.getGroup( "extra" );
 f_extra_Configuration = new_Configuration( cg );

 }  // end( BlockConfig::deserialize( group ) )

/*--------------------------------------------------------------------------*/
/*-------------------- THE R3 Block EVERY Block HAS ------------------------*/
/*--------------------------------------------------------------------------*/

/* An AbstractBlock that has mirrored this Block is a R3 Block of it that this
 * Block has not had to write a line for: the mirror holds the map between the
 * two, hence it is the mirror that does the mapping, in either direction [see
 * AbstractBlock::mirror()]. */

static AbstractBlock * as_mirror( Block * blck , Block * R3B )
{
 auto ab = dynamic_cast< AbstractBlock * >( R3B );
 return( ( ab && ( ab->get_mirrored() == blck ) ) ? ab : nullptr );
 }

/*--------------------------------------------------------------------------*/

void Block::map_back_solution( Block * R3B , Configuration * r3bc ,
                               Configuration * solc )
{
 if( auto ab = as_mirror( this , R3B ) ) {
  ab->mirror_write();
  return;
  }

 throw( std::invalid_argument( "R3 Block type not supported" ) );
 }

/*--------------------------------------------------------------------------*/

void Block::map_forward_solution( Block * R3B , Configuration * r3bc ,
                                  Configuration * solc )
{
 if( auto ab = as_mirror( this , R3B ) ) {
  ab->mirror_read();
  return;
  }

 throw( std::invalid_argument( "R3 Block type not supported" ) );
 }

/*--------------------------------------------------------------------------*/

bool Block::map_forward_Modification( Block * R3B , c_p_Mod mod ,
                                      Configuration * r3bc ,
                                      ModParam issuePMod , ModParam issueAMod )
{
 /* The mirror is asked first, and whatever Block of the subtree the
  * Modification comes from: the map it holds covers the whole of it. */

 if( auto ab = as_mirror( this , R3B ) )
  return( ab->mirror_forward_Modification( mod , issueAMod ) );

 if( mod->get_Block() == this )
  return( false );

 auto i = get_nested_Block_index( mod->get_Block() );
 if( ( i >= get_number_nested_Blocks() ) ||
     ( i >= R3B->get_number_nested_Blocks() ) )
  return( false );

 auto cv = dynamic_cast< SimpleConfiguration< std::vector< Configuration * > >
                         * >( r3bc );

 return( mod->get_Block()->map_forward_Modification(
          R3B->get_nested_Block( i ) , mod ,
          ( cv && ( cv->f_value.size() > i ) ) ? cv->f_value[ i ] : nullptr ,
          issuePMod , issueAMod ) );
 }

/*--------------------------------------------------------------------------*/
/*------------------------ End File Block.cpp ------------------------------*/
/*--------------------------------------------------------------------------*/
