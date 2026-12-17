#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <d3d8.h>
#include <dsound.h>
#include <objbase.h>
#include <vector>
#include <fstream>
#include <cstdio>
int main(){
 WNDCLASSA wc={};wc.lpfnWndProc=DefWindowProcA;wc.hInstance=GetModuleHandleA(0);wc.lpszClassName="SHARSubtitleTest";RegisterClassA(&wc);
 HWND hwnd=CreateWindowA(wc.lpszClassName,"Hit & Run subtitle playback test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,50,50,960,720,0,0,wc.hInstance,0);
 IDirect3D8*d=Direct3DCreate8(D3D_SDK_VERSION);if(!d){puts("FAIL: Direct3DCreate8");return 2;}
 D3DPRESENT_PARAMETERS pp={};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;pp.BackBufferFormat=D3DFMT_UNKNOWN;pp.hDeviceWindow=hwnd;
 IDirect3DDevice8*dev=nullptr;HRESULT hr=d->CreateDevice(0,D3DDEVTYPE_HAL,hwnd,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&dev);if(FAILED(hr)){printf("FAIL: CreateDevice %lx\n",hr);return 3;}
 CoInitialize(0);IDirectSound8*sound=nullptr;hr=CoCreateInstance(CLSID_DirectSound8,nullptr,CLSCTX_INPROC_SERVER,IID_IDirectSound8,(void**)&sound);if(FAILED(hr)){printf("FAIL: CoCreateInstance %lx\n",hr);return 4;}
 sound->Initialize(nullptr);sound->SetCooperativeLevel(hwnd,DSSCL_PRIORITY);
 std::ifstream file("sample.pcm",std::ios::binary);std::vector<char> pcm((std::istreambuf_iterator<char>(file)),{});if(pcm.empty())return 5;
 WAVEFORMATEX fmt={WAVE_FORMAT_PCM,1,24000,48000,2,16,0};DSBUFFERDESC desc={};desc.dwSize=sizeof(desc);desc.dwFlags=DSBCAPS_GLOBALFOCUS|DSBCAPS_GETCURRENTPOSITION2;desc.dwBufferBytes=pcm.size();desc.lpwfxFormat=&fmt;
 IDirectSoundBuffer*buf=nullptr;hr=sound->CreateSoundBuffer(&desc,&buf,nullptr);if(FAILED(hr)){printf("FAIL: CreateSoundBuffer %lx\n",hr);return 6;}
 void*a,*b;DWORD na,nb;buf->Lock(0,pcm.size(),&a,&na,&b,&nb,0);memcpy(a,pcm.data(),na);if(nb)memcpy(b,pcm.data()+na,nb);buf->Unlock(a,na,b,nb);buf->SetCurrentPosition(0);buf->Play(0,0,0);
 DWORD start=GetTickCount();bool repeated=false;
 while(GetTickCount()-start<14000){MSG msg;while(PeekMessageA(&msg,0,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageA(&msg);}dev->Clear(0,0,D3DCLEAR_TARGET,0xff153047,1,0);dev->BeginScene();dev->EndScene();dev->Present(0,0,0,0);
  if(!repeated&&GetTickCount()-start>7000){buf->Stop();buf->SetCurrentPosition(0);buf->Play(0,0,0);repeated=true;}Sleep(16);
 }
 buf->Stop();buf->Release();sound->Release();dev->Release();d->Release();CoUninitialize();puts("PASS: D3D8 rendering and DirectSound playback/replay completed");return 0;
}
