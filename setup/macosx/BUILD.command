#!/bin/bash

cd "$(dirname "$0")/../.." || { echo "Invalid initial directory."; exit 1; }

rm -rf "setup/macosx/build"
rm -rf "bin/macosx/apk-icon-editor-reborn.app"
rm -rf "build"
find . -name "Makefile*" -type f -delete

QT_BIN="${QT_BIN:-$HOME/Qt/6.8.3/macos/bin}"
ARTIFACT_SUFFIX="${MACOS_ARTIFACT_SUFFIX:-}"
APP_VERSION="${APP_VERSION:-3.0.4}"

qmake_args=("DEFINES+=CI")
if [ -n "${MACOS_ARCH:-}" ]; then
    qmake_args+=("QMAKE_APPLE_DEVICE_ARCHS=$MACOS_ARCH")
fi
"$QT_BIN/qmake" "${qmake_args[@]}" && make || { echo "Could not build the project."; exit 2; }
if [ -n "${MACOS_ARCH:-}" ]; then
    lipo bin/macosx/apk-icon-editor-reborn.app/Contents/MacOS/apk-icon-editor-reborn -verify_arch "$MACOS_ARCH" || exit 2
fi
"$QT_BIN/macdeployqt" bin/macosx/apk-icon-editor-reborn.app || { echo "Could not deploy the project."; exit 3; }
ZIPALIGN_BIN="${MACOS_ZIPALIGN:-$(command -v zipalign || true)}"
if [ -n "$ZIPALIGN_BIN" ] && [ -x "$ZIPALIGN_BIN" ]; then
    cp "$ZIPALIGN_BIN" "bin/macosx/apk-icon-editor-reborn.app/Contents/MacOS/zipalign"
fi
find "bin/macosx/apk-icon-editor-reborn.app" -name ".DS_Store" -type f -delete

mkdir "setup/macosx/build"
cp -R bin/macosx/apk-icon-editor-reborn.app "setup/macosx/build/APK Icon Editor Reborn.app"
ditto -c -k --sequesterRsrc --keepParent "setup/macosx/build/APK Icon Editor Reborn.app" "setup/macosx/build/apk-icon-editor-reborn_${APP_VERSION}${ARTIFACT_SUFFIX}.app.zip"
appdmg setup/macosx/appdmg.json "setup/macosx/build/apk-icon-editor-reborn_${APP_VERSION}${ARTIFACT_SUFFIX}.dmg" || { echo "Could not create installer."; exit 4; }
