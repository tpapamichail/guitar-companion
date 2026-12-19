#pragma once

#include "gc/support/Uuid.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <cmath>
#include <memory>
#include <sqlite3.h>
#include <string>
#include <vector>

namespace gc::test
{
/** A fresh temporary directory, removed (recursively) when this goes out of scope. */
class TempDir
{
public:
    TempDir()
        : directory (juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("gc-tests-" + juce::String (Uuid::random().upperString())))
    {
        directory.createDirectory();
    }
    ~TempDir() { directory.deleteRecursively(); }
    TempDir (const TempDir&) = delete;
    TempDir& operator= (const TempDir&) = delete;

    const juce::File& file() const { return directory; }
    juce::File child (const juce::String& path) const { return directory.getChildFile (path); }

private:
    juce::File directory;
};

/** Writes a one-second stereo 440 Hz sine as a float WAV (TestSupport.swift `writeTone`). */
inline void writeTone (const juce::File& file, double seconds = 1, double sampleRate = 44100)
{
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    const auto frames = static_cast<int> (seconds * sampleRate);
    juce::AudioBuffer<float> buffer (2, frames);
    for (int i = 0; i < frames; ++i)
    {
        const auto sample = 0.5f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * static_cast<float> (i)
                                             / static_cast<float> (sampleRate));
        buffer.setSample (0, i, sample);
        buffer.setSample (1, i, sample);
    }
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                      .withSampleRate (sampleRate)
                                                      .withNumChannels (2)
                                                      .withBitsPerSample (32)
                                                      .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (buffer, 0, frames))
        throw std::runtime_error ("cannot write tone");
}

/** A raw SQLite connection for checking what is actually stored. */
class RawDatabase
{
public:
    explicit RawDatabase (const juce::File& file)
    {
        if (sqlite3_open_v2 (file.getFullPathName().toRawUTF8(), &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK)
            throw std::runtime_error ("cannot open " + file.getFullPathName().toStdString());
    }
    ~RawDatabase() { sqlite3_close (db); }
    RawDatabase (const RawDatabase&) = delete;
    RawDatabase& operator= (const RawDatabase&) = delete;

    void exec (const std::string& sql)
    {
        if (sqlite3_exec (db, sql.c_str(), nullptr, nullptr, nullptr) != SQLITE_OK)
            throw std::runtime_error (sqlite3_errmsg (db));
    }

    /** Every row of `sql`, each column as text ("NULL" for SQL NULL). */
    std::vector<std::vector<std::string>> rows (const std::string& sql)
    {
        sqlite3_stmt* statement = nullptr;
        if (sqlite3_prepare_v2 (db, sql.c_str(), -1, &statement, nullptr) != SQLITE_OK)
            throw std::runtime_error (sqlite3_errmsg (db));
        std::vector<std::vector<std::string>> result;
        while (sqlite3_step (statement) == SQLITE_ROW)
        {
            std::vector<std::string> row;
            for (int column = 0; column < sqlite3_column_count (statement); ++column)
            {
                const auto* text = sqlite3_column_text (statement, column);
                row.push_back (text == nullptr ? "NULL"
                                               : std::string (reinterpret_cast<const char*> (text),
                                                              static_cast<std::size_t> (sqlite3_column_bytes (statement, column))));
            }
            result.push_back (std::move (row));
        }
        sqlite3_finalize (statement);
        return result;
    }

    double real (const std::string& sql)
    {
        sqlite3_stmt* statement = nullptr;
        sqlite3_prepare_v2 (db, sql.c_str(), -1, &statement, nullptr);
        const auto value = sqlite3_step (statement) == SQLITE_ROW ? sqlite3_column_double (statement, 0) : NAN;
        sqlite3_finalize (statement);
        return value;
    }

    sqlite3* handle() const { return db; }

private:
    sqlite3* db = nullptr;
};
} // namespace gc::test
