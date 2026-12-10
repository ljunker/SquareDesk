include(../tests.pri)
QT       -= gui
TARGET    = tst_clubsuggester
SOURCES  += tst_clubsuggester.cpp $$SRC/clubsuggester.cpp $$SRC/clubinfo.cpp
HEADERS  += $$SRC/clubsuggester.h $$SRC/clubinfo.h $$SRC/sessioninfo.h
