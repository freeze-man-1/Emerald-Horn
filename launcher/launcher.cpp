// Emerald Dragon PC port launcher: one-time setup from the player's own files, then play.
#include "../src/rules/disc_difference.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <string>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif
namespace fs = std::filesystem;
using u8 = std::uint8_t; using u32 = std::uint32_t; using u64 = std::uint64_t;

struct Sha256 {
    std::array<u32,8> h{0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    u8 b[64]; std::size_t n=0; u64 total=0;
    static u32 r(u32 x,int c){return x>>c|x<<(32-c);}
    void block(const u8* p){
        static const u32 k[64]={0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
        u32 w[64]; for(int i=0;i<16;i++)w[i]=u32(p[4*i])<<24|p[4*i+1]<<16|p[4*i+2]<<8|p[4*i+3];
        for(int i=16;i<64;i++)w[i]=w[i-16]+(r(w[i-15],7)^r(w[i-15],18)^w[i-15]>>3)+w[i-7]+(r(w[i-2],17)^r(w[i-2],19)^w[i-2]>>10);
        auto v=h; for(int i=0;i<64;i++){u32 a=v[7]+(r(v[4],6)^r(v[4],11)^r(v[4],25))+((v[4]&v[5])^(~v[4]&v[6]))+k[i]+w[i],c=(r(v[0],2)^r(v[0],13)^r(v[0],22))+((v[0]&v[1])^(v[0]&v[2])^(v[1]&v[2]));
            v[7]=v[6];v[6]=v[5];v[5]=v[4];v[4]=v[3]+a;v[3]=v[2];v[2]=v[1];v[1]=v[0];v[0]=a+c;}
        for(int i=0;i<8;i++)h[i]+=v[i];
    }
    void add(const u8* p,std::size_t c){total+=c;while(c){if(!n&&c>=64){block(p);p+=64;c-=64;}else{b[n++]=*p++;c--;if(n==64){block(b);n=0;}}}}
    std::string hex(){u64 bits=total*8;u8 x=0x80;add(&x,1);x=0;while(n!=56)add(&x,1);u8 l[8];for(int i=0;i<8;i++)l[i]=u8(bits>>(56-8*i));add(l,8);
        std::string s;char t[9];for(u32 v:h){std::snprintf(t,9,"%08x",v);s+=t;}return s;}
};
static const char* BIOS_SHA="cadac2725711b3c442bcf237b02f5a5210c96f17625c35fa58f009e0ed39e4db";
static const char* JP_SHA="c5e918e328918359488be6998d0f5fc6624373fe59fe85a101a3331214ad8b84";
static const char* EN_SHA="7f4df25631a43a5cef68d30bdb0169897f0941f5cea2489c4a7282bfb9d6170a";
static const char* PATCH_SHA="7ecb1f398a0f7115748ed2e4660b6094b32a65ce96070f457a7deda11e4e13c7";   // "Emerald Dragon EN [v1.0-iso-rev1].xdelta"
static const char* CUE=R"CUE(FILE "ed_en_01.bin" BINARY
  TRACK 01 AUDIO
    INDEX 01 00:00:00
FILE "ed_en_02.iso" BINARY
  TRACK 02 MODE1/2048
    PREGAP 00:03:06
    INDEX 01 00:00:00
FILE "ed_en_audio.bin" BINARY
  TRACK 03 AUDIO
    INDEX 00 00:00:00
    INDEX 01 00:02:00
  TRACK 04 AUDIO
    INDEX 01 04:26:51
  TRACK 05 AUDIO
    INDEX 01 05:50:30
  TRACK 06 AUDIO
    INDEX 01 08:37:54
  TRACK 07 AUDIO
    INDEX 01 12:22:48
  TRACK 08 AUDIO
    INDEX 01 14:57:29
  TRACK 09 AUDIO
    INDEX 01 16:52:42
  TRACK 10 AUDIO
    INDEX 01 18:57:04
  TRACK 11 AUDIO
    INDEX 01 21:02:24
  TRACK 12 AUDIO
    INDEX 01 23:02:44
  TRACK 13 AUDIO
    INDEX 01 25:23:71
  TRACK 14 AUDIO
    INDEX 01 27:28:59
  TRACK 15 AUDIO
    INDEX 01 29:37:69
  TRACK 16 AUDIO
    INDEX 01 30:54:65
  TRACK 17 AUDIO
    INDEX 01 31:51:52
  TRACK 18 AUDIO
    INDEX 01 34:22:46
  TRACK 19 AUDIO
    INDEX 01 36:43:73
  TRACK 20 AUDIO
    INDEX 01 38:14:74
  TRACK 21 AUDIO
    INDEX 01 39:16:41
  TRACK 22 AUDIO
    INDEX 01 40:32:70
  TRACK 23 AUDIO
    INDEX 01 41:49:29
  TRACK 24 AUDIO
    INDEX 01 43:17:57
  TRACK 25 AUDIO
    INDEX 01 46:25:63
  TRACK 26 AUDIO
    INDEX 01 46:56:69
  TRACK 27 AUDIO
    INDEX 01 49:34:51
  TRACK 28 AUDIO
    INDEX 01 50:49:68
  TRACK 29 AUDIO
    INDEX 01 53:28:00
  TRACK 30 AUDIO
    INDEX 01 55:04:63
  TRACK 31 AUDIO
    INDEX 01 56:46:42
)CUE";
constexpr u64 SECT=2352, DATA0=3365, DATA1=3596, AUDIO=52900, SECTORS=329297;

[[noreturn]] void fail(const std::string& m){throw std::runtime_error(m);}
std::string file_sha(const fs::path& p){std::ifstream f(p,std::ios::binary);std::vector<char> b(1<<20);Sha256 s;while(f.read(b.data(),b.size())||f.gcount())s.add((u8*)b.data(),f.gcount());return s.hex();}

int run(const fs::path& exe,const std::vector<fs::path>& args,const fs::path& log={}){
#ifdef _WIN32
    std::wstring line=L"\""+exe.native()+L"\"";
    for(auto& a:args)line+=L" \""+a.native()+L"\"";   // paths never end in a backslash here
    STARTUPINFOW si{};si.cb=sizeof si;HANDLE h=INVALID_HANDLE_VALUE;
    if(!log.empty()){SECURITY_ATTRIBUTES sa{sizeof sa,nullptr,TRUE};h=CreateFileW(log.c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h!=INVALID_HANDLE_VALUE){si.dwFlags=STARTF_USESTDHANDLES;si.hStdOutput=si.hStdError=h;si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);}}
    PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),line.data(),nullptr,nullptr,TRUE,0,nullptr,nullptr,&si,&pi))fail("cannot start "+exe.filename().string());
    WaitForSingleObject(pi.hProcess,INFINITE);DWORD c=1;GetExitCodeProcess(pi.hProcess,&c);CloseHandle(pi.hProcess);CloseHandle(pi.hThread);if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);return int(c);
#else
    std::vector<std::string> s{exe.string()};for(auto& a:args)s.push_back(a.string());std::vector<char*> v;for(auto& x:s)v.push_back(x.data());v.push_back(nullptr);
    pid_t p=fork();if(!p){if(!log.empty()){if(!freopen(log.c_str(),"w",stdout))_exit(126);dup2(1,2);}execv(v[0],v.data());_exit(127);}int st=0;waitpid(p,&st,0);return WIFEXITED(st)?WEXITSTATUS(st):1;
#endif
}
void each_file(const fs::path& root,const std::function<void(const fs::path&,u64)>& f){
    std::error_code e;for(fs::recursive_directory_iterator i(root,fs::directory_options::skip_permission_denied,e),end;i!=end;i.increment(e)){
        if(e)break;if(i->is_directory(e)&&(i->path().filename()=="data"||i.depth()>3)){i.disable_recursion_pending();continue;}
        if(i->is_regular_file(e))f(i->path(),i->file_size(e));}
}
void copy_range(std::ifstream& in,u64 from,u64 to,const fs::path& out){
    in.clear();in.seekg(std::streamoff(from));std::ofstream o(out,std::ios::binary|std::ios::trunc);std::vector<char> b(1<<20);
    for(u64 n=to-from;n;){auto c=std::min<u64>(n,b.size());if(!in.read(b.data(),std::streamsize(c)))fail("your disc image could not be read to the end");o.write(b.data(),std::streamsize(c));n-=c;}
    o.flush();if(!o)fail("could not write "+out.filename().string()+" (is the drive full? setup needs about 1 GB free)");
}
// The game data out of the whole disc image: 2048 bytes of each of its sectors.
void take_data(std::ifstream& in,const fs::path& out){
    in.clear();in.seekg(std::streamoff(DATA1*SECT));std::ofstream o(out,std::ios::binary|std::ios::trunc);std::vector<char> s(SECT);
    for(u64 i=DATA1;i<AUDIO;i++){if(!in.read(s.data(),SECT))fail("disc image ended early");o.write(s.data()+16,2048);}
    o.flush();if(!o)fail("could not write game data (is the drive full? setup needs about 1 GB free)");
}
// What the Japanese original has that the English data has not, for the language choice.
void keep_japanese(const fs::path& english,const fs::path& japanese,const fs::path& out){
    std::ifstream e(english,std::ios::binary),j(japanese,std::ios::binary);const auto d=ed::DiscDifference::between(e,j);
    if(!d)return;                                        // the game still works, in English only
    auto fresh=out;fresh+=".new";{std::ofstream o(fresh,std::ios::binary|std::ios::trunc);d->write(o);if(!o.flush())return;}
    std::error_code x;fs::rename(fresh,out,x);
}
// Installed before there was a choice: if the disc image is in the folder again, take the Japanese data now.
void add_japanese(const fs::path& root,const fs::path& data){
    fs::path bin;each_file(root,[&](const fs::path& p,u64 n){if(n==SECTORS*SECT&&bin.empty())bin=p;});
    if(bin.empty())return;
    std::cout<<"Taking the Japanese game data from "<<bin.filename().string()<<"...\n"<<std::flush;
    std::ifstream in(bin,std::ios::binary);const auto jp=data/"japanese.tmp";take_data(in,jp);
    if(file_sha(jp)==JP_SHA)keep_japanese(data/"ed_en_02.iso",jp,data/"japanese.dif");
    std::error_code e;fs::remove(jp,e);
    std::cout<<(fs::exists(data/"japanese.dif")?"Done. The language can be chosen in the menu (F1).\n\n":"This isn't Emerald Dragon Rev 1, so there is no Japanese.\n\n");
}
void setup(const fs::path& root,const fs::path& data){
    std::cout<<"First-time setup. This is done once and takes a minute.\n\n";
    fs::create_directories(data);
    fs::path bin,patch,tool;std::vector<char> bios;
    each_file(root,[&](const fs::path& p,u64 n){
        if(n==262144&&bios.empty()){std::ifstream f(p,std::ios::binary);std::vector<char> b(n);f.read(b.data(),std::streamsize(n));
            for(int pass=0;pass<2;pass++){Sha256 s;s.add((u8*)b.data(),n);if(s.hex()==BIOS_SHA){bios=b;std::cout<<"  System Card: "<<p.filename().string()<<"\n";return;}
                for(auto& c:b){u8 x=u8(c),y=0;for(int i=0;i<8;i++)y|=u8((x>>i&1)<<(7-i));c=char(y);}}}
        if(n==SECTORS*SECT&&bin.empty())bin=p;
        if(p.extension()==".xdelta"&&patch.empty()&&file_sha(p)==PATCH_SHA)patch=p;
#ifdef _WIN32
        if(tool.empty()&&p.filename()=="xdelta3.exe")tool=p;
#else
        if(tool.empty()&&p.filename()=="xdelta3")tool=p;
#endif
    });
    if(bios.empty())std::cout<<"  System Card: none here, and none needed\n";
    if(bin.empty())fail("Disc image not found. Copy \"Emerald Dragon (Japan)(Rev 1).bin\" (the whole file, not the two halves) into this folder.");
    if(patch.empty()||tool.empty())fail("The English patch was not found. Open the translation's zip and copy its auto_patch folder into this folder.");
    std::cout<<"  Disc image:  "<<bin.filename().string()<<"\n  Reading game data...\n"<<std::flush;
    std::ifstream in(bin,std::ios::binary);
    const auto jp=data/"japanese.tmp",en=data/"english.tmp";
    take_data(in,jp);
    if(file_sha(jp)!=JP_SHA)fail("This disc image's game data is not Emerald Dragon Rev 1, which this port needs.");
    std::cout<<"  Applying the English translation...\n"<<std::flush;
    std::error_code e;fs::remove(en,e);
    if(run(tool,{"-d","-f","-s",jp,patch,en},data/"patch-log.txt")||!fs::exists(en)||file_sha(en)!=EN_SHA)fail("The English patch did not apply. Details are in data\\patch-log.txt.");
    std::cout<<"  Copying the soundtrack...\n"<<std::flush;
    copy_range(in,0,DATA0*SECT,data/"ed_en_01.bin");copy_range(in,AUDIO*SECT,SECTORS*SECT,data/"ed_en_audio.bin");
    keep_japanese(en,jp,data/"japanese.dif");
    fs::rename(en,data/"ed_en_02.iso");fs::remove(jp,e);
    if(!bios.empty()){std::ofstream(data/"syscard.pce",std::ios::binary).write(bios.data(),std::streamsize(bios.size()));}
    if(!fs::exists(data/"save.bram")){std::array<char,2048> b{'H','U','B','M',0,char(0x88),0x10,char(0x80)};std::ofstream(data/"save.bram",std::ios::binary).write(b.data(),2048);}
    {std::ofstream(data/"ed_en.cue",std::ios::binary)<<CUE;}   // written last: marks setup as complete
    std::cout<<"\nSetup finished. The disc image in this folder is no longer needed.\n\n";
}
int main(int argc,char** argv){
    fs::path root;
    try{
#ifdef _WIN32
        std::wstring w(32768,0);w.resize(GetModuleFileNameW(nullptr,w.data(),DWORD(w.size())));root=fs::path(w).parent_path();
        const auto game=root/"EmeraldDragonGame.exe";
#else
        root=fs::canonical(argv[0]).parent_path();const auto game=root/"EmeraldDragonGame";
#endif
        const auto data=root/"data";
        std::cout<<"EMERALD DRAGON - PC port (static recompilation)\n\n";
        if(!fs::exists(data/"ed_en.cue"))setup(root,data);
        else if(!fs::exists(data/"japanese.dif"))add_japanese(root,data);
        for(auto d:{"quicksave","marks"})fs::create_directories(data/d);
        fs::create_directories(root/"screenshots");
#ifndef PUBLIC_EDITION
        fs::create_directories(root/"playlogs");
        unsigned n=1;char name[32];do std::snprintf(name,sizeof name,"play-%04u.jsonl",n++);while(fs::exists(root/"playlogs"/name));
#endif
        std::vector<fs::path> a{"--system-card-reset","super",fs::exists(data/"syscard.pce")?data/"syscard.pce":fs::path("free"),"9000000000000000","9000000000000000000","hybrid",
            "--disc",data/"ed_en.cue","--bram",data/"save.bram","--bram-live",data/"save.bram","--joypad","2","--joypad-region","usa",
            "--video-output","continuous","--audio-output","on","--cd-unknown-status","gear-good",
            "--input-profile",root/"input.json","--quick-state-dir",data/"quicksave","--screenshot-dir",root/"screenshots",
            "--marks-dir",data/"marks","--language-data",data/"japanese.dif"};
#ifndef PUBLIC_EDITION
        a.push_back("--residual-log");a.push_back(root/"playlogs"/name);
#endif
        if(fs::exists(root/"mods"/"battle-rules.txt")){a.push_back("--battle-rules-file");a.push_back(root/"mods"/"battle-rules.txt");}
        std::ifstream opt(root/"options.txt");std::string t;
        while(opt>>t){if(t[0]=='#'){std::getline(opt,t);continue;}a.push_back(t);}
        for(int i=1;i<argc;i++)a.push_back(argv[i]);
        std::cout<<"Starting. Arrows move, Z = I (talk/confirm), X = II (menu/cancel), Enter = Run, Shift = Select.\n"
                   "F5/F9 quick save/load, Backspace go back in time, Tab fast-forward, F1 settings, F8 mark a problem, F11 fullscreen, Esc quit.\n"<<std::flush;
        constexpr int start_again=77;                    // the language was changed; see src/port/language.hpp
        int c;do c=run(game,a,data/"last-run.txt");while(c==start_again);
        // Some graphics drivers can't do the sharp shader. The plain picture always works.
        if(c){
            std::ifstream log(data/"last-run.txt");const std::string why((std::istreambuf_iterator<char>(log)),{});
            if(why.find("shader")!=std::string::npos){
                if(const auto shader=std::find(a.begin(),a.end(),fs::path("--display-shader"));shader!=a.end())a.erase(shader,shader+2);
                a.push_back("--menu-shader");a.push_back("off");c=run(game,a,data/"last-run.txt");}
        }
        if(c)fail("The game stopped with an error (code "+std::to_string(c)+"). Details are in data\\last-run.txt.");
        return 0;
    }catch(const std::exception& e){std::cout<<"\nPROBLEM: "<<e.what()<<"\n";
#ifdef _WIN32
        std::cout<<"\nPress Enter to close.";std::cin.get();
#endif
        return 1;}
}
