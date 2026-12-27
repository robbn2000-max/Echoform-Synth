// The effects page: the signal chain as a row of modules, the chosen one large underneath. Part of PluginEditor.cpp.
#pragma once

struct FxModule
{
    const char* name; const char* power; bool byMix; float wake;       // byMix: no switch of its own, it is on while its amount is above zero
    std::vector<const char*> ids; const char* hint;
};

inline const std::vector<FxModule>& fxModules()
{
    static const std::vector<FxModule> m {
        { "Gate",        "gateOn",   false, 1,     { "gateOn", "gateThr", "gateRel" }, "Macht zu, sobald es leiser wird als die Schwelle. Räumt zwischen verzerrten Riffs auf." },
        { "Kompressor",  "compOn",   false, 1,     { "compOn", "compThr", "compRatio", "|", "compAtk", "compRel", "compGain" }, "Zieht laute Stellen herunter. Langer Attack lässt den Anschlag durch." },
        { "Transienten", "trnAtk",   true,  0.4f,  { "trnAtk", "trnSus" }, "Mehr oder weniger Anschlag und Ausklang, ohne Schwelle." },
        { "Verstärker",  "drvOn",    false, 1,     { "drvOn", "drvType", "drvCab", "drvGain", "drvMix", "drvLevel", "|", "drvBass", "drvMid", "drvTreble" }, "Gitarren- und Bassverstärker mit Box. Von warm bis High-Gain, vierfach überabgetastet." },
        { "EQ",          "eqOn",     false, 1,     { "eqOn", "eqCut", "eqLow", "|", "eqMidF", "eqMid", "eqHigh" }, "Low-Cut, Tiefen, bewegliche Mitten, Höhen." },
        { "Breite",      "fxWidth",  true,  0.35f, { "fxWidth", "fxWidthMode" }, "Klar: nur Phasendrehung, kein Echo, gut für Drums. Diffus: weiche Kurzechos für Flächen. Mono bleibt in beiden Fällen gleich." },
        { "Chorus",      "chorusMix",true,  0.4f,  { "chorusMix", "chorusRate", "chorusDepth" }, "Verdoppelt den Klang leicht verstimmt." },
        { "Phaser",      "phsOn",    false, 1,     { "phsOn", "phsRate", "phsDepth", "|", "phsFb", "phsMix" }, "Wandernde Kerben im Spektrum." },
        { "Flanger",     "flgOn",    false, 1,     { "flgOn", "flgRate", "flgDepth", "|", "flgFb", "flgMix" }, "Kammfilter, der auf und ab läuft. Negatives Feedback klingt hohl." },
        { "Ringmod",     "rngMix",   true,  0.5f,  { "rngMix", "rngFreq" }, "Multipliziert mit einem Sinus: Glocken, Roboter, Metall." },
        { "Tremolo",     "trmOn",    false, 1,     { "trmOn", "trmType", "trmSync", "trmDiv", "|", "trmRate", "trmDepth" }, "Lautstärke, Panorama oder harter Zerhacker im Takt des Songs." },
        { "Lo-Fi",       "lofOn",    false, 1,     { "lofOn", "lofBits", "lofRate", "|", "lofWow", "lofNoise", "lofTone" }, "Alter Sampler und leierndes Band. Knistern folgt dem Klang." },
        { "Delay",       "delayMix", true,  0.25f, { "delayMix", "delayType", "delayFb", "delayPing", "|", "delaySync", "delayDiv", "delayTime" }, "Echo im Takt: digital, als Bandecho, dunkel oder durchs Telefon." },
        { "Hall",        "reverbMix",true,  0.2f,  { "reverbMix", "reverbType", "reverbSize", "|", "reverbDamp", "reverbPre", "reverbCut" }, "Klassik ist der bisherige Hall. Dazu Raum, Halle, Platte, Feder und Schimmer." },
        { "Limiter",     "limOn",    false, 1,     { "limOn", "limGain", "limCeil" }, "Hebt an und hält die Spitzen an der Decke." },
        { "Ausgang",     nullptr,    false, 1,     { "master" }, "Lautstärke der ganzen Instanz." } };
    return m;
}

// Small moving picture of what a module does, drawn from its real settings
inline void drawFx (juce::Graphics& g, juce::Rectangle<float> r, int i, const std::function<float (const char*)>& p, float t, float level, bool on, bool big)
{
    const auto col = on ? Colours::phosphor : Colours::phosphor.withAlpha (0.35f); const float lw = big ? 2.2f : 1.5f, w = r.getWidth(), h = r.getHeight(), cy = r.getCentreY();
    auto wave = [&] (std::function<float (float)> f, juce::Colour c, float width) { juce::Path q; const int N = big ? 220 : 60; for (int k = 0; k <= N; ++k) { const float u = (float) k / (float) N, y = juce::jlimit (-1.0f, 1.0f, f (u)); const float X = r.getX() + u * w, Y = cy - y * h * 0.46f; if (k == 0) q.startNewSubPath (X, Y); else q.lineTo (X, Y); } if (big && on) Theme::glowPath (g, q, c, width); else { g.setColour (c); g.strokePath (q, juce::PathStrokeType (width)); } };
    auto sine = [] (float x) { return std::sin (kTwoPi * x); };
    const float move = on ? t : 0.0f; g.setColour (col);
    switch (i)
    {
        case 0:  { const float thr = juce::jlimit (0.05f, 0.95f, (p ("gateThr") + 80) / 80); for (int k = 0; k < (big ? 48 : 16); ++k) { const float u = (float) k / (big ? 48.0f : 16.0f), a = std::abs (sine (u * 2.3f + move * 0.2f)) * (0.5f + 0.5f * std::abs (sine (u * 5.1f))); const bool open = a > thr * 0.8f; g.setColour (col.withMultipliedAlpha (open ? 1.0f : 0.22f)); const float bw = w / (big ? 48.0f : 16.0f), bh = a * h * 0.9f * (open ? 1 : 0.25f); g.fillRect (r.getX() + u * w, cy - bh / 2, bw * 0.6f, bh); } g.setColour (Colours::amber.withAlpha (on ? 0.8f : 0.3f)); g.fillRect (r.getX(), cy - thr * 0.36f * h, w, 1.0f); break; }
        case 1:  { const float T0 = juce::jlimit (0.1f, 0.95f, (p ("compThr") + 60) / 60), ra = p ("compRatio"); juce::Path q; q.startNewSubPath (r.getX(), r.getBottom()); q.lineTo (r.getX() + T0 * w, r.getBottom() - T0 * h); q.lineTo (r.getRight(), r.getBottom() - (T0 + (1 - T0) / ra) * h); g.strokePath (q, juce::PathStrokeType (lw)); const float in = on ? juce::jlimit (0.0f, 1.0f, 0.25f + level) : 0.25f, out = in < T0 ? in : T0 + (in - T0) / ra; const juce::Point<float> d (r.getX() + in * w, r.getBottom() - out * h); g.setColour (Colours::amber.withAlpha (on ? 1.0f : 0.4f)); g.fillEllipse (juce::Rectangle<float> (big ? 9.0f : 5.0f, big ? 9.0f : 5.0f).withCentre (d)); break; }
        case 2:  { const float a = p ("trnAtk"), s = p ("trnSus"); wave ([&] (float u) { const float x = std::fmod (u * 2 + move * 0.35f, 1.0f), e = std::exp (-x * (26.0f - 14 * a)) * (0.65f + 0.35f * a) + 0.35f * std::exp (-x * (5.0f - 3.4f * s)) * (1 + 0.5f * s); return e * sine (x * 15) ; }, col, lw); break; }
        case 3:  { const float k = 1 + 14 * p ("drvGain"); const juce::Point<float> c (r.getX() + w * (big ? 0.2f : 0.5f), cy); const float R = std::min (h * 0.46f, w * 0.3f), push = on ? level * 3.0f * sine (t * 9) : 0; for (float q : { 1.0f, 0.78f, 0.52f, 0.24f }) { g.setColour (col.withMultipliedAlpha (q < 0.3f ? 0.9f : 0.75f)); const float d = 2 * R * q + push * (1 - q) * 3; if (q < 0.3f) g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (c)); else g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (c), lw * 0.8f); } if (big) { r = r.withTrimmedLeft (w * 0.42f); juce::Path q; for (int n = 0; n <= 160; ++n) { const float u = (float) n / 160, y = std::tanh (k * sine (u * 2 + move * 0.4f) * (0.7f + 0.3f * sine (u * 7))); const float X = r.getX() + u * r.getWidth(), Y = cy - y * h * 0.36f; if (n == 0) q.startNewSubPath (X, Y); else q.lineTo (X, Y); } Theme::glowPath (g, q, on ? Colours::amber : col, lw); } break; }
        case 4:  { const float lc = p ("eqCut"), lo = p ("eqLow"), mf = p ("eqMidF"), mi = p ("eqMid"), hi = p ("eqHigh"); if (big) { g.setColour (col.withMultipliedAlpha (0.2f)); for (float f : { 100.0f, 1000.0f, 10000.0f }) g.fillRect (r.getX() + std::log (f / 20) / std::log (1000.0f) * w, r.getY(), 1.0f, h); g.fillRect (r.getX(), cy, w, 1.0f); } wave ([&] (float u) { const float f = 20 * std::pow (1000.0f, u); float db = lo / (1 + std::pow (f / 180, 2.0f)) + hi / (1 + std::pow (5200 / f, 2.0f)) + mi * std::exp (-std::pow (std::log2 (f / mf) * 1.1f, 2.0f)); if (lc > 20.5f) db -= 10 * std::log10 (1 + std::pow (lc / f, 4.0f)); return db / 20; }, col, lw); break; }
        case 5:  { const float a = p ("fxWidth"); for (int s : { -1, 1 }) for (int k = 0; k < 3; ++k) { const float x = r.getCentreX() + (float) s * w * (0.06f + (0.10f + 0.12f * a) * (float) (k + 1) + 0.02f * a * sine (move * 0.5f + 0.2f * (float) k)); juce::Path q; q.addCentredArc (x, cy, w * 0.05f, h * (0.16f + 0.09f * (float) k), 0, s < 0 ? kTwoPi * 0.5f + 0.4f : 0.4f, s < 0 ? kTwoPi - 0.4f : kTwoPi * 0.5f - 0.4f, true); g.setColour (col.withMultipliedAlpha (1 - 0.22f * (float) k)); g.strokePath (q, juce::PathStrokeType (lw)); } g.fillEllipse (juce::Rectangle<float> (h * 0.13f, h * 0.13f).withCentre (r.getCentre())); break; }
        case 6:  { const float d = p ("chorusDepth"); for (int k = 0; k < 3; ++k) wave ([&] (float u) { return 0.62f * sine (u * 2 + 0.05f * (float) (k - 1) * (1 + 3 * d * sine (move * p ("chorusRate") * 0.5f + 0.33f * (float) k))); }, col.withMultipliedAlpha (k == 1 ? 1.0f : 0.5f), k == 1 ? lw : lw * 0.7f); break; }
        case 7:  { const float s = 0.5f + 0.5f * sine (move * p ("phsRate")); wave ([&] (float u) { float y = 0.75f; for (int k = 0; k < 3; ++k) { const float c = 0.12f + 0.26f * (float) k + s * p ("phsDepth") * 0.25f; y -= 1.35f * std::exp (-std::pow ((u - c) * (13 + 14 * p ("phsFb")), 2.0f)); } return y; }, col, lw); break; }
        case 8:  { const float s = 0.5f + 0.5f * sine (move * p ("flgRate")); wave ([&] (float u) { return 0.8f * std::cos (kTwoPi * u * (3 + 7 * (1 - s * p ("flgDepth")))) * (0.55f + 0.45f * std::abs (p ("flgFb"))); }, col, lw); break; }
        case 9:  { const float f = 2 + 5 * std::log2 (p ("rngFreq") / 5) / 9.6f; wave ([&] (float u) { return 0.9f * sine (u * 1.5f + move * 0.1f) * (1 - p ("rngMix") + p ("rngMix") * sine (u * f * 2.2f - move * 0.3f)); }, col, lw); break; }
        case 10: { const int ty = (int) p ("trmType"); const float d = p ("trmDepth"); auto env = [&] (float u) { const float x = u * 2 - move * 0.5f, y = x - std::floor (x); return ty == 2 ? (y < 0.5f ? 1.0f : 1 - d) : 1 - d * (0.5f - 0.5f * std::cos (kTwoPi * y)); }; wave ([&] (float u) { return 0.85f * env (u) * sine (u * 17); }, col, lw * 0.8f); if (big) wave ([&] (float u) { return 0.88f * env (u); }, Colours::amber.withAlpha (on ? 0.8f : 0.3f), 1.4f); break; }
        case 11: { const float q = 2 + 16 * (1 - p ("lofBits")), sr = 6 + 50 * (1 - p ("lofRate")); wave ([&] (float u) { const float x = std::floor (u * sr) / sr + 0.02f * p ("lofWow") * sine (u * 3 + move * 0.6f); return std::round (0.8f * sine (x * 1.7f + move * 0.15f) * q) / q; }, col, lw); break; }
        case 12: { const float fb = p ("delayFb"); float a = 1; for (int k = 0; k < 7 && a > 0.04f; ++k) { const float x = r.getX() + w * (0.05f + 0.14f * (float) k), lit = on ? std::max (0.0f, 1 - 6 * std::abs (std::fmod (move * 1.4f, 1.4f) - 0.14f * (float) k)) : 0; g.setColour (col.interpolatedWith (juce::Colours::white, lit).withMultipliedAlpha (0.3f + 0.7f * a)); const float bh = h * 0.85f * a, dx = p ("delayPing") > 0.5f ? (k % 2 == 0 ? -1.0f : 1.0f) * h * 0.08f : 0.0f; g.fillRoundedRectangle (x, cy - bh / 2 + dx, w * 0.06f, bh, 1.5f); a *= k == 0 ? 0.75f : std::max (0.15f, fb); } break; }
        case 13: { juce::Random q (5); const float s = p ("reverbSize"), n = big ? 150.0f : 36.0f; for (int k = 0; k < (int) n; ++k) { const float u = q.nextFloat(), a = std::exp (-u * (6.0f - 4.6f * s)), v = (q.nextFloat() - 0.5f) * a, tw = 0.6f + 0.4f * sine (move * (0.3f + q.nextFloat()) + q.nextFloat()); g.setColour (col.withMultipliedAlpha (a * tw)); const float d = (big ? 5.0f : 2.8f) * (0.4f + a); g.fillEllipse (juce::Rectangle<float> (d, d).withCentre ({ r.getX() + u * w, cy + v * h })); } break; }
        case 14: { const float k = 0.8f + p ("limGain") * 0.10f, top = 0.72f; wave ([&] (float u) { return juce::jlimit (-top, top, k * sine (u * 2 + move * 0.3f) * (0.6f + 0.4f * sine (u * 5))); }, col, lw); g.setColour (Colours::synth.withAlpha (on ? 0.9f : 0.3f)); g.fillRect (r.getX(), cy - top * h * 0.46f - 2, w, 1.2f); g.fillRect (r.getX(), cy + top * h * 0.46f + 1, w, 1.2f); break; }
        default: { const int n = big ? 24 : 10; for (int k = 0; k < n; ++k) { const float u = (float) k / (float) n; const bool lit = juce::jlimit (0.0f, 1.0f, level * 1.3f) > u; g.setColour ((u > 0.85f ? juce::Colour (0xffe0503c) : (u > 0.65f ? Colours::amber : Colours::phosphor)).withAlpha (lit ? 1.0f : 0.22f)); g.fillRoundedRectangle (r.getX() + u * w, cy - h * 0.3f, w / (float) n * 0.7f, h * 0.6f, 1.5f); } break; }
    }
}

class FxPage : public juce::Component, private juce::Timer
{
public:
    // the chain: a tile per module in the order the sound passes them
    class Chain : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Chain (FxPage& p) : page (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); glow.resize (fxModules().size(), 0.0f); }
        juce::Rectangle<float> tile (int i) const { const float w = ((float) getWidth() - 7 * 7) / 8, h = ((float) getHeight() - 8) / 2; return { (float) (i % 8) * (w + 7), (float) (i / 8) * (h + 8), w, h }; }
        juce::Rectangle<float> power (int i) const { return tile (i).removeFromRight (30).removeFromTop (30).reduced (4); }
        int at (juce::Point<float> q) const { for (int i = 0; i < 16; ++i) if (tile (i).contains (q)) return i; return -1; }
        void paint (juce::Graphics& g) override
        {
            for (int i = 0; i < 16; ++i)
            {
                const auto r = tile (i); const bool on = page.isOn (i), sel = page.chosen == i; const float gl = glow[(size_t) i];
                // cable to the next module, a pulse runs along while sound passes
                if (i != 7 && i != 15) { const auto a = juce::Point<float> (r.getRight(), r.getCentreY()); g.setColour (Colours::ink); g.fillRect (a.x - 1, a.y - 3, 9.0f, 6.0f); g.setColour (Colours::import.withAlpha (0.35f + 0.65f * std::max (0.0f, page.level * 2 * (0.5f + 0.5f * std::sin (page.clock * 9 - (float) i * 0.9f))))); g.fillRect (a.x - 1, a.y - 1.2f, 9.0f, 2.4f); }
                if (sel || gl > 0.02f) { g.setColour ((sel ? Colours::amber : Colours::fx).withAlpha (sel ? 0.9f : 0.35f * gl)); g.fillRoundedRectangle (r.expanded (2.5f), 7); }
                g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5);
                const auto base = Colours::panel.interpolatedWith (Colours::fx, 0.38f * gl).brighter (hover == i ? 0.12f : 0.0f);
                juce::ColourGradient cg (base.brighter (0.12f), 0, r.getY(), base.darker (0.12f), 0, r.getBottom(), false); g.setGradientFill (cg); g.fillRoundedRectangle (r.reduced (1.5f), 4);
                auto in = r.reduced (7); auto scr = in.removeFromLeft (in.getHeight()); in.removeFromLeft (7);
                g.setColour (Colours::ink); g.fillRoundedRectangle (scr, 4); g.setColour (Colours::glass); g.fillRoundedRectangle (scr.reduced (1.5f), 3);
                { juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (scr.reduced (2).toNearestInt()); drawFx (g, scr.reduced (6, 9), i, page.get, page.clock, page.level, on, false); }
                g.setColour (Colours::text); g.setFont (Theme::browser (15.0f, true)); g.drawFittedText (T (fxModules()[(size_t) i].name), in.withTrimmedTop (21).withHeight (19).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
                g.setColour (Colours::text.withAlpha (0.65f)); g.setFont (Theme::browser (12.0f)); g.drawFittedText (page.summary (i), in.withTrimmedTop (39).withHeight (17).toNearestInt(), juce::Justification::centredLeft, 1, 0.65f);
                g.setColour (Colours::text.withAlpha (0.35f)); g.setFont (Theme::mono (10.0f)); g.drawText (juce::String (i + 1), in.withHeight (14).toNearestInt(), juce::Justification::centredLeft);
                if (fxModules()[(size_t) i].power != nullptr)
                {
                    const auto pw = power (i); g.setColour (Colours::ink); g.fillEllipse (pw); g.setColour (Colours::slot.interpolatedWith (Colours::fx.brighter (0.5f), gl)); g.fillEllipse (pw.reduced (2));
                    const auto ic = pw.reduced (6.5f); juce::Path arc; arc.addCentredArc (ic.getCentreX(), ic.getCentreY() + 0.4f, ic.getWidth() * 0.5f, ic.getHeight() * 0.5f, 0, 0.75f, kTwoPi - 0.75f, true); g.setColour (on ? Colours::ink : Colours::phosphor.withAlpha (0.6f)); g.strokePath (arc, juce::PathStrokeType (1.6f)); g.drawLine (ic.getCentreX(), ic.getY() - 1, ic.getCentreX(), ic.getCentreY(), 1.6f);
                }
            }
        }
        void mouseMove (const juce::MouseEvent& e) override { const int h = at (e.position); if (h != hover) { hover = h; setTooltip (h >= 0 ? T (fxModules()[(size_t) h].hint) : juce::String()); repaint(); } }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseDown (const juce::MouseEvent& e) override { const int i = at (e.position); if (i < 0) return; if (power (i).expanded (3).contains (e.position)) page.toggle (i); page.choose (i); }
        void mouseDoubleClick (const juce::MouseEvent& e) override { const int i = at (e.position); if (i >= 0 && ! power (i).expanded (3).contains (e.position)) page.toggle (i); }
        FxPage& page; std::vector<float> glow; int hover = -1;
    };

    class Display : public juce::Component
    {
    public:
        explicit Display (FxPage& p) : page (p) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat(); Theme::metalPanel (g, *this, b, Colours::panel); auto glass = Theme::crt (g, *this, b.reduced (8)); const int i = page.chosen;
            { juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (glass.toNearestInt()); drawFx (g, glass.reduced (18, 34).withTrimmedBottom (18), i, page.get, page.clock, page.level, page.isOn (i), true); }
            g.setColour (Colours::phosphor); g.setFont (Theme::browser (13.0f)); g.drawFittedText (T (fxModules()[(size_t) i].hint), glass.reduced (12, 8).removeFromBottom (34).toNearestInt(), juce::Justification::bottomLeft, 2, 0.8f);
            if (i == 1 && page.isOn (1)) { g.setFont (Theme::mono (13.0f)); g.setColour (Colours::amber); g.drawText ("-" + juce::String (page.proc.compReduction(), 1) + " dB", glass.reduced (12, 8).removeFromTop (16), juce::Justification::centredRight); }
            Theme::crtOverlay (g, *this, glass);
        }
        FxPage& page;
    };

    FxPage (EchoformProcessor& p, juce::AudioProcessorValueTreeState& s)
        : proc (p), chain (*this), display (*this), monitor (p),
          sidechain (T ("Sidechain / Ducking"), Colours::import, s, { "scSource", "scTarget", "scAmount", "scThreshold", "scAttack", "scRelease", "scChan" }),
          routes (T ("Effekte wirken auf"), Colours::fx, s, { "fxToSynth", "fxToSampler", "fxToBass" }),
          cubase (T ("CELL in Cubase"), T ("• Sounds im Cubase-Browser: Mit der Taste erscheint die ganze Library im Preset-Feld oben am Plug-in-Fenster und in der MediaBay, sortiert nach Kategorie, Stil und Charakter.\n• Sidechain: Im Plug-in-Fenster oben die Sidechain-Taste drücken und die Kick-Spur als Quelle wählen. CELL hört dann von selbst darauf; Stärke und Ziel stellst du hier ein.\n• Sidechain per MIDI: Quelle „MIDI-Trigger“ wählen und eine MIDI-Spur auf den Trigger-Kanal (Standard 16) legen. Die Noten ducken, ohne zu klingen.\n• Einzelausgänge: Unter Studio › VST-Instrumente Rechtsklick auf CELL, „Ausgänge aktivieren“. Synth, Sampler, Bass und Kick bekommen je einen eigenen Mixerkanal, trocken und gleich laut.\n• Zwei MIDI-Spuren auf eine Instanz: Synth, Sampler und Bass-Labor auf verschiedene MIDI-Kanäle legen.\n• Delay, Tremolo, LFO und Wobble folgen dem Projekttempo, Tremolo und Wobble auch der Taktposition.\n• Drum-Sampler: Die Pads liegen ab C1, wie in Groove Agent. Im Schlagzeug-Editor passt die GM-Map.\n• Projekte und .vstpreset-Dateien enthalten auch geladene Samples und Pads.\n\nKlick schließt diese Seite."), Colours::fx, 14.0f)
    {
        get = [this] (const char* id) { return proc.getParamValue (id); };
        for (auto* c : std::initializer_list<juce::Component*> { &chain, &display, &sidechain, &routes, &monitor, &toBrowser, &helpButton }) addAndMakeVisible (c);
        for (auto& m : fxModules()) addChildComponent (editors.add (new Section (T (m.name), Colours::fx, s, m.ids)));
        addChildComponent (cubase); cubase.addMouseListener (this, false);
        helpButton.setButtonText (T ("So arbeitet CELL in Cubase …")); helpButton.onClick = [this] { cubase.setVisible (true); cubase.toFront (false); };
        toBrowser.setButtonText (HostPresets::installed() ? T ("Sounds im Cubase-Browser aktualisieren") : T ("Alle Sounds in den Cubase-Browser legen"));
        toBrowser.setColour (juce::TextButton::buttonColourId, Colours::import);
        toBrowser.setTooltip (T ("Schreibt die Library als .vstpreset-Dateien in den Preset-Ordner des Systems. Eigene Cubase-Presets bleiben unberührt."));
        toBrowser.onClick = [this]
        {
            toBrowser.setEnabled (false); toBrowser.setButtonText (T ("Einen Moment …"));
            juce::SharedResourcePointer<PresetLibrary> lib;
            auto base = EchoformProcessor::defaultState(); auto list = lib->all(); for (auto& c : HostPresets::classics()) list.push_back (c);
            juce::Component::SafePointer<FxPage> safe (this);
            juce::Thread::launch ([base, list, safe]
            {
                const int n = HostPresets::write (base, list, HostPresets::folder());
                juce::MessageManager::callAsync ([n, safe] { if (safe != nullptr) { safe->toBrowser.setEnabled (true); safe->toBrowser.setButtonText (juce::String (n) + T (" Sounds liegen im Cubase-Browser")); } });
            });
        };
        choose (13);
    }
    void visibilityChanged() override { if (isVisible()) { cubase.setVisible (false); startTimerHz (30); } else stopTimer(); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.originalComponent == &cubase) cubase.setVisible (false); }

    bool isOn (int i) const
    {
        const auto& m = fxModules()[(size_t) i]; if (m.power == nullptr) return true;
        if (i == 2) return std::abs (get ("trnAtk")) > 0.004f || std::abs (get ("trnSus")) > 0.004f;
        return m.byMix ? get (m.power) > 0.002f : get (m.power) > 0.5f;
    }
    void toggle (int i)
    {
        const auto& m = fxModules()[(size_t) i]; if (m.power == nullptr) return;
        const bool on = isOn (i);
        if (! m.byMix) { proc.setParamValue (m.power, on ? 0.0f : 1.0f); return; }
        // modules without a switch remember their amount while they are off
        if (on) { kept[i] = get (m.power); proc.setParamValue (m.power, 0); if (i == 2) { keptSus = get ("trnSus"); proc.setParamValue ("trnSus", 0); } }
        else { proc.setParamValue (m.power, kept.count (i) && kept[i] != 0 ? kept[i] : m.wake); if (i == 2) proc.setParamValue ("trnSus", keptSus); }
    }
    void choose (int i) { chosen = i; for (int k = 0; k < editors.size(); ++k) editors[k]->setVisible (k == i); repaint(); }
    juce::String summary (int i) const
    {
        const auto& m = fxModules()[(size_t) i]; auto text = [this] (const char* id) { return proc.apvts.getParameter (id)->getCurrentValueAsText(); };
        if (! isOn (i)) return T ("aus");
        switch (i) { case 3: return text ("drvType"); case 10: return text ("trmType"); case 12: return text ("delayType") + " " + text ("delayMix"); case 13: return text ("reverbType") + " " + text ("reverbMix"); case 5: return text ("fxWidthMode") + " " + text ("fxWidth"); case 15: return text ("master"); default: return m.byMix ? text (m.power) : T ("an"); }
    }
    void timerCallback() override
    {
        clock += 1.0f / 30; const float l = juce::jlimit (0.0f, 1.0f, proc.outputLevel.load() * 1.2f); level += (l - level) * (l > level ? 0.6f : 0.15f);
        bool any = level > 0.01f; for (int i = 0; i < 16; ++i) { const float to = isOn (i) && i != 15 ? 1.0f : 0.0f; auto& v = chain.glow[(size_t) i]; if (std::abs (to - v) > 0.01f) { v += (to - v) * 0.25f; any = true; } any = any || (to > 0 && (++rest & 1) == 0); }
        if (any) { chain.repaint(); display.repaint(); }
        else if (float sig = 0; true) { for (auto* id : fxModules()[(size_t) chosen].ids) if (*id != '|') sig += get (id) * 17.3f; if (sig != lastSig) { lastSig = sig; chain.repaint(); display.repaint(); } }
    }
    void resized() override
    {
        auto r = getLocalBounds().withTrimmedBottom (4); cubase.setBounds (r.reduced (120, 60));
        chain.setBounds (r.removeFromTop (160)); r.removeFromTop (9);
        auto mid = r.removeFromTop (212); display.setBounds (mid.removeFromLeft (360)); mid.removeFromLeft (8); for (auto* e : editors) e->setBounds (mid); r.removeFromTop (8);
        auto left = r.removeFromLeft (sectionWidth (4, 3)); r.removeFromLeft (8); monitor.setBounds (r);
        sidechain.setBounds (left.removeFromTop (rowH)); left.removeFromTop (8);
        auto low = left.removeFromTop (rowH); routes.setBounds (low.removeFromLeft (sectionWidth (3) + 12)); low.removeFromLeft (10);
        toBrowser.setBounds (low.removeFromTop (36)); low.removeFromTop (8); helpButton.setBounds (low.removeFromTop (36));
    }
    EchoformProcessor& proc; std::function<float (const char*)> get;
    Chain chain; Display display; OutputMonitor monitor; juce::OwnedArray<Section> editors; Section sidechain, routes; InfoPanel cubase; juce::TextButton toBrowser, helpButton;
    std::map<int, float> kept; float keptSus = 0, clock = 0, level = 0, lastSig = 0; int chosen = 13, rest = 0;
};
