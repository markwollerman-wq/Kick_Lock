#pragma once
// Low Lock (WOLLER) - plugin processor. Goes on the bass track, with the kick on the sidechain.
#include "Analysis.h"

class LowLockProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    LowLockProcessor();
    ~LowLockProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Low Lock"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    juce::AudioProcessorValueTreeState params;
    float value (const char* id) const { return params.getRawParameterValue (id)->load(); }
    void setValue (const juce::String& id, double v);
    ll::DuckShape duckShape() const;

    // ---- AUTO LOCK
    enum State { idle, listening, ready };
    void startAuto();
    void cancelAuto();
    bool isListening() const { return state.load() != idle; }
    float listenProgress() const { return progress.load(); }
    void pollAuto();                 // runs the analysis once enough has been heard
    void undoAuto();
    bool canUndo() const { return hasUndo; }
    void resetAll();
    ll::AutoResult lastResult;
    juce::String status { "Set the sidechain to your kick, press play, then AUTO LOCK." };
    bool statusIsError = false;

    // ---- for the window (written by the audio thread)
    static constexpr int scopeSize = 8192;
    std::array<std::atomic<float>, scopeSize> scopeKick {}, scopeBass {};
    std::atomic<int> scopeWrite { 0 }, scopeHit { -1 }, scopePrevHit { -1 };
    std::atomic<double> scopeRate { 3000.0 };
    static constexpr int mapSize = 8;
    std::array<std::atomic<float>, mapSize> hitScore {};    // 0..100, or -1 for "no bass here", -2 for empty
    std::atomic<int> hitCount { 0 };
    std::atomic<float> kickMeter { 0 }, bassMeter { 0 };

private:
    void timerCallback() override { pollAuto(); }
    void finishHit();

    juce::AudioParameterBool* bypassParam = nullptr;
    ll::Aligner aligner;
    ll::KickDetector detector;
    ll::LowPass4 inKickLp, inBassLp, outKickLp, outBassLp;
    std::vector<float> kickDelay;
    std::vector<juce::int64> pending;            // upcoming duck start times
    size_t pendingRead = 0, pendingWrite = 0, showRead = 0;
    juce::int64 now = 0, duckStart = -1;
    int kickPos = 0, decim = 16, decimPos = 0, preSamples = 0;
    double fs = 48000.0;
    float duckGain = 1.0f, gainCoef = 0.05f, meterRel = 0.999f;
    juce::SmoothedValue<float> bassGain, wet;
    double sumKB = 0, sumAll = 0, sumKK = 0, sumBB = 0;
    int hitAge = -1;

    ll::Capture capture;
    size_t captureLen = 0, captureMin = 0, captureMax = 0;
    std::atomic<int> state { idle };
    std::atomic<float> progress { 0.0f };
    std::vector<std::pair<juce::String, float>> undo;
    bool hasUndo = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowLockProcessor)
};
