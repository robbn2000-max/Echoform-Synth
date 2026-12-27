#pragma once
#include "PluginProcessor.h"
#include "UiComponents.h"
#include "CrtScreen.h"

class EchoformEditor : public juce::AudioProcessorEditor,
                       public juce::FileDragAndDropTarget,
                       private juce::Timer
{
public:
    explicit EchoformEditor (EchoformProcessor&);
    ~EchoformEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;

    static constexpr int baseW = 1200, baseH = 900;

    class Content;
    ef::CrtScreen* getCrtScreen() const { return crt != nullptr && crt->isVisible() ? crt.get() : nullptr; }
    Content& getContent() { return *content; }
private:
    juce::Point<int> toStage (int x, int y) const;       // where a point of the window lies in the flat picture behind the tube
    juce::Component* hoverTab = nullptr; juce::uint32 hoverSince = 0; juce::Component::SafePointer<juce::Component> zoneOver;
    void timerCallback() override;
    void setCrt (bool on);
    EchoformProcessor& proc;
    ef::EfLookAndFeel lnf;
    juce::Component stage;                 // holds the scaled content; shown through the CRT screen
    std::unique_ptr<Content> content;
    std::unique_ptr<ef::CrtScreen> crt;
    juce::Array<juce::MidiDeviceInfo> knownMidiInputs;
    int midiScanTicks = 0;
    juce::TooltipWindow tooltips { this, 600 };
};
