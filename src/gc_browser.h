// gc_browser.h - a file browser on the plugin's own screen: drives, folders and the files a test accepts, eight rows a page.
// Worker thread or constructor only (I/O, allocation), never process(). The plugin copies row() and where() into its labels.
// The same file is used by Operatorz and Formantz: change both copies together. Include win_files.h first on Windows.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#if !defined(_WIN32)
#include <dirent.h>
#else
#include "win_files.h"
#endif

namespace gcb {
#if defined(_WIN32)
using namespace winfs;
#endif
constexpr int kRows = 8;
// command bits, set by the audio thread from the keys: bits 0..7 a row, then these
constexpr unsigned kUp = 1u << kRows, kPrev = kUp << 1, kNext = kUp << 2, kLoad = kUp << 3;
constexpr int kKeys = kRows + 4, kLoadKey = kRows + 3;      // LOAD came later: the plugins add its parameter last

inline std::string fit(const std::string& s, size_t most) { return s.size() <= most ? s : s.substr(0, most - 10) + ".." + s.substr(s.size() - 8); }

class Browser {
public:
    typedef bool (*Accept)(const std::string&);
    explicit Browser(Accept a) : accept_(a) { open(""); }

    // one or more command bits; returns the path of a file to load, "" otherwise. A tap picks a file; LOAD, or a second tap, loads it.
    std::string run(unsigned cmd) {
        std::string picked;
        note_.clear();
        if (cmd & kUp) up();
        if (cmd & kPrev) turn(-1);
        if (cmd & kNext) turn(1);
        if (cmd & kLoad) { if (chosen_.empty()) note_ = "Tap a file, then LOAD"; else picked = chosen_; }
        for (int r = 0; r < kRows; ++r) {
            if (!(cmd & (1u << r))) continue;
            const size_t k = (size_t)(page_ * kRows + r);
            if (k >= items_.size()) continue;
            const Item it = items_[k];
            if (it.folder) open(it.path);
            else if (it.path == chosen_) picked = it.path;
            else { chosen_ = it.path; note_ = "Press LOAD: " + fit(it.name, 20); }
            break;                                              // the list may have changed: one row a round
        }
        return picked;
    }
    std::string row(int r) const {
        const size_t k = (size_t)(page_ * kRows + r);
        if (k >= items_.size()) return r == 0 && items_.empty() ? "(nothing to load here)" : "";
        return items_[k].folder ? "> " + fit(items_[k].name, 32) : (items_[k].path == chosen_ ? "* " : "") + fit(items_[k].name, 32);
    }
    std::string where() const {
        if (!note_.empty()) return note_;
        std::string s = dir_.empty() ? "DRIVES" : dir_;
        const size_t a = s.find_last_of('/');
        if (a != std::string::npos && a > 0) {                  // the last two names say where we are
            const size_t b = s.find_last_of('/', a - 1);
            if (b != std::string::npos) s = s.substr(b + 1);
        }
        s = fit(s, 30);
        const int pages = (int)((items_.size() + kRows - 1) / kRows);
        if (pages > 1) s += "  " + std::to_string(page_ + 1) + "/" + std::to_string(pages);
        return s;
    }
    void say(const std::string& note) { note_ = note; }

private:
    struct Item { std::string name, path; bool folder; };

    static bool isFolder(const std::string& path, int type) {
        if (type == DT_DIR) return true;
        if (type == DT_REG) return false;
        if (DIR* d = opendir(path.c_str())) { closedir(d); return true; }   // a link, or a file system that does not say
        return false;
    }
    void drives() {
#if defined(_WIN32)
        for (const auto& q : winfs::allPlaces()) items_.push_back({q.first, q.second, true});
#else
#if defined(__APPLE__)
        if (const char* home = std::getenv("HOME")) items_.push_back({"Home", home, true});
        const char* roots[] = {"/Volumes"};
#else
        const char* roots[] = {"/media", "/mnt"};
#endif
        for (const char* root : roots) {
            std::vector<Item> found;
            if (DIR* d = opendir(root)) {
                while (dirent* e = readdir(d)) {
                    const std::string n = e->d_name, p = std::string(root) + "/" + n;
                    if (n[0] != '.' && isFolder(p, e->d_type)) found.push_back({n, p, true});
                }
                closedir(d);
            }
            sort(found);
            items_.insert(items_.end(), found.begin(), found.end());
        }
#endif
    }
    static void sort(std::vector<Item>& v) {
        std::sort(v.begin(), v.end(), [](const Item& a, const Item& b) { return a.folder != b.folder ? a.folder : a.name < b.name; });
    }
    void open(const std::string& dir) {
        dir_ = dir; page_ = 0; items_.clear(); chosen_.clear();
        if (dir_.empty()) { drives(); return; }
        DIR* d = opendir(dir_.c_str());
        if (!d) { note_ = "Cannot open that folder"; return; }
        while (dirent* e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.empty() || n[0] == '.') continue;
            const std::string p = dir_ + "/" + n;
            const bool file = accept_(n);
            if (isFolder(p, e->d_type)) items_.push_back({n, p, true});
            else if (file) items_.push_back({n, p, false});
            if (items_.size() >= 2000) break;
        }
        closedir(d);
        sort(items_);
    }
    void up() {
        if (dir_.empty()) { open(""); return; }                 // at the top: look for drives again
        std::vector<Item> here;
        here.swap(items_);
        drives();
        bool top = false;
        for (const Item& i : items_) if (i.path == dir_) top = true;
        const size_t a = dir_.find_last_of('/');
        open(top || a == std::string::npos ? std::string() : dir_.substr(0, a));
    }
    void turn(int step) {
        const int pages = std::max(1, (int)((items_.size() + kRows - 1) / kRows));
        page_ = (page_ + step + pages) % pages;
    }

    Accept accept_;
    std::string dir_, note_, chosen_;                          // chosen_: the file LOAD loads
    std::vector<Item> items_;
    int page_ = 0;
};
} // namespace gcb
