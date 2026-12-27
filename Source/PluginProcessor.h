#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <memory>
#include "dsp/Engine.h"

struct BeatRegion { double start, end; int effect; };       // en negras, desde el inicio del clip
struct Marker { double beat; juce::String text; };
struct Clip { drv::Audio audio; double sr = 44100, bpm = 120, startPpq = 0; };
struct Rendered { drv::Audio audio; double sr, bpm, startPpq; };

class DrivocalProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    enum CaptureState { Idle = 0, Armed, Recording, Done };

    DrivocalProcessor();
    ~DrivocalProcessor() override { stopTimer(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Drivocal v1"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    // Modelo (hilo de mensajes)
    std::shared_ptr<const Clip> getClip() const;
    std::vector<BeatRegion> getRegions() const;
    std::vector<Marker> getMarkers() const;
    void setRegions (std::vector<BeatRegion>);
    void paintRegion (BeatRegion);
    void eraseRange (double, double);
    void splitAt (double);
    void addMarker (Marker);
    void clearClip();
    void arm();
    void cancelCapture();
    bool loadFile (const juce::File&);
    juce::File exportWav();
    void loadPreset (int);
    double clipBeats() const;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<int> captureState { Idle }, captureBars { 2 }, brush { 0 }, presetIndex { 0 };
    std::atomic<bool> snap { true }, preview { false };
    std::atomic<double> playheadBeat { -1.0 }, hostBpm { 120.0 };
    std::atomic<int> beatsPerBar { 4 };
    std::atomic<float> inLevel { 0 }, outLevel { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    drv::Settings currentSettings (double sr, double bpm) const;
    drv::Audio renderClip (const Clip&, const drv::Audio&, double sr) const;
    void rebuild();
    void publish (std::shared_ptr<const Rendered>);
    void setClip (std::shared_ptr<const Clip>);

    juce::CriticalSection modelLock;
    std::shared_ptr<const Clip> clip;
    std::vector<BeatRegion> regions;
    std::vector<Marker> markers;
    std::atomic<bool> dirty { true };
    float lastParams[5] {};

    // Intercambio sin reservas ni liberaciones en el hilo de audio
    juce::SpinLock swapLock;
    std::shared_ptr<const Rendered> latest, current, previous;
    std::vector<std::shared_ptr<const Rendered>> pool;

    // Captura y reproducción
    drv::Audio capture;
    int captureLength = 0, captureWritten = 0;
    double captureBpm = 120, capturePpq = 0, captureSr = 44100;
    double deviceSr = 44100, playPos = 0, previewPos = 0;
    int fadeLeft = 0, fadeLength = 1;
    juce::SmoothedValue<float> clipGain, outGain;
};
