# Icon Variant Tests

Build this Qt Test project with the same Qt kit as the application:

```sh
qmake6
make
QT_QPA_PLATFORM=offscreen ./test_iconvariants
```

On Windows, use a VS 2022 x64 developer prompt with Qt 6.8.3 in `PATH`, then run `qmake`, `nmake`, and `release\test_iconvariants.exe`. Ensure the Qt WebP plugin is available through `QT_PLUGIN_PATH`.

Synthetic fixtures cover adaptive-first selection, tree model validity, branch thumbnails and their live updates, fallback labels, unchanged bitmap preservation, explicit legacy updates, shared foreground detachment, read-only split resources, and replacement dialog defaults/cancellation. All six launcher entry roles have independent header previews; header decorations stay at 16x16 while individual icon rows retain 32x32 decorations.

Full adaptive replacement tests cover separate PNG layers, background colors and images, opt-in composed legacy output, shared layer files, monochrome preservation, inline insets, storage failures and restoring the original XML. Run with `QT_QPA_PLATFORM=offscreen` for the modal color and file picker test.

Editing tests compare LDPI and larger outputs with the original import, exercise linked and independent Legacy edits, and inject storage and manifest failures on initial and repeated saves. Offscreen tests also check the clear button in the default style and with dark button styling.

Vector fixtures check stroke-only paths, fractional and hairline widths, caps, joins, miter limits, clipping, fill rules, color and gradient opacity, overlapping paths, tint selectors and all six XML tint modes.

Run `test_iconvariants vectorTrimRange vectorTrimCurvesAndFill vectorAutoMirror vectorInlineGradients vectorGradientTypes vectorGradientStops vectorTrimmedGradientExport` to check path trimming, RTL mirroring and gradients without an APK. The export test compares seven sizes in each layout direction. Set `ICON_VARIANTS_SCREENSHOTS` to keep the 192x192 results in `arc-ltr.png` and `arc-rtl.png`.

Optional local integration tests use these environment variables:

- `LAUNCHER_XML_APK` (System Launcher 6.01.05.2408) and/or `LAUNCHER_PNG_APK` (8.01.03.1036), with `APKTOOL_JAR`: test replacement, packing and reopening for an XML launcher and a PNG launcher with a same-name XML drawable.
- `FUTUBA_DECODED`: an isolated Apktool-decoded Futuba 0.1.15b directory, used read-only for preview checks.
- `FUTUBA_APK` and `APKTOOL_JAR`: enable decode/replace/build/reopen checks for both replacement modes in a temporary directory. Requires Java in `PATH`; the supplied APK is never changed. The test output APKs are unsigned and not installed.
- `DOMRF_APK` (DOM.RF Bank 5.12.0) and `APKTOOL_JAR`: decode a local sample, compare standard and round PNG exports with the preview at all seven densities, and check the snowflake at 192x192. Set `ICON_VARIANTS_SCREENSHOTS` to keep `domrf.png` and `domrf-round.png`.
- `ICON_VARIANTS_SCREENSHOTS`: save offscreen widget snapshots here. `ICON_VARIANTS_RUSSIAN` may point to a Russian QM file, and `ICON_VARIANTS_FONT` to an installed font file for the offscreen renderer.

Without sample paths, only the optional integration tests are skipped. Do not commit APK samples or generated output.
