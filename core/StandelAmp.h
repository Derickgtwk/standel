// Standel 25L15 (Bob Crooks, 1953) - complete amplifier model.
//
// Reference: "Standel 25L15 V.08, original design by Bob Crooks 10/1953"
// schematic (with measured DC/AC voltages).
//
// Signal chain, all simulated at component level:
//   Block 1  V1 12AX7 (two input channels, shared bypassed cathode)
//            -> ch1 network (220k/220k, .001 bright cap, 22k+.005 shunt)
//            -> ch2 volume (wiper-fed 1M) -> 100k mixer -> Volume 1M -> V2a grid
//   Block 2  12AT7 V2a gain stage + V2b cathode follower sharing an
//            unbypassed 390R cathode; 12AU7 V3a recovery stage; the Bass/Treble
//            network is a frequency-selective NEGATIVE FEEDBACK loop from the
//            V3a plate back to the shared cathode through V2b.
//            12AU7 V3b split-load (cathodyne) phase inverter, .1uF couplings,
//            47k grid stoppers and 100k grid leaks, 807 grid current.
//   Block 3  Two 807 beam tetrodes push-pull, shared unbypassed cathode bias
//            network (250R + 100R/100R + 100R balance pot), screens at B+
//            through 100R, ~6.6k:8R output transformer (leakage, magnetising
//            inductance, winding resistance), JBL D130 electrical model
//            (Re, Le, motional RLC) as the real reactive load. No global NFB.
//   Supply   5U4 rectifier (averaged Child-law + 235R), 1.5H/90R choke,
//            15H choke, RC decoupling to every preamp rail -> sag and
//            interaction between stages.
//   Cab      Acoustic output from cone acceleration (d/dt of motional EMF)
//            plus D130 cone/dome voicing filters.
#pragma once

#include "Circuit.h"
#include <array>
#include <memory>

namespace standel {

struct AmpParams
{
    double volume1 = 0.6;     // 0..1  "Volume" (1M at V2a grid, also master for ch2)
    double volume2 = 0.6;     // 0..1  ch2 volume (1M, wiper-fed)
    double bass = 0.5;        // 0..1
    double treble = 0.5;      // 0..1
    int    input = 0;         // 0 = ch1 jack, 1 = ch2 jack, 2 = both
    double contour = 0.5;     // 0..1  Contour (mid cut): 250k rheostat + .0047 from the 220k/220k midpoint
    double hiCut = 0.0;       // 0..1  Hi Cut: 1M rheostat + .001 from the Volume top to ground
    bool   cabinet = false;   // D130 acoustic model (off = output-transformer secondary, i.e. a head into a load)
    bool   d130Load = false;  // false: resistive 8R load; true: JBL D130 reactive electrical load
    double inputVoltsFS = 2.0;// volts (peak) at the jack for a 0 dBFS sample
    double outputGain = 1.0;  // linear
};

class Biquad
{
public:
    void setPeak (double fs, double f, double q, double dB);
    void setLowpass (double fs, double f, double q);
    void setHighpass (double fs, double f, double q);
    void setLowpass1 (double fs, double f);
    void setHighpass1 (double fs, double f);
    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
private:
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
};

// Per-tube perveance scale (plate current multiplier) used to match the
// DC voltages measured on the reference amp (real tubes differ from the
// published averages). Order: V1A, V1B, V2a, V2b, V3a, V3b, 807 pair.
struct TubeCal
{
    double s[7] = { 1, 1, 1, 1, 1, 1, 1 };
    double rDecouple = 3.9e3;   // D -> E decoupling resistor (3.9k on the schematic)
    static TubeCal calibrated();
};

class StandelAmp
{
public:
    explicit StandelAmp (const TubeCal& cal = TubeCal::calibrated());
    ~StandelAmp();

    // sampleRate: the rate the circuit runs at (already oversampled).
    void prepare (double sampleRate);
    void setParams (const AmpParams& p);   // smoothed internally
    const AmpParams& getParams() const { return target; }

    // Process one sample (input in digital full-scale units).
    double process (double x);

    // ---- probes (for tests / metering), volts --------------------------
    enum Probe
    {
        pV2aGrid, pV1aPlate, pV1bPlate, pCh1Mid, pMixNode, pCh2Top,
        pV807GridA, pV807GridB, pV2Cathode, pV2aPlate, pV3aGrid, pV3aPlate, pV2bGrid,
        pV3bPlate, pV3bCathOut,
        pSpeaker, pMotional, pK807, pPlateA, pPlateB,
        pRailB, pRailD, pRailE, pRail288, pRailF, pRailH,
        pIB, pID,
        numProbes
    };
    double probe (Probe p) const { return probes[(size_t) p]; }
    static const char* probeName (Probe p);

    long long newtonIterations() const;
    long long newtonFailures() const;
    static constexpr int numBlocks = 5;
    const Circuit* block (int k) const;
    void setProbesEnabled (bool on);   // compute all internal node voltages (tests only)
    double getSampleRate() const { return fs; }

private:
    double fs = 96000.0;
    AmpParams target, cur;
    int smoothCounter = 0;

    std::unique_ptr<Circuit> pre, tone, pi, pwr, psu;
    bool probesOn = false;
    static constexpr int psuDecim = 4;   // supply runs at fs/4
    int psuCounter = 0;
    std::array<double, 8> psuAcc{};
    // variable resistors
    int hVol1Top = -1, hVol1Bot = -1, hVol2Top = -1, hVol2Bot = -1, hShunt = -1, hHiCut = -1;
    int hBass = -1, hTrebTop = -1, hTrebBot = -1;
    int hLoadRes = -1, hLoadSpk = -1;
    double loadRe = 5.8;

    // block i/o
    std::array<double, 8> u1{}, u2{}, u3{}, u4{}, u5{};
    std::array<double, 16> y1{}, y2{}, y3{}, y4{}, y5{};
    std::array<double, numProbes> probes{};

    double vSource = 560.0;     // equivalent rectifier source voltage (set at DC init)

    // cabinet
    double prevMot = 0.0;
    Biquad cabHP, cabPk1, cabPk2, cabLP, cabLP1, dcBlock;

    TubeCal cal;
    void build();
    void applyPots (const AmpParams& p);
    void initOperatingPoint();
    void updateProbes();
};

} // namespace standel
