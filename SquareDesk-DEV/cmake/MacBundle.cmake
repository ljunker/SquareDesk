# The macOS app bundle for the CMake build (issue #11): the same SquareDesk.app that
#   test123/deploy_macos.pri makes with qmake.
#
#   squaredesk_mac_bundle(<target>)
#
#   - Info.plist and the icon (desk1d.icns)
#   - Contents/Resources: the templates, stylesheet, themes, sd_calls.dat, allcalls.csv, ...,
#     knobs/ and sliders/ (SVG), pdf.js (only with Qt WebEngine), Taminations (unzipped)
#   - Contents/soundfx: the sound effects
#   - Contents/MacOS: the prebuilt VAMP host and plugins (local_macosx/vamp)
#   - the release scripts (*.command) and the DMG background next to the bundle
#   - cleanup (dot_clean, .DS_Store) and codesign with SQUAREDESK_CODESIGN_ID
#
#   Like the qmake build, it does not run macdeployqt: the release scripts do that.

set(SQUAREDESK_CODESIGN_ID "Apple Development: Michael Pogue (6K9PD3928V)" CACHE STRING
    "codesign identity for the app bundle; \"-\" signs ad hoc, empty skips signing")

function(squaredesk_mac_bundle target)
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/test123")
    set(tp "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
    set(vamp "${CMAKE_CURRENT_SOURCE_DIR}/local_macosx/vamp/cleanVAMPfiles/vamp-standalone")

    # The icon is a bundle resource like in qmake's ICON.
    set(icon "${src}/desk1d.icns")
    set_source_files_properties("${icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(${target} PRIVATE "${icon}")
    set_target_properties(${target} PROPERTIES
        MACOSX_BUNDLE ON
        OUTPUT_NAME SquareDesk
        MACOSX_BUNDLE_ICON_FILE desk1d.icns)

    set(contents "$<TARGET_BUNDLE_CONTENT_DIR:${target}>")
    set(resources "${contents}/Resources")

    file(GLOB knobs   CONFIGURE_DEPENDS "${src}/graphics/knobs/*.svg")
    file(GLOB sliders CONFIGURE_DEPENDS "${src}/graphics/sliders/*.svg")
    file(GLOB soundfx CONFIGURE_DEPENDS "${src}/soundfx/*.mp3")
    file(GLOB vamp_libs CONFIGURE_DEPENDS "${vamp}/*.dylib")

    set(commands
        # Info.plist as it is (qmake copies it, too, rather than filling in its variables)
        COMMAND ${CMAKE_COMMAND} -E copy "${src}/Info.plist" "${contents}/Info.plist"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${resources}/knobs" "${resources}/sliders" "${contents}/soundfx"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${src}/lyrics.template.html" "${src}/lyrics.template.2col.html"
            "${src}/third_party/cuesheet2.css" "${src}/themes/Themes.qss" "${src}/sd_calls.dat"
            "${src}/allcalls.csv" "${src}/abbrevs.txt" "${src}/squareDanceLabelIDs.csv"
            "${tp}/sdlib/sd_doc.pdf"
            "${resources}/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${knobs} "${resources}/knobs/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${sliders} "${resources}/sliders/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${soundfx} "${contents}/soundfx/"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${vamp_libs} "${vamp}/vamp-simple-host" "${contents}/MacOS/")
    if(SQUAREDESK_WEBENGINE)
        list(APPEND commands
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${tp}/qpdfjs/minified/build" "${resources}/minified/build"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${tp}/qpdfjs/minified/web" "${resources}/minified/web"
            # pdf.js's sample document is not needed (stripPDFJS in deploy_macos.pri)
            COMMAND sh -c "rm -f '${resources}'/minified/web/compressed.*.pdf")
    endif()
    list(APPEND commands
        # Taminations, without its debug symbols
        COMMAND unzip -o -q "${tp}/Taminations/web.zip" -d "${resources}/Taminations"
        COMMAND find "${resources}/Taminations" -name "*.js.symbols" -type f -delete
        # release scripts and the DMG background, next to the bundle
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${src}/images/Installer3.png" "${src}/makeInstallVersion.command"
            "${src}/fixAndSignSquareDesk.command" "${src}/notarizeSquareDesk.command"
            "${src}/makeDMG.command" "${src}/releaseSquareDesk.command"
            "$<TARGET_BUNDLE_DIR:${target}>/.."
        # cleanup (bundleCleanup in deploy_macos.pri)
        COMMAND dot_clean "$<TARGET_BUNDLE_DIR:${target}>"
        COMMAND find "${contents}" -name ".last_build_id" -type f -delete
        COMMAND find "${contents}" -name ".DS_Store" -type f -delete)
    if(NOT SQUAREDESK_CODESIGN_ID STREQUAL "")
        list(APPEND commands
            COMMAND codesign --force --sign "${SQUAREDESK_CODESIGN_ID}"
                    --entitlements "${src}/SquareDesk.entitlements" "$<TARGET_BUNDLE_DIR:${target}>")
    endif()

    add_custom_command(TARGET ${target} POST_BUILD ${commands} VERBATIM)
endfunction()
