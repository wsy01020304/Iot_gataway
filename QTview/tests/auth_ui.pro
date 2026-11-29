QT += core gui widgets sql network testlib
CONFIG += console testcase c++17
TARGET = auth_ui_tests
INCLUDEPATH += ../src
SOURCES += auth_ui_test.cpp ../src/authstore.cpp ../src/logindialog.cpp
HEADERS += ../src/authstore.h ../src/logindialog.h
