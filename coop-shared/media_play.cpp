// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
// Songs and films for the DJ table and the TVs. The game's own files are read with its own readers; the DJ's own songs
// (mp3, m4a, wma, flac, wav) with the decoders that come with Windows.
#include "media_play.hpp"
#include "audio.h"
#include "flacfile.h"
#include "wavfile.h"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}
#include <windows.h>
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
namespace slycoop::media {
namespace fs=std::filesystem;
namespace {
using Clock=std::chrono::steady_clock;
fs::path utf8(const std::string& s){return fs::path(std::u8string(s.begin(),s.end()));}
struct Reader{virtual ~Reader()=default;int rate=0;double seconds=0;virtual void seek(double s)=0;virtual std::size_t read(std::int16_t* o,std::size_t n)=0;};   // one channel; 0: the end
struct Wav:Reader{   // the calm-but-moving part of the game's songs: the "normal" or "plain" channels
    PFNWAVREAD file;WAVINFO info;std::uint64_t at=0;std::vector<int> use;std::vector<std::int16_t> all;
    bool open(const std::string& path){
        file=PfnReadFile(path);std::error_code ec;const auto n=fs::file_size(utf8(path),ec);if(ec||!FParseWav(file,n,info)||info.cch<1||info.cch>16||info.rate<8000||info.rate>96000)return false;
        for(int c=0;c<info.cch&&c<int(info.astem.size());++c)if(info.astem[std::size_t(c)].id==1||info.astem[std::size_t(c)].id==5)use.push_back(c);
        if(use.empty())for(int c=0;c<std::min(2,info.cch);++c)use.push_back(c);rate=info.rate;seconds=double(info.cframe)/rate;return true;}
    void seek(double s)override{at=std::min<std::uint64_t>(info.cframe,std::uint64_t(std::max(0.,s)*rate));}
    std::size_t read(std::int16_t* o,std::size_t n)override{
        n=std::size_t(std::min<std::uint64_t>(n,info.cframe-at));if(!n)return 0;all.resize(n*std::size_t(info.cch));if(!FReadWavFrames(file,info,at,n,all.data()))return 0;at+=n;
        for(std::size_t i=0;i<n;++i){int v=0;for(int c:use)v+=all[i*std::size_t(info.cch)+std::size_t(c)];o[i]=std::int16_t(v/int(use.size()));}return n;}
};
struct Whole:Reader{   // decoded at once
    std::vector<std::int16_t> v;int ch=1;std::size_t at=0;
    bool open(const std::string& path){if(!FLoadFlac(path,rate,ch,v)||ch<1||rate<8000)return false;seconds=double(v.size()/std::size_t(ch))/rate;return true;}
    void seek(double s)override{at=std::min(v.size()/std::size_t(ch),std::size_t(std::max(0.,s)*rate));}
    std::size_t read(std::int16_t* o,std::size_t n)override{n=std::min(n,v.size()/std::size_t(ch)-at);for(std::size_t i=0;i<n;++i,++at){int s=0;for(int c=0;c<ch;++c)s+=v[at*std::size_t(ch)+std::size_t(c)];o[i]=std::int16_t(s/ch);}return n;}
};
struct Windows:Reader{   // Media Foundation, asked for only when somebody plays an own song
    HMODULE plat=nullptr,rw=nullptr;IMFSourceReader* r=nullptr;std::vector<std::int16_t> left;std::size_t used=0;int ch=2;bool started=false,com=false,done=false;HRESULT (WINAPI* down)()=nullptr;
    ~Windows()override{if(r)r->Release();if(started&&down)down();if(com)CoUninitialize();}
    bool open(const std::string& path){
        com=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));plat=LoadLibraryW(L"mfplat.dll");rw=LoadLibraryW(L"mfreadwrite.dll");if(!plat||!rw)return false;
        const auto up=reinterpret_cast<HRESULT(WINAPI*)(ULONG,DWORD)>(reinterpret_cast<void*>(GetProcAddress(plat,"MFStartup")));down=reinterpret_cast<HRESULT(WINAPI*)()>(reinterpret_cast<void*>(GetProcAddress(plat,"MFShutdown")));
        const auto type=reinterpret_cast<HRESULT(WINAPI*)(IMFMediaType**)>(reinterpret_cast<void*>(GetProcAddress(plat,"MFCreateMediaType")));const auto from=reinterpret_cast<HRESULT(WINAPI*)(LPCWSTR,IMFAttributes*,IMFSourceReader**)>(reinterpret_cast<void*>(GetProcAddress(rw,"MFCreateSourceReaderFromURL")));
        if(!up||!down||!type||!from||FAILED(up(MF_VERSION,MFSTARTUP_LITE)))return false;started=true;if(FAILED(from(utf8(path).wstring().c_str(),nullptr,&r))||!r)return false;
        constexpr DWORD all=DWORD(MF_SOURCE_READER_ALL_STREAMS),a=DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM);(void)r->SetStreamSelection(all,FALSE);if(FAILED(r->SetStreamSelection(a,TRUE)))return false;
        IMFMediaType* t=nullptr;if(FAILED(type(&t)))return false;t->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio);t->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM);t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16);const HRESULT set=r->SetCurrentMediaType(a,nullptr,t);t->Release();if(FAILED(set)||FAILED(r->GetCurrentMediaType(a,&t)))return false;
        UINT32 c=0,q=0,bits=0;t->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&c);t->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&q);t->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits);t->Release();if(!c||c>8||q<8000||q>192000||bits!=16)return false;ch=int(c);rate=int(q);
        PROPVARIANT v;PropVariantInit(&v);if(SUCCEEDED(r->GetPresentationAttribute(DWORD(MF_SOURCE_READER_MEDIASOURCE),MF_PD_DURATION,&v))&&v.vt==VT_UI8)seconds=double(v.uhVal.QuadPart)/1e7;return true;}
    void seek(double s)override{if(s<=0)return;PROPVARIANT v;PropVariantInit(&v);v.vt=VT_I8;v.hVal.QuadPart=LONGLONG(s*1e7);(void)r->SetCurrentPosition(GUID{},v);}
    std::size_t read(std::int16_t* o,std::size_t n)override{
        std::size_t got=0;while(got<n){
            const auto c=std::size_t(ch);if(used+c<=left.size()){int s=0;for(std::size_t i=0;i<c;++i)s+=left[used+i];o[got++]=std::int16_t(s/ch);used+=c;continue;}
            if(done)break;left.clear();used=0;DWORD flags=0;IMFSample* m=nullptr;if(FAILED(r->ReadSample(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM),0,nullptr,&flags,nullptr,&m))||flags&(MF_SOURCE_READERF_ENDOFSTREAM|MF_SOURCE_READERF_ERROR))done=true;
            if(m){IMFMediaBuffer* b=nullptr;if(SUCCEEDED(m->ConvertToContiguousBuffer(&b))){BYTE* p=nullptr;DWORD len=0;if(SUCCEEDED(b->Lock(&p,nullptr,&len))){left.resize(len/2);std::memcpy(left.data(),p,left.size()*2);b->Unlock();}b->Release();}m->Release();}}
        return got;}
};
std::unique_ptr<Reader> open_any(const std::string& path,bool own){
    if(auto w=std::make_unique<Wav>();w->open(path))return w;std::uint8_t h[4]={};if(PfnReadFile(path)(0,h,4)&&FIsFlac(h,4))if(auto f=std::make_unique<Whole>();f->open(path))return f;
    if(own)if(auto m=std::make_unique<Windows>();m->open(path))return m;return nullptr;
}
struct Resample{   // to the rate the friends hear
    int in=rate;double at=0;std::int16_t last=0;bool any=false;
    void add(const std::int16_t* v,std::size_t n,std::vector<std::int16_t>& out){const double k=double(in)/rate;for(std::size_t i=0;i<n;++i){if(!any){any=true;last=v[i];at=0;continue;}while(at<1){out.push_back(std::int16_t(last+(v[i]-last)*at));at+=k;}at-=1;last=v[i];}}
};
}
std::string plain_path(const std::string& folder,const std::string& file){
    if(file.empty()||!good_name(file))return {};std::error_code ec;const auto p=utf8(folder)/utf8(file);if(!fs::is_regular_file(p,ec))return {};const auto u=p.u8string();return {u.begin(),u.end()};
}
struct Song::Work{
    std::atomic<bool> quit{false},over{false};std::atomic<float> gain{0};std::atomic<U32> ms{0};std::mutex m;std::deque<Sound> in,out;bool live=false,send=false;
    void run(std::string path,bool own,U32 from){
        CPcmStream pcm;std::unique_ptr<Reader> r;int hz=int(rate);if(!live){r=open_any(path,own);if(!r){over=true;return;}hz=r->rate;if(r->seconds>1)r->seek(std::fmod(from/1000.,r->seconds));}
        const auto began=Clock::now();std::vector<std::int16_t> wait,net;Packer pack_{};Resample to{hz};U32 seq=0,heard=0;bool playing=false,ending=false;double fed=0;const std::size_t chunk=std::size_t(hz)/16;std::vector<std::int16_t> v(chunk);
        while(!quit){
            if(live){std::lock_guard l(m);while(!in.empty()){const auto s=std::move(in.front());in.pop_front();if(heard&&s.at<heard)continue;heard=s.at+1;const auto p=unpack(s);wait.insert(wait.end(),p.begin(),p.end());}if(wait.size()>std::size_t(rate)*3)wait.erase(wait.begin(),wait.end()-rate/2);}   // too far behind: catch up
            else if(!ending&&wait.size()<chunk*3){const auto n=r->read(v.data(),chunk);if(!n)ending=true;else{wait.insert(wait.end(),v.begin(),v.begin()+std::ptrdiff_t(n));if(send)to.add(v.data(),n,net);}}
            while(send&&net.size()>=block){auto s=pack(pack_,std::span(net).first(block));s.at=seq++;net.erase(net.begin(),net.begin()+block);std::lock_guard l(m);out.push_back(std::move(s));if(out.size()>60)out.pop_front();}
            if(!pcm.FIsOpen()&&!pcm.FOpen(1,hz)){   // no sound device: time still passes
                const double t=std::chrono::duration<double>(Clock::now()-began).count();if(!live&&t>fed){fed+=double(std::min(wait.size(),chunk))/hz;wait.erase(wait.begin(),wait.begin()+std::ptrdiff_t(std::min(wait.size(),chunk)));}}
            else{
                const float g=gain;pcm.SetLevels(g,g);if(!playing&&wait.size()>=(live?std::size_t(rate)*3/10:chunk*2))playing=true;
                while(playing&&pcm.FCanPush()&&(wait.size()>=chunk||(ending&&!wait.empty()))){const auto n=std::min(chunk,wait.size());pcm.FPush(wait.data(),n);wait.erase(wait.begin(),wait.begin()+std::ptrdiff_t(n));pcm.Start();}
                if(live&&playing&&wait.size()<chunk&&!pcm.CBufferQueued())playing=false;}
            ms=from+U32(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-began).count());
            if(ending&&wait.empty()&&(!pcm.FIsOpen()||!pcm.CBufferQueued()))break;std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        pcm.Close();over=true;
    }
};
Song::Song()=default;Song::~Song(){const auto w=w_;stop();for(int i=0;w&&!w->over&&i<60;++i)std::this_thread::sleep_for(std::chrono::milliseconds(5));}
void Song::play(const std::string& path,bool own,U32 from,bool send){stop();w_=std::make_shared<Work>();w_->gain=g_;w_->send=send;std::thread([w=w_,path,own,from]{w->run(path,own,from);}).detach();}
void Song::listen(){stop();w_=std::make_shared<Work>();w_->gain=g_;w_->live=true;std::thread([w=w_]{w->run({},false,0);}).detach();}
void Song::hear(const Sound& s){if(w_&&w_->live){std::lock_guard l(w_->m);if(w_->in.size()<100)w_->in.push_back(s);}}
void Song::stop(){if(w_)w_->quit=true;w_.reset();}
void Song::volume(float g){g_=g;if(w_)w_->gain=g;}
bool Song::ended()const{return !w_||w_->over;}U32 Song::at_ms()const{return w_?w_->ms.load():0;}
std::vector<Sound> Song::take(){std::vector<Sound> v;if(w_){std::lock_guard l(w_->m);v.assign(std::make_move_iterator(w_->out.begin()),std::make_move_iterator(w_->out.end()));w_->out.clear();}return v;}

struct Film::Work{
    std::atomic<bool> quit{false},over{false};std::atomic<float> gain{0};std::atomic<U32> ms{0};std::mutex m;std::vector<U8> pic;int w=0,h=0;bool fresh=false;
    void run(std::string video,std::string sound,U32 from){
        std::vector<U8> b;{std::ifstream f(utf8(video),std::ios::binary);if(f){f.seekg(0,std::ios::end);const auto n=f.tellg();f.seekg(0);if(n>0&&n<std::streamoff(400)<<20){b.resize(std::size_t(n)+AV_INPUT_BUFFER_PADDING_SIZE,0);f.read(reinterpret_cast<char*>(b.data()),n);if(!f)b.clear();}}}
        const auto began=Clock::now();std::unique_ptr<Reader> snd;if(!sound.empty())snd=open_any(sound,false);const std::size_t size=b.empty()?0:b.size()-AV_INPUT_BUFFER_PADDING_SIZE;
        // Where each group of pictures starts, so that somebody who comes late sees what the others see.
        std::vector<std::pair<std::size_t,unsigned>> group;unsigned pictures=0;double fps=25;for(std::size_t i=0;i+8<size;++i){if(b[i+2]>1){i+=2;continue;}if(b[i]||b[i+1]||b[i+2]!=1)continue;const U8 k=b[i+3];if(k==0)++pictures;else if(k==0xB3){if(group.empty()||group.back().second!=pictures)group.push_back({i,pictures});static constexpr double f[]={25,23.976,24,25,29.97,30,50,59.94,60};if((b[i+7]&15)<9)fps=f[b[i+7]&15];}else if(k==0xB8&&(group.empty()||group.back().second!=pictures))group.push_back({i,pictures});i+=3;}
        if(snd&&snd->seconds>1){const double q=pictures/snd->seconds;if(q>20&&q<31)fps=q;}
        const AVCodec* codec=avcodec_find_decoder(AV_CODEC_ID_MPEG2VIDEO);AVCodecContext* dec=codec?avcodec_alloc_context3(codec):nullptr;AVCodecParserContext* par=av_parser_init(AV_CODEC_ID_MPEG2VIDEO);AVFrame* fr=av_frame_alloc();AVPacket* pk=av_packet_alloc();SwsContext* sws=nullptr;int sw=0,sh=0;
        if(dec)dec->thread_count=1;
        const bool ok=size&&pictures&&dec&&par&&fr&&pk&&avcodec_open2(dec,codec,nullptr)>=0;double now=from/1000.;std::size_t at=0;unsigned n=0;
        if(ok){const auto want=unsigned(now*fps);for(const auto& [p,k]:group)if(k<=want)at=p,n=k;if(at){   // the size and tables come first
                std::size_t head=0;while(head+4<size&&!(b[head]==0&&b[head+1]==0&&b[head+2]==1&&(b[head+3]==0xB8||b[head+3]==0)))++head;std::vector<U8> v(b.begin(),b.begin()+std::ptrdiff_t(head));v.resize(head+AV_INPUT_BUFFER_PADDING_SIZE,0);const U8* q=v.data();int left=int(head);while(left>0){U8* o=nullptr;int c=0;const int u=av_parser_parse2(par,dec,&o,&c,q,left,AV_NOPTS_VALUE,AV_NOPTS_VALUE,0);if(u<=0)break;q+=u;left-=u;}}}
        CPcmStream pcm;std::vector<std::int16_t> v;if(snd){now+=std::chrono::duration<double>(Clock::now()-began).count();snd->seek(now);v.resize(std::size_t(snd->rate)/16);}
        const auto zero=Clock::now();const double start=now;bool fed=false,finished=!ok;std::vector<U8> rgba;
        const auto time=[&]{return start+std::chrono::duration<double>(Clock::now()-zero).count();};
        const auto speak=[&]{if(!snd)return;if(!pcm.FIsOpen()&&!pcm.FOpen(1,snd->rate)){snd.reset();return;}const float g=gain;pcm.SetLevels(g,g);while(pcm.FCanPush()){const auto k=snd->read(v.data(),v.size());if(!k){snd.reset();break;}pcm.FPush(v.data(),k);pcm.Start();}};
        const auto show=[&]{   // every picture the decoder gives, at its time
            while(!quit&&avcodec_receive_frame(dec,fr)>=0){const double due=n++/fps;if(due<time()-.12)continue;
                if(!sws||sw!=fr->width||sh!=fr->height){sws_freeContext(sws);sw=fr->width;sh=fr->height;sws=sws_getContext(sw,sh,AVPixelFormat(fr->format),sw,sh,AV_PIX_FMT_RGBA,SWS_BILINEAR,nullptr,nullptr,nullptr);}
                if(!sws||sw<16||sh<16||sw>2048||sh>2048)continue;rgba.resize(std::size_t(sw)*std::size_t(sh)*4);U8* d[]={rgba.data()};int st[]={sw*4};sws_scale(sws,fr->data,fr->linesize,0,sh,d,st);
                while(!quit&&time()<due){speak();ms=U32(time()*1000);std::this_thread::sleep_for(std::chrono::milliseconds(4));}std::lock_guard l(m);pic.swap(rgba);w=sw;h=sh;fresh=true;}
            speak();ms=U32(time()*1000);};
        while(!quit&&!finished){
            U8* o=nullptr;int c=0;const int left=int(std::min<std::size_t>(size-at,1<<16));const int u=left?av_parser_parse2(par,dec,&o,&c,b.data()+at,left,AV_NOPTS_VALUE,AV_NOPTS_VALUE,0):av_parser_parse2(par,dec,&o,&c,nullptr,0,AV_NOPTS_VALUE,AV_NOPTS_VALUE,0);if(u<0)break;at+=std::size_t(u);
            if(c>0){pk->data=o;pk->size=c;if(avcodec_send_packet(dec,pk)>=0)show();}
            if(!left){if(!fed){fed=true;(void)avcodec_send_packet(dec,nullptr);show();}finished=true;}
        }
        while(!quit&&snd&&ok){speak();std::this_thread::sleep_for(std::chrono::milliseconds(8));}   // let the sound finish
        pcm.Close();sws_freeContext(sws);av_packet_free(&pk);av_frame_free(&fr);if(par)av_parser_close(par);avcodec_free_context(&dec);over=true;
    }
};
Film::Film()=default;Film::~Film(){const auto w=w_;stop();for(int i=0;w&&!w->over&&i<60;++i)std::this_thread::sleep_for(std::chrono::milliseconds(5));}
void Film::play(const std::string& v,const std::string& s,U32 from){stop();w_=std::make_shared<Work>();w_->gain=g_;std::thread([w=w_,v,s,from]{w->run(v,s,from);}).detach();}
void Film::stop(){if(w_)w_->quit=true;w_.reset();}
void Film::volume(float g){g_=g;if(w_)w_->gain=g;}
bool Film::ended()const{return !w_||w_->over;}U32 Film::at_ms()const{return w_?w_->ms.load():0;}
bool Film::picture(std::vector<U8>& rgba,int& w,int& h){if(!w_)return false;std::lock_guard l(w_->m);if(!w_->fresh)return false;w_->fresh=false;rgba.swap(w_->pic);w=w_->w;h=w_->h;return true;}
}
