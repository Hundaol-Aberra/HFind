cmake_minimum_required(VERSION 3.21)
project(glassfind LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test WebEngineQuick)
find_program(QSB_EXECUTABLE NAMES qsb qsb-qt6 HINTS /usr/lib/qt6/bin REQUIRED)

set(GRADIENT_BLUR_QSB "${CMAKE_CURRENT_BINARY_DIR}/gradient_blur.frag.qsb")
add_custom_command(
  OUTPUT "${GRADIENT_BLUR_QSB}"
  COMMAND "${QSB_EXECUTABLE}" --glsl "100 es,120,150" --hlsl 50 --msl 12
          -o "${GRADIENT_BLUR_QSB}" "${CMAKE_SOURCE_DIR}/src/shaders/gradient_blur.frag"
  DEPENDS "${CMAKE_SOURCE_DIR}/src/shaders/gradient_blur.frag"
  COMMENT "Compiling gradient_blur.frag.qsb"
)

set(SHADERS_QRC "${CMAKE_CURRENT_BINARY_DIR}/shaders.qrc")
file(WRITE "${SHADERS_QRC}"
  "<RCC>\n  <qresource prefix=\"/shaders\">\n    <file alias=\"gradient_blur.frag.qsb\">gradient_blur.frag.qsb</file>\n  </qresource>\n</RCC>\n"
)
set_source_files_properties("${SHADERS_QRC}" PROPERTIES OBJECT_DEPENDS "${GRADIENT_BLUR_QSB}")

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB glassfind_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM glassfind_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(glassfind_core STATIC ${glassfind_sources})
target_include_directories(glassfind_core PUBLIC src)
target_link_libraries(glassfind_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus)
target_compile_options(glassfind_core PUBLIC -Wall -Wextra)

add_executable(glassfind src/main.cpp src/resources.qrc "${SHADERS_QRC}")
target_link_libraries(glassfind PRIVATE glassfind_core Qt6::WebEngineQuick)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(glassfind_tests tests/glassfind_tests.cpp src/resources.qrc "${SHADERS_QRC}")
target_link_libraries(glassfind_tests PRIVATE glassfind_core Qt6::Test)
add_test(NAME glassfind_tests COMMAND glassfind_tests)
set_tests_properties(glassfind_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS glassfind RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/glassfind.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/glassfind.svg share/glassfind-black.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
file(COPY share/wiktionary DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
install(DIRECTORY share/wiktionary DESTINATION ${CMAKE_INSTALL_DATADIR}/glassfind)
install(FILES share/wordnet/LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/glassfind RENAME WordNet-LICENSE)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/glassfind)
install(FILES share/glassfind-icon.path share/glassfind-icon.service DESTINATION ${CMAKE_INSTALL_DATADIR}/systemd/user)
install(PROGRAMS bin/glassfind-icon DESTINATION ${CMAKE_INSTALL_BINDIR})

find_package(PkgConfig REQUIRED)
pkg_check_modules(Wayland REQUIRED IMPORTED_TARGET wayland-client)
pkg_get_variable(protocols wayland-protocols pkgdatadir)
set(protocol "${protocols}/staging/ext-data-control/ext-data-control-v1.xml")
add_custom_command(OUTPUT data-control.h data-control.c
  COMMAND wayland-scanner client-header "${protocol}" data-control.h
  COMMAND wayland-scanner private-code "${protocol}" data-control.c
  DEPENDS "${protocol}")
add_executable(glassfind-focus helper/focus.cpp data-control.h data-control.c)
target_include_directories(glassfind-focus PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(glassfind-focus PRIVATE Qt6::Network PkgConfig::Wayland)
install(TARGETS glassfind-focus RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/glassfind-focus.service DESTINATION ${CMAKE_INSTALL_DATADIR}/systemd/user)
