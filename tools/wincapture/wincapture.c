/*
 * wincapture: saves every visible top-level window as BMP, as Wine holds it.
 *
 * For each window two images are written:
 *   *_surface.bmp  BitBlt from the window DC: the pixels Wine has in the window surface, i.e. exactly what
 *                  it sends to the X server (Winlator).
 *   *_print.bmp    PrintWindow: the application repaints itself into a fresh memory DC.
 * If *_surface.bmp is already skewed, the image is broken inside Wine/the application; if it is correct
 * while the screen shows it skewed, the problem is in Winlator.
 *
 * Usage: start wincapture.exe first, press OK, then start Illustrator. It captures all windows by itself
 * after 45, 90, 150 and 240 seconds, and 5 seconds after a "What's New" window appears; no switching needed.
 * Output goes to D:\wincapture_<time>\round_*\ (Winlator maps D: to Android storage), or C:\ when D: is
 * missing. done.txt is written when it has finished.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <wctype.h>

static WCHAR outDir[MAX_PATH];
static WCHAR roundDir[MAX_PATH];
static FILE *indexFile;
static int savedCount;

static void sanitize(WCHAR *s)
{
    for (; *s; s++)
        if (!iswalnum(*s) && *s != L'-' && *s != L'_') *s = L'_';
}

static BOOL saveBitmap(const WCHAR *path, HDC dc, HBITMAP bitmap, int width, int height)
{
    BITMAPINFOHEADER info = {0};
    BITMAPFILEHEADER file = {0};
    DWORD size = (DWORD)width * height * 4;
    void *bits;
    FILE *f;

    info.biSize = sizeof(info);
    info.biWidth = width;
    info.biHeight = height; /* bottom-up, as BMP files expect */
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biCompression = BI_RGB;

    if (!(bits = malloc(size))) return FALSE;
    if (!GetDIBits(dc, bitmap, 0, height, bits, (BITMAPINFO *)&info, DIB_RGB_COLORS))
    {
        free(bits);
        return FALSE;
    }
    info.biSizeImage = size;

    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + size;

    if (!(f = _wfopen(path, L"wb")))
    {
        free(bits);
        return FALSE;
    }
    fwrite(&file, sizeof(file), 1, f);
    fwrite(&info, sizeof(info), 1, f);
    fwrite(bits, size, 1, f);
    fclose(f);
    free(bits);
    return TRUE;
}

static BOOL capture(HWND hwnd, int width, int height, BOOL usePrintWindow, const WCHAR *path)
{
    HDC windowDc = GetWindowDC(hwnd);
    HDC memDc = CreateCompatibleDC(windowDc);
    HBITMAP bitmap = CreateCompatibleBitmap(windowDc, width, height);
    HGDIOBJ old = SelectObject(memDc, bitmap);
    BOOL ok;

    if (usePrintWindow) ok = PrintWindow(hwnd, memDc, 0);
    else ok = BitBlt(memDc, 0, 0, width, height, windowDc, 0, 0, SRCCOPY);

    SelectObject(memDc, old);
    if (ok) ok = saveBitmap(path, memDc, bitmap, width, height);

    DeleteObject(bitmap);
    DeleteDC(memDc);
    ReleaseDC(hwnd, windowDc);
    return ok;
}

static BOOL CALLBACK enumWindow(HWND hwnd, LPARAM param)
{
    WCHAR title[96] = L"", className[96] = L"", name[96], path[MAX_PATH];
    RECT rect;
    DWORD pid = 0;
    int width, height;
    BOOL okSurface, okPrint;

    if (!IsWindowVisible(hwnd)) return TRUE;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) return TRUE;
    GetWindowRect(hwnd, &rect);
    width = rect.right - rect.left;
    height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0 || width > 16384 || height > 16384) return TRUE;

    GetWindowTextW(hwnd, title, ARRAYSIZE(title));
    GetClassNameW(hwnd, className, ARRAYSIZE(className));
    lstrcpynW(name, title[0] ? title : className, 40);
    sanitize(name);

    swprintf(path, MAX_PATH, L"%ls\\%04d_%p_%dx%d_%ls_surface.bmp", roundDir, savedCount, hwnd, width, height, name);
    okSurface = capture(hwnd, width, height, FALSE, path);
    swprintf(path, MAX_PATH, L"%ls\\%04d_%p_%dx%d_%ls_print.bmp", roundDir, savedCount, hwnd, width, height, name);
    okPrint = capture(hwnd, width, height, TRUE, path);

    fwprintf(indexFile, L"%04d\thwnd=%p\tpid=%lu\trect=%ld,%ld %dx%d\twidth%%4=%d width%%16=%d\tsurface=%ls\tprint=%ls\tclass=%ls\ttitle=%ls\n",
             savedCount, hwnd, pid, rect.left, rect.top, width, height, width % 4, width % 16,
             okSurface ? L"ok" : L"FAILED", okPrint ? L"ok" : L"FAILED", className, title);
    savedCount++;
    return TRUE;
}

static BOOL CALLBACK findWhatsNew(HWND hwnd, LPARAM param)
{
    WCHAR title[96] = L"";
    if (!IsWindowVisible(hwnd)) return TRUE;
    GetWindowTextW(hwnd, title, ARRAYSIZE(title));
    if (wcsstr(title, L"What") && wcsstr(title, L"New"))
    {
        *(BOOL *)param = TRUE;
        return FALSE;
    }
    return TRUE;
}

static void captureRound(int number, const WCHAR *reason, DWORD elapsedMs)
{
    WCHAR indexPath[MAX_PATH];

    swprintf(roundDir, MAX_PATH, L"%ls\\round_%d_%ls_%lus", outDir, number, reason, (unsigned long)(elapsedMs / 1000));
    CreateDirectoryW(roundDir, NULL);
    swprintf(indexPath, MAX_PATH, L"%ls\\index.txt", roundDir);
    if (!(indexFile = _wfopen(indexPath, L"w, ccs=UTF-8"))) return;
    savedCount = 0;
    EnumWindows(enumWindow, 0);
    fclose(indexFile);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev, LPWSTR cmdLine, int show)
{
    static const DWORD schedule[] = {45000, 90000, 150000, 240000};
    SYSTEMTIME t;
    WCHAR path[MAX_PATH];
    const WCHAR *drive = GetDriveTypeW(L"D:\\") > DRIVE_NO_ROOT_DIR ? L"D:" : L"C:";
    DWORD start, elapsed, whatsNewSeenAt = 0;
    BOOL whatsNewCaptured = FALSE;
    unsigned int next = 0;
    int round = 1;
    FILE *f;

    GetLocalTime(&t);
    swprintf(outDir, MAX_PATH, L"%ls\\wincapture_%04d%02d%02d_%02d%02d%02d", drive,
             t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    if (!CreateDirectoryW(outDir, NULL))
    {
        MessageBoxW(NULL, L"Cannot create the output folder.", L"wincapture", MB_OK | MB_ICONERROR | MB_TOPMOST);
        return 1;
    }

    swprintf(path, MAX_PATH,
             L"Press OK and start Illustrator now.\n\nAll windows are saved automatically after 45, 90, 150 and 240 seconds "
             L"and 5 seconds after \"What's New\" appears.\n\nOutput: %ls", outDir);
    MessageBoxW(NULL, path, L"wincapture", MB_OK | MB_ICONINFORMATION | MB_TOPMOST);

    start = GetTickCount();
    while (next < ARRAYSIZE(schedule))
    {
        Sleep(1000);
        elapsed = GetTickCount() - start;

        if (!whatsNewCaptured)
        {
            BOOL found = FALSE;
            EnumWindows(findWhatsNew, (LPARAM)&found);
            if (found && !whatsNewSeenAt) whatsNewSeenAt = elapsed;
            if (whatsNewSeenAt && elapsed - whatsNewSeenAt >= 5000)
            {
                captureRound(round++, L"whatsnew", elapsed);
                whatsNewCaptured = TRUE;
            }
        }

        if (elapsed >= schedule[next])
        {
            captureRound(round++, L"timer", elapsed);
            next++;
        }
    }

    swprintf(path, MAX_PATH, L"%ls\\done.txt", outDir);
    if ((f = _wfopen(path, L"w")))
    {
        fprintf(f, "wincapture finished: %d rounds, What's New window %s.\n", round - 1,
                whatsNewCaptured ? "captured" : "not seen");
        fclose(f);
    }
    return 0;
}
