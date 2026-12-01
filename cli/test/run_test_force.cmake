# Existing output files are not overwritten unless -f/--force is given (#303).
#   1. Compressing onto an existing file fails, says to use -f/--force, and
#      leaves the existing file untouched.
#   2. With -f (and --force) the same command overwrites it.
#   3. Non-regular outputs (/dev/null) still work without -f. POSIX only.
#
# Expected variables: EXECUTABLE, TEST_MZML, TEMP_DIR

if(NOT EXISTS "${EXECUTABLE}")
    message(FATAL_ERROR "Executable not found: ${EXECUTABLE}")
endif()

file(REMOVE_RECURSE "${TEMP_DIR}")
file(MAKE_DIRECTORY "${TEMP_DIR}")

set(OUT "${TEMP_DIR}/out.msz")
file(WRITE "${OUT}" "existing contents")

# --- 1: refuse without -f ---
execute_process(
    COMMAND "${EXECUTABLE}" "${TEST_MZML}" "${OUT}"
    RESULT_VARIABLE R OUTPUT_VARIABLE O ERROR_VARIABLE E)
if(R EQUAL 0)
    message(FATAL_ERROR "compressing onto an existing file should fail without -f")
endif()
if(NOT E MATCHES "already exists. Use -f/--force")
    message(FATAL_ERROR "expected an 'already exists' message, got: ${E}")
endif()
file(READ "${OUT}" CONTENTS)
if(NOT CONTENTS STREQUAL "existing contents")
    message(FATAL_ERROR "existing output was modified or removed without -f")
endif()

# --- 2: -f / --force overwrite ---
foreach(FLAG -f --force)
    execute_process(
        COMMAND "${EXECUTABLE}" ${FLAG} "${TEST_MZML}" "${OUT}"
        RESULT_VARIABLE R OUTPUT_VARIABLE O ERROR_VARIABLE E)
    if(NOT R EQUAL 0)
        message(FATAL_ERROR "${FLAG} should overwrite but failed (${R}): ${E}")
    endif()
    file(READ "${OUT}" HEAD LIMIT 32)
    if(HEAD MATCHES "existing contents")
        message(FATAL_ERROR "${FLAG} did not overwrite the existing file")
    endif()
    execute_process(
        COMMAND "${EXECUTABLE}" -f "${OUT}" "${TEMP_DIR}/roundtrip.mzML"
        RESULT_VARIABLE DR ERROR_VARIABLE DE)
    if(NOT DR EQUAL 0)
        message(FATAL_ERROR "overwritten .msz does not decompress (${DR}): ${DE}")
    endif()
endforeach()

# --- 3: devices are not "existing files" ---
if(NOT WIN32)
    execute_process(
        COMMAND "${EXECUTABLE}" "${TEST_MZML}" /dev/null
        RESULT_VARIABLE R ERROR_VARIABLE E)
    if(NOT R EQUAL 0)
        message(FATAL_ERROR "writing to /dev/null should not need -f (${R}): ${E}")
    endif()
endif()

file(REMOVE_RECURSE "${TEMP_DIR}")
message(STATUS "Force/overwrite tests passed.")
