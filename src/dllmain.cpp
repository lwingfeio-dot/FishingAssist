#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <memory>
#include <cmath>
#include <vector>
#include <mutex>
#include <string>
#include "fishing_assist.hpp"
#include "ui.hpp"
#include "scanner.hpp"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "MinHook.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static std::unique_ptr<FishingAssist> g_assist;
static bool g_imguiReady = false;
static bool g_showMenu = true;

std::vector<PlayerData> g_entityCache;
std::mutex g_entityMutex;

static void* g_clientInstance = nullptr;
static int   g_getLocalPlayerVft = -1;

static const char* SIG_UPDATE_SCREEN =
    "48 8B C4 48 89 58 ? 48 89 70 ? 55 57 41 54 41 55 41 56 41 57 48 8D 68 ? 48 81 EC ? ? ? ? 0F 29 70 ? 0F 29 78 ? 44 0F 29 40 ? 44 0F 29 48 ?";
static const char* SIG_GET_LP_INDEX =
    "49 8b 00 49 8b c8 48 8b 80 ? ? ? ? ff 15 ? ? ? ? 48 85 c0 0f 84 ? ? ? ? 48 8b c8";
static const char* SIG_APPLY_TURN_DELTA =
    "48 8b c4 48 89 58 70 48 89 78 55 54 41 54 41 55 41 56 41 57 48 8d 68 68 48 81 ec ? ? ? ? 0f 29 70 ? 0f 29 78 ? 44 0f 29 40 ? 44 0f 29 48 ?";

// offsets (do init2130 / init2120; ajuste se o 26.71 mudou)
static uintptr_t OFF_STATE_VEC = 0x350;
static uintptr_t OFF_AABB      = 0x220;
static uintptr_t OFF_LEVEL     = 0x230;
static uintptr_t OFF_PLAYER_NAME = 0xCB8;

template <typename T, typename... Args>
static T CallVFunc(void* thisPtr, int index, Args... args) {
    if (!thisPtr || index < 0) return T{};
    void** vt = *(void***)thisPtr;
    using Fn = T(__fastcall*)(void*, Args...);
    Fn fn = (Fn)vt[index];
    return fn(thisPtr, args...);
}

// ---------- hook do updateScreenSizeVariables pra pegar o ClientInstance* ----------
using UpdateScreenFn = void(__fastcall*)(void*, void*, void*, void*, void*);
static UpdateScreenFn g_origUpdateScreen = nullptr;

static void __fastcall HookUpdateScreen(void* thisPtr, void* a2, void* a3, void* a4, void* a5) {
    if (thisPtr) g_clientInstance = thisPtr;
    g_origUpdateScreen(thisPtr, a2, a3, a4, a5);
}

static void* GetLocalPlayer() {
    if (!g_clientInstance || g_getLocalPlayerVft < 0) return nullptr;
    return CallVFunc<void*>(g_clientInstance, g_getLocalPlayerVft);
}

static bool ReadVec3(uintptr_t addr, float& x, float& y, float& z) {
    if (!ValidPtr(addr)) return false;
    x = ReadMem<float>(addr);
    y = ReadMem<float>(addr + 4);
    z = ReadMem<float>(addr + 8);
    return x == x && y == y && z == z;
}

class MinecraftBridge : public IGameBridge {
public:
    bool isValid() const { return g_clientInstance != nullptr; }

    void* getLocalPlayer() override { return GetLocalPlayer(); }

    Vec3 getLocalPlayerPos() override {
        auto lp = (uintptr_t)GetLocalPlayer();
        if (!lp) return {};
        uintptr_t comp = ReadMem<uintptr_t>(lp + OFF_STATE_VEC);
        if (!ValidPtr(comp)) return {};
        float x, y, z;
        if (!ReadVec3(comp, x, y, z)) return {};
        return {x, y, z};
    }

    Vec3 getLocalPlayerEyePos() override {
        Vec3 p = getLocalPlayerPos();
        return {p.x, p.y + 1.62f, p.z};
    }

    Vec3 getViewDir() override { return {1, 0, 0}; }
    bool isUsingFishingRod() override { return false; }

    std::vector<PlayerData> getPlayers() override {
        std::vector<PlayerData> out;
        auto lp = (uintptr_t)GetLocalPlayer();
        if (lp) {
            Vec3 pos = getLocalPlayerPos();
            PlayerData p{};
            p.actor = (void*)lp;
            p.pos = pos;
            p.eyePos = {pos.x, pos.y + 1.62f, pos.z};
            p.isPlayer = true;
            p.alive = true;
            p.hp = 20.0f;
            out.push_back(p);
        }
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

// ---------- ImGui + Present hook (igual antes) ----------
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
            if (g_hwnd) g_origWndProc = (WNDPROC)SetWindowLongPtr(g_hwnd, GWLP_WNDPROC, (LONG_PTR)HookWndProc);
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
    HMODULE mc = GetModuleHandleA("Minecraft.Windows.exe");
    if (!mc) mc = GetModuleHandleA(nullptr);

    uintptr_t updateSig = ScanPattern(mc, SIG_UPDATE_SCREEN);
    uintptr_t lpIndexSig = ScanPattern(mc, SIG_GET_LP_INDEX);
    uintptr_t applyTurnSig = ScanPattern(mc, SIG_APPLY_TURN_DELTA);

    if (lpIndexSig) {
        int disp = ReadMem<int>(lpIndexSig + 9);
        g_getLocalPlayerVft = disp / 8;
    }

    MH_Initialize();

    if (updateSig) {
        MH_CreateHook((void*)updateSig, &HookUpdateScreen,
                      reinterpret_cast<LPVOID*>(&g_origUpdateScreen));
        MH_EnableHook((void*)updateSig);
    }
    InitPresentHook();

    auto bridge = std::make_unique<MinecraftBridge>();
    g_assist = std::make_unique<FishingAssist>(bridge.get());

    while (true) {
        g_assist->onTick();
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
