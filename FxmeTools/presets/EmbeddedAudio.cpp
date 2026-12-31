/*
  ==============================================================================

    EmbeddedAudio.cpp

    Author: Olivier Doaré, github.com/odoare
    Dual-licensed, mirroring the JUCE framework it depends on: under the GNU
    AGPL Version 3.0, or under commercial terms available from the author.
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ==============================================================================
*/

#include "EmbeddedAudio.h"

namespace fxme
{

const juce::Identifier EmbeddedAudio::containerType   ("EmbeddedAudio");
const juce::Identifier EmbeddedAudio::entryType       ("Audio");
const juce::Identifier EmbeddedAudio::slotProperty    ("slot");
const juce::Identifier EmbeddedAudio::nameProperty    ("name");
const juce::Identifier EmbeddedAudio::dataProperty    ("data");
const juce::Identifier EmbeddedAudio::versionProperty ("version");

juce::ValueTree EmbeddedAudio::findEntry (const juce::ValueTree& state, const juce::String& slotId)
{
    auto container = state.getChildWithName (containerType);
    if (container.isValid())
        for (const auto& child : container)
            if (child.hasType (entryType) && child[slotProperty].toString() == slotId)
                return child;
    return {};
}

namespace
{
    /** The depth at which FLAC keeps `reader`'s first `numSamples` samples,
        0 if it cannot. */
    int flacBitsFor (juce::AudioFormatReader& reader, juce::int64 numSamples)
    {
        if (! reader.usesFloatingPointData)
            return reader.bitsPerSample <= 16 ? 16 : (reader.bitsPerSample <= 24 ? 24 : 0);

        // A float file keeps its floats.
        const auto format = reader.getFormatName();
        if (format.startsWithIgnoreCase ("WAV") || format.startsWithIgnoreCase ("AIFF"))
            return 0;

        // A decoded MP3 or Ogg: 24 bits are more than it holds, unless it
        // goes over full scale, which integers would clip.
        std::vector<juce::Range<float>> levels ((size_t) reader.numChannels);
        reader.readMaxLevels (0, numSamples, levels.data(), (int) reader.numChannels);
        for (const auto& l : levels)
            if (l.getStart() <= -1.0f || l.getEnd() >= 1.0f)
                return 0;
        return 24;
    }

    /** The start of `reader` in `format`; empty on failure. */
    juce::MemoryBlock encodeAudio (juce::AudioFormat& format, juce::AudioFormatReader& reader,
                                   juce::int64 numSamples, const juce::AudioFormatWriterOptions& options)
    {
        juce::MemoryBlock bytes;
        {
            // createWriterFor() binds the stream by reference and moves ownership
            // out only on success, hence unique_ptr<OutputStream> rather than to
            // the concrete type.
            std::unique_ptr<juce::OutputStream> stream
                = std::make_unique<juce::MemoryOutputStream> (bytes, false);
            auto writer = format.createWriterFor (stream, options);
            if (writer == nullptr || ! writer->writeFromAudioReader (reader, 0, numSamples))
                return {};
            // The writer's destructor finalises the header.
        }
        return bytes;
    }
}

bool EmbeddedAudio::embedFile (juce::ValueTree state,
                               const juce::String& slotId,
                               const juce::File& sourceFile)
{
    return embedFile (state, slotId, sourceFile, EmbedOptions {});
}

bool EmbeddedAudio::embedFile (juce::ValueTree state,
                               const juce::String& slotId,
                               const juce::File& sourceFile,
                               const EmbedOptions& options)
{
    juce::AudioFormatManager formatManager;
    formatManager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (sourceFile));

    if (reader == nullptr || reader->lengthInSamples <= 0
        || reader->numChannels < 1 || reader->numChannels > 8)   // sanity, not a format limit
        return false;

    auto numSamples = reader->lengthInSamples;
    if (options.maxSeconds > 0.0)
        numSamples = juce::jlimit ((juce::int64) 1, numSamples,
                                   (juce::int64) std::llround (options.maxSeconds * reader->sampleRate));

    const auto writerOptions = juce::AudioFormatWriterOptions{}
                                   .withSampleRate  (reader->sampleRate)
                                   .withNumChannels ((int) reader->numChannels);

    juce::MemoryBlock packed;
    int version = floatFormatVersion;

    if (options.compact)
        if (const int bits = flacBitsFor (*reader, numSamples); bits > 0)
        {
            juce::FlacAudioFormat flac;
            packed = encodeAudio (flac, *reader, numSamples,
                                  writerOptions.withBitsPerSample (bits).withQualityOptionIndex (5));
            if (! packed.isEmpty())
                version = flacFormatVersion;
            // Refused (an odd sample rate, say): as float, below.
        }

    if (version == floatFormatVersion)
    {
        // 32-bit float WAV in memory. Impulse responses legitimately peak above
        // digital full scale (a minimum-phase correction filter concentrates its
        // energy in its first samples and routinely does), and no integer format
        // can hold that: the earlier FLAC storage clamped those samples and handed
        // back a different filter. Float32 round-trips them exactly, and is also
        // exact for 16- and 24-bit sources, whose values all fit a float mantissa.
        juce::WavAudioFormat wav;
        const auto wavBytes = encodeAudio (wav, *reader, numSamples, writerOptions.withBitsPerSample (32));
        if (wavBytes.isEmpty())
            return false;

        // Deflate. Float PCM compresses poorly (a few percent on a typical
        // impulse response, against roughly 60% for FLAC on the same data), which
        // is the price of a container that can represent the samples at all.
        juce::MemoryOutputStream packedStream (packed, false);
        {
            juce::GZIPCompressorOutputStream deflate (packedStream, 9);
            if (! deflate.write (wavBytes.getData(), wavBytes.getSize()))
                return false;
        }   // deflate's destructor finishes the zlib stream
    }       // packedStream's destructor trims `packed` to what was written

    auto container = state.getOrCreateChildWithName (containerType, nullptr);
    auto entry = findEntry (state, slotId);
    if (! entry.isValid())
    {
        entry = juce::ValueTree (entryType);
        entry.setProperty (slotProperty, slotId, nullptr);
        container.appendChild (entry, nullptr);
    }

    entry.setProperty (versionProperty, version, nullptr);
    entry.setProperty (nameProperty, sourceFile.getFileName(), nullptr);
    entry.setProperty (dataProperty,
                       juce::Base64::toBase64 (packed.getData(), packed.getSize()),
                       nullptr);
    return true;
}

std::unique_ptr<juce::AudioFormatReader> EmbeddedAudio::createReader (const juce::ValueTree& state,
                                                                      const juce::String& slotId)
{
    const auto entry = findEntry (state, slotId);
    if (! entry.isValid())
        return nullptr;

    const int version = (int) entry[versionProperty];
    if (version > currentFormatVersion)
        return nullptr;             // written by a newer build than this one

    juce::MemoryOutputStream decoded;
    if (! juce::Base64::convertFromBase64 (decoded, entry[dataProperty].toString())
        || decoded.getDataSize() == 0)
        return nullptr;

    // Version 0 is the original format, raw FLAC with no version attribute at
    // all. Presets and sessions of every plugin that shipped before the change
    // hold it, including factory presets compiled into binary data, so it stays
    // readable. Its over-full-scale samples were clamped when they were stored
    // and cannot be recovered here; re-embedding the source file repairs that.
    // Version 2 is FLAC again, written only where it is exact.
    if (version == 0 || version == flacFormatVersion)
    {
        juce::FlacAudioFormat flac;
        return std::unique_ptr<juce::AudioFormatReader> (
            flac.createReaderFor (new juce::MemoryInputStream (decoded.getMemoryBlock(), true),
                                  true));
    }

    juce::MemoryBlock wavBytes;
    {
        // Straight over the decoded bytes, which live until the end of this
        // function. (getMemoryBlock() returns a copy by value: a stream built
        // on it without keeping a copy pointed at a destroyed temporary, and
        // large payloads failed to inflate, or inflated garbage.)
        juce::MemoryInputStream packed (decoded.getData(), decoded.getDataSize(), false);
        juce::GZIPDecompressorInputStream inflate (&packed, false);
        juce::MemoryOutputStream out (wavBytes, false);
        if (out.writeFromInputStream (inflate, -1) <= 0)
            return nullptr;
    }   // out's destructor trims wavBytes to what was inflated

    juce::WavAudioFormat wav;
    return std::unique_ptr<juce::AudioFormatReader> (
        wav.createReaderFor (new juce::MemoryInputStream (wavBytes, true), true));
}

bool EmbeddedAudio::hasEmbedded (const juce::ValueTree& state, const juce::String& slotId)
{
    const auto entry = findEntry (state, slotId);
    return entry.isValid()
        && (int) entry[versionProperty] <= currentFormatVersion
        && entry[dataProperty].toString().isNotEmpty();
}

juce::String EmbeddedAudio::getEmbeddedName (const juce::ValueTree& state, const juce::String& slotId)
{
    return findEntry (state, slotId)[nameProperty].toString();
}

int EmbeddedAudio::getStoredSize (const juce::ValueTree& state, const juce::String& slotId)
{
    return findEntry (state, slotId)[dataProperty].toString().length();
}

void EmbeddedAudio::removeEmbedded (juce::ValueTree state, const juce::String& slotId)
{
    auto entry = findEntry (state, slotId);
    if (entry.isValid())
        entry.getParent().removeChild (entry, nullptr);
}

} // namespace fxme
