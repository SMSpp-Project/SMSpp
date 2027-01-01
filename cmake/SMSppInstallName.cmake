# --------------------------------------------------------------------------- #
# SMSppInstallName.cmake                                                      #
#                                                                             #
# smspp_check_install_name(<package> <library> <id> [<note>...]), called      #
# by the find modules of the libraries whose install name on macOS may be     #
# one with which a program links but does not start (dyld: Library not        #
# loaded): warns when the install name of <library> is neither under          #
# @rpath/ nor the path of the library itself, and prints the commands that    #
# make it <id> once, followed by the pieces of <note>. Nothing is done on     #
# the other systems, and the installation of the package is never changed     #
# here.                                                                       #
# --------------------------------------------------------------------------- #

function(smspp_check_install_name _pkg _lib _new)
    if (NOT APPLE)
        return()
    endif ()
    get_filename_component(_real "${_lib}" REALPATH)
    execute_process(COMMAND otool -D "${_real}"
            RESULT_VARIABLE _result
            OUTPUT_VARIABLE _id
            ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
    # the install name is the last line, after the one with the file
    string(REGEX REPLACE ".*\n" "" _id "${_id}")
    if (NOT _result EQUAL 0 OR "${_id}" STREQUAL "" OR
            "${_id}" MATCHES "^@rpath/")
        return()
    endif ()
    if (IS_ABSOLUTE "${_id}" AND EXISTS "${_id}")
        get_filename_component(_id_real "${_id}" REALPATH)
        if ("${_id_real}" STREQUAL "${_real}")
            return()
        endif ()
    endif ()
    string(CONCAT _note ${ARGN})
    get_filename_component(_dir "${_real}" DIRECTORY)
    get_filename_component(_name "${_real}" NAME)
    message(WARNING "The ${_pkg} library ${_real} has the install name "
            "${_id}, which is neither under @rpath/ nor its own path: "
            "programs link with it but do not start (dyld: Library not "
            "loaded). Fix it once, then run cmake and build again, with\n"
            "  cd ${_dir}\n"
            "  install_name_tool -id ${_new} ${_name}\n"
            "  codesign --force --sign - ${_name}\n"
            "(the second command signs the library again, ad hoc, as the "
            "first one invalidates its signature). ${_note}")
endfunction()

# --------------------------------------------------------------------------- #
