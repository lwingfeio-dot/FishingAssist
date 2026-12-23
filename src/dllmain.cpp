#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <memory>
#include "fishing_assist.hpp"
#include "ui.hpp"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "MinHook.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static std::unique_ptr<FishingAssist> g_assist;
static bool g_imguiReady = false;
static bool g_showMenu = true;

class BridgeStub : public IGameBridge {
public:
    void* getLocalPlayer() override { return nullptr; }
    Vec3 getLocalPlayerPos() override { return {}; }
    Vec3 getLocalPlayerEyePos() override { return {}; }
    Vec3 getViewDir() override { return {1, 0, 0}; }
    bool isUsingFishingRod() override { return false; }
    std::vector<PlayerData> getPlayers() override { return {}; }
    bool hasLineOfSight(const Vec3&, const Vec3&) override { return true; }
    void setSilentRotation(float, float) override {}

    bool isFishingHookCollidingWithPlayer(void*, void*) override { return false; }
    void forceFishingHookHit(void*, void*) override {}
};

using PresentFn = HRESULT(__stdcall*)(IDXGISwapChain*, UINT, UINT);
static PresentFn g_origPresent = nullptr;
static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static HWND g_hwnd = nullptr;
static WNDPROC g_origWndProc = nullptr;

static LRESULT CALLBACK HookWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_KEYDOWN && wParam == VK_INSERT) {
        g_showMenu = !g_showMenu;
    }
    if (g_imguiReady && g_showMenu) {
        if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
            return true;
    }
    return CallWindowProc(g_origWndProc, hWnd, msg, wParam, lParam);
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

            DXGI_SWAP_CHAIN_DESC desc{};
            sc->GetDesc(&desc);
            g_hwnd = desc.OutputWindow;
            if (g_hwnd) {
                g_origWndProc = (WNDPROC)SetWindowLongPtr(g_hwnd, GWLP_WNDPROC, (LONG_PTR)HookWndProc);
            }

            ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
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

        if (g_showMenu && g_assist) {
            RenderFishingAssistUI(*g_assist);
        }

        ImGui::Render();
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }

    return g_origPresent(sc, sync, flags);
}

static bool InitPresentHook() {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = GetForegroundWindow();
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    IDXGISwapChain* sc = nullptr;
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    D3D_FEATURE_LEVEL fl;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, &fl, &ctx);

    if (FAILED(hr) || !sc) return false;

    void** vtable = *reinterpret_cast<void***>(sc);
    void* presentAddr = vtable[8];

    MH_CreateHook(presentAddr, &HookPresent, reinterpret_cast<LPVOID*>(&g_origPresent));
    MH_EnableHook(presentAddr);

    sc->Release();
    dev->Release();
    ctx->Release();
    return true;
}

static DWORD WINAPI MainThread(LPVOID) {
    auto bridge = std::make_unique<BridgeStub>();
    g_assist = std::make_unique<FishingAssist>(bridge.get());

    MH_Initialize();
    InitPresentHook();

    while (true) {
        g_assist->onTick();

        if (GetAsyncKeyState(g_assist->config().toggleKey) & 0x8000) {
            g_assist->onKey(g_assist->config().toggleKey);
            Sleep(200);
        }
        Sleep(1);
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        CreateThread(nullptr, 0, MainThread, nullptr, 0, nullptr);
    } else if (reason == DLL_PROCESS_DETACH) {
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
