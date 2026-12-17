#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d8.h>
#include <mmsystem.h>
#include <dsound.h>
#include <objbase.h>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <mutex>
#include <algorithm>
#include <cmath>

// API-level hooks: no hard-coded game addresses or changes to game archives.
namespace {
std::recursive_mutex mutex;
std::string base;
bool enabled=true, diagnostic=false;
struct Page { double start,end; std::wstring text; };
struct Track { std::string name; uint32_t rate=0,samples=0,channels=1; std::vector<Page> pages; };
struct Signature { uint32_t track,sample; };
std::vector<Track> tracks;
std::unordered_map<uint64_t,Signature> signatures;
std::map<std::string,std::vector<Page>> movies;
std::wstring utf8(const std::string&s) {
 int n=MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),nullptr,0);
 std::wstring w(n,0);if(n)MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),w.data(),n);return w;
}
void log(const std::string&s) {
 std::ofstream f(base+"Subtitles\\runtime.log",std::ios::app);f<<GetTickCount()<<" "<<s<<"\n";
}
std::vector<std::string> fields(const std::string&s) {
 std::vector<std::string> v;size_t a=0,b;while((b=s.find('\t',a))!=std::string::npos){v.push_back(s.substr(a,b-a));a=b+1;}v.push_back(s.substr(a));return v;
}
void loadData() {
 char path[MAX_PATH];GetModuleFileNameA(nullptr,path,MAX_PATH);base=path;
 base=base.substr(0,base.find_last_of("\\/")+1);
 std::string ini=base+"Subtitles\\settings.ini";
 enabled=GetPrivateProfileIntA("Subtitles","Enabled",1,ini.c_str())!=0;
 diagnostic=GetPrivateProfileIntA("Subtitles","Diagnostic",0,ini.c_str())!=0;
 std::ifstream f(base+"Subtitles\\tracks.tsv");std::string s;
 while(std::getline(f,s)){if(!s.empty()&&s.back()=='\r')s.pop_back();auto v=fields(s);if(v.size()!=5)continue;
  tracks.push_back({v[0],uint32_t(std::stoul(v[1])),uint32_t(std::stoul(v[2])),uint32_t(std::stoul(v[3])),{}});
 }
 f.close();f.open(base+"Subtitles\\pages.tsv");
 while(std::getline(f,s)){if(!s.empty()&&s.back()=='\r')s.pop_back();auto v=fields(s);if(v.size()!=4)continue;auto i=std::stoul(v[0]);if(i<tracks.size())tracks[i].pages.push_back({std::stod(v[1]),std::stod(v[2]),utf8(v[3])});}
 std::ifstream b(base+"Subtitles\\signatures.bin",std::ios::binary);char magic[8]={};b.read(magic,8);
 if(std::string(magic,8)!="SHARSIG1")throw std::runtime_error("invalid signature database");
 uint32_t count=0;b.read((char*)&count,4);if(count>10000000)throw std::runtime_error("oversized signature database");signatures.reserve(count);
 for(uint32_t i=0;i<count;i++){uint64_t h;Signature sig;b.read((char*)&h,8);b.read((char*)&sig,8);if(!b||sig.track>=tracks.size())throw std::runtime_error("invalid signature record");signatures.emplace(h,sig);}
 f.close();f.open(base+"Subtitles\\movies.tsv");
 while(std::getline(f,s)){if(!s.empty()&&s.back()=='\r')s.pop_back();auto v=fields(s);if(v.size()==4)movies[v[0]].push_back({std::stod(v[1]),std::stod(v[2]),utf8(v[3])});}
 log("Loaded "+std::to_string(tracks.size())+" tracks and "+std::to_string(signatures.size())+" signatures");
}
void* replace(void**slot,void*fn){DWORD old;if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old))return nullptr;void*p=*slot;*slot=fn;VirtualProtect(slot,sizeof(void*),old,&old);return p;}
void* importHook(HMODULE mod,const char*name,void*fn){
 if(!mod)return nullptr;auto b=(unsigned char*)mod;auto dos=(IMAGE_DOS_HEADER*)b;auto nt=(IMAGE_NT_HEADERS*)(b+dos->e_lfanew);
 auto dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];if(!dir.VirtualAddress)return nullptr;
 for(auto d=(IMAGE_IMPORT_DESCRIPTOR*)(b+dir.VirtualAddress);d->Name;d++){
  if(!d->OriginalFirstThunk)continue;auto names=(IMAGE_THUNK_DATA*)(b+d->OriginalFirstThunk);auto slots=(IMAGE_THUNK_DATA*)(b+d->FirstThunk);
  for(;names->u1.AddressOfData;names++,slots++){if(IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))continue;auto n=(IMAGE_IMPORT_BY_NAME*)(b+names->u1.AddressOfData);if(strcmp((char*)n->Name,name)==0)return replace((void**)&slots->u1.Function,fn);}
 }return nullptr;
}

struct Event { uint32_t track; int64_t start; };
struct Buffer { DWORD bytes=0,align=2,rate=24000;WORD channels=1;DWORD lastCursor=0,lockOffset=0;int64_t position=0;bool playing=false;std::vector<Event> events; std::vector<unsigned char> shadow; };
std::map<IDirectSoundBuffer*,Buffer> buffers;
struct BufferHooks { void* release;void* lock;void* unlock;void* play;void* stop;void* seek; };
std::map<void**,BufferHooks> bufferHooks;
std::map<void**,void*> createBufferHooks;
std::map<void**,void*> duplicateBufferHooks;
void** vtable(void*p){return *(void***)p;}
void advance(IDirectSoundBuffer*p,Buffer&b){DWORD c=0;if(FAILED(p->GetCurrentPosition(&c,nullptr))||!b.bytes)return;b.position+=(c+b.bytes-b.lastCursor)%b.bytes;b.lastCursor=c;}
void scan(IDirectSoundBuffer*p,const void*ptr,DWORD size,DWORD offset){
 auto it=buffers.find(p);if(it==buffers.end()||!ptr)return;auto&b=it->second;
 if(b.channels!=1||size<64||!b.bytes)return; // Game dialogue and NIS are mono PCM16.
 if(b.playing)advance(p,b);
 const auto*pcm=(const uint16_t*)ptr;size_t n=size/2;uint64_t h=0,power=1;for(int j=0;j<31;j++)power*=65599;
 for(size_t j=0;j<n;j++){
  if(j>=32)h-=(uint64_t(pcm[j-32])+1)*power;
  h=h*65599+uint64_t(pcm[j])+1;
  if(j<31)continue;
  auto found=signatures.find(h);if(found==signatures.end())continue;auto sig=found->second;
  const auto&t=tracks[sig.track];if(t.rate!=b.rate||t.channels!=b.channels)continue;
  int64_t at;
  // Locate the recognized PCM window on the playback timeline, not the file-read clock.
  DWORD ring=(offset+DWORD((j-31)*2))%b.bytes;
  if(b.playing)at=b.position+(ring+b.bytes-b.lastCursor)%b.bytes;
  else at=ring;
  int64_t start=at-int64_t(sig.sample)*b.align;
  bool exists=false;
  for(auto&e:b.events)if(e.track==sig.track&&std::llabs(e.start-start)<int64_t(b.align*128)){exists=true;break;}
  if(!exists){
   // A short and extended conversation can share an identical opening recording.
   // A later unique match promotes the same start time to the extended track.
   for(auto&e:b.events)if(std::llabs(e.start-start)<int64_t(b.align*128)){
    if(tracks[e.track].samples>=t.samples){exists=true;break;}
    e.track=sig.track;exists=true;break;
   }
   if(exists)continue;
   b.events.push_back({sig.track,start});if(diagnostic)log("recognized "+t.name+" at "+std::to_string(start));}
 }
}
ULONG WINAPI releaseBuffer(IDirectSoundBuffer*p){std::lock_guard<std::recursive_mutex>g(mutex);auto f=(ULONG(WINAPI*)(IDirectSoundBuffer*))bufferHooks.at(vtable(p)).release;ULONG n=f(p);if(!n)buffers.erase(p);return n;}
HRESULT WINAPI lockBuffer(IDirectSoundBuffer*p,DWORD offset,DWORD size,LPVOID*a,LPDWORD na,LPVOID*b,LPDWORD nb,DWORD flags){
 std::lock_guard<std::recursive_mutex>g(mutex);auto f=(HRESULT(WINAPI*)(IDirectSoundBuffer*,DWORD,DWORD,LPVOID*,LPDWORD,LPVOID*,LPDWORD,DWORD))bufferHooks.at(vtable(p)).lock;
 HRESULT hr=f(p,offset,size,a,na,b,nb,flags);if(SUCCEEDED(hr)){auto i=buffers.find(p);if(i!=buffers.end()){if(flags&DSBLOCK_FROMWRITECURSOR)p->GetCurrentPosition(nullptr,&offset);if(flags&DSBLOCK_ENTIREBUFFER)offset=0;i->second.lockOffset=offset;}}return hr;
}
HRESULT WINAPI unlockBuffer(IDirectSoundBuffer*p,LPVOID a,DWORD na,LPVOID b,DWORD nb){
 std::lock_guard<std::recursive_mutex>g(mutex);auto f=(HRESULT(WINAPI*)(IDirectSoundBuffer*,LPVOID,DWORD,LPVOID,DWORD))bufferHooks.at(vtable(p)).unlock;
 auto i=buffers.find(p);if(i!=buffers.end()){auto&x=i->second;
  if(a&&x.lockOffset+na<=x.bytes)memcpy(x.shadow.data()+x.lockOffset,a,na);if(b&&nb<=x.bytes)memcpy(x.shadow.data(),b,nb);
  scan(p,a,na,x.lockOffset);scan(p,b,nb,0);}return f(p,a,na,b,nb);
}
HRESULT WINAPI playBuffer(IDirectSoundBuffer*p,DWORD a,DWORD b,DWORD c){
 std::lock_guard<std::recursive_mutex>g(mutex);auto f=(HRESULT(WINAPI*)(IDirectSoundBuffer*,DWORD,DWORD,DWORD))bufferHooks.at(vtable(p)).play;
 HRESULT hr=f(p,a,b,c);auto i=buffers.find(p);if(SUCCEEDED(hr)&&i!=buffers.end()){auto&x=i->second;x.playing=true;p->GetCurrentPosition(&x.lastCursor,nullptr);if(diagnostic)log("buffer play");}return hr;
}
HRESULT WINAPI stopBuffer(IDirectSoundBuffer*p){std::lock_guard<std::recursive_mutex>g(mutex);auto f=(HRESULT(WINAPI*)(IDirectSoundBuffer*))bufferHooks.at(vtable(p)).stop;auto i=buffers.find(p);if(i!=buffers.end()){advance(p,i->second);i->second.playing=false;}return f(p);}
HRESULT WINAPI seekBuffer(IDirectSoundBuffer*p,DWORD pos){std::lock_guard<std::recursive_mutex>g(mutex);auto f=(HRESULT(WINAPI*)(IDirectSoundBuffer*,DWORD))bufferHooks.at(vtable(p)).seek;HRESULT hr=f(p,pos);auto i=buffers.find(p);if(SUCCEEDED(hr)&&i!=buffers.end()){auto&b=i->second;b.position=pos;b.lastCursor=pos;b.events.clear();bool playing=b.playing;b.playing=false;scan(p,b.shadow.data(),b.bytes,0);b.playing=playing;}return hr;}
void hookBuffer(IDirectSoundBuffer*p,const DSBUFFERDESC*desc){
 if(!p||!desc->lpwfxFormat||desc->lpwfxFormat->wFormatTag!=WAVE_FORMAT_PCM||desc->lpwfxFormat->wBitsPerSample!=16)return;
 const auto&w=*desc->lpwfxFormat;Buffer state;state.bytes=desc->dwBufferBytes;state.align=w.nBlockAlign;state.rate=w.nSamplesPerSec;state.channels=w.nChannels;state.shadow.resize(state.bytes);buffers[p]=std::move(state);
 void**v=vtable(p);if(bufferHooks.count(v))return;
 BufferHooks h{v[2],v[11],v[19],v[12],v[18],v[13]};bufferHooks[v]=h;
 replace(v+2,(void*)releaseBuffer);replace(v+11,(void*)lockBuffer);replace(v+19,(void*)unlockBuffer);replace(v+12,(void*)playBuffer);replace(v+18,(void*)stopBuffer);replace(v+13,(void*)seekBuffer);
 log("DirectSound buffer hooks installed");
}
HRESULT WINAPI createBuffer(IDirectSound*p,LPCDSBUFFERDESC desc,LPDIRECTSOUNDBUFFER*out,LPUNKNOWN outer){
 std::lock_guard<std::recursive_mutex>g(mutex);auto f=(HRESULT(WINAPI*)(IDirectSound*,LPCDSBUFFERDESC,LPDIRECTSOUNDBUFFER*,LPUNKNOWN))createBufferHooks.at(vtable(p));HRESULT hr=f(p,desc,out,outer);if(SUCCEEDED(hr))hookBuffer(*out,desc);return hr;
}
HRESULT WINAPI duplicateBuffer(IDirectSound*p,IDirectSoundBuffer*source,IDirectSoundBuffer**out){
 std::lock_guard<std::recursive_mutex>g(mutex);auto f=(HRESULT(WINAPI*)(IDirectSound*,IDirectSoundBuffer*,IDirectSoundBuffer**))duplicateBufferHooks.at(vtable(p));
 HRESULT hr=f(p,source,out);auto i=buffers.find(source);if(SUCCEEDED(hr)&&out&&*out&&i!=buffers.end()){
  buffers[*out]=i->second;auto&b=buffers[*out];b.playing=false;b.position=0;b.lastCursor=0;b.events.clear();scan(*out,b.shadow.data(),b.bytes,0);
 }return hr;
}
void hookSound(void*p){void**v=vtable(p);if(createBufferHooks.count(v))return;createBufferHooks[v]=v[3];duplicateBufferHooks[v]=v[5];replace(v+3,(void*)createBuffer);replace(v+5,(void*)duplicateBuffer);log("DirectSound creation hooked");}
using CoCreate=HRESULT(WINAPI*)(REFCLSID,LPUNKNOWN,DWORD,REFIID,LPVOID*);
CoCreate realCoCreate=nullptr;
HRESULT WINAPI coCreate(REFCLSID cls,LPUNKNOWN outer,DWORD ctx,REFIID iid,LPVOID*out){
 if(diagnostic)log("CoCreate IID="+std::to_string(iid.Data1));HRESULT hr=realCoCreate(cls,outer,ctx,iid,out);if(SUCCEEDED(hr)&&out&&*out&&(iid==IID_IDirectSound||iid==IID_IDirectSound8)){std::lock_guard<std::recursive_mutex>g(mutex);hookSound(*out);}return hr;
}
// Bink's public header starts with these seven U32 fields.
struct BinkHeader { uint32_t width,height,frames,frameNum,lastFrame,frameRate,frameRateDiv; };
using BinkOpen=void*(WINAPI*)(const char*,uint32_t);using BinkClose=void(WINAPI*)(void*);using BinkDoFrame=int(WINAPI*)(void*);
BinkOpen realOpen=nullptr;BinkClose realClose=nullptr;BinkDoFrame realDoFrame=nullptr;
std::map<void*,std::string> binks;void*activeBink=nullptr;
void* WINAPI binkOpen(const char*name,uint32_t flags){void*p=realOpen(name,flags);if(p&&!(flags&0x04000000)){std::lock_guard<std::recursive_mutex>g(mutex);std::string n=name;n=n.substr(n.find_last_of("\\/")+1);auto dot=n.find_last_of('.');if(dot!=std::string::npos)n.resize(dot);std::transform(n.begin(),n.end(),n.begin(),[](unsigned char c){return char(tolower(c));});binks[p]=n;log("Movie opened: "+n);}return p;}
void WINAPI binkClose(void*p){{std::lock_guard<std::recursive_mutex>g(mutex);binks.erase(p);if(activeBink==p)activeBink=nullptr;}realClose(p);}
int WINAPI binkDoFrame(void*p){int r=realDoFrame(p);std::lock_guard<std::recursive_mutex>g(mutex);if(binks.count(p))activeBink=p;return r;}
std::wstring captions(){
 std::vector<std::wstring> active;
 if(activeBink){auto i=binks.find(activeBink);if(i!=binks.end()){auto m=movies.find(i->second);if(m!=movies.end()){auto*h=(BinkHeader*)activeBink;double sec=h->frameRate?double(h->frameNum>0?h->frameNum-1:0)*h->frameRateDiv/h->frameRate:0;for(auto&p:m->second)if(sec>=p.start&&sec<p.end)active.push_back(p.text);}}}
 if(!activeBink)for(auto&kv:buffers){auto*p=kv.first;auto&b=kv.second;DWORD status=0;if(FAILED(p->GetStatus(&status)))continue;if(!(status&DSBSTATUS_PLAYING)){b.playing=false;continue;}if(!b.playing){p->GetCurrentPosition(&b.lastCursor,nullptr);b.playing=true;}advance(p,b);
  b.events.erase(std::remove_if(b.events.begin(),b.events.end(),[&](const Event&e){return b.position>e.start+int64_t(tracks[e.track].samples)*b.align+int64_t(b.rate)*b.align;}),b.events.end());
  for(auto&e:b.events){auto&t=tracks[e.track];double sec=double(b.position-e.start)/b.align/t.rate;for(auto&pg:t.pages)if(sec>=pg.start&&sec<pg.end&&std::find(active.begin(),active.end(),pg.text)==active.end())active.push_back(pg.text);}
 }
 std::wstring out;for(auto&s:active){if(!out.empty())out+=L"\n";out+=s;}return out;
}

// Rasterize with Windows GDI, then composite through D3D8 so fullscreen works.
IDirect3DTexture8*texture=nullptr;std::wstring cached;UINT texW=0,texH=0,drawH=0;IDirect3DDevice8*texDevice=nullptr;
void clearTexture(){if(texture)texture->Release();texture=nullptr;texDevice=nullptr;cached.clear();}
void makeTexture(IDirect3DDevice8*d,const std::wstring&text,UINT width,UINT height,int fontSize){
 if(texture&&texDevice==d&&cached==text&&texW==width&&texH==height)return;clearTexture();texW=width;texH=height;
 HDC dc=CreateCompatibleDC(nullptr);BITMAPINFO bi={};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=width;bi.bmiHeader.biHeight=-int(height);bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
 void*pixels=nullptr;HBITMAP bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);if(!bmp||!pixels){DeleteDC(dc);return;}auto old=SelectObject(dc,bmp);memset(pixels,0,width*height*4);
 HFONT font=nullptr;HGDIOBJ oldFont=nullptr;RECT r;
 for(;;){font=CreateFontW(-fontSize,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");oldFont=SelectObject(dc,font);r={16,8,LONG(width)-16,0};DrawTextW(dc,text.c_str(),int(text.size()),&r,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX|DT_CALCRECT);if(r.bottom<int(height*0.70)||fontSize<=12)break;SelectObject(dc,oldFont);DeleteObject(font);fontSize-=2;}
 drawH=std::min(height,UINT(r.bottom+10));r={16,8,LONG(width)-16,LONG(drawH)-8};SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));DrawTextW(dc,text.c_str(),int(text.size()),&r,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
 auto*px=(uint32_t*)pixels;for(UINT y=0;y<drawH;y++)for(UINT x=0;x<width;x++){auto&v=px[y*width+x];UINT lum=v&255; // white text over a translucent black rectangle
  UINT alpha=190+(lum*65)/255;UINT colour=lum*255/alpha;v=(alpha<<24)|(colour<<16)|(colour<<8)|colour;
 }
 if(SUCCEEDED(d->CreateTexture(width,height,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&texture))){D3DLOCKED_RECT lr;if(SUCCEEDED(texture->LockRect(0,&lr,nullptr,0))){for(UINT y=0;y<height;y++)memcpy((char*)lr.pBits+y*lr.Pitch,(char*)pixels+y*width*4,width*4);texture->UnlockRect(0);cached=text;texDevice=d;}else clearTexture();}
 SelectObject(dc,oldFont);DeleteObject(font);SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
}
void render(IDirect3DDevice8*d){
 D3DDEVICE_CREATION_PARAMETERS creation={};d->GetCreationParameters(&creation);
 if(GetForegroundWindow()==creation.hFocusWindow&&(GetAsyncKeyState(VK_F10)&1)){enabled=!enabled;log(enabled?"Subtitles enabled":"Subtitles disabled");}
 if(!enabled)return;auto text=captions();static std::wstring lastCaption;if(diagnostic&&text!=lastCaption){std::string ascii(text.begin(),text.end());log("caption: "+ascii);lastCaption=text;}if(text.empty())return;D3DVIEWPORT8 vp;if(FAILED(d->GetViewport(&vp)))return;
 // Power-of-two texture supports original D3D8-era GPUs; text scales with viewport.
 UINT w=512,h=256;while(w<vp.Width*0.86&&w<2048)w*=2;while(h<vp.Height&&h<2048)h*=2;
 makeTexture(d,text,w,h,std::max(16,int(vp.Height*0.034*w/(vp.Width*0.86))));if(!texture)return;DWORD state=0;if(FAILED(d->CreateStateBlock(D3DSBT_ALL,&state)))return;
 if(SUCCEEDED(d->BeginScene())){
  d->SetVertexShader(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1);d->SetPixelShader(0);
  d->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);d->SetRenderState(D3DRS_STENCILENABLE,FALSE);d->SetRenderState(D3DRS_SPECULARENABLE,FALSE);d->SetRenderState(D3DRS_CLIPPLANEENABLE,0);d->SetRenderState(D3DRS_ZENABLE,FALSE);d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);d->SetRenderState(D3DRS_LIGHTING,FALSE);d->SetRenderState(D3DRS_FOGENABLE,FALSE);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);d->SetRenderState(D3DRS_COLORWRITEENABLE,15);
  d->SetTexture(0,texture);d->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE);d->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE);d->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);d->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_MODULATE);d->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);d->SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);d->SetTextureStageState(0,D3DTSS_MINFILTER,D3DTEXF_LINEAR);d->SetTextureStageState(0,D3DTSS_MAGFILTER,D3DTEXF_LINEAR);d->SetTextureStageState(0,D3DTSS_ADDRESSU,D3DTADDRESS_CLAMP);d->SetTextureStageState(0,D3DTSS_ADDRESSV,D3DTADDRESS_CLAMP);d->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0);d->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);d->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);d->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
  float ww=vp.Width*0.86f,hh=drawH*(ww/w),x=vp.X+(vp.Width-ww)/2-0.5f,y=vp.Y+vp.Height*0.94f-hh-0.5f;
  struct Vertex{float x,y,z,rhw;DWORD colour;float u,v;};float tv=float(drawH)/h;
  Vertex v[]={{x,y,0,1,0xffffffff,0,0},{x+ww,y,0,1,0xffffffff,1,0},{x,y+hh,0,1,0xffffffff,0,tv},{x+ww,y+hh,0,1,0xffffffff,1,tv}};
  d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,v,sizeof(Vertex));d->EndScene();
 }
 d->ApplyStateBlock(state);d->DeleteStateBlock(state);
}
struct DeviceHooks {void*present;void*reset;};std::map<void**,DeviceHooks> deviceHooks;std::map<void**,void*> createDeviceHooks;
HRESULT WINAPI present(IDirect3DDevice8*d,const RECT*a,const RECT*b,HWND w,const RGNDATA*r){std::lock_guard<std::recursive_mutex>g(mutex);render(d);auto f=(HRESULT(WINAPI*)(IDirect3DDevice8*,const RECT*,const RECT*,HWND,const RGNDATA*))deviceHooks.at(vtable(d)).present;return f(d,a,b,w,r);}
HRESULT WINAPI reset(IDirect3DDevice8*d,D3DPRESENT_PARAMETERS*p){std::lock_guard<std::recursive_mutex>g(mutex);clearTexture();auto f=(HRESULT(WINAPI*)(IDirect3DDevice8*,D3DPRESENT_PARAMETERS*))deviceHooks.at(vtable(d)).reset;return f(d,p);}
HRESULT WINAPI createDevice(IDirect3D8*p,UINT a,D3DDEVTYPE t,HWND w,DWORD flags,D3DPRESENT_PARAMETERS*params,IDirect3DDevice8**out){
 std::lock_guard<std::recursive_mutex>g(mutex);auto f=(HRESULT(WINAPI*)(IDirect3D8*,UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS*,IDirect3DDevice8**))createDeviceHooks.at(vtable(p));HRESULT hr=f(p,a,t,w,flags,params,out);
 if(SUCCEEDED(hr)){void**v=vtable(*out);if(!deviceHooks.count(v)){deviceHooks[v]={v[15],v[14]};replace(v+15,(void*)present);replace(v+14,(void*)reset);log("D3D8 Present hook installed");}}return hr;
}
void initialize(){
 loadData();HMODULE exe=GetModuleHandleW(nullptr);
 if(!realCoCreate)realCoCreate=(CoCreate)importHook(exe,"CoCreateInstance",(void*)coCreate);
 if(!realOpen)realOpen=(BinkOpen)importHook(exe,"_BinkOpen@8",(void*)binkOpen);
 if(!realClose)realClose=(BinkClose)importHook(exe,"_BinkClose@4",(void*)binkClose);
 if(!realDoFrame)realDoFrame=(BinkDoFrame)importHook(exe,"_BinkDoFrame@4",(void*)binkDoFrame);
 log(std::string("API hooks: CoCreate=")+(realCoCreate?"yes":"NO")+" Bink="+(realOpen&&realClose&&realDoFrame?"yes":"NO"));
}
}
extern "C" IDirect3D8* WINAPI Direct3DCreate8(UINT version){
 static HMODULE dll=nullptr;static bool initialized=false;
 std::lock_guard<std::recursive_mutex>g(mutex);
 if(!dll){wchar_t path[MAX_PATH];GetSystemDirectoryW(path,MAX_PATH);wcscat_s(path,L"\\d3d8.dll");dll=LoadLibraryW(path);}
 if(!dll)return nullptr;auto fn=(IDirect3D8*(WINAPI*)(UINT))GetProcAddress(dll,"Direct3DCreate8");if(!fn)return nullptr;
 if(!initialized){initialized=true;try{initialize();}catch(const std::exception&e){enabled=false;log(std::string("INITIALIZATION FAILED: ")+e.what());}}
 IDirect3D8*p=fn(version);if(p){void**v=vtable(p);if(!createDeviceHooks.count(v)){createDeviceHooks[v]=v[15];replace(v+15,(void*)createDevice);}}return p;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH){DisableThreadLibraryCalls(h);HMODULE exe=GetModuleHandleW(nullptr);realCoCreate=(CoCreate)importHook(exe,"CoCreateInstance",(void*)coCreate);}return TRUE;}
