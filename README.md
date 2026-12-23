# APK Icon Editor Reborn

This repository contains **APK Icon Editor Reborn**, a fork of the original [APK Icon Editor](https://github.com/kefir500/apk-icon-editor) maintained by [iMiKED from 4PDA](https://4pda.to/forum/index.php?showuser=1017942).

[![Build](https://github.com/iMiKED/apk-icon-editor/actions/workflows/build.yml/badge.svg?branch=master)](https://github.com/iMiKED/apk-icon-editor/actions/workflows/build.yml)
[![CodeQL](https://github.com/iMiKED/apk-icon-editor/actions/workflows/github-code-scanning/codeql/badge.svg?branch=master)](https://github.com/iMiKED/apk-icon-editor/actions/workflows/github-code-scanning/codeql)
[![Latest Release](https://img.shields.io/github/v/release/iMiKED/apk-icon-editor?include_prereleases&label=release)](https://github.com/iMiKED/apk-icon-editor/releases)
[![License](https://img.shields.io/badge/license-GPLv3-blue.svg)](https://github.com/iMiKED/apk-icon-editor/blob/master/LICENSE)
[![Buy Me a Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-danceworldtv-ffdd00?logo=buymeacoffee&logoColor=black)](https://buymeacoffee.com/danceworldtv)
[![PayPal](https://img.shields.io/badge/PayPal-imiked-00457C?logo=paypal&logoColor=white)](https://paypal.me/imiked)
[![Boosty](https://img.shields.io/badge/Boosty-donate-f15f2c)](https://boosty.to/danceworldtv/donate)
[![Ozon Bank](https://img.shields.io/badge/Ozon%20Bank-SBP%20transfer-005BFF)](https://finance.ozon.ru/apps/sbp/ozonbankpay/019a0a87-1f4a-7df8-97c7-ef32ebf9a0e3)

## Description
**APK Icon Editor Reborn** is a cross-platform APK editor designed to edit and replace APK resources such as icons, strings, images, application name and version. This fork modernizes the original Qt application for current build toolchains and supports adaptive XML launcher icons decoded by Apktool.

## Support The Project
If APK Icon Editor Reborn saves you time, you can support the fork author:

- Russia transfers: [Ozon Bank / SBP](https://finance.ozon.ru/apps/sbp/ozonbankpay/019a0a87-1f4a-7df8-97c7-ef32ebf9a0e3);
- VISA: `4400430236422744`;
- [Buy Me a Coffee](https://buymeacoffee.com/danceworldtv);
- [PayPal](https://paypal.me/imiked);
- [Boosty](https://boosty.to/danceworldtv/donate);
- USDT Ethereum (ERC20): `0xBd0593dDF1DFC7fD95bB6F4e6A5c73Da44048B40`;
- USDT TON: `UQCr2Fp7t34QFuO4IesN3Lo3186a93Z1B7Wu76imr6APIXgk`;
- USDT Tron (TRC20): `TE5A3GT84eJ9iT3mYYLv1KXJnMaiZFxNuA`.

## Features
- Edit, replace and extract APK icons, including classic bitmap launcher icons and adaptive XML launcher icons;
- Preview adaptive icons composed from XML foreground and background resources;
- Render common Android VectorDrawable foreground layers used by adaptive icons;
- Edit application name, version and resources;
- Sign and optimize APK;
- Supported image formats: PNG, ICO, GIF, JPG, BMP, WebP;
- Parse application `roundIcon`, launcher activity aliases, and activity icon fallbacks;
- Cross-platform JSON icon size presets for *Android* and *Android TV / Google TV*;
- Light, Dark and System theme modes, with an experimental themed frameless title bar on Windows;
- Cloud storage upload: *Dropbox*, *Google Drive*, *Microsoft OneDrive*;
- Multilingual interface.

## Translations
APK Icon Editor Reborn uses its own Crowdin localization project: [apk-icon-editor-reborn](https://crowdin.com/project/apk-icon-editor-reborn).

The repository includes Qt Linguist source files and a Crowdin configuration:

- source strings: `lang/apk-icon-editor.ts`;
- imported translation baseline: `lang/translations/apk-icon-editor.<lang>.ts`;
- Crowdin config: `crowdin.yml`.

To enable synchronization, create the Crowdin project under your account, then add `CROWDIN_PROJECT_ID` and `CROWDIN_PERSONAL_TOKEN` as GitHub repository secrets. The manual `Crowdin localization` workflow can upload sources/translations and create translation update PRs.

## Icon Size Presets
The `Icon size preset` list is loaded from the shared cross-platform `icon-size-presets.json` file shipped with the application. Each active preset defines launcher sizes for the density buckets, density-aware TV banner sizes, optional hints, and an optional icon path relative to the shared application data directory.

Preset icons live next to that JSON file under `gfx/devices/`. Built-in Android presets remain available as a fallback when `icon-size-presets.json` is missing or invalid, and embedded icons are used if an external preset icon cannot be loaded. Retired BlackBerry and Kindle Fire presets are kept in the JSON `legacy` section but are not shown in the active preset list.

## Version 3.0.7
Select an adaptive icon, then open **Layers** in the upper-right corner of the preview. Choose a thumbnail to switch between **Combined icon**, **Foreground**, **Background** and **Monochrome**. Only available layers appear. Each layer shows the full image without launcher cropping, preview shapes or themed colors. Return to **Combined icon** to replace the color artwork.

Use **Layers > Edit monochrome layer** (or **Add monochrome layer**) to change the mask for Android themed icons without changing the color icon. Choose **Use foreground alpha**, load a **Custom image** with transparency, or **Remove layer**. The editor uses opacity, not brightness. An opaque black-and-white image produces a solid mask and is rejected. Custom images use the full 108 dp layer, including the outer margin.

When replacing the color icon, **Leave unchanged** keeps the current mask by default. **Use foreground alpha** takes the new foreground before it is combined with the background. **Pack APK** writes separate PNGs for the affected densities and updates the monochrome binding in the adaptive XML. Other icons sharing only the original artwork keep it. Split resources and alternate resource configurations remain read-only.

Use the undo arrow beside the monochrome editor in **Layers** to restore the original mask, even after removing it. **Revert Original** on **Monochrome** does the same. On **Combined icon** it restores the whole icon and linked legacy alternatives.

If packing fails or is cancelled, the editor restores the previous icon files in the working directory and keeps the edits in the window for another attempt. If you have changed a target file outside the editor, resolve the conflict before retrying.

The layer tools are available in all [12 translations](https://crowdin.com/project/apk-icon-editor-reborn). See the [FAQ](deploy/general/faq.txt) for help restoring a mask or retrying a failed pack.

Use the disk button in any row to save that image as a full-resolution PNG, or **XML** to save its decoded drawable when available. Both keep the current selection. **Ctrl+S** saves the selected layer. **Icon > Export All Icons > Layers** exports selected layers and densities to a folder or ZIP. Check **Include layer XML** to add the available XML files. See the [3.0.7 release notes](docs/release-notes/v3.0.7.md).

## Version 3.0.6
In **Icons**, choose **Android API**, **Day/Night**, **Language** and layout direction independently. Any non-default choice opens a read-only preview. **All resources** removes only the API limit. For Day/Night, **Default** prefers resources without a mode, then Day, then Night.

Languages come from the APK and its loaded splits, not the editor translations. The language list is disabled when there are no localized resources. **en-US** prefers US English, then English, then resources without a language. **Default** uses resources without a language. Script variants such as **zh-Hans** and **zh-Hant** remain distinct.

**Auto** follows the selected language's layout direction, or the interface direction for **Default**. Choose **LTR** or **RTL** to override it. The preview selects matching directional resources and mirrors vectors marked `autoMirrored` in RTL. **Export Preview** saves the displayed result. **Resource diagnostics** explains the choice. Use the back arrow to reset all four options and resume editing, or return each option to its default.

In **View > Adaptive Icon Preview Shape**, choose **Import Mask...** for a transparent PNG, static SVG, Android XML or path text file. **Paste Android Path...** accepts a named 100 x 100 contour, for example `M50,0 L100,50 L50,100 L0,50 Z` for a diamond. The mask uses opacity, not color. The editor keeps a copy and remembers the selection. Choose **No Mask** to turn it off or **Remove Selected Mask...** to delete the saved copy.

**Export Preview** includes the selected mask on adaptive icons. **Save Icon**, legacy icons and **Pack APK** do not use it.

### Export multiple icons

Use **Icon > Export All Icons** to select branches, calendar days, variants and densities from the current **Icons** tree, even in a read-only resource preview. Collapsed branches are included. Enable activities or disabled launcher icons in **View** first if you need those branches. The PNG count reflects your selection.

- **Original images** saves the current artwork, including edits, as in **Save Icon**. Monochrome layers are exported as transparent masks.
- **Previews** applies the selected adaptive mask and monochrome palette. Live clocks and calendars use one time and date for the whole batch. Legacy bitmaps remain unmasked.

By default, PNGs go into `<APK name>-icons` beside the APK. **Cancel** keeps completed PNGs. After a failed write, choose a writable folder and **Retry** to continue from that file.

Check **ZIP archive** to save the same selection in `<APK name>-icons.zip` instead. The editor uses `jar` from the JDK (`JAVA_HOME` or `PATH`). The archive contains only the selected PNGs. Its ZIP comment identifies the editor, version and GitHub repository. Cancelling or failing discards the incomplete archive; **Retry** restarts the batch.

Names include the launcher role, resource, variant, density and pixel dimensions, for example `app-launcher-adaptive-xxxhdpi-192x192-preview.png`. Duplicate PNG and ZIP names get suffixes such as `-2` or `-3`. **Open folder** shows the saved files or the folder containing the ZIP.

See the [3.0.6 release notes](docs/release-notes/v3.0.6.md).

## Version 3.0.5
The editor selects XML artwork and its layers separately for each density. In **Icons**, select a size to see its source in the tooltip. **Save Icon** exports that size. **Replace Icon** and **Revert** still work on the whole branch, even when two sizes use different XML files. Icons that need split resources remain read-only.

In **Icons > Android API**, select a level (for example, **37 - Android 17 (Cinnamon Bun)**), then **Day** or **Night** to preview resources from the decoded APK. The preview excludes newer versions and the opposite mode, falling back to unqualified resources when available. This does not change the window theme or check whether the APK can be installed on that Android version.

The preview is read-only. **Save Icon** and **Export Preview** remain available. Longer updates show progress in **Icons**, where you can cancel to keep the previous view. Use the reset button to return to the original selection and any unsaved edits.

To update the API list without rebuilding, edit [android-api.ini](deploy/general/android-api.ini) in the same folder as `icon-size-presets.json`. Add one `API=version (codename)` entry (for example, `37=17 (Cinnamon Bun)`) under `[Android]` and restart the editor. Codenames are optional. The list is sorted by descending API level. If no valid entries are found, the editor uses the bundled defaults.

XML icons can use Android system colors and theme references such as `?attr/colorPrimary`. The editor checks the launcher activity or application theme, follows parent styles and applies the selected API and Day/Night configuration. For wallpaper-dependent colors it uses the [default Android palette](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/core/res/res/values/colors.xml). Device and manufacturer overrides are not part of the APK.

Select an icon size and choose **Icon > Resource diagnostics**, right-click the icon, or press **Ctrl+Shift+D** (**Cmd+Shift+D** on macOS). The report shows the original files from the base APK and splits, the competing resources, and why some were excluded. Among eligible alternatives the lowest score wins. Separate density variants are not competing files. Follow theme attributes through inherited styles to the final color or missing reference.

If no icon renders, open the same command from the **Icon** menu. **Copy report** copies the details, including local paths, to the clipboard. Review them before sharing.

See the [3.0.5 release notes](docs/release-notes/v3.0.5.md).

## Version 3.0.4
For apps such as Google Calendar, **Icons > Dynamic** lists days 01 to 31. Today's icon is selected when available. Expand a day and select a density to export, replace or revert that day's artwork. The static launcher icon is listed separately. Matching standard and round calendars share a single branch.

For supported clock icons, clear **Current time** in **Icons** to set the hands manually. **Export Preview** saves the displayed time, palette and mask to PNG. **Save Icon** and **Pack APK** do not apply the preview time.

For compatible Samsung LiveIcon apps, **Current time** controls the hour and minute hands. Clear **Current date** to select a calendar date, including its weekday in the interface language. Samsung uses a template, not 31 editable icons. **Export Preview** saves the result. Replacing the static launcher artwork does not change Samsung's live layers.

Tooltips and logs identify supported live layers and possible launcher or theme overrides. For ColorOS, MIUI or incomplete templates, the editor keeps the artwork in the APK instead of guessing the launcher appearance.

See the [3.0.4 release notes](docs/release-notes/v3.0.4.md).

## Version 3.0.3
All 12 translations now cover icon replacement, APK verification and preview export. Switch languages in **Settings > Language** without reopening the APK. The **Icons** tree keeps its selection and expanded branches.

Use **View > Monochrome Palette** to follow the app theme, choose **Light** or **Dark**, or set custom colors. **View > Adaptive Icon Preview Shape** adds **Teardrop**, **Hexagon** and **Octagon**. If the APK has no usable monochrome layer, the mask still works on the regular adaptive icon.

**Icon > Export Preview** saves a PNG with the current colors and mask, without the workspace grid. **Save Icon** and **Pack APK** ignore these preview settings.

Opening an APK now runs in the background, including split checks and icon rendering. The progress dialog shows how many split APKs have been checked. You can cancel and open another file. Cancelling **Show disabled launcher icons** keeps the current APK and its selected icon.

**Pack APK** replaces the destination only after the new APK is ready. When signing or alignment is enabled, the editor checks the final package with `apksigner verify` or `zipalign -c 4`, respectively. A failed check stops the save. Cancelling or encountering an error leaves the previous file intact and does not start a cloud upload. Correct the problem and pack again without reopening the original APK.

On Windows, the title bar buttons now highlight on hover immediately after you dismiss the window menu.

See the [3.0.3 release notes](docs/release-notes/v3.0.3.md).

## Version 3.0.2
Previews and PNG exports now show outlined details in standalone vector icons and adaptive layers, even on paths with no visible fill. The renderer respects stroke width, caps, joins, fill rules, opacity, vector tints and path trimming. Fills and strokes can use inline or referenced linear, radial and sweep gradients. Vectors marked `autoMirrored` flip horizontally when opened in a right-to-left layout.

**Replace Icon** now supports standalone XML and vector icons on applications, launcher activities and aliases, including round icons. Select a size in the **Icons** tree and confirm the preview. The editor generates one PNG per density from the imported image and updates the selected manifest entry when packing. Other entries can keep using the original XML. Icons that depend on split resources remain read-only.

For **Adaptive XML**, choose **Foreground only** (default) to keep the current background, or **Entire icon** to replace both layers. Pick a background color or load an image and check the combined preview. A transparent foreground lets the background show through. **Pack APK** writes separate foreground and background PNGs for each density and updates the adaptive XML. Other icons that use the same XML follow the change. Separate XML icons that share only the original layer files are unaffected. The monochrome layer and preview mask are not applied to the new artwork.

Both adaptive modes generate each size directly from the import. **Revert Original** on any adaptive size or linked Legacy bitmap restores the whole branch and its linked Legacy updates. Independent Legacy edits are preserved. Pack again in the same session to apply the restoration to a new APK. If writing the icon resources or launcher references fails, the editor rolls back that save attempt and reports the affected file.

See the [3.0.2 release notes](docs/release-notes/v3.0.2.md).

## Version 3.0.1
Use **View > Show disabled launcher icons** to reveal seasonal and alternate icons declared with `android:enabled="false"` on launcher activities and aliases. This setting is independent of **Android Activities** and is off by default. Expand a component such as `LauncherNewYear` in **Icons**, select a size, then use **Save Icon** or **Replace Icon**. Editing the artwork does not enable the component or switch the default launcher.

On Windows, **Settings > Language** and other submenus open faster on hover without changing the system settings.

See the [3.0.1 release notes](docs/release-notes/v3.0.1.md).

## Version 3.0.0
Version `3.0.0` is the first non-beta Reborn release, using Qt 6.8 LTS, a patched Apktool 3.0.3 snapshot, and current platform packaging. Icon rendering does not require a separate `aapt2`: resources are resolved from Apktool-decoded files, values aliases, simple `resources.arsc` aliases/scalar values, and compatible read-only split APK resources stored next to the base APK. Color backgrounds, percent insets, WebP launcher layers, vector foreground previews, and standalone XML/vector launcher icon previews are rendered in-app.

The Icons tab separates **Adaptive XML** and **Bitmap - Legacy** alternatives under each launcher resource. Adaptive is expanded and selected by default; Legacy is collapsed and contains only existing bitmap resources. Branch and group headings show small thumbnails of their respective icons, including when collapsed, and refresh after replacement. A same-name legacy image may differ completely from the adaptive icon, and no longer overrides its preview. APKs with only bitmap icons retain the simple list. If adaptive rendering fails, available legacy alternatives are explicitly labeled as a fallback.

Adaptive/vector previews are intended for display, replacement, export, and safe APK repacking. The editor shows adaptive icon metadata in tooltips and logs, including the launcher entry, XML descriptor, foreground, background, monochrome layer when present, preview source, and write-back target.

`Write-back` means the real resource that will be changed before Apktool rebuilds the APK. Classic bitmap icons are written back to the selected PNG/WebP file. In **Foreground only** mode the editor writes new PNGs by density and updates the adaptive XML to reference them. The background and original foreground files stay intact, even if a disabled launcher or a night resource uses the same artwork.

**Also update legacy bitmap alternatives** is unchecked by default. Enabling it copies the replacement to the legacy files at their existing sizes. In **Entire icon** mode these files receive the combined picture, not a transparent foreground. Selecting, previewing, exporting, or packing unchanged icons does not modify the original bitmap files. Split-resource alternatives remain read-only. Preview masks and themed monochrome mode remain independent of the Adaptive/Legacy resource selection.

See [3.0.0 release notes](docs/release-notes/v3.0.0.md) and the complete [version history](deploy/general/versions.txt).

Windows and macOS packages include Qt SVG and the Qt WebP plugin. Linux DEB/RPM packages declare the image-format plugin dependency; the Linux TAR archive requires system Qt 6 libraries including Qt SVG and image-format plugins.

Resource candidate diagnostics show how the editor chooses decoded APK resources. Candidates are scored by density and qualifiers, and the resource with the lowest `score` is selected.

Split APK resources are currently supported for preview only. If an adaptive icon uses a resource from a split APK, the tooltip and logs mark it as read-only and replacement/repacking of that split APK set is intentionally blocked. Classic single-APK repacking remains supported.

## 3.0.0-beta5 Release Notes
Highlights:

- Added preview and export support for standalone XML launcher icons, including vector drawable application icons.
- Rendered standalone XML/vector launcher icons through the existing Android drawable renderer, including drawable-gradient fills used by tested launcher icons.
- Kept standalone XML/vector launcher icon replacement disabled until safe write-back support is implemented.
- Reduced Windows startup theme flicker by avoiding delayed DWM frame refreshes during the initial window show.

## 3.0.0-beta4.1 Release Notes
Highlights:

- Restored native macOS and Linux window chrome, title bars, menu bars, window shape and platform theming.
- Kept the beta4 frameless title bar, Windows accent border and custom dark/light theme styling Windows-only.
- Fixed switching from Dark to Light theme on Windows so native light palette colors are restored correctly.

## 3.0.0-beta4 Release Notes
Highlights:

- Moved localization to the APK Icon Editor Reborn Crowdin project and refreshed the translation baseline.
- Added adaptive XML rendering support for inline drawable bitmap layers.
- Fixed split APK probing so ordinary APK folders are not scanned slowly and empty split metadata entries are ignored.
- Added a responsive busy indicator while the Icons tab is building the icon list.
- Added preview-only themed monochrome mode for adaptive icons that provide a monochrome layer.
- Moved icon size presets to a shared cross-platform JSON config and added current Android TV / Google TV density-aware sizes.
- Added Light, Dark and System application theme modes.
- Added an experimental Windows frameless themed title bar with custom window controls, resize cursors, hover states, and maximize/restore behavior.
- Fixed dark theme rendering for menu selection indicators, checkbox and radio indicators, spin box arrows, combo boxes, and the Icon size preset dropdown arrow.
- Fixed dark theme repainting for the Icons list background and stabilized the Icon size preset combo box layout.

## 3.0.0-beta3 Release Notes
Highlights:

- Renamed the application, binary, and package branding to **APK Icon Editor Reborn**.
- Added simple `resources.arsc` reference alias resolution for adaptive XML launcher icons.
- Added read-only split APK resource discovery for adaptive XML icon previews.
- Documented and enforced preview-only behavior for adaptive icons that use split APK resources.
- Preserved direct XML resource candidates when default values aliases exist for the same launcher icon.
- Fixed Snapseed-style adaptive icons that combine direct adaptive XML, values aliases, vector foregrounds, color XML backgrounds, and percent insets.

## 3.0.0-beta2 Release Notes
Highlights:

- Added adaptive XML launcher icon support based on Apktool-decoded resources, without bundling `aapt2`.
- Added preview composition for adaptive foreground/background layers, including WebP, color, drawable XML shapes, layer-lists, insets, rotate wrappers, and common Android VectorDrawable foregrounds.
- Preferred ready bitmap resources with the same adaptive XML resource id when present, preserving app-provided launcher shape and scale.
- Added AOSP-style adaptive layer inset and oversampled preview composition for better scale and antialiasing.
- Added Save Icon, Replace Icon, Pack APK, and reopen support for complex adaptive/vector launcher icons.
- Added foreground-only adaptive icon write-back with clear tooltip/log metadata and confirmation text.
- Added `roundIcon`, launcher activity, and activity-alias launcher entry parsing with a stable display order.
- Added monochrome layer metadata for Android themed icons.
- Improved APK signing with bundled apksigner and explicit v1/v2/v3 schemes.
- Added build and packaging updates for Windows, Linux, Fedora/RHEL RPM, macOS Intel, and macOS Apple Silicon.

## Release Artifacts
GitHub Actions are prepared to build the following packages:

- Windows x64 portable ZIP built with MSVC 2022 and Qt 6.8.
- Linux x86_64 portable `tar.gz`.
- Debian/Ubuntu `amd64` DEB package.
- Fedora/RHEL-compatible RPM package.
- macOS Intel x86_64 app ZIP and DMG.
- macOS Apple Silicon arm64 app ZIP and DMG.

Download `SHA256SUMS` alongside your package to verify it. Compare the matching line with `Get-FileHash .\<package> -Algorithm SHA256` in PowerShell, `sha256sum <package>` on Linux or `shasum -a 256 <package>` on macOS.

## Requirements
#### Recommended:
- [JDK 64-bit 17](https://adoptium.net/temurin/releases/) (or later) or another current JDK available in `PATH`.
- [Qt 6.8.3 LTS](https://download.qt.io/archive/qt/6.8/6.8.3/) including Qt SVG for building version 3.0.6.
- A patched Apktool `v3.0.3-11-79b63384-SNAPSHOT` build from [upstream PR #4209](https://github.com/iBotPeaches/Apktool/pull/4209) is bundled as `deploy/general/apktool.jar`.
#### Note for macOS users:
- Install a full JDK instead of a JRE so `java` and `javac` are available in `PATH`.

## Build
The [build workflow](.github/workflows/build.yml) checks version metadata before building. Pull requests, pushes to `master` and manual runs produce test artifacts only. Only a pushed tag matching the application version (for example, `v3.0.6`) can publish a release. The workflow uses `docs/release-notes/<tag>.md`, marks beta tags as prereleases and refuses to overwrite an existing release.

Run `python3 setup/verify_release.py 3.0.6 --tag v3.0.6` with Python 3.11+ to check release inputs locally. To check packages built from the current commit, add `--packages dist --output verified` with `bsdtar` and `7zz` or `7z` on PATH. Put only the eight packages under `dist/`; subdirectories are allowed. The verifier checks filenames, architectures, About links, version history and bundled resources before creating a new directory with the packages and `SHA256SUMS`. Run its tests with `python3 -B -m unittest discover -s src/tests/test_release`.

#### Windows
- Install Qt 6.8.3 with the `msvc2022_64` component.
- Install Visual Studio 2022 Build Tools with the C++ workload.
- Run `qmake "DEFINES+=CI"` and then build with `nmake`.
- Optional installer packaging uses NSIS; see `setup/win32/README.txt`.

#### Linux
- Install Qt 6 development packages including Qt SVG (`qt6-svg-dev` on Debian/Ubuntu), `make`, `g++`, and zlib development headers.
- Run `qmake6 && make`.
- Debian packaging is driven by `setup/linux/deb/build.sh`.
- Fedora/RHEL RPM packaging is driven by `setup/linux/rpm/build.sh` and requires `rpm-build`, `qt6-qtbase-devel`, `qt6-qttools-devel`, `qt6-qtsvg-devel`, `gcc-c++`, `make`, `zlib-devel`, and `java-17-openjdk-devel`.

#### macOS
- Install Qt 6.8.3 for macOS and Xcode 15 or newer.
- Install Android SDK Build Tools so the package includes a current 64-bit `zipalign`.
- The build script uses `~/Qt/6.8.3/macos/bin` by default; set `QT_BIN=/path/to/Qt/bin` to override it.
- Set `MACOS_ZIPALIGN=/path/to/zipalign` if `zipalign` is not available in `PATH`.
- Run `setup/macosx/BUILD.command` to build and package the app bundle.

## Notice
- You may not use **APK Icon Editor Reborn** for any illegal purposes;
- The repacked APKs should not violate the original licenses.
