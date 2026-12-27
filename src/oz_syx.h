// oz_syx.h - voice banks for Operatorz: the 32-voice system-exclusive files that six-operator FM instruments of the 1980s send
// and that people have kept ever since (.syx, .sysex), and the search for them. Worker thread only (allocates, does I/O).
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// The layout of the 128 bytes of a voice is a published fact; the reader below is our own. Files are looked for in a folder named
// "Operatorz Voices" on every drive and in the plugin's own Content/Voices. No voice of another maker is shipped.
// File access uses only fopen/fread/opendir/readdir (no stat: its arm32 ABI broke an earlier plugin).
#pragma once
#include "oz_params.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#if !defined(_WIN32)
#include <dirent.h>
#else
#include "win_files.h"
#endif

namespace oz {
#if defined(_WIN32)
using namespace winfs;
#endif
constexpr int kNameLen = 15;
struct VoiceBank {
    int index = -1, count = 0;                       // index: the Voice Bank knob
    float v[32][kPerCh];
    char name[32][kNameLen + 1];
};

inline void blankVoice(float* v) { static const std::vector<float> d = [] { std::vector<float> q; for (int j = 0; j < kPerCh; j++) q.push_back(descriptor(kCh0 + j).def); return q; }(); std::copy(d.begin(), d.end(), v); }

// 155 one-value-per-byte parameters, in the instruments' own order, into a channel's settings
inline void readVoice(const uint8_t* b, float* v, char* name) {
    blankVoice(v);
    auto put = [&](int j, int x) { const mpc::Param d = descriptor(kCh0 + j); v[j] = std::min(d.max, std::max(d.min, float(x))); };
    for (int k = 0; k < 6; k++) {
        const uint8_t* q = b + 21 * k;               // operator 6 comes first
        const int o = kChan + (5 - k) * kOper;
        static const int to[21] = {p_r1, p_r2, p_r3, p_r4, p_l1, p_l2, p_l3, p_l4, p_bp, p_ld, p_rd, p_lc, p_rc, p_rs, p_ams, p_vel, p_lev, p_mode, p_coarse, p_fine, p_det};
        for (int i = 0; i < 21; i++) put(o + to[i], i == 20 ? q[i] - 7 : q[i]);
        put(o + p_on, 1);
    }
    const uint8_t* g = b + 126;
    static const int to[18] = {c_pr1, c_pr2, c_pr3, c_pr4, c_pl1, c_pl2, c_pl3, c_pl4, c_alg, c_fb, c_osync, c_lspeed, c_ldelay, c_lpmd, c_lamd, c_lsync, c_lwave, c_lpms};
    for (int i = 0; i < 18; i++) put(to[i], i == 8 ? g[i] + 1 : g[i]);
    put(c_trans, g[18] - 24);
    int n = 0;
    for (; n < 10; n++) { const char c = char(g[19 + n] & 127); name[n] = c >= 32 && c < 127 ? c : ' '; }
    while (n > 0 && name[n - 1] == ' ') n--;
    name[n] = 0;
    if (n == 0) std::strcpy(name, "(no name)");
}
inline void unpackVoice(const uint8_t* p, uint8_t* b) {        // 128 packed bytes -> 155
    for (int k = 0; k < 6; k++) {
        const uint8_t* q = p + 17 * k;
        uint8_t* o = b + 21 * k;
        for (int i = 0; i < 11; i++) o[i] = q[i] & 127;
        o[11] = q[11] & 3; o[12] = (q[11] >> 2) & 3;
        o[13] = q[12] & 7; o[20] = (q[12] >> 3) & 15;
        o[14] = q[13] & 3; o[15] = (q[13] >> 2) & 7;
        o[16] = q[14] & 127;
        o[17] = q[15] & 1; o[18] = (q[15] >> 1) & 31;
        o[19] = q[16] & 127;
    }
    const uint8_t* q = p + 102;
    uint8_t* o = b + 126;
    for (int i = 0; i < 8; i++) o[i] = q[i] & 127;
    o[8] = q[8] & 31; o[9] = q[9] & 7; o[10] = (q[9] >> 3) & 1;
    for (int i = 0; i < 4; i++) o[11 + i] = q[10 + i] & 127;
    o[15] = q[14] & 1; o[16] = (q[14] >> 1) & 7; o[17] = (q[14] >> 4) & 7;
    for (int i = 0; i < 11; i++) o[18 + i] = q[15 + i] & 127;
}

// Every bank in a file: 32-voice dumps, single voices (gathered, up to 32), or 4096 bare bytes. The checksum is not a reason to
// refuse a file: old collections are full of wrong ones; every value is kept inside its range instead.
inline std::vector<std::unique_ptr<VoiceBank>> readSyx(const std::vector<uint8_t>& f) {
    std::vector<std::unique_ptr<VoiceBank>> out;
    std::unique_ptr<VoiceBank> loose;
    uint8_t b[155];
    auto bulk = [&](const uint8_t* p) {
        std::unique_ptr<VoiceBank> k(new VoiceBank());
        for (int i = 0; i < 32; i++) { unpackVoice(p + 128 * i, b); readVoice(b, k->v[i], k->name[i]); }
        k->count = 32;
        out.push_back(std::move(k));
    };
    for (size_t i = 0; i + 6 < f.size() && out.size() < 64;) {
        if (f[i] != 0xF0 || f[i + 1] != 0x43 || (f[i + 2] & 0x70) != 0) { i++; continue; }
        const int kind = f[i + 3];
        if (kind == 9 && i + 6 + 4096 <= f.size()) { bulk(&f[i + 6]); i += 6 + 4096; }
        else if (kind == 0 && i + 6 + 155 <= f.size()) {
            if (!loose) loose.reset(new VoiceBank());
            if (loose->count < 32) { readVoice(&f[i + 6], loose->v[loose->count], loose->name[loose->count]); loose->count++; }
            i += 6 + 155;
        } else i++;
    }
    if (loose) out.push_back(std::move(loose));
    if (out.empty() && f.size() == 4096 && std::all_of(f.begin(), f.end(), [](uint8_t c) { return c < 128; })) bulk(f.data());
    return out;
}

struct BankFile { std::string path, label; int part = 0; };      // part: which bank of the file

inline bool endsWith(const std::string& s, const char* suf) {
    const size_t n = std::strlen(suf);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++) { char c = s[s.size() - n + i]; if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a'); if (c != suf[i]) return false; }
    return true;
}
inline std::vector<uint8_t> readFile(const std::string& path) {
    std::vector<uint8_t> d;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        d.resize(1 << 19);                            // half a megabyte is over 100 banks
        d.resize(std::fread(d.data(), 1, d.size(), f));
        std::fclose(f);
    }
    return d;
}
inline void findSyx(const std::string& dir, int depth, std::vector<std::string>& out, size_t most) {
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    std::vector<std::string> files, dirs;
    while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n.empty() || n[0] == '.') continue;
        if (endsWith(n, ".syx") || endsWith(n, ".sysex")) files.push_back(dir + "/" + n);
        else if (e->d_type != DT_REG && depth > 0) dirs.push_back(dir + "/" + n);
        if (files.size() + dirs.size() > 5000) break;
    }
    closedir(d);
    std::sort(files.begin(), files.end());
    std::sort(dirs.begin(), dirs.end());
    for (auto& f : files) if (out.size() < most) out.push_back(f);
    for (auto& q : dirs) if (out.size() < most) findSyx(q, depth - 1, out, most);
}
// the folders voices are looked for in: plugin = this plugin's folder on the drive
inline std::vector<std::string> voicePlaces(const std::string& plugin) {
    std::vector<std::string> p;
    auto add = [&](const std::string& s) { if (std::find(p.begin(), p.end(), s) == p.end()) p.push_back(s); };
    if (!plugin.empty()) add(plugin + "/Content/Voices");
#if defined(_WIN32)
    for (const auto& q : winfs::allPlaces()) add(q.second + "/Operatorz Voices");
#else
    auto up = [](const std::string& s) { const size_t k = s.find_last_of('/'); return k == std::string::npos ? std::string() : s.substr(0, k); };
    const std::string drive = up(up(plugin));
    if (!drive.empty()) add(drive + "/Operatorz Voices");
    for (const char* root : {"/media", "/mnt"})
        if (DIR* d = opendir(root)) {
            std::vector<std::string> n;
            while (dirent* e = readdir(d)) if (e->d_name[0] != '.') n.push_back(e->d_name);
            closedir(d);
            std::sort(n.begin(), n.end());
            for (auto& q : n) add(std::string(root) + "/" + q + "/Operatorz Voices");
        }
#endif
    return p;
}
inline std::string fit(const std::string& s, size_t most) { return s.size() <= most ? s : s.substr(0, most - 8) + ".." + s.substr(s.size() - 6); }

inline std::vector<BankFile> listBanks(const std::vector<std::string>& places, size_t most) {
    std::vector<BankFile> out;
    std::vector<std::string> files;
    for (auto& p : places) findSyx(p, 4, files, most);
    for (auto& f : files) {
        const int n = int(readSyx(readFile(f)).size());
        std::string s = f.substr(f.find_last_of('/') + 1);
        s.resize(s.find_last_of('.'));                  // .syx or .sysex
        for (int k = 0; k < n && out.size() < most; k++) {
            BankFile b;
            b.path = f; b.part = k;
            b.label = n > 1 ? fit(s, 15) + " " + std::to_string(k + 1) : fit(s, 18);
            out.push_back(b);
        }
    }
    return out;
}
} // namespace oz
