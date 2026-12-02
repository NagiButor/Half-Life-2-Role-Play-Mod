// Per-HWND Windows.Graphics.Capture fallback for D3D9Ex SDL2 windows (hl2_win64.exe)
// Strictly captures ONLY the target HWND via IGraphicsCaptureItemInterop::CreateForWindow
// (never desktop / monitor capture). Forces alpha=255 for X8R8G8B8 D3D9Ex swapchains.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wincodec.h>
#include <inspectable.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <thread>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")

namespace winrt_cap = winrt::Windows::Graphics::Capture;
namespace winrt_dx = winrt::Windows::Graphics::DirectX;
namespace winrt_d3d = winrt::Windows::Graphics::DirectX::Direct3D11;

struct __declspec(uuid("A9B3D012-3DF2-4EE3-B8D1-8695F457D3C1")) IDirect3DDxgiInterfaceAccess : ::IUnknown
{
    virtual HRESULT __stdcall GetInterface(GUID const& id, void** object) = 0;
};

static bool WritePngBGRA(const wchar_t* outPath, int width, int height, const uint8_t* bgra)
{
    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (FAILED(hr) || !factory) return false;

    bool ok = false;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;

    if (SUCCEEDED(factory->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromFilename(outPath, GENERIC_WRITE)) &&
        SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
        SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
        SUCCEEDED(frame->Initialize(nullptr)) &&
        SUCCEEDED(frame->SetSize((UINT)width, (UINT)height)))
    {
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
        if (SUCCEEDED(frame->SetPixelFormat(&fmt)) &&
            SUCCEEDED(frame->WritePixels((UINT)height, (UINT)(width * 4), (UINT)(width * height * 4), const_cast<BYTE*>(bgra))) &&
            SUCCEEDED(frame->Commit()) &&
            SUCCEEDED(encoder->Commit()))
        {
            ok = true;
        }
    }

    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    factory->Release();
    return ok;
}

static int CaptureOnWorkerThread(HWND hWnd, const wchar_t* outPath, int* outW, int* outH)
{
    if (!IsWindow(hWnd) || !outPath) return -1;

    try
    {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);

        auto interop = winrt::get_activation_factory<winrt_cap::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        winrt_cap::GraphicsCaptureItem item{ nullptr };
        HRESULT hr = interop->CreateForWindow(hWnd, winrt::guid_of<winrt_cap::GraphicsCaptureItem>(), winrt::put_abi(item));
        if (FAILED(hr) || !item) return -2;

        auto size = item.Size();
        if (size.Width <= 0 || size.Height <= 0)
        {
            // Some hosts report 0x0 before DWM has composed the window; fall back to the HWND rect
            RECT wr{};
            if (!GetWindowRect(hWnd, &wr)) return -3;
            size.Width = wr.right - wr.left;
            size.Height = wr.bottom - wr.top;
            if (size.Width <= 0 || size.Height <= 0) return -3;
        }

        winrt::com_ptr<ID3D11Device> d3dDevice;
        winrt::com_ptr<ID3D11DeviceContext> d3dContext;
        D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
        hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
            D3D11_SDK_VERSION, d3dDevice.put(), &fl, d3dContext.put());
        if (FAILED(hr)) return -4;

        auto dxgiDevice = d3dDevice.as<IDXGIDevice>();
        winrt::com_ptr<::IInspectable> inspectableDevice;
        hr = CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice.get(), inspectableDevice.put());
        if (FAILED(hr)) return -5;
        auto winrtDevice = inspectableDevice.as<winrt_d3d::IDirect3DDevice>();

        HANDLE frameEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        auto pool = winrt_cap::Direct3D11CaptureFramePool::CreateFreeThreaded(
            winrtDevice, winrt_dx::DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, size);
        auto session = pool.CreateCaptureSession(item);

        try { session.IsCursorCaptureEnabled(false); } catch (...) {}
        try { session.IsBorderRequired(false); } catch (...) {}

        auto revoker = pool.FrameArrived(winrt::auto_revoke, [frameEvent](auto&&, auto&&) {
            SetEvent(frameEvent);
        });

        session.StartCapture();

        // Wait for up to 2 frames so DWM delivers a fresh SwapChain frame if the first is empty
        int rc = -6;
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            if (WaitForSingleObject(frameEvent, 1500) != WAIT_OBJECT_0)
                break;

            ResetEvent(frameEvent);
            auto frame = pool.TryGetNextFrame();
            if (!frame) continue;

            auto surface = frame.Surface();
            auto access = surface.as<IDirect3DDxgiInterfaceAccess>();
            winrt::com_ptr<ID3D11Texture2D> srcTex;
            if (FAILED(access->GetInterface(IID_PPV_ARGS(srcTex.put()))) || !srcTex)
            {
                frame.Close();
                continue;
            }

            D3D11_TEXTURE2D_DESC desc{};
            srcTex->GetDesc(&desc);
            int w = (int)desc.Width;
            int h = (int)desc.Height;
            if (w <= 0 || h <= 0)
            {
                frame.Close();
                continue;
            }

            D3D11_TEXTURE2D_DESC stageDesc = desc;
            stageDesc.Usage = D3D11_USAGE_STAGING;
            stageDesc.BindFlags = 0;
            stageDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            stageDesc.MiscFlags = 0;

            winrt::com_ptr<ID3D11Texture2D> stageTex;
            if (FAILED(d3dDevice->CreateTexture2D(&stageDesc, nullptr, stageTex.put())))
            {
                frame.Close();
                break;
            }

            d3dContext->CopyResource(stageTex.get(), srcTex.get());
            frame.Close();

            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(d3dContext->Map(stageTex.get(), 0, D3D11_MAP_READ, 0, &mapped)))
                break;

            std::vector<uint8_t> pixels((size_t)w * (size_t)h * 4);
            uint64_t rgbSum = 0;
            for (int y = 0; y < h; ++y)
            {
                const uint8_t* srcRow = static_cast<const uint8_t*>(mapped.pData) + (size_t)y * mapped.RowPitch;
                uint8_t* dstRow = pixels.data() + (size_t)y * (size_t)w * 4;
                memcpy(dstRow, srcRow, (size_t)w * 4);
                for (int x = 0; x < w; ++x)
                {
                    rgbSum += dstRow[x * 4 + 0] + dstRow[x * 4 + 1] + dstRow[x * 4 + 2];
                    dstRow[x * 4 + 3] = 255; // Force opaque alpha for D3D9Ex X8R8G8B8 surfaces
                }
            }
            d3dContext->Unmap(stageTex.get(), 0);

            if (rgbSum == 0 && attempt == 0)
            {
                Sleep(50);
                continue;
            }

            if (WritePngBGRA(outPath, w, h, pixels.data()))
            {
                if (outW) *outW = w;
                if (outH) *outH = h;
                rc = 0;
            }
            else
            {
                rc = -7;
            }
            break;
        }

        revoker.revoke();
        session.Close();
        pool.Close();
        CloseHandle(frameEvent);
        return rc;
    }
    catch (...)
    {
        return -99;
    }
}

extern "C" __declspec(dllexport) int CaptureWindowWGC(HWND hWnd, const wchar_t* outPngPath, int* outW, int* outH)
{
    int result = -1;
    std::thread worker([&]() {
        result = CaptureOnWorkerThread(hWnd, outPngPath, outW, outH);
    });
    worker.join();
    return result;
}
