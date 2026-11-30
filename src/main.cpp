#ifndef NOMINMAX
#define NOMINMAX   // evita as macros min/max do Windows (conflitam com std::min/std::max)
#endif
#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <dxgi.h>

#include <ctime>
#include <functional>
#include <string>
#include <vector>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include "Config.h"
#include "Lang.h"
#include "Database.h"
#include "Form.h"
#include "Manager.h"
#include "TaskCache.h"
#include "Themes.h"
#include "TrayIcon.h"
#include "TrayStatus.h"
#include "Validation.h"
#include "../res/resource.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam,
                                                             LPARAM lParam);

#ifndef DXGI_MWA_NO_ALT_ENTER
#define DXGI_MWA_NO_ALT_ENTER (1 << 1)
#endif

namespace {

const wchar_t kWndClass[]     = L"RegistroHorasWnd";
const wchar_t kAppTitle[]     = L"Taskrrr Individual";
const UINT    WM_TRAYICON     = WM_APP + 1;
const UINT    WM_SHOWAPP      = WM_APP + 2;
const UINT_PTR kTrayTickTimer = 0x7102;   // atualiza tooltip e anima enquanto há cronômetro
const UINT     kTrayTickMs    = 10000;

// Cada janela do Windows tem swap chain e contexto ImGui próprios; o
// dispositivo Direct3D é compartilhado.
struct GfxWindow {
    HWND                    hwnd      = nullptr;
    IDXGISwapChain*         swapChain = nullptr;
    ID3D11RenderTargetView* rtv       = nullptr;
    ImGuiContext*           ctx       = nullptr;
    bool                    winInit   = false;
    bool                    dxInit    = false;
    bool                    ready     = false;
    bool                    visible   = false;
    UINT                    resizeW   = 0;
    UINT                    resizeH   = 0;
    int                     minW      = 0;
    int                     minH      = 0;
    unsigned                themeRev  = 0;   // revisão do tema aplicada a esta janela
    std::function<void()>   draw;
};

ID3D11Device*        g_device  = nullptr;
ID3D11DeviceContext* g_context = nullptr;

AppConfig*      g_cfg = nullptr;
GfxWindow       g_main;
GfxWindow       g_manager;
UINT            g_taskbarCreated       = 0;
TrayIcon       g_tray;
TrayStatus     g_trayStatus;
unsigned       g_trayVersion          = ~0u;   // força a 1ª sincronização
bool            g_openManagerRequested = false;
bool            g_quitRequested        = false;

// ---------------------------------------------------------------- Direct3D 11

bool InitDevice() {
    const D3D_FEATURE_LEVEL levels[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_10_0;

    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2,
                                   D3D11_SDK_VERSION, &g_device, &got, &g_context);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2,
                               D3D11_SDK_VERSION, &g_device, &got, &g_context);
    }
    return SUCCEEDED(hr);
}

void ShutdownDevice() {
    if (g_context) { g_context->Release(); g_context = nullptr; }
    if (g_device)  { g_device->Release();  g_device = nullptr; }
}

bool CreateRtv(GfxWindow& w) {
    ID3D11Texture2D* backBuffer = nullptr;
    if (FAILED(w.swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer))) || !backBuffer) return false;
    const HRESULT hr = g_device->CreateRenderTargetView(backBuffer, nullptr, &w.rtv);
    backBuffer->Release();
    return SUCCEEDED(hr);
}

void ReleaseRtv(GfxWindow& w) {
    if (w.rtv) { w.rtv->Release(); w.rtv = nullptr; }
}

bool CreateSwapChain(GfxWindow& w) {
    IDXGIDevice*  dxgiDevice = nullptr;
    IDXGIAdapter* adapter    = nullptr;
    IDXGIFactory* factory    = nullptr;

    HRESULT hr = g_device->QueryInterface(IID_PPV_ARGS(&dxgiDevice));
    if (SUCCEEDED(hr)) hr = dxgiDevice->GetAdapter(&adapter);
    if (SUCCEEDED(hr)) hr = adapter->GetParent(IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr)) {
        DXGI_SWAP_CHAIN_DESC sd = {};
        sd.BufferCount                        = 2;
        sd.BufferDesc.Width                   = 0;
        sd.BufferDesc.Height                  = 0;
        sd.BufferDesc.Format                  = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferDesc.RefreshRate.Numerator   = 60;
        sd.BufferDesc.RefreshRate.Denominator = 1;
        sd.BufferUsage                        = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow                       = w.hwnd;
        sd.SampleDesc.Count                   = 1;
        sd.SampleDesc.Quality                 = 0;
        sd.Windowed                           = TRUE;
        sd.SwapEffect                         = DXGI_SWAP_EFFECT_DISCARD;

        hr = factory->CreateSwapChain(g_device, &sd, &w.swapChain);
        if (SUCCEEDED(hr)) factory->MakeWindowAssociation(w.hwnd, DXGI_MWA_NO_ALT_ENTER);
    }

    if (factory)    factory->Release();
    if (adapter)    adapter->Release();
    if (dxgiDevice) dxgiDevice->Release();
    return SUCCEEDED(hr) && w.swapChain != nullptr;
}

// Aplica um redimensionamento pendente. false = recriar o dispositivo.
bool ApplyResize(GfxWindow& w) {
    if (w.resizeW == 0 || w.resizeH == 0) return true;
    const UINT rw = w.resizeW;
    const UINT rh = w.resizeH;
    w.resizeW = 0;
    w.resizeH = 0;

    g_context->OMSetRenderTargets(0, nullptr, nullptr);
    ReleaseRtv(w);
    if (FAILED(w.swapChain->ResizeBuffers(0, rw, rh, DXGI_FORMAT_UNKNOWN, 0))) return false;
    return CreateRtv(w);
}

// ---------------------------------------------------------------- ImGui

void LoadFont(ImGuiIO& io) {
    wchar_t    winDir[MAX_PATH] = {};
    const UINT n = GetWindowsDirectoryW(winDir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    const std::wstring path = std::wstring(winDir) + L"\\Fonts\\segoeui.ttf";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    io.Fonts->AddFontFromFileTTF(WideToUtf8(path).c_str(), 18.0f);
}

void ShutdownWindowGfx(GfxWindow& w) {
    w.ready   = false;
    w.winInit = false;   // o WndProc deixa de encaminhar mensagens ao ImGui
    if (w.ctx) {
        ImGui::SetCurrentContext(w.ctx);
        if (w.dxInit) ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(w.ctx);
        ImGui::SetCurrentContext(nullptr);
        w.ctx = nullptr;
    }
    w.dxInit = false;
    ReleaseRtv(w);
    if (w.swapChain) { w.swapChain->Release(); w.swapChain = nullptr; }
}

bool InitWindowGfx(GfxWindow& w) {
    if (!CreateSwapChain(w) || !CreateRtv(w)) {
        ShutdownWindowGfx(w);
        return false;
    }

    w.ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(w.ctx);
    IMGUI_CHECKVERSION();

    ImGuiIO& io    = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;

    ApplyTheme(g_cfg ? g_cfg->theme : std::string("padrao"));
    w.themeRev = g_cfg ? g_cfg->themeRevision : 0;
    LoadFont(io);

    if (!ImGui_ImplWin32_Init(w.hwnd)) {
        ImGui::DestroyContext(w.ctx);
        ImGui::SetCurrentContext(nullptr);
        w.ctx = nullptr;
        ShutdownWindowGfx(w);
        return false;
    }
    if (!ImGui_ImplDX11_Init(g_device, g_context)) {
        ShutdownWindowGfx(w);   // encerra o backend Win32 e destrói o contexto
        return false;
    }

    w.dxInit  = true;
    w.winInit = true;
    w.ready   = true;
    w.resizeW = 0;
    w.resizeH = 0;
    return true;
}

bool RecoverGraphics() {
    ShutdownWindowGfx(g_main);
    ShutdownWindowGfx(g_manager);
    ShutdownDevice();
    return InitDevice() && InitWindowGfx(g_main) && InitWindowGfx(g_manager);
}

// false = dispositivo gráfico perdido.
bool RenderWindow(GfxWindow& w, bool vsync) {
    ImGui::SetCurrentContext(w.ctx);
    if (!ApplyResize(w)) return false;

    if (g_cfg && w.themeRev != g_cfg->themeRevision) {   // tema trocado em Configurações
        ApplyTheme(g_cfg->theme);
        w.themeRev = g_cfg->themeRevision;
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (w.draw) w.draw();
    ImGui::Render();

    const float clear[4] = { 0.09f, 0.09f, 0.11f, 1.0f };
    g_context->OMSetRenderTargets(1, &w.rtv, nullptr);
    g_context->ClearRenderTargetView(w.rtv, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    const HRESULT hr = w.swapChain->Present(vsync ? 1 : 0, 0);
    if (hr == DXGI_STATUS_OCCLUDED) {
        Sleep(20);
    } else if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- Bandeja

HICON LoadAppIcon(HINSTANCE hInst, UINT id, int cx, int cy) {
    HICON icon = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(id), IMAGE_ICON, cx, cy, LR_SHARED));
    return icon ? icon : LoadIconW(nullptr, MAKEINTRESOURCEW(32512));   // IDI_APPLICATION
}

std::wstring TrayTip() {
    return Utf8ToWide(TrayTooltipText(g_trayStatus, std::time(nullptr)));
}

// Lê os cronômetros só quando o banco mudou e ajusta ícone, animação e tooltip.
void SyncTray(Database& db, const AppConfig& cfg) {
    if (db.Version() == g_trayVersion) return;
    std::vector<TimerRow> timers;
    if (!db.ListTimers(timers)) return;
    g_trayVersion = db.Version();

    const bool wasRunning = g_trayStatus.running;
    g_trayStatus = ComputeTrayStatus(timers, cfg.pessoaId);
    if (g_trayStatus.running && !wasRunning) {
        SetTimer(g_main.hwnd, kTrayTickTimer, kTrayTickMs, nullptr);
        g_tray.PlayOnce();                  // feedback imediato ao iniciar
    } else if (!g_trayStatus.running && wasRunning) {
        KillTimer(g_main.hwnd, kTrayTickTimer);
        g_tray.Stop();
    }
    g_tray.SetTip(TrayTip());
}

void HideWindowToTray(GfxWindow& w) {
    w.visible = false;
    ShowWindow(w.hwnd, SW_HIDE);
}

// Posiciona a janela no canto inferior direito da área útil do monitor sob o cursor
// (a área útil exclui a barra de tarefas).
void AnchorBottomRight(HWND hwnd) {
    POINT pt = {};
    GetCursorPos(&pt);
    HMONITOR monitor = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);

    MONITORINFO mi = {};
    mi.cbSize = sizeof mi;
    RECT wr = {};
    if (!GetMonitorInfoW(monitor, &mi) || !GetWindowRect(hwnd, &wr)) return;

    const int width  = wr.right - wr.left;
    const int height = wr.bottom - wr.top;
    int x = mi.rcWork.right - width;
    int y = mi.rcWork.bottom - height;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (y < mi.rcWork.top)  y = mi.rcWork.top;
    SetWindowPos(hwnd, HWND_TOP, x, y, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
}

void ShowWindowFromTray(GfxWindow& w, bool anchorBottomRight = false) {
    if (!w.hwnd) return;
    w.visible = true;
    if (IsIconic(w.hwnd)) ShowWindow(w.hwnd, SW_RESTORE);
    if (anchorBottomRight) AnchorBottomRight(w.hwnd);
    else                   ShowWindow(w.hwnd, SW_SHOW);
    SetForegroundWindow(w.hwnd);
}

// ---------------------------------------------------------------- Janelas

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        const CREATESTRUCTW* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }

    GfxWindow* w = reinterpret_cast<GfxWindow*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));

    if (w && w->winInit && w->ctx) {
        // Mensagens podem chegar durante um quadro de outra janela: restaura o contexto.
        ImGuiContext* prev = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(w->ctx);
        const LRESULT handled = ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
        ImGui::SetCurrentContext(prev);
        if (handled) return TRUE;
    }

    if (g_taskbarCreated != 0 && msg == g_taskbarCreated) {
        g_tray.Readd();
        return 0;
    }

    switch (msg) {
    case WM_SIZE:
        if (w) {
            if (wParam == SIZE_MINIMIZED) {
                HideWindowToTray(*w);
                return 0;
            }
            w->resizeW = LOWORD(lParam);
            w->resizeH = HIWORD(lParam);
        }
        break;
    case WM_GETMINMAXINFO:
        if (w && w->minW > 0) {
            MINMAXINFO* mmi        = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x  = w->minW;
            mmi->ptMinTrackSize.y  = w->minH;
            return 0;
        }
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_KEYMENU) return 0;
        if ((wParam & 0xFFF0) == SC_MINIMIZE && w) {
            HideWindowToTray(*w);
            return 0;
        }
        break;
    case WM_CLOSE:
        if (w) {
            HideWindowToTray(*w);
            return 0;
        }
        break;
    case WM_TRAYICON:
        // Botão direito (ou esquerdo) no ícone: abre a janela no canto inferior direito.
        if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_LBUTTONUP) {
            ShowWindowFromTray(g_main, true);
        }
        return 0;
    case WM_SHOWAPP:
        ShowWindowFromTray(g_main, true);
        return 0;
    case WM_TIMER:
        if (g_tray.HandleTimer(wParam)) return 0;
        if (wParam == kTrayTickTimer) {
            if (g_trayStatus.running) {
                g_tray.PlayOnce();
                g_tray.SetTip(TrayTip());
            } else {
                KillTimer(hWnd, kTrayTickTimer);
            }
            return 0;
        }
        break;
    case WM_DESTROY:
        if (w == &g_main) {
            g_main.visible    = false;
            g_manager.visible = false;
            KillTimer(hWnd, kTrayTickTimer);
            g_tray.Shutdown();
            if (g_manager.hwnd && IsWindow(g_manager.hwnd)) DestroyWindow(g_manager.hwnd);
            PostQuitMessage(0);
        }
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

HWND CreateAppWindow(HINSTANCE hInst, GfxWindow& w, const wchar_t* title, DWORD style, int clientW,
                     int clientH) {
    RECT rc = { 0, 0, clientW, clientH };
    AdjustWindowRect(&rc, style, FALSE);
    return CreateWindowExW(0, kWndClass, title, style, CW_USEDEFAULT, CW_USEDEFAULT,
                           rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, hInst, &w);
}

} // namespace

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\RegistroHoras_SingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(kWndClass, nullptr);
        if (other) PostMessageW(other, WM_SHOWAPP, 0, 0);
        CloseHandle(mutex);
        return 0;
    }

    AppConfig cfg;
    g_cfg = &cfg;
    if (!LoadConfig(cfg)) {
        MessageBoxW(nullptr, TrW("Não foi possível localizar a pasta do executável.").c_str(), kAppTitle,
                    MB_OK | MB_ICONERROR);
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    const std::wstring langDir = cfg.iniPath.substr(0, cfg.iniPath.find_last_of(L"\\/")) + L"\\lang";
    Lang::Load(langDir, Lang::Resolve(cfg.language));
    const std::wstring managerTitle = std::wstring(kAppTitle) + L" - " + TrW("Gerenciador");

    Database db;
    db.Open(WideToUtf8(cfg.dbPath));   // falha é exibida nas telas
    TaskCache tasks(db);
    HoursForm form(db, cfg, tasks,
                   FormActions{ [] { g_openManagerRequested = true; }, [] { g_quitRequested = true; } });
    Manager   manager(db, tasks, cfg);

    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    auto cleanupAndFail = [&](const wchar_t* text) -> int {
        MessageBoxW(nullptr, text, kAppTitle, MB_OK | MB_ICONERROR);
        g_main.draw    = nullptr;
        g_manager.draw = nullptr;
        ShutdownWindowGfx(g_main);
        ShutdownWindowGfx(g_manager);
        ShutdownDevice();
        if (g_main.hwnd) KillTimer(g_main.hwnd, kTrayTickTimer);
        g_tray.Shutdown();
        if (g_manager.hwnd && IsWindow(g_manager.hwnd)) DestroyWindow(g_manager.hwnd);
        if (g_main.hwnd && IsWindow(g_main.hwnd)) DestroyWindow(g_main.hwnd);
        UnregisterClassW(kWndClass, hInstance);
        if (mutex) CloseHandle(mutex);
        return 1;
    };

    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof wc;
    wc.style         = CS_CLASSDC;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW
    wc.hIcon         = LoadAppIcon(hInstance, IDI_APP, GetSystemMetrics(SM_CXICON),
                                   GetSystemMetrics(SM_CYICON));
    wc.hIconSm       = LoadAppIcon(hInstance, IDI_FAVICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON));
    wc.lpszClassName = kWndClass;
    if (!RegisterClassExW(&wc)) return cleanupAndFail(TrW("Falha ao registrar a janela.").c_str());

    g_main.hwnd    = CreateAppWindow(hInstance, g_main, kAppTitle,
                                     WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                                     cfg.windowWidth, cfg.windowHeight);
    g_manager.hwnd = CreateAppWindow(hInstance, g_manager, managerTitle.c_str(), WS_OVERLAPPEDWINDOW,
                                     cfg.managerWidth, cfg.managerHeight);
    if (!g_main.hwnd || !g_manager.hwnd) return cleanupAndFail(TrW("Falha ao criar as janelas.").c_str());
    g_manager.minW = 760;
    g_manager.minH = 460;

    g_main.draw    = [&form]() { form.Draw(); };
    g_manager.draw = [&manager]() { manager.Draw(); };

    if (!InitDevice() || !InitWindowGfx(g_main) || !InitWindowGfx(g_manager)) {
        return cleanupAndFail(TrW("Falha ao inicializar o Direct3D 11.").c_str());
    }

    g_tray.Init(hInstance, g_main.hwnd, WM_TRAYICON, TrayTip());
    if (!cfg.startHidden) ShowWindowFromTray(g_main, true);

    GfxWindow* const windows[2] = { &g_main, &g_manager };

    bool running = true;
    while (running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;

        SyncTray(db, cfg);

        if (g_quitRequested) {
            g_quitRequested = false;
            DestroyWindow(g_main.hwnd);   // WM_DESTROY encerra o laço
            continue;
        }

        if (g_openManagerRequested) {
            g_openManagerRequested = false;
            ShowWindowFromTray(g_manager);
        }

        bool anyRendered = false;
        bool lost        = false;
        int  order       = 0;
        for (GfxWindow* w : windows) {
            if (!w->ready || !w->visible) continue;
            anyRendered = true;
            if (!RenderWindow(*w, order == 0)) {   // só a 1ª janela espera o vsync
                lost = true;
                break;
            }
            ++order;
        }

        if (lost) {
            if (!RecoverGraphics()) {
                MessageBoxW(nullptr, TrW("Dispositivo gráfico perdido e não recuperado.").c_str(), kAppTitle,
                            MB_OK | MB_ICONERROR);
                DestroyWindow(g_main.hwnd);
            }
            continue;
        }
        if (!anyRendered) WaitMessage();   // tudo oculto na bandeja: 0% de CPU
    }

    g_main.draw    = nullptr;
    g_manager.draw = nullptr;
    ShutdownWindowGfx(g_main);
    ShutdownWindowGfx(g_manager);
    ShutdownDevice();
    UnregisterClassW(kWndClass, hInstance);
    if (mutex) CloseHandle(mutex);
    return 0;
}
