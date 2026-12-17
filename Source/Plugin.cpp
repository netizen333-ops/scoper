// NIGHTSCOPE, a visual oscilloscope effect. Based Audio.
#include <juce_audio_utils/juce_audio_utils.h>
using namespace juce;

struct Ctl { const char* id; const char* name; float lo, hi, def; };
static const Ctl kCtls[] = {
    { "gain", "Sensitivity", 0.2f, 6, 1.5f }, { "thick", "Line width", 1, 8, 2 }, { "glow", "Glow", 0, 1, 0.6f },
    { "trail", "Trails", 0, 0.96f, 0.6f }, { "hue", "Colour", 0, 1, 0.52f }, { "rainbow", "Rainbow", 0, 1, 0 },
    { "rotx", "3D tilt", -3.14f, 3.14f, 0.3f }, { "roty", "3D turn", -3.14f, 3.14f, 0 }, { "rotz", "Roll", -3.14f, 3.14f, 0 },
    { "spin", "Auto spin", -2, 2, 0.2f }, { "depth", "3D layers", 0, 16, 5 }, { "mirror", "Kaleidoscope", 1, 8, 1 },
    { "warp", "Liquid warp", 0, 1, 0 }, { "glitch", "Glitch", 0, 1, 0 }, { "pulse", "Beat zoom", 0, 1, 0.35f },
    { "particles", "Particles", 0, 1, 0.3f }, { "imgsize", "Image size", 0.05f, 1.5f, 0.45f }, { "imgalpha", "Image opacity", 0, 1, 0.85f },
};

static AudioProcessorValueTreeState::ParameterLayout makeLayout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    for (const auto& c : kCtls) {
        const bool whole = String(c.id) == "depth" || String(c.id) == "mirror";
        l.add(std::make_unique<AudioParameterFloat>(ParameterID { c.id, 1 }, c.name,
              NormalisableRange<float>(c.lo, c.hi, whole ? 1.0f : 0.0f), c.def));
    }
    l.add(std::make_unique<AudioParameterChoice>(ParameterID { "mode", 1 }, "Scope",
          StringArray { "Waveform", "Circle", "Stereo XY", "Tunnel" }, 0));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID { "shape", 1 }, "Shape",
          StringArray { "No shape", "Ring", "Triangle", "Star", "Cube", "Heart", "My drawing" }, 0));
    return l;
}

class NightScope : public AudioProcessor {
public:
    static constexpr int size = 2048;
    std::atomic<float> ringL[size] {}, ringR[size] {};
    std::atomic<int> write { 0 };
    AudioProcessorValueTreeState state { *this, nullptr, "STATE", makeLayout() };

    NightScope() : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo(), true)
                                                   .withOutput("Out", AudioChannelSet::stereo(), true)) {}
    float get(const char* id) const { return state.getRawParameterValue(id)->load(); }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& b) const override {
        const auto out = b.getMainOutputChannelSet();
        return out == b.getMainInputChannelSet() && (out == AudioChannelSet::mono() || out == AudioChannelSet::stereo());
    }
    // audio passes straight through; we only take a copy to draw
    void processBlock(AudioBuffer<float>& buf, MidiBuffer&) override {
        if (buf.getNumChannels() == 0) return;
        const float* L = buf.getReadPointer(0);
        const float* R = buf.getReadPointer(buf.getNumChannels() > 1 ? 1 : 0);
        int w = write.load();
        for (int i = 0; i < buf.getNumSamples(); ++i) { ringL[w].store(L[i]); ringR[w].store(R[i]); w = (w + 1) % size; }
        write.store(w);
    }
    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "NIGHTSCOPE"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    void getStateInformation(MemoryBlock& mb) override { if (auto x = state.copyState().createXml()) copyXmlToBinary(*x, mb); }
    void setStateInformation(const void* d, int n) override {
        if (auto x = getXmlFromBinary(d, n)) state.replaceState(ValueTree::fromXml(*x));
    }
};

struct V3 { float x, y, z; };

class View : public Component, private Timer {
public:
    bool drawing = false;
    std::function<void()> togglePanel, drawingDone;
    View(NightScope& p) : proc(p) { loadImage(); startTimerHz(30); }

    void loadImage() {
        const File f(proc.state.state.getProperty("image", "").toString());
        image = f.existsAsFile() ? ImageFileFormat::loadFrom(f) : Image();
    }
    void paint(Graphics& g) override {
        g.fillAll(Colours::black);
        if (canvas.isValid()) g.drawImageAt(canvas, 0, 0);
        if (drawing) {
            g.setColour(Colours::white);
            g.setFont(Font(FontOptions(18.0f)));
            g.drawText("Hold the mouse and draw your shape, then let go", getLocalBounds().removeFromTop(40), Justification::centred);
            Path path;
            for (int i = 0; i < stroke.size(); ++i)
                if (i == 0) path.startNewSubPath(stroke[i]); else path.lineTo(stroke[i]);
            g.strokePath(path, PathStrokeType(2.0f));
        }
    }
    void mouseDown(const MouseEvent& e) override { if (drawing) { stroke.clear(); stroke.add(e.position); } }
    void mouseDrag(const MouseEvent& e) override {
        if (drawing && stroke.size() < 600 && e.position.getDistanceFrom(stroke.getLast()) > 4) stroke.add(e.position);
    }
    void mouseUp(const MouseEvent&) override {
        if (!drawing || stroke.size() < 3) return;
        const float scale = jmin(getWidth(), getHeight()) * 0.4f;
        String text;
        for (const auto& pt : stroke)
            text << (pt.x - getWidth() * 0.5f) / scale << " " << (getHeight() * 0.5f - pt.y) / scale << " ";
        proc.state.state.setProperty("drawing", text, nullptr);
        drawing = false;
        stroke.clear();
        if (drawingDone) drawingDone();
    }
    void mouseDoubleClick(const MouseEvent&) override { if (!drawing && togglePanel) togglePanel(); }

private:
    Point<float> project(V3 v) const {
        float c = std::cos(ry), s = std::sin(ry);
        v = { v.x * c + v.z * s, v.y, v.z * c - v.x * s };
        c = std::cos(rx); s = std::sin(rx);
        v = { v.x, v.y * c - v.z * s, v.z * c + v.y * s };
        c = std::cos(rz); s = std::sin(rz);
        v = { v.x * c - v.y * s, v.x * s + v.y * c, v.z };
        const float persp = 3.0f / jmax(0.6f, 3.0f + v.z);
        return { getWidth() * 0.5f + v.x * persp * radius, getHeight() * 0.5f - v.y * persp * radius };
    }
    // draws one 3D line with warp, glitch, kaleidoscope and glow applied
    void line(Graphics& g, const std::vector<V3>& pts, Colour colour, float width) {
        if (pts.size() < 2) return;
        const float warp = proc.get("warp"), glitch = proc.get("glitch"), glow = proc.get("glow");
        const int copies = roundToInt(proc.get("mirror"));
        Path base;
        for (size_t i = 0; i < pts.size(); ++i) {
            V3 v = pts[i];
            v.x += warp * 0.25f * std::sin(v.y * 6 + clock * 3);
            v.y += warp * 0.25f * std::sin(v.x * 5 + clock * 2);
            if (glitch > 0 && rnd.nextFloat() < glitch * level * 0.15f) v.x += (rnd.nextFloat() - 0.5f) * glitch;
            const auto pt = project(v);
            if (i == 0) base.startNewSubPath(pt); else base.lineTo(pt);
        }
        for (int m = 0; m < copies; ++m) {
            Path path = base;
            if (m > 0) path.applyTransform(AffineTransform::rotation(MathConstants<float>::twoPi * m / copies, getWidth() * 0.5f, getHeight() * 0.5f));
            if (glow > 0.01f) {
                g.setColour(colour.withMultipliedAlpha(0.07f * glow));
                g.strokePath(path, PathStrokeType(width + 18 * glow));
                g.setColour(colour.withMultipliedAlpha(0.2f * glow));
                g.strokePath(path, PathStrokeType(width + 7 * glow));
            }
            g.setColour(colour);
            g.strokePath(path, PathStrokeType(width));
        }
    }
    void drawShape(Graphics& g, Colour colour, float width) {
        const int shape = roundToInt(proc.get("shape"));
        const float s = 0.45f + level * 0.5f;
        std::vector<V3> pts;
        if (shape == 1 || shape == 2 || shape == 3) {
            const int n = shape == 1 ? 64 : (shape == 2 ? 3 : 10);
            for (int i = 0; i <= n; ++i) {
                const float a = MathConstants<float>::halfPi + MathConstants<float>::twoPi * i / n + clock * 0.4f;
                const float r = s * (shape == 3 && i % 2 == 1 ? 0.45f : 1.0f);
                pts.push_back({ r * std::cos(a), r * std::sin(a), 0 });
            }
        } else if (shape == 4) {
            const float h = s * 0.7f, a = clock * 0.7f;
            auto corner = [h, a](int i) {
                const float x = (i & 1) ? h : -h, y = (i & 2) ? h : -h, z = (i & 4) ? h : -h;
                return V3 { x * std::cos(a) + z * std::sin(a), y, z * std::cos(a) - x * std::sin(a) };
            };
            for (int i = 0; i < 8; ++i)
                for (int bit = 1; bit < 8; bit <<= 1)
                    if ((i & bit) == 0) line(g, { corner(i), corner(i | bit) }, colour, width);
            return;
        } else if (shape == 5) {
            for (int i = 0; i <= 64; ++i) {
                const float t = MathConstants<float>::twoPi * i / 64, q = std::sin(t);
                pts.push_back({ s * q * q * q,
                    s * (13 * std::cos(t) - 5 * std::cos(2 * t) - 2 * std::cos(3 * t) - std::cos(4 * t)) / 16, 0 });
            }
        } else if (shape == 6) {
            const auto nums = StringArray::fromTokens(proc.state.state.getProperty("drawing", "").toString(), " ", "");
            const float k = 0.8f + level * 0.6f;
            for (int i = 0; i + 1 < nums.size(); i += 2)
                if (nums[i].isNotEmpty()) pts.push_back({ nums[i].getFloatValue() * k, nums[i + 1].getFloatValue() * k, 0 });
        }
        line(g, pts, colour, width);
    }
    void timerCallback() override {
        if (getWidth() < 10 || getHeight() < 10) return;
        const int n = NightScope::size, w = proc.write.load();
        std::vector<float> L(n), R(n);
        float sum = 0;
        for (int i = 0; i < n; ++i) {
            L[(size_t) i] = proc.ringL[(w + i) % n].load();
            R[(size_t) i] = proc.ringR[(w + i) % n].load();
            sum += L[(size_t) i] * L[(size_t) i];
        }
        const float gain = proc.get("gain");
        const float rms = jlimit(0.0f, 1.0f, std::sqrt(sum / n) * gain * 2);
        level = rms > level ? rms : level * 0.85f;
        clock += 1.0f / 30.0f;
        spinAngle = std::fmod(spinAngle + proc.get("spin") / 30.0f, MathConstants<float>::twoPi);
        rx = proc.get("rotx"); ry = proc.get("roty") + spinAngle; rz = proc.get("rotz");
        radius = jmin(getWidth(), getHeight()) * 0.4f * (1 + proc.get("pulse") * level * 0.6f);

        if (!canvas.isValid() || canvas.getWidth() != getWidth() || canvas.getHeight() != getHeight())
            canvas = Image(Image::ARGB, getWidth(), getHeight(), true);
        Graphics g(canvas);
        g.fillAll(Colours::black.withAlpha(1.0f - proc.get("trail")));

        const float hue = proc.get("hue") + proc.get("rainbow") * clock * 0.2f;
        const Colour colour = Colour::fromHSV(hue - std::floor(hue), 0.8f, 1.0f, 1.0f);
        const Colour second = Colour::fromHSV(hue + 0.3f - std::floor(hue + 0.3f), 0.8f, 1.0f, 1.0f);

        if (image.isValid()) {
            const float side = jmin(getWidth(), getHeight()) * proc.get("imgsize") * (1 + level * proc.get("pulse"));
            const float k = side / (float) jmax(image.getWidth(), image.getHeight());
            float flip = std::cos(ry);
            if (std::abs(flip) < 0.05f) flip = 0.05f;
            g.setOpacity(proc.get("imgalpha"));
            g.drawImageTransformed(image, AffineTransform::translation(-image.getWidth() * 0.5f, -image.getHeight() * 0.5f)
                .scaled(k * flip, k * jmax(0.2f, std::abs(std::cos(rx))))
                .rotated(-rz)
                .translated(getWidth() * 0.5f, getHeight() * 0.5f));
            g.setOpacity(1.0f);
        }

        const int mode = roundToInt(proc.get("mode"));
        // start at a rising zero crossing so the wave holds still
        int start = 0;
        for (int i = 1; i < n / 2; ++i)
            if (L[(size_t) (i - 1)] <= 0 && L[(size_t) i] > 0) { start = i; break; }
        std::vector<V3> pts;
        const int count = 256;
        for (int i = 0; i <= count; ++i) {
            const size_t at = (size_t) (start + i * 4) % n;
            const float a = L[at] * gain, b = R[at] * gain, u = (float) i / count;
            if (mode == 0) pts.push_back({ u * 3 - 1.5f, jlimit(-1.2f, 1.2f, a), 0 });
            else if (mode == 2) pts.push_back({ (a - b) * 0.9f, (a + b) * 0.9f, 0 });
            else {
                const float fade = jmin(1.0f, jmin(u, 1 - u) * 12);
                const float r = 0.75f + jlimit(-0.5f, 0.5f, a * 0.6f) * fade, t = MathConstants<float>::twoPi * u;
                pts.push_back({ r * std::cos(t), r * std::sin(t), 0 });
            }
        }
        history.push_front(pts);
        while (history.size() > 17) history.pop_back();
        const int layers = jmin((int) history.size() - 1, roundToInt(proc.get("depth")));
        const float width = proc.get("thick");
        for (int layer = layers; layer >= 1; --layer) {
            auto copy = history[(size_t) layer];
            const float shrink = mode == 3 ? 1.0f - layer * 0.055f : 1.0f;
            for (auto& v : copy) { v.x *= shrink; v.y *= shrink; v.z += layer * 0.14f; }
            line(g, copy, second.withAlpha(0.5f * (1.0f - layer / 18.0f)), jmax(1.0f, width * 0.5f));
        }
        line(g, history.front(), colour, width);
        if (proc.get("shape") > 0.5f) drawShape(g, second, width);

        const float amount = proc.get("particles");
        if (amount > 0 && level > 0.1f)
            for (int i = 0; i < (int) (amount * level * 14) && dots.size() < 300; ++i) {
                const float a = rnd.nextFloat() * MathConstants<float>::twoPi, v = 0.02f + rnd.nextFloat() * 0.07f * level;
                dots.push_back({ 0, 0, rnd.nextFloat() - 0.5f, std::cos(a) * v, std::sin(a) * v, 1.0f });
            }
        for (auto& d : dots) {
            d.x += d.vx; d.y += d.vy; d.life -= 0.03f;
            const auto pt = project({ d.x, d.y, d.z });
            g.setColour(colour.withAlpha(jlimit(0.0f, 1.0f, d.life)));
            g.fillEllipse(pt.x - 2, pt.y - 2, 4, 4);
        }
        dots.erase(std::remove_if(dots.begin(), dots.end(), [](const Dot& d) { return d.life <= 0; }), dots.end());
        repaint();
    }
    struct Dot { float x, y, z, vx, vy, life; };
    NightScope& proc;
    Image canvas, image;
    Array<Point<float>> stroke;
    std::deque<std::vector<V3>> history;
    std::vector<Dot> dots;
    Random rnd;
    float level = 0, clock = 0, spinAngle = 0, rx = 0, ry = 0, rz = 0, radius = 100;
};

class Editor : public AudioProcessorEditor {
public:
    Editor(NightScope& p) : AudioProcessorEditor(p), proc(p), view(p) {
        addAndMakeVisible(view);
        addAndMakeVisible(panel);
        mode.addItemList({ "Waveform", "Circle", "Stereo XY", "Tunnel" }, 1);
        shape.addItemList({ "No shape", "Ring", "Triangle", "Star", "Cube", "Heart", "My drawing" }, 1);
        modeLink = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(p.state, "mode", mode);
        shapeLink = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(p.state, "shape", shape);
        for (auto* c : std::initializer_list<Component*> { &mode, &shape, &draw, &load, &clear }) panel.addAndMakeVisible(c);
        for (const auto& c : kCtls) {
            auto* s = sliders.add(new Slider(Slider::LinearHorizontal, Slider::NoTextBox));
            auto* l = labels.add(new Label({}, c.name));
            l->setFont(Font(FontOptions(13.0f)));
            panel.addAndMakeVisible(l);
            panel.addAndMakeVisible(s);
            links.add(new AudioProcessorValueTreeState::SliderAttachment(p.state, c.id, *s));
        }
        addAndMakeVisible(hide);
        hide.onClick = [this] { toggle(); };
        view.togglePanel = [this] { toggle(); };
        draw.onClick = [this] { view.drawing = true; view.repaint(); };
        view.drawingDone = [this] { shape.setSelectedId(7, sendNotificationSync); };
        load.onClick = [this] { openImage(); };
        clear.onClick = [this] { proc.state.state.setProperty("image", "", nullptr); view.loadImage(); };
        shown = proc.state.state.getProperty("panel", true);
        setResizable(true, true);
        setResizeLimits(640, 480, 2400, 1600);
        setSize(1000, 640);
    }
    void resized() override {
        panel.setVisible(shown);
        auto area = getLocalBounds();
        if (shown) panel.setBounds(area.removeFromRight(250));
        view.setBounds(area);
        hide.setButtonText(shown ? "HIDE PANEL" : "SHOW PANEL");
        hide.setBounds(10, 10, 110, 28);
        hide.toFront(false);
        auto r = panel.getLocalBounds().reduced(10);
        mode.setBounds(r.removeFromTop(26)); r.removeFromTop(4);
        shape.setBounds(r.removeFromTop(26)); r.removeFromTop(4);
        auto row = r.removeFromTop(26);
        draw.setBounds(row.removeFromLeft(76)); row.removeFromLeft(1);
        load.setBounds(row.removeFromLeft(98)); row.removeFromLeft(1);
        clear.setBounds(row);
        r.removeFromTop(6);
        const int h = r.getHeight() / sliders.size();
        for (int i = 0; i < sliders.size(); ++i) {
            auto line = r.removeFromTop(h);
            labels[i]->setBounds(line.removeFromLeft(95));
            sliders[i]->setBounds(line);
        }
    }
private:
    void toggle() {
        shown = !shown;
        proc.state.state.setProperty("panel", shown, nullptr);
        resized();
    }
    void openImage() {
        chooser = std::make_unique<FileChooser>("Choose an image", File(), "*.png;*.jpg;*.jpeg;*.gif");
        Component::SafePointer<Editor> safe(this);
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe](const FileChooser& fc) {
            const File f = fc.getResult();
            if (safe == nullptr || !f.existsAsFile()) return;
            safe->proc.state.state.setProperty("image", f.getFullPathName(), nullptr);
            safe->view.loadImage();
        });
    }
    NightScope& proc;
    View view;
    Component panel;
    TextButton hide { "HIDE PANEL" }, draw { "DRAW" }, load { "ADD IMAGE" }, clear { "REMOVE" };
    ComboBox mode, shape;
    OwnedArray<Slider> sliders;
    OwnedArray<Label> labels;
    OwnedArray<AudioProcessorValueTreeState::SliderAttachment> links;
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> modeLink, shapeLink;
    std::unique_ptr<FileChooser> chooser;
    bool shown = true;
};

AudioProcessorEditor* NightScope::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NightScope(); }
