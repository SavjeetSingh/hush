QT += core gui quick quickcontrols2 testlib network
CONFIG += c++17 testcase
TARGET = hush_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/autostart.h ../src/instance.h ../src/chain.h ../src/theme.h ../src/translator.h
SOURCES += hush_tests.cpp ../src/autostart.cpp ../src/instance.cpp ../src/chain.cpp ../src/theme.cpp ../src/translator.cpp
