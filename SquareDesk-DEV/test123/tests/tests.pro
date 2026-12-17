# Unit tests for the parts of SquareDesk that don't need the main window.
#
#   Build and run them from a build directory with:
#       qmake <path to>/test123/tests/tests.pro && make && make check
#   Set QT_QPA_PLATFORM=offscreen where there is no display (CI).
#
#   Not part of the app build.  The older harnesses in ../cuesheetconverter_test and
#   ../clubsuggester_test are review tools that need real data (a folder of cuesheets, a copy
#   of SquareDesk.sqlite3); these tests carry their own inputs.

TEMPLATE = subdirs
SUBDIRS = \
    tst_cuesheetconverter \
    tst_cuesheethtml \
    tst_clubsuggester \
    tst_embeddedserver \
    tst_eveningplanner \
    tst_remotecontrolserver \
    tst_cuesheetmatcher \
    tst_labelparser \
    tst_dancepaths \
    tst_danceprograms \
    tst_playlistcsv \
    tst_sdcommentsplitter \
    tst_sdoutputparser \
    tst_flashcallpicker \
    tst_songmarkers \
    tst_typetracker
