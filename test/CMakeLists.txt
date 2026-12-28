# --------------------------------------------------------------------------- #
#    CMake file for SMS++/test                                                #
#                                                                             #
#    In this file we define the unit tests for this library.                  #
#    Tests that should be supported by ctest executable must be added         #
#    with the add_test() command.                                             #
#                                                                             #
#                                Donato Meoli                                 #
#                         Dipartimento di Informatica                         #
#                             Universita' di Pisa                             #
# --------------------------------------------------------------------------- #

# The classes of the modules register themselves in the factories from
# static objects, which nothing here names: a shared library is kept by
# what its module asks of the linker, while an archive has to be taken
# whole [see cmake/SMSppModule.cmake].
smspp_keep_modules()

# Utility function to standardize installation and runtime dependency handling
# for SMS++ tests.
function(smspp_install target_name)
    smspp_copy_runtime(${target_name})

    #[[install(TARGETS ${target_name}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})]]
endfunction()

# ----- Standard unit tests ------------------------------------------------- #
add_executable(ClassFactory_test ClassFactory/main.cpp)
target_link_libraries(ClassFactory_test PRIVATE SMS++::SMS++)
smspp_install(ClassFactory_test)
add_test(NAME ClassFactory_test
         COMMAND ClassFactory_test)

add_executable(AbstractBlock_test tests_AbstractBlock.cpp)
target_link_libraries(AbstractBlock_test PRIVATE SMS++::SMS++)
smspp_install(AbstractBlock_test)
add_test(NAME AbstractBlock_test
         COMMAND AbstractBlock_test)

add_executable(BlockLock_test tests_BlockLock.cpp)
target_link_libraries(BlockLock_test PRIVATE SMS++::SMS++)
smspp_install(BlockLock_test)
add_test(NAME BlockLock_test
         COMMAND BlockLock_test)

add_executable(Concurrency_test tests_Concurrency.cpp)
target_link_libraries(Concurrency_test PRIVATE SMS++::SMS++)
smspp_install(Concurrency_test)
add_test(NAME Concurrency_test
         COMMAND Concurrency_test)

add_executable(AbstractPath_test tests_AbstractPath.cpp)
target_link_libraries(AbstractPath_test PRIVATE SMS++::SMS++)
smspp_install(AbstractPath_test)
add_test(NAME AbstractPath_test
         COMMAND AbstractPath_test)

add_executable(ColVariable_test tests_ColVariable.cpp)
target_link_libraries(ColVariable_test PRIVATE SMS++::SMS++)
smspp_install(ColVariable_test)
add_test(NAME ColVariable_test
         COMMAND ColVariable_test)

add_executable(ReducedCost_test tests_ReducedCost.cpp)
target_link_libraries(ReducedCost_test PRIVATE SMS++::SMS++)
smspp_install(ReducedCost_test)
add_test(NAME ReducedCost_test
         COMMAND ReducedCost_test)

add_executable(Configuration_unit_test tests_Configuration.cpp)
target_link_libraries(Configuration_unit_test PRIVATE SMS++::SMS++)
smspp_install(Configuration_unit_test)
add_test(NAME Configuration_unit_test
         COMMAND Configuration_unit_test)

add_executable(Group_test tests_Group.cpp)
target_link_libraries(Group_test PRIVATE SMS++::SMS++)
smspp_install(Group_test)
add_test(NAME Group_test
         COMMAND Group_test)

add_executable(BlockModification_unit_test tests_BlockModification.cpp)
target_link_libraries(BlockModification_unit_test PRIVATE SMS++::SMS++)
smspp_install(BlockModification_unit_test)
add_test(NAME BlockModification_unit_test
         COMMAND BlockModification_unit_test)

add_executable(Objective_unit_test tests_Objective.cpp)
target_link_libraries(Objective_unit_test PRIVATE SMS++::SMS++)
smspp_install(Objective_unit_test)
add_test(NAME Objective_unit_test
         COMMAND Objective_unit_test)

add_executable(Constraint_unit_test tests_Constraint.cpp)
target_link_libraries(Constraint_unit_test PRIVATE SMS++::SMS++)
smspp_install(Constraint_unit_test)
add_test(NAME Constraint_unit_test
         COMMAND Constraint_unit_test)

add_executable(ConeConstraint_unit_test tests_ConeConstraint.cpp)
target_link_libraries(ConeConstraint_unit_test PRIVATE SMS++::SMS++)
smspp_install(ConeConstraint_unit_test)
add_test(NAME ConeConstraint_unit_test
         COMMAND ConeConstraint_unit_test)

add_executable(LinearConstraint_unit_test tests_LinearConstraint.cpp)
target_link_libraries(LinearConstraint_unit_test PRIVATE SMS++::SMS++)
smspp_install(LinearConstraint_unit_test)
add_test(NAME LinearConstraint_unit_test
         COMMAND LinearConstraint_unit_test)

add_executable(C05SumFunction_test tests_C05SumFunction.cpp)
target_link_libraries(C05SumFunction_test PRIVATE SMS++::SMS++)
smspp_install(C05SumFunction_test)
add_test(NAME C05SumFunction_test
         COMMAND C05SumFunction_test)

add_executable(Function_test tests_Function.cpp)
target_link_libraries(Function_test PRIVATE SMS++::SMS++)
smspp_install(Function_test)
add_test(NAME Function_test
         COMMAND Function_test)

add_executable(LinearFunction_test tests_LinearFunction.cpp)
target_link_libraries(LinearFunction_test PRIVATE SMS++::SMS++)
smspp_install(LinearFunction_test)
add_test(NAME LinearFunction_test
         COMMAND LinearFunction_test)

add_executable(DQuadFunction_test tests_DQuadFunction.cpp)
target_link_libraries(DQuadFunction_test PRIVATE SMS++::SMS++)
smspp_install(DQuadFunction_test)
add_test(NAME DQuadFunction_test
         COMMAND DQuadFunction_test)

add_executable(QuadFunction_test tests_QuadFunction.cpp)
target_link_libraries(QuadFunction_test PRIVATE SMS++::SMS++)
smspp_install(QuadFunction_test)
add_test(NAME QuadFunction_test
         COMMAND QuadFunction_test)

add_executable(Solution_test tests_Solution.cpp)
target_link_libraries(Solution_test PRIVATE SMS++::SMS++)
smspp_install(Solution_test)
add_test(NAME Solution_test
         COMMAND Solution_test)

add_executable(PolyhedralFunctionBlock_unit_test
               tests_PolyhedralFunctionBlock.cpp)
target_link_libraries(PolyhedralFunctionBlock_unit_test PRIVATE SMS++::SMS++)
smspp_install(PolyhedralFunctionBlock_unit_test)
add_test(NAME PolyhedralFunctionBlock_unit_test
         COMMAND PolyhedralFunctionBlock_unit_test)

add_executable(MasterProblemBlock_unit_test tests_MasterProblemBlock.cpp)
target_link_libraries(MasterProblemBlock_unit_test PRIVATE SMS++::SMS++)
smspp_install(MasterProblemBlock_unit_test)
add_test(NAME MasterProblemBlock_unit_test
         COMMAND MasterProblemBlock_unit_test)

add_executable(MasterProblemBlockSolution_unit_test
               tests_MasterProblemBlockSolution.cpp)
target_link_libraries(MasterProblemBlockSolution_unit_test PRIVATE SMS++::SMS++)
smspp_install(MasterProblemBlockSolution_unit_test)
add_test(NAME MasterProblemBlockSolution_unit_test
         COMMAND MasterProblemBlockSolution_unit_test)

add_executable(Modification_test tests_Modification.cpp)
target_link_libraries(Modification_test PRIVATE SMS++::SMS++)
smspp_install(Modification_test)
add_test(NAME Modification_test
         COMMAND Modification_test)

add_executable(PolyhedralFunction_unit_test tests_PolyhedralFunction.cpp)
target_link_libraries(PolyhedralFunction_unit_test PRIVATE SMS++::SMS++)
smspp_install(PolyhedralFunction_unit_test)
add_test(NAME PolyhedralFunction_unit_test
         COMMAND PolyhedralFunction_unit_test)

add_executable(LagBFunction_unit_test tests_LagBFunction.cpp)
target_link_libraries(LagBFunction_unit_test PRIVATE SMS++::SMS++)
smspp_install(LagBFunction_unit_test)
add_test(NAME LagBFunction_unit_test
         COMMAND LagBFunction_unit_test
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(BendersBFunction_unit_test tests_BendersBFunction.cpp)
target_link_libraries(BendersBFunction_unit_test PRIVATE SMS++::SMS++)
smspp_install(BendersBFunction_unit_test)
add_test(NAME BendersBFunction_unit_test
         COMMAND BendersBFunction_unit_test
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(BranchingRule_unit_test tests_BranchingRule.cpp)
target_link_libraries(BranchingRule_unit_test PRIVATE SMS++::SMS++)
smspp_install(BranchingRule_unit_test)
add_test(NAME BranchingRule_unit_test
         COMMAND BranchingRule_unit_test)

add_executable(Misc_unit_test tests_Misc.cpp)
target_link_libraries(Misc_unit_test PRIVATE SMS++::SMS++)
smspp_install(Misc_unit_test)
add_test(NAME Misc_unit_test
         COMMAND Misc_unit_test
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# The runner of the external commands, which runs the test itself [see
# tests_Runner.cpp], and under POSIX its descriptors, the processes left in
# its group and its signals, also with the two ways of closing the
# descriptors that a recent glibc never takes [see SMSppRunnerClose.h].
add_executable(Runner_test tests_Runner.cpp)
target_link_libraries(Runner_test PRIVATE SMS++::SMS++)
smspp_install(Runner_test)
add_test(NAME Runner_test
         COMMAND Runner_test)
if (NOT WIN32)
    add_executable(RunnerPosix_test tests_RunnerPosix.cpp)
    target_link_libraries(RunnerPosix_test PRIVATE SMS++::SMS++)
    smspp_install(RunnerPosix_test)
    foreach (_close "" 1 2)
        add_test(NAME RunnerPosix_test${_close}
                 COMMAND RunnerPosix_test)
        set_tests_properties(RunnerPosix_test${_close} PROPERTIES
                ENVIRONMENT "SMSpp_RUNNER_CLOSE=${_close}")
    endforeach ()
endif ()

add_executable(NetCDF_test tests_NetCDF.cpp)
target_link_libraries(NetCDF_test PRIVATE SMS++::SMS++)
smspp_install(NetCDF_test)
add_test(NAME NetCDF_test
         COMMAND NetCDF_test)

# whether the core is a static library [see the tests below]
get_target_property(_type SMS++::SMS++ TYPE)
if (_type STREQUAL "STATIC_LIBRARY")
    set(_static TRUE)
else ()
    set(_static FALSE)
endif ()

# The directory of the plugins of the build tree is read by a program of the
# tree and not by one of an installed core [see PluginBuildDir.cmake], and a
# directory of the tables is not read where others may write in it [see
# PluginDirPerms.cmake].
add_executable(PluginBuildDir_probe tests_PluginBuildDir.cpp)
target_link_libraries(PluginBuildDir_probe PRIVATE SMS++::SMS++)
smspp_install(PluginBuildDir_probe)
if (NOT CMAKE_CROSSCOMPILING)
    # the paths by which the dependencies are found, for the builds of the
    # test, in a file of initial cache entries
    set(_init "${CMAKE_CURRENT_BINARY_DIR}/PluginBuildDir-init.cmake")
    file(WRITE "${_init}" "")
    foreach (_var CMAKE_PREFIX_PATH BOOST_ROOT Eigen3_ROOT netCDF_ROOT
             netCDFCxx_ROOT CMAKE_TOOLCHAIN_FILE VCPKG_TARGET_TRIPLET
             VCPKG_INSTALLED_DIR)
        if (${_var})
            file(APPEND "${_init}"
                 "set(${_var} [[${${_var}}]] CACHE STRING \"\")\n")
        endif ()
    endforeach ()
    add_test(NAME PluginBuildDir_test
             COMMAND ${CMAKE_COMMAND}
             -DPROBE=$<TARGET_FILE:PluginBuildDir_probe>
             -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests_PluginBuildDir.cpp
             -DCLASSMAP_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/tests_ClassMap.cpp
             -DSTATIC=${_static}
             -DCORE=${PROJECT_BINARY_DIR}
             -DPLUGIN_DIR=${SMSpp_PLUGIN_DIR}
             -DCONFIG=$<CONFIG>
             -DGENERATOR=${CMAKE_GENERATOR}
             -DPLATFORM=${CMAKE_GENERATOR_PLATFORM}
             -DCXX=${CMAKE_CXX_COMPILER}
             "-DCXXFLAGS=${CMAKE_CXX_FLAGS}"
             "-DLDFLAGS=${CMAKE_EXE_LINKER_FLAGS}"
             -DINIT=${_init}
             -DSOURCE_ROOT=${PROJECT_SOURCE_DIR}
             -DMAKE=${CMAKE_MAKE_PROGRAM}
             -P ${CMAKE_CURRENT_SOURCE_DIR}/PluginBuildDir.cmake)
    set_tests_properties(PluginBuildDir_test PROPERTIES TIMEOUT 3600)
endif ()
add_test(NAME PluginDirPerms_test
         COMMAND ${CMAKE_COMMAND}
         -DPROBE=$<TARGET_FILE:PluginBuildDir_probe>
         -P ${CMAKE_CURRENT_SOURCE_DIR}/PluginDirPerms.cmake)

# The factories of Configuration, Solution, Change and State load the plugin
# that registers a class they do not hold, as those of Block and Solver do
# [see PluginFactories.cmake]; the plugin and its table stay out of the
# directory of the plugins of the build tree, which every program reads, and
# a static core makes no plugin.
if (NOT _static AND NOT CMAKE_CROSSCOMPILING)
    add_executable(PluginFactories_probe tests_PluginFactories.cpp)
    target_link_libraries(PluginFactories_probe PRIVATE SMS++::SMS++)
    smspp_install(PluginFactories_probe)
    add_library(PluginFactories_plugin SHARED tests_PluginFactories_plugin.cpp)
    target_link_libraries(PluginFactories_plugin PRIVATE SMS++::SMS++)
    set(_out "${CMAKE_CURRENT_BINARY_DIR}/PluginFactories")
    set_target_properties(PluginFactories_plugin PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY "${_out}$<0:>"
            RUNTIME_OUTPUT_DIRECTORY "${_out}$<0:>")
    _smspp_plugin_tables(PluginFactories_plugin
            "$<TARGET_FILE_DIR:PluginFactories_plugin>/PluginFactories.smspp")
    add_dependencies(PluginFactories_probe PluginFactories_plugin)
    add_test(NAME PluginFactories_test
             COMMAND ${CMAKE_COMMAND}
             -DPROBE=$<TARGET_FILE:PluginFactories_probe>
             -DPLUGIN=$<TARGET_FILE:PluginFactories_plugin>
             -P ${CMAKE_CURRENT_SOURCE_DIR}/PluginFactories.cmake)
    unset(_out)
endif ()

# A class of a module that is not there gives the line that says how to get
# it [see ClassMap.cmake].
add_executable(ClassMap_probe tests_ClassMap.cpp)
target_link_libraries(ClassMap_probe PRIVATE SMS++::SMS++)
smspp_install(ClassMap_probe)
file(REAL_PATH "${CMAKE_BINARY_DIR}" _tree)
add_test(NAME ClassMap_test
         COMMAND ${CMAKE_COMMAND}
         -DPROBE=$<TARGET_FILE:ClassMap_probe>
         -DTREE=${_tree}
         -DSTATIC=${_static}
         -DUMBRELLA=${SMSpp_UMBRELLA_TREE}
         -DCONFIG=$<CONFIG>
         -DWORK=${CMAKE_CURRENT_BINARY_DIR}
         -DCHANNELS=${PROJECT_SOURCE_DIR}/lib/channels.tsv
         -P ${CMAKE_CURRENT_SOURCE_DIR}/ClassMap.cmake)
unset(_type)
unset(_static)
unset(_tree)

if (SMSpp_BUILD_MODULE)
    add_executable(Module_test tests_Module.cpp)
    target_link_libraries(Module_test PRIVATE SMS++::SMS++_module)
    smspp_install(Module_test)
    add_test(NAME Module_test
             COMMAND Module_test)
endif ()

# ----- the label of the tests of the core ---------------------------------- #
# The label lets the umbrella select the tests of the core with
# `ctest -L SMS++` (see tests/cmake/TestLabels.cmake in the umbrella for the
# system tests that exercise it).
get_property(_tests DIRECTORY PROPERTY TESTS)
if (_tests)
    set_tests_properties(${_tests} PROPERTIES LABELS "${modName}")
endif ()

# --------------------------------------------------------------------------- #
