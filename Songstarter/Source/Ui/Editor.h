#pragma once
#include "Browser.h"
#include "Rack.h"
#include "Detail.h"
#include "../../../Source/CrtScreen.h"

namespace st
{
class Window;
class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit Editor (Processor&); ~Editor() override;
    static constexpr int baseW = 1280, baseH = 860;
    void paint (juce::Graphics& g) override { g.fillAll (Col::bg); } void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override; void fileDragMove (const juce::StringArray&, int, int) override; void fileDragExit (const juce::StringArray&) override; void filesDropped (const juce::StringArray&, int, int) override;
    Window& window() { return *content; }
    void setTube (bool on);
private:
    void timerCallback() override; juce::Point<int> inside (int x, int y) const;
    Processor& proc; Look look; juce::Component stage; std::unique_ptr<Window> content; std::unique_ptr<ef::CrtScreen> crt; juce::TooltipWindow tips { this, 600 };
};

class Window : public juce::Component, public juce::DragAndDropContainer, private juce::ChangeListener
{
public:
    explicit Window (Processor&); ~Window() override;
    void paint (juce::Graphics&) override; void paintOverChildren (juce::Graphics&) override; void resized() override; void tick(); void mouseDown (const juce::MouseEvent&) override;
    void use (const Item&, int slot); void useFile (const juce::File&, int slot, bool replaceAll = false); void slotMenu (int slot); void save (bool onlySlot); void takeApart (int slot); void clone (int slot); void editInCell (int slot);
    bool keyPressed (const juce::KeyPress&) override;
    std::function<void (bool)> onTube; std::function<void()> onCellClosed;
    Ctx ctx; Processor& proc; Browser browser; Rack rack; Detail detail;
    juce::TextButton prev { "<" }, next { ">" }, saveKey { "Speichern" }, back { T ("Zurück") }, play { "Start" }, tube { T ("Röhre") }; DragOut mix; juce::ComboBox root, mode; juce::Slider master;
private:
    struct SavePanel; std::unique_ptr<SavePanel> panel; struct CellWindow; std::unique_ptr<CellWindow> cellWindow; void closeCell(); int shownPercent = -1; void changeListenerCallback (juce::ChangeBroadcaster*) override { sync(); } void sync(); void step (int by); void say (const juce::String&);
    juce::Rectangle<int> lcd, song, meter; juce::String message; juce::uint32 messageAt = 0; float needle = 0; double shownBpm = 0; juce::String shownKey; std::unique_ptr<juce::SliderParameterAttachment> masterTie; int firstFree() const;
};
} // namespace st
