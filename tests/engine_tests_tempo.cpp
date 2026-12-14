// Engine tests, part 3: the tempo map (live tempo relative to the song tempo) and the player on its playback axis,
// plus two player fixes found in its review (a hit half a sample before a pause/tempo change, a stale waiting seek).

#include "engine_test_util.h"

// collects the absolute sample of every hit and pulse
static void playTempo (PatternPlayer& pp, int total, int block, std::vector<long long>& hits, std::vector<long long>* pulses = nullptr,
                       long long base = 0)   // base: samples played before this call
{
    PlayEvent ev[256];
    PulseEvent pu[256];
    for (int done = 0; done < total; done += block)
    {
        const int len = std::min (block, total - done);
        int ne = 0, np = 0;
        pp.process (len, ev, 256, ne, pu, 256, np);
        for (int i = 0; i < ne; ++i)
            hits.push_back (base + done + ev[i].sampleOffset);
        if (pulses)
            for (int i = 0; i < np; ++i)
                pulses->push_back (base + done + pu[i].sampleOffset);
    }
}

static Pattern quarterKicks()
{
    auto r = parseTabs ("name: Viertel\ngrid: 1/4\nbd | x x x x |\n");
    auto p = r.patterns[0];
    p.humanize = 0.0f;
    return p;
}

static void testTempoMapAxis()
{
    CHECK (TempoMap::fromPoints ({}).isIdentity());
    CHECK (TempoMap::fromPoints ({ { Rational (0), 1.0 }, { Rational (2), 1.0 } }).isIdentity());

    // from quarter 1 on twice as fast: the second quarter lasts half a base quarter
    auto m = TempoMap::fromPoints ({ { Rational (0), 1.0 }, { Rational (1), 2.0 } });
    CHECK (! m.isIdentity());
    CHECK (m.tauAt (1.0) == 1.0 && m.tauAt (2.0) == 1.5 && m.tauAt (3.0) == 2.0);
    CHECK (m.qAt (1.5) == 2.0 && m.qAt (0.5) == 0.5);
    CHECK (m.factorAt (0.5) == 1.0 && m.factorAt (1.0) == 2.0 && m.factorAt (3.9) == 2.0);

    // the first point not at 0: before it the song tempo
    auto late = TempoMap::fromPoints ({ { Rational (2), 0.5 } });
    CHECK (late.tauAt (2.0) == 2.0 && late.tauAt (3.0) == 4.0 && late.qAt (4.0) == 3.0);

    // there and back for uneven factors
    auto live = TempoMap::fromPoints ({ { Rational (0), 1.031 }, { Rational (1), 0.978 }, { Rational (5, 2), 1.104 }, { Rational (3), 0.912 } });
    bool roundTrip = true;
    for (double q = 0.0; q < 4.0; q += 0.0625)
        roundTrip = roundTrip && std::abs (live.qAt (live.tauAt (q)) - q) < 1.0e-12;
    CHECK (roundTrip);
}

static void testTempoMapAppend()
{
    // song: steady part (4 quarters), live part at factor 2 (4 quarters), steady part again
    TempoMap song;
    song.append (TempoMap(), 0.0);
    CHECK (song.isIdentity());   // only steady parts so far: stays the identity
    song.append (TempoMap::fromPoints ({ { Rational (0), 2.0 } }), 4.0);
    song.append (TempoMap(), 8.0);
    CHECK (song.tauAt (4.0) == 4.0 && song.tauAt (8.0) == 6.0 && song.tauAt (9.0) == 7.0);
    CHECK (song.factorAt (3.0) == 1.0 && song.factorAt (5.0) == 2.0 && song.factorAt (8.5) == 1.0);
    CHECK (song.getSegments().size() == 3);
}

static void testTempoMapValidate()
{
    auto p = quarterKicks();
    p.tempoMap = { { Rational (1), 1.1 }, { Rational (1), 0.9 } };
    CHECK (p.validate() == "Tempopunkte nicht aufsteigend");
    p.tempoMap = { { Rational (0), 5.0 } };
    CHECK (p.validate() == "Tempofaktor außerhalb 0,25..4");
    p.tempoMap = { { Rational (4), 1.1 } };
    CHECK (p.validate() == "Tempopunkt außerhalb des Patterns");
    p.tempoMap = { { Rational (0), 1.1 }, { Rational (3, 2), 0.9 } };
    CHECK (p.validate().empty());
}

static void testTempoMapPlan()
{
    auto p = quarterKicks();
    p.tempoMap = { { Rational (2), 2.0 } };
    auto plan = buildPlan (p);
    CHECK (plan.events.size() == 4 && plan.events[2].pos == 2.0 && plan.events[2].tau == 2.0 && plan.events[3].tau == 2.5);
    CHECK (plan.bars.size() == 1 && plan.bars[0].tauStart == 0.0 && plan.bars[0].tauEnd == 3.0);
    CHECK (plan.length == 4.0 && plan.tauLength == 3.0);
}

// Live tempo at 60 BPM (one quarter = 48000 samples): quarters 3 and 4 twice as fast
static void testTempoMapPlayback()
{
    auto p = quarterKicks();
    p.tempoMap = { { Rational (2), 2.0 } };
    auto plan = buildPlan (p);

    PatternPlayer pp;
    pp.prepare (48000.0);
    pp.setTempo (60.0);
    pp.setNextPlan (&plan);
    pp.start();

    std::vector<long long> hits, pulses;
    playTempo (pp, 2 * 144000, 500, hits, &pulses);
    const std::vector<long long> want { 0, 48000, 96000, 120000, 144000, 192000, 240000, 264000 };
    CHECK (hits == want);
    CHECK (pulses == want);   // the beats go with the live tempo

    // the tempo control scales the whole curve: at 120 everything takes half as long
    PatternPlayer fast;
    fast.prepare (48000.0);
    fast.setTempo (120.0);
    fast.setNextPlan (&plan);
    fast.start();
    std::vector<long long> fastHits;
    playTempo (fast, 72000, 256, fastHits);
    CHECK ((fastHits == std::vector<long long> { 0, 24000, 48000, 60000 }));
}

// Factor 0.5 everywhere at 120 BPM sounds exactly like no map at 60 BPM
static void testTempoMapEqualsSlowerTempo()
{
    auto r = parseTabs (skankTab);
    auto p = r.patterns[0];
    p.humanize = 0.0f;
    auto steady = buildPlan (p);
    p.tempoMap = { { Rational (0), 0.5 } };
    auto halved = buildPlan (p);

    PatternPlayer a, b;
    a.prepare (48000.0);
    b.prepare (48000.0);
    a.setTempo (60.0);
    b.setTempo (120.0);
    a.setNextPlan (&steady);
    b.setNextPlan (&halved);
    a.start();
    b.start();
    std::vector<long long> ha, hb, pa, pb;
    playTempo (a, 3 * 192000, 480, ha, &pa);
    playTempo (b, 3 * 192000, 480, hb, &pb);
    CHECK (! ha.empty() && ha == hb && pa == pb);
}

// Seek and loop range come in written quarters and land on the right place in time
static void testTempoMapSeekAndRange()
{
    auto p = quarterKicks();
    p.tempoMap = { { Rational (2), 2.0 } };
    auto plan = buildPlan (p);

    PatternPlayer pp;
    pp.prepare (48000.0);
    pp.setTempo (60.0);
    pp.setNextPlan (&plan);
    pp.seek (2.0);   // while stopped: start at quarter 3
    pp.start();
    std::vector<long long> hits;
    playTempo (pp, 48000, 500, hits);
    CHECK ((hits == std::vector<long long> { 0, 24000 }));   // quarters 3 and 4, then the pattern starts over at 48000
    hits.clear();

    PatternPlayer looped;
    looped.prepare (48000.0);
    looped.setTempo (60.0);
    looped.setNextPlan (&plan);
    looped.setLoopRange (2.0, 4.0);   // quarters 3 and 4 over and over: one base quarter long
    looped.seek (2.0);
    looped.start();
    playTempo (looped, 3 * 48000, 500, hits);
    CHECK ((hits == std::vector<long long> { 0, 24000, 48000, 72000, 96000, 120000 }));
}

// An offset in ms stays the same time, however fast the live tempo is there
static void testTempoMapLagInMs()
{
    auto p = quarterKicks();
    for (auto& layer : p.layers)
        for (auto& e : layer.events)
            if (e.pos == Rational (3))
                e.lagMs = 10.0f;   // the fourth quarter 10 ms laid back
    p.tempoMap = { { Rational (2), 2.0 } };
    auto plan = buildPlan (p);

    PatternPlayer pp;
    pp.prepare (48000.0);
    pp.setTempo (60.0);
    pp.setNextPlan (&plan);
    pp.start();
    std::vector<long long> hits;
    playTempo (pp, 144000, 500, hits);
    CHECK ((hits == std::vector<long long> { 0, 48000, 96000, 120480 }));
}

// The same pattern with another tempo map is no seamless switch: the bars lie elsewhere in time
static void testTempoMapSwitchNotSeamless()
{
    auto p = quarterKicks();
    auto steady = buildPlan (p);
    p.tempoMap = { { Rational (2), 2.0 } };
    auto live = buildPlan (p);   // same id and written length

    PatternPlayer pp;
    pp.prepare (48000.0);
    pp.setTempo (60.0);
    pp.setNextPlan (&steady);
    pp.start();
    std::vector<long long> hits;
    playTempo (pp, 60000, 500, hits);   // into the second quarter
    pp.setNextPlan (&live);             // waits for the end of the bar
    playTempo (pp, 336000 - 60000, 500, hits, nullptr, 60000);
    // the steady bar to its end, then the live one from its start
    CHECK ((hits == std::vector<long long> { 0, 48000, 96000, 144000, 192000, 240000, 288000, 312000 }));
}

// A waiting plan takes over at an inner bar end that lies elsewhere in time than written
static void testTempoMapSwitchAtInnerBarEnd()
{
    auto r = parseTabs ("name: Zwei\ngrid: 1/4\nbd | x x x x | x x x x |\n");
    auto p = r.patterns[0];
    p.humanize = 0.0f;
    p.tempoMap = { { Rational (2), 2.0 } };   // from quarter 3 on twice as fast: bar 1 ends at base quarter 3
    auto live = buildPlan (p);
    auto other = buildPlan (quarterKicks());
    other.patternId = "anderes";

    PatternPlayer pp;
    pp.prepare (48000.0);
    pp.setTempo (60.0);
    pp.setNextPlan (&live);
    pp.start();
    std::vector<long long> hits;
    playTempo (pp, 60000, 500, hits);
    pp.setNextPlan (&other);
    playTempo (pp, 200000 - 60000, 500, hits, nullptr, 60000);
    CHECK ((hits == std::vector<long long> { 0, 48000, 96000, 120000, 144000, 192000 }));
}

// Loop range with an early hit on its first beat and a late one inside, both in ms
static void testTempoMapRangeEarlyLate()
{
    auto p = quarterKicks();
    for (auto& layer : p.layers)
        for (auto& e : layer.events)
            e.lagMs = e.pos == Rational (2) ? -20.0f : e.pos == Rational (3) ? 20.0f : 0.0f;
    p.tempoMap = { { Rational (2), 2.0 } };
    auto plan = buildPlan (p);

    PatternPlayer pp;
    pp.prepare (48000.0);
    pp.setTempo (60.0);
    pp.setNextPlan (&plan);
    pp.setLoopRange (2.0, 4.0);
    pp.seek (2.0);
    pp.start();
    std::vector<long long> hits;
    playTempo (pp, 96000, 500, hits);
    // the early hit at the range start (as at the plan start), the late one 20 ms = 960 samples after its place
    CHECK ((hits == std::vector<long long> { 0, 24960, 48000, 72960 }));
}

static void testTempoMapAppendMany()
{
    auto a = TempoMap::fromPoints ({ { Rational (0), 1.1 }, { Rational (2), 0.9 } });   // 4 quarters
    auto b = TempoMap::fromPoints ({ { Rational (0), 0.9 }, { Rational (1), 1.2 } });   // 4 quarters, starts like a ends
    TempoMap song;
    song.append (a, 0.0);
    song.append (b, 4.0);
    song.append (a, 8.0);
    const double tauA = 2.0 / 1.1 + 2.0 / 0.9;
    CHECK (std::abs (song.tauAt (4.0) - tauA) < 1.0e-12);
    CHECK (std::abs (song.tauAt (8.0) - (tauA + 1.0 / 0.9 + 3.0 / 1.2)) < 1.0e-12);
    CHECK (song.factorAt (4.5) == 0.9 && song.factorAt (8.5) == 1.1);
    CHECK (song.getSegments().size() == 5);   // 0.9 at the joint goes on without a new segment

    auto self = a;
    self.append (self, 4.0);                  // a map appended to itself: twice the curve
    CHECK (std::abs (self.tauAt (8.0) - 2.0 * tauA) < 1.0e-12 && self.factorAt (6.5) == 0.9);
}

// A hit exactly half a sample before a pause or a tempo change was lost once in a while (floorQ one ULP above it)
static void testHalfSampleFloor()
{
    Pattern p;
    p.id = "halb";
    p.bars = { PatternBar {} };
    p.humanize = 0.0f;
    p.layers = { { 1, LayerRole::Feet, { { 1, { Instrument::Kick, Articulation::Normal }, Rational (35, 16), 0.8f } } } };
    auto plan = buildPlan (p);   // at 268.8 BPM the hit lies at sample 23437.5: it rounds to 23438

    for (int mode = 0; mode < 2; ++mode)
    {
        PatternPlayer pp;
        pp.prepare (48000.0);
        pp.setTempo (268.8);
        pp.setNextPlan (&plan);
        pp.start();
        std::vector<long long> hits;
        playTempo (pp, 23438, 64, hits);   // up to just before it
        if (mode == 0)
        {
            pp.stop();
            pp.start();
        }
        else
        {
            pp.setTempo (275.8);
        }
        playTempo (pp, 64, 64, hits);
        CHECK (hits.size() == 1);   // played once, right on the pause/tempo change
    }
}

// A seek meant for a waiting plan is dropped when another plan replaces that one
static void testStaleWaitingSeek()
{
    auto steady = buildPlan (quarterKicks());
    auto b = buildPlan (parseTabs ("name: B\ngrid: 1/4\nbd | x x x x | x x x x |\n").patterns[0]);
    auto c = buildPlan (parseTabs ("name: C\ngrid: 1/4\nbd | x . . . | . x . . |\n").patterns[0]);
    b.patternId = "b";
    c.patternId = "c";

    PatternPlayer pp;
    pp.prepare (48000.0);
    pp.setTempo (60.0);
    pp.setNextPlan (&steady);
    pp.start();
    std::vector<long long> hits;
    playTempo (pp, 10000, 500, hits);
    pp.setNextPlan (&b);
    pp.seek (4.0);          // for B: begin in its second bar
    pp.setNextPlan (&c);    // C replaces B before it ever played
    playTempo (pp, 300000 - 10000, 500, hits, nullptr, 10000);
    // C begins at its start when the steady bar ends: its first kick at 192000, the next one 5 quarters later
    CHECK ((hits == std::vector<long long> { 0, 48000, 96000, 144000, 192000 }));
}

// Bar operations of the editor and bar ranges keep the tempo map where its bars are
static void testTempoPointsFollowBars()
{
    auto r = parseTabs ("name: Drei\ngrid: 1/4\nbd | x x x x | x x x x | x x x x |\n");
    auto p = r.patterns[0];
    p.tempoMap = { { Rational (2), 1.1 }, { Rational (4), 0.9 }, { Rational (9), 1.2 } };   // bar 2 at 0.9, from q 9 at 1.2
    using TP = std::vector<TempoPoint>;

    auto a = p;
    removeBar (a, 1);   // bar 2 goes: bar 3 follows directly, in the tempo it had (0.9 until q 9, then 1.2)
    CHECK ((a.tempoMap == TP { { Rational (2), 1.1 }, { Rational (4), 0.9 }, { Rational (5), 1.2 } }));
    CHECK (a.validate().empty());

    auto b = p;
    insertBar (b, 0, true);   // a copy of bar 1 after it: 1 then 1.1 from q 2, then back to what held at q 4
    CHECK ((b.tempoMap == TP { { Rational (2), 1.1 }, { Rational (4), 1.0 }, { Rational (6), 1.1 }, { Rational (8), 0.9 },
                                { Rational (13), 1.2 } }));
    CHECK (b.validate().empty());

    auto c = p;
    insertBar (c, 0, false);   // an empty bar goes on in the tempo bar 1 ends in (1.1)
    CHECK ((c.tempoMap == TP { { Rational (2), 1.1 }, { Rational (8), 0.9 }, { Rational (13), 1.2 } }));

    auto d = p;
    d.tempoMap.insert (d.tempoMap.begin() + 2, { Rational (7), 1.3 });   // a point late in bar 2
    setBarMeter (d, 1, Meter::make (2, 4));   // bar 2 shrinks to 2 quarters: the point at q 7 is dropped, the tempo
    // bar 2 had at its old end (1.3) goes on from its new end, bar 3 follows with its own points (q 9 -> 7)
    CHECK ((d.tempoMap == TP { { Rational (2), 1.1 }, { Rational (4), 0.9 }, { Rational (6), 1.3 }, { Rational (7), 1.2 } }));

    auto e = p;
    removeBar (e, 2);   // the last bar: its point goes, nothing lies at the new end
    CHECK ((e.tempoMap == TP { { Rational (2), 1.1 }, { Rational (4), 0.9 } }) && e.validate().empty());

    auto s = sliceBars (p, 1, 2);   // bars 2 and 3: they begin at 0.9
    CHECK ((s.tempoMap == TP { { Rational (0), 0.9 }, { Rational (5), 1.2 } }));
    CHECK (sliceBars (p, 0, 1).tempoMap == (TP { { Rational (2), 1.1 } }));

    TP song;
    appendTempoPoints (song, p.tempoMap, Rational (0));
    appendTempoPoints (song, {}, Rational (12));   // a steady part: back to 1
    appendTempoPoints (song, { { Rational (0), 1.2 } }, Rational (16));
    CHECK ((song == TP { { Rational (2), 1.1 }, { Rational (4), 0.9 }, { Rational (9), 1.2 }, { Rational (12), 1.0 },
                         { Rational (16), 1.2 } }));

    auto plain = parseTabs ("name: Ohne\ngrid: 1/4\nbd | x x x x | x x x x |\n").patterns[0];
    insertBar (plain, 0, true);
    removeBar (plain, 1);
    setBarMeter (plain, 0, Meter::make (3, 4));
    CHECK (plain.tempoMap.empty() && sliceBars (plain, 0, 1).tempoMap.empty());   // no map stays no map
}

void runTempoTests()
{
    testTempoPointsFollowBars();
    testHalfSampleFloor();
    testStaleWaitingSeek();
    testTempoMapSwitchAtInnerBarEnd();
    testTempoMapRangeEarlyLate();
    testTempoMapAppendMany();
    testTempoMapAxis();
    testTempoMapAppend();
    testTempoMapValidate();
    testTempoMapPlan();
    testTempoMapPlayback();
    testTempoMapEqualsSlowerTempo();
    testTempoMapSeekAndRange();
    testTempoMapLagInMs();
    testTempoMapSwitchNotSeamless();
}
