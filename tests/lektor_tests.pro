QT += core gui quick quickcontrols2 testlib dbus
CONFIG += c++17 testcase
TARGET = lektor_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/filepicker.h ../src/theme.h ../src/translator.h
SOURCES += lektor_tests.cpp ../src/backend.cpp ../src/theme.cpp ../src/translator.cpp
