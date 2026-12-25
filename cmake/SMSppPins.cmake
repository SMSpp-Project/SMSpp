# --------------------------------------------------------------------------- #
# SMSppPins.cmake                                                             #
#                                                                             #
# smspp_write_pins(<root> <file>) writes in <file> the pins of the umbrella   #
# checked out in <root>: for each submodule, nested ones included where their #
# parent is checked out, its path, the URL of its repository and the commit   #
# that the gitlink of its parent pins, read from the commit checked out in    #
# <root>. The relative URLs of .gitmodules are resolved against               #
# SMSpp_UMBRELLA_URL, the repository of the umbrella, and the nested ones     #
# against the URL of their parent. The core installs the file next to the     #
# map of the classes [see the CMakeLists.txt of SMS++], so that whoever adds  #
# a module to an installed core fetches it at the commit the core was built   #
# with.                                                                       #
#                                                                             #
# Run with cmake -P, it writes SMSpp_PINS_FILE out of the umbrella in         #
# SMSpp_PINS_ROOT: packaging/tarball.sh does so, as a tarball has no .git.    #
# --------------------------------------------------------------------------- #

if (NOT SMSpp_UMBRELLA_URL)
    set(SMSpp_UMBRELLA_URL "https://gitlab.com/smspp/smspp-project.git")
endif ()

# url resolved against base as git resolves the URL of a submodule
function(_smspp_pins_url url base out)
    if (NOT url MATCHES "^\\.\\.?/")
        set(${out} "${url}" PARENT_SCOPE)
        return()
    endif ()
    string(REGEX REPLACE "/+$" "" base "${base}")
    while (url MATCHES "^\\.\\.?/")
        if (url MATCHES "^\\.\\./")
            string(REGEX REPLACE "/[^/]*$" "" base "${base}")
        endif ()
        string(REGEX REPLACE "^\\.\\.?/" "" url "${url}")
    endwhile ()
    set(${out} "${base}/${url}" PARENT_SCOPE)
endfunction()

# the records of the gitlinks of commit in the repository dir, whose URL is
# base, with their paths below prefix
function(_smspp_pins_level dir commit base prefix out)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${dir}" ls-tree -r
            "${commit}" OUTPUT_VARIABLE _tree RESULT_VARIABLE _res
            ERROR_QUIET)
    if (_res)
        return()
    endif ()
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${dir}" config
            --blob "${commit}:.gitmodules"
            --get-regexp "^submodule\\..*\\.(path|url)$"
            OUTPUT_VARIABLE _mods ERROR_QUIET)
    string(REPLACE "\n" ";" _mods "${_mods}")
    foreach (_line IN LISTS _mods)
        if (_line MATCHES "^submodule\\.(.*)\\.(path|url) (.*)$")
            set(_${CMAKE_MATCH_2}_${CMAKE_MATCH_1} "${CMAKE_MATCH_3}")
            if (CMAKE_MATCH_2 STREQUAL "path")
                set(_name_${CMAKE_MATCH_3} "${CMAKE_MATCH_1}")
            endif ()
        endif ()
    endforeach ()
    set(_records "${${out}}")
    string(REPLACE "\n" ";" _tree "${_tree}")
    foreach (_line IN LISTS _tree)
        if (NOT _line MATCHES "^160000 commit ([0-9a-f]+)\t(.*)$")
            continue()
        endif ()
        set(_sha "${CMAKE_MATCH_1}")
        set(_path "${CMAKE_MATCH_2}")
        set(_url "-")
        if (DEFINED _name_${_path})
            _smspp_pins_url("${_url_${_name_${_path}}}" "${base}" _url)
        endif ()
        string(APPEND _records "${prefix}${_path} ${_url} ${_sha}\n")
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${dir}/${_path}"
                cat-file -e "${_sha}^{commit}" RESULT_VARIABLE _res
                OUTPUT_QUIET ERROR_QUIET)
        if (NOT _res AND EXISTS "${dir}/${_path}/.git")
            _smspp_pins_level("${dir}/${_path}" "${_sha}" "${_url}"
                    "${prefix}${_path}/" _records)
        endif ()
    endforeach ()
    set(${out} "${_records}" PARENT_SCOPE)
endfunction()

function(smspp_write_pins root file)
    find_program(GIT_EXECUTABLE git)
    if (NOT GIT_EXECUTABLE)
        message(FATAL_ERROR "smspp_write_pins: git not found")
    endif ()
    set(_records "")
    _smspp_pins_level("${root}" HEAD "${SMSpp_UMBRELLA_URL}" "" _records)
    file(WRITE "${file}" "\
###############################################################################
#                               smspp-pins.tsv                                #
#                                                                             #
# The submodules of the umbrella that built this SMS++, one per line, with    #
# the fields separated by blanks: the path, the URL of the repository (- if   #
# .gitmodules has none) and the commit pinned. Written by SMSppPins.cmake of  #
# SMS++: do not edit it.                                                      #
###############################################################################
${_records}")
endfunction()

if (CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
    smspp_write_pins("${SMSpp_PINS_ROOT}" "${SMSpp_PINS_FILE}")
endif ()
