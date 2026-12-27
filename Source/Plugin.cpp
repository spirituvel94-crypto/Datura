#include <juce_audio_utils/juce_audio_utils.h>
using namespace juce;

struct DInst { int kind; float br, at, re, vi, bt; };  // kind: 0 pluck, 1 tremolo, 2 wind, 3 bow, 4 pad, 5 bell
static const DInst INST[] = {{0,.6f,.002f,1.6f,0,0},{0,.85f,.002f,2,.25f,0},{0,1,.001f,.5f,0,0},{1,.8f,.002f,.6f,0,0},{2,.25f,.12f,.5f,.5f,.5f},
  {2,.7f,.05f,.3f,.6f,.25f},{3,.5f,.15f,.4f,.7f,0},{4,.35f,.6f,1.8f,.1f,0},{5,.5f,.003f,3,0,0},{5,.9f,.002f,2,0,0}};
enum { koto, guzheng, shamisen, pipa, flute, dizi, erhu, sho, bell, furin };
struct DPreset { const char* name; int inst, scale, bpm, density; };
static const DPreset PRESETS[] = {
 {"Sakura Blossom Fall",koto,0,72,34},{"Tokyo Lantern Night",shamisen,1,96,44},{"Takkyu Ping Pong",furin,3,118,50},{"Kyoto Morning Mist",flute,0,60,18},
 {"Butterfly on Nectar",guzheng,3,80,42},{"Fuji First Snow",sho,2,56,10},{"Geisha Silk Fan",shamisen,4,84,32},{"Bamboo Forest Wind",flute,2,66,22},
 {"Koi Pond Ripple",koto,4,78,38},{"Temple of Dawn",bell,1,52,12},{"Origami Crane",furin,0,88,28},{"Matcha Ceremony",koto,2,62,22},
 {"Samurai Resolve",shamisen,1,108,52},{"Moon Viewing",erhu,0,58,18},{"Plum Rain",guzheng,0,70,46},{"Jade Dragon",dizi,3,92,40},
 {"Silk Road Caravan",pipa,4,90,36},{"West Lake Willow",erhu,3,64,22},{"Lotus Opening",sho,3,54,12},{"Wind Chime Summer",furin,3,76,22},
 {"Torii Gate",bell,0,50,10},{"Fox Spirit Kitsune",flute,1,74,30},{"Red Maple Momiji",koto,0,68,30},{"Firefly Hotaru",furin,4,82,20},
 {"Great Wave",pipa,1,100,48},{"Tanabata Stars",guzheng,2,86,36},{"Peach Garden",dizi,3,72,28},{"Ronin's Road",flute,4,58,20},
 {"Shibuya Sakura",shamisen,3,120,46},{"Panda Bamboo",pipa,3,104,32},{"Emperor's Court",sho,1,50,14},{"Plum Wine Lullaby",erhu,4,60,16},
 {"Zen Stone Garden",bell,2,48,8},{"Wisteria Fuji-dana",guzheng,4,66,34},{"Nara Deer Path",koto,3,76,26},{"Snow Country",erhu,1,54,18},
 {"Lantern Festival",dizi,3,110,52},{"Hanami Picnic",koto,2,94,40},{"Yugen Twilight",sho,0,52,10},{"Datura Dream",guzheng,1,62,24}};
static const int NUM_PRESETS = 40;
static const int SCALES[5][5] = {{0,2,3,7,8},{0,1,5,7,8},{0,2,5,7,9},{0,2,4,7,9},{0,2,3,7,9}};
static const char* KNOB_IDS[] = {"br","at","re","vi","bt","bd","ec","rv","wm","dr","vo"};
static const char* KNOB_NAMES[] = {"Bright","Attack","Release","Vibrato","Breath","Bend","Echo","Reverb","Warmth","Drone","Volume"};
static const float KNOB_DEFS[] = {.6f,.1f,.5f,.2f,0,0,.3f,.45f,.2f,.15f,.7f};
static const int NUM_KNOBS = 11;

struct DVoice {
  bool active = false; int kind = 0, midi = 0, hits = 1, write = 0;
  float freq = 440, age = 0, hold = 0, rel = 1, phase[4] {}, lfo = 0, last = 0, lp1 = 0, lp2 = 0, low = 0, band = 0;
  float line[8192] {};
};

class DaturaProcessor : public AudioProcessor {
public:
  AudioProcessorValueTreeState state;
  std::atomic<int> notes[256];
  std::atomic<int> preset { 0 }, playStep { -1 };
  std::atomic<bool> preview { false };

  static AudioProcessorValueTreeState::ParameterLayout layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < NUM_KNOBS; ++i)
      l.add(std::make_unique<AudioParameterFloat>(ParameterID{KNOB_IDS[i],1}, KNOB_NAMES[i], 0.f, 1.f, KNOB_DEFS[i]));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"seq",1}, "Melody", true));
    return l;
  }
  DaturaProcessor() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)),
    state(*this, nullptr, "DATURA", layout()) { loadPreset(0); }

  float get(const char* id) { return state.getRawParameterValue(id)->load(); }
  void set(const char* id, float v) { state.getParameter(id)->setValueNotifyingHost(v); }
  int noteFor(int degree) { return 62 + SCALES[PRESETS[preset.load()].scale][degree % 5] + 12 * (degree / 5); }

  void compose(int64 seed) {
    Random r(seed); const float dens = PRESETS[preset.load()].density / 100.f;
    int motif[64]; int d = 5; const int moves[] = {-2,-1,-1,1,1,2};
    for (int i = 0; i < 64; ++i) {
      const int x = i % 16; motif[i] = -1;
      if (r.nextFloat() < (x % 4 == 0 ? dens * 1.9f : x % 2 == 0 ? dens : dens * .35f)) { d = jlimit(0, 9, d + moves[r.nextInt(6)]); motif[i] = d; }
    }
    for (int i = 0; i < 256; ++i) {
      const int b = i / 16; int v = motif[i % 64];
      if (v >= 0 && b % 8 >= 4 && i % 16 > 7) v = jlimit(0, 9, v + (r.nextBool() ? 1 : -1));
      if (v >= 0 && b % 8 == 7 && i % 16 > 11) v = 5;
      notes[i] = v;
    }
  }
  void loadPreset(int i) {
    preset = i; const auto& in = INST[PRESETS[i].inst];
    set("br", in.br); set("at", jmin(1.f, in.at / .6f)); set("re", in.re / 3); set("vi", in.vi); set("bt", in.bt);
    set("bd", PRESETS[i].inst == guzheng ? .4f : 0.f);
    compose(i * 331 + 7);
  }

  void excite(DVoice& v) {
    const float delay = jmin(8000.f, (float) rate / v.freq), br = get("br"); float y = 0;
    for (int k = 1; k <= (int) delay + 3; ++k) { y += (rng.nextFloat() * 2 - 1 - y) * (.15f + br * .85f); v.line[(v.write - k) & 8191] = y; }
  }
  void trigger(int midi, float hold) {
    DVoice* v = &voices[0];
    for (auto& c : voices) { if (! c.active) { v = &c; break; } if (c.age > v->age) v = &c; }
    *v = DVoice();
    v->active = true; v->midi = midi; v->hold = hold; v->kind = INST[PRESETS[preset.load()].inst].kind;
    v->freq = jmax(30.f, (float) MidiMessage::getMidiNoteInHertz(midi)); v->rel = jmax(.1f, get("re") * 3);
    if (v->kind < 2) excite(*v);
  }

  float render(DVoice& v) {
    const float sr = (float) rate, dt = 1 / sr, br = get("br"), attack = jmax(.001f, get("at") * .6f);
    const float bend = v.age < .14f ? -200 * get("bd") * (1 - v.age / .14f) : 0;
    v.lfo += 5.3f * dt; v.lfo -= std::floor(v.lfo);
    const float vib = v.kind < 2 ? 0 : 35 * get("vi") * jmin(1.f, v.age * 2) * std::sin(MathConstants<float>::twoPi * v.lfo);
    const float ratio = std::pow(2.f, (bend + vib) / 1200);
    v.age += dt;
    if (v.kind < 2) {
      if (v.kind == 1 && v.hits < 4 && v.age > v.hits * .07f) { excite(v); ++v.hits; }
      const float delay = jlimit(2.f, 8000.f, sr / (v.freq * ratio) - .5f), pos = v.write - delay;
      const int i = (int) std::floor(pos); const float frac = pos - i;
      const float y = v.line[i & 8191] * (1 - frac) + v.line[(i + 1) & 8191] * frac;
      v.line[v.write & 8191] = std::pow(.001f, 1 / (v.freq * v.rel)) * .5f * (y + v.last);
      v.last = y; v.write = (v.write + 1) & 8191;
      if (v.age > v.rel + .3f) v.active = false;
      return y * .35f * jmin(1.f, (v.rel + .3f - v.age) * 10);
    }
    static const float R[4][4] = {{1,2,3,0},{1,0,0,0},{1,1.5f,2,3},{1,2.76f,5.4f,0}};
    const float A[4][4] = {{1,.3f*br,.15f*br,0},{.5f,0,0,0},{.5f,.3f,.25f,.15f*br},{.7f,.35f,.25f*br,0}};
    const int type = v.kind - 2; float x = 0;
    for (int p = 0; p < 4; ++p) {
      if (A[type][p] <= 0) continue;
      const float f = v.freq * R[type][p] * ratio; if (f > sr * .45f) continue;
      v.phase[p] += f * dt; v.phase[p] -= std::floor(v.phase[p]);
      x += A[type][p] * (v.kind == 3 ? 2 * v.phase[p] - 1 : std::sin(MathConstants<float>::twoPi * v.phase[p]));
    }
    if (v.kind == 3) { const float c = 1 - std::exp(-MathConstants<float>::twoPi * (900 + br * 3500) * dt); v.lp1 += c * (x - v.lp1); v.lp2 += c * (v.lp1 - v.lp2); x = v.lp2 * 1.5f; }
    const float breath = get("bt");
    if (breath > 0) {
      const float c = 2 * std::sin(MathConstants<float>::pi * jmin(v.freq * 2, sr / 8) * dt);
      v.low += c * v.band; const float high = rng.nextFloat() * 2 - 1 - v.low - .33f * v.band; v.band += c * high;
      x += v.band * breath * .12f;
    }
    float env = jmin(1.f, v.age / attack);
    if (v.kind == 5) { env *= std::exp(-4 * v.age / v.rel); if (v.age > v.rel * 1.6f) v.active = false; }
    else if (v.hold >= 0 && v.age > jmax(v.hold, attack)) { const float over = v.age - jmax(v.hold, attack); env = std::exp(-5 * over / v.rel); if (over > v.rel * 1.4f) v.active = false; }
    return x * env * .25f;
  }

  void prepareToPlay(double sr, int) override {
    rate = sr; echo.assign((size_t) (sr * 3), 0.f); echoPos = 0; freeStep = 0; lastStep = -1; lp = 0;
    reverb.setSampleRate(sr); reverb.reset(); for (auto& v : voices) v.active = false;
  }
  void releaseResources() override {}
  void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override {
    ScopedNoDenormals nd; buf.clear();
    double bpm = PRESETS[preset.load()].bpm, ppq = 0; bool host = false;
    if (auto* head = getPlayHead()) if (auto p = head->getPosition()) {
      if (auto b = p->getBpm()) if (! preview.load()) bpm = *b;
      if (auto q = p->getPpqPosition()) if (p->getIsPlaying()) { ppq = *q; host = true; }
    }
    for (const auto meta : midi) {
      const auto m = meta.getMessage();
      if (m.isNoteOn()) trigger(m.getNoteNumber(), -1);
      else if (m.isNoteOff()) for (auto& v : voices) if (v.active && v.midi == m.getNoteNumber() && v.hold < 0) v.hold = v.age;
    }
    const bool run = (host || preview.load()) && get("seq") > .5f;
    if (! run) { lastStep = -1; freeStep = 0; playStep = -1; }
    const double stepSec = 15.0 / bpm;
    const size_t delay = jlimit<size_t>(1, echo.size() - 1, (size_t) (stepSec * 3 * rate));
    const float warm = 1 - std::exp(-MathConstants<float>::twoPi * 14000 * (1 - get("wm") * .85f) / (float) rate);
    const float echoMix = get("ec"), drone = get("dr"), vol = get("vo");
    for (int i = 0; i < buf.getNumSamples(); ++i) {
      if (run) {
        const double pos = host ? ppq * 4 + i / (stepSec * rate) : freeStep;
        if (! host) freeStep += 1 / (stepSec * rate);
        const int step = (int) ((((long long) std::floor(pos)) % 256 + 256) % 256);
        if (step != lastStep) {
          lastStep = step; playStep = step; const int d = notes[step];
          if (d >= 0) { int len = 1; while (len < 8 && notes[(step + len) % 256] < 0) ++len; trigger(noteFor(d), (float) (len * stepSec)); }
        }
      }
      float x = 0; for (auto& v : voices) if (v.active) x += render(v);
      droneLevel += .00005f * ((run ? drone : 0.f) - droneLevel);
      droneA += 146.83 / rate; droneA -= std::floor(droneA); droneB += 220.0 / rate; droneB -= std::floor(droneB);
      x += droneLevel * .12f * (float) (std::sin(MathConstants<double>::twoPi * droneA) + std::sin(MathConstants<double>::twoPi * droneB));
      lp += warm * (x - lp);
      const float wet = echo[(echoPos + echo.size() - delay) % echo.size()];
      echo[echoPos] = lp + wet * .4f; echoPos = (echoPos + 1) % echo.size();
      const float out = (lp + wet * echoMix) * vol;
      for (int c = 0; c < buf.getNumChannels(); ++c) buf.setSample(c, i, out);
    }
    Reverb::Parameters rp; rp.roomSize = .85f; rp.damping = .4f; rp.wetLevel = get("rv") * .4f; rp.dryLevel = .5f; rp.width = 1;
    reverb.setParameters(rp);
    if (buf.getNumChannels() > 1) reverb.processStereo(buf.getWritePointer(0), buf.getWritePointer(1), buf.getNumSamples());
  }

  void getStateInformation(MemoryBlock& m) override {
    auto t = state.copyState(); StringArray a; for (auto& n : notes) a.add(String(n.load()));
    t.setProperty("notes", a.joinIntoString(","), nullptr); t.setProperty("preset", preset.load(), nullptr);
    if (auto x = t.createXml()) copyXmlToBinary(*x, m);
  }
  void setStateInformation(const void* data, int size) override {
    if (auto x = getXmlFromBinary(data, size)) {
      auto t = ValueTree::fromXml(*x); preset = jlimit(0, NUM_PRESETS - 1, (int) t["preset"]);
      auto a = StringArray::fromTokens(t["notes"].toString(), ",", "");
      if (a.size() == 256) for (int i = 0; i < 256; ++i) notes[i] = a[i].getIntValue();
      state.replaceState(t);
    }
  }
  const String getName() const override { return "Datura"; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 5; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const String getProgramName(int) override { return {}; }
  void changeProgramName(int, const String&) override {}
  bool hasEditor() const override { return true; }
  AudioProcessorEditor* createEditor() override;
private:
  DVoice voices[24]; Reverb reverb; Random rng; std::vector<float> echo; size_t echoPos = 0;
  double rate = 44100, freeStep = 0, droneA = 0, droneB = 0; int lastStep = -1; float lp = 0, droneLevel = 0;
};

static const Colour PEACH(0xffffd9c2), PALE(0xffffe9dc), INK(0xff1d1412), ROSE(0xffc4475c), PETAL(0xffff9f80);

static void drawBlossom(Graphics& g, float cx, float cy, float r, float angle, Colour fill) {
  for (int k = 0; k < 5; ++k) {
    Path p; p.addEllipse(cx - r * .36f, cy - r, r * .72f, r);
    p.applyTransform(AffineTransform::rotation(angle + k * MathConstants<float>::twoPi / 5, cx, cy));
    g.setColour(fill); g.fillPath(p); g.setColour(INK); g.strokePath(p, PathStrokeType(1.2f));
  }
  g.setColour(INK); g.fillEllipse(cx - r * .22f, cy - r * .22f, r * .44f, r * .44f);
}

struct BlossomLook : LookAndFeel_V4 {
  void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider&) override {
    const float cx = x + w * .5f, cy = y + h * .5f, r = jmin(w, h) * .46f, a = start + pos * (end - start);
    drawBlossom(g, cx, cy, r, a, PETAL);
    g.setColour(PALE); g.fillEllipse(cx + std::sin(a) * r * .65f - 3, cy - std::cos(a) * r * .65f - 3, 6, 6);
  }
};

struct MelodyView : Component {
  DaturaProcessor& p; int bar = 0;
  MelodyView(DaturaProcessor& pr) : p(pr) {}
  void paint(Graphics& g) override {
    g.fillAll(PALE); const float w = getWidth() / 16.f, h = getHeight() / 10.f;
    for (int x = 0; x < 16; ++x) {
      const int i = bar * 16 + x;
      if (p.playStep == i) { g.setColour(PETAL); g.fillRect(x * w, 0.f, w, (float) getHeight()); }
      for (int y = 0; y < 10; ++y) { g.setColour(PETAL.withAlpha(.6f)); g.drawRect(x * w, y * h, w, h); }
      const int d = p.notes[i];
      if (d >= 0) { g.setColour(ROSE); g.fillEllipse(x * w + 3, (9 - d) * h + 2, w - 6, h - 4); }
    }
  }
  void mouseDown(const MouseEvent& e) override {
    const int x = jlimit(0, 15, e.x * 16 / getWidth()), d = 9 - jlimit(0, 9, e.y * 10 / getHeight()), i = bar * 16 + x;
    p.notes[i] = p.notes[i] == d ? -1 : d; repaint();
  }
};

class DaturaEditor : public AudioProcessorEditor, private Timer {
  DaturaProcessor& p; BlossomLook look; MelodyView melody;
  ComboBox presets; ToggleButton preview { "Play" }, seqOn { "Melody on" };
  TextButton newMelody { "New melody" }, prevBar { "< Bar" }, nextBar { "Bar >" }, midiOut { "Export MIDI" };
  OwnedArray<Slider> knobs; OwnedArray<AudioProcessorValueTreeState::SliderAttachment> links;
  std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> seqLink;
  std::unique_ptr<FileChooser> chooser;
  float butterflyX = 80, butterflyY = 130, targetX = 80, targetY = 130, wing = 0; int seen = -1;
  Array<Point<float>> flowers;
public:
  DaturaEditor(DaturaProcessor& pr) : AudioProcessorEditor(pr), p(pr), melody(pr) {
    look.setColour(ComboBox::backgroundColourId, PALE); look.setColour(ComboBox::textColourId, INK); look.setColour(ComboBox::outlineColourId, INK); look.setColour(ComboBox::arrowColourId, INK);
    look.setColour(PopupMenu::backgroundColourId, PALE); look.setColour(PopupMenu::textColourId, INK); look.setColour(PopupMenu::highlightedBackgroundColourId, ROSE);
    look.setColour(TextButton::buttonColourId, INK); look.setColour(TextButton::textColourOffId, PEACH);
    look.setColour(ToggleButton::textColourId, INK); look.setColour(ToggleButton::tickColourId, ROSE); look.setColour(ToggleButton::tickDisabledColourId, INK);
    setLookAndFeel(&look);
    for (auto* c : std::initializer_list<Component*>{&melody, &presets, &preview, &seqOn, &newMelody, &prevBar, &nextBar, &midiOut}) addAndMakeVisible(c);
    for (int i = 0; i < NUM_PRESETS; ++i) presets.addItem(PRESETS[i].name, i + 1);
    presets.setSelectedId(p.preset + 1, dontSendNotification);
    presets.onChange = [this] { p.loadPreset(presets.getSelectedId() - 1); melody.repaint(); };
    preview.setToggleState(p.preview, dontSendNotification); preview.onClick = [this] { p.preview = preview.getToggleState(); };
    seqLink = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.state, "seq", seqOn);
    newMelody.onClick = [this] { p.compose(Time::currentTimeMillis()); melody.repaint(); };
    prevBar.onClick = [this] { melody.bar = (melody.bar + 15) % 16; repaint(); };
    nextBar.onClick = [this] { melody.bar = (melody.bar + 1) % 16; repaint(); };
    midiOut.onClick = [this] { exportMidi(); };
    for (int i = 0; i < NUM_KNOBS; ++i) {
      auto* s = knobs.add(new Slider(Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox));
      addAndMakeVisible(s); links.add(new AudioProcessorValueTreeState::SliderAttachment(p.state, KNOB_IDS[i], *s));
    }
    setSize(900, 720); startTimerHz(30);
  }
  ~DaturaEditor() override { setLookAndFeel(nullptr); }
  void timerCallback() override {
    const int step = p.playStep;
    if (step != seen) {
      seen = step;
      if (step >= 0) {
        melody.bar = step / 16; const int d = p.notes[step];
        if (d >= 0) { targetX = 40 + Random::getSystemRandom().nextFloat() * 820; targetY = 220 - d * 11.f; flowers.add({targetX, targetY}); if (flowers.size() > 14) flowers.remove(0); }
      }
    }
    butterflyX += (targetX - butterflyX) * .06f; butterflyY += (targetY - butterflyY) * .06f; wing += .5f;
    repaint();
  }
  void exportMidi() {
    chooser = std::make_unique<FileChooser>("Export MIDI", File(), "*.mid");
    chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this](const FileChooser& c) {
      if (c.getResult() == File()) return;
      MidiMessageSequence seq;
      for (int i = 0; i < 256; ++i) { const int d = p.notes[i]; if (d < 0) continue;
        seq.addEvent(MidiMessage::noteOn(1, p.noteFor(d), 0.7f), i * 24); seq.addEvent(MidiMessage::noteOff(1, p.noteFor(d)), i * 24 + 23); }
      MidiFile f; f.setTicksPerQuarterNote(96); f.addTrack(seq);
      auto file = c.getResult().withFileExtension("mid"); file.deleteFile(); FileOutputStream out(file); if (out.openedOk()) f.writeTo(out);
    });
  }
  void paint(Graphics& g) override {
    g.fillAll(PEACH); g.setColour(INK);
    g.setFont(Font(FontOptions(40.f, Font::bold))); g.drawText("Datura", 16, 6, 150, 46, Justification::centredLeft);
    g.setColour(ROSE); g.setFont(Font(FontOptions(24.f)));
    g.drawText(String::fromUTF8("\xe3\x83\x80\xe3\x83\x81\xe3\x83\xa5\xe3\x83\xa9"), 166, 12, 130, 40, Justification::centredLeft);
    g.setColour(INK); g.fillRect(16, 54, 868, 2); g.fillRect(16, 58, 868, 2);
    g.setColour(PALE); g.fillRect(16, 108, 868, 132);
    g.setColour(INK); Path branch; branch.startNewSubPath(16, 232); branch.quadraticTo(350, 180, 884, 120); g.strokePath(branch, PathStrokeType(3));
    for (auto f : flowers) drawBlossom(g, f.x, f.y, 14, 0, PETAL);
    const float open = .4f + .6f * std::abs(std::sin(wing));
    g.setColour(ROSE);
    for (float side : {-1.f, 1.f}) { g.fillEllipse(butterflyX + (side < 0 ? -16 * open : 0), butterflyY - 16, 16 * open, 18); g.fillEllipse(butterflyX + (side < 0 ? -11 * open : 0), butterflyY, 11 * open, 12); }
    g.setColour(INK); g.fillRect(butterflyX - 1, butterflyY - 12, 2.f, 24.f);
    g.setFont(Font(FontOptions(16.f))); g.drawText("Bar " + String(melody.bar + 1) + " of 16", 190, 250, 120, 28, Justification::centred);
    for (int i = 0; i < NUM_KNOBS; ++i) g.drawText(KNOB_NAMES[i], 16 + (i % 6) * 144, 610 + (i / 6) * 90, 144, 16, Justification::centred);
  }
  void resized() override {
    presets.setBounds(16, 68, 320, 30); preview.setBounds(360, 68, 80, 30); seqOn.setBounds(450, 68, 120, 30); newMelody.setBounds(580, 68, 140, 30); midiOut.setBounds(744, 68, 140, 30);
    prevBar.setBounds(100, 250, 80, 28); nextBar.setBounds(320, 250, 80, 28); melody.setBounds(16, 288, 868, 240);
    for (int i = 0; i < NUM_KNOBS; ++i) knobs[i]->setBounds(16 + (i % 6) * 144, 536 + (i / 6) * 90, 144, 74);
  }
};
AudioProcessorEditor* DaturaProcessor::createEditor() { return new DaturaEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DaturaProcessor(); }
