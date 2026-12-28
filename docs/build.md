# Building APK Icon Editor Reborn

Use a 64-bit JDK 17 or newer. Windows and macOS builds use [Qt 6.8.3](https://download.qt.io/archive/qt/6.8/6.8.3/) with Qt SVG and the WebP plugin. The patched Apktool `v3.0.3-11-79b63384-SNAPSHOT` from [upstream PR #4209](https://github.com/iBotPeaches/Apktool/pull/4209) is bundled as `deploy/general/apktool.jar`.

## Windows
- Install Qt 6.8.3 with the `msvc2022_64` component.
- Install Visual Studio 2022 Build Tools with the C++ workload.
- Run `qmake "DEFINES+=CI"` and then build with `nmake`.
- Optional installer packaging uses NSIS; see `setup/win32/README.txt`.

## Linux
- Install Qt 6 development packages including Qt SVG (`qt6-svg-dev` on Debian/Ubuntu), `make`, `g++`, and zlib development headers.
- Run `qmake6 && make`.
- Debian packaging is driven by `setup/linux/deb/build.sh`.
- Fedora/RHEL RPM packaging is driven by `setup/linux/rpm/build.sh` and requires `rpm-build`, `qt6-qtbase-devel`, `qt6-qttools-devel`, `qt6-qtsvg-devel`, `gcc-c++`, `make`, `zlib-devel`, and `java-17-openjdk-devel`.

## macOS
- Install Qt 6.8.3 for macOS and Xcode 15 or newer.
- Install Android SDK Build Tools so the package includes a current 64-bit `zipalign`.
- The build script uses `~/Qt/6.8.3/macos/bin` by default; set `QT_BIN=/path/to/Qt/bin` to override it.
- Set `MACOS_ZIPALIGN=/path/to/zipalign` if `zipalign` is not available in `PATH`.
- Run `setup/macosx/BUILD.command` to build and package the app bundle.

## Check a download

Download `SHA256SUMS` alongside your package to verify it. Compare the matching line with `Get-FileHash .\<package> -Algorithm SHA256` in PowerShell, `sha256sum <package>` on Linux or `shasum -a 256 <package>` on macOS.

## Release checks

The [build workflow](../.github/workflows/build.yml) checks version metadata before building. Pull requests, pushes to `master` and manual runs produce test artifacts only. Only a pushed tag matching the application version (for example, `v3.0.9`) can publish a release. The workflow uses `docs/release-notes/<tag>.md`, marks beta tags as prereleases and refuses to overwrite an existing release.

Replace the example version with the one in `src/apk-icon-editor.pro`. Run `python3 setup/verify_release.py 3.0.9 --tag v3.0.9` with Python 3.11+ to check release inputs locally. To check packages built from the current commit, add `--packages dist --output verified` with `bsdtar` and `7zz` or `7z` on PATH. Put only the eight packages under `dist/`; subdirectories are allowed. The verifier checks filenames, architectures, About links, version history and bundled resources before creating a new directory with the packages and `SHA256SUMS`. Run its tests with `python3 -B -m unittest discover -s src/tests/test_release`.

**Wait for the push to `master` to pass before tagging the merge commit.** This avoids a second round of builds, including the macOS queue. To check eligibility without publishing, run the following with an authenticated GitHub CLI:

```sh
python3 setup/find_verified_build.py iMiKED/apk-icon-editor "$(git rev-parse HEAD)" 3.0.9
```

A run ID means the tag workflow can reuse all five platform artifacts and `SHA256SUMS` from one successful `master` push in the same repository, for the exact commit and version. Pull request builds and manual runs are never used. No ID means a fresh build, including when artifacts have expired or the lookup is unavailable. The workflow verifies all eight packages again. Any difference from the original checksums stops publication.

## Translations
APK Icon Editor Reborn uses its own Crowdin localization project: [apk-icon-editor-reborn](https://crowdin.com/project/apk-icon-editor-reborn).

The repository includes Qt Linguist source files and a Crowdin configuration:

- source strings: `lang/apk-icon-editor.ts`;
- translations: `lang/translations/apk-icon-editor.<lang>.ts`;
- Crowdin config: `crowdin.yml`.

To configure a fork, create your own Crowdin project and add `CROWDIN_PROJECT_ID` and `CROWDIN_PERSONAL_TOKEN` as GitHub repository secrets. The manual `Crowdin localization` workflow can upload sources/translations and create translation update PRs.
