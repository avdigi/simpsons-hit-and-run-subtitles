// Integration tests use real D3D8/DirectSound objects under Windows or Wine.
// The mod source is compiled into this test so we can assert internal state.
#include "../src/subtitles.cpp"
#include <cassert>
static void check(bool ok,const char*what){if(!ok){printf("FAIL: %s\n",what);exit(1);}printf("PASS: %s\n",what);}
int main(){
 setvbuf(stdout,nullptr,_IONBF,0);
 WNDCLASSA wc={};wc.lpfnWndProc=DefWindowProcA;wc.hInstance=GetModuleHandleA(0);wc.lpszClassName="SubtitleIntegration";RegisterClassA(&wc);
 HWND wnd=CreateWindowA(wc.lpszClassName,"Subtitle integration",WS_OVERLAPPEDWINDOW,0,0,800,600,0,0,wc.hInstance,0);
 auto*d=Direct3DCreate8(D3D_SDK_VERSION);check(d,"D3D factory");D3DPRESENT_PARAMETERS pp={};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;pp.hDeviceWindow=wnd;
 IDirect3DDevice8*dev=nullptr;check(SUCCEEDED(d->CreateDevice(0,D3DDEVTYPE_HAL,wnd,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&dev)),"D3D device");
 std::ifstream file("sample.pcm",std::ios::binary);std::vector<char>pcm((std::istreambuf_iterator<char>(file)),{});check(!pcm.empty(),"real game dialogue fixture");
 CoInitialize(0);IDirectSound8*ds=nullptr;check(SUCCEEDED(CoCreateInstance(CLSID_DirectSound8,0,CLSCTX_INPROC_SERVER,IID_IDirectSound8,(void**)&ds)),"DirectSound COM hook");ds->Initialize(0);ds->SetCooperativeLevel(wnd,DSSCL_NORMAL);
 WAVEFORMATEX fmt={WAVE_FORMAT_PCM,1,24000,48000,2,16,0};DSBUFFERDESC desc={};desc.dwSize=sizeof(desc);desc.dwFlags=DSBCAPS_GLOBALFOCUS;desc.dwBufferBytes=pcm.size();desc.lpwfxFormat=&fmt;IDirectSoundBuffer*buf=nullptr;
 check(SUCCEEDED(ds->CreateSoundBuffer(&desc,&buf,0)),"PCM buffer creation");void*a,*b;DWORD na,nb;buf->Lock(0,pcm.size(),&a,&na,&b,&nb,0);memcpy(a,pcm.data(),na);if(nb)memcpy(b,pcm.data()+na,nb);buf->Unlock(a,na,b,nb);
 check(buffers.count(buf)&&buffers.at(buf).events.size()==1,"exact recording recognized once before playback");check(captions().empty(),"preloaded audio does not display");
 buf->SetCurrentPosition(0);check(buffers.at(buf).events.size()==1,"seek preserves recognition from cached PCM");buf->Play(0,0,0);Sleep(100);auto c=captions();check(c.find(L"Seymour, what are you doing?")!=std::wstring::npos,"caption follows real playback cursor");
 dev->SetRenderState(D3DRS_FOGENABLE,TRUE);dev->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);render(dev);DWORD fog=0,z=0;dev->GetRenderState(D3DRS_FOGENABLE,&fog);dev->GetRenderState(D3DRS_ZWRITEENABLE,&z);check(fog&&z,"overlay restores game render state");check(texture&&drawH>0,"subtitle texture rendered");
 // Export the generated caption texture (an artifact, not a desktop screenshot).
 D3DLOCKED_RECT lr;check(SUCCEEDED(texture->LockRect(0,&lr,nullptr,D3DLOCK_READONLY)),"read generated caption texture");
 BITMAPFILEHEADER fh={};BITMAPINFOHEADER ih={};ih.biSize=40;ih.biWidth=texW;ih.biHeight=-int(drawH);ih.biPlanes=1;ih.biBitCount=32;ih.biSizeImage=texW*drawH*4;fh.bfType=0x4d42;fh.bfOffBits=54;fh.bfSize=54+ih.biSizeImage;
 std::ofstream out("caption-texture.bmp",std::ios::binary);out.write((char*)&fh,sizeof(fh));out.write((char*)&ih,sizeof(ih));for(UINT y=0;y<drawH;y++)out.write((char*)lr.pBits+y*lr.Pitch,texW*4);out.close();texture->UnlockRect(0);
 buf->Stop();IDirectSoundBuffer*copy=nullptr;check(SUCCEEDED(ds->DuplicateSoundBuffer(buf,&copy)),"duplicate voice buffer");check(buffers.count(copy)&&!buffers.at(copy).events.empty(),"duplicate retains subtitle identity");copy->Play(0,0,0);Sleep(80);check(!captions().empty(),"duplicate playback captions");copy->Stop();copy->Release();
 IDirectSoundBuffer8*extended=nullptr;check(SUCCEEDED(buf->QueryInterface(IID_IDirectSoundBuffer8,(void**)&extended)),"buffer8 interface");extended->SetCurrentPosition(0);extended->Play(0,0,0);Sleep(80);check(!captions().empty(),"buffer8 interface captions");extended->Stop();extended->Release();
 check(captions().empty(),"stopped or paused dialogue disappears");buf->SetCurrentPosition(0);buf->Play(0,0,0);Sleep(80);check(!captions().empty(),"same line replays with captions");buf->Stop();
 BinkHeader movie={640,480,1157,151,150,2997,100};binks[&movie]="fmv1a";activeBink=&movie;
 auto movieCaption=captions();check(movieCaption.find(L"Krusty:")!=std::wstring::npos,"movie caption uses Bink frame timestamp");Sleep(50);check(captions()==movieCaption,"paused movie frame holds caption");movie.frameNum=1;check(captions().empty(),"movie seek removes previous caption");activeBink=nullptr;binks.clear();
 HMODULE bink=LoadLibraryA("../../The Simpsons - Hit & Run/binkw32.dll");check(bink!=nullptr,"load original game Bink decoder");
 realOpen=(BinkOpen)GetProcAddress(bink,"_BinkOpen@8");realClose=(BinkClose)GetProcAddress(bink,"_BinkClose@4");realDoFrame=(BinkDoFrame)GetProcAddress(bink,"_BinkDoFrame@4");
 auto nextFrame=(void(WINAPI*)(void*))GetProcAddress(bink,"_BinkNextFrame@4");check(realOpen&&realClose&&realDoFrame&&nextFrame,"original Bink entry points");
 void*actual=binkOpen("../../The Simpsons - Hit & Run/movies/fmv1A.rmv",0);check(actual!=nullptr,"open actual story movie");auto*header=(BinkHeader*)actual;
 check(header->width==640&&header->height==480&&header->frameRate==2997&&header->frameRateDiv==100,"actual Bink header layout and frame rate");
 for(int frame=1;frame<151;frame++){binkDoFrame(actual);nextFrame(actual);}binkDoFrame(actual);check(captions().find(L"Krusty:")!=std::wstring::npos,"actual decoded story movie selects Krusty caption");
 binkClose(actual);check(activeBink==nullptr&&captions().empty(),"closing actual movie clears captions");FreeLibrary(bink);
 buf->Release();check(!buffers.count(buf),"released audio buffer removed");clearTexture();ds->Release();dev->Release();d->Release();CoUninitialize();puts("ALL RUNTIME TESTS PASSED");
}
