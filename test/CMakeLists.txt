# sid tests: one program with all test cases, run by ctest
#   sid_test                  all cases
#   sid_test --filter synth   the cases whose name starts with "synth"

# the bit streams the MP3 tests decode are not in the repository (vectors/readme.md): the ones that are missing are
# fetched here, and a file is kept only when its SHA-256 is the one of vectors/sha256.txt. -DSID_FETCH_VECTORS=OFF:
# nothing is fetched (tools/mp3_vectors.py gets them as well). Without the streams the MP3 tests fail.
# A download that fails is tried again after 1, 2 and 4 seconds; once a file has failed for good (no network), the
# others get a single try
option(SID_FETCH_VECTORS "Fetch the MP3 bit streams of the tests that are missing" ON)
set(SID_VECTORS_ORIGIN "https://raw.githubusercontent.com/lieff/minimp3/eeac2cfdd459f29581132419f870c55cb76c1ddc/vectors")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/vectors/sha256.txt" SID_VECTORS REGEX "\\.bit$")
set(SID_VECTORS_WAITS 0 1 2 4)
foreach(line ${SID_VECTORS})
  string(REGEX MATCH "^([0-9a-f]+) +(.+)$" found "${line}")
  set(sum  "${CMAKE_MATCH_1}")
  set(name "${CMAKE_MATCH_2}")
  set(path "${CMAKE_CURRENT_SOURCE_DIR}/vectors/${name}")
  if(NOT EXISTS "${path}")
    if(SID_FETCH_VECTORS)
      set(got "")
      foreach(wait ${SID_VECTORS_WAITS})
        if(NOT got STREQUAL sum)
          if(wait GREATER 0)
            execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep ${wait})
          endif()
          file(DOWNLOAD "${SID_VECTORS_ORIGIN}/${name}" "${path}.part" STATUS status INACTIVITY_TIMEOUT 10 TIMEOUT 60)
          list(GET status 0 code)
          if(code EQUAL 0)
            file(SHA256 "${path}.part" got)
          endif()
        endif()
      endforeach()
      if(got STREQUAL sum)
        file(RENAME "${path}.part" "${path}")
        message(STATUS "sid: fetched test/vectors/${name}")
      else()
        file(REMOVE "${path}.part")
        set(SID_VECTORS_WAITS 0)
        message(WARNING "sid: test/vectors/${name} could not be fetched (${status}): the MP3 tests will fail")
      endif()
    else()
      message(WARNING "sid: test/vectors/${name} is missing (tools/mp3_vectors.py gets it): the MP3 tests will fail")
    endif()
  endif()
endforeach()

add_executable(sid_test
  main.cpp
  test_tone.cpp
  test_synth.cpp
  test_port.cpp
  test_mod.cpp
  test_midi.cpp
  test_meter.cpp
  test_mixer.cpp
  test_motemp3.cpp
  test_rtttl.cpp
  test_sfx.cpp
  test_spectrum.cpp
  test_jam.cpp
  test_fx.cpp
  test_equalizer.cpp
)
target_link_libraries(sid_test PRIVATE sid::sid)
target_compile_definitions(sid_test PRIVATE SID_TEST_VECTORS="${CMAKE_CURRENT_SOURCE_DIR}/vectors")
sid_warnings(sid_test)

# the port tests write their files into the working directory
add_test(NAME sid_test COMMAND sid_test WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")

