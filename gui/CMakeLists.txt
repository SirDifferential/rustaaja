cmake_minimum_required(VERSION 3.22)
project(rustaaja VERSION 1.1.0 LANGUAGES C CXX)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "The CLI process controller currently requires Linux")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
include(CTest)
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network Concurrent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(Hunspell REQUIRED IMPORTED_TARGET hunspell>=1.7)
find_file(ENGLISH_AFFIX en_US.aff PATH_SUFFIXES share/hunspell share/myspell/dicts share/myspell)
if(NOT ENGLISH_AFFIX OR NOT EXISTS "${ENGLISH_AFFIX}")
    message(WARNING "US English dictionary missing. Install hunspell-en-us on the desktop host.")
else()
    get_filename_component(dictionary_dir "${ENGLISH_AFFIX}" DIRECTORY)
    if(NOT EXISTS "${dictionary_dir}/en_US.dic")
        message(WARNING "Missing en_US.dic beside ${ENGLISH_AFFIX}. Install hunspell-en-us.")
    endif()
endif()
find_library(UNISTRING unistring REQUIRED)
find_package(tomlplusplus 3.4 CONFIG REQUIRED)

# Never invoke Git from the application. Archives can supply the revision.
set(RUSTAAJA_REVISION "" CACHE STRING "Source revision for a build without Git")
if(NOT RUSTAAJA_REVISION AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../.git")
    find_package(Git QUIET)
    if(Git_FOUND)
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE RUSTAAJA_REVISION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    endif()
endif()
if(NOT RUSTAAJA_REVISION MATCHES "^[0-9a-fA-F]+$")
    set(RUSTAAJA_REVISION "unknown")
endif()
configure_file(cmake/version.h.in generated/version.h @ONLY)
message(STATUS "rustaaja ${PROJECT_VERSION} (${RUSTAAJA_REVISION}), Qt ${Qt6_VERSION}, toml++ ${tomlplusplus_VERSION}")

add_library(rustaaja_client STATIC
    src/cli/client.h src/cli/client.cpp
    src/cli/stream.h src/cli/stream.cpp
    src/cli/processgroup.h src/cli/processgroup.cpp)
target_include_directories(rustaaja_client PUBLIC src)
target_link_libraries(rustaaja_client PUBLIC Qt6::Core)
add_library(rustaaja_shell STATIC
    src/spelling/project.h src/spelling/project.cpp
    src/spelling/worker.h
    src/spelling/live.h src/spelling/live.cpp
    src/spelling/dictionary.h src/spelling/dictionary.cpp
    src/project/structure.h src/project/structure.cpp src/project/manifest.h src/project/manifest.cpp src/project/plan.h src/project/plan.cpp
    src/project/projection.cpp src/project/projection.h
    src/project/search.h src/project/search.cpp
    src/project/styles.cpp src/project/styles.h
    src/project/delivery.cpp src/project/delivery.h
    src/project/art.cpp src/project/art.h src/app/tools.cpp src/app/printview.h src/app/printview.cpp
    src/project/documents.h src/project/documents.cpp src/project/time.cpp
    src/app/rawedit.h src/app/rawedit.cpp src/app/wordcount.h
    src/app/semantic.cpp
    src/project/files.h src/project/files.cpp src/project/catalog.h src/project/catalog.cpp
    src/app/browser.h src/app/browser.cpp src/app/preview.h src/app/preview.cpp
    src/app/actions.cpp src/app/diagnostics.cpp src/app/diagnostics.h ../cli/src/crash.c
    src/app/find.h src/app/find.cpp
    src/app/build.cpp src/app/build.h
    src/app/settings.h src/app/settings.cpp src/app/options.cpp
    src/app/session.h src/app/session.cpp src/app/window.h src/app/window.cpp src/app/workspace.cpp)
target_include_directories(rustaaja_shell PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/generated")
if(RUSTAAJA_LOCAL_PROOFREADING)
    target_sources(rustaaja_shell PRIVATE src/app/review.cpp src/app/review.h)
    target_compile_definitions(rustaaja_shell PUBLIC RUSTAAJA_LOCAL_PROOFREADING=1)
endif()
target_link_libraries(rustaaja_shell PUBLIC rustaaja_client Qt6::Widgets Qt6::Network PRIVATE PkgConfig::Hunspell Qt6::Concurrent tomlplusplus::tomlplusplus ${UNISTRING})
add_executable(rustaaja src/main.cpp)
set_property(TARGET rustaaja PROPERTY REVISION "${RUSTAAJA_REVISION}")
target_include_directories(rustaaja PRIVATE ../cli/src)
foreach(target rustaaja_client rustaaja_shell rustaaja)
    target_compile_options(${target} PRIVATE "$<$<NOT:$<CONFIG:Debug>>:-g1>"
        "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=gui")
endforeach()
target_link_options(rustaaja PRIVATE -Wl,--build-id=sha1)
include(../cmake/DiagnosticSources.cmake)
qt_add_resources(rustaaja branding
    PREFIX "/" BASE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/../favicon.ico")
target_link_libraries(rustaaja PRIVATE rustaaja_shell)
install(TARGETS rustaaja RUNTIME DESTINATION bin)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE"
              "${CMAKE_CURRENT_SOURCE_DIR}/../THIRD_PARTY_NOTICES.txt"
        DESTINATION share/licenses/rustaaja)
set(desktop_exec rustaaja)
set(desktop_icon rustaaja)
configure_file(rustaaja.desktop.in installed/rustaaja.desktop @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/installed/rustaaja.desktop" DESTINATION share/applications)

# KWin can resolve an absolute desktop entry before the application is installed.
configure_file(rustaaja.png rustaaja.png COPYONLY)
set(desktop_icon "${CMAKE_CURRENT_BINARY_DIR}/rustaaja.png")
set(desktop_exec [["$<TARGET_FILE:rustaaja>"]])
configure_file(rustaaja.desktop.in generated/rustaaja.desktop @ONLY)
file(GENERATE OUTPUT "$<TARGET_FILE_DIR:rustaaja>/rustaaja.desktop"
    INPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/rustaaja.desktop")
install(FILES rustaaja.png DESTINATION share/icons/hicolor/256x256/apps)

if(BUILD_TESTING)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
    add_executable(spelling-benchmark EXCLUDE_FROM_ALL tests/spelling_benchmark.cpp)
    target_link_libraries(spelling-benchmark PRIVATE rustaaja_shell Qt6::Test)
    if(PROJECT_IS_TOP_LEVEL)
        set(RUSTAAJA_CLI "${CMAKE_CURRENT_SOURCE_DIR}/../target/debug/rustaaja-cli" CACHE FILEPATH
            "Absolute path to the real compiler for integration tests")
    endif()
    add_executable(diagnostics-test tests/diagnostics.cpp)
    target_include_directories(diagnostics-test PRIVATE ../cli/src)
    target_link_libraries(diagnostics-test PRIVATE rustaaja_shell Qt6::Test)
    qt_add_resources(diagnostics-test test_sources PREFIX "/diagnostics" BASE "${source_root}"
        FILES "${source_root}/gui/src/app/diagnostics.cpp")
    add_test(NAME diagnostics COMMAND diagnostics-test)
    set_tests_properties(diagnostics PROPERTIES TIMEOUT 20)
    add_executable(dictionary-test tests/dictionary.cpp)
    target_link_libraries(dictionary-test PRIVATE rustaaja_shell Qt6::Test)
    add_test(NAME dictionary COMMAND dictionary-test)
    set_tests_properties(dictionary PROPERTIES TIMEOUT 20)
    add_executable(fake-cli tests/fake.cpp)
    target_link_libraries(fake-cli PRIVATE Qt6::Core)
    add_executable(client-test tests/client.cpp)
    target_link_libraries(client-test PRIVATE rustaaja_client Qt6::Test tomlplusplus::tomlplusplus)
    target_compile_definitions(client-test PRIVATE
        FAKE_CLI="$<TARGET_FILE:fake-cli>" REAL_CLI="${RUSTAAJA_CLI}"
        CAPTURES="${CMAKE_CURRENT_SOURCE_DIR}/../cli/tests/fixtures/cli-v1")
    add_dependencies(client-test fake-cli)
    add_test(NAME client COMMAND client-test)
    set_tests_properties(client PROPERTIES TIMEOUT 60)
    add_executable(window-test tests/window.cpp)
    target_link_libraries(window-test PRIVATE rustaaja_shell Qt6::Test)
    target_compile_definitions(window-test PRIVATE DESKTOP="$<TARGET_FILE:rustaaja>" REAL_CLI="${RUSTAAJA_CLI}")
    add_dependencies(window-test rustaaja)
    add_test(NAME window COMMAND window-test)
    set_tests_properties(window PROPERTIES TIMEOUT 45)
    add_executable(browser-test tests/browser.cpp)
    target_link_libraries(browser-test PRIVATE rustaaja_shell Qt6::Test)
    target_compile_definitions(browser-test PRIVATE REAL_CLI="${RUSTAAJA_CLI}"
        EXAMPLES="${CMAKE_CURRENT_SOURCE_DIR}/../examples")
    add_test(NAME browser COMMAND browser-test)
    set_tests_properties(browser PROPERTIES TIMEOUT 45)
    add_executable(editing-test tests/editing.cpp)
    target_link_libraries(editing-test PRIVATE rustaaja_shell Qt6::Test)
    add_test(NAME editing COMMAND editing-test)
    set_tests_properties(editing PROPERTIES TIMEOUT 60)
    add_executable(structure-test tests/structure.cpp)
    target_link_libraries(structure-test PRIVATE rustaaja_shell Qt6::Test)
    target_compile_definitions(structure-test PRIVATE REAL_CLI="${RUSTAAJA_CLI}" EXAMPLES="${CMAKE_CURRENT_SOURCE_DIR}/../examples")
    add_test(NAME structure COMMAND structure-test)
    set_tests_properties(structure PROPERTIES TIMEOUT 60)
    add_executable(semantic-test tests/semantic.cpp)
    target_link_libraries(semantic-test PRIVATE rustaaja_shell Qt6::Test)
    target_compile_definitions(semantic-test PRIVATE REAL_CLI="${RUSTAAJA_CLI}" EXAMPLES="${CMAKE_CURRENT_SOURCE_DIR}/../examples")
    add_test(NAME semantic COMMAND semantic-test)
    set_tests_properties(semantic PROPERTIES TIMEOUT 60)
    add_executable(search-test tests/search.cpp)
    target_link_libraries(search-test PRIVATE rustaaja_shell Qt6::Test)
    target_compile_definitions(search-test PRIVATE REAL_CLI="${RUSTAAJA_CLI}" EXAMPLES="${CMAKE_CURRENT_SOURCE_DIR}/../examples")
    add_test(NAME search COMMAND search-test)
    set_tests_properties(search PROPERTIES TIMEOUT 60)
    add_executable(tools-test tests/tools.cpp)
    target_link_libraries(tools-test PRIVATE rustaaja_shell Qt6::Test)
    target_compile_definitions(tools-test PRIVATE REAL_CLI="${RUSTAAJA_CLI}" EXAMPLES="${CMAKE_CURRENT_SOURCE_DIR}/../examples")
    add_test(NAME tools COMMAND tools-test)
    set_tests_properties(tools PROPERTIES TIMEOUT 60)
    if(RUSTAAJA_LOCAL_PROOFREADING)
        add_executable(review-test tests/review.cpp)
        target_link_libraries(review-test PRIVATE rustaaja_shell Qt6::Test)
        target_compile_definitions(review-test PRIVATE REAL_CLI="${RUSTAAJA_CLI}")
        add_test(NAME review COMMAND review-test)
        set_tests_properties(review PROPERTIES TIMEOUT 60)
    endif()
    add_executable(build-test tests/build.cpp)
    target_link_libraries(build-test PRIVATE rustaaja_shell Qt6::Test)
    target_compile_definitions(build-test PRIVATE REAL_CLI="${RUSTAAJA_CLI}" FAKE_CLI="$<TARGET_FILE:fake-cli>")
    add_dependencies(build-test fake-cli)
    add_test(NAME build COMMAND build-test)
    set_tests_properties(build PROPERTIES TIMEOUT 90)
    add_test(NAME version COMMAND rustaaja --version)
    set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "rustaaja ${PROJECT_VERSION} .${RUSTAAJA_REVISION}." ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(PROJECT_IS_TOP_LEVEL)
    include(../cmake/Exports.cmake)
endif()
