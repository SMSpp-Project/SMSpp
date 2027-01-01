# --------------------------------------------------------------------------- #
# PluginDirPerms.cmake                                                        #
#                                                                             #
# Run with cmake -P by PluginDirPerms_test [see CMakeLists.txt]: puts in a    #
# directory of SMSpp_PLUGIN_PATH a table that names a class with a plugin     #
# that does not exist, and checks that the probe PROBE reads it while only    #
# the user may write in the directory, refuses it, with the command that      #
# closes the directory, once others may write in it (by the permissions of    #
# POSIX, or by an entry of the access list of Windows that grants the right   #
# to change it to the Authenticated Users), reads it again after that         #
# command, and on Windows also with an entry that lets the Authenticated      #
# Users read it, refuses it with one that lets them delete the directory      #
# itself, and reads it after the command again; and that it refuses it once   #
# others may rename it through its parent, reads it again after the command   #
# that closes the parent, and, under POSIX, reads it in a parent that anyone  #
# may write in but that has the sticky bit, and refuses it, with the command  #
# that closes it, where a group that is not trusted may write in it, or else  #
# reads it [see SMSFactoryDir.h].                                             #
# --------------------------------------------------------------------------- #

set(_class SMSppPluginDirPermsProbe)

# out of the build tree, in the temporary files of the user: on Windows those
# of its profile, whose parents the others cannot change, and not the TEMP
# that a shell of MSYS2 sets to its own /tmp, open to all the users
set(_vars TMPDIR TEMP TMP)
if (CMAKE_HOST_WIN32)
    set(_vars TEMP TMP)
    if (IS_DIRECTORY "$ENV{LOCALAPPDATA}/Temp")
        file(TO_CMAKE_PATH "$ENV{LOCALAPPDATA}/Temp" _tmp)
        set(_vars)
    endif ()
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
set(_work "${_tmp}/smspp-plugin-dir-perms-${_id}")
set(_dir "${_work}/tables")
file(TO_NATIVE_PATH "${_dir}" _native)

function(_fail)
    file(REMOVE_RECURSE "${_work}")
    message(FATAL_ERROR ${ARGN})
endfunction()

function(_run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE _rc
            OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
    if (NOT _rc EQUAL 0)
        _fail("${ARGN} failed:\n${_out}")
    endif ()
endfunction()

# runs the probe, which is to give expected, and keeps its error in _err
function(_probe expected)
    execute_process(COMMAND "${PROBE}" ${_class} RESULT_VARIABLE _rc
            OUTPUT_VARIABLE _out ERROR_VARIABLE _e
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_STRIP_TRAILING_WHITESPACE)
    if (NOT (_rc EQUAL 0 AND _out STREQUAL expected))
        _fail("${PROBE} gives \"${_out}\" (exit ${_rc}), "
              "\"${expected}\" expected:\n${_e}")
    endif ()
    message(STATUS "${expected}: ${_e}")
    set(_err "${_e}" PARENT_SCOPE)
endfunction()

file(MAKE_DIRECTORY "${_dir}")
# on Windows the directory closed to the others, as the temporary files may
# not be (e.g., those of MSYS2), by its own access list, which grants the
# full control to the user only
if (CMAKE_HOST_WIN32)
    # the whoami of Windows, not that of MSYS2
    file(TO_CMAKE_PATH "$ENV{SystemRoot}" _sys)
    find_program(_whoami whoami PATHS "${_sys}/System32" NO_DEFAULT_PATH
                 REQUIRED)
    execute_process(COMMAND "${_whoami}" /user /fo csv /nh
                    OUTPUT_VARIABLE _who)
    if (NOT _who MATCHES "(S-1-[0-9-]+)")
        _fail("whoami gives no SID of the user: ${_who}")
    endif ()
    _run(icacls "${_native}" /inheritance:r
         /grant:r "*${CMAKE_MATCH_1}:(OI)(CI)F")
endif ()
file(WRITE "${_dir}/${_class}.smspp" "${_class} ${_class}-missing-plugin\n")
set(ENV{SMSpp_PLUGIN_PATH} "${_native}")

_probe(found)

# others may write in it
if (CMAKE_HOST_WIN32)
    _run(icacls "${_native}" /grant "*S-1-5-11:(OI)(CI)(M)")
else ()
    file(CHMOD "${_dir}" DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE
         OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_WRITE
         WORLD_EXECUTE)
endif ()
_probe(refused)

# the command that the error tells closes it
if (NOT _err MATCHES "closed by: (.*)\\)$")
    _fail("the error tells no command that closes ${_dir}: ${_err}")
endif ()
set(_cmd "${CMAKE_MATCH_1}")
if (CMAKE_HOST_WIN32)
    file(WRITE "${_work}/close.cmd" "@${_cmd}\r\n")
    file(TO_NATIVE_PATH "${_work}/close.cmd" _script)
    _run(cmd /c "${_script}")
else ()
    file(WRITE "${_work}/close.sh" "${_cmd}\n")
    _run(sh "${_work}/close.sh")
endif ()
_probe(found)

# reading is not writing, but deleting the directory itself is, since one
# then renames it and puts another at its path; the command closes it again
if (CMAKE_HOST_WIN32)
    _run(icacls "${_native}" /grant "*S-1-5-11:(OI)(CI)(RX)")
    _probe(found)
    _run(icacls "${_native}" /grant "*S-1-5-11:(D)")
    _probe(refused)
    if (NOT _err MATCHES "closed by: (.*)\\)$")
        _fail("the error tells no command that closes ${_dir}: ${_err}")
    endif ()
    file(WRITE "${_work}/close.cmd" "@${CMAKE_MATCH_1}\r\n")
    _run(cmd /c "${_script}")
    _probe(found)
endif ()

# others may replace the directory through its parent, where they may
# delete an entry (by the permissions of POSIX, if they may write in it and
# it has not the sticky bit; on Windows, by an entry that grants the right
# to delete a child), and the command that the error tells closes the
# parent; on POSIX the sticky bit, as in /tmp, keeps it closed
file(TO_NATIVE_PATH "${_work}" _parent)
if (CMAKE_HOST_WIN32)
    _run(icacls "${_parent}" /grant "*S-1-5-11:(DC)")
else ()
    _run(chmod 0757 "${_work}")
endif ()
_probe(refused)
if (NOT _err MATCHES "closed by: (.*)\\)$")
    _fail("the error tells no command that closes ${_work}: ${_err}")
endif ()
set(_cmd "${CMAKE_MATCH_1}")
if (CMAKE_HOST_WIN32)
    file(WRITE "${_work}/close.cmd" "@${_cmd}\r\n")
    _run(cmd /c "${_script}")
else ()
    file(WRITE "${_work}/close.sh" "${_cmd}\n")
    _run(sh "${_work}/close.sh")
endif ()
_probe(found)
if (NOT CMAKE_HOST_WIN32)
    _run(chmod 1777 "${_work}")
    _probe(found)
    _run(chmod 0755 "${_work}")
endif ()

# under POSIX, a directory that the group of the user may write in is read
# if the group is trusted (e.g., the private one of the user), else it is
# refused with the command that closes it, after which it is read again
if (NOT CMAKE_HOST_WIN32)
    _run(chmod 0775 "${_dir}")
    execute_process(COMMAND "${PROBE}" ${_class} OUTPUT_VARIABLE _out
            ERROR_VARIABLE _err OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_STRIP_TRAILING_WHITESPACE)
    if (_out STREQUAL "refused")
        if (NOT _err MATCHES "group .* may write in .*closed by: (.*)\\)$")
            _fail("the error tells no command that closes ${_dir}: ${_err}")
        endif ()
        file(WRITE "${_work}/close.sh" "${CMAKE_MATCH_1}\n")
        _run(sh "${_work}/close.sh")
        _probe(found)
    elseif (NOT _out STREQUAL "found")
        _fail("${PROBE} gives \"${_out}\" with ${_dir} open to the group:"
              "\n${_err}")
    endif ()
    message(STATUS "open to the group: ${_out}")
    _run(chmod 0755 "${_dir}")
    # a group whose members may already become the superuser is trusted,
    # checked where the user is in one (e.g., admin on macOS)
    execute_process(COMMAND id -Gn OUTPUT_VARIABLE _groups
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    separate_arguments(_groups UNIX_COMMAND "${_groups}")
    foreach (_g admin wheel sudo)
        list(FIND _groups ${_g} _i)
        if (NOT _i EQUAL -1)
            _run(chgrp ${_g} "${_dir}")
            _run(chmod 0775 "${_dir}")
            _probe(found)
            message(STATUS "open to the group ${_g}: found")
            _run(chmod 0755 "${_dir}")
            break()
        endif ()
    endforeach ()
endif ()

file(REMOVE_RECURSE "${_work}")
