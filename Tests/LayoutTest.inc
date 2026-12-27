// Every parameter needs a control that can be seen and reached: reports controls cut off by their panel or
// overlapping a neighbour, and parameters without any control. Run alone with ECHOFORM_LAYOUT=1.
#include <ctime>
namespace layouttest
{
inline void visit (juce::Component& c, const juce::String& page, juce::StringArray& found, int& cut)
{
    if (auto* pc = dynamic_cast<ParamControl*> (&c))
    {
        found.addIfNotAlreadyThere (pc->def.id);
        auto* parent = pc->getParentComponent();
        const auto room = parent->getLocalBounds();
        bool bad = pc->getWidth() < 8 || pc->getHeight() < 8 || ! room.contains (pc->getBounds().withTrimmedBottom (std::min (12, pc->getHeight() / 4)));
        for (auto* s : parent->getChildren())
            if (s != pc && s->isVisible() && dynamic_cast<ParamControl*> (s) != nullptr && s->getBounds().reduced (3).intersects (pc->getBounds().reduced (3))) bad = true;
        if (bad) { ++cut; std::cout << "  cut off on " << page << ": " << pc->def.id << " " << pc->getBounds().toString() << " in " << room.toString() << "\n"; }
    }
    for (auto* ch : c.getChildren()) if (ch->isVisible() || dynamic_cast<Section*> (ch) != nullptr) visit (*ch, page, found, cut);   // the editors of the effect modules take turns in one place
}

inline void testControlsVisible()
{
    EchoformProcessor p; p.prepareToPlay (44100, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (1200, 900);
    juce::StringArray found; int cut = 0;
    for (auto* t : { "Library", "Synth", "Bass-Labor", "Sampler", "Klang-Import", "Sample-Finder", "Effekte" })
    {
        if (auto* b = findButton (*ed, juce::String::fromUTF8 (t))) b->onClick();
        visit (*ed, juce::String::fromUTF8 (t), found, cut);
    }
    juce::StringArray none;
    for (auto& d : paramDefs()) if (! found.contains (d.id)) none.add (d.id);
    std::cout << "controls: " << found.size() << " parameters shown, without a standard control: " << none.joinIntoString (" ") << "\n";
    CHECK (cut == 0, "every control is fully visible inside its panel");
}
}

// Drawing cost per page on this machine: CPU time of one picture of the whole window, and of the part the library
// animates all the time (world strip). Run alone with ECHOFORM_UICOST=1; ECHOFORM_UISCALE=2 for a Retina display.
namespace uicost
{
inline void report()
{
    EchoformProcessor p; p.prepareToPlay (44100, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (1200, 900);
    const float scale = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_UISCALE", "1").getFloatValue();
    auto cost = [&] (juce::Rectangle<int> area, int n)
    {
        for (int i = 0; i < 2; ++i) ed->createComponentSnapshot (area, true, scale);     // fill the caches first
        const auto t0 = std::clock();
        for (int i = 0; i < n; ++i) ed->createComponentSnapshot (area, true, scale);
        return 1000.0 * (double) (std::clock() - t0) / CLOCKS_PER_SEC / n;
    };
    for (auto* t : { "Library", "Synth", "Bass-Labor", "Sampler", "Klang-Import", "Sample-Finder", "Effekte" })
    {
        if (auto* b = findButton (*ed, juce::String::fromUTF8 (t))) b->onClick();
        if (auto* e = dynamic_cast<EchoformEditor*> (ed.get())) if (auto* crt = e->getCrtScreen()) crt->showAnimationFrame (0, 1.0f);
        std::cout << t << ": whole window " << juce::String (cost (ed->getLocalBounds(), 8), 1) << " ms";
        if (juce::String (t) == "Library") std::cout << ", world strip " << juce::String (cost ({ 0, 160, 1200, 150 }, 8), 1) << " ms, one picture " << juce::String (cost ({ 180, 175, 160, 115 }, 20), 1) << " ms";
        std::cout << "\n";
    }
}
}
