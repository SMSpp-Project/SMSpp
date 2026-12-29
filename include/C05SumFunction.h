/*--------------------------------------------------------------------------*/
/*------------------------ File C05SumFunction.h ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the C05SumFunction class, the C05Function that is the sum
 * of a given set of C05Function, which it computes and whose linearizations
 * it combines, while being their Observer so that what happens to them is
 * seen as happening to the sum.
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
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __C05SumFunction
 #define __C05SumFunction
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "C05Function.h"

#include "ColVariable.h"

#include "Observer.h"

#include <chrono>

#include <functional>

#include <future>

#include <list>

#include <map>

#include <random>

#include <set>

#include <unordered_map>

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/
/// namespace for the Structured Modeling System++ (SMS++)

namespace SMSpp_di_unipi_it {

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup C05SumFunction_CLASSES Classes in C05SumFunction.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*------------------------ CLASS C05SumFunction ----------------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// the C05Function that is the sum of a set of C05Function
/** The class C05SumFunction represents the sum
 *
 *     \f[ f( x ) = \sum_{ h \in G } f_h( x ) \f]
 *
 * of a group G of C05Function, the members, which are neither owned nor
 * changed in any other way than by being computed and by having their
 * global pools used. Its "active" Variable are the union of those of the
 * members, in the order given to the constructor.
 *
 * A linearization of the group is a sum of linearizations of the members,
 * its entries, which the group stores in their global pools:
 *
 * - a diagonal one is the sum of one diagonal linearization per member:
 *   the first one of an evaluation sums those computed at the point, the
 *   further ones may combine rows of the members computed at different
 *   points [see compute_new_linearization()]; a member that gives none at
 *   the point although it has a finite global lower [upper] bound, as a
 *   convex [concave] C05Function is allowed to do at its minimum [maximum],
 *   takes part with the horizontal linearization at that bound, which the
 *   group records for that name instead of storing it in the member, and
 *   whose constant is the bound when it is read; if every member is at its
 *   bound there is no diagonal linearization, as for a single member;
 *
 * - a vertical one is the sum of the vertical linearizations of the members
 *   taking part in it, since for each of them 0 >= alpha_h + g_h x holds;
 *   the members that take no part in it have no entry in it. The ones the
 *   group produces have a single member taking part, the sum of two being
 *   implied by the two of them together while the converse fails, hence
 *   weaker than either [see has_linearization()].
 *
 * The global pool of a member is not the group's alone: the Block the
 * member belongs to may have other Solver, each of them storing and deleting
 * linearizations of the member in it, and other groups may have the member.
 * The group therefore keeps which entries of each member are its own, and
 * never changes nor deletes the others. The entry of member h in the
 * linearization i of the group has name i in the global pool of h, if h
 * has nothing there, and otherwise the first name h has nothing at, the
 * global pool of h growing if it is full; alone on its members, the group
 * finds every name of its own free, and the names of the entries are its
 * names. A Modification of a member is one of the group only as far as it
 * concerns the entries of the group: the linearization of the group that
 * has an entry that the member no longer has, or has replaced with one that
 * is not of the group, is removed from the global pool of the group, and
 * what happens to the other entries of the member only shares its shift
 * with the group. The member has the Modification of the changes the group
 * makes to its global pool issued (to the Observer it had) even when the
 * group is asked not to issue its own, since whoever else reads the global
 * pool of the member has to see them.
 *
 * Accordingly, a combination of linearizations of the group is the
 * combination, member by member, of the entries among them that the member
 * holds. A member that holds diagonal ones among them is expected to give
 * to the mass their multipliers leave the horizontal linearization at its
 * bound, as PolyhedralFunction does; a member that holds none takes part in
 * a diagonal combination with the horizontal one, if any of the combined
 * ones is such.
 *
 * The value, the estimates, the global bounds and the Lipschitz constant are
 * the sums of those of the members. Parameters are passed on to every member
 * as they are, save for the targets dblUpCutOff and dblLwCutOff, which cannot
 * be split among them and are therefore not, for the absolute accuracies,
 * each member getting its share of them, and for dblMaxTime, which is the
 * time of the group as a whole: it is kept in the group and each member is
 * given the time that is left when it starts, unless its own dblMaxTime is
 * shorter, and has the latter back when compute() ends.
 *
 * The State of a C05SumFunction is not supported, and neither is changing
 * the Variable of the group itself; a member that changes its own "active"
 * Variable is instead taken in, the group keeping the union of the lists of
 * its members. The Observer each member had keeps receiving its
 * Modification, which the group passes on after dealing with them [see the
 * constructor], and it is up to that one to know that the member is part of
 * a group; a group built later on the same member is the Observer of the
 * member, the earlier one being the Observer it had. */

class C05SumFunction : public C05Function , public Observer
{

/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:

/*--------------------------------------------------------------------------*/
/*--------------------- PUBLIC TYPES OF THE CLASS --------------------------*/
/*--------------------------------------------------------------------------*/

 /// iterator over the "active" Variable
 class v_iterator : public ThinVarDepInterface::v_iterator
 {
  public:

  explicit v_iterator( std::vector< ColVariable * >::iterator itr )
   : itr_( itr ) {}

  v_iterator * clone( void ) override final {
   return( new v_iterator( itr_ ) );
   }

  void operator++( void ) override final { ++itr_; }

  reference operator*( void ) const override final { return( **itr_ ); }

  pointer operator->( void ) const override final { return( *itr_ ); }

  bool operator==( const ThinVarDepInterface::v_iterator & rhs )
   const override final {
   auto tmp = dynamic_cast< const C05SumFunction::v_iterator * >( & rhs );
   return( tmp ? itr_ == tmp->itr_ : false );
   }

  bool operator!=( const ThinVarDepInterface::v_iterator & rhs )
   const override final {
   auto tmp = dynamic_cast< const C05SumFunction::v_iterator * >( & rhs );
   return( tmp ? itr_ != tmp->itr_ : true );
   }

  private:

  std::vector< ColVariable * >::iterator itr_;
  };

/*- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*/
 /// const iterator over the "active" Variable

 class v_const_iterator : public ThinVarDepInterface::v_const_iterator
 {
  public:

  explicit v_const_iterator(
                       std::vector< ColVariable * >::const_iterator itr )
   : itr_( itr ) {}

  v_const_iterator * clone( void ) override final {
   return( new v_const_iterator( itr_ ) );
   }

  void operator++( void ) override final { ++itr_; }

  reference operator*( void ) const override final { return( **itr_ ); }

  pointer operator->( void ) const override final { return( *itr_ ); }

  bool operator==( const ThinVarDepInterface::v_const_iterator & rhs )
   const override final {
   auto tmp =
    dynamic_cast< const C05SumFunction::v_const_iterator * >( & rhs );
   return( tmp ? itr_ == tmp->itr_ : false );
   }

  bool operator!=( const ThinVarDepInterface::v_const_iterator & rhs )
   const override final {
   auto tmp =
    dynamic_cast< const C05SumFunction::v_const_iterator * >( & rhs );
   return( tmp ? itr_ != tmp->itr_ : true );
   }

  private:

  std::vector< ColVariable * >::const_iterator itr_;
  };

/*--------------------------------------------------------------------------*/
/*--------------- CONSTRUCTING AND DESTRUCTING C05SumFunction --------------*/
/*--------------------------------------------------------------------------*/

 /// constructor: the members, and the union of their "active" Variable
 /** Constructs the sum of the given members, whose "active" Variable are
  * vars; each "active" Variable of each member must be in vars, which
  * dictates their order in the sum. The members must be all convex or all
  * concave. The sum becomes the Observer of each member, keeping the one it
  * had, to which the Modification of that member are passed on after the sum
  * has dealt with them [see add_Modification()]. This is what observe asks
  * for, and it is what a sum standing on its own needs; whoever drives both
  * the sum and the members, as a Solver that builds the sum out of the
  * components of the Block it is solving does, already sees the Modification
  * of the members and can pass observe = false, the sum then only being
  * computed and asked for linearizations. */

 C05SumFunction( std::vector< C05Function * > && members ,
                 std::vector< ColVariable * > && vars ,
                 bool observe = true );

/*--------------------------------------------------------------------------*/
 /// constructor: the members alone, the "active" Variable being their union
 /** As the other constructor, save that the "active" Variable are computed
  * here as the union of those of the members, in the order in which the
  * members give them. */

 explicit C05SumFunction( std::vector< C05Function * > && members ,
                          bool observe = true );

/*--------------------------------------------------------------------------*/
 /// destructor: gives the members back the Observer they had
 /** The Observer a member had goes back to the member if the group is still
  * its Observer, and otherwise to the group built later that holds this one
  * as the Observer the member had, so that the groups on the same members
  * can be destroyed in any order. The entries of the group stay in the
  * global pools of the members, as any linearization stored there does. */

 ~C05SumFunction() override;

/*--------------------------------------------------------------------------*/
/*-------------------------------- GETTERS ---------------------------------*/
/*--------------------------------------------------------------------------*/

 /// the members of the group
 /// how many members the group evaluates at once
 /** Sets how many of its members the group is allowed to evaluate at the
  * same time, which is one unless somebody says otherwise. The number is
  * not read from intMaxThread because the threads are either spent by the
  * group on its members or by each member on itself: the solver that drives
  * the group is the only one that knows how many of them are not already
  * spent on evaluating the groups themselves. Hence, the members evaluated
  * together are given an intMaxThread of 1 each, and get back the one they
  * had [see set_par( idx_type , int )] when they are evaluated one at a
  * time again, or when the group is destroyed. */

  void set_members_at_once( int n ) {
  f_max_thread = n > 1 ? n : 1;
  }

/*--------------------------------------------------------------------------*/
 /// what runs one member of the group on a thread that is not the caller's
 /** The type of what runs a member of the group on a thread that is not the
  * caller's: it takes the member and whether its Variable have changed, and
  * returns the future of its compute(), which is what compute_async() does,
  * done by whoever owns the threads. What travels is therefore a way of
  * running one member, and not a pool: the group is told how to have a
  * member run, and knows nothing of what is behind it. */

 using MemberRunner = std::function< std::future< int >(
                                      ThinComputeInterface * , bool ) >;

/*--------------------------------------------------------------------------*/
 /// gives the group the threads of whoever drives it
 /** Sets what the group uses to evaluate a member on another thread. On its
  * own the group starts a thread for each of them, which costs of the order
  * of 10^-4 seconds, and evaluates the members in parallel only when the
  * time of a member, averaged over the evaluations so far, is above 10^-3
  * seconds; a solver that keeps a pool of threads alive can hand it over
  * here, the cost of using one becoming that of a queue, and the threshold
  * 10^-5 seconds, the threads of the two levels being the same ones, so
  * that they are not contended. Passing nothing puts the group back to
  * starting its own. */

 void set_member_runner( MemberRunner run = {} ) {
  f_run_member = std::move( run );
  }

 const std::vector< C05Function * > & get_members( void ) const {
  return( v_members );
  }

/*--------------------------------------------------------------------------*/
 /// how many members have been computed since the group was built
 /** The number of times a member of the group has been computed, i.e., the
  * number of evaluations of the original components that the evaluations of
  * the group have cost. Computing the group computes every member, hence
  * this is the number of evaluations of the group times the number of its
  * members, and it is what has to be compared with the evaluations of a
  * solver that sees the components one by one. */

 [[nodiscard]] long get_member_evaluations( void ) const {
  return( f_member_evals );
  }

 /// removes the linearizations where member is horizontal at a stale bound
 /** Removes from the global pool of the group, without issuing any
  * Modification, the linearizations where member takes part with the
  * horizontal linearization at a bound that is no longer its global bound,
  * and returns their names, ordered. The caller is expected to call it
  * whenever member has changed, and to deal with them as removed. */

 Subset remove_stale_flat_linearizations( const C05Function * member );

/*--------------------------------------------------------------------------*/
 /// makes a vector of member linearizations the current one of the group
 /** Makes the current linearization of the group (the one with name
  * Inf< Index >() in get_linearization_coefficients(),
  * get_linearization_constant() and store_linearization()) the sum
  * \f[
  *   \ell( x ) = \sum_{ h \in G } \ell_{ h , p_h }( x )
  * \f]
  * of the diagonal linearization with name \f$p_h\f$ = pick[ h ] in the
  * global pool of each member h, or of the horizontal one at the global
  * lower [upper] bound of member h, if convex [concave], when pick[ h ] is
  * Inf< Index >(). A sum of lower models of the members being a lower model
  * of their sum, this is a linearization of the group whatever the names,
  * the "full aggregation" of the pools of the members, whoever stored them;
  * storing it under a name makes each member copy the linearization pick[ h ]
  * into an entry of the group [see store_linearization()].
  *
  * Returns false, and changes nothing, if pick does not have one entry per
  * member, or if one of them is neither a diagonal linearization the member
  * holds nor Inf< Index >() with a finite bound. The current linearization
  * stays this one until the next compute(), has_linearization() or
  * compute_new_linearization(). */

 bool set_current_combination( const std::vector< Index > & pick );

/*--------------------------------------------------------------------------*/
 /// sets the seed of the generator that draws the vectors of entries
 /** The combinations of linearizations that the group hands out are drawn
  * from a generator of its own, so that a run is repeatable. The seed is set
  * from outside because what tells one group of a run from another is known
  * to whoever forms the groups, and because two groups of the same size would
  * otherwise draw the very same sequence. */

 void set_seed( unsigned int seed ) { f_rnd.seed( seed ); }

/*--------------------------------------------------------------------------*/
 /// whether the absolute accuracies are shared out in equal parts
 /** An absolute accuracy asked of the group (dblAbsAcc, dblAAccLin and
  * dblAAccMlt) is split among the members, whose errors add up. By default
  * the share of member h is proportional to what it was worth at its last
  * evaluation [see accuracy_shares()]; with true, each of the k members is
  * given 1 / k of it, whatever it is worth. The choice is not a parameter
  * of the group because every int parameter is handed down to the members,
  * and it is made by whoever forms the groups. */

 void set_equal_shares( bool equal = true ) { f_equal_shares = equal; }

/*--------------------------------------------------------------------------*/
/*--------------- METHODS FOR HANDLING THE PARAMETERS ----------------------*/
/*--------------------------------------------------------------------------*/

 using C05Function::set_par;  // restore the hidden overloaded methods
 using C05Function::get_int_par;
 using C05Function::get_dbl_par;

 void set_par( idx_type par , int value ) override;

 void set_par( idx_type par , double value ) override;

 void set_par( idx_type par , std::string && value ) override;

 void set_ComputeConfig( const ComputeConfig * scfg = nullptr ) override;

 /// any int parameter is that of the first member, every member having
 /// been given the same, but intMaxThread is the one it has when computed
 /// alone, rather than the 1 it is given when computed with the others

 [[nodiscard]] int get_int_par( idx_type par ) const override {
  if( ( par == intMaxThread ) && ( f_together || f_thread_given ) )
   return( v_alone_thread.front() );
  return( v_members.front()->get_int_par( par ) );
  }

 /// the dblMaxTime and the absolute accuracies are the ones given to the sum
 /** dblMaxTime and the absolute accuracies dblAbsAcc, dblAAccLin and
  * dblAAccMlt are kept in the group, which shares them out among the
  * members, hence the value returned is the one given to the group (the
  * default if none was); any other parameter is that of the first member,
  * every member having been given the same. */

 [[nodiscard]] double get_dbl_par( idx_type par ) const override {
  if( par == dblMaxTime )
   return( f_max_time );
  if( ( par == dblAbsAcc ) || ( par == dblAAccLin ) ||
      ( par == dblAAccMlt ) ) {
   const auto it = f_abs_par.find( par );
   return( it != f_abs_par.end() ? double( it->second )
	                         : get_dflt_dbl_par( par ) );
   }
  return( v_members.front()->get_dbl_par( par ) );
  }

/*--------------------------------------------------------------------------*/
/*----------- METHODS FOR HANDLING THE "ACTIVE" Variable -------------------*/
/*--------------------------------------------------------------------------*/

 [[nodiscard]] Block * get_Block( void ) const override {
  return( f_Observer ? f_Observer->get_Block() : nullptr );
  }

/*--------------------------------------------------------------------------*/
/*------------- METHODS FOR BEING THE Observer OF THE MEMBERS --------------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for being the Observer of the members
 *
 * The sum has to see what happens to its members, since a change in one of
 * them is a change in the sum, and the only way to see it is to be their
 * Observer. It therefore takes that role at construction and gives it back
 * at destruction, keeping the Observer each member had: a Modification of a
 * member is first used to keep the global pool of the sum what the
 * Modification say it is, then reported to the Observer of the sum as a
 * Modification of the sum, and finally passed on to the Observer the member
 * had, which is what the Solver attached to the Block of that member are
 * waiting for.
 *  @{ */

 [[nodiscard]] bool anyone_there( void ) const override {
  return( f_Observer ? f_Observer->anyone_there() : false );
  }

/*--------------------------------------------------------------------------*/
 /// a member has changed: see the class comments

 void add_Modification( sp_Mod mod , ChnlName chnl = 0 ) override;

/*--------------------------------------------------------------------------*/

 ChnlName open_channel( ChnlName chnl = 0 ,
                        GroupModification * gmpmod = nullptr ) override {
  return( f_Observer ? f_Observer->open_channel( chnl , gmpmod ) : 0 );
  }

/*--------------------------------------------------------------------------*/

 void close_channel( ChnlName chnl , bool force = false ) override {
  if( f_Observer )
   f_Observer->close_channel( chnl , force );
  }

/*--------------------------------------------------------------------------*/

 void set_default_channel( ChnlName chnl = 0 ) override {
  if( f_Observer )
   f_Observer->set_default_channel( chnl );
  }

/** @} ---------------------------------------------------------------------*/

 [[nodiscard]] Index get_num_active_var( void ) const override {
  return( Index( v_vars.size() ) );
  }

 Index is_active( const Variable * var ) const override {
  const auto it = f_var2idx.find( var );
  return( it == f_var2idx.end() ? Inf< Index >() : it->second );
  }

 [[nodiscard]] Variable * get_active_var( Index i ) const override {
  return( v_vars[ i ] );
  }

 v_iterator * v_begin( void ) override {
  return( new v_iterator( v_vars.begin() ) );
  }

 [[nodiscard]] v_const_iterator * v_begin( void ) const override {
  return( new v_const_iterator( v_vars.cbegin() ) );
  }

 v_iterator * v_end( void ) override {
  return( new v_iterator( v_vars.end() ) );
  }

 [[nodiscard]] v_const_iterator * v_end( void ) const override {
  return( new v_const_iterator( v_vars.cend() ) );
  }

 void remove_variable( Index i , ModParam issueMod = eModBlck ) override;

/*--------------------------------------------------------------------------*/
/*-------------------- METHODS FOR COMPUTING THE FUNCTION ------------------*/
/*--------------------------------------------------------------------------*/

 /// computes all the members, and returns the first status that is not kOK
 /** Computes all the members, and returns the first status that is not
  * kOK. When the members are computed together and one of them throws,
  * the exception is rethrown only after every member that has been started
  * has ended, so that none of them is still working on its Block when the
  * caller gets it. */
 int compute( bool changedvars = true ) override;

 [[nodiscard]] FunctionValue get_value( void ) override;

 [[nodiscard]] FunctionValue get_lower_estimate( void ) override;

 [[nodiscard]] FunctionValue get_upper_estimate( void ) override;

 FunctionValue get_global_lower_bound( void ) override;

 FunctionValue get_global_upper_bound( void ) override;

 FunctionValue get_Lipschitz_constant( void ) override;

 [[nodiscard]] bool is_convex( void ) override { return( f_convex ); }

 [[nodiscard]] bool is_concave( void ) override { return( f_concave ); }

/*--------------------------------------------------------------------------*/
/*---------------------- METHODS FOR LINEARIZATIONS ------------------------*/
/*--------------------------------------------------------------------------*/

 bool has_linearization( bool diagonal = true ) override;

 bool compute_new_linearization( bool diagonal = true ) override;

 void store_linearization( Index name , ModParam issueMod = eModBlck )
  override;

 [[nodiscard]] bool is_linearization_there( Index name ) const override;

 [[nodiscard]] bool is_linearization_vertical( Index name ) const override;

 void store_combination_of_linearizations(
                         c_LinearCombination & coefficients , Index name ,
                         ModParam issueMod = eModBlck ) override;

 void set_important_linearization( LinearCombination && coefficients )
  override;

 [[nodiscard]] c_LinearCombination & get_important_linearization_coefficients(
                                                        void ) const override {
  return( f_important );
  }

 void delete_linearization( Index name , ModParam issueMod = eModBlck )
  override;

 void delete_linearizations( Subset && which , bool ordered = true ,
                             ModParam issueMod = eModBlck ) override;

 void get_linearization_coefficients( FunctionValue * g ,
                                      Range range = INFRange ,
                                      Index name = Inf< Index >() ) override;

 void get_linearization_coefficients( FunctionValue * g ,
                                      c_Subset & subset ,
                                      bool ordered = false ,
                                      Index name = Inf< Index >() ) override;

 FunctionValue get_linearization_constant( Index name = Inf< Index >() )
  override;

/*--------------------------------------------------------------------------*/
/*------------------------- METHODS FOR THE State --------------------------*/
/*--------------------------------------------------------------------------*/

 [[nodiscard]] State * get_State( void ) const override;

 void put_State( const State & state ) override;

 void put_State( State && state ) override;

 void serialize_State( netCDF::NcGroup & group ,
                       const std::string & sub_group_name = "" )
  const override;

/*--------------------------------------------------------------------------*/
/*--------------------- PRIVATE PART OF THE CLASS --------------------------*/
/*--------------------------------------------------------------------------*/

 private:

 /// the coefficients of the linearization name of the group, all of them
 void full_coefficients( Index name );

 /// true if member h gives coefficients to the linearization name
 [[nodiscard]] bool takes_part( Index h , Index name ) const {
  return( name == Inf< Index >() ? ( v_part[ h ] == 1 )
                                 : ( v_own[ h ].count( name ) > 0 ) );
  }

 /// true if member h is horizontal at its bound in the linearization name
 [[nodiscard]] bool is_flat( Index h , Index name ) const {
  return( name == Inf< Index >() ? ( v_part[ h ] == 2 )
                                 : ( v_flat[ h ].count( name ) > 0 ) );
  }

 /// the global lower [upper] bound of member h, if convex [concave]
 [[nodiscard]] FunctionValue bound_of( Index h ) const {
  return( f_convex ? v_members[ h ]->get_global_lower_bound()
                   : v_members[ h ]->get_global_upper_bound() );
  }

 /// records member h as horizontal at its current bound in name
 void set_flat( Index h , Index name , ModParam issueMod );

 /// removes from member h its entry in the linearization name, if any
 void unset( Index h , Index name , ModParam issueMod );

 /// the name in the global pool of member h of its entry in name
 /** The entry member h already has in the linearization name, if any; else
  * name, if the global pool of h has nothing there, or else the first name
  * it has nothing at, the global pool of h growing by half if it is full. */

 Index place_of( Index h , Index name );

 /// records entry as the one of member h in the linearization name
 void keep( Index h , Index name , Index entry );

 /// forgets the entries of member h among entries, returning their names
 /** The entries of the group among entries, which member h no longer has
  * as such, are no longer recorded, and the names of the linearizations of
  * the group they were in are returned, ordered. */

 Subset forget( Index h , c_Subset & entries );

 /// the names of the linearizations of the group with an entry in entries
 [[nodiscard]] Subset names_of( Index h , c_Subset & entries ) const;

 /// what a member is asked when the group changes its global pool
 /** A change of the global pool of a member is seen by whoever else reads
  * it: the member issues its Modification even when the group is asked not
  * to issue its own, i.e., eNoMod becomes eNoBlck on the same channel. */

 static ModParam member_par( ModParam issueMod ) {
  return( par2mod( issueMod ) == eNoMod ?
          make_par( eNoBlck , par2chnl( issueMod ) ) : issueMod );
  }

 /// how the absolute accuracies are shared out among the members
 std::vector< double > accuracy_shares( void ) const;

 /// takes one linearization of each member at random and makes it the
 /// current one of the group [see compute_new_linearization()]
 /** No draw is repeated since the last evaluation, but a draw may repeat a
  * sum that the group has given otherwise, the first of the evaluation
  * included, which then is a copy of a linearization already there. */
 bool random_combination( void );

 /// refreshes what a member costs, which is what decides whether they are
 /// evaluated together [see compute()]
 void update_member_time( const std::chrono::system_clock::time_point & from ,
                          Index howmany );

 /// gives the members back the intMaxThread they had before being computed
 /// together, if they have been [see compute_parallel()]
 void give_back_threads( void );

 /// evaluates the members together, as many at a time as the threads the
 /// group is allowed [see compute()]
 int compute_parallel( bool changedvars ,
                       const std::vector< double > & shares );

 /// the name member h contributes to the linearization name of the group
 [[nodiscard]] Index name_of( Index h , Index name ) const {
  if( name == Inf< Index >() )
   return( v_pick.empty() ? name : v_pick[ h ] );
  return( v_own[ h ].at( name ) );
  }

 /// the Modification of a member, seen by the sum [see add_Modification()]
 void member_Modification( const sp_Mod & mod , Observer * previous ,
                           ChnlName chnl );

  /// which member a Modification speaks for, Inf< Index >() if none
 [[nodiscard]] Index member_of( const sp_Mod & mod ) const;

 /// redoes the map between the Variable of member h and those of the sum
 void rebuild_map( Index h );

 /// a member has changed its "active" Variable, hence maybe the sum has
 /** The "active" Variable of the sum are the union of those of the members:
  * this takes in one added to or removed from a member, gives the sum the
  * ones that no other member has, redoes the map between the two, and says
  * so to the Observer of the sum. */

 void member_Variables_changed(
                     const std::shared_ptr< FunctionModVars > & vmod ,
                     ChnlName chnl );

 /// what a Modification of a member does to the sum, told to its Observer
 /** The part of member_Modification() that concerns the sum: the cascade on
  * the global pool and the Modification of the sum that the one of the
  * member translates into. It does not pass the original on to the Observer
  * the member had, which the caller does. */

 void translate_Modification( const sp_Mod & mod , ChnlName chnl );

 /// a GroupModification of the members, seen by the sum
 /** The Observer of a Function is entitled to receive a GroupModification,
  * and has to look inside it: this does so, translating each of the
  * sub-Modification that belongs to a member, and says once what the whole
  * group does to the sum whenever the translations agree. The group itself
  * is passed on, whole, to the Observer the members had. */

 void group_Modification( const std::shared_ptr< GroupModification > & gmod ,
                          ChnlName chnl );

 /// tells the Observer of the sum, or holds it while a group is open
 void emit( sp_Mod out , ChnlName chnl );

 /// says once what a whole group of Modification of the members does
 /** Marks the span in which the translations of the sum are held instead of
  * being told one by one: at the end of it the ones that say the same thing
  * about the sum are merged, i.e., a group in which every member changes in
  * the same way becomes one Modification of the sum and not one per member. */

 class bunching
 {
  public:
  explicit bunching( C05SumFunction & f , ChnlName chnl )
   : f_f( f ) , f_chnl( chnl ) { ++f_f.f_bunching; }
  ~bunching() { if( ! --f_f.f_bunching ) f_f.flush_pending( f_chnl ); }
  private:
  C05SumFunction & f_f;
  ChnlName f_chnl;
  };

 /// merges the held translations and tells them to the Observer
 void flush_pending( ChnlName chnl );

 /// tells the Observer of the sum what has happened to its global pool
 void issue_pool_Modification( int type , Subset && which ,
                               ModParam issueMod );

 /// while the sum is changing the members itself, what they say is theirs
 /** Marks the methods where the sum changes the global pools of the members
  * on purpose: a Modification arriving from a member while this is set is
  * the echo of what the sum is doing, and it is only passed on to the
  * Observer the member had, the sum reporting for itself. */

 class own_operation
 {
  public:
  explicit own_operation( bool & flag ) : f_flag( flag ) { f_flag = true; }
  ~own_operation() { f_flag = false; }
  private:
  bool & f_flag;
  };

 /// takes the role of Observer of every member, keeping the one they had
 void steal_the_Observers( void );

 std::vector< C05Function * > v_members;  ///< the members

 std::vector< Observer * > v_prev_obs;
 ///< the Observer each member had, to which its Modification are passed on

 bool f_own_op = false;
 ///< true while the sum is changing the global pools of the members itself
 ///< [see own_operation]

 unsigned int f_bunching = 0;
 ///< how many groups of Modification of the members are being looked into,
 ///< the translations being held until the outermost one is done
 ///< [see bunching]

 std::list< sp_Mod > v_pending;
 ///< the translations held while a group is being looked into [see emit()]

 std::vector< ColVariable * > v_vars;     ///< the "active" Variable

 std::unordered_map< const Variable * , Index > f_var2idx;
 ///< the position of each "active" Variable

 std::vector< std::vector< Index > > v_map;
 ///< v_map[ h ][ i ] = position in v_vars of the i-th Variable of member h

 std::vector< char > v_part;
 ///< how the members take part in the last computed linearization: 0 not
 ///< at all, 1 with their own, 2 with the horizontal one at their bound

 double f_max_time = Inf< double >();
 ///< the time the group is given, which it hands down one member at a time

 std::vector< double > v_own_time;
 ///< the dblMaxTime that the members have of their own, during a compute()
 ///< with a time limit, and empty otherwise

 long f_member_evals = 0;
 ///< how many members have been computed [see get_member_evaluations()]

 std::map< idx_type , FunctionValue > f_abs_par;
 ///< the absolute accuracies asked of the group, which it shares out among
 ///< the members at each compute() [see set_par( idx_type , double )]

 double f_member_time = 0;
 ///< what a member has taken, on average, at the evaluations so far: it is
 ///< what says whether evaluating them together is worth a thread each
 ///< [see compute()]

  int f_max_thread = 1;
 ///< how many members the group evaluates at once: one, i.e. one at a time,
 ///< unless whoever drives the group says otherwise
 ///< [see set_members_at_once()]

 bool f_together = false;
 ///< whether the members hold the intMaxThread of 1 they are given when
 ///< computed together, rather than their own [see compute_parallel()]

 bool f_thread_given = false;
 ///< whether the group has been given an intMaxThread, which is then what
 ///< the members have when computed alone [see set_par( idx_type , int )]

 std::vector< int > v_alone_thread;
 ///< the intMaxThread each member has when computed alone, given back to
 ///< it after being computed together [see give_back_threads()]

 MemberRunner f_run_member;
 ///< what runs a member on a thread of whoever drives the group, if any:
 ///< when it is not there the group starts a thread of its own
 ///< [see set_member_runner()]

 std::vector< Index > v_pick;
 ///< when not empty, the current linearization of the group is the vector
 ///< that takes the linearization v_pick[ h ] of each member h, rather than
 ///< the one each of them holds as its own current

 std::set< std::vector< Index > > f_given;
 ///< the vectors already handed out since the last evaluation, so that the
 ///< same combination is not reported twice

 std::mt19937 f_rnd;
 ///< the generator of the vectors [see set_seed()]

 bool f_equal_shares = false;
 ///< true if the absolute accuracies are shared out in equal parts rather
 ///< than in proportion to what the members are worth
 ///< [see set_equal_shares()]

 Index f_solo = Inf< Index >();
 ///< when < Inf, the current linearization is the vertical one of this
 ///< member alone, the group handing the vertical ones out one at a time
 ///< after the first request [see compute_new_linearization()]

 std::vector< char > v_vert;
 ///< which members still have a vertical linearization to hand out

 std::vector< FunctionValue > v_last;
 ///< v_last[ h ] = what member h was worth at its last evaluation, which is
 ///< the share of the absolute accuracies it gets; empty until the first
 ///< compute(), where the shares are equal

 std::vector< std::unordered_map< Index , FunctionValue > > v_flat;
 ///< v_flat[ h ][ name ] = the bound member h is horizontal at in name

 std::vector< std::unordered_map< Index , Index > > v_own;
 ///< v_own[ h ][ name ] = the name in the global pool of member h of its
 ///< entry in the linearization name of the group, if it has one

 std::vector< std::unordered_map< Index , Index > > v_back;
 ///< v_back[ h ][ e ] = the linearization of the group whose entry of
 ///< member h is e, i.e., v_own[ h ] the other way round

 bool f_convex;   ///< true if the members are convex

 bool f_concave;  ///< true if the members are concave

 LinearCombination f_important;  ///< the important linearization

 std::vector< FunctionValue > f_g;    ///< scratch: the group coefficients

 std::vector< FunctionValue > f_gh;   ///< scratch: those of a member

/*--------------------------------------------------------------------------*/

 };  // end( class( C05SumFunction ) )

/** @} end( group( C05SumFunction_CLASSES ) ) */
/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* C05SumFunction.h included */

/*--------------------------------------------------------------------------*/
/*--------------------- End File C05SumFunction.h --------------------------*/
/*--------------------------------------------------------------------------*/
