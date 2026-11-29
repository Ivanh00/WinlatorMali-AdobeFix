# aifix – Adobe Illustrator CC 2015 display fix for Wine / Winlator

Fixes the skewed (diagonally sheared) tools panel, control bar, "What's New" dialog and icons of
Adobe Illustrator CC 2015 under Wine ([WineHQ bug 49100](https://bugs.winehq.org/show_bug.cgi?id=49100)).

## Cause

Illustrator draws these parts into its own buffers whose rows are padded to 16 bytes and states that row
length (`BITMAP.bmWidthBytes`, the stride passed to `GdipCreateBitmapFromScan0`). Wine's
`CreateBitmapIndirect` ignores `bmWidthBytes` and reads rows of exactly `width * 4` bytes, so every image
whose width is not a multiple of 4 pixels drifts by 1–3 pixels per row.

## How it works

`msimg32.dll` is a drop-in replacement placed next to `Illustrator.exe` and loaded through a native
override that applies to Illustrator only. Inside `Illustrator.exe` it redirects `CreateBitmapIndirect`,
`CreateBitmap`, `SetBitmapBits` and `GdipCreateBitmapFromScan0` of Adobe modules and repacks a buffer to
tightly packed rows when its caller stated a longer row length. Everything else passes through unchanged.
In other programs it behaves like the normal `msimg32` (which Wine forwards to `gdi32`).

## Install

1. Copy `aifix-install.exe` to the tablet's Download folder (drive `D:` in Winlator).
2. In the Illustrator container, open `D:\aifix-install.exe` from the File Manager and confirm.
3. Start Illustrator as usual.

The installer copies `msimg32.dll` next to every `Illustrator.exe` under `C:\Program Files\Adobe` and sets
`HKCU\Software\Wine\AppDefaults\Illustrator.exe\DllOverrides\msimg32 = native,builtin`.

Run `aifix-install.exe` again to update or remove the fix. A global `msimg32` entry added manually in
winecfg → Libraries is no longer needed and can be removed.

## Log

Set the container environment variable `AIFIX_LOG=1` to write `D:\aifix.log`.
