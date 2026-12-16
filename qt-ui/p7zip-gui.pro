QT += widgets
CONFIG += c++11
TARGET = p7zip-gui
SOURCES += main.cpp ArchiveListing.cpp
HEADERS += ArchiveListing.h
RESOURCES += resources.qrc
macx: ICON = 7zip.icns
macx: QMAKE_INFO_PLIST = Info.plist