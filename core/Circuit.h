// Standel 25L15 - component-level circuit engine
//
// A small modified-nodal-analysis (MNA) engine that turns a netlist of
// resistors, capacitors, inductors, ideal transformers, sources and
// nonlinear devices (tubes, diodes) into a discrete-time state-space model
// (the "K-method"/DK-method used in virtual-analog research):
//
//   p      = Ds*s + Eu*u            (linear part of the nonlinear port voltages)
//   v      = p + K*f(v)             (solved per sample with Newton-Raphson)
//   y      = Ys*s + Yu*u + Yi*i     (outputs)
//   s[n+1] = A*s + B*u + C*i        (capacitor/inductor states)
//
// Reactive elements are discretised with the trapezoidal rule (bilinear),
// so linear parts of the circuit (tone stack, coupling caps, transformer,
// speaker) have exactly the frequency response of the real components
// (up to frequency warping close to Nyquist, which oversampling handles).
//
// Matrices are recomputed whenever a variable resistor (potentiometer) moves.
#pragma once

#include <memory>
#include <string>
#include <vector>

namespace standel {

// Nonlinear multi-port device. Each device owns a contiguous range of
// "ports" (controlling voltages, node a - node b) and "currents"
// (current injected from node a to node b through the device).
struct Device
{
    virtual ~Device() = default;
    virtual int numPorts() const = 0;
    virtual int numCurrents() const = 0;
    // v: local port voltages. i: local currents (out).
    // J: d i / d v, row-major [numCurrents x numPorts] (out).
    virtual void eval (const double* v, double* i, double* J) const = 0;

    int portOffset = 0;
    int currentOffset = 0;
};

class Circuit
{
public:
    static constexpr int gnd = 0;

    explicit Circuit (std::string name = {});

    // ---- netlist construction -------------------------------------------
    int node (const std::string& name);     // returns node id ("gnd" -> 0)

    void R (int a, int b, double ohms);
    int  Rvar (int a, int b, double ohms);  // returns handle for setR()
    void C (int a, int b, double farads);
    void L (int a, int b, double henries);
    int  V (int a, int b);                  // voltage source a-b, returns input index
    int  I (int a, int b);                  // current source drawing from a into b, input index
    // Ideal multi-winding transformer: windings {a, b, turns}.
    struct Winding { int a, b; double turns; };
    void Xfmr (const std::vector<Winding>& windings);

    // Add a nonlinear device. portNodes / currentNodes: pairs {a, b}.
    Device* add (std::unique_ptr<Device> dev,
                 const std::vector<std::pair<int, int>>& portNodes,
                 const std::vector<std::pair<int, int>>& currentNodes);

    int outV (int a, int b = gnd);          // output: voltage a-b
    int outI (int vsrcInput);               // output: branch current of a voltage source (a->b through source)

    // ---- runtime ---------------------------------------------------------
    void setR (int handle, double ohms);    // marks matrices dirty
    bool isDirty() const { return dirty; }

    void prepare (double sampleRate);       // build transient matrices
    void rebuild();                         // rebuild after setR (keeps states)

    // DC operating point for inputs u (sources). Returns true if converged.
    // Initialises states so the transient simulation starts in equilibrium.
    bool solveDC (const double* u, double* yOut = nullptr);

    // One time step. u: inputs, y: outputs.
    void step (const double* u, double* y);

    // Only the first n outputs are computed in step() (the rest are probes).
    void setActiveOutputs (int n) { activeOutputs = n; }
    int numInputs() const { return nInputs; }
    int numOutputs() const { return (int) outputs.size(); }
    int numPorts() const { return nPorts; }
    const double* portVoltages() const { return vPort.data(); }
    int lastIterations() const { return lastIters; }
    long long totalIterations = 0;
    long long nonConverged = 0;
    long long hist[16] = {};
    const std::string& getName() const { return name; }

    // Newton settings
    int maxIter = 16;
    double tol = 1e-4;      // volts
    double maxStep = 50.0;  // per-iteration port-voltage step limit (V)

private:
    struct Elem2 { int a, b; double val; };
    struct Src { int a, b, input; };
    struct Out { int kind; int a, b; };     // kind 0: voltage, 1: vsrc current

    std::string name;
    std::vector<std::string> nodeNames;
    std::vector<Elem2> resistors, varRes, caps, inds;
    std::vector<Src> vsrcs, isrcs;
    std::vector<std::vector<Winding>> xfmrs;
    std::vector<std::unique_ptr<Device>> devices;
    std::vector<std::pair<int, int>> ports, currs;
    std::vector<Out> outputs;
    int nInputs = 0, nPorts = 0, nCurr = 0;
    int activeOutputs = -1;

    double fs = 48000.0;
    bool dirty = true;

    // dimensions
    int nNodes = 0, nUnk = 0, nStates = 0;
    int vsrcRow0 = 0, indRow0 = 0, xfRow0 = 0;

    // reduced matrices (row-major)
    std::vector<double> A, B, Cm, Ds, Eu, K, Ys, Yu, Yi, W, zBuf;
    std::vector<double> wG, wRs, wRu, wNm, wT;
    std::vector<int> wPiv;
    // DC matrices
    std::vector<double> dcTu, dcTi, dcEu, dcK;

    std::vector<double> s, sNew, vPort, iCurr, Jf, Jn, F, dv, p;
    std::vector<int> pivN;
    std::vector<double> vPrev, pPrev, dvPred, JnPrev;
    std::vector<int> pivPrev;
    bool haveJ = false;
    bool lastConverged = true;
    int lastIters = 0;

    void assemble (bool dc, std::vector<double>& G, std::vector<double>& Rs,
                   std::vector<double>& Ru, std::vector<double>& Nm) const;
    bool newton (const double* pIn, const double* Kmat, double* v, double* i,
                 int iters, double stepLimit);
    void evalDevices (const double* v, double* i, double* J) const;
};

// Dense LU helpers (row-major, n x n)
bool luDecompose (std::vector<double>& M, std::vector<int>& piv, int n);
void luSolve (const std::vector<double>& LU, const std::vector<int>& piv, int n, double* b);

} // namespace standel
