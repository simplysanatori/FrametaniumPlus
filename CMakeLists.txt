cmake_minimum_required(VERSION 3.21)
project(frametanium-plus VERSION 0.2.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Built against Qt 6.8 (Debian trixie container) so it runs on the Frame's Qt 6.10; desktop dev uses system Qt.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network Gui Qml Quick QuickControls2 Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL3 REQUIRED IMPORTED_TARGET sdl3)
pkg_check_modules(LIBARCHIVE REQUIRED IMPORTED_TARGET libarchive)
qt_standard_project_setup(REQUIRES 6.8)

# ---- core (lane A): no GUI deps ----
file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp src/core/*.h src/cli/*.cpp src/cli/*.h)
add_library(ftcore STATIC ${CORE_SOURCES})
target_link_libraries(ftcore PUBLIC Qt6::Core Qt6::Network PRIVATE PkgConfig::LIBARCHIVE)
target_include_directories(ftcore PUBLIC src)
qt_add_resources(ftcore "ftcatalog" PREFIX "/ftplus" FILES catalog/apps.json catalog/github.json)

# ---- fake core (lane B) ----
add_library(ftfake STATIC src/fake/FakeCore.cpp src/fake/FakeCore.h)
target_link_libraries(ftfake PUBLIC ftcore PRIVATE Qt6::Gui)

# ---- app (lane B) ----
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS src/app/*.cpp src/app/*.h)
file(GLOB_RECURSE QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS qml/*.qml)
qt_add_executable(frametanium-plus ${APP_SOURCES})
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
target_compile_definitions(frametanium-plus PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}")
target_include_directories(frametanium-plus PRIVATE src/app)
qt_add_qml_module(frametanium-plus URI FrametaniumPlus VERSION 1.0 QML_FILES ${QML_FILES})
target_link_libraries(frametanium-plus PRIVATE ftcore ftfake Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 PkgConfig::SDL3)
install(TARGETS frametanium-plus RUNTIME DESTINATION bin)

# ---- tests (lane A) ----
enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/tst_*.cpp)
foreach(t ${TEST_SOURCES})
    get_filename_component(name ${t} NAME_WE)
    qt_add_executable(${name} ${t})
    target_link_libraries(${name} PRIVATE ftcore Qt6::Test PkgConfig::LIBARCHIVE)
    target_include_directories(${name} PRIVATE tests)
    target_compile_definitions(${name} PRIVATE FTPLUS_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    add_test(NAME ${name} COMMAND ${name})
    # Never the real home: every test gets an empty FTPLUS_HOME unless it sets its own, and no real Steam.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "FTPLUS_NO_SEED=1;FTPLUS_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home-${name};STEAM_CEF_PORT=1;FTPLUS_GITHUB_API=http://127.0.0.1:1;FTPLUS_GITHUB_WEB=http://127.0.0.1:1;FTPLUS_CARD_BASE=http://127.0.0.1:1;FTPLUS_SGDB_API=http://127.0.0.1:1;FTPLUS_AWESOME_URL=http://127.0.0.1:1/README.md;FTPLUS_HOST_BASE=*=http://127.0.0.1:1;QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endforeach()
