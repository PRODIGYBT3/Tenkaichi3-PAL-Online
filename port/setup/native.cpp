// The setup's own installer, for a release folder (Tenkaichi3Decomp, Tenkaichi3Decomp.dat and Tenkaichi3Decomp-setup together, no build tools):
// reads the user's disc image directly, checks it, unpacks the game data and runs the self-test. No Python, no 7z.
// It reports through the same event lines as install.py (@step, @note, @ok, @skip, @fail, @stopped, @done), so the
// window (setup.cpp) shows both the same way.
//
//   disc image   ISO 9660: the volume descriptor at sector 16, directory records from the root
//   checks       SHA-1 of BIN/DBZP.BIN and of SLUS_216.78 laid out as a flat image from 0x100000 (the values of
//                config/DBZP.yaml and config/SLUS_216.78.yaml)
//   game data    gamedata/disc/<loose files>, and every DATA/*.AFS archive split into gamedata/<name>/00000.bin ...
//                (the layout of port/tools/extract_disc.py)
//   European     optional, a second image (SLES-54945): 410 entries of DATA/PZS3EU1.AFS for translated menus/HUD,
//                plus entry 1 of DATA/PZS3EU0.AFS for the native language selector and ZS3EUOP.ADX for the
//                EU opening soundtrack (as port/tools/extract_eu.py).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <SDL3/SDL.h>
#include "native.h"
#include "pal_tab.h"                 // the European disc: what port/tools/pal found (numbers only)
#include "../src/plat_verify_tab.h"  // size + CRC-32 of every USA archive entry

namespace {

const char *kRomSha1 = "caee6c2269bba89fc51eea9e7beac3adbec9dc52";
const char *kDbzpSha1 = "4f910969e05d9b25c83af7642b60da9949a4348b";
const Uint32 kRomBase = 0x100000, kRomEnd = 0x2FF180;
#ifdef _WIN32
const char *kGame = "Tenkaichi3Decomp.exe";
#else
const char *kGame = "Tenkaichi3Decomp";
#endif

std::mutex sLock;
std::vector<std::string> sLines;
std::thread sThread;
std::atomic<bool> sRunning(false), sCancel(false);

void say(const std::string &line) {
    std::lock_guard<std::mutex> lock(sLock);
    sLines.push_back(line);
}

struct Stop { std::string why; };

// ------------------------------------------------------------------------------------------------------- SHA-1
struct Sha1 {
    Uint32 h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    Uint8 block[64];
    Uint64 total = 0;
    size_t fill = 0;

    static Uint32 rol(Uint32 v, int n) { return (v << n) | (v >> (32 - n)); }
    void compress() {
        Uint32 w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 16; i++) {
            w[i] = (Uint32)block[i * 4] << 24 | (Uint32)block[i * 4 + 1] << 16 | (Uint32)block[i * 4 + 2] << 8 | block[i * 4 + 3];
        }
        for (int i = 16; i < 80; i++) {
            w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }
        for (int i = 0; i < 80; i++) {
            Uint32 f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
            Uint32 k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
            Uint32 t = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    void add(const Uint8 *p, size_t n) {
        total += n;
        while (n > 0) {
            size_t take = 64 - fill < n ? 64 - fill : n;
            memcpy(block + fill, p, take);
            fill += take; p += take; n -= take;
            if (fill == 64) {
                compress();
                fill = 0;
            }
        }
    }
    std::string hex() {
        Uint64 bits = total * 8;
        Uint8 pad = 0x80, zero = 0, len[8];
        char out[41];
        add(&pad, 1);
        while (fill != 56) {
            add(&zero, 1);
        }
        for (int i = 0; i < 8; i++) {
            len[i] = (Uint8)(bits >> (56 - i * 8));
        }
        add(len, 8);
        for (int i = 0; i < 5; i++) {
            snprintf(out + i * 8, 9, "%08x", h[i]);
        }
        return out;
    }
};

// ------------------------------------------------------------------------------------------------- the disc image
struct IsoFile { std::string path; Uint64 offset, size; };

struct Iso {
    SDL_IOStream *io = NULL;
    std::vector<IsoFile> files;

    void read(Uint64 offset, void *buf, size_t n) {
        if (SDL_SeekIO(io, (Sint64)offset, SDL_IO_SEEK_SET) < 0 || SDL_ReadIO(io, buf, n) != n) {
            throw Stop{"The disc image could not be read to its end. It may be incomplete."};
        }
    }
    void walk(Uint32 lba, Uint32 size, const std::string &dir, int depth) {
        std::vector<Uint8> d(size);
        read((Uint64)lba * 2048, d.data(), size);
        for (size_t pos = 0; pos + 34 <= size;) {
            Uint8 len = d[pos];
            if (len == 0) { // records do not cross sectors: the rest of this one is empty
                pos = (pos / 2048 + 1) * 2048;
                continue;
            }
            if (pos + len > size) {
                break;
            }
            Uint32 ext, bytes;
            memcpy(&ext, &d[pos + 2], 4);
            memcpy(&bytes, &d[pos + 10], 4);
            Uint8 flags = d[pos + 25], nameLen = d[pos + 32];
            std::string name((const char *)&d[pos + 33], nameLen);
            pos += len;
            if (nameLen == 1 && (name[0] == 0 || name[0] == 1)) {
                continue; // this directory and its parent
            }
            size_t semi = name.find(';');
            if (semi != std::string::npos) {
                name.resize(semi);
            }
            if (!name.empty() && name.back() == '.') {
                name.pop_back();
            }
            if (flags & 2) {
                if (depth < 8) {
                    walk(ext, bytes, dir + name + "/", depth + 1);
                }
            } else if (!files.empty() && files.back().path == dir + name) {
                files.back().size += bytes; // a file in several extents: they follow each other
            } else {
                files.push_back({dir + name, (Uint64)ext * 2048, bytes});
            }
        }
    }
    void open(const std::string &path) {
        Uint8 pvd[2048];
        Uint32 lba, size;
        io = SDL_IOFromFile(path.c_str(), "rb");
        if (io == NULL) {
            throw Stop{"The disc image could not be opened: " + path};
        }
        if (SDL_SeekIO(io, 16 * 2048, SDL_IO_SEEK_SET) < 0 || SDL_ReadIO(io, pvd, sizeof(pvd)) != sizeof(pvd) || pvd[0] != 1 ||
            memcmp(pvd + 1, "CD001", 5) != 0) {
            throw Stop{"This file is not a disc image (.iso). Compressed images (.chd, .cso, .gz) have to be converted to .iso first."};
        }
        memcpy(&lba, pvd + 156 + 2, 4);
        memcpy(&size, pvd + 156 + 10, 4);
        walk(lba, size, "", 0);
    }
    const IsoFile *find(const char *path) {
        for (auto &f : files) {
            if (SDL_strcasecmp(f.path.c_str(), path) == 0) {
                return &f;
            }
        }
        return NULL;
    }
    ~Iso() {
        if (io != NULL) {
            SDL_CloseIO(io);
        }
    }
};

std::string lower(std::string s) {
    for (auto &c : s) {
        c = (char)tolower((unsigned char)c);
    }
    return s;
}

std::string upper(std::string s) {
    for (auto &c : s) {
        c = (char)toupper((unsigned char)c);
    }
    return s;
}

void check_cancel() {
    if (sCancel) {
        throw Stop{"Cancelled. Install continues from where it stopped."};
    }
}

// Copies `size` bytes of the image at `offset` into a new file.
void copy_out(Iso &iso, Uint64 offset, Uint64 size, const std::string &path, std::vector<Uint8> &buf, Sha1 *sum = NULL) {
    SDL_IOStream *out = SDL_IOFromFile(path.c_str(), "wb");
    if (out == NULL) {
        throw Stop{"Could not write " + path + ". Is the disk full or the folder read-only?"};
    }
    while (size > 0) {
        size_t n = size < buf.size() ? (size_t)size : buf.size();
        iso.read(offset, buf.data(), n);
        if (SDL_WriteIO(out, buf.data(), n) != n) {
            SDL_CloseIO(out);
            throw Stop{"Could not write " + path + ". Is the disk full?"};
        }
        if (sum != NULL) sum->add(buf.data(), n);
        offset += n;
        size -= n;
    }
    if (!SDL_CloseIO(out)) {
        throw Stop{"Could not write " + path + ". Is the disk full?"};
    }
}

// "@step k n Title": the steps of this run are numbered as the window lists them (setup.cpp, reset_rows).
int sStep, sSteps;
void step(const char *title) {
    char line[96];
    snprintf(line, sizeof(line), "@step %d %d %s", ++sStep, sSteps, title);
    say(line);
}

void step_test(const std::string &root) {
    std::string exe = root + kGame, saves = root + "gamedata/.selftest";
    const char *args[2] = {exe.c_str(), NULL};
    step("Self-test");
    say("@note the game's demo fight, no window");
    SDL_Environment *env = SDL_CreateEnvironment(true);
    SDL_SetEnvironmentVariable(env, "BT3_DEMO", "1", true);
    SDL_SetEnvironmentVariable(env, "BT3_SETTINGS", "", true);
    SDL_SetEnvironmentVariable(env, "BT3_SAVES", saves.c_str(), true);
    SDL_SetEnvironmentVariable(env, "BT3_GS", "none", true); // no window: a release program opens one by default
    // (BT3_A11Y_LOG: the setup's own speech log, which the demo fight would start over)
    for (const char *name : {"BT3_REPLAY", "BT3_PAD_PLAY", "BT3_PAD_REC", "BT3_DATA", "BT3_A11Y_LOG"}) {
        SDL_UnsetEnvironmentVariable(env, name);
    }
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, root.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_Process *proc = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    SDL_DestroyEnvironment(env);
    if (proc == NULL) {
#ifdef __APPLE__
        throw Stop{std::string("The game could not be started: ") + SDL_GetError() +
                   " (macOS may still be blocking it: see step 0 of README.txt)"};
#else
        throw Stop{std::string("The game could not be started: ") + SDL_GetError()};
#endif
    }
    size_t size = 0;
    int code = -1;
    char *out = (char *)SDL_ReadProcess(proc, &size, &code);
    std::string text = out != NULL ? std::string(out, size) : "";
    SDL_free(out);
    SDL_DestroyProcess(proc);
    // How the game ended goes into the log too: when it never got as far as printing anything (the system refused
    // to start it, or something stopped it), the exit code is all there is to go on.
    char ended[160];
    const char *why = "";
    switch ((unsigned)code) {
    case 0xC0000135u: why = " (a DLL the program needs was not found)"; break;
    case 0xC0000018u: why = " (the program could not be loaded at its fixed address)"; break;
    case 0xC0000022u: why = " (access denied: often security software blocking the program)"; break;
    case 0xC000007Bu: why = " (a DLL of the wrong kind was loaded)"; break;
    case 0xC0000005u: why = " (crashed: bad memory access)"; break;
    case 0xC0000409u: why = " (stopped by a security check)"; break;
    default: break;
    }
    snprintf(ended, sizeof(ended), "\n[setup] the game exited with code %d (0x%08X)%s\n", code, (unsigned)code, why);
    text += ended;
    {   // a crash report the game wrote itself
        size_t n = 0;
        char *crash = (char *)SDL_LoadFile((root + "bt3_crash.txt").c_str(), &n);
        if (crash != NULL) {
            text += "[setup] bt3_crash.txt:\n" + std::string(crash, n);
            SDL_free(crash);
        }
    }
    SDL_IOStream *log = SDL_IOFromFile((root + "install.log").c_str(), "wb");
    if (log != NULL) {
        SDL_WriteIO(log, text.data(), text.size());
        SDL_CloseIO(log);
    }
    if (text.find("battle finished") == std::string::npos) {
        size_t end = text.find_last_not_of("\r\n"), begin = end == std::string::npos ? std::string::npos : text.rfind('\n', end);
        std::string last = end == std::string::npos ? "no output" : text.substr(begin == std::string::npos ? 0 : begin + 1, end - (begin == std::string::npos ? 0 : begin + 1) + 1);
        throw Stop{"The game's demo fight did not finish. Its last line was:\n" + last + "\nThe full output is in install.log."};
    }
    say("@ok the demo fight ran to its end");
}

// The European release's archive entries: the battle HUD (5 to 9, one per language: English, Spanish, German,
// French, Italian) and the menu archives (USA 448 + k is 451 + k + 31 per language).
std::vector<Uint32> eu_entries() {
    std::vector<Uint32> out;
    for (Uint32 bank = 0; bank < 5; bank++) {
        out.push_back(5 + bank);
        for (Uint32 usa = 448; usa < 479; usa++) {
            out.push_back(451 + (usa - 448) + bank * 31);
        }
    }
    // Story dialogue: 50 episodes for each of the five European languages.
    for (Uint32 entry = 656; entry < 906; entry++) out.push_back(entry);
    return out;
}

const IsoFile *pal_boot(Iso &iso);

void step_eu(const std::string &root, const std::string &path) {
    Iso iso;
    std::string dir = root + "gamedata/pzs3eu1/";
    step("European languages");
    iso.open(path);
    const IsoFile *sles = pal_boot(iso), *afs = iso.find("DATA/PZS3EU1.AFS"), *selector = iso.find("DATA/PZS3EU0.AFS");
    const IsoFile *openingAudio = iso.find("DATA/ZS3EUOP.ADX");
    if (sles == NULL || afs == NULL || selector == NULL) {
        throw Stop{"This is not a disc image of the European release of Budokai Tenkaichi 3 (no SLES_549.45 on it).\n"
                   "The game is set up from the European release (PAL, SLES-54945)."};
    }
    Uint8 head[8];
    Uint32 count;
    iso.read(afs->offset, head, 8);
    memcpy(&count, head + 4, 4);
    if (memcmp(head, "AFS\0", 4) != 0 || count == 0 || (Uint64)count * 8 + 8 > afs->size) {
        throw Stop{"An archive on the European disc image (DATA/PZS3EU1.AFS) is damaged."};
    }
    std::vector<Uint32> table((size_t)count * 2);
    iso.read(afs->offset + 8, table.data(), table.size() * 4);
    std::vector<Uint8> buf(1 << 20);
    std::vector<Uint32> want = eu_entries();
    SDL_CreateDirectory(dir.c_str());
    int done = 0;
    for (Uint32 e : want) {
        char name[32], line[64];
        if (e >= count || (Uint64)table[e * 2] + table[e * 2 + 1] > afs->size) {
            throw Stop{"An archive on the European disc image (DATA/PZS3EU1.AFS) is damaged or not the European release's."};
        }
        snprintf(name, sizeof(name), "%05u", e);
        copy_out(iso, afs->offset + table[e * 2], table[e * 2 + 1], dir + name + ".part", buf);
        if (!SDL_RenamePath((dir + name + ".part").c_str(), (dir + name + ".bin").c_str())) {
            throw Stop{"Could not write " + dir + name + ".bin."};
        }
        snprintf(line, sizeof(line), "@note %d of %d", ++done, (int)want.size());
        say(line);
        check_cancel();
    }
    iso.read(selector->offset, head, 8);
    memcpy(&count, head + 4, 4);
    if (memcmp(head, "AFS\0", 4) != 0 || count < 2 || selector->size < 24) {
        throw Stop{"The language selector archive on the European disc image (DATA/PZS3EU0.AFS) is damaged."};
    }
    Uint32 selectorEntry[2];
    iso.read(selector->offset + 16, selectorEntry, sizeof(selectorEntry));
    if (selectorEntry[1] == 0 || selectorEntry[1] > (1u << 20) ||
        (Uint64)selectorEntry[0] + selectorEntry[1] > selector->size) {
        throw Stop{"The language selector archive on the European disc image (DATA/PZS3EU0.AFS) is damaged."};
    }
    std::string selectorDir = root + "gamedata/pzs3eu0/";
    SDL_CreateDirectory(selectorDir.c_str());
    copy_out(iso, selector->offset + selectorEntry[0], selectorEntry[1], selectorDir + "00001.part", buf);
    if (!SDL_RenamePath((selectorDir + "00001.part").c_str(), (selectorDir + "00001.bin").c_str())) {
        throw Stop{"Could not write " + selectorDir + "00001.bin."};
    }
    std::string movieDir = root + "gamedata/disc/DATA/";
    SDL_CreateDirectory((root + "gamedata/disc/").c_str());
    SDL_CreateDirectory(movieDir.c_str());
    Uint8 magic[2] = {0, 0};
    if (openingAudio != NULL && openingAudio->size >= 2 && openingAudio->size <= (16u << 20)) {
        iso.read(openingAudio->offset, magic, sizeof(magic));
    }
    if (magic[0] != 0x80 || magic[1] != 0) { // (an image without the movies, or with others: the game does without it)
        say("@ok European languages (this image has no opening soundtrack the game can use)");
        return;
    }
    std::string dest = movieDir + "ZS3EUOP.ADX";
    copy_out(iso, openingAudio->offset, openingAudio->size, dest + ".part", buf);
    if (!SDL_RenamePath((dest + ".part").c_str(), dest.c_str())) {
        throw Stop{"Could not write " + dest + "."};
    }
    say("@ok European languages and opening soundtrack: the game makes the languages at its next start");
}

// ------------------------------------------------------------------- the European disc (SLES-54945): PAL port
// The same steps as port/tools/pal/install_pal.py, with what that tool found recorded in pal_tab.h (numbers only).
// Its results are checked here against the SHA-1 / CRC-32 values of pal_tab.h and plat_verify_tab.h.

// LZO1X (minilzo's lzo1x_decompress_safe format), for the SjCRUNCH-packed SLES_549.45.
bool lzo1x(const Uint8 *in, size_t n, std::vector<Uint8> &out, size_t limit) {
    size_t ip = 0, t = 0;
    out.clear();
    auto lit = [&](size_t k) -> bool {
        if (ip + k > n || out.size() + k > limit) return false;
        out.insert(out.end(), in + ip, in + ip + k);
        ip += k;
        return true;
    };
    auto back = [&](size_t dist, size_t k) -> bool {
        if (dist > out.size() || out.size() + k > limit) return false;
        size_t p = out.size() - dist;
        for (size_t i = 0; i < k; i++) out.push_back(out[p + i]);
        return true;
    };
    auto ext = [&](size_t base) -> bool {
        while (ip < n && in[ip] == 0) { t += 255; ip++; }
        if (ip >= n) return false;
        t += base + in[ip++];
        return true;
    };
    enum { LOOP, FIRST, MATCH, DONE, NEXT } st = LOOP;
    if (n == 0) return false;
    if (in[0] > 17) {
        t = in[ip++] - 17;
        if (t < 4) st = NEXT;
        else { if (!lit(t)) return false; st = FIRST; }
    }
    for (;;) {
        if (ip >= n && st != DONE) return false; // every other state reads a byte first
        switch (st) {
        case LOOP:
            t = in[ip++];
            if (t >= 16) { st = MATCH; break; }
            if (t == 0 && !ext(15)) return false;
            if (!lit(t + 3)) return false;
            st = FIRST;
            break;
        case FIRST:
            t = in[ip++];
            if (t >= 16) { st = MATCH; break; }
            if (ip >= n || !back(1 + 0x0800 + (t >> 2) + ((size_t)in[ip] << 2), 3)) return false;
            ip++;
            st = DONE;
            break;
        case MATCH:
            if (t >= 64) {
                if (ip >= n || !back(1 + ((t >> 2) & 7) + ((size_t)in[ip] << 3), (t >> 5) + 1)) return false;
                ip++;
            } else if (t >= 32) {
                t &= 31;
                if (t == 0 && !ext(31)) return false;
                if (ip + 2 > n || !back(1 + ((in[ip] | (size_t)in[ip + 1] << 8) >> 2), t + 2)) return false;
                ip += 2;
            } else if (t >= 16) {
                size_t dist = (t & 8) << 11;
                t &= 7;
                if (t == 0 && !ext(7)) return false;
                if (ip + 2 > n) return false;
                dist += (in[ip] | (size_t)in[ip + 1] << 8) >> 2;
                ip += 2;
                if (dist == 0) return t == 1;
                if (!back(dist + 0x4000, t + 2)) return false;
            } else {
                if (ip >= n || !back(1 + (t >> 2) + ((size_t)in[ip] << 2), 2)) return false;
                ip++;
            }
            st = DONE;
            break;
        case DONE:
            t = in[ip - 2] & 3;
            st = t == 0 ? LOOP : NEXT;
            break;
        case NEXT:
            if (!lit(t)) return false;
            if (ip >= n) return false;
            t = in[ip++];
            st = MATCH;
            break;
        }
    }
}

// SjCRUNCH v0.3: (packed, unpacked, load, entry), the tag, then blocks (unpacked, packed, data) to unpacked == 0.
std::vector<Uint8> sjcrunch_unpack(const std::vector<Uint8> &elf) {
    static const char tag[] = "SjCRUNCH v0.3 - By Sjeep";
    for (size_t at = 0x10; at + sizeof(tag) < elf.size(); at++) {
        if (memcmp(&elf[at], tag, sizeof(tag) - 1) != 0) continue;
        Uint32 rec[4];
        memcpy(rec, &elf[at - 0x10], 16);
        if (!(rec[2] > 0 && rec[2] < 0x2000000 && rec[3] >= rec[2] && rec[3] < rec[2] + rec[1] && rec[1] < 0x2000000)) continue;
        std::vector<Uint8> img, part;
        size_t pos = at + 0x20;
        for (;;) {
            Uint32 b[2];
            if (pos + 8 > elf.size()) throw Stop{"SLES_549.45 on this disc is damaged (SjCRUNCH)."};
            memcpy(b, &elf[pos], 8);
            if (b[0] == 0) break;
            if (pos + 8 + b[1] > elf.size()) throw Stop{"SLES_549.45 on this disc is damaged (SjCRUNCH)."};
            if (b[1] < b[0]) {
                if (!lzo1x(&elf[pos + 8], b[1], part, b[0]) || part.size() != b[0]) throw Stop{"SLES_549.45 on this disc is damaged (LZO)."};
                img.insert(img.end(), part.begin(), part.end());
            } else {
                img.insert(img.end(), elf.begin() + pos + 8, elf.begin() + pos + 8 + b[0]);
            }
            pos += 8 + b[1];
        }
        if (img.size() != rec[1]) throw Stop{"SLES_549.45 on this disc is damaged (size)."};
        return img;
    }
    throw Stop{"SLES_549.45 on this disc is not the packed program the PAL setup knows."};
}

bool is_sjcrunch(const std::vector<Uint8> &elf) {
    static const char tag[] = "SjCRUNCH v0.3 - By Sjeep";
    for (size_t at = 0; at + sizeof(tag) < elf.size(); at++) {
        if (memcmp(&elf[at], tag, sizeof(tag) - 1) == 0) return true;
    }
    return false;
}

// The European program as it lies in PS2 memory, from `load` on: a plain ELF (the retail disc's layout) is laid
// out by its program headers; a SjCRUNCH-packed one (re-packed images) is unpacked as its loader does.
std::vector<Uint8> program_image(const std::vector<Uint8> &elf, Uint32 &load) {
    if (is_sjcrunch(elf)) {
        std::vector<Uint8> img = sjcrunch_unpack(elf);
        static const char tag[] = "SjCRUNCH v0.3 - By Sjeep";
        for (size_t at = 0x10; at + sizeof(tag) < elf.size(); at++) {
            Uint32 rec[4];
            if (memcmp(&elf[at], tag, sizeof(tag) - 1) != 0) continue;
            memcpy(rec, &elf[at - 0x10], 16);
            if (rec[2] > 0 && rec[2] < 0x2000000 && rec[1] == img.size()) { load = rec[2]; return img; }
        }
        throw Stop{"SLES_549.45 on this disc is damaged (SjCRUNCH)."};
    }
    if (elf.size() < 0x34 || memcmp(elf.data(), "\177ELF", 4) != 0) {
        throw Stop{"SLES_549.45 on this disc is neither a PS2 program nor SjCRUNCH-packed."};
    }
    Uint32 phoff;
    Uint16 phentsize, phnum;
    memcpy(&phoff, &elf[0x1C], 4);
    memcpy(&phentsize, &elf[0x2A], 2);
    memcpy(&phnum, &elf[0x2C], 2);
    Uint32 lo = 0xFFFFFFFFu, hi = 0;
    for (Uint32 i = 0; i < phnum && (size_t)phoff + (i + 1) * (size_t)phentsize <= elf.size(); i++) {
        Uint32 ph[8];
        memcpy(ph, &elf[phoff + (size_t)i * phentsize], sizeof(ph));
        if (ph[0] == 1 && ph[5] != 0) { lo = ph[2] < lo ? ph[2] : lo; hi = ph[2] + ph[5] > hi ? ph[2] + ph[5] : hi; }
    }
    if (lo > kRomBase || hi < kRomEnd || hi - lo > 0x2000000) {
        throw Stop{"SLES_549.45 on this disc does not load the game at 0x100000 (an unknown packer?).\n"
                   "Known: a plain ELF, and SjCRUNCH v0.3."};
    }
    std::vector<Uint8> img(hi - lo, 0);
    for (Uint32 i = 0; i < phnum && (size_t)phoff + (i + 1) * (size_t)phentsize <= elf.size(); i++) {
        Uint32 ph[8];
        memcpy(ph, &elf[phoff + (size_t)i * phentsize], sizeof(ph));
        if (ph[0] == 1 && ph[5] != 0 && (size_t)ph[1] + ph[4] <= elf.size() && ph[4] <= ph[5]) {
            memcpy(&img[ph[2] - lo], &elf[ph[1]], ph[4]);
        }
    }
    load = lo;
    return img;
}

Uint32 crc32_of(const Uint8 *p, size_t n, Uint32 c = 0) {
    static Uint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (Uint32 i = 0; i < 256; i++) {
            Uint32 r = i;
            for (int k = 0; k < 8; k++) r = r & 1 ? 0xEDB88320u ^ (r >> 1) : r >> 1;
            table[i] = r;
        }
        ready = true;
    }
    c = ~c;
    for (size_t i = 0; i < n; i++) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}

void write_file(const std::string &path, const void *data, size_t n) {
    SDL_IOStream *out = SDL_IOFromFile(path.c_str(), "wb");
    if (out == NULL || SDL_WriteIO(out, data, n) != n) {
        if (out != NULL) SDL_CloseIO(out);
        throw Stop{"Could not write " + path + ". Is the disk full?"};
    }
    SDL_CloseIO(out);
}

// The program of a European image: SLES_549.45, or (changed images) the one SYSTEM.CNF starts. NULL: not that game.
const IsoFile *pal_boot(Iso &iso) {
    const IsoFile *f = iso.find("SLES_549.45"), *cnf = iso.find("SYSTEM.CNF");
    if (f != NULL) return f;
    if (iso.find("DATA/PZS3EU1.AFS") == NULL || cnf == NULL || cnf->size > 4096) return NULL;
    std::string text((size_t)cnf->size, 0);
    iso.read(cnf->offset, &text[0], text.size());
    size_t at = upper(text).find("CDROM0:");
    if (at == std::string::npos) return NULL;
    at += 7;
    while (at < text.size() && (text[at] == '\\' || text[at] == '/')) at++;
    return iso.find(text.substr(at, text.find_first_of(";\r\n ", at) - at).c_str());
}

// The original European disc (PAL, SLES-54945): the size of its image, its two programs, and everything the setup takes
// from it (the SHA-1 of those files one after another). Another image can be set up too, and is called changed.
const Uint64 kOriginalSize = 3199631360ull;
const char *kOriginalSles = "3e125092c12ea54e6376d8e736241a62a903776c";
const char *kOriginalDbzp = "7aa01db9d405852bc3374f4273e0be3aaa3b84ad";
const char *kOriginalData = "328d64ea9f89d0dbd97e86c39689c3fa9d4e831b";

std::string sha_of(Iso &iso, const IsoFile *f) {
    std::vector<Uint8> b((size_t)f->size);
    iso.read(f->offset, b.data(), b.size());
    Sha1 s;
    s.add(b.data(), b.size());
    return s.hex();
}

// Whether the image is the original's by its size and its programs (at once; the files are checked as they are copied).
bool original_programs(Iso &iso, std::string *what) {
    const IsoFile *sles = pal_boot(iso), *dbzp = iso.find("BIN/DBZP.BIN");
    if (sles == NULL || dbzp == NULL) return false;
    std::string a = sha_of(iso, sles), b = sha_of(iso, dbzp);
    if (what != NULL) *what = a + " " + b;
    return SDL_GetIOSize(iso.io) == (Sint64)kOriginalSize && a == kOriginalSles && b == kOriginalDbzp;
}

// The program data: SLES_549.45 unpacked, the tables copied to the USA places (pal_tab.h), the region strings put
// back, written as gamedata/disc/SLUS_216.78 (one section at 0x100000), DBZP.BIN as it is, and PAL.txt.
void step_pal_program(Iso &iso, const std::string &path, const std::string &root) {
    step("European disc (program data)");
    iso.open(path);
    const IsoFile *sles = pal_boot(iso), *dbzp = iso.find("BIN/DBZP.BIN");
    if (sles == NULL || dbzp == NULL) {
        throw Stop{"This is not a disc image of the European release (PAL, SLES-54945) of Budokai Tenkaichi 3."};
    }
    say("@note reading SLES_549.45");
    std::vector<Uint8> elf((size_t)sles->size), menu((size_t)dbzp->size);
    iso.read(sles->offset, elf.data(), elf.size());
    iso.read(dbzp->offset, menu.data(), menu.size());
    Uint32 load = 0;
    std::vector<Uint8> img = program_image(elf, load);
    std::vector<Uint8> flat(kRomEnd - kRomBase, 0);
    unsigned strings = 0; // (bits: which of the region strings were where they are in SLES-54945)
    for (auto &c : kPalCopy) {
        if (c[1] < load || (size_t)(c[1] - load) + c[2] > img.size() || (size_t)c[0] + c[2] > flat.size()) {
            throw Stop{"The European program on this disc is smaller than SLES-54945's: not that release?"};
        }
        memcpy(&flat[c[0]], &img[c[1] - load], c[2]);
        for (auto &fix : kPalFix) {
            size_t len = strlen(fix[0]);
            unsigned bit = 1u << (&fix - kPalFix);
            for (size_t i = c[0]; i + len <= (size_t)c[0] + c[2]; i++) {
                if (memcmp(&flat[i], fix[0], len) == 0) { memcpy(&flat[i], fix[1], len); strings |= bit; }
            }
        }
    }
    Sha1 f;
    f.add(flat.data(), flat.size());
    bool known = f.hex() == kPalFlatSha1;
    int found = 0;
    for (unsigned s = strings; s != 0; s &= s - 1) found++;
    if (!known && found < 3) {
        // the tables are not at SLES-54945's places: copying from there would give the game wrong data
        throw Stop{"The game's program on this disc is laid out in another way than the European release's\n"
                   "(SLES-54945), so its tables cannot be found. Is it Budokai Tenkaichi 3 for PlayStation 2?"};
    }
    // the value the game computes at start, over this disc's own tables (a changed image has other values)
    Uint64 fnv = 0xCBF29CE484222325ull;
    for (auto &r : kPalRuns) {
        const std::vector<Uint8> &src = r[0] ? menu : flat;
        if ((size_t)r[1] + r[2] > src.size()) throw Stop{"BIN/DBZP.BIN on this disc is smaller than the European release's."};
        for (unsigned i = 0; i < r[2]; i++) fnv = (fnv ^ src[r[1] + i]) * 0x100000001B3ull;
    }
    // ELF32: header, the table image at file offset 0x100 as section 1 (.data at 0x100000), .shstrtab, section headers
    static const char shstr[] = "\0.data\0.shstrtab";
    Uint32 dataOff = 0x100, strOff = dataOff + (Uint32)flat.size(), shoff = (strOff + (Uint32)sizeof(shstr) + 3) & ~3u;
    std::vector<Uint8> out(shoff + 3 * 0x28, 0);
    memcpy(&out[0], "\177ELF\1\1\1", 7);
    Uint16 h16[] = {2, 8};
    memcpy(&out[16], h16, 4);
    Uint32 h32[] = {1, kRomBase, 0, shoff, 0};
    memcpy(&out[20], h32, sizeof(h32));
    Uint16 h16b[] = {0x34, 0, 0, 0x28, 3, 2};
    memcpy(&out[40], h16b, sizeof(h16b));
    memcpy(&out[dataOff], flat.data(), flat.size());
    memcpy(&out[strOff], shstr, sizeof(shstr));
    Uint32 s1[10] = {1, 1, 3, kRomBase, dataOff, (Uint32)flat.size(), 0, 0, 16, 0};
    Uint32 s2[10] = {7, 3, 0, 0, strOff, (Uint32)sizeof(shstr), 0, 0, 1, 0};
    memcpy(&out[shoff + 0x28], s1, sizeof(s1));
    memcpy(&out[shoff + 0x50], s2, sizeof(s2));
    std::string disc = root + "gamedata/disc/";
    SDL_CreateDirectory((root + "gamedata").c_str());
    SDL_CreateDirectory(disc.c_str());
    SDL_CreateDirectory((disc + "BIN").c_str());
    write_file(disc + "SLUS_216.78", out.data(), out.size());
    write_file(disc + "BIN/DBZP.BIN", menu.data(), menu.size());
    char text[512];
    snprintf(text, sizeof(text),
             "region PAL SLES-54945\nmade by the setup window (port/setup/native.cpp, pal_tab.h)\n"
             "program: %s\ntables image: %s\nvalues-fnv 0x%016llx\n",
             is_sjcrunch(elf) ? "SjCRUNCH v0.3, unpacked" : "plain ELF",
             known ? "the same as install_pal.py's reference" : "another than the reference, same places",
             (unsigned long long)fnv);
    write_file(disc + "PAL.txt", text, strlen(text));
    std::string sums;
    bool original = original_programs(iso, &sums);
    say((original ? "@ok original disc, programs " : "@ok changed disc, programs ") + sums);
}

// The archives in the USA numbering, the loose files under the USA names, BIN/.
void step_pal_data(Iso &iso, const std::string &root) {
    std::string data = root + "gamedata/", marker = data + ".installed";
    SDL_PathInfo info;
    step("European disc (game data)");
    if (SDL_GetPathInfo(marker.c_str(), &info)) {
        say("@skip already unpacked");
        return;
    }
    std::vector<Uint8> buf(1 << 20), blob;
    const IsoFile *afs[3];
    std::vector<Uint32> table[3];
    for (int k = 0; k < 3; k++) {
        char name[32];
        snprintf(name, sizeof(name), "DATA/PZS3EU%d.AFS", k);
        afs[k] = iso.find(name);
        Uint8 head[8];
        Uint32 count = 0;
        if (afs[k] == NULL) throw Stop{std::string("The European disc image has no ") + name + "."};
        iso.read(afs[k]->offset, head, 8);
        memcpy(&count, head + 4, 4);
        if (memcmp(head, "AFS\0", 4) != 0 || (Uint64)count * 8 + 8 > afs[k]->size) throw Stop{std::string("An archive on the disc (") + name + ") is damaged."};
        table[k].resize((size_t)count * 2);
        iso.read(afs[k]->offset + 8, table[k].data(), table[k].size() * 4);
    }
    Sha1 all; // (of everything copied: whether it is the original disc's)
    int same = 0, same1 = 0, missing = 0, files = 0, at = 0, total = kVerifyCount[0] + kVerifyCount[1] + kVerifyCount[2];
    for (int k = 0; k < 3; k++) {
        char dir[64];
        snprintf(dir, sizeof(dir), "pzs3us%d/", k);
        SDL_CreateDirectory((data + dir).c_str());
        for (int i = 0; i < kVerifyCount[k]; i++, at++) {
            // where SLES-54945 has the file; when that is not the USA one, where the reference image has an identical
            // copy (taken only if this image has it there too). Entries after the last one asked for do not matter:
            // the original disc's archive 1 has 3645, re-packed ones more.
            int from[2][2] = {{k, i}, {-1, 0}};
            if (k == 1) {
                for (auto &r : kPalUs1Runs) if (i >= r[0] && i <= r[1]) from[0][1] = i + r[2];
                for (int e = 0; e < kPalElsewhere1Count; e++) if (kPalElsewhere1[e][0] == i) { from[1][0] = kPalElsewhere1[e][1]; from[1][1] = kPalElsewhere1[e][2]; }
            } else if (k == 2) {
                for (int e = 0; e < kPalElsewhere2Count; e++) if (kPalElsewhere2[e][0] == i) { from[1][0] = kPalElsewhere2[e][1]; from[1][1] = kPalElsewhere2[e][2]; }
            }
            bool have = false, identical = false;
            for (int c = 1; c >= 0 && !identical; c--) {
                int sk = from[c][0], si = from[c][1];
                if (sk < 0 || (size_t)si * 2 + 1 >= table[sk].size() || (Uint64)table[sk][si * 2] + table[sk][si * 2 + 1] > afs[sk]->size) continue;
                blob.resize(table[sk][si * 2 + 1]);
                if (!blob.empty()) iso.read(afs[sk]->offset + table[sk][si * 2], blob.data(), blob.size());
                have = c == 0 || have;
                identical = blob.size() == kVerify[at][0] && crc32_of(blob.data(), blob.size()) == kVerify[at][1];
            }
            if (!have && !identical) {
                if (k != 2) {
                    char why[160];
                    snprintf(why, sizeof(why), "DATA/PZS3EU%d.AFS on this disc image has only %u entries: files of the game are missing.\nThe image is cut short or damaged.", k, (unsigned)(table[k].size() / 2));
                    throw Stop{why};
                }
                blob.clear(); // (a sound this image does not have)
                missing++;
            }
            char name[32];
            snprintf(name, sizeof(name), "%05d.bin", i);
            write_file(data + dir + name, blob.data(), blob.size());
            all.add(blob.data(), blob.size());
            if (identical) { same++; same1 += k == 1; }
            files++;
            if (files % 500 == 0) {
                char line[64];
                snprintf(line, sizeof(line), "@note %d%%, %d files", files * 100 / total, files);
                say(line);
                check_cancel();
            }
        }
    }
    if (same1 < 400) { // (the reference image: 2326. Next to none: the archive's files are in another order)
        throw Stop{"The game's files on this disc image are in another order than the European release's."};
    }
    // (another image of the disc may have more files identical to the USA ones, or fewer: reported, not required)
    static const char *const kLoose[4][2] = {{"DATA/ZS3EUOP.ADX", "ZS3USOP.ADX"}, {"DATA/ZS3EUOP.PSS", "ZS3USOP.PSS"},
                                             {"DATA/ZS3EUED.ADX", "ZS3USED.ADX"}, {"DATA/ZS3EUED.PSS", "ZS3USED.PSS"}};
    SDL_CreateDirectory((data + "disc/DATA").c_str());
    for (auto &l : kLoose) {
        const IsoFile *f = iso.find(l[0]);
        if (f == NULL) {
            say(std::string("@note this image has no ") + l[0]);
            continue;
        }
        copy_out(iso, f->offset, f->size, data + "disc/DATA/" + l[1], buf, &all);
    }
    for (auto &f : iso.files) {
        std::string u = upper(f.path);
        if (u.rfind("BIN/", 0) == 0 && u != "BIN/DBZP.BIN") {
            std::string out = data + "disc/" + u;
            SDL_CreateDirectory(out.substr(0, out.rfind('/')).c_str());
            copy_out(iso, f.offset, f.size, out, buf, &all);
        }
    }
    write_file(marker, "PAL\n", 4);
    char line[192];
    std::string sum = all.hex();
    snprintf(line, sizeof(line), "@ok %d files, %s, sha1 %s%s", files, sum == kOriginalData ? "all original" : "some changed", sum.c_str(), missing ? "; some sounds are not on this image" : "");
    say(line);
}

void work(std::string root, std::string path) {
    try {
        sStep = 0;
        // (v54.2: the European disc is the only one this version is set up from)
        sSteps = 4;
        {
            Iso iso;
            step_pal_program(iso, path, root);
            check_cancel();
            step_pal_data(iso, root);
            check_cancel();
        }
        step_eu(root, path);
        check_cancel();
        step_test(root);
        say("@done " + root + kGame);
    } catch (const Stop &s) {
        std::string why = s.why;
        for (size_t i = 0; (i = why.find('\n', i)) != std::string::npos;) {
            why.replace(i, 1, "\\n");
        }
        say("@fail");
        say("@stopped " + why);
    }
    sRunning = false;
}

} // namespace

int Native_CheckImage(const std::string &path) {
    try {
        Iso iso;
        iso.open(path);
        if (pal_boot(iso) == NULL || iso.find("DATA/PZS3EU1.AFS") == NULL) return 4;
        return original_programs(iso, NULL) ? 1 : 5;
    } catch (const Stop &) {
        return 3;
    }
}

void Native_Start(const std::string &root, const std::string &iso) {
    if (sThread.joinable()) {
        sThread.join();
    }
    sCancel = false;
    sRunning = true;
    sThread = std::thread(work, root, iso);
}

bool Native_Poll(std::string &line) {
    std::lock_guard<std::mutex> lock(sLock);
    if (sLines.empty()) {
        return false;
    }
    line = sLines.front();
    sLines.erase(sLines.begin());
    return true;
}

bool Native_Running() { return sRunning; }

void Native_Cancel() { sCancel = true; }

void Native_Join() {
    sCancel = true;
    if (sThread.joinable()) {
        sThread.join();
    }
}

bool Native_Installed(const std::string &root) {
    SDL_PathInfo info;
    return SDL_GetPathInfo((root + "gamedata/.installed").c_str(), &info);
}
