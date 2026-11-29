QT += core testlib sql network
QT -= gui
CONFIG += console testcase c++17
TARGET = auth_tests
INCLUDEPATH += ../src
SOURCES += auth_test.cpp ../src/authstore.cpp
HEADERS += ../src/authstore.h
