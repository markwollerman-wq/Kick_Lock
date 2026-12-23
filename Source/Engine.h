#pragma once
// Low Lock engine: linear-phase aligner, kick detector and ducking curve.
#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace ll
{
constexpr double kMaxDelayMs = 10.0;
constexpr double kPreMs      = 3.0;    // the duck starts this long before the kick lands
constexpr double kSubMonoHz  = 100.0;

struct DuckShape
{
    float amount = 0.0f;     // 0..1
    float lengthMs = 200.0f;
    float hold = 0.15f;      // part of the length that stays fully down
    float curve = 1.0f;      // below 1 comes back fast, above 1 comes back late

    // Gain at a given time after the kick
    float gainAt (double ms) const
    {
        if (ms < 0.0 || ms >= lengthMs) return 1.0f;
        const double x = ms / lengthMs;
        const double r = x <= hold ? 0.0 : (x - hold) / std::max (0.001, 1.0 - (double) hold);
        return (float) (1.0 - amount * (1.0 - std::pow (r, (double) curve)));
    }
};

struct AlignSettings
{
    double delayMs = 0.0, rotateDeg = 0.0, crossoverHz = 150.0;
    bool subMono = false;
    bool operator== (const AlignSettings& o) const
    {
        return juce::exactlyEqual (delayMs, o.delayMs) && juce::exactlyEqual (rotateDeg, o.rotateDeg)
            && juce::exactlyEqual (crossoverHz, o.crossoverHz) && subMono == o.subMono;
    }
    bool operator!= (const AlignSettings& o) const { return ! (*this == o); }
};

// 4th-order Butterworth low-pass
class LowPass4
{
public:
    void prepare (double fs, double hz)
    {
        const double q[2] = { 0.54119610, 1.30656296 };
        for (int i = 0; i < 2; ++i)
        {
            const double w = juce::MathConstants<double>::twoPi * hz / fs, c = std::cos (w), a = std::sin (w) / (2.0 * q[i]);
            auto& s = st[(size_t) i];
            s = {};
            s.b0 = (1.0 - c) * 0.5 / (1.0 + a);
            s.a1 = -2.0 * c / (1.0 + a);
            s.a2 = (1.0 - a) / (1.0 + a);
        }
    }
    void reset() { for (auto& s : st) s.z1 = s.z2 = 0.0; }
    float process (float in)
    {
        double x = in + 1.0e-20;
        for (auto& s : st)
        {
            const double y = s.b0 * x + s.z1;
            s.z1 = 2.0 * s.b0 * x - s.a1 * y + s.z2;
            s.z2 = s.b0 * x - s.a2 * y;
            x = y;
        }
        return (float) x;
    }
private:
    struct Stage { double b0 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; };
    std::array<Stage, 2> st;
};

// Finds kick hits. Compares a fast level with a slow one, so a long rumbling tail doesn't re-trigger.
class KickDetector
{
public:
    void prepare (double fs)
    {
        fastRel  = std::exp (-1.0 / (0.020 * fs));
        slowCoef = 1.0 - std::exp (-1.0 / (0.040 * fs));
        peakRel  = std::exp (-1.0 / (3.0 * fs));
        gapLen   = (int) (0.090 * fs);
        reset();
    }
    void reset() { fast = slow = peak = 0.0; since = 1 << 28; }
    bool process (float x)
    {
        const double a = std::abs ((double) x);
        fast = std::max (a, fast * fastRel);
        peak = std::max (a, peak * peakRel);
        const bool hit = since >= gapLen && fast > 0.004 && fast > 2.0 * slow && fast > 0.25 * peak;
        slow += (fast - slow) * slowCoef;
        since = hit ? 0 : std::min (since + 1, 1 << 28);
        return hit;
    }
private:
    double fast = 0, slow = 0, peak = 0, fastRel = 0, slowCoef = 0, peakRel = 0;
    int since = 0, gapLen = 0;
};

// Phase rotation + sub-sample delay + low split + mono sub, all in one linear-phase filter
// (overlap-save). With everything at zero it is a pure delay, so the sound is untouched.
class Aligner
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        const int scale = juce::nextPowerOfTwo ((int) std::ceil (fs / 48000.0 - 0.001));
        hop = 512 * scale;
        size = 8192 * scale;
        half = 2048 * scale;
        centre = half + (int) std::ceil (kMaxDelayMs * 0.001 * fs) + 1;
        fft = std::make_unique<juce::dsp::FFT> (juce::roundToInt (std::log2 (size)));
        for (auto* v : { &histM, &histS }) v->assign ((size_t) size, 0.0f);
        for (auto* v : { &spec, &work, &work2 }) v->assign ((size_t) size, {});
        for (auto& set : kernels) for (auto& k : set) k.assign ((size_t) size / 2 + 1, {});
        for (auto& o : out) o.assign ((size_t) hop, 0.0f);
        current = {};
        active = 0;
        fresh = false;
        build (kernels[0], current);
        reset();
    }
    void reset()
    {
        std::fill (histM.begin(), histM.end(), 0.0f);
        std::fill (histS.begin(), histS.end(), 0.0f);
        for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
        pos = 0;
    }
    int latency() const { return hop + centre; }

    // One sample in; full signal and its low band out, as mid/side
    void process (float m, float s, float& fullM, float& fullS, float& lowM, float& lowS, const AlignSettings& wanted)
    {
        const auto p = (size_t) pos, tail = (size_t) (size - hop + pos);
        histM[tail] = m;
        histS[tail] = s;
        fullM = out[0][p]; lowM = out[1][p]; fullS = out[2][p]; lowS = out[3][p];
        if (++pos == hop) { pos = 0; runHop (wanted); }
    }

private:
    using Cpx = juce::dsp::Complex<float>;
    using Kernels = std::array<std::vector<Cpx>, 4>;     // mid full, side full, mid low, side low

    // Two real signals share one FFT (one as the real part, one as the imaginary part), which halves the work
    void split (const std::vector<Cpx>& z, int b, Cpx& x, Cpx& y) const
    {
        const Cpx p = z[(size_t) b], q = std::conj (z[(size_t) ((size - b) % size)]);
        x = { 0.5f * (p.real() + q.real()), 0.5f * (p.imag() + q.imag()) };
        y = { 0.5f * (p.imag() - q.imag()), 0.5f * (q.real() - p.real()) };
    }
    static Cpx mul (Cpx a, Cpx b) { return { a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real() }; }

    void build (Kernels& ks, const AlignSettings& a)
    {
        constexpr double pi = juce::MathConstants<double>::pi;
        std::fill (work.begin(), work.end(), Cpx());
        std::fill (work2.begin(), work2.end(), Cpx());
        const double ph = a.rotateDeg * pi / 180.0, cs = std::cos (ph), sn = std::sin (ph);
        const double mid = centre + a.delayMs * 0.001 * fs;
        const double wx = 2.0 * pi * a.crossoverHz / fs, wm = 2.0 * pi * std::min (kSubMonoHz, a.crossoverHz) / fs,
                     wmFull = 2.0 * pi * kSubMonoHz / fs;
        const int first = std::max (0, (int) std::ceil (mid - half)), last = (int) std::floor (mid + half);

        // Ideal rotated low-pass with cutoff w (w = pi is the whole signal)
        // Each oscillator steps along with one complex multiply, so moving a knob stays cheap
        struct Osc
        {
            Osc (double freq, double t) : w (freq), z (std::polar (1.0, freq * t)), step (std::polar (1.0, freq)) {}
            double tap (double t, double c, double s) const
            {
                if (std::abs (t) < 1.0e-7) return c * w / juce::MathConstants<double>::pi;
                return (c * z.imag() + s * (1.0 - z.real())) / (juce::MathConstants<double>::pi * t);
            }
            void next() { z *= step; }
            double w; std::complex<double> z, step;
        };
        const double t0 = first - mid;
        Osc oFull (pi, t0), oLow (wx, t0), oMono (wmFull, t0), oMonoLow (wm, t0);
        std::complex<double> hann = std::polar (1.0, pi * t0 / half);
        const auto hannStep = std::polar (1.0, pi / half);
        for (int n = first; n <= last; ++n)
        {
            const double t = n - mid, win = 0.5 + 0.5 * hann.real();
            const double full = win * oFull.tap (t, cs, sn), low = win * oLow.tap (t, cs, sn);
            const auto i = (size_t) n;
            work[i]  = { (float) full, (float) (a.subMono ? full - win * oMono.tap (t, cs, sn) : full) };
            work2[i] = { (float) low,  (float) (a.subMono ? low - win * oMonoLow.tap (t, cs, sn) : low) };
            for (auto* o : { &oFull, &oLow, &oMono, &oMonoLow }) o->next();
            hann *= hannStep;
        }
        fft->perform (work.data(), spec.data(), false);
        for (int b = 0; b <= size / 2; ++b) split (spec, b, ks[0][(size_t) b], ks[1][(size_t) b]);
        fft->perform (work2.data(), spec.data(), false);
        for (int b = 0; b <= size / 2; ++b) split (spec, b, ks[2][(size_t) b], ks[3][(size_t) b]);
    }

    // Filters mid and side with one kernel pair; the result is in work2 (mid = real, side = imaginary)
    void convolve (const std::vector<Cpx>& km, const std::vector<Cpx>& ks)
    {
        for (int b = 0; b <= size / 2; ++b)
        {
            Cpx m, s;
            split (spec, b, m, s);
            const Cpx x = mul (m, km[(size_t) b]), y = mul (s, ks[(size_t) b]);
            work[(size_t) b] = { x.real() - y.imag(), x.imag() + y.real() };
            if (b > 0 && b < size / 2) work[(size_t) (size - b)] = { x.real() + y.imag(), y.real() - x.imag() };
        }
        fft->perform (work.data(), work2.data(), true);
    }

    void runHop (const AlignSettings& wanted)
    {
        for (size_t i = 0; i < (size_t) size; ++i) work[i] = { histM[i], histS[i] };
        fft->perform (work.data(), spec.data(), false);

        const auto offset = (size_t) (size - hop);
        for (size_t o = 0; o < 2; ++o)      // o: 0 = full signal, 1 = low band
        {
            convolve (kernels[(size_t) active][o * 2], kernels[(size_t) active][o * 2 + 1]);
            for (size_t n = 0; n < (size_t) hop; ++n) { out[o][n] = work2[offset + n].real(); out[o + 2][n] = work2[offset + n].imag(); }
        }

        // Settings moved: build the new filter in one hop and crossfade to it in the next.
        // That avoids clicks and spreads the work, so small buffers don't choke.
        if (fresh)
        {
            fresh = false;
            active = 1 - active;
            for (size_t o = 0; o < 2; ++o)
            {
                convolve (kernels[(size_t) active][o * 2], kernels[(size_t) active][o * 2 + 1]);
                for (size_t n = 0; n < (size_t) hop; ++n)
                {
                    const float x = (float) (n + 1) / (float) hop;
                    out[o][n]     += x * (work2[offset + n].real() - out[o][n]);
                    out[o + 2][n] += x * (work2[offset + n].imag() - out[o + 2][n]);
                }
            }
        }
        else if (wanted != current)
        {
            current = wanted;
            build (kernels[(size_t) (1 - active)], current);
            fresh = true;
        }
        std::copy (histM.begin() + hop, histM.end(), histM.begin());
        std::copy (histS.begin() + hop, histS.end(), histS.begin());
    }

    double fs = 48000.0;
    int hop = 512, size = 8192, half = 2048, centre = 0, pos = 0, active = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> histM, histS;
    std::vector<Cpx> spec, work, work2;
    bool fresh = false;
    std::array<Kernels, 2> kernels;
    std::array<std::vector<float>, 4> out;
    AlignSettings current;
};
} // namespace ll
