/*--------------------------------------------------------------------------*/
/*------------------- File tests_PluginFactories_plugin.cpp ----------------*/
/*--------------------------------------------------------------------------*/
/** @file
 * The plugin of PluginFactories.cmake: a shared library that nothing links,
 * which registers one class in each of the factories of Configuration,
 * Solution, Change and State, so that the probe of tests_PluginFactories.cpp
 * constructs them by name with no :Block and no :Solver of the plugin.
 *
 * \author Donato Meoli \n
 *         Dipartimento di Informatica \n
 *         Universita' di Pisa \n
 *
 * \copyright &copy; by Donato Meoli
 */
/*--------------------------------------------------------------------------*/
/*------------------------------ INCLUDES ----------------------------------*/
/*--------------------------------------------------------------------------*/

#include "Change.h"
#include "Configuration.h"
#include "Solution.h"
#include "ThinComputeInterface.h"

/*--------------------------------------------------------------------------*/
/*------------------------- NAMESPACE AND USING ----------------------------*/
/*--------------------------------------------------------------------------*/

using namespace SMSpp_di_unipi_it;

/*--------------------------------------------------------------------------*/
/*-------------------------------- CLASSES ---------------------------------*/
/*--------------------------------------------------------------------------*/

/// a :Configuration that holds nothing

class SMSppPluginTestConfiguration : public Configuration {
 public:
 [[nodiscard]] Configuration * clone( void ) const override {
  return( new SMSppPluginTestConfiguration );
  }

 protected:
 void load( std::istream & ) override {}

 private:
 SMSpp_insert_in_factory_h;
 };

/*--------------------------------------------------------------------------*/
/// a :Solution that holds nothing

class SMSppPluginTestSolution : public Solution {
 private:
 SMSpp_insert_in_factory_h;
 };

/*--------------------------------------------------------------------------*/
/// a :Change that changes nothing

class SMSppPluginTestChange : public Change {
 public:
 void deserialize( const netCDF::NcGroup & ) override {}

 Change * apply( Block * , bool , ModParam , ModParam ) override {
  return( nullptr );
  }

 private:
 SMSpp_insert_in_factory_h;
 };

/*--------------------------------------------------------------------------*/
/// a :State that holds nothing

class SMSppPluginTestState : public State {
 public:
 void deserialize( const netCDF::NcGroup & ) override {}

 private:
 SMSpp_insert_in_factory_h;
 };

/*--------------------------------------------------------------------------*/
/*------------------------- FACTORY MANAGEMENT -----------------------------*/
/*--------------------------------------------------------------------------*/

SMSpp_insert_in_factory_cpp_0( SMSppPluginTestConfiguration );

SMSpp_insert_in_factory_cpp_0( SMSppPluginTestSolution );

SMSpp_insert_in_factory_cpp_0( SMSppPluginTestChange );

SMSpp_insert_in_factory_cpp_0( SMSppPluginTestState );

/*--------------------------------------------------------------------------*/
/*---------------- End File tests_PluginFactories_plugin.cpp ---------------*/
/*--------------------------------------------------------------------------*/
