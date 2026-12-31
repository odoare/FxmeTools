/*
  ------------------------------------------------------------------------------
    tests/audio/main.cpp

    fxme::EmbeddedAudio:
      1. without options: version 1 (float), exact, as before;
      2. compact: 16- and 24-bit files as FLAC (version 2), exact, smaller;
      3. compact, a float file over full scale: still float, still exact;
      4. maxSeconds keeps the start; the XML round trip changes nothing;
      5. an entry of a newer version is refused.

    fxme::WaveformMarkerEditor, with made-up mouse events:
      6. double click adds, drag moves, alt + click removes, click reports;
         one onSlicesChanged per gesture.

    Exit code 0 when everything passes.

    Author: Olivier Doaré, github.com/odoare
    Dual-licensed, mirroring the JUCE framework it depends on: under the GNU
    AGPL Version 3.0, or under commercial terms available from the author.
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#include <JuceHeader.h>
#include <cstdio>

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok)
        ++failures;
}

namespace
{
    constexpr double rate = 48000.0;

    /** Two seconds of decaying tones in stereo. */
    juce::AudioBuffer<float> makeAudio (float amplitude)
    {
        juce::AudioBuffer<float> b (2, (int) (2.0 * rate));
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (ch, i, amplitude * (float) (std::exp (-(i % 12000) / 6000.0)
                                                         * std::sin (0.03 * (1.0 + 0.5 * ch) * i)));
        return b;
    }

    bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio, int bits)
    {
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        if (stream == nullptr)
            return false;
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                       .withSampleRate (rate)
                                                       .withNumChannels (audio.getNumChannels())
                                                       .withBitsPerSample (bits));
        return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }

    juce::AudioBuffer<float> readAll (juce::AudioFormatReader* reader)
    {
        juce::AudioBuffer<float> b;
        if (reader != nullptr)
        {
            b.setSize ((int) reader->numChannels, (int) reader->lengthInSamples);
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
        }
        return b;
    }

    /** The first a.getNumSamples() samples are the same, to the bit. */
    bool sameStart (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumSamples() == 0 || a.getNumChannels() != b.getNumChannels() || a.getNumSamples() > b.getNumSamples())
            return false;
        for (int ch = 0; ch < a.getNumChannels(); ++ch)
            for (int i = 0; i < a.getNumSamples(); ++i)
                if (a.getSample (ch, i) != b.getSample (ch, i))
                    return false;
        return true;
    }

    int versionOf (const juce::ValueTree& state)
    {
        return (int) state.getChildWithName (fxme::EmbeddedAudio::containerType)
                          .getChild (0)[fxme::EmbeddedAudio::versionProperty];
    }

    void testEmbedding()
    {
        std::printf ("EmbeddedAudio\n");
        using Embedded = fxme::EmbeddedAudio;

        const juce::TemporaryFile temp (".wav");
        const auto file = temp.getFile();
        juce::WavAudioFormat wav;
        auto decoded = [&]
        {
            std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (file.createInputStream().release(), true));
            return readAll (r.get());
        };

        Embedded::EmbedOptions compact;
        compact.compact = true;

        for (int bits : { 16, 24 })
        {
            std::printf ("  %d bits\n", bits);
            check (writeWav (file, makeAudio (0.9f), bits), "  test file written");
            const auto source = decoded();

            juce::ValueTree plain ("State"), small ("State");
            check (Embedded::embedFile (plain, "a", file) && versionOf (plain) == 1, "  without options: version 1");
            check (Embedded::embedFile (small, "a", file, compact) && versionOf (small) == 2, "  compact: version 2");

            const auto fromPlain = readAll (Embedded::createReader (plain, "a").get());
            const auto fromSmall = readAll (Embedded::createReader (small, "a").get());
            check (fromPlain.getNumSamples() == source.getNumSamples() && sameStart (fromPlain, source), "  version 1 is exact");
            check (fromSmall.getNumSamples() == source.getNumSamples() && sameStart (fromSmall, source), "  version 2 is exact");
            check (Embedded::getStoredSize (small, "a") > 0
                       && Embedded::getStoredSize (small, "a") < Embedded::getStoredSize (plain, "a"), "  and smaller");

            const auto xml = small.createXml();
            const auto again = juce::ValueTree::fromXml (xml->toString());
            check (sameStart (readAll (Embedded::createReader (again, "a").get()), source), "  through XML");
        }

        {
            check (writeWav (file, makeAudio (2.5f), 32), "float file written");
            const auto source = decoded();
            juce::ValueTree state ("State");
            check (Embedded::embedFile (state, "a", file, compact) && versionOf (state) == 1, "a float file stays float");
            const auto back = readAll (Embedded::createReader (state, "a").get());
            check (source.getMagnitude (0, source.getNumSamples()) > 1.5f && sameStart (back, source), "over full scale, exact");
        }

        {
            writeWav (file, makeAudio (0.9f), 24);
            const auto source = decoded();
            auto start = compact;
            start.maxSeconds = 0.5;
            juce::ValueTree state ("State");
            Embedded::embedFile (state, "a", file, start);
            const auto back = readAll (Embedded::createReader (state, "a").get());
            check (back.getNumSamples() == 24000 && sameStart (back, source), "maxSeconds keeps the start");

            state.getChild (0).getChild (0).setProperty (Embedded::versionProperty, 99, nullptr);
            check (Embedded::createReader (state, "a") == nullptr && ! Embedded::hasEmbedded (state, "a"), "a newer version is refused");
        }
    }

    //==========================================================================
    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::Point<float> down,
                            juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at, mods,
                 juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                 juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                 juce::MouseInputSource::defaultTiltY, &c, &c, now, down, now, clicks, at != down };
    }

    void testEditor()
    {
        std::printf ("WaveformMarkerEditor\n");
        const auto audio = makeAudio (0.9f);
        const int length = audio.getNumSamples();

        fxme::WaveformMarkerEditor editor;
        editor.setSize (642, 200);     // the plot: x from 42 to 634, 592 pixels
        editor.setBuffer (audio, rate);
        fxme::SliceMarkers markers (length);
        markers.setDetected ({ length / 4, length / 2 });
        editor.setSlices (markers);

        int changes = 0, clicked = -1;
        editor.onSlicesChanged = [&] (const fxme::SliceMarkers&) { ++changes; };
        editor.onMarkerClicked = [&] (int id) { clicked = id; };

        const juce::Point<float> quarter (42.0f + 148.0f, 80.0f), half (42.0f + 296.0f, 80.0f), late (42.0f + 444.0f, 80.0f);

        editor.mouseDown (mouse (editor, late, late));
        editor.mouseUp (mouse (editor, late, late));
        check (changes == 0 && clicked == -1, "a click on nothing does nothing");

        editor.mouseDoubleClick (mouse (editor, late, late, juce::ModifierKeys::leftButtonModifier, 2));
        check (changes == 1 && editor.getSlices().size() == 3
                   && std::abs (editor.getSlices()[2].sample - length * 3 / 4) < 200, "a double click adds a marker there");

        editor.mouseDown (mouse (editor, quarter, quarter));
        editor.mouseUp (mouse (editor, quarter, quarter));
        check (changes == 1 && clicked == length / 4, "a click on a marker reports it");

        const auto further = quarter.translated (74.0f, 0.0f);
        editor.mouseDown (mouse (editor, quarter, quarter));
        for (float x = 10.0f; x <= 74.0f; x += 8.0f)
            editor.mouseDrag (mouse (editor, quarter.translated (x, 0.0f), quarter));
        editor.mouseUp (mouse (editor, further, quarter));
        check (changes == 2 && std::abs (editor.getSlices()[0].sample - length * 3 / 8) < 200
                   && ! editor.getSlices()[0].automatic, "a drag moves it, reported once");

        editor.mouseDown (mouse (editor, half, half, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier
                                                                         | juce::ModifierKeys::altModifier)));
        editor.mouseUp (mouse (editor, half, half));
        check (changes == 3 && editor.getSlices().size() == 2 && editor.getSlices().indexOf (length / 2) < 0, "alt + click removes it");

        juce::MouseWheelDetails wheel {};
        wheel.deltaY = 0.5f;
        const double full = editor.getTimeWindowLength();
        editor.mouseWheelMove (mouse (editor, half, half, {}), wheel);
        const double middle = editor.getTimeWindowStart() + 0.5 * editor.getTimeWindowLength();
        check (editor.getTimeWindowLength() < 0.5 * full && std::abs (middle - 1.0) < 0.01, "the wheel zooms around the mouse");

        // Drawn once, to exercise paint().
        juce::Image image (juce::Image::ARGB, editor.getWidth(), editor.getHeight(), true);
        juce::Graphics g (image);
        editor.setPlayheads ({ length * 0.5 });
        editor.paint (g);
        check (changes == 3, "and nothing else was reported");
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    testEmbedding();
    testEditor();
    std::printf ("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
