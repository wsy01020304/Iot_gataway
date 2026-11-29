QT += core testlib sql
QT -= gui
CONFIG += console testcase c++17
TARGET = storage_tests
INCLUDEPATH += ../src
SOURCES += storage_test.cpp ../src/storage.cpp
HEADERS += ../src/storage.h ../src/protocol.h
win32:LIBS += -ladvapi32
