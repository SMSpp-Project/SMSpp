/*--------------------------------------------------------------------------*/
/*----------------------- File C05FunctionBlock.cpp ------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Implementation of the C05FunctionBlock class, the common base of the
 * C05Function that are also a Block and are computed by a Solver of their
 * unique sub-Block (the "inner Block"), which C05FunctionBlock registers
 * there, keeps and removes.
 *
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Antonio Frangioni, Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*---------------------------- IMPLEMENTATION ------------------------------*/
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>

#include "BlockSolverConfig.h"

#include "C05FunctionBlock.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*--------------------------- LOCAL FUNCTIONS ------------------------------*/
/*--------------------------------------------------------------------------*/

namespace {

/// true if \p slv is registered to \p block
bool registered( const Block * block , const Solver * slv )
{
 const auto & rs = block->get_registered_solvers();
 return( std::find( rs.begin() , rs.end() , slv ) != rs.end() );
 }

}  // end( unnamed namespace )

/*--------------------------------------------------------------------------*/
/*--------------------- CONSTRUCTOR AND DESTRUCTOR -------------------------*/
/*--------------------------------------------------------------------------*/

C05FunctionBlock::~C05FunctionBlock()
{
 // the derived class has detached already: what is left is what was given
 delete f_aBSC;
 drop_inner_Solver_source();
 }

/*--------------------------------------------------------------------------*/
/*------------------ METHODS FOR HANDLING THE INNER Solver -----------------*/
/*--------------------------------------------------------------------------*/

C05FunctionBlock::Ticket C05FunctionBlock::set_inner_BlockSolverConfig(
					       const BlockSolverConfig * bsc )
{
 // the clone first: if it throws, nothing has changed
 std::unique_ptr< BlockSolverConfig > nbsc( bsc ? bsc->clone() : nullptr );

 detach_inner_Solver();
 drop_inner_Solver_source();
 f_BSC = nbsc.release();
 return( ++f_ticket );

 }  // end( C05FunctionBlock::set_inner_BlockSolverConfig )

/*--------------------------------------------------------------------------*/

C05FunctionBlock::Ticket C05FunctionBlock::set_inner_Solver( Solver * slv ,
							     bool own )
{
 if( slv && ( slv == f_slv ) ) {  // the same one given again
  f_own_slv = own;
  return( ++f_ticket );
  }

 detach_inner_Solver();
 drop_inner_Solver_source();
 f_slv = slv;
 f_own_slv = own;
 return( ++f_ticket );

 }  // end( C05FunctionBlock::set_inner_Solver )

/*--------------------------------------------------------------------------*/

bool C05FunctionBlock::reset_inner_BlockSolverConfig( Ticket t )
{
 if( t != f_ticket )
  return( false );

 set_inner_BlockSolverConfig( nullptr );
 return( true );

 }  // end( C05FunctionBlock::reset_inner_BlockSolverConfig )

/*--------------------------------------------------------------------------*/

void C05FunctionBlock::set_inner_Solver_index( Index i )
{
 if( ( ! v_attached.empty() ) && ( i >= v_attached.size() ) )
  throw( std::invalid_argument( "C05FunctionBlock::set_inner_Solver_index: "
				"index " + std::to_string( i ) + " of the "
				"inner Solver, but only " +
				std::to_string( v_attached.size() ) +
				" Solver attached" ) );
 f_InnrSlvr = i;

 }  // end( C05FunctionBlock::set_inner_Solver_index )

/*--------------------------------------------------------------------------*/

Solver * C05FunctionBlock::attach_inner_Solver( void )
{
 if( f_suspended )
  throw( std::logic_error(
	    "C05FunctionBlock::attach_inner_Solver: inner Solver suspended" ) );

 if( ! v_attached.empty() )
  return( get_inner_Solver() );

 if( ! has_inner_Solver_source() )
  return( nullptr );

 auto ib = inner_Block();
 if( ! ib )
  throw( std::logic_error(
		   "C05FunctionBlock::attach_inner_Solver: no inner Block" ) );

 const auto check_index = [ this ]( std::size_t n ) {
  if( f_InnrSlvr >= n )
   throw( std::invalid_argument( "C05FunctionBlock::attach_inner_Solver: "
				 "index " + std::to_string( f_InnrSlvr ) +
				 " of the inner Solver, but " +
				 std::to_string( n ) + " Solver" ) );
  };

 if( f_slv ) {  // the Solver given already built - - - - - - - - - - - - - -
  check_index( 1 );
  ib->register_Solver( f_slv );  // if it throws, nothing is registered
  v_attached.assign( 1 , f_slv );
  }
 else {         // the Solver of the BlockSolverConfig - - - - - - - - - - - -
  // a new clone each time, since the copy does not copy the registry of
  // what has been registered [see BlockSolverConfig::apply()]; it is kept,
  // clear()-ed, as the object whose apply() removes exactly these Solver
  f_aBSC = f_BSC->clone();
  f_aBSC->set_diff( BlockSolverConfig::eAddMode );
  try {
   f_aBSC->apply( ib );
   const auto & slvs = f_aBSC->get_Solvers( ib );
   check_index( slvs.size() );
   v_attached = slvs;
   }
  catch( ... ) {
   f_aBSC->clear();
   f_aBSC->apply( ib );  // what has been registered goes
   delete f_aBSC;
   f_aBSC = nullptr;
   v_attached.clear();
   throw;
   }
  f_aBSC->clear();
  }

 f_slv_version = ib->get_Solver_version();

 // whatever the derived class does with the new Solver, if it throws the
 // attach is undone
 try {
  inner_Solver_attached( v_attached[ f_InnrSlvr ] );
  }
 catch( ... ) {
  detach_inner_Solver();
  throw;
  }

 return( v_attached[ f_InnrSlvr ] );

 }  // end( C05FunctionBlock::attach_inner_Solver )

/*--------------------------------------------------------------------------*/

Solver * C05FunctionBlock::get_inner_Solver( void ) const
{
 if( f_suspended || v_attached.empty() )
  return( nullptr );

 auto is = v_attached[ f_InnrSlvr ];
 auto ib = inner_Block();
 const auto version = ib->get_Solver_version();
 if( version != f_slv_version ) {  // the list has changed: is it still there?
  if( ! registered( ib , is ) )
   throw( std::logic_error( "C05FunctionBlock::get_inner_Solver: the inner "
			    "Solver has been un-registered by someone else" ) );
  f_slv_version = version;
  }

 return( is );

 }  // end( C05FunctionBlock::get_inner_Solver )

/*--------------------------------------------------------------------------*/

bool C05FunctionBlock::forget_lost_inner_Solvers( void )
{
 if( f_suspended || v_attached.empty() )
  return( false );

 auto ib = inner_Block();
 bool any = false;
 for( auto & s : v_attached )
  if( s && ( ! registered( ib , s ) ) ) {
   s = nullptr;
   any = true;
   }

 if( ! v_attached[ f_InnrSlvr ] ) {  // the inner Solver is gone
  if( f_slv )
   f_slv = nullptr;  // it was f_slv: it may be gone
  detach_inner_Solver();
  }
 else
  f_slv_version = ib->get_Solver_version();

 return( any );

 }  // end( C05FunctionBlock::forget_lost_inner_Solvers )

/*--------------------------------------------------------------------------*/

void C05FunctionBlock::detach_inner_Solver( void )
{
 if( v_attached.empty() )
  return;

 auto ib = inner_Block();
 if( f_slv ) {  // kept for the next attach, unless someone else took it
  if( f_suspended || ( ib && registered( ib , f_slv ) ) ) {
   if( ! f_suspended )
    ib->unregister_Solver( f_slv , false );
   }
  else
   f_slv = nullptr;  // un-registered (maybe deleted) by someone else
  }
 else
  if( f_suspended )  // not registered, hence deleted here
   for( auto s : v_attached )
    delete s;  // nullptr for those forgotten
  else
   if( ib )
    f_aBSC->apply( ib );  // only those still registered are deleted

 delete f_aBSC;
 f_aBSC = nullptr;
 v_attached.clear();
 f_suspended = false;

 }  // end( C05FunctionBlock::detach_inner_Solver )

/*--------------------------------------------------------------------------*/

void C05FunctionBlock::suspend_inner_Solver( void )
{
 if( f_suspended || v_attached.empty() )
  return;

 auto ib = inner_Block();
 for( auto s : v_attached )
  if( s )  // not one forgotten [see forget_lost_inner_Solvers()]
   ib->unregister_Solver( s , false );
 f_suspended = true;

 }  // end( C05FunctionBlock::suspend_inner_Solver )

/*--------------------------------------------------------------------------*/

void C05FunctionBlock::resume_inner_Solver( void )
{
 if( ! f_suspended )
  return;

 auto ib = inner_Block();
 auto it = v_attached.begin();
 try {
  for( ; it != v_attached.end() ; ++it )
   if( *it )  // not one forgotten [see forget_lost_inner_Solvers()]
    ib->register_Solver( *it );
  }
 catch( ... ) {
  // a Solver that set_Block() with ib before failing to load it would find
  // it already set next time, and stay half-loaded
  try {
   ( *it )->set_Block( nullptr );
   }
  catch( ... ) {}
  for( auto jt = v_attached.begin() ; jt != it ; ++jt )
   if( *jt )
    ib->unregister_Solver( *jt , false );
  throw;
  }

 f_suspended = false;
 f_slv_version = ib->get_Solver_version();

 }  // end( C05FunctionBlock::resume_inner_Solver )

/*--------------------------------------------------------------------------*/
/*--------------------------- PRIVATE METHODS ------------------------------*/
/*--------------------------------------------------------------------------*/

void C05FunctionBlock::drop_inner_Solver_source( void )
{
 delete f_BSC;
 f_BSC = nullptr;
 if( f_slv && f_own_slv )
  delete f_slv;
 f_slv = nullptr;
 f_own_slv = false;

 }  // end( C05FunctionBlock::drop_inner_Solver_source )

/*--------------------------------------------------------------------------*/
/*-------------------- End File C05FunctionBlock.cpp -----------------------*/
/*--------------------------------------------------------------------------*/
