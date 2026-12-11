#include "TrayIcon.h"

namespace {

// Ícone pequeno do tamanho do sistema; LR_SHARED evita vazamento (sem DestroyIcon).
HICON LoadTrayIcon(HINSTANCE hInst, UINT id) {
    HICON icon = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(id), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON),
                                               GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    return icon;
}

} // namespace

bool TrayIcon::Init(HINSTANCE hInstance, HWND hwnd, UINT callbackMsg, const std::wstring& tip) {
    hInst_       = hInstance;
    hwnd_        = hwnd;
    callbackMsg_ = callbackMsg;
    tip_         = tip;

    HICON fallback = LoadTrayIcon(hInstance, IDI_APP);
    if (!fallback) fallback = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));  // IDI_APPLICATION
    for (int i = 0; i < TRAY_FRAME_COUNT; ++i) {
        HICON icon = LoadTrayIcon(hInstance, IDI_TRAY_BASE + static_cast<UINT>(i));
        frames_[i] = icon ? icon : fallback;
    }

    ZeroMemory(&nid_, sizeof nid_);
    nid_.cbSize           = sizeof nid_;
    nid_.hWnd             = hwnd_;
    nid_.uID              = 1;
    nid_.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid_.uCallbackMessage = callbackMsg_;
    nid_.hIcon            = frames_[0];
    lstrcpynW(nid_.szTip, tip_.c_str(), ARRAYSIZE(nid_.szTip));
    added_ = Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE;
    return added_;
}

void TrayIcon::Shutdown() {
    if (animating_ && hwnd_) KillTimer(hwnd_, kFrameTimerId);
    animating_ = false;
    step_      = 0;
    if (added_) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        added_ = false;
    }
    hwnd_ = nullptr;
}

void TrayIcon::Readd() {
    if (!hwnd_) return;   // o ícone anterior foi perdido com o Explorer: NIM_ADD sempre
    nid_.hIcon = frames_[current_];
    lstrcpynW(nid_.szTip, tip_.c_str(), ARRAYSIZE(nid_.szTip));
    added_ = Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE;
}

void TrayIcon::Push(int frame) {
    current_ = frame;
    if (!added_) return;
    nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid_.hIcon  = frames_[frame];
    lstrcpynW(nid_.szTip, tip_.c_str(), ARRAYSIZE(nid_.szTip));
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void TrayIcon::SetTip(const std::wstring& tip) {
    tip_ = tip;
    Push(current_);
}

void TrayIcon::PlayOnce() {
    if (!hwnd_) return;
    step_      = 0;
    animating_ = true;
    SetTimer(hwnd_, kFrameTimerId, kFrameMs, nullptr);
    ShowFrame(0);
}

void TrayIcon::Stop() {
    if (animating_ && hwnd_) KillTimer(hwnd_, kFrameTimerId);
    animating_ = false;
    step_      = 0;
    ShowFrame(0);
}

bool TrayIcon::HandleTimer(UINT_PTR id) {
    if (id != kFrameTimerId) return false;
    ++step_;
    if (step_ < TRAY_FRAME_COUNT) {
        ShowFrame(step_);
        return true;
    }
    // 24º quadro: volta ao repouso e encerra a animação.
    if (hwnd_) KillTimer(hwnd_, kFrameTimerId);
    animating_ = false;
    step_      = 0;
    ShowFrame(0);
    return true;
}
