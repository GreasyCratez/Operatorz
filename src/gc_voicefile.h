// gc_voicefile.h - reads the voice files of the six-operator FM synths of the 1980s in the shapes people have kept them.
// Worker thread or constructor only (allocates), never process().
// The same file is used by Operatorz and Formantz: change both copies together.
//
// Read: 32-voice dumps (F0 43 0n 09), single voices (F0 43 0n 00 01 1B), both also as a MIDI file stores them (a length after F0),
// dumps cut short (the voices that are whole), and bare voices without any header (128 or 155 bytes each).
// The checksum is not a reason to refuse a file: old collections are full of wrong ones. The callers keep every value in its range.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gcdx {
constexpr int kVoiceBytes = 155, kPacked = 128;
typedef std::array<uint8_t, kVoiceBytes> Voice;            // one value a byte, operator 6 first, the name in the last ten
struct File {
    std::vector<std::vector<Voice>> banks;                 // up to 32 voices each; single voices are gathered in the last ones
    const char* why = "No six-operator voices in it";               // for the player, when banks is empty
};

inline void unpack(const uint8_t* p, Voice& b) {           // 128 packed bytes -> 155
    for (size_t k = 0; k < 6; k++) {
        const uint8_t* q = p + 17 * k;
        uint8_t* o = b.data() + 21 * k;
        for (int i = 0; i < 11; i++) o[i] = q[i] & 127;
        o[11] = q[11] & 3; o[12] = (q[11] >> 2) & 3;
        o[13] = q[12] & 7; o[20] = (q[12] >> 3) & 15;
        o[14] = q[13] & 3; o[15] = (q[13] >> 2) & 7;
        o[16] = q[14] & 127;
        o[17] = q[15] & 1; o[18] = (q[15] >> 1) & 31;
        o[19] = q[16] & 127;
    }
    const uint8_t* q = p + 102;
    uint8_t* o = b.data() + 126;
    for (int i = 0; i < 8; i++) o[i] = q[i] & 127;
    o[8] = q[8] & 31; o[9] = q[9] & 7; o[10] = (q[9] >> 3) & 1;
    for (int i = 0; i < 4; i++) o[11 + i] = q[10 + i] & 127;
    o[15] = q[14] & 1; o[16] = (q[14] >> 1) & 7; o[17] = (q[14] >> 4) & 7;
    for (int i = 0; i < 11; i++) o[18 + i] = q[15 + i] & 127;
}
inline void plain(const uint8_t* p, Voice& b) { for (size_t i = 0; i < b.size(); i++) b[i] = p[i] & 127; }

// Bare voices of `size` bytes, each ending in a ten-letter name: do all the names look like names?
inline bool bare(const std::vector<uint8_t>& f, size_t size) {
    if (f.empty() || f.size() % size != 0) return false;
    size_t letters = 0;
    for (size_t at = size - 10; at < f.size(); at += size)
        for (size_t i = 0; i < 10; i++) {
            const int c = f[at + i] & 127;
            if (c < 32 || c > 126) return false;
            letters += c != 32;
        }
    return letters >= f.size() / size;
}

inline File read(const std::vector<uint8_t>& f, size_t mostBanks, bool headerless = true) {
    File out;
    std::vector<std::vector<Voice>> loose;
    Voice v;
    const size_t n = f.size();
    size_t known = 0;
    for (size_t i = 0; i < n && out.banks.size() + loose.size() < mostBanks;) {
        if (f[i] != 0xF0) { i++; continue; }
        size_t a = i + 1;
        for (int k = 0; k < 3 && a < n && (f[a] & 128) != 0 && f[a] < 0xF0; k++) a++;      // a MIDI file's length: 81 22, A0 07
        if (a > i + 1) a++;
        if (a + 5 > n || f[a] != 0x43 || (f[a + 1] & 0x70) != 0) { i++; continue; }
        const int kind = f[a + 2];
        const size_t body = a + 5, left = n - body;
        known++;
        if (kind == 9) {
            size_t have = left < 32 * kPacked ? left : 32 * kPacked;
            if (have < 32 * kPacked) for (size_t k = 0; k < have; k++) if (f[body + k] >= 0xF0) have = k;     // cut short: up to its end
            std::vector<Voice> bank;
            for (size_t k = 0; k + kPacked <= have; k += kPacked) { unpack(&f[body + k], v); bank.push_back(v); }
            i = body + have;
            if (!bank.empty()) out.banks.push_back(std::move(bank));
        } else if (kind == 0 && left >= kVoiceBytes) {
            plain(&f[body], v);
            if (loose.empty() || loose.back().size() == 32) loose.emplace_back();
            loose.back().push_back(v);
            i = body + kVoiceBytes;
        } else {
            if (kind == 3 || kind == 4) out.why = "4-operator voices, not 6";
            i++;
        }
    }
    for (auto& k : loose) out.banks.push_back(std::move(k));
    if (out.banks.empty() && headerless)
        for (size_t size : {size_t(kPacked), size_t(kVoiceBytes)}) {
            if (!bare(f, size)) continue;
            for (size_t at = 0; at < n; at += size) {
                if (out.banks.empty() || out.banks.back().size() == 32) { if (out.banks.size() >= mostBanks) break; out.banks.emplace_back(); }
                if (size == size_t(kPacked)) unpack(&f[at], v); else plain(&f[at], v);
                out.banks.back().push_back(v);
            }
            break;
        }
    if (out.banks.empty() && known == 0 && n == 0) out.why = "Cannot read that file";
    return out;
}
} // namespace gcdx
