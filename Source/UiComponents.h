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
    // 80s anime tech palette: cream console plastic on a petrol wall, night-blue CRTs,
    // neon pink / cyan traces, green LCD readouts, amber VU lamps
    const juce::Colour bg      { 0xff4a6a72 };   // petrol wall
    const juce::Colour wallLo  { 0xff3a5860 };
    const juce::Colour panel   { 0xffd8cdb2 };   // console plastic (beige)
    const juce::Colour panelHi { 0xffe6dcc6 };
    const juce::Colour panelLo { 0xffb2a588 };
    const juce::Colour shadow  { 0xff18203a };   // night blue
    const juce::Colour ink     { 0xff1d1f2b };
    const juce::Colour slot    { 0xff162048 };   // display window
    const juce::Colour cream   { 0xfff4ecd8 };
    const juce::Colour text    { 0xff2a2b36 };   // print on the console
    const juce::Colour dim     { 0xff7b715f };
    const juce::Colour glass   { 0xff121c46 };
    const juce::Colour phosphor{ 0xff74ecf2 };   // cyan trace
    const juce::Colour lcd     { 0xffa3b67f };
    const juce::Colour lcdInk  { 0xff24361f };
    const juce::Colour amber   { 0xffffb444 };
    const juce::Colour synth   { 0xfff0649a };   // neon pink
    const juce::Colour sampler { 0xfff2953a };   // orange
    const juce::Colour import  { 0xff3fcfd8 };   // cyan
    const juce::Colour fx      { 0xff8d8cf2 };   // violet blue
}

// Hand-painted 80s lab look: cel-shaded metal plates with rivets, CRT screens, label plates,
// and the microscope "cell" motif of the CELL logo
namespace Theme
{
    juce::String upper (const juce::String&);   // upper case incl. German umlauts
    void rivet (juce::Graphics&, juce::Point<float> c, float radius);       // phillips screw
    void vents (juce::Graphics&, juce::Rectangle<float> r, int slots);
    void grain (juce::Graphics&, juce::Rectangle<float> r, float alpha);       // painted-cel paper grain
    juce::Font mono (float size);
    const juce::Colour ambient { 0xff4d6f78 };                                  // petrol light bounced from the wall                                               // LCD / terminal font
    void lcdWindow (juce::Graphics&, juce::Rectangle<float> r);
    void led (juce::Graphics&, juce::Point<float> c, float radius, juce::Colour col, bool on);
    void stripes (juce::Graphics&, juce::Rectangle<float> r, std::initializer_list<juce::Colour> cols);
    void metalPanel (juce::Graphics&, juce::Rectangle<float> r, juce::Colour base, bool rivets = true);
    void labelPlate (juce::Graphics&, juce::Rectangle<float> r, const juce::String& text, juce::Colour lamp);
    juce::Rectangle<float> crt (juce::Graphics&, juce::Rectangle<float> r);     // bezel + glass, returns the glass
    void crtOverlay (juce::Graphics&, juce::Rectangle<float> glass);           // scanlines, vignette, reflection
    void glowPath (juce::Graphics&, const juce::Path&, juce::Colour, float width = 1.8f);
    void cells (juce::Graphics&, juce::Rectangle<float> r, juce::Colour c, int seed, int count);
    void coiledCable (juce::Graphics&, juce::Point<float> a, juce::Point<float> b, juce::Colour c, float radius = 4.0f);
}

class EfLookAndFeel : public juce::LookAndFeel_V4
{
public:
    EfLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (14.0f)); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::Font (juce::FontOptions (13.5f, juce::Font::bold)); }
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
