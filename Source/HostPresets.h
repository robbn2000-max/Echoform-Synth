#pragma once
#include <functional>
#include <juce_data_structures/juce_data_structures.h>
#include "PresetLibrary.h"

namespace ef
{
// The library as .vstpreset files, so that the sounds appear in the host's own browser (Cubase MediaBay, "Preset
// laden"), filed under Cubase's categories, styles and characters.
struct HostPresets
{
    static juce::File folder();                            // where VST3 hosts look for presets of this plug-in
    static juce::String metaInfo (const PresetInfo& p);    // the XML that MediaBay reads
    static juce::MemoryBlock container (const juce::MemoryBlock& state, const juce::String& meta);
    static std::vector<PresetInfo> classics();             // the first sounds of the plug-in, once its program list
    static bool installed();
    // `base` is a complete state of the plug-in with default values. Returns the number of written files.
    static int write (const juce::ValueTree& base, const std::vector<PresetInfo>& presets, const juce::File& to,
                      const std::function<bool (int done, int all)>& progress = {});
};
} // namespace ef
