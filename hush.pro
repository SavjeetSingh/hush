QT += core gui qml quick quickcontrols2 network

CONFIG += c++17 release
TARGET = hush
TEMPLATE = app

HEADERS += \
    src/autostart.h \
    src/backend.h \
    src/instance.h \
    src/chain.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/autostart.cpp \
    src/backend.cpp \
    src/instance.cpp \
    src/chain.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
