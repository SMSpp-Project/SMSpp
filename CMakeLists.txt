# --------------------------------------------------------------------------- #
#    Main CMake file for SMS++ library                                        #
#                                                                             #
#    This file allows one to build the library using CMake.                   #
#    To do so, you can use the following commands:                            #
#                                                                             #
#        $ cmake -S <source-path> -B <build-path>                             #
#        $ cmake --build <build-path>                                         #
#                                                                             #
#    The following command also installs the library in the system:           #
#                                                                             #
#        $ cmake --build <build-path> --target install                        #
#                                                                             #
#                                Donato Meoli                                 #
#                         Dipartimento di Informatica                         #
#                             Universita' di Pisa                             #
# --------------------------------------------------------------------------- #
cmake_minimum_required(VERSION 3.24)
cmake_policy(VERSION 3.15)
# Boost is found by its own package configuration file, as FindBoost is
# gone, and the upper-case <PACKAGE>_ROOT are prefixes of find_package()
foreach (_policy CMP0144 CMP0167)
    if (POLICY ${_policy})
        cmake_policy(SET ${_policy} NEW)
    endif ()
endforeach ()
# Derive the version from the most recent git tag (fallback for tarballs), so
# a release is just `git tag x.y.z`. Must be done before project().
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/DeriveVersion.cmake)
smspp_derive_version(SMSpp_VERSION)

project(SMS++
        VERSION ${SMSpp_VERSION}
        DESCRIPTION "SMS++ core library"
        HOMEPAGE_URL https://gitlab.com/smspp/smspp
        LANGUAGES C CXX)

# These variables make the code harder to read but easier to change.
set(modName ${PROJECT_NAME})
set(modNamespace "SMS++")

# A C-safe form of modName for the preprocessor macros in <modName>Config.h:
# modName ("SMS++") contains '+', which is not valid in an identifier. We use
# "SMSpp", matching the SMSpp_di_unipi_it namespace. Modules generated from the
# ModuleTemplate whose name is already a valid identifier use modName as-is.
set(modMacro "SMSpp")

# Find out if it's being called by the umbrella.
get_directory_property(hasParent PARENT_DIRECTORY)

# This adds the cmake directory to the module search paths,
# allowing us to use our modules.
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)

# ----- Settings ------------------------------------------------------------ #
# This creates an ENABLE_TESTING option (default: ON) and enables the testing
# using the ctest executable.
# See: https://cmake.org/cmake/help/latest/manual/ctest.1.html
include(CTest)

# Sets the default build type (if none was specified).
# See: https://cmake.org/cmake/help/latest/variable/CMAKE_BUILD_TYPE.html
include(BuildType)

# ----- Requirements -------------------------------------------------------- #
# The Boost find module is provided by CMake.
find_package(Boost 1.72.0 REQUIRED)

# Try first with library's own configuration file, then with our find module.
find_package(Eigen3 NO_MODULE)
if (NOT Eigen3_FOUND)
    find_package(Eigen3 REQUIRED)
endif ()

# Try first with library's own configuration file, then with our find module.
find_package(netCDFCxx QUIET NO_MODULE)
if (NOT netCDFCxx_FOUND)
    find_package(netCDFCxx REQUIRED)
endif ()

# The configuration file of netCDF-C++ of some distributions (e.g., vcpkg)
# names its target netCDF::netcdf-cxx4, and our find module
# netCDF::netCDFCxx, which is what the library links.
if (TARGET netCDF::netcdf-cxx4 AND NOT TARGET netCDF::netCDFCxx)
    add_library(netCDF::netCDFCxx INTERFACE IMPORTED)
    target_link_libraries(netCDF::netCDFCxx INTERFACE netCDF::netcdf-cxx4)
endif ()

# HDF5, which netCDF reads its files with, only to turn off the printing of
# its errors in the threads that read an image in memory [see NcMemFile]:
# without it the reading is the same, with the errors in the log
find_package(HDF5 COMPONENTS C QUIET)
set(SMSpp_HDF5 ${HDF5_FOUND})
# a static library carries it to whoever links it [see SMS++Config.cmake.in]
if (SMSpp_HDF5 AND NOT BUILD_SHARED_LIBS)
    set(SMSpp_HDF5_DEPENDENCY ON)
else ()
    set(SMSpp_HDF5_DEPENDENCY OFF)
endif ()

# getopt(), which the tools use, in its own library where the C library does
# not have it (e.g., the port of vcpkg)
include(CheckSymbolExists)
check_symbol_exists(getopt "getopt.h" SMSpp_HAVE_GETOPT)
if (NOT SMSpp_HAVE_GETOPT)
    find_library(GETOPT_LIBRARY getopt)
endif ()

# the threads, which the core and FastFlow use: with a recent glibc they are
# in the C library, while elsewhere (say, the compilers of MinGW-w64) they
# have to be linked, by whoever links the core too
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

# The functions of the modules [see cmake/SMSppModule.cmake]
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/SMSppModule.cmake)

# Fetch FastFlow, which the build interface of the library passes on to the
# modules [see cmake/FastFlow.cmake]
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/FastFlow.cmake)
smspp_fetch_fastflow()

# ----- Configuration header ------------------------------------------------ #
# This will generate a *Config.h header in the build directory.
configure_file(cmake/${modName}Config.h.in ${modName}Config.h)

# ----- RPATH --------------------------------------------------------------- #
# The installed libraries and executables look for the libraries of the same
# installation relative to their own location, so that the installed tree can
# be moved as a whole [see cmake/SMSppModule.cmake].
smspp_install_rpath()

# ----- Library ------------------------------------------------------------- #
# With the BUILD_SHARED_LIBS variable we can specify if the library will
# be STATIC or SHARED, so no reason to do it now. A DLL exports all its
# symbols, as in the umbrella, and as a shared library does elsewhere (where
# the variable is ignored), also when the core is built alone.
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON CACHE BOOL
        "Force export of all symbols of a DLL")
# The linker of MinGW, which the variable does not concern, exports all the
# symbols of a DLL only where no object it links marks some for export
# (e.g., those of Boost in the static StOpt that SDDPBlock links)
if (MINGW)
    string(APPEND CMAKE_SHARED_LINKER_FLAGS " -Wl,--export-all-symbols")
endif ()
add_library(${modName})
target_compile_features(${modName} PUBLIC cxx_std_20)

# The name of the shared library carries the version of its binary interface,
# which any minor release may change while the major version is 0, and then
# any major release.
if (PROJECT_VERSION_MAJOR EQUAL 0)
    set(soVersion ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
else ()
    set(soVersion ${PROJECT_VERSION_MAJOR})
endif ()
set_target_properties(${modName} PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${soVersion})

# When adding source files with target_sources(), PRIVATE means that the files
# should only be added to this library, whereas PUBLIC means they should be
# added to this library and to any target that links to it.
# INTERFACE can be used for sources that should not be added to this library
# but should be added to anything that links to it.
# Note: do not GLOB files here.
target_sources(${modName} PRIVATE
        src/AbstractBlock.cpp
        src/AbstractChange.cpp
        src/Change.cpp
        src/BoxSolver.cpp
        src/BranchingRule.cpp
        src/CDASolver.cpp
        src/Block.cpp
        src/BlockSolverConfig.cpp
        src/C05Function.cpp
        src/C05SumFunction.cpp
        src/BendersBFunction.cpp
        src/BendersBlock.cpp
        src/ColRowSolution.cpp
        src/ColVariable.cpp
        src/ColVariableSolution.cpp
        src/ConeConstraint.cpp
        src/Configuration.cpp
        src/Constraint.cpp
        src/DataMapping.cpp
        src/DQuadFunction.cpp
        src/FRealObjective.cpp
        src/FRowConstraint.cpp
        src/Function.cpp
        src/LagBFunction.cpp
        src/LinearFunction.cpp
        src/MasterProblemBlock.cpp
        src/Objective.cpp
        src/OneVarConstraint.cpp
        src/PolyhedralFunction.cpp
        src/RBlockConfig.cpp
        src/RowConstraintSolution.cpp
        src/PolyhedralFunctionBlock.cpp
        src/QuadFunction.cpp
        src/R3BSolver.cpp
        src/SMSFactory.cpp
        src/SMSnetCDF.cpp
        src/Solution.cpp
        src/Solver.cpp
        src/ThinComputeInterface.cpp
        src/Variable.cpp)

# Whether others may write in a directory of the tables of the plugins is
# told by the permissions of POSIX, or by the access lists of Windows, read
# by the library of the system that holds them [see SMSFactoryDir.h].
if (WIN32)
    target_sources(${modName} PRIVATE src/SMSFactoryDir-windows.cpp)
    target_link_libraries(${modName} PRIVATE advapi32)
else ()
    target_sources(${modName} PRIVATE src/SMSFactoryDir-posix.cpp)
endif ()

# The build identifier of the core, which the tables of the plugins record
# [see SMSpp_core_identity() in SMSFactory.h], is read in the loaded file
# by the means of its format: PE on Windows, Mach-O on macOS, ELF where the
# dynamic linker has dl_iterate_phdr(), none elsewhere [see SMSFactoryId.h].
include(CheckCXXSymbolExists)
if (WIN32)
    target_sources(${modName} PRIVATE src/SMSFactoryId-windows.cpp)
elseif (APPLE)
    target_sources(${modName} PRIVATE src/SMSFactoryId-macos.cpp)
else ()
    check_cxx_symbol_exists(dl_iterate_phdr link.h SMSpp_HAVE_DL_ITERATE_PHDR)
    if (SMSpp_HAVE_DL_ITERATE_PHDR)
        target_sources(${modName} PRIVATE src/SMSFactoryId-elf.cpp)
    else ()
        target_sources(${modName} PRIVATE src/SMSFactoryId-none.cpp)
    endif ()
endif ()

# Who builds in a tree, for the journal of the resolver, is told by the
# means by which the system shows its processes: the API of Windows,
# sysctl() on macOS, /proc elsewhere [see SMSFactoryProc.h].
if (WIN32)
    target_sources(${modName} PRIVATE src/SMSFactoryProc-windows.cpp)
elseif (APPLE)
    target_sources(${modName} PRIVATE src/SMSFactoryProc-macos.cpp)
else ()
    target_sources(${modName} PRIVATE src/SMSFactoryProc-linux.cpp)
endif ()

# The runner of the external commands [see details/SMSppRunner.h]: a Job
# Object on Windows, posix_spawn() elsewhere, which keeps the descriptors of
# the program out of the command by POSIX_SPAWN_CLOEXEC_DEFAULT where it has
# it (macOS), by the actions of closing otherwise.
if (WIN32)
    target_sources(${modName} PRIVATE src/SMSppRunner-windows.cpp)
else ()
    target_sources(${modName} PRIVATE src/SMSppRunner-posix.cpp)
    check_cxx_symbol_exists(POSIX_SPAWN_CLOEXEC_DEFAULT spawn.h
            SMSpp_HAVE_SPAWN_CLOEXEC_DEFAULT)
    if (SMSpp_HAVE_SPAWN_CLOEXEC_DEFAULT)
        target_sources(${modName} PRIVATE src/SMSppRunnerClose-cloexec.cpp)
    else ()
        target_sources(${modName} PRIVATE src/SMSppRunnerClose-list.cpp)
    endif ()
endif ()

# When using target_include_directories(), PUBLIC means that any targets
# that link to this target also need that include directory.
# Other options are PRIVATE (only affect the current target, not dependencies),
# and INTERFACE (only needed for dependencies).

# Different INSTALL_INTERFACE and BUILD_INTERFACE paths are used when
# generating the target import file (***Targets.cmake).
# This means that if a target finds this library in its build directory
# will look into the BUILD_INTERFACE path for its headers, if it finds it
# installed in the system will look into the INSTALL_INTERFACE path.
target_include_directories(
        ${modName} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        # the build directory holds the generated ${modName}Config.h, so that
        # dependents built in-tree can #include it (installed builds get it
        # from the INSTALL_INTERFACE include dir, where it is installed)
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
        $<INSTALL_INTERFACE:include/${modNamespace}>
        $<BUILD_INTERFACE:${fastflow_SOURCE_DIR}>)

# When linking other targets to the library with target_link_libraries(),
# PRIVATE means that the libraries will be linked only to this library,
# PUBLIC means they will be linked also to the targets that depend on this
# library, INTERFACE means they will be linked only to the targets that depend
# on this library.
target_link_libraries(${modName} PUBLIC
        Boost::boost
        Eigen3::Eigen
        netCDF::netCDFCxx
        Threads::Threads)

# The loader of the plugins opens the shared libraries by the library of the
# system that does it, and looks for their tables in the directory of the
# plugins of the build tree, only when the library of SMS++ that runs (or
# the program that a static one is in) is in the build tree or in the
# prefix of the installation that holds the tree (as INSTALL.sh has it),
# whose real paths are taken here, and in the directory of that library and
# in the one of the libraries next to that of the programs, where a DLL goes
# [see SMSFactory.h and SMSppModule.cmake].
target_link_libraries(${modName} PRIVATE ${CMAKE_DL_LIBS})
file(RELATIVE_PATH _smspp_bin_to_lib ${CMAKE_INSTALL_FULL_BINDIR}
        ${CMAKE_INSTALL_FULL_LIBDIR})
file(REAL_PATH "${CMAKE_BINARY_DIR}" _smspp_tree)
cmake_path(IS_PREFIX CMAKE_BINARY_DIR "${SMSpp_PLUGIN_DIR}" NORMALIZE _in)
if (_in)
    file(RELATIVE_PATH _rel "${CMAKE_BINARY_DIR}" "${SMSpp_PLUGIN_DIR}")
    cmake_path(APPEND _smspp_tree "${_rel}" OUTPUT_VARIABLE _smspp_plugins)
else ()
    set(_smspp_plugins "${SMSpp_PLUGIN_DIR}")
endif ()
set_property(SOURCE src/SMSFactory.cpp APPEND PROPERTY COMPILE_DEFINITIONS
        "SMSpp_PLUGIN_BUILD_DIR=\"${_smspp_plugins}\""
        "SMSpp_PLUGIN_BUILD_TREE=\"${_smspp_tree}\""
        "SMSpp_PLUGIN_FROM_BIN=\"${_smspp_bin_to_lib}\""
        "SMSpp_CMAKE_COMMAND=\"${CMAKE_COMMAND}\"")
file(REAL_PATH "${CMAKE_INSTALL_PREFIX}" _smspp_root)
cmake_path(IS_PREFIX _smspp_root "${_smspp_tree}" NORMALIZE _in)
if (_in)
    set_property(SOURCE src/SMSFactory.cpp APPEND PROPERTY COMPILE_DEFINITIONS
            "SMSpp_PLUGIN_INSTALL_ROOT=\"${_smspp_root}\"")
endif ()
unset(_smspp_bin_to_lib)
unset(_smspp_tree)
unset(_smspp_plugins)
unset(_smspp_root)
unset(_rel)
unset(_in)

# The map of the classes of the modules, and what gets a module in each
# channel, which SMSpp_resolve_class() reads where the tables are, in the
# directory of the plugins of the build tree and next to the installed
# library, whether the tree is one of the umbrella, and the channel whose
# package the core is, by which it says how to get a module [see
# SMSFactory.h].
configure_file(lib/smspp-classes.tsv
        "${SMSpp_PLUGIN_DIR}/smspp/smspp-classes.tsv" COPYONLY)
configure_file(lib/channels.tsv
        "${SMSpp_PLUGIN_DIR}/smspp/channels.tsv" COPYONLY)

# A tree of the umbrella, which builds a module by its option: the core is
# the subdirectory SMS++ of the project SMS++_project, i.e., the umbrella,
# and not of another project that takes it (e.g., by FetchContent or
# add_subdirectory), to which the line of the tree would say to build the
# module by an option that it does not have.
get_filename_component(_smspp_parent "${PROJECT_SOURCE_DIR}/.." ABSOLUTE)
if (NOT PROJECT_IS_TOP_LEVEL AND DEFINED SMS++_project_SOURCE_DIR AND
        "${SMS++_project_SOURCE_DIR}" STREQUAL "${_smspp_parent}")
    set(SMSpp_UMBRELLA_TREE ON)
    set_property(SOURCE src/SMSFactory.cpp APPEND PROPERTY
            COMPILE_DEFINITIONS SMSpp_UMBRELLA_TREE)
else ()
    set(SMSpp_UMBRELLA_TREE OFF)
endif ()
unset(_smspp_parent)

# The pins of the umbrella, i.e., the URL of each module and the commit that
# the umbrella pins, next to the map: written out of the gitlinks when the
# umbrella is a checkout of git, copied from the file that
# packaging/tarball.sh puts in a tarball, which has no .git, and missing
# when the core is built out of the umbrella [see cmake/SMSppPins.cmake].
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/SMSppPins.cmake)
get_filename_component(_smspp_umbrella "${PROJECT_SOURCE_DIR}/.." ABSOLUTE)
set(_smspp_pins "${SMSpp_PLUGIN_DIR}/smspp/smspp-pins.tsv")
if (EXISTS "${_smspp_umbrella}/.gitmodules")
    file(STRINGS "${_smspp_umbrella}/.gitmodules" _paths
            REGEX "^[ \t]*path[ \t]*=[ \t]*SMS\\+\\+[ \t]*$")
    find_program(GIT_EXECUTABLE git)
endif ()
if (_paths AND GIT_EXECUTABLE)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${_smspp_umbrella}"
            rev-parse --show-prefix OUTPUT_VARIABLE _prefix
            OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _git ERROR_QUIET)
endif ()
if (_paths AND GIT_EXECUTABLE AND _git STREQUAL "0" AND _prefix STREQUAL "")
    smspp_write_pins("${_smspp_umbrella}" "${_smspp_pins}")
elseif (EXISTS "${_smspp_umbrella}/smspp-pins.tsv")
    configure_file("${_smspp_umbrella}/smspp-pins.tsv" "${_smspp_pins}"
            COPYONLY)
else ()
    file(REMOVE "${_smspp_pins}")
endif ()
unset(_paths)
unset(_prefix)
unset(_git)

# the type of the build of the core, which the line gives to cmake --build
# and --install, so that a generator of several configurations builds the
# module as the core
set_property(SOURCE src/SMSFactory.cpp APPEND PROPERTY COMPILE_DEFINITIONS
        "SMSpp_BUILD_CONFIG=\"$<CONFIG>\""
        "SMSpp_CORE_VERSION=\"${PROJECT_VERSION}\"")
set(SMSpp_CHANNEL "" CACHE STRING
        "The channel whose package this is (e.g., apt), empty if none")
if (SMSpp_CHANNEL)
    set_property(SOURCE src/SMSFactory.cpp APPEND PROPERTY
            COMPILE_DEFINITIONS "SMSpp_CHANNEL=\"${SMSpp_CHANNEL}\"")
endif ()

if (GETOPT_LIBRARY)
    target_link_libraries(${modName} PUBLIC ${GETOPT_LIBRARY})
endif ()

if (SMSpp_HDF5)
    target_compile_definitions(${modName} PRIVATE SMSpp_HAVE_HDF5)
    target_include_directories(${modName} PRIVATE ${HDF5_C_INCLUDE_DIRS}
                               ${HDF5_INCLUDE_DIRS})
    target_link_libraries(${modName} PRIVATE ${HDF5_C_LIBRARIES})
endif ()

# This alias is defined so that executables in this same project can use
# the library with this notation.
add_library(${modNamespace}::${modName} ALIAS ${modName})

# ----- Plugins ------------------------------------------------------------- #
# The tool that writes the table of a plugin [see smspp_plugin() in
# SMSppModule.cmake], installed and exported with the library.
add_executable(smspp_plugin_names tools/smspp_plugin_names.cpp)
target_link_libraries(smspp_plugin_names PRIVATE ${modName} ${CMAKE_DL_LIBS})
add_executable(${modNamespace}::smspp_plugin_names ALIAS smspp_plugin_names)

# ----- C++20 module -------------------------------------------------------- #
# The module smspp (src/SMSpp.cppm) exports the names of all the headers, so
# that a translation unit can write "import smspp;" in place of including
# them. It needs CMake 3.28 or later, and a generator and a compiler that
# build a module and a unit that imports it and uses its templates, which a
# small module built at configure time tells: unless SMSpp_BUILD_MODULE says
# otherwise, it is built where these are there, and where they are missing
# an SMSpp_BUILD_MODULE=ON is turned off with a warning [see
# CheckModule.cmake].
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckModule.cmake)
smspp_check_module()

if (SMSpp_BUILD_MODULE)
    # the scan of the module dependencies, which cmake_policy(VERSION 3.15)
    # above would leave off
    cmake_policy(SET CMP0155 NEW)

    add_library(${modName}_module)
    target_sources(${modName}_module PUBLIC
            FILE_SET CXX_MODULES
            BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/src
            FILES src/SMSpp.cppm)
    target_compile_features(${modName}_module PUBLIC cxx_std_20)
    target_link_libraries(${modName}_module PUBLIC ${modName})
    add_library(${modNamespace}::${modName}_module ALIAS ${modName}_module)
endif ()

# ----- Subdirectories ------------------------------------------------------ #
if (BUILD_TESTING)
    add_subdirectory(test)
endif ()

# ----- Install instructions ------------------------------------------------ #
# The following commands are used when installing the library
# and its CMake configuration files on the system.
# They are not required for local builds (see below).

include(GNUInstallDirs)

# Install the library, and the tool of the plugins
install(TARGETS ${modName} smspp_plugin_names
        EXPORT ${modName}Targets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} # .dll
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} # .so .dylib
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}) # .lib

# Install the map of the classes, the channels and the pins, in the
# subdirectory smspp of the one of the tables of the plugins, with the tables
# of the umbrella that the installers of the modules read, whose names are
# too generic for LIBDIR
install(FILES lib/smspp-classes.tsv lib/channels.tsv lib/deps.tsv
        lib/packages.tsv lib/toolchains.tsv
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/smspp)
if (EXISTS "${_smspp_pins}")
    install(FILES "${_smspp_pins}" DESTINATION ${CMAKE_INSTALL_LIBDIR}/smspp)
endif ()

# Install the module, whose interface is compiled again by each importer
if (SMSpp_BUILD_MODULE)
    install(TARGETS ${modName}_module
            EXPORT ${modName}Targets
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            FILE_SET CXX_MODULES
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${modNamespace}/modules)
endif ()

# Install the headers
install(DIRECTORY include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${modNamespace})

# Install the auto-generated configuration header (see above).
install(FILES ${PROJECT_BINARY_DIR}/${modName}Config.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${modNamespace})

# (Generate and) install the target import file, that allows other
# CMake projects to import the target.
install(EXPORT ${modName}Targets
        NAMESPACE ${modNamespace}::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${modName})

# Generate the package version file, that allows other
# CMake projects to know the version.
include(CMakePackageConfigHelpers)
write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/${modName}ConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY AnyNewerVersion)

# Generate the package configuration file, that allows other
# CMake projects to find the library with find_package().
configure_package_config_file(
        ${CMAKE_CURRENT_LIST_DIR}/cmake/${modName}Config.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/${modName}Config.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${modName})

# Install the package version and configuration files.
install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/${modName}Config.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/${modName}ConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${modName})

# Shipping custom find modules should not be encouraged because third
# party developers should provide for them.
file(GLOB findMods ${CMAKE_CURRENT_LIST_DIR}/cmake/Find*)
install(FILES ${findMods}
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${modName})

# Install the check of the C++20 modules, with its small module, the fetch of
# FastFlow and the functions of the modules, which the configuration file
# includes for the modules that find the core with find_package(), and the
# check of the install names on macOS that the find modules include.
install(FILES ${CMAKE_CURRENT_LIST_DIR}/cmake/CheckModule.cmake
        ${CMAKE_CURRENT_LIST_DIR}/cmake/FastFlow.cmake
        ${CMAKE_CURRENT_LIST_DIR}/cmake/SMSppModule.cmake
        ${CMAKE_CURRENT_LIST_DIR}/cmake/SMSppCopyRuntime.cmake
        ${CMAKE_CURRENT_LIST_DIR}/cmake/SMSppInstallName.cmake
        ${CMAKE_CURRENT_LIST_DIR}/cmake/SMSppPluginTable.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${modName})
install(DIRECTORY ${CMAKE_CURRENT_LIST_DIR}/cmake/module-check
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${modName})

# Install the README and LICENSE files.
install(FILES
        ${CMAKE_CURRENT_LIST_DIR}/README.md
        ${CMAKE_CURRENT_LIST_DIR}/LICENSE
        DESTINATION ${CMAKE_INSTALL_DATADIR}/${modName})

# ----- Add the build tree to RPATH------------------------------------------ #
# Add the binary directory to RPATH, so executables that use
# dynamic loading will look into it.
if (hasParent)
    set(SMSPP_BUILD_RPATH
            "${SMSPP_BUILD_RPATH};${CMAKE_CURRENT_BINARY_DIR}"
            PARENT_SCOPE)
endif ()

# ----- Packaging support --------------------------------------------------- #
# The following commands allow one to build a proper package using CPack.
# See: https://cmake.org/cmake/help/latest/manual/cpack.1.html

# Using this with the umbrella project is too messy.
if (NOT hasParent)
    set(CPACK_PACKAGE_VENDOR "SMS++ Team")
    set(CPACK_PACKAGE_CONTACT "Donato Meoli")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY ${PROJECT_DESCRIPTION})
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_LIST_DIR}/LICENSE")
    set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_LIST_DIR}/README.md")
    set(CPACK_SOURCE_IGNORE_FILES
            \\\\.git/
            \\\\.gitignore$
            \\\\.gitattributes$)
    include(CPack)
endif ()

# --------------------------------------------------------------------------- #
# Remove from the search paths the cmake directory we added at the beginning.
list(REMOVE_AT CMAKE_MODULE_PATH -1)

# --------------------------------------------------------------------------- #
