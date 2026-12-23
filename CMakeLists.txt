cmake_minimum_required(VERSION 3.21)
project(cef-pdf-printer C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(CEF_PDF_BUILD_APP "Build the cef-pdf-printer executable (requires CEF)" ON)
option(CEF_PDF_BUILD_TESTS "Build the unit test suite and register CTest tests" ON)

if(CEF_PDF_BUILD_APP)
    if(NOT DEFINED CEF_ROOT OR CEF_ROOT STREQUAL "")
        message(FATAL_ERROR "CEF_ROOT is not set; point it to an extracted CEF binary distribution")
    endif()
    if(NOT EXISTS "${CEF_ROOT}/cmake/FindCEF.cmake")
        message(FATAL_ERROR
            "CEF_ROOT does not point to an extracted CEF binary distribution: '${CEF_ROOT}'\n"
            "Expected to find: ${CEF_ROOT}/cmake/FindCEF.cmake\n"
            "Download a 'linux64 minimal' build from https://cef-builds.spotifycdn.com/ , "
            "extract it and pass -DCEF_ROOT=<directory> (or `make build CEF_ROOT=<directory>`).")
    endif()

    list(APPEND CMAKE_MODULE_PATH "${CEF_ROOT}/cmake")
    find_package(CEF REQUIRED)

    if(NOT DEFINED CEF_LIB)
        if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND DEFINED CEF_LIB_DEBUG)
            set(CEF_LIB "${CEF_LIB_DEBUG}")
        else()
            set(CEF_LIB "${CEF_LIB_RELEASE}")
        endif()
    endif()

    add_subdirectory("${CEF_LIBCEF_DLL_WRAPPER_PATH}" libcef_dll_wrapper)

    add_executable(cef-pdf-printer src/main.cpp src/core.cpp)
    # main()'s stack frame survives the zygote fork that spawns CEF helper
    # processes, and Chromium regenerates the stack canary in the child
    # (--change-stack-guard-on-fork), which would make the inherited frame
    # fail its canary check on the way out. Disable the protector for this
    # translation unit; its stack buffers are bounded by PATH_MAX.
    set_source_files_properties(src/main.cpp PROPERTIES
        COMPILE_OPTIONS "-fno-stack-protector"
    )
    target_include_directories(cef-pdf-printer SYSTEM PRIVATE "${CEF_ROOT}")
    target_include_directories(cef-pdf-printer PRIVATE src)
    target_link_libraries(cef-pdf-printer PRIVATE
        libcef_dll_wrapper
        ${CEF_STANDARD_LIBS}
        ${CEF_LIB}
    )
    target_compile_options(cef-pdf-printer PRIVATE -Wall -Wextra)

    set_target_properties(cef-pdf-printer PROPERTIES
        INSTALL_RPATH "$ORIGIN"
        BUILD_WITH_INSTALL_RPATH TRUE
    )

    file(GLOB _cef_release_files "${CEF_BINARY_DIR_RELEASE}/*")
    file(GLOB _cef_resource_files "${CEF_RESOURCE_DIR}/*")
    foreach(_cef_file IN LISTS _cef_release_files _cef_resource_files)
        get_filename_component(_cef_name "${_cef_file}" NAME)
        add_custom_command(TARGET cef-pdf-printer POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_FILE_DIR:cef-pdf-printer>/${_cef_name}"
            COMMAND ${CMAKE_COMMAND} -E create_symlink "${_cef_file}"
                    "$<TARGET_FILE_DIR:cef-pdf-printer>/${_cef_name}"
            VERBATIM
        )
    endforeach()

    # --- Installation (`sudo cmake --install build`) -----------------------
    # The executable, the CEF runtime and the manual page are installed;
    # nothing else. DESTDIR is honoured for staged installs.
    set(CEF_INSTALL_DIR "/opt/cef-pdf-printer")

    install(TARGETS cef-pdf-printer DESTINATION "${CEF_INSTALL_DIR}")

    foreach(_cef_file IN LISTS _cef_release_files _cef_resource_files)
        get_filename_component(_cef_name "${_cef_file}" NAME)
        if(IS_DIRECTORY "${_cef_file}")
            # The locales/ directory of the CEF resource distribution.
            install(DIRECTORY "${_cef_file}" DESTINATION "${CEF_INSTALL_DIR}")
        elseif(NOT _cef_name STREQUAL "chrome-sandbox")
            # chrome-sandbox is skipped: the application runs with the
            # Chromium sandbox disabled and never executes this helper.
            install(FILES "${_cef_file}" DESTINATION "${CEF_INSTALL_DIR}")
        endif()
    endforeach()

    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/data/cef-pdf-printer.1"
            DESTINATION "/usr/share/man/man1")

    # Symlink the executable into <prefix>/bin (default: /usr/local/bin).
    install(CODE "
        set(_bindir \"\$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/bin\")
        file(MAKE_DIRECTORY \"\${_bindir}\")
        execute_process(COMMAND \"${CMAKE_COMMAND}\" -E create_symlink
            \"${CEF_INSTALL_DIR}/cef-pdf-printer\"
            \"\${_bindir}/cef-pdf-printer\")
    ")

    # Strip the installed executables: libcef.so carries about 1 GB of
    # debug sections in the CEF distribution.
    if(CMAKE_STRIP)
        install(CODE "
            set(_files \"\$ENV{DESTDIR}${CEF_INSTALL_DIR}/cef-pdf-printer\"
                       \"\$ENV{DESTDIR}${CEF_INSTALL_DIR}/libcef.so\")
            foreach(_f \${_files})
                if(EXISTS \"\${_f}\")
                    execute_process(COMMAND \"${CMAKE_STRIP}\" --strip-unneeded \"\${_f}\")
                endif()
            endforeach()
        ")
    endif()

    # CEF is BSD 3-Clause: the copyright notice must accompany the binary
    # distribution.
    install(FILES "${CEF_ROOT}/LICENSE.txt"
            DESTINATION "${CEF_INSTALL_DIR}" RENAME LICENSE_CEF)
endif()

if(CEF_PDF_BUILD_TESTS)
    enable_testing()

    add_executable(cef-pdf-printer-unit-tests tests/test_core.cpp src/core.cpp)
    target_include_directories(cef-pdf-printer-unit-tests PRIVATE src)
    target_compile_options(cef-pdf-printer-unit-tests PRIVATE -Wall -Wextra)

    add_test(NAME unit COMMAND cef-pdf-printer-unit-tests)

    if(CEF_PDF_BUILD_APP)
        add_test(
            NAME integration
            COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration_test.sh"
                    --binary "$<TARGET_FILE:cef-pdf-printer>"
        )
        set_tests_properties(integration PROPERTIES
            SKIP_RETURN_CODE 77
            TIMEOUT 300
        )
    endif()
endif()
