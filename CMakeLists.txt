cmake_minimum_required(VERSION 3.22)
project(rustaaja VERSION 0.1.0 LANGUAGES CXX)
option(BUILD_TESTING "Build the Qt test suite" OFF)
include(CTest)
find_program(CARGO cargo REQUIRED)

# Cargo tracks the Rust sources and dependencies, including embedded templates.
set(RUSTAAJA_CLI "${CMAKE_CURRENT_BINARY_DIR}/cargo/release/rustaaja-cli")
add_custom_target(rustaaja-cli
    COMMAND "${CARGO}" build --release --locked --bin rustaaja-cli
            --target-dir "${CMAKE_CURRENT_BINARY_DIR}/cargo"
    BYPRODUCTS "${RUSTAAJA_CLI}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)
add_subdirectory(gui)
install(PROGRAMS "${RUSTAAJA_CLI}" DESTINATION bin)
install(PROGRAMS cmake/start DESTINATION .)
install(FILES RELEASE_NOTES.md DESTINATION .)

set(archive "${CMAKE_CURRENT_BINARY_DIR}/rustaaja-linux-${CMAKE_SYSTEM_PROCESSOR}.tar.gz")
add_custom_target(bundle ALL
    COMMAND "${CMAKE_COMMAND}" --install "${CMAKE_CURRENT_BINARY_DIR}"
            --prefix "${CMAKE_CURRENT_BINARY_DIR}/package/rustaaja"
    COMMAND "${CMAKE_COMMAND}" -E chdir package "${CMAKE_COMMAND}" -E tar czf
            "${archive}"
            rustaaja/start rustaaja/RELEASE_NOTES.md rustaaja/bin/rustaaja rustaaja/bin/rustaaja-cli
            rustaaja/share/licenses/rustaaja/LICENSE
            rustaaja/share/licenses/rustaaja/THIRD_PARTY_NOTICES.txt
            rustaaja/share/applications/rustaaja.desktop
            rustaaja/share/icons/hicolor/256x256/apps/rustaaja.png
    COMMAND "${CMAKE_COMMAND}" -E echo "Package: ${archive}"
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Exports.cmake"
    BYPRODUCTS "${archive}"
    COMMENT "Assembling Linux package"
    VERBATIM)
add_dependencies(bundle rustaaja rustaaja-cli)
if(BUILD_TESTING)
    add_test(NAME bundle COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/cmake/test-bundle.sh" "${archive}" "${PROJECT_VERSION}")
    set_tests_properties(bundle PROPERTIES TIMEOUT 30)
endif()
include(cmake/Exports.cmake)
