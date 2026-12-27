#pragma once
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>

namespace ef
{
// Shows a component tree ("stage") through a curved picture tube.
//
// The stage stays a normal, live child of the editor (focus, popups, text input and drag & drop work as usual),
// but this opaque screen sits on top of it, so JUCE never paints the stage directly. Instead the screen renders
// the stage into an off-screen image and draws it barrel-distorted, with curved scanlines and a dark tube border.
//
// Mouse input: the real mouse only ever touches the screen. Every event is mapped through the same curve the
// picture uses (display point -> stage point) and re-sent to the stage as a separate pointer source, so the
// control you see under the pointer is exactly the one that reacts.
class CrtScreen : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    explicit CrtScreen (juce::Component& stageToShow);

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    bool hitTest (int, int) override { return ! forwarding; }
    juce::MouseCursor getMouseCursor() override;
    juce::String getTooltip() override;

    // display point (local) -> stage point (local); also used by tests
    juce::Point<float> toStage (juce::Point<float> display) const;
    // stage point -> display point (numerical inverse of toStage)
    juce::Point<float> toDisplay (juce::Point<float> stagePoint) const;

    float curvature = 0.035f;   // 0 = flat; 0.035 bends the edges by ~3.5 %

    // tube animations: switching the set on (a bright line opens into the picture) and a short
    // "channel change" roll with noise when the page changes
    void playPowerOn();
    void playChannelSwitch();
    void showAnimationFrame (int kind, float t) { stageReadyForAnim = false; anim = kind == 1 ? Anim::powerOn : (kind == 2 ? Anim::channel : Anim::none); animT = t; ++frameNo; repaint(); }   // tests

private:
    void forward (const juce::MouseEvent&, bool outside = false, bool buttonsReleased = false);
    juce::Component* hovered() const;
    juce::Rectangle<int> displayAreaFor (juce::Rectangle<int> stageArea) const;
    void renderStage (juce::Rectangle<int> stageArea, float scale);
    void timerCallback() override;

    enum class Anim { none, powerOn, channel };
    Anim anim = Anim::none;
    double animStart = 0;
    float animT = 1;            // 0..1 progress of the running animation
    juce::uint32 frameNo = 0;
    bool stageReadyForAnim = false;

    juce::Component& stage;
    juce::Image cache;      // stage pixels (physical resolution)
    juce::Image out;        // warped pixels
    std::vector<float> rowX0, rowY0, rowGain, rowBorder;   // geometry of one row
    float cacheScale = 0;
    juce::Rectangle<int> selfRequested;
    bool forwarding = false;
};
} // namespace ef
