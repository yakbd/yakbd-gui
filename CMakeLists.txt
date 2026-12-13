cmake_minimum_required(VERSION 3.25)
project(yakbd-gui VERSION 0.10.1 LANGUAGES CXX)

# The full version, with a pre-release part CMake's VERSION cannot hold (0.4.0-rehearsal.1). The release workflow sets it;
# local builds are "-dev". About, --version, package file names and release notes use it.
set(YAKBD_GUI_VERSION_FULL "${PROJECT_VERSION}-dev" CACHE STRING "Full version of the editor")
if(NOT YAKBD_GUI_VERSION_FULL MATCHES "^${PROJECT_VERSION}(-[0-9A-Za-z.]+)?$")
  message(FATAL_ERROR "YAKBD_GUI_VERSION_FULL ${YAKBD_GUI_VERSION_FULL} does not start with ${PROJECT_VERSION}")
endif()

if(WIN32)
  # Windows packages are one flat folder: the exe, Qt DLLs and plugins/ beside it (and yakbd.exe). Set
  # before Qt's project setup, which records the install directories for its deployment script.
  set(CMAKE_INSTALL_BINDIR "." CACHE PATH "Executables (Windows: the package root)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Qt is pinned to one release (tools/qt-pins.cmake); the build accepts that minor series only.
find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Widgets Svg)
qt_standard_project_setup(REQUIRES 6.12)

option(YAKBD_GUI_TESTS "Build the tests (needs Qt Test)" ON)

# The document model, CLI bridge and report: no UI, shared by the app and the tests.
add_library(kblcore STATIC
  src/jsontree.cpp src/jsontree.h
  src/jsontext.cpp src/jsontext.h
  src/kbldocument.cpp src/kbldocument.h src/kbllayout.cpp src/kbltouch.cpp
  src/keygeometry.cpp src/keygeometry.h
  src/reportmodel.cpp src/reportmodel.h
  src/cli.cpp src/cli.h
  src/schemamodel.cpp src/schemamodel.h
  src/appsettings.cpp src/appsettings.h
  src/ucdnames.cpp src/ucdnames.h
)
target_include_directories(kblcore PUBLIC src)
target_link_libraries(kblcore PUBLIC Qt6::Core Qt6::Gui)
target_compile_definitions(kblcore PUBLIC YAKBD_GUI_VERSION="${YAKBD_GUI_VERSION_FULL}")
# The bundled schemas, one per format version (generated forms), the New template, the app icon and the Unicode
# character names (the character picker; tools/genucdnames), at :/yakbd/...
qt_add_resources(kblcore yakbd
  PREFIX /yakbd
  BASE resources
  FILES
    resources/templates/new.kbl.json
    resources/schema/0.4/kbl.schema.json
    resources/schema/0.4/kbl.known-values.json
    resources/schema/0.5/kbl.schema.json
    resources/schema/0.5/kbl.known-values.json
    resources/schema/0.6/kbl.schema.json
    resources/schema/0.6/kbl.known-values.json
    resources/schema/0.7/kbl.schema.json
    resources/schema/0.7/kbl.known-values.json
    resources/schema/0.8/kbl.schema.json
    resources/schema/0.8/kbl.known-values.json
    resources/icons/yakbd.svg
    resources/unicode/names.txt
)

# The update check: asks the yakbd it runs (`version -check -json -product editor`); the editor uses no network.
target_sources(kblcore PRIVATE src/updatecheck.cpp src/updatecheck.h)

# The widgets: the main window, its pages and dialogs (the app and the widget tests link them).
add_library(kblui STATIC
  src/ui/asker.cpp src/ui/asker.h
  src/ui/charpicker.cpp src/ui/charpicker.h
  src/ui/mainwindow.cpp src/ui/mainwindow.h
  src/ui/page.cpp src/ui/page.h
  src/ui/pages/keyboardpage.cpp src/ui/pages/keyboardpage.h
  src/ui/pages/keypanel.cpp src/ui/pages/keypanel.h
  src/ui/problemspanel.cpp src/ui/problemspanel.h
  src/ui/settingswindow.cpp src/ui/settingswindow.h
  src/ui/ui.h
  src/ui/wheelguard.cpp src/ui/wheelguard.h
  src/ui/views/keydeck.cpp src/ui/views/keydeck.h
  src/ui/views/keydeckview.cpp src/ui/views/keydeckview.h
)
target_link_libraries(kblui PUBLIC kblcore Qt6::Widgets)
# Generated forms, form pages, the JSON page, the Dead Keys page.
target_sources(kblui PRIVATE
  src/ui/forms/schemaform.cpp src/ui/forms/schemaform.h
  src/ui/pages/deadkeyspage.cpp src/ui/pages/deadkeyspage.h
  src/ui/pages/formpage.cpp src/ui/pages/formpage.h
  src/ui/pages/iconsection.cpp src/ui/pages/iconsection.h
  src/ui/pages/boardsection.cpp src/ui/pages/boardsection.h
  src/ui/pages/jsonedit.cpp src/ui/pages/jsonedit.h
  src/ui/pages/jsonpage.cpp src/ui/pages/jsonpage.h)
# The Touch Layout page and its deck.
target_sources(kblui PRIVATE
  src/ui/pages/touchpage.cpp src/ui/pages/touchpage.h
  src/ui/views/touchdeckview.cpp src/ui/views/touchdeckview.h)
# The touch key panel.
target_sources(kblui PRIVATE
  src/ui/pages/touchkeypanel.cpp src/ui/pages/touchkeypanel.h)
# Per-OS look: style choice, the tinted Fluent icons (resources/icons/fluent, MIT), the Windows title bar.
target_sources(kblui PRIVATE
  src/ui/icons.cpp src/ui/icons.h
  src/ui/platform.cpp src/ui/platform.h
  src/ui/titlebar.cpp src/ui/titlebar.h)
target_link_libraries(kblui PUBLIC Qt6::Svg)
# The bar that shows what the update check found.
target_sources(kblui PRIVATE src/ui/updatebar.cpp src/ui/updatebar.h)
file(GLOB fluent_icons RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS resources/icons/fluent/*.svg)
qt_add_resources(kblui fluent PREFIX /yakbd BASE resources FILES ${fluent_icons})
if(WIN32)
  # QWindowKit (Apache-2.0, tools/windows-pins.cmake), static: the title bar with the menus, Mica.
  option(YAKBD_QWINDOWKIT "Windows: the editor's own title bar and Mica through QWindowKit" ON)
endif()
if(YAKBD_QWINDOWKIT)
  include(tools/windows-pins.cmake)
  include(FetchContent)
  set(QT_NO_PRIVATE_MODULE_WARNING ON) # QWindowKit uses private Qt API on purpose
  find_package(Qt6 REQUIRED COMPONENTS CorePrivate GuiPrivate WidgetsPrivate)
  set(QWINDOWKIT_BUILD_STATIC ON CACHE BOOL "" FORCE)
  set(QWINDOWKIT_BUILD_WIDGETS ON CACHE BOOL "" FORCE)
  set(QWINDOWKIT_BUILD_QUICK OFF CACHE BOOL "" FORCE)
  set(QWINDOWKIT_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(qwindowkit URL ${QWINDOWKIT_URL} URL_HASH SHA256=${QWINDOWKIT_SHA256})
  FetchContent_MakeAvailable(qwindowkit)
  target_sources(kblui PRIVATE src/ui/platform_win.cpp)
  target_link_libraries(kblui PUBLIC QWindowKit::Widgets)
  target_compile_definitions(kblui PRIVATE YAKBD_QWINDOWKIT)
endif()

qt_add_executable(yakbd-gui WIN32 MACOSX_BUNDLE
  src/main.cpp
)
set_target_properties(yakbd-gui PROPERTIES
  OUTPUT_NAME yakbd-gui
  MACOSX_BUNDLE_BUNDLE_NAME "YAKBD Editor"  # the application menu: "About YAKBD Editor", "Quit YAKBD Editor"
  MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.yakbd.gui"
  MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
  MACOSX_BUNDLE_INFO_STRING "YAKBD Editor ${YAKBD_GUI_VERSION_FULL}"  # the short version must be numbers only
  MACOSX_BUNDLE_ICON_FILE "yakbd.icns"
)
if(APPLE)
  # Not "YAKBD": macOS file systems ignore case, and the bundle holds the CLI "yakbd" in the same folder.
  set_target_properties(yakbd-gui PROPERTIES OUTPUT_NAME "YAKBD Editor")
  set(icns ${CMAKE_SOURCE_DIR}/packaging/macos/yakbd.icns)
  if(EXISTS ${icns})
    target_sources(yakbd-gui PRIVATE ${icns})
    set_source_files_properties(${icns} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  endif()
endif()
if(WIN32)
  configure_file(packaging/windows/yakbd-gui.rc.in ${CMAKE_CURRENT_BINARY_DIR}/yakbd-gui.rc @ONLY)
  target_sources(yakbd-gui PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/yakbd-gui.rc)
  # Packages keep Qt in Editor\qt\ as a private side-by-side assembly (package.ps1); an exe built with this option
  # starts only with that folder beside it, so plain development builds leave it off.
  option(YAKBD_QT_SUBFOLDER "Windows: find Qt in the qt\\ subfolder (private assembly; for packages)" OFF)
  if(YAKBD_QT_SUBFOLDER AND MINGW)
    # MinGW linkers do not merge .manifest sources: the manifest becomes the exe's manifest resource (local test
    # builds of the package layout; packages are built with MSVC).
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/yakbd-gui-manifest.rc
         "1 24 \"${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/yakbd-gui.manifest\"\n")
    target_sources(yakbd-gui PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/yakbd-gui-manifest.rc)
  elseif(YAKBD_QT_SUBFOLDER)
    target_sources(yakbd-gui PRIVATE packaging/windows/yakbd-gui.manifest)
  endif()
endif()
target_link_libraries(yakbd-gui PRIVATE kblui Qt6::Widgets Qt6::Svg)

include(GNUInstallDirs)
install(TARGETS yakbd-gui
  BUNDLE DESTINATION .
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
qt_generate_deploy_app_script(
  TARGET yakbd-gui
  OUTPUT_SCRIPT deploy_script
  NO_TRANSLATIONS
  NO_COMPILER_RUNTIME  # Windows: package.ps1 copies the Visual C++ runtime DLLs itself (no vc_redist installer)
)
install(SCRIPT ${deploy_script})
if(UNIX AND NOT APPLE)
  install(FILES packaging/linux/io.github.yakbd.gui.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES resources/icons/yakbd.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    RENAME io.github.yakbd.gui.svg)
endif()
if(UNIX AND NOT APPLE)
  install(FILES LICENSE NOTICE DESTINATION ${CMAKE_INSTALL_DOCDIR})
  install(DIRECTORY third_party/licenses DESTINATION ${CMAKE_INSTALL_DOCDIR})
endif()

if(YAKBD_GUI_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
