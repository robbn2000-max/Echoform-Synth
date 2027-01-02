#pragma once
#include "../Library.h"
#include "Look.h"
#include "../../../Source/UiComponents.h"
#include "../../../Source/PresetLibrary.h"

namespace st
{
inline juce::Colour roleColour (Role r)
{
    switch (r)
    {
        case Role::drums: return juce::Colour (0xffff7f4d); case Role::kick: return juce::Colour (0xffff5a57); case Role::snare: return juce::Colour (0xffffb648); case Role::hat: return juce::Colour (0xff62dcec); case Role::percussion: return juce::Colour (0xffff6f9c);
        case Role::bass: return juce::Colour (0xffb184ff); case Role::chords: return juce::Colour (0xff6c96ff); case Role::lead: return juce::Colour (0xff4fb8ff); case Role::pad: return juce::Colour (0xff918eff); case Role::vocal: return juce::Colour (0xfff083cf); case Role::guitar: return juce::Colour (0xffe3a06c);
        case Role::piano: return juce::Colour (0xff63d391); case Role::fx: return juce::Colour (0xff9aa9bd); case Role::mix: return juce::Colour (0xffffcc55); default: return Col::dim;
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
    void tint (juce::Colour c) { slider.setColour (juce::Slider::rotarySliderFillColourId, c); button.setColour (juce::ToggleButton::tickColourId, c); repaint(); }
    bool wide() const { return d.kind == Def::choice; }
    void paint (juce::Graphics& g) override
    {
        const float a = isEnabled() ? 1.0f : 0.4f; g.setColour (Col::dim.withAlpha (a)); g.setFont (Theme::browser (12.5f));
        if (d.kind != Def::number) { g.drawFittedText (name, getLocalBounds().withHeight (14).reduced (2, 0), juce::Justification::centred, 1, 0.7f); return; }
        g.drawFittedText (name, 0, getHeight() - 15, getWidth(), 14, juce::Justification::centred, 1, 0.75f);
        g.setColour (Col::text.withAlpha (a)); g.drawFittedText (d.text ((float) slider.getValue()), 0, getHeight() - 30, getWidth(), 14, juce::Justification::centred, 1, 0.75f);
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
    void tint (juce::Colour c) { for (auto* q : all) q->tint (c); }
    float units() const { float m = 0; for (auto& r : rows) { float u = 0; for (auto* q : r) u += q->wide() ? 1.55f : 1.0f; m = std::max (m, u); } return m; }
    void paint (juce::Graphics& g) override { Theme::panel (g, getLocalBounds().toFloat(), Col::panelHi); Theme::title (g, { 13, 6, (float) getWidth() - 20, 18 }, title); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 6).withTrimmedTop (20); const int h = r.getHeight() / std::max (1, (int) rows.size()), unit = std::min (96, (int) ((float) r.getWidth() / std::max (1.0f, units())));
        for (auto& l : rows) { auto row = r.removeFromTop (h); for (auto* q : l) q->setBounds (row.removeFromLeft (q->wide() ? (int) ((float) unit * 1.55f) : unit).withSizeKeepingCentre (q->wide() ? (int) ((float) unit * 1.55f) - 2 : unit - 2, std::min (h - 4, 96))); }
    }
private:
    juce::String title; juce::Colour colour; juce::OwnedArray<Ctl> all; std::vector<std::vector<Ctl*>> rows;
};

inline void styleField (juce::TextEditor& e, const juce::String& empty)
{ e.setColour (juce::TextEditor::backgroundColourId, Col::slot); e.setColour (juce::TextEditor::textColourId, Col::text); e.setFont (Theme::browser (14.5f)); e.setIndents (8, 0); e.setJustification (juce::Justification::centredLeft); e.setTextToShowWhenEmpty (empty, Col::dim.withAlpha (0.8f)); }
inline void styleKey (juce::TextButton& b, juce::Colour on, bool toggles) { b.setColour (juce::TextButton::buttonColourId, Col::raised); b.setColour (juce::TextButton::buttonOnColourId, on); b.setColour (juce::TextButton::textColourOffId, Col::text); b.setColour (juce::TextButton::textColourOnId, Col::ink); b.setClickingTogglesState (toggles); }
inline void styleTab (juce::TextButton& b, juce::Colour on) { styleKey (b, on, true); b.getProperties().set ("tab", true); }

// something to take hold of and drag out of the window, into the host or onto the desktop
class DragOut : public juce::Component, public juce::SettableTooltipClient
{
public:
    DragOut (const juce::String& t, juce::Colour c, std::function<juce::File()> make) : text (t), colour (c), maker (std::move (make)) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat(); const bool over = isMouseOver(); g.setColour (over ? colour : Col::raised); g.fillRoundedRectangle (r, 4); g.setColour (over ? Col::ink : colour); for (int i = 0; i < 3; ++i) for (int k = 0; k < 2; ++k) g.fillEllipse (r.getX() + 8 + 4.5f * (float) k, r.getCentreY() - 6 + 5.0f * (float) i, 2, 2);
        g.setColour (over ? Col::ink : Col::text); g.setFont (Theme::browser (13.5f, true)); g.drawFittedText (text, r.withTrimmedLeft (17).toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); } void mouseDown (const juce::MouseEvent&) override { busy = false; }
    void mouseDrag (const juce::MouseEvent& e) override { if (busy || e.getDistanceFromDragStart() < 6) return; busy = true; const auto f = maker(); if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this); }
private:
    juce::String text; juce::Colour colour; std::function<juce::File()> maker; bool busy = false;
};
} // namespace st
