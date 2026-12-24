QT += widgets xml svg testlib
CONFIG += testcase console c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = test_iconvariants
RESOURCES += ../../../res/resources.qrc
INCLUDEPATH += ../../apk ../../core ../../dialogs ../../widgets
SOURCES += test_iconvariants.cpp \
    ../../apk/packfiles.cpp \
    ../../apk/layeredit.cpp \
    ../../widgets/layercanvas.cpp ../../dialogs/layereditor.cpp \
    ../../dialogs/reviewdialog.cpp \
    ../../dialogs/iconexportdialog.cpp \
    ../../apk/apkfile.cpp ../../apk/adaptiveicon.cpp ../../apk/androidvectorrenderer.cpp \
    ../../apk/clockicon.cpp ../../apk/oemicon.cpp \
    ../../apk/icon.cpp ../../apk/iconfiles.cpp ../../apk/iconsmodel.cpp ../../apk/iconsproxy.cpp ../../apk/device.cpp \
    ../../apk/resourceref.cpp ../../apk/resourcearsc.cpp ../../apk/resourceresolver.cpp \
    ../../apk/resourcecolors.cpp ../../dialogs/resourcedialog.cpp \
    ../../apk/manifest.cpp ../../apk/manifestmodel.cpp ../../apk/titlesmodel.cpp ../../apk/titlenode.cpp \
    ../../core/globals.cpp ../../dialogs/adaptivereplacementdialog.cpp ../../widgets/decorationdelegate.cpp \
    ../../widgets/drawarea.cpp ../../widgets/layerbutton.cpp ../../widgets/previewmask.cpp
HEADERS += ../../apk/icon.h ../../apk/iconsmodel.h ../../apk/iconsproxy.h \
    ../../widgets/layercanvas.h ../../dialogs/layereditor.h \
    ../../dialogs/reviewdialog.h \
    ../../dialogs/iconexportdialog.h \
    ../../apk/device.h ../../apk/manifestmodel.h ../../apk/titlesmodel.h \
    ../../dialogs/adaptivereplacementdialog.h ../../dialogs/resourcedialog.h ../../widgets/drawarea.h \
    ../../widgets/layerbutton.h
