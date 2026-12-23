QT += widgets xml network svg
TEMPLATE = app
CONFIG += c++11

TARGET = apk-icon-editor-reborn
VERSION = 3.0.7
APP_VERSION = 3.0.7

QMAKE_TARGET_PRODUCT = APK Icon Editor Reborn
QMAKE_TARGET_COMPANY = Alexander Gorishnyak / iMiKED
QMAKE_TARGET_DESCRIPTION = APK Icon Editor Reborn v$$APP_VERSION
QMAKE_TARGET_COPYRIGHT = Copyright (C) 2014-2026

DEFINES += APP='"\\\"$$QMAKE_TARGET_PRODUCT\\\""'
DEFINES += VER=\\\"$$APP_VERSION\\\"
GIT_COMMIT = $$system(git -C $$PWD/.. rev-parse --short HEAD)
GIT_COMMIT_URL = https://github.com/iMiKED/apk-icon-editor/commit/$$GIT_COMMIT
LOCAL_CHANGES = $$system(git -C $$PWD/.. status --porcelain -uno)
!isEmpty(LOCAL_CHANGES): DEFINES += LOCAL_CHANGES
!isEmpty(GIT_COMMIT) {
    DEFINES += GIT_COMMIT=\\\"$$GIT_COMMIT\\\"
    DEFINES += GIT_COMMIT_URL=\\\"$$GIT_COMMIT_URL\\\"

    # Keep commit metadata fresh for local incremental builds after HEAD moves.
    GIT_HEAD_PATH = $$system(git -C $$PWD/.. rev-parse --git-path HEAD)
    QMAKE_INTERNAL_INCLUDED_FILES += $$clean_path($$PWD/../$$GIT_HEAD_PATH)
    GIT_REF = $$system(git -C $$PWD/.. symbolic-ref -q HEAD)
    !isEmpty(GIT_REF) {
        GIT_REF_PATH = $$system(git -C $$PWD/.. rev-parse --git-path $$GIT_REF)
        QMAKE_INTERNAL_INCLUDED_FILES += $$clean_path($$PWD/../$$GIT_REF_PATH)
    }
}
#DEFINES += PORTABLE

TRANSLATIONS += $$PWD/../lang/apk-icon-editor.ts \
                $$PWD/../lang/translations/apk-icon-editor.de.ts \
                $$PWD/../lang/translations/apk-icon-editor.el.ts \
                $$PWD/../lang/translations/apk-icon-editor.es.ts \
                $$PWD/../lang/translations/apk-icon-editor.fr.ts \
                $$PWD/../lang/translations/apk-icon-editor.hu.ts \
                $$PWD/../lang/translations/apk-icon-editor.it.ts \
                $$PWD/../lang/translations/apk-icon-editor.nl.ts \
                $$PWD/../lang/translations/apk-icon-editor.pt.ts \
                $$PWD/../lang/translations/apk-icon-editor.ro.ts \
                $$PWD/../lang/translations/apk-icon-editor.ru.ts \
                $$PWD/../lang/translations/apk-icon-editor.tr.ts \
                $$PWD/../lang/translations/apk-icon-editor.zh.ts
RESOURCES    += $$PWD/../res/resources.qrc

win32 {
    isEqual(QT_MAJOR_VERSION, 5) {
        greaterThan(QT_MINOR_VERSION, 1): QT += winextras
    }
}

include(core/core.pri)
include(apk/apk.pri)
include(widgets/widgets.pri)
include(dialogs/dialogs.pri)

INCLUDEPATH += $$PWD/../lib/include
lessThan(QT_MAJOR_VERSION, 6): INCLUDEPATH += $$[QT_INSTALL_HEADERS]/QtZlib

LIBS += -L$$PWD/../lib/bin
LIBS += -lsimplecrypt
unix: LIBS += -lz

# Build:

win32 {
    contains(QMAKE_TARGET.arch, x86_64) {
        DESTDIR = $$PWD/../bin/win64
    } else {
        DESTDIR = $$PWD/../bin/win32
    }
    RC_ICONS = $$PWD/../res/icons/win32/icon.ico \
               $$PWD/../res/icons/win32/icon-apk.ico
}

unix:!macx {
    DESTDIR = $$PWD/../bin/linux/bin
}

macx {
    DESTDIR = $$PWD/../bin/macosx
    QMAKE_MACOSX_DEPLOYMENT_TARGET = 12.0
}

# Deploy:

SHARED = $$DESTDIR
win32: SHARED ~= s,/,\\,g
unix:!macx: SHARED = $$DESTDIR/../share/apk-icon-editor-reborn/
unix:!macx: QMAKE_POST_LINK += mkdir -p $$quote($$SHARED) $$escape_expand(\\n\\t)
macx:SHARED = $$DESTDIR/apk-icon-editor-reborn.app/Contents/MacOS/

defineTest(deploy) {
    DIRS = $$1
    for(DIR, DIRS) {
        DST = $$SHARED
        unix {
            !macx: !equals(DIR, "general"): DST = $$DESTDIR
            macx: !equals(DIR, "general"): DST = $$SHARED/../
        }
        SRC = $$PWD/../deploy/$$DIR/.
        win32: SRC ~= s,/,\\,g
        QMAKE_POST_LINK += $$QMAKE_COPY_DIR $$quote($$SRC) $$quote($$DST) $$escape_expand(\\n\\t)
    }
    export(QMAKE_POST_LINK)
}

win32: deploy(general win32)
unix:!macx: deploy(general linux)
macx: deploy(general macosx)

unix:!macx: QMAKE_POST_LINK += chmod +x $$quote($$DESTDIR/zipalign) $$escape_expand(\\n\\t)
macx:       QMAKE_POST_LINK += chmod +x $$quote($$SHARED/zipalign) $$escape_expand(\\n\\t)

# Install:

unix:!macx {
    isEmpty(PREFIX): PREFIX = /usr
    target.path   = $$PREFIX/bin
    share.files   = $$PWD/../deploy/general/*
    share.path    = $$PREFIX/share/apk-icon-editor-reborn
    icons.files   = $$PWD/../res/icons/linux/apk-icon-editor/*
    icons.path    = $$PREFIX/share/icons/hicolor
    desktop.files = $$PWD/../res/icons/linux/apk-icon-editor.desktop
    desktop.path  = $$PREFIX/share/applications
    INSTALLS      += target share icons desktop
    isEmpty(PACKAGE) {
        bin.files   = $$PWD/../deploy/linux/*
        bin.path    = $$PREFIX/bin
        INSTALLS    += bin
    }
}
