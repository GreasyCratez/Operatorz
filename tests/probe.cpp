// Sound and behaviour checks for GreasyCratez Operatorz. It runs the real plugin class, not a copy of its loop.
//
//   probe                 all checks (PASS / FAIL lines, exit code = failures);  --part N = only that part;  --parts = how many
//   probe --level I N     measures every Nth performance from I (tools/level.py turns that into trims)
//   probe --wav DIR I N   renders a demo phrase of every Nth performance
#define OPERATORZ_PROBE
#include "mpc_plugin.h"
#define GC_PLUGIN_ENTRY(x)
#include "../src/Operatorz.cpp"

#include <complex>
#include <cstdio>
#include <functional>

using mpc::MidiEvent;
typedef std::vector<float> Buf;
static int fails = 0;
static void check(bool ok, const char* f, double a = 0, double b = 0, double c = 0)
{ std::printf("%s  ", ok ? "PASS" : "FAIL"); std::printf(f, a, b, c); std::printf("\n"); if (!ok) ++fails; }

struct Rig
{
    std::unique_ptr<Operatorz> p{new Operatorz()};
    int block = 128; double sr = 44100, bpm = 120;
    std::vector<MidiEvent> q; Buf L, R;
    Rig() { p->prepare(sr, 512); }
    void pick(int i) { p->beforeLoad(); p->setProgram(i); p->afterLoad(i); }
    void prog(int i) { pick(i); p->reset(); }
    void blank()                                      // both channels the init voice, nothing after the voices, clean
    {
        for (int j = 0; j < kSound; ++j) p->set(j, p->param(j).def);
        put(kfxmix, 0); put(kmode, 0); put(kconv, 0); put(kchorus, 0); put(krmix, 0); put(kvolume, 0);
        p->afterLoad(-1);
        p->reset(); run(0.01); p->testAwake(); clear();
    }
    void put(int i, float v) { p->set(i, v); }
    float get(int i) const { return p->get(i); }
    int getMode() const { return (int)get(kmode); }
    void send(MidiEvent e) { e.sampleOffset = 0; q.push_back(e); }
    void on(int n, int v = 100, int ch = 0) { send(MidiEvent::noteOn(ch, n, v)); }
    void off(int n, int ch = 0) { send(MidiEvent::noteOff(ch, n)); }
    void raw(int s, int a, int b) { MidiEvent e; e.size = 3; e.data[0] = (uint8_t)s; e.data[1] = (uint8_t)a; e.data[2] = (uint8_t)b; send(e); }
    void run(double sec) { runN((long)(sec * sr)); }
    void runN(long n)
    {
        while (n > 0)
        {
            const int k = (int)std::min<long>(n, block);
            const size_t at = L.size(); L.resize(at + k); R.resize(at + k);
            float* o[2] = {&L[at], &R[at]};
            mpc::ProcessContext c; c.outputs = o; c.numOutputs = 2; c.numFrames = k; c.sampleRate = sr;
            c.midi = q.data(); c.numMidiEvents = (int)q.size();
            c.transport.bpm = bpm; c.transport.tempoValid = true;
            p->process(c);
            q.clear(); n -= k;
        }
    }
    void clear() { L.clear(); R.clear(); }
    int sounding() { int n = 0; for (const Voice& v : p->testEngine().v) n += v.active; return n; }
    int sounding(int c) { int n = 0; for (int i = 0; i < MAXV; ++i) n += p->testEngine().v[i].active && p->testEngine().owner(i) == c; return n; }
};

static double rms(const Buf& b, size_t a = 0, size_t e = (size_t)-1)
{ e = std::min(e, b.size()); double s = 0; for (size_t i = a; i < e; ++i) s += (double)b[i] * b[i]; return std::sqrt(s / std::max<size_t>(1, e - a)); }
static double peak(const Buf& b) { double m = 0; for (float x : b) m = std::max(m, (double)std::fabs(x)); return m; }
static double db(double x) { return 20 * std::log10(std::max(1e-9, x)); }
static bool finite(const Buf& b) { for (float x : b) if (!std::isfinite(x)) return false; return true; }
static double tone(const Buf& b, size_t at, size_t n, double hz, double sr = 44100)       // amplitude of one frequency, Hann
{
    std::complex<double> s = 0;
    for (size_t i = 0; i < n; ++i) s += (double)b[at + i] * (1 - std::cos(2 * M_PI * i / n)) * std::polar(1.0, -2 * M_PI * hz * (double)i / sr);
    return 2 * std::abs(s) / (double)n;
}
static double pitchOf(const Buf& b, size_t at, size_t n, double near_)                    // the strongest frequency within a semitone
{
    double best = 0, f = near_;
    for (double step = 0.2, lo = near_ / 1.06, hi = near_ * 1.06; step > 0.0005; step /= 8)
    {
        best = 0;
        double g = f;
        for (double q = lo; q <= hi; q += step) { const double a = tone(b, at, n, q); if (a > best) { best = a; g = q; } }
        f = g; lo = f - 2 * step; hi = f + 2 * step;
    }
    return f;
}
static double cents(double a, double b) { return 1200 * std::log2(a / b); }
static int A(int q) { return chan(0, q); }
static int AO(int o, int q) { return oper(0, o - 1, q); }

// 1 ---- tuning
static void tuning()
{
    Rig r; r.blank();
    r.on(69); r.run(0.6);
    check(std::fabs(cents(pitchOf(r.L, 8000, 16384, 440), 440)) < 0.1, "A3 is 440 Hz (%.3f)", pitchOf(r.L, 8000, 16384, 440));
    check(std::fabs(tone(r.L, 8000, 16384, 880)) < 1e-4, "a lone operator is a sine: 2nd harmonic %.1f dB", db(tone(r.L, 8000, 16384, 880) / tone(r.L, 8000, 16384, 440)));
    struct T { int j; float v; double hz; const char* what; } t[] = {
        {AO(1, p_coarse), 3, 1320, "ratio 3: %.2f Hz"}, {AO(1, p_coarse), 0, 220, "ratio 0.5: %.2f Hz"}, {AO(1, p_fine), 50, 660, "fine 1.50: %.2f Hz"}, {A(c_trans), 12, 880, "transpose +12: %.2f Hz"},
        {kkshift, -12, 220, "key shift -12: %.2f Hz"}, {ktune, 63, 440 * std::pow(2, 0.75 / 12), "master tune +63 = 75 cents: %.2f Hz"}, {A(c_pl3), 99, 440 * std::pow(2, 1.0), nullptr}};
    for (const T& x : t)
    {
        if (!x.what) continue;
        r.blank(); r.put(x.j, x.v); r.run(0.01); r.clear(); r.on(69); r.run(0.6);
        const double f = pitchOf(r.L, 8000, 16384, x.hz);
        check(std::fabs(cents(f, x.hz)) < 0.2, x.what, f);
    }
    r.blank(); r.put(AO(1, p_mode), 1); r.put(AO(1, p_coarse), 2); r.put(AO(1, p_fine), 50); r.run(0.01); r.clear(); r.on(40); r.run(0.6);
    check(std::fabs(cents(pitchOf(r.L, 8000, 16384, 316.2), 316.2278)) < 0.2, "fixed 316 Hz on any key: %.2f", pitchOf(r.L, 8000, 16384, 316.2));
    r.blank(); r.put(AO(1, p_det), 7); r.run(0.01); r.clear(); r.on(69); r.run(1.2);
    const double d = cents(pitchOf(r.L, 8000, 32768, 440), 440);
    check(d > 5 && d < 8, "detune +7 at A3 = %.2f cents", d);
    r.blank(); r.raw(0xE0, 127, 127); r.run(0.05); r.clear(); r.on(69); r.run(0.6);
    check(std::fabs(cents(pitchOf(r.L, 8000, 16384, 493.88), 493.88)) < 1, "bend range 2 = %.1f Hz", pitchOf(r.L, 8000, 16384, 493.88));
    r.put(A(c_bends), 5); r.raw(0xE0, 0, 96); r.run(0.1); r.clear(); r.run(0.6);              // +0.5 of an octave in steps of 5: +5
    check(std::fabs(cents(pitchOf(r.L, 8000, 16384, 587.33), 587.33)) < 1, "bend step 5 at half way = %.1f Hz (up 5 keys)", pitchOf(r.L, 8000, 16384, 587.33));
    r.blank(); r.put(kmode, 2); r.put(kdetune, 15); r.run(0.01); r.clear(); r.on(69); r.run(1.6);
    double lo = 0, hi = 0;
    for (double c = 10; c < 40; c += 0.5) { const double u = tone(r.L, 4000, 65536, 440 * std::pow(2, c / 1200)), w = tone(r.L, 4000, 65536, 440 * std::pow(2, -c / 1200)); if (u > tone(r.L, 4000, 65536, 440 * std::pow(2, hi / 1200)) || hi == 0) hi = c; if (w > tone(r.L, 4000, 65536, 440 * std::pow(2, -lo / 1200)) || lo == 0) lo = c; }
    check(std::fabs(hi - 25) < 2 && std::fabs(lo - 25) < 2, "dual detune 15 = +%.1f / -%.1f cents", hi, lo);
}

// 2 ---- every algorithm, sample by sample against a plain simulation in doubles
static void algorithms()
{
    Rig r; double worst = 0; int at = 0;
    for (int alg = 0; alg < 32; ++alg)
    {
        r.blank();
        r.put(A(c_alg), (float)alg + 1); r.put(A(c_fb), 5); r.put(kvolume, 0);
        // (a loop that bends itself hard is chaos: any rounding grows; so the loops of 4 and 6 are tested at a level where it does not)
        static const int co[6] = {1, 2, 3, 1, 4, 5};
        const bool loop = kAlgs[alg].fbFrom != kAlgs[alg].fbTo;
        const int lv[6] = {99, 88, 92, loop ? 70 : 85, loop ? 70 : 90, loop ? 70 : 80};
        for (int o = 0; o < 6; ++o) { r.put(AO(o + 1, p_coarse), (float)co[o]); r.put(AO(o + 1, p_lev), (float)lv[o]); }
        r.run(0.01);
        Engine& e = r.p->testEngine();
        Hands h[2]; Expr ex[MAXV];
        const bool none[2] = {false, false}; (void)none;
        e.noteOn(57, 100 / 127.f, 0, true, h[0]);
        double ph[6] = {0}, g[6], y1 = 0, y2 = 0;
        for (int o = 0; o < 6; ++o)
        {
            const double L = std::max(16.0, ((outLevel(99) >> 1) << 6) + std::max(0.0, outLevel(lv[o]) * 32.0) - 4256.0) / 256.0;
            g[o] = std::pow(2.0, L - 14);
        }
        const Algorithm& al = kAlgs[alg];
        const int N = __builtin_popcount(al.carriers);
        float l[TICK], rr[TICK];
        for (int t = 0; t < 12; ++t)
        {
            e.tick(h, ex, l, rr);
            for (int i = 0; i < TICK; ++i)
            {
                const double ramp = t == 0 ? (i + 1) / 32.0 : 1;
                double y[6], sum = 0;
                for (int o = 5; o >= 0; --o)
                {
                    double m = 0;
                    for (int q = o + 1; q < 6; ++q) if (al.mods[o] >> q & 1) m += y[q];
                    if (o == al.fbTo) m += (y1 + y2) * std::pow(2.0, 5 - 9);
                    y[o] = std::sin(2 * M_PI * (ph[o] + m)) * g[o] * ramp;
                    ph[o] += 220.0 * co[o] / 44100;
                    if (al.carriers >> o & 1) sum += y[o];
                }
                y2 = y1; y1 = y[al.fbFrom];
                const double d = std::fabs(l[i] - sum * 0.5 / N);
                if (d > worst) { worst = d; at = alg + 1; }
            }
        }
    }
    check(worst < 0.01, "all 32 algorithms match the reference; worst error %.5f (algorithm %.0f)", worst, at);
    // two operators: sidebands follow the Bessel functions
    r.blank(); r.put(AO(2, p_lev), 75); r.run(0.01); r.clear(); r.on(69); r.run(0.6);
    const double idx = 2 * M_PI * std::pow(2.0, ((63 << 6) + 103 * 32 - 4256) / 256.0 - 14), c = tone(r.L, 8000, 16384, 440);
    // ratio 1:1 folds: harmonic 1 = J0 - J2, harmonic 2 = J1 + J3
    auto J = [](int n, double x) { double s = 0; for (int k = 0; k < 2000; ++k) { const double a = M_PI * (k + 0.5) / 2000; s += std::cos(n * a - x * std::sin(a)); } return s / 2000; };
    const double want = std::fabs((J(1, idx) + J(3, idx)) / (J(0, idx) - J(2, idx))), got = tone(r.L, 8000, 16384, 880) / c;
    check(std::fabs(db(got / want)) < 0.5, "level 75 = index %.2f, 2nd harmonic %.1f dB", idx, db(got));
}

// 3 ---- envelopes
static void envelopes()
{
    Rig r;
    auto sweep = [&](int rate) { r.blank(); r.put(AO(1, p_r2), (float)rate); r.put(AO(1, p_l2), 0); r.put(AO(1, p_l3), 0); r.run(0.01); r.clear(); r.on(69); r.run(0.7); const double a = db(rms(r.L, 4410, 6615)), b = db(rms(r.L, 24255, 26460)); return (a - b) / 0.45; };
    const double d30 = sweep(30), d40 = sweep(40), d50 = sweep(50);
    check(d30 > 4 && d30 < 9 && d40 / d30 > 2.5 && d40 / d30 < 3.2, "decay rates 30 / 40 / 50: %.1f / %.1f / %.1f dB a second", d30, d40, d50);
    auto rise = [&](int rate) { r.blank(); r.put(AO(1, p_r1), (float)rate); r.run(0.01); r.clear(); r.on(69); r.run(4); const double top = rms(r.L, r.L.size() - 4410); for (size_t i = 0; i + 441 < r.L.size(); i += 220) if (rms(r.L, i, i + 441) > 0.7 * top) return (double)i / 44100; return 9.0; };
    const double a40 = rise(40), a60 = rise(60);
    check(a40 > 0.3 && a40 < 1.2 && a60 < 0.12, "attack rates 40 / 60 reach 70 %% in %.2f / %.3f s", a40, a60);
    r.blank(); r.put(AO(1, p_r4), 40); r.run(0.01); r.on(69); r.run(0.2); r.off(69); r.clear(); r.run(2);
    check(rms(r.L, 0, 2205) > 0.05 && r.sounding() > 0, "a slow release rings");
    r.run(9); check(r.sounding() == 0, "and the voice ends");
    r.blank(); r.put(AO(1, p_l4), 90); r.put(AO(1, p_r4), 80); r.run(0.01); r.on(69); r.run(0.2); r.off(69); r.run(12);
    check(r.sounding() == 0, "a voice whose last level is not zero lets go all the same");
    // velocity and key scaling
    auto lev = [&](int v, int key) { r.clear(); r.on(key, v); r.run(0.3); const double x = db(rms(r.L, 4410)); r.off(key); r.run(0.3); return x; };
    r.blank(); r.put(AO(1, p_lev), 80); r.put(AO(1, p_vel), 7); r.run(0.01);
    const double soft = lev(20, 69), loud = lev(127, 69);
    check(loud - soft > 15 && loud - soft < 45, "velocity 7: %.1f dB between soft and hard", loud - soft);
    r.blank(); r.put(AO(1, p_bp), 39); r.put(AO(1, p_rd), 60); r.run(0.01);
    const double mid = lev(100, 60), high = lev(100, 84);
    check(mid - high > 6, "key scaling, right depth 60 down: %.1f dB over two octaves", mid - high);
    // key touch: only the operators with a depth
    r.blank(); r.put(AO(1, p_lev), 80); r.put(AO(1, p_touch), 15); r.put(A(c_ktot), 15); r.run(0.01); r.on(69); r.run(0.3); const double u0 = db(rms(r.L, r.L.size() - 4410));
    r.raw(0xD0, 127, 0); r.run(0.3); const double u1 = db(rms(r.L, r.L.size() - 4410));
    check(u1 - u0 > 8, "key touch lifts an operator by %.1f dB", u1 - u0);
}

// 4 ---- modes, split, link, mono, portamento, pedal, sources
static void playing()
{
    Rig r;
    r.blank(); r.put(kmode, 2); r.run(0.01); for (int k = 0; k < 20; ++k) r.on(40 + k); r.run(0.05);
    check(r.sounding(0) == 16 && r.sounding(1) == 16, "Dual: 16 + 16 voices (%.0f + %.0f)", r.sounding(0), r.sounding(1));
    r.blank(); for (int k = 0; k < 40; ++k) r.on(30 + k); r.run(0.05); check(r.sounding() == 32, "Single: 32 voices (%.0f)", r.sounding());
    r.blank(); r.put(kmode, 3); r.put(ksplit, 60); r.put(chan(1, c_trans), 12); r.run(0.01); r.on(59); r.run(0.02); const int a = r.sounding(0), b = r.sounding(1); r.on(60); r.run(0.02);
    check(a == 1 && b == 0 && r.sounding(1) == 1, "Split at C3: below is A, from it up is B");
    r.blank(); r.put(kmode, 1); r.put(oper(1, 0, p_coarse), 2); r.run(0.01); r.clear(); r.on(69); r.run(0.6);
    check(tone(r.L, 8000, 16384, 880) > 0.05 && tone(r.L, 8000, 16384, 440) < 1e-3, "Single B plays channel B");
    r.blank(); r.run(0.01); r.clear(); r.on(69); r.run(0.5); const double clean = tone(r.L, 8000, 8192, 880);
    r.blank(); r.put(klink, 50); r.put(klinkto, 1); r.run(0.05); r.clear(); r.on(69); r.run(0.5);
    check(clean < 1e-3 && tone(r.L, 8000, 8192, 880) > 0.02, "Link in Single A: B is not heard but bends A (2nd harmonic %.3f)", tone(r.L, 8000, 8192, 880));
    r.off(69); r.run(0.5); check(r.sounding() == 0, "both let go");
    // mono
    r.blank(); r.put(A(c_pmode), 2); r.put(A(c_ptime), 60); r.run(0.01); r.on(57); r.run(0.3); r.on(69); r.run(0.02);
    check(r.sounding() == 1, "mono: one voice");
    const double p0 = r.p->testEngine().v[0].pitch; r.run(1); const double p1 = r.p->testEngine().v[0].pitch;
    check(p0 > 57 && p0 < 68 && p1 == 69, "Fingered glides when keys overlap (%.1f, then %.1f)", p0, p1);
    r.off(69); r.run(1); check(r.p->testEngine().v[0].target == 57 && r.sounding() == 1, "back to the key still held");
    r.off(57); r.run(0.3); r.on(69); r.run(0.01); check(r.p->testEngine().v[0].pitch == 69, "a fresh key does not glide");
    r.blank(); r.put(A(c_pmode), 3); r.put(A(c_ptime), 60); r.run(0.01); r.on(57); r.run(0.2); r.off(57); r.run(0.2); r.on(69); r.run(0.01);
    check(r.p->testEngine().v[0].pitch < 62, "Full Time glides always");
    r.blank(); r.put(A(c_ptime), 60); r.put(A(c_pped), 1); r.run(0.01); r.raw(0xB0, 65, 0); r.on(57); r.run(0.2); r.on(69); r.run(0.01);
    bool jumped = false; for (const Voice& v : r.p->testEngine().v) jumped |= v.active && v.key == 69 && v.pitch == 69; check(jumped, "the portamento pedal up: no glide");
    // pedal
    r.blank(); r.raw(0xB0, 64, 127); r.on(69); r.run(0.1); r.off(69); r.run(0.5); const int held = r.sounding(); r.raw(0xB0, 64, 0); r.run(0.3);
    check(held == 1 && r.sounding() == 0, "sustain pedal");
    r.blank(); r.put(A(c_ksus), 0); r.run(0.01); r.raw(0xB0, 64, 127); r.on(69); r.run(0.1); r.off(69); r.run(0.5); check(r.sounding() == 0, "sustain pedal off for this channel");
    r.blank(); r.put(kmode, 2); r.put(A(c_src), 1); r.put(chan(1, c_src), 2); r.run(0.01); r.on(60, 100, 0); r.run(0.02); const int s0 = r.sounding(0), s1 = r.sounding(1); r.on(64, 100, 1); r.run(0.02);
    check(s0 == 1 && s1 == 0 && r.sounding(1) == 1, "each channel listens to its own MIDI channel");
    r.blank(); r.put(A(c_stack), 4); r.run(0.01); r.on(69); r.run(0.05); check(r.sounding() == 4, "Stack 4"); r.off(69); r.run(0.3); check(r.sounding() == 0, "and all four end");
    // hands
    auto wob = [&](int to) { r.blank(); r.put(A(c_wrng), 15); r.put(A(c_wto), (float)to); r.put(A(c_lpms), 7); r.put(A(c_lspeed), 35); r.put(AO(1, p_ams), 3); r.run(0.01); r.raw(0xB0, 1, 127); r.on(69); r.run(0.3); r.clear(); r.run(1.0); double lo = 9, hi = 0; for (size_t i = 0; i + 441 < r.L.size(); i += 441) { const double x = rms(r.L, i, i + 441); lo = std::min(lo, x); hi = std::max(hi, x); } return hi / std::max(1e-5, lo); };
    const double wp = wob(1), wa = wob(2);
    check(wp < 1.6 && wa > 6, "the wheel to Pitch leaves the level alone (%.2f), to Amp moves it (%.1f)", wp, wa);
    r.blank(); r.put(A(c_wrng), 15); r.put(A(c_wto), 4); r.put(AO(1, p_ams), 3); r.run(0.01); r.on(69); r.run(0.2); const double e0 = db(rms(r.L, r.L.size() - 2205)); r.raw(0xB0, 1, 127); r.run(0.3); const double e1 = db(rms(r.L, r.L.size() - 2205));
    check(e1 - e0 > 25, "EG bias: the wheel raises the operator by %.0f dB", e1 - e0);
}

static bool houseHas(Rig& r, int voice)            // channel A holds exactly this house voice
{
    float v[kPerCh]; blankVoice(v);
    for (int j = 0; j < kVoices[voice].count; ++j) v[kVoices[voice].set[j].id] = kVoices[voice].set[j].v;
    for (int j = 0; j < kPerCh; ++j) if (ofVoice(j) && std::fabs(r.get(chan(0, j)) - v[j]) > 1e-3f * std::max(1.0f, std::fabs(v[j]))) return false;
    return true;
}

// 5 ---- the edit window, voices, tools
// the file page's keys and row names come after Count: the MPC must still hear of their changes
static void browserReports()
{
    Rig r; r.prog(0); r.run(0.05); r.p->testAwake(); r.run(1.0);
    r.put(r.p->testBrowserKey(0), 1); r.run(0.1); r.p->testBank(); r.run(1.0);
    check(r.get(r.p->testBrowserKey(0)) == 0, "a file row key springs back");
    check(r.p->testPending() == 0, "and every change reaches the MPC (%.0f still waiting)", r.p->testPending());
}

static void editing()
{
    Rig r; r.prog(0); r.run(0.05); r.p->testAwake();
    auto same = [&] { for (int k = 0; k < kEditN; ++k) if (r.get(kEdit + k) != r.get(realOf(k, r.p->getInt(kech), r.p->getInt(keop)))) return false; return true; };
    check(same(), "the edit page shows channel A, operator 1");
    r.put(kech, 1); r.put(keop, 3); r.run(0.01); check(same(), "then channel B, operator 4");
    r.put(kEditOp + p_lev, 33); r.run(0.01); check(r.get(oper(1, 3, p_lev)) == 33, "an edit reaches the operator"); check(r.get(kEditMix + 6 + 3) == 33, "and the mix page");
    r.put(kEditMix + 5, 9); r.run(0.01); check(r.get(oper(1, 5, p_coarse)) == 9 && same(), "an edit on the mix page too");
    r.put(oper(1, 3, p_vel), 6); r.run(0.01); check(r.get(kEditOp + p_vel) == 6, "automation of the real one shows");
    const float before = r.get(oper(0, 1, p_lev));
    r.put(kech, 0); r.run(0.01); r.put(kvoice, 14); r.run(0.05);
    check(r.p->testName(0) == kVoices[13].name && same(), "a voice from the list");
    check(r.p->testName(1) != kVoices[13].name, "goes to the picked channel only");
    r.put(kkback, 1); r.run(0.05); check(r.get(oper(0, 1, p_lev)) == before && r.get(kkback) == 0 && r.p->testName(0) == kVoices[0].name, "Go Back brings the old one");
    r.put(kkswap, 1); r.run(0.05); check(r.p->testName(1) == kVoices[0].name && r.get(oper(1, 1, p_lev)) == before && same(), "Swap");
    r.put(kkcopy, 1); r.run(0.05); check(r.p->testName(0) == r.p->testName(1), "Copy to the other channel");
    r.put(keop, 0); r.put(kopto, 5); r.run(0.01); r.put(kkop, 1); r.run(0.05); check(r.get(oper(0, 5, p_coarse)) == r.get(oper(0, 0, p_coarse)) && r.get(oper(0, 5, p_r2)) == r.get(oper(0, 0, p_r2)), "Copy operator 1 to 6");
    for (int n = 0; n < 40; ++n) { r.put(kkmut, 1); r.run(0.02); }
    r.clear(); r.on(60); r.run(0.5); check(finite(r.L) && rms(r.L) > 1e-3, "40 mutations later it still sounds (%.1f dB)", db(rms(r.L)));
    r.put(kkinit, 1); r.run(0.05); check(r.get(oper(0, 0, p_lev)) == 99 && r.get(oper(0, 1, p_lev)) == 0 && r.p->testName(0) == "Init Voice", "Init");
    r.put(kbank, 1); r.run(0.02); r.p->testBank(); r.run(0.02); r.put(kvoice, 3); r.run(0.05); check(r.p->testName(0) == kVoices[34].name, "a voice from the second bank");
    // a program picked while the Voice knob stands elsewhere must win
    r.pick(9); r.run(0.05); const Performance& f = kPerformances[9];
    check(r.p->testName(0) == kVoices[f.a].name && r.p->testName(1) == kVoices[f.b].name && houseHas(r, f.a) && same(), "a performance wins over the Voice knob");
    std::string t; r.put(kech, 0); r.put(keop, 1); r.put(oper(0, 1, p_mode), 0); r.put(oper(0, 1, p_coarse), 3); r.put(oper(0, 1, p_fine), 17); r.run(0.02);
    r.p->formatValue(kEditOp + p_fine, 17, t); check(t == "3.51 x", ("Fine reads the whole ratio: " + t).c_str());
}

// 6 ---- voice files
static std::vector<uint8_t> testDump()
{
    std::vector<uint8_t> f(4104, 0);
    const uint8_t head[6] = {0xF0, 0x43, 0, 9, 0x20, 0}; std::memcpy(&f[0], head, 6);
    for (int v = 0; v < 32; ++v)
    {
        uint8_t* p = &f[(size_t)(6 + 128 * v)];
        for (int k = 0; k < 6; ++k)
        {
            uint8_t* q = p + 17 * k; const int o = 6 - k;                       // operator 6 first
            for (int i = 0; i < 8; ++i) q[i] = (uint8_t)(10 * o + i);
            q[8] = 39; q[9] = (uint8_t)(o + 20); q[10] = (uint8_t)(o + 30); q[11] = 1 | 2 << 2; q[12] = (uint8_t)(o | (o + 1) << 3); q[13] = 2 | 5 << 2; q[14] = (uint8_t)(90 + o); q[15] = (uint8_t)((o == 2) | (o + 3) << 1); q[16] = (uint8_t)(40 + o);
        }
        uint8_t* q = p + 102; for (int i = 0; i < 8; ++i) q[i] = (uint8_t)(50 + i);
        q[8] = (uint8_t)v; q[9] = 5 | 1 << 3; q[10] = 35; q[11] = 12; q[12] = 7; q[13] = 3; q[14] = 1 | 4 << 1 | 3 << 4; q[15] = 36;
        { char t[24]; std::snprintf(t, sizeof t, "Test %02d   ", v + 1); std::memcpy(q + 16, t, 11); }
    }
    f[4103] = 0xF7;
    return f;
}
static void files()
{
    std::vector<uint8_t> f = testDump();
    const uint8_t head[6] = {0xF0, 0x43, 0, 9, 0x20, 0};
    auto b = readSyx(f);
    check(b.size() == 1 && b[0]->count == 32, "a 32-voice dump is one bank");
    const float* v = b[0]->v[4];
    auto o = [&](int n, int q) { return v[kChan + (n - 1) * kOper + q]; };
    check(v[c_alg] == 5 && v[c_fb] == 5 && v[c_osync] == 1 && v[c_trans] == 12 && v[c_lwave] == 4 && v[c_lsync] == 1 && v[c_lpms] == 3 && v[c_lspeed] == 35 && v[c_pl4] == 57, "the common values");
    check(o(6, p_r1) == 60 && o(1, p_r1) == 10 && o(1, p_l4) == 17 && o(3, p_lev) == 93 && o(3, p_coarse) == 6 && o(2, p_mode) == 1 && o(3, p_mode) == 0 && o(4, p_fine) == 44 && o(3, p_det) == -3 && o(3, p_ams) == 2 && o(3, p_vel) == 5 && o(3, p_lc) == 1 && o(3, p_rc) == 2 && o(5, p_rs) == 5, "the operators, 6 first");
    check(std::string(b[0]->name[4]) == "Test 05", "the name");
    std::vector<uint8_t> two = f; two.insert(two.end(), f.begin(), f.end());
    check(readSyx(two).size() == 2 && readSyx(std::vector<uint8_t>(f.begin() + 6, f.begin() + 6 + 4096)).size() == 1, "two dumps in one file; bare bytes");
    std::vector<uint8_t> junk(9000); uint32_t s = 7; for (auto& x : junk) { s = s * 1664525u + 1013904223u; x = (uint8_t)(s >> 24); }
    std::memcpy(&junk[100], head, 6);
    auto j = readSyx(junk); bool in = true;
    for (auto& k : j) for (int n = 0; n < k->count; ++n) for (int q = 0; q < kPerCh; ++q) { const mpc::Param d = descriptor(kCh0 + q); in = in && k->v[n][q] >= d.min && k->v[n][q] <= d.max; }
    check(j.size() == 1 && in, "a damaged dump stays inside every range");
    check(readSyx({}).empty() && readSyx({0xF0, 0x43}).empty(), "empty and cut files are nothing");
}

// two voice files at once: each channel keeps its own file, bank, voice and sound
static void twoFiles()
{
    auto write = [](const char* path, char tag, int banks) {
        std::vector<uint8_t> f = testDump(), all;
        for (int v = 0; v < 32; ++v) { f[(size_t)(6 + 128 * v + 118)] = (uint8_t)tag; f[(size_t)(6 + 128 * v + 110)] = (uint8_t)(tag == 'X' ? 3 : 20); }
        for (int k = 0; k < banks; ++k) all.insert(all.end(), f.begin(), f.end());
        if (std::FILE* o = std::fopen(path, "wb")) { std::fwrite(all.data(), 1, all.size(), o); std::fclose(o); }
    };
    const std::string X = "build/probe_x.syx", Y = "build/probe_y.syx", Z = "build/probe_z.syx", W = "build/probe_w.syx";
    write(X.c_str(), 'X', 1); write(Y.c_str(), 'Y', 2); write(Z.c_str(), 'Z', 100); write(W.c_str(), 'W', 97);
    auto settle = [](Rig& r) { for (int k = 0; k < 4; ++k) { r.p->testBank(); r.run(0.02); } };
    auto label = [](Rig& r) { std::string t; r.p->formatValue(kbank, r.get(kbank), t); return t; };
    auto name = [](Rig& r, int c) { return r.p->testName(c); };
    auto pickCh = [&](Rig& r, int c) { r.put(kech, (float)c); r.run(0.02); settle(r); };
    for (int first = 0; first < 2; ++first)                 // A then B, and B then A, from either single mode
    {
        Rig r; r.blank(); r.put(kmode, (float)first); settle(r);
        pickCh(r, first); r.p->testOpen(X); settle(r);
        check(name(r, first) == "Xest 01" && r.getMode() == first, "the first file plays alone");
        pickCh(r, 1 - first); r.p->testOpen(Y); settle(r);
        check(name(r, 1 - first) == "Yest 01" && name(r, first) == "Xest 01", "a second file on the other channel leaves the first");
        check(r.get(chan(first, c_alg)) == 4 && r.get(chan(1 - first, c_alg)) == 21, "each with its own settings");
        r.on(60); r.run(0.05); check(r.sounding(0) > 0 && r.sounding(1) > 0, "and both sound (key mode %.0f)", r.getMode());
    }
    Rig r; r.blank(); settle(r);
    r.p->testOpen(X); settle(r); r.put(kvoice, 7); r.run(0.02);
    pickCh(r, 1); r.p->testOpen(Y); settle(r); r.put(kbank, r.get(kbank) + 1); r.run(0.02); settle(r); r.put(kvoice, 9); r.run(0.02);
    check(name(r, 0) == "Xest 07" && name(r, 1) == "Yest 09", "voice 7 of one file, voice 9 of the other");
    pickCh(r, 0); check(label(r) == "probe_x" && r.get(kvoice) == 7, ("A shows its own file and voice: " + label(r)).c_str());
    r.put(kvoice, 8); r.run(0.02); check(name(r, 0) == "Xest 08" && name(r, 1) == "Yest 09", "the next voice on A comes from A's file");
    pickCh(r, 1); check(label(r) == "probe_y 2" && r.get(kvoice) == 9, ("B shows its own: " + label(r)).c_str());
    r.put(kkswap, 1); r.run(0.02); settle(r); check(name(r, 1) == "Xest 08" && label(r) == "probe_x" && r.get(kvoice) == 8, "Swap takes the files along");
    r.put(kkback, 1); r.run(0.02); settle(r); check(name(r, 1) == "Yest 09" && label(r) == "probe_y 2" && r.get(kvoice) == 9, "Go Back too");

    auto carry = [&](Rig& from, Rig& to) {                  // what the MPC does with a song
        std::vector<uint8_t> x; from.p->saveExtraState(x);
        to.p->beforeLoad(); for (int j = 0; j < Count; ++j) to.p->set(j, from.get(j));
        to.p->loadExtraState(x.data(), x.size()); to.p->afterLoad(-1);
    };
    auto both = [&](Rig& q, const char* what) {
        pickCh(q, 0); const bool a = label(q) == "probe_x" && q.get(kvoice) == 8 && name(q, 0) == "Xest 08";
        pickCh(q, 1); const bool b = label(q) == "probe_y 2" && q.get(kvoice) == 9 && name(q, 1) == "Yest 09";
        check(a && b, what);
    };
    Rig s; carry(r, s); s.run(0.02); settle(s); both(s, "a saved song brings both files back");
    Rig s1, s2; carry(r, s1); carry(s1, s2); s2.run(0.02); settle(s2); both(s2, "also when it is saved again at once");
    s2.p->testOpen(Y); settle(s2); pickCh(s2, 0); check(label(s2) == "probe_x" && name(s2, 0) == "Xest 08", "and B can load again without touching A");

    // a full list: 197 banks opened, then one file for each channel
    Rig f; f.blank(); settle(f); f.p->testOpen(Z); settle(f); f.p->testOpen(W); settle(f); f.p->testOpen(X); settle(f); pickCh(f, 1); f.p->testOpen(Y); settle(f);
    pickCh(f, 0); check(label(f) == "probe_x" && f.get(kvoice) == 1, ("a full list keeps A's file: " + label(f)).c_str());
    pickCh(f, 1); check(label(f) == "probe_y 1" && f.get(kvoice) == 1, ("and B's: " + label(f)).c_str());
    f.p->testLook(); settle(f); pickCh(f, 0); check(label(f) == "probe_x", ("also after looking for files again: " + label(f)).c_str());

    // a song from 0.2.4: one file, no second part
    std::vector<uint8_t> x; r.p->saveExtraState(x); x.resize(44); x.push_back(1); x.insert(x.end(), Y.begin(), Y.end());
    Rig o; o.p->beforeLoad(); for (int j = 0; j < Count; ++j) o.p->set(j, r.get(j)); o.p->loadExtraState(x.data(), x.size()); o.p->afterLoad(-1); o.run(0.02); settle(o);
    check(label(o) == "probe_y 2" && name(o, 0) == "Xest 08" && name(o, 1) == "Yest 09", ("a song from 0.2.4 still finds its file: " + label(o)).c_str());
    // a file that is gone: the sounds stay, and the song still names it
    std::remove(X.c_str());
    Rig g; carry(r, g); g.run(0.02); settle(g); check(name(g, 0) == "Xest 08", "a missing file leaves the sound");
    write(X.c_str(), 'X', 1); Rig g2; carry(g, g2); g2.run(0.02); settle(g2); both(g2, "and is found again once it is back");
    for (auto& q : {X, Y, Z, W}) std::remove(q.c_str());
}

// 7 ---- every performance
static void bankCheck(int from)                      // every fourth, so four of these can run side by side
{
    Rig r; int bad = 0, stuck = 0, quiet = 0, hot = 0; double worst = 0;
    for (int n = from; n < 64; n += 4)
    {
        r.prog(n); r.run(0.01); r.clear();
        for (int k : {48, 55, 60, 64}) r.on(k, 100);
        r.run(1.6); for (int k : {48, 55, 60, 64}) r.off(k);
        r.run(0.4);
        const double p = std::max(peak(r.L), peak(r.R)), l = db(rms(r.L));
        if (!finite(r.L) || !finite(r.R)) { ++bad; std::printf("      not finite: %d\n", n); }
        if (l < -33) { ++quiet; std::printf("      quiet: %d %.1f\n", n, l); }
        if (p > 0.97) { ++hot; std::printf("      hot: %d %.2f\n", n, p); }
        worst = std::max(worst, p);
        r.run(26); if (r.sounding()) { ++stuck; std::printf("      still sounding 26 s later: %d\n", n); }
    }
    check(bad == 0, "16 performances give clean numbers"); check(quiet == 0, "none is silent"); check(hot == 0, "none reaches the limiter hard (peak %.2f)", worst); check(stuck == 0, "every voice ends");
}

// 8 ---- anything goes: random settings, notes and hands, all rates and block sizes
static void storm()
{
    uint32_t s = 99; auto rnd = [&] { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) / 16777216.0f; };
    bool ok = true; double top = 0;
    for (double sr : {44100.0, 48000.0, 96000.0})
    {
        Rig r; r.sr = sr; r.prog(3);
        for (int k = 0; k < 500; ++k)
        {
            r.block = 1 + (int)(rnd() * 511);
            for (int q = 0; q < 12; ++q) { const int j = 1 + (int)(rnd() * (kSound - 1)); const mpc::Param& d = r.p->param(j); const float x = d.min + rnd() * (d.max - d.min); r.put(j, d.kind == mpc::Param::Kind::Float ? x : std::round(x)); }
            if (rnd() < 0.05f) r.pick((int)(rnd() * 63.9f));
            for (int q = 0; q < 3; ++q) { if (rnd() < 0.6f) r.on(20 + (int)(rnd() * 88), 1 + (int)(rnd() * 126)); else r.off(20 + (int)(rnd() * 88)); }
            r.raw(0xE0, 0, (int)(rnd() * 127)); r.raw(0xB0, 1 + (int)(rnd() * 5), (int)(rnd() * 127)); r.raw(0xD0, (int)(rnd() * 127), 0);
            if (k % 50 == 0) r.p->testBank();
            r.run(0.02);
        }
        ok = ok && finite(r.L) && finite(r.R); top = std::max(top, std::max(peak(r.L), peak(r.R)));
        r.raw(0xB0, 123, 0); r.put(kfxmix, 0); r.run(0.1);
    }
    check(ok && top <= 1.0001, "a storm of settings, notes and hands: finite, peak %.3f", top);
}

// 9 ---- clicks: notes stolen, algorithms turned, programs picked while a chord sounds
static void clicks()
{
    Rig r; r.blank(); r.put(kvolume, -6); r.run(0.01);
    auto jump = [&](size_t from) { double m = 0; for (size_t i = from + 2; i < r.L.size(); ++i) m = std::max(m, (double)std::fabs(r.L[i] - 2 * r.L[i - 1] + r.L[i - 2])); return m; };
    r.on(45); r.run(0.5); const double base = jump(4410);
    size_t at = r.L.size(); r.put(A(c_alg), 5); r.run(0.05); r.put(A(c_alg), 20); r.run(0.05); r.put(kmode, 2); r.run(0.05);
    check(jump(at) < base + 0.03, "a turned algorithm or mode does not click (%.4f, steady %.4f)", jump(at), base);
    r.blank(); r.put(knotes, 0); r.run(0.01); for (int k = 0; k < 8; ++k) r.on(40 + k); r.run(0.4); at = r.L.size(); r.on(52); r.run(0.1);
    check(jump(at) < 0.08, "a stolen voice does not click (%.4f)", jump(at));
}

// 10 --- cost
static void cost()
{
    for (int q = 0; q < 2; ++q)
    {
        Rig r; r.prog(4); r.put(kquality, (float)q); r.run(0.05); r.clear();
        for (int k = 0; k < 16; ++k) r.on(36 + 3 * k, 110);
        r.run(0.2); r.L.reserve(44100 * 8); r.R.reserve(44100 * 8);
        const auto t0 = std::chrono::steady_clock::now(); r.run(4); const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 4;
        check(t < (q ? 0.12 : 0.07), q ? "Fine 2x, 32 voices, 192 operators: %.2f %% of one core here" : "Classic, 32 voices, 192 operators: %.2f %% of one core here", t * 100);
    }
}

static const std::vector<std::function<void()>> kParts = {tuning, algorithms, envelopes, playing, editing, files, twoFiles, browserReports, [] { bankCheck(0); }, [] { bankCheck(1); }, [] { bankCheck(2); }, [] { bankCheck(3); }, storm, clicks, cost};

static void put32(std::vector<uint8_t>& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(v >> (8 * i))); }
static void wav(const std::string& path, const Rig& r)
{
    std::vector<uint8_t> b; const uint32_t n = (uint32_t)r.L.size() * 4;
    for (char c : std::string("RIFF")) b.push_back((uint8_t)c); put32(b, 36 + n); for (char c : std::string("WAVEfmt ")) b.push_back((uint8_t)c);
    put32(b, 16); put32(b, 1 | 2 << 16); put32(b, 44100); put32(b, 176400); put32(b, 4 | 16 << 16); for (char c : std::string("data")) b.push_back((uint8_t)c); put32(b, n);
    for (size_t i = 0; i < r.L.size(); ++i) for (float x : {r.L[i], r.R[i]}) { const int v = (int)std::lround(std::min(1.f, std::max(-1.f, x)) * 32767); b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
    if (std::FILE* f = std::fopen(path.c_str(), "wb")) { std::fwrite(b.data(), 1, b.size(), f); std::fclose(f); }
}

int main(int argc, char** argv)
{
    const std::string a = argc > 1 ? argv[1] : "";
    if (a == "--parts") { std::printf("%d\n", (int)kParts.size()); return 0; }
    if (a == "--part") { kParts[(size_t)(std::atoi(argv[2]) - 1)](); return fails ? 1 : 0; }
    if (a == "--level")
    {
        for (int n = std::atoi(argv[2]); n < 64; n += std::atoi(argv[3]))
        {
            Rig r; r.prog(n); r.run(0.01); r.clear();
            for (int k : {48, 55, 60, 64}) r.on(k, 100);
            r.run(3);
            double top = 0; for (size_t i = 0; i + 17640 <= r.L.size(); i += 4410) top = std::max(top, std::sqrt(0.5 * (std::pow(rms(r.L, i, i + 17640), 2) + std::pow(rms(r.R, i, i + 17640), 2))));
            const double pk = std::max(peak(r.L), peak(r.R)); double num = 0, den = 0;
            for (double f = 40; f < 16000; f *= 1.06) { const double m = tone(r.L, 6000, 8192, f); num += m * m * f; den += m * m; }
            const double bal = db(rms(r.L) / std::max(1e-9, rms(r.R)));
            Rig h; h.prog(n); h.run(0.01); h.clear(); for (int k : {48, 55, 60, 64}) h.on(k, 127); h.raw(0xD0, 127, 0); h.run(1.5);
            std::printf("%s\t%.2f\t%.3f\t%.3f\t%.0f\t%.1f\n", kPerformances[n].name, db(top), pk, std::max(peak(h.L), peak(h.R)), num / std::max(1e-12, den), bal);
        }
        return 0;
    }
    if (a == "--wav")
    {
        for (int n = std::atoi(argv[3]); n < 64; n += std::atoi(argv[4]))
        {
            Rig r; r.prog(n); r.run(0.01); r.clear();
            for (int k : {36, 48, 55, 60, 64}) { r.on(k, 96); r.run(0.35); }
            r.run(1.4); for (int k : {36, 48, 55, 60, 64}) r.off(k);
            r.run(0.3); r.on(43, 120); r.on(67, 120); r.run(0.9); r.off(43); r.off(67); r.run(1.6);
            char f[300]; std::snprintf(f, sizeof f, "%s/%02d %s.wav", argv[2], n + 1, kPerformances[n].name); wav(f, r);
        }
        return 0;
    }
    if (a == "--dump")                                   // what the page previews show: a program with a chord held (tools/make_skin.py)
    {
        Rig r; r.prog(std::atoi(argv[2])); r.run(0.05); r.p->testAwake(); r.p->testLook();
        for (int k : {43, 55, 60, 64}) r.on(k, 100);
        r.run(0.6); r.p->testBank(); r.run(0.05);
        for (int i = 0; i < Count; ++i) std::printf("%.6f\t%s\n", (double)r.p->getNormalised(i), r.p->displayText(i).c_str());
        return 0;
    }
    for (auto& p : kParts) p();
    return fails ? 1 : 0;
}
