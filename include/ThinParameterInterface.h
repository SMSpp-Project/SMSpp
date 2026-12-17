/*--------------------------------------------------------------------------*/
/*---------------------- File ThinParameterInterface.h ---------------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * Header file for the ThinParameterInterface class, a thin base class for
 * objects in SMS++ whose data may depend on the values of an ordered set
 * of "parameter" Variable.
 *
 * \author Enrico Calandrini \n
 *         EDF R&D, OSIRIS Department, R36 Group \n
 *         Mines Paris - PSL, Centre de Mathematiques Appliquees (CMA) \n
 * 
 * \author Antonio Frangioni \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 */
/*--------------------------------------------------------------------------*/
/*----------------------------- DEFINITIONS --------------------------------*/
/*--------------------------------------------------------------------------*/

#ifndef SMSPP_THINPARAMETERINTERFACE_H
 #define SMSPP_THINPARAMETERINTERFACE_H

/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "Modification.h"

#include <vector>

/*--------------------------------------------------------------------------*/
/*--------------------------- NAMESPACE ------------------------------------*/
/*--------------------------------------------------------------------------*/

/// namespace for the Structured Modeling System++ (SMS++)
namespace SMSpp_di_unipi_it
{
class ColVariable;  // forward declaration of ColVariable

/*--------------------------------------------------------------------------*/
/*--------------------- CLASS ThinParameterInterface -----------------------*/
/*--------------------------------------------------------------------------*/
/*--------------------------- GENERAL NOTES --------------------------------*/
/*--------------------------------------------------------------------------*/
/// base class for objects depending on a set of "parameter" Variable
/** A Block or a Function may use the values of some ColVariable as data.
 * For instance, in a Function \f$ f( x ; p ) \f$ the Variable in \f$ x \f$
 * are "active", whereas those in \f$ p \f$ are taken as given when the
 * Function is evaluated. A Variable acting as a parameter of one Function
 * may well be "active" in another one.
 *
 * Which data depend on the parameter Variable, and how, is for the
 * :ThinParameterInterface to say. The interface makes no provision for
 * storing the pointers to the Variable. For instance, a Block may just
 * pass them on to a Function and refer to it when asked for them.
 *
 * The default implementations suit an object taking no parameter
 * Variable. */

class ThinParameterInterface
{
/*--------------------------------------------------------------------------*/
/*----------------------- PUBLIC PART OF THE CLASS -------------------------*/
/*--------------------------------------------------------------------------*/

 public:
/*--------------------------------------------------------------------------*/
/*---------------------------- PUBLIC TYPES --------------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Public Types
 *  @{ */

 /// type of the indices of the parameter Variable
 using ParameterIndex = unsigned int;

 /// an ordered vector of pointers to the parameter Variable
 using ParameterVector = std::vector< ColVariable * >;

/** @} ---------------------------------------------------------------------*/
/*--------------------- CONSTRUCTOR AND DESTRUCTOR -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Constructor and destructor
 *  @{ */

 /// default constructor
 ThinParameterInterface() = default;

/*--------------------------------------------------------------------------*/
 /// virtual destructor
 virtual ~ThinParameterInterface() = default;

/** @} ---------------------------------------------------------------------*/
/*-------------------------- OTHER INITIALIZATIONS -------------------------*/
/*--------------------------------------------------------------------------*/
/** @name Other initializations
 *  @{ */

 /// gives the object its parameter Variable
 /** If the object accepts \p p, returns true. Upon return,
  * get_num_parameter_var() is p.size() and get_parameter_var( i ) is
  * p[ i ] for all valid indices i. The order may be significant.
  *
  * The object takes no ownership of the ColVariable. It keeps a copy
  * of the pointers it needs, so that the caller may dispose of the
  * vector \p p upon return. The caller must ensure that the ColVariable
  * remain valid for as long as the object refers to them.
  *
  * This method is intended for use during initialization, before any
  * change to the data would require issuing a Modification.
  *
  * An object taking no parameter Variable returns false and leaves its
  * data unchanged. This is what the base class does. A derived class
  * accepting parameter Variable may throw if \p p is invalid. */

 virtual bool
 set_parameter_variables( [[maybe_unused]] const ParameterVector & p ) {
  return( false );
  }

/** @} ---------------------------------------------------------------------*/
/*----------- METHODS FOR READING THE SET OF "PARAMETER" Variable ----------*/
/*--------------------------------------------------------------------------*/
/** @name Methods for reading the set of "parameter" Variable
 *  @{ */

 /// returns the number of parameter Variable
 [[nodiscard]] virtual ParameterIndex get_num_parameter_var( void ) const {
  return( 0 );
  }

/*--------------------------------------------------------------------------*/
 /// returns a pointer to the i-th parameter Variable
 /** The caller must ensure that \p i is smaller than
  * get_num_parameter_var(). The base class returns nullptr. */

 [[nodiscard]] virtual ColVariable *
 get_parameter_var( [[maybe_unused]] ParameterIndex i ) const {
  return( nullptr );
  }

/** @} ---------------------------------------------------------------------*/
/*------------------ UPDATING THE DATA OF THE OBJECT -----------------------*/
/*--------------------------------------------------------------------------*/
/** @name Updating the data of the object
 *  @{ */

 /// updates the data depending on the values of the parameter Variable
 /** Changing the value of a ColVariable does not issue a Modification.
  * Hence, whenever the values of the parameter Variable change, the
  * caller is responsible for calling this method before the affected
  * data are used again.
  *
  * The object reads the current values of the parameter Variable and
  * updates the data depending on them. Any resulting Modification is
  * issued according to \p issueMod [see Observer::make_par()].
  *
  * The base class implementation does nothing. */

 virtual void
 update_from_parameters( [[maybe_unused]] ModParam issueMod = eModBlck ) { }

/** @} ---------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

 };  // end( class( ThinParameterInterface ) )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

}  // end( namespace SMSpp_di_unipi_it )

/*--------------------------------------------------------------------------*/
/*--------------------------------------------------------------------------*/

#endif  // SMSPP_THINPARAMETERINTERFACE_H

/*--------------------------------------------------------------------------*/
/*------------------- End File ThinParameterInterface.h --------------------*/
/*--------------------------------------------------------------------------*/