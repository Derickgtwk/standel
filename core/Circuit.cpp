#include "Circuit.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <stdexcept>
#include <cstdio>

namespace standel {

bool luDecompose (std::vector<double>& M, std::vector<int>& piv, int n)
{
    piv.resize ((size_t) n);
    for (int k = 0; k < n; ++k)
    {
        int p = k;
        double best = std::abs (M[(size_t) (k * n + k)]);
        for (int r = k + 1; r < n; ++r)
        {
            double v = std::abs (M[(size_t) (r * n + k)]);
            if (v > best) { best = v; p = r; }
        }
        piv[(size_t) k] = p;
        if (best == 0.0) return false;
        if (p != k)
            for (int c = 0; c < n; ++c)
                std::swap (M[(size_t) (k * n + c)], M[(size_t) (p * n + c)]);
        const double inv = 1.0 / M[(size_t) (k * n + k)];
        for (int r = k + 1; r < n; ++r)
        {
            double& f = M[(size_t) (r * n + k)];
            f *= inv;
            if (f != 0.0)
                for (int c = k + 1; c < n; ++c)
                    M[(size_t) (r * n + c)] -= f * M[(size_t) (k * n + c)];
        }
    }
    return true;
}

void luSolve (const std::vector<double>& LU, const std::vector<int>& piv, int n, double* b)
{
    for (int k = 0; k < n; ++k)
        if (piv[(size_t) k] != k) std::swap (b[k], b[piv[(size_t) k]]);
    for (int r = 1; r < n; ++r)
    {
        double acc = b[r];
        for (int c = 0; c < r; ++c) acc -= LU[(size_t) (r * n + c)] * b[c];
        b[r] = acc;
    }
    for (int r = n - 1; r >= 0; --r)
    {
        double acc = b[r];
        for (int c = r + 1; c < n; ++c) acc -= LU[(size_t) (r * n + c)] * b[c];
        b[r] = acc / LU[(size_t) (r * n + r)];
    }
}

// Fixed-size LU factorisation (in place, partial pivoting) and solve.
template <int N>
static bool luFactorN (double* A, int* piv)
{
    for (int k = 0; k < N; ++k)
    {
        int p = k;
        double best = std::abs (A[k * N + k]);
        for (int r = k + 1; r < N; ++r) { const double v = std::abs (A[r * N + k]); if (v > best) { best = v; p = r; } }
        piv[k] = p;
        if (best == 0.0) return false;
        if (p != k) for (int c = 0; c < N; ++c) std::swap (A[k * N + c], A[p * N + c]);
        const double inv = 1.0 / A[k * N + k];
        for (int r = k + 1; r < N; ++r)
        {
            const double f = (A[r * N + k] *= inv);
            for (int c = k + 1; c < N; ++c) A[r * N + c] -= f * A[k * N + c];
        }
    }
    return true;
}
template <int N>
static void luSolveN (const double* A, const int* piv, double* b)
{
    for (int k = 0; k < N; ++k) if (piv[k] != k) std::swap (b[k], b[piv[k]]);
    for (int r = 1; r < N; ++r) { double acc = b[r]; for (int c = 0; c < r; ++c) acc -= A[r * N + c] * b[c]; b[r] = acc; }
    for (int r = N - 1; r >= 0; --r) { double acc = b[r]; for (int c = r + 1; c < N; ++c) acc -= A[r * N + c] * b[c]; b[r] = acc / A[r * N + r]; }
}
static bool smallFactor (int n, std::vector<double>& A, std::vector<int>& piv)
{
    switch (n)
    {
        case 1: return luFactorN<1> (A.data(), piv.data());
        case 2: return luFactorN<2> (A.data(), piv.data());
        case 3: return luFactorN<3> (A.data(), piv.data());
        case 4: return luFactorN<4> (A.data(), piv.data());
        case 5: return luFactorN<5> (A.data(), piv.data());
        case 6: return luFactorN<6> (A.data(), piv.data());
        case 7: return luFactorN<7> (A.data(), piv.data());
        case 8: return luFactorN<8> (A.data(), piv.data());
        default: return luDecompose (A, piv, n);
    }
}
static void smallLUSolve (int n, const std::vector<double>& A, const std::vector<int>& piv, double* b)
{
    switch (n)
    {
        case 1: luSolveN<1> (A.data(), piv.data(), b); return;
        case 2: luSolveN<2> (A.data(), piv.data(), b); return;
        case 3: luSolveN<3> (A.data(), piv.data(), b); return;
        case 4: luSolveN<4> (A.data(), piv.data(), b); return;
        case 5: luSolveN<5> (A.data(), piv.data(), b); return;
        case 6: luSolveN<6> (A.data(), piv.data(), b); return;
        case 7: luSolveN<7> (A.data(), piv.data(), b); return;
        case 8: luSolveN<8> (A.data(), piv.data(), b); return;
        default: luSolve (A, piv, n, b); return;
    }
}

// ---------------------------------------------------------------------------

Circuit::Circuit (std::string n) : name (std::move (n))
{
    nodeNames.push_back ("gnd");
}

int Circuit::node (const std::string& nm)
{
    if (nm == "gnd" || nm == "0") return 0;
    for (size_t k = 0; k < nodeNames.size(); ++k)
        if (nodeNames[k] == nm) return (int) k;
    nodeNames.push_back (nm);
    return (int) nodeNames.size() - 1;
}

void Circuit::R (int a, int b, double ohms) { resistors.push_back ({ a, b, ohms }); }
int  Circuit::Rvar (int a, int b, double ohms) { varRes.push_back ({ a, b, ohms }); return (int) varRes.size() - 1; }
void Circuit::C (int a, int b, double f) { caps.push_back ({ a, b, f }); }
void Circuit::L (int a, int b, double h) { inds.push_back ({ a, b, h }); }
int  Circuit::V (int a, int b) { vsrcs.push_back ({ a, b, nInputs }); return nInputs++; }
int  Circuit::I (int a, int b) { isrcs.push_back ({ a, b, nInputs }); return nInputs++; }
void Circuit::Xfmr (const std::vector<Winding>& w) { xfmrs.push_back (w); }

Device* Circuit::add (std::unique_ptr<Device> dev,
                      const std::vector<std::pair<int, int>>& portNodes,
                      const std::vector<std::pair<int, int>>& currentNodes)
{
    if ((int) portNodes.size() != dev->numPorts() || (int) currentNodes.size() != dev->numCurrents())
        throw std::runtime_error ("device port/current count mismatch");
    dev->portOffset = nPorts;
    dev->currentOffset = nCurr;
    for (auto& p : portNodes) ports.push_back (p);
    for (auto& c : currentNodes) currs.push_back (c);
    nPorts += (int) portNodes.size();
    nCurr += (int) currentNodes.size();
    devices.push_back (std::move (dev));
    return devices.back().get();
}

int Circuit::outV (int a, int b) { outputs.push_back ({ 0, a, b }); return (int) outputs.size() - 1; }
int Circuit::outI (int in)
{
    for (auto& v : vsrcs)
        if (v.input == in) { outputs.push_back ({ 1, in, 0 }); return (int) outputs.size() - 1; }
    throw std::runtime_error ("outI: not a voltage source");
}

void Circuit::setR (int h, double ohms)
{
    if (varRes[(size_t) h].val != ohms) { varRes[(size_t) h].val = ohms; dirty = true; }
}

// ---------------------------------------------------------------------------

void Circuit::assemble (bool dc, std::vector<double>& G, std::vector<double>& Rs,
                        std::vector<double>& Ru, std::vector<double>& Nm) const
{
    const int n = nUnk;
    G.assign ((size_t) (n * n), 0.0);
    Rs.assign ((size_t) (n * nStates), 0.0);
    Ru.assign ((size_t) (n * nInputs), 0.0);
    Nm.assign ((size_t) (n * nCurr), 0.0);
    auto g = [&] (int r, int c) -> double& { return G[(size_t) (r * n + c)]; };
    auto idx = [] (int nd) { return nd - 1; };   // ground -> -1

    auto stampG = [&] (int a, int b, double y)
    {
        int ia = idx (a), ib = idx (b);
        if (ia >= 0) g (ia, ia) += y;
        if (ib >= 0) g (ib, ib) += y;
        if (ia >= 0 && ib >= 0) { g (ia, ib) -= y; g (ib, ia) -= y; }
    };

    for (int k = 0; k < nNodes - 1; ++k) g (k, k) += 1e-12;   // gmin
    for (auto& r : resistors) stampG (r.a, r.b, 1.0 / r.val);
    for (auto& r : varRes)    stampG (r.a, r.b, 1.0 / std::max (r.val, 1e-3));

    const double T = 1.0 / fs;
    int st = 0;
    for (auto& c : caps)
    {
        if (! dc)
        {
            stampG (c.a, c.b, 2.0 * c.val / T);
            if (idx (c.a) >= 0) Rs[(size_t) (idx (c.a) * nStates + st)] += 1.0;
            if (idx (c.b) >= 0) Rs[(size_t) (idx (c.b) * nStates + st)] -= 1.0;
        }
        ++st;
    }
    int row = indRow0;
    for (auto& l : inds)
    {
        int ia = idx (l.a), ib = idx (l.b);
        if (ia >= 0) { g (ia, row) += 1.0; g (row, ia) += 1.0; }
        if (ib >= 0) { g (ib, row) -= 1.0; g (row, ib) -= 1.0; }
        if (! dc)
        {
            g (row, row) = -2.0 * l.val / T;
            Rs[(size_t) (row * nStates + st)] = 1.0;
        }
        else
            g (row, row) = -1e-9;  // tiny series R keeps DC matrix regular
        ++st; ++row;
    }
    row = vsrcRow0;
    for (auto& v : vsrcs)
    {
        int ia = idx (v.a), ib = idx (v.b);
        if (ia >= 0) { g (ia, row) += 1.0; g (row, ia) += 1.0; }
        if (ib >= 0) { g (ib, row) -= 1.0; g (row, ib) -= 1.0; }
        Ru[(size_t) (row * nInputs + v.input)] = 1.0;
        ++row;
    }
    for (auto& s : isrcs)
    {
        int ia = idx (s.a), ib = idx (s.b);
        if (ia >= 0) Ru[(size_t) (ia * nInputs + s.input)] -= 1.0;
        if (ib >= 0) Ru[(size_t) (ib * nInputs + s.input)] += 1.0;
    }
    row = xfRow0;
    for (auto& xf : xfmrs)
    {
        const int eRow = row + (int) xf.size();
        for (auto& w : xf)
        {
            int ia = idx (w.a), ib = idx (w.b);
            if (ia >= 0) { g (ia, row) += 1.0; g (row, ia) += 1.0; }
            if (ib >= 0) { g (ib, row) -= 1.0; g (row, ib) -= 1.0; }
            g (row, eRow) = -w.turns;
            g (eRow, row) = w.turns;
            ++row;
        }
        ++row; // e row
    }
    for (int m = 0; m < nCurr; ++m)
    {
        int ia = idx (currs[(size_t) m].first), ib = idx (currs[(size_t) m].second);
        if (ia >= 0) Nm[(size_t) (ia * nCurr + m)] -= 1.0;
        if (ib >= 0) Nm[(size_t) (ib * nCurr + m)] += 1.0;
    }
}

void Circuit::prepare (double sampleRate)
{
    fs = sampleRate;
    nNodes = (int) nodeNames.size();
    int n = nNodes - 1;
    indRow0 = n;  n += (int) inds.size();
    vsrcRow0 = n; n += (int) vsrcs.size();
    xfRow0 = n;
    for (auto& xf : xfmrs) n += (int) xf.size() + 1;
    nUnk = n;
    nStates = (int) (caps.size() + inds.size());

    s.assign ((size_t) nStates, 0.0);
    sNew.assign ((size_t) nStates, 0.0);
    vPort.assign ((size_t) nPorts, 0.0);
    iCurr.assign ((size_t) nCurr, 0.0);
    Jf.assign ((size_t) (nCurr * nPorts), 0.0);
    Jn.assign ((size_t) (nPorts * nPorts), 0.0);
    F.assign ((size_t) nPorts, 0.0);
    dv.assign ((size_t) nPorts, 0.0);
    p.assign ((size_t) nPorts, 0.0);
    pivN.assign ((size_t) nPorts, 0);
    vPrev.assign ((size_t) nPorts, 0.0);
    pPrev.assign ((size_t) nPorts, 0.0);
    dvPred.assign ((size_t) nPorts, 0.0);
    JnPrev.assign ((size_t) (nPorts * nPorts), 0.0);
    pivPrev.assign ((size_t) nPorts, 0);
    dirty = true;
    rebuild();
}

// Multiply helper: out[r x c] = M1[r x n] * M2[n x c] (M2 given as column-major-ish via accessor)
void Circuit::rebuild()
{
    const int n = nUnk;
    // work buffers are members so that a knob move does not allocate on the audio thread
    std::vector<double>& G = wG; std::vector<double>& Rs = wRs; std::vector<double>& Ru = wRu; std::vector<double>& Nm = wNm;
    std::vector<int>& piv = wPiv;

    auto reduce = [&] (bool dc) -> std::vector<double>&
    {
        assemble (dc, G, Rs, Ru, Nm);
        if (! luDecompose (G, piv, n))
            throw std::runtime_error ("singular MNA matrix in " + name);
        const int nCols = nStates + nInputs + nCurr;
        // T = G^-1 [Rs Ru Nm], stored column-major: T[c*n + r]
        std::vector<double>& T = wT;
        T.assign ((size_t) (n * nCols), 0.0);
        for (int c = 0; c < nCols; ++c)
        {
            double* col = &T[(size_t) (c * n)];
            for (int r = 0; r < n; ++r)
            {
                if (c < nStates)               col[r] = Rs[(size_t) (r * nStates + c)];
                else if (c < nStates + nInputs) col[r] = Ru[(size_t) (r * nInputs + c - nStates)];
                else                           col[r] = Nm[(size_t) (r * nCurr + c - nStates - nInputs)];
            }
            luSolve (G, piv, n, col);
        }
        return T;
    };

    auto nodeVal = [&] (const double* col, int nd) { return nd == 0 ? 0.0 : col[nd - 1]; };

    // ---------------- transient
    {
        std::vector<double>& T = reduce (false);
        auto colPtr = [&] (int c) { return &T[(size_t) (c * n)]; };

        auto proj = [&] (std::vector<double>& out, int rows, int c0, int nc, auto rowFn)
        {
            out.assign ((size_t) (rows * nc), 0.0);
            for (int c = 0; c < nc; ++c)
            {
                const double* col = colPtr (c0 + c);
                for (int r = 0; r < rows; ++r) out[(size_t) (r * nc + c)] = rowFn (r, col);
            }
        };
        auto portRow = [&] (int r, const double* col)
        { return nodeVal (col, ports[(size_t) r].first) - nodeVal (col, ports[(size_t) r].second); };
        auto outRow = [&] (int r, const double* col)
        {
            const Out& o = outputs[(size_t) r];
            if (o.kind == 0) return nodeVal (col, o.a) - nodeVal (col, o.b);
            for (size_t k = 0; k < vsrcs.size(); ++k)
                if (vsrcs[k].input == o.a) return col[vsrcRow0 + (int) k];
            return 0.0;
        };
        const double Ts = 1.0 / fs;
        const int nc = (int) caps.size();
        auto stateRow = [&] (int r, const double* col)
        {
            if (r < nc)
            {
                const auto& c = caps[(size_t) r];
                return 2.0 * (2.0 * c.val / Ts) * (nodeVal (col, c.a) - nodeVal (col, c.b));
            }
            const auto& l = inds[(size_t) (r - nc)];
            const double Z = 2.0 * l.val / Ts;
            return -(nodeVal (col, l.a) - nodeVal (col, l.b)) - Z * col[indRow0 + r - nc];
        };

        const int nOut = (int) outputs.size();
        proj (A, nStates, 0, nStates, stateRow);
        for (int r = 0; r < nc; ++r) A[(size_t) (r * nStates + r)] -= 1.0;   // Qs (caps: -1, inductors: 0)
        proj (B, nStates, nStates, nInputs, stateRow);
        proj (Cm, nStates, nStates + nInputs, nCurr, stateRow);
        proj (Ds, nPorts, 0, nStates, portRow);
        proj (Eu, nPorts, nStates, nInputs, portRow);
        proj (K, nPorts, nStates + nInputs, nCurr, portRow);
        proj (Ys, nOut, 0, nStates, outRow);
        proj (Yu, nOut, nStates, nInputs, outRow);
        proj (Yi, nOut, nStates + nInputs, nCurr, outRow);

        const int Z = nStates + nInputs + nCurr;
        W.assign ((size_t) ((nOut + nStates) * Z), 0.0);
        for (int r = 0; r < nOut + nStates; ++r)
        {
            double* row = &W[(size_t) (r * Z)];
            const bool isOut = r < nOut;
            const int rr = isOut ? r : r - nOut;
            for (int c = 0; c < nStates; ++c) row[c] = isOut ? Ys[(size_t) (rr * nStates + c)] : A[(size_t) (rr * nStates + c)];
            for (int c = 0; c < nInputs; ++c) row[nStates + c] = isOut ? Yu[(size_t) (rr * nInputs + c)] : B[(size_t) (rr * nInputs + c)];
            for (int c = 0; c < nCurr; ++c) row[nStates + nInputs + c] = isOut ? Yi[(size_t) (rr * nCurr + c)] : Cm[(size_t) (rr * nCurr + c)];
        }
        zBuf.assign ((size_t) Z, 0.0);
    }
    dirty = false;
    haveJ = false;   // matrices changed: the stored Jacobian is stale
}

void Circuit::evalDevices (const double* v, double* i, double* J) const
{
    std::fill (J, J + nCurr * nPorts, 0.0);
    double tmpJ[64];
    for (auto& d : devices)
    {
        const int np = d->numPorts(), nc = d->numCurrents();
        d->eval (v + d->portOffset, i + d->currentOffset, tmpJ);
        for (int r = 0; r < nc; ++r)
            for (int c = 0; c < np; ++c)
                J[(size_t) ((d->currentOffset + r) * nPorts + d->portOffset + c)] = tmpJ[r * np + c];
    }
}

bool Circuit::newton (const double* pIn, const double* Kmat, double* v, double* i,
                      int iters, double stepLimit)
{
    const int P = nPorts, M = nCurr;
    std::vector<int>& piv = pivN;
    double errPrev = 1e300;
    int backtracks = 0;
    for (int it = 0; it < iters; ++it)
    {
        evalDevices (v, i, Jf.data());
        double err = 0.0;
        for (int r = 0; r < P; ++r)
        {
            double acc = pIn[r] - v[r];
            const double* kr = Kmat + r * M;
            for (int m = 0; m < M; ++m) acc += kr[m] * i[m];
            F[(size_t) r] = acc;
            err = std::max (err, std::abs (acc));
        }
        lastIters = it;
        if (err < tol) return true;
        // backtracking: if the residual grew, retreat halfway along the last step
        if (err > errPrev && backtracks < 4)
        {
            ++backtracks;
            for (int r = 0; r < P; ++r) { dv[(size_t) r] *= 0.5; v[r] -= dv[(size_t) r]; }
            continue;
        }
        errPrev = err;
        backtracks = 0;
        // Jn = K*Jf - I, using the block sparsity of Jf (each current only
        // depends on its own device's ports)
        std::fill (Jn.begin(), Jn.end(), 0.0);
        for (int r = 0; r < P; ++r) { Jn[(size_t) (r * P + r)] = -1.0; dv[(size_t) r] = -F[(size_t) r]; }
        for (auto& d : devices)
        {
            const int np = d->numPorts(), nc = d->numCurrents();
            for (int mi = 0; mi < nc; ++mi)
            {
                const int m = d->currentOffset + mi;
                for (int ci = 0; ci < np; ++ci)
                {
                    const int c = d->portOffset + ci;
                    const double j = Jf[(size_t) (m * P + c)];
                    if (j == 0.0) continue;
                    for (int r = 0; r < P; ++r) Jn[(size_t) (r * P + c)] += Kmat[r * M + m] * j;
                }
            }
        }
        if (! smallFactor (P, Jn, piv)) return false;
        smallLUSolve (P, Jn, piv, dv.data());
        JnPrev = Jn; pivPrev = piv; haveJ = true;   // keep the factorisation for the next sample's predictor
        double mx = 0.0;
        for (int r = 0; r < P; ++r) mx = std::max (mx, std::abs (dv[(size_t) r]));
        const double sc = mx > stepLimit ? stepLimit / mx : 1.0;
        for (int r = 0; r < P; ++r) { dv[(size_t) r] *= sc; v[r] += dv[(size_t) r]; }
        if (mx < tol)
        {
            // converged on the step: update currents to first order instead of re-evaluating
            for (int m = 0; m < M; ++m)
            {
                double acc = 0.0;
                const double* jr = &Jf[(size_t) (m * P)];
                for (int c = 0; c < P; ++c) acc += jr[c] * dv[(size_t) c];
                i[m] += acc;
            }
            lastIters = it;
            return true;
        }
    }
    evalDevices (v, i, Jf.data());
    return false;
}

bool Circuit::solveDC (const double* u, double* yOut)
{
    const int n = nUnk;
    std::vector<double> G, Rs, Ru, Nm;
    std::vector<int> piv;
    assemble (true, G, Rs, Ru, Nm);
    if (! luDecompose (G, piv, n))
        throw std::runtime_error ("singular DC matrix in " + name);

    // x = Tu*u + Ti*i
    std::vector<double> xu ((size_t) n, 0.0);
    for (int r = 0; r < n; ++r)
        for (int c = 0; c < nInputs; ++c) xu[(size_t) r] += Ru[(size_t) (r * nInputs + c)] * u[c];
    luSolve (G, piv, n, xu.data());
    std::vector<double> Ti ((size_t) (n * nCurr), 0.0); // column-major
    for (int c = 0; c < nCurr; ++c)
    {
        double* col = &Ti[(size_t) (c * n)];
        for (int r = 0; r < n; ++r) col[r] = Nm[(size_t) (r * nCurr + c)];
        luSolve (G, piv, n, col);
    }
    auto nodeVal = [&] (const double* col, int nd) { return nd == 0 ? 0.0 : col[nd - 1]; };
    std::vector<double> pu ((size_t) nPorts), Kdc ((size_t) (nPorts * nCurr));
    for (int r = 0; r < nPorts; ++r)
    {
        pu[(size_t) r] = nodeVal (xu.data(), ports[(size_t) r].first) - nodeVal (xu.data(), ports[(size_t) r].second);
        for (int c = 0; c < nCurr; ++c)
        {
            const double* col = &Ti[(size_t) (c * n)];
            Kdc[(size_t) (r * nCurr + c)] = nodeVal (col, ports[(size_t) r].first) - nodeVal (col, ports[(size_t) r].second);
        }
    }

    // Source stepping homotopy
    std::vector<double> pa ((size_t) nPorts);
    std::fill (vPort.begin(), vPort.end(), 0.0);
    bool ok = false;
    const int steps = 40;
    for (int k = 1; k <= steps; ++k)
    {
        const double a = (double) k / steps;
        for (int r = 0; r < nPorts; ++r) pa[(size_t) r] = a * pu[(size_t) r];
        ok = newton (pa.data(), Kdc.data(), vPort.data(), iCurr.data(), 400, 5.0);
    }

    vPrev = vPort;
    haveJ = false;   // the DC Jacobian does not apply to the transient system
    // full DC solution -> initial states
    std::vector<double> x = xu;
    for (int c = 0; c < nCurr; ++c)
        for (int r = 0; r < n; ++r) x[(size_t) r] += Ti[(size_t) (c * n + r)] * iCurr[(size_t) c];

    const double T = 1.0 / fs;
    int st = 0;
    for (auto& c : caps)
        s[(size_t) st++] = (2.0 * c.val / T) * (nodeVal (x.data(), c.a) - nodeVal (x.data(), c.b));
    int row = indRow0;
    for (auto& l : inds)
        s[(size_t) st++] = -(2.0 * l.val / T) * x[(size_t) row++];

    if (yOut)
    {
        for (size_t k = 0; k < outputs.size(); ++k)
        {
            const Out& o = outputs[k];
            if (o.kind == 0) yOut[k] = nodeVal (x.data(), o.a) - nodeVal (x.data(), o.b);
            else
                for (size_t q = 0; q < vsrcs.size(); ++q)
                    if (vsrcs[q].input == o.a) yOut[k] = x[(size_t) vsrcRow0 + q];
        }
    }
    return ok;
}

void Circuit::step (const double* u, double* y)
{
    if (dirty) rebuild();
    const int P = nPorts, M = nCurr, S = nStates, U = nInputs;

    for (int r = 0; r < P; ++r)
    {
        double acc = 0.0;
        const double* d = &Ds[(size_t) (r * S)];
        for (int c = 0; c < S; ++c) acc += d[c] * s[(size_t) c];
        const double* e = &Eu[(size_t) (r * U)];
        for (int c = 0; c < U; ++c) acc += e[c] * u[c];
        p[(size_t) r] = acc;
    }
    if (P > 0)
    {
        // Predictor: one Newton step from the previous solution using the
        // previous sample's factorised Jacobian (no device evaluation needed).
        // Without it (first sample) start from the previous solution.
        for (int r = 0; r < P; ++r) vPrev[(size_t) r] = vPort[(size_t) r];
        if (haveJ && lastConverged)
        {
            for (int r = 0; r < P; ++r) dvPred[(size_t) r] = -(p[(size_t) r] - pPrev[(size_t) r]);
            smallLUSolve (P, JnPrev, pivPrev, dvPred.data());
            for (int r = 0; r < P; ++r) vPort[(size_t) r] += std::clamp (dvPred[(size_t) r], -maxStep, maxStep);
        }
        for (int r = 0; r < P; ++r) pPrev[(size_t) r] = p[(size_t) r];
        // Bounded work per sample (real-time safe): the solver never lets the
        // residual grow, so an unconverged sample is still the best iterate and
        // the next sample continues from it.
        lastConverged = newton (p.data(), K.data(), vPort.data(), iCurr.data(), maxIter, maxStep);
        if (! lastConverged) ++nonConverged;
        totalIterations += lastIters + 1;
        hist[std::min (lastIters + 1, 15)]++;
    }

    // z = [s u i];  [y; s'] = W z  (one contiguous matrix)
    const int Z = S + U + M;
    double* z = zBuf.data();
    for (int c = 0; c < S; ++c) z[c] = s[(size_t) c];
    for (int c = 0; c < U; ++c) z[S + c] = u[c];
    for (int c = 0; c < M; ++c) z[S + U + c] = iCurr[(size_t) c];
    const int Ot = (int) outputs.size();
    const int O = activeOutputs < 0 ? Ot : std::min (activeOutputs, Ot);
    const double* w = W.data();
    for (int r = 0; r < O; ++r)
    {
        const double* a = w + r * Z;
        double acc = 0.0;
        for (int c = 0; c < Z; ++c) acc += a[c] * z[c];
        y[r] = acc;
    }
    for (int r = 0; r < S; ++r)
    {
        const double* a = w + (Ot + r) * Z;
        double acc = 0.0;
        for (int c = 0; c < Z; ++c) acc += a[c] * z[c];
        s[(size_t) r] = acc;
    }
}

} // namespace standel
