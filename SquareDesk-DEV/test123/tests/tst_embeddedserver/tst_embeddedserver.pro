include(../tests.pri)
QT       += network httpserver
QT       -= gui
TARGET    = tst_embeddedserver
SOURCES  += tst_embeddedserver.cpp $$SRC/embeddedserver.cpp
HEADERS  += $$SRC/embeddedserver.h
