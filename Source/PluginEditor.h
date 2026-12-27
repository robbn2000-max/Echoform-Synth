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

    static constexpr int baseW = 1200, baseH = 900;

    class Content;
    ef::CrtScreen* getCrtScreen() const { return crt != nullptr && crt->isVisible() ? crt.get() : nullptr; }
private:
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
