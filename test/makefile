##############################################################################
################################ makefile ####################################
##############################################################################
#                                                                            #
#   makefile of test (for core SMS++)                                        #
#                                                                            #
#   The unit tests of the core that CMake builds, each from its              #
#   tests_*.cpp; the others have a makefile of their own: Module_test        #
#   is built by makefile-Module, the test of the factory by                  #
#   ClassFactory/makefile, while PluginBuildDir_test, PluginDirPerms_test,   #
#   PluginFactories_test and ClassMap_test are scripts of CMake [see         #
#   CMakeLists.txt].                                                         #
#   LagBFunction_unit_test and Misc_unit_test are to be run from this        #
#   directory, whose files they read.                                        #
#                                                                            #
#                              Antonio Frangioni                             #
#                          Dipartimento di Informatica                       #
#                              Universita' di Pisa                           #
#                                                                            #
##############################################################################

# module name
NAME = AbstractBlock_test BlockLock_test Concurrency_test AbstractPath_test \
	ColVariable_test ReducedCost_test Configuration_unit_test Group_test \
	BlockModification_unit_test Objective_unit_test Constraint_unit_test \
	ConeConstraint_unit_test LinearConstraint_unit_test C05SumFunction_test \
	Function_test LinearFunction_test DQuadFunction_test QuadFunction_test \
	Solution_test PolyhedralFunctionBlock_unit_test Modification_test \
	PolyhedralFunction_unit_test LagBFunction_unit_test \
	BendersBFunction_unit_test BranchingRule_unit_test Misc_unit_test \
	NetCDF_test MasterProblemBlock_unit_test \
	MasterProblemBlockSolution_unit_test Runner_test

# the test of the runner under POSIX only, as in CMake, on the condition by
# which lib/makefile chooses the source of the runner
ifneq ($(OS),Windows_NT)
NAME += RunnerPosix_test
endif

# basic directory
DIR = .

# common flags
COMMON_SW = -std=c++20 $(SMSppSWERR)

# debug switches
SW_DEBUG = -g $(SMSppSWDBG) -fno-inline $(COMMON_SW)
# debug switches with address sanitizer and extra pedantic warning
SW_DEBUG_ASAN = -g3 $(SMSppSWDBG) -fno-inline $(COMMON_SW) \
	-fsanitize=undefined -fsanitize=address -fno-omit-frame-pointer \
	-Wpedantic -Wextra -Wno-unused-parameter
# production switches
SW_RELEASE = -O3 $(COMMON_SW) -DNDEBUG

# compiler
CC = clang++

# default target- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

default: release

# debug target- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

debug: SW = $(SW_DEBUG)
debug: $(NAME)

# debug_asan target - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

debug_asan: SW = $(SW_DEBUG_ASAN)
debug_asan: $(NAME)

# release target- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

release: SW = $(SW_RELEASE)
release: $(NAME)

# clean target- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

clean::
	rm -f $(DIR)/*.o $(DIR)/*~ $(DIR)/*.nc4 $(NAME)

# define & include the necessary modules- - - - - - - - - - - - - - - - - - -
# each module outputs some macros to be used here:
# *OBJ is the final object(s) / library
# *LIB is the external libraries + -L< libdirs >
# *H   is the list of all include files
# *INC is the -I< include directories >

# core SMS++
SMS++SDR = ..
include $(SMS++SDR)/lib/makefile-c

# main module (linking phase) - - - - - - - - - - - - - - - - - - - - - - - -

# object files
MOBJ =  $(SMS++OBJ)

# libraries
MLIB =  $(SMS++LIB)

$(DIR)/AbstractBlock_test: $(MOBJ) $(DIR)/tests_AbstractBlock.o
	$(CC) -o $@ $(DIR)/tests_AbstractBlock.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/BlockLock_test: $(MOBJ) $(DIR)/tests_BlockLock.o
	$(CC) -o $@ $(DIR)/tests_BlockLock.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Concurrency_test: $(MOBJ) $(DIR)/tests_Concurrency.o
	$(CC) -o $@ $(DIR)/tests_Concurrency.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/AbstractPath_test: $(MOBJ) $(DIR)/tests_AbstractPath.o
	$(CC) -o $@ $(DIR)/tests_AbstractPath.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/ColVariable_test: $(MOBJ) $(DIR)/tests_ColVariable.o
	$(CC) -o $@ $(DIR)/tests_ColVariable.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/ReducedCost_test: $(MOBJ) $(DIR)/tests_ReducedCost.o
	$(CC) -o $@ $(DIR)/tests_ReducedCost.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Configuration_unit_test: $(MOBJ) $(DIR)/tests_Configuration.o
	$(CC) -o $@ $(DIR)/tests_Configuration.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Group_test: $(MOBJ) $(DIR)/tests_Group.o
	$(CC) -o $@ $(DIR)/tests_Group.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/BlockModification_unit_test: $(MOBJ) $(DIR)/tests_BlockModification.o
	$(CC) -o $@ $(DIR)/tests_BlockModification.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Objective_unit_test: $(MOBJ) $(DIR)/tests_Objective.o
	$(CC) -o $@ $(DIR)/tests_Objective.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Constraint_unit_test: $(MOBJ) $(DIR)/tests_Constraint.o
	$(CC) -o $@ $(DIR)/tests_Constraint.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/ConeConstraint_unit_test: $(MOBJ) $(DIR)/tests_ConeConstraint.o
	$(CC) -o $@ $(DIR)/tests_ConeConstraint.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/LinearConstraint_unit_test: $(MOBJ) $(DIR)/tests_LinearConstraint.o
	$(CC) -o $@ $(DIR)/tests_LinearConstraint.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/C05SumFunction_test: $(MOBJ) $(DIR)/tests_C05SumFunction.o
	$(CC) -o $@ $(DIR)/tests_C05SumFunction.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Function_test: $(MOBJ) $(DIR)/tests_Function.o
	$(CC) -o $@ $(DIR)/tests_Function.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/LinearFunction_test: $(MOBJ) $(DIR)/tests_LinearFunction.o
	$(CC) -o $@ $(DIR)/tests_LinearFunction.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/DQuadFunction_test: $(MOBJ) $(DIR)/tests_DQuadFunction.o
	$(CC) -o $@ $(DIR)/tests_DQuadFunction.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/QuadFunction_test: $(MOBJ) $(DIR)/tests_QuadFunction.o
	$(CC) -o $@ $(DIR)/tests_QuadFunction.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Solution_test: $(MOBJ) $(DIR)/tests_Solution.o
	$(CC) -o $@ $(DIR)/tests_Solution.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/PolyhedralFunctionBlock_unit_test: $(MOBJ) \
	$(DIR)/tests_PolyhedralFunctionBlock.o
	$(CC) -o $@ $(DIR)/tests_PolyhedralFunctionBlock.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/MasterProblemBlock_unit_test: $(MOBJ) $(DIR)/tests_MasterProblemBlock.o
	$(CC) -o $@ $(DIR)/tests_MasterProblemBlock.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/MasterProblemBlockSolution_unit_test: $(MOBJ) \
	$(DIR)/tests_MasterProblemBlockSolution.o
	$(CC) -o $@ $(DIR)/tests_MasterProblemBlockSolution.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Modification_test: $(MOBJ) $(DIR)/tests_Modification.o
	$(CC) -o $@ $(DIR)/tests_Modification.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/PolyhedralFunction_unit_test: $(MOBJ) $(DIR)/tests_PolyhedralFunction.o
	$(CC) -o $@ $(DIR)/tests_PolyhedralFunction.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/LagBFunction_unit_test: $(MOBJ) $(DIR)/tests_LagBFunction.o
	$(CC) -o $@ $(DIR)/tests_LagBFunction.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/BendersBFunction_unit_test: $(MOBJ) $(DIR)/tests_BendersBFunction.o
	$(CC) -o $@ $(DIR)/tests_BendersBFunction.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/BranchingRule_unit_test: $(MOBJ) $(DIR)/tests_BranchingRule.o
	$(CC) -o $@ $(DIR)/tests_BranchingRule.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Misc_unit_test: $(MOBJ) $(DIR)/tests_Misc.o
	$(CC) -o $@ $(DIR)/tests_Misc.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/NetCDF_test: $(MOBJ) $(DIR)/tests_NetCDF.o
	$(CC) -o $@ $(DIR)/tests_NetCDF.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/Runner_test: $(MOBJ) $(DIR)/tests_Runner.o
	$(CC) -o $@ $(DIR)/tests_Runner.o $(MOBJ) $(MLIB) $(SW)

$(DIR)/RunnerPosix_test: $(MOBJ) $(DIR)/tests_RunnerPosix.o
	$(CC) -o $@ $(DIR)/tests_RunnerPosix.o $(MOBJ) $(MLIB) $(SW)
# dependencies: every .o from its .cpp + every recursively included .h- - - -

# include directives
MINC =  $(SMS++INC)

# includes, those of the tests among them
MH =    $(SMS++H) $(DIR)/TestAssert.h $(DIR)/AbstractBlockGenerator.h

# compile command

$(DIR)/tests_AbstractBlock.o: $(DIR)/tests_AbstractBlock.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_BlockLock.o: $(DIR)/tests_BlockLock.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Concurrency.o: $(DIR)/tests_Concurrency.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_AbstractPath.o: $(DIR)/tests_AbstractPath.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_ColVariable.o: $(DIR)/tests_ColVariable.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_ReducedCost.o: $(DIR)/tests_ReducedCost.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Configuration.o: $(DIR)/tests_Configuration.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Group.o: $(DIR)/tests_Group.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_BlockModification.o: $(DIR)/tests_BlockModification.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Objective.o: $(DIR)/tests_Objective.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Constraint.o: $(DIR)/tests_Constraint.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_ConeConstraint.o: $(DIR)/tests_ConeConstraint.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_LinearConstraint.o: $(DIR)/tests_LinearConstraint.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_C05SumFunction.o: $(DIR)/tests_C05SumFunction.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Function.o: $(DIR)/tests_Function.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_LinearFunction.o: $(DIR)/tests_LinearFunction.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_DQuadFunction.o: $(DIR)/tests_DQuadFunction.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_QuadFunction.o: $(DIR)/tests_QuadFunction.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Solution.o: $(DIR)/tests_Solution.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_PolyhedralFunctionBlock.o: \
	$(DIR)/tests_PolyhedralFunctionBlock.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_MasterProblemBlock.o: $(DIR)/tests_MasterProblemBlock.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_MasterProblemBlockSolution.o: \
	$(DIR)/tests_MasterProblemBlockSolution.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Modification.o: $(DIR)/tests_Modification.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_PolyhedralFunction.o: $(DIR)/tests_PolyhedralFunction.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_LagBFunction.o: $(DIR)/tests_LagBFunction.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_BendersBFunction.o: $(DIR)/tests_BendersBFunction.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_BranchingRule.o: $(DIR)/tests_BranchingRule.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Misc.o: $(DIR)/tests_Misc.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_NetCDF.o: $(DIR)/tests_NetCDF.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_Runner.o: $(DIR)/tests_Runner.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)

$(DIR)/tests_RunnerPosix.o: $(DIR)/tests_RunnerPosix.cpp $(MH)
	$(CC) -c $*.cpp -o $@ $(MINC) $(SW)
# distclean target- - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

distclean: clean

# phony targets - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -

.PHONY: debug debug_asan release clean distclean

############################ End of makefile #################################
