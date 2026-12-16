function(vita_profile_entry source anchor path period)
    string(FIND "${${source}}" "${anchor}" offset)
    if(offset LESS 0)
        message(FATAL_ERROR "Missing pinned Vita profiling anchor for ${path}.")
    endif()
    string(REPLACE "${anchor}" "${anchor}
    vita::cpu_profile::Sample<vita::cpu_profile::Path::${path}, ${period}> profile{${ARGN}};"
        instrumented "${${source}}")
    set(${source} "${instrumented}" PARENT_SCOPE)
endfunction()
