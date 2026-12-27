// The one-time setup: makes the game's data out of the player's own disc image and
// the English translation. Everything goes into the folder data/.
#pragma once
#include "../src/rules/disc_difference.hpp"
#include "patch.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace setup {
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
inline const char* const BIOS_SHA="cadac2725711b3c442bcf237b02f5a5210c96f17625c35fa58f009e0ed39e4db";
inline const char* const JP_SHA="c5e918e328918359488be6998d0f5fc6624373fe59fe85a101a3331214ad8b84";
inline const char* const EN_SHA="7f4df25631a43a5cef68d30bdb0169897f0941f5cea2489c4a7282bfb9d6170a";
inline const char* const PATCH_SHA="7ecb1f398a0f7115748ed2e4660b6094b32a65ce96070f457a7deda11e4e13c7";   // "Emerald Dragon EN [v1.0-iso-rev1].xdelta"
inline const char* const PATCH_NAME="Emerald Dragon EN [v1.0-iso-rev1].xdelta", * const PATCH_FOLDER="auto_patch";          // the zip has three others
inline const char* const PATCH_PAGE="https://stargood.org/trans/emdr.php";
inline const char* const CUE=R"CUE(FILE "ed_en_01.bin" BINARY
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

// The whole disc image: one file, or what a .cue sheet lists. Many copies have one .bin for each
// track; one after the other they are the same image.
class Image {
public:
    explicit Image(const fs::path& path) {
        auto kind = path.extension().string(); for (auto& c : kind) c = char(c | 32);
        if (kind != ".cue") { add(path); return; }
        std::ifstream sheet(path); std::string line; std::vector<std::string> names;
        while (std::getline(sheet, line)) if (const auto word = line.find_first_not_of(" \t\xEF\xBB\xBF"); word != line.npos && line.compare(word, 5, "FILE ") == 0) {
            const auto a = line.find('"'), b = line.rfind('"'); names.push_back(a < b ? line.substr(a + 1, b - a - 1) : line.substr(word + 5, line.find(' ', word + 5) - word - 5)); }
        std::error_code none;
        for (const auto& name : names) {
            auto file = path.parent_path() / fs::path(std::u8string(name.begin(), name.end()));
            if (auto same = path; names.size() == 1 && !fs::exists(file, none) && fs::exists(same.replace_extension(".bin"), none)) file = same;      // the .bin was given another name
            add(file);
        }
    }
    u64 size() const { return size_; }
    const std::string& missing() const { return missing_; }          // a file of the sheet that isn't there
    bool read(u64 at, char* to, u64 count) {
        for (auto& p : parts_) {
            if (at >= p.size) { at -= p.size; continue; }
            if (!p.file.is_open()) p.file.open(p.path, std::ios::binary);
            const auto now = std::min(count, p.size - at); p.file.clear(); p.file.seekg(std::streamoff(at)); if (!p.file.read(to, std::streamsize(now))) return false;
            to += now; count -= now; at = 0; if (!count) return true;
        }
        return !count;
    }
private:
    struct Part { fs::path path; u64 size; std::ifstream file; };
    std::vector<Part> parts_; u64 size_ = 0; std::string missing_;
    void add(const fs::path& path) { std::error_code none; const auto size = fs::file_size(path, none); if (none) { const auto name = path.filename().u8string(); missing_.assign(name.begin(), name.end()); return; } parts_.push_back({path, size, {}}); size_ += size; }
};

// Called while something takes time: what is being done, and how much of everything is done (0 to 1).
using Report = std::function<void(const std::string&, double)>;
struct WrongDisc : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] inline void fail(const std::string& message) { throw std::runtime_error(message); }

inline std::string file_sha(const fs::path& path, const std::function<void(double)>& part = {}) {
    std::ifstream file(path, std::ios::binary); std::vector<char> b(1 << 20); Sha256 s; std::error_code none; const double all = double(std::max<u64>(1, fs::file_size(path, none))); double read = 0;
    while (file.read(b.data(), std::streamsize(b.size())) || file.gcount()) { s.add(reinterpret_cast<u8*>(b.data()), std::size_t(file.gcount())); if (part) part((read += double(file.gcount())) / all); }
    return s.hex();
}
inline void each_file(const fs::path& root, const std::function<void(const fs::path&, u64)>& visit) {
    std::error_code e;
    for (fs::recursive_directory_iterator i(root, fs::directory_options::skip_permission_denied, e), end; i != end; i.increment(e)) {
        if (e) break;
        if (i->is_directory(e) && (i->path().filename() == "data" || i->path().filename() == "recompdata" || i.depth() > 3)) { i.disable_recursion_pending(); continue; }
        if (i->is_regular_file(e)) visit(i->path(), i->file_size(e));
    }
}

inline constexpr u64 image_size = SECTORS * SECT;
struct Files { fs::path image, patch, card; };                 // card: the System Card, which nobody needs
// What is there already, in the folder of the game.
inline Files look_for_files(const fs::path& root) {
    Files found;
    each_file(root, [&](const fs::path& p, u64 size) {
        if (size == image_size && found.image.empty()) found.image = p;
        if (p.extension() == ".xdelta" && found.patch.empty() && file_sha(p) == PATCH_SHA) found.patch = p;
        if (size == 262144 && found.card.empty()) {
            std::ifstream f(p, std::ios::binary); std::vector<char> b(size); f.read(b.data(), std::streamsize(size));
            for (int pass = 0; pass < 2; ++pass) {                   // some copies have the bits of every byte turned round
                Sha256 s; s.add(reinterpret_cast<u8*>(b.data()), size); if (s.hex() == BIOS_SHA) { found.card = p; return; }
                for (auto& c : b) { const u8 x = u8(c); u8 y = 0; for (int i = 0; i < 8; ++i) y |= u8((x >> i & 1) << (7 - i)); c = char(y); }
            }
        }
    });
    return found;
}

inline void copy_range(Image& in, u64 from, u64 to, const fs::path& out, const std::function<void(double)>& part = {}) {
    std::ofstream o(out, std::ios::binary | std::ios::trunc); std::vector<char> b(1 << 20); const double all = double(to - from);
    for (u64 left = to - from; left;) {
        const auto now = std::min<u64>(left, b.size()); if (!in.read(to - left, b.data(), now)) fail("Your disc image could not be read to the end.");
        o.write(b.data(), std::streamsize(now)); left -= now; if (part) part(1 - double(left) / all);
    }
    o.flush(); if (!o) fail("Could not write " + out.filename().string() + ". Is the drive full? Setup needs about 1 GB.");
}
// The game's data out of the whole disc image: 2048 bytes of each of its sectors.
inline void take_data(Image& in, const fs::path& out, const std::function<void(double)>& part = {}) {
    std::ofstream o(out, std::ios::binary | std::ios::trunc); std::vector<char> s(SECT);
    for (u64 i = DATA1; i < AUDIO; ++i) { if (!in.read(i * SECT, s.data(), SECT)) fail("The disc image ends too early."); o.write(s.data() + 16, 2048); if (part && i % 512 == 0) part(double(i - DATA1) / double(AUDIO - DATA1)); }
    o.flush(); if (!o) fail("Could not write the game's data. Is the drive full? Setup needs about 1 GB.");
}
// What the Japanese original has that the English data has not, for the language choice.
inline void keep_japanese(const fs::path& english, const fs::path& japanese, const fs::path& out) {
    std::ifstream e(english, std::ios::binary), j(japanese, std::ios::binary); const auto d = ed::DiscDifference::between(e, j);
    if (!d) return;                                                  // the game still works, in English only
    auto fresh = out; fresh += ".new"; { std::ofstream o(fresh, std::ios::binary | std::ios::trunc); d->write(o); if (!o.flush()) return; }
    std::error_code x; fs::rename(fresh, out, x);
}
// Installed before there was a choice of languages: the disc image is needed once more.
inline bool add_japanese(const fs::path& image, const fs::path& data, const Report& report) {
    Image in(image); const auto jp = data / "japanese.tmp"; const std::string what = "Taking the Japanese game from your disc image";
    take_data(in, jp, [&](double p) { report(what, p * 0.6); });
    if (file_sha(jp, [&](double p) { report(what, 0.6 + p * 0.3); }) == JP_SHA) keep_japanese(data / "ed_en_02.iso", jp, data / "japanese.dif");
    std::error_code e; fs::remove(jp, e); report(what, 1); return fs::exists(data / "japanese.dif", e);
}
inline bool done(const fs::path& data) { std::error_code none; return fs::exists(data / "ed_en.cue", none); }

inline void run(const Files& files, const fs::path& data, const Report& report) {
    if (files.image.empty()) fail("Choose your disc image first.");
    if (files.patch.empty()) fail("The English translation was not found.");
    fs::create_directories(data);
    Image in(files.image); const auto jp = data / "japanese.tmp", en = data / "english.tmp"; std::error_code e;
    struct Leftovers { fs::path a, b; ~Leftovers() { std::error_code none; fs::remove(a, none); fs::remove(b, none); } } leftovers{jp, en};      // if something goes wrong
    take_data(in, jp, [&](double p) { report("Reading the game from your disc image", p * 0.12); });
    if (file_sha(jp, [&](double p) { report("Checking it", 0.12 + p * 0.06); }) != JP_SHA) throw WrongDisc("This isn't Emerald Dragon (Japan) (Rev 1), which this port needs.");
    report("Putting in the English translation", 0.18);
    fs::remove(en, e);
    patch::apply(files.patch, jp, en, [&](double p) { report("Putting in the English translation", 0.18 + p * 0.17); });
    if (!fs::exists(en) || file_sha(en, [&](double p) { report("Checking the translation", 0.35 + p * 0.06); }) != EN_SHA) fail("The translation was put in, but the result isn't right. Please copy its .xdelta file again.");
    copy_range(in, 0, DATA0 * SECT, data / "ed_en_01.bin");
    copy_range(in, AUDIO * SECT, SECTORS * SECT, data / "ed_en_audio.bin", [&](double p) { report("Copying the music and the voices", 0.41 + p * 0.5); });
    report("Keeping the Japanese version too", 0.92);
    keep_japanese(en, jp, data / "japanese.dif");
    fs::rename(en, data / "ed_en_02.iso");
    if (!files.card.empty()) {
        std::ifstream f(files.card, std::ios::binary); std::vector<char> b(262144); f.read(b.data(), std::streamsize(b.size())); Sha256 s; s.add(reinterpret_cast<u8*>(b.data()), b.size());
        if (s.hex() != BIOS_SHA) for (auto& c : b) { const u8 x = u8(c); u8 y = 0; for (int i = 0; i < 8; ++i) y |= u8((x >> i & 1) << (7 - i)); c = char(y); }
        std::ofstream(data / "syscard.pce", std::ios::binary).write(b.data(), std::streamsize(b.size()));
    }
    if (!fs::exists(data / "save.bram")) { const std::array<char, 8> head{'H', 'U', 'B', 'M', 0, char(0x88), 0x10, char(0x80)}; std::vector<char> b(2048); std::copy(head.begin(), head.end(), b.begin()); std::ofstream(data / "save.bram", std::ios::binary).write(b.data(), 2048); }
    std::ofstream(data / "ed_en.cue", std::ios::binary) << CUE;      // written last: it says that setup is complete
    report("Done", 1);
}

// The same without a window, for a launcher that has asked for the files itself. What it reads:
// "progress 0.4 What is being done", and "wrong-input which why" for a file that isn't the right one.
inline int prepare(const Files& files, const fs::path& data) {
    const auto say = [](double part, const std::string& what) { std::printf("progress %.2f %s\n", part, what.c_str()); std::fflush(stdout); };
    const auto wrong = [](const char* which, const std::string& why) { std::printf("wrong-input %s %s\n", which, why.c_str()); std::fflush(stdout); return 2; };
    if (done(data)) { say(1, "Already built"); return 0; }
    try {
        if (files.image.empty()) fail("The disc image is needed for this: --game=FILE");
        if (files.patch.empty()) fail("The English translation is needed for this: --patch=FILE");
        Image image(files.image);
        if (!image.missing().empty()) return wrong("game", image.missing() + " isn't there. The .bin files have to stand beside the .cue file.");
        if (image.size() != image_size) return wrong("game", "This isn't the whole disc of Emerald Dragon (Japan) (Rev 1). Choose its .cue file with all of its .bin files beside it, or the one large .bin.");
        std::error_code none; if (!fs::exists(files.patch, none) || file_sha(files.patch) != PATCH_SHA) return wrong("patch", "This is another file. It has to be \"" + std::string(PATCH_NAME) + "\", in the folder " + PATCH_FOLDER + " of the zip from " + PATCH_PAGE);
        std::string last; double shown = -1;
        run(files, data, [&](const std::string& what, double part) { if (what != last || part >= shown + 0.01) say(shown = part, last = what); });
        return 0;
    } catch (const WrongDisc& e) { return wrong("game", e.what()); }
    catch (const std::exception& e) { std::printf("%s\n", e.what()); std::fflush(stdout); return 1; }
}

} // namespace setup
