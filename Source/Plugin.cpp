#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;

enum P { BRIGHT, BODY, MOVE, SPACE, WAVE, DETUNE, SUB, NOISE, SMIX, CUTOFF, RESO,
         LFORATE, LFODEPTH, CHORUS, DELAY, REVERB, ATK, DEC, SUS, REL, GAIN, REV, LOOP, NUM };
static const char* names[NUM] = { "Brightness","Body","Movement","Space","Wave","Detune","Sub","Noise","Sample",
    "Cutoff","Reso","LFO Rate","LFO Depth","Chorus","Delay","Reverb","Attack","Decay","Sustain","Release",
    "Volume","Reverse","Loop" };
struct Preset { const char* name; float v[NUM]; };
static const Preset presets[] = {
 {"Espejo Pad",   {.5f,.5f,.4f,.6f,.5f,.3f,.3f,.02f,0,.6f,.2f,.2f,.3f,.4f,.2f,.4f,.5f,.5f,.8f,.6f,.7f,0,1}},
 {"Bajo Abismo",  {.3f,.8f,.1f,.1f,.8f,.1f,.8f,0,0,.35f,.3f,.2f,.1f,0,0,.05f,0,.3f,.6f,.15f,.7f,0,1}},
 {"Lead Prisma",  {.8f,.5f,.3f,.3f,.5f,.25f,.2f,0,0,.75f,.3f,.5f,.1f,.3f,.35f,.2f,.02f,.3f,.7f,.25f,.65f,0,1}},
 {"Cristal Pluck",{.7f,.3f,.2f,.5f,.2f,.15f,0,.03f,0,.55f,.4f,.3f,0,.2f,.4f,.35f,0,.25f,0,.3f,.75f,0,0}},
 {"Cuerdas Nube", {.55f,.6f,.3f,.7f,.5f,.45f,.2f,0,0,.65f,.1f,.35f,.1f,.6f,.1f,.5f,.4f,.5f,.9f,.55f,.65f,0,1}},
 {"Riser Cosmico",{.6f,.4f,.9f,.8f,.6f,.6f,.2f,.35f,0,.3f,.6f,.05f,.9f,.4f,.4f,.6f,.9f,.6f,1,.7f,.55f,0,1}},
 {"Impacto",      {.4f,.9f,.2f,.9f,.7f,.5f,.9f,.5f,0,.45f,.2f,.1f,.2f,.1f,.3f,.8f,0,.6f,0,.8f,.7f,0,0}},
 {"Sampler Limpio",{.7f,.5f,0,.1f,.5f,0,0,0,1,1,0,.2f,0,0,0,.1f,0,.5f,1,.2f,.75f,0,0}} };

struct Sample { AudioBuffer<float> data; double rate = 44100; };

struct Sound : SynthesiserSound { bool appliesToNote(int) override { return true; } bool appliesToChannel(int) override { return true; } };

struct Voice : SynthesiserVoice {
    std::atomic<float>** p; Sample& smp;
    double ph[2]{}, subPh = 0, lfo = 0, pos = 0; float freq = 440, vel = 0, bend = 1; int note = 60;
    ADSR env; dsp::StateVariableTPTFilter<float> filt; Random rnd;
    Voice(std::atomic<float>** params, Sample& s) : p(params), smp(s) {}
    float v(int i) const { return p[i]->load(); }
    bool canPlaySound(SynthesiserSound* s) override { return dynamic_cast<Sound*>(s) != nullptr; }
    void prepare(double sr, int block) { env.setSampleRate(sr); filt.prepare({ sr, (uint32) block, 2 }); }
    void startNote(int n, float velocity, SynthesiserSound*, int wheel) override {
        note = n; vel = velocity; freq = (float) MidiMessage::getMidiNoteInHertz(n); pos = 0; ph[1] = .37;
        pitchWheelMoved(wheel); filt.reset(); setEnv(); env.noteOn();
    }
    void setEnv() { env.setParameters({ .002f + v(ATK)*v(ATK)*4, .01f + v(DEC)*v(DEC)*4, v(SUS), .01f + v(REL)*v(REL)*6 }); }
    void stopNote(float, bool tail) override { if (tail) env.noteOff(); else { env.reset(); clearCurrentNote(); } }
    void pitchWheelMoved(int w) override { bend = std::pow(2.0f, (w - 8192) / 8192.0f * 2 / 12); }
    void controllerMoved(int, int) override {}
    static float blep(double t, double d) {
        if (t < d) { t /= d; return (float)(t + t - t*t - 1); }
        if (t > 1 - d) { t = (t - 1) / d; return (float)(t*t + t + t + 1); }
        return 0;
    }
    float osc(double t, double d) const {
        float si = (float) std::sin(MathConstants<double>::twoPi * t);
        float saw = (float)(2*t - 1) - blep(t, d);
        float sq = (t < .5 ? 1.f : -1.f) + blep(t, d) - blep(std::fmod(t + .5, 1.0), d);
        float w = v(WAVE) * 2;
        return w < 1 ? si + (saw - si) * w : saw + (sq - saw) * (w - 1);
    }
    void renderNextBlock(AudioBuffer<float>& out, int start, int num) override {
        if (!isVoiceActive()) return;
        const double sr = getSampleRate(); setEnv();
        const float det = v(DETUNE) * .012f, mix = smp.data.getNumSamples() > 1 ? v(SMIX) : 0.f;
        for (int i = 0; i < num; ++i) {
            lfo += (.05 + v(LFORATE)*v(LFORATE)*12 * (.5 + v(MOVE))) / sr; lfo -= std::floor(lfo);
            const float mod = (float) std::sin(MathConstants<double>::twoPi * lfo);
            if ((i & 15) == 0) {
                float c = jlimit(0.f, 1.f, v(CUTOFF) + (v(BRIGHT) - .5f)*.6f + mod * (v(LFODEPTH) + v(MOVE)*.3f)*.35f);
                filt.setCutoffFrequency(jmin((float)(sr * .45), 30.f * std::pow(600.f, c)));
                filt.setResonance(.7f + v(RESO)*6);
            }
            subPh += freq * bend * .5 / sr; subPh -= std::floor(subPh);
            const float subLevel = jlimit(0.f, 1.f, v(SUB) + (v(BODY) - .5f)*.6f);
            const float sub = (float) std::sin(MathConstants<double>::twoPi * subPh) * subLevel;
            const float noise = (rnd.nextFloat()*2 - 1) * v(NOISE) * .5f;
            float smpOut[2]{};
            if (mix > 0) {
                const int len = smp.data.getNumSamples(), i0 = (int) pos;
                if (i0 < len - 1) {
                    const float f = (float)(pos - i0); const bool rv = v(REV) > .5f;
                    for (int ch = 0; ch < 2; ++ch) {
                        const float* d = smp.data.getReadPointer(jmin(ch, smp.data.getNumChannels() - 1));
                        const float a = d[rv ? len - 1 - i0 : i0], b = d[rv ? len - 2 - i0 : i0 + 1];
                        smpOut[ch] = a + (b - a) * f;
                    }
                    pos += std::pow(2.0, (note - 60) / 12.0) * bend * smp.rate / sr;
                    if (v(LOOP) > .5f && pos >= len - 1) pos = 0;
                }
            }
            const float e = env.getNextSample() * vel * .25f;
            for (int ch = 0; ch < 2; ++ch) {
                const double d = freq * bend * (ch ? 1 + det : 1 - det) / sr;
                ph[ch] += d; ph[ch] -= std::floor(ph[ch]);
                const float x = (osc(ph[ch], d) + sub + noise) * (1 - mix) + smpOut[ch] * mix * 2;
                out.addSample(ch, start + i, filt.processSample(ch, x) * e);
            }
            if (!env.isActive()) { clearCurrentNote(); break; }
        }
    }
};

struct Proc : AudioProcessor {
    AudioProcessorValueTreeState apvts { *this, nullptr, "LIO", layout() };
    std::atomic<float>* raw[NUM]; std::atomic<float> level { 0 };
    Sample sample; SpinLock lock; Synthesiser synth; int preset = 0;
    dsp::Chorus<float> chorus; dsp::DelayLine<float> delay { 768000 }; Reverb reverb;
    static AudioProcessorValueTreeState::ParameterLayout layout() {
        AudioProcessorValueTreeState::ParameterLayout l;
        for (int i = 0; i < NUM; ++i)
            l.add(std::make_unique<AudioParameterFloat>(ParameterID { names[i], 1 }, names[i],
                NormalisableRange<float>(0.f, 1.f, i >= REV ? 1.f : 0.f), presets[0].v[i]));
        return l;
    }
    Proc() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)) {
        for (int i = 0; i < NUM; ++i) raw[i] = apvts.getRawParameterValue(names[i]);
        synth.addSound(new Sound());
        for (int i = 0; i < 12; ++i) synth.addVoice(new Voice(raw, sample));
    }
    void set(int i, float x) { apvts.getParameter(names[i])->setValueNotifyingHost(x); }
    void applyPreset(int n) { preset = n; for (int i = 0; i < NUM; ++i) set(i, presets[n].v[i]); }
    bool loadSample(const File& f) {
        AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> r(fm.createReaderFor(f));
        if (r == nullptr || r->lengthInSamples < 2) return false;
        const int len = (int) jmin<int64>(r->lengthInSamples, (int64)(r->sampleRate * 60));
        AudioBuffer<float> b((int) jmin(2u, r->numChannels), len);
        r->read(&b, 0, len, 0, true, true);
        { const SpinLock::ScopedLockType sl(lock); std::swap(sample.data, b); sample.rate = r->sampleRate; }
        apvts.state.setProperty("sample", f.getFullPathName(), nullptr);
        return true;
    }
    void prepareToPlay(double sr, int block) override {
        synth.setCurrentPlaybackSampleRate(sr);
        for (int i = 0; i < synth.getNumVoices(); ++i) static_cast<Voice*>(synth.getVoice(i))->prepare(sr, block);
        chorus.prepare({ sr, (uint32) block, 2 }); chorus.setCentreDelay(9); chorus.setDepth(.3f);
        delay.prepare({ sr, (uint32) block, 2 }); delay.reset(); reverb.setSampleRate(sr); reverb.reset();
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override { return l.getMainOutputChannelSet() == AudioChannelSet::stereo(); }
    void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override {
        ScopedNoDenormals nd; buf.clear();
        const SpinLock::ScopedTryLockType sl(lock);
        if (!sl.isLocked()) return;
        const int n = buf.getNumSamples();
        synth.renderNextBlock(buf, midi, 0, n);
        auto get = [this](int i) { return raw[i]->load(); };
        dsp::AudioBlock<float> block(buf);
        chorus.setRate(.2f + get(MOVE)*2); chorus.setMix(get(CHORUS)*.6f);
        chorus.process(dsp::ProcessContextReplacing<float>(block));
        double bpm = 120;
        if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) bpm = jmax(40.0, *b);
        delay.setDelay((float)(getSampleRate() * 45.0 / bpm));
        const float dm = jmin(1.f, get(DELAY) + get(SPACE)*.15f);
        for (int ch = 0; ch < 2; ++ch) {
            float* d = buf.getWritePointer(ch);
            for (int i = 0; i < n; ++i) {
                const float echo = delay.popSample(ch);
                delay.pushSample(ch, d[i] + echo * .45f);
                d[i] += echo * dm * .7f;
            }
        }
        const float wet = jlimit(0.f, 1.f, get(REVERB) + (get(SPACE) - .5f)*.6f);
        Reverb::Parameters rp; rp.roomSize = .4f + get(SPACE)*.55f; rp.wetLevel = wet*.4f; rp.dryLevel = 1 - wet*.4f; rp.width = 1;
        reverb.setParameters(rp);
        reverb.processStereo(buf.getWritePointer(0), buf.getWritePointer(1), n);
        for (int ch = 0; ch < 2; ++ch) {
            float* d = buf.getWritePointer(ch);
            for (int i = 0; i < n; ++i) d[i] = std::tanh(d[i] * get(GAIN) * 1.6f);
        }
        level = buf.getMagnitude(0, n);
    }
    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "LioPrismal"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 6; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const String&) override {}
    void getStateInformation(MemoryBlock& m) override { if (auto x = apvts.copyState().createXml()) copyXmlToBinary(*x, m); }
    void restore(const XmlElement& x) {
        if (!x.hasTagName("LIO")) return;
        apvts.replaceState(ValueTree::fromXml(x));
        const String path = apvts.state.getProperty("sample").toString();
        if (File::isAbsolutePath(path)) loadSample(File(path));
    }
    void setStateInformation(const void* d, int s) override { if (auto x = getXmlFromBinary(d, s)) restore(*x); }
};

static const Colour ink(0xff1d1216), panel(0xff33202a), amber(0xffffb454), coral(0xffe8735a), cream(0xfffff1e0);

struct Look : LookAndFeel_V4 {
    Look() {
        for (int id : { (int) TextButton::buttonColourId, (int) ComboBox::backgroundColourId }) setColour(id, Colour(0xff4a2d38));
        setColour(TextButton::buttonOnColourId, coral); setColour(PopupMenu::backgroundColourId, ink);
        setColour(Label::textColourId, cream); setColour(ListBox::backgroundColourId, panel);
        setColour(Slider::thumbColourId, amber); setColour(Slider::trackColourId, coral); setColour(Slider::backgroundColourId, ink);
    }
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override {
        auto c = Rectangle<int>(x, y, w, h).toFloat().getCentre(); const float r = jmin(w, h) * .5f - 4, a = a0 + pos * (a1 - a0);
        g.setColour(ink); g.fillEllipse(c.x - r, c.y - r, r*2, r*2);
        Path arc; arc.addCentredArc(c.x, c.y, r, r, 0, a0, a, true);
        g.setColour(amber); g.strokePath(arc, PathStrokeType(3.5f));
        g.setColour(cream); g.drawLine({ c, c.getPointOnCircumference(r * .7f, a) }, 2);
    }
};

struct Card : Component {
    String title; MidiMessageSequence seq; File file;
    void paint(Graphics& g) override {
        g.setColour(panel); g.fillRoundedRectangle(getLocalBounds().toFloat(), 8);
        g.setColour(cream); g.drawText(title, 10, 6, 120, 18, Justification::left);
        g.setColour(cream.withAlpha(.6f)); g.drawText("Arrastra al DAW", 0, 6, getWidth() - 10, 18, Justification::right);
        g.setColour(amber);
        for (auto* e : seq) if (e->message.isNoteOn() && e->noteOffObject != nullptr) {
            const double t = e->message.getTimeStamp(), len = e->noteOffObject->message.getTimeStamp() - t;
            g.fillRect((float)(10 + t / 15360.0 * (getWidth() - 20)), (float) jlimit(28, getHeight() - 8, getHeight() - 8 - (e->message.getNoteNumber() - 36) * 2),
                       (float) jmax(3.0, len / 15360.0 * (getWidth() - 20) - 1), 3.0f);
        }
    }
    void mouseDrag(const MouseEvent&) override { if (file.existsAsFile()) DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this); }
};

struct Editor : AudioProcessorEditor, private Timer, private ListBoxModel {
    Proc& proc; Look look; Slider s[REV]; Label lab[REV];
    ToggleButton rev { "Reverse" }, loop { "Loop" };
    TextButton load { "Sample" }, save { "Guardar" }, open { "Abrir" }, surprise { "Surprise" }, mutate { "Mutate" }, advanced { "Advanced" }, gen { "Generar ideas" };
    TextButton tabPre { "Presets" }, tabLib { "Biblioteca" }, folder { "Carpeta..." };
    ComboBox scale; ListBox library { "Lista", this }; Card cards[4];
    std::unique_ptr<FileChooser> fc, dirChooser;
    std::vector<std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>> att;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> ra, la; float glow = 0, spin = 0;
    bool showLib = false; File libDir; Array<File> libFiles;
    struct ByName { int compareElements(const File& a, const File& b) const { return a.getFileName().compareNatural(b.getFileName()); } };

    Editor(Proc& pr) : AudioProcessorEditor(pr), proc(pr) {
        setLookAndFeel(&look);
        for (int i = 0; i < REV; ++i) {
            s[i].setSliderStyle(i <= SPACE ? Slider::LinearHorizontal : i >= ATK ? Slider::LinearVertical : Slider::RotaryHorizontalVerticalDrag);
            s[i].setTextBoxStyle(Slider::NoTextBox, true, 0, 0); s[i].setPopupDisplayEnabled(true, false, this);
            lab[i].setText(names[i], dontSendNotification); lab[i].setJustificationType(Justification::centred);
            addChildComponent(s[i]); addChildComponent(lab[i]); s[i].setVisible(i <= SPACE); lab[i].setVisible(i <= SPACE);
            att.push_back(std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, names[i], s[i]));
        }
        for (Component* c : std::initializer_list<Component*> { &load, &open, &save, &surprise, &mutate, &advanced, &gen, &scale, &library, &tabPre, &tabLib, &folder }) addAndMakeVisible(c);
        addChildComponent(rev); addChildComponent(loop);
        ra = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, names[REV], rev);
        la = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, names[LOOP], loop);
        const char* titles[] = { "Acordes", "Arpegio", "Bajo", "Libre" };
        for (int i = 0; i < 4; ++i) { cards[i].title = titles[i]; addAndMakeVisible(cards[i]); }
        scale.addItemList({ "La menor", "Do mayor", "Re menor", "Mi menor" }, 1); scale.setSelectedId(1);
        library.setRowHeight(34);

        tabPre.setClickingTogglesState(true); tabLib.setClickingTogglesState(true);
        tabPre.setRadioGroupId(1); tabLib.setRadioGroupId(1);
        tabPre.setToggleState(true, dontSendNotification);
        tabPre.onClick = [this] { setMode(false); };
        tabLib.onClick = [this] { setMode(true); };
        folder.onClick = [this] {
            dirChooser = std::make_unique<FileChooser>("Elegir carpeta de la biblioteca",
                libDir.isDirectory() ? libDir : File::getSpecialLocation(File::userMusicDirectory));
            dirChooser->launchAsync(FileBrowserComponent::canSelectDirectories | FileBrowserComponent::openMode,
                [this](const FileChooser& c) {
                    const File d = c.getResult();
                    if (d.isDirectory()) {
                        libDir = d;
                        proc.apvts.state.setProperty("libdir", d.getFullPathName(), nullptr);
                        scanLib();
                        if (showLib) library.updateContent();
                    }
                });
        };

        if (auto v = proc.apvts.state.getProperty("libdir").toString(); v.isNotEmpty()) libDir = File(v);
        scanLib();

        load.onClick = [this] { choose("Cargar sample", "*.wav;*.aif;*.aiff;*.flac;*.mp3", false, [this](File f) { if (proc.loadSample(f)) proc.set(SMIX, 1.f); }); };
        save.onClick = [this] { choose("Guardar preset", "*.liop", true, [this](File f) { if (auto x = proc.apvts.copyState().createXml()) x->writeTo(f.withFileExtension("liop")); }); };
        open.onClick = [this] { choose("Abrir preset", "*.liop", false, [this](File f) { if (auto x = parseXML(f)) proc.restore(*x); }); };
        surprise.onClick = [this] { Random r; for (int i : { WAVE, DETUNE, SUB, CUTOFF, RESO, LFORATE, LFODEPTH, CHORUS, DELAY, REVERB }) proc.set(i, r.nextFloat() * .8f); };
        mutate.onClick = [this] { Random r; for (int i : { WAVE, DETUNE, CUTOFF, RESO, LFORATE, LFODEPTH, CHORUS, DELAY, REVERB })
            proc.set(i, jlimit(0.f, 1.f, proc.raw[i]->load() + r.nextFloat() * .3f - .15f)); };
        advanced.setClickingTogglesState(true);
        advanced.onClick = [this] { const bool on = advanced.getToggleState();
            for (int i = WAVE; i < REV; ++i) { s[i].setVisible(on); lab[i].setVisible(on); }
            rev.setVisible(on); loop.setVisible(on); repaint(); };
        gen.onClick = [this] { makeIdeas(); };
        setSize(900, 600); makeIdeas(); startTimerHz(30);
    }
    ~Editor() override { setLookAndFeel(nullptr); }

    void scanLib() {
        libFiles.clear();
        if (libDir.isDirectory()) {
            libFiles = libDir.findChildFiles(File::findFiles, true, "*.wav;*.aif;*.aiff;*.flac;*.mp3");
            libFiles.sort(ByName());
        }
    }
    void setMode(bool lib) { showLib = lib; library.deselectAllRows(); library.updateContent(); library.repaint(); }

    int getNumRows() override { return showLib ? libFiles.size() : (int) std::size(presets); }
    void paintListBoxItem(int row, Graphics& g, int w, int h, bool sel) override {
        if (sel) g.fillAll(coral.withAlpha(.35f));
        const String name = showLib ? (row < libFiles.size() ? libFiles[row].getFileNameWithoutExtension() : String())
                                    : String(presets[row].name);
        g.setColour(cream); g.drawText(name, 12, 0, w - 12, h, Justification::centredLeft);
    }
    void selectedRowsChanged(int row) override {
        if (row < 0) return;
        if (showLib) { if (row < libFiles.size() && proc.loadSample(libFiles[row])) proc.set(SMIX, 1.f); }
        else proc.applyPreset(row);
    }
    void choose(String title, String filter, bool saving, std::function<void(File)> fn) {
        fc = std::make_unique<FileChooser>(title, File(), filter);
        fc->launchAsync(FileBrowserComponent::canSelectFiles | (saving ? FileBrowserComponent::saveMode : FileBrowserComponent::openMode),
            [fn](const FileChooser& c) { if (c.getResult() != File()) fn(c.getResult()); });
    }
    void makeIdeas() {
        Random r; const int sel = scale.getSelectedId() - 1;
        const int roots[] = { 57, 60, 62, 64 }; const int minorS[] = { 0,2,3,5,7,8,10 }, majorS[] = { 0,2,4,5,7,9,11 };
        const int* sc = sel == 1 ? majorS : minorS;
        auto pitch = [&](int d) { return roots[sel] + 12 * (d / 7) + sc[d % 7]; };
        const int chord[] = { 0, r.nextBool() ? 5 : 3, r.nextBool() ? 2 : 4, r.nextBool() ? 6 : 4 };
        for (int k = 0; k < 4; ++k) {
            auto& c = cards[k]; c.seq.clear(); int deg = 0;
            auto add = [&](int note, int step, int len) {
                c.seq.addEvent(MidiMessage::noteOn(1, note, (uint8) 96), step * 480.0);
                c.seq.addEvent(MidiMessage::noteOff(1, note), (step + len) * 480.0 - 20);
            };
            for (int step = 0; step < 32; ++step) {
                const int d = chord[step / 8];
                if (k == 0 && step % 8 == 0) for (int t : { 0, 2, 4 }) add(pitch(d + t), step, 8);
                if (k == 1) add(pitch(d + 2 * r.nextInt(4)), step, 1);
                if (k == 2 && (step % 4 == 0 || r.nextFloat() < .2f)) add(pitch(d) - 12, step, 1);
                if (k == 3 && r.nextFloat() < .55f) { deg = jlimit(0, 9, deg + r.nextInt(5) - 2); add(pitch(deg), step, 1); }
            }
            c.seq.sort(); c.seq.updateMatchedPairs();
            MidiFile mf; mf.setTicksPerQuarterNote(960); mf.addTrack(c.seq);
            c.file = File::getSpecialLocation(File::tempDirectory).getNonexistentChildFile("LioPrismal_" + c.title, ".mid");
            if (auto os = c.file.createOutputStream()) { mf.writeTo(*os); os->flush(); }
            c.repaint();
        }
    }
    void timerCallback() override { glow = jmax(proc.level.load(), glow * .88f); spin += .006f + glow * .05f; if (! advanced.getToggleState()) repaint(210, 60, 680, 240); }
    void paint(Graphics& g) override {
        g.fillAll(ink); g.setColour(panel); g.fillRoundedRectangle(210, 60, 680, 240, 10); g.fillRoundedRectangle(210, 308, 680, 72, 10);
        if (! advanced.getToggleState()) for (int i = 0; i < 9; ++i) {
            Path hex; hex.addPolygon({ 550, 180 }, 6, 112 - i * 11.f + glow * 6, spin * (i % 2 ? 1 : -1) + i * .2f);
            g.setColour(amber.interpolatedWith(coral, i / 8.f).withAlpha(jlimit(0.f, 1.f, .25f + glow + i * .04f)));
            g.strokePath(hex, PathStrokeType(1.6f));
        }
        g.setColour(cream); g.setFont(Font(FontOptions(30.f, Font::bold))); g.drawText("LioPrismal", 20, 10, 240, 38, Justification::left);
    }
    void resized() override {
        int x = 330;
        for (Component* c : std::initializer_list<Component*> { &advanced, &mutate, &surprise, &load, &open, &save }) { c->setBounds(x, 15, 90, 30); x += 94; }
        tabPre.setBounds(10, 58, 92, 28); tabLib.setBounds(108, 58, 92, 28);
        library.setBounds(10, 92, 190, 300); folder.setBounds(10, 398, 190, 28);
        for (int i = 0; i <= SPACE; ++i) { lab[i].setBounds(220 + i * 167, 314, 155, 18); s[i].setBounds(220 + i * 167, 338, 155, 30); }
        for (int i = WAVE; i < REV; ++i) { const int k = i - WAVE, cx = 225 + (k % 6) * 110, cy = 66 + (k / 6) * 76;
            lab[i].setBounds(cx, cy, 100, 18); s[i].setBounds(cx, cy + 18, 100, 56); }
        rev.setBounds(780, 230, 100, 24); loop.setBounds(780, 258, 100, 24);
        scale.setBounds(210, 394, 160, 32); gen.setBounds(380, 394, 150, 32);
        for (int i = 0; i < 4; ++i) cards[i].setBounds(10 + i * 222, 440, 214, 150);
    }
};
AudioProcessorEditor* Proc::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Proc(); }
