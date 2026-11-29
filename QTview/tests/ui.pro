QT += core gui widgets serialbus serialport sql testlib
CONFIG += console testcase c++17
TARGET = ui_tests
INCLUDEPATH += ../src
SOURCES += ui_test.cpp ../src/mainwindow.cpp ../src/protocol.cpp ../src/acquisition.cpp ../src/storage.cpp ../src/plot.cpp
HEADERS += ../src/mainwindow.h ../src/protocol.h ../src/acquisition.h ../src/storage.h ../src/plot.h
win32:LIBS += -ladvapi32
