# Applies PATCH to the source tree this runs in, once: a tree whose MARKED file already has MARK in it is left as it is.
# cmake -DPATCH=<file.patch> -DMARKED=<file> -DMARK=<text> -P ApplyPatch.cmake
file(READ "${MARKED}" Text)
string(FIND "${Text}" "${MARK}" At)
if(NOT At EQUAL -1)
	return()
endif()
find_program(PATCH_TOOL patch REQUIRED)
execute_process(COMMAND "${PATCH_TOOL}" -p1 --forward -i "${PATCH}" RESULT_VARIABLE Result OUTPUT_VARIABLE Output ERROR_VARIABLE Output)
if(NOT Result EQUAL 0)
	message(FATAL_ERROR "${PATCH} cannot be applied:\n${Output}")
endif()
