/*
 * aifix-install: installs or removes aifix (see aifix.c) in the Wine/Winlator container it is started from.
 *
 * Install: writes the embedded msimg32.dll next to every Illustrator.exe found under
 *          C:\Program Files\Adobe\ and sets a native override for msimg32 for Illustrator.exe only
 *          (HKCU\Software\Wine\AppDefaults\Illustrator.exe\DllOverrides).
 * Remove:  deletes those files and the override.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

#define TITLE L"aifix - Illustrator display fix"
#define OVERRIDE_KEY L"Software\\Wine\\AppDefaults\\Illustrator.exe\\DllOverrides"

static WCHAR found[16][MAX_PATH]; /* folders containing Illustrator.exe */
static int found_count;

static BOOL file_exists(const WCHAR *path)
{
    DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

static void add_if_illustrator(const WCHAR *folder)
{
    WCHAR exe[MAX_PATH];
    if (found_count >= 16) return;
    swprintf(exe, MAX_PATH, L"%ls\\Illustrator.exe", folder);
    if (file_exists(exe)) lstrcpynW(found[found_count++], folder, MAX_PATH);
}

static void find_illustrator(void)
{
    static const WCHAR *roots[] = {L"C:\\Program Files\\Adobe", L"C:\\Program Files (x86)\\Adobe"};
    WIN32_FIND_DATAW data;
    WCHAR pattern[MAX_PATH], folder[MAX_PATH];
    HANDLE find;
    int r;

    for (r = 0; r < 2; r++)
    {
        swprintf(pattern, MAX_PATH, L"%ls\\*", roots[r]);
        if ((find = FindFirstFileW(pattern, &data)) == INVALID_HANDLE_VALUE) continue;
        do
        {
            if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || data.cFileName[0] == L'.') continue;
            /* CC layout, then older layout */
            swprintf(folder, MAX_PATH, L"%ls\\%ls\\Support Files\\Contents\\Windows", roots[r], data.cFileName);
            add_if_illustrator(folder);
            swprintf(folder, MAX_PATH, L"%ls\\%ls", roots[r], data.cFileName);
            add_if_illustrator(folder);
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
}

static BOOL is_installed(void)
{
    WCHAR dll[MAX_PATH];
    int i;
    for (i = 0; i < found_count; i++)
    {
        swprintf(dll, MAX_PATH, L"%ls\\msimg32.dll", found[i]);
        if (file_exists(dll)) return TRUE;
    }
    return FALSE;
}

static BOOL write_dll(const WCHAR *path)
{
    HRSRC resource = FindResourceW(NULL, L"AIFIX_DLL", (LPCWSTR)RT_RCDATA);
    HGLOBAL loaded;
    const void *data;
    DWORD size, written = 0;
    HANDLE file;
    BOOL ok;

    if (!resource || !(loaded = LoadResource(NULL, resource)) || !(data = LockResource(loaded))) return FALSE;
    size = SizeofResource(NULL, resource);

    file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    ok = WriteFile(file, data, size, &written, NULL) && written == size;
    CloseHandle(file);
    return ok;
}

static BOOL set_override(BOOL enable)
{
    HKEY key;
    LONG status;

    if (enable)
    {
        static const WCHAR value[] = L"native,builtin";
        if (RegCreateKeyExW(HKEY_CURRENT_USER, OVERRIDE_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL))
            return FALSE;
        status = RegSetValueExW(key, L"msimg32", 0, REG_SZ, (const BYTE *)value, sizeof(value));
    }
    else
    {
        if (RegOpenKeyExW(HKEY_CURRENT_USER, OVERRIDE_KEY, 0, KEY_SET_VALUE, &key)) return TRUE;
        status = RegDeleteValueW(key, L"msimg32");
        if (status == ERROR_FILE_NOT_FOUND) status = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

static void install(void)
{
    WCHAR message[4096] = L"aifix was installed for:\n", dll[MAX_PATH];
    int i;

    for (i = 0; i < found_count; i++)
    {
        swprintf(dll, MAX_PATH, L"%ls\\msimg32.dll", found[i]);
        if (!write_dll(dll))
        {
            swprintf(message, ARRAYSIZE(message),
                     L"Could not write\n%ls\n\nClose Illustrator and run aifix-install.exe again.", dll);
            MessageBoxW(NULL, message, TITLE, MB_OK | MB_ICONERROR);
            return;
        }
        wcscat(message, L"\n");
        wcscat(message, found[i]);
    }
    if (!set_override(TRUE))
    {
        MessageBoxW(NULL, L"The files were copied, but the msimg32 override could not be set.\n"
                          L"Set it in winecfg -> Libraries: msimg32 = Native then Builtin.", TITLE, MB_OK | MB_ICONWARNING);
        return;
    }
    wcscat(message, L"\n\nStart Illustrator as usual. Run aifix-install.exe again to remove the fix.");
    MessageBoxW(NULL, message, TITLE, MB_OK | MB_ICONINFORMATION);
}

static void uninstall(void)
{
    WCHAR dll[MAX_PATH];
    int i;

    for (i = 0; i < found_count; i++)
    {
        swprintf(dll, MAX_PATH, L"%ls\\msimg32.dll", found[i]);
        if (file_exists(dll) && !DeleteFileW(dll))
        {
            WCHAR message[MAX_PATH + 128];
            swprintf(message, ARRAYSIZE(message), L"Could not delete\n%ls\n\nClose Illustrator and try again.", dll);
            MessageBoxW(NULL, message, TITLE, MB_OK | MB_ICONERROR);
            return;
        }
    }
    set_override(FALSE);
    MessageBoxW(NULL, L"aifix was removed. Illustrator runs without the fix again.", TITLE,
                MB_OK | MB_ICONINFORMATION);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev, LPWSTR cmdLine, int show)
{
    find_illustrator();
    if (!found_count)
    {
        MessageBoxW(NULL, L"Illustrator.exe was not found under C:\\Program Files\\Adobe.\n\n"
                          L"Run aifix-install.exe inside the container where Illustrator is installed.",
                    TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }

    if (is_installed())
    {
        int choice = MessageBoxW(NULL, L"aifix is already installed.\n\n"
                                       L"Yes: reinstall / update\nNo: remove aifix\nCancel: do nothing",
                                 TITLE, MB_YESNOCANCEL | MB_ICONQUESTION);
        if (choice == IDYES) install();
        else if (choice == IDNO) uninstall();
        return 0;
    }

    if (MessageBoxW(NULL, L"Install the Illustrator display fix (skewed tools panel, control bar and dialogs)?",
                    TITLE, MB_OKCANCEL | MB_ICONQUESTION) == IDOK)
        install();
    return 0;
}
