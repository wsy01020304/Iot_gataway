QT += core testlib
QT -= gui
CONFIG += console testcase c++17
CONFIG -= app_bundle
TARGET = protocol_tests
INCLUDEPATH += ../src
SOURCES += protocol_test.cpp ../src/protocol.cpp
HEADERS += ../src/protocol.h
