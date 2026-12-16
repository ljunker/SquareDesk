include(../tests.pri)
QT       += network httpserver
QT       -= gui
TARGET    = tst_remotecontrolserver
SOURCES  += tst_remotecontrolserver.cpp $$SRC/remotecontrolserver.cpp
HEADERS  += $$SRC/remotecontrolserver.h
