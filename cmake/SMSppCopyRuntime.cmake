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
# SMSpp_resolve_class() in SMSFactory.h].                                     #
# --------------------------------------------------------------------------- #

string(REPLACE "?" ";" _files "${SMSpp_FILES}")
if (_files)
    file(LOCK "${SMSpp_DESTINATION}" DIRECTORY GUARD PROCESS TIMEOUT 600)
    file(COPY ${_files} DESTINATION "${SMSpp_DESTINATION}")
    if (SMSpp_MAP)
        get_filename_component(_dir "${SMSpp_MAP}" DIRECTORY)
        file(COPY "${SMSpp_MAP}" DESTINATION "${SMSpp_DESTINATION}/smspp")
        if (EXISTS "${_dir}/channels.tsv")
            file(COPY "${_dir}/channels.tsv"
                 DESTINATION "${SMSpp_DESTINATION}/smspp")
        endif ()
    endif ()
endif ()
