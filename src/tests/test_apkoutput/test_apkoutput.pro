QT += widgets xml network testlib
CONFIG += testcase console c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_apkoutput
INCLUDEPATH += ../../core ../../../lib/include
include(../../apk/apk.pri)
SOURCES += test_apkoutput.cpp \
           ../../core/globals.cpp ../../core/settings.cpp ../../core/updater.cpp \
           ../../../lib/src/simplecrypt-3/simplecrypt.cpp
HEADERS += ../../core/updater.h
DEFINES += VER=\\\"0\\\"
