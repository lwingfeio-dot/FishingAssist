#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <memory>
#include <cmath>
#include <vector>
#include <mutex>
#include "fishing_assist.hpp"
#include "ui.hpp"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "MinHook.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static std::unique_ptr<FishingAssist> g_assist;
static bool g_imguiReady = false;
static bool g_showMenu = true;

// cache global pro UI ler
std::vector<PlayerData> g_entityCache;
std::mutex g_entityMutex;

// ============================================================
// Bridge que le o cache de entidades do GravityClient.dll
//   GravityClient.dll + 0x26a8b8  = contagem (int)
//   GravityClient.dll + 0x26a8c0  = array, stride 0x58 por entrada
//     +0x0C / +0x10 / +0x14 = X/Y/Z centro
//     +0x1C                = tipo (0 = player)
// ============================================================
class GravityBridge : public IGameBridge {
    uintptr_t base_ = 0;
    bool valid_ = false;

public:
    bool init() {
        HMODULE h = GetModuleHandleA("GravityClient.dll");
        if (!h) return false;
        base_ = (uintptr_t)h;
        __try {
            int count = *(int*)(base_ + 0x26a8b8);
            valid_ = (count >= 0 && count < 10000);
        } __except (EXCEPTION_EXECUTE_HANDLER) { valid_ = false; }
        return valid_;
    }
    bool isValid() const { return valid_; }

    void* getLocalPlayer() override { return nullptr; }
    Vec3  getLocalPlayerPos() override { return {0,0,0}; }
    Vec3  getLocalPlayerEyePos() override { return {0,0,0}; }
    Vec3  getViewDir() override { return {1,0,0}; }
    bool  isUsingFishingRod() override { return false; }

    std::vector<PlayerData> getPlayers() override {
        std::vector<PlayerData> out;
        if (!valid_) { 
            std::lock_guard<std::mutex> lk(g_entityMutex);
            g_entityCache = out;
            return out;
        }
        __try {
            int count = *(int*)(base_ + 0x26a8b8);
            if (count <= 0 || count > 2048) {
                std::lock_guard<std::mutex> lk(g_entityMutex);
                g_entityCache = out;
                return out;
            }
            for (int i = 0; i < count; i++) {
                uintptr_t e = base_ + 0x26a8c0 + (uintptr_t)i * 0x58;
                float cx = *(float*)(e + 0x0C);
                float cy = *(float*)(e + 0x10);
                float cz = *(float*)(e + 0x14);
                if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cz)) continue;
                if (std::fabs(cx) > 30000000 || std::fabs(cz) > 30000000) continue;

                int type = *(int*)(e + 0x1C);

                PlayerData p;
                p.actor    = (void*)e;
                p.pos      = {cx, cy, cz};
                p.velocity = {0, 0, 0};
                p.eyePos   = {cx, cy + 1.62f, cz};
                p.isPlayer = (type == 0);
                p.isTeam   = false;
                p.alive    = true;
                p.hp       = 20;
                out.push_back(p);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { out.clear(); }

        {
            std::lock_guard<std::mutex> lk(g_entityMutex);
            g_entityCache = out;
        }
        return out;
    }

    bool hasLineOfSight(const Vec3&, const Vec3&) override { return true; }
    void setSilentRotation(float, float) override {}
    bool isFishingHookCollidingWithPlayer(void*, void*) override { return false; }
    void forceFishingHookHit(void*, void*) override {}
};

// ============================================================
// ImGui + Present hook
// ============================================================
using PresentFn = HRESULT(__stdcall*)(IDXGISwapChain*, UINT, UINT);
static PresentFn g_origPresent = nullptr;
static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static HWND g_hwnd = nullptr;
static WNDPROC g_origWndProc = nullptr;

static LRESULT CALLBACK HookWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_KEYDOWN && w == VK_INSERT) g_showMenu = !g_showMenu;
    if (g_imguiReady && g_showMenu)
        if (ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return true;
    return CallWindowProc(g_origWndProc, h, m, w, l);
}

static void CreateRTV(IDXGISwapChain* sc) {
    ID3D11Texture2D* back = nullptr;
    if (SUCCEEDED(sc->GetBuffer(0, IID_PPV_ARGS(&back))) && back) {
        g_dev->CreateRenderTargetView(back, nullptr, &g_rtv);
        back->Release();
    }
}

static HRESULT __stdcall HookPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    if (!g_imguiReady && sc) {
        if (SUCCEEDED(sc->GetDevice(IID_PPV_ARGS(&g_dev))) && g_dev) {
            g_dev->GetImmediateContext(&g_ctx);
            CreateRTV(sc);
            DXGI_SWAP_CHAIN_DESC d{}; sc->GetDesc(&d);
            g_hwnd = d.OutputWindow;
            if (g_hwnd)
                g_origWndProc = (WNDPROC)SetWindowLongPtr(g_hwnd, GWLP_WNDPROC, (LONG_PTR)HookWndProc);
            ImGui::CreateContext();
            ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
            ImGui::StyleColorsDark();
            ImGui_ImplWin32_Init(g_hwnd);
            ImGui_ImplDX11_Init(g_dev, g_ctx);
            g_imguiReady = true;
        }
    }
    if (g_imguiReady) {
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (g_showMenu && g_assist) RenderFishingAssistUI(*g_assist);
        ImGui::Render();
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }
    return g_origPresent(sc, sync, flags);
}

static bool InitPresentHook() {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = GetForegroundWindow();
    sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    IDXGISwapChain* sc=nullptr; ID3D11Device* dev=nullptr;
    ID3D11DeviceContext* ctx=nullptr; D3D_FEATURE_LEVEL fl;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, &fl, &ctx);
    if (FAILED(hr) || !sc) return false;

    void** vt = *reinterpret_cast<void***>(sc);
    void* presentAddr = vt[8];
    MH_CreateHook(presentAddr, &HookPresent, reinterpret_cast<LPVOID*>(&g_origPresent));
    MH_EnableHook(presentAddr);
    sc->Release(); dev->Release(); ctx->Release();
    return true;
}

static DWORD WINAPI MainThread(LPVOID) {
    auto bridge = std::make_unique<GravityBridge>();
    bridge->init();
    g_assist = std::make_unique<FishingAssist>(bridge.get());

    MH_Initialize();
    InitPresentHook();

    DWORD lastBeep = 0;
    while (true) {
        if (!bridge->isValid()) bridge->init(); // tenta de novo se Gravity carregou depois
        g_assist->onTick();

        // beep quando player detectado (3s cooldown)
        int playersInCache = 0;
        {
            std::lock_guard<std::mutex> lk(g_entityMutex);
            for (const auto& p : g_entityCache) if (p.isPlayer) playersInCache++;
        }
        if (playersInCache > 0 && g_assist->config().alertPlayers) {
            DWORD now = GetTickCount();
            if (now - lastBeep > 3000) {
                Beep(800, 100);
                lastBeep = now;
            }
        }

        if (GetAsyncKeyState(g_assist->config().toggleKey) & 0x8000) {
            g_assist->onKey(g_assist->config().toggleKey);
            Sleep(200);
        }
        Sleep(50);
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD r, LPVOID) {
    if (r == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        CreateThread(nullptr, 0, MainThread, nullptr, 0, nullptr);
    } else if (r == DLL_PROCESS_DETACH) {
        if (g_imguiReady) {
            ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
        }
        if (g_rtv) g_rtv->Release();
        if (g_ctx) g_ctx->Release();
        if (g_dev) g_dev->Release();
        g_assist.reset();
    }
    return TRUE;
}
