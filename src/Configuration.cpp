/*--------------------------------------------------------------------------*/
/*------------------------ File Configuration.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the Configuration class.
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

#include <filesystem>
#include <memory>

#include "Configuration.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*----------------------------- STATIC MEMBERS -----------------------------*/
/*--------------------------------------------------------------------------*/

// register various versions of SimpleConfiguration<> to the factory

SMSpp_insert_in_factory_cpp_0_t( SimpleConfiguration< int > );

SMSpp_insert_in_factory_cpp_0_t( SimpleConfiguration< double > );

SMSpp_insert_in_factory_cpp_0_t(
                             SimpleConfiguration< std::pair< int , int > > );

SMSpp_insert_in_factory_cpp_0_t(
                       SimpleConfiguration< std::pair< double , double > > );

SMSpp_insert_in_factory_cpp_0_t(
                          SimpleConfiguration< std::pair< int , double > > );

SMSpp_insert_in_factory_cpp_0_t(
                          SimpleConfiguration< std::pair< double , int > > );

SMSpp_insert_in_factory_cpp_0_t(
                 SimpleConfiguration< std::pair< int , Configuration * > > );

SMSpp_insert_in_factory_cpp_0_t(
              SimpleConfiguration< std::pair< double , Configuration * > > );

SMSpp_insert_in_factory_cpp_0_t(
	 SimpleConfiguration< std::pair< std::string , Configuration * > > );

SMSpp_insert_in_factory_cpp_0_t( SimpleConfiguration< std::vector< int > > );

SMSpp_insert_in_factory_cpp_0_t(
			      SimpleConfiguration< std::vector< double > > );

SMSpp_insert_in_factory_cpp_0_t(
     SimpleConfiguration< std::pair< Configuration * , Configuration * > > );

SMSpp_insert_in_factory_cpp_0_t(
                     SimpleConfiguration< std::vector< Configuration * > > );

SMSpp_insert_in_factory_cpp_0_t(
              SimpleConfiguration< std::vector< std::pair< int , int > > > );

SMSpp_insert_in_factory_cpp_0_t(
  SimpleConfiguration< std::vector< std::pair< int , Configuration * > > > );

SMSpp_insert_in_factory_cpp_0_t(
          SimpleConfiguration< std::map< std::string , Configuration * > > );

/*--------------------------------------------------------------------------*/
/*------------------------------- FUNCTIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

// prepend the executable-wide filename prefix to the given filename; an
// absolute filename identifies the file on its own, hence it is returned
// unchanged

static std::string apply_prefix( const std::string & filename )
{
 if( Configuration::get_filename_prefix().empty() ||
     std::filesystem::path( filename ).is_absolute() )
  return( filename );

 return( Configuration::get_filename_prefix() + filename );
 }

/*--------------------------------------------------------------------------*/
/*------------------------- METHODS of Configuration -----------------------*/
/*--------------------------------------------------------------------------*/

Configuration * Configuration::deserialize( const std::string & filename )
{
 try {
  if( ( filename.size() > 4 ) &&
      ( ! filename.compare( filename.size() - 4 , 4 , ".txt" ) ) ) {
   auto fn = apply_prefix( filename );
   std::ifstream f( fn , std::fstream::in );
   if( ! f.is_open() ) {
    std::cerr << "Error: cannot open text file " << fn << std::endl;
    return( nullptr );
    }
   return( Configuration::deserialize( f ) );
   }
  else {
   int idx = 0;
   std::string fn = apply_prefix( filename );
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
   netCDF::NcFile f( fn.c_str() , netCDF::NcFile::read );
   return( Configuration::deserialize( f , idx ) );
   }
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what() << " in deserialize" << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in deserialize" << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in deserialize" << std::endl;
  }

 return( nullptr );

 }  // end( Configuration::deserialize( const std::string ) )

/*--------------------------------------------------------------------------*/

Configuration * Configuration::deserialize( const netCDF::NcFile & f ,
					    int idx )
{
 try {
  auto gtype = f.getAtt( "SMS++_file_type" );
  if( gtype.isNull() )
   return( nullptr );

  int type;
  gtype.getValues( & type );

  if( ( type != eProbFile ) && ( type != eConfigFile ) )
   return( nullptr );

  netCDF::NcGroup cg;
  if( type == eProbFile ) {
   if( idx >= 0 )
    cg = get_Prob_group( f , idx , "BlockConfig" , "BlockConfig" );
   else
    cg = get_Prob_group( f , - ( idx + 1 ) , "BlockSolver" ,
			 "SolverConfig" );
   }
  else
   cg = f.getGroup( "Config_" + std::to_string( idx ) );

  return( new_Configuration( cg ) );
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what() << " in deserialize" << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in deserialize" << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in deserialize" << std::endl;
  }

 return( nullptr );

 }  // end( Configuration::deserialize( netCDF::NcFile ) )

/*--------------------------------------------------------------------------*/

Configuration * Configuration::new_Configuration(
					     const netCDF::NcGroup & group )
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

   return( deserialize( tmp ) );
   }

  gtype.getValues( tmp );
  std::unique_ptr< Configuration > result( new_Configuration( tmp ) );
  result->deserialize( group );
  return( result.release() );
  }
 catch( netCDF::exceptions::NcException & e ) {
  std::cerr << "netCDF error " << e.what() << " in deserialize" << std::endl;
  }
 catch( std::exception & e ) {
  std::cerr << "error " << e.what() << " in deserialize" << std::endl;
  }
 catch( ... ) {
  std::cerr << "unknown error in deserialize" << std::endl;
  }

 return( nullptr );

 }  // end( Configuration::new_Configuration( netCDF::NcGroup ) )

/*--------------------------------------------------------------------------*/

Configuration * Configuration::deserialize( std::istream & input )
{
 input >> eatcomments;
 if( input.eof() )
  return( nullptr );

 static std::string sre( "Configuration::deserialize: stream read error" );

 if( input.fail() )
  throw( std::invalid_argument( sre ) );

 std::string tmp;
 if( input.peek() == input.widen( '*' ) ) {
  input.get();

  if( input.fail() )
   throw( std::invalid_argument( sre ) );

  // '*' followed by whitespace, or by the end of the stream, is nullptr
  const auto next = input.peek();
  if( ( next == std::istream::traits_type::eof() ) ||
      std::isspace( next ) )
   return( nullptr );

  input >> tmp;
  if( input.fail() )
    throw( std::invalid_argument( sre ) );

  auto cfg = Configuration::deserialize( tmp );

  // a '+' after the file makes it the base of a differential override:
  // the body that follows says only what differs from the file, and the
  // merge_overrides() of the Configuration read out of the file applies it
  input >> eatcomments;
  if( ( ! input.eof() ) && ( ! input.fail() ) &&
      ( input.peek() == input.widen( '+' ) ) ) {
   input.get();  // consume '+'
   if( ! cfg )
    throw( std::invalid_argument(
     "Configuration::deserialize: the differential override + follows a "
     "file that gives no Configuration" ) );
   try {
    cfg->merge_overrides( input );
    }
   catch( ... ) {
    delete cfg;
    throw;
    }
   }

  return( cfg );
  }
 else {
  input >> tmp;
  if( input.fail() )
    throw( std::invalid_argument( sre ) );

  auto cfg = Configuration::new_Configuration( tmp );
  try {
   input >> *cfg;
   }
  catch( ... ) {
   delete cfg;
   throw;
   }
  return( cfg );
  }
 }  // end( Configuration::deserialize( std::istream ) )

/*--------------------------------------------------------------------------*/

Configuration::ConfigurationFactoryMap & Configuration::f_factory( void ) {
 static ConfigurationFactoryMap s_factory;
 return( s_factory );
 }

/*--------------------------------------------------------------------------*/

netCDF::NcGroup Configuration::add_Prob_group( netCDF::NcFile & f ,
					       const std::string & name )
{
 const auto n = f.getGroupCount();
 if( n ) {
  auto pg = f.getGroup( "Prob_" + std::to_string( n - 1 ) );
  if( ( ! pg.isNull() ) && pg.getGroup( name ).isNull() )
   return( pg.addGroup( name ) );
  }

 return( f.addGroup( "Prob_" + std::to_string( n ) ).addGroup( name ) );
 }

/*--------------------------------------------------------------------------*/

netCDF::NcGroup Configuration::get_Prob_group( const netCDF::NcFile & f ,
					       unsigned int idx ,
					       const std::string & name ,
					       const std::string & alt_name )
{
 auto pg = f.getGroup( "Prob_" + std::to_string( idx ) );
 if( ! pg.isNull() ) {
  auto g = pg.getGroup( name );
  if( ! g.isNull() )
   return( g );
  }

 auto cg = f.getGroup( "Config_" + std::to_string( idx ) );
 if( ! cg.isNull() )
  return( cg.getGroup( alt_name ) );

 return( netCDF::NcGroup() );
 }

/*--------------------------------------------------------------------------*/
/*--------------------- Methods of SimpleConfiguration ---------------------*/
/*--------------------------------------------------------------------------*/
// these are the variants of serialize() and deserialize() for all the
// "basic" versions of SimpleConfiguration

/*--------------------------------------------------------------------------*/
// std::pair< int , Configuration * >

template<>
SimpleConfiguration< std::pair< int , Configuration * > > *
 SimpleConfiguration< std::pair< int , Configuration * > >::clone( void )
 const {
 auto sc = new SimpleConfiguration< std::pair< int , Configuration * > >();
 sc->f_value.first = f_value.first;
 sc->f_value.second = f_value.second ? f_value.second->clone() : nullptr;

 return( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< int , Configuration * >
                          >::guts_of_destructor( void )
{
 delete f_value.second;
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< int , Configuration * >
			  >::serialize( netCDF::NcGroup & group ) const
{
 Configuration::serialize( group );
 SMSpp_di_unipi_it::serialize( group , f_value.first , "value_f" );
 if( f_value.second ) {
  auto cg = group.addGroup( "value_s" );
  f_value.second->serialize( cg );
  }
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< int , Configuration * >
			  >::deserialize( const netCDF::NcGroup & group )
{
 Configuration::deserialize( group );
 SMSpp_di_unipi_it::deserialize( group , f_value.first , "value_f" , false );
 delete f_value.second;
 auto sc = group.getGroup( "value_s" );
 f_value.second = new_Configuration( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< int , Configuration * >
			  >::clear( void )
{
 if( f_value.second )
  f_value.second->clear();
 }

/*--------------------------------------------------------------------------*/
// std::pair< double , Configuration * >

template<>
SimpleConfiguration< std::pair< double , Configuration * > > *
 SimpleConfiguration< std::pair< double , Configuration * > >::clone( void )
 const {
 auto sc = new SimpleConfiguration< std::pair< double , Configuration * > >();
 sc->f_value.first = f_value.first;
 sc->f_value.second = f_value.second ? f_value.second->clone() : nullptr;

 return( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< double , Configuration * >
                          >::guts_of_destructor( void )
{
 delete f_value.second;
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< double , Configuration * >
			  >::serialize( netCDF::NcGroup & group ) const
{
 Configuration::serialize( group );
 SMSpp_di_unipi_it::serialize( group , f_value.first , "value_f" );
 if( f_value.second ) {
  auto cg = group.addGroup( "value_s" );
  f_value.second->serialize( cg );
  }
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< double , Configuration * >
			  >::deserialize( const netCDF::NcGroup & group )
{
 Configuration::deserialize( group );
 SMSpp_di_unipi_it::deserialize( group , f_value.first , "value_f" , false );
 delete f_value.second;
 auto sc = group.getGroup( "value_s" );
 f_value.second = new_Configuration( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< double , Configuration * >
			  >::clear( void )
{
 if( f_value.second )
  f_value.second->clear();
 }

/*--------------------------------------------------------------------------*/
// std::pair< std::string , Configuration * >

template<>
SimpleConfiguration< std::pair< std::string , Configuration * > > *
 SimpleConfiguration< std::pair< std::string , Configuration * >
		      >::clone( void )
 const {
 auto sc = new SimpleConfiguration< std::pair< std::string ,
					       Configuration * > >();
 sc->f_value.first = f_value.first;
 sc->f_value.second = f_value.second ? f_value.second->clone() : nullptr;

 return( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< std::string , Configuration * >
                          >::guts_of_destructor( void )
{
 delete f_value.second;
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< std::string , Configuration * >
			  >::serialize( netCDF::NcGroup & group ) const
{
 Configuration::serialize( group );
 SMSpp_di_unipi_it::serialize( group , f_value.first , "value_f" );
 if( f_value.second ) {
  auto cg = group.addGroup( "value_s" );
  f_value.second->serialize( cg );
  }
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< std::string , Configuration * >
			  >::deserialize( const netCDF::NcGroup & group )
{
 Configuration::deserialize( group );
 SMSpp_di_unipi_it::deserialize( group , f_value.first , "value_f" , false );
 delete f_value.second;
 auto sc = group.getGroup( "value_s" );
 f_value.second = new_Configuration( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< std::string , Configuration * >
			  >::clear( void )
{
 if( f_value.second )
  f_value.second->clear();
 }

/*--------------------------------------------------------------------------*/
// std::pair< Configuration * , Configuration * >

template<>
SimpleConfiguration< std::pair< Configuration * , Configuration * > > *
 SimpleConfiguration< std::pair< Configuration * , Configuration * >
		      >::clone( void ) const
{
 auto sc = new SimpleConfiguration<
                          std::pair< Configuration * , Configuration * > >();
 sc->f_value.first = f_value.first ? f_value.first->clone() : nullptr;
 sc->f_value.second = f_value.second ? f_value.second->clone() : nullptr;

 return( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< Configuration * , Configuration * >
                          >::guts_of_destructor( void )
{
 delete f_value.second;
 delete f_value.first;
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< Configuration * , Configuration * >
			  >::serialize( netCDF::NcGroup & group ) const
{
 Configuration::serialize( group );
 if( f_value.first ) {
  auto cg = group.addGroup( "value_f" );
  f_value.first->serialize( cg );
  }
 if( f_value.second ) {
  auto cg = group.addGroup( "value_s" );
  f_value.second->serialize( cg );
  }
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< Configuration * , Configuration * >
			  >::deserialize( const netCDF::NcGroup & group )
{
 Configuration::deserialize( group );
 delete f_value.second;
 delete f_value.first;
 auto sc = group.getGroup( "value_f" );
 f_value.first = new_Configuration( sc );
 sc = group.getGroup( "value_s" );
 f_value.second = new_Configuration( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::pair< Configuration * , Configuration * >
			  >::clear( void )
{
 if( f_value.first )
  f_value.first->clear();
 if( f_value.second )
  f_value.second->clear();
 }

/*--------------------------------------------------------------------------*/
// std::vector< Configuration * >

template<>
SimpleConfiguration< std::vector< Configuration * > > *
 SimpleConfiguration< std::vector< Configuration * > >::clone( void ) const
{
 auto sc = new SimpleConfiguration< std::vector< Configuration * > >();

 sc->f_value.resize( f_value.size() );
 auto it = sc->f_value.begin();
 for( auto c : f_value )
  if( c )
   *(it++) = c->clone();
  else
   *(it++) = nullptr;

 return( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::vector< Configuration * >
                          >::guts_of_destructor( void )
{
 for( auto rit = f_value.rbegin() ; rit != f_value.rend() ; ++rit )
  delete *rit;
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
inline SimpleConfiguration< std::vector< Configuration * >
 >::~SimpleConfiguration() {
 for( auto rit = f_value.rbegin() ; rit != f_value.rend() ; ++rit )
  delete *rit;
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::vector< Configuration * > >::clear( void )
{
 for( auto c : f_value )
  if( c )
   c->clear();
 }

/*--------------------------------------------------------------------------*/
// std::vector< std::pair< int , Configuration * > >

template<>
SimpleConfiguration< std::vector< std::pair< int , Configuration * > > > *
 SimpleConfiguration< std::vector< std::pair< int , Configuration * > >
		      >::clone( void ) const
{
 auto sc = new SimpleConfiguration<
                       std::vector< std::pair< int , Configuration * > > >();

 sc->f_value.resize( f_value.size() );
 auto it = sc->f_value.begin();
 for( auto & [ i , c ] : f_value ) {
  (*it).second = c ? c->clone() : nullptr;
  (*(it++)).first = i;
  }
 return( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::vector< std::pair< int , Configuration * > >
                          >::guts_of_destructor( void )
{
 for( auto rit = f_value.rbegin() ; rit != f_value.rend() ; ++rit )
  delete rit->second;
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::vector< std::pair< int , Configuration * > >
			  >::serialize( netCDF::NcGroup & group ) const
{
 Configuration::serialize( group );
 if( f_value.empty() )
  return;

 std::vector< int > tmp( f_value.size() );
 for( size_t i = 0 ; i < f_value.size() ; ++i )
  tmp[ i ] = f_value[ i ].first;

 auto sz = group.addDim( "size" , f_value.size() );
 ::serialize( group , "first_vals" , netCDF::NcInt() , sz , tmp );

 for( size_t i = 0 ; i < f_value.size() ; ++i )
  if( f_value[ i ].second ) {
   auto gi = group.addGroup( "Config_" + std::to_string( i ) );
   f_value[ i ].second->serialize( gi );
   }
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::vector< std::pair< int , Configuration * > >
			  >::deserialize( const netCDF::NcGroup & group )
{
 Configuration::deserialize( group );
 for( auto el : f_value )
  delete el.second;
 auto dim = group.getDim( "size" );
 if( dim.isNull() ) {
  f_value.clear();
  return;
  }

 auto sz = dim.getSize();
 if( ! sz )
  return;

 std::vector< int > tmp( sz );
 ::deserialize( group , "first_vals" , sz , tmp , false );
 
 f_value.resize( sz );
 for( size_t i = 0 ; i < f_value.size() ; ++i ) {
  f_value[ i ].first = tmp[ i ];
  auto sc = group.getGroup( "Config_" + std::to_string( i ) );
  f_value[ i ].second = new_Configuration( sc );
  }
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::vector< std::pair< int , Configuration * > >
			  >::clear( void )
{
 for( auto el : f_value )
  if( el.second )
   el.second->clear();
 }

/*--------------------------------------------------------------------------*/
// std::map< std::string , Configuration * >

template<>
SimpleConfiguration< std::map< std::string , Configuration * > > *
 SimpleConfiguration< std::map< std::string , Configuration * >
		      >::clone( void ) const
{
 auto sc = new SimpleConfiguration( *this );

 for( auto & [ key , val ] : sc->f_value )
  if( val )
   val = val->clone();

 return( sc );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::map< std::string , Configuration * >
                          >::guts_of_destructor( void )
{
 for( auto & [ key , val ] : f_value )
  delete val;
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::map< std::string , Configuration * >
			  >::serialize( netCDF::NcGroup & group ) const
{
 Configuration::serialize( group );
 if( f_value.empty() )
  return;

 auto sz = group.addDim( "size" , f_value.size() );

 std::vector< std::string > tmp( f_value.size() );

 size_t i = 0;
 for( auto it = f_value.begin() ; it != f_value.end() ; ++it , ++i ) {
  tmp[ i ] = it->first;
  if( it->second ) {
   auto gi = group.addGroup( "Config_" + std::to_string( i ) );
   it->second->serialize( gi );
   }
  }

 // a netCDF NcString variable is backed by variable-length strings, so
 // putVar() expects an array of C-strings (char **): passing the std::string
 // objects directly (tmp.data()) would make the netCDF/HDF5 layer read their
 // internal representation as char * and crash. Build the array of C-string
 // pointers explicitly.
 std::vector< const char * > tmp_cstr( tmp.size() );
 for( size_t k = 0 ; k < tmp.size() ; ++k )
  tmp_cstr[ k ] = tmp[ k ].c_str();

 std::vector< size_t > startp = { 0 };
 std::vector< size_t > countp = { f_value.size() };
 ( group.addVar( "keys" , netCDF::NcString() , sz )
   ).putVar( startp , countp , tmp_cstr.data() );
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::map< std::string , Configuration * >
			  >::deserialize( const netCDF::NcGroup & group )
{
 Configuration::deserialize( group );
 for( auto & [ key , val ] : f_value )
  delete val;
 f_value.clear();

 auto dim = group.getDim( "size" );
 if( dim.isNull() )
  return;

 size_t sz = dim.getSize();
 if( ! sz )
  return;

 std::vector< std::string > tmp;
 SMSpp_di_unipi_it::deserialize( group , "keys" , sz , tmp , false );

 for( size_t i = 0 ; i < sz ; ++i ) {
  auto sc = group.getGroup( "Config_" + std::to_string( i ) );
  f_value[ tmp[ i ] ] = new_Configuration( sc );
  }
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::map< std::string , Configuration * >
			  >::clear( void )
{
 for( auto & [ key , val ] : f_value )
  if( val )
   val->clear();
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::map< std::string , Configuration * >
                          >::load( std::istream & input )
{
 long k = 0;
 input >> eatcomments;
 if( ! input.eof() )
  input >> k;
 if( input.fail() || ( k < 0 ) )
  throw( std::invalid_argument( "SimpleConfiguration::load: stream read "
                                "error" ) );

 if( ! k ) {
  for( auto & [ key , val ] : f_value )
   delete val;
  f_value.clear();
  return;
  }

 // a count larger than the entries is tolerated at the end of the stream,
 // while a key without its Configuration is refused
 while( k-- ) {
  input >> eatcomments;
  if( input.eof() )
   break;

  std::string ti;
  input >> ti;
  if( input.fail() )
   throw( std::invalid_argument( "SimpleConfiguration::load: stream read "
                                 "error" ) );

  // a key without its Configuration is a truncated body, not a nullptr
  input >> eatcomments;
  if( input.eof() )
   throw( std::invalid_argument( "SimpleConfiguration::load: key " + ti +
                                 " without its Configuration" ) );

  auto ci = Configuration::deserialize( input );
  // a key given twice: the last one wins, and the previous one is deleted
  auto it = f_value.find( ti );
  if( it != f_value.end() ) {
   delete it->second;
   it->second = ci;
   }
  else
   f_value[ ti ] = ci;
  }
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::map< std::string , Configuration * >
                          >::merge_overrides( std::istream & input )
{
 long k = 0;
 input >> eatcomments;
 if( ! input.eof() )
  input >> k;
 if( input.fail() || ( k < 0 ) )
  throw( std::invalid_argument( "SimpleConfiguration::merge_overrides: "
                                "stream read error" ) );

 while( k-- ) {
  std::string ti;
  input >> eatcomments >> ti;
  if( input.fail() )
   throw( std::invalid_argument( "SimpleConfiguration::merge_overrides: "
                                 "stream read error" ) );

  // a key without its Configuration is a truncated body, not a nullptr
  input >> eatcomments;
  if( input.eof() )
   throw( std::invalid_argument( "SimpleConfiguration::merge_overrides: "
                                 "key " + ti + " without its "
                                 "Configuration" ) );
  auto ci = Configuration::deserialize( input );
  auto it = f_value.find( ti );
  if( it != f_value.end() ) {
   delete it->second;
   it->second = ci;
   }
  else
   f_value[ ti ] = ci;
  }
 }

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

template<>
void SimpleConfiguration< std::map< std::string , Configuration * >
                          >::print( std::ostream & output ) const
{
 for( auto & [ key , val ] : f_value ) {
  output << "( " << key << ", ";
  if( val )
   output << *val;
  else
   output << "*";
  output << " )" << std::endl;
  }
 }

/*--------------------------------------------------------------------------*/

// the prefix, set and read from any thread [see FilenamePrefix]

static FilenamePrefix & config_filename_prefix( void )
{
 static FilenamePrefix prefix;
 return( prefix );
 }

void Configuration::set_filename_prefix( std::string && prefix )
{
 config_filename_prefix().set( std::move( prefix ) );
 }

const std::string & Configuration::get_filename_prefix( void )
{
 return( config_filename_prefix().get() );
 }

/*--------------------------------------------------------------------------*/
/*-------------------- End File Configuration.cpp --------------------------*/
/*--------------------------------------------------------------------------*/
