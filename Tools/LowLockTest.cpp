// Low Lock test tool: checks the sound processing with a synthetic kick and bass, then saves a screenshot.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <chrono>
#include <iostream>

static int fails = 0;
static juce::String whole (double v) { return juce::String (juce::roundToInt (v)); }
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl; if (! ok) ++fails; }

using Buf = std::vector<float>;
constexpr double twoPi = juce::MathConstants<double>::twoPi;

struct Head : juce::AudioPlayHead
{
    double bpm = 140, ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p; }
};

static Buf makeKick (double fs, double secs, double bpm)
{
    Buf x ((size_t) (fs * secs), 0.0f);
    const double beat = fs * 60.0 / bpm;
    for (double s = 0; s < (double) x.size(); s += beat)
    {
        double ph = 0;
        for (int i = 0; i < (int) (0.35 * fs) && (size_t) (s + i) < x.size(); ++i)
        {
            const double t = i / fs;
            ph += twoPi * (50.0 + 180.0 * std::exp (-t / 0.018)) / fs;
            x[(size_t) (s + i)] += (float) (0.8 * std::sin (ph) * std::exp (-t / 0.11));
        }
    }
    return x;
}

// Bass that restarts its phase on every beat, plus harmonics. hz can alternate per beat.
static Buf makeBass (double fs, double secs, double bpm, double phaseDeg, std::vector<double> hz, bool offbeat = false, float gain = 0.5f)
{
    Buf x ((size_t) (fs * secs), 0.0f);
    const double beat = 60.0 / bpm;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = i / fs; const int b = (int) (t / beat); const double u = t - b * beat;
        const double f = hz[(size_t) b % hz.size()], ph = twoPi * f * u + phaseDeg / 360.0 * twoPi;
        double env = std::min (1.0, std::min (u, beat - u) / 0.004);
        if (offbeat) env = u > beat * 0.5 ? std::min (1.0, std::min (u - beat * 0.5, beat - u) / 0.004) : 0.0;
        x[i] = (float) (gain * env * (std::sin (ph) + 0.3 * std::sin (2 * ph) + 0.1 * std::sin (5 * ph)));
    }
    return x;
}

static void run (LowLockProcessor& p, double fs, int block, const Buf& bassL, const Buf& bassR, const Buf& kick, Buf& outL, Buf& outR, Head* head = nullptr)
{
    p.setPlayHead (head);
    p.setRateAndBufferSizeDetails (fs, block);
    p.prepareToPlay (fs, block);
    outL.assign (bassL.size(), 0.0f); outR = outL;
    juce::MidiBuffer midi;
    for (size_t s = 0; s < bassL.size(); s += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, bassL.size() - s);
        juce::AudioBuffer<float> b (4, n);
        for (int i = 0; i < n; ++i)
        { b.setSample (0, i, bassL[s + (size_t) i]); b.setSample (1, i, bassR[s + (size_t) i]); b.setSample (2, i, kick[s + (size_t) i]); b.setSample (3, i, kick[s + (size_t) i]); }
        if (head) head->ppq = (double) s / fs * head->bpm / 60.0;
        p.processBlock (b, midi);
        p.pollAuto();
        for (int i = 0; i < n; ++i) { outL[s + (size_t) i] = b.getSample (0, i); outR[s + (size_t) i] = b.getSample (1, i); }
    }
}

static double toDb (double x) { return 20.0 * std::log10 (std::max (1e-12, x)); }

static Buf sine (double fs, double secs, double hz)
{ Buf x ((size_t) (fs * secs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.5 * std::sin (twoPi * hz * (double) i / fs)); return x; }

// Size and phase of one frequency in the steady part of a signal
static std::complex<double> bin (const Buf& x, double fs, double hz)
{
    std::complex<double> s = 0; double w = 0; const size_t a = x.size() / 3;
    for (size_t i = a; i < x.size(); ++i)
    { const double h = 0.5 - 0.5 * std::cos (twoPi * (double) (i - a) / (double) (x.size() - a)); s += h * x[i] * std::polar (1.0, -twoPi * hz * (double) i / fs); w += h; }
    return 2.0 * s / w;
}

static double lowRms (const Buf& bass, const Buf& kick, double fs, int lat, double from)
{
    ll::LowPass4 lp; lp.prepare (fs, 180.0); double e = 0; int c = 0;
    for (size_t i = (size_t) lat; i < bass.size(); ++i)
    { const double y = lp.process (bass[i] + kick[i - (size_t) lat]); if (i > from * fs) { e += y * y; ++c; } }
    return std::sqrt (e / c);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double fs = 48000, bpm = 140;
    Buf l, r;

    std::cout << "Transparent by default" << std::endl;
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        LowLockProcessor p;
        const auto k = makeKick (rate, 1.5, bpm), b = makeBass (rate, 1.5, bpm, 70, { 50 });
        Buf b2 = b; for (auto& x : b2) x *= -0.6f;
        run (p, rate, 512, b, b2, k, l, r);
        const auto lat = (size_t) p.getLatencySamples();
        double err = 0; for (size_t i = lat; i < l.size(); ++i) err = std::max ({ err, (double) std::abs (l[i] - b[i - lat]), (double) std::abs (r[i] - b2[i - lat]) });
        check (err < 2e-6, juce::String (rate / 1000, 1) + " kHz: error " + whole (toDb (err)) + " dB, latency " + juce::String (1000.0 * (double) lat / rate, 1) + " ms");
    }

    std::cout << "Rotation and delay" << std::endl;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        double worstMag = 0, worstPh = 0;
        for (double hz : { 25.0, 30.0, 40.0, 60.0, 100.0, 440.0, 5000.0 })
        {
            LowLockProcessor p; p.setValue ("rotate", 90); p.setValue ("delay", 3.0);
            const auto x = sine (rate, 3.0, hz); const Buf none (x.size(), 0.0f);
            run (p, rate, 480, x, x, none, l, r);
            const auto h = bin (l, rate, hz) / bin (x, rate, hz);
            const double want = -90.0 - 360.0 * hz * (p.getLatencySamples() / rate + p.value ("delay") * 0.001);
            const double e = std::remainder (std::arg (h) * 360.0 / twoPi - want, 360.0);
            worstMag = std::max (worstMag, std::abs (toDb (std::abs (h)))); worstPh = std::max (worstPh, std::abs (e));
        }
        check (worstMag < 0.2 && worstPh < 1.0, juce::String (rate / 1000, 1) + " kHz, 25 Hz to 5 kHz: level error " + juce::String (worstMag, 3) + " dB, phase error " + juce::String (worstPh, 2) + " deg");
    }

    std::cout << "AUTO LOCK on basses with a bad phase" << std::endl;
    const auto kick = makeKick (fs, 14, bpm);
    double worstAfter = 100, worstGain = 100, biggest = -100;
    for (int deg = 0; deg < 360; deg += 45)
    {
        const auto bass = makeBass (fs, 14, bpm, deg, { 50 });
        LowLockProcessor p; p.setValue ("autoDuck", 0); p.setValue ("autoLevel", 0);
        run (p, fs, 512, bass, bass, kick, l, r);
        const int lat = p.getLatencySamples(); const double before = lowRms (l, kick, fs, lat, 6);
        p.startAuto();
        juce::MidiBuffer m; 
        {
            // feed 6 s without a new prepare
            for (size_t s = 0; s + 512 <= (size_t) (6 * fs); s += 512)
            { juce::AudioBuffer<float> b (4, 512); for (int i = 0; i < 512; ++i) { b.setSample (0, i, bass[s + (size_t) i]); b.setSample (1, i, bass[s + (size_t) i]); b.setSample (2, i, kick[s + (size_t) i]); b.setSample (3, i, kick[s + (size_t) i]); } p.processBlock (b, m); p.pollAuto(); }
        }
        const auto res = p.lastResult;
        run (p, fs, 512, bass, bass, kick, l, r);
        const double gain = toDb (lowRms (l, kick, fs, lat, 6) / before);
        float live = 0; for (auto& h : p.hitScore) live += h.load() / 8;
        std::cout << "        bass at " << deg << " deg: " << whole (res.before) << "% -> " << whole (res.after) << "% (meter " << whole (live) << "%), delay "
                  << juce::String (p.value ("delay"), 2) << " ms, rotate " << juce::String (p.value ("rotate"), 0) << (p.value ("flip") > 0.5f ? ", flipped" : "") << ", low end " << juce::String (gain, 1) << " dB" << std::endl;
        worstAfter = std::min (worstAfter, (double) live); worstGain = std::min (worstGain, gain); biggest = std::max (biggest, gain);
    }
    check (worstAfter > 80, "every start phase ends in phase (lowest meter " + whole (worstAfter) + "%)");
    check (worstGain > -0.3, "low end never gets weaker (worst " + juce::String (worstGain, 1) + ", best +" + juce::String (biggest, 1) + " dB)");

    auto autoOn = [&] (LowLockProcessor& p, const Buf& bass, const Buf& k)
    {
        p.setRateAndBufferSizeDetails (fs, 512); p.prepareToPlay (fs, 512); p.startAuto(); juce::MidiBuffer m;
        for (size_t s = 0; s + 512 <= (size_t) (9 * fs) && p.isListening(); s += 512)
        { juce::AudioBuffer<float> b (4, 512); for (int i = 0; i < 512; ++i) { b.setSample (0, i, bass[s + (size_t) i]); b.setSample (1, i, bass[s + (size_t) i]); b.setSample (2, i, k[s + (size_t) i]); b.setSample (3, i, k[s + (size_t) i]); } p.processBlock (b, m); p.pollAuto(); }
    };
    std::cout << "AUTO LOCK on other material" << std::endl;
    {
        LowLockProcessor p; autoOn (p, makeBass (fs, 14, bpm, 200, { 50 }), kick);
        check (p.lastResult.ok && p.value ("amount") > 50 && p.value ("length") > 100 && p.value ("length") < 430, "full auto: duck " + juce::String (p.value ("amount"), 0) + "%, " + juce::String (p.value ("length"), 0) + " ms, hold " + juce::String (p.value ("hold"), 0) + "%, curve " + juce::String (p.value ("curve"), 2) + ", level " + juce::String (p.value ("gain"), 1) + " dB");
        p.undoAuto(); check (p.value ("amount") == 0 && p.value ("rotate") == 0 && p.value ("gain") == 0, "UNDO AUTO puts everything back");
    }
    { LowLockProcessor p; autoOn (p, makeBass (fs, 14, bpm, 200, { 50 }, true), kick); check (p.lastResult.ok && ! p.lastResult.overlap && p.value ("amount") == 0 && p.value ("rotate") == 0, "offbeat bass is left alone: " + p.status); }
    { LowLockProcessor p; autoOn (p, makeBass (fs, 14, bpm, 200, { 41, 55, 73, 49 }), kick); check (p.lastResult.ok, "changing notes: " + whole (p.lastResult.before) + "% -> " + whole (p.lastResult.after) + "%, " + p.status); }
    { LowLockProcessor p; p.setValue ("type", 4); autoOn (p, makeBass (fs, 14, bpm, 200, { 50 }), kick); check (p.lastResult.ok && p.value ("amount") == 0 && p.value ("length") == 200, "808 type leaves the duck alone"); }
    { LowLockProcessor p; p.setValue ("amount", 33); p.setValue ("autoDuck", 0); autoOn (p, makeBass (fs, 14, bpm, 200, { 50 }), kick); check (std::abs (p.value ("amount") - 33) < 0.1, "AUTO off on a panel keeps your settings"); }
    { LowLockProcessor p; autoOn (p, makeBass (fs, 14, bpm, 200, { 50 }), Buf (kick.size(), 0.0f)); check (! p.lastResult.ok && p.statusIsError && p.value ("rotate") == 0, "no kick: " + p.status); }
    { LowLockProcessor p; autoOn (p, Buf (kick.size(), 0.0f), kick); check (! p.lastResult.ok && p.statusIsError, "no bass: " + p.status); }

    std::cout << "Ducking" << std::endl;
    for (int mode = 0; mode < 2; ++mode)
    {
        LowLockProcessor p; Head head; p.setValue ("amount", 100); p.setValue ("length", 200); p.setValue ("hold", 50); p.setValue ("range", 1); p.setValue ("trigger", mode);
        const Buf dc ((size_t) (6 * fs), 0.5f); const auto k = makeKick (fs, 6, bpm);
        run (p, fs, 512, dc, dc, k, l, r, &head);
        const double beat = fs * 60 / bpm; double early = 0, late = 1, worst = 0;
        for (int b = 3; b < 10; ++b)
        {
            const size_t at = (size_t) (b * beat) + (size_t) p.getLatencySamples();
            early = std::max (early, (double) l[at + 24]); worst = std::max (worst, (double) std::abs (l[at + 2400])); late = std::min (late, (double) l[at - 480]);
        }
        check (early < 0.05 && worst < 0.001 && late > 0.499, juce::String (mode ? "every beat" : "from the kick") + ": down when the kick lands (" + juce::String (early * 200, 1) + "% left), back up before the next");
    }
    {
        LowLockProcessor p; p.setValue ("amount", 100); p.setValue ("length", 200); p.setValue ("hold", 80);
        const auto hi = sine (fs, 6, 1000); run (p, fs, 512, hi, hi, makeKick (fs, 6, bpm), l, r);
        double err = 0; const auto lat = (size_t) p.getLatencySamples(); for (size_t i = lat + 24000; i < l.size(); ++i) err = std::max (err, (double) std::abs (l[i] - hi[i - lat]));
        check (toDb (err / 0.5) < -50, "Lows only leaves 1 kHz alone (" + whole (toDb (err / 0.5)) + " dB change)");
    }

    std::cout << "Hosting" << std::endl;
    {
        const auto bass = makeBass (fs, 5, bpm, 100, { 50 }); const auto k = makeKick (fs, 5, bpm); Buf ref; bool same = true;
        for (int block : { 512, 1, 37, 2048 })
        {
            LowLockProcessor p; p.setValue ("rotate", 60); p.setValue ("delay", -4); p.setValue ("amount", 80); p.setValue ("mono", 1);
            run (p, fs, block, bass, bass, k, l, r); if (ref.empty()) ref = l; else for (size_t i = 0; i < l.size(); ++i) same = same && std::abs (l[i] - ref[i]) < 1e-6f;
        }
        check (same, "same sound at every buffer size (1, 37, 512, 2048)");
        LowLockProcessor p; p.setValue ("mono", 1); const auto lo = sine (fs, 3, 50); Buf inv = lo; for (auto& x : inv) x = -x;
        run (p, fs, 512, lo, inv, Buf (lo.size(), 0.0f), l, r); check (toDb (std::abs (bin (l, fs, 50)) / 0.5) < -40, "MONO SUB removes stereo at 50 Hz (" + whole (toDb (std::abs (bin (l, fs, 50)) / 0.5)) + " dB)");
        const auto h2 = sine (fs, 3, 300); inv = h2; for (auto& x : inv) x = -x; run (p, fs, 512, h2, inv, Buf (h2.size(), 0.0f), l, r); check (std::abs (toDb (std::abs (bin (l, fs, 300)) / 0.5)) < 0.1, "and keeps it at 300 Hz");
        LowLockProcessor a, b; a.setValue ("rotate", -47); a.setValue ("length", 333); a.setValue ("type", 2); juce::MemoryBlock mb; a.getStateInformation (mb); b.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (b.value ("rotate") + 47) < 0.1 && std::abs (b.value ("length") - 333) < 0.1 && (int) b.value ("type") == 2, "settings come back with the set");
        LowLockProcessor c; c.setValue ("rotate", 90); c.setValue ("amount", 100); c.setValue ("gain", 6); c.setValue ("flip", 1); c.setValue ("bypass", 1); run (c, fs, 512, bass, bass, k, l, r);
        double err = 0; const auto lat = (size_t) c.getLatencySamples(); for (size_t i = lat + 2048; i < l.size(); ++i) err = std::max (err, (double) std::abs (l[i] - bass[i - lat])); check (err < 2e-5, "BYPASS plays the original, still in time");
        LowLockProcessor q; q.setRateAndBufferSizeDetails (fs, 512); q.prepareToPlay (fs, 512); juce::MidiBuffer m; juce::AudioBuffer<float> buf (4, 512); float last = 0, jump = 0; const auto s50 = sine (fs, 4, 50);
        for (int n = 0; n < 370; ++n) { for (int i = 0; i < 512; ++i) { buf.setSample (0, i, s50[(size_t) (n * 512 + i)]); buf.setSample (1, i, s50[(size_t) (n * 512 + i)]); buf.setSample (2, i, 0); buf.setSample (3, i, 0); } if (n > 50) q.setValue ("rotate", (n * 7) % 180 - 90); if (n == 200) q.setValue ("flip", 1); q.processBlock (buf, m); for (int i = 0; i < 512; ++i) { jump = std::max (jump, std::abs (buf.getSample (0, i) - last)); last = buf.getSample (0, i); } }
        check (jump < 0.012f, "no clicks while turning knobs (largest step " + juce::String (jump, 4) + ")");
        const auto t0 = std::chrono::steady_clock::now(); LowLockProcessor cpu; cpu.setValue ("amount", 80); run (cpu, fs, 128, kick, kick, kick, l, r);
        const double t = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); check (t / 14.0 < 0.2, "CPU here: " + juce::String (100.0 * t / 14.0, 1) + "% of one core");
    }

    {
        LowLockProcessor p; p.setRateAndBufferSizeDetails (fs, 64); p.prepareToPlay (fs, 64); juce::MidiBuffer m; juce::AudioBuffer<float> b (4, 64); std::vector<double> ms;
        for (int n = 0; n < 4000; ++n) { b.clear(); if (n % 8 == 0) p.setValue ("rotate", n % 90); const auto a = std::chrono::steady_clock::now(); p.processBlock (b, m); ms.push_back (1000.0 * std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count()); }
        std::sort (ms.begin(), ms.end()); std::cout << "        turning a knob at a 64-sample buffer: typical heavy block " << juce::String (ms[3750], 2) << " ms of 1.33 ms available" << std::endl;
    }

    // Screenshots
    const juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "out")); dir.createDirectory();
    for (int shot = 0; shot < 3; ++shot)
    {
        LowLockProcessor p; const auto bass = makeBass (fs, 14, bpm, 200, { 50 });
        if (shot == 0) autoOn (p, bass, kick);
        if (shot == 1) { p.setRateAndBufferSizeDetails (fs, 512); p.prepareToPlay (fs, 512); p.startAuto(); }
        if (shot < 2) { juce::MidiBuffer m; const size_t len = shot == 0 ? (size_t) (6 * fs) : (size_t) (2.6 * fs);
            for (size_t s = 0; s + 512 <= len; s += 512) { juce::AudioBuffer<float> b (4, 512); for (int i = 0; i < 512; ++i) { b.setSample (0, i, bass[s + (size_t) i]); b.setSample (1, i, bass[s + (size_t) i]); b.setSample (2, i, kick[s + (size_t) i]); b.setSample (3, i, kick[s + (size_t) i]); } p.processBlock (b, m); } }
        std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
        const auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.5f);
        const auto f = dir.getChildFile (juce::StringArray { "locked.png", "listening.png", "empty.png" }[shot]); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
    }
    std::cout << (fails ? juce::String (fails) + " FAILED" : juce::String ("ALL PASSED")) << std::endl;
    return fails;
}
