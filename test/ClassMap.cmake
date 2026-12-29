# --------------------------------------------------------------------------- #
# ClassMap.cmake                                                              #
#                                                                             #
# Run with cmake -P by ClassMap_test [see CMakeLists.txt]: writes in a        #
# directory of SMSpp_PLUGIN_PATH a map of classes of modules that are not     #
# there, and a table that names a class of one of them, and checks the line   #
# that SMSpp_resolve_class() writes when the probe PROBE asks for them [see   #
# SMSFactory.h], as a program of the build tree TREE (if UMBRELLA, of the     #
# tree of the umbrella, built as CONFIG), as one of the core alone, or as one #
# that a static core is linked into (if STATIC): a class of a module that is  #
# not built, as a Block, as a Solver, in a file and twice; the class of a     #
# target that a built module lacks, which needs an external at build time and #
# one at run time, also in the installation of INSTALL.sh, whose row for the  #
# targets that need externals names the options that leave them out; a        #
# module with no package, and the packages of some channels; a class that the #
# map has not, two whose records are not safe, one whose module has the byte  #
# 0xE9, which is not safe also under a Latin-1 locale, and                    #
# Solver::has_Solver(), which write nothing; the resolver, on by              #
# SMSpp_RESOLVE, which says why it does not build under a channel of          #
# packages and under MPI; SMSpp_first_available() on a list with no Solver    #
# there; SMSpp_path_owner_untrusted() on a directory of the user and on a     #
# file that the group of the user may write.                                  #
# --------------------------------------------------------------------------- #

set(_dir "${WORK}/classmap")
file(REMOVE_RECURSE "${_dir}")
file(MAKE_DIRECTORY "${_dir}")
# the loader skips a directory that anyone may write in
file(CHMOD "${_dir}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
file(MAKE_DIRECTORY "${_dir}/smspp")
# the byte 0xE9, a letter for std::isalnum() under a Latin-1 locale
string(ASCII 233 _e9)
file(CHMOD "${_dir}/smspp" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
file(WRITE "${_dir}/smspp/smspp-classes.tsv" "\
# a map for the test
SMSppTestBlock SMSppTestModule SMSppTestModule smspptest - - -
SMSppTestSolver SMSppTestModule SMSppTestModule smspptest - - -
SMSppTestBuiltSolver SMSppTestBuilt SMSppTestBuilt smsppbuilt - - -
SMSppTestBackendSolver SMSppTestBuilt SMSppTestBackend smsppbuilt - \\
    highs,flatzinc:run,gurobi:run=SMSppTest_GUROBI_RUNTIME -
SMSppTestUnsafeSolver SMSppTestModule SMSppTestModule smspptest - \\
    gurobi:run=SMSppTest;RUNTIME -
SMSppTestNoPackageBlock SMSppTestNoPackage SMSppTestNoPackage - - - private
SMSppTestUnsafeBlock SMSppTest;Module SMSppTestModule smspptest - - -
SMSppTestLatin1Block SMSppTest${_e9}Module SMSppTestModule smspptest - - -
")
# the channels of the core, and one that only the test has, which needs no
# change of the code
file(READ "${CHANNELS}" _channels)
file(WRITE "${_dir}/smspp/channels.tsv" "${_channels}\
testch  | this test installation | \\
    install it by testch get smspp-{acronym}
")
file(WRITE "${_dir}/SMSppTestBuilt.smspp"
     "SMSppTestBuiltSolver libSMSppTestBuilt.so\n")
set(ENV{SMSpp_PLUGIN_PATH} "${_dir}")
unset(ENV{SMSpp_CHANNEL})

set(_url "https://gitlab.com/smspp/smspp-project")
file(TO_NATIVE_PATH "${TREE}" _tree)
if (CMAKE_HOST_WIN32)
    set(_installer INSTALL.ps1)
    set(_q "\"${_tree}\"")
else ()
    set(_installer INSTALL.sh)
    string(REPLACE "'" "'\\''" _q "${_tree}")
    set(_q "'${_q}'")
endif ()

# the line for the class name of the module mod (in the target tgt, which
# the module has not if built), which needs ext, in the build tree or in a
# program with a static core, if the channel is not given
function(_line out name mod tgt built ext)
    if (built)
        string(CONCAT _l "SMSpp: ${name} is in the target ${tgt} of the "
               "module ${mod}, which @WHAT@ has without it")
    else ()
        string(CONCAT _l "SMSpp: ${name} is in the module ${mod}, which "
               "@WHAT@ does not have")
    endif ()
    if (ext)
        string(APPEND _l " (it needs ${ext})")
    endif ()
    if (STATIC)
        string(REPLACE "@WHAT@" "this program" _l "${_l}")
        string(APPEND _l "; link it to SMS++::${tgt}, of a build with "
               "-DBUILD_${mod}=ON")
    elseif (UMBRELLA)
        string(REPLACE "@WHAT@" "this build of SMS++" _l "${_l}")
        set(_c "")
        if (CONFIG)
            set(_c " --config ${CONFIG}")
        endif ()
        string(APPEND _l "; build it by cmake -DBUILD_${mod}=ON ${_q} && "
               "cmake --build ${_q}${_c} --target ${tgt}")
    else ()
        string(REPLACE "@WHAT@" "this SMS++" _l "${_l}")
        string(APPEND _l "; build it from ${_url} with -DBUILD_${mod}=ON, "
               "or by ${_installer}")
    endif ()
    set(${out} "${_l}" PARENT_SCOPE)
endfunction()

# runs the probe and checks what it prints, on std::cout and on std::cerr
function(_check how name out err)
    execute_process(COMMAND "${PROBE}" ${how} ${name} ${ARGN}
            RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
    foreach (_v _out _err)
        string(REPLACE "\r" "" ${_v} "${${_v}}")
        string(STRIP "${${_v}}" ${_v})
    endforeach ()
    if (NOT (_rc EQUAL 0 AND _out STREQUAL out AND _err STREQUAL err))
        file(REMOVE_RECURSE "${_dir}")
        message(FATAL_ERROR "${how} ${name}: exit ${_rc}, std::cout\n"
                "${_out}\nstd::cerr\n${_err}\nexpected std::cout\n${out}\n"
                "std::cerr\n${err}")
    endif ()
    message(STATUS "${how} ${name}: ${_err}")
endfunction()

# a class of a module that is not built
_line(_l SMSppTestBlock SMSppTestModule SMSppTestModule FALSE "")
_check(block SMSppTestBlock "thrown" "${_l}")
_check(twice SMSppTestBlock "thrown\nthrown" "${_l}")
_check(nc SMSppTestBlock "null" "${_l}\nerror SMSppTestBlock not present in \
Block factory in new_Block( group )" "${_dir}/block.nc4")
_line(_l SMSppTestSolver SMSppTestModule SMSppTestModule FALSE "")
_check(solver SMSppTestSolver "thrown" "${_l}")

# the class of a target that a built module lacks
_line(_l SMSppTestBackendSolver SMSppTestBuilt SMSppTestBackend TRUE
      "highs, flatzinc at run time, gurobi at run time")
_check(solver SMSppTestBackendSolver "thrown" "${_l}")

# the same, in the installation of INSTALL.sh, which leaves out a module
# only by the options that leave out its externals; a static core does not
# look at the channel
if (NOT STATIC)
    if (CMAKE_HOST_WIN32)
        set(_without "-withoutHighs")
    else ()
        set(_without "--without-highs")
    endif ()
    set(ENV{SMSpp_CHANNEL} install)
    string(CONCAT _l "SMSpp: SMSppTestBackendSolver is in the target "
           "SMSppTestBackend of the module SMSppTestBuilt, which this "
           "installation of SMS++ has without it (it needs highs, flatzinc "
           "at run time, gurobi at run time); run ${_installer} again "
           "without ${_without}")
    _check(solver SMSppTestBackendSolver "thrown" "${_l}")
    unset(ENV{SMSpp_CHANNEL})
endif ()

# the resolver, on by SMSpp_RESOLVE, which writes the line and why it has
# not built: under a channel of packages, and under MPI in the tree
if (NOT STATIC)
    set(ENV{SMSpp_RESOLVE} on)
    set(ENV{SMSpp_CHANNEL} apt)
    set(_l "SMSpp: SMSppTestBlock is in the module SMSppTestModule, which \
this installation of SMS++ does not have; install it by sudo apt install \
libsmspp-smspptest\nSMSpp: not built by SMSpp_RESOLVE, since the resolver \
builds only in a build tree of the umbrella or in the installation of \
INSTALL.sh")
    _check(block SMSppTestBlock "thrown" "${_l}")
    if (NOT CMAKE_HOST_WIN32)
        set(ENV{SMSpp_CHANNEL} tree)
        set(ENV{PMI_SIZE} 2)
        execute_process(COMMAND "${PROBE}" solver SMSppTestSolver
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out
                ERROR_VARIABLE _err)
        unset(ENV{PMI_SIZE})
        if (NOT _err MATCHES "\nSMSpp: not built by SMSpp_RESOLVE, since \
the program runs under MPI\n?$")
            file(REMOVE_RECURSE "${_dir}")
            message(FATAL_ERROR "the resolver under MPI: ${_err}")
        endif ()
        message(STATUS "the resolver under MPI: ${_err}")
    endif ()
    unset(ENV{SMSpp_CHANNEL})
    unset(ENV{SMSpp_RESOLVE})
endif ()

# a class that the map has not, two whose records have a field that cannot
# go into a command, and has_Solver(), which say nothing
_check(block SMSppNoSuchBlock "thrown" "")
_check(block SMSppTestUnsafeBlock "thrown" "")
_check(solver SMSppTestUnsafeSolver "thrown" "")
_check(has SMSppTestSolver "false" "")

# the first available Solver of a list, none here, which says nothing with
# the resolver off, and with it on where it does not build
_check(first "SMSppNoSuchSolver,SMSppTestSolver" "2" "")
if (NOT STATIC)
    set(ENV{SMSpp_RESOLVE} on)
    set(ENV{SMSpp_CHANNEL} apt)
    _check(first "SMSppNoSuchSolver,SMSppTestSolver" "2" "")
    unset(ENV{SMSpp_CHANNEL})
    unset(ENV{SMSpp_RESOLVE})
endif ()

# the owner and the group of a path: the directory of the test, which only
# the user may write, and a file that the primary group of the user may
# write, trusted only if that is the private group of the user (named as
# the user, with the uid as its identifier)
if (NOT CMAKE_HOST_WIN32)
    _check(owner "${_dir}" "trusted" "")
    file(WRITE "${_dir}/group-writable" "")
    file(CHMOD "${_dir}/group-writable" PERMISSIONS OWNER_READ OWNER_WRITE
         GROUP_READ GROUP_WRITE)
    foreach (_o u un g gn)
        execute_process(COMMAND id -${_o} OUTPUT_VARIABLE _id_${_o}
                OUTPUT_STRIP_TRAILING_WHITESPACE)
    endforeach ()
    execute_process(COMMAND "${PROBE}" owner "${_dir}/group-writable"
            OUTPUT_VARIABLE _out OUTPUT_STRIP_TRAILING_WHITESPACE)
    if (_id_u STREQUAL _id_g AND _id_un STREQUAL _id_gn)
        set(_want "^trusted$")
    else ()
        set(_want "^(trusted|the group ${_id_gn} may write in .*chmod g-w.*)$")
    endif ()
    if (NOT _out MATCHES "${_want}")
        file(REMOVE_RECURSE "${_dir}")
        message(FATAL_ERROR "owner of a file the group may write: ${_out}")
    endif ()
    message(STATUS "owner of a file the group may write: ${_out}")
endif ()

# a record with the byte 0xE9, which says nothing also under a Latin-1
# locale, if the system has one
execute_process(COMMAND "${PROBE}" latin1 SMSppTestLatin1Block
        RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
string(STRIP "${_out}" _out)
string(STRIP "${_err}" _err)
if (NOT (_rc EQUAL 0 AND _err STREQUAL "" AND
         (_out STREQUAL "thrown" OR _out STREQUAL "skipped")))
    file(REMOVE_RECURSE "${_dir}")
    message(FATAL_ERROR "latin1 SMSppTestLatin1Block: exit ${_rc}, "
            "std::cout\n${_out}\nstd::cerr\n${_err}")
endif ()
message(STATUS "latin1 SMSppTestLatin1Block: ${_out}")

# the channels, which a static core does not look at
# @SC@ is the semicolon, which would split the cases
set(_none "no package of apt has it@SC@ build it from ${_url} with \
-DBUILD_SMSppTestNoPackage=ON (the repository of SMSppTestNoPackage is \
private: ask for access to it)")
foreach (_case "apt|SMSppTestBlock|this installation of SMS++|install it by \
sudo apt install libsmspp-smspptest"
        "apt|SMSppTestNoPackageBlock|this installation of SMS++|${_none}"
        "vcpkg|SMSppTestBlock|this installation of SMS++|add the feature \
smspp[smspptest] to vcpkg.json"
        "conda|SMSppTestBlock|the package of conda|build it from ${_url} \
with -DBUILD_SMSppTestModule=ON"
        "pkgsrc|SMSppTestBlock|the package of pkgsrc|build it from ${_url} \
with -DBUILD_SMSppTestModule=ON"
        "brew|SMSppTestBlock|the package of Homebrew|build it from ${_url} \
with -DBUILD_SMSppTestModule=ON"
        "nix|SMSppTestBlock|this installation of SMS++|build it by \
smspp.override { modules = [ \"smspptest\" ]@SC@ }"
        "xmake|SMSppTestBlock|this installation of SMS++|require it by \
add_requires(\"smspp\", {configs = {smspptest = true}})"
        "testch|SMSppTestBlock|this test installation|install it by testch \
get smspp-smspptest")
    string(REPLACE "|" ";" _case "${_case}")
    list(GET _case 0 _ch)
    list(GET _case 1 _name)
    list(GET _case 2 _what)
    list(GET _case 3 _action)
    string(REPLACE "@SC@" ";" _action "${_action}")
    set(ENV{SMSpp_CHANNEL} "${_ch}")
    if (_name STREQUAL "SMSppTestBlock")
        set(_mod SMSppTestModule)
    else ()
        set(_mod SMSppTestNoPackage)
    endif ()
    if (STATIC)
        _line(_l ${_name} ${_mod} ${_mod} FALSE "")
        if (_name STREQUAL "SMSppTestNoPackageBlock")
            string(APPEND _l " (the repository of SMSppTestNoPackage is "
                   "private: ask for access to it)")
        endif ()
    else ()
        set(_l "SMSpp: ${_name} is in the module ${_mod}, which ${_what} \
does not have; ${_action}")
    endif ()
    _check(block ${_name} "thrown" "${_l}")
endforeach ()

file(REMOVE_RECURSE "${_dir}")
