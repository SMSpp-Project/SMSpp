# --------------------------------------------------------------------------- #
# PluginFactories.cmake                                                       #
#                                                                             #
# Run with cmake -P by PluginFactories_test [see CMakeLists.txt]: copies the  #
# plugin PLUGIN, which registers a class in each of the factories of          #
# Configuration, Solution, Change and State and one in a factory of its own,  #
# and the table that the build has written for it, in a directory of          #
# SMSpp_PLUGIN_PATH, and checks that the table names the five classes and     #
# that the probe PROBE constructs the first four by name; that it does not    #
# without the directory; and that a class is taken from the first directory   #
# of SMSpp_PLUGIN_PATH whose tables name it, as the tables are read once and  #
# their first entry kept, so that a table that names the classes with a       #
# plugin that does not exist hides the good one if it comes first and is      #
# passed over if it comes after [see SMSFactory.h]; and that the table        #
# begins with the version and the build identifier of its core, and is not    #
# read with another version or build identifier, the error telling why,       #
# while it is with fields that are not known (-) or with no such line, as an  #
# older core writes it [see SMSpp_core_identity()].                           #
# --------------------------------------------------------------------------- #

set(_classes SMSppPluginTestConfiguration SMSppPluginTestSolution
             SMSppPluginTestChange SMSppPluginTestState)

# out of the build tree, in the temporary files of the user (those of
# Windows, where a shell of MSYS2 may give a TMPDIR of its own)
set(_vars TMPDIR TEMP TMP)
if (CMAKE_HOST_WIN32)
    set(_vars TEMP TMP)
endif ()
foreach (_var ${_vars})
    if (DEFINED ENV{${_var}})
        set(_tmp "$ENV{${_var}}")
        break()
    endif ()
endforeach ()
if (NOT _tmp)
    set(_tmp /tmp)
endif ()
string(RANDOM LENGTH 8 _id)
set(_work "${_tmp}/smspp-plugin-factories-${_id}")
set(_good "${_work}/good")
set(_bad "${_work}/bad")

function(_fail)
    file(REMOVE_RECURSE "${_work}")
    message(FATAL_ERROR ${ARGN})
endfunction()

# the directories, closed to the others on Windows, as the temporary files
# may not be (e.g., those of MSYS2), by an access list that grants the full
# control to the user only [see PluginDirPerms.cmake]
file(MAKE_DIRECTORY "${_good}" "${_bad}")
if (CMAKE_HOST_WIN32)
    file(TO_CMAKE_PATH "$ENV{SystemRoot}" _sys)
    find_program(_whoami whoami PATHS "${_sys}/System32" NO_DEFAULT_PATH
                 REQUIRED)
    execute_process(COMMAND "${_whoami}" /user /fo csv /nh
                    OUTPUT_VARIABLE _who)
    if (NOT _who MATCHES "(S-1-[0-9-]+)")
        _fail("whoami gives no SID of the user: ${_who}")
    endif ()
    foreach (_d "${_good}" "${_bad}")
        file(TO_NATIVE_PATH "${_d}" _native)
        execute_process(COMMAND icacls "${_native}" /inheritance:r
                        /grant:r "*${CMAKE_MATCH_1}:(OI)(CI)F"
                        RESULT_VARIABLE _rc OUTPUT_VARIABLE _out
                        ERROR_VARIABLE _out)
        if (NOT _rc EQUAL 0)
            _fail("icacls ${_native} failed:\n${_out}")
        endif ()
    endforeach ()
endif ()

# the plugin and its table, which names it by its file name
get_filename_component(_dir "${PLUGIN}" DIRECTORY)
get_filename_component(_file "${PLUGIN}" NAME)
file(COPY "${PLUGIN}" "${_dir}/PluginFactories.smspp" DESTINATION "${_good}")
file(READ "${_good}/PluginFactories.smspp" _table)
string(REPLACE "\r" "" _table "${_table}")
foreach (_c ${_classes} SMSppPluginTestThingA)
    if (NOT _table MATCHES "(^|\n)${_c} ${_file}\n")
        _fail("the table of ${PLUGIN} does not name ${_c}:\n${_table}")
    endif ()
endforeach ()

# a table that names the classes with a plugin that does not exist
set(_table "")
foreach (_c ${_classes})
    string(APPEND _table "${_c} ${_c}-missing-plugin\n")
endforeach ()
file(WRITE "${_bad}/PluginFactories.smspp" "${_table}")

# runs the probe with SMSpp_PLUGIN_PATH made of the directories given, and
# checks that it says "clean" and then what, for each class
function(_probe what)
    if (CMAKE_HOST_WIN32)
        set(_sep ";")
    else ()
        set(_sep ":")
    endif ()
    set(_path "")
    foreach (_d ${ARGN})
        file(TO_NATIVE_PATH "${_d}" _native)
        if (_path)
            string(APPEND _path "${_sep}")
        endif ()
        string(APPEND _path "${_native}")
    endforeach ()
    if (_path)
        set(ENV{SMSpp_PLUGIN_PATH} "${_path}")
    else ()
        unset(ENV{SMSpp_PLUGIN_PATH})
    endif ()
    set(_expected "clean")
    foreach (_c ${_classes})
        string(APPEND _expected "\n${_c} ${what}")
    endforeach ()
    execute_process(COMMAND "${PROBE}" RESULT_VARIABLE _rc
            OUTPUT_VARIABLE _out ERROR_VARIABLE _err
            OUTPUT_STRIP_TRAILING_WHITESPACE)
    string(REPLACE "\r" "" _out "${_out}")
    if (NOT (_rc EQUAL 0 AND _out STREQUAL _expected))
        _fail("${PROBE} with SMSpp_PLUGIN_PATH=\"${_path}\" gives "
              "(exit ${_rc}):\n${_out}\n\"${_expected}\" expected:\n${_err}")
    endif ()
    message(STATUS "SMSpp_PLUGIN_PATH=\"${_path}\": ${what}")
endfunction()

_probe(made "${_good}")
_probe(absent)
_probe(made "${_good}" "${_bad}")
_probe(error "${_bad}" "${_good}")

# the table of another core
file(READ "${_dir}/PluginFactories.smspp" _table)
string(REPLACE "\r" "" _table "${_table}")
if (NOT _table MATCHES "^@core ([^ \n]+) ([^ \n]+)\n")
    _fail("the table of ${PLUGIN} does not begin with its core:\n${_table}")
endif ()
set(_version "${CMAKE_MATCH_1}")
set(_build "${CMAKE_MATCH_2}")
message(STATUS "the core of the table: ${_version} ${_build}")
string(REGEX REPLACE "^@core [^\n]*\n" "" _classes_only "${_table}")
set(_kept "${_good}/PluginFactories.smspp")
if (NOT _version STREQUAL "-")
    file(WRITE "${_kept}" "@core 0.0.0-other ${_build}\n${_classes_only}")
    _probe(error "${_good}")
endif ()
if (NOT _build STREQUAL "-")
    file(WRITE "${_kept}" "@core ${_version} 0${_build}\n${_classes_only}")
    _probe(error "${_good}")
endif ()
file(WRITE "${_kept}" "@core - -\n${_classes_only}")
_probe(made "${_good}")
file(WRITE "${_kept}" "${_classes_only}")
_probe(made "${_good}")

file(REMOVE_RECURSE "${_work}")
