# Reads file lists out of qmake project files (issue #11).
#
#   While the qmake build and the CMake build live side by side, the .pro/.pri files stay the
#   one place where sources are listed: CMake reads them instead of keeping a second copy that
#   would drift.  Only plain assignments outside any { } block are read; conditional ones
#   (e.g. "contains(DEFINES, USE_QWEBENGINE) { SOURCES += ... }") are left to the caller.
#
#   squaredesk_qmake_list(<pro file> <qmake variable> <output variable> [SUBST <from> <to>]...)
#
#   Collects the values of "<var> += ..." and "<var> = ..." at brace depth 0, in order, with
#   "$$PWD/" and the SUBST pairs replaced, relative paths made absolute against the .pro
#   file's directory, and "-=" removing values.  Writes the list to <output variable> in the
#   caller's scope, and makes CMake re-run when the .pro file changes.

function(squaredesk_qmake_list pro var out)
    cmake_parse_arguments(PARSE_ARGV 3 arg "" "" "SUBST")
    get_filename_component(dir "${pro}" DIRECTORY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${pro}")

    file(READ "${pro}" text)
    # One statement per line: drop comments, join continuation lines.  A line that is only a
    #   comment goes entirely, as in qmake, so it does not end a continued statement.
    string(REGEX REPLACE "\n[ \t]*#[^\n]*" "" text "\n${text}")
    string(REGEX REPLACE "#[^\n]*" "" text "${text}")
    string(REGEX REPLACE "\\\\[ \t]*\n" " " text "${text}")
    # Protect ; (CMake's list separator) before splitting into lines.
    string(REPLACE ";" "<semicolon>" text "${text}")
    string(REPLACE "\n" ";" lines "${text}")

    set(result "")
    set(depth 0)
    foreach(line IN LISTS lines)
        string(STRIP "${line}" line)
        if(depth EQUAL 0 AND line MATCHES "^${var}[ \t]*(\\+=|-=|=)(.*)$")
            set(op "${CMAKE_MATCH_1}")
            string(STRIP "${CMAKE_MATCH_2}" values)
            separate_arguments(values UNIX_COMMAND "${values}")
            set(items "")
            foreach(v IN LISTS values)
                string(REPLACE "$$PWD/" "${dir}/" v "${v}")
                set(subst ${arg_SUBST})
                while(subst)
                    list(POP_FRONT subst from to)
                    string(REPLACE "${from}" "${to}" v "${v}")
                endwhile()
                if(NOT IS_ABSOLUTE "${v}" AND v MATCHES "\\.")
                    set(v "${dir}/${v}")
                endif()
                cmake_path(NORMAL_PATH v)
                list(APPEND items "${v}")
            endforeach()
            if(op STREQUAL "=")
                set(result ${items})
            elseif(op STREQUAL "-=")
                list(REMOVE_ITEM result ${items})
            else()
                list(APPEND result ${items})
            endif()
        endif()
        # Track { } blocks, so that conditional assignments are skipped.
        string(REGEX REPLACE "[^{]" "" opens "${line}")
        string(REGEX REPLACE "[^}]" "" closes "${line}")
        string(LENGTH "${opens}" n_open)
        string(LENGTH "${closes}" n_close)
        math(EXPR depth "${depth} + ${n_open} - ${n_close}")
    endforeach()
    set(${out} ${result} PARENT_SCOPE)
endfunction()
