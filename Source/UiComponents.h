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
    const juce::Colour panel   { 0xffcfc3a5 };   // console plastic (beige)
    const juce::Colour panelHi { 0xffdcd2b9 };
    const juce::Colour panelLo { 0xffa89a7c };
    const juce::Colour shadow  { 0xff18203a };   // night blue
    const juce::Colour ink     { 0xff1d1f2b };
    const juce::Colour slot    { 0xff162048 };   // display window
    const juce::Colour cream   { 0xffeae0c8 };
    const juce::Colour text    { 0xff2a2b36 };   // print on the console
    const juce::Colour dim     { 0xff7b715f };
    const juce::Colour glass   { 0xff121c46 };
    const juce::Colour phosphor{ 0xff86cfc9 };   // cyan trace
    const juce::Colour lcd     { 0xff9aa978 };
    const juce::Colour lcdInk  { 0xff24361f };
    const juce::Colour amber   { 0xffe2a34e };
    const juce::Colour synth   { 0xffd2668c };   // neon pink
    const juce::Colour sampler { 0xffd88a48 };   // orange
    const juce::Colour import  { 0xff52aeb0 };   // cyan
    const juce::Colour fx      { 0xff8b88c4 };   // violet blue
}

// Hand-painted 80s lab look: cel-shaded metal plates with rivets, CRT screens, label plates,
// and the microscope "cell" motif of the CELL logo
namespace Theme
{
    juce::String upper (const juce::String&);   // upper case incl. German umlauts
    void rivet (juce::Graphics&, juce::Point<float> c, float radius);       // phillips screw
    void vents (juce::Graphics&, juce::Rectangle<float> r, int slots);
    void grain (juce::Graphics&, juce::Rectangle<float> r, float alpha);       // painted-cel paper grain
    void grime (juce::Graphics&, juce::Rectangle<float> r, float alpha, int seed = 0);   // dust, scratches, smudges, worn edges
    void hatch (juce::Graphics&, const juce::Path& area, juce::Colour c, float spacing = 4.0f); // hand-drawn shadow hatching
    juce::Font mono (float size);
    juce::Font browser (float size, bool bold = false);                         // easy-reading font of the sample browser
    const juce::Colour ambient { 0xff4d6f78 };                                  // petrol light bounced from the wall                                               // LCD / terminal font
    void lcdWindow (juce::Graphics&, juce::Rectangle<float> r);
    void led (juce::Graphics&, juce::Point<float> c, float radius, juce::Colour col, bool on);
    void stripes (juce::Graphics&, juce::Rectangle<float> r, std::initializer_list<juce::Colour> cols);
    void metalPanel (juce::Graphics&, juce::Rectangle<float> r, juce::Colour base, bool rivets = true);
    void metalPanel (juce::Graphics&, const juce::Component& owner, juce::Rectangle<float> r, juce::Colour base, bool rivets = true);   // the same from the picture store, for paint()
    // paints static scenery once and copies it afterwards; "what" names the picture and everything it depends on besides its area
    juce::Rectangle<float> crt (juce::Graphics&, const juce::Component& owner, juce::Rectangle<float> r);      // both from the picture store, for screens that are animated
    void crtOverlay (juce::Graphics&, const juce::Component& owner, juce::Rectangle<float> glass);
    void cached (juce::Graphics&, const juce::Component& owner, juce::Rectangle<float> area, const juce::String& what, const std::function<void (juce::Graphics&)>& painter);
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
// rotary knob whose printed scale lights up smoothly on hover and while turning
class GlowKnob : public juce::Slider, private juce::Timer
{
public:
    GlowKnob() : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox) {}
    void mouseEnter (const juce::MouseEvent& e) override { juce::Slider::mouseEnter (e); kick(); }
    void mouseExit (const juce::MouseEvent& e) override  { juce::Slider::mouseExit (e); kick(); }
    void mouseDown (const juce::MouseEvent& e) override  { juce::Slider::mouseDown (e); kick(); }
    void mouseUp (const juce::MouseEvent& e) override    { juce::Slider::mouseUp (e); kick(); }
    void valueChanged() override { flash = 1.0f; kick(); }
    float glow = 0, flash = 0;
private:
    void kick() { if (! isTimerRunning()) startTimerHz (60); }
    void timerCallback() override
    {
        const float target = isMouseButtonDown() ? 1.0f : (isMouseOver() ? 0.55f : 0.0f);
        glow += (target - glow) * 0.2f;
        flash *= 0.86f;
        if (std::abs (target - glow) < 0.005f && flash < 0.01f) { glow = target; flash = 0; stopTimer(); }
        repaint();
    }
};

class ParamControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    ParamControl (juce::AudioProcessorValueTreeState& s, const ParamDef& d, juce::Colour accent);
    void resized() override;
    void paint (juce::Graphics&) override;
    const ParamDef& def;
    bool isWide() const { return def.type == PType::Choice; }
    juce::String label;     // printed instead of the short name
    bool compact = false;   // no label, control fills the bounds

private:
    void updateValueText();
    juce::Colour accent;
    juce::AudioProcessorValueTreeState& state;
    std::unique_ptr<GlowKnob> slider;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sa;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ca;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ba;
    juce::Label valueLabel;
};

// A titled panel that auto-lays-out ParamControls in a flow grid
// power key on a module tab: decides whether the module sounds when a key is played
class ModulePower : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    ModulePower (juce::AudioProcessorValueTreeState& s, const juce::String& paramId, juce::Colour accent, const juce::String& moduleName);
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    bool isOn() const { return on; }
private:
    void timerCallback() override;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attach;
    juce::Colour accent;
    juce::String name;
    bool on = false, hover = false;
    float glow = 0;                         // animated 0..1
};

class Section : public juce::Component
{
public:
    Section (const juce::String& title, juce::Colour accent, juce::AudioProcessorValueTreeState& s,
             const std::vector<const char*>& ids, juce::Component* header = nullptr, int headerHeight = 0);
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
class WaveformView : public juce::Component, private juce::Timer
{
public:
    WaveformView (juce::Colour c) : colour (c) {}
    void setAudio (const juce::AudioBuffer<float>* buffer, const juce::String& caption);
    void setAudioMono (const std::vector<float>& mono, const juce::String& caption);
    void setPlayPositions (const juce::Array<float>& p) { if (positions != p) { positions = p; if (! p.isEmpty()) wake(); repaint(); } }
    void setProgress (float p) { if (p != progress) { progress = p; if (p >= 0) wake(); repaint(); } }    // playing preview, -1 = none
    std::function<void (float)> onSeek;     // a click into the wave of a playing preview
    bool grains = false; float spray = 0;   // the sampler plays in granular mode: every playing voice throws sparks
    void finishAnimations() { reveal = 1; sparks.clear(); stopTimer(); repaint(); }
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
    void timerCallback() override;
    void wake() { if (! isTimerRunning()) startTimerHz (40); }
    struct Spark { float x, y, vx, vy, life, size; };
    std::vector<Spark> sparks; std::vector<std::pair<float, float>> trail;     // trail: position, age
    float reveal = 1, progress = -1, clock = 0; juce::Random rnd;
    juce::Colour colour;
    std::vector<std::pair<float, float>> peaks;
    juce::String caption;
    juce::Array<float> positions;
    int dragging = -1;
};
} // namespace ef
