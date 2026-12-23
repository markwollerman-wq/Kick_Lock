#include "PluginProcessor.h"
#include "PluginEditor.h"

LowLockProcessor::LowLockProcessor()
    : juce::AudioProcessor (BusesProperties()
          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
          .withInput  ("Kick",   juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "LowLock", layout())
{
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (params.getParameter ("bypass"));
    for (auto& h : hitScore) h = -2.0f;
    startTimerHz (20);
}

LowLockProcessor::~LowLockProcessor() { stopTimer(); }

juce::AudioProcessorValueTreeState::ParameterLayout LowLockProcessor::layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto num = [&l] (const char* id, const char* name, float lo, float hi, float step, float def, const char* unit)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID (id, 1), name, NormalisableRange<float> (lo, hi, step), def,
                                                      AudioParameterFloatAttributes().withLabel (unit)));
    };
    auto flag = [&l] (const char* id, const char* name, bool def)
    { l.add (std::make_unique<AudioParameterBool> (ParameterID (id, 1), name, def)); };
    auto pick = [&l] (const char* id, const char* name, StringArray items)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID (id, 1), name, items, 0)); };

    num ("delay",  "Delay",  -10.0f, 10.0f, 0.01f, 0.0f, "ms");
    num ("rotate", "Rotate", -180.0f, 180.0f, 0.1f, 0.0f, "deg");
    flag ("flip", "Polarity Flip", false);
    num ("amount", "Duck Amount", 0.0f, 100.0f, 0.1f, 0.0f, "%");
    num ("length", "Duck Length", 40.0f, 600.0f, 0.1f, 200.0f, "ms");
    num ("hold",   "Duck Hold", 0.0f, 80.0f, 0.1f, 15.0f, "%");
    num ("curve",  "Duck Curve", 0.3f, 4.0f, 0.01f, 1.0f, "");
    pick ("trigger", "Duck Trigger", { "Kick", "Every beat" });
    pick ("range",   "Duck Range", { "Lows only", "Whole bass" });
    num ("split",  "Lows Below", 60.0f, 400.0f, 1.0f, 150.0f, "Hz");
    num ("gain",   "Bass Level", -12.0f, 12.0f, 0.1f, 0.0f, "dB");
    flag ("mono", "Mono Sub", false);
    pick ("type", "Bass Type", { "Free", "Rolling", "Offbeat", "Sustain", "808" });
    flag ("autoPhase", "Auto Sets Phase", true);
    flag ("autoDuck",  "Auto Sets Duck", true);
    flag ("autoLevel", "Auto Sets Level", true);
    flag ("bypass", "Bypass", false);
    return l;
}

bool LowLockProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto main = b.getMainInputChannelSet();
    if (main != b.getMainOutputChannelSet()) return false;
    if (main != juce::AudioChannelSet::mono() && main != juce::AudioChannelSet::stereo()) return false;
    if (b.inputBuses.size() > 1)
    {
        const auto& side = b.inputBuses.getReference (1);
        return side.isDisabled() || side == juce::AudioChannelSet::mono() || side == juce::AudioChannelSet::stereo();
    }
    return true;
}

ll::DuckShape LowLockProcessor::duckShape() const
{
    return { value ("amount") * 0.01f, value ("length"), value ("hold") * 0.01f, value ("curve") };
}

void LowLockProcessor::prepareToPlay (double sampleRate, int)
{
    fs = sampleRate;
    aligner.prepare (fs);
    setLatencySamples (aligner.latency());
    kickDelay.assign ((size_t) aligner.latency(), 0.0f);
    kickPos = 0;
    detector.prepare (fs);
    for (auto* f : { &inKickLp, &inBassLp, &outKickLp, &outBassLp }) f->prepare (fs, 180.0);
    pending.assign (64, 0);
    pendingRead = pendingWrite = showRead = 0;
    now = 0;
    duckStart = -1;
    duckGain = 1.0f;
    gainCoef = (float) (1.0 - std::exp (-1.0 / (0.001 * fs)));
    meterRel = (float) std::exp (-1.0 / (0.25 * fs));
    preSamples = (int) (ll::kPreMs * 0.001 * fs);
    decim = juce::jmax (1, juce::roundToInt (fs / 3000.0));
    decimPos = 0;
    scopeRate = fs / decim;
    bassGain.reset (fs, 0.03);
    bassGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (value ("gain")) * (value ("flip") > 0.5f ? -1.0f : 1.0f));
    wet.reset (fs, 0.02);
    wet.setCurrentAndTargetValue (value ("bypass") > 0.5f ? 0.0f : 1.0f);
    hitAge = -1;

    state = idle;
    progress = 0.0f;
    capture.rate = fs / decim;
    captureMin = (size_t) (4.0 * capture.rate);
    captureMax = (size_t) (8.0 * capture.rate);
    capture.kick.assign (captureMax, 0.0f);
    capture.bass.assign (captureMax, 0.0f);
    capture.hits.clear();
    capture.hits.reserve (256);
    captureLen = 0;
}

void LowLockProcessor::finishHit()
{
    if (hitAge < 0) return;
    hitAge = -1;
    float score = -1.0f;
    if (sumBB > 1.0e-7 && sumBB > 0.01 * sumKK) score = (float) (50.0 + 50.0 * sumKB / juce::jmax (1.0e-20, sumAll));
    const int c = hitCount.load();
    hitScore[(size_t) (c % mapSize)] = score;
    hitCount = c + 1;
}

void LowLockProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (kickDelay.empty()) return;
    auto main = getBusBuffer (buffer, false, 0);
    const int numSamples = buffer.getNumSamples(), numCh = main.getNumChannels();
    if (numCh == 0) return;

    const float* k0 = nullptr; const float* k1 = nullptr;
    if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
    {
        auto side = getBusBuffer (buffer, true, 1);
        if (side.getNumChannels() > 0) { k0 = side.getReadPointer (0); k1 = side.getReadPointer (side.getNumChannels() > 1 ? 1 : 0); }
    }
    float* l = main.getWritePointer (0);
    float* r = numCh > 1 ? main.getWritePointer (1) : nullptr;

    const bool on = value ("bypass") < 0.5f;
    const ll::AlignSettings align = on ? ll::AlignSettings { value ("delay"), value ("rotate"), value ("split"), value ("mono") > 0.5f }
                                       : ll::AlignSettings { 0.0, 0.0, value ("split"), false };
    const auto duck = duckShape();
    const bool lowsOnly = value ("range") < 0.5f, beatMode = value ("trigger") > 0.5f;
    bassGain.setTargetValue (juce::Decibels::decibelsToGain (value ("gain")) * (value ("flip") > 0.5f ? -1.0f : 1.0f));
    wet.setTargetValue (on ? 1.0f : 0.0f);

    // Host position, moved back by our own delay so the duck lands on the beat you hear
    bool playing = false; double ppq = 0, bpm = 120;
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
        {
            playing = p->getIsPlaying();
            bpm = juce::jlimit (20.0, 999.0, p->getBpm().orFallback (120.0));
            ppq = p->getPpqPosition().orFallback (0.0);
        }
    const double beatMs = 60000.0 / bpm, beatStep = bpm / (60.0 * fs);
    const double ppqOut = ppq - (aligner.latency() - preSamples) * beatStep;
    const int latency = aligner.latency();
    float km = kickMeter.load(), bm = bassMeter.load();

    for (int i = 0; i < numSamples; ++i)
    {
        const float inL = l[i], inR = r != nullptr ? r[i] : inL;
        const float m = 0.5f * (inL + inR), s = 0.5f * (inL - inR);
        const float kick = k0 != nullptr ? 0.5f * (k0[i] + k1[i]) : 0.0f;
        km = juce::jmax (std::abs (kick), km * meterRel);
        bm = juce::jmax (std::abs (m), bm * meterRel);

        const bool hit = detector.process (kick);
        if (hit)
        {
            pending[pendingWrite % pending.size()] = now + latency;
            ++pendingWrite;
        }

        // Kick runs through the same delay, so the display and the duck line up with the bass
        const float kickOut = kickDelay[(size_t) kickPos];
        kickDelay[(size_t) kickPos] = kick;
        if (++kickPos == latency) kickPos = 0;

        float fm, fsd, lm, ls;
        aligner.process (m, s, fm, fsd, lm, ls, align);

        // Duck
        double ms = -1.0;
        if (beatMode)
        {
            if (playing)
            {
                const double beat = ppqOut + i * beatStep;
                ms = (beat - std::floor (beat)) * beatMs;
            }
        }
        else
        {
            while (pendingRead < pendingWrite && pending[pendingRead % pending.size()] - preSamples <= now)
                duckStart = pending[pendingRead++ % pending.size()] - preSamples;
            if (duckStart >= 0) ms = (double) (now - duckStart) * 1000.0 / fs;
        }
        const float target = duck.gainAt (ms);
        duckGain += (target - duckGain) * gainCoef;
        const float g = 1.0f + (duckGain - 1.0f) * wet.getNextValue();
        const float level = 1.0f + (bassGain.getNextValue() - 1.0f) * wet.getCurrentValue();

        float om, os;
        if (lowsOnly) { om = fm - (1.0f - g) * lm; os = fsd - (1.0f - g) * ls; }
        else          { om = fm * g;               os = fsd * g; }
        om *= level; os *= level;
        l[i] = om + os;
        if (r != nullptr) r[i] = om - os;

        // Low end of both, for the display, the score and AUTO LOCK
        const float ik = inKickLp.process (kick), ib = inBassLp.process (m);
        const float ok = outKickLp.process (kickOut), ob = outBassLp.process (om);
        while (showRead < pendingWrite && pending[showRead % pending.size()] <= now)
        {
            ++showRead;
            finishHit();
            scopePrevHit = scopeHit.load();
            scopeHit = scopeWrite.load();
            hitAge = 0;
            sumKB = sumAll = sumKK = sumBB = 0;
        }
        const int st = state.load (std::memory_order_acquire);
        if (st == listening && hit && capture.hits.size() < capture.hits.capacity()) capture.hits.push_back ((int) captureLen);
        if (++decimPos >= decim)
        {
            decimPos = 0;
            const int w = scopeWrite.load();
            scopeKick[(size_t) (w % scopeSize)] = ok;
            scopeBass[(size_t) (w % scopeSize)] = ob;
            scopeWrite = (w + 1) % (scopeSize * 1024);
            if (hitAge >= 0)
            {
                sumKB += ok * ob; sumAll += std::abs (ok * ob); sumKK += ok * ok; sumBB += ob * ob;
                if (++hitAge > (int) (0.25 * scopeRate.load())) finishHit();
            }
            if (st == listening)
            {
                capture.kick[captureLen] = ik;
                capture.bass[captureLen] = ib;
                ++captureLen;
                progress = juce::jmin (1.0f, (float) captureLen / (float) captureMin);
                // Slow tracks get up to 8 seconds to deliver enough hits
                if (captureLen >= captureMax || (captureLen >= captureMin && capture.hits.size() >= 4))
                    state.store (ready, std::memory_order_release);
            }
        }
        ++now;
    }
    kickMeter = km;
    bassMeter = bm;
}

void LowLockProcessor::startAuto()
{
    if (state.load() != idle) return;
    capture.hits.clear();
    captureLen = 0;
    progress = 0.0f;
    status = "Listening... keep the loop playing.";
    statusIsError = false;
    state.store (listening, std::memory_order_release);
}

void LowLockProcessor::cancelAuto()
{
    state = idle;
    progress = 0.0f;
    status = "Stopped. Nothing was changed.";
    statusIsError = false;
}

void LowLockProcessor::setValue (const juce::String& id, double v)
{
    if (auto* p = params.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) v));
        p->endChangeGesture();
    }
}

void LowLockProcessor::pollAuto()
{
    if (state.load (std::memory_order_acquire) != ready) return;
    ll::Capture c = capture;
    c.kick.resize (captureLen);
    c.bass.resize (captureLen);

    ll::AutoRequest req;
    req.type  = (ll::BassType) (int) value ("type");
    req.align = value ("autoPhase") > 0.5f;
    req.duck  = value ("autoDuck") > 0.5f;
    req.level = value ("autoLevel") > 0.5f;
    req.currentDuck = duckShape();
    auto res = ll::analyse (c, req);

    status = res.message;
    statusIsError = ! res.ok;
    if (res.ok)
    {
        undo.clear();
        for (auto* id : { "delay", "rotate", "flip", "amount", "length", "hold", "curve", "gain" })
            undo.emplace_back (id, value (id));
        hasUndo = true;
        if (req.align && res.overlap)
        {
            setValue ("delay", res.delayMs);
            setValue ("rotate", res.rotateDeg);
            setValue ("flip", res.flip ? 1.0 : 0.0);
        }
        if (req.duck && req.type != ll::BassType::sub808)
        {
            setValue ("amount", res.duck.amount * 100.0);
            setValue ("length", res.duck.lengthMs);
            setValue ("hold", res.duck.hold * 100.0);
            setValue ("curve", res.duck.curve);
        }
        if (req.level) setValue ("gain", res.bassDb);
    }
    lastResult = res;
    progress = 0.0f;
    state.store (idle, std::memory_order_release);
}

void LowLockProcessor::undoAuto()
{
    if (! hasUndo) return;
    for (auto& u : undo) setValue (u.first, u.second);
    hasUndo = false;
    lastResult = {};
    status = "AUTO LOCK undone.";
    statusIsError = false;
}

void LowLockProcessor::resetAll()
{
    if (isListening()) cancelAuto();
    for (auto* p : getParameters())
        if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            q->beginChangeGesture();
            q->setValueNotifyingHost (q->getDefaultValue());
            q->endChangeGesture();
        }
    hasUndo = false;
    lastResult = {};
    status = "Everything is back to default. The bass passes through untouched.";
    statusIsError = false;
}

void LowLockProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = params.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void LowLockProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (params.state.getType())) params.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* LowLockProcessor::createEditor() { return new LowLockEditor (*this); }

#ifndef LL_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LowLockProcessor(); }
#endif
