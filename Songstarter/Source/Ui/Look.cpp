#include "Look.h"
#include "../../../Source/UiComponents.h"
#include "SongstarterFonts.h"

namespace st
{
// The fonts belong to JUCE and go when it goes. Kept until the end of the process they outlived its list of fonts, and the host crashed while quitting
struct Faces : public juce::DeletedAtShutdown { ~Faces() override { now = nullptr; } juce::Typeface::Ptr f[2]; static inline Faces* now = nullptr; };
juce::Typeface::Ptr Theme::face (bool medium)
{
    if (Faces::now == nullptr) Faces::now = new Faces(); auto& t = Faces::now->f[medium]; if (t == nullptr) t = medium ? juce::Typeface::createSystemTypefaceFor (SongstarterFonts::RobotoMedium_ttf, SongstarterFonts::RobotoMedium_ttfSize) : juce::Typeface::createSystemTypefaceFor (SongstarterFonts::RobotoRegular_ttf, SongstarterFonts::RobotoRegular_ttfSize); return t;
}
Look::Look()
{
    for (auto [id, c] : std::initializer_list<std::pair<int, juce::Colour>> { { juce::ResizableWindow::backgroundColourId, Col::bg }, { juce::PopupMenu::backgroundColourId, Col::panel }, { juce::PopupMenu::textColourId, Col::text }, { juce::PopupMenu::headerTextColourId, Col::dim }, { juce::PopupMenu::highlightedBackgroundColourId, Col::raised }, { juce::PopupMenu::highlightedTextColourId, juce::Colours::white },
        { juce::ComboBox::textColourId, Col::text }, { juce::ComboBox::backgroundColourId, Col::slot }, { juce::ComboBox::arrowColourId, Col::dim }, { juce::Label::textColourId, Col::text }, { juce::TextEditor::textColourId, Col::text }, { juce::TextEditor::backgroundColourId, Col::slot }, { juce::TextEditor::highlightColourId, Col::accent.withAlpha (0.45f) }, { juce::TextEditor::highlightedTextColourId, juce::Colours::white }, { juce::CaretComponent::caretColourId, Col::accent },
        { juce::ScrollBar::thumbColourId, Col::raised.brighter (0.1f) }, { juce::TooltipWindow::backgroundColourId, Col::panelHi }, { juce::TooltipWindow::textColourId, Col::text }, { juce::TooltipWindow::outlineColourId, Col::raised }, { juce::AlertWindow::backgroundColourId, Col::panel }, { juce::AlertWindow::textColourId, Col::text } }) setColour (id, c);
}
juce::Typeface::Ptr Look::getTypefaceForFont (const juce::Font& f) { return f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName() ? Theme::face (f.isBold()) : juce::LookAndFeel_V4::getTypefaceForFont (f); }

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre(); const float r = std::min (25.0f, 0.5f * (float) std::min (w, h) - 2), now = a0 + pos * (a1 - a0), on = s.isEnabled() ? 1.0f : 0.35f; float lit = 0; if (auto* k = dynamic_cast<ef::GlowKnob*> (&s)) lit = std::min (1.0f, k->glow + k->flash * 0.5f);
    auto arc = [&] (float from, float to, juce::Colour k, float width) { juce::Path p; p.addCentredArc (c.x, c.y, r, r, 0, from, to, true); g.setColour (k); g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); };
    const auto col = s.findColour (juce::Slider::rotarySliderFillColourId); arc (a0, a1, juce::Colour (0xff6b6e75).withAlpha (0.55f * on), 1.6f);
    // a control that can go both ways is filled from its middle
    const double lo = s.getMinimum(), hi = s.getMaximum(); const float zero = lo < 0 && hi > 0 ? a0 + (float) s.valueToProportionOfLength (0) * (a1 - a0) : a0; if (std::abs (now - zero) > 0.02f) arc (std::min (zero, now), std::max (zero, now), col.withAlpha (on), 2.4f);
    const float b = r - 5; g.setColour (juce::Colours::black.withAlpha (0.28f)); g.fillEllipse (c.x - b, c.y - b + 2, 2 * b, 2 * b); const auto body = Col::raised.brighter (0.06f + 0.14f * lit); g.setGradientFill (juce::ColourGradient (body.brighter (0.12f), c.x, c.y - b, body.darker (0.35f), c.x, c.y + b, false)); g.fillEllipse (c.x - b, c.y - b, 2 * b, 2 * b);
    juce::Path p; p.addRoundedRectangle (-1.1f, -b + 2, 2.2f, b * 0.52f, 1.1f); g.setColour (juce::Colours::white.withAlpha (0.92f * on)); g.fillPath (p, juce::AffineTransform::rotation (now).translated (c));
}
void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float lo, float hi, juce::Slider::SliderStyle st, juce::Slider& s)
{
    if (st != juce::Slider::LinearHorizontal) { juce::LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, lo, hi, st, s); return; } const float cy = (float) y + (float) h * 0.5f; const auto c = s.findColour (juce::Slider::trackColourId); g.setColour (Col::line); g.fillRoundedRectangle ((float) x, cy - 1.5f, (float) w, 3, 1.5f); g.setColour (c.withAlpha (0.8f)); g.fillRoundedRectangle ((float) x, cy - 1.5f, pos - (float) x, 3, 1.5f); const float r = s.isMouseOverOrDragging() ? 6.0f : 5.2f; g.setColour (c.brighter (0.1f)); g.fillEllipse (pos - r, cy - r, 2 * r, 2 * r);
}
void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat(); const bool on = b.getToggleState(), tab = b.getProperties().contains ("tab"); const float a = b.isEnabled() ? 1.0f : 0.45f;
    if (tab) { g.setColour ((on ? Col::panelHi : Col::panel.darker (0.25f)).brighter (over && ! on ? 0.08f : 0.0f)); g.fillRoundedRectangle (r, 4); if (on) { g.setColour (b.findColour (juce::TextButton::buttonOnColourId)); g.fillRoundedRectangle (r.withHeight (2.5f).reduced (4, 0), 1.2f); } return; }
    auto c = on ? b.findColour (juce::TextButton::buttonOnColourId) : base; if (down) c = c.darker (0.15f); else if (over) c = c.brighter (0.08f); g.setColour (c.withMultipliedAlpha (a)); g.fillRoundedRectangle (r, 4);
}
void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState(), tab = b.getProperties().contains ("tab"); g.setFont (Theme::browser (13.5f, true)); g.setColour ((tab ? (on ? Col::text : Col::dim) : b.findColour (on ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f)); g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (5, 1), juce::Justification::centred, 1, 0.75f);
}
void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const bool on = b.getToggleState(); auto r = juce::Rectangle<float> (30, 16).withCentre (b.getLocalBounds().toFloat().getCentre()); const float a = b.isEnabled() ? 1.0f : 0.4f; g.setColour ((on ? b.findColour (juce::ToggleButton::tickColourId) : Col::slot.brighter (over ? 0.12f : 0.04f)).withMultipliedAlpha (a)); g.fillRoundedRectangle (r, 8); g.setColour ((on ? juce::Colours::white : Col::dim).withMultipliedAlpha (a)); g.fillEllipse (juce::Rectangle<float> (11, 11).withCentre ({ on ? r.getRight() - 8 : r.getX() + 8, r.getCentreY() }));
}
void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b)
{
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h); g.setColour (b.findColour (juce::ComboBox::backgroundColourId).brighter (b.isMouseOver (true) ? 0.06f : 0.0f)); g.fillRoundedRectangle (r, 4); juce::Path p; const float x = (float) w - 14, y = (float) h * 0.5f; p.startNewSubPath (x - 4, y - 2); p.lineTo (x, y + 2); p.lineTo (x + 4, y - 2); g.setColour (Col::dim.withAlpha (b.isEnabled() ? 1.0f : 0.4f)); g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace st
