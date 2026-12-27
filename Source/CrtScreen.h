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
    ~CrtScreen() override;
    void visibilityChanged() override;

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

    float curvature = 0.015f;

    // repaint statistics (tests / diagnostics): number of paints and display pixels warped
    struct Stats { juce::int64 paints = 0, pixels = 0, stagePixels = 0; double ms = 0; juce::Array<juce::Rectangle<int>> clips, stageRects; };
    Stats stats;   // curvature: 0 = flat; 0.015 bends the edges by 1.5 %

    // tube animations: switching the set on (a bright line opens into the picture) and a short
    // "channel change" roll with noise when the page changes
    void playPowerOn();
    void playChannelSwitch();
    void playPowerOff (std::function<void()> whenDark);
    // the living picture: snow, a slowly rolling hum bar, flicker and now and then a strip that loses its hold
    enum Ambient { still, light, full };
    void setAmbient (int level) { ambient = level; ambientClock(); repaint(); }
    int getAmbient() const { return ambient; }
    void showAmbientFrame (float seconds, bool tearing);                                    // tests
    void showAnimationFrame (int kind, float t) { stageReadyForAnim = false; anim = kind == 1 ? Anim::powerOn : (kind == 2 ? Anim::channel : Anim::none); animT = t; ++frameNo; repaint(); }   // tests

private:
    void forward (const juce::MouseEvent&, bool outside = false, bool buttonsReleased = false);
    juce::Component* hovered() const;
    juce::Rectangle<int> displayAreaFor (juce::Rectangle<int> stageArea) const;
    void renderStage (juce::Rectangle<int> stageArea, float scale);
    void warp (juce::Rectangle<int> displayArea, float scale);
    juce::Rectangle<int> clipToStageArea (juce::Rectangle<int> displayClip) const;
    void stageChanged (juce::Rectangle<int> stageLocalArea);
    struct StageWatcher;
    juce::RectangleList<int> stageDirty;   // stage areas whose cached pixels are stale (screen coords)
    juce::RectangleList<int> outDirty;     // display areas whose warped pixels are stale
    bool watching = false;
    void timerCallback() override;

    enum class Anim { none, powerOn, channel, powerOff };
    Anim anim = Anim::none;
    double animStart = 0;
    float animT = 1;            // 0..1 progress of the running animation
    juce::uint32 frameNo = 0;
    bool stageReadyForAnim = false;

    void ambientClock();
    void paintAmbient (juce::Graphics&);
    void stepAmbient (float dt);
    std::function<void()> afterOff;
    int ambient = still; juce::Image snow[6]; juce::Random rnd { 4711 }; double lastTick = 0;
    float humPos = 0.2f, flicker = 0, tearAt = 0.4f, tearSize = 0.05f, tearLeft = 0, nextTear = 4, cost = 0; juce::Point<int> snowAt; int snowNow = 0;
    struct Fleck { float x, y, w, a; }; std::vector<Fleck> flecks; juce::Rectangle<int> tearArea;

    juce::Component& stage;
    juce::Image cache;      // stage pixels (physical resolution)
    juce::Image out;        // warped pixels
    float lastPaintMs = 0;
    std::vector<float> rowX0, rowY0, rowGain, rowBorder;   // geometry of one row
    float cacheScale = 0;
    bool forwarding = false;
};
} // namespace ef
