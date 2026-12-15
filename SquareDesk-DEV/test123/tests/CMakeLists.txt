# The unit tests, for the CMake build (issue #11): one executable and one ctest test per
#   subdirectory listed in tests.pro, with the sources and Qt modules of its .pro file.
#   Run them with:  ctest --test-dir <build dir> --output-on-failure

squaredesk_qmake_list("${CMAKE_CURRENT_SOURCE_DIR}/tests.pro" SUBDIRS test_dirs)

foreach(dir IN LISTS test_dirs)
    set(pro "${CMAKE_CURRENT_SOURCE_DIR}/${dir}/${dir}.pro")
    squaredesk_qmake_list("${pro}" SOURCES sources SUBST "$$SRC" "${SRC}")
    squaredesk_qmake_list("${pro}" HEADERS headers SUBST "$$SRC" "${SRC}")
    # tests.pri takes widgets away; a .pro removes gui or adds its own modules.
    set(libs Qt6::Core Qt6::Test Qt6::Gui)
    file(STRINGS "${pro}" qt_lines REGEX "^QT[ \t]*[-+]=")
    foreach(line IN LISTS qt_lines)
        if(line MATCHES "^QT[ \t]*-=.*gui")
            list(REMOVE_ITEM libs Qt6::Gui)
        endif()
        if(line MATCHES "^QT[ \t]*\\+=.*network")
            list(APPEND libs Qt6::Network)
        endif()
        if(line MATCHES "^QT[ \t]*\\+=.*httpserver")
            list(APPEND libs Qt6::HttpServer)
        endif()
    endforeach()

    add_executable(${dir} ${sources} ${headers})
    set_target_properties(${dir} PROPERTIES AUTOMOC ON)
    target_include_directories(${dir} PRIVATE "${SRC}")
    target_compile_options(${dir} PRIVATE ${SANITIZER_FLAGS})
    target_link_options(${dir} PRIVATE ${SANITIZER_FLAGS})
    target_link_libraries(${dir} PRIVATE ${libs})
    add_test(NAME ${dir} COMMAND ${dir})
    set_tests_properties(${dir} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()
