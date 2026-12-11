#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <string>

#include "../res/resource.h"

// Ícone da bandeja com animação de TRAY_FRAME_COUNT quadros (res/tray/tray_XX.ico).
// Parado: quadro 0. PlayOnce() toca a animação uma vez, com um quadro a cada kFrameMs.
class TrayIcon {
public:
    static constexpr UINT_PTR kFrameTimerId = 0x7101;
    static constexpr UINT     kFrameMs      = 60;

    TrayIcon() = default;
    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    bool Init(HINSTANCE hInstance, HWND hwnd, UINT callbackMsg, const std::wstring& tip);
    void Shutdown();                    // idempotente
    void Readd();                       // após TaskbarCreated
    void SetTip(const std::wstring& tip);
    void PlayOnce();
    void Stop();
    bool HandleTimer(UINT_PTR id);      // true se o timer era o da animação
    bool Animating() const { return animating_; }

private:
    void Push(int frame);               // NIM_MODIFY com ícone e tooltip atuais
    void ShowFrame(int frame) { Push(frame); }

    HINSTANCE    hInst_      = nullptr;
    HWND         hwnd_       = nullptr;
    UINT         callbackMsg_ = 0;
    std::wstring tip_;
    NOTIFYICONDATAW nid_     = {};
    HICON        frames_[TRAY_FRAME_COUNT] = {};   // compartilhados (LR_SHARED): não destruir
    int          current_    = 0;
    int          step_       = 0;
    bool         added_      = false;
    bool         animating_  = false;
};
