#pragma once
#include "PluginProcessor.h"
#include "UiComponents.h"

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
private:
    void timerCallback() override;
    EchoformProcessor& proc;
    ef::EfLookAndFeel lnf;
    std::unique_ptr<Content> content;
    juce::Array<juce::MidiDeviceInfo> knownMidiInputs;
    int midiScanTicks = 0;
    juce::TooltipWindow tooltips { this, 600 };
};
