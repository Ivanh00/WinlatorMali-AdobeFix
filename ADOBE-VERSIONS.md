# Winlator Mali AdobeFix – versions and installation guide

A fork of Winlator Mali 1.2.1 (Bionic) adapted for **Adobe Photoshop CC 2015** and **Adobe Illustrator CC 2015**
on the **Samsung Galaxy Tab S11 Ultra** (MediaTek Dimensity / Mali GPU).

This document exists on all three branches. Each branch is one version:

| Version | Branch | Photoshop | Illustrator | For |
|---|---|---|---|---|
| 1 | [`bionic-mali-1.2`](https://github.com/Ivanh00/WinlatorMali-AdobeFix/tree/bionic-mali-1.2) | ✅ works | ❌ UI skewed, practically unusable | stable version for Photoshop |
| 2 | [`illustrator-fix`](https://github.com/Ivanh00/WinlatorMali-AdobeFix/tree/illustrator-fix) | ✅ works | ✅ works with `aifix` (manual install) | development version with diagnostic tools |
| 3 | [`adobefix-final`](https://github.com/Ivanh00/WinlatorMali-AdobeFix/tree/adobefix-final) | ✅ works | ✅ works with `aifix-install.exe` (one click) | **recommended** |

`aifix` (the Illustrator fix) is a separate Windows DLL installed **inside the container**. It does not depend on
the app version, so it can be added to version 1 as well.

---

## Version 1 – `bionic-mali-1.2` (Photoshop)

**What it contains**
- Fix for Winlator crashing when Adobe programs start: Wine creates a window 65535 pixels wide, which overflowed
  a 16-bit value and crashed the app (`capacity < 0`). Such windows are now clamped instead of crashing the app.
- Validation of X11 requests (window and pixmap sizes, GetImage) and an `AdobeFix` diagnostic log.
- Box64 preset *Adobe Compatibility* and the `adobefix` flavor (separate app `com.winlator.adobefix`).

**Photoshop CC 2015:** works.

**Illustrator CC 2015: does not work properly.** It starts, but the tools panel, the control bar, dialogs
(e.g. "What's New") and icons are **skewed diagonally**, and menus and tools often do not respond. This is how it
looks (captured inside Wine):

![Illustrator "What's New" – skewed](docs/images/illustrator-whats-new-skewed.png)

![Illustrator main window – skewed tools panel and control bar](docs/images/illustrator-main-window-skewed.png)

The cause is in Wine, not in Winlator (see [Technical cause](#technical-cause)); `aifix` fixes it
(versions 2 and 3).

---

## Version 2 – `illustrator-fix` (development)

Everything from version 1, plus:
- image drawing fixes in Winlator's X server (1-bit images, row length, clipping at the edges, ShmPutImage offset,
  GetImage; GC functions other than COPY no longer crash the app);
- diagnostic tools used to find the bug: the **Dump windows (debug)** menu item, `wincapture.exe`, a workflow
  for a patched `d2d1.dll`;
- `aifix` in its diagnostic variant: the fix works and **always** writes a log to `D:\aifix.log`.

Illustrator works with a manual `aifix` install – see [Manual aifix installation](#manual-aifix-installation).

---

## Version 3 – `adobefix-final` (recommended)

Everything from version 2, plus:
- **`aifix-install.exe`** – one-click install (and removal) of the Illustrator fix;
- `aifix` without diagnostics (log only with `AIFIX_LOG=1`);
- the diagnostic tools from version 2 removed;
- **a stable APK signing key**: every new APK from this branch installs over the previous one without losing
  containers (the key is stored in the repository's GitHub Secrets);
- a *Publish draft release* workflow that packages the APK and `aifix` into an (unpublished) GitHub release.

---

## Step 1 – Build the APK

1. On GitHub open **Actions** → **Build Winlator Mali APK** → **Run workflow**.
2. Choose the branch (version): `bionic-mali-1.2`, `illustrator-fix` or `adobefix-final`.
3. **Flavor:** `standard` (app `com.winlator.mali`, keeps existing containers when updating).
   `adobefix` is a separate app with its own containers.
4. **Build type:** `debug` or `release` (both work; on `adobefix-final` both are signed with the stable key).
5. When the build finishes (≈ 3 min), download `winlator-mali-standard-…` from **Artifacts** at the bottom of the
   build page. Artifacts are deleted after 14 days – keep a copy of the APK.

## Step 2 – Install the APK

> ⚠️ **APK signature.** Android only installs over an existing app when the APK is signed with the same key.
> Builds from the `bionic-mali-1.2` and `illustrator-fix` branches get a **random** key on every build, so they
> cannot be installed over each other ("App not installed").
> Uninstalling the app **deletes all containers** (including installed Adobe programs).
>
> Builds from `adobefix-final` have a **stable** key: the first time, the old version has to be uninstalled; after
> that every new build installs normally over the previous one.

1. Copy the APK to the tablet and open it (allow installs from unknown sources if Android asks).
2. If you get "App not installed", the signature differs (see the warning above).
3. On first start, wait until Winlator has unpacked its system files.

## Step 3 – Containers

Create a separate container for each program (**Containers → +**). Tested with:

| | Photoshop CC 2015 | Illustrator CC 2015 |
|---|---|---|
| Wine | `9.7-x86_64-2` (Box64) | `11.0-3-arm64ec` (FEXCore) |
| DX wrapper | `dxvk+vkd3d` | `wined3d` |
| Graphics driver | `wrapper` | `wrapper` |

Other Wine / DX wrapper combinations with `aifix` have not been tested (the skew appears in all of them and
`aifix` does not depend on them, so they should work).

Install the Adobe programs in the container as on Windows (run the installer from the container's **File Manager**).

## Step 4 – Photoshop

1. Start Photoshop.
2. The message *"Photoshop has encountered a problem with the display driver…"* is expected: Photoshop's graphics
   card test (`sniffer.exe`) does not work under Wine, so Photoshop runs without GPU acceleration. Click **OK**.
3. Message about *3D features and 512 MB of vRAM*: tick **Don't show again** → **OK**.
4. If *"The Libraries extension could not be loaded because it was not properly signed"* appears (optional):
   create a file `adobe-cep.reg` with the content below and import it in the container
   (`C:\windows\regedit.exe` → **Registry → Import**):
   ```
   Windows Registry Editor Version 5.00

   [HKEY_CURRENT_USER\Software\Adobe\CSXS.6]
   "PlayerDebugMode"="1"

   [HKEY_CURRENT_USER\Software\Adobe\CSXS.7]
   "PlayerDebugMode"="1"
   ```
5. If menus and icons do not respond right after start, a dialog is probably open behind the main window:
   press **Enter** or **Esc**, or start Photoshop again.

## Step 5 – Illustrator (aifix)

### One-click installation (version 3)

1. On GitHub: **Actions** → **Build aifix (Illustrator display fix)** → latest successful build on the
   `adobefix-final` branch → **Artifacts** → `aifix` (or from the draft release, if there is one).
2. Unzip it and copy **`aifix-install.exe`** to the tablet's **Download** folder (drive **D:** in Winlator).
3. Start the Illustrator container, open `D:\aifix-install.exe` in the **File Manager** and confirm with **OK**.
   The program finds `Illustrator.exe` under `C:\Program Files\Adobe\…`, copies `msimg32.dll` next to it and sets
   a *native* override for `msimg32` **for Illustrator.exe only**.
4. Start Illustrator – the tools panel, control bar and dialogs are displayed correctly.
5. Running `aifix-install.exe` again offers to **update** or **remove** the fix.

### Manual aifix installation

(Version 2, or if the installer cannot be used.)

1. Take `msimg32.dll` from the `aifix` artifact.
2. Copy it to
   `C:\Program Files\Adobe\Adobe Illustrator CC 2015\Support Files\Contents\Windows\` (next to `Illustrator.exe`).
3. Run `C:\windows\system32\winecfg.exe` → **Libraries** tab → type `msimg32` → **Add** →
   select it → **Edit** → **Native then Builtin** → **OK**.
4. Start Illustrator.

Removal: delete `msimg32.dll` from the Illustrator folder and `msimg32` from winecfg → Libraries.

### Notes for Illustrator

- Startup takes a long time (up to a few minutes); Wine waits for a WMI query meanwhile – wait before concluding it
  is stuck.
- Fix log (version 3): add the environment variable `AIFIX_LOG=1` in the container settings; the log is written to
  `D:\aifix.log`.
- **Do not** replace `gdiplus.dll` with Microsoft's version – Illustrator does not start with it.

---

## Technical cause

Illustrator draws its panels, control bar, dialogs and icons into its own buffers whose rows are padded to
16 bytes, and states that row length (`BITMAP.bmWidthBytes`, the stride passed to `GdipCreateBitmapFromScan0`).
Wine's `CreateBitmapIndirect` **ignores `bmWidthBytes`** and reads rows of exactly `width × 4` bytes, so for every
width that is not a multiple of 4 each row shifts by 1–3 pixels – hence the diagonal skew
([WineHQ bug 49100](https://bugs.winehq.org/show_bug.cgi?id=49100)).

`aifix` is a replacement `msimg32.dll`: only inside the `Illustrator.exe` process it redirects
`CreateBitmapIndirect`, `CreateBitmap`, `SetBitmapBits` and `GdipCreateBitmapFromScan0` of Adobe modules and
repacks a buffer to tightly packed rows when the caller stated a longer row length. Everything else passes through
unchanged. Source code: `tools/aifix/` (on the `illustrator-fix` and `adobefix-final` branches).
