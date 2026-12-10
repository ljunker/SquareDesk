# Shared settings for every test in this directory.
QT       += testlib
QT       -= widgets
CONFIG   += console c++17 testcase no_testcase_installs
CONFIG   -= app_bundle

SRC = $$PWD/..
INCLUDEPATH += $$SRC
