QT += core gui widgets serialbus serialport sql network
CONFIG += c++17
TARGET = QTGateway
SOURCES += src/main.cpp src/mainwindow.cpp src/protocol.cpp src/acquisition.cpp src/storage.cpp src/plot.cpp
HEADERS += src/mainwindow.h src/protocol.h src/acquisition.h src/storage.h src/plot.h
win32:LIBS += -ladvapi32

SOURCES += src/authstore.cpp src/logindialog.cpp
HEADERS += src/authstore.h src/logindialog.h

