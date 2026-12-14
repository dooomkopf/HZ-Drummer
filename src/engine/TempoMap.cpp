#include "engine/TempoMap.h"

#include <algorithm>

namespace hz
{

double tempoFactorAt (const std::vector<TempoPoint>& points, Rational pos)
{
    double f = 1.0;
    for (const auto& p : points)
    {
        if (pos < p.pos)
            break;
        f = p.factor;
    }
    return f;
}

void normaliseTempoPoints (std::vector<TempoPoint>& points, Rational length)
{
    std::stable_sort (points.begin(), points.end(), [] (const TempoPoint& a, const TempoPoint& b) { return a.pos < b.pos; });
    std::vector<TempoPoint> out;
    for (const auto& p : points)
    {
        if (p.pos < Rational (0) || p.pos >= length)
            continue;
        if (! out.empty() && out.back().pos == p.pos)
            out.pop_back();   // one point per place: the later one counts
        const double before = out.empty() ? 1.0 : out.back().factor;
        if (p.factor != before)
            out.push_back (p);
    }
    points = std::move (out);
}

void appendTempoPoints (std::vector<TempoPoint>& into, const std::vector<TempoPoint>& part, Rational offset)
{
    // parts come in order: only the joint needs normalising, the points before it stay as they are (no sorting of
    // the whole map per part, which would make long songs quadratic)
    const auto add = part;   // a copy: 'part' may be 'into' itself
    auto put = [&into] (TempoPoint p)
    {
        if (! into.empty() && into.back().pos == p.pos)
            into.pop_back();   // one point per place: the later one counts
        if (p.factor != (into.empty() ? 1.0 : into.back().factor))
            into.push_back (p);
    };
    put ({ offset, 1.0 });
    for (const auto& p : add)
        put ({ p.pos + offset, p.factor });
}

std::vector<TempoPoint> sliceTempoPoints (const std::vector<TempoPoint>& points, Rational start, Rational end)
{
    std::vector<TempoPoint> out { { Rational (0), tempoFactorAt (points, start) } };
    for (const auto& p : points)
        if (p.pos > start && p.pos < end)
            out.push_back ({ p.pos - start, p.factor });
    normaliseTempoPoints (out, end - start);
    return out;
}

std::vector<TempoPoint> replaceTempoRange (const std::vector<TempoPoint>& points, Rational from, Rational to, Rational insertLength,
                                           const std::vector<TempoPoint>& inner, Rational newLength)
{
    std::vector<TempoPoint> out;
    for (const auto& p : points)
        if (p.pos < from)
            out.push_back (p);
    out.push_back ({ from, 1.0 });   // the inserted quarters begin at factor 1 unless 'inner' has a point at 0
    for (const auto& p : inner)
        if (p.pos < insertLength)
            out.push_back ({ p.pos + from, p.factor });
    const Rational shift = insertLength - (to - from);
    out.push_back ({ to + shift, tempoFactorAt (points, to) });
    for (const auto& p : points)
        if (p.pos > to)
            out.push_back ({ p.pos + shift, p.factor });
    normaliseTempoPoints (out, newLength);
    return out;
}

TempoMap TempoMap::fromPoints (const std::vector<TempoPoint>& points)
{
    TempoMap map;
    const bool allOne = std::all_of (points.begin(), points.end(), [] (const TempoPoint& p) { return p.factor == 1.0; });
    if (allOne)
        return map;

    map.segments.push_back ({ 0.0, 0.0, 1.0 });   // before the first point: factor 1
    for (const auto& p : points)
        map.push (p.pos.toDouble(), p.factor);
    return map;
}

void TempoMap::push (double q, double factor)
{
    auto& last = segments.back();
    if (q <= last.q)
    {
        // a point at the same place replaces the one before (e.g. the first point at 0)
        last.factor = factor;
        if (segments.size() > 1 && segments[segments.size() - 2].factor == factor)
            segments.pop_back();
        return;
    }
    if (factor == last.factor)
        return;   // no change of tempo: no new segment
    segments.push_back ({ q, last.tau + (q - last.q) / last.factor, factor });
}

double TempoMap::tauAt (double q) const
{
    if (segments.empty())
        return q;
    // the last segment that begins at or before q (before 0: the first one, extended backwards)
    auto it = std::upper_bound (segments.begin(), segments.end(), q, [] (double v, const Segment& s) { return v < s.q; });
    const auto& s = it == segments.begin() ? *it : *(it - 1);
    return s.tau + (q - s.q) / s.factor;
}

double TempoMap::qAt (double tau) const
{
    if (segments.empty())
        return tau;
    auto it = std::upper_bound (segments.begin(), segments.end(), tau, [] (double v, const Segment& s) { return v < s.tau; });
    const auto& s = it == segments.begin() ? *it : *(it - 1);
    return s.q + (tau - s.tau) * s.factor;
}

double TempoMap::factorAt (double q) const
{
    if (segments.empty())
        return 1.0;
    auto it = std::upper_bound (segments.begin(), segments.end(), q, [] (double v, const Segment& s) { return v < s.q; });
    return (it == segments.begin() ? *it : *(it - 1)).factor;
}

void TempoMap::append (const TempoMap& next, double qOffset)
{
    if (next.segments.empty())
    {
        if (! segments.empty())
            push (qOffset, 1.0);   // back to the song tempo
        return;
    }
    const auto add = next.segments;   // a copy: 'next' may be this map itself, push() would move its storage
    if (segments.empty())
        segments.push_back ({ 0.0, 0.0, 1.0 });   // the parts before played at factor 1

    for (const auto& s : add)
        push (qOffset + s.q, s.factor);
}

} // namespace hz
