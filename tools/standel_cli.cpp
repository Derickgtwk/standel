// Offline test / render tool for the Standel 25L15 DSP core.
//
//   standel_cli dc                         DC operating point vs. schematic
//   standel_cli ac [opts]                  440 Hz @ 1.8 Vrms (schematic test) AC voltages
//   standel_cli fr [opts] > fr.csv         small-signal frequency response
//   standel_cli sweep-tone > tone.csv      response for bass/treble settings
//   standel_cli thd [opts]                 harmonics vs input level
//   standel_cli bench [opts]               CPU benchmark
//   standel_cli render in.wav out.wav [opts]
//
// opts: --vol1 x --vol2 x --bass x --treble x (0..10) --input 1|2|both
//       --fs rate --noshunt --nocab --vin volts --level dB
#include "../core/StandelAmp.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <ctime>

using namespace standel;
static constexpr double kPi = 3.14159265358979323846;

struct Opts
{
    AmpParams p;
    double fs = 96000.0;
    double vin = 1.8;  // Vrms
    double freq = 440.0;
    double levelDb = 0;
    int probe = -1;
    std::vector<std::string> pos;
    TubeCal cal = TubeCal::calibrated();
};

static Opts parse (int argc, char** argv)
{
    Opts o;
    o.p.volume1 = 1.0; o.p.volume2 = 1.0; o.p.bass = 0.5; o.p.treble = 0.5;
    for (int i = 2; i < argc; ++i)
    {
        std::string a = argv[i];
        auto next = [&] { return std::string (argv[++i]); };
        if (a == "--vol1") o.p.volume1 = std::stod (next()) / 10.0;
        else if (a == "--vol2") o.p.volume2 = std::stod (next()) / 10.0;
        else if (a == "--bass") o.p.bass = std::stod (next()) / 10.0;
        else if (a == "--treble") o.p.treble = std::stod (next()) / 10.0;
        else if (a == "--input") { auto v = next(); o.p.input = v == "1" ? 0 : v == "2" ? 1 : 2; }
        else if (a == "--fs") o.fs = std::stod (next());
        else if (a == "--contour") o.p.contour = std::stod (next()) / 10.0;
        else if (a == "--hicut") o.p.hiCut = std::stod (next()) / 10.0;
        else if (a == "--nocab") o.p.cabinet = false;
        else if (a == "--cab") o.p.cabinet = true;
        else if (a == "--d130") o.p.d130Load = true;
        else if (a == "--vin") o.vin = std::stod (next());
        else if (a == "--freq") o.freq = std::stod (next());
        else if (a == "--level") o.levelDb = std::stod (next());
        else if (a == "--probe") o.probe = std::stoi (next());
        else if (a == "--cal") { auto v = next(); size_t q = 0; for (int k = 0; k < 8; ++k) { size_t e; double d = std::stod (v.substr (q), &e); if (k < 7) o.cal.s[k] = d; else o.cal.rDecouple = d; q += e + 1; } }
        else o.pos.push_back (a);
    }
    return o;
}

static void cmdDC (Opts& o)
{
    StandelAmp amp (o.cal); amp.setProbesEnabled (true);
    amp.setParams (o.p);
    amp.prepare (o.fs);
    struct Row { StandelAmp::Probe p; double meas; };
    // Values printed on the Bob Crooks v.08 schematic
    const Row rows[] = {
        { StandelAmp::pV1aPlate, 210 }, { StandelAmp::pV1bPlate, 150 },
        { StandelAmp::pV2aPlate, 205 }, { StandelAmp::pV2Cathode, NAN },
        { StandelAmp::pV3aPlate, 157 }, { StandelAmp::pV3bPlate, 283 },
        { StandelAmp::pV3bCathOut, NAN }, { StandelAmp::pK807, NAN },
        { StandelAmp::pPlateA, 455 }, { StandelAmp::pPlateB, 455 },
        { StandelAmp::pRailB, 480 }, { StandelAmp::pRailD, 471 }, { StandelAmp::pRailE, 377 },
        { StandelAmp::pRail288, 288 }, { StandelAmp::pRailF, 319 }, { StandelAmp::pRailH, 295 },
        { StandelAmp::pIB, NAN }, { StandelAmp::pID, NAN },
    };
    std::printf ("%-28s %10s %10s\n", "node", "model", "schematic");
    for (auto& r : rows)
    {
        const bool cur = r.p == StandelAmp::pIB || r.p == StandelAmp::pID;
        std::printf ("%-28s %10.2f %10s%s\n", StandelAmp::probeName (r.p),
                     cur ? amp.probe (r.p) * 1000.0 : amp.probe (r.p),
                     std::isnan (r.meas) ? "-" : std::to_string ((int) r.meas).c_str(), cur ? "  (mA)" : "");
    }
    std::printf ("807 plate-cathode: %.1f V (schematic note: ~350)\n", amp.probe (StandelAmp::pPlateA) - amp.probe (StandelAmp::pK807));
}

static void cmdAC (Opts& o)
{
    StandelAmp amp (o.cal); amp.setProbesEnabled (true);
    o.p.inputVoltsFS = 1.0; // input samples are volts
    amp.setParams (o.p);
    amp.prepare (o.fs);
    const int N = (int) (o.fs * 1.5), M0 = (int) (o.fs * 1.0);
    std::vector<double> sum (StandelAmp::numProbes, 0.0), mean (StandelAmp::numProbes, 0.0);
    std::vector<std::vector<double>> hist (StandelAmp::numProbes);
    for (int n = 0; n < N; ++n)
    {
        const double x = o.vin * std::sqrt (2.0) * std::sin (2 * kPi * o.freq * n / o.fs);
        amp.process (x);
        if (n >= M0)
            for (int k = 0; k < StandelAmp::numProbes; ++k) hist[(size_t) k].push_back (amp.probe ((StandelAmp::Probe) k));
    }
    struct Row { StandelAmp::Probe p; double meas; };
    const Row rows[] = {
        { StandelAmp::pV1aPlate, 55 }, { StandelAmp::pCh1Mid, 18 }, { StandelAmp::pMixNode, 8 },
        { StandelAmp::pV1bPlate, 53 }, { StandelAmp::pCh2Top, 32 }, { StandelAmp::pV2aGrid, NAN },
        { StandelAmp::pV2aPlate, 75 }, { StandelAmp::pV3aGrid, 1.6 }, { StandelAmp::pV2bGrid, 1.5 },
        { StandelAmp::pV3aPlate, 2 }, { StandelAmp::pV3bPlate, 28 }, { StandelAmp::pV3bCathOut, 28 },
        { StandelAmp::pV807GridA, 28 }, { StandelAmp::pV807GridB, 28 }, { StandelAmp::pSpeaker, NAN },
        { StandelAmp::pRailB, NAN }, { StandelAmp::pK807, NAN },
    };
    std::printf ("440 Hz, %.2f Vrms in, input=%d vol1=%.1f vol2=%.1f bass=%.1f treble=%.1f\n",
                 o.vin, o.p.input, o.p.volume1 * 10, o.p.volume2 * 10, o.p.bass * 10, o.p.treble * 10);
    std::printf ("%-28s %10s %10s %10s\n", "node", "AC rms", "schematic", "DC mean");
    for (auto& r : rows)
    {
        auto& h = hist[(size_t) r.p];
        double m = 0; for (double v : h) m += v; m /= (double) h.size();
        double q = 0; for (double v : h) q += (v - m) * (v - m); q = std::sqrt (q / (double) h.size());
        char meas[32]; if (std::isnan (r.meas)) std::snprintf (meas, 32, "-"); else std::snprintf (meas, 32, "%.1f", r.meas);
        std::printf ("%-28s %10.2f %10s %10.1f\n", StandelAmp::probeName (r.p), q, meas, m);
    }
    const double pk = hist[(size_t) StandelAmp::pSpeaker].empty() ? 0 : 0;
    (void) pk;
    double q = 0; for (double v : hist[(size_t) StandelAmp::pSpeaker]) q += v * v;
    q = std::sqrt (q / (double) hist[(size_t) StandelAmp::pSpeaker].size());
    std::printf ("Power into 8R nominal: %.1f W\n", q * q / 8.0);
    std::printf ("Newton iterations/sample: %.2f, failures: %lld\n",
                 (double) amp.newtonIterations() / N, amp.newtonFailures());
    for (int b = 0; b < StandelAmp::numBlocks; ++b)
        std::printf ("  %-8s it/sample %.2f fail %lld\n", amp.block (b)->getName().c_str(),
                     (double) amp.block (b)->totalIterations / N, amp.block (b)->nonConverged);
}

// Amplitude at frequency f by least-squares fit of a*sin + b*cos + c
// (robust to non-integer numbers of periods and DC offsets)
static double tone (const std::vector<double>& x, double f, double fs)
{
    double S[3][3] = {}, r[3] = {};
    for (size_t n = 0; n < x.size(); ++n)
    {
        const double w = 2 * kPi * f * (double) n / fs;
        const double b[3] = { std::sin (w), std::cos (w), 1.0 };
        for (int i = 0; i < 3; ++i) { r[i] += b[i] * x[n]; for (int j = 0; j < 3; ++j) S[i][j] += b[i] * b[j]; }
    }
    // solve 3x3 (Cramer)
    auto det = [] (double m[3][3]) { return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]); };
    const double d = det (S);
    double sol[2];
    for (int k = 0; k < 2; ++k)
    {
        double M[3][3];
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) M[i][j] = j == k ? r[i] : S[i][j];
        sol[k] = det (M) / d;
    }
    return std::sqrt (sol[0] * sol[0] + sol[1] * sol[1]);
}

static std::vector<double> measureFR (Opts& o, const std::vector<double>& freqs, bool speakerOut, double vin)
{
    std::vector<double> res;
    StandelAmp amp (o.cal); amp.setProbesEnabled (true);
    o.p.inputVoltsFS = 1.0;
    amp.setParams (o.p);
    amp.prepare (o.fs);
    for (int k = 0; k < 2000; ++k) amp.process (0);
    for (double f : freqs)
    {
        const int per = (int) std::ceil (std::max (0.05, 8.0 / f) * o.fs);
        std::vector<double> y;
        const int settle = (int) (std::max (0.15, 30.0 / f) * o.fs);
        for (int n = 0; n < settle + per; ++n)
        {
            const double x = vin * std::sin (2 * kPi * f * n / o.fs);
            double out = amp.process (x);
            if (speakerOut) out = amp.probe (o.probe >= 0 ? (StandelAmp::Probe) o.probe : StandelAmp::pSpeaker);
            if (n >= settle) y.push_back (out);
        }
        // integer number of periods
        const size_t nper = (size_t) (std::floor ((double) y.size() * f / o.fs) * o.fs / f);
        y.resize (std::max<size_t> (nper, 16));
        res.push_back (tone (y, f, o.fs) / vin);
    }
    return res;
}

static std::vector<double> logFreqs (int n = 31)
{
    std::vector<double> f;
    for (int k = 0; k < n; ++k) f.push_back (30.0 * std::pow (15000.0 / 30.0, (double) k / (n - 1)));
    return f;
}

static void cmdFR (Opts& o)
{
    auto fr = logFreqs();
    auto spk = measureFR (o, fr, true, 0.01);
    o.p.cabinet = true;
    auto cab = measureFR (o, fr, false, 0.01);
    std::printf ("freq,speaker_dB,acoustic_dB\n");
    for (size_t k = 0; k < fr.size(); ++k)
        std::printf ("%.1f,%.2f,%.2f\n", fr[k], 20 * std::log10 (spk[k]), 20 * std::log10 (cab[k]));
}

static void cmdSweepTone (Opts& o)
{
    auto fr = logFreqs();
    std::printf ("freq");
    const double settings[] = { 0, 5, 10 };
    for (double b : settings) for (double t : settings) std::printf (",B%.0f_T%.0f", b, t);
    std::printf ("\n");
    std::vector<std::vector<double>> cols;
    for (double b : settings) for (double t : settings)
    {
        Opts q = o; q.p.bass = b / 10; q.p.treble = t / 10;
        cols.push_back (measureFR (q, fr, true, 0.005));
    }
    for (size_t k = 0; k < fr.size(); ++k)
    {
        std::printf ("%.1f", fr[k]);
        for (auto& c : cols) std::printf (",%.2f", 20 * std::log10 (c[k]));
        std::printf ("\n");
    }
}

static void cmdTHD (Opts& o)
{
    std::printf ("vin_peak,out_rms_speaker,watts,h2_dB,h3_dB,h4_dB,h5_dB,thd_pct\n");
    for (double vin : { 0.01, 0.03, 0.1, 0.2, 0.3, 0.5, 1.0, 2.0 })
    {
        StandelAmp amp (o.cal); amp.setProbesEnabled (true); AmpParams p = o.p; p.inputVoltsFS = 1.0; amp.setParams (p); amp.prepare (o.fs);
        const int N = (int) (o.fs * 0.6), M0 = (int) (o.fs * 0.4);
        std::vector<double> y;
        const double f = 220.0;
        for (int n = 0; n < N; ++n)
        {
            amp.process (vin * std::sin (2 * kPi * f * n / o.fs));
            if (n >= M0) y.push_back (amp.probe (StandelAmp::pSpeaker));
        }
        const size_t nper = (size_t) (std::floor ((double) y.size() * f / o.fs) * o.fs / f);
        y.resize (nper);
        double h[6]; for (int k = 1; k <= 5; ++k) h[k] = tone (y, f * k, o.fs);
        double thd = std::sqrt (h[2] * h[2] + h[3] * h[3] + h[4] * h[4] + h[5] * h[5]) / h[1];
        const double rms = h[1] / std::sqrt (2.0);
        std::printf ("%.3f,%.2f,%.2f,%.1f,%.1f,%.1f,%.1f,%.2f\n", vin, rms, rms * rms / 8.0,
                     20 * std::log10 (h[2] / h[1]), 20 * std::log10 (h[3] / h[1]),
                     20 * std::log10 (h[4] / h[1]), 20 * std::log10 (h[5] / h[1]), thd * 100);
    }
}

static void cmdBench (Opts& o)
{
    StandelAmp amp (o.cal); amp.setParams (o.p); amp.prepare (o.fs);
    const int N = (int) o.fs * 5;
    double acc = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (int n = 0; n < N; ++n)
        acc += amp.process (0.3 * std::sin (2 * kPi * 196.0 * n / o.fs) * (1.0 + 0.5 * std::sin (n * 1e-4)));
    auto t1 = std::chrono::steady_clock::now();
    const double sec = std::chrono::duration<double> (t1 - t0).count();
    std::printf ("fs=%.0f: %.3f s for 5 s audio -> %.1f%% of one core (checksum %g)\n", o.fs, sec, sec / 5.0 * 100.0, acc);
    std::printf ("Newton iterations/sample: %.2f, failures: %lld\n", (double) amp.newtonIterations() / N, amp.newtonFailures());
}

static bool readWav (const std::string& path, std::vector<double>& x, double& fs);
static bool readWavDecl (const std::string& p, std::vector<double>& x, double& fs) { return readWav (p, x, fs); }

// Thread CPU time where available (less noisy than wall clock), else wall clock.
static double threadSeconds()
{
#if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec ts;
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts);
    return (double) ts.tv_sec + 1e-9 * (double) ts.tv_nsec;
#else
    return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

// Per-block timing (like a host): 256-sample blocks, plucked/hot signal, knob automation.
static void cmdSpikes (Opts& o)
{
    std::vector<double> x; double fsIn = 48000;
    if (o.pos.empty() || ! readWavDecl (o.pos[0], x, fsIn))
    { std::fprintf (stderr, "spikes di.wav [--fs rate]\n"); return; }
    StandelAmp amp (o.cal); amp.setParams (o.p); amp.prepare (o.fs);
    const int bs = 256;
    const double g = std::pow (10.0, o.levelDb / 20.0);
    std::vector<double> t;
    const double budget = bs / o.fs;
    for (size_t b = 0; b + bs <= x.size(); b += bs)
    {
        // automate a knob in the middle third
        if (! std::getenv ("NOAUTO") && b > x.size() / 3 && b < 2 * x.size() / 3)
        {
            AmpParams p = o.p; p.treble = 0.5 + 0.5 * std::sin ((double) b * 1e-4); p.volume1 = 0.5 + 0.3 * std::sin ((double) b * 7e-5);
            amp.setParams (p);
        }
        const double t0 = threadSeconds();
        for (int i = 0; i < bs; ++i) amp.process (x[b + (size_t) i] * g);
        t.push_back ((threadSeconds() - t0) / budget * 100.0);
    }
    std::vector<double> s = t; std::sort (s.begin(), s.end());
    double mean = 0; for (double v : t) mean += v; mean /= (double) t.size();
    std::printf ("fs=%.0f blocks=%zu  mean %.1f%%  p99 %.1f%%  max %.1f%%  (newton failures %lld)\n", o.fs, t.size(), mean,
                 s[(size_t) (0.99 * (double) s.size())], s.back(), amp.newtonFailures());
    for (int k = 0; k < StandelAmp::numBlocks; ++k)
    {
        std::printf ("  %-7s", amp.block (k)->getName().c_str());
        for (int q = 0; q < 16; ++q) std::printf (" %lld", amp.block (k)->hist[q]);
        std::printf ("\n");
    }
}

// ---- minimal WAV I/O (PCM16/24/32, float32), mono mixdown -------------------
static bool readWav (const std::string& path, std::vector<double>& x, double& fs)
{
    std::ifstream f (path, std::ios::binary);
    if (! f) return false;
    std::vector<char> d ((std::istreambuf_iterator<char> (f)), {});
    if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4) || std::memcmp (d.data() + 8, "WAVE", 4)) return false;
    size_t pos = 12; int ch = 1, bits = 16, fmt = 1;
    while (pos + 8 <= d.size())
    {
        uint32_t len; std::memcpy (&len, d.data() + pos + 4, 4);
        const char* id = d.data() + pos;
        if (! std::memcmp (id, "fmt ", 4))
        {
            uint16_t f16; std::memcpy (&f16, d.data() + pos + 8, 2); fmt = f16;
            std::memcpy (&f16, d.data() + pos + 10, 2); ch = f16;
            uint32_t sr; std::memcpy (&sr, d.data() + pos + 12, 4); fs = sr;
            std::memcpy (&f16, d.data() + pos + 22, 2); bits = f16;
            if (fmt == 0xFFFE) { std::memcpy (&f16, d.data() + pos + 32, 2); fmt = f16; }
        }
        else if (! std::memcmp (id, "data", 4))
        {
            const int bps = bits / 8;
            const size_t frames = std::min<size_t> (len, d.size() - pos - 8) / (size_t) (bps * ch);
            const unsigned char* q = (const unsigned char*) d.data() + pos + 8;
            x.resize (frames);
            for (size_t n = 0; n < frames; ++n)
            {
                double acc = 0;
                for (int c = 0; c < ch; ++c, q += bps)
                {
                    double v = 0;
                    if (fmt == 3 && bits == 32) { float fl; std::memcpy (&fl, q, 4); v = fl; }
                    else if (bits == 16) v = (int16_t) (q[0] | q[1] << 8) / 32768.0;
                    else if (bits == 24) v = (int32_t) ((q[0] << 8) | (q[1] << 16) | (q[2] << 24)) / 2147483648.0;
                    else if (bits == 32) { int32_t i; std::memcpy (&i, q, 4); v = i / 2147483648.0; }
                    acc += v;
                }
                x[n] = acc / ch;
            }
            return true;
        }
        pos += 8 + len + (len & 1);
    }
    return false;
}

static void writeWav (const std::string& path, const std::vector<double>& x, int fs)
{
    std::ofstream f (path, std::ios::binary);
    auto w32 = [&] (uint32_t v) { f.write ((const char*) &v, 4); };
    auto w16 = [&] (uint16_t v) { f.write ((const char*) &v, 2); };
    f.write ("RIFF", 4); w32 (36 + (uint32_t) x.size() * 4); f.write ("WAVE", 4);
    f.write ("fmt ", 4); w32 (16); w16 (3); w16 (1); w32 ((uint32_t) fs); w32 ((uint32_t) fs * 4); w16 (4); w16 (32);
    f.write ("data", 4); w32 ((uint32_t) x.size() * 4);
    for (double v : x) { float fl = (float) v; f.write ((const char*) &fl, 4); }
}

// Simple 4x oversampling by linear-phase windowed-sinc FIR (offline only)
static std::vector<double> resample (const std::vector<double>& x, int up, int down)
{
    const int R = std::max (up, down), taps = 32 * R + 1;
    std::vector<double> h ((size_t) taps);
    const double fc = 0.5 / R * 0.9;
    for (int k = 0; k < taps; ++k)
    {
        const double t = k - (taps - 1) / 2.0;
        const double s = t == 0 ? 2 * fc : std::sin (2 * kPi * fc * t) / (kPi * t);
        const double w = 0.42 - 0.5 * std::cos (2 * kPi * k / (taps - 1)) + 0.08 * std::cos (4 * kPi * k / (taps - 1));
        h[(size_t) k] = s * w * up;
    }
    const size_t nOut = x.size() * (size_t) up / (size_t) down;
    std::vector<double> y (nOut, 0.0);
    for (size_t m = 0; m < nOut; ++m)
    {
        const long long center = (long long) m * down; // index in upsampled domain
        double acc = 0;
        for (int k = 0; k < taps; ++k)
        {
            const long long j = center - k + (taps - 1) / 2;
            if (j < 0 || j % up) continue;
            const long long n = j / up;
            if (n >= (long long) x.size()) continue;
            acc += h[(size_t) k] * x[(size_t) n];
        }
        y[m] = acc;
    }
    return y;
}

static int cmdRender (Opts& o)
{
    if (o.pos.size() < 2) { std::fprintf (stderr, "render in.wav out.wav\n"); return 1; }
    std::vector<double> x; double fsIn = 48000;
    if (! readWav (o.pos[0], x, fsIn)) { std::fprintf (stderr, "cannot read %s\n", o.pos[0].c_str()); return 1; }
    const int os = fsIn >= 88200 ? 2 : 4;
    auto up = resample (x, os, 1);
    const double g = std::pow (10.0, o.levelDb / 20.0);
    StandelAmp amp (o.cal); amp.setParams (o.p); amp.prepare (fsIn * os);
    for (auto& v : up) v = amp.process (v * g);
    auto y = resample (up, 1, os);
    writeWav (o.pos[1], y, (int) fsIn);
    std::printf ("rendered %zu samples, newton failures %lld\n", y.size(), amp.newtonFailures());
    for (int b = 0; b < StandelAmp::numBlocks; ++b)
        if (amp.block (b)->nonConverged)
            std::printf ("  %s: %lld failures, %.2f it/sample\n", amp.block (b)->getName().c_str(),
                         amp.block (b)->nonConverged, (double) amp.block (b)->totalIterations / (double) up.size());
    return 0;
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::fprintf (stderr, "usage: standel_cli dc|ac|fr|sweep-tone|thd|bench|render ...\n"); return 1; }
    Opts o = parse (argc, argv);
    std::string cmd = argv[1];
    if (cmd == "dc") cmdDC (o);
    else if (cmd == "ac") cmdAC (o);
    else if (cmd == "fr") cmdFR (o);
    else if (cmd == "sweep-tone") cmdSweepTone (o);
    else if (cmd == "thd") cmdTHD (o);
    else if (cmd == "bench") cmdBench (o);
    else if (cmd == "render") return cmdRender (o);
    else if (cmd == "spikes") cmdSpikes (o);
    else { std::fprintf (stderr, "unknown command\n"); return 1; }
    return 0;
}
