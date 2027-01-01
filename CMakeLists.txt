cmake_minimum_required(VERSION 3.22)
project(simplescreenshot VERSION 1.1.0 LANGUAGES CXX
        DESCRIPTION "Screenshot, annotation and screen recording tool"
        HOMEPAGE_URL "https://github.com/RandomPixelStudios/SimpleScreenshot")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
include(GNUInstallDirs)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets DBus Network Svg PrintSupport)
find_path(XCB_INCLUDE_DIR xcb/xtest.h REQUIRED)
find_library(XCB_LIBRARY xcb REQUIRED)
find_library(XCB_XTEST_LIBRARY xcb-xtest REQUIRED)

add_library(sscore STATIC
  src/util.cpp src/util.h
  src/settings.cpp src/settings.h
  src/portal.cpp src/portal.h
  src/x11.cpp src/x11.h
  src/sway.cpp src/sway.h
  src/capture.cpp src/capture.h
  src/picker.cpp src/picker.h
  src/annotation.cpp src/annotation.h
  src/document.cpp src/document.h
  src/canvas.cpp src/canvas.h
  src/editor.cpp src/editor.h
  src/share.cpp src/share.h
  src/docgen.cpp src/docgen.h
  src/videodialog.cpp src/videodialog.h
  src/stitcher.cpp src/stitcher.h
  src/recorder.cpp src/recorder.h
  src/workspace.cpp src/workspace.h
  src/settingsdialog.cpp src/settingsdialog.h
  src/app.cpp src/app.h
  data/app.qrc
)
target_include_directories(sscore PUBLIC src ${XCB_INCLUDE_DIR})
target_compile_options(sscore PUBLIC -Wall -Wextra)
target_compile_definitions(sscore PUBLIC SS_VERSION="${PROJECT_VERSION}" QT_NO_KEYWORDS)
target_link_libraries(sscore PUBLIC Qt6::Widgets Qt6::DBus Qt6::Network Qt6::Svg Qt6::PrintSupport ${XCB_LIBRARY} ${XCB_XTEST_LIBRARY})

add_executable(simplescreenshot src/main.cpp)
target_link_libraries(simplescreenshot PRIVATE sscore)
install(TARGETS simplescreenshot RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

set(APP_ID io.github.randompixelstudios.SimpleScreenshot)
install(FILES data/${APP_ID}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/${APP_ID}.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/simplescreenshot)

include(CTest)
if(BUILD_TESTING)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  add_executable(sstests tests/tests.cpp)
  target_link_libraries(sstests PRIVATE sscore Qt6::Test)
  add_test(NAME sstests COMMAND sstests)
  set_tests_properties(sstests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_CONTACT "Random Pixel Studios <260922535+RealCat1st@users.noreply.github.com>")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION graphics)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-wayland, ffmpeg, xdg-desktop-portal, xdg-utils")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "wl-clipboard, grim, wf-recorder, gstreamer1.0-tools, gstreamer1.0-pipewire, gstreamer1.0-plugins-good, gstreamer1.0-plugins-ugly, tesseract-ocr, tesseract-ocr-deu, qt6-translations-l10n")
include(CPack)
