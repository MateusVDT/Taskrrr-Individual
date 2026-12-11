#include "FileDialog.h"

#include "Lang.h"

#ifndef NOMINMAX
#define NOMINMAX   // evita as macros min/max do Windows (conflitam com std::min/std::max)
#endif
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <vector>

std::wstring PickSavePdfPath(const std::wstring& defaultName) {
    std::vector<wchar_t> file(MAX_PATH * 4, L'\0');
    lstrcpynW(file.data(), defaultName.c_str(), static_cast<int>(file.size()));

    const std::wstring title  = TrW("Exportar relatórios em PDF");
    const std::wstring filter = TrW("PDF (*.pdf)") + std::wstring(1, L'\0') + L"*.pdf" + std::wstring(1, L'\0') +
                                TrW("Todos os arquivos") + std::wstring(1, L'\0') + L"*.*" + std::wstring(2, L'\0');

    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner   = GetForegroundWindow();
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile   = file.data();
    ofn.nMaxFile    = static_cast<DWORD>(file.size());
    ofn.lpstrDefExt = L"pdf";
    ofn.lpstrTitle  = title.c_str();
    ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;

    if (!GetSaveFileNameW(&ofn)) return std::wstring();
    return std::wstring(file.data());
}

bool WriteBinaryFile(const std::wstring& path, const std::string& data) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    bool        ok      = true;
    std::size_t written = 0;
    while (written < data.size()) {
        const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(data.size() - written, 1u << 20));
        DWORD       n     = 0;
        if (!WriteFile(h, data.data() + written, chunk, &n, nullptr) || n == 0) {
            ok = false;
            break;
        }
        written += n;
    }
    CloseHandle(h);
    return ok;
}

void OpenWithShell(const std::wstring& path) {
    ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
