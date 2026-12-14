// In-game overlay: ImGui drawn on top of the game's frame, just before the game presents it.
//
// Hooks (MinHook, on the functions behind the vtables of dummy DirectX objects):
//   IDXGISwapChain::Present / IDXGISwapChain1::Present1    draw the overlay into the back buffer
//   IDXGISwapChain::ResizeBuffers / ResizeBuffers1          release the renderer, it is recreated on the next frame
//   ID3D12CommandQueue::ExecuteCommandLists                 find the game's direct queue (D3D12 only)
//   The game window's WndProc                               Insert toggle, mouse input while the overlay is open
//
// While the overlay is open, mouse messages and raw mouse input are kept from the game, so the camera stops
// and clicks do not place or attack. Unreal locks the cursor while playing and reads raw mouse deltas, so the
// overlay moves its own cursor with the raw deltas, and follows WM_MOUSEMOVE when the game frees the cursor.

#include "Overlay.h"
#include "Patches.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <windowsx.h>

#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>

#include <MinHook.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_dx12.h>

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <iterator>
#include <mutex>
#include <utility>
#include <vector>

namespace
{
    constexpr UINT ToggleKey = VK_INSERT;
    constexpr const wchar_t* GameWindowClass = L"UnrealWindow";
    constexpr const char* Title = "Disable Building Restrictions";

    template <typename T>
    void SafeRelease(T*& pointer)
    {
        if (pointer != nullptr)
        {
            pointer->Release();
            pointer = nullptr;
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // Input: written by the game window's thread, read by the render thread
    // ---------------------------------------------------------------------------------------------------------

    std::atomic<bool> IsVisible{false};

    // Mouse input in the order it arrived, applied to ImGui on the next frame
    struct InputEvent
    {
        enum class Kind
        {
            // X, Y: position in client coordinates
            Position,
            // X, Y: raw mouse movement
            Movement,
            // Button, IsDown
            Button,
            // Y: wheel notches
            Wheel,
        };

        Kind Type;
        float X = 0.0f;
        float Y = 0.0f;
        int Button = 0;
        bool IsDown = false;
    };

    std::mutex InputMutex;
    std::vector<InputEvent> InputEvents;

    // While raw mouse input arrives, the game has locked the cursor and message positions are meaningless
    std::atomic<ULONGLONG> LastRawMouseTick{0};

    bool IsRawMouseActive()
    {
        return GetTickCount64() - LastRawMouseTick.load() < 250;
    }

    void QueueEvent(const InputEvent& event)
    {
        std::lock_guard lock(InputMutex);
        InputEvents.push_back(event);
    }

    // Mouse messages carry the cursor position, which is used unless the game has locked the cursor
    void QueuePosition(LPARAM lParam)
    {
        if (!IsRawMouseActive())
        {
            QueueEvent({InputEvent::Kind::Position, static_cast<float>(GET_X_LPARAM(lParam)),
                static_cast<float>(GET_Y_LPARAM(lParam))});
        }
    }

    void QueueButton(LPARAM lParam, int button, bool isDown)
    {
        QueuePosition(lParam);
        QueueEvent({InputEvent::Kind::Button, 0.0f, 0.0f, button, isDown});
    }

    // Returns true for mouse input, which is then kept from the game
    bool HandleRawInput(LPARAM lParam)
    {
        RAWINPUT raw{};
        UINT size = sizeof(raw);

        // Fails for devices whose data does not fit, which are never mice
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) ==
                static_cast<UINT>(-1) ||
            raw.header.dwType != RIM_TYPEMOUSE)
        {
            return false;
        }

        const RAWMOUSE& mouse = raw.data.mouse;

        if ((mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0 && (mouse.lLastX != 0 || mouse.lLastY != 0))
        {
            LastRawMouseTick = GetTickCount64();
            QueueEvent({InputEvent::Kind::Movement, static_cast<float>(mouse.lLastX), static_cast<float>(mouse.lLastY)});
        }

        constexpr std::pair<USHORT, std::pair<int, bool>> buttons[] = {
            {RI_MOUSE_LEFT_BUTTON_DOWN, {0, true}},
            {RI_MOUSE_LEFT_BUTTON_UP, {0, false}},
            {RI_MOUSE_RIGHT_BUTTON_DOWN, {1, true}},
            {RI_MOUSE_RIGHT_BUTTON_UP, {1, false}},
            {RI_MOUSE_MIDDLE_BUTTON_DOWN, {2, true}},
            {RI_MOUSE_MIDDLE_BUTTON_UP, {2, false}},
        };

        for (const auto& [flag, button] : buttons)
        {
            if ((mouse.usButtonFlags & flag) != 0)
            {
                QueueEvent({InputEvent::Kind::Button, 0.0f, 0.0f, button.first, button.second});
            }
        }

        if ((mouse.usButtonFlags & RI_MOUSE_WHEEL) != 0)
        {
            QueueEvent({InputEvent::Kind::Wheel, 0.0f,
                static_cast<float>(static_cast<SHORT>(mouse.usButtonData)) / WHEEL_DELTA});
        }

        return true;
    }

    std::atomic<WNDPROC> OriginalWndProc{nullptr};

    LRESULT CALLBACK WndProcDetour(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if ((message == WM_KEYDOWN || message == WM_KEYUP) && wParam == ToggleKey)
        {
            // Bit 30: the key was already down, i.e. auto-repeat
            if (message == WM_KEYDOWN && (lParam & (1 << 30)) == 0)
            {
                IsVisible = !IsVisible;
            }

            return 0;
        }

        if (IsVisible)
        {
            switch (message)
            {
            case WM_MOUSEMOVE:
                QueuePosition(lParam);
                return 0;
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK:
                QueueButton(lParam, 0, true);
                return 0;
            case WM_LBUTTONUP:
                QueueButton(lParam, 0, false);
                return 0;
            case WM_RBUTTONDOWN:
            case WM_RBUTTONDBLCLK:
                QueueButton(lParam, 1, true);
                return 0;
            case WM_RBUTTONUP:
                QueueButton(lParam, 1, false);
                return 0;
            case WM_MBUTTONDOWN:
            case WM_MBUTTONDBLCLK:
                QueueButton(lParam, 2, true);
                return 0;
            case WM_MBUTTONUP:
                QueueButton(lParam, 2, false);
                return 0;
            case WM_MOUSEWHEEL:
                QueueEvent({InputEvent::Kind::Wheel, 0.0f, static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA});
                return 0;
            case WM_INPUT:
                if (HandleRawInput(lParam))
                {
                    // DefWindowProc releases the raw input data
                    return DefWindowProcW(window, message, wParam, lParam);
                }
                break;
            default:
                break;
            }
        }

        return CallWindowProcW(OriginalWndProc.load(), window, message, wParam, lParam);
    }

    // ---------------------------------------------------------------------------------------------------------
    // Rendering: everything below runs on the game's render thread, inside Present, under RenderMutex
    // ---------------------------------------------------------------------------------------------------------

    enum class Api
    {
        None,
        D3D11,
        D3D12,
    };

    // The last direct queue the game submitted work to, see ExecuteCommandListsDetour
    std::atomic<ID3D12CommandQueue*> LastDirectQueue{nullptr};

    struct Dx12Frame
    {
        ID3D12CommandAllocator* Allocator = nullptr;
        UINT64 FenceValue = 0;
    };

    // Shader-visible descriptors for ImGui's textures (the font atlas, and more as fonts are rasterized at new sizes)
    struct SrvAllocator
    {
        static constexpr UINT Capacity = 64;

        ID3D12DescriptorHeap* Heap = nullptr;
        UINT Increment = 0;
        std::vector<UINT> Free;

        void Reset(ID3D12Device* device)
        {
            D3D12_DESCRIPTOR_HEAP_DESC desc{};
            desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
            desc.NumDescriptors = Capacity;
            desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;

            if (FAILED(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&Heap))))
            {
                Heap = nullptr;
                return;
            }

            Increment = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            Free.clear();

            for (UINT index = Capacity; index > 0; --index)
            {
                Free.push_back(index - 1);
            }
        }

        void Allocate(D3D12_CPU_DESCRIPTOR_HANDLE* cpu, D3D12_GPU_DESCRIPTOR_HANDLE* gpu)
        {
            IM_ASSERT(!Free.empty());
            UINT index = Free.back();
            Free.pop_back();
            cpu->ptr = Heap->GetCPUDescriptorHandleForHeapStart().ptr + static_cast<SIZE_T>(index) * Increment;
            gpu->ptr = Heap->GetGPUDescriptorHandleForHeapStart().ptr + static_cast<UINT64>(index) * Increment;
        }

        void Release(D3D12_CPU_DESCRIPTOR_HANDLE cpu)
        {
            Free.push_back(static_cast<UINT>((cpu.ptr - Heap->GetCPUDescriptorHandleForHeapStart().ptr) / Increment));
        }
    };

    SrvAllocator Srv;

    struct Renderer
    {
        // Identifies the swap chain the renderer belongs to, never dereferenced
        IDXGISwapChain* SwapChain = nullptr;
        HWND Window = nullptr;
        Api Backend = Api::None;
        bool IsReady = false;

        ID3D11Device* Device11 = nullptr;
        ID3D11DeviceContext* Context11 = nullptr;

        ID3D12Device* Device12 = nullptr;
        ID3D12CommandQueue* Queue = nullptr;
        ID3D12DescriptorHeap* RtvHeap = nullptr;
        UINT RtvIncrement = 0;
        std::vector<Dx12Frame> Frames;
        ID3D12GraphicsCommandList* CommandList = nullptr;
        ID3D12Fence* Fence = nullptr;
        UINT64 LastFenceValue = 0;
        HANDLE FenceEvent = nullptr;
    };

    std::mutex RenderMutex;
    Renderer Current;

    bool HasImGuiContext = false;
    float UiScale = 0.0f;
    LARGE_INTEGER LastFrameTime{};
    LARGE_INTEGER TimerFrequency{};
    bool WasVisible = false;
    ImVec2 MousePosition{0.0f, 0.0f};

    void WaitForFence(UINT64 value)
    {
        if (Current.Fence == nullptr || Current.Fence->GetCompletedValue() >= value)
        {
            return;
        }

        if (SUCCEEDED(Current.Fence->SetEventOnCompletion(value, Current.FenceEvent)))
        {
            WaitForSingleObject(Current.FenceEvent, 2000);
        }
    }

    // Releases the renderer, but stays attached to the swap chain and its window
    void ShutdownRenderer()
    {
        if (!Current.IsReady)
        {
            return;
        }

        if (Current.Backend == Api::D3D12)
        {
            WaitForFence(Current.LastFenceValue);
            ImGui_ImplDX12_Shutdown();

            for (Dx12Frame& frame : Current.Frames)
            {
                SafeRelease(frame.Allocator);
            }

            Current.Frames.clear();
            SafeRelease(Current.CommandList);
            SafeRelease(Current.RtvHeap);
            SafeRelease(Srv.Heap);
            SafeRelease(Current.Fence);
            SafeRelease(Current.Queue);
            SafeRelease(Current.Device12);

            if (Current.FenceEvent != nullptr)
            {
                CloseHandle(Current.FenceEvent);
                Current.FenceEvent = nullptr;
            }
        }
        else if (Current.Backend == Api::D3D11)
        {
            ImGui_ImplDX11_Shutdown();
            SafeRelease(Current.Context11);
            SafeRelease(Current.Device11);
        }

        Current.IsReady = false;
    }

    void HookWindowProc(HWND window)
    {
        if (Current.Window == window)
        {
            return;
        }

        // Unhook the previous window, unless something else has subclassed it since
        if (Current.Window != nullptr && IsWindow(Current.Window) &&
            GetWindowLongPtrW(Current.Window, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(&WndProcDetour))
        {
            SetWindowLongPtrW(Current.Window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(OriginalWndProc.load()));
        }

        // Store the original first: messages can arrive as soon as the detour is installed
        OriginalWndProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(window, GWLP_WNDPROC));
        SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&WndProcDetour));
        Current.Window = window;
    }

    bool IsGameWindow(HWND window)
    {
        wchar_t className[64]{};
        GetClassNameW(window, className, static_cast<int>(std::size(className)));
        return wcscmp(className, GameWindowClass) == 0;
    }

    // Follows the game's swap chain. Swap chains of other windows (e.g. the UE4SS GUI) are ignored.
    bool Attach(IDXGISwapChain* swapChain)
    {
        if (swapChain == Current.SwapChain)
        {
            return true;
        }

        DXGI_SWAP_CHAIN_DESC desc{};

        if (FAILED(swapChain->GetDesc(&desc)) || !IsGameWindow(desc.OutputWindow))
        {
            return false;
        }

        ShutdownRenderer();
        HookWindowProc(desc.OutputWindow);
        Current.SwapChain = swapChain;

        ID3D12Device* device12 = nullptr;

        if (SUCCEEDED(swapChain->GetDevice(IID_PPV_ARGS(&device12))))
        {
            device12->Release();
            Current.Backend = Api::D3D12;
        }
        else
        {
            Current.Backend = Api::D3D11;
        }

        return true;
    }

    bool InitializeDx11(IDXGISwapChain* swapChain)
    {
        if (FAILED(swapChain->GetDevice(IID_PPV_ARGS(&Current.Device11))))
        {
            return false;
        }

        Current.Device11->GetImmediateContext(&Current.Context11);

        if (!ImGui_ImplDX11_Init(Current.Device11, Current.Context11))
        {
            SafeRelease(Current.Context11);
            SafeRelease(Current.Device11);
            return false;
        }

        return true;
    }

    bool InitializeDx12(IDXGISwapChain* swapChain)
    {
        ID3D12Device* device = nullptr;

        if (FAILED(swapChain->GetDevice(IID_PPV_ARGS(&device))))
        {
            return false;
        }

        Current.Device12 = device;

        // The overlay is submitted to the game's direct queue, which is only known once the game used it
        ID3D12CommandQueue* queue = LastDirectQueue.load();
        ID3D12Device* queueDevice = nullptr;

        if (queue == nullptr || FAILED(queue->GetDevice(IID_PPV_ARGS(&queueDevice))))
        {
            SafeRelease(Current.Device12);
            return false;
        }

        queueDevice->Release();

        if (queueDevice != device)
        {
            SafeRelease(Current.Device12);
            return false;
        }

        queue->AddRef();
        Current.Queue = queue;

        DXGI_SWAP_CHAIN_DESC desc{};
        swapChain->GetDesc(&desc);

        D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{};
        rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        rtvDesc.NumDescriptors = desc.BufferCount;

        bool created = SUCCEEDED(device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&Current.RtvHeap))) &&
                       SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&Current.Fence)));

        Current.RtvIncrement = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        Current.FenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        Current.LastFenceValue = 0;
        Current.Frames.resize(desc.BufferCount);

        for (Dx12Frame& frame : Current.Frames)
        {
            created = created && SUCCEEDED(device->CreateCommandAllocator(
                                     D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frame.Allocator)));
        }

        created = created && SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
                                 Current.Frames[0].Allocator, nullptr, IID_PPV_ARGS(&Current.CommandList)));

        if (created)
        {
            Current.CommandList->Close();
            Srv.Reset(device);
            created = Srv.Heap != nullptr;
        }

        if (created)
        {
            ImGui_ImplDX12_InitInfo info;
            info.Device = device;
            info.CommandQueue = queue;
            info.NumFramesInFlight = static_cast<int>(desc.BufferCount);
            info.RTVFormat = desc.BufferDesc.Format;
            info.DSVFormat = DXGI_FORMAT_UNKNOWN;
            info.SrvDescriptorHeap = Srv.Heap;
            info.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE* cpu,
                                           D3D12_GPU_DESCRIPTOR_HANDLE* gpu) { Srv.Allocate(cpu, gpu); };
            info.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo*, D3D12_CPU_DESCRIPTOR_HANDLE cpu,
                                          D3D12_GPU_DESCRIPTOR_HANDLE) { Srv.Release(cpu); };
            created = ImGui_ImplDX12_Init(&info);
        }

        if (!created)
        {
            // Release what was created, ShutdownRenderer expects a fully initialized renderer
            for (Dx12Frame& frame : Current.Frames)
            {
                SafeRelease(frame.Allocator);
            }

            Current.Frames.clear();
            SafeRelease(Current.CommandList);
            SafeRelease(Current.RtvHeap);
            SafeRelease(Srv.Heap);
            SafeRelease(Current.Fence);
            SafeRelease(Current.Queue);
            SafeRelease(Current.Device12);

            if (Current.FenceEvent != nullptr)
            {
                CloseHandle(Current.FenceEvent);
                Current.FenceEvent = nullptr;
            }
        }

        return created;
    }

    void ApplyStyle(float scale)
    {
        if (scale == UiScale)
        {
            return;
        }

        ImGuiStyle style;
        ImGui::StyleColorsDark(&style);
        style.WindowRounding = 6.0f;
        style.FrameRounding = 3.0f;
        style.WindowPadding = ImVec2(12.0f, 10.0f);
        style.ItemSpacing = ImVec2(10.0f, 6.0f);
        style.Colors[ImGuiCol_WindowBg].w = 0.92f;
        style.ScaleAllSizes(scale);
        style.FontScaleMain = scale;
        ImGui::GetStyle() = style;
        UiScale = scale;
    }

    void EnsureImGuiContext()
    {
        if (HasImGuiContext)
        {
            return;
        }

        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        QueryPerformanceFrequency(&TimerFrequency);
        QueryPerformanceCounter(&LastFrameTime);
        HasImGuiContext = true;
    }

    bool IsSystemCursorVisible()
    {
        CURSORINFO info{};
        info.cbSize = sizeof(info);
        return GetCursorInfo(&info) && (info.flags & CURSOR_SHOWING) != 0 && info.hCursor != nullptr;
    }

    void BeginFrame(UINT width, UINT height)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));

        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        io.DeltaTime = std::max(static_cast<float>(now.QuadPart - LastFrameTime.QuadPart) / TimerFrequency.QuadPart, 0.0001f);
        LastFrameTime = now;

        ApplyStyle(std::max(1.0f, static_cast<float>(height) / 1080.0f));

        // Mouse positions arrive in client coordinates, which differ from the back buffer when the game renders
        // at another resolution than its window
        RECT client{};
        GetClientRect(Current.Window, &client);
        float scaleX = client.right > 0 ? io.DisplaySize.x / static_cast<float>(client.right) : 1.0f;
        float scaleY = client.bottom > 0 ? io.DisplaySize.y / static_cast<float>(client.bottom) : 1.0f;

        std::vector<InputEvent> events;
        {
            std::lock_guard lock(InputMutex);
            events.swap(InputEvents);
        }

        if (!WasVisible)
        {
            // Just opened: drop input left over from the last time it was open, and start at the system cursor,
            // which the game keeps in place while it is locked
            events.clear();
            POINT cursor{};
            GetCursorPos(&cursor);
            ScreenToClient(Current.Window, &cursor);
            MousePosition = ImVec2(static_cast<float>(cursor.x) * scaleX, static_cast<float>(cursor.y) * scaleY);
            io.AddMousePosEvent(MousePosition.x, MousePosition.y);
        }

        for (const InputEvent& event : events)
        {
            switch (event.Type)
            {
            case InputEvent::Kind::Position:
                MousePosition = ImVec2(event.X * scaleX, event.Y * scaleY);
                break;
            case InputEvent::Kind::Movement:
                MousePosition = ImVec2(MousePosition.x + event.X, MousePosition.y + event.Y);
                break;
            case InputEvent::Kind::Button:
                io.AddMouseButtonEvent(event.Button, event.IsDown);
                continue;
            case InputEvent::Kind::Wheel:
                io.AddMouseWheelEvent(0.0f, event.Y);
                continue;
            }

            MousePosition.x = std::clamp(MousePosition.x, 0.0f, io.DisplaySize.x - 1.0f);
            MousePosition.y = std::clamp(MousePosition.y, 0.0f, io.DisplaySize.y - 1.0f);
            io.AddMousePosEvent(MousePosition.x, MousePosition.y);
        }

        // The game hides the system cursor while playing, so draw one
        io.MouseDrawCursor = IsRawMouseActive() || !IsSystemCursorVisible();

        ImGui::NewFrame();
    }

    void DrawWindow()
    {
        ImGui::SetNextWindowPos(ImVec2(24.0f * UiScale, 24.0f * UiScale), ImGuiCond_FirstUseEver);

        bool open = true;

        if (ImGui::Begin(Title, &open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse))
        {
            if (ImGui::BeginTable("Patches", 3, ImGuiTableFlags_SizingFixedFit))
            {
                for (int index = 0; index < Patches::Count; ++index)
                {
                    Patches::State state = Patches::GetState(index);
                    bool isUsable = state == Patches::State::Enabled || state == Patches::State::Disabled;
                    bool isChecked = state == Patches::State::Enabled;

                    ImGui::PushID(index);
                    ImGui::TableNextRow();

                    ImGui::TableNextColumn();
                    ImGui::BeginDisabled(!isUsable);
                    if (ImGui::Checkbox(Patches::GetName(index), &isChecked))
                    {
                        Patches::Toggle(index);
                    }
                    ImGui::EndDisabled();

                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    switch (state)
                    {
                    case Patches::State::Enabled:
                        ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.35f, 1.0f), "ENABLED");
                        break;
                    case Patches::State::Disabled:
                        ImGui::TextUnformatted("DISABLED");
                        break;
                    case Patches::State::Unavailable:
                        ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "NOT FOUND");
                        break;
                    case Patches::State::Scanning:
                        ImGui::TextDisabled("SCANNING...");
                        break;
                    }

                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextDisabled("%s", Patches::GetHotkeyName(index));

                    ImGui::PopID();
                }

                ImGui::EndTable();
            }

            ImGui::Separator();
            ImGui::TextDisabled("Insert: show / hide");
        }

        ImGui::End();

        if (!open)
        {
            IsVisible = false;
        }
    }

    void RenderDx11(IDXGISwapChain* swapChain)
    {
        DXGI_SWAP_CHAIN_DESC desc{};
        swapChain->GetDesc(&desc);

        ImGui_ImplDX11_NewFrame();
        BeginFrame(desc.BufferDesc.Width, desc.BufferDesc.Height);
        DrawWindow();
        ImGui::Render();

        ID3D11Texture2D* backBuffer = nullptr;
        ID3D11RenderTargetView* renderTarget = nullptr;

        if (SUCCEEDED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer))) &&
            SUCCEEDED(Current.Device11->CreateRenderTargetView(backBuffer, nullptr, &renderTarget)))
        {
            // The backend restores most of the pipeline state, but not the render targets
            ID3D11RenderTargetView* previousTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
            ID3D11DepthStencilView* previousDepth = nullptr;
            Current.Context11->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, previousTargets, &previousDepth);

            Current.Context11->OMSetRenderTargets(1, &renderTarget, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

            Current.Context11->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, previousTargets, previousDepth);

            for (ID3D11RenderTargetView*& target : previousTargets)
            {
                SafeRelease(target);
            }

            SafeRelease(previousDepth);
        }

        SafeRelease(renderTarget);
        SafeRelease(backBuffer);
    }

    void RenderDx12(IDXGISwapChain* swapChain)
    {
        IDXGISwapChain3* swapChain3 = nullptr;

        if (FAILED(swapChain->QueryInterface(IID_PPV_ARGS(&swapChain3))))
        {
            return;
        }

        DXGI_SWAP_CHAIN_DESC desc{};
        swapChain->GetDesc(&desc);
        UINT bufferIndex = swapChain3->GetCurrentBackBufferIndex();
        ID3D12Resource* backBuffer = nullptr;

        if (bufferIndex >= Current.Frames.size() || FAILED(swapChain3->GetBuffer(bufferIndex, IID_PPV_ARGS(&backBuffer))))
        {
            SafeRelease(swapChain3);
            return;
        }

        ImGui_ImplDX12_NewFrame();
        BeginFrame(desc.BufferDesc.Width, desc.BufferDesc.Height);
        DrawWindow();
        ImGui::Render();

        // The allocator was last used for this back buffer, frames ago
        Dx12Frame& frame = Current.Frames[bufferIndex];
        WaitForFence(frame.FenceValue);
        frame.Allocator->Reset();
        Current.CommandList->Reset(frame.Allocator, nullptr);

        D3D12_CPU_DESCRIPTOR_HANDLE renderTarget = Current.RtvHeap->GetCPUDescriptorHandleForHeapStart();
        renderTarget.ptr += static_cast<SIZE_T>(bufferIndex) * Current.RtvIncrement;
        Current.Device12->CreateRenderTargetView(backBuffer, nullptr, renderTarget);

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = backBuffer;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        Current.CommandList->ResourceBarrier(1, &barrier);

        Current.CommandList->OMSetRenderTargets(1, &renderTarget, FALSE, nullptr);
        Current.CommandList->SetDescriptorHeaps(1, &Srv.Heap);
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), Current.CommandList);

        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        Current.CommandList->ResourceBarrier(1, &barrier);
        Current.CommandList->Close();

        ID3D12CommandList* commandLists[] = {Current.CommandList};
        Current.Queue->ExecuteCommandLists(1, commandLists);
        Current.Queue->Signal(Current.Fence, ++Current.LastFenceValue);
        frame.FenceValue = Current.LastFenceValue;

        SafeRelease(backBuffer);
        SafeRelease(swapChain3);
    }

    void OnPresent(IDXGISwapChain* swapChain)
    {
        std::lock_guard lock(RenderMutex);

        if (!Attach(swapChain))
        {
            return;
        }

        if (!IsVisible)
        {
            WasVisible = false;
            return;
        }

        EnsureImGuiContext();

        if (!Current.IsReady)
        {
            Current.IsReady = Current.Backend == Api::D3D12 ? InitializeDx12(swapChain) : InitializeDx11(swapChain);

            if (!Current.IsReady)
            {
                return;
            }
        }

        if (Current.Backend == Api::D3D12)
        {
            RenderDx12(swapChain);
        }
        else
        {
            RenderDx11(swapChain);
        }

        WasVisible = true;
    }

    void OnResizeBuffers(IDXGISwapChain* swapChain)
    {
        std::lock_guard lock(RenderMutex);

        // The back buffers must not be referenced while they are resized, and the count or format may change
        if (swapChain == Current.SwapChain)
        {
            ShutdownRenderer();
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // Hooks
    // ---------------------------------------------------------------------------------------------------------

    // Present can call Present1 (or the other way round) inside DXGI, which must not draw the overlay twice
    thread_local int PresentDepth = 0;

    using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
    using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
    using ResizeBuffersFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
    using ResizeBuffers1Fn = HRESULT(STDMETHODCALLTYPE*)(
        IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT*, IUnknown* const*);
    using ExecuteCommandListsFn = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);

    // D3D11 and D3D12 swap chains may be implemented by different functions, so every hook has a slot for each

    template <int Slot>
    struct PresentHook
    {
        static inline PresentFn Original = nullptr;

        static HRESULT STDMETHODCALLTYPE Detour(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags)
        {
            if (PresentDepth++ == 0 && (flags & DXGI_PRESENT_TEST) == 0)
            {
                OnPresent(swapChain);
            }

            HRESULT result = Original(swapChain, syncInterval, flags);
            --PresentDepth;
            return result;
        }
    };

    template <int Slot>
    struct Present1Hook
    {
        static inline Present1Fn Original = nullptr;

        static HRESULT STDMETHODCALLTYPE Detour(
            IDXGISwapChain1* swapChain, UINT syncInterval, UINT flags, const DXGI_PRESENT_PARAMETERS* parameters)
        {
            if (PresentDepth++ == 0 && (flags & DXGI_PRESENT_TEST) == 0)
            {
                OnPresent(swapChain);
            }

            HRESULT result = Original(swapChain, syncInterval, flags, parameters);
            --PresentDepth;
            return result;
        }
    };

    template <int Slot>
    struct ResizeBuffersHook
    {
        static inline ResizeBuffersFn Original = nullptr;

        static HRESULT STDMETHODCALLTYPE Detour(
            IDXGISwapChain* swapChain, UINT bufferCount, UINT width, UINT height, DXGI_FORMAT format, UINT flags)
        {
            OnResizeBuffers(swapChain);
            return Original(swapChain, bufferCount, width, height, format, flags);
        }
    };

    template <int Slot>
    struct ResizeBuffers1Hook
    {
        static inline ResizeBuffers1Fn Original = nullptr;

        static HRESULT STDMETHODCALLTYPE Detour(IDXGISwapChain3* swapChain, UINT bufferCount, UINT width, UINT height,
            DXGI_FORMAT format, UINT flags, const UINT* nodeMasks, IUnknown* const* presentQueues)
        {
            OnResizeBuffers(swapChain);
            return Original(swapChain, bufferCount, width, height, format, flags, nodeMasks, presentQueues);
        }
    };

    ExecuteCommandListsFn OriginalExecuteCommandLists = nullptr;

    void STDMETHODCALLTYPE ExecuteCommandListsDetour(
        ID3D12CommandQueue* queue, UINT count, ID3D12CommandList* const* commandLists)
    {
        if (queue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT)
        {
            LastDirectQueue = queue;
        }

        OriginalExecuteCommandLists(queue, count, commandLists);
    }

    // vtable indices, see dxgi.h, dxgi1_2.h, dxgi1_4.h and d3d12.h
    constexpr int PresentIndex = 8;
    constexpr int ResizeBuffersIndex = 13;
    constexpr int Present1Index = 22;
    constexpr int ResizeBuffers1Index = 39;
    constexpr int ExecuteCommandListsIndex = 10;

    void* GetVirtualFunction(void* object, int index)
    {
        return (*static_cast<void***>(object))[index];
    }

    struct SwapChainFunctions
    {
        std::vector<void*> Present;
        std::vector<void*> Present1;
        std::vector<void*> ResizeBuffers;
        std::vector<void*> ResizeBuffers1;
        void* ExecuteCommandLists = nullptr;

        void Add(IDXGISwapChain* swapChain)
        {
            AddUnique(Present, GetVirtualFunction(swapChain, PresentIndex));
            AddUnique(ResizeBuffers, GetVirtualFunction(swapChain, ResizeBuffersIndex));

            IDXGISwapChain1* swapChain1 = nullptr;
            if (SUCCEEDED(swapChain->QueryInterface(IID_PPV_ARGS(&swapChain1))))
            {
                AddUnique(Present1, GetVirtualFunction(swapChain1, Present1Index));
                swapChain1->Release();
            }

            IDXGISwapChain3* swapChain3 = nullptr;
            if (SUCCEEDED(swapChain->QueryInterface(IID_PPV_ARGS(&swapChain3))))
            {
                AddUnique(ResizeBuffers1, GetVirtualFunction(swapChain3, ResizeBuffers1Index));
                swapChain3->Release();
            }
        }

        static void AddUnique(std::vector<void*>& functions, void* function)
        {
            if (std::find(functions.begin(), functions.end(), function) == functions.end())
            {
                functions.push_back(function);
            }
        }
    };

    HWND CreateDummyWindow()
    {
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = DefWindowProcW;
        windowClass.hInstance = GetModuleHandleW(nullptr);
        windowClass.lpszClassName = L"DisableBuildingRestrictionsDummy";
        RegisterClassExW(&windowClass);

        return CreateWindowExW(0, windowClass.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr,
            nullptr, windowClass.hInstance, nullptr);
    }

    void FindDx11Functions(SwapChainFunctions& functions)
    {
        HWND window = CreateDummyWindow();

        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferCount = 1;
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = window;
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        IDXGISwapChain* swapChain = nullptr;
        ID3D11Device* device = nullptr;
        ID3D11DeviceContext* context = nullptr;

        if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                D3D11_SDK_VERSION, &desc, &swapChain, &device, nullptr, &context)))
        {
            functions.Add(swapChain);
        }

        SafeRelease(swapChain);
        SafeRelease(context);
        SafeRelease(device);
        DestroyWindow(window);
    }

    void FindDx12Functions(SwapChainFunctions& functions)
    {
        HWND window = CreateDummyWindow();

        ID3D12Device* device = nullptr;
        ID3D12CommandQueue* queue = nullptr;
        IDXGIFactory2* factory = nullptr;
        IDXGISwapChain1* swapChain = nullptr;

        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;

        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = 100;
        desc.Height = 100;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

        if (SUCCEEDED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))) &&
            SUCCEEDED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))))
        {
            functions.ExecuteCommandLists = GetVirtualFunction(queue, ExecuteCommandListsIndex);

            if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) &&
                SUCCEEDED(factory->CreateSwapChainForHwnd(queue, window, &desc, nullptr, nullptr, &swapChain)))
            {
                functions.Add(swapChain);
            }
        }

        SafeRelease(swapChain);
        SafeRelease(factory);
        SafeRelease(queue);
        SafeRelease(device);
        DestroyWindow(window);
    }

    template <typename Hook>
    bool CreateHook(void* target)
    {
        return MH_CreateHook(target, reinterpret_cast<void*>(&Hook::Detour), reinterpret_cast<void**>(&Hook::Original)) == MH_OK;
    }

    // Hooks up to two distinct implementations of a function
    template <template <int> class Hook>
    bool CreateHooks(const std::vector<void*>& targets)
    {
        bool created = true;

        if (targets.size() > 0)
        {
            created &= CreateHook<Hook<0>>(targets[0]);
        }

        if (targets.size() > 1)
        {
            created &= CreateHook<Hook<1>>(targets[1]);
        }

        return created;
    }

    bool InstallHooks()
    {
        // The hooks point into this DLL, which must stay loaded even if UE4SS reloads the Lua mod
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&InstallHooks), &self);

        SwapChainFunctions functions;
        FindDx12Functions(functions);
        FindDx11Functions(functions);

        if (functions.Present.empty() || MH_Initialize() != MH_OK)
        {
            return false;
        }

        bool created = CreateHooks<PresentHook>(functions.Present) && CreateHooks<Present1Hook>(functions.Present1) &&
                       CreateHooks<ResizeBuffersHook>(functions.ResizeBuffers) &&
                       CreateHooks<ResizeBuffers1Hook>(functions.ResizeBuffers1);

        if (functions.ExecuteCommandLists != nullptr)
        {
            created &= MH_CreateHook(functions.ExecuteCommandLists, reinterpret_cast<void*>(&ExecuteCommandListsDetour),
                           reinterpret_cast<void**>(&OriginalExecuteCommandLists)) == MH_OK;
        }

        if (!created || MH_EnableHook(MH_ALL_HOOKS) != MH_OK)
        {
            MH_Uninitialize();
            return false;
        }

        return true;
    }
}

namespace Overlay
{
    bool Start()
    {
        static const bool isStarted = InstallHooks();
        return isStarted;
    }
}
