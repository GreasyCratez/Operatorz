// GreasyCratez Operatorz: two six-operator FM synthesizers under one keyboard. SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// Signal flow:
//   keys -> channel A and/or B (Key Mode) -> each: up to 4 stacked voices of six operators in one of 32 algorithms
//   (oz_engine.h) -> converter -> filter -> place -> both channels -> drive, tone, chorus, delay, reverb (oz_fx.h) -> out
//   Link sends channel B's voices into the phase of channel A's: twelve operators.
//
// The voice pages show ONE channel and ONE operator of it (the "edit set" of parameters, e_ / o_ / x_). syncEdit() copies between
// them and the real settings (a_ / b_, a1_ ...), both ways, once a block.
//
// Threads:
//   audio   plays, keeps the edit set, loads voices from the bank it was handed; it alone calls the host: at most 48 parameter
//           reports a block, lamps ten times a second, none in the two seconds after a load
//   worker  looks for .syx files, reads the bank the Voice Bank knob asks for, hands it over through pending_ / retired_
//
// The parameter list comes from tools/panel.py (src/oz_params.h), voices and performances from tools/bank.py (src/oz_bank.h).
// Parameter 0 is Volume, which the MPC nudges on every load.
#include "oz_engine.h"
#include "gc_levels.h"
#include "oz_syx.h"
#include "gc_browser.h"
#include "oz_bank.h"
#include "gc_preset_report.h"
#include "mpc_cc_map.h"
#include "mpc_resources.h"
#include "dsp/mpe.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#if defined(__linux__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

using namespace oz;

class Operatorz : public mpc::Plugin
{
    typedef float Values[Count];

    // a short text any thread may read while the audio thread writes it
    struct Name {
        std::atomic<uint64_t> w[2]{};
        void set(const char* s) { char b[16] = {0}; std::strncpy(b, s, 15); uint64_t q[2]; std::memcpy(q, b, 16); w[0].store(q[0]); w[1].store(q[1]); }
        std::string get() const { uint64_t q[2] = {w[0].load(), w[1].load()}; char b[17] = {0}; std::memcpy(b, q, 16); return b; }
    };

    Engine engine_;
    Fx fx_;
    Fx::Set fxs_{};
    float fxMix_ = 1, volume_ = 1;
    Hands hands_[2];
    float handTo_[4] = {0, 1, 0, 0}, bendTo_ = 0, express_ = 1, expressTo_ = 1, poly_[128] = {0};
    bool hold_ = false, porta_ = true;
    mpc::dsp::MpeInput mpeIn_;
    mpc::CcMap ccMap_;
    Values p_{};
    float bpm_ = 0, sr_ = 44100;
    bool stale_ = true;
    std::atomic<bool> clear_{true}, picking_{false}, stop_{false}, look_{true};
    float bufL_[TICK]{}, bufR_[TICK]{};              // sound is made TICK samples at a time, whatever the block size
    int bufPos_ = TICK, silent_ = 0, quiet_ = 0, liveClock_ = 0;
    int meterShown_[12];

    // reports
    std::atomic<bool> dirty_[Count + 64];            // every parameter, the MPE settings and the browser included
    std::atomic<int> nDirty_{0};
    int next_ = 0;

    // edit set
    int editCh_ = 0, editOp_ = 0;
    float lastE_[kEditN] = {0}, lastR_[kEditN] = {0};
    int lastBank_ = 0, lastVoice_ = 1, heldKey_ = -1;
    std::atomic<int> from_[2];                       // where each channel's voice came from: bank * 64 + voice (1..32), 0 = nowhere
    Name chName_[2], list_[32];
    float undo_[2 * kPerCh] = {0};
    Name undoName_[2];
    int undoFrom_[2] = {0, 0};
    bool haveUndo_ = false;
    uint32_t rnd_ = 0x2545F491u;

    // banks
    VoiceBank* bank_ = nullptr;                       // the audio thread's
    std::atomic<VoiceBank*> pending_{nullptr}, retired_{nullptr};
    std::vector<BankFile> files_;                     // the worker's
    gcb::Browser browser_{brAccepts};                 // the worker's
    int brKey_[gcb::kKeys] = {}, brLabel_[gcb::kRows + 1] = {};
    std::string brText_[gcb::kRows + 1];               // under txt_
    std::atomic<unsigned> brCmd_{0};
    std::atomic<bool> brNew_{false};
    std::atomic<int> picked_{0}, moved_[2];           // worker to audio: a file was opened; a channel's bank is at another place in the list now
    std::vector<std::string> extra_;                  // the worker's: files opened in the browser
    // Each channel has its own place on the Voice Bank knob, which shows the picked channel's. A place in the list can change
    // (files come and go), so the file itself is remembered too: kept_, under txt_, saved with the song.
    struct Kept { std::string path; int part = 0; bool find = false; };      // find: a song brought it, look where it is
    Kept kept_[2], loaded_[2];                        // loaded_: from a song, the picked channel's first (the host's thread)
    int loadedBank_ = -1;                             // the other channel's place, -1: the song is from 0.2.4 or before
    std::atomic<int> chBank_[2];
    int keptBank_[2] = {-1, -1};                      // the worker's: the place kept_ was read from
    int haveBank_ = -1;
    bool opening_ = false;                           // audio thread: the browser opened a file, its first voice is on the way
    std::string plugin_;
    std::vector<std::string> labels_;                 // under txt_
    mutable std::mutex txt_;
    std::mutex wakeMutex_;
    std::condition_variable wake_;
    std::thread worker_;

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Operatorz";
        i.vendor = "GreasyCratez";
        i.isInstrument = true;
        i.uniqueId = MPC_FOURCC('O', 'p', 'r', 'z');
        i.version = 2070;                            // 0.2.7 = X*10000 + Y*1000 + Z*10
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 441000;
        return i;
    }
    static int whole(float x) { return (int)std::floor(x + 0.5f); }
    int at(int j) const { return whole(get(j)); }

    // ----- reports to the MPC -------------------------------------------------------------------------------------------------------
    void mark(int j) { if (!dirty_[j].exchange(true, std::memory_order_acq_rel)) nDirty_.fetch_add(1, std::memory_order_acq_rel); }
    void put(int j, float v) { if (get(j) != v) { set(j, v); mark(j); } }
    void flip(int j) { set(j, get(j) > 0.5f ? 0.0f : 1.0f); mark(j); }           // a label re-reads its text when its value moves
    void report()
    {
        if (quiet_ > 0 || nDirty_.load(std::memory_order_acquire) <= 0) return;
        for (int all = numParams(), sent = 0, i = 0; i < all && sent < 48; ++i)
        {
            const int j = next_;
            next_ = (next_ + 1) % all;
            if (!dirty_[j].exchange(false, std::memory_order_acq_rel)) continue;
            nDirty_.fetch_sub(1, std::memory_order_acq_rel);
            notifyHostParameterChanged(j);
            ++sent;
        }
    }

    // ----- the edit set ---------------------------------------------------------------------------------------------------------------
    void tell(int k)                                 // texts that depend on another control
    {
        const int q = k - kChan;
        if (q == p_mode || q == p_coarse) { mark(kEditOp + p_coarse); mark(kEditOp + p_fine); }
        if (q == p_mode) for (int n = 0; n < 6; ++n) mark(kEditMix + n);
        if (q >= kOper && q < kOper + 6) mark(kEditOp + p_fine);
    }
    void seedEdit()
    {
        editCh_ = std::min(1, std::max(0, at(kech))); editOp_ = std::min(5, std::max(0, at(keop)));
        for (int k = 0; k < kEditN; ++k)
        {
            const float v = get(realOf(k, editCh_, editOp_));
            if (get(kEdit + k) != v) { put(kEdit + k, v); tell(k); }
            lastE_[k] = lastR_[k] = v;
        }
    }
    void syncEdit()
    {
        if (at(kech) != editCh_ || at(keop) != editOp_)
        {
            const bool ch = at(kech) != editCh_;
            seedEdit();
            if (ch) { opening_ = false; if (at(kbank) == lastBank_) showBank(); showVoice(); }
            return;
        }
        for (int k = 0; k < kEditN; ++k)
        {
            const int r = realOf(k, editCh_, editOp_);
            const float e = get(kEdit + k), v = get(r);
            if (e != lastE_[k]) { put(r, e); lastE_[k] = lastR_[k] = e; tell(k); }
            else if (v != lastR_[k]) { put(kEdit + k, v); lastE_[k] = lastR_[k] = v; tell(k); }
        }
    }
    void showBank() { lastBank_ = chBank_[editCh_].load(); put(kbank, (float)lastBank_); }     // the picked channel's own place
    void followVoices()                              // voices changed channel or came back: their banks go with them
    {
        for (int c = 0; c < 2; ++c) if (const int f = from_[c].load()) chBank_[c].store(f >> 6);
        showBank(); showVoice();
    }
    void showVoice()                                 // the Voice knob shows what the picked channel plays, if it is on this bank
    {
        const int f = from_[editCh_].load();
        const int n = f > 0 && (f >> 6) == at(kbank) ? f & 63 : 0;
        lastVoice_ = n;
        put(kvoice, (float)n);
    }

    // ----- voices and tools (audio thread) ------------------------------------------------------------------------------------------
    void keepUndo()
    {
        for (int j = 0; j < 2 * kPerCh; ++j) undo_[j] = get(kCh0 + j);
        for (int c = 0; c < 2; ++c) { undoName_[c].set(chName_[c].get().c_str()); undoFrom_[c] = from_[c].load(); }
        haveUndo_ = true;
    }
    void rename(int c, const char* s, int from) { chName_[c].set(s); from_[c].store(from); flip(kNameA + c); }
    void loadVoice(int c, const float* v, const char* name, int from)
    {
        keepUndo();
        for (int j = 0; j < kPerCh; ++j) if (ofVoice(j)) put(chan(c, j), v[j]);
        rename(c, name, from);
        seedEdit();
    }
    float dice() { rnd_ ^= rnd_ << 13; rnd_ ^= rnd_ >> 17; rnd_ ^= rnd_ << 5; return (float)(rnd_ >> 8) * (1.0f / 16777216.0f); }
    void mutate(int c, float amount)
    {
        const Algorithm& a = kAlgs[at(chan(c, c_alg)) - 1];
        auto nudge = [&](int j, float range, float chance) {
            if (dice() > chance) return;
            const mpc::Param& d = param(j);
            put(j, clampf((float)whole(get(j) + (2 * dice() - 1) * range), d.min, d.max));
        };
        static const float nice[12] = {1, 1, 2, 2, 3, 4, 5, 7, 0, 8, 11, 14};
        for (int o = 0; o < 6; ++o)
        {
            const bool carrier = a.carriers >> o & 1;
            if (get(oper(c, o, p_lev)) < 1) { if (!carrier && dice() < 0.3f * amount) put(oper(c, o, p_lev), (float)whole(35 + 40 * dice())); else continue; }
            if (at(oper(c, o, p_mode)) == 0 && dice() < amount * (carrier ? 0.12f : 0.45f)) put(oper(c, o, p_coarse), nice[(int)(dice() * (carrier ? 4 : 11.99f))]);
            nudge(oper(c, o, p_det), 4, amount);
            nudge(oper(c, o, p_lev), (carrier ? 6 : 26) * amount, 0.9f);
            for (int k = 0; k < 4; ++k) nudge(oper(c, o, p_r1 + k), (carrier && k == 0 ? 20 : 45) * amount, 0.6f);
            for (int k = 1; k < 3; ++k) nudge(oper(c, o, p_l1 + k), (carrier ? 15 : 45) * amount, 0.6f);
            if (!carrier) nudge(oper(c, o, p_vel), 3, amount * 0.6f);
            if (dice() < 0.18f * amount) put(oper(c, o, p_wave), (float)(int)(dice() * 7.99f));
        }
        nudge(chan(c, c_fb), 5 * amount, 0.8f);
        nudge(chan(c, c_lspeed), 30 * amount, 0.5f);
        rename(c, "Mutant", 0);
    }
    void doKey(int k)
    {
        const int c = editCh_, o = editOp_;
        if (k == kkback)
        {
            if (!haveUndo_) return;
            for (int j = 0; j < 2 * kPerCh; ++j) { const float now = get(kCh0 + j); put(kCh0 + j, undo_[j]); undo_[j] = now; }
            for (int q = 0; q < 2; ++q)
            {
                const std::string now = chName_[q].get(), old = undoName_[q].get();
                const int f = from_[q].load();
                rename(q, old.c_str(), undoFrom_[q]);
                undoName_[q].set(now.c_str()); undoFrom_[q] = f;
            }
            seedEdit(); followVoices();
            return;
        }
        keepUndo();
        if (k == kkmut) mutate(c, clampf(get(kamount) * 0.01f, 0.0f, 1.0f));
        else if (k == kkcopy)
        {
            for (int j = 0; j < kPerCh; ++j) put(chan(1 - c, j), get(chan(c, j)));
            rename(1 - c, chName_[c].get().c_str(), from_[c].load());
        }
        else if (k == kkswap)
        {
            for (int j = 0; j < kPerCh; ++j) { const float a = get(chan(0, j)), b = get(chan(1, j)); put(chan(0, j), b); put(chan(1, j), a); }
            const std::string a = chName_[0].get(), b = chName_[1].get();
            const int fa = from_[0].load(), fb = from_[1].load();
            rename(0, b.c_str(), fb); rename(1, a.c_str(), fa);
        }
        else if (k == kkop) { const int to = std::min(5, std::max(0, at(kopto))); for (int j = 0; j < kOper; ++j) put(oper(c, to, j), get(oper(c, o, j))); }
        else if (k == kkinit)
        {
            for (int j = 0; j < kPerCh; ++j) if (ofVoice(j)) put(chan(c, j), param(chan(c, j)).def);
            rename(c, "Init Voice", 0);
        }
        seedEdit();
        if (k == kkcopy || k == kkswap) followVoices(); else showVoice();
    }
    void hands()                                     // once a block, before the settings are read: keys, voices, edit set
    {
        if (picking_.load(std::memory_order_acquire)) return;
        if (retired_.load(std::memory_order_acquire) == nullptr)
            if (VoiceBank* b = pending_.exchange(nullptr, std::memory_order_acq_rel))
            {
                retired_.store(bank_, std::memory_order_release);
                bank_ = b;
                for (int n = 0; n < 32; ++n) { list_[n].set(n < b->count ? b->name[n] : ""); flip(kList + n); }
            }
        for (int k = kkmut; k <= kkinit; ++k)
        {
            if (get(k) < 0.5f) { if (heldKey_ == k) heldKey_ = -1; continue; }
            if (quiet_ <= 0 && heldKey_ != k) { heldKey_ = k; doKey(k); }
            set(k, 0.0f); mark(k);
        }
        syncEdit();
        for (int k = 0; k < gcb::kKeys; ++k)
        {
            if (get(brKey_[k]) < 0.5f) continue;
            if (quiet_ <= 0) brCmd_.fetch_or(1u << k, std::memory_order_acq_rel);
            set(brKey_[k], 0.0f); mark(brKey_[k]);
        }
        for (int c = 0; c < 2; ++c)
        {
            int to = moved_[c].load(std::memory_order_acquire);
            if (to <= 0) continue;
            const int was = chBank_[c].load(), f = from_[c].load();
            if (was >= kHouse && was != to)
            {
                if (f >> 6 == was) from_[c].store(to * 64 + (f & 63));
                chBank_[c].store(to);
                if (c == editCh_ && at(kbank) == was) showBank();
            }
            moved_[c].compare_exchange_strong(to, 0, std::memory_order_acq_rel);      // last: until then the worker leaves kept_ alone
        }
        const int picked = picked_.exchange(0, std::memory_order_acq_rel);
        if (picked > 0)                              // a file loaded in the browser: its first voice goes to the picked channel
        {
            chBank_[editCh_].store(picked); showBank();
            put(kvoice, 1.0f); lastVoice_ = 0;
            opening_ = true;
        }
        if (brNew_.exchange(false, std::memory_order_acq_rel))
            for (int r = 0; r <= gcb::kRows; ++r) flip(brLabel_[r]);
        const int bank = at(kbank), n = at(kvoice);
        if (bank != lastBank_)
        {
            if (bank == 0) look_.store(true);                                                    // back at House I: look for voice files again
            lastBank_ = bank;
            chBank_[editCh_].store(bank);
            opening_ = false;
            if (n == lastVoice_) showVoice();
        }
        if (n != at(kvoice)) return;
        if (n != lastVoice_)
        {
            if ((quiet_ > 0 && !opening_) || n <= 0) lastVoice_ = n;                                        // a project coming in, not a hand on the knob
            else if (bank_ != nullptr && bank_->index == bank)
            {
                lastVoice_ = n;
                if (n <= bank_->count) loadVoice(editCh_, bank_->v[n - 1], bank_->name[n - 1], bank * 64 + n);
                if (opening_)                        // a file was opened to be heard: a channel that is off joins the other one
                {
                    if ((editCh_ == 0 && at(kmode) == 1) || (editCh_ == 1 && at(kmode) == 0 && get(klink) <= 0.0f)) put(kmode, 2.0f);
                    opening_ = false;
                }
            }
        }
    }

    // ----- settings -----------------------------------------------------------------------------------------------------------------------
    void derive(const float* p, float bpm)
    {
        auto pc = [&](int j) { return p[j] * 0.01f; };
        auto n = [&](int j) { return whole(p[j]); };
        Set s;
        s.mode = n(kmode); static const int kNotes[5] = {8, 12, 16, 24, 32}; s.notes = kNotes[std::min(4, std::max(0, n(knotes)))];
        s.linkto = n(klinkto); s.os = n(kquality) ? 2 : 1; s.conv = n(kconv);
        s.split = n(ksplit); s.kshift = n(kkshift);
        s.link = pc(klink); s.tune = 0.75f * p[ktune] / 63.0f; s.detune = 0.25f * p[kdetune] / 15.0f;
        const float bright = p[kbright], ma = p[kmatk], md = p[kmdec], mr = p[kmrel], tick = TICK / sr_;
        auto slow = [&](float r, float m) { return std::min(99, std::max(0, whole(r - 0.8f * m))); };
        auto fall = [&](float r) { return 1.0f - std::exp(-tick / (0.005f * std::pow(2.0f, (99 - r) / 9.0f))); };
        static const float level[8] = {0, .02f, .04f, .08f, .15f, .30f, .54f, 1};
        for (int c = 0; c < 2; ++c)
        {
            const float* q = p + chan(c, 0);
            ChanSet& d = s.ch[c];
            auto z = [&](int j) { return whole(q[j]); };
            d.alg = std::min(31, std::max(0, z(c_alg) - 1)); d.fb = z(c_fb); d.osync = z(c_osync); d.trans = z(c_trans);
            d.lwave = z(c_lwave); d.lsync = z(c_lsync); d.lpms = std::min(7, std::max(0, z(c_lpms)));
            d.lhz = lfoHz(z(c_lspeed)); d.ldelay = 3.2f * (q[c_ldelay] / 99) * (q[c_ldelay] / 99);
            d.lpmd = q[c_lpmd] / 99; d.lamd = q[c_lamd] / 99;
            for (int k = 0; k < 4; ++k) { d.prate[k] = pitchRate(z(c_pr1 + k)); d.plev[k] = pitchLevel(z(c_pl1 + k)); }
            d.ftype = z(c_ftype); d.cut = q[c_fcut] * exp2f_(bright / 25.0f); d.res = q[c_fres] * 0.01f; d.fkey = q[c_fkey] * 0.01f;
            d.fenv = q[c_fenv] * 0.01f; d.fvel = q[c_fvel] * 0.01f; d.flfo = q[c_flfo] * 0.01f; d.fpress = q[c_fpress] * 0.01f; d.fs = q[c_fs] * 0.01f;
            auto coef = [&](float ms, float m, float k) { return 1.0f - std::exp(-tick / std::max(1e-4f, ms * 0.001f * exp2f_(m / 12.0f) * k)); };
            d.ka = coef(q[c_fa], ma, 0.62f); d.kd = coef(q[c_fd], md, 0.33f); d.kr = coef(q[c_fr], mr, 0.33f);
            d.stack = z(c_stack); d.sdet = 0.5f * std::pow(q[c_sdet] / 99, 1.6f); d.spread = q[c_spread] * 0.01f; d.pan = q[c_pan] / 50;
            for (int k = 0; k < 4; ++k) { d.rng[k] = q[c_wrng + 2 * k] / 15; d.to[k] = z(c_wto + 2 * k); }
            d.bendr = z(c_bendr); d.bends = z(c_bends); d.ksus = z(c_ksus); d.pmode = z(c_pmode); d.pgliss = z(c_pgliss); d.pped = z(c_pped);
            d.ptime = z(c_ptime) > 0 ? 3.16f * std::pow(2.0f, (99 - q[c_ptime]) / 10) : 0; d.src = z(c_src);
            d.kfall = fall(q[c_kdec]); d.kfree = fall(q[c_krel]);
            const float bal = s.mode >= 2 ? p[kbalance] / 50 : 0.0f;
            d.gain = level[std::min(7, std::max(0, z(c_atten)))] * clampf(c ? 1 + bal : 1 - bal, 0.0f, 1.0f);
            for (int o = 0; o < 6; ++o)
            {
                const float* w = q + kChan + o * kOper;
                OpSet& t = d.op[o];
                auto u = [&](int j) { return whole(w[j]); };
                const bool carrier = kAlgs[d.alg].carriers >> o & 1;
                t.on = u(p_on) != 0; t.fixed = u(p_mode) != 0; t.wave = u(p_wave); t.det = u(p_det);
                t.out = outLevel(u(p_lev));
                if (!carrier && t.out > 0) t.out = std::min(127, std::max(1, t.out + whole(0.5f * bright)));
                t.vel = u(p_vel); t.ams = u(p_ams) & 3; t.bp = u(p_bp); t.ld = u(p_ld); t.lc = u(p_lc); t.rd = u(p_rd); t.rc = u(p_rc); t.rs = u(p_rs);
                t.r[0] = slow(w[p_r1], ma); t.r[1] = slow(w[p_r2], md); t.r[2] = slow(w[p_r3], md); t.r[3] = slow(w[p_r4], mr);
                for (int k = 0; k < 4; ++k) t.eg[k] = (float)((outLevel(u(p_l1 + k)) >> 1) << 6);
                t.ratio = ratio(u(p_coarse), u(p_fine)); t.hz = fixedHz(u(p_coarse), u(p_fine));
                t.touch = w[p_touch] / 15 * q[c_ktot] / 15;
            }
        }
        engine_.set(s);

        static const float beats[7] = {0.25f, 1 / 3.0f, 0.5f, 0.75f, 1, 1.5f, 2};
        auto shelf = [](float x) { return std::pow(10.0f, x / 20.0f) - 1.0f; };
        fxMix_ = pc(kfxmix);
        fxs_.drive = pc(kdrive); fxs_.chorus = pc(kchorus) * fxMix_; fxs_.chRate = p[kchrate]; fxs_.chDepth = pc(kchdepth); fxs_.width = pc(kwidth);
        fxs_.dMix = pc(kdmix) * fxMix_; fxs_.dFb = pc(kdfb); fxs_.dTone = pc(kdtone);
        fxs_.dSamples = std::min((float)(Fx::kDl - 4), beats[std::min(6, std::max(0, n(kdtime)))] * 60.0f / bpm * sr_);
        fxs_.rMix = pc(krmix) * fxMix_; fxs_.rSize = pc(krsize); fxs_.rDamp = pc(krdamp); fxs_.rMod = pc(krmod);
        fxs_.low = shelf(p[klow]); fxs_.high = shelf(p[khigh]);
        volume_ = p[kvolume] <= -39.95f ? 0.0f : std::pow(10.0f, p[kvolume] / 20.0f);
    }
    static float ratio(int coarse, int fine) { return (coarse ? (float)coarse : 0.5f) * (1 + 0.01f * (float)fine); }
    static float fixedHz(int coarse, int fine) { return std::pow(10.0f, (float)(coarse & 3) + 0.01f * (float)fine); }

    // ----- playing ------------------------------------------------------------------------------------------------------------------------
    void handleMidi(const mpc::MidiEvent& e, bool mpe)
    {
        if (mpeIn_.handle(e)) return;
        if (ccMap_.handle(*this, e)) return;
        if (e.isNoteOn())
        {
            poly_[e.note() & 127] = 0;
            engine_.noteOn(e.note(), (float)e.velocity() / 127.0f, e.channel(), !mpe, hands_[0]);
            silent_ = 0;
        }
        else if (e.isNoteOff()) { const bool h[2] = {hold_ && at(chan(0, c_ksus)), hold_ && at(chan(1, c_ksus))}; engine_.noteOff(e.note(), e.channel(), mpe, h); }
        else if (e.isAllNotesOff()) { hold_ = false; engine_.allOff(); }
        else if (e.isPitchBend()) bendTo_ = clampf((float)e.pitchBend() / 8191.0f, -1.0f, 1.0f);
        else if (e.status() == 0xD0) handTo_[3] = (float)e.data[1] / 127.0f;
        else if (e.status() == 0xA0) poly_[e.data[1] & 127] = (float)e.data[2] / 127.0f;
        else if (e.isController())
        {
            const float v = (float)e.controllerValue() / 127.0f;
            switch (e.controller())
            {
                case 1: handTo_[0] = v; break;
                case 2: handTo_[2] = v; break;
                case 4: handTo_[1] = v; break;
                case 11: expressTo_ = v; break;
                case 65: porta_ = v >= 0.5f; break;
                case 64: { const bool on = v >= 0.5f; if (hold_ && !on) for (int c = 0; c < 2; ++c) engine_.pedalUp(c); hold_ = on; break; }
                default: break;
            }
        }
    }
    static void send(Expr& e, int dest, float v)     // MPE press and slide, in enableMpe()'s order
    {
        switch (dest)
        {
            case 0: e.press += v; break;
            case 1: e.bright += 3 * v; break;
            case 2: e.level += 3 * v; break;
            case 3: e.vib += std::max(0.0f, v); break;
            case 4: e.cut += v; break;
            case 5: e.bend += 2 * v; break;
            default: e.link += v; break;
        }
    }
    void makeTick(const mpc::MpeSettings& ms, const mpc::MpePerformance& pf)
    {
        const float k = std::min(1.0f, TICK / (sr_ * 0.006f));          // hands arrive in steps of 1/127
        for (int i = 0; i < 4; ++i) hands_[0].ctl[i] += (((ms.enabled && i == 3) ? mpeIn_.masterPressure() : handTo_[i]) - hands_[0].ctl[i]) * k;
        hands_[0].bend += ((ms.enabled ? mpeIn_.masterBend() : bendTo_) - hands_[0].bend) * k;
        express_ += (expressTo_ - express_) * k;
        hands_[0].porta = porta_; hands_[1] = hands_[0];
        Expr ex[MAXV];
        for (int i = 0; i < MAXV; ++i)
        {
            const Voice& x = engine_.v[i];
            if (!x.active) continue;
            if (ms.enabled)
            {
                ex[i].bend = mpeIn_.bendSemitones(x.chan);
                if (pf.pressOn) send(ex[i], pf.pressDest, mpeIn_.pressure(x.chan) * pf.pressDepth);
                if (pf.slideOn) send(ex[i], pf.slideDest, (mpeIn_.slide(x.chan) - mpc::dsp::MpeInput::kSlideNeutral) * 2.0f * pf.slideDepth);
            }
            else if (x.gate || x.held) ex[i].press = std::max(poly_[x.key & 127], handTo_[3]);
            if (!x.gate && !x.held) ex[i].press = 0;
            ex[i].press = clampf(ex[i].press, 0.0f, 1.0f);
        }
        engine_.tick(hands_, ex, bufL_, bufR_);
        fxs_.volume = volume_ * express_ * kOut;
        fx_.process(bufL_, bufR_, TICK, fxs_);
        float top = 0;
        for (int i = 0; i < TICK; ++i) top = std::max(top, std::fabs(bufL_[i]) + std::fabs(bufR_[i]));
        if (!(top < 1e4f))                            // never let a broken number out
        {
            engine_.reset(); fx_.clear();
            for (int i = 0; i < TICK; ++i) bufL_[i] = bufR_[i] = 0;
        }
        silent_ = engine_.any() || top > 1e-5f ? 0 : silent_ + TICK;
    }
    void startClean(float rate)
    {
        sr_ = rate;
        engine_.sr = rate; engine_.reset();
        fx_.sr = rate; fx_.clear();
        mpeIn_.reset(); ccMap_.reset();
        for (Hands& h : hands_) h = Hands();
        handTo_[0] = handTo_[2] = handTo_[3] = 0; handTo_[1] = 1; bendTo_ = 0; express_ = expressTo_ = 1; hold_ = false; porta_ = true;
        for (float& x : poly_) x = 0;
        quiet_ = (int)(2.0f * rate); liveClock_ = 0; heldKey_ = -1;
        for (int& m : meterShown_) m = -1;
        bufPos_ = TICK; silent_ = 1 << 28; stale_ = true;
    }
    void lamps(int n)
    {
        if (quiet_ > 0) { quiet_ -= n; return; }
        liveClock_ += n;
        if (liveClock_ < (int)(0.1f * sr_)) return;
        liveClock_ = 0;
        const bool any = engine_.any();
        for (int c = 0; c < 2; ++c) for (int o = 0; o < 6; ++o)
        {
            const int f = any ? std::min(kMeterSteps, std::max(0, whole(engine_.meter[c][o] * kMeterSteps))) : 0, k = c * 6 + o;
            if (f == meterShown_[k]) continue;
            meterShown_[k] = f;
            set(kMeter + k, (float)f / kMeterSteps);
            notifyHostParameterChanged(kMeter + k);
        }
    }

    // (not mpc::pluginFolder(): its static object crashes when the library is unloaded)
    static std::string pluginFolder()
    {
#if defined(OPERATORZ_PROBE)
        return ".";
#else
        return mpc::detail::computePluginFolder();
#endif
    }

    // ----- worker -------------------------------------------------------------------------------------------------------------------------
    void bankTick()
    {
        delete retired_.exchange(nullptr, std::memory_order_acq_rel);
        keepFiles();
        const bool look = look_.exchange(false);
        if (look)
        {
            files_ = listBanks(voicePlaces(plugin_), kMaxBanks);
            const std::vector<std::string> browsed = extra_;
            for (const std::string& f : browsed) addFile(f, (int)readSyx(readFile(f)).size());
            nameBanks();
            mark(kbank);
            if (haveBank_ >= kHouse) haveBank_ = -1;
        }
        for (int c = 0; c < 2; ++c) findKept(c, look);
        browserRound();
        const int want = at(kbank);
        if (want == haveBank_) return;
        std::unique_ptr<VoiceBank> b;
        if (want < kHouse) b = house(want);
        else if (want - kHouse < (int)files_.size())
        {
            const BankFile& f = files_[(size_t)(want - kHouse)];
            auto all = readSyx(readFile(f.path));
            if (f.part < (int)all.size()) b = std::move(all[(size_t)f.part]);
        }
        if (!b) b.reset(new VoiceBank());
        b->index = want;
        haveBank_ = want;
        delete pending_.exchange(b.release(), std::memory_order_acq_rel);
    }
    void keepFiles()                                 // a channel's place moved: remember which file is there
    {
        std::lock_guard<std::mutex> lk(txt_);
        if (picking_.load(std::memory_order_acquire)) return;
        for (int c = 0; c < 2; ++c)
        {
            if (kept_[c].find || moved_[c].load(std::memory_order_acquire) != 0) continue;
            const int b = chBank_[c].load();
            if (b == keptBank_[c]) continue;
            const bool file = b >= kHouse && b - kHouse < (int)files_.size();
            kept_[c].path = file ? files_[(size_t)(b - kHouse)].path : std::string();
            kept_[c].part = file ? files_[(size_t)(b - kHouse)].part : 0;
            keptBank_[c] = b;
        }
    }
    int placeOf(const std::string& path, int part) const
    {
        for (size_t i = 0; i < files_.size(); ++i) if (files_[i].path == path && files_[i].part == part) return (int)i;
        return -1;
    }
    void findKept(int c, bool again)                 // where is this channel's file now? again: the list has changed
    {
        Kept k;
        { std::lock_guard<std::mutex> lk(txt_); k = kept_[c]; kept_[c].find = false; }
        if (!k.find && !again) return;
        if (k.path.empty()) { if (k.find) keptBank_[c] = -1; return; }
        if (k.find && placeOf(k.path, k.part) < 0 && addFile(k.path, (int)readSyx(readFile(k.path)).size()) >= 0)
        {
            nameBanks(); mark(kbank);
            findKept(1 - c, true);                   // it may have moved the other one
        }
        const int i = placeOf(k.path, k.part), now = chBank_[c].load();
        keptBank_[c] = i < 0 ? now : kHouse + i;     // not there: keep its name, a drive can come back
        if (i >= 0 && kHouse + i != now) moved_[c].store(kHouse + i, std::memory_order_release);
        haveBank_ = -1;
    }
    static std::unique_ptr<VoiceBank> house(int n)
    {
        std::unique_ptr<VoiceBank> b(new VoiceBank());
        for (int i = 0; i < 32; ++i)
        {
            const HouseVoice& h = kVoices[32 * n + i];
            blankVoice(b->v[i]);
            for (int j = 0; j < h.count; ++j) b->v[i][h.set[j].id] = h.set[j].v;
            std::snprintf(b->name[i], sizeof b->name[i], "%s", h.name);
        }
        b->count = 32;
        return b;
    }
    // ---- the file browser: the worker's side --------------------------------------------------------------------
    void brTexts()
    {
        std::lock_guard<std::mutex> lk(txt_);
        for (int r = 0; r < gcb::kRows; ++r) brText_[r] = browser_.row(r);
        brText_[gcb::kRows] = browser_.where();
    }
    bool brFormat(int index, std::string& out)
    {
        for (int r = 0; r <= gcb::kRows; ++r)
            if (index == brLabel_[r]) { std::lock_guard<std::mutex> lk(txt_); out = brText_[r]; return true; }
        return false;
    }
    static bool brAccepts(const std::string& n) { return endsWith(n, ".syx") || endsWith(n, ".sysex"); }
    void nameBanks()
    {
        std::vector<std::string> l;
        for (int b = 0; b < kHouse; ++b) l.push_back(kHouseName[b]);
        for (auto& f : files_) l.push_back(f.label);
        std::lock_guard<std::mutex> lk(txt_);
        labels_.swap(l);
    }
    // where a file's first bank is in files_, adding its banks when it is not in the voice folders; -1: it holds none
    int addFile(const std::string& path, int parts)
    {
        for (size_t i = 0; i < files_.size(); ++i) if (files_[i].path == path && files_[i].part == 0) return (int)i;
        parts = std::min(parts, kMaxBanks);
        if (parts <= 0) return -1;
        std::string safe[2];
        { std::lock_guard<std::mutex> lk(txt_); for (int c = 0; c < 2; ++c) safe[c] = kept_[c].path; }
        while ((int)files_.size() + parts > kMaxBanks)       // full: the last file goes, but not one a channel is using
        {
            size_t i = files_.size();
            while (i > 0 && (files_[i - 1].path == safe[0] || files_[i - 1].path == safe[1])) --i;
            const std::string out = files_[i > 0 ? i - 1 : files_.size() - 1].path;
            files_.erase(std::remove_if(files_.begin(), files_.end(), [&](const BankFile& f) { return f.path == out; }), files_.end());
        }
        const int first = (int)files_.size();
        std::string s = path.substr(path.find_last_of('/') + 1);
        s.resize(std::min(s.size(), s.find_last_of('.')));
        for (int k = 0; k < parts; ++k)
        {
            BankFile b;
            b.path = path; b.part = k;
            b.label = parts > 1 ? fit(s, 15) + " " + std::to_string(k + 1) : fit(s, 18);
            files_.push_back(b);
        }
        if (std::find(extra_.begin(), extra_.end(), path) == extra_.end()) extra_.push_back(path);
        return first;
    }
    void browserRound()
    {
        const unsigned cmd = brCmd_.exchange(0, std::memory_order_acq_rel);
        if (cmd == 0) return;
        const std::string path = browser_.run(cmd);
        if (!path.empty()) openFile(path);
        brTexts();
        brNew_.store(true, std::memory_order_release);
    }
    void openFile(const std::string& path)           // LOAD: its first voice goes to the picked channel
    {
        const char* why = "";
        const auto banks = readSyx(readFile(path), &why);
        const int i = addFile(path, (int)banks.size());
        if (i < 0) browser_.say(why);
        else
        {
            nameBanks();
            mark(kbank);
            findKept(at(kech) ? 0 : 1, true);        // the other channel's file may have another place now
            haveBank_ = -1;
            picked_.store(kHouse + i, std::memory_order_release);
            const int more = banks[0]->count - 1;      // the first voice plays; say where the others are (31 letters fit)
            browser_.say(std::string("In ") + (at(kech) ? "B: " : "A: ") + banks[0]->name[0] + (more > 0 ? ", +" + std::to_string(more) + " on VOICES" : ""));
        }
    }

    void workerLoop()
    {
#if defined(__linux__)
        setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
        std::unique_lock<std::mutex> lk(wakeMutex_);
        while (!stop_.load())
        {
            lk.unlock();
            if (!picking_.load(std::memory_order_acquire)) bankTick();
            lk.lock();
            wake_.wait_for(lk, std::chrono::milliseconds(40), [this] { return stop_.load(); });
        }
    }

public:
    static constexpr float kOut = 0.6f;
    static constexpr int kMaxBanks = 198;
    static constexpr int kPerfs = (int)(sizeof kPerformances / sizeof kPerformances[0]);

    Operatorz() : mpc::Plugin(makeInfo())
    {
        for (auto& d : dirty_) d.store(false);
        for (int c = 0; c < 2; ++c) { chBank_[c].store(0); moved_[c].store(0); }
        std::vector<float> base;
        for (int i = 0; i < Count; ++i)
        {
            mpc::Param d = descriptor(i);
            if (i >= kSound || (i >= kech && i < kEdit)) d.automatable = false;
            addParam(d);
            base.push_back(d.def);
        }
        std::unique_ptr<VoiceBank> h[kHouse];
        for (int b = 0; b < kHouse; ++b) h[b] = house(b);
        for (const Performance& f : kPerformances)
        {
            std::vector<float> v = base;
            const int from[2] = {f.a, f.b};
            for (int c = 0; c < 2; ++c) for (int j = 0; j < kPerCh; ++j) if (ofVoice(j)) v[(size_t)chan(c, j)] = h[from[c] / 32]->v[from[c] % 32][j];
            for (int j = 0; j < f.count; ++j) v[(size_t)f.set[j].id] = f.set[j].v;
            v[kbank] = (float)(f.a / 32); v[kvoice] = (float)(f.a % 32 + 1);
            for (int k = 0; k < kEditN; ++k) v[(size_t)(kEdit + k)] = v[(size_t)realOf(k, 0, 0)];
            addProgram(f.name, gclev::level(f.name, v));
        }
        {                                              // Init: both channels the plain starting voice, dry. Last, so none moves
            std::vector<float> v = base;
            v[kchorus] = 0.0f; v[krmix] = 0.0f;
            for (int k = 0; k < kEditN; ++k) v[(size_t)(kEdit + k)] = v[(size_t)realOf(k, 0, 0)];
            addProgram("Init", gclev::level("Init", v));
        }
        plugin_ = pluginFolder();
        labels_ = {kHouseName[0], kHouseName[1]};
        for (int n = 0; n < 32; ++n) list_[n].set(h[0]->name[n]);                                 // named from the first look at the page
        namesOf(0);
        mpc::MpeOptions o;
        o.destinations = {"Key Touch", "Brightness", "Level", "Vibrato", "Cutoff", "Pitch", "Link"};
        o.pressDest = 0; o.pressDepth = 100.0f;
        o.slideDest = 1; o.slideDepth = 40.0f;
        enableMpe(o);
        // after the MPE settings, so that no parameter of 0.2.0 moves
        for (int k = 0; k < gcb::kLoadKey; ++k)
        {
            static const char* const id[] = {"br_r1", "br_r2", "br_r3", "br_r4", "br_r5", "br_r6", "br_r7", "br_r8", "br_up", "br_prev", "br_next"};
            static const char* const name[] = {"File Row 1", "File Row 2", "File Row 3", "File Row 4", "File Row 5", "File Row 6", "File Row 7",
                                               "File Row 8", "Files Up", "Files Prev", "Files Next"};
            mpc::Param p = mpc::choiceParam(id[k], name[k], {"Off", "On"}, 0);
            p.automatable = false;
            brKey_[k] = addParam(p);
        }
        for (int r = 0; r <= gcb::kRows; ++r)          // the rows' names, then where we are
        {
            const std::string id = r < gcb::kRows ? "br_n" + std::to_string(r + 1) : "br_path";
            const std::string name = r < gcb::kRows ? "File Name " + std::to_string(r + 1) : "Files Path";
            mpc::Param p = mpc::floatParam(id.c_str(), name.c_str(), 0.0f, 1.0f, 0.0f);
            p.automatable = false;
            brLabel_[r] = addParam(p);
        }
        {                                              // after the labels, so that no released parameter moves
            mpc::Param p = mpc::choiceParam("br_load", "Files Load", {"Off", "On"}, 0);
            p.automatable = false;
            brKey_[gcb::kLoadKey] = addParam(p);
        }
        brTexts();
        static_assert(sizeof(dirty_) / sizeof(dirty_[0]) >= Count + 64, "room for the parameters added after Count");
#if defined(OPERATORZ_PROBE)
        bankTick();
#endif
    }
    ~Operatorz() override
    {
        stopWorker();
        delete pending_.exchange(nullptr);
        delete retired_.exchange(nullptr);
        delete bank_;
    }
    void startWorker() { if (!worker_.joinable()) worker_ = std::thread([this] { workerLoop(); }); }
    void stopWorker()
    {
        { std::lock_guard<std::mutex> lk(wakeMutex_); stop_.store(true); }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();
    }
    // the probe runs without the worker: one of its rounds now, an end to the quiet after a load, another place to look for files
    void testBank() { bankTick(); }
    void testOpen(const std::string& path) { openFile(path); }
    void testAwake() { quiet_ = 0; }
    int testPending() const { return nDirty_.load(); }         // changes the MPC has not been told about yet
    int testBrowserKey(int k) const { return brKey_[k]; }
    void testLook() { look_.store(true); }
    std::string testName(int c) const { return chName_[c].get(); }
    Engine& testEngine() { return engine_; }

    // ----- a program or a project comes in (the host's thread) -----------------------------------------------------------------------
    void namesOf(int program)
    {
        if (program >= kPerfs) { for (int c = 0; c < 2; ++c) { chName_[c].set("Init Voice"); from_[c].store(0); } return; }   // Init
        const Performance& f = kPerformances[program];
        const int v[2] = {f.a, f.b};
        for (int c = 0; c < 2; ++c) { chName_[c].set(kVoices[v[c]].name); from_[c].store((v[c] / 32) * 64 + v[c] % 32 + 1); }
    }
    void beforeLoad()
    {
        picking_.store(true, std::memory_order_release);
        loaded_[0] = loaded_[1] = Kept(); loadedBank_ = -1;
        for (int j = kSound; j < Count; ++j) shown_[j - kSound] = get(j);
    }
    void afterLoad(int program)                      // -1: a project
    {
        for (int j = kSound; j < Count; ++j) set(j, shown_[j - kSound]);
        if (program >= 0 && program <= kPerfs) namesOf(program);
        else look_.store(true);
        for (int k = kkmut; k <= kkinit; ++k) set(k, 0.0f);
        lastBank_ = at(kbank); lastVoice_ = at(kvoice);
        editCh_ = std::min(1, std::max(0, at(kech))); editOp_ = std::min(5, std::max(0, at(keop)));
        for (int k = 0; k < kEditN; ++k) { const float v = get(realOf(k, editCh_, editOp_)); set(kEdit + k, v); lastE_[k] = lastR_[k] = v; }
        {
            const int e = editCh_, o = 1 - e, f = from_[o].load() >> 6;
            std::lock_guard<std::mutex> lk(txt_);
            if (program < 0 && loadedBank_ < 0)      // up to 0.2.4 a song named one file; the other channel's voice may be from it too
            {
                if (f == lastBank_) loaded_[1] = loaded_[0];
                else if (f >= kHouse) from_[o].store(0);
            }
            chBank_[e].store(lastBank_);
            chBank_[o].store(program < 0 && loadedBank_ >= 0 ? loadedBank_ : f == lastBank_ || (f < kHouse && from_[o].load() > 0) ? f : lastBank_);
            for (int c = 0; c < 2; ++c) { kept_[c] = loaded_[c == e ? 0 : 1]; kept_[c].find = true; moved_[c].store(0); }
        }
        flip(kNameA); flip(kNameA + 1);
        haveUndo_ = false;
        picking_.store(false, std::memory_order_release);
    }
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        out.assign(4 + 2 * 20, 0);
        std::memcpy(out.data(), "OZ01", 4);
        {
            // the picked channel's voice file: its bank part, then its path (all that 0.2.4 reads: the 0 ends the path for it);
            // then 0, the other channel's place on the Voice Bank knob, its part and path
            std::lock_guard<std::mutex> lk(txt_);
            const int e = std::min(1, std::max(0, at(kech)));
            const Kept &a = kept_[e], &b = kept_[1 - e];
            out.push_back((uint8_t)a.part); out.insert(out.end(), a.path.begin(), a.path.end());
            out.push_back(0); out.push_back((uint8_t)chBank_[1 - e].load());
            out.push_back((uint8_t)b.part); out.insert(out.end(), b.path.begin(), b.path.end());
        }
        for (int c = 0; c < 2; ++c)
        {
            const std::string s = chName_[c].get();
            const int32_t f = from_[c].load();
            std::memcpy(&out[(size_t)(4 + 20 * c)], s.c_str(), std::min<size_t>(15, s.size()));
            std::memcpy(&out[(size_t)(20 + 20 * c)], &f, 4);
        }
    }
    void loadExtraState(const uint8_t* d, size_t size) override
    {
        if (size < 44 || std::memcmp(d, "OZ01", 4) != 0) return;
        if (size > 45 && size <= 8300)
        {
            const char *p = (const char*)d + 45, *end = (const char*)d + size, *z = std::find(p, end, '\0');
            loaded_[0].part = d[44]; loaded_[0].path.assign(p, z);
            if (end - z >= 3)
            {
                loadedBank_ = std::min(kHouse + kMaxBanks - 1, (int)(uint8_t)z[1]);
                loaded_[1].part = (uint8_t)z[2]; loaded_[1].path.assign(z + 3, end);
            }
        }
        for (int c = 0; c < 2; ++c)
        {
            char s[17] = {0};
            int32_t f = 0;
            std::memcpy(s, d + 4 + 20 * c, 15);
            std::memcpy(&f, d + 20 + 20 * c, 4);
            chName_[c].set(s); from_[c].store(f >= 0 && f < 64 * 256 ? f : 0);
        }
    }

    bool formatValue(int i, float v, std::string& out) override
    {
        if (brFormat(i, out)) return true;
        char b[40];
        const int n = whole(v);
        auto say = [&](const char* f, double x) { std::snprintf(b, sizeof b, f, x); out = b; return true; };
        if (i >= kNameA && i < kNameA + 2) { out = chName_[i - kNameA].get(); return true; }
        if (i >= kList && i < kList + 32) { out = list_[i - kList].get(); return true; }
        if (i >= kMeter && i < Count) { out.clear(); return true; }
        if (i >= Count) return false;                                    // the MPE page's own
        // which control is it, whichever set it is in?
        int c = -1, o = -1, op = -1;
        if (i >= kCh0) { const int q = (i - kCh0) % kPerCh; if (q < kChan) c = q; else { o = (q - kChan) % kOper; op = i - o; } }
        else if (i >= kEditMix) { const int q = i - kEditMix; o = kMixWhat[q / 6]; op = oper(std::min(1, at(kech)), q % 6, 0); }
        else if (i >= kEditOp) { o = i - kEditOp; op = kEditOp; }
        else if (i >= kEdit) c = i - kEdit;
        if (o >= 0)
        {
            switch (o)
            {
                case p_coarse:
                    if (at(op + p_mode)) return say("%.0f Hz", std::pow(10.0, n & 3));
                    return n ? say("%.0f x", n) : say("%.1f x", 0.5);
                case p_fine:
                    if (at(op + p_mode)) { const double f = fixedHz(at(op + p_coarse), n); return say(f < 10 ? "%.3f Hz" : f < 100 ? "%.2f Hz" : f < 1000 ? "%.1f Hz" : "%.0f Hz", f); }
                    return say("%.2f x", ratio(at(op + p_coarse), n));
                case p_det: return n ? say("%+.0f", n) : say("%.0f", 0);
                case p_bp: out = noteName(n + 21); return true;
                default: return false;
            }
        }
        if (c >= 0)
        {
            static const char* const share[8] = {"Off", "2 %", "4 %", "8 %", "15 %", "30 %", "54 %", "Full"};
            if (c == c_lspeed) { const double f = lfoHz(n); return say(f < 10 ? "%.2f Hz" : "%.1f Hz", f); }
            if (c >= c_pl1 && c <= c_pl4) { const double o8 = pitchLevel(n); return n == 50 ? say("%.0f", 0) : std::fabs(o8) < 1 ? say("%+.1f st", o8 * 12) : say("%+.2f oct", o8); }
            if (c == c_stack) { if (n <= 1) { out = "1 Voice"; return true; } return say("%.0f Voices", n); }
            if (c == c_pan) return place(n, "Centre", "L", "R", out);
            if (c == c_bendr) return n ? say("%.0f st", n) : (out = "Off", true);
            if (c == c_bends) return n ? say("%.0f st", n) : (out = "Smooth", true);
            if (c == c_atten) { out = share[std::min(7, std::max(0, n))]; return true; }
            if (c == c_ptime && n == 0) { out = "Off"; return true; }
        }
        switch (i)
        {
            case kvolume: if (v <= -39.95f) { out = "Off"; return true; } return say("%.1f dB", v);
            case kbalance: return place(n, "Even", "A", "B", out);
            case kdetune: return n ? say("%.1f ct", 25.0 * n / 15) : (out = "Off", true);
            case klink: return n ? say("%.0f %%", v) : (out = "Off", true);
            case kbright: case kmatk: case kmdec: case kmrel: return n ? say("%+.0f", n) : say("%.0f", 0);
            case ksplit: out = noteName(n); return true;
            case ktune: return n ? say("%+.1f ct", 75.0 * n / 63) : (out = "440 Hz", true);
            case kbank: { std::lock_guard<std::mutex> lk(txt_); out = n >= 0 && n < (int)labels_.size() ? labels_[(size_t)n] : "(empty)"; return true; }
            case kvoice: if (n <= 0) { out = "--"; return true; } return say("%.0f", n);
            default: break;
        }
        const char* u = kUnit[i];
        if (!*u) return false;
        if (!std::strcmp(u, "st")) return n ? say("%+.0f st", n) : say("%.0f st", 0);
        if (!std::strcmp(u, "%")) return say("%.0f %%", v);
        if (!std::strcmp(u, "ms")) return v < 999.5f ? say("%.0f ms", v) : say(v < 9995 ? "%.2f s" : "%.1f s", v * 0.001);
        if (!std::strcmp(u, "Hz")) return v < 10 ? say("%.2f Hz", v) : v < 999.5f ? say("%.0f Hz", v) : say("%.2f kHz", v * 0.001);
        if (!std::strcmp(u, "dB")) return std::fabs(v) < 0.05f ? say("%.0f dB", 0) : say("%+.1f dB", v);
        return false;
    }
    static bool place(int n, const char* mid, const char* lo, const char* hi, std::string& out)
    {
        out = n == 0 ? std::string(mid) : std::string(n < 0 ? lo : hi) + " " + std::to_string(std::abs(n));
        return true;
    }
    static std::string noteName(int n)               // the MPC's octaves: 60 = C3
    {
        static const char* const k[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        return std::string(k[n % 12]) + std::to_string(n / 12 - 2);
    }

    void prepare(double, int) override { reset(); }
    void reset() override { clear_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        if (ctx.numOutputs < 1 || ctx.numFrames <= 0) return;
        const float rate = ctx.sampleRate >= 16000.0 && ctx.sampleRate <= 192000.0 ? (float)ctx.sampleRate : 44100.0f;
        if (clear_.exchange(false, std::memory_order_acq_rel) || sr_ != rate) startClean(rate);
        hands();
        report();
        bool moved = stale_;
        for (int i = 0; i < kSound; ++i)
        {
            if (i >= kEdit && i < kCh0) continue;
            const float x = get(i);
            const float y = std::isfinite(x) ? clampf(x, param(i).min, param(i).max) : param(i).def;
            if (y != p_[i]) { p_[i] = y; moved = true; }
        }
        const float hostBpm = (float)ctx.transport.bpm, bpm = ctx.transport.tempoValid && hostBpm >= 20 && hostBpm <= 400 ? hostBpm : 120.0f;
        if (moved || bpm != bpm_) { derive(p_, bpm); bpm_ = bpm; stale_ = false; }
        const mpc::MpeSettings ms = mpe();
        const mpc::MpePerformance pf = mpePerformance();
        mpeIn_.setSettings(ms);
        int ev = 0;
        for (int done = 0; done < ctx.numFrames;)
        {
            if (bufPos_ >= TICK)
            {
                while (ev < ctx.numMidiEvents && ctx.midi[ev].sampleOffset <= done) handleMidi(ctx.midi[ev++], ms.enabled);
                if (silent_ < (int)(6.0f * sr_)) makeTick(ms, pf);
                else for (int i = 0; i < TICK; ++i) bufL_[i] = bufR_[i] = 0;
                bufPos_ = 0;
            }
            const int n = std::min(TICK - bufPos_, ctx.numFrames - done);
            for (int i = 0; i < n; ++i)
            {
                ctx.outputs[0][done + i] = bufL_[bufPos_ + i];
                if (ctx.numOutputs > 1) ctx.outputs[1][done + i] = bufR_[bufPos_ + i];
            }
            bufPos_ += n; done += n;
        }
        while (ev < ctx.numMidiEvents) handleMidi(ctx.midi[ev++], ms.enabled);
        ccMap_.flush(*this);
        lamps(ctx.numFrames);
    }

private:
    float shown_[Count - kSound] = {0};
};

// The entry: GC_PLUGIN_ENTRY's, plus the worker (started once the object is completely built, stopped on effClose before it is
// deleted) and a guard round a program pick or a project load, so the edit set and the Voice knob never act on half of one.
#if !defined(OPERATORZ_PROBE)
namespace {
VstIntPtr ozDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    Operatorz* p = e != nullptr && e->object != nullptr ? static_cast<Operatorz*>(static_cast<mpc::Plugin*>(e->object)) : nullptr;
    if (p != nullptr && opcode == effClose) p->stopWorker();
    const bool load = p != nullptr && (opcode == effSetProgram || opcode == effSetChunk);
    if (load) p->beforeLoad();
    const VstIntPtr r = gc::PresetReporting<Operatorz>::dispatcher(e, opcode, index, value, ptr, opt);
    if (load) p->afterLoad(opcode == effSetProgram ? (int)value : -1);
    return r;
}
}  // namespace

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)
{
    AEffect* e = gc::PresetReporting<Operatorz>::create(host);
    if (e == nullptr) return nullptr;
    e->dispatcher = &ozDispatcher;
    if (e->object != nullptr) static_cast<Operatorz*>(static_cast<mpc::Plugin*>(e->object))->startWorker();
    return e;
}
#if defined(__APPLE__)
extern "C" MPC_EXPORT AEffect* main_macho(audioMasterCallback host) { return VSTPluginMain(host); }
#endif
#endif
