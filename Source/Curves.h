#pragma once
#include "Common.h"
#include <array>
#include <atomic>
#include <vector>

namespace daw
{
enum CurveType { curveVolume, curvePan, curveFilter, curvePlugin, curveMixVol, curveMixPan };
constexpr int kCurveLanes = 8, kCurveRes = 256, kCurveMaxPoints = 64;

/** bend shapes the segment leaving this point (-1..1); it is a cubic Bezier in value. */
struct CurvePoint { float x, y, bend; };

/** Points belong to the message thread. The audio thread only reads the baked table. */
struct CurveLane
{
    std::atomic<bool> enabled { false };
    std::atomic<int> type { curveVolume }, target { 0 }, parameter { 0 };
    std::vector<CurvePoint> points;
    std::array<std::atomic<float>, kCurveRes> table;

    CurveLane() { reset (curveVolume); }
    static float neutral (int t) { return (t == curvePan || t == curveMixPan) ? 0.5f : 1.0f; }
    void reset (int t) { points = { { 0.0f, neutral (t), 0.0f }, { 1.0f, neutral (t), 0.0f } }; bake(); }
    void bake()
    {
        size_t s = 0;
        for (int i = 0; i < kCurveRes; ++i)
        {
            const float x = (float) i / (kCurveRes - 1);
            while (s + 2 < points.size() && x > points[s + 1].x) ++s;
            const auto a = points[s], b = points[s + 1];
            const float u = juce::jlimit (0.0f, 1.0f, (x - a.x) / juce::jmax (0.0001f, b.x - a.x));
            const float d = b.y - a.y, k = a.bend;
            const float c1 = a.y + d * (1.0f / 3.0f + k / 3.0f * (k > 0 ? 2.0f : 1.0f));
            const float c2 = a.y + d * (2.0f / 3.0f + k / 3.0f * (k > 0 ? 1.0f : 2.0f));
            const float v = 1.0f - u;
            table[(size_t) i].store (juce::jlimit (0.0f, 1.0f, v*v*v*a.y + 3*v*v*u*c1 + 3*v*u*u*c2 + u*u*u*b.y), std::memory_order_relaxed);
        }
    }
    float at (float pos) const noexcept
    { return table[(size_t) juce::jlimit (0, kCurveRes - 1, (int) (pos * (kCurveRes - 1)))].load (std::memory_order_relaxed); }

    juce::String encode() const
    {
        juce::StringArray s;
        for (auto p : points) s.add (juce::String (p.x, 5) + ":" + juce::String (p.y, 5) + ":" + juce::String (p.bend, 3));
        return s.joinIntoString (",");
    }
    void decode (const juce::String& text)
    {
        std::vector<CurvePoint> in;
        for (auto& item : juce::StringArray::fromTokens (text, ",", ""))
        {
            auto f = juce::StringArray::fromTokens (item, ":", "");
            if (f.size() == 3 && (int) in.size() < kCurveMaxPoints)
                in.push_back ({ juce::jlimit (0.0f, 1.0f, f[0].getFloatValue()), juce::jlimit (0.0f, 1.0f, f[1].getFloatValue()),
                                juce::jlimit (-1.0f, 1.0f, f[2].getFloatValue()) });
        }
        if (in.size() >= 2) { points = in; bake(); }
    }
};

inline void toggleFullScreen (juce::Component* w)
{
    auto& d = juce::Desktop::getInstance();
    d.setKioskModeComponent (d.getKioskModeComponent() == w ? nullptr : w, false);
}
}
