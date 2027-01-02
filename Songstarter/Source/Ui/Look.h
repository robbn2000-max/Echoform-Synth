#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <map>

namespace st
{
// How Songstarter looks: matte charcoal, flat areas, thin rings, one quiet typeface, and a colour of its own for every kind of sound.
namespace Col
{
    const juce::Colour bg      { 0xff17181a };   // header and gaps
    const juce::Colour panel   { 0xff292a2d };
    const juce::Colour panelHi { 0xff35373b };
    const juce::Colour raised  { 0xff43454a };   // keys, chosen rows
    const juce::Colour slot    { 0xff1b1c1e };   // fields and displays
    const juce::Colour glass   { 0xff1d1e21 };
    const juce::Colour line    { 0xff111214 };
    const juce::Colour ink     { 0xff121315 };   // print on colour
    const juce::Colour text    { 0xffe8e9eb };
    const juce::Colour dim     { 0xff9a9da4 };
    const juce::Colour accent  { 0xffff5a57 };   // coral
    const juce::Colour synth = accent;
    const juce::Colour sampler { 0xffffb648 };
    const juce::Colour import  { 0xff56c8e0 };
    const juce::Colour fx      { 0xff7c93ff };
    const juce::Colour amber   { 0xffffc55c };
    const juce::Colour phosphor{ 0xffd3d6dc };   // lines and print on displays
}
namespace Theme
{
    juce::Typeface::Ptr face (bool medium);
    inline juce::Font browser (float size, bool strong = false) { return juce::Font (juce::FontOptions (size * 0.95f, strong ? juce::Font::bold : juce::Font::plain)); }
    inline juce::Font mono (float size) { return browser (size); }
    inline void panel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c = Col::panel, float round = 5) { g.setGradientFill (juce::ColourGradient (c.brighter (0.045f), 0, r.getY(), c.darker (0.05f), 0, r.getBottom(), false)); g.fillRoundedRectangle (r, round); }
    inline void field (juce::Graphics& g, juce::Rectangle<float> r, float round = 4) { g.setColour (Col::slot); g.fillRoundedRectangle (r, round); }
    inline void title (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& t) { g.setColour (Col::text); g.setFont (browser (13.5f, true)); g.drawText (t, r, juce::Justification::centredLeft); }
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float lo, float hi, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override { l.setBounds (7, 1, b.getWidth() - 25, b.getHeight() - 2); l.setFont (getComboBoxFont (b)); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Theme::browser (13.5f); }
    juce::Font getPopupMenuFont() override { return Theme::browser (14.5f); }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override { g.fillAll (Col::panel); g.setColour (Col::raised); g.drawRect (0, 0, w, h); }
    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e) override { g.setColour (e.findColour (juce::TextEditor::backgroundColourId)); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 4); }
    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e) override { if (e.hasKeyboardFocus (true)) { g.setColour (Col::accent.withAlpha (0.7f)); g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, 4, 1); } }
};
} // namespace st
