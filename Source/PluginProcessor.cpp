#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;

juce::AudioProcessorValueTreeState::ParameterLayout DrivocalProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l] (const char* id, const char* name, float lo, float hi, float def, const char* unit, int decimals)
    {
        juce::String u (unit);
        l.add (std::make_unique<APF> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.1f), def,
               juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                   [u, decimals] (float v, int) { return (decimals > 0 ? juce::String (v, decimals) : juce::String (juce::roundToInt (v))) + u; })));
    };
    add ("mix", "Mix", 0, 100, 65, "%", 0);
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "rate", 1 }, "Time / Rate",
           juce::StringArray { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32" }, 3));
    add ("feedback", "Feedback", 0, 95, 40, "%", 0);
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "curve", 1 }, "Curve",
           juce::StringArray { "Smooth", "Sharp", "Fade In", "Fade Out" }, 0));
    add ("tone", "Tone", -12, 12, 0, " dB", 1);
    add ("output", "Output", -24, 12, 0, " dB", 1);
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

DrivocalProcessor::DrivocalProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "params", createLayout())
{
    startTimerHz (20);
}

bool DrivocalProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void DrivocalProcessor::prepareToPlay (double sr, int)
{
    {
        const juce::ScopedLock sl (modelLock);
        deviceSr = sr;
        captureState = Idle;
        capture.resize (0);
        capture.resize ((int) (sr * 60.0));
    }
    clipGain.reset (sr, 0.01);
    outGain.reset (sr, 0.02);
    fadeLength = (int) (sr * 0.01);
    fadeLeft = 0;
    rebuild();
}

void DrivocalProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), chans = juce::jmin (2, buffer.getNumChannels());
    if (n == 0 || chans == 0) return;
    inLevel = buffer.getMagnitude (0, n);

    bool playing = false, hasPpq = false;
    double ppq = 0, bpm = hostBpm.load(), barLen = 4;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) { ppq = *p; hasPpq = true; }
            if (auto ts = pos->getTimeSignature())
                barLen = ts->numerator * 4.0 / juce::jmax (1, ts->denominator);
        }
    bpm = juce::jlimit (20.0, 999.0, bpm);
    hostBpm = bpm;
    beatsPerBar = juce::jmax (1, juce::roundToInt (barLen));
    const double samplesPerBeat = deviceSr * 60.0 / bpm;

    // ---- Captura ----
    int state = captureState.load();
    int from = 0;
    if (state == Armed && (playing || ! hasPpq))
    {
        double startBeat = 0;
        if (hasPpq)
        {
            startBeat = std::ceil (ppq / barLen - 1.0e-6) * barLen;
            from = juce::jmax (0, juce::roundToInt ((startBeat - ppq) * samplesPerBeat));
        }
        if (from < n)
        {
            captureBpm = bpm; capturePpq = startBeat; captureSr = deviceSr;
            captureLength = juce::jmin (capture.size(), juce::roundToInt (captureBars.load() * barLen * samplesPerBeat));
            captureWritten = 0;
            if (captureState.compare_exchange_strong (state, Recording)) state = Recording;
        }
    }
    if (state == Recording)
    {
        if (hasPpq && ! playing && captureWritten > 0)
            captureState = captureWritten > deviceSr / 4 ? Done : Idle;
        else
        {
            const int count = juce::jmin (n - from, captureLength - captureWritten);
            for (int c = 0; c < 2; ++c)
                std::copy_n (buffer.getReadPointer (juce::jmin (c, chans - 1), from), count,
                             capture.ch[c].begin() + captureWritten);
            captureWritten += count;
            if (captureWritten >= captureLength) captureState = Done;
        }
    }

    // ---- Reproducción del clip renderizado ----
    {
        const juce::SpinLock::ScopedLockType sl (swapLock);
        if (latest != current)
        {
            previous = current;
            current = latest;
            fadeLeft = fadeLength;
        }
    }

    const bool bypassed = apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    bool active = false;
    double pos = 0, beat = -1;
    if (current != nullptr && captureState.load() == Idle)
    {
        const double length = current->audio.size();
        if (playing && hasPpq)
        {
            const double wanted = (ppq - current->startPpq) * 60.0 / current->bpm * current->sr;
            pos = std::abs (wanted - playPos) < 4.0 ? playPos : std::round (wanted);
            active = pos + n > 0 && pos < length;
            beat = (ppq - current->startPpq);
        }
        else if (preview.load())
        {
            pos = previewPos;
            active = pos < length;
            beat = pos / current->sr * current->bpm / 60.0;
            previewPos += n;
            if (! active) { preview = false; previewPos = 0; }
        }
    }
    if (! preview.load()) previewPos = 0;
    playPos = pos + n;
    playheadBeat = beat;

    clipGain.setTargetValue (active && ! bypassed ? 1.0f : 0.0f);
    outGain.setTargetValue (bypassed ? 1.0f
        : juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    for (int i = 0; i < n; ++i)
    {
        const float g = clipGain.getNextValue(), og = outGain.getNextValue();
        const float old = fadeLeft > 0 ? (float) fadeLeft-- / (float) fadeLength : 0.0f;
        for (int c = 0; c < chans; ++c)
        {
            float* data = buffer.getWritePointer (c);
            float v = data[i];
            if (g > 0.0f && current != nullptr)
            {
                const double p = pos + i;
                auto sample = [&] (const Rendered& r)
                {
                    if (p < 0 || p >= r.audio.size()) return data[i];
                    if (chans == 1) return 0.5f * (drv::readAt (r.audio.ch[0], p) + drv::readAt (r.audio.ch[1], p));
                    return drv::readAt (r.audio.ch[c], p);
                };
                float wet = sample (*current);
                if (old > 0.0f && previous != nullptr) wet += old * (sample (*previous) - wet);
                v += g * (wet - v);
            }
            data[i] = v * og;
        }
    }
    outLevel = buffer.getMagnitude (0, n);
}

drv::Settings DrivocalProcessor::currentSettings (double sr, double bpm) const
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    drv::Settings s;
    s.sr = sr; s.bpm = bpm;
    s.mix = get ("mix") / 100.0f;
    s.feedback = get ("feedback") / 100.0f;
    s.toneDb = get ("tone");
    s.rate = (int) get ("rate");
    s.curve = (int) get ("curve");
    return s;
}

// Debe llamarse con modelLock tomado
drv::Audio DrivocalProcessor::renderClip (const Clip& c, const drv::Audio& dry, double sr) const
{
    const double spb = sr * 60.0 / c.bpm;
    std::vector<drv::Region> r;
    for (auto& b : regions)
        r.push_back ({ (int) std::lround (b.start * spb), (int) std::lround (b.end * spb), b.effect });
    return drv::render (dry, r, currentSettings (sr, c.bpm));
}

void DrivocalProcessor::publish (std::shared_ptr<const Rendered> r)
{
    if (r != nullptr) pool.push_back (r);
    {
        const juce::SpinLock::ScopedLockType sl (swapLock);
        latest = r;
    }
    pool.erase (std::remove_if (pool.begin(), pool.end(), [] (auto& p) { return p.use_count() == 1; }), pool.end());
}

void DrivocalProcessor::rebuild()
{
    const juce::ScopedLock sl (modelLock);
    dirty = false;
    if (clip == nullptr) { publish (nullptr); return; }
    const auto dry = drv::resample (clip->audio, clip->sr, deviceSr);
    publish (std::make_shared<const Rendered> (Rendered { renderClip (*clip, dry, deviceSr), deviceSr, clip->bpm, clip->startPpq }));
}

void DrivocalProcessor::timerCallback()
{
    if (captureState.load() == Done)
    {
        auto c = std::make_shared<Clip>();
        {
            const juce::ScopedLock sl (modelLock);
            c->sr = captureSr; c->bpm = captureBpm; c->startPpq = capturePpq;
            for (int ch = 0; ch < 2; ++ch)
                c->audio.ch[ch].assign (capture.ch[ch].begin(), capture.ch[ch].begin() + captureWritten);
        }
        setClip (c);
        captureState = Idle;
    }

    const char* ids[] = { "mix", "feedback", "tone", "rate", "curve" };
    for (int i = 0; i < 5; ++i)
    {
        const float v = apvts.getRawParameterValue (ids[i])->load();
        if (! juce::exactlyEqual (v, lastParams[i])) { lastParams[i] = v; dirty = true; }
    }
    if (dirty.load()) rebuild();
}

void DrivocalProcessor::setClip (std::shared_ptr<const Clip> c)
{
    const juce::ScopedLock sl (modelLock);
    clip = std::move (c);
    regions.clear();
    markers.clear();
    dirty = true;
}

std::shared_ptr<const Clip> DrivocalProcessor::getClip() const { const juce::ScopedLock sl (modelLock); return clip; }
std::vector<BeatRegion> DrivocalProcessor::getRegions() const  { const juce::ScopedLock sl (modelLock); return regions; }
std::vector<Marker> DrivocalProcessor::getMarkers() const      { const juce::ScopedLock sl (modelLock); return markers; }

double DrivocalProcessor::clipBeats() const
{
    const juce::ScopedLock sl (modelLock);
    return clip ? clip->audio.size() / clip->sr * clip->bpm / 60.0 : captureBars.load() * beatsPerBar.load();
}

void DrivocalProcessor::setRegions (std::vector<BeatRegion> r)
{
    const juce::ScopedLock sl (modelLock);
    regions = std::move (r);
    dirty = true;
}

void DrivocalProcessor::eraseRange (double a, double b)
{
    std::vector<BeatRegion> out;
    for (auto& r : getRegions())
    {
        if (r.end <= a || r.start >= b) { out.push_back (r); continue; }
        if (r.start < a) out.push_back ({ r.start, a, r.effect });
        if (r.end > b)   out.push_back ({ b, r.end, r.effect });
    }
    setRegions (out);
}

void DrivocalProcessor::paintRegion (BeatRegion n)
{
    const juce::ScopedLock sl (modelLock);
    eraseRange (n.start, n.end);
    regions.push_back (n);
}

void DrivocalProcessor::splitAt (double beat)
{
    auto list = getRegions();
    for (size_t i = 0; i < list.size(); ++i)
        if (beat > list[i].start + 0.01 && beat < list[i].end - 0.01)
        {
            const BeatRegion right { beat, list[i].end, list[i].effect };
            list[i].end = beat;
            list.push_back (right);
            setRegions (list);
            return;
        }
}

void DrivocalProcessor::addMarker (Marker m) { const juce::ScopedLock sl (modelLock); markers.push_back (m); }
void DrivocalProcessor::clearClip()          { setClip (nullptr); preview = false; }

void DrivocalProcessor::arm()
{
    preview = false;
    int expected = Idle;
    captureState.compare_exchange_strong (expected, Armed);
}

void DrivocalProcessor::cancelCapture()
{
    int expected = Armed;
    if (! captureState.compare_exchange_strong (expected, Idle))
    {
        expected = Recording;
        captureState.compare_exchange_strong (expected, Done);
    }
}

bool DrivocalProcessor::loadFile (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 64) return false;
    const int len = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60.0));
    juce::AudioBuffer<float> b (2, len);
    reader->read (&b, 0, len, 0, true, true);
    if (reader->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, len);
    auto c = std::make_shared<Clip>();
    c->sr = reader->sampleRate;
    c->bpm = hostBpm.load();
    for (int ch = 0; ch < 2; ++ch) c->audio.ch[ch].assign (b.getReadPointer (ch), b.getReadPointer (ch) + len);
    setClip (c);
    return true;
}

static bool writeAudio (juce::AudioFormat& format, std::unique_ptr<juce::OutputStream> stream,
                        const drv::Audio& a, double sr, float gain)
{
    if (stream == nullptr) return false;
    std::unique_ptr<juce::AudioFormatWriter> writer (format.createWriterFor (stream.get(), sr, 2, 24, juce::StringPairArray(), 0));
    if (writer == nullptr) return false;
    stream.release(); // ahora pertenece al writer
    juce::AudioBuffer<float> b (2, a.size());
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < a.size(); ++i)
            b.setSample (c, i, juce::jlimit (-1.0f, 1.0f, a.ch[c][(size_t) i] * gain));
    return writer->writeFromAudioSampleBuffer (b, 0, a.size());
}

juce::File DrivocalProcessor::exportWav()
{
    drv::Audio audio;
    {
        const juce::ScopedLock sl (modelLock);
        if (clip == nullptr) return {};
        audio = drv::resample (renderClip (*clip, clip->audio, clip->sr), clip->sr, 44100.0);
    }
    // Se conserva el archivo: algunos DAW referencian el WAV sin copiarlo
    auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Drivocal Exports");
    if (! dir.createDirectory()) return {};
    auto file = dir.getNonexistentChildFile ("Drivocal_" + juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S"), ".wav", false);
    juce::WavAudioFormat wav;
    const float gain = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load());
    return writeAudio (wav, file.createOutputStream(), audio, 44100.0, gain) ? file : juce::File();
}

void DrivocalProcessor::loadPreset (int index)
{
    //                             mix rate fb curve tone out brush
    static const float table[4][7] = { { 65, 3, 40, 0,  0,  0, drv::Throw },
                                       { 75, 3, 60, 0,  2,  0, drv::Throw },
                                       { 90, 3, 80, 0, -5, -2, drv::Demon },
                                       { 100, 3, 30, 1, 4, -3, drv::Phone } };
    const char* ids[] = { "mix", "rate", "feedback", "curve", "tone", "output" };
    index = juce::jlimit (0, 3, index);
    for (int i = 0; i < 6; ++i)
        if (auto* p = apvts.getParameter (ids[i]))
            p->setValueNotifyingHost (p->convertTo0to1 (table[index][i]));
    brush = (int) table[index][6];
    presetIndex = index;
}

void DrivocalProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree root ("Drivocal");
    root.appendChild (apvts.copyState(), nullptr);
    root.setProperty ("bars", captureBars.load(), nullptr);
    root.setProperty ("brush", brush.load(), nullptr);
    root.setProperty ("preset", presetIndex.load(), nullptr);
    root.setProperty ("snap", snap.load(), nullptr);

    const juce::ScopedLock sl (modelLock);
    for (auto& r : regions)
        root.appendChild ({ "region", { { "s", r.start }, { "e", r.end }, { "fx", r.effect } } }, nullptr);
    for (auto& m : markers)
        root.appendChild ({ "marker", { { "b", m.beat }, { "t", m.text } } }, nullptr);
    if (clip != nullptr)
    {
        juce::MemoryBlock flac;
        juce::FlacAudioFormat format;
        // El writer se destruye dentro de writeAudio, así que el FLAC queda cerrado
        if (writeAudio (format, std::make_unique<juce::MemoryOutputStream> (flac, false), clip->audio, clip->sr, 1.0f))
            root.appendChild ({ "clip", { { "sr", clip->sr }, { "bpm", clip->bpm }, { "ppq", clip->startPpq },
                                          { "data", juce::var (flac) } } }, nullptr);
    }
    juce::MemoryOutputStream stream (dest, false);
    root.writeToStream (stream);
}

void DrivocalProcessor::setStateInformation (const void* data, int size)
{
    const auto root = juce::ValueTree::readFromData (data, (size_t) size);
    if (! root.hasType ("Drivocal")) return;
    apvts.replaceState (root.getChildWithName ("params").createCopy());
    captureBars = (int) root.getProperty ("bars", 2);
    brush = (int) root.getProperty ("brush", 0);
    presetIndex = (int) root.getProperty ("preset", 0);
    snap = (bool) root.getProperty ("snap", true);

    std::shared_ptr<Clip> loaded;
    std::vector<BeatRegion> r;
    std::vector<Marker> m;
    for (const auto& child : root)
    {
        if (child.hasType ("region")) r.push_back ({ child["s"], child["e"], child["fx"] });
        if (child.hasType ("marker")) m.push_back ({ child["b"], child["t"].toString() });
        if (child.hasType ("clip"))
            if (auto* block = child["data"].getBinaryData())
            {
                juce::FlacAudioFormat format;
                std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (new juce::MemoryInputStream (*block, true), true));
                if (reader == nullptr) continue;
                const int len = (int) reader->lengthInSamples;
                juce::AudioBuffer<float> b (2, len);
                reader->read (&b, 0, len, 0, true, true);
                loaded = std::make_shared<Clip>();
                loaded->sr = child["sr"]; loaded->bpm = child["bpm"]; loaded->startPpq = child["ppq"];
                for (int c = 0; c < 2; ++c) loaded->audio.ch[c].assign (b.getReadPointer (c), b.getReadPointer (c) + len);
            }
    }
    {
        const juce::ScopedLock sl (modelLock);
        clip = loaded; regions = r; markers = m;
    }
    rebuild();
}

juce::AudioProcessorEditor* DrivocalProcessor::createEditor() { return new DrivocalEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DrivocalProcessor(); }
