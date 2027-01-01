#include "RegionalRhythmIntelligence.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>

namespace mbp::office
{
namespace
{
juce::var readJson(const juce::File& file)
{
    return juce::JSON::parse(file.loadFileAsString());
}
double clamp01(double x) { return juce::jlimit(0.0, 1.0, x); }
}

bool TablaBolLearningModel::extractFeatures(const juce::File& file, FeatureVector& out, juce::String& error)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (!reader || reader->lengthInSamples < 64 || reader->sampleRate <= 0.0)
    { error = "Unsupported or too-short audio recording: " + file.getFileName(); return false; }

    const int count = (int) juce::jmin<int64>(reader->lengthInSamples, 262144);
    juce::AudioBuffer<float> audio(1, count);
    if (!reader->read(&audio, 0, count, 0, true, true))
    { error = "Could not decode labelled recording: " + file.getFileName(); return false; }

    const auto* x = audio.getReadPointer(0);
    double energy = 0.0, peak = 0.0, diffEnergy = 0.0, zcr = 0.0;
    double attackEnergy = 0.0, tailEnergy = 0.0;
    for (int i = 0; i < count; ++i)
    {
        const double v = std::isfinite(x[i]) ? x[i] : 0.0;
        energy += v * v; peak = juce::jmax(peak, std::abs(v));
        if (i > 0)
        {
            const double d = v - x[i - 1]; diffEnergy += d * d;
            if ((v >= 0.0) != (x[i - 1] >= 0.0)) zcr += 1.0;
        }
        if (i < count / 8) attackEnergy += v * v;
        if (i >= count * 7 / 8) tailEnergy += v * v;
    }
    const double rms = std::sqrt(energy / count);
    const double diff = std::sqrt(diffEnergy / juce::jmax(1, count - 1));
    const double attack = std::sqrt(attackEnergy / juce::jmax(1, count / 8));
    const double tail = std::sqrt(tailEnergy / juce::jmax(1, count / 8));

    // Spectral descriptors are deliberately compact and normalized. They are
    // useful for template learning, not a substitute for a validated neural model.
    constexpr int fftSize = 2048;
    const int offset = juce::jmax(0, (count - fftSize) / 2);
    std::array<float, fftSize * 2> fftData {};
    const int n = juce::jmin(count, fftSize);
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * i / juce::jmax(1, n - 1));
        fftData[(size_t) i] = (float) (x[offset + i] * w);
    }
    juce::dsp::FFT fft(11);
    fft.performFrequencyOnlyForwardTransform(fftData.data());
    double spectralSum = 0.0, weighted = 0.0, highBand = 0.0;
    for (int bin = 1; bin < fftSize / 2; ++bin)
    {
        const double m = fftData[(size_t) bin];
        spectralSum += m; weighted += bin * m;
        if (bin > fftSize / 8) highBand += m;
    }
    out = { rms, peak, diff / (rms + 1.0e-9), zcr / juce::jmax(1, count - 1),
            (attack + 1.0e-9) / (tail + 1.0e-9),
            spectralSum > 1.0e-9 ? (weighted / spectralSum) / (fftSize / 2.0) : 0.0 };
    out[2] = juce::jlimit(0.0, 8.0, out[2]) / 8.0;
    out[3] = clamp01(out[3]);
    out[4] = juce::jlimit(0.0, 8.0, out[4]) / 8.0;
    out[5] = clamp01(out[5]);
    return true;
}

bool TablaBolLearningModel::trainFromLabelledManifest(const juce::File& manifest, juce::String& report)
{
    const auto parsed = readJson(manifest);
    auto* root = parsed.getDynamicObject();
    auto* rows = root != nullptr ? root->getProperty("samples").getArray() : nullptr;
    if (rows == nullptr || rows->size() < 2 || rows->size() > 4096)
    { report = "Manifest needs 2–4096 labelled audio samples. Expected { samples: [{ file, bol }, ...] }."; return false; }

    std::map<juce::String, std::vector<FeatureVector>> grouped;
    for (const auto& row : *rows)
    {
        auto* item = row.getDynamicObject();
        if (item == nullptr) { report = "Invalid sample row."; return false; }
        const auto label = item->getProperty("bol").toString().trim();
        auto file = juce::File(item->getProperty("file").toString());
        if (label.isEmpty() || label.length() > 64 || !file.existsAsFile())
        { report = "Each sample needs a 1–64 character bol label and an existing audio file."; return false; }
        if (grouped.size() >= 128 && grouped.find(label) == grouped.end())
        { report = "A bol model is limited to 128 distinct labels."; return false; }
        FeatureVector features {};
        if (!extractFeatures(file, features, report)) return false;
        grouped[label].push_back(features);
    }
    if (grouped.size() < 2)
    { report = "At least two distinct bol labels are required."; return false; }

    centroids.clear(); sampleCounts.clear();
    for (const auto& group : grouped)
    {
        FeatureVector mean {};
        for (const auto& sample : group.second)
            for (size_t i = 0; i < mean.size(); ++i) mean[i] += sample[i];
        for (auto& value : mean) value /= (double) group.second.size();
        centroids[group.first] = mean;
        sampleCounts[group.first] = (int) group.second.size();
    }
    report = "Trained a local template classifier from " + juce::String(rows->size())
        + " labelled recordings across " + juce::String((int) centroids.size())
        + " bol labels. Validate with held-out recordings before relying on predictions.";
    return true;
}

bool TablaBolLearningModel::save(const juce::File& file, juce::String& report) const
{
    if (centroids.empty() || centroids.size() > 128)
    { report = "No trained bol model to save, or label count exceeds 128."; return false; }
    for (const auto& entry : centroids)
    {
        if (entry.first.trim().isEmpty() || entry.first.length() > 64
            || sampleCounts.find(entry.first) == sampleCounts.end()
            || sampleCounts.at(entry.first) < 1)
        { report = "Model contains an invalid label or sample count."; return false; }
        for (size_t i = 0; i < entry.second.size(); ++i)
        {
            const double value = entry.second[i];
            if (!std::isfinite(value) || value < 0.0
                || (i >= 2 && value > 1.0) || (i < 2 && value > 1.0e6))
            { report = "Model contains an out-of-range feature value."; return false; }
        }
    }
    auto* root = new juce::DynamicObject();
    root->setProperty("format", "mbp-tabla-bol-centroid-model");
    root->setProperty("version", 1);
    root->setProperty("method", "normalized-six-feature-nearest-centroid");
    juce::Array<juce::var> labels;
    for (const auto& entry : centroids)
    {
        auto* row = new juce::DynamicObject();
        row->setProperty("bol", entry.first);
        row->setProperty("samples", sampleCounts.at(entry.first));
        juce::Array<juce::var> values;
        for (const auto v : entry.second) values.add(v);
        row->setProperty("centroid", values);
        labels.add(juce::var(row));
    }
    root->setProperty("labels", labels);
    if (!file.replaceWithText(juce::JSON::toString(juce::var(root), true)))
    { report = "Could not write trained model."; return false; }
    report = "Saved local bol model: " + file.getFullPathName(); return true;
}

bool TablaBolLearningModel::load(const juce::File& file, juce::String& report)
{
    const auto parsed = readJson(file);
    auto* root = parsed.getDynamicObject();
    auto* rows = root != nullptr ? root->getProperty("labels").getArray() : nullptr;
    if (root == nullptr || root->getProperty("format").toString() != "mbp-tabla-bol-centroid-model"
        || (int) root->getProperty("version") != 1 || rows == nullptr
        || rows->isEmpty() || rows->size() > 128)
    { report = "Invalid or unsupported bol model (maximum 128 labels)."; return false; }
    std::map<juce::String, FeatureVector> next;
    std::map<juce::String, int> counts;
    for (const auto& row : *rows)
    {
        auto* item = row.getDynamicObject();
        auto* values = item != nullptr ? item->getProperty("centroid").getArray() : nullptr;
        const auto label = item != nullptr ? item->getProperty("bol").toString().trim() : juce::String();
        const int sampleCount = item != nullptr ? (int) item->getProperty("samples") : 0;
        if (label.isEmpty() || label.length() > 64 || values == nullptr || values->size() != 6
            || sampleCount < 1 || sampleCount > 1000000 || next.find(label) != next.end())
        { report = "Malformed, duplicate or out-of-range model label/sample count."; return false; }
        FeatureVector f {};
        for (int i = 0; i < 6; ++i)
        {
            f[(size_t) i] = (double) values->getReference(i);
            if (!std::isfinite(f[(size_t) i]) || f[(size_t) i] < 0.0
                || (i >= 2 && f[(size_t) i] > 1.0)
                || (i < 2 && f[(size_t) i] > 1.0e6))
            { report = "Out-of-range or non-finite model feature."; return false; }
        }
        next[label] = f; counts[label] = sampleCount;
    }
    centroids.swap(next); sampleCounts.swap(counts);
    report = "Loaded " + juce::String((int) centroids.size()) + " bol labels."; return true;
}

TablaBolPrediction TablaBolLearningModel::classify(const juce::File& file) const
{
    TablaBolPrediction result;
    if (centroids.size() < 2) { result.status = "untrained: import labelled recordings first"; return result; }
    FeatureVector features {};
    juce::String error;
    if (!extractFeatures(file, features, error)) { result.status = error; return result; }
    std::vector<std::pair<double, juce::String>> distances;
    for (const auto& entry : centroids)
    {
        double d = 0.0;
        for (size_t i = 0; i < features.size(); ++i)
        { const double delta = features[i] - entry.second[i]; d += delta * delta; }
        distances.emplace_back(std::sqrt(d / features.size()), entry.first);
    }
    std::sort(distances.begin(), distances.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    result.bol = distances.front().second;
    result.confidence = clamp01(1.0 - distances.front().first / 0.75);
    result.margin = distances.size() > 1 ? clamp01((distances[1].first - distances[0].first) / 0.5) : 0.0;
    result.accepted = result.confidence >= 0.55 && result.margin >= 0.12;
    result.status = result.accepted ? "tentative template prediction; verify against a held-out recording"
                                    : "low-confidence/ambiguous; no bol asserted";
    if (!result.accepted) result.bol.clear();
    return result;
}

bool NamedTalaReferenceLibrary::importReferenceFile(const juce::File& file, juce::String& report)
{
    const auto parsed = readJson(file);
    auto* root = parsed.getDynamicObject();
    auto* rows = root != nullptr ? root->getProperty("talas").getArray() : nullptr;
    if (root == nullptr || root->getProperty("format").toString() != "mbp-named-tala-reference-library"
        || (int) root->getProperty("version") != 1 || rows == nullptr
        || rows->isEmpty() || rows->size() > 128)
    { report = "Expected a version-1 tala library containing 1–128 references."; return false; }

    std::vector<Reference> next;
    for (const auto& row : *rows)
    {
        auto* item = row.getDynamicObject();
        auto* vibhags = item != nullptr ? item->getProperty("vibhagLengths").getArray() : nullptr;
        auto* accents = item != nullptr ? item->getProperty("accentWeights").getArray() : nullptr;
        Reference ref;
        if (item == nullptr || vibhags == nullptr || accents == nullptr)
        { report = "Each tala requires name, beatCount, vibhagLengths, accentWeights and source."; return false; }
        ref.name = item->getProperty("name").toString().trim();
        ref.source = item->getProperty("source").toString().trim();
        ref.beats = (int) item->getProperty("beatCount");
        if (ref.name.isEmpty() || ref.name.length() > 96 || ref.source.isEmpty()
            || ref.source.length() > 2048 || ref.beats < 3 || ref.beats > 32
            || vibhags->isEmpty() || vibhags->size() > 32 || accents->size() != ref.beats)
        { report = "Tala reference is missing provenance or has invalid beat/profile dimensions."; return false; }
        for (const auto& existing : next)
            if (existing.name.compareIgnoreCase(ref.name) == 0)
            { report = "Duplicate tala reference name: " + ref.name; return false; }
        int sum = 0;
        for (const auto& v : *vibhags) { const int n = (int) v; if (n < 1 || n > ref.beats) { report = "Invalid vibhag length."; return false; } sum += n; ref.vibhagLengths.add(n); }
        if (sum != ref.beats) { report = "Vibhag lengths must sum to the tala beat count."; return false; }
        for (const auto& a : *accents) { const double n = (double) a; if (!std::isfinite(n) || n < 0.0 || n > 1.0) { report = "Accent weights must be between 0 and 1."; return false; } ref.accentWeights.add(n); }
        next.push_back(ref);
    }
    references.swap(next);
    report = "Imported " + juce::String((int) references.size())
        + " named-tala reference profiles. Source strings are recorded but not independently authenticated; matches are not certification.";
    return true;
}

NamedTalaMatch NamedTalaReferenceLibrary::match(const juce::Array<double>& profile) const
{
    NamedTalaMatch best;
    if (references.empty() || profile.size() < 3 || profile.size() > 32)
    {
        best.status = "invalid accent profile dimensions";
        return best;
    }
    for (const auto value : profile)
        if (!std::isfinite(value) || value < 0.0 || value > 1.0)
        {
            best.status = "invalid accent profile: values must be finite and normalized to 0..1";
            return best;
        }
    for (const auto& ref : references)
    {
        if (profile.size() != ref.beats) continue;
        double bestError = 1.0e9;
        for (int shift = 0; shift < ref.beats; ++shift)
        {
            double error = 0.0;
            for (int i = 0; i < ref.beats; ++i)
                error += std::abs(profile[i] - ref.accentWeights[(i + shift) % ref.beats]);
            bestError = juce::jmin(bestError, error / ref.beats);
        }
        const double confidence = clamp01(1.0 - bestError);
        if (confidence > best.confidence)
        {
            best.talaName = ref.name; best.beatCount = ref.beats;
            best.source = ref.source; best.confidence = confidence;
        }
    }
    best.matched = best.talaName.isNotEmpty() && best.confidence >= 0.80;
    best.status = best.matched ? "reference-profile similarity only; not certified tala recognition"
                               : "no sufficiently close named-tala reference match";
    if (!best.matched) best.talaName.clear();
    return best;
}
}
