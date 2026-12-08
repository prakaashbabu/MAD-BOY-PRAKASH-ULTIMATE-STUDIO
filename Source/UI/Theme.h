#pragma once
#include <JuceHeader.h>

namespace mbp
{
struct Theme
{
    static inline const juce::Colour background  { 0xff090f18 };
    static inline const juce::Colour panel       { 0xff111c29 };
    static inline const juce::Colour panelRaised { 0xff172638 };
    static inline const juce::Colour panelEdge   { 0xff263b50 };
    static inline const juce::Colour sky         { 0xff55cfff };
    static inline const juce::Colour ice         { 0xffa9eaff };
    static inline const juce::Colour glow        { 0xff36bfff };
    static inline const juce::Colour text        { 0xffedf7ff };
    static inline const juce::Colour muted       { 0xff8298aa };
    static inline const juce::Colour success     { 0xff62dfb0 };
    static inline const juce::Colour warning     { 0xffffc76b };
};
}
