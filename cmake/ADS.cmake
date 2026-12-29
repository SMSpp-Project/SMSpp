# --------------------------------------------------------------------------- #
# ADS.cmake                                                                   #
#                                                                             #
# Fetches ADS (the header-only library of algorithms and data structures on   #
# whose pool of threads the Executor of the core runs) into the build tree,   #
# as smspp_fetch_ads(), after which smspp_ads_SOURCE_DIR is the directory     #
# whose include/ is to add to the include paths of the only source that uses  #
# it, src/ExecutorThreadPool.cpp. Only the headers are used, so the sources   #
# are fetched, not built, at the commit SMSpp_ADS_COMMIT; the content is      #
# named smspp_ads, apart from the ADS that some modules fetch at a commit of  #
# their own, and FETCHCONTENT_SOURCE_DIR_SMSPP_ADS gives a source tree in     #
# place of the fetch:                                                         #
#     smspp_fetch_ads()                                                       #
#     set_source_files_properties(<source> PROPERTIES INCLUDE_DIRECTORIES     #
#                                 ${smspp_ads_SOURCE_DIR}/include)            #
# --------------------------------------------------------------------------- #

include(FetchContent)

set(SMSpp_ADS_COMMIT 0787c4d8586c2e4ff004d423ac576999960343fe
    CACHE STRING "The commit of ADS to download")

macro(smspp_fetch_ads)
    FetchContent_Declare(
            smspp_ads
            GIT_REPOSITORY https://github.com/dmeoli/ADS.git
            GIT_TAG ${SMSpp_ADS_COMMIT}
            # the sources are fetched, not built
            SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(smspp_ads)
endmacro()
