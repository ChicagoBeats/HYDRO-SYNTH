#include <JuceHeader.h>
using namespace juce;
struct Sec { const char* name; StringArray knobs; };
static const std::vector<Sec> secs = {
 {"OSC 1",{"Wave","Pitch","Detune","Level"}},{"OSC 2",{"Wave","Pitch","Detune","Level"}},{"OSC 3",{"Wave","Pitch","Detune","Level"}},
 {"FILTER",{"Cutoff","Res","Env","HighPass"}},{"AMP ENV",{"Attack","Decay","Sustain","Release"}},{"FILTER ENV",{"Attack","Decay","Sustain","Release"}},
 {"LFO",{"Rate","Filter","Vibrato"}},{"MIXER",{"Sub","Noise"}},{"DRIVE",{"Drive","Mix"}},{"CHORUS",{"Rate","Depth","Mix"}},
 {"DELAY",{"Time","Repeat","Mix"}},{"REVERB",{"Size","Mix"}},{"MASTER",{"Volume"}}};
enum { O1=0, CUT=12, RES, FENV, HP, AA, AD, AS, AR, FA, FD, FS, FR, LRATE, LFILT, LVIB, SUB, NOISE, DRV, DMIX, CRATE, CDEP, CMIX, DTIME, DREP, DLMIX, RSIZE, RMIX, VOL, NP };
static const StringArray cats = StringArray::fromTokens("AR Arpeggios,AT Atmospheres,BA Bass,BL Bells,BR Brass,CH Chords,CL Classical,DL Drumloops,DR Drums,EP Electric Piano,FL Flute,FX,GT Guitars,KY Keys,LD Leads,LL Live Loops,LP Live Loop Menu,MA Mallet,OC Orchestra,OR Organ,PD Pads,PL Plucks,PN Piano,SQ Sequences,ST Strings,SY Synths,TG Trancegate,TX Textures,VO Voices/Choir,WW Woodwinds,Splits/Layers,Single Layer Leads,Single Layer Pads,Single Layer Sequences,Arpeggio Library,Effect Library,Trance Gate Library", ",", "");
static const int perCat = 100000;
using Patch = std::array<float, NP>;

struct Proc : AudioProcessor {
  std::array<std::atomic<float>*, NP> v{}; std::array<AudioParameterFloat*, NP> par{};
  std::array<bool, NP> locked{}; std::vector<Patch> hist; int pos = -1, cat = 0, preset = 0;
  MidiKeyboardState keys; Synthesiser synth;
  dsp::Chorus<float> chorus; Reverb reverb; dsp::StateVariableTPTFilter<float> hp;
  dsp::DelayLine<float> delay { 200000 }; float lfo = 0;

  struct Snd : SynthesiserSound { bool appliesToNote(int) override { return true; } bool appliesToChannel(int) override { return true; } };
  struct Voice : SynthesiserVoice {
    Proc& p; ADSR amp, fil; dsp::StateVariableTPTFilter<float> lp; float ph[4] = {}, freq = 440, vel = 0, l = 0; Random rnd; int n = 0;
    Voice(Proc& pr) : p(pr) {}
    float g(int i) { return p.v[(size_t)i]->load(); }
    bool canPlaySound(SynthesiserSound*) override { return true; }
    ADSR::Parameters env(int i) { return { .002f + g(i)*g(i)*4, .01f + g(i+1)*g(i+1)*4, g(i+2), .01f + g(i+3)*g(i+3)*5 }; }
    void startNote(int note, float velocity, SynthesiserSound*, int) override {
      freq = (float)MidiMessage::getMidiNoteInHertz(note); vel = velocity; n = 0;
      amp.setSampleRate(getSampleRate()); fil.setSampleRate(getSampleRate()); amp.setParameters(env(AA)); fil.setParameters(env(FA));
      lp.prepare({ getSampleRate(), 512, 1 }); lp.reset(); amp.noteOn(); fil.noteOn(); }
    void stopNote(float, bool tail) override { amp.noteOff(); fil.noteOff(); if (!tail) { amp.reset(); clearCurrentNote(); } }
    void pitchWheelMoved(int) override {} void controllerMoved(int, int) override {}
    static float blep(float t, float d) { if (t < d) { t /= d; return t+t-t*t-1; } if (t > 1-d) { t = (t-1)/d; return t*t+t+t+1; } return 0; }
    void renderNextBlock(AudioBuffer<float>& b, int start, int num) override {
      if (!isVoiceActive()) return;
      const float sr = (float)getSampleRate();
      for (int s = start; s < start+num; ++s) {
        l += (.1f + g(LRATE)*12) / sr; l -= std::floor(l); const float wob = std::sin(l*MathConstants<float>::twoPi);
        const float vib = 1 + wob*g(LVIB)*g(LVIB)*.06f; float out = 0;
        for (int o = 0; o < 3; ++o) {
          const int w = jmin(3, (int)(g(o*4)*4));
          const float f = freq*vib*std::pow(2.f, (float)roundToInt(g(o*4+1)*4-2) + (g(o*4+2)-.5f)/20), d = f/sr;
          float& t = ph[o]; t += d; t -= std::floor(t); float x;
          if (w == 0) x = std::sin(t*MathConstants<float>::twoPi);
          else if (w == 1) x = 4*std::abs(t-.5f)-1;
          else if (w == 2) x = (t < .5f ? 1.f : -1.f) + blep(t,d) - blep(std::fmod(t+.5f,1.f),d);
          else x = 2*t-1 - blep(t,d);
          out += x*g(o*4+3)*.4f; }
        ph[3] += freq*.5f/sr; ph[3] -= std::floor(ph[3]);
        out += (ph[3] < .5f ? .3f : -.3f)*g(SUB) + (rnd.nextFloat()*2-1)*.3f*g(NOISE);
        const float e = fil.getNextSample();
        if ((n++ & 15) == 0) {
          lp.setCutoffFrequency(jlimit(30.f, jmin(18000.f, sr*.45f), 40*std::pow(400.f, g(CUT)) * std::pow(2.f, e*g(FENV)*4 + wob*g(LFILT)*2)));
          lp.setResonance(.7f + g(RES)*7); }
        const float y = lp.processSample(0, out) * amp.getNextSample() * vel * .3f;
        for (int c = 0; c < b.getNumChannels(); ++c) b.addSample(c, s, y);
        if (!amp.isActive()) { clearCurrentNote(); break; } } } };

  Proc() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)) {
    int i = 0;
    for (auto& s : secs) for (auto& k : s.knobs) {
      auto id = String(s.name) + " " + k;
      float def = .5f; if (k == "Noise" || k == "Filter" || k == "Vibrato" || k == "HighPass" || id == "DRIVE Mix" || id == "OSC 3 Level") def = 0; if (k == "Attack") def = .05f; if (k == "Wave") def = .9f;
      auto* a = new AudioParameterFloat(ParameterID { id.removeCharacters(" "), 1 }, id, 0.f, 1.f, def);
      addParameter(a); par[(size_t)i] = a; ++i; }
    for (int k = 0; k < NP; ++k) raw[(size_t)k] = par[(size_t)k]->get(), v[(size_t)k] = &raw[(size_t)k];
    for (int k = 0; k < 16; ++k) synth.addVoice(new Voice(*this));
    synth.addSound(new Snd()); commit(); }
  std::array<std::atomic<float>, NP> raw{};
  Patch current() { Patch p; for (size_t i = 0; i < NP; ++i) p[i] = par[i]->get(); return p; }
  void set(int i, float x) { par[(size_t)i]->beginChangeGesture(); par[(size_t)i]->setValueNotifyingHost(x); par[(size_t)i]->endChangeGesture(); }
  void commit() { auto p = current(); if (pos >= 0 && hist[(size_t)pos] == p) return; hist.resize((size_t)(pos+1)); hist.push_back(p); if (hist.size() > 300) hist.erase(hist.begin()); pos = (int)hist.size()-1; }
  void apply(const Patch& p) { for (int i = 0; i < NP; ++i) if (!locked[(size_t)i] && i != VOL) set(i, p[(size_t)i]); }
  void step(int d) { if (pos+d < 0 || pos+d >= (int)hist.size()) return; pos += d; apply(hist[(size_t)pos]); }
  void randomise(int first, int count) { commit(); Random r; auto p = current(); for (int i = first; i < first+count; ++i) { float x = r.nextFloat(); if (i < 12 && i%4 == 3) x = .3f + x*.6f; if (i == CUT) x = .35f + x*.65f; if (i == AA) x *= .5f; p[(size_t)i] = x; } apply(p); commit(); }
  // Every preset is generated from its category and number, so nothing is stored on disk.
  void load(int c, int n) {
    commit(); cat = c; preset = (n % perCat + perCat) % perCat; Random r((int64)c*1000003 + preset + 1); r.nextInt64();
    Patch p; for (auto& x : p) x = r.nextFloat();
    p[3] = .7f; p[7] *= .7f; p[11] *= .5f; p[CUT] = .35f + p[CUT]*.6f; p[RES] *= .6f; p[HP] *= .2f; p[NOISE] *= p[NOISE]*.4f; p[LVIB] *= .3f; p[DMIX] *= .5f; p[DREP] *= .6f; p[DLMIX] *= .4f; p[AA] *= .2f; p[AS] = .4f + p[AS]*.6f; p[AR] *= .6f;
    auto code = cats[c].substring(0, 2);
    if (StringArray{"BA"}.contains(code)) { for (int o = 0; o < 3; ++o) p[(size_t)(o*4+1)] = .2f; p[CUT] *= .7f; p[AR] *= .3f; p[RMIX] *= .2f; }
    if (StringArray{"PD","AT","ST","TX","VO"}.contains(code) || cats[c].contains("Pads")) { p[AA] = .3f + p[AA]; p[AR] = .5f + p[AR]*.6f; p[RMIX] = .4f + p[RMIX]*.4f; }
    if (StringArray{"PL","BL","MA","KY","PN","EP","GT","DR"}.contains(code)) { p[AA] = 0; p[AS] = 0; p[AD] = .25f + p[AD]*.35f; }
    apply(p); commit(); }
  void prepareToPlay(double sr, int block) override {
    synth.setCurrentPlaybackSampleRate(sr); dsp::ProcessSpec s { sr, (uint32)block, 2 };
    chorus.prepare(s); hp.prepare(s); hp.setType(dsp::StateVariableTPTFilterType::highpass); delay.prepare(s); delay.setMaximumDelayInSamples((int)(sr*1.2)); reverb.setSampleRate(sr); }
  void releaseResources() override {}
  void processBlock(AudioBuffer<float>& b, MidiBuffer& m) override {
    ScopedNoDenormals nd; b.clear(); const int num = b.getNumSamples();
    for (int i = 0; i < NP; ++i) raw[(size_t)i] = par[(size_t)i]->get();
    auto g = [this](int i) { return raw[(size_t)i].load(); };
    keys.processNextMidiBuffer(m, 0, num, true); synth.renderNextBlock(b, m, 0, num);
    dsp::AudioBlock<float> block(b); dsp::ProcessContextReplacing<float> ctx(block);
    hp.setCutoffFrequency(20 + g(HP)*g(HP)*3000); hp.process(ctx);
    const float drive = 1 + g(DRV)*20, mix = g(DMIX), time = (float)getSampleRate()*(.03f + g(DTIME));
    for (int c = 0; c < b.getNumChannels(); ++c) { auto* d = b.getWritePointer(c);
      for (int s = 0; s < num; ++s) { d[s] += mix*(std::tanh(d[s]*drive)*.5f - d[s]);
        const float e = delay.popSample(c, time); delay.pushSample(c, d[s] + e*g(DREP)*.85f); d[s] += e*g(DLMIX); } }
    chorus.setRate(.1f + g(CRATE)*5); chorus.setDepth(g(CDEP)); chorus.setMix(g(CMIX)*.7f); chorus.setCentreDelay(8); chorus.process(ctx);
    Reverb::Parameters rp; rp.roomSize = g(RSIZE); rp.wetLevel = g(RMIX)*.5f; rp.dryLevel = .7f; reverb.setParameters(rp);
    if (b.getNumChannels() > 1) reverb.processStereo(b.getWritePointer(0), b.getWritePointer(1), num); else reverb.processMono(b.getWritePointer(0), num);
    b.applyGain(g(VOL)); }
  void getStateInformation(MemoryBlock& d) override { MemoryOutputStream o(d, false); for (auto x : current()) o.writeFloat(x); for (bool x : locked) o.writeBool(x); o.writeInt(cat); o.writeInt(preset); }
  void setStateInformation(const void* d, int size) override { if (size < NP*5+8) return; MemoryInputStream in(d, (size_t)size, false); for (int i = 0; i < NP; ++i) set(i, in.readFloat()); for (auto& x : locked) x = in.readBool(); cat = jlimit(0, cats.size()-1, in.readInt()); preset = jlimit(0, perCat-1, in.readInt()); hist.clear(); pos = -1; commit(); }
  const String getName() const override { return "Hyrdo Digital"; }
  bool acceptsMidi() const override { return true; } bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 4; }
  int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram(int) override {}
  const String getProgramName(int) override { return {}; } void changeProgramName(int, const String&) override {}
  bool hasEditor() const override { return true; } AudioProcessorEditor* createEditor() override; };

static const Colour red(0xffd81f26), carbon(0xff121214);
struct Look : LookAndFeel_V4 {
  Look() { setColour(TextButton::buttonColourId, Colour(0xff2a0b0d)); setColour(ListBox::backgroundColourId, Colour(0xff08080a)); setColour(ScrollBar::thumbColourId, red); setColour(ComboBox::backgroundColourId, Colour(0xff08080a)); setColour(MidiKeyboardComponent::keyDownOverlayColourId, red); }
  bool areScrollbarButtonsVisible() override { return true; }
  int getDefaultScrollbarWidth() override { return 20; }
  void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float t, float a0, float a1, Slider& s) override {
    auto c = Rectangle<int>(x,y,w,h).toFloat().getCentre(); const float R = (float)jmin(w,h)*.5f - 3, r = R - 7;
    const int n = 21; for (int i = 0; i < n; ++i) { const float q = (float)i/(n-1), a = a0 + q*(a1-a0);
      auto col = Colour::fromHSV(.33f*(1-q), .95f, 1.f, 1.f); const bool lit = q <= t && t > 0;
      Line<float> seg(c.getPointOnCircumference(R-4, a), c.getPointOnCircumference(R, a));
      if (lit) { g.setColour(col.withAlpha(.3f)); g.drawLine(seg, 6); }
      g.setColour(lit ? col : Colour(0xff333338)); g.drawLine(seg, 2.5f); }
    ColourGradient chrome(Colours::white, c.x-r, c.y-r, Colour(0xff3a3d42), c.x+r, c.y+r, false);
    chrome.addColour(.35, Colour(0xff9aa0a8)); chrome.addColour(.55, Colour(0xfff4f6f8)); chrome.addColour(.75, Colour(0xff6d727a));
    g.setGradientFill(chrome); g.fillEllipse(c.x-r, c.y-r, r*2, r*2);
    g.setColour(Colours::black); g.drawLine(Line<float>(c.getPointOnCircumference(r*.35f, a0+t*(a1-a0)), c.getPointOnCircumference(r-1, a0+t*(a1-a0))), 3);
    if ((bool)s.getProperties()["locked"]) { g.setColour(Colours::gold); g.drawEllipse(c.x-r, c.y-r, r*2, r*2, 2.5f); } } };

struct Knob : Slider {
  Proc& p; int i; Knob(Proc& pr, int n) : p(pr), i(n) { setSliderStyle(RotaryHorizontalVerticalDrag); setTextBoxStyle(NoTextBox, false, 0, 0); setRange(0, 1); }
  bool lk() { return p.locked[(size_t)i]; }
  void mouseDown(const MouseEvent& e) override { if (e.mods.isPopupMenu()) { p.locked[(size_t)i] = !lk(); repaint(); return; } if (!lk()) { p.commit(); Slider::mouseDown(e); } }
  void mouseDrag(const MouseEvent& e) override { if (!lk() && !e.mods.isPopupMenu()) Slider::mouseDrag(e); }
  void mouseUp(const MouseEvent& e) override { if (!lk() && !e.mods.isPopupMenu()) { Slider::mouseUp(e); p.commit(); } }
  void mouseDoubleClick(const MouseEvent&) override {}
  void mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& d) override { if (!lk()) Slider::mouseWheelMove(e, d); } };
struct Dice : TextButton { std::function<void()> lock; void mouseDown(const MouseEvent& e) override { if (e.mods.isPopupMenu()) lock(); else TextButton::mouseDown(e); } void mouseUp(const MouseEvent& e) override { if (!e.mods.isPopupMenu()) TextButton::mouseUp(e); } };

// Fixed 1280x760 panel, scaled as a whole so the full synth is always visible.
struct Panel : Component, ListBoxModel, Timer {
  Proc& p; OwnedArray<Knob> knobs; OwnedArray<Dice> dice; TextButton all{"RANDOMIZE ALL"}, undo{"UNDO"}, redo{"REDO"}, prev{"PREV"}, next{"NEXT"}, rnd{"RANDOM PRESET"};
  ComboBox cat; TextEditor go; ListBox list; MidiKeyboardComponent kb;
  static Rectangle<int> box(int s) { return { 330 + (s%4)*236, 60 + (s/4)*148, 228, 140 }; }
  Panel(Proc& pr) : p(pr), list({}, this), kb(pr.keys, MidiKeyboardComponent::horizontalKeyboard) {
    int n = 0;
    for (int s = 0; s < (int)secs.size(); ++s) { const int first = n, count = secs[(size_t)s].knobs.size();
      for (int k = 0; k < count; ++k, ++n) { auto* x = knobs.add(new Knob(p, n)); addAndMakeVisible(x); x->setBounds(box(s).getX() + k*(228/count), box(s).getY()+38, 228/count, 70);
        x->onValueChange = [this, x, n] { p.set(n, (float)x->getValue()); }; }
      auto* d = dice.add(new Dice()); d->setButtonText("DICE"); addAndMakeVisible(d); d->setBounds(box(s).getRight()-54, box(s).getY()+6, 48, 22);
      d->onClick = [this, first, count] { p.randomise(first, count); };
      d->lock = [this, first, count] { const bool on = !p.locked[(size_t)first]; for (int i = first; i < first+count; ++i) p.locked[(size_t)i] = on; repaint(); }; }
    for (Component* c : { (Component*)&all, (Component*)&undo, (Component*)&redo, (Component*)&prev, (Component*)&next, (Component*)&rnd, (Component*)&cat, (Component*)&go, (Component*)&list, (Component*)&kb }) addAndMakeVisible(c);
    all.setBounds(700,14,200,32); undo.setBounds(910,14,90,32); redo.setBounds(1008,14,90,32);
    cat.setBounds(16,60,300,28); list.setBounds(16,96,300,440); prev.setBounds(16,544,96,30); next.setBounds(118,544,96,30); go.setBounds(220,544,96,30); rnd.setBounds(16,580,300,30);
    kb.setBounds(16,660,1248,92); kb.setAvailableRange(24,108); kb.setKeyWidth(25);
    cat.addItemList(cats, 1); cat.setSelectedId(p.cat+1, dontSendNotification);
    cat.onChange = [this] { p.cat = cat.getSelectedId()-1; list.updateContent(); list.repaint(); };
    go.setTextToShowWhenEmpty("Go to #", Colours::grey); go.setInputRestrictions(6, "0123456789");
    go.onReturnKey = [this] { pick(jlimit(1, perCat, go.getText().getIntValue())-1); };
    prev.onClick = [this] { pick(p.preset-1); }; next.onClick = [this] { pick(p.preset+1); };
    rnd.onClick = [this] { auto& r = Random::getSystemRandom(); cat.setSelectedId(r.nextInt(cats.size())+1, sendNotificationSync); pick(r.nextInt(perCat)); };
    all.onClick = [this] { p.randomise(0, VOL); }; undo.onClick = [this] { p.step(-1); }; redo.onClick = [this] { p.step(1); };
    setSize(1280, 760); list.updateContent(); startTimerHz(30); }
  void pick(int n) { p.load(p.cat, n); list.selectRow(p.preset); list.repaint(); }
  int getNumRows() override { return perCat; }
  void paintListBoxItem(int row, Graphics& g, int w, int h, bool sel) override { if (sel) g.fillAll(red); g.setColour(Colours::white); g.setFont(14); g.drawText(cats[p.cat] + "  " + String(row+1).paddedLeft('0', 6), 8, 0, w-8, h, Justification::centredLeft); }
  void listBoxItemClicked(int row, const MouseEvent&) override { pick(row); }
  void timerCallback() override { for (int i = 0; i < knobs.size(); ++i) { auto* k = knobs[i]; k->getProperties().set("locked", p.locked[(size_t)i]); if (!k->isMouseButtonDown()) k->setValue(p.par[(size_t)i]->get(), dontSendNotification); k->repaint(); } }
  void paint(Graphics& g) override {
    g.fillAll(carbon); g.setColour(Colour(0xff1d1d21)); for (int y = 0; y < 760; y += 6) for (int x = (y/6%2)*6; x < 1280; x += 12) g.fillRect(x, y, 6, 6);
    g.setFont(Font(30, Font::bold)); g.setColour(Colours::white); g.drawText("HYRDO", 16, 12, 130, 36, Justification::left); g.setColour(red); g.drawText("DIGITAL", 150, 12, 160, 36, Justification::left);
    g.setFont(13); g.setColour(Colours::grey); g.drawText("3,700,000 generated presets  |  right-click: lock / unlock", 330, 14, 360, 32, Justification::left);
    int i = 0;
    for (int s = 0; s < (int)secs.size(); ++s) { auto b = box(s).toFloat(); g.setColour(Colour(0xee0b0b0d)); g.fillRoundedRectangle(b, 8); g.setColour(red); g.drawRoundedRectangle(b, 8, 1.5f);
      g.setFont(Font(14, Font::bold)); g.drawText(secs[(size_t)s].name, box(s).getX()+10, box(s).getY()+6, 150, 22, Justification::left);
      g.setFont(11); g.setColour(Colours::white); const int w = 228/secs[(size_t)s].knobs.size(); int k = 0;
      for (auto& name : secs[(size_t)s].knobs) g.drawText(name, box(s).getX() + (k++)*w, box(s).getY()+110, w, 20, Justification::centred); i += k; } } };

struct Editor : AudioProcessorEditor {
  Look look; std::unique_ptr<Panel> panel;
  Editor(Proc& p) : AudioProcessorEditor(p) { setLookAndFeel(&look); panel = std::make_unique<Panel>(p); addAndMakeVisible(*panel);
    setResizable(true, true); setResizeLimits(640, 380, 2560, 1520); getConstrainer()->setFixedAspectRatio(1280.0/760.0);
    auto area = Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
    const double k = jmin(1.0, (area.getWidth()-40)/1280.0, (area.getHeight()-120)/760.0); setSize(roundToInt(1280*k), roundToInt(760*k)); }
  ~Editor() override { panel.reset(); setLookAndFeel(nullptr); }
  void resized() override { if (panel) panel->setTransform(AffineTransform::scale((float)getWidth()/1280.f)); } };
AudioProcessorEditor* Proc::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Proc(); }
