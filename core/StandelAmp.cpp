#include "StandelAmp.h"
#include "Tubes.h"

#include <algorithm>
#include <cmath>

namespace standel {

static constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------- Biquad (RBJ)
void Biquad::setPeak (double fs, double f, double q, double dB)
{
    const double A = std::pow (10.0, dB / 40.0), w = 2 * kPi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
    const double a0 = 1 + al / A;
    b0 = (1 + al * A) / a0; b1 = -2 * c / a0; b2 = (1 - al * A) / a0; a1 = -2 * c / a0; a2 = (1 - al / A) / a0;
}
void Biquad::setLowpass (double fs, double f, double q)
{
    const double w = 2 * kPi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
    b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
}
void Biquad::setHighpass (double fs, double f, double q)
{
    const double w = 2 * kPi * f / fs, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
    b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
}
void Biquad::setLowpass1 (double fs, double f)
{
    const double k = std::tan (kPi * f / fs);
    b0 = k / (1 + k); b1 = b0; b2 = 0; a1 = (k - 1) / (k + 1); a2 = 0;
}
void Biquad::setHighpass1 (double fs, double f)
{
    const double k = std::tan (kPi * f / fs);
    b0 = 1 / (1 + k); b1 = -b0; b2 = 0; a1 = (k - 1) / (k + 1); a2 = 0;
}

// ---------------------------------------------------------------- helpers
static double audioTaper (double x)
{
    x = std::clamp (x, 0.0, 1.0);
    return (std::pow (100.0, x) - 1.0) / 99.0;
}

// Block I/O indices -----------------------------------------------------------
// Outputs are ordered "needed by the simulation" first, then probes.
namespace io {
// pre: V1 + channel networks + volume
enum { preIn1, preIn2, preH, preK2 };
enum { preW1, preIH, nPre, preP1a = nPre, preP1b, preM, preY, preZ };
// tone: V2a/V2b/V3a feedback loop
enum { toneG2a, toneF, tone288 };
enum { toneP3a, toneK2, toneIF, toneI288, nTone, toneP2a = nTone, toneG3a, toneG2b };
// pi: V3b cathodyne + 807 grid circuits
enum { piP3a, piE, piK807, piPT, piPB };
enum { piGA, piGB, piIE, nPi, piP3b = nPi, piJ3 };
// power: 807 pair, OT, speaker
enum { pwrGA, pwrGB, pwrB, pwrD };
enum { pwrMot, pwrSP, pwrK, pwrPT, pwrPB, pwrIB, pwrID, nPwr, pwrPA = nPwr, pwrPBb };
// supply
enum { psuVS, psuIB, psuID, psuIE, psuI288, psuIF, psuIH };
enum { psuB, psuD, psuE, psu288, psuF, psuH };
}

// Measured / nominal values from the schematic
static constexpr double kRailB = 480, kRailD = 471, kRailE = 377, kRail288 = 288, kRailF = 319, kRailH = 295;

TubeCal TubeCal::calibrated()
{
    // Moderate perveance scaling (tubes within normal production spread) plus
    // the D->E decoupling value that reproduces the measured preamp rails
    // (+377 / +288 V). See docs/MODELO.md.
    TubeCal c;
    const double s[7] = { 1.15, 1.5, 1.5, 1.45, 1.5, 1.5, 1.0 };
    for (int k = 0; k < 7; ++k) c.s[k] = s[k];
    c.rDecouple = 5.45e3;
    return c;
}

static TriodeParams scaled (TriodeParams t, double s) { t.kg1 /= s; return t; }

StandelAmp::StandelAmp (const TubeCal& c) : cal (c) { build(); }
StandelAmp::~StandelAmp() = default;

const Circuit* StandelAmp::block (int k) const
{
    switch (k) { case 0: return pre.get(); case 1: return tone.get(); case 2: return pi.get(); case 3: return pwr.get(); default: return psu.get(); }
}

void StandelAmp::setProbesEnabled (bool on)
{
    probesOn = on;
    pre->setActiveOutputs (on ? -1 : io::nPre);
    tone->setActiveOutputs (on ? -1 : io::nTone);
    pi->setActiveOutputs (on ? -1 : io::nPi);
    pwr->setActiveOutputs (on ? -1 : io::nPwr);
}

void StandelAmp::build()
{
    using std::make_unique;
    // ============================================================ Block 1: input stage + mixer
    pre = make_unique<Circuit> ("pre");
    {
        Circuit& c = *pre;
        const int in1 = c.node ("in1"), in2 = c.node ("in2"), H = c.node ("H"), K2 = c.node ("K2");
        const int g1a = c.node ("g1a"), g1b = c.node ("g1b"), k1 = c.node ("k1");
        const int p1a = c.node ("p1a"), p1b = c.node ("p1b");
        const int X = c.node ("X"), M = c.node ("M"), Msh = c.node ("Msh"), Y = c.node ("Y"), Hc = c.node ("Hc");
        const int Z = c.node ("Z"), W2 = c.node ("W2"), W1 = c.node ("W1");

        c.V (in1, 0); c.V (in2, 0); c.V (H, 0); c.V (K2, 0);
        // inputs: .01 coupling, 2M / 470k grid leaks
        c.C (in1, g1a, 0.01e-6); c.R (g1a, 0, 2.0e6);
        c.C (in2, g1b, 0.01e-6); c.R (g1b, 0, 470e3);
        // shared cathode 620R || 50uF
        c.R (k1, 0, 620.0); c.C (k1, 0, 50e-6);
        // plate loads
        c.R (H, p1a, 100e3); c.R (H, p1b, 100e3);
        c.add (make_unique<Triode> (scaled (k12AX7, cal.s[0])), { { g1a, k1 }, { p1a, k1 } }, { { p1a, k1 }, { g1a, k1 } });
        c.add (make_unique<Triode> (scaled (k12AX7, cal.s[1])), { { g1b, k1 }, { p1b, k1 } }, { { p1b, k1 }, { g1b, k1 } });
        // channel 1 network
        c.C (p1a, X, 0.02e-6);
        c.R (X, M, 220e3); c.R (M, Y, 220e3); c.C (X, Y, 0.001e-6);
        // Contour (mid cut): .0047 + 250k rheostat from the 220k/220k midpoint to ground.
        // (Bob Crooks v.08 draws a fixed 22k + .005 here with a switch; the redrawn
        // schematic with the Contour/Hi-Cut controls makes it a 250k pot. Contour ~7
        // reproduces the fixed v.08 network.)
        hShunt = c.Rvar (M, Msh, 125e3); c.C (Msh, 0, 0.0047e-6);
        // Hi Cut: 1M rheostat + .001 from the Volume top to ground
        hHiCut = c.Rvar (Y, Hc, 1e6); c.C (Hc, 0, 0.001e-6);
        // Volume (1M) -> V2a grid
        hVol1Top = c.Rvar (Y, W1, 500e3); hVol1Bot = c.Rvar (W1, 0, 500e3);
        // channel 2: .02 into the wiper of a 1M pot, 100k to the mixer node
        c.C (p1b, W2, 0.02e-6);
        hVol2Top = c.Rvar (Z, W2, 500e3); hVol2Bot = c.Rvar (W2, 0, 500e3);
        c.R (Y, Z, 100e3);
        // V2a input capacitance (Cgk + Miller Cgp; V2a grid-to-plate gain is low inside the tone loop) and grid current into V2a cathode
        c.add (make_unique<ChildDiode> (k12AT7.gridK, 0.0, 0.08), { { W1, K2 } }, { { W1, K2 } });

        c.outV (W1); c.outI (io::preH);
        c.outV (p1a); c.outV (p1b); c.outV (M); c.outV (Y); c.outV (Z);
    }

    // ============================================================ Block 2: V2a/V2b feedback tone loop + V3a
    tone = make_unique<Circuit> ("tone");
    {
        Circuit& c = *tone;
        const int G2a = c.node ("G2a"), F = c.node ("F"), R288 = c.node ("R288");
        const int K2 = c.node ("K2"), P2a = c.node ("P2a"), G2b = c.node ("G2b");
        const int G3a = c.node ("G3a"), P3a = c.node ("P3a"), K3a = c.node ("K3a");
        const int T1 = c.node ("T1"), T2 = c.node ("T2"), T3 = c.node ("T3"), TW = c.node ("TW");

        c.V (G2a, 0); c.V (F, 0); c.V (R288, 0);

        // 12AT7: V2a gain stage, V2b cathode follower (plate straight to +288), shared 390R
        c.R (K2, 0, 390.0);
        c.R (F, P2a, 47e3);
        c.add (make_unique<Triode> (scaled (k12AT7, cal.s[2]), false), { { G2a, K2 }, { P2a, K2 } }, { { P2a, K2 } });
        c.add (make_unique<Triode> (scaled (k12AT7, cal.s[3])), { { G2b, K2 }, { R288, K2 } }, { { R288, K2 }, { G2b, K2 } });
        // V2a -> .022 -> V3a grid (470k)
        c.C (P2a, G3a, 0.022e-6); c.R (G3a, 0, 470e3);
        // 12AU7 V3a: 47k from +288, 2.7k unbypassed cathode
        c.R (R288, P3a, 47e3); c.R (K3a, 0, 2.7e3);
        c.add (make_unique<Triode> (scaled (k12AU7, cal.s[4])), { { G3a, K3a }, { P3a, K3a } }, { { P3a, K3a }, { G3a, K3a } });
        // Tone feedback network: .05 -> 270k -> (Bass 1M || .001) -> V2b grid;
        // V2b grid -> 4.7k -> Treble 50k (wiper .01 to ground) -> ground
        c.C (P3a, T1, 0.05e-6); c.R (T1, T2, 270e3);
        hBass = c.Rvar (T2, G2b, 500e3); c.C (T2, G2b, 0.001e-6);
        c.R (G2b, T3, 4.7e3);
        hTrebTop = c.Rvar (T3, TW, 25e3); hTrebBot = c.Rvar (TW, 0, 25e3);
        c.C (TW, 0, 0.01e-6);
        // load of the phase-inverter input (.05 into a bootstrapped grid) ~ negligible

        c.outV (P3a); c.outV (K2); c.outI (io::toneF); c.outI (io::tone288);
        c.outV (P2a); c.outV (G3a); c.outV (G2b);
    }

    // ============================================================ Block 3: cathodyne + 807 grid circuits
    pi = make_unique<Circuit> ("pi");
    {
        Circuit& c = *pi;
        const int P3a = c.node ("P3a"), E = c.node ("E"), K807 = c.node ("K807"), PT = c.node ("PT"), PB = c.node ("PB");
        const int G3b = c.node ("G3b"), P3b = c.node ("P3b"), K3b = c.node ("K3b"), J3 = c.node ("J3");
        const int CA = c.node ("CA"), CB = c.node ("CB"), GA = c.node ("GA"), GB = c.node ("GB");
        c.V (P3a, 0); c.V (E, 0); c.V (K807, 0); c.V (PT, 0); c.V (PB, 0);
        // V3b split-load phase inverter: 20k plate (from E), 2.2k + 20k cathode,
        // 470k grid leak bootstrapped to the 2.2k/20k junction
        c.C (P3a, G3b, 0.05e-6); c.R (G3b, J3, 470e3);
        c.R (E, P3b, 20e3); c.R (K3b, J3, 2.2e3); c.R (J3, 0, 20e3);
        c.add (make_unique<Triode> (scaled (k12AU7, cal.s[5])), { { G3b, K3b }, { P3b, K3b } }, { { P3b, K3b }, { G3b, K3b } });
        // .1uF couplings, 100k grid leaks to the bias network, 47k grid stoppers
        c.C (P3b, CA, 0.1e-6); c.R (CA, PT, 100e3); c.R (CA, GA, 47e3);
        c.C (J3, CB, 0.1e-6);  c.R (CB, PB, 100e3); c.R (CB, GB, 47e3);
        // 807 control-grid current
        c.add (make_unique<ChildDiode> (2.5e-3, 0.0, 0.1), { { GA, K807 } }, { { GA, K807 } });
        c.add (make_unique<ChildDiode> (2.5e-3, 0.0, 0.1), { { GB, K807 } }, { { GB, K807 } });

        c.outV (GA); c.outV (GB); c.outI (io::piE);
        c.outV (P3b); c.outV (J3);
    }

    // ============================================================ Block 4: 807 push-pull, OT, speaker
    pwr = make_unique<Circuit> ("power");
    {
        Circuit& c = *pwr;
        const int GA = c.node ("GA"), GB = c.node ("GB"), B = c.node ("B"), D = c.node ("D");
        const int K = c.node ("K"), Jb = c.node ("Jb"), PT = c.node ("PT"), PB = c.node ("PB");
        const int SA = c.node ("SA"), SB = c.node ("SB"), PA = c.node ("PA"), PBp = c.node ("PBp");
        const int WA = c.node ("WA"), WB = c.node ("WB");
        const int S = c.node ("S"), SP = c.node ("SP"), V1n = c.node ("V1n"), Vm = c.node ("Vm");

        c.V (GA, 0); c.V (GB, 0); c.V (B, 0); c.V (D, 0);
        // cathode bias network: 250R 10W, 2 x 100R 2W to the ends of a 100R balance pot (wiper grounded)
        c.R (K, Jb, 250.0);
        c.R (Jb, PT, 100.0); c.R (Jb, PB, 100.0);
        c.R (PT, 0, 50.0); c.R (PB, 0, 50.0);
        // screens: 100R each to the screen supply
        c.R (D, SA, 100.0); c.R (D, SB, 100.0);
        PentodeParams t807 = k807; t807.kg1 /= cal.s[6]; t807.kg2 /= cal.s[6];
        c.add (make_unique<Pentode> (t807), { { GA, K }, { SA, K }, { PA, K } }, { { PA, K }, { SA, K } });
        c.add (make_unique<Pentode> (t807), { { GB, K }, { SB, K }, { PBp, K } }, { { PBp, K }, { SB, K } });
        // output transformer (~6.6k plate-to-plate : 8R). Primary DCR chosen to give the
        // measured 480 -> 455 V drop.
        const double nHalf = std::sqrt (6600.0 / 8.0) / 2.0;
        c.R (PA, WA, 380.0);
        c.R (PBp, WB, 380.0);
        c.Xfmr ({ { WA, B, nHalf }, { B, WB, nHalf }, { S, 0, 1.0 } });
        c.L (S, 0, 40.0 / (4.0 * nHalf * nHalf));     // 40H plate-to-plate magnetising inductance
        c.R (S, SP, 0.25);
        // JBL D130 (8R) electrical model
        const double Re = 5.8, Le = 0.6e-3, Rle = 25.0, fsp = 40.0, Qms = 4.0, Qes = 0.14;
        const double Res = Re * Qms / Qes;
        const double Lces = Res / (2 * kPi * fsp * Qms);
        const double Cmes = 1.0 / ((2 * kPi * fsp) * (2 * kPi * fsp) * Lces);
        // Load selection: nominal 8R resistor (default, "head into a load box")
        // or the reactive D130 below (switched with two variable resistors).
        hLoadRes = c.Rvar (SP, 0, 8.0);
        hLoadSpk = c.Rvar (SP, V1n, 1e9);
        c.L (V1n, Vm, Le); c.R (V1n, Vm, Rle);
        c.R (Vm, 0, Res); c.L (Vm, 0, Lces); c.C (Vm, 0, Cmes);
        loadRe = Re;

        c.outV (Vm); c.outV (SP); c.outV (K); c.outV (PT); c.outV (PB);
        c.outI (io::pwrB); c.outI (io::pwrD);
        c.outV (PA); c.outV (PBp);
    }

    // ============================================================ Supply
    psu = make_unique<Circuit> ("supply");
    {
        Circuit& c = *psu;
        const int VS = c.node ("VS"), R5 = c.node ("R5"), A = c.node ("A"), A2 = c.node ("A2");
        const int B = c.node ("B"), Bs = c.node ("Bs"), B2 = c.node ("B2"), D = c.node ("D");
        const int E = c.node ("E"), R288 = c.node ("R288"), F = c.node ("F"), H = c.node ("H");
        c.V (VS, 0);
        c.I (B, 0); c.I (D, 0); c.I (E, 0); c.I (R288, 0); c.I (F, 0); c.I (H, 0);
        // 5U4 (averaged full-wave, Child-law drop) + 235R 10W surge resistor
        c.add (make_unique<ChildDiode> (1.0e-3, 0.0, 0.5), { { VS, R5 } }, { { VS, R5 } });
        c.C (R5, 0, 1e-9);
        c.R (R5, A, 235.0); c.C (A, 0, 20e-6);
        // 1.5H / 90R choke -> B (OT centre tap)
        c.L (A, A2, 1.5); c.R (A2, B, 90.0); c.C (B, 0, 20e-6);
        c.R (B, Bs, 470.0); c.C (Bs, 0, 20e-6);
        // 15H / 90R choke -> screens / preamp supply
        c.L (B, B2, 15.0); c.R (B2, D, 90.0); c.C (D, 0, 20e-6 + 16e-6);
        // preamp decoupling chain
        c.R (D, E, cal.rDecouple); c.C (E, 0, 40e-6);
        c.R (E, R288, 10e3); c.C (R288, 0, 10e-6);
        c.R (E, F, 10e3); c.C (F, 0, 35e-6);
        c.R (F, H, 10e3); c.C (H, 0, 10e-6);
        c.outV (B); c.outV (D); c.outV (E); c.outV (R288); c.outV (F); c.outV (H);
    }
    setProbesEnabled (false);
    applyPots (cur);
}

void StandelAmp::applyPots (const AmpParams& p)
{
    const double v1 = audioTaper (p.volume1), v2 = audioTaper (p.volume2);
    pre->setR (hVol1Top, std::max (1e6 * (1.0 - v1), 50.0));
    pre->setR (hVol1Bot, std::max (1e6 * v1, 50.0));
    pre->setR (hVol2Top, std::max (1e6 * (1.0 - v2), 50.0));
    pre->setR (hVol2Bot, std::max (1e6 * v2, 50.0));
    // Contour / Hi Cut: rheostats whose resistance falls as the knob goes up
    // (Contour ~7 = 22k, i.e. the fixed network of the Bob Crooks v.08).
    const double ct = 1.0 - std::clamp (p.contour, 0.0, 1.0);
    pre->setR (hShunt, 250e3 * ct * ct + 100.0);
    pre->setR (hHiCut, 1e6 * audioTaper (1.0 - p.hiCut) + 100.0);
    // tone pots: linear taper
    tone->setR (hBass, 1e6 * std::clamp (p.bass, 0.0, 1.0) + 100.0);
    const double tr = std::clamp (p.treble, 0.0, 1.0);
    tone->setR (hTrebTop, std::max (50e3 * (1.0 - tr), 20.0));
    tone->setR (hTrebBot, std::max (50e3 * tr, 20.0));
    pwr->setR (hLoadRes, p.d130Load ? 1e9 : 8.0);
    pwr->setR (hLoadSpk, p.d130Load ? loadRe : 1e9);
}

void StandelAmp::setParams (const AmpParams& p) { target = p; }

void StandelAmp::prepare (double sampleRate)
{
    fs = sampleRate;
    cur = target;
    applyPots (cur);
    pre->prepare (fs); tone->prepare (fs); pi->prepare (fs); pwr->prepare (fs);
    psu->prepare (fs / psuDecim);
    initOperatingPoint();
    psuCounter = 0; psuAcc = {};

    // D130 / cabinet voicing (applied to cone acceleration)
    cabHP.setHighpass1 (fs, 85.0);          // open-back dipole cancellation
    cabPk1.setPeak (fs, 2600.0, 0.9, 4.0);  // aluminium dust-cap presence
    cabPk2.setPeak (fs, 4300.0, 2.0, 2.5);
    cabLP.setLowpass (fs, 5500.0, 0.8);     // cone break-up roll-off
    cabLP1.setLowpass1 (fs, 9000.0);
    dcBlock.setHighpass1 (fs, 5.0);
    for (auto* b : { &cabHP, &cabPk1, &cabPk2, &cabLP, &cabLP1, &dcBlock }) b->reset();
    prevMot = y4[io::pwrMot];
}

void StandelAmp::initOperatingPoint()
{
    // Start from the voltages measured on the schematic.
    double rail[6] = { kRailB, kRailD, kRailE, kRail288, kRailF, kRailH };
    double K2 = 2.5, K807 = 45.0, PT = 3.5, PB = 3.5;
    const bool probes = probesOn;
    setProbesEnabled (true);

    auto solveBlocks = [&]
    {
        u1 = {}; u1[io::preH] = rail[io::psuH]; u1[io::preK2] = K2;
        pre->solveDC (u1.data(), y1.data());
        u2 = {};
        u2[io::toneG2a] = y1[io::preW1]; u2[io::toneF] = rail[io::psuF]; u2[io::tone288] = rail[io::psu288];
        tone->solveDC (u2.data(), y2.data());
        K2 = y2[io::toneK2];
        u3 = {};
        u3[io::piP3a] = y2[io::toneP3a]; u3[io::piE] = rail[io::psuE];
        u3[io::piK807] = K807; u3[io::piPT] = PT; u3[io::piPB] = PB;
        pi->solveDC (u3.data(), y3.data());
        u4 = {};
        u4[io::pwrGA] = y3[io::piGA]; u4[io::pwrGB] = y3[io::piGB];
        u4[io::pwrB] = rail[io::psuB]; u4[io::pwrD] = rail[io::psuD];
        pwr->solveDC (u4.data(), y4.data());
        K807 = y4[io::pwrK]; PT = y4[io::pwrPT]; PB = y4[io::pwrPB];
    };
    auto loads = [&]
    {
        u5[io::psuIB] = -y4[io::pwrIB]; u5[io::psuID] = -y4[io::pwrID];
        u5[io::psuIE] = -y3[io::piIE]; u5[io::psuI288] = -y2[io::toneI288];
        u5[io::psuIF] = -y2[io::toneIF]; u5[io::psuIH] = -y1[io::preIH];
    };

    for (int k = 0; k < 4; ++k) solveBlocks();

    // Find the rectifier source voltage that gives the measured +480 V at the OT centre tap.
    loads();
    for (int k = 0; k < 6; ++k)
    {
        u5[io::psuVS] = vSource;
        psu->solveDC (u5.data(), y5.data());
        vSource += kRailB - y5[io::psuB];
    }
    // Now let the supply and the stages settle together.
    for (int k = 0; k < 6; ++k)
    {
        u5[io::psuVS] = vSource;
        psu->solveDC (u5.data(), y5.data());
        for (int r = 0; r < 6; ++r) rail[r] = y5[(size_t) r];
        solveBlocks();
        loads();
    }
    u5[io::psuVS] = vSource;
    psu->solveDC (u5.data(), y5.data());
    updateProbes();
    setProbesEnabled (probes);
}

double StandelAmp::process (double x)
{
    // parameter smoothing (pots rebuild matrices every 32 samples while moving)
    if (++smoothCounter >= 32)
    {
        smoothCounter = 0;
        auto approach = [] (double& c, double t) -> bool
        {
            if (std::abs (t - c) < 1e-4) { if (c == t) return false; c = t; return true; }
            c += 0.25 * (t - c); return true;
        };
        bool changed = false;
        changed |= approach (cur.volume1, target.volume1);
        changed |= approach (cur.volume2, target.volume2);
        changed |= approach (cur.bass, target.bass);
        changed |= approach (cur.treble, target.treble);
        changed |= approach (cur.contour, target.contour);
        changed |= approach (cur.hiCut, target.hiCut);
        if (cur.d130Load != target.d130Load) { cur.d130Load = target.d130Load; changed = true; }
        cur.input = target.input; cur.cabinet = target.cabinet;
        cur.inputVoltsFS = target.inputVoltsFS; cur.outputGain = target.outputGain;
        if (changed) applyPots (cur);
    }

    const double vin = x * cur.inputVoltsFS;
    // 1: input stage
    u1[io::preIn1] = (cur.input == 0 || cur.input == 2) ? vin : 0.0;
    u1[io::preIn2] = (cur.input == 1 || cur.input == 2) ? vin : 0.0;
    u1[io::preH] = y5[io::psuH];
    u1[io::preK2] = y2[io::toneK2];
    pre->step (u1.data(), y1.data());
    // 2: tone loop
    u2[io::toneG2a] = y1[io::preW1];
    u2[io::toneF] = y5[io::psuF]; u2[io::tone288] = y5[io::psu288];
    tone->step (u2.data(), y2.data());
    // 3: phase inverter
    u3[io::piP3a] = y2[io::toneP3a]; u3[io::piE] = y5[io::psuE];
    u3[io::piK807] = y4[io::pwrK]; u3[io::piPT] = y4[io::pwrPT]; u3[io::piPB] = y4[io::pwrPB];
    pi->step (u3.data(), y3.data());
    // 4: power stage
    u4[io::pwrGA] = y3[io::piGA]; u4[io::pwrGB] = y3[io::piGB];
    u4[io::pwrB] = y5[io::psuB]; u4[io::pwrD] = y5[io::psuD];
    pwr->step (u4.data(), y4.data());
    // 5: supply (decimated; averaged load currents)
    psuAcc[io::psuIB] -= y4[io::pwrIB]; psuAcc[io::psuID] -= y4[io::pwrID];
    psuAcc[io::psuIE] -= y3[io::piIE]; psuAcc[io::psuI288] -= y2[io::toneI288];
    psuAcc[io::psuIF] -= y2[io::toneIF]; psuAcc[io::psuIH] -= y1[io::preIH];
    if (++psuCounter >= psuDecim)
    {
        psuCounter = 0;
        for (int k = 1; k < 7; ++k) u5[(size_t) k] = psuAcc[(size_t) k] / psuDecim;
        u5[io::psuVS] = vSource;
        psu->step (u5.data(), y5.data());
        psuAcc = {};
    }

    double out;
    if (cur.cabinet)
    {
        // Far-field pressure ~ cone acceleration ~ d/dt (motional EMF)
        const double mot = y4[io::pwrMot];
        double a = (mot - prevMot) * fs / (2 * kPi * 1000.0);
        prevMot = mot;
        a = cabHP.process (a);
        a = cabPk1.process (a);
        a = cabPk2.process (a);
        a = cabLP.process (a);
        a = cabLP1.process (a);
        out = a * (1.0 / 9.0);
    }
    else
    {
        prevMot = y4[io::pwrMot];
        // secondary voltage, scaled so full power (~25 V peak) is about -3 dBFS
        out = dcBlock.process (y4[io::pwrSP]) * (1.0 / 36.0);
    }
    if (probesOn) updateProbes();
    return out * cur.outputGain;
}

void StandelAmp::updateProbes()
{
    auto& P = probes;
    P[pV2aGrid] = y1[io::preW1]; P[pV1aPlate] = y1[io::preP1a]; P[pV1bPlate] = y1[io::preP1b];
    P[pCh1Mid] = y1[io::preM]; P[pMixNode] = y1[io::preY]; P[pCh2Top] = y1[io::preZ];
    P[pV2Cathode] = y2[io::toneK2]; P[pV2aPlate] = y2[io::toneP2a]; P[pV3aGrid] = y2[io::toneG3a];
    P[pV3aPlate] = y2[io::toneP3a]; P[pV2bGrid] = y2[io::toneG2b];
    P[pV807GridA] = y3[io::piGA]; P[pV807GridB] = y3[io::piGB];
    P[pV3bPlate] = y3[io::piP3b]; P[pV3bCathOut] = y3[io::piJ3];
    P[pSpeaker] = y4[io::pwrSP]; P[pMotional] = y4[io::pwrMot]; P[pK807] = y4[io::pwrK];
    P[pPlateA] = y4[io::pwrPA]; P[pPlateB] = y4[io::pwrPBb];
    P[pRailB] = y5[io::psuB]; P[pRailD] = y5[io::psuD]; P[pRailE] = y5[io::psuE];
    P[pRail288] = y5[io::psu288]; P[pRailF] = y5[io::psuF]; P[pRailH] = y5[io::psuH];
    P[pIB] = -y4[io::pwrIB]; P[pID] = -y4[io::pwrID];
}

const char* StandelAmp::probeName (Probe p)
{
    static const char* names[] = {
        "V2a grid", "V1A plate", "V1B plate", "Ch1 220k/220k mid", "Mixer node (Vol top)", "Ch2 pot top",
        "807 grid A", "807 grid B", "V2 shared cathode", "V2a plate", "V3a grid", "V3a plate", "V2b grid",
        "V3b plate", "V3b cathode out (2.2k/20k)",
        "Speaker terminal", "Motional EMF", "807 cathodes", "807 plate A", "807 plate B",
        "Rail B (OT CT)", "Rail D (screens)", "Rail E", "Rail 288", "Rail F", "Rail H",
        "I B+ (OT CT)", "I screens"
    };
    return names[(int) p];
}

long long StandelAmp::newtonIterations() const
{ long long n = 0; for (int k = 0; k < numBlocks; ++k) n += block (k)->totalIterations; return n; }
long long StandelAmp::newtonFailures() const
{ long long n = 0; for (int k = 0; k < numBlocks; ++k) n += block (k)->nonConverged; return n; }

} // namespace standel
