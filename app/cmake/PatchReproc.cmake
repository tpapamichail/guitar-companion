# PATCH_COMMAND for reproc 14.2.7 (run from the extracted source directory).
#
# reproc's Windows command-line builder only quotes arguments that contain
# whitespace or '"', so an empty argument becomes nothing at all and the child
# never sees it. Quote empty arguments too ("" parses back to an empty string).
# Idempotent: FetchContent may re-run the patch step on an already patched tree.

set(_file "reproc/src/process.windows.c")
file(READ "${_file}" _text)
set(_marker "/* gc: quote empty arguments */")
string(FIND "${_text}" "${_marker}" _patched)
if(_patched EQUAL -1)
    set(_before "  bool should_escape = false;\n")
    set(_after "  bool should_escape = argument[0] == '\\0'; ${_marker}\n")
    string(FIND "${_text}" "${_before}" _found)
    if(_found EQUAL -1)
        message(FATAL_ERROR "PatchReproc: ${_file} does not match reproc 14.2.7")
    endif()
    string(REPLACE "${_before}" "${_after}" _text "${_text}")
    file(WRITE "${_file}" "${_text}")
endif()
