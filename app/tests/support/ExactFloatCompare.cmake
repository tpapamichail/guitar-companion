# gc_tests_exact_float_compare(<sources…>): ported Swift tests compare floats
# exactly (like Swift's ==), so -Wfloat-equal is silenced for those files only.
function(gc_tests_exact_float_compare)
    if(NOT MSVC)
        set_source_files_properties(${ARGN} TARGET_DIRECTORY gc_tests
            PROPERTIES COMPILE_OPTIONS -Wno-float-equal)
    endif()
endfunction()
