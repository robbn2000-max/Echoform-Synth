#pragma once
#include "../Library.h"
#include "../../../Source/UiComponents.h"
#include "../../../Source/PresetLibrary.h"

namespace st
{
namespace Theme = ef::Theme; namespace Col = ef::Colours;
inline juce::Colour roleColour (Role r)
{
    switch (r)
    {
        case Role::drums: return juce::Colour (0xffd2694a); case Role::kick: return Col::synth; case Role::snare: return Col::sampler; case Role::hat: return juce::Colour (0xffd9b84a); case Role::percussion: return juce::Colour (0xff86ab54);
        case Role::bass: return juce::Colour (0xff9a68b8); case Role::chords: return Col::import; case Role::lead: return juce::Colour (0xff5d93cf); case Role::pad: return Col::fx; case Role::vocal: return juce::Colour (0xffcf7fa6); case Role::guitar: return juce::Colour (0xffb9554e);
        case Role::piano: return juce::Colour (0xff6fb39a); case Role::fx: return juce::Colour (0xff7f93a6); case Role::mix: return Col::amber; default: return Col::dim;
    }
}

// what the parts of the window share
struct Ctx
{
    explicit Ctx (Processor& p) : proc (p) {}
    Processor& proc; juce::SharedResourcePointer<Library> lib; int selected = 0;
    std::function<void()> onSelect; std::function<void (juce::String)> onSay;
    void select (int s) { selected = juce::jlimit (0, kSlots - 1, s); if (onSelect) onSelect(); }
    void say (const juce::String& t) { if (onSay && t.isNotEmpty()) onSay (t); }
    void remember() { past.push_back (proc.snapshot()); if (past.size() > 40) past.erase (past.begin()); }      // before every step that changes more than one value
    void forget() { if (! past.empty()) past.pop_back(); }
    bool undo() { if (past.empty()) return false; auto s = past.back(); past.pop_back(); proc.restore (*s); return true; }
private:
    std::vector<std::shared_ptr<Processor::Snapshot>> past;
};

// one parameter of the chosen slot: knob, list or switch
class Ctl : public juce::Component, public juce::SettableTooltipClient
{
public:
    Ctl (Processor& p, int which, juce::Colour c, juce::String caption = {}) : proc (p), k (which), d (def (which)), name (caption.isEmpty() ? T (d.name) : caption)
    {
        const auto help = d.help != nullptr && d.help[0] != 0 ? T (d.help) : T (d.name); setTooltip (help);
        if (d.kind == Def::number) { slider.setColour (juce::Slider::rotarySliderFillColourId, c); slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true); slider.setMouseDragSensitivity (220); slider.setTooltip (help); slider.setDoubleClickReturnValue (true, d.def); slider.onValueChange = [this] { repaint(); }; addAndMakeVisible (slider); }
        else if (d.kind == Def::choice) { combo.addItemList (d.list(), 1); combo.setTooltip (help); addAndMakeVisible (combo); }
        else { button.setColour (juce::ToggleButton::tickColourId, c); button.getProperties().set ("noText", true); button.setTooltip (help); addAndMakeVisible (button); }
    }
    void bind (int slot)
    {
        if (slot == bound) return; bound = slot; sa = nullptr; ca = nullptr; ba = nullptr; auto& q = *proc.params.state.getParameter (paramId (slot, k));
        if (d.kind == Def::number) sa = std::make_unique<juce::SliderParameterAttachment> (q, slider); else if (d.kind == Def::choice) ca = std::make_unique<juce::ComboBoxParameterAttachment> (q, combo); else ba = std::make_unique<juce::ButtonParameterAttachment> (q, button); repaint();
    }
    bool wide() const { return d.kind == Def::choice; }
    void paint (juce::Graphics& g) override
    {
        g.setColour (Col::text.withAlpha (isEnabled() ? 1.0f : 0.4f)); g.setFont (juce::FontOptions (11.0f, juce::Font::bold)); const auto up = Theme::upper (name);
        if (d.kind != Def::number) { g.drawFittedText (up, getLocalBounds().withHeight (14).reduced (2, 0), juce::Justification::centred, 1, 0.6f); return; }
        g.drawFittedText (up, 0, getHeight() - 30, getWidth(), 14, juce::Justification::centred, 1, 0.7f); const auto w = juce::Rectangle<float> (0, (float) getHeight() - 15, (float) getWidth(), 15).reduced (4, 0.5f); Theme::lcdWindow (g, w);
        g.setColour (Col::lcdInk); g.setFont (Theme::mono (12)); g.drawFittedText (d.text ((float) slider.getValue()), w.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
    void resized() override { auto r = getLocalBounds(); if (d.kind == Def::number) slider.setBounds (r.withTrimmedBottom (30).reduced (4, 1)); else { r = r.withTrimmedTop (18).withHeight (24).reduced (3, 0); combo.setBounds (r); button.setBounds (r.withSizeKeepingCentre (std::min (56, r.getWidth()), 24)); } }
    const int k;
private:
    Processor& proc; const Def& d; juce::String name; int bound = -1; ef::GlowKnob slider; juce::ComboBox combo; juce::ToggleButton button;
    std::unique_ptr<juce::SliderParameterAttachment> sa; std::unique_ptr<juce::ComboBoxParameterAttachment> ca; std::unique_ptr<juce::ButtonParameterAttachment> ba;
};

// a plate with a name and its controls in rows
class Box : public juce::Component
{
public:
    Box (Processor& p, const juce::String& t, juce::Colour c, std::initializer_list<std::initializer_list<int>> lines) : title (t), colour (c)
    { for (auto& l : lines) { rows.push_back ({}); for (int k : l) { auto* q = all.add (new Ctl (p, k, c)); addAndMakeVisible (q); rows.back().push_back (q); } } }
    void bind (int s) { for (auto* q : all) q->bind (s); }
    float units() const { float m = 0; for (auto& r : rows) { float u = 0; for (auto* q : r) u += q->wide() ? 1.55f : 1.0f; m = std::max (m, u); } return m; }
    void paint (juce::Graphics& g) override { Theme::metalPanel (g, *this, getLocalBounds().toFloat(), Col::panel); Theme::labelPlate (g, { 10, 5, std::min ((float) getWidth() - 20, 24.0f + 8.2f * (float) title.length()), 16 }, Theme::upper (title), colour); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 6).withTrimmedTop (20); const int h = r.getHeight() / std::max (1, (int) rows.size()), unit = std::min (96, (int) ((float) r.getWidth() / std::max (1.0f, units())));
        for (auto& l : rows) { auto row = r.removeFromTop (h); for (auto* q : l) q->setBounds (row.removeFromLeft (q->wide() ? (int) ((float) unit * 1.55f) : unit).withSizeKeepingCentre (q->wide() ? (int) ((float) unit * 1.55f) - 2 : unit - 2, std::min (h - 4, 96))); }
    }
private:
    juce::String title; juce::Colour colour; juce::OwnedArray<Ctl> all; std::vector<std::vector<Ctl*>> rows;
};

inline void styleField (juce::TextEditor& e, const juce::String& empty)
{ e.setColour (juce::TextEditor::backgroundColourId, Col::slot); e.setColour (juce::TextEditor::outlineColourId, Col::ink); e.setColour (juce::TextEditor::focusedOutlineColourId, Col::import); e.setColour (juce::TextEditor::textColourId, Col::phosphor); e.setFont (Theme::browser (15)); e.setTextToShowWhenEmpty (empty, Col::phosphor.withAlpha (0.45f)); }
inline void styleKey (juce::TextButton& b, juce::Colour on, bool toggles) { b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffd3c9b1)); b.setColour (juce::TextButton::buttonOnColourId, on); b.setColour (juce::TextButton::textColourOffId, Col::text); b.setColour (juce::TextButton::textColourOnId, Col::ink); b.setClickingTogglesState (toggles); }

// something to take hold of and drag out of the window, into the host or onto the desktop
class DragOut : public juce::Component, public juce::SettableTooltipClient
{
public:
    DragOut (const juce::String& t, juce::Colour c, std::function<juce::File()> make) : text (t), colour (c), maker (std::move (make)) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1); g.setColour (Col::ink); g.fillRoundedRectangle (r, 4); auto f = r.reduced (1.5f); g.setColour (colour.darker (isMouseOver() ? 0.0f : 0.12f)); g.fillRoundedRectangle (f, 3); g.setColour (Col::ink.withAlpha (0.6f));
        for (int i = 0; i < 3; ++i) for (int k = 0; k < 2; ++k) g.fillEllipse (f.getX() + 6 + 4.0f * (float) k, f.getCentreY() - 6 + 5.0f * (float) i, 2, 2); g.setColour (Col::ink); g.setFont (juce::FontOptions (12.5f, juce::Font::bold)); g.drawFittedText (text, f.withTrimmedLeft (15).toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); } void mouseDown (const juce::MouseEvent&) override { busy = false; }
    void mouseDrag (const juce::MouseEvent& e) override { if (busy || e.getDistanceFromDragStart() < 6) return; busy = true; const auto f = maker(); if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this); }
private:
    juce::String text; juce::Colour colour; std::function<juce::File()> maker; bool busy = false;
};
} // namespace st
