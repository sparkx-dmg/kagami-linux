cmake_minimum_required(VERSION 3.21)
project(kagami LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 DBus Test Sql Multimedia Xml OpenGL)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(LIBTORRENT IMPORTED_TARGET libtorrent-rasterbar)
  pkg_check_modules(LIBMPV IMPORTED_TARGET mpv)
endif()

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB ani_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM ani_sources ${CMAKE_SOURCE_DIR}/src/main.cpp ${CMAKE_SOURCE_DIR}/src/liquidglass.cpp ${CMAKE_SOURCE_DIR}/src/liquidglass.h)
if(NOT ANDROID)
  list(REMOVE_ITEM ani_sources ${CMAKE_SOURCE_DIR}/src/androidplatform.cpp ${CMAKE_SOURCE_DIR}/src/androidplatform.h)
endif()
add_library(kagami_core STATIC ${ani_sources})
target_include_directories(kagami_core PUBLIC src)
target_link_libraries(kagami_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Sql Qt6::Multimedia Qt6::Xml Qt6::OpenGL)
if(LIBTORRENT_FOUND)
  target_link_libraries(kagami_core PUBLIC PkgConfig::LIBTORRENT)
  target_compile_definitions(kagami_core PUBLIC HAVE_LIBTORRENT=1)
  message(STATUS "Built-in BitTorrent enabled via libtorrent-rasterbar ${LIBTORRENT_VERSION}")
else()
  message(STATUS "libtorrent-rasterbar not found; building without built-in BitTorrent")
endif()
if(LIBMPV_FOUND)
  target_link_libraries(kagami_core PUBLIC PkgConfig::LIBMPV)
  target_compile_definitions(kagami_core PUBLIC HAVE_LIBMPV=1)
  message(STATUS "Embedded player enabled via libmpv ${LIBMPV_VERSION}")
else()
  message(STATUS "libmpv not found; building without embedded player")
endif()
target_compile_options(kagami_core PUBLIC -Wall -Wextra)

add_executable(kagami src/main.cpp src/liquidglass.cpp src/liquidglass.h src/resources.qrc)
target_link_libraries(kagami PRIVATE kagami_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(kagami_tests tests/kagami_tests.cpp src/liquidglass.cpp src/liquidglass.h src/resources.qrc)
target_link_libraries(kagami_tests PRIVATE kagami_core Qt6::Test)
add_test(NAME kagami_tests COMMAND kagami_tests)
set_tests_properties(kagami_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS kagami RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/kagami.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/kagami.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/kagami)
