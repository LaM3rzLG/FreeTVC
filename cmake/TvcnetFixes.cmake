# SPDX-License-Identifier: GPL-3.0-or-later
# Builds freeTVC's fixed copies of TVCnet's Hayes modem (third_party/tvcnet) in place of the firmware's own files.
# The hashes are those of the files the copies were made from: changed ones stop the configure, so a newer
# firmware is never replaced unnoticed.
function(freetvc_tvcnet_fixes source_dir fixes_dir)
    set(hash_src/hayes.cpp 72541ba05a1338d99f4b53e5355e2fae2c8de1599ed53bfbf7db3936920a1d0c)
    set(hash_include/tvcnet/hayes.hpp 6a463672e9e5cc9352143921c83bffb2fddd4faee49fc04d63fa9f63b6f31f17)
    foreach(file src/hayes.cpp include/tvcnet/hayes.hpp)
        file(SHA256 ${source_dir}/common/${file} hash)
        if(NOT hash STREQUAL "${hash_${file}}")
            message(FATAL_ERROR "TVCnet: common/${file} changed in the firmware, so freeTVC's fixed copy in third_party/tvcnet "
                                "no longer fits. If the firmware has the fix, remove third_party/tvcnet and "
                                "cmake/TvcnetFixes.cmake with their use in third_party/CMakeLists.txt; otherwise carry the fix over "
                                "to the new files and update the hashes in cmake/TvcnetFixes.cmake.")
        endif()
    endforeach()
    get_target_property(sources tvcnet_common SOURCES)
    list(FIND sources common/src/hayes.cpp at)
    if(at EQUAL -1)
        message(FATAL_ERROR "TVCnet: tvcnet_common does not build common/src/hayes.cpp; see cmake/TvcnetFixes.cmake")
    endif()
    list(REMOVE_AT sources ${at})
    set_property(TARGET tvcnet_common PROPERTY SOURCES ${sources} ${fixes_dir}/src/hayes.cpp)
    target_include_directories(tvcnet_common BEFORE PUBLIC ${fixes_dir}/include)
endfunction()
