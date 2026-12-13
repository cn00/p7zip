QT += core testlib
QT -= gui
CONFIG += console testcase c++11
CONFIG -= app_bundle
SOURCES += ListingTest.cpp ../ArchiveListing.cpp
HEADERS += ../ArchiveListing.h