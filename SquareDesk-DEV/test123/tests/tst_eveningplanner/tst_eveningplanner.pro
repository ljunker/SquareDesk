include(../tests.pri)
QT       -= gui
TARGET    = tst_eveningplanner
SOURCES  += tst_eveningplanner.cpp $$SRC/eveningplanner.cpp $$SRC/playlistcsv.cpp
HEADERS  += $$SRC/eveningplanner.h $$SRC/playlistcsv.h $$SRC/playlist_constants.h
