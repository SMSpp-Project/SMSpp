/*--------------------------------------------------------------------------*/
/*------------------------- File BranchingRule.h ---------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the components that a RelaxationSolver [see
 * ChangeSolver.h] can use to choose the variable to branch upon: the
 * description of a candidate and its features (BranchingFeatures), strong
 * branching with the product score (StrongBranching), and a scoring function
 * of the candidates read from a file (LearnedBranching); and, for the order
 * in which the children are explored, the estimates of the best value under
 * each of them (BranchEstimator), the pseudocosts that give them
 * (PseudoCosts), and the pseudocosts read from a file for the candidates
 * that have none yet (LearnedPseudoCosts); for pruning the children before
 * they are evaluated, the valid bounds that the RelaxationSolver knows of
 * them (BranchBounder); and the rule that puts them together
 * (BranchingRule), with the strategy and the parameters that a
 * RelaxationSolver exposes. They know nothing of the
 * enumerative Solver that uses the RelaxationSolver, nor of the relaxation:
 * each RelaxationSolver describes its own candidates, decides which
 * component to use (say, by a parameter of its own), and gives
 * StrongBranching the way to evaluate the children of a candidate, so that
 * the same rule serves any relaxation without the RelaxationSolver exposing
 * anything of its representation.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __BranchingRule
 #define __BranchingRule  /* self-identification: #endif at the end of file */

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include <array>

#include <cstddef>

#include <functional>

#include <istream>

#include <ostream>

#include <string>

#include <unordered_map>

#include <utility>

#include <vector>

/*--------------------------------------------------------------------------*/
/*-------------------------- NAMESPACE & USING -----------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{

/*--------------------------------------------------------------------------*/
/*------------------------------- CLASSES ----------------------------------*/
/*--------------------------------------------------------------------------*/
/** @defgroup BranchingRule_CLASSES Classes in BranchingRule.h
 *  @{ */

/*--------------------------------------------------------------------------*/
/*------------------------- STRUCT BranchCandidate -------------------------*/
/*--------------------------------------------------------------------------*/
/// a candidate for branching, as a RelaxationSolver describes it
/** A variable that the RelaxationSolver may branch upon at the current node,
 * described in terms that do not depend on the relaxation: the
 * RelaxationSolver has a point whose fractional components are the
 * candidates, a second point (which may be the same), and a partition of
 * the variables into blocks, each with its objective and with its
 * variables in a given order. The variable itself is only known to the
 * RelaxationSolver, by the index id. */

struct BranchCandidate {
 std::size_t id;      ///< the index of the variable, for the RelaxationSolver
 double value;        ///< its value in the point of the candidates
 double second;       ///< its value in the second point
 double cost;         ///< its cost in the objective of its block
 double position;     ///< its position among those of its block, in [0, 1]
 unsigned int block;  ///< the index of its block
 };

/*--------------------------------------------------------------------------*/
/*------------------------ CLASS BranchingFeatures -------------------------*/
/*--------------------------------------------------------------------------*/
/// the fractionality of the candidates and their features
/** The most fractional candidate is the first one after
 * sort_by_fractionality(); the features of the candidates [see features()]
 * are what LearnedBranching scores. */

class BranchingFeatures
{
 public:

 /// the number of the features of a candidate [see features()]
 static constexpr std::size_t NFeatures = 8;

 /// the features of a candidate [see features()]
 using Features = std::array< double , NFeatures >;

 /// the fractionality of a value, i.e., its distance from the nearest integer
 [[nodiscard]] static double fractionality( double value );

 /// sort the candidates by nonincreasing fractionality
 /** The sort is stable, so that candidates with the same fractionality keep
  * the order in which the RelaxationSolver gave them. */

 static void sort_by_fractionality( std::vector< BranchCandidate > & cands );

 /// the features of the candidates
 /** In this order: (i) the fractionality of the candidate, (ii) its value
  * in the point of the candidates, (iii) its value in the second point,
  * (iv) the absolute difference of the two, (v) its cost over the largest
  * absolute cost of the candidates, (vi) its position in its block, (vii)
  * the fraction \p fixed of the variables that are fixed at the node and
  * (viii) its rank in \p cands over their number less one. They are
  * therefore relative to the candidates given, which are supposed to be
  * sorted by sort_by_fractionality(), and none of them depends on the
  * scale of the data. */

 [[nodiscard]] static std::vector< Features > features(
				const std::vector< BranchCandidate > & cands ,
				double fixed );

 };  // end( class( BranchingFeatures ) )

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS StrongBranching --------------------------*/
/*--------------------------------------------------------------------------*/
/// strong branching with the product score
/** For each candidate the bounds \f$ L^0_v \f$ and \f$ L^1_v \f$ of its two
 * children are computed by the function that the RelaxationSolver gives
 * [see Evaluator], and the score is the product
 * \f[
 *  s_v = \max \{ L^0_v - L , \delta \} \cdot \max \{ L^1_v - L , \delta \}
 * \f]
 * of the improvements over the bound \f$ L \f$ of the node (with the sign
 * of the sense of the problem), with \f$ \delta = 10^{-6} \max \{ | L | , 1
 * \} \f$, a child found empty counting as an infinite improvement. */

class StrongBranching
{
 public:

 /// what strong branching finds of a candidate: the bound of the "down"
 /// child, that of the "up" one and the score
 using Eval = std::array< double , 3 >;

 /// the bounds of the "down" and of the "up" child of a candidate
 /** Given by the RelaxationSolver, on the side of the relaxation (the lower
  * one for a minimization problem), +/- infinity for a child found empty;
  * the RelaxationSolver is expected to be back at the node afterwards. */

 using Evaluator =
  std::function< std::array< double , 2 >( const BranchCandidate & ) >;

 /// the bounds of the children and the score of each candidate
 /** \p node is the bound of the node and \p maximize tells the sense of the
  * problem; if \p log is not nullptr, one line per candidate is written to
  * it. */

 [[nodiscard]] static std::vector< Eval > evaluate(
				const std::vector< BranchCandidate > & cands ,
				const Evaluator & children , double node ,
				bool maximize , std::ostream * log = nullptr );

 /// the index of the candidate with the largest score
 /** Ties go to the first one, i.e., to the most fractional if the
  * candidates are sorted by BranchingFeatures::sort_by_fractionality(). */

 [[nodiscard]] static std::size_t best( const std::vector< Eval > & evals );

 /// append the data of strong branching to a file, in CSV
 /** One line per candidate: \p call (the progressive number of the
  * branching), \p node (the bound of the node), the fraction of the fixed
  * variables, the rank of the candidate, its block, its position, its
  * value in the point of the candidates and in the second one, its
  * fractionality, its cost, the bounds of the two children, the score, and
  * 1 for the candidate \p chosen; a header line is written when the file
  * is created, so that LearnedBranching can be fitted on these data.
  * Throws if the file cannot be opened. */

 static void write_log( const std::string & file , unsigned long call ,
			double node ,
			const std::vector< BranchCandidate > & cands ,
			const std::vector< BranchingFeatures::Features > & x ,
			const std::vector< Eval > & evals ,
			std::size_t chosen );

 };  // end( class( StrongBranching ) )

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS LearnedBranching -------------------------*/
/*--------------------------------------------------------------------------*/
/// a scoring function of the candidates read from a file
/** A perceptron \f$ \sigma( \phi_v ) = w_2^\top \tanh( W_1 \phi_v + b_1 ) +
 * b_2 \f$ with one hidden layer, which gives a score to a candidate out of
 * its features \f$ \phi_v \f$ [see BranchingFeatures::features()], written
 * in a text file as the line "LBRModel <nin> <nhid>", with nin ==
 * BranchingFeatures::NFeatures, followed by the nhid rows of nin weights of
 * the hidden layer, its nhid biases, the nhid weights of the output and its
 * bias. */

class LearnedBranching
{
 public:

 /// read the model from the given file; throws if it is not one
 void load( const std::string & file );

 /// read the model from the given stream, named name in the errors; throws
 /// if it is not one, and leaves the stream after the model
 void load( std::istream & in , const std::string & name );

 /// whether a model has been read
 [[nodiscard]] bool empty( void ) const { return( f_w1.empty() ); }

 /// the score of a candidate with the given features
 [[nodiscard]] double score( const BranchingFeatures::Features & x ) const;

 /// the index of the candidate the model scores best
 /** Ties go to the first one. */

 [[nodiscard]] std::size_t best(
		  const std::vector< BranchingFeatures::Features > & x ) const;

 private:

 std::vector< std::vector< double > > f_w1;  ///< weights of the hidden layer
 std::vector< double > f_b1;                 ///< biases of the hidden layer
 std::vector< double > f_w2;                 ///< weights of the output
 double f_b2 = 0;                            ///< bias of the output

 };  // end( class( LearnedBranching ) )

/*--------------------------------------------------------------------------*/
/*------------------------- CLASS BranchEstimator --------------------------*/
/*--------------------------------------------------------------------------*/
/// the estimates of the best value under the children of a branching
/** A RelaxationSolver [see ChangeSolver.h] that also derives from
 * BranchEstimator gives, right after each branch() and before any other of
 * its methods is called, an estimate of the value of the best solution of
 * the original problem in the region of each child, which an enumerative
 * Solver can use to order its open nodes (say, by a best-estimate search).
 * An estimate is no bound: the nodes are still pruned by their bounds, so that
 * a wrong estimate only changes the order of the exploration. */

class BranchEstimator
{
 public:

 virtual ~BranchEstimator() = default;   ///< destructor: does nothing

 /// the estimates of the children of the last branch()
 /** One per Change returned by the last branch(), in the same order, in
  * the sense of the problem (an estimate of a minimum is expected to be no
  * less than the bound of the child); NaN for a child without one, and an
  * empty vector if there is none at all. */

 [[nodiscard]] virtual std::vector< double > branch_estimates( void ) = 0;

 };  // end( class( BranchEstimator ) )

/*--------------------------------------------------------------------------*/
/*-------------------------- CLASS BranchBounder ---------------------------*/
/*--------------------------------------------------------------------------*/
/// the valid bounds of the children of a branching, known without solving
/** A RelaxationSolver [see ChangeSolver.h] that also derives from
 * BranchBounder may give, right after each branch() and before any other of
 * its methods is called, a valid bound on the optimal value of the original
 * problem in the region of each child, which it knows without evaluating
 * the child (say, from the state of the relaxation at the node). Unlike an
 * estimate [see BranchEstimator], such a bound may be used to prune a child
 * before it is evaluated, or to order the open nodes by bounds that are
 * tighter than that of their parent. Giving no bound is always correct, and
 * is what the base class does. */

class BranchBounder
{
 public:

 virtual ~BranchBounder() = default;    ///< destructor: does nothing

 /// the bounds of the children of the last branch()
 /** One per Change returned by the last branch(), in the same order, on the
  * side of the relaxation (a lower bound for a minimization problem); NaN
  * for a child without one, an infinite one (+ infinity for a minimization
  * problem) for a child known to be empty, and an empty vector if there is
  * none at all, which is what the base class returns. */

 [[nodiscard]] virtual std::vector< double > branch_bounds( void ) {
  return( std::vector< double >() );
  }

 };  // end( class( BranchBounder ) )

/*--------------------------------------------------------------------------*/
/*--------------------------- CLASS PseudoCosts ----------------------------*/
/*--------------------------------------------------------------------------*/
/// the pseudocosts of the candidates, and the estimates they give
/** The pseudocost \f$ \Psi^d_v \f$ of the candidate v in the direction d (0
 * "down", 1 "up") is the mean, over the branchings on v observed so far, of
 * the worsening of the bound from the node to its child in that direction
 * per unit of the distance moved by the value of v, which is \f$ x_v -
 * \lfloor x_v \rfloor \f$ down and \f$ \lceil x_v \rceil - x_v \f$ up. A
 * candidate never branched upon in a direction takes its prior, if one is
 * given, and otherwise the mean of the pseudocosts of all the candidates in
 * that direction (0 if there is none).
 *
 * The estimate of a child of a node of bound L, branched upon the candidate
 * b, is that of the best-estimate search of Benichou et al. (1971), i.e., L
 * worsened by
 * \f[
 *  \Psi^d_b \, \delta^d_b + \sum_{v \neq b} \min \{ \Psi^0_v \,
 *  \delta^0_v \, , \, \Psi^1_v \, \delta^1_v \}
 * \f]
 * for the direction d of the child and the distances \f$ \delta^d_v \f$ of
 * the candidates v: the cheapest rounding of every fractional candidate,
 * that of b being forced by the child. The ids of the candidates have to
 * name the same variable at all the nodes. */

class PseudoCosts
{
 public:

 /// the priors of the candidate of the given index, down and up, per unit
 /// of distance (NaN for none)
 using Prior = std::function< std::array< double , 2 >( std::size_t ) >;

 /// record that branching on the candidate id in the direction dir, its
 /// value moving by moved > 0, worsened the bound by worse (taken as 0 if
 /// negative)
 void record( std::size_t id , int dir , double moved , double worse );

 /// the pseudocost of the candidate id in the direction dir, or prior (if
 /// not NaN) if it has no observation in that direction
 [[nodiscard]] double get( std::size_t id , int dir , double prior ) const;

 /// whether the candidate id has an observation in the direction dir
 [[nodiscard]] bool known( std::size_t id , int dir ) const;

 /// the number of the observations recorded so far
 [[nodiscard]] unsigned long observations( void ) const {
  return( f_all[ 0 ].n + f_all[ 1 ].n );
  }

 /// the estimates of the "down" and of the "up" child of the candidate b of
 /// cands, at a node of bound node of a problem to be maximized if maximize;
 /// prior, if given, gives the priors of the candidates by their index
 [[nodiscard]] std::array< double , 2 > estimates(
				const std::vector< BranchCandidate > & cands ,
				std::size_t b , double node , bool maximize ,
				const Prior & prior = nullptr ) const;

 private:

 /// a sum of observations and their number
 struct Sum {
  double s = 0;
  unsigned long n = 0;
  };

 std::unordered_map< std::size_t , std::array< Sum , 2 > > f_sums;  ///< by id
 std::array< Sum , 2 > f_all;                 ///< of all the candidates

 };  // end( class( PseudoCosts ) )

/*--------------------------------------------------------------------------*/
/*----------------------- CLASS LearnedPseudoCosts -------------------------*/
/*--------------------------------------------------------------------------*/
/// the priors of the pseudocosts read from a file
/** Two models of LearnedBranching, written one after the other in the same
 * file: the first gives the pseudocost "down" of a candidate out of its
 * features [see BranchingFeatures::features()], the second the "up" one,
 * both over \f$ \max \{ | L | , 1 \} \f$ for the bound L of the node, so
 * that they do not depend on the scale of the data; a negative output counts
 * as 0. They are learned, e.g., from the bounds of the children that strong
 * branching computes [see StrongBranching::write_log()]. */

class LearnedPseudoCosts
{
 public:

 /// read the two models from the given file; throws if they are not there
 void load( const std::string & file );

 /// whether the models have been read
 [[nodiscard]] bool empty( void ) const { return( f_down.empty() ); }

 /// the priors, down and up, of a candidate with the given features at a
 /// node of bound node
 [[nodiscard]] std::array< double , 2 > prior(
		      const BranchingFeatures::Features & x ,
		      double node ) const;

 private:

 LearnedBranching f_down;   ///< the model of the pseudocosts "down"
 LearnedBranching f_up;     ///< the model of the pseudocosts "up"

 };  // end( class( LearnedPseudoCosts ) )

/*--------------------------------------------------------------------------*/
/*--------------------------- CLASS BranchingRule --------------------------*/
/*--------------------------------------------------------------------------*/
/// the choice of the variable to branch upon and the estimates of the
/// children, out of the components above
/** A RelaxationSolver that branches upon fractional variables owns one
 * BranchingRule, gives it its parameters [see set_strategy() and the other
 * setters] and, at each branching, the candidates of the node as
 * BranchCandidate, the id of each being the index of its variable, the same
 * at all the nodes (it names the variable for the pseudocosts); the position
 * of a candidate in the vector given is what the Evaluator of strong
 * branching is called with. The BranchingRule chooses the candidate by its
 * strategy [see strategy], gives the estimates of the children [see
 * estimates()] and learns the pseudocosts out of the bounds of the children
 * that strong branching computes and of those that the RelaxationSolver
 * observes [see observe()]. The RelaxationSolver keeps what depends on the
 * relaxation: which variables are candidates and in which order, how a child
 * is evaluated and the Change that generate the children. */

class BranchingRule
{
 public:

 /// the strategies by which the candidate is chosen [see choose()]
 enum strategy {
  eMostFractional = 0 ,  ///< the first candidate, i.e., the most fractional
  eStrongBranching = 1 , ///< the best of the first ones by strong branching
  eLearned = 2 ,         ///< the best of the first ones by a learned model
  eOnline = 3            ///< a model learned online, not handled here
  };

 /// the bounds of the "down" and of the "up" child of the candidate of the
 /// given position
 /** On the side of the relaxation (the lower one for a minimization
  * problem), +/- infinity for a child found empty, NaN for a child that is
  * not evaluated (say, for lack of time), which counts as no improvement
  * and as no observation of the pseudocosts; the RelaxationSolver is
  * expected to be back at the node afterwards. */

 using Evaluator = std::function< std::array< double , 2 >( std::size_t ) >;

 /// the fraction of the variables that are fixed at the node, computed only
 /// when a feature needs it
 using Fixed = std::function< double( void ) >;

 /// the strategy [see strategy], eMostFractional by default
 void set_strategy( int s ) { f_strategy = s; }

 /// the number of the candidates of eStrongBranching and eLearned, which
 /// must be positive when they are used [10]
 void set_strong_cands( int k ) { f_strong_cands = k; }

 /// whether estimates() gives the estimates of the pseudocosts (nonzero),
 /// which are then learned, or none (0) [0]
 void set_estimate( int e ) { f_estimate = e; }

 /// the file to which eStrongBranching appends its data, none if empty
 /// [see StrongBranching::write_log()]
 void set_strong_log( std::string file ) { f_strong_log = std::move( file ); }

 /// the file of the model of eLearned [see LearnedBranching], read at its
 /// first use
 void set_branch_model( std::string file ) {
  f_branch_model = std::move( file );
  f_model = LearnedBranching();
  }

 /// the file of the priors of the pseudocosts [see LearnedPseudoCosts], read
 /// at its first use; with none, a variable never branched upon takes the
 /// mean of the pseudocosts of the others
 void set_estimate_model( std::string file ) {
  f_estimate_model = std::move( file );
  f_pc_model = LearnedPseudoCosts();
  }

 [[nodiscard]] int get_strategy( void ) const { return( f_strategy ); }
 [[nodiscard]] int get_strong_cands( void ) const { return( f_strong_cands ); }
 [[nodiscard]] int get_estimate( void ) const { return( f_estimate ); }

 [[nodiscard]] const std::string & get_strong_log( void ) const {
  return( f_strong_log );
  }

 [[nodiscard]] const std::string & get_branch_model( void ) const {
  return( f_branch_model );
  }

 [[nodiscard]] const std::string & get_estimate_model( void ) const {
  return( f_estimate_model );
  }

 /// forget the pseudocosts and the count of the branchings (say, for a new
 /// problem), keeping the parameters and the models read
 void reset( void ) {
  f_pc = PseudoCosts();
  f_calls = 0;
  }

 /// count a new branching, the number of which strStrongLog writes
 void count_call( void ) { ++f_calls; }

 /// the number of the branchings counted so far [see count_call()]
 [[nodiscard]] unsigned long calls( void ) const { return( f_calls ); }

 /// the position in \p cands of the candidate to branch upon
 /** By the strategy: eMostFractional returns 0, the others shorten \p cands
  * to its first get_strong_cands() elements and return the one that strong
  * branching [see strong()], with \p children, or the model of eLearned
  * scores best, the data of strong branching being then written to the file
  * of set_strong_log(), if any. \p node is the bound of the node and
  * \p maximize the sense of the problem; \p log, if not nullptr, gets one
  * line per candidate of strong branching. Throws std::invalid_argument for
  * eOnline or an unknown strategy, for a non positive number of candidates
  * with a strategy that needs them, and for eLearned with no model. */

 std::size_t choose( std::vector< BranchCandidate > & cands , double node ,
		     bool maximize , const Fixed & fixed ,
		     const Evaluator & children , std::ostream * log = nullptr );

 /// strong branching on all the candidates, with the product score
 /** As StrongBranching::evaluate(), a child not evaluated by \p children
  * (NaN) counting as no improvement; with set_estimate() nonzero, the
  * bounds of the children evaluated are observations of the pseudocosts
  * [see observe()]. */

 std::vector< StrongBranching::Eval > strong(
				  const std::vector< BranchCandidate > & cands ,
				  double node , bool maximize ,
				  const Evaluator & children ,
				  std::ostream * log = nullptr );

 /// append the data of strong branching to the file of set_strong_log(),
 /// if any [see StrongBranching::write_log()]
 void write_log( const std::vector< BranchCandidate > & cands ,
		 const std::vector< StrongBranching::Eval > & evals ,
		 std::size_t chosen , double node , const Fixed & fixed ) const;

 /// the estimates of the "down" and of the "up" child of the candidate
 /// whose id is \p id, by the pseudocosts of all the candidates \p cands
 /** As PseudoCosts::estimates(), with the priors of the file of
  * set_estimate_model(), if any; throws std::logic_error if no candidate
  * has that id. */

 std::vector< double > estimates(
				  const std::vector< BranchCandidate > & cands ,
				  std::size_t id , double node , bool maximize ,
				  const Fixed & fixed );

 /// record that the bound went from \p father to \p child when the variable
 /// \p id moved by \p moved in the direction \p dir [see PseudoCosts]
 void observe( std::size_t id , int dir , double moved , double father ,
	       double child , bool maximize ) {
  f_pc.record( id , dir , moved , maximize ? father - child
		                           : child - father );
  }

 private:

 int f_strategy = eMostFractional;  ///< the strategy
 int f_strong_cands = 10;           ///< the candidates of strong branching
 int f_estimate = 0;                ///< whether the estimates are given
 std::string f_strong_log;          ///< the file of the strong branching data
 std::string f_branch_model;        ///< the file of the model of eLearned
 std::string f_estimate_model;      ///< the file of the priors
 unsigned long f_calls = 0;         ///< the branchings counted so far

 LearnedBranching f_model;          ///< the model of eLearned
 PseudoCosts f_pc;                  ///< the pseudocosts, by id
 LearnedPseudoCosts f_pc_model;     ///< the priors of the pseudocosts

 };  // end( class( BranchingRule ) )

/** @} end( group( BranchingRule_CLASSES ) ) */

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  /* BranchingRule.h included */

/*--------------------------------------------------------------------------*/
/*---------------------- End File BranchingRule.h --------------------------*/
/*--------------------------------------------------------------------------*/
