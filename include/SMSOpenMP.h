/*--------------------------------------------------------------------------*/
/*--------------------------- File SMSOpenMP.h -----------------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file with OMPThreadsScope, the scope in which the OpenMP regions
 * that the calling thread opens have a given number of threads, for the
 * code of SMS++ that calls a library parallelized by OpenMP.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*------------------------------ DEFINITIONS -------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef __SMSOpenMP
 #define __SMSOpenMP
                      /* self-identification: #endif at the end of the file */

/*--------------------------------------------------------------------------*/
/*-------------------------------- INCLUDES --------------------------------*/
/*--------------------------------------------------------------------------*/

#include <omp.h>

/*--------------------------------------------------------------------------*/
/*------------------------------- NAMESPACE --------------------------------*/
/*--------------------------------------------------------------------------*/
/// namespace for the Structured Modeling System++ (SMS++)

namespace SMSpp_di_unipi_it
{
/*--------------------------------------------------------------------------*/
/*---------------------------- OMPThreadsScope -----------------------------*/
/*--------------------------------------------------------------------------*/
/// the number of OpenMP threads of the calling thread, for a scope
/** Sets the number of threads of the OpenMP regions that the calling thread
 * opens [see omp_set_num_threads()] to \p n, if positive, and puts back the
 * number it had before when the scope is left, also by an exception; 0
 * leaves it as it is. It serves the code that calls a library whose
 * parallel loops have no number of threads of their own, and so take that
 * of OpenMP (OMP_NUM_THREADS, by default the number of cores): e.g.,
 * 1 when the callbacks that the loops run cannot run together. Only the
 * functions of the OpenMP runtime are called, so the code that uses it
 * needs <omp.h> and the runtime, but not to be compiled with OpenMP. */

class OMPThreadsScope {
 public:
  explicit OMPThreadsScope( int n ) : f_old( n > 0 ? omp_get_max_threads()
                                                    : 0 ) {
   if( n > 0 )
    omp_set_num_threads( n );
   }

  OMPThreadsScope( const OMPThreadsScope & ) = delete;
  OMPThreadsScope & operator=( const OMPThreadsScope & ) = delete;

  ~OMPThreadsScope() {
   if( f_old > 0 )
    omp_set_num_threads( f_old );
   }

 private:
  int f_old;  ///< the number to put back, 0 for none
 };

/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/

#endif  /* SMSOpenMP.h included */

/*--------------------------------------------------------------------------*/
/*------------------------- End File SMSOpenMP.h ---------------------------*/
/*--------------------------------------------------------------------------*/
