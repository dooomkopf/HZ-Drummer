#pragma once

#include "engine/Rational.h"

#include <vector>

namespace hz
{

// A tempo point of a pattern: from 'pos' (quarters) on the tempo is the song tempo times 'factor',
// up to the next point (piecewise constant). Used for live recordings with rubato.
struct TempoPoint
{
    Rational pos;
    double factor = 1.0;

    friend bool operator== (const TempoPoint& a, const TempoPoint& b) { return a.pos == b.pos && a.factor == b.factor; }
};

// Editing the points of a pattern (the written quarters), for songs, bar ranges and the bar operations of the
// editor. Before the first point the factor is 1; the results are normalised: ascending, one point per place,
// no point that repeats the factor before it, none at or after 'length' (empty = steady tempo).
double tempoFactorAt (const std::vector<TempoPoint>&, Rational pos);
void normaliseTempoPoints (std::vector<TempoPoint>&, Rational length);
// 'part' (its own points, from its q = 0) follows at 'offset': it begins at factor 1 unless it has a point at 0
void appendTempoPoints (std::vector<TempoPoint>& into, const std::vector<TempoPoint>& part, Rational offset);
// The range [start, end) as points of its own, from 0: the factor that holds at 'start' comes along
std::vector<TempoPoint> sliceTempoPoints (const std::vector<TempoPoint>&, Rational start, Rational end);
// The range [from, to) is replaced by 'insertLength' quarters with the points 'inner' (as from sliceTempoPoints);
// after it the factor that held at 'to' goes on, later points shift by insertLength - (to - from).
// 'newLength': the pattern length afterwards.
std::vector<TempoPoint> replaceTempoRange (const std::vector<TempoPoint>&, Rational from, Rational to, Rational insertLength,
                                           const std::vector<TempoPoint>& inner, Rational newLength);

// The playback axis of a tempo map. The music is written in quarters q; playback runs in "base quarters"
// tau = time measured in quarters of the song tempo:  tau(q) = integral from 0 to q of dq' / factor(q').
// The tempo control scales the base quarter, so the whole live curve gets faster or slower evenly.
// Without segments the map is the identity (tau == q exactly), the behaviour of patterns without a map.
// Built on the UI thread; tauAt / qAt / factorAt allocate nothing and may run on the audio thread.
class TempoMap
{
public:
    static constexpr double minFactor = 0.25;
    static constexpr double maxFactor = 4.0;

    struct Segment
    {
        double q = 0.0;          // where it begins, in quarters
        double tau = 0.0;        // ... and in base quarters
        double factor = 1.0;     // tempo / song tempo from here on

        friend bool operator== (const Segment& a, const Segment& b) { return a.q == b.q && a.tau == b.tau && a.factor == b.factor; }
    };

    // Points ascending by pos (Pattern::validate checks that). Before the first point the factor is 1.
    // No point, or all factors 1: the identity.
    static TempoMap fromPoints (const std::vector<TempoPoint>& points);

    bool isIdentity() const { return segments.empty(); }
    const std::vector<Segment>& getSegments() const { return segments; }

    double tauAt (double q) const;      // quarters -> base quarters
    double qAt (double tau) const;      // base quarters -> quarters
    double factorAt (double q) const;   // the factor that holds at q (1 for the identity)

    // Song: 'next' begins at qOffset (its own q = 0 there); it continues this map from tauAt (qOffset) on.
    // A part without a map plays at factor 1, also after a part with one.
    void append (const TempoMap& next, double qOffset);

    friend bool operator== (const TempoMap& a, const TempoMap& b) { return a.segments == b.segments; }
    friend bool operator!= (const TempoMap& a, const TempoMap& b) { return ! (a == b); }

private:
    std::vector<Segment> segments;   // ascending by q, the first at q = 0; empty = identity

    void push (double q, double factor);   // a segment from q on, continuing the tau of the last one
};

} // namespace hz
