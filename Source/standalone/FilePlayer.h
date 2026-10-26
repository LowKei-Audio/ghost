#pragma once
// Standalone-only audio file player: lets you audition Ghost on a loop or a
// track without a DAW. Its output is mixed into the input before processing.

#include <juce_audio_utils/juce_audio_utils.h>

namespace ghost
{
class FilePlayer
{
public:
    FilePlayer()
    {
        formats.registerBasicFormats();
        thread.startThread();
    }
    ~FilePlayer()
    {
        transport.setSource (nullptr);
        thread.stopThread (1000);
    }

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        temp.setSize (2, std::max (1, maxBlock), false, true, false);
        transport.prepareToPlay (maxBlock, sampleRate);
    }

    /** Message thread. Returns false if the file could not be read. */
    bool load (const juce::File& file)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr) return false;
        const double fileRate = reader->sampleRate;
        auto newSource = std::make_unique<juce::AudioFormatReaderSource> (reader.release(), true);
        newSource->setLooping (looping);
        transport.stop();
        transport.setSource (newSource.get(), 32768, &thread, fileRate);
        source = std::move (newSource);
        loadedName = file.getFileName();
        return true;
    }

    void setPlaying (bool shouldPlay)
    {
        if (source == nullptr) return;
        if (shouldPlay) { if (transport.hasStreamFinished()) transport.setPosition (0); transport.start(); }
        else transport.stop();
    }
    void setLooping (bool shouldLoop)
    {
        looping = shouldLoop;
        if (source) source->setLooping (shouldLoop);
    }
    void rewind() { transport.setPosition (0); }

    bool isPlaying() const     { return transport.isPlaying(); }
    bool isLooping() const     { return looping; }
    bool hasFile() const       { return source != nullptr; }
    juce::String fileName() const { return loadedName; }
    double progress() const
    {
        const double len = transport.getLengthInSeconds();
        return len > 0 ? transport.getCurrentPosition() / len : 0.0;
    }

    /** Audio thread: adds the file's audio into the buffer. */
    void addTo (juce::AudioBuffer<float>& buffer)
    {
        if (source == nullptr || ! transport.isPlaying()) return;
        const int n = buffer.getNumSamples();
        for (int start = 0; start < n; start += temp.getNumSamples())
        {
            const int len = std::min (temp.getNumSamples(), n - start);
            juce::AudioSourceChannelInfo info (&temp, 0, len);
            transport.getNextAudioBlock (info);
            for (int c = 0; c < buffer.getNumChannels(); ++c)
                buffer.addFrom (c, start, temp, std::min (c, 1), 0, len);
        }
    }

private:
    juce::AudioFormatManager formats;
    juce::TimeSliceThread thread { "Ghost file reader" };
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> source;
    juce::AudioBuffer<float> temp;
    juce::String loadedName;
    double sr = 44100.0;
    bool looping = true;
};
} // namespace ghost
