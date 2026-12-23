#pragma once
// Low Lock analysis: listens to a few seconds of kick and bass and works out the settings.
#include "Engine.h"

namespace ll
{
enum class BassType { free, rolling, offbeat, sustain, sub808 };

struct Capture
{
    std::vector<float> kick, bass;   // low end only, at a reduced rate
    std::vector<int> hits;           // kick positions in the same samples
    double rate = 3000.0;
};

struct AutoRequest
{
    bool align = true, duck = true, level = true;
    BassType type = BassType::free;
    DuckShape currentDuck;
};

struct AutoResult
{
    bool ok = false;
    juce::String message;            // what went wrong, or the verdict
    double delayMs = 0, rotateDeg = 0;
    bool flip = false;
    DuckShape duck;
    double bassDb = 0;
    double before = 0, after = 0;    // how much of the shared low end adds up, 0..100 (50 = unrelated)
    double steadiness = 1;           // 1 = every hit wants the same phase
    bool overlap = true;             // false when the bass is already silent under the kick
};

AutoResult analyse (const Capture&, const AutoRequest&);
}
