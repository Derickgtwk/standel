// Tube and diode models used by the Standel 25L15 simulation.
//
// Plate current: Norman Koren's phenomenological models (triode and pentode),
// with published parameter sets. Grid current: smooth Child-Langmuir
// (3/2-power) diode from grid to cathode, which is what produces
// "blocking" bias shift when coupling capacitors charge on overdrive.
#pragma once

#include "Circuit.h"
#include <cmath>

namespace standel {

struct TriodeParams
{
    const char* name;
    double mu, ex, kg1, kp, kvb;
    double gridK;     // grid current coefficient [A / V^1.5]
    double cgp, cgk;  // interelectrode capacitances [F]
};

// Koren parameter sets
inline constexpr TriodeParams k12AX7 { "12AX7", 100.0, 1.4,  1060.0, 600.0, 300.0, 4.0e-4, 1.7e-12, 1.6e-12 };
inline constexpr TriodeParams k12AT7 { "12AT7",  60.0, 1.35,  460.0, 300.0, 300.0, 6.0e-4, 1.5e-12, 2.2e-12 };
inline constexpr TriodeParams k12AU7 { "12AU7",  21.5, 1.3,  1180.0,  84.0, 300.0, 8.0e-4, 1.5e-12, 1.6e-12 };

struct PentodeParams
{
    const char* name;
    double mu, ex, kg1, kg2, kp, kvb;
    double screenDivert;   // fraction of "lost" plate current that goes to the screen near the knee
};

// 807 = beam power tetrode, electrically a 6L6 with top plate cap.
// Koren 6L6GC parameters.
inline constexpr PentodeParams k807 { "807 (6L6GC Koren)", 8.7, 1.35, 1460.0, 4500.0, 48.0, 12.0, 0.4 };

namespace detail {
inline double softplus (double x, double s)
{
    const double t = x / s;
    if (t > 30.0) return x;
    if (t < -30.0) return s * std::exp (t);
    return s * std::log1p (std::exp (t));
}
// softplus (scale 1) and its derivative (logistic) sharing one exp()
inline void softplusSig (double a, double& sp, double& sig)
{
    if (a > 36.0) { sp = a; sig = 1.0; return; }
    if (a < -36.0) { const double e = std::exp (a); sp = e; sig = e; return; }
    const double e = std::exp (-std::abs (a));
    const double l = std::log1p (e);
    if (a >= 0) { sp = a + l; sig = 1.0 / (1.0 + e); }
    else        { sp = l;     sig = e / (1.0 + e); }
}
inline double sigmoid (double t)
{
    if (t >= 0) { const double e = std::exp (-t); return 1.0 / (1.0 + e); }
    const double e = std::exp (t); return e / (1.0 + e);
}
} // namespace detail

// Smooth 3/2-power diode: i = k * softplus(v - v0)^1.5
struct ChildDiode final : Device
{
    double k, v0, s;
    ChildDiode (double kk, double vv0 = 0.0, double ss = 0.05) : k (kk), v0 (vv0), s (ss) {}
    int numPorts() const override { return 1; }
    int numCurrents() const override { return 1; }
    void eval (const double* v, double* i, double* J) const override
    {
        const double x = (v[0] - v0) / s;
        double sp, sig;
        detail::softplusSig (x, sp, sig);
        sp *= s;
        const double r = std::sqrt (sp);
        i[0] = k * sp * r + 1e-12 * v[0];
        J[0] = 1.5 * k * r * sig + 1e-12;
    }
};

// Koren triode. Ports: [Vgk, Vpk]. Currents: [Ip (P->K), Ig (G->K)] (Ig optional).
struct Triode final : Device
{
    TriodeParams t;
    bool gridCurrent;
    Triode (const TriodeParams& p, bool withGrid = true) : t (p), gridCurrent (withGrid) {}
    int numPorts() const override { return 2; }
    int numCurrents() const override { return gridCurrent ? 2 : 1; }

    static void plate (const TriodeParams& t, double vg, double vpRaw, double& ip, double& dg, double& dp)
    {
        ip = dg = dp = 0.0;
        // soft-clip the plate voltage at 0 V so the model (and its Jacobian)
        // stays smooth if a Newton iterate visits negative plate voltages
        double vp, dvp;
        detail::softplusSig (vpRaw, vp, dvp);
        const double s = std::sqrt (t.kvb + vp * vp);
        const double a = t.kp * (1.0 / t.mu + vg / s);
        double L, sig;
        detail::softplusSig (a, L, sig);
        const double E1 = vp / t.kp * L;
        if (E1 <= 1e-30) return;
        const double pw = std::exp ((t.ex - 1.0) * std::log (E1));
        ip = pw * E1 / t.kg1;
        const double dI = t.ex * pw / t.kg1;
        const double dE1dg = vp * sig / s;
        const double dadp = -t.kp * vg * vp / (s * s * s);
        const double dE1dp = L / t.kp + vp / t.kp * sig * dadp;
        dg = dI * dE1dg;
        dp = dI * dE1dp * dvp;
    }

    void eval (const double* v, double* i, double* J) const override
    {
        double ip, dg, dp;
        plate (t, v[0], v[1], ip, dg, dp);
        i[0] = ip + 1e-12 * v[1];
        J[0] = dg; J[1] = dp + 1e-12;
        if (gridCurrent)
        {
            const double s = 0.08;
            const double x = v[0];
            double sp, sig;
            detail::softplusSig (x / s, sp, sig);
            sp *= s;
            const double r = std::sqrt (sp);
            i[1] = t.gridK * sp * r + 1e-12 * x;
            J[2] = 1.5 * t.gridK * r * sig + 1e-12;
            J[3] = 0.0;
        }
    }
};

// Koren pentode / beam tetrode. Ports: [Vg1k, Vg2k, Vpk]. Currents: [Ip (P->K), Ig2 (G2->K)].
// Near the plate knee the current the plate loses is partly diverted to the
// screen (as in real beam tubes), which Koren's original model omits.
struct Pentode final : Device
{
    PentodeParams t;
    explicit Pentode (const PentodeParams& p) : t (p) {}
    int numPorts() const override { return 3; }
    int numCurrents() const override { return 2; }

    void eval (const double* v, double* i, double* J) const override
    {
        constexpr double pi = 3.14159265358979323846;
        const double vg1 = v[0];
        const bool clamp = v[1] < 1.0;
        const double vg2 = clamp ? 1.0 : v[1];
        const double vp = v[2];

        double Ipsat = 0, dS1 = 0, dS2 = 0;
        {
            const double a = t.kp * (1.0 / t.mu + vg1 / vg2);
            double L, sig;
            detail::softplusSig (a, L, sig);
            const double E1 = vg2 / t.kp * L;
            if (E1 > 1e-30)
            {
                const double pw = std::exp ((t.ex - 1.0) * std::log (E1));
                Ipsat = pi * pw * E1 / t.kg1;
                const double dI = pi * t.ex * pw / t.kg1;
                dS1 = dI * sig;
                dS2 = clamp ? 0.0 : dI * (L / t.kp - sig * vg1 / vg2);
            }
        }
        // smooth (C-infinity) plate knee: atan of a soft-clipped plate voltage
        double vps, sigp;
        detail::softplusSig (vp, vps, sigp);
        const double q = vps / t.kvb;
        const double r = (2.0 / pi) * std::atan (q);
        const double dr = (2.0 / pi) / (t.kvb * (1.0 + q * q)) * sigp;
        double Is0 = 0, dIs1 = 0, dIs2 = 0;
        {
            const double q = vg1 + vg2 / t.mu;
            if (q > 0.0)
            {
                const double pw = std::exp ((t.ex - 1.0) * std::log (q));
                Is0 = pw * q / t.kg2;
                dIs1 = t.ex * pw / t.kg2;
                dIs2 = clamp ? 0.0 : dIs1 / t.mu;
            }
        }
        i[0] = Ipsat * r + 1e-12 * vp;
        J[0] = dS1 * r; J[1] = dS2 * r; J[2] = Ipsat * dr + 1e-12;
        const double a = t.screenDivert;
        i[1] = Is0 + a * Ipsat * (1.0 - r);
        J[3] = dIs1 + a * dS1 * (1.0 - r);
        J[4] = dIs2 + a * dS2 * (1.0 - r);
        J[5] = -a * Ipsat * dr;
    }
};

} // namespace standel
