#pragma once
// Chrome knobs with a green-to-red level ring, and the modular (Deep Lab) layer.
struct HydroLook : MxLookAndFeel {
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float t, float a0, float a1, juce::Slider&) override {
        const auto c = juce::Rectangle<int>(x, y, w, h).toFloat().getCentre();
        const float R = (float)juce::jmin(w, h) * 0.5f - 2.f, r = R * 0.74f;
        for (int i = 0; i < 25; ++i) {
            const float q = (float)i / 24.f, a = a0 + q * (a1 - a0);
            const bool lit = t > 0 && q <= t;
            const auto col = juce::Colour::fromHSV(0.33f * (1.f - q), 0.95f, 1.f, 1.f);
            juce::Line<float> seg(c.getPointOnCircumference(r + 2.f, a), c.getPointOnCircumference(R, a));
            if (lit) { g.setColour(col.withAlpha(0.3f)); g.drawLine(seg, 5.f); }
            g.setColour(lit ? col : juce::Colour(0xff333338)); g.drawLine(seg, 2.f);
        }
        juce::ColourGradient chrome(juce::Colours::white, c.x - r, c.y - r, juce::Colour(0xff34373c), c.x + r, c.y + r, false);
        chrome.addColour(0.35, juce::Colour(0xff9aa0a8)); chrome.addColour(0.55, juce::Colour(0xfff4f6f8)); chrome.addColour(0.75, juce::Colour(0xff666b73));
        g.setGradientFill(chrome); g.fillEllipse(c.x - r, c.y - r, r * 2, r * 2);
        const float a = a0 + t * (a1 - a0);
        g.setColour(juce::Colours::black);
        g.drawLine(juce::Line<float>(c.getPointOnCircumference(r * 0.3f, a), c.getPointOnCircumference(r - 1.f, a)), 2.5f);
    }
};

class ModularLayer : public juce::Component {
    struct Module : juce::Component {
        juce::String title; juce::StringArray names; juce::OwnedArray<juce::Slider> knobs;
        Module(juce::ValueTree state, const juce::String& def) {
            title = def.upToFirstOccurrenceOf(":", false, false);
            names.addTokens(def.fromFirstOccurrenceOf(":", false, false), ",", "");
            for (auto& n : names) {
                auto* s = knobs.add(new juce::Slider(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox));
                s->setRange(0, 1);
                const juce::Identifier id("lab_" + (title + "_" + n).retainCharacters("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"));
                if (!state.hasProperty(id)) state.setProperty(id, 0.5, nullptr);
                s->getValueObject().referTo(state.getPropertyAsValue(id, nullptr));
                addAndMakeVisible(s);
            }
        }
        void resized() override { for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds(6 + (i % 3) * 41, 20 + (i / 3) * 49, 38, 36); }
        void paint(juce::Graphics& g) override {
            g.setColour(juce::Colour(0xf00b0b0d)); g.fillRoundedRectangle(getLocalBounds().toFloat(), 7.f);
            g.setColour(juce::Colour(0xffd81f26)); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 7.f, 1.f);
            g.setFont(12.f); g.drawText(title, 6, 3, getWidth() - 12, 16, juce::Justification::left);
            g.setColour(juce::Colours::white); g.setFont(9.5f);
            for (int i = 0; i < names.size(); ++i) g.drawText(names[i], 4 + (i % 3) * 41, 56 + (i / 3) * 49, 42, 11, juce::Justification::centred);
        }
    };
    juce::Viewport view; juce::Component sheet; juce::OwnedArray<Module> mods;
public:
    explicit ModularLayer(juce::ValueTree state) {
        juce::StringArray d;
        const juce::String vco = ":FREQ,FINE,RANGE,PW,PWM,FM,SYNC,SHAPE,LEVEL", env = ":DELAY,ATTACK,HOLD,DECAY,SUSTAIN,RELEASE,CURVE,VELO,AMOUNT";
        for (int i = 1; i <= 9; ++i) d.add("VCO " + juce::String(i) + vco);
        for (int i = 1; i <= 6; ++i) d.add("ENV " + juce::String(i) + env);
        d.addTokens("NOISE:WHITE,PINK,RED,COLOR,RATE,LEVEL|LADDER LP:CUTOFF,RES,KEY,ENV,FM,DRIVE|HIGH PASS:CUTOFF,RES,KEY,ENV,FM,DRIVE|MULTIMODE:CUTOFF,RES,LP-HP,BP,NOTCH,SPREAD|FIXED BANK:63,125,250,500,1K,2K,4K,8K,OUT|FORMANT:VOWEL,SHIFT,RES,MORPH,FM,MIX|LFO 1-3:RATE A,RATE B,RATE C,SHAPE,PHASE,DEPTH|VCA BANK:GAIN 1,GAIN 2,GAIN 3,CV 1,CV 2,CV 3|CV MIXER:IN 1,IN 2,IN 3,IN 4,OFFSET,INVERT|SEQ 8-STEP:1,2,3,4,5,6,7,8,TEMPO|TRIG DELAY:TIME 1,TIME 2,GATE,DIVIDE,MULT,CHANCE|S&H SLEW:RATE,RISE,FALL,GLIDE,RANDOM,LEVEL|ENV FOLLOW:GAIN,ATTACK,RELEASE,THRESH,OFFSET,OUT|RING MOD:X,Y,BIAS,DRIVE,TONE,MIX|FREQ SHIFT:SHIFT,FINE,UP,DOWN,FEEDBK,MIX|VOCODER:BANDS,SHIFT,ATTACK,RELEASE,NOISE,MIX|WAVEFOLDER:FOLD,BIAS,SYMM,STAGES,CV,MIX|LOW PASS GATE:OPEN,DECAY,RES,DAMP,STRIKE,LEVEL|QUANTIZER:ROOT,SCALE,OCTAVE,RANGE,SLIDE,TRANS|LOGIC CLOCK:AND,OR,XOR,DIVIDE,SWING,RESET|EUCLIDEAN:STEPS,HITS,ROTATE,CHANCE,RATE,GATE|GRANULAR:POS,SIZE,DENSITY,SPRAY,PITCH,FREEZE|SPECTRAL:SMEAR,SHIFT,BLUR,TILT,FREEZE,MIX|PHYSICAL:EXCITE,STRING,BODY,DAMP,BRIGHT,POS|LOOPER:LENGTH,START,SPEED,DUB,DECAY,MIX|MPE TOUCH:PRESS,SLIDE,BEND,LIFT,RIBBON,CURVE|MACROS:M1,M2,M3,M4,M5,M6,M7,M8,MORPH|OUTPUT:PAN,SPREAD,WIDTH,SAT,LIMIT,VOLUME", "|", "");
        for (int i = 0; i < d.size(); ++i) { auto* m = mods.add(new Module(state, d[i])); sheet.addAndMakeVisible(m); m->setBounds((i % 8) * 131, (i / 8) * 172, 127, 168); }
        sheet.setSize(1048, ((mods.size() + 7) / 8) * 172);
        view.setViewedComponent(&sheet, false); view.setScrollBarsShown(true, false); addAndMakeVisible(view);
    }
    void resized() override { view.setBounds(getLocalBounds()); }
};

// The skin picture, drawn once in a fixed 1600x1300 space; real controls sit on top of it.
struct HydroSkin : juce::Component {
    juce::Image art = juce::ImageCache::getFromMemory(BinaryData::hydroskin_png, BinaryData::hydroskin_pngSize);
    float opacity = 0.8f;
    HydroSkin() = default;
    void paint(juce::Graphics& g) override { g.setOpacity(opacity); g.drawImage(art, getLocalBounds().toFloat()); }
};
struct SkinKnob : juce::Slider {
    bool locked = false, wired = false;
    SkinKnob() : juce::Slider(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox) {}
    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat().reduced(1.5f);
        const auto c = r.getCentre();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff69737f), r.getX() + 12, r.getY() + 10, juce::Colour(0xff11151b), r.getRight(), r.getBottom(), true));
        g.fillEllipse(r);
        g.setColour(locked ? juce::Colours::gold : juce::Colour(0xff56636f)); g.drawEllipse(r, 2.f);
        const float a = juce::MathConstants<float>::pi * (1.5f * (float)valueToProportionOfLength(getValue()) - 0.75f);
        g.setColour(wired ? juce::Colour(0xff3ee6d0) : juce::Colour(0xff8a939c));
        g.drawLine(juce::Line<float>(c.getPointOnCircumference(4.f, a), c.getPointOnCircumference(r.getWidth() * 0.46f, a)), 2.5f);
    }
    void mouseDown(const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) { locked = !locked; repaint(); } else if (!locked) juce::Slider::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override { if (!locked && !e.mods.isPopupMenu()) juce::Slider::mouseDrag(e); }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { if (!locked) juce::Slider::mouseWheelMove(e, w); }
};
