# --describe on a .mszx archive (#363):
#   1. A v2 batch archive of a.mzML (= TEST_MZML) + b.mzML (= TEST_MZML_B):
#      CSV has one row per member with its num_spectra, and --json parses,
#      reports container "batch", both members, and embeds the manifest.
#   2. The v1 fixture (V1_MSZX), which predates batch archives, describes too.
#   3. A .mszx that is not a tar fails with a non-zero exit, not a footer read.
#
# Expected variables: EXECUTABLE, TEST_MZML, TEST_MZML_B, V1_MSZX, TEMP_DIR

foreach(F "${EXECUTABLE}" "${TEST_MZML}" "${TEST_MZML_B}" "${V1_MSZX}")
    if(NOT EXISTS "${F}")
        message(FATAL_ERROR "Missing: ${F}")
    endif()
endforeach()

file(REMOVE_RECURSE "${TEMP_DIR}")
file(MAKE_DIRECTORY "${TEMP_DIR}/in")
configure_file("${TEST_MZML}" "${TEMP_DIR}/in/a.mzML" COPYONLY)
configure_file("${TEST_MZML_B}" "${TEMP_DIR}/in/b.mzML" COPYONLY)

function(run_ok)
    execute_process(COMMAND ${ARGN}
        RESULT_VARIABLE R OUTPUT_VARIABLE O ERROR_VARIABLE E)
    if(NOT R EQUAL 0)
        message(STATUS "out: ${O}\nerr: ${E}")
        message(FATAL_ERROR "command failed (${R}): ${ARGN}")
    endif()
    set(RUN_OUT "${O}" PARENT_SCOPE)
endfunction()

function(expect_match TEXT PATTERN)
    if(NOT TEXT MATCHES "${PATTERN}")
        message(STATUS "output: ${TEXT}")
        message(FATAL_ERROR "expected output to match '${PATTERN}'")
    endif()
endfunction()

# Number of spectra in each input, read from its own --describe.
function(msz_num_spectra MZML OUTVAR)
    get_filename_component(NAME "${MZML}" NAME_WE)
    set(MSZ "${TEMP_DIR}/${NAME}.msz")
    run_ok("${EXECUTABLE}" "${MZML}" "${MSZ}")
    run_ok("${EXECUTABLE}" --json -d "${MSZ}")
    string(REGEX MATCH "\"num_spectra\": *([0-9]+)" _ "${RUN_OUT}")
    set(${OUTVAR} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()
msz_num_spectra("${TEMP_DIR}/in/a.mzML" NA)
msz_num_spectra("${TEMP_DIR}/in/b.mzML" NB)

# --- Step 1: v2 batch archive ---
set(ARCHIVE "${TEMP_DIR}/cohort.mszx")
run_ok("${EXECUTABLE}" --batch "${TEMP_DIR}/in" -o "${ARCHIVE}")

run_ok("${EXECUTABLE}" --describe "${ARCHIVE}")
expect_match("${RUN_OUT}" "^entry,size,num_spectra,")
expect_match("${RUN_OUT}" "\na\\.msz,[0-9]+,${NA},")
expect_match("${RUN_OUT}" "\nb\\.msz,[0-9]+,${NB},")

run_ok("${EXECUTABLE}" --describe --json "${ARCHIVE}")
set(JSON "${RUN_OUT}")
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    string(JSON CONTAINER GET "${JSON}" container)
    string(JSON N GET "${JSON}" n_entries)
    string(JSON E0 GET "${JSON}" entries 0 entry)
    string(JSON S0 GET "${JSON}" entries 0 num_spectra)
    string(JSON MV GET "${JSON}" manifest version)
    string(JSON MN LENGTH "${JSON}" manifest spectra_files)
    if(NOT CONTAINER STREQUAL "batch" OR NOT N EQUAL 2 OR NOT E0 STREQUAL "a.msz"
       OR NOT S0 EQUAL NA OR NOT MV STREQUAL "2.0" OR NOT MN EQUAL 2)
        message(STATUS "output: ${JSON}")
        message(FATAL_ERROR "unexpected --describe --json output")
    endif()
else()
    expect_match("${JSON}" "\"container\": \"batch\"")
    expect_match("${JSON}" "\"n_entries\": 2")
    expect_match("${JSON}" "\"manifest\": {")
endif()

# --- Step 2: v1 fixture ---
run_ok("${EXECUTABLE}" --describe "${V1_MSZX}")
expect_match("${RUN_OUT}" "\n[^,\n]+\\.msz,[0-9]+,[0-9]+,")
run_ok("${EXECUTABLE}" --describe --json "${V1_MSZX}")
expect_match("${RUN_OUT}" "\"n_entries\": 1")
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.19)
    string(JSON _ TYPE "${RUN_OUT}" entries)  # fails unless it parses
endif()

# --- Step 3: not a tar ---
set(BOGUS "${TEMP_DIR}/bogus.mszx")
file(WRITE "${BOGUS}" "this is not a tar archive\n")
execute_process(COMMAND "${EXECUTABLE}" --describe "${BOGUS}"
    RESULT_VARIABLE R OUTPUT_VARIABLE O ERROR_VARIABLE E)
if(R EQUAL 0)
    message(FATAL_ERROR "--describe on a non-tar .mszx should fail")
endif()
if(E MATCHES "read_footer")
    message(FATAL_ERROR "--describe on a .mszx still reads an MSZ footer: ${E}")
endif()

file(REMOVE_RECURSE "${TEMP_DIR}")
message(STATUS "Test passed!")
