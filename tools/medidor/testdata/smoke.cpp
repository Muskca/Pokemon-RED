// Synthetic Windows-only smoke test. Never distributed as the emulator.
#include <windows.h>
#include <d3d11.h>
#include <fstream>
#include <string>
#pragma comment(lib,"d3d11.lib")
int main(){
    char profile[24]{};
    if (!GetEnvironmentVariableA("RED_GL_BUFFERS",profile,sizeof(profile))) return 2;
    CreateDirectoryA("user/log",nullptr);
    std::ofstream out("user/log/azahar_log.txt");
    out << "[   0.002000] Core <Info> test: private fixture\n";
    out << "[   0.005000] Render.OpenGL <Info> test: RED4 frames_us=16667,100000,250000,500000,501000\n";
    out << "[   0.005000] Render.OpenGL <Info> test: RED4 setup stream=vertex bytes=33554432 regions=2 persistent=true padded=true\n";
    out.close();
    HWND w = CreateWindowW(L"STATIC",L"Test swap chain",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                            CW_USEDEFAULT,CW_USEDEFAULT,320,240,nullptr,nullptr,nullptr,nullptr);
    DXGI_SWAP_CHAIN_DESC d{};
    d.BufferDesc.Width=256; d.BufferDesc.Height=128; d.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count=1; d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT; d.BufferCount=2;
    d.OutputWindow=w;d.Windowed=true;
    IDXGISwapChain* swap=nullptr;
    ID3D11Device* dev=nullptr;
    ID3D11DeviceContext* ctx=nullptr;
    HRESULT hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
                      D3D11_SDK_VERSION,&d,&swap,&dev,nullptr,&ctx);
    std::ofstream result("synthetic.txt");
    result << "WARP creation hr=" << hr << std::endl;
    if (FAILED(hr)) {Sleep(3000);return 0;}
    ID3D11Texture2D* texture=nullptr;
    ID3D11RenderTargetView* view=nullptr;
    swap->GetBuffer(0,IID_PPV_ARGS(&texture));
    if(texture)dev->CreateRenderTargetView(texture,nullptr,&view);
    for(int i=0;i<170;i++){
        MSG msg;
        while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE))DispatchMessage(&msg);
        float color[]={0.2f,i/340.0f,0.5f,1};
        if(view)ctx->ClearRenderTargetView(view,color);
        const auto status=swap->Present(0,0);
        if (i==0 || i==169)result << "Present hr=" << status << std::endl;
        Sleep(i==90?650:20);
    }
    return 0;
}
