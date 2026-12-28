# APK Icon Editor Reborn

## Project

This repository contains **APK Icon Editor Reborn**, a fork of the original [APK Icon Editor](https://github.com/kefir500/apk-icon-editor) maintained by [iMiKED from 4PDA](https://4pda.to/forum/index.php?showuser=1017942).

The interface is available in English and [12 translations](https://crowdin.com/project/apk-icon-editor-reborn). Help improve a translation on Crowdin or [report an issue](https://github.com/iMiKED/apk-icon-editor/issues).

[![Build](https://github.com/iMiKED/apk-icon-editor/actions/workflows/build.yml/badge.svg?branch=master)](https://github.com/iMiKED/apk-icon-editor/actions/workflows/build.yml)
[![CodeQL](https://github.com/iMiKED/apk-icon-editor/actions/workflows/github-code-scanning/codeql/badge.svg?branch=master)](https://github.com/iMiKED/apk-icon-editor/actions/workflows/github-code-scanning/codeql)
[![Latest Release](https://img.shields.io/github/v/release/iMiKED/apk-icon-editor?label=release)](https://github.com/iMiKED/apk-icon-editor/releases/latest)
[![License](https://img.shields.io/badge/license-GPLv3-blue.svg)](https://github.com/iMiKED/apk-icon-editor/blob/master/LICENSE)
[![Buy Me a Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-danceworldtv-ffdd00?logo=buymeacoffee&logoColor=black)](https://buymeacoffee.com/danceworldtv)
[![PayPal](https://img.shields.io/badge/PayPal-imiked-00457C?logo=paypal&logoColor=white)](https://paypal.me/imiked)
[![Boosty](https://img.shields.io/badge/Boosty-donate-f15f2c)](https://boosty.to/danceworldtv/donate)
[![Ozon Bank](https://img.shields.io/badge/Ozon%20Bank-SBP%20transfer-005BFF)](https://finance.ozon.ru/apps/sbp/ozonbankpay/019a0a87-1f4a-7df8-97c7-ef32ebf9a0e3)

## Description

Edit Android app icons on Windows, Linux and macOS. Open an APK, inspect its launcher icons and export the artwork or pack your changes into a new APK.

[**Download the latest release**](https://github.com/iMiKED/apk-icon-editor/releases/latest) · [User guide](docs/icon-guide.md) · [FAQ](deploy/general/faq.txt) · [Release notes](docs/release-notes) · [Version history](deploy/general/versions.txt)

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

![APK Icon Editor Reborn showing the Google Calendar icon for day 23 at seven screen densities](docs/img/APK%20Icon%20Editor%20Reborn%203.0.7.png)

## Features

- Browse adaptive, legacy, round and vector icons, including disabled launcher alternatives.
- Edit the foreground, background and monochrome mask separately. Scroll to zoom, Alt+scroll to scale a layer, snap to guides or a grid, and compare with the original.
- Preview custom masks, color palettes, live clocks and calendar icons.
- Compare resources by Android API, day or night, language and layout direction. See why a resource was selected.
- Export icons, previews or individual layers as PNGs, with drawable XML where available. Save a batch to a folder or ZIP.
- Resize artwork using Android and Android TV / Google TV presets.
- Edit app names, translations, versions and SDK levels. [Review or undo individual changes](docs/icon-guide.md#review-changes).
- [Check for conflicts before packing](docs/icon-guide.md#pack-the-apk), then sign, align and verify the APK.
- Upload repacked APKs to Dropbox, Google Drive or OneDrive.

Icons that rely on split APKs are read-only. You can also preview other resource configurations without changing the APK. Export works in either case.

## Getting started

Install a [64-bit JDK 17 or newer](https://adoptium.net/temurin/releases/) and make sure `java`, `javac` and `jar` are on your `PATH`. Apktool is included.

| Platform | Download |
| --- | --- |
| Windows x64 | Portable ZIP |
| Linux x86_64 | DEB (Debian/Ubuntu), RPM (Fedora) or TAR.GZ |
| macOS 12+ | DMG or app ZIP for Apple Silicon or Intel |

The Linux TAR archive requires Qt 6, Qt SVG and image format plugins. The macOS builds are not notarized. See [build instructions](docs/build.md) for dependencies and checksum verification.

## Notice

Use APK Icon Editor Reborn only for lawful purposes and respect the original licenses when repacking APKs.
