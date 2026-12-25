# --------------------------------------------------------------------------- #
# PluginBuildDir.cmake                                                        #
#                                                                             #
# Run with cmake -P by PluginBuildDir_test [see CMakeLists.txt]: puts in the  #
# directory of the plugins of a build tree a table that names a class with a  #
# plugin that does not exist, and checks who reads it [see plugin_dirs() in   #
# SMSFactory.cpp]:                                                            #
#                                                                             #
# - the probe of this build tree, PROBE, which reads it in PLUGIN_DIR;        #
# - the probe built from SOURCE against the core installed from CORE into a   #
#   directory out of the tree, as a package recipe does, which does not;      #
#   there, the one built from CLASSMAP_SOURCE says that the core is the       #
#   package of conda only if a record of conda-meta lists its library, and,   #
#   on Windows, reads the map of the classes next to a copy of the core that  #
#   smspp_copy_runtime() puts next to it;                                     #
# - the probe built against the core of SOURCE_ROOT configured in             #
#   <root>/build with prefix <root>, built and installed, as INSTALL.sh does, #
#   which reads the table of <root>/build, and refuses it where others may    #
#   write in its directory (by the permissions of POSIX, or by an entry of    #
#   the access list of Windows for the Authenticated Users).                  #
#                                                                             #
# The builds take the compiler CXX, the flags CXXFLAGS and LDFLAGS and the    #
# initial cache entries of INIT (the paths of the dependencies) of the tree.  #
# --------------------------------------------------------------------------- #

set(_class SMSppPluginBuildDirProbe)
set(_table "${PLUGIN_DIR}/${_class}.smspp")

# out of the build tree, where an installed core is
foreach (_var TMPDIR TEMP TMP)
    if (DEFINED ENV{${_var}})
        set(_tmp "$ENV{${_var}}")
        break()
    endif ()
endforeach ()
if (NOT _tmp)
    set(_tmp /tmp)
endif ()
string(RANDOM LENGTH 8 _id)
set(_work "${_tmp}/smspp-plugin-build-dir-${_id}")

# on Windows a program built against an installed core finds it by the
# PATH, in the bin of its prefix (a copy next to the program would not find
# the map and the tables of the prefix), and the DLLs of the dependencies
# in the directory of the probe of the tree, where they are copied
set(_path "$ENV{PATH}")
if (CMAKE_HOST_WIN32)
    get_filename_component(_bin "${PROBE}" DIRECTORY)
    file(TO_NATIVE_PATH "${_bin}" _bin)
    set(_path "${_path};${_bin}")
endif ()

# the table and the installations go also when the test fails
function(_fail)
    file(REMOVE "${_table}")
    file(REMOVE_RECURSE "${_work}")
    message(FATAL_ERROR ${ARGN})
endfunction()

function(_probe exe expected)
    execute_process(COMMAND "${exe}" ${_class} RESULT_VARIABLE _rc
            OUTPUT_VARIABLE _out OUTPUT_STRIP_TRAILING_WHITESPACE)
    if (NOT (_rc EQUAL 0 AND _out STREQUAL expected))
        _fail("${exe} gives \"${_out}\" (exit ${_rc}), "
              "\"${expected}\" expected")
    endif ()
    message(STATUS "${exe}: ${_out}")
endfunction()

function(_run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE _rc
            OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
    if (NOT _rc EQUAL 0)
        _fail("${ARGN} failed:\n${_out}")
    endif ()
endfunction()

set(_config "")
if (CONFIG)
    set(_config --config ${CONFIG})
endif ()
set(_gen -G "${GENERATOR}" -C "${INIT}")
if (PLATFORM)
    list(APPEND _gen -A "${PLATFORM}")
endif ()
if (MAKE)
    list(APPEND _gen "-DCMAKE_MAKE_PROGRAM=${MAKE}")
endif ()
list(APPEND _gen "-DCMAKE_CXX_COMPILER=${CXX}" "-DCMAKE_BUILD_TYPE=${CONFIG}"
     "-DCMAKE_CXX_FLAGS=${CXXFLAGS}" "-DCMAKE_EXE_LINKER_FLAGS=${LDFLAGS}"
     "-DCMAKE_SHARED_LINKER_FLAGS=${LDFLAGS}")

# builds in dir the probe against the core installed in prefix, and gives
# its program in the variable out (from the source given after it, if any);
# on Windows, with a copy of the core next to it if _copy is set
set(_copy OFF)
function(_build_probe prefix dir out)
    set(_src "${SOURCE}")
    if (ARGN)
        set(_src "${ARGN}")
    endif ()
    file(WRITE "${dir}/src/CMakeLists.txt" "\
cmake_minimum_required(VERSION 3.24)
project(PluginBuildDirProbe CXX)
find_package(SMS++ REQUIRED)
add_executable(probe \"${_src}\")
target_link_libraries(probe PRIVATE SMS++::SMS++)
smspp_keep_modules()
if (NOT WIN32 OR ${_copy})
    smspp_copy_runtime(probe)
endif ()
")
    set(ENV{PATH} "${_path}")
    if (CMAKE_HOST_WIN32 AND (NOT _copy))
        file(TO_NATIVE_PATH "${prefix}/bin" _core)
        set(ENV{PATH} "${_core};${_path}")
    endif ()
    _run(${CMAKE_COMMAND} ${_gen} -S "${dir}/src" -B "${dir}/build"
         "-DSMS++_ROOT=${prefix}")
    _run(${CMAKE_COMMAND} --build "${dir}/build" ${_config})
    file(GLOB_RECURSE _exe "${dir}/build/probe" "${dir}/build/probe.exe")
    if (NOT _exe)
        _fail("the probe built against ${prefix} is not in ${dir}/build")
    endif ()
    list(GET _exe 0 _exe)
    set(${out} "${_exe}" PARENT_SCOPE)
endfunction()

# the build tree
file(MAKE_DIRECTORY "${PLUGIN_DIR}")
file(WRITE "${_table}" "${_class} ${_class}-missing-plugin\n")
_probe("${PROBE}" found)

# the core installed out of the tree, as a recipe does
_run(${CMAKE_COMMAND} --install "${CORE}" --prefix "${_work}/prefix"
     ${_config})
_build_probe("${_work}/prefix" "${_work}/recipe" _exe)
_probe("${_exe}" none)
file(REMOVE "${_table}")

# the line on a class of a module that is not there, from the same core,
# which is the package of conda only if a record of it in conda-meta lists
# the library, not if it is in an environment of conda [see channel() in
# SMSFactory.cpp]; a static core, linked into the program, reads no map
# next to its library
if (NOT STATIC)
    _build_probe("${_work}/prefix" "${_work}/classmap" _exe
                 "${CLASSMAP_SOURCE}")
    unset(ENV{SMSpp_CHANNEL})
    unset(ENV{SMSpp_PLUGIN_PATH})
    function(_conda expected)
        execute_process(COMMAND "${_exe}" block UCBlock RESULT_VARIABLE _rc
                OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
        if (NOT (_rc EQUAL 0 AND _err MATCHES "${expected}"))
            _fail("${_exe} block UCBlock gives \"${_err}\" (exit ${_rc}), "
                  "\"${expected}\" expected")
        endif ()
        message(STATUS "${_exe}: ${_err}")
    endfunction()
    set(_meta "${_work}/prefix/conda-meta")
    file(MAKE_DIRECTORY "${_meta}")
    _conda("which this SMS\\+\\+ does not have")
    file(GLOB_RECURSE _files RELATIVE "${_work}/prefix"
         "${_work}/prefix/lib/*" "${_work}/prefix/bin/*")
    list(TRANSFORM _files PREPEND "\"")
    list(TRANSFORM _files APPEND "\"")
    list(JOIN _files ", " _files)
    file(WRITE "${_meta}/libsmspp-0-0.json"
         "{ \"name\": \"libsmspp\", \"files\": [ ${_files} ] }\n")
    _conda("which the package of conda does not have")
    # on Windows, a program with a copy of the core next to it reads the
    # map that smspp_copy_runtime() copies with it
    if (CMAKE_HOST_WIN32)
        set(_copy ON)
        _build_probe("${_work}/prefix" "${_work}/classmap-copy" _exe
                     "${CLASSMAP_SOURCE}")
        set(_copy OFF)
        _conda("which this SMS\\+\\+ does not have")
    endif ()
endif ()

# the layout of INSTALL.sh: the tree in the prefix, which holds the probe
set(_root "${_work}/root")
_run(${CMAKE_COMMAND} ${_gen} -S "${SOURCE_ROOT}" -B "${_root}/build"
     -DBUILD_SHARED_LIBS=ON -DBUILD_TESTING=OFF
     "-DCMAKE_INSTALL_PREFIX=${_root}")
_run(${CMAKE_COMMAND} --build "${_root}/build" ${_config} --parallel 4)
_run(${CMAKE_COMMAND} --install "${_root}/build" ${_config})
_build_probe("${_root}" "${_root}/probe" _exe)
set(_plugins "${_root}/build/plugins")
file(MAKE_DIRECTORY "${_plugins}")
file(WRITE "${_plugins}/${_class}.smspp"
     "${_class} ${_class}-missing-plugin\n")
_probe("${_exe}" found)
if (CMAKE_HOST_WIN32)
    file(TO_NATIVE_PATH "${_plugins}" _native)
    _run(icacls "${_native}" /grant "*S-1-5-11:(OI)(CI)(M)")
else ()
    file(CHMOD "${_plugins}" DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE
         OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_WRITE
         WORLD_EXECUTE)
endif ()
_probe("${_exe}" refused)

file(REMOVE_RECURSE "${_work}")
