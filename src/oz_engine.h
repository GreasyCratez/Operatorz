// Operatorz engine: two channels of six-operator FM voices, played alone, layered or split. No allocation, locks, files or
// logging anywhere in here. Original code (MIT), written from the published behaviour of the 1983 instruments and from
// measurements others have published; every formula below is stated in docs/DESIGN.md.
//
// How it works
//   An OPERATOR is a sine (or one of seven waves cut from a sine) with a level that its envelope moves. An operator that is
//   a CARRIER is heard; the others are MODULATORS: their output is added to another operator's phase, which bends its wave
//   and makes overtones. One of 32 ALGORITHMS says who bends whom, and one operator can bend itself (FEEDBACK).
//   Levels are kept in octaves (doublings), as the original's logarithmic chips do: L = 14 is an output of one whole turn of
//   phase, an operator at full level is L = 15 (two turns). A carrier at 15 is full scale.
//   LINK takes everything channel B's voice sends out and adds it to the phase of channel A's voice of the same key: B
//   becomes a second set of six modulators above A.
//
// How it is computed
//   Voices are worked four at a time (one group = one vector). Envelopes, LFOs and pitch are set every TICK samples; the
//   operator's level glides between two ticks. Operators run one after the other over a whole tick, from 6 down to 1: in
//   all 32 algorithms a modulator has a higher number than what it bends. Only algorithms 4 and 6 feed back over several
//   operators; those chains are computed sample by sample.
//   Voices 0-15 are channel A and 16-31 channel B; with one channel alone it has all 32.
#pragma once
#include "oz_fx.h"
#include "oz_params.h"

namespace oz {
constexpr int TICK = 32, LANES = 4, GROUPS = 8, MAXV = LANES * GROUPS, HALF = MAXV / 2, OPS = 6, NBUF = TICK * 2;
typedef float V __attribute__((vector_size(16)));
typedef int32_t I4 __attribute__((vector_size(16)));
typedef uint32_t U4 __attribute__((vector_size(16)));

inline V vset(float x) { return V{x, x, x, x}; }
inline I4 vcut(V x) { return __builtin_convertvector(x, I4); }
inline V vflt(I4 x) { return __builtin_convertvector(x, V); }
inline V vsel(I4 m, V a, V b) { return (V)((m & (I4)a) | (~m & (I4)b)); }

inline float exp2f_(float x) {                       // 2^x, relative error under 1e-5
    x = clampf(x, -60.0f, 60.0f);
    const float f = std::floor(x), r = x - f;
    union { int32_t i; float f; } u;
    u.i = (int32_t(f) + 127) << 23;
    return u.f * (1.0f + r * (0.6931530f + r * (0.2401536f + r * (0.0558340f + r * (0.0089893f + r * 0.0018775f)))));
}

// ---- the settings of one channel, as the engine wants them ------------------------------------------------------------------
struct OpSet { bool on, fixed; int wave, det, out, vel, ams, bp, ld, lc, rd, rc, rs, r[4]; float ratio, hz, eg[4], touch; };
struct ChanSet {
    int alg, fb, osync, trans, lwave, lsync, lpms, ftype, stack, pmode, pgliss, pped, ksus, bendr, bends, src;
    float lhz, ldelay, lpmd, lamd, prate[4], plev[4];
    float cut, res, fkey, fenv, fvel, flfo, fpress, fs, ka, kd, kr;
    float sdet, spread, pan, ptime, gain;
    float rng[4]; int to[4];                         // wheel, foot, breath, touch: how much, and to pitch (1), level (2), EG bias (4)
    float kfall, kfree;                              // key touch: how fast it lets go, down and up
    OpSet op[OPS];
};
struct Set {
    int mode, notes, linkto, os;                     // os: 1 or 2 times the sample rate inside
    int conv, split, kshift;
    float link, tune, detune;
    ChanSet ch[2];
};
struct Hands {                                       // what the player's hands and feet do now, per channel where it matters
    float ctl[4] = {0, 1, 0, 0};                     // wheel, foot (starts down), breath, touch: 0..1
    float bend = 0;                                  // -1..1
    bool porta = true;
};
struct Expr { float bend = 0, press = 0, bright = 0, level = 0, vib = 0, cut = 0, link = 0; };   // one voice's own (MPE and key pressure)

// ---- level and rate laws ---------------------------------------------------------------------------------------------------------
inline int outLevel(int l) {
    static const uint8_t low[20] = {0, 5, 9, 13, 17, 20, 23, 25, 27, 29, 31, 33, 35, 37, 39, 41, 42, 43, 45, 46};
    return l < 20 ? low[std::max(0, l)] : 28 + std::min(l, 99);
}
inline int keyScale(int dist, int depth, int curve) {                       // dist in keys from the break point
    const int g = dist / 3;
    float s;
    if (curve == 0 || curve == 3) s = float((g * depth * 329) >> 12);
    else {
        const float e = g < 8 ? float(g) : g < 24 ? 2.07f * std::pow(2.0f, 0.25f * g) : std::min(250.0f, 126.0f + 16.0f * (g - 24));
        s = e * depth * 329.0f / 32768.0f;
    }
    return curve < 2 ? -int(s) : int(s);
}
inline float egRate(int rate, int scale, float sr) {                       // octaves a tick
    const int q = std::min(63, ((rate * 41) >> 6) + scale);
    return float(4 + (q & 3)) * float(1 << (2 + (q >> 2))) * (float(TICK) / 16777216.0f) * (44100.0f / sr);
}
inline float pitchLevel(int l) {                                             // octaves
    static const float at[5] = {33, 35, 40, 45, 50}, oct[5] = {33, 37, 49, 76, 128};
    const float d = float(std::abs(l - 50));
    float o = d;
    for (int i = 0; i < 4; i++) if (d > at[i]) o = oct[i] + (oct[i + 1] - oct[i]) * std::min(1.0f, (d - at[i]) / (at[i + 1] - at[i]));
    return (l < 50 ? -o : o) / 32.0f;
}
inline float pitchRate(int r) { return (r < 26 ? 1.0f + 0.5f * r : 15.0f * std::exp(0.0388f * (r - 26))) / 21.3f; }    // octaves a second
inline float lfoHz(int s) { return s <= 63 ? 0.0625f + 0.1592f * s : 10.1f + 1.088f * (s - 63); }

// ---- a voice ---------------------------------------------------------------------------------------------------------------------
struct OpEnv { float L = 0, tgt[4] = {0, 0, 0, 0}, inc[4] = {0, 0, 0, 0}, hold = 0, ratio = 1; int stage = 3; };
constexpr float kFloor = 0.0625f;                    // the bottom of the level range: silence

struct Voice {
    bool active = false, gate = false, held = false, fade = false, start = false;     // start: a new note waits to begin
    int key = 0, chan = 0, mate = 0;
    uint32_t pair = 0, serial = 0, seed = 1;
    float vel = 0, pitch = 60, target = 60, det = 0, panOff = 0, press = 0, pegL = 0, fegL = 0, loud = 0;
    int pegStage = 3, fegStage = 2;
    float drone = 0;                                 // octaves taken away from a released note whose envelope never ends
    OpEnv op[OPS];
};
struct Group {
    U4 ph[OPS], inc[OPS];
    V g[OPS], y1, y2, gl, gr, lk, svf[4], ca[3], cb[3], ck, hold;
    bool busy, filtered;
};

class Engine {
public:
    Voice v[MAXV];
    float meter[2][OPS] = {{0}};                     // 0..1, for the lamps
    float sr = 44100;

    Engine() { reset(); }
    void reset() {
        for (Voice& x : v) x = Voice();
        for (int i = 0; i < MAXV; i++) v[i].seed = 0x9E3779B9u * uint32_t(i + 1);
        std::memset(g_, 0, sizeof g_);
        for (int c = 0; c < 2; c++) { nHeld_[c] = 0; lfoPh_[c] = 0; lfoAge_[c] = 0; lfoHold_[c] = 0; last_[c] = 60; now_[c] = 0; }
        std::memset(meter, 0, sizeof meter);
        dip_ = 0; serial_++;
        if (fresh_) { cur_ = next_; }
        half_.clear();
    }
    void set(const Set& s) {
        next_ = s;
        if (!fresh_) { fresh_ = true; cur_ = s; serial_++; return; }
        if (!jump(cur_, s) || !any()) adopt();
    }
    float loudest() const { float m = 0; for (const Voice& x : v) if (x.active) m = std::max(m, x.loud); return m; }
    bool any() const { for (const Voice& x : v) if (x.active) return true; return false; }

    // ---- keys ---------------------------------------------------------------------------------------------------------------
    void noteOn(int note, float vel, int chan, bool sources, const Hands& h) {
        if (layout(cur_) != layout(next_)) adopt();
        const Set& s = cur_;
        const int lay = layout(s);
        bool to[2];
        for (int c = 0; c < 2; c++) to[c] = !sources || s.ch[c].src == 0 || s.ch[c].src == chan + 1;
        if (lay == 0) to[1] = false;
        else if (lay == 1) to[0] = false;
        else if (s.mode == 3) { if (note < s.split) to[1] = false; else to[0] = false; }
        const bool mirror = lay == 2 && s.mode != 3 && to[0] && to[1] && (linked(s) || (mono(s.ch[0]) == mono(s.ch[1]) && s.ch[0].stack == s.ch[1].stack));
        if (to[0]) press(0, note, vel, chan, h, mirror);
        if (to[1] && !mirror) press(1, note, vel, chan, h, false);
    }
    void noteOff(int note, int chan, bool byChannel, const bool hold[2]) {
        const int lay = layout(cur_);
        for (int c = 0; c < 2; c++) {
            if (lay != 2 && c != lay) continue;
            const bool one = mono(cur_.ch[c]);
            if (one) {
                int n = nHeld_[c], k = 0;
                const bool top = n > 0 && stack_[c][n - 1] == note;
                for (int i = 0; i < n; i++) if (stack_[c][i] != note) stack_[c][k++] = stack_[c][i];
                nHeld_[c] = k;
                if (k == n) continue;
                if (k > 0) { if (top) legato(c, stack_[c][k - 1], cur_.ch[c].ptime > 0); continue; }
            }
            for (int i = 0; i < MAXV; i++) {
                Voice& x = v[i];
                if (owner(i) != c || !x.active || !x.gate || !(one || (x.key == note && (!byChannel || x.chan == chan)))) continue;
                x.gate = false; x.held = hold[c];
                if (!x.held) release(x);
            }
        }
    }
    void pedalUp(int c) {
        for (int i = 0; i < MAXV; i++) if (owner(i) == c && v[i].held) { v[i].held = false; release(v[i]); }
    }
    void allOff() {
        for (Voice& x : v) if (x.active) { x.gate = x.held = false; release(x); }
        nHeld_[0] = nHeld_[1] = 0;
    }
    int owner(int i) const { const int l = layout(cur_); return l == 2 ? i / HALF : l; }

    // ---- one tick: adds TICK samples of both channels to nothing: L and R are written ----------------------------------------
    void tick(const Hands h[2], const Expr* ex, float* L, float* R) {
        const bool leaving = dip_ == 1;
        const Set& s = cur_;
        const int n = TICK * s.os;
        alignas(16) V bus[2][NBUF];
        std::memset(bus, 0, sizeof bus);
        const int lay = layout(s);
        for (int c = 0; c < 2; c++) {
            if (lay != 2 && c != lay) continue;
            lfo(c);
            const float want = lay == 2 && s.mode == 0 && c == 1 ? 0.0f : s.ch[c].gain;
            gainNow_[c] = want;
        }
        for (auto& m : meter) for (float& q : m) q = 0;
        // B first: its sound may be what bends A
        for (int gi = GROUPS - 1; gi >= 0; gi--) {
            const int c = owner(gi * LANES);
            bool busy = false;
            for (int k = 0; k < LANES; k++) busy = busy || v[gi * LANES + k].active;
            const bool twin = lay == 2 && gi < GROUPS / 2 && linked(s);
            if (!busy) { g_[gi].busy = false; if (gi >= GROUPS / 2) have_[gi - GROUPS / 2] = false; continue; }
            group(gi, c, h[c], ex + gi * LANES, twin && have_[gi], n, bus);
        }
        if (s.os == 2) {
            float l2[NBUF], r2[NBUF];
            for (int i = 0; i < n; i++) { l2[i] = sum4(bus[0][i]); r2[i] = sum4(bus[1][i]); }
            half_.process(l2, r2, L, R, TICK);
        } else for (int i = 0; i < TICK; i++) { L[i] = sum4(bus[0][i]); R[i] = sum4(bus[1][i]); }
        // a new algorithm or a new way to share the voices would click: go down in one tick, change, come up in the next
        const float a = leaving || dip_ == 2 ? (leaving ? 1.0f : 0.0f) : 1.0f, b = leaving ? 0.0f : 1.0f;
        if (dip_) for (int i = 0; i < TICK; i++) { const float q = a + (b - a) * (i + 1) / TICK; L[i] *= q; R[i] *= q; }
        if (leaving) { adopt(); dip_ = 2; }
        else dip_ = 0;
        if (dip_ == 0 && jump(cur_, next_)) dip_ = 1;
    }

private:
    Group g_[GROUPS];
    V link_[GROUPS / 2][NBUF];                       // what channel B's voices send up into A's
    bool have_[GROUPS / 2] = {false};
    Set cur_{}, next_{};
    bool fresh_ = false;
    int dip_ = 0;
    uint32_t serial_ = 1, clock_ = 0;
    int stack_[2][16] = {{0}}, nHeld_[2] = {0, 0};
    float last_[2] = {60, 60}, gainNow_[2] = {0, 0};
    float lfoPh_[2] = {0, 0}, lfoAge_[2] = {0, 0}, lfoHold_[2] = {0, 0}, now_[2] = {0, 0}, lfoOn_[2] = {0, 0};
    uint32_t rnd_ = 12345;
    Halfband half_;

    static float sum4(V x) { return x[0] + x[1] + x[2] + x[3]; }
    static bool linked(const Set& s) { return s.link > 0 && (s.mode == 0 || s.mode == 2); }
    static int layout(const Set& s) { return s.mode == 1 ? 1 : s.mode == 0 && s.link <= 0 ? 0 : 2; }
    static bool mono(const ChanSet& c) { return c.pmode >= 2; }
    static bool jump(const Set& a, const Set& b) { return layout(a) != layout(b) || a.ch[0].alg != b.ch[0].alg || a.ch[1].alg != b.ch[1].alg || a.os != b.os; }
    int first(int c) const { return layout(cur_) == 2 ? c * HALF : 0; }
    int room(int c) const { (void)c; return layout(cur_) == 2 ? std::max(LANES, cur_.notes / 2) : cur_.notes; }

    void adopt() {
        const bool reshare = layout(cur_) != layout(next_);
        if (cur_.os != next_.os) half_.clear();
        for (int c = 0; c < 2; c++) if (mono(cur_.ch[c]) != mono(next_.ch[c])) nHeld_[c] = 0;
        cur_ = next_;
        serial_++;
        if (reshare) for (Voice& x : v) { const uint32_t seed = x.seed; x = Voice(); x.seed = seed; }
    }

    static float rnd(uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s >> 8) * (1.0f / 16777216.0f); }

    void press(int c, int note, float vel, int chan, const Hands& h, bool mirror) {
        const ChanSet& s = cur_.ch[c];
        const bool glide = s.ptime > 0 && (!s.pped || h.porta);
        for (int q = c; q <= (mirror ? 1 : c); q++) {
            bool any = false;
            for (int i = 0; i < MAXV; i++) any = any || (owner(i) == q && v[i].active && v[i].gate);
            if (cur_.ch[q].lsync) { lfoPh_[q] = 0; lfoHold_[q] = 2 * rnd(rnd_) - 1; }
            if (!any) lfoAge_[q] = 0;
        }
        if (mono(s)) {
            const bool tied = nHeld_[c] > 0;
            if (nHeld_[c] == 16) { for (int i = 1; i < 16; i++) stack_[c][i - 1] = stack_[c][i]; nHeld_[c]--; }
            stack_[c][nHeld_[c]++] = note;
            if (mirror) { nHeld_[1] = nHeld_[0]; std::memcpy(stack_[1], stack_[0], sizeof stack_[0]); }
            if (tied && legatoVoice(c)) { legato(c, note, glide); if (mirror) legato(1, note, glide); return; }
        }
        const float from = glide && (s.pmode < 2 || s.pmode == 3) ? last_[c] : float(note);
        if (glide && s.pmode == 1)                   // Follow: notes that still ring go along to the new key
            for (int i = 0; i < MAXV; i++) if ((owner(i) == c || (mirror && owner(i) == 1)) && v[i].active && !v[i].gate) v[i].target = float(note);
        const int f0 = first(c), many = std::max(1, std::min(s.stack, room(c))), n = mono(s) ? many : room(c);
        if (mono(s)) for (int i = 0; i < MAXV; i++) if ((owner(i) == c || (mirror && owner(i) == 1)) && v[i].active && v[i].gate) { v[i].gate = false; release(v[i]); }
        const uint32_t pair = ++clock_;
        for (int k = 0; k < many; k++) {
            const int i = choose(f0, n, pair);
            const float pos = many == 1 ? 0.0f : 2.0f * k / (many - 1) - 1.0f;
            begin(v[i], note, vel, chan, from, pos, k, pair);
            if (mirror) begin(v[i + HALF], note, vel, chan, from, pos, k, pair);
        }
        last_[c] = float(note);
        if (mirror) last_[1] = float(note);
    }
    // an idle voice first, then the oldest released, then the oldest held; never one of this same key press
    int choose(int f0, int n, uint32_t pair) const {
        int best = f0;
        float score = -1;
        for (int i = f0; i < f0 + n; i++) {
            const Voice& x = v[i];
            if (x.pair == pair && x.active) continue;
            const float q = (!x.active ? 2e9f : !x.gate && !x.held ? 1e9f : 0.0f) + float(clock_ - x.pair) * 16.0f;
            if (q > score) { score = q; best = i; }
        }
        return best;
    }
    bool legatoVoice(int c) const { for (int i = 0; i < MAXV; i++) if (owner(i) == c && v[i].active && v[i].gate) return true; return false; }
    void legato(int c, int note, bool glide) {
        for (int i = 0; i < MAXV; i++) {
            Voice& x = v[i];
            if (owner(i) != c || !x.active || !x.gate) continue;
            x.key = note; x.target = float(note); x.serial = 0;
            if (!glide) x.pitch = x.target;
        }
        last_[c] = float(note);
    }
    void begin(Voice& x, int note, float vel, int chan, float from, float pos, int k, uint32_t pair) {
        const bool sounding = x.active && x.loud > kFloor;
        x.active = x.gate = x.start = true; x.held = false; x.fade = sounding;
        x.key = note; x.vel = vel; x.chan = chan; x.pitch = from; x.target = float(note); x.det = pos; x.panOff = pos; x.pair = pair; x.mate = k;
        x.press = 0; x.drone = 0;
    }
    void release(Voice& x) {
        if (x.start) return;                         // it has not begun: tick() lets it go right after its start
        for (OpEnv& e : x.op) { e.stage = 3; e.hold = 0; }
        x.pegStage = 3; x.fegStage = 3;
    }

    // everything of a voice that depends on the key, the velocity and the settings but not on time
    void prepare(Voice& x, const ChanSet& s, bool start) {
        const float osr = sr;
        const int key = std::min(127, std::max(0, x.key + s.trans + cur_.kshift));
        const float f0 = 440.0f * exp2f_((key - 69) / 12.0f);
        const float velCurve = 254.0f * std::pow(std::max(0.004f, x.vel), 0.3f) - 239.0f;
        for (int o = 0; o < OPS; o++) {
            const OpSet& p = s.op[o];
            OpEnv& e = x.op[o];
            const int off = key - p.bp - 21;
            int out = p.out + (off >= 0 ? keyScale(off + 1, p.rd, p.rc) : keyScale(1 - off, p.ld, p.lc));
            out = std::min(127, std::max(0, out));
            const float o5 = std::max(0.0f, out * 32.0f + velCurve * p.vel * 2.0f);
            const int rs = (p.rs * std::min(31, std::max(0, key / 3 - 7))) >> 3;
            const float was = e.tgt[2];
            for (int k = 0; k < 4; k++) {
                e.tgt[k] = !p.on || out <= 0 ? kFloor : std::max(16.0f, p.eg[k] + o5 - 4256.0f) / 256.0f;
                e.inc[k] = egRate(p.r[k], rs, sr);
            }
            if (start) {
                e.stage = 0; e.L = e.tgt[3];
                e.hold = e.tgt[0] == e.L ? 1.68f / e.inc[0] : 0;
            } else if (e.stage == 2 && e.L > kFloor) e.L = std::max(kFloor, e.L + e.tgt[2] - was);        // a level turned while the note sounds
            const float f = p.fixed ? p.hz : f0 * p.ratio;
            const float cents = p.det * 0.9f * exp2f_(-0.42f * std::log2(clampf(f, 20.0f, 12000.0f) / 440.0f));
            e.ratio = (p.fixed ? p.hz : p.ratio) * exp2f_(cents / 1200.0f) / (osr * cur_.os);
        }
        x.serial = serial_;
    }
    static void envelope(OpEnv& e) {
        const float t = e.tgt[e.stage];
        if (e.hold > 0) { e.hold -= 1; if (e.hold <= 0) advance(e); return; }
        if (e.L < t) {
            if (e.L < 6.703f) e.L = std::min(t, 6.703f);
            e.L += e.inc[e.stage] * std::max(1.0f, 17.0f - std::floor(e.L));
            if (e.L >= t) { e.L = t; advance(e); }
        } else if (e.L > t) {
            e.L -= e.inc[e.stage];
            if (e.L <= t) { e.L = t; advance(e); }
        } else if (e.stage < 2) advance(e);
    }
    static void advance(OpEnv& e) {
        if (e.stage >= 2) return;
        e.stage++;
        if (e.stage < 3 && e.tgt[e.stage] == e.L) e.hold = 1.68f / e.inc[e.stage];
    }

    void lfo(int c) {
        const ChanSet& s = cur_.ch[c];
        lfoPh_[c] += s.lhz * TICK / sr;
        if (lfoPh_[c] >= 1) { lfoPh_[c] -= std::floor(lfoPh_[c]); lfoHold_[c] = 2 * rnd(rnd_) - 1; }
        lfoAge_[c] += TICK / sr;
        const float p = lfoPh_[c];
        switch (s.lwave) {
        case 0: now_[c] = p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4; break;
        case 1: now_[c] = 1 - 2 * p; break;
        case 2: now_[c] = 2 * p - 1; break;
        case 3: now_[c] = p < 0.5f ? 1.0f : -1.0f; break;
        case 4: now_[c] = fastSin(p); break;
        default: now_[c] = lfoHold_[c];
        }
        lfoOn_[c] = s.ldelay <= 0 ? 1.0f : clampf((lfoAge_[c] - s.ldelay) / (0.7f * s.ldelay), 0.0f, 1.0f);
    }

    // ---- operators ----------------------------------------------------------------------------------------------------------------
    static inline V sine(U4 p) {                     // one turn = 2^32; within 6e-7
        const I4 a = (I4)p, m = (a ^ (I4)((U4)a << 1)) >> 31;
        const I4 f = (I4)((U4)(a ^ m) - (U4)m) ^ (m & (I4){INT32_MIN, INT32_MIN, INT32_MIN, INT32_MIN});
        const V x = vflt(f) * vset(1.0f / 2147483648.0f), q = x * x;
        return x * (vset(3.14158202f) + q * (vset(-5.16714279f) + q * (vset(2.541899f) + q * vset(-0.55463613f))));
    }
    template <int W> static inline V wave(U4 p) {
        const V zero = vset(0);
        if (W < 4) {
            const V y = sine(p);
            if (W == 0) return y;
            const V a = (V)((I4)y & (I4){0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff});
            if (W == 1) return y * a;
            const V h = vsel(y > zero, y, zero);
            return W == 2 ? h : h * h;
        }
        const V y = vsel((I4)p < (I4){0, 0, 0, 0}, zero, sine(p << 1));
        if (W == 4) return y;
        const V a = (V)((I4)y & (I4){0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff});
        return W == 5 ? y * a : W == 6 ? a : a * a;
    }
    static inline V anyWave(int w, U4 p) {
        switch (w) {
        case 0: return wave<0>(p); case 1: return wave<1>(p); case 2: return wave<2>(p); case 3: return wave<3>(p);
        case 4: return wave<4>(p); case 5: return wave<5>(p); case 6: return wave<6>(p); default: return wave<7>(p);
        }
    }
    static inline U4 turns(V m) { return (U4)vcut(m * vset(16777216.0f)) << 8; }

    template <int W, bool MOD, bool FB>
    static void op(V* out, const V* mod, U4& ph, U4 inc, V g, V dg, int n, V& y1, V& y2, V fb) {
        U4 p = ph;
        V a = y1, b = y2;
        for (int i = 0; i < n; i++) {
            U4 q = p;
            if (MOD) q += turns(mod[i]);
            if (FB) q += turns((a + b) * fb);
            g += dg;
            const V y = wave<W>(q) * g;
            if (FB) { b = a; a = y; }
            out[i] = y;
            p += inc;
        }
        ph = p; y1 = a; y2 = b;
    }
    template <int W> static void op(V* o, const V* m, U4& p, U4 i, V g, V dg, int n, V& a, V& b, V fb, bool mod, bool back) {
        if (mod) { if (back) op<W, true, true>(o, m, p, i, g, dg, n, a, b, fb); else op<W, true, false>(o, m, p, i, g, dg, n, a, b, fb); }
        else if (back) op<W, false, true>(o, m, p, i, g, dg, n, a, b, fb);
        else op<W, false, false>(o, m, p, i, g, dg, n, a, b, fb);
    }

    void group(int gi, int c, const Hands& h, const Expr* ex, bool twin, int n, V bus[2][NBUF]) {
        const Set& S = cur_;
        const ChanSet& s = S.ch[c];
        const Algorithm& A = kAlgs[s.alg];
        Group& g = g_[gi];
        if (!g.busy) { std::memset(&g, 0, sizeof g); g.busy = true; }
        U4 inc[OPS];
        std::memset(inc, 0, sizeof inc);
        V g1[OPS], gl1, gr1, lk1 = vset(0), a1 = vset(0), a2 = a1, a3 = a1, b1 = a1, b2 = a1, b3 = a1, kk = vset(1);
        const float carriers = float(__builtin_popcount(A.carriers));
        // hands: how much the LFO bends the pitch and the levels, and how far the EG-bias controllers hold the operators down
        float pm = s.lpmd * lfoOn_[c], am = s.lamd * lfoOn_[c], bias = 0;
        for (int k = 0; k < 4; k++) {
            if (s.to[k] & 1) pm += s.rng[k] * h.ctl[k];
            if (s.to[k] & 2) am += s.rng[k] * h.ctl[k];
            if (s.to[k] & 4) bias += s.rng[k] * (1 - h.ctl[k]);
        }
        static const float pms[8] = {0, 10 / 255.f, 20 / 255.f, 33 / 255.f, 55 / 255.f, 92 / 255.f, 153 / 255.f, 1};
        static const float ams[4] = {0, 0.26f, 0.43f, 1};
        const float lfoNow = now_[c];
        const float down = 8.0f * (std::min(1.0f, am) * 0.5f * (1 - lfoNow) + std::min(1.0f, bias));       // octaves at full sensitivity
        const float bend = s.bends == 0 ? h.bend * s.bendr : std::trunc(h.bend * 12.0f / s.bends + (h.bend < 0 ? -1e-3f : 1e-3f)) * s.bends;
        const float side = S.mode == 2 ? (c ? -S.detune : S.detune) : 0.0f;
        const float glide = s.ptime > 0 ? s.ptime * TICK / sr : 1e9f;

        for (int k = 0; k < LANES; k++) {
            Voice& x = v[gi * LANES + k];
            const Expr& e = ex[k];
            float loud = 0;
            const bool fresh = x.start && !x.fade;
            if (x.active && !x.fade && (fresh || x.serial != serial_)) {
                prepare(x, s, fresh);
                if (fresh) {
                    x.start = false;
                    for (int o = 0; o < OPS; o++) {
                        if (s.osync) g.ph[o][k] = 0;
                        if (x.mate > 0) g.ph[o][k] = x.seed = x.seed * 1664525u + 1013904223u;       // stacked notes start out of step
                        g.g[o][k] = 0;
                    }
                    g.y1[k] = g.y2[k] = g.hold[k] = 0;
                    for (V& q : g.svf) q[k] = 0;
                    x.pegStage = 0; x.pegL = s.plev[3]; x.fegStage = 0; x.fegL = 0;
                    if (!x.gate && !x.held) release(x);
                }
            }
            if (!x.active || x.fade) {                       // silent, or making room for a new note: down to nothing in this tick
                for (int o = 0; o < OPS; o++) { g1[o][k] = 0; inc[o][k] = g.inc[o][k]; }
                gl1[k] = g.gl[k]; gr1[k] = g.gr[k]; lk1[k] = 0;
                a1[k] = g.ca[0][k]; a2[k] = g.ca[1][k]; a3[k] = g.ca[2][k]; b1[k] = g.cb[0][k]; b2[k] = g.cb[1][k]; b3[k] = g.cb[2][k]; kk[k] = g.ck[k];
                x.fade = false; x.loud = 0;
                continue;
            }
            // key touch: comes on fast, lets go at its own pace
            const float want = e.press;
            x.press += (want - x.press) * (want > x.press ? 1.0f - std::exp(-TICK / (sr * 0.006f)) : (x.gate ? s.kfall : s.kfree));
            // pitch
            if (x.pitch != x.target) x.pitch = x.pitch < x.target ? std::min(x.target, x.pitch + glide) : std::max(x.target, x.pitch - glide);
            {
                const float t = s.plev[x.pegStage], d = s.prate[x.pegStage] * TICK / sr;
                if (std::fabs(t - x.pegL) <= d) { x.pegL = t; if (x.pegStage < 2) x.pegStage++; } else x.pegL += t > x.pegL ? d : -d;
            }
            const float at = s.pgliss ? std::floor(x.pitch + 0.5f) : x.pitch;
            const float vib = std::min(1.0f, pm + e.vib) * pms[s.lpms] * 12.0f * lfoNow;
            const float st = at + s.trans + S.kshift + S.tune + side + x.det * s.sdet + bend + e.bend + vib + 12.0f * x.pegL;
            const float f0 = 440.0f * exp2f_((st - 69.0f) / 12.0f);
            // operators
            if (!x.gate && !x.held) {
                bool ends = true, moving = false;
                for (int o = 0; o < OPS; o++) if (A.carriers >> o & 1) { ends = ends && x.op[o].tgt[3] <= 1.5f; moving = moving || x.op[o].L != x.op[o].tgt[3]; }
                if (!ends && !moving) x.drone += 2.0f * TICK / sr;                       // the original would sound for ever here: we let go at 12 dB a second
            }
            for (int o = 0; o < OPS; o++) {
                OpEnv& q = x.op[o];
                const OpSet& p = s.op[o];
                envelope(q);
                const bool carrier = A.carriers >> o & 1;
                const float f = q.ratio * (p.fixed ? 1.0f : f0);                       // turns a sample
                inc[o][k] = f < 0.98f ? uint32_t(f * 4294967296.0f) : 0u;
                const bool heard = p.on && q.L > kFloor;
                const float lev = std::min(carrier ? 15.0f : 16.0f, q.L - down * ams[p.ams] + 3.0f * p.touch * x.press + (carrier ? e.level - x.drone : e.bright));
                g1[o][k] = heard && lev > kFloor && !(carrier && f > 0.48f) ? exp2f_(lev - 14.0f) : 0.0f;
                if (carrier && heard) loud = std::max(loud, q.L - x.drone);
                if (heard) meter[c][o] = std::max(meter[c][o], (lev - 6.0f) * (1.0f / 9.0f));
            }
            x.loud = loud;
            // the end of a note
            if (!x.gate && !x.held) {
                bool dead = loud < 1.5f;
                for (int o = 0; o < OPS; o++) if ((A.carriers >> o & 1) && x.op[o].L < x.op[o].tgt[3]) dead = false;
                if (dead) { x.active = false; x.loud = 0; }
            }
            // place and loudness
            const float pan = clampf(s.pan + x.panOff * s.spread, -1.0f, 1.0f), am2 = gainNow_[c] / std::sqrt(float(std::max(1, s.stack)));
            const float pl = am2 * fastSin(0.125f * (1 - pan)) * 1.41421356f, pr = am2 * fastSin(0.125f * (1 + pan)) * 1.41421356f;
            gl1[k] = pl; gr1[k] = pr;
            if (fresh) { g.gl[k] = pl; g.gr[k] = pr; }
            if (twin) { const float q = clampf(S.link + e.link, 0.0f, 1.0f); lk1[k] = v[gi * LANES + HALF + k].pair == x.pair ? 2.0f * q * q : 0.0f; }
            // filter
            if (s.ftype) {
                if (x.fegStage == 0) { x.fegL += (1.25f - x.fegL) * s.ka; if (x.fegL >= 1) { x.fegL = 1; x.fegStage = 1; } }
                else if (x.fegStage < 3) x.fegL += (s.fs - x.fegL) * s.kd;
                else x.fegL -= x.fegL * s.kr;
                const float oct = s.fkey * (at + s.trans - 60.0f) / 12.0f + 8.0f * s.fenv * x.fegL + 3.0f * s.fvel * (x.vel - 0.8f)
                                + 3.0f * s.flfo * lfoNow * lfoOn_[c] + 4.0f * s.fpress * x.press + 4.0f * e.cut;
                const float osr = sr * S.os, fc = clampf(s.cut * exp2f_(clampf(oct, -12.0f, 12.0f)), 20.0f, std::min(20000.0f, 0.45f * osr));
                const float t = std::tan(kPi * fc / osr), k1 = 2.0f - 1.94f * s.res, q1 = 1.0f / (1.0f + t * (t + k1)), q2 = 1.0f / (1.0f + t * (t + 1.0f));
                a1[k] = q1; a2[k] = t * q1; a3[k] = t * t * q1; b1[k] = q2; b2[k] = t * q2; b3[k] = t * t * q2; kk[k] = k1;
                if (fresh || !g.filtered) { g.ca[0][k] = a1[k]; g.ca[1][k] = a2[k]; g.ca[2][k] = a3[k]; g.cb[0][k] = b1[k]; g.cb[1][k] = b2[k]; g.cb[2][k] = b3[k]; }
            }
        }

        // ---- sound: operators 6 to 1 -------------------------------------------------------------------------------------------
        const V step = vset(1.0f / n);
        alignas(16) V buf[OPS][NBUF], mod[NBUF];
        bool live[OPS];
        for (int o = 0; o < OPS; o++) live[o] = sum4(g.g[o]) + sum4(g1[o]) > 0;
        const V* up = twin ? link_[gi] : nullptr;
        V lk0 = g.lk;
        uint8_t into = 0;
        if (up) for (int o = 0; o < OPS; o++) if (S.linkto == 2 || (S.linkto == 1 ? (A.carriers >> o & 1) != 0 : A.mods[o] == 0)) into |= uint8_t(1 << o);
        const float fbk = s.fb ? exp2f_(float(s.fb - 9)) : 0.0f;
        auto run = [&](int o, bool back) {
            int parts = 0;
            for (int m = o + 1; m < OPS; m++) if ((A.mods[o] >> m & 1) && live[m]) {
                if (parts++) for (int i = 0; i < n; i++) mod[i] += buf[m][i];
                else std::memcpy(mod, buf[m], sizeof(V) * n);
            }
            if (into >> o & 1) {
                V a = lk0;
                const V d = (lk1 - lk0) * step;
                if (parts++) for (int i = 0; i < n; i++) { a += d; mod[i] += up[i] * a; }
                else for (int i = 0; i < n; i++) { a += d; mod[i] = up[i] * a; }
            }
            const V dg = (g1[o] - g.g[o]) * step, f = vset(fbk);
            V *b = buf[o];
            U4& p = g.ph[o];
            const bool md = parts > 0;
            switch (s.op[o].wave) {
            case 0: op<0>(b, mod, p, inc[o], g.g[o], dg, n, g.y1, g.y2, f, md, back); break;
            case 1: op<1>(b, mod, p, inc[o], g.g[o], dg, n, g.y1, g.y2, f, md, back); break;
            case 2: op<2>(b, mod, p, inc[o], g.g[o], dg, n, g.y1, g.y2, f, md, back); break;
            case 3: op<3>(b, mod, p, inc[o], g.g[o], dg, n, g.y1, g.y2, f, md, back); break;
            case 4: op<4>(b, mod, p, inc[o], g.g[o], dg, n, g.y1, g.y2, f, md, back); break;
            case 5: op<5>(b, mod, p, inc[o], g.g[o], dg, n, g.y1, g.y2, f, md, back); break;
            case 6: op<6>(b, mod, p, inc[o], g.g[o], dg, n, g.y1, g.y2, f, md, back); break;
            default: op<7>(b, mod, p, inc[o], g.g[o], dg, n, g.y1, g.y2, f, md, back);
            }
        };
        int top = OPS - 1;
        if (A.fbFrom != A.fbTo && s.fb) {                       // algorithms 4 and 6: the feedback runs through a chain, 6 > 5 (> 4) > 6
            const int lo = A.fbFrom;
            V gg[OPS], dg[OPS], a = g.y1, b = g.y2;
            for (int o = lo; o < OPS; o++) { gg[o] = g.g[o]; dg[o] = (g1[o] - g.g[o]) * step; live[o] = true; }
            for (int i = 0; i < n; i++) {
                V m = (a + b) * vset(fbk);
                for (int o = OPS - 1; o >= lo; o--) {
                    if (into >> o & 1) m += up[i] * (lk0 + (lk1 - lk0) * step * vset(float(i)));
                    gg[o] += dg[o];
                    m = anyWave(s.op[o].wave, g.ph[o] + turns(m)) * gg[o];
                    buf[o][i] = m;
                    g.ph[o] += inc[o];
                }
                b = a; a = m;
            }
            g.y1 = a; g.y2 = b;
            top = lo - 1;
        }
        for (int o = top; o >= 0; o--) {
            if (live[o]) run(o, s.fb > 0 && o == A.fbFrom);
            else { g.ph[o] += inc[o] * uint32_t(n); if (o == A.fbFrom) g.y1 = g.y2 = vset(0); }
        }
        std::memcpy(g.g, g1, sizeof g1);
        std::memcpy(g.inc, inc, sizeof inc);
        g.lk = lk1;

        V* sum = mod;
        bool some = false;
        const V sc = vset(0.5f / carriers);
        for (int o = 0; o < OPS; o++) if ((A.carriers >> o & 1) && live[o]) {
            if (some) for (int i = 0; i < n; i++) sum[i] += buf[o][i]; else std::memcpy(sum, buf[o], sizeof(V) * n);
            some = true;
        }
        if (!some) std::memset(sum, 0, sizeof(V) * n);
        for (int i = 0; i < n; i++) sum[i] *= sc;
        if (gi >= GROUPS / 2 && layout(S) == 2) { have_[gi - GROUPS / 2] = linked(S); if (linked(S)) std::memcpy(link_[gi - GROUPS / 2], sum, sizeof(V) * n); }

        if (S.conv == 1) {                                       // 12 bits with four ranges: the quieter the note, the finer the steps
            for (int i = 0; i < n; i++) {
                const V y = sum[i], a = (V)((I4)y & (I4){0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff});
                const V r = vsel(a > vset(0.5f), vset(1), vsel(a > vset(0.25f), vset(2), vsel(a > vset(0.125f), vset(4), vset(8))));
                const V inv = vsel(a > vset(0.5f), vset(1), vsel(a > vset(0.25f), vset(0.5f), vsel(a > vset(0.125f), vset(0.25f), vset(0.125f))));
                sum[i] = (vflt(vcut(y * r * vset(2048) + vset(65536.5f))) - vset(65536)) * inv * vset(1 / 2048.0f);
            }
        } else if (S.conv == 2) {                                // 8 bits, every value held for two samples
            const int m = 2 * S.os;
            for (int i = 0; i < n; i++) {
                if (i % m == 0) g.hold = (vflt(vcut(sum[i] * vset(112) + vset(4096.5f))) - vset(4096)) * vset(1 / 112.0f);
                sum[i] = g.hold;
            }
        }
        if (s.ftype) {
            const V d1 = (a1 - g.ca[0]) * step, d2 = (a2 - g.ca[1]) * step, d3 = (a3 - g.ca[2]) * step, e1 = (b1 - g.cb[0]) * step, e2 = (b2 - g.cb[1]) * step, e3 = (b3 - g.cb[2]) * step;
            V p1 = g.ca[0], p2 = g.ca[1], p3 = g.ca[2], q1 = g.cb[0], q2 = g.cb[1], q3 = g.cb[2], s1 = g.svf[0], s2 = g.svf[1], s3 = g.svf[2], s4 = g.svf[3];
            const V two = vset(2), tame = vset(1.0f - 0.45f * s.res);
            const int type = s.ftype;
            for (int i = 0; i < n; i++) {
                p1 += d1; p2 += d2; p3 += d3;
                const V in = sum[i] * tame, x3 = in - s2, v1 = p1 * s1 + p2 * x3, v2 = s2 + p2 * s1 + p3 * x3;
                s1 = two * v1 - s1; s2 = two * v2 - s2;
                V y = type <= 2 ? v2 : type == 3 ? v1 * (vset(0.35f) + kk) : in - kk * v1 - v2;
                if (type == 2) {
                    q1 += e1; q2 += e2; q3 += e3;
                    const V z3 = y - s4, w1 = q1 * s3 + q2 * z3, w2 = s4 + q2 * s3 + q3 * z3;
                    s3 = two * w1 - s3; s4 = two * w2 - s4;
                    y = w2;
                }
                sum[i] = y;
            }
            g.svf[0] = s1; g.svf[1] = s2; g.svf[2] = s3; g.svf[3] = s4;
            g.ca[0] = a1; g.ca[1] = a2; g.ca[2] = a3; g.cb[0] = b1; g.cb[1] = b2; g.cb[2] = b3; g.ck = kk;
        }
        g.filtered = s.ftype != 0;
        const V dl = (gl1 - g.gl) * step, dr = (gr1 - g.gr) * step;
        V wl = g.gl, wr = g.gr;
        for (int i = 0; i < n; i++) { wl += dl; wr += dr; bus[0][i] += sum[i] * wl; bus[1][i] += sum[i] * wr; }
        g.gl = gl1; g.gr = gr1;
    }
};
} // namespace oz
