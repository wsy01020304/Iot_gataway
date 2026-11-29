QT += core serialbus serialport sql
QT -= gui
CONFIG += console c++17
TARGET = network_validation
INCLUDEPATH += ../src
SOURCES += network_validation.cpp ../src/acquisition.cpp ../src/protocol.cpp ../src/storage.cpp
HEADERS += ../src/acquisition.h ../src/protocol.h ../src/storage.h
win32:LIBS += -ladvapi32
