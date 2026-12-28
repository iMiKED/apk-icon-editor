# Working with APK icons

Open an APK and select a size in **Icons**. For adaptive icons, the editor opens **Adaptive XML** first. Expand **Bitmap - Legacy** to compare the original bitmap alternatives. They can look different even when their resource names match.

## Inspect and export layers

Select an adaptive icon, then open **Layers** in the upper-right corner of the preview. Choose a thumbnail to switch between **Combined icon**, **Foreground**, **Background** and **Monochrome**. Only available layers appear. Each layer shows the full image without launcher cropping, preview shapes or themed colors. Return to **Combined icon** to replace the color artwork.

Use the disk button in any row to save that image as a full-resolution PNG, or **XML** to save its decoded drawable when available. Both keep the current selection. **Ctrl+S** saves the selected layer. **Icon > Export All Icons > Layers** exports selected layers and densities to a folder or ZIP. Check **Include layer XML** to add the available XML files.

## Replace an icon

For **Adaptive XML**, choose **Foreground only** (default) to keep the current background, or **Entire icon** to replace both layers. Pick a background color or load an image and check the combined preview. A transparent foreground lets the background show through. **Pack APK** writes new PNGs for each changed layer at each density and updates the adaptive XML. Other icons that use the same XML follow the change. Separate XML icons that share only the original layer files are unaffected. The preview mask is never applied to the new artwork.

**Write-back** in the tooltip tells you which resource the editor will update when you pack. Classic bitmaps are written to the selected PNG or WebP. Replacing a standalone XML or vector icon creates a PNG per density and changes the selected manifest entry. Other entries can still use the original XML.

**Also update legacy bitmap alternatives** is unchecked by default. Enabling it copies the replacement to the legacy files at their existing sizes. In **Entire icon** mode these files receive the combined picture, not a transparent foreground. Selecting, previewing, exporting, or packing unchanged icons does not modify the original bitmap files. Split-resource alternatives remain read-only. Preview masks and themed monochrome mode remain independent of the Adaptive/Legacy resource selection.

## Edit or restore a monochrome mask

Use **Layers > Edit monochrome layer** (or **Add monochrome layer**) to change the mask for Android themed icons without changing the color icon. Choose **Use foreground alpha**, load a **Custom image** with transparency, or **Remove layer**. The editor uses opacity, not brightness. An opaque black-and-white image produces a solid mask and is rejected. Custom images use the full 108 dp layer, including the outer margin.

When replacing the color icon, **Leave unchanged** keeps the current mask by default. **Use foreground alpha** takes the new foreground before it is combined with the background. **Pack APK** writes separate PNGs for the affected densities and updates the monochrome binding in the adaptive XML. Other icons sharing only the original artwork keep it. Split resources and alternate resource configurations remain read-only.

Use the undo arrow beside the monochrome editor in **Layers** to restore the original mask, even after removing it. **Revert Original** on **Monochrome** does the same. On **Combined icon** it restores the whole icon and linked legacy alternatives.

## Preview Android resources

In **Icons**, choose **Android API**, **Day/Night**, **Language** and layout direction independently. Any non-default choice opens a read-only preview. **All resources** removes only the API limit. For Day/Night, **Default** prefers resources without a mode, then Day, then Night.

Languages come from the APK and its loaded splits, not the editor translations. The language list is disabled when there are no localized resources. **en-US** prefers US English, then English, then resources without a language. **Default** uses resources without a language. Script variants such as **zh-Hans** and **zh-Hant** remain distinct.

**Auto** follows the selected language's layout direction, or the interface direction for **Default**. Choose **LTR** or **RTL** to override it. The preview selects matching directional resources and mirrors vectors marked `autoMirrored` in RTL. **Export Preview** saves the displayed result. **Resource diagnostics** explains the choice. Use the back arrow to reset all four options and resume editing, or return each option to its default.

Open the base APK with its compatible split APKs in the same folder to include split resources. Icons that depend on split resources are read-only. You can export the layers, but you cannot repack a split APK set.

XML icons can use Android system colors and theme references such as `?attr/colorPrimary`. The editor checks the launcher activity or application theme, follows parent styles and applies the selected API and Day/Night configuration. For wallpaper-dependent colors it uses the [default Android palette](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/core/res/res/values/colors.xml). Device and manufacturer overrides are not part of the APK.

Select an icon size and choose **Icon > Resource diagnostics**, right-click the icon, or press **Ctrl+Shift+D** (**Cmd+Shift+D** on macOS). The report shows the original files from the base APK and splits, the competing resources, and why some were excluded. Among eligible alternatives the lowest score wins. Separate density variants are not competing files. Follow theme attributes through inherited styles to the final color or missing reference.

If no icon renders, open the same command from the **Icon** menu. **Copy report** copies the details, including local paths, to the clipboard. Review them before sharing.

## Preview masks and palettes

Use **View > Monochrome Palette** to follow the app theme, choose **Light** or **Dark**, or set custom colors. **View > Adaptive Icon Preview Shape** offers shapes such as **Teardrop**, **Hexagon** and **Octagon**. If the APK has no usable monochrome layer, the mask still works on the regular adaptive icon.

**Icon > Export Preview** saves a PNG with the current colors and mask, without the workspace grid. **Save Icon** and **Pack APK** ignore these preview settings.

In **View > Adaptive Icon Preview Shape**, choose **Import Mask...** for a transparent PNG, static SVG, Android XML or path text file. **Paste Android Path...** accepts a named 100 x 100 contour, for example `M50,0 L100,50 L50,100 L0,50 Z` for a diamond. The mask uses opacity, not color. The editor keeps a copy and remembers the selection. Choose **No Mask** to turn it off or **Remove Selected Mask...** to delete the saved copy.

## Export multiple icons

Use **Icon > Export All Icons** to select branches, calendar days, variants and densities from the current **Icons** tree, even in a read-only resource preview. Collapsed branches are included. Enable activities or disabled launcher icons in **View** first if you need those branches. The PNG count reflects your selection.

- **Original images** saves the current artwork, including edits, as in **Save Icon**. Monochrome layers are exported as transparent masks.
- **Previews** applies the selected adaptive mask and monochrome palette. Live clocks and calendars use one time and date for the whole batch. Legacy bitmaps remain unmasked.
- **Layers** saves full adaptive layers and can include their drawable XML.

By default, PNGs go into `<APK name>-icons` beside the APK. **Cancel** keeps completed PNGs. After a failed write, choose a writable folder and **Retry** to continue from that file.

Check **ZIP archive** to save the same selection in `<APK name>-icons.zip` instead. The editor uses `jar` from the JDK (`JAVA_HOME` or `PATH`). The archive contains the selected PNGs and any requested XML files. Its ZIP comment identifies the editor, version and GitHub repository. Cancelling or failing discards the incomplete archive; **Retry** restarts the batch.

Names include the launcher role, resource, variant, density and pixel dimensions, for example `app-launcher-adaptive-xxxhdpi-192x192-preview.png`. Duplicate PNG and ZIP names get suffixes such as `-2` or `-3`. **Open folder** shows the saved files or the folder containing the ZIP.

## Alternate and dynamic icons

Use **View > Show disabled launcher icons** to reveal seasonal and alternate icons declared with `android:enabled="false"` on launcher activities and aliases. This setting is independent of **Android Activities** and is off by default. Expand a component such as `LauncherNewYear` in **Icons**, select a size, then use **Save Icon** or **Replace Icon**. Editing the artwork does not enable the component or switch the default launcher.

For apps such as Google Calendar, **Icons > Dynamic** lists days 01 to 31. Today's icon is selected when available. Expand a day and select a density to export, replace or revert that day's artwork. The static launcher icon is listed separately. Matching standard and round calendars share a single branch.

For supported clock icons, clear **Current time** in **Icons** to set the hands manually. **Export Preview** saves the displayed time, palette and mask to PNG. **Save Icon** and **Pack APK** do not apply the preview time.

For compatible Samsung LiveIcon apps, **Current time** controls the hour and minute hands. Clear **Current date** to select a calendar date, including its weekday in the interface language. Samsung uses a template, not 31 editable icons. **Export Preview** saves the result. Replacing the static launcher artwork does not change Samsung's live layers.

Tooltips and logs identify supported live layers and possible launcher or theme overrides. For ColorOS, MIUI or incomplete templates, the editor keeps the artwork in the APK instead of guessing the launcher appearance.

## Review changes

Choose **File > Review Changes** (Ctrl+Shift+E on Windows and Linux, Cmd+Shift+E on macOS) or the button next to **Pack APK**. Only pending changes appear. The comparison starts with the APK you opened and resets after each successful pack. Cancelling or failing to pack keeps the changes in the list.

Select an icon to compare both versions side by side or drag the divider across them. For adaptive icons, switch between **Whole icon** and **Layer** and select a changed density. A monochrome edit shows the themed icon. Changed Legacy alternatives appear separately. Select a property or translation to see both full values.

Use the arrow at the end of a row to restore a single layer, bitmap, property or translation. A layer includes all densities using that XML. **Restore icon** restores the changed layers of the selected adaptive icon. Linked Legacy copies follow the color artwork, but independently edited copies stay intact. The Legacy row restores the listed bitmap changes separately.

The arrow on a group heading restores that group. **Restore all** covers the entire list. Restoring an icon, a group or the whole list requires confirmation. These commands return to the last successful pack, or the opened APK if you have not packed yet. **Revert Original** in the main window always uses the opened APK.

While the review is open, use **Undo** (Ctrl+Z) and **Redo** (Ctrl+Y or Ctrl+Shift+Z), even when the list is empty. On macOS use Cmd instead of Ctrl. **Close** keeps the result and ends this undo history. Choose **Pack APK** to select an output file, or pack directly from the main window.

## Pack the APK

After you choose a destination, **Pack APK** checks the tools required by your settings, signing files, SDK levels, working resources and write access to the temporary and output folders. Choose a destination outside the decoded project: the temporary project is removed when you close the APK. The check runs from the main window and from **Review Changes**. If there are no issues, packing continues without a prompt.

- **Fix before packing**: close the report, correct the listed issues and try again. For example, check the selected files in **Key Manager**, select **apksigner** in **Repacking** for target API 30 or higher, or check a conflicting file in the decoded project. A missing custom PEM or PK8 no longer falls back to the bundled file. The check verifies file availability, not passwords or the key alias. These are checked during signing.
- **Warnings**: review the affected icons, split APK limitations or manifest attributes. Choose **Pack APK** to continue or **Cancel** to keep editing. If Apktool identifies additional unsupported manifest attributes during the build, you can decline their removal and the editor rolls back that attempt.

When you lower **Minimum SDK** below 26, the editor checks for adaptive icons exposed to older Android versions. If it finds one, you can restore the previous minimum and continue, or cancel and keep editing. **Target SDK** and the preview's **Android API** selector do not change this minimum. Icons already restricted to API 26 or higher (for example, in `mipmap-anydpi-v26`) do not trigger this warning.

**Pack APK** replaces the destination only after the new APK is ready. When signing or alignment is enabled, the editor checks the final package with `apksigner verify` or `zipalign -c 4`, respectively. A failed check stops the save.

Cancelling or encountering an error leaves the previous APK intact and does not start a cloud upload. The editor restores the working files it changed for this attempt, including icon resources, launcher references, translated names, version and SDK settings, manifest attributes and old signature files. Your pending edits stay in the window. Resolve any conflicts with files changed outside the editor, then pack again without reopening the original APK.

## Configuration

To update the API list without rebuilding, edit [android-api.ini](../deploy/general/android-api.ini) in the same folder as `icon-size-presets.json`. Add one `API=version (codename)` entry (for example, `37=17 (Cinnamon Bun)`) under `[Android]` and restart the editor. Codenames are optional. The list is sorted by descending API level. If no valid entries are found, the editor uses the bundled defaults.

The `Icon size preset` list is loaded from the shared cross-platform [icon-size-presets.json](../deploy/general/icon-size-presets.json) file shipped with the application. Each active preset defines launcher sizes for the density buckets, density-aware TV banner sizes, optional hints, and an optional icon path relative to the shared application data directory.

Preset icons live next to that JSON file under `gfx/devices/`. Built-in Android presets remain available as a fallback when `icon-size-presets.json` is missing or invalid, and embedded icons are used if an external preset icon cannot be loaded. Retired BlackBerry and Kindle Fire presets are kept in the JSON `legacy` section but are not shown in the active preset list.

The editor supports PNG, ICO, GIF, JPG, BMP and WebP images. Switch the interface language in **Settings > Language**. Windows supports Light, Dark and System themes. Linux and macOS use native window controls.
