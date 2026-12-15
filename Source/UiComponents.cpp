#include "UiComponents.h"
#include "Wavetable.h"

namespace ef
{
// ================================================================= LookAndFeel
EfLookAndFeel::EfLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Colours::bg);
    setColour (juce::Label::textColourId, Colours::text);
    setColour (juce::ComboBox::backgroundColourId, Colours::panelHi);
    setColour (juce::ComboBox::textColourId, Colours::text);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, Colours::dim);
    setColour (juce::PopupMenu::backgroundColourId, Colours::panel);
    setColour (juce::PopupMenu::textColourId, Colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colours::panelHi.brighter (0.2f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::TextButton::buttonColourId, Colours::panelHi);
    setColour (juce::TextButton::textColourOffId, Colours::text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    setColour (juce::Slider::textBoxTextColourId, Colours::text);
    setColour (juce::TooltipWindow::backgroundColourId, Colours::panelHi);
    setColour (juce::TooltipWindow::textColourId, Colours::text);
    setColour (juce::TabbedButtonBar::tabTextColourId, Colours::dim);
    setColour (juce::TabbedButtonBar::frontTextColourId, Colours::text);
    setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffd9dce4));
    setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff22252d));
    setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Colours::synth.withAlpha (0.7f));
    setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Colours::synth.withAlpha (0.3f));
    setColour (juce::AlertWindow::backgroundColourId, Colours::panel);
    setColour (juce::AlertWindow::textColourId, Colours::text);
}

void EfLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    juce::Path track; track.addCentredArc (c.x, c.y, r - 2, r - 2, 0, a0, a1, true);
    g.setColour (Colours::panelHi.brighter (0.15f));
    g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float from = bipolar ? (a0 + a1) * 0.5f : a0;
    juce::Path val; val.addCentredArc (c.x, c.y, r - 2, r - 2, 0, std::min (from, ang), std::max (from, ang), true);
    g.setColour (accent);
    g.strokePath (val, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Colours::panel.brighter (0.08f));
    g.fillEllipse (juce::Rectangle<float> (r * 1.3f, r * 1.3f).withCentre (c));
    juce::Point<float> tip (c.x + std::sin (ang) * r * 0.55f, c.y - std::cos (ang) * r * 0.55f);
    g.setColour (Colours::text);
    g.drawLine ({ c.getPointOnCircumference (r * 0.15f, ang), tip }, 2.0f);
}

void EfLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& col, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : col;
    if (down) c = c.brighter (0.2f); else if (over) c = c.brighter (0.08f);
    g.setColour (c); g.fillRoundedRectangle (r, 5.0f);
}

void EfLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    auto accent = b.findColour (juce::ToggleButton::tickColourId);
    const bool on = b.getToggleState();
    g.setColour (on ? accent.withAlpha (0.9f) : Colours::panelHi.brighter (over ? 0.12f : 0.0f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? juce::Colours::black : Colours::dim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawFittedText (on ? b.getButtonText() + " AN" : b.getButtonText() + " AUS", r.toNearestInt(), juce::Justification::centred, 1);
}

void EfLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (0, 0, (float) w, (float) h, 5.0f);
    juce::Path p; const float cx = (float) w - 12, cy = (float) h * 0.5f;
    p.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
    g.setColour (Colours::dim); g.fillPath (p);
}

void EfLookAndFeel::drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int w, int h, double progress, const juce::String& text)
{
    g.setColour (Colours::panelHi); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 4.0f);
    if (progress >= 0)
    {
        g.setColour (Colours::import);
        g.fillRoundedRectangle (0, 0, (float) (w * juce::jlimit (0.0, 1.0, progress)), (float) h, 4.0f);
    }
    g.setColour (Colours::text); g.setFont (juce::FontOptions (12.0f));
    g.drawText (text, 0, 0, w, h, juce::Justification::centred);
}

// ================================================================= ParamControl
ParamControl::ParamControl (juce::AudioProcessorValueTreeState& s, const ParamDef& d, juce::Colour a)
    : def (d), accent (a), state (s)
{
    auto* param = s.getParameter (d.id);
    setTooltip (T (d.name));
    if (d.type == PType::Choice)
    {
        combo = std::make_unique<juce::ComboBox>();
        combo->addItemList (choicesFor (d), 1);
        addAndMakeVisible (*combo);
        ca = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, d.id, *combo);
    }
    else if (d.type == PType::Bool)
    {
        toggle = std::make_unique<juce::ToggleButton> (T (d.shortName));
        toggle->setColour (juce::ToggleButton::tickColourId, accent);
        addAndMakeVisible (*toggle);
        ba = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, d.id, *toggle);
    }
    else
    {
        slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
        slider->setColour (juce::Slider::rotarySliderFillColourId, accent);
        slider->setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        slider->setVelocityBasedMode (false);
        slider->setMouseDragSensitivity (220);
        slider->setTooltip (T (d.name));
        addAndMakeVisible (*slider);
        sa = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, d.id, *slider);
        slider->setDoubleClickReturnValue (true, d.def);
        slider->onValueChange = [this] { updateValueText(); };
        valueLabel.setJustificationType (juce::Justification::centred);
        valueLabel.setFont (juce::FontOptions (11.0f));
        valueLabel.setColour (juce::Label::textColourId, Colours::dim);
        valueLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (valueLabel);
        updateValueText();
    }
    juce::ignoreUnused (param);
}

void ParamControl::updateValueText()
{
    if (slider == nullptr) return;
    if (auto* p = state.getParameter (def.id)) valueLabel.setText (p->getCurrentValueAsText(), juce::dontSendNotification);
}

void ParamControl::paint (juce::Graphics& g)
{
    if (compact) return;
    g.setColour (Colours::text.withAlpha (0.85f));
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    if (slider != nullptr) g.drawText (T (def.shortName), 0, getHeight() - 30, getWidth(), 14, juce::Justification::centred);
    else if (combo != nullptr) g.drawText (T (def.shortName), 0, 6, getWidth(), 14, juce::Justification::centred);
}

void ParamControl::resized()
{
    auto r = getLocalBounds();
    if (compact)
    {
        if (combo != nullptr) combo->setBounds (r);
        if (toggle != nullptr) toggle->setBounds (r);
        if (slider != nullptr) slider->setBounds (r);
        return;
    }
    if (slider != nullptr)
    {
        valueLabel.setBounds (r.removeFromBottom (15));
        r.removeFromBottom (15);
        slider->setBounds (r.reduced (6, 2));
    }
    else if (combo != nullptr) combo->setBounds (r.withTrimmedTop (24).withHeight (24).reduced (4, 0));
    else if (toggle != nullptr) toggle->setBounds (r.withSizeKeepingCentre (r.getWidth() - 8, 26));
}

// ================================================================= Section
Section::Section (const juce::String& t, juce::Colour a, juce::AudioProcessorValueTreeState& s,
                  std::initializer_list<const char*> ids, juce::Component* h, int hh)
    : title (t), accent (a), header (h), headerHeight (hh)
{
    for (auto* id : ids)
    {
        if (juce::String (id) == "|") { breaks.add (controls.size()); continue; }
        if (auto* d = findDef (id)) addAndMakeVisible (controls.add (new ParamControl (s, *d, accent)));
    }
    if (header != nullptr) addAndMakeVisible (header);
}

void Section::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::panel); g.fillRoundedRectangle (r, 8.0f);
    g.setColour (accent); g.fillRoundedRectangle (r.withHeight (3.0f).reduced (10, 0), 1.5f);
    g.setColour (Colours::text); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (title, 12, 8, getWidth() - 24, 18, juce::Justification::left);
}

void Section::resized()
{
    auto r = getLocalBounds().reduced (8).withTrimmedTop (22);
    if (header != nullptr) header->setBounds (r.removeFromTop (headerHeight).reduced (4, 2));
    const int cellW = 72, cellH = 84;
    int x = r.getX(), y = r.getY();
    for (int i = 0; i < controls.size(); ++i)
    {
        auto* c = controls[i];
        const int w = c->isWide() ? cellW * 3 / 2 : cellW;
        if ((x + w > r.getRight() || breaks.contains (i)) && x > r.getX()) { x = r.getX(); y += cellH; }
        c->setBounds (x, y, w, c->def.type == PType::Float || c->def.type == PType::Int ? cellH : cellH);
        x += w;
    }
}

// ================================================================= WavePreview
WavePreview::WavePreview (juce::AudioProcessorValueTreeState& s, const char* waveId, const char* noiseId, juce::Colour c, const char* prefix,
                          std::function<const Wavetable* (int)> resolver)
    : wave (s.getRawParameterValue (waveId)), noise (s.getRawParameterValue (noiseId)), colour (c), getTable (std::move (resolver))
{
    if (prefix != nullptr)
    {
        const juce::String px (prefix);
        type = s.getRawParameterValue (px + "Type"); table = s.getRawParameterValue (px + "Table");
        warpMode = s.getRawParameterValue (px + "WarpMode"); warp = s.getRawParameterValue (px + "Warp");
    }
    startTimerHz (15);
}

void WavePreview::timerCallback()
{
    float sig = wave->load() * 1000.0f + noise->load() * 100.0f;
    if (type != nullptr) sig += type->load() * 7.0f + table->load() * 13.0f + warpMode->load() * 17.0f + warp->load() * 19.0f;
    if (sig != lastSig) { lastSig = sig; repaint(); }
}

void WavePreview::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::bg); g.fillRoundedRectangle (r, 5.0f);
    const float w = juce::jlimit (0.0f, 1.0f, wave->load()) * 4.0f;
    const int seg = std::min (3, (int) w); const float fr = w - seg;
    auto shape = [&] (float t)
    {
        auto sine = std::sin (kTwoPi * t);
        auto tri  = t < 0.25f ? 4 * t : (t < 0.75f ? 2 - 4 * t : 4 * t - 4);
        float t2 = t + 0.5f; if (t2 >= 1) t2 -= 1; auto saw = 2 * t2 - 1;
        auto pulse = [t] (float pw) { return t < pw ? 1.0f : -1.0f; };
        switch (seg) { case 0: return sine * (1 - fr) + tri * fr; case 1: return tri * (1 - fr) + saw * fr;
                       case 2: return saw * (1 - fr) + pulse (0.5f) * fr; default: return pulse (0.5f - 0.42f * fr); }
    };
    juce::Path p; juce::Random rnd (42);
    const float n = noise->load();
    const Wavetable* wt = (type != nullptr && type->load() > 0.5f && getTable) ? getTable ((int) table->load()) : nullptr;
    const int wm = warpMode != nullptr ? (int) warpMode->load() : 0;
    const float wa = warp != nullptr ? warp->load() : 0.0f;
    for (int i = 0; i <= 200; ++i)
    {
        float t = std::fmod (i / 100.0f, 1.0f);
        if (wm > 0) t = warpPhase (t, wm, wa);
        const float base = wt != nullptr ? wt->lookup (t, wave->load(), 0) : shape (t);
        float v = base * (1 - n) + (rnd.nextFloat() * 2 - 1) * n;
        const float px = r.getX() + 6 + (r.getWidth() - 12) * i / 200.0f;
        const float py = r.getCentreY() - v * (r.getHeight() * 0.38f);
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    g.setColour (colour); g.strokePath (p, juce::PathStrokeType (1.8f));
}

// ================================================================= EnvelopeView
EnvelopeView::EnvelopeView (juce::AudioProcessorValueTreeState& s, juce::StringArray ids, juce::Colour c) : colour (c)
{
    for (int i = 0; i < 4; ++i) p[i] = s.getRawParameterValue (ids[i]);
    startTimerHz (15);
}

void EnvelopeView::timerCallback()
{
    bool changed = false;
    for (int i = 0; i < 4; ++i) if (p[i]->load() != last[i]) { last[i] = p[i]->load(); changed = true; }
    if (changed) repaint();
}

void EnvelopeView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::bg); g.fillRoundedRectangle (r, 5.0f);
    r = r.reduced (6, 6);
    const float a = std::sqrt (p[0]->load()), d = std::sqrt (p[1]->load()), s = p[2]->load(), rel = std::sqrt (p[3]->load());
    const float total = a + d + 0.8f + rel;
    auto X = [&] (float t) { return r.getX() + r.getWidth() * t / total; };
    auto Y = [&] (float v) { return r.getBottom() - r.getHeight() * v; };
    juce::Path path; path.startNewSubPath (X (0), Y (0));
    path.lineTo (X (a), Y (1));
    for (int i = 1; i <= 20; ++i) { const float t = i / 20.0f; path.lineTo (X (a + d * t), Y (s + (1 - s) * std::exp (-4.6f * t))); }
    path.lineTo (X (a + d + 0.8f), Y (s));
    for (int i = 1; i <= 20; ++i) { const float t = i / 20.0f; path.lineTo (X (a + d + 0.8f + rel * t), Y (s * std::exp (-6.9f * t))); }
    juce::Path fill (path); fill.lineTo (X (total), Y (0)); fill.closeSubPath();
    g.setColour (colour.withAlpha (0.15f)); g.fillPath (fill);
    g.setColour (colour); g.strokePath (path, juce::PathStrokeType (1.8f));
}

// ================================================================= WaveformView
void WaveformView::buildPeaks (const float* const* data, int channels, int len)
{
    peaks.clear();
    const int cols = 600;
    if (len <= 0) { repaint(); return; }
    for (int c = 0; c < cols; ++c)
    {
        const int a = (int) ((juce::int64) c * len / cols), b = std::max (a + 1, (int) ((juce::int64) (c + 1) * len / cols));
        float lo = 0, hi = 0;
        for (int ch = 0; ch < channels; ++ch)
            for (int i = a; i < b && i < len; ++i) { lo = std::min (lo, data[ch][i]); hi = std::max (hi, data[ch][i]); }
        peaks.push_back ({ lo, hi });
    }
    repaint();
}

void WaveformView::setAudio (const juce::AudioBuffer<float>* b, const juce::String& cap)
{
    caption = cap;
    if (b == nullptr) { peaks.clear(); repaint(); return; }
    buildPeaks (b->getArrayOfReadPointers(), b->getNumChannels(), b->getNumSamples());
}

void WaveformView::setAudioMono (const std::vector<float>& m, const juce::String& cap)
{
    caption = cap;
    const float* p = m.data();
    buildPeaks (&p, 1, (int) m.size());
}

void WaveformView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::bg); g.fillRoundedRectangle (r, 6.0f);
    if (peaks.empty())
    {
        g.setColour (Colours::dim); g.setFont (juce::FontOptions (14.0f));
        g.drawFittedText (emptyText, getLocalBounds().reduced (20), juce::Justification::centred, 3);
        return;
    }
    auto area = r.reduced (4, 14);
    const float mid = area.getCentreY(), hh = area.getHeight() * 0.5f;
    // dim outside start/end
    float s0 = 0, s1 = 1;
    for (auto& m : markers)
    {
        if (m.label == "S") s0 = m.param->convertFrom0to1 (m.param->getValue());
        if (m.label == "E") s1 = m.param->convertFrom0to1 (m.param->getValue());
    }
    g.setColour (colour.withAlpha (0.85f));
    const float colW = area.getWidth() / (float) peaks.size();
    for (size_t i = 0; i < peaks.size(); ++i)
    {
        const float rel = (float) i / (float) peaks.size();
        g.setColour (rel < std::min (s0, s1) || rel > std::max (s0, s1) ? colour.withAlpha (0.25f) : colour.withAlpha (0.85f));
        const float x = area.getX() + i * colW;
        g.fillRect (x, mid - peaks[i].second * hh, std::max (1.0f, colW - 0.3f), std::max (1.0f, (peaks[i].second - peaks[i].first) * hh));
    }
    for (auto& m : markers)
    {
        const float v = m.param->convertFrom0to1 (m.param->getValue());
        const float x = area.getX() + v * area.getWidth();
        g.setColour (m.colour); g.drawLine (x, r.getY() + 2, x, r.getBottom() - 2, 2.0f);
        g.fillRoundedRectangle (x - 9, r.getY() + 1, 18, 13, 3);
        g.setColour (juce::Colours::black); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (m.label, (int) x - 9, (int) r.getY() + 1, 18, 13, juce::Justification::centred);
    }
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    for (auto p : positions) { const float x = area.getX() + p * area.getWidth(); g.drawLine (x, area.getY(), x, area.getBottom(), 1.2f); }
    g.setColour (Colours::dim); g.setFont (juce::FontOptions (12.0f));
    g.drawText (caption, getLocalBounds().reduced (8, 2), juce::Justification::bottomLeft);
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    if (peaks.empty()) { if (onEmptyClick) onEmptyClick(); return; }
    dragging = -1; float best = 12.0f;
    auto area = getLocalBounds().toFloat().reduced (4, 14);
    for (size_t i = 0; i < markers.size(); ++i)
    {
        const float x = area.getX() + markers[i].param->convertFrom0to1 (markers[i].param->getValue()) * area.getWidth();
        if (std::abs (x - (float) e.x) < best) { best = std::abs (x - (float) e.x); dragging = (int) i; }
    }
    if (dragging >= 0) markers[(size_t) dragging].param->beginChangeGesture();
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    auto area = getLocalBounds().toFloat().reduced (4, 14);
    const float v = juce::jlimit (0.0f, 1.0f, ((float) e.x - area.getX()) / area.getWidth());
    auto* p = markers[(size_t) dragging].param;
    p->setValueNotifyingHost (p->convertTo0to1 (v));
    repaint();
}

void WaveformView::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0) markers[(size_t) dragging].param->endChangeGesture();
    dragging = -1;
}
} // namespace ef
