# Builds the WinUI3Style widget style plugin (LGPL-2.1, unmodified, at the commit pinned in tools/windows-pins.cmake)
# as its own shared plugin, qwinui3style.dll; the editor finds it in plugins/styles (styles/ beside the exe).
#
#   cmake -DWORK=<dir> -DDEST=<styles dir> [-DARGS="<configure args separated by ;>"] -P tools/winui3style.cmake
#
# ARGS carries what the editor's own configure gets: generator, CMAKE_PREFIX_PATH, toolchain file, QT_HOST_PATH.
include("${CMAKE_CURRENT_LIST_DIR}/windows-pins.cmake")
if(NOT WORK OR NOT DEST)
  message(FATAL_ERROR "pass -DWORK=<dir> -DDEST=<styles dir>")
endif()
set(src "${WORK}/WinUI3Style-${WINUI3STYLE_COMMIT}")
if(NOT EXISTS "${src}/CMakeLists.txt")
  file(DOWNLOAD "${WINUI3STYLE_URL}" "${WORK}/winui3style.tar.gz" EXPECTED_HASH SHA256=${WINUI3STYLE_SHA256} STATUS st)
  list(GET st 0 code)
  if(NOT code EQUAL 0)
    message(FATAL_ERROR "WinUI3Style ${WINUI3STYLE_COMMIT}: ${st}")
  endif()
  file(ARCHIVE_EXTRACT INPUT "${WORK}/winui3style.tar.gz" DESTINATION "${WORK}")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -S "${src}" -B "${WORK}/winui3style-build" ${ARGS} -DCMAKE_BUILD_TYPE=Release
                        -DWINUI3STYLE_BUILD_PLUGIN=ON -DWINUI3STYLE_BUILD_DEMO=OFF -DWINUI_ENABLE_TESTS=OFF
                RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "WinUI3Style configure failed")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} --build "${WORK}/winui3style-build" --config Release --target winui3styleplugin
                RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "WinUI3Style build failed")
endif()
file(GLOB_RECURSE plugin
     "${WORK}/winui3style-build/*qwinui3style.dll" "${WORK}/winui3style-build/*qwinui3style.so"
     "${WORK}/winui3style-build/*qwinui3style.dylib")
list(FILTER plugin EXCLUDE REGEX "CMakeFiles")
if(NOT plugin)
  message(FATAL_ERROR "no qwinui3style plugin in ${WORK}/winui3style-build")
endif()
list(GET plugin 0 plugin)
file(COPY "${plugin}" DESTINATION "${DEST}")
message(STATUS "WinUI3Style ${WINUI3STYLE_COMMIT}: ${DEST}")
