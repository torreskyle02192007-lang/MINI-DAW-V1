#pragma once
#include "../Common.h"
#include "../SequencerModel.h"

namespace daw::theme
{
// Dark workstation palette: charcoal surfaces, restrained borders and a warm orange focus colour.
inline const juce::Colour background { 0xff17191e };
inline const juce::Colour panel      { 0xff20232a };
inline const juce::Colour panelRaised{ 0xff292d36 };
inline const juce::Colour panelDeep  { 0xff121419 };
inline const juce::Colour border    { 0xff383d48 };
inline const juce::Colour text      { 0xffe6e8ed };
inline const juce::Colour textMuted { 0xff9ba2af };
inline const juce::Colour accent     { 0xffff8a24 };   // FL-inspired orange, original MiniDAW palette
inline const juce::Colour accentAlt  { 0xff5c9dff };
inline const juce::Colour cellOffA   { 0xff303540 };
inline const juce::Colour cellOffB   { 0xff252a33 };

inline const juce::Colour trackColours[kNumTracks] = {
    juce::Colour (0xffff5a4f), juce::Colour (0xffffa733),
    juce::Colour (0xff4fd1c5), juce::Colour (0xff7c6cff) };

inline const juce::Colour patternColours[kNumPatterns] = {
    juce::Colour (0xff5b8def), juce::Colour (0xffe0699a), juce::Colour (0xff5fbf7a), juce::Colour (0xffd9a441),
    juce::Colour (0xff9b7be0), juce::Colour (0xff4fb7c9), juce::Colour (0xffd9694f), juce::Colour (0xff8fa34a),
    juce::Colour (0xffd45d9b), juce::Colour (0xff6c9cde), juce::Colour (0xff79b96e), juce::Colour (0xffcf8f54),
    juce::Colour (0xff9676ce), juce::Colour (0xff42aeb7), juce::Colour (0xffd36e5c), juce::Colour (0xffa2a95a),
    juce::Colour (0xff4f83cc), juce::Colour (0xffc85c83), juce::Colour (0xff4da878), juce::Colour (0xffbd913c),
    juce::Colour (0xff8064c7), juce::Colour (0xff379cac), juce::Colour (0xffc65b43), juce::Colour (0xff788d3d),
    juce::Colour (0xffb84d87), juce::Colour (0xff5689c7), juce::Colour (0xff639f5d), juce::Colour (0xffb98249),
    juce::Colour (0xff8264b8), juce::Colour (0xff388f98), juce::Colour (0xffbb5c50), juce::Colour (0xff89934c)
};
}
