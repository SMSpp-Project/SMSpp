# --------------------------------------------------------------------------- #
# SMSppCopyRuntime.cmake                                                      #
#                                                                             #
# Run with cmake -P by smspp_copy_runtime() [see SMSppModule.cmake]: copies   #
# the files SMSpp_FILES, separated by ? (which no path of Windows has, and    #
# which cmd.exe does not take as a pipe, as it does |), into the directory    #
# SMSpp_DESTINATION, the ones already there with the same time stamp          #
# excepted, holding a lock on the directory so that two targets that share    #
# it do not copy the same file at the same time; with them, the map of the    #
# classes SMSpp_MAP, if given, and the channels.tsv next to it into its       #
# subdirectory smspp, where the copy of the core looks for them [see          #
# SMSpp_resolve_class() in SMSFactory.h]. Each file is copied aside and then  #
# renamed into its place, so that a program that reads it meanwhile without   #
# the lock (the applocal step of vcpkg of another target) finds it whole,     #
# the old one or the new one, and the rename is tried again while that        #
# program holds it open.                                                      #
# --------------------------------------------------------------------------- #

string(REPLACE "?" ";" _files "${SMSpp_FILES}")

# copies the file _from into the directory _to, unless one with its time
# stamp is there, aside first and then by a rename into its place
function(_copy _from _to)
    get_filename_component(_name "${_from}" NAME)
    if (EXISTS "${_to}/${_name}")
        file(TIMESTAMP "${_from}" _t1 "%Y%m%d%H%M%S" UTC)
        file(TIMESTAMP "${_to}/${_name}" _t2 "%Y%m%d%H%M%S" UTC)
        if (_t1 STREQUAL _t2)
            return()
        endif ()
    endif ()
    set(_aside "${_to}/.smspp-copy")
    file(COPY "${_from}" DESTINATION "${_aside}")
    foreach (_try RANGE 60)
        file(RENAME "${_aside}/${_name}" "${_to}/${_name}" RESULT _rc)
        if (_rc EQUAL 0)
            return()
        endif ()
        execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1)
    endforeach ()
    message(FATAL_ERROR "${_name} cannot be put in ${_to}: ${_rc}")
endfunction()

if (_files)
    file(LOCK "${SMSpp_DESTINATION}" DIRECTORY GUARD PROCESS TIMEOUT 600)
    foreach (_file IN LISTS _files)
        _copy("${_file}" "${SMSpp_DESTINATION}")
    endforeach ()
    if (SMSpp_MAP)
        get_filename_component(_dir "${SMSpp_MAP}" DIRECTORY)
        file(MAKE_DIRECTORY "${SMSpp_DESTINATION}/smspp")
        _copy("${SMSpp_MAP}" "${SMSpp_DESTINATION}/smspp")
        if (EXISTS "${_dir}/channels.tsv")
            _copy("${_dir}/channels.tsv" "${SMSpp_DESTINATION}/smspp")
        endif ()
    endif ()
    file(REMOVE_RECURSE "${SMSpp_DESTINATION}/.smspp-copy"
         "${SMSpp_DESTINATION}/smspp/.smspp-copy")
endif ()
