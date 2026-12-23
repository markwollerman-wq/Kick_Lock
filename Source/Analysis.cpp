#include "Analysis.h"
#include <complex>

namespace ll
{
using cd = std::complex<double>;

// Bass as an analytic signal, so any phase rotation can be tested with one multiply
static std::vector<cd> analytic (const std::vector<float>& x)
{
    const int order = (int) std::ceil (std::log2 ((double) x.size() + 1.0));
    juce::dsp::FFT fft (order);
    const auto n = (size_t) fft.getSize();
    std::vector<juce::dsp::Complex<float>> a (n), b (n);
    for (size_t i = 0; i < x.size(); ++i) a[i] = { x[i], 0.0f };
    fft.perform (a.data(), b.data(), false);
    for (size_t i = 1; i < n; ++i) b[i] *= i < n / 2 ? 2.0f : (i == n / 2 ? 1.0f : 0.0f);
    fft.perform (b.data(), a.data(), true);
    std::vector<cd> out (x.size());
    for (size_t i = 0; i < x.size(); ++i) out[i] = cd (a[i].real(), a[i].imag());
    return out;
}

static double db (double x) { return 20.0 * std::log10 (std::max (1.0e-9, x)); }

// Level of the louder parts, so gaps between notes don't count
static double loudLevel (const std::vector<float>& x, int frame)
{
    std::vector<double> r;
    for (size_t i = 0; i + (size_t) frame <= x.size(); i += (size_t) frame)
    {
        double e = 0;
        for (size_t j = i; j < i + (size_t) frame; ++j) e += (double) x[j] * x[j];
        r.push_back (std::sqrt (e / frame));
    }
    if (r.empty()) return 0.0;
    std::sort (r.begin(), r.end());
    return r[(size_t) ((double) (r.size() - 1) * 0.85)];
}

AutoResult analyse (const Capture& c, const AutoRequest& req)
{
    AutoResult res;
    res.duck = req.currentDuck;
    const int n = (int) std::min (c.kick.size(), c.bass.size());
    const double msToSmp = c.rate * 0.001;
    const int frame = (int) (60.0 * msToSmp);
    const double kickLevel = loudLevel (c.kick, frame), bassLevel = loudLevel (c.bass, frame);

    if (c.hits.size() < 3 || kickLevel < 1.0e-4)
    { res.message = "No kick heard. Set the sidechain to your kick track and press play."; return res; }
    if (bassLevel < 1.0e-4)
    { res.message = "No bass heard. Put Low Lock on the bass track and play a part with bass."; return res; }

    // Average time between kicks
    std::vector<int> gaps;
    for (size_t i = 1; i < c.hits.size(); ++i) gaps.push_back (c.hits[i] - c.hits[i - 1]);
    std::sort (gaps.begin(), gaps.end());
    const int gap = gaps[gaps.size() / 2];
    const int winLen = std::min (gap, (int) (400.0 * msToSmp));

    // Average kick level over time (peak over ~one cycle at 50 Hz)
    std::vector<double> env ((size_t) winLen, 0.0);
    const int cyc = (int) (10.0 * msToSmp);
    for (int h : c.hits)
        for (int t = 0; t < winLen; ++t)
        {
            double p = 0;
            for (int j = std::max (0, h + t - cyc); j <= std::min (n - 1, h + t + cyc); ++j) p = std::max (p, std::abs ((double) c.kick[(size_t) j]));
            env[(size_t) t] += p;
        }
    const auto top = std::max_element (env.begin(), env.end());
    const double peak = std::max (1.0e-9, *top);
    const int topAt = (int) (top - env.begin());
    auto fallsTo = [&] (double level)
    {
        for (int t = topAt; t < winLen; ++t) if (env[(size_t) t] < peak * level) return t;
        return winLen;
    };

    // Is there bass under the kick at all?
    const int body = std::max (1, fallsTo (0.35));
    double under = 0; int cnt = 0;
    for (int h : c.hits)
        for (int t = 0; t < body && h + t < n; ++t) { under += (double) c.bass[(size_t) (h + t)] * c.bass[(size_t) (h + t)]; ++cnt; }
    under = std::sqrt (under / std::max (1, cnt));
    res.overlap = db (under) > db (bassLevel) - 15.0;

    // 1. Ducking, shaped by the kick's own decay
    if (req.duck && req.type != BassType::sub808)
    {
        const double gapMs = gap / msToSmp;
        const double limit = req.type == BassType::rolling ? 0.55 : req.type == BassType::offbeat ? 0.50 : 0.80;
        const double endMs = juce::jlimit (60.0, std::max (60.0, std::min (600.0, gapMs * limit)), fallsTo (0.12) / msToSmp);
        const double holdMs = std::min (fallsTo (0.7) / msToSmp, endMs * 0.5);
        const int halfway = std::min (winLen - 1, (int) ((holdMs + endMs) * 0.5 * msToSmp));
        const double e = juce::jlimit (0.05, 0.95, env[(size_t) halfway] / peak);
        res.duck.lengthMs = (float) endMs;
        res.duck.hold = (float) juce::jlimit (0.0, 0.5, holdMs / endMs);
        res.duck.curve = (float) juce::jlimit (0.5, 3.0, std::log (1.0 - e) / std::log (0.5));
        const double base = req.type == BassType::rolling ? 0.90 : req.type == BassType::sustain ? 0.75 : 0.80;
        res.duck.amount = (float) (res.overlap ? base : 0.0);
    }

    // 2. Phase: best delay + rotation over all hits, weighted by how much bass the duck lets through
    const auto a = analytic (c.bass);
    const int maxD = (int) std::floor (kMaxDelayMs * msToSmp);
    auto weight = [&] (int t) { const double g = res.duck.gainAt (t / msToSmp); return 0.25 + 0.75 * g * g; };

    auto measure = [&] (int d, cd* perHit, double& norm)
    {
        cd sum = 0; double kk = 0, bb = 0;
        for (size_t hi = 0; hi < c.hits.size(); ++hi)
        {
            cd one = 0;
            for (int t = 0; t < winLen; ++t)
            {
                const int k = c.hits[hi] + t, b = k - d;
                if (k >= n || b < 0 || b >= n) continue;
                const double w = weight (t), kv = c.kick[(size_t) k];
                one += w * kv * a[(size_t) b];
                kk += w * kv * kv;
                bb += w * a[(size_t) b].real() * a[(size_t) b].real();
            }
            if (perHit) perHit[hi] = one;
            sum += one;
        }
        norm = std::sqrt (kk * bb) + 1.0e-12;
        return sum;
    };

    // Share of the overlapping low end that adds up instead of cancelling
    auto together = [&] (int d, double rad)
    {
        const cd turn = std::polar (1.0, -rad);
        double sum = 0, all = 0;
        for (int h : c.hits)
            for (int t = 0; t < winLen; ++t)
            {
                const int k = h + t, b = k - d;
                if (k >= n || b < 0 || b >= n) continue;
                const double x = weight (t) * c.kick[(size_t) k] * (a[(size_t) b] * turn).real();
                sum += x; all += std::abs (x);
            }
        return 50.0 + 50.0 * sum / std::max (1.0e-12, all);
    };

    double norm = 1;
    res.before = together (0, 0.0);
    res.after = res.before;

    int bestD = 0; double best = -1;
    for (int d = -maxD; d <= maxD; ++d)
    {
        double nn = 1;
        const cd s = measure (d, nullptr, nn);
        const double score = std::abs (s) / nn * (1.0 - 0.2 * std::abs (d) / (double) maxD);   // prefer the smaller move
        if (score > best) { best = score; bestD = d; }
    }
    std::vector<cd> hits (c.hits.size());
    const cd win = measure (bestD, hits.data(), norm);
    double total = 0;
    for (auto& h : hits) total += std::abs (h);
    res.steadiness = std::abs (win) / std::max (1.0e-12, total);

    if (req.align && res.overlap)
    {
        double deg = std::arg (win) * 180.0 / juce::MathConstants<double>::pi;
        if (deg > 90.0)       { deg -= 180.0; res.flip = true; }
        else if (deg < -90.0) { deg += 180.0; res.flip = true; }
        res.rotateDeg = deg;
        res.delayMs = bestD / msToSmp;
        res.after = together (bestD, std::arg (win));
    }

    // 3. Level: bass sits about 4 dB under the kick in the low end, moved by 6 dB at most
    if (req.level) res.bassDb = juce::jlimit (-6.0, 6.0, db (kickLevel) - 4.0 - db (bassLevel));

    res.ok = true;
    if (! res.overlap)               res.message = "CLEAR: the bass already stays out of the kick's way.";
    else if (req.align && res.after < 70.0)
        res.message = "BEST FIT: the hits want different phases, so one setting can't suit them all. Let the duck do the work.";
    else if (req.align)              res.message = "LOCKED: kick and bass add up.";
    else                             res.message = "DONE. Phase was left as you set it.";
    return res;
}
} // namespace ll
