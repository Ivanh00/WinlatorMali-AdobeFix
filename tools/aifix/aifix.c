/*
 * aifix: workaround for skewed UI images in Adobe Illustrator CC 2015 under Wine (WineHQ bug 49100).
 *
 * Illustrator draws its panels into its own buffers whose rows are padded to 16 bytes. It tells GDI+ the real
 * row length (GdipCreateBitmapFromScan0(width, height, stride, ...)) and in BITMAP.bmWidthBytes, but Wine's
 * CreateBitmapIndirect()/CreateBitmap()/SetBitmapBits() read rows of exactly width * 4 bytes for 32 bpp. For every
 * width that is not a multiple of 4 pixels each row drifts by 1-3 pixels: the tools panel, the control bar and
 * the "What's New" dialog come out skewed.
 *
 * This DLL is a drop-in msimg32.dll placed next to Illustrator.exe (with a native override for msimg32). Inside
 * Illustrator.exe it redirects those three imports of Adobe modules: it remembers the stride Illustrator declared
 * for each buffer and, when exactly that buffer is passed to CreateBitmap/SetBitmapBits, repacks it to tightly
 * packed rows first. Buffers whose stride was never declared are passed through unchanged. In any other process
 * it only provides the normal msimg32 functions.
 *
 * Log: D:\aifix.log (or C:\users\Public\aifix.log when there is no D: drive).
 */
#define PSAPI_VERSION 2
#include <windows.h>
#include <psapi.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

/* ---- msimg32 exports (Wine's msimg32 forwards all of them to gdi32 as well) ---- */

BOOL WINAPI proxy_AlphaBlend(HDC dst, int dx, int dy, int dw, int dh, HDC src, int sx, int sy, int sw, int sh,
                             BLENDFUNCTION blend)
{
    return GdiAlphaBlend(dst, dx, dy, dw, dh, src, sx, sy, sw, sh, blend);
}

BOOL WINAPI proxy_GradientFill(HDC hdc, PTRIVERTEX vertices, ULONG nvertices, PVOID mesh, ULONG nmesh, ULONG mode)
{
    return GdiGradientFill(hdc, vertices, nvertices, mesh, nmesh, mode);
}

BOOL WINAPI proxy_TransparentBlt(HDC dst, int dx, int dy, int dw, int dh, HDC src, int sx, int sy, int sw, int sh,
                                 UINT color)
{
    return GdiTransparentBlt(dst, dx, dy, dw, dh, src, sx, sy, sw, sh, color);
}

void WINAPI proxy_vSetDdrawflag(void)
{
}

BOOL WINAPI proxy_DllInitialize(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    return TRUE;
}

/* ---- logging ---- */

static FILE *log_file;
static LONG log_lines;
static CRITICAL_SECTION log_lock;

static void log_line(const char *format, ...)
{
    va_list args;
    if (!log_file || InterlockedIncrement(&log_lines) > 3000) return;
    EnterCriticalSection(&log_lock);
    va_start(args, format);
    vfprintf(log_file, format, args);
    va_end(args);
    fputc('\n', log_file);
    fflush(log_file);
    LeaveCriticalSection(&log_lock);
}

/* ---- buffers whose row length Illustrator declared to GDI+ ---- */

#define MAX_BUFFERS 1024

struct buffer_info
{
    const BYTE *scan0;
    int width, height, stride;
};

static struct buffer_info buffers[MAX_BUFFERS];
static int next_buffer;
static CRITICAL_SECTION buffer_lock;

static void remember_buffer(const BYTE *scan0, int width, int height, int stride)
{
    int i;
    EnterCriticalSection(&buffer_lock);
    for (i = 0; i < MAX_BUFFERS; i++)
    {
        if (buffers[i].scan0 == scan0)
        {
            buffers[i].width = width;
            buffers[i].height = height;
            buffers[i].stride = stride;
            LeaveCriticalSection(&buffer_lock);
            return;
        }
    }
    buffers[next_buffer].scan0 = scan0;
    buffers[next_buffer].width = width;
    buffers[next_buffer].height = height;
    buffers[next_buffer].stride = stride;
    next_buffer = (next_buffer + 1) % MAX_BUFFERS;
    LeaveCriticalSection(&buffer_lock);
}

/* Returns the declared stride of this exact buffer when it is wider than width * 4, otherwise 0. */
static int declared_stride(const void *bits, int width, int height)
{
    int i, stride = 0;
    EnterCriticalSection(&buffer_lock);
    for (i = 0; i < MAX_BUFFERS; i++)
    {
        if (buffers[i].scan0 == bits && buffers[i].width == width && buffers[i].height >= height &&
            buffers[i].stride > width * 4)
        {
            stride = buffers[i].stride;
            break;
        }
    }
    LeaveCriticalSection(&buffer_lock);
    return stride;
}

static BYTE *repack(const void *bits, int width, int height, int stride)
{
    size_t row = (size_t)width * 4;
    BYTE *tight = malloc(row * height);
    int y;
    if (!tight) return NULL;
    for (y = 0; y < height; y++) memcpy(tight + row * y, (const BYTE *)bits + (size_t)stride * y, row);
    return tight;
}

static const char *caller_name(void *address, char *buffer, DWORD size)
{
    HMODULE module = NULL;
    char *slash;
    buffer[0] = 0;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)address, &module) || !GetModuleFileNameA(module, buffer, size))
        return "?";
    slash = strrchr(buffer, '\\');
    return slash ? slash + 1 : buffer;
}

static LONG diag_scan0, diag_create, diag_setbits;

/* ---- hooks ---- */

typedef HBITMAP (WINAPI *CreateBitmap_fn)(int, int, UINT, UINT, const void *);
typedef LONG (WINAPI *SetBitmapBits_fn)(HBITMAP, DWORD, const void *);
typedef int (WINAPI *GdipCreateBitmapFromScan0_fn)(int, int, int, int, BYTE *, void **);

static CreateBitmap_fn real_CreateBitmap;
static SetBitmapBits_fn real_SetBitmapBits;
static GdipCreateBitmapFromScan0_fn real_GdipCreateBitmapFromScan0;
static LONG repacked_count;

static int WINAPI hook_GdipCreateBitmapFromScan0(int width, int height, int stride, int format, BYTE *scan0,
                                                 void **bitmap)
{
    if (!real_GdipCreateBitmapFromScan0)
        real_GdipCreateBitmapFromScan0 = (GdipCreateBitmapFromScan0_fn)GetProcAddress(
            LoadLibraryW(L"gdiplus.dll"), "GdipCreateBitmapFromScan0");

    /* PIXELFORMATBPP(format) == 32: remember buffers with padded rows */
    if (scan0 && width > 0 && height > 0 && ((format >> 8) & 0xff) == 32 && stride > width * 4)
    {
        char name[MAX_PATH];
        remember_buffer(scan0, width, height, stride);
        if (width >= 100 && InterlockedIncrement(&diag_scan0) <= 300)
            log_line("GdipCreateBitmapFromScan0 %dx%d stride %d fmt %#x scan0 %p from %s", width, height, stride,
                     format, scan0, caller_name(__builtin_return_address(0), name, sizeof(name)));
    }

    return real_GdipCreateBitmapFromScan0(width, height, stride, format, scan0, bitmap);
}

static HBITMAP WINAPI hook_CreateBitmap(int width, int height, UINT planes, UINT bpp, const void *bits)
{
    if (bits && bpp == 32 && planes == 1 && width > 0 && height > 0)
    {
        int stride = declared_stride(bits, width, height);
        if ((width & 3) && InterlockedIncrement(&diag_create) <= 300)
        {
            char name[MAX_PATH];
            log_line("CreateBitmap %dx%d bits %p from %s: declared stride %d", width, height, bits,
                     caller_name(__builtin_return_address(0), name, sizeof(name)), stride);
        }
        if (stride)
        {
            BYTE *tight = repack(bits, width, height, stride);
            if (tight)
            {
                HBITMAP result = real_CreateBitmap(width, height, planes, bpp, tight);
                free(tight);
                if (InterlockedIncrement(&repacked_count) <= 500)
                    log_line("CreateBitmap %dx%d: repacked rows %d -> %d bytes", width, height, stride, width * 4);
                return result;
            }
        }
    }
    return real_CreateBitmap(width, height, planes, bpp, bits);
}

static LONG WINAPI hook_SetBitmapBits(HBITMAP bitmap, DWORD count, const void *bits)
{
    BITMAP info;
    if (bits && GetObjectW(bitmap, sizeof(info), &info) == sizeof(info) && info.bmBitsPixel == 32 && info.bmPlanes == 1)
    {
        int stride = declared_stride(bits, info.bmWidth, info.bmHeight);
        if ((info.bmWidth & 3) && InterlockedIncrement(&diag_setbits) <= 300)
        {
            char name[MAX_PATH];
            log_line("SetBitmapBits %ldx%ld count %lu bits %p from %s: declared stride %d", info.bmWidth,
                     info.bmHeight, count, bits, caller_name(__builtin_return_address(0), name, sizeof(name)), stride);
        }
        if (stride)
        {
            BYTE *tight = repack(bits, info.bmWidth, info.bmHeight, stride);
            if (tight)
            {
                LONG result = real_SetBitmapBits(bitmap, (DWORD)info.bmWidth * 4 * info.bmHeight, tight);
                free(tight);
                if (InterlockedIncrement(&repacked_count) <= 500)
                    log_line("SetBitmapBits %ldx%ld: repacked rows %d -> %ld bytes", info.bmWidth, info.bmHeight,
                             stride, info.bmWidth * 4);
                return result;
            }
        }
    }
    return real_SetBitmapBits(bitmap, count, bits);
}

/* CreateBitmapIndirect: the BITMAP itself states the row length (bmWidthBytes). Wine's gdi32 ignores it and reads
 * rows of width * 4 bytes, so repack to that when the caller's rows are longer. */
typedef HBITMAP (WINAPI *CreateBitmapIndirect_fn)(const BITMAP *);
static CreateBitmapIndirect_fn real_CreateBitmapIndirect;
static LONG diag_indirect;

static HBITMAP WINAPI hook_CreateBitmapIndirect(const BITMAP *bm)
{
    if (bm && bm->bmBits && bm->bmBitsPixel == 32 && bm->bmPlanes == 1 && bm->bmWidth > 0 && bm->bmHeight > 0)
    {
        int width = bm->bmWidth, height = bm->bmHeight;
        int declared = declared_stride(bm->bmBits, width, height);
        int stride = bm->bmWidthBytes > width * 4 ? bm->bmWidthBytes : declared;

        if ((width & 3) && InterlockedIncrement(&diag_indirect) <= 300)
        {
            char name[MAX_PATH];
            log_line("CreateBitmapIndirect %dx%d widthBytes %d bits %p from %s: declared stride %d", width, height,
                     bm->bmWidthBytes, bm->bmBits, caller_name(__builtin_return_address(0), name, sizeof(name)),
                     declared);
        }
        if (stride > width * 4)
        {
            BYTE *tight = repack(bm->bmBits, width, height, stride);
            if (tight)
            {
                BITMAP copy = *bm;
                HBITMAP result;
                copy.bmWidthBytes = width * 4;
                copy.bmBits = tight;
                result = real_CreateBitmapIndirect(&copy);
                free(tight);
                if (InterlockedIncrement(&repacked_count) <= 500)
                    log_line("CreateBitmapIndirect %dx%d: repacked rows %d -> %d bytes", width, height, stride,
                             width * 4);
                return result;
            }
        }
    }
    return real_CreateBitmapIndirect(bm);
}

/* Diagnostics only: other ways a 32 bpp image with an odd width can reach GDI. */
typedef int (WINAPI *SetDIBits_fn)(HDC, HBITMAP, UINT, UINT, const void *, const BITMAPINFO *, UINT);
typedef int (WINAPI *StretchDIBits_fn)(HDC, int, int, int, int, int, int, int, int, const void *, const BITMAPINFO *,
                                       UINT, DWORD);
typedef int (WINAPI *SetDIBitsToDevice_fn)(HDC, int, int, DWORD, DWORD, int, int, UINT, UINT, const void *,
                                           const BITMAPINFO *, UINT);
typedef HBITMAP (WINAPI *CreateDIBitmap_fn)(HDC, const BITMAPINFOHEADER *, DWORD, const void *, const BITMAPINFO *,
                                            UINT);
static SetDIBits_fn real_SetDIBits;
static StretchDIBits_fn real_StretchDIBits;
static SetDIBitsToDevice_fn real_SetDIBitsToDevice;
static CreateDIBitmap_fn real_CreateDIBitmap;
static LONG diag_dib;

static void log_dib(const char *function, const void *bits, const BITMAPINFO *info, void *caller)
{
    if (bits && info && info->bmiHeader.biBitCount == 32 && (info->bmiHeader.biWidth & 3) &&
        InterlockedIncrement(&diag_dib) <= 300)
    {
        char name[MAX_PATH];
        log_line("%s %ldx%ld bits %p from %s: declared stride %d", function, info->bmiHeader.biWidth,
                 info->bmiHeader.biHeight, bits, caller_name(caller, name, sizeof(name)),
                 declared_stride(bits, info->bmiHeader.biWidth, labs(info->bmiHeader.biHeight)));
    }
}

static int WINAPI hook_SetDIBits(HDC hdc, HBITMAP bitmap, UINT start, UINT lines, const void *bits,
                                 const BITMAPINFO *info, UINT usage)
{
    log_dib("SetDIBits", bits, info, __builtin_return_address(0));
    return real_SetDIBits(hdc, bitmap, start, lines, bits, info, usage);
}

static int WINAPI hook_StretchDIBits(HDC hdc, int xd, int yd, int wd, int hd, int xs, int ys, int ws, int hs,
                                     const void *bits, const BITMAPINFO *info, UINT usage, DWORD rop)
{
    log_dib("StretchDIBits", bits, info, __builtin_return_address(0));
    return real_StretchDIBits(hdc, xd, yd, wd, hd, xs, ys, ws, hs, bits, info, usage, rop);
}

static int WINAPI hook_SetDIBitsToDevice(HDC hdc, int xd, int yd, DWORD w, DWORD h, int xs, int ys, UINT start,
                                         UINT lines, const void *bits, const BITMAPINFO *info, UINT usage)
{
    log_dib("SetDIBitsToDevice", bits, info, __builtin_return_address(0));
    return real_SetDIBitsToDevice(hdc, xd, yd, w, h, xs, ys, start, lines, bits, info, usage);
}

static HBITMAP WINAPI hook_CreateDIBitmap(HDC hdc, const BITMAPINFOHEADER *header, DWORD init, const void *bits,
                                          const BITMAPINFO *info, UINT usage)
{
    log_dib("CreateDIBitmap", bits, info, __builtin_return_address(0));
    return real_CreateDIBitmap(hdc, header, init, bits, info, usage);
}

static HMODULE self_module;

/* ---- import table patching of Adobe modules ---- */

static void *replacement_for(const char *dll, const char *name)
{
    if (!_stricmp(dll, "gdi32.dll") || !_stricmp(dll, "gdi32"))
    {
        if (!strcmp(name, "CreateBitmap")) return (void *)hook_CreateBitmap;
        if (!strcmp(name, "SetBitmapBits")) return (void *)hook_SetBitmapBits;
        if (!strcmp(name, "CreateBitmapIndirect")) return (void *)hook_CreateBitmapIndirect;
        if (!strcmp(name, "SetDIBits")) return (void *)hook_SetDIBits;
        if (!strcmp(name, "StretchDIBits")) return (void *)hook_StretchDIBits;
        if (!strcmp(name, "SetDIBitsToDevice")) return (void *)hook_SetDIBitsToDevice;
        if (!strcmp(name, "CreateDIBitmap")) return (void *)hook_CreateDIBitmap;
    }
    else if (!_stricmp(dll, "gdiplus.dll") || !_stricmp(dll, "gdiplus"))
    {
        if (!strcmp(name, "GdipCreateBitmapFromScan0")) return (void *)hook_GdipCreateBitmapFromScan0;
    }
    return NULL;
}

static int patch_thunks(BYTE *base, const char *dll, IMAGE_THUNK_DATA *names, IMAGE_THUNK_DATA *slots)
{
    int patched = 0;
    for (; names->u1.AddressOfData; names++, slots++)
    {
        IMAGE_IMPORT_BY_NAME *import;
        void *replacement;
        DWORD old;

        if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
        import = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
        if (!(replacement = replacement_for(dll, (const char *)import->Name))) continue;
        if (slots->u1.Function == (ULONG_PTR)replacement) continue;

        if (VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), PAGE_EXECUTE_READWRITE, &old))
        {
            slots->u1.Function = (ULONG_PTR)replacement;
            VirtualProtect(&slots->u1.Function, sizeof(slots->u1.Function), old, &old);
            log_line("  %s!%s", dll, (const char *)import->Name);
            patched++;
        }
    }
    return patched;
}

static int patch_module(HMODULE module)
{
    BYTE *base = (BYTE *)module;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *nt;
    IMAGE_DATA_DIRECTORY *dir;
    int patched = 0;

    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return 0;

    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir->VirtualAddress && dir->Size)
    {
        IMAGE_IMPORT_DESCRIPTOR *desc = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress);
        for (; desc->Name; desc++)
        {
            if (!desc->OriginalFirstThunk || !desc->FirstThunk) continue;
            patched += patch_thunks(base, (const char *)(base + desc->Name),
                                    (IMAGE_THUNK_DATA *)(base + desc->OriginalFirstThunk),
                                    (IMAGE_THUNK_DATA *)(base + desc->FirstThunk));
        }
    }

    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
    if (dir->VirtualAddress && dir->Size)
    {
        IMAGE_DELAYLOAD_DESCRIPTOR *desc = (IMAGE_DELAYLOAD_DESCRIPTOR *)(base + dir->VirtualAddress);
        for (; desc->DllNameRVA; desc++)
        {
            if (!desc->Attributes.RvaBased || !desc->ImportNameTableRVA || !desc->ImportAddressTableRVA) continue;
            patched += patch_thunks(base, (const char *)(base + desc->DllNameRVA),
                                    (IMAGE_THUNK_DATA *)(base + desc->ImportNameTableRVA),
                                    (IMAGE_THUNK_DATA *)(base + desc->ImportAddressTableRVA));
        }
    }
    return patched;
}

static BOOL is_adobe_module(HMODULE module)
{
    WCHAR path[MAX_PATH];
    WCHAR *p;
    if (module == self_module) return FALSE; /* never patch ourselves */
    if (module == GetModuleHandleW(NULL)) return TRUE;
    if (!GetModuleFileNameW(module, path, MAX_PATH)) return FALSE;
    for (p = path; *p; p++) *p = towlower(*p);
    return wcsstr(path, L"\\adobe\\") != NULL;
}

static void scan_modules(void)
{
    HMODULE modules[1024];
    DWORD needed = 0, i, count;

    if (!EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &needed)) return;
    count = needed / sizeof(HMODULE);
    if (count > 1024) count = 1024;

    for (i = 0; i < count; i++)
    {
        int patched;
        if (!is_adobe_module(modules[i])) continue;
        if ((patched = patch_module(modules[i])))
        {
            char name[MAX_PATH];
            GetModuleFileNameA(modules[i], name, MAX_PATH);
            log_line("patched %d import(s) in %s", patched, name);
        }
    }
}

static DWORD WINAPI scanner_thread(void *arg)
{
    DWORD start = GetTickCount();
    HMODULE gdiplus = LoadLibraryW(L"gdiplus.dll");

    if (gdiplus && !real_GdipCreateBitmapFromScan0)
        real_GdipCreateBitmapFromScan0 =
            (GdipCreateBitmapFromScan0_fn)GetProcAddress(gdiplus, "GdipCreateBitmapFromScan0");

    /* Adobe loads many modules later; keep patching new ones for a while. */
    while (GetTickCount() - start < 10 * 60 * 1000)
    {
        scan_modules();
        Sleep(GetTickCount() - start < 60 * 1000 ? 200 : 2000);
    }
    log_line("scanner finished, %ld buffer(s) repacked", repacked_count);
    return 0;
}

static BOOL is_illustrator(void)
{
    WCHAR path[MAX_PATH];
    WCHAR *p, *name;
    if (!GetModuleFileNameW(NULL, path, MAX_PATH)) return FALSE;
    for (p = path; *p; p++) *p = towlower(*p);
    name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    return !wcscmp(name, L"illustrator.exe");
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(instance);
    if (!is_illustrator()) return TRUE;
    self_module = instance;

    InitializeCriticalSection(&log_lock);
    InitializeCriticalSection(&buffer_lock);

    log_file = _wfopen(GetDriveTypeW(L"D:\\") > DRIVE_NO_ROOT_DIR ? L"D:\\aifix.log" : L"C:\\users\\Public\\aifix.log", L"w");
    log_line("aifix active in Illustrator.exe (pid %lu)", GetCurrentProcessId());

    real_CreateBitmap = (CreateBitmap_fn)GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "CreateBitmap");
    real_SetBitmapBits = (SetBitmapBits_fn)GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "SetBitmapBits");
    {
        HMODULE gdi32 = GetModuleHandleW(L"gdi32.dll");
        real_CreateBitmapIndirect = (CreateBitmapIndirect_fn)GetProcAddress(gdi32, "CreateBitmapIndirect");
        real_SetDIBits = (SetDIBits_fn)GetProcAddress(gdi32, "SetDIBits");
        real_StretchDIBits = (StretchDIBits_fn)GetProcAddress(gdi32, "StretchDIBits");
        real_SetDIBitsToDevice = (SetDIBitsToDevice_fn)GetProcAddress(gdi32, "SetDIBitsToDevice");
        real_CreateDIBitmap = (CreateDIBitmap_fn)GetProcAddress(gdi32, "CreateDIBitmap");
    }
    if (!real_CreateBitmap || !real_SetBitmapBits || !real_CreateBitmapIndirect || !real_SetDIBits ||
        !real_StretchDIBits || !real_SetDIBitsToDevice || !real_CreateDIBitmap)
    {
        log_line("gdi32 functions not found, aifix disabled");
        return TRUE;
    }

    /* The thread starts once the loader lock is released, i.e. after all static imports are bound. */
    CloseHandle(CreateThread(NULL, 0, scanner_thread, NULL, 0, NULL));
    return TRUE;
}
