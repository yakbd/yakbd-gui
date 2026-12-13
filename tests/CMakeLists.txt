find_package(Qt6 REQUIRED COMPONENTS Test)

# The released CLI the integration tests run: -DYAKBD_CLI=/path/to/yakbd, or fetched once into the build tree
# from the release pinned in tools/cli-pins.cmake.
set(YAKBD_CLI "" CACHE FILEPATH "yakbd binary for the integration tests (empty: fetch the pinned release)")
if(NOT YAKBD_CLI AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|aarch64|arm64")
  set(cli_dir ${CMAKE_BINARY_DIR}/cli)
  set(cli_asset linux-amd64)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set(cli_asset linux-arm64)
  endif()
  if(NOT EXISTS ${cli_dir}/yakbd)
    execute_process(COMMAND ${CMAKE_COMMAND} -DASSET=${cli_asset} -DDEST=${cli_dir}
                    -P ${CMAKE_SOURCE_DIR}/tools/fetch-cli.cmake RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
      message(WARNING "could not fetch the yakbd CLI; the integration tests will be skipped")
    endif()
  endif()
  if(EXISTS ${cli_dir}/yakbd)
    set(YAKBD_CLI ${cli_dir}/yakbd)
  endif()
endif()

set(test_env "QT_QPA_PLATFORM=offscreen;YAKBD_TESTDATA=${CMAKE_CURRENT_SOURCE_DIR}/data;YAKBD_CLI=${YAKBD_CLI}")

function(yakbd_test name)
  qt_add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE kblcore Qt6::Test)
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES ENVIRONMENT "${test_env}")
endfunction()

yakbd_test(tst_jsontree)
yakbd_test(tst_document)
yakbd_test(tst_cli)
yakbd_test(tst_appsettings)

# The widgets (offscreen; on Windows and macOS with the native platform).
qt_add_executable(tst_mainwindow tst_mainwindow.cpp)
target_link_libraries(tst_mainwindow PRIVATE kblui Qt6::Test)
add_test(NAME tst_mainwindow COMMAND tst_mainwindow)
set_tests_properties(tst_mainwindow PROPERTIES ENVIRONMENT "${test_env}")
qt_add_executable(tst_problems tst_problems.cpp)
target_link_libraries(tst_problems PRIVATE kblui Qt6::Test)
add_test(NAME tst_problems COMMAND tst_problems)
set_tests_properties(tst_problems PROPERTIES ENVIRONMENT "${test_env}")

qt_add_executable(tst_formats tst_formats.cpp)
target_link_libraries(tst_formats PRIVATE kblui Qt6::Test)
add_test(NAME tst_formats COMMAND tst_formats)
set_tests_properties(tst_formats PROPERTIES ENVIRONMENT "${test_env}")

qt_add_executable(tst_wheel tst_wheel.cpp)
target_link_libraries(tst_wheel PRIVATE kblui Qt6::Test)
add_test(NAME tst_wheel COMMAND tst_wheel)
set_tests_properties(tst_wheel PROPERTIES ENVIRONMENT "${test_env}")

qt_add_executable(tst_icon tst_icon.cpp)
target_link_libraries(tst_icon PRIVATE kblui Qt6::Test)
add_test(NAME tst_icon COMMAND tst_icon)
set_tests_properties(tst_icon PROPERTIES ENVIRONMENT "${test_env}")

qt_add_executable(tst_forms tst_forms.cpp)
target_link_libraries(tst_forms PRIVATE kblui Qt6::Test)
add_test(NAME tst_forms COMMAND tst_forms)
set_tests_properties(tst_forms PROPERTIES ENVIRONMENT "${test_env}")

qt_add_executable(tst_keyboard tst_keyboard.cpp)
target_link_libraries(tst_keyboard PRIVATE kblui Qt6::Test)
add_test(NAME tst_keyboard COMMAND tst_keyboard)
set_tests_properties(tst_keyboard PROPERTIES ENVIRONMENT "${test_env}")

qt_add_executable(tst_touch tst_touch.cpp)
target_link_libraries(tst_touch PRIVATE kblui Qt6::Test)
add_test(NAME tst_touch COMMAND tst_touch)
set_tests_properties(tst_touch PROPERTIES ENVIRONMENT "${test_env}")

qt_add_executable(tst_touchkey tst_touchkey.cpp)
target_link_libraries(tst_touchkey PRIVATE kblui Qt6::Test)
add_test(NAME tst_touchkey COMMAND tst_touchkey)
set_tests_properties(tst_touchkey PROPERTIES ENVIRONMENT "${test_env}")

# Accessibility (names, roles, Tab order, the decks' lists, right to left), high-contrast painting and the
# character picker.
foreach(t tst_a11y tst_contrast tst_charpicker)
  qt_add_executable(${t} ${t}.cpp)
  target_link_libraries(${t} PRIVATE kblui Qt6::Test)
  add_test(NAME ${t} COMMAND ${t})
  set_tests_properties(${t} PROPERTIES ENVIRONMENT "${test_env}")
endforeach()

# Per-OS shell: style choice, title bar, tinted icons (the Windows cases run in the Windows guest).
qt_add_executable(tst_winshell tst_winshell.cpp)
target_link_libraries(tst_winshell PRIVATE kblui Qt6::Test)
if(YAKBD_QWINDOWKIT)
  target_compile_definitions(tst_winshell PRIVATE YAKBD_TEST_TITLE_BAR)
endif()
add_test(NAME tst_winshell COMMAND tst_winshell)
set_tests_properties(tst_winshell PROPERTIES ENVIRONMENT "${test_env}")

# Screenshots in light and dark under Xvfb with the GTK platform theme (Linux, when xvfb-run exists).
option(YAKBD_GUI_SCREENSHOTS "Register the screenshots test" ON)
find_program(XVFB_RUN xvfb-run)
if(YAKBD_GUI_SCREENSHOTS AND XVFB_RUN AND UNIX AND NOT APPLE)
  add_test(NAME screenshots
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/screenshots.sh $<TARGET_FILE:yakbd-gui> ${CMAKE_BINARY_DIR}/screenshots
                   ${CMAKE_CURRENT_SOURCE_DIR}/data)
  set_tests_properties(screenshots PROPERTIES ENVIRONMENT "YAKBD_CLI=${YAKBD_CLI}" TIMEOUT 300)
  add_executable(pngstat pngstat.cpp)
  target_link_libraries(pngstat PRIVATE Qt6::Gui)
endif()

# The update check and its bar, with a fake yakbd (the test program itself) and, where Qt Network is built in, the
# real yakbd against a release.json served on 127.0.0.1. Qt Network is for this test only: the editor links none.
qt_add_executable(tst_updates tst_updates.cpp)
target_link_libraries(tst_updates PRIVATE kblui Qt6::Test)
if(NOT WIN32)
  find_package(Qt6 COMPONENTS Network)
  if(TARGET Qt6::Network)
    target_link_libraries(tst_updates PRIVATE Qt6::Network)
    target_compile_definitions(tst_updates PRIVATE YAKBD_TEST_SERVER)
  endif()
endif()
add_test(NAME tst_updates COMMAND tst_updates)
set_tests_properties(tst_updates PROPERTIES ENVIRONMENT "${test_env}")

# The bundled spec files are the pinned bytes (tools/spec-pins.cmake).
add_test(NAME spec-copies COMMAND ${CMAKE_COMMAND} -P ${CMAKE_SOURCE_DIR}/tools/spec-copies.cmake)

# The generator of resources/unicode/names.txt (tools/genucdnames), on a small hand-written UnicodeData.txt.
qt_add_executable(genucdnames ${CMAKE_SOURCE_DIR}/tools/genucdnames/main.cpp)
target_link_libraries(genucdnames PRIVATE Qt6::Core)
add_test(NAME genucdnames
         COMMAND ${CMAKE_COMMAND} -DGEN=$<TARGET_FILE:genucdnames> -DDATA=${CMAKE_CURRENT_SOURCE_DIR}/data/ucd-sample
                 -DOUT=${CMAKE_CURRENT_BINARY_DIR}/ucd-sample-names.txt -P ${CMAKE_SOURCE_DIR}/tools/genucdnames/check.cmake)
