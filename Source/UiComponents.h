#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "SamplerEngine.h"

namespace ef
{
class Wavetable;
namespace Colours
{
    const juce::Colour bg      { 0xff121419 };
    const juce::Colour panel   { 0xff1b1e26 };
    const juce::Colour panelHi { 0xff242833 };
    const juce::Colour text    { 0xffe6e8ee };
    const juce::Colour dim     { 0xff8a90a0 };
    const juce::Colour synth   { 0xff3ad6b4 };
    const juce::Colour sampler { 0xffffa24a };
    const juce::Colour import  { 0xffa58bff };
    const juce::Colour fx      { 0xff5aa8ff };
}

class EfLookAndFeel : public juce::LookAndFeel_V4
{
public:
    EfLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::Font (juce::FontOptions (13.0f, juce::Font::bold)); }
    void drawProgressBar (juce::Graphics&, juce::ProgressBar&, int w, int h, double progress, const juce::String& text) override;
};

// A labelled control for one parameter: knob, combo box or toggle
class ParamControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    ParamControl (juce::AudioProcessorValueTreeState& s, const ParamDef& d, juce::Colour accent);
    void resized() override;
    void paint (juce::Graphics&) override;
    const ParamDef& def;
    bool isWide() const { return def.type == PType::Choice; }
    bool compact = false;   // no label, control fills the bounds

private:
    void updateValueText();
    juce::Colour accent;
    juce::AudioProcessorValueTreeState& state;
    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sa;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ca;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ba;
    juce::Label valueLabel;
};

// A titled panel that auto-lays-out ParamControls in a flow grid
class Section : public juce::Component
{
public:
    Section (const juce::String& title, juce::Colour accent, juce::AudioProcessorValueTreeState& s,
             std::initializer_list<const char*> ids, juce::Component* header = nullptr, int headerHeight = 0);
    void paint (juce::Graphics&) override;
    void resized() override;
    int preferredWidth (int rows) const;

private:
    juce::String title; juce::Colour accent;
    juce::OwnedArray<ParamControl> controls;
    juce::Component* header; int headerHeight;
    juce::Array<int> breaks;
};

// Shows the oscillator morph shape
class WavePreview : public juce::Component, private juce::Timer
{
public:
    WavePreview (juce::AudioProcessorValueTreeState& s, const char* waveId, const char* noiseId, juce::Colour c,
                 const char* paramPrefix = nullptr, std::function<const Wavetable* (int)> resolver = {});
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    std::atomic<float>* wave; std::atomic<float>* noise;
    std::atomic<float>* type = nullptr; std::atomic<float>* table = nullptr; std::atomic<float>* warpMode = nullptr; std::atomic<float>* warp = nullptr;
    float lastSig = -1; juce::Colour colour;
    std::function<const Wavetable* (int)> getTable;
};

// Draws an ADSR curve
class EnvelopeView : public juce::Component, private juce::Timer
{
public:
    EnvelopeView (juce::AudioProcessorValueTreeState& s, juce::StringArray ids, juce::Colour c);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    std::atomic<float>* p[4]; float last[4] {}; juce::Colour colour;
};

// Waveform display with draggable markers (start/end/loop/position)
class WaveformView : public juce::Component
{
public:
    WaveformView (juce::Colour c) : colour (c) {}
    void setAudio (const juce::AudioBuffer<float>* buffer, const juce::String& caption);
    void setAudioMono (const std::vector<float>& mono, const juce::String& caption);
    void setPlayPositions (const juce::Array<float>& p) { if (positions != p) { positions = p; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    struct Marker { juce::RangedAudioParameter* param; juce::Colour colour; juce::String label; };
    std::vector<Marker> markers;
    std::function<void()> onEmptyClick;
    juce::String emptyText;

private:
    void buildPeaks (const float* const* data, int channels, int len);
    juce::Colour colour;
    std::vector<std::pair<float, float>> peaks;
    juce::String caption;
    juce::Array<float> positions;
    int dragging = -1;
};
} // namespace ef
