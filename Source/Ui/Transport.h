#pragma once
#include "../PluginProcessor.h"
#include "../UiComponents.h"

namespace ef
{
// Play/pause, stop and volume for everything that is only being listened to. The same three controls on every page:
// they always act on the preview that is running, wherever it was started.
class PreviewTransport : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    PreviewTransport (EchoformProcessor& p, juce::Colour c) : proc (p), colour (c) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void()> onPlay;              // nothing is running: start the chosen sound
    void visibilityChanged() override { if (isVisible()) startTimerHz (30); else stopTimer(); }
    void parentHierarchyChanged() override { visibilityChanged(); }

    juce::Rectangle<float> playArea() const { return { 0, 0, 58, (float) getHeight() }; }
    juce::Rectangle<float> stopArea() const { return { 63, 0, 44, (float) getHeight() }; }
    juce::Rectangle<float> volArea() const  { return { 113, 0, (float) getWidth() - 113, (float) getHeight() }; }
    juce::Rectangle<float> track() const    { return volArea().withTrimmedLeft (30).withTrimmedRight (12).withSizeKeepingCentre (volArea().getWidth() - 42, 6); }

    void paint (juce::Graphics& g) override
    {
        const bool running = proc.isPreviewing(), paused = proc.isPreviewPaused();
        key (g, playArea(), running && ! paused ? colour : juce::Colour (0xffd3c9b1), hover == 1, glowPlay);
        key (g, stopArea(), juce::Colour (0xffd3c9b1), hover == 2, 0);
        const auto pc = playArea().getCentre().translated (0, -1), sc = stopArea().getCentre().translated (0, -1);
        g.setColour (Colours::ink);
        // the sign morphs between a triangle and two bars
        {
            const float m = morph; juce::Path a, b;
            a.addQuadrilateral (pc.x - 7, pc.y - 8, pc.x - 7 + 6 + m * 1.0f - (1 - m) * 0.0f, pc.y - 8 + 4 * (1 - m), pc.x - 7 + 6 + m * 1.0f, pc.y + 8 - 4 * (1 - m), pc.x - 7, pc.y + 8);
            const float x = pc.x + 1 * m - 1 * (1 - m); a.closeSubPath();
            b.addQuadrilateral (x, pc.y - 8 * m - 4 * (1 - m), x + 7, pc.y - 8 * m, x + 7, pc.y + 8 * m, x, pc.y + 8 * m + 4 * (1 - m));
            g.fillPath (a); g.fillPath (b);
        }
        g.setColour (running ? Colours::ink : Colours::ink.withAlpha (0.45f)); g.fillRoundedRectangle (juce::Rectangle<float> (13, 13).withCentre (sc), 2);
        // progress of a file along the lower edge of the key
        if (const float p = proc.previewProgress(); p >= 0) { auto b = playArea().reduced (5, 0).removeFromBottom (7).withHeight (2.6f); g.setColour (Colours::ink.withAlpha (0.35f)); g.fillRoundedRectangle (b, 1.3f); g.setColour (juce::Colours::white.withAlpha (0.9f)); g.fillRoundedRectangle (b.withWidth (b.getWidth() * p), 1.3f); }
        // loudspeaker, waves grow with the volume
        const float v = proc.previewVolume(); const auto va = volArea(); const juce::Point<float> q (va.getX() + 11, va.getCentreY());
        g.setColour (Colours::text); juce::Path sp; sp.addRectangle (q.x - 7, q.y - 3, 4, 6); sp.addTriangle (q.x - 4, q.y - 3, q.x + 2, q.y - 8, q.x + 2, q.y + 8); sp.addTriangle (q.x - 4, q.y - 3, q.x + 2, q.y + 8, q.x - 4, q.y + 3); g.fillPath (sp);
        for (int i = 0; i < 2; ++i) { juce::Path w; w.addCentredArc (q.x + 2, q.y, 4.0f + 4.0f * (float) i, 4.0f + 4.0f * (float) i, 0, 0.8f, 2.34f, true); g.setColour (Colours::text.withAlpha (juce::jlimit (0.12f, 1.0f, (v - 0.1f - 0.4f * (float) i) * 4))); g.strokePath (w, juce::PathStrokeType (1.6f)); }
        const auto t = track();
        g.setColour (Colours::ink); g.fillRoundedRectangle (t.expanded (1.5f), 4);
        g.setColour (Colours::slot); g.fillRoundedRectangle (t, 3);
        g.setColour (colour); g.fillRoundedRectangle (t.withWidth (std::max (3.0f, t.getWidth() * v)), 3);
        const float level = running && ! paused ? juce::jlimit (0.0f, 1.0f, proc.outputLevel.load() * 1.4f) : 0.0f;
        g.setColour (juce::Colours::white.withAlpha (0.55f)); g.fillRoundedRectangle (t.withWidth (t.getWidth() * v * level).reduced (0, 1.6f), 2);
        g.setColour (Colours::ink.withAlpha (0.45f)); g.fillRect (t.getX() + t.getWidth() * 0.8f, t.getBottom() + 3, 1.2f, 4.0f);           // the sound's own level
        const auto th = juce::Rectangle<float> (13, 20).withCentre ({ t.getX() + t.getWidth() * v, t.getCentreY() });
        g.setColour (Colours::ink); g.fillRoundedRectangle (th, 3); g.setColour (hover == 3 ? Colours::cream : Colours::panelHi); g.fillRoundedRectangle (th.reduced (1.5f), 2); g.setColour (colour.darker (0.2f)); g.fillRect (th.getCentreX() - 0.8f, th.getY() + 4, 1.6f, th.getHeight() - 8);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int h = playArea().contains (e.position) ? 1 : (stopArea().contains (e.position) ? 2 : 3); if (h == hover) return;
        hover = h; setTooltip (h == 1 ? T ("Vorhören, noch einmal: Pause. Ein Druck auf die Klaviatur beendet das Vorhören.") : (h == 2 ? T ("Vorhören stoppen") : T ("Lautstärke beim Vorhören. Der Strich markiert den Originalpegel (Doppelklick)."))); repaint();
    }
    void mouseExit (const juce::MouseEvent&) override { hover = 0; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = volArea().contains (e.position);
        if (dragging) { mouseDrag (e); return; }
        if (playArea().contains (e.position)) { if (proc.isPreviewing()) proc.pausePreview (! proc.isPreviewPaused()); else if (onPlay) onPlay(); glowPlay = 1; }
        else if (stopArea().contains (e.position)) proc.stopPreview();
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! dragging) return; const auto t = track(); proc.setPreviewVolume ((e.position.x - t.getX()) / t.getWidth()); repaint(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (volArea().contains (e.position)) { proc.setPreviewVolume (0.8f); repaint(); } }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { proc.setPreviewVolume (proc.previewVolume() + w.deltaY * 0.4f); repaint(); }
private:
    static void key (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour base, bool over, float glow)
    {
        if (glow > 0.02f) { g.setColour (base.withAlpha (0.4f * glow)); g.fillRoundedRectangle (r.expanded (3 * glow), 8); }
        g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5);
        auto cap = r.reduced (1.5f).withTrimmedBottom (3); g.setColour (base.darker (0.3f)); g.fillRoundedRectangle (r.reduced (1.5f), 4);
        juce::ColourGradient f (base.brighter (over ? 0.3f : 0.14f), 0, cap.getY(), base.darker (0.06f), 0, cap.getBottom(), false); g.setGradientFill (f); g.fillRoundedRectangle (cap, 4);
    }
    void timerCallback() override
    {
        const bool running = proc.isPreviewing() && ! proc.isPreviewPaused(); const float to = running ? 1.0f : 0.0f; const bool any = proc.isPreviewing();
        const float m = morph; morph += (to - morph) * 0.35f; if (std::abs (to - morph) < 0.01f) morph = to; glowPlay *= 0.85f;
        if (m != morph || any || any != was || glowPlay > 0.02f || proc.previewVolume() != shownVol) { was = any; shownVol = proc.previewVolume(); repaint(); }
    }
    EchoformProcessor& proc; juce::Colour colour; int hover = 0; bool dragging = false, was = false; float morph = 0, glowPlay = 0, shownVol = -1;
};
} // namespace ef
