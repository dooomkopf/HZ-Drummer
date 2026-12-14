#pragma once

#include "app/PlanFactory.h"
#include "engine/Meter.h"

#include <juce_core/juce_core.h>

#include <vector>

// What the main window's views show. Filled by MainComponent on the message thread.
// While playing it describes what is audible right now, otherwise the current selection.
struct PlaybackView
{
    bool live = false;                   // playing and at least one pulse has been heard
    bool paused = false;                 // stopped, but bar/pulse describe where playback will continue
    hz::Meter meter = hz::Meter::make (4, 4);
    int bar = -1, pulse = -1, loop = 0, numBars = 1;
    double pulseTimeMs = 0.0;            // wall-clock time at which 'pulse' was heard
    double tempo = 120.0;                // quarter-note BPM of the tempo control (the song tempo; a tempo map scales it)
    juce::String title;
    const PlanInfo* plan = nullptr;      // plan to visualise (may be null)
    const std::vector<SongSpan>* spans = nullptr;   // song parts, or null

    double quartersPerPulse() const      { return meter.quartersPerPulse(); }
    double msPerQuarter() const          { return 60000.0 / tempo; }   // per base quarter (see hz::TempoMap)

    // The plan's live tempo (identity without a map): base quarters at a written position and back, the factor there
    bool hasTempoMap() const             { return plan != nullptr && ! plan->tempoMap.isIdentity(); }
    double tauAt (double q) const        { return plan != nullptr ? plan->tempoMap.tauAt (q) : q; }
    double qAt (double tau) const        { return plan != nullptr ? plan->tempoMap.qAt (tau) : tau; }
    double factorAt (double q) const     { return plan != nullptr ? plan->tempoMap.factorAt (q) : 1.0; }

    // where the current pulse begins (written quarters), -1 without a position in the plan
    double pulseStart() const
    {
        if (plan == nullptr || bar < 0 || bar >= (int) plan->bars.size() || pulse < 0)
            return -1.0;
        return plan->bars[(size_t) bar].start + pulse * quartersPerPulse();
    }

    // progress inside the current pulse (0..1), extrapolated from the last pulse time; with a tempo map along its
    // playback axis (the tempo may change inside the pulse)
    double pulsePhase() const
    {
        if (! live)
            return 0.0;
        const double ms = juce::Time::getMillisecondCounterHiRes() - pulseTimeMs;
        const double q0 = pulseStart();
        if (! hasTempoMap() || q0 < 0.0)
            return juce::jlimit (0.0, 1.0, ms / (msPerQuarter() * quartersPerPulse()));
        const auto& map = plan->tempoMap;
        return juce::jlimit (0.0, 1.0, (map.qAt (map.tauAt (q0) + ms / msPerQuarter()) - q0) / quartersPerPulse());
    }

    // the tempo heard right now: the control times the live factor at the position (at the start without one)
    double tempoNow() const
    {
        const double q0 = pulseStart();
        return tempo * factorAt (q0 < 0.0 ? 0.0 : q0 + pulsePhase() * quartersPerPulse());
    }

    // progress inside the current bar (0..1)
    double barFraction() const
    {
        if (paused)
            return juce::jlimit (0.0, 0.999, (double) juce::jmax (0, pulse) / (double) meter.numerator);
        return live ? juce::jlimit (0.0, 0.999, (pulse + pulsePhase()) / (double) meter.numerator) : 0.0;
    }

    bool hasPosition() const             { return live || paused; }

    // position in bars from the start of the plan, or -1 if there is none
    double position() const              { return hasPosition() ? bar + barFraction() : -1.0; }
};
