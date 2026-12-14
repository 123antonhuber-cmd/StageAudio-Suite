#include "ClickBeatAnalyzer.h"
#include "SongLoader.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace stage
{

namespace
{

constexpr double kPi = 3.14159265358979323846;

struct BiquadHp
{
    double b0 { 1.0 }, b1 { 0.0 }, b2 { 0.0 }, a1 { 0.0 }, a2 { 0.0 };
    double z1 { 0.0 }, z2 { 0.0 };

    void configure(double sampleRate, double cutoffHz, double q = 0.70710678) noexcept
    {
        const double sr = std::max(8000.0, sampleRate);
        const double fc = juce::jlimit(20.0, sr * 0.45, cutoffHz);
        const double w0 = 2.0 * kPi * fc / sr;
        const double cosW = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        b0 = ((1.0 + cosW) * 0.5) / a0;
        b1 = (-(1.0 + cosW)) / a0;
        b2 = ((1.0 + cosW) * 0.5) / a0;
        a1 = (-2.0 * cosW) / a0;
        a2 = (1.0 - alpha) / a0;
        z1 = 0.0;
        z2 = 0.0;
    }

    float process(float x) noexcept
    {
        const double in = static_cast<double>(x);
        const double out = b0 * in + z1;
        z1 = b1 * in - a1 * out + z2;
        z2 = b2 * in - a2 * out;
        return static_cast<float>(out);
    }
};

struct EnvelopeData
{
    double hopSec { 0.002 };
    std::vector<float> peak750;
    std::vector<float> peak1600;
    std::vector<float> zcr;
    std::vector<float> percScore;
};

struct OnsetCandidate
{
    double timeSec { 0.0 };
    double strength { 0.0 };
    double ampScore { 0.0 };
    double hfRatio { 0.0 };
    double zcrScore { 0.0 };
};

std::vector<float> extractMonoCandidate(const juce::AudioBuffer<float>& buf, const juce::String& mode)
{
    const int n = buf.getNumSamples();
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    if (n <= 0 || buf.getNumChannels() <= 0)
        return out;

    const float* ch0 = buf.getReadPointer(0);
    const float* ch1 = (buf.getNumChannels() > 1) ? buf.getReadPointer(1) : nullptr;

    if (mode.equalsIgnoreCase("left") || ch1 == nullptr)
    {
        std::copy_n(ch0, static_cast<size_t>(n), out.data());
    }
    else if (mode.equalsIgnoreCase("right"))
    {
        std::copy_n(ch1, static_cast<size_t>(n), out.data());
    }
    else
    {
        for (int i = 0; i < n; ++i)
            out[static_cast<size_t>(i)] = 0.5f * (ch0[i] + ch1[i]);
    }
    return out;
}

EnvelopeData buildEnvelopes(const std::vector<float>& mono, double sampleRate)
{
    EnvelopeData ed;
    const int hopSamples = std::max(16, static_cast<int>(std::llround(sampleRate * 0.002)));
    ed.hopSec = static_cast<double>(hopSamples) / sampleRate;

    const size_t numFrames = mono.size() / static_cast<size_t>(hopSamples);
    if (numFrames < 8)
        return ed;

    ed.peak750.resize(numFrames, 0.0f);
    ed.peak1600.resize(numFrames, 0.0f);
    ed.zcr.resize(numFrames, 0.0f);
    ed.percScore.resize(numFrames, 0.0f);

    BiquadHp hp750;
    hp750.configure(sampleRate, 750.0);
    BiquadHp hp1600;
    hp1600.configure(sampleRate, 1600.0);

    for (size_t f = 0; f < numFrames; ++f)
    {
        const size_t start = f * static_cast<size_t>(hopSamples);
        float p750 = 0.0f;
        float p1600 = 0.0f;
        float prevY = 0.0f;
        int crossings = 0;

        for (int s = 0; s < hopSamples; ++s)
        {
            const float x = mono[start + static_cast<size_t>(s)];
            const float y750 = hp750.process(x);
            const float y1600 = hp1600.process(x);
            p750 = std::max(p750, std::abs(y750));
            p1600 = std::max(p1600, std::abs(y1600));
            if (s > 0 && ((prevY >= 0.0f && y750 < 0.0f) || (prevY < 0.0f && y750 >= 0.0f)))
                ++crossings;
            prevY = y750;
        }
        ed.peak750[f] = p750;
        ed.peak1600[f] = p1600;
        ed.zcr[f] = static_cast<float>(crossings) / static_cast<float>(hopSamples);
    }

    // Perkusssions-Score: hoher Spitzenwert in [f..f+6] (0..12ms) verglichen mit Vorher und Abklingen [f+18..f+42] (36..84ms)
    for (size_t f = 0; f < numFrames; ++f)
    {
        const float prevEnv = (f > 0) ? ed.peak750[f - 1] : 0.0f;
        const float rise = std::max(0.0f, ed.peak750[f] - prevEnv * 0.85f);
        if (rise <= 1.0e-5f)
            continue;

        const size_t atkEnd = std::min(numFrames, f + 7u);
        float atkPeak = ed.peak750[f];
        for (size_t k = f; k < atkEnd; ++k)
            atkPeak = std::max(atkPeak, ed.peak750[k]);

        const size_t tailStart = std::min(numFrames, f + 18u);
        const size_t tailEnd = std::min(numFrames, f + 42u);
        float tailMean = 0.0f;
        if (tailEnd > tailStart)
        {
            for (size_t k = tailStart; k < tailEnd; ++k)
                tailMean += ed.peak750[k];
            tailMean /= static_cast<float>(tailEnd - tailStart);
        }

        const float decayRatio = atkPeak / (tailMean + 0.015f * atkPeak + 1.0e-5f);
        // Echter Click fällt schnell ab (decayRatio >= 2.2); Sprach-Cues halten Pegel länger (~1.0..1.7)
        const float impulsiveness = juce::jlimit(0.15f, 4.0f, decayRatio * 0.45f);
        ed.percScore[f] = rise * impulsiveness;
    }

    return ed;
}

double evaluateChannelClickiness(const EnvelopeData& ed)
{
    if (ed.percScore.size() < 20)
        return 0.0;

    std::vector<float> tmp = ed.peak750;
    std::nth_element(tmp.begin(), tmp.begin() + tmp.size() / 2, tmp.end());
    const float med = std::max(1.0e-5f, tmp[tmp.size() / 2]);

    double scoreSum = 0.0;
    const size_t minGap = static_cast<size_t>(std::max(1, static_cast<int>(0.22 / ed.hopSec)));
    size_t lastIdx = 0;
    bool hasLast = false;

    std::vector<float> peaksSorted = ed.percScore;
    std::sort(peaksSorted.begin(), peaksSorted.end(), std::greater<float>());
    const float refFloor = std::max(med * 2.5f, peaksSorted[std::min<size_t>(8u, peaksSorted.size() - 1u)] * 0.25f);

    for (size_t f = 1; f + 1 < ed.percScore.size(); ++f)
    {
        if (ed.percScore[f] > refFloor
            && ed.percScore[f] >= ed.percScore[f - 1]
            && ed.percScore[f] >= ed.percScore[f + 1])
        {
            if (!hasLast || f - lastIdx >= minGap)
            {
                scoreSum += static_cast<double>(ed.percScore[f]);
                lastIdx = f;
                hasLast = true;
            }
        }
    }
    return scoreSum;
}

std::vector<OnsetCandidate> detectOnsetCandidates(const EnvelopeData& ed)
{
    std::vector<OnsetCandidate> cands;
    const size_t N = ed.percScore.size();
    if (N < 32)
        return cands;

    float globalMax = 0.0f;
    for (float v : ed.percScore)
        globalMax = std::max(globalMax, v);
    if (globalMax <= 1.0e-5f)
        return cands;

    const size_t winHalf = static_cast<size_t>(std::max(25, static_cast<int>(1.5 / ed.hopSec)));
    const size_t refractory = static_cast<size_t>(std::max(10, static_cast<int>(0.22 / ed.hopSec)));

    // Schnelle Präfixsumme über ed.percScore für lokale Mittelwert-Schwelle
    std::vector<double> prefix(N + 1, 0.0);
    for (size_t i = 0; i < N; ++i)
        prefix[i + 1] = prefix[i] + static_cast<double>(ed.percScore[i]);

    const float absFloor = globalMax * 0.075f;
    size_t lastPicked = 0;
    bool hasPicked = false;

    for (size_t f = 0; f + 2 < N; ++f)
    {
        const float val = ed.percScore[f];
        if (val < absFloor)
            continue;
        const float leftVal = (f > 0) ? ed.percScore[f - 1] : 0.0f;
        if (val < leftVal || val < ed.percScore[f + 1])
            continue;

        const size_t w0 = (f > winHalf) ? (f - winHalf) : 0u;
        const size_t w1 = std::min(N, f + winHalf + 1u);
        const double localMean = (prefix[w1] - prefix[w0]) / static_cast<double>(w1 - w0);
        const double localThresh = std::max(static_cast<double>(absFloor), localMean * 3.1);

        if (static_cast<double>(val) < localThresh)
            continue;

        if (hasPicked && f - lastPicked < refractory)
        {
            if (!cands.empty() && static_cast<double>(val) > cands.back().strength)
            {
                // Stärkeren unmittelbaren Nachbar-Peak bevorzugen (nur bei < 40 ms Abstand)
                if (f - lastPicked < static_cast<size_t>(0.045 / ed.hopSec))
                    cands.pop_back();
                else
                    continue;
            }
            else
            {
                continue;
            }
        }

        // Rückwärts auf exakten Attack-Start verfeinern (erster Frame >= 25 % der Spitze innerhalb 10 ms)
        const size_t atkSearchStart = (f > 5u) ? (f - 5u) : 0u;
        const float atkPeak = *std::max_element(ed.peak750.begin() + static_cast<ptrdiff_t>(atkSearchStart),
                                                ed.peak750.begin() + static_cast<ptrdiff_t>(std::min(N, f + 4u)));
        size_t onsetFrame = f;
        for (size_t b = atkSearchStart; b <= f; ++b)
        {
            if (ed.peak750[b] >= atkPeak * 0.28f)
            {
                onsetFrame = b;
                break;
            }
        }

        const size_t featEnd = std::min(N, onsetFrame + 8u);
        float max750 = 0.0f;
        float max1600 = 0.0f;
        float maxZcr = 0.0f;
        for (size_t k = onsetFrame; k < featEnd; ++k)
        {
            max750 = std::max(max750, ed.peak750[k]);
            max1600 = std::max(max1600, ed.peak1600[k]);
            maxZcr = std::max(maxZcr, ed.zcr[k]);
        }

        OnsetCandidate oc;
        oc.timeSec = static_cast<double>(onsetFrame) * ed.hopSec;
        oc.strength = static_cast<double>(val);
        oc.ampScore = static_cast<double>(max750);
        oc.hfRatio = static_cast<double>(max1600) / (static_cast<double>(max750) + 1.0e-5);
        oc.zcrScore = static_cast<double>(maxZcr);
        cands.push_back(oc);

        lastPicked = f;
        hasPicked = true;
    }

    return cands;
}

double estimateGlobalPeriodSec(const std::vector<OnsetCandidate>& cands, double minBpm, double maxBpm)
{
    if (cands.size() < 2)
        return 0.5;

    const double minPeriod = 60.0 / std::max(minBpm, maxBpm);
    const double maxPeriod = 60.0 / std::min(minBpm, maxBpm);
    constexpr int kNumBins = 400; // 250..1250 ms in 2.5-ms-Schritten
    std::vector<double> hist(kNumBins, 0.0);

    auto addVote = [&](double periodSec, double weight)
    {
        if (periodSec < minPeriod || periodSec > maxPeriod)
            return;
        const double ms = periodSec * 1000.0;
        const int center = static_cast<int>(std::llround((ms - 250.0) / 2.5));
        for (int d = -2; d <= 2; ++d)
        {
            const int b = center + d;
            if (b >= 0 && b < kNumBins)
            {
                const double g = std::exp(-0.5 * (static_cast<double>(d * d) / 1.2));
                hist[static_cast<size_t>(b)] += weight * g;
            }
        }
    };

    // Dominanz direkter Nachbar-Abstände (komprimierte Gewichtung, damit Beat-1-Akzente 2-3-4 nicht überstimmen)
    std::vector<double> normWeights(cands.size(), 1.0);
    std::vector<double> sCopy;
    sCopy.reserve(cands.size());
    for (const auto& c : cands)
        sCopy.push_back(c.strength);
    std::nth_element(sCopy.begin(), sCopy.begin() + sCopy.size() / 2, sCopy.end());
    const double medStrength = std::max(1.0e-5, sCopy[sCopy.size() / 2]);
    for (size_t i = 0; i < cands.size(); ++i)
        normWeights[i] = std::min(1.5, std::sqrt(cands[i].strength / medStrength));

    for (size_t i = 0; i + 1 < cands.size(); ++i)
    {
        // Direkter Nachbar-Click (stärkstes Signal)
        const double dt1 = cands[i + 1].timeSec - cands[i].timeSec;
        const double w1 = normWeights[i] * normWeights[i + 1];
        if (dt1 >= minPeriod && dt1 <= maxPeriod)
            addVote(dt1, w1 * 1.4);
        else if (dt1 > maxPeriod && dt1 * 0.5 >= minPeriod && dt1 * 0.5 <= maxPeriod)
            addVote(dt1 * 0.5, w1 * 0.7);

        // Übernächster Click nur mit kleinem Gewicht falls ein einzelner Click fehlte
        if (i + 2 < cands.size())
        {
            const double dt2 = cands[i + 2].timeSec - cands[i].timeSec;
            if (dt2 >= minPeriod && dt2 <= maxPeriod)
                addVote(dt2, normWeights[i] * normWeights[i + 2] * 0.25);
        }
    }

    int bestBin = 0;
    for (int b = 1; b < kNumBins; ++b)
    {
        if (hist[static_cast<size_t>(b)] > hist[static_cast<size_t>(bestBin)])
            bestBin = b;
    }

    if (hist[static_cast<size_t>(bestBin)] <= 0.0)
        return 0.5;

    double estPeriod = (250.0 + static_cast<double>(bestBin) * 2.5) / 1000.0;

    // Oktav-Check: Falls estPeriod/2 im erlaubten Tempo-Bereich liegt und deutlich mehr echte Clicks abdeckt,
    // ist das halbe Intervall (doppelte BPM, z. B. 120 statt 60 BPM) der echte Puls.
    auto countGridHits = [&](double periodSec) -> double
    {
        if (periodSec < minPeriod || periodSec > maxPeriod)
            return -1.0;
        double hits = 0.0;
        for (size_t i = 0; i + 1 < cands.size(); ++i)
        {
            const double dt = cands[i + 1].timeSec - cands[i].timeSec;
            if (std::abs(dt - periodSec) <= periodSec * 0.09)
                hits += normWeights[i] * normWeights[i + 1];
        }
        return hits;
    };

    const double baseHits = countGridHits(estPeriod);
    if (estPeriod * 0.5 >= minPeriod)
    {
        const double halfHits = countGridHits(estPeriod * 0.5);
        if (halfHits > baseHits * 0.85 && halfHits > 0.0)
            estPeriod *= 0.5;
    }

    // Präziser Median rund um estPeriod (±6 %)
    std::vector<double> fine;
    for (size_t i = 0; i + 1 < cands.size(); ++i)
    {
        const double dt = cands[i + 1].timeSec - cands[i].timeSec;
        if (std::abs(dt - estPeriod) <= estPeriod * 0.06)
            fine.push_back(dt);
    }
    if (!fine.empty())
    {
        std::nth_element(fine.begin(), fine.begin() + fine.size() / 2, fine.end());
        return fine[fine.size() / 2];
    }
    return estPeriod;
}

int findBestAnchorCandidate(const std::vector<OnsetCandidate>& cands, double periodSec)
{
    int bestIdx = 0;
    double bestScore = -1.0;

    for (size_t i = 0; i < cands.size(); ++i)
    {
        double score = cands[i].strength;
        int matched = 0;
        for (int k = 1; k <= 6; ++k)
        {
            const double target = cands[i].timeSec + static_cast<double>(k) * periodSec;
            double bestLocal = 0.0;
            for (size_t j = i + 1; j < cands.size(); ++j)
            {
                const double err = cands[j].timeSec - target;
                if (err > periodSec * 0.14)
                    break;
                if (std::abs(err) <= periodSec * 0.14)
                    bestLocal = std::max(bestLocal, cands[j].strength);
            }
            if (bestLocal > 0.0)
            {
                score += bestLocal;
                ++matched;
            }
        }
        const double total = score * (1.0 + 0.3 * static_cast<double>(matched));
        if (total > bestScore)
        {
            bestScore = total;
            bestIdx = static_cast<int>(i);
        }
    }
    return bestIdx;
}

int findMatchingCandidateIndex(const std::vector<OnsetCandidate>& cands,
                               const std::vector<bool>& candUsed,
                               double targetTimeSec,
                               double tolSec)
{
    int bestIdx = -1;
    double bestScore = -1.0;
    auto it = std::lower_bound(cands.begin(), cands.end(), targetTimeSec - tolSec,
                               [](const OnsetCandidate& c, double t) { return c.timeSec < t; });
    for (; it != cands.end() && it->timeSec <= targetTimeSec + tolSec; ++it)
    {
        const size_t idx = static_cast<size_t>(std::distance(cands.begin(), it));
        if (candUsed[idx])
            continue;
        const double distNorm = std::abs(it->timeSec - targetTimeSec) / std::max(1.0e-4, tolSec);
        const double sc = it->strength * (1.0 - 0.35 * distNorm);
        if (sc > bestScore)
        {
            bestScore = sc;
            bestIdx = static_cast<int>(idx);
        }
    }
    return bestIdx;
}

struct TrackedBeat
{
    BeatMarker marker;
    bool matchedRealClick { false };
    int candIndex { -1 };
    double ampScore { 0.0 };
    double pitchFeature { 0.0 };
};

} // namespace

BeatMap ClickBeatAnalyzer::analyzeBuffer(const juce::AudioBuffer<float>& buffer,
                                         double sampleRate,
                                         const juce::String& sourceFileName,
                                         const ClickAnalysisOptions& opts)
{
    BeatMap map;
    map.sourceFile = sourceFileName;
    map.beatsPerBar = juce::jlimit(1, 16, opts.beatsPerBar);
    map.channelMode = opts.channelMode.isEmpty() ? juce::String("auto") : opts.channelMode.toLowerCase();

    if (sampleRate <= 0.0 || buffer.getNumSamples() < static_cast<int>(sampleRate * 0.5) || buffer.getNumChannels() <= 0)
        return map;

    std::vector<float> mono;
    EnvelopeData env;

    if (buffer.getNumChannels() >= 2 && map.channelMode == "auto")
    {
        auto monoL = extractMonoCandidate(buffer, "left");
        auto monoR = extractMonoCandidate(buffer, "right");
        auto envL = buildEnvelopes(monoL, sampleRate);
        auto envR = buildEnvelopes(monoR, sampleRate);

        const double scoreL = evaluateChannelClickiness(envL);
        const double scoreR = evaluateChannelClickiness(envR);

        if (scoreL > scoreR * 1.25 && scoreL > 0.0)
        {
            map.channelMode = "left";
            mono = std::move(monoL);
            env = std::move(envL);
        }
        else if (scoreR > scoreL * 1.25 && scoreR > 0.0)
        {
            map.channelMode = "right";
            mono = std::move(monoR);
            env = std::move(envR);
        }
        else
        {
            map.channelMode = "mono";
            mono = extractMonoCandidate(buffer, "mono");
            env = buildEnvelopes(mono, sampleRate);
        }
    }
    else
    {
        if (buffer.getNumChannels() < 2 && map.channelMode == "auto")
            map.channelMode = "mono";
        mono = extractMonoCandidate(buffer, map.channelMode);
        env = buildEnvelopes(mono, sampleRate);
    }

    const auto cands = detectOnsetCandidates(env);
    if (cands.size() < 2)
        return map;

    const double songDurationSec = static_cast<double>(buffer.getNumSamples()) / sampleRate;
    const int bpb = map.beatsPerBar;

    auto makeTracked = [&](double timeSec, double period, int candIdx)
    {
        TrackedBeat tb;
        tb.marker.timeSec = std::max(0.0, timeSec);
        tb.marker.localBpm = juce::jlimit(30.0, 300.0, 60.0 / std::max(0.15, period));
        tb.matchedRealClick = (candIdx >= 0);
        tb.candIndex = candIdx;
        if (candIdx >= 0)
        {
            const auto& match = cands[static_cast<size_t>(candIdx)];
            tb.marker.strength = 1.0;
            tb.ampScore = match.ampScore;
            tb.pitchFeature = match.hfRatio * 0.6 + match.zcrScore * 2.5;
        }
        else
        {
            tb.marker.strength = 0.35;
        }
        return tb;
    };

    std::vector<bool> candUsed(cands.size(), false);
    std::vector<std::pair<double, double>> coveredRanges;
    auto isTimeCovered = [&](double t, double marginSec) -> bool
    {
        for (const auto& r : coveredRanges)
        {
            if (t >= r.first - marginSec && t <= r.second + marginSec)
                return true;
        }
        return false;
    };

    std::vector<BeatMarker> mergedBeats;
    size_t totalMatchedCount = 0;
    double weightedAccentContrastSum = 0.0;
    double weightedPeriodSum = 0.0;
    size_t weightedBeatCount = 0;
    bool hasAnySegment = false;

    for (size_t iter = 0; iter < cands.size(); ++iter)
    {
        std::vector<OnsetCandidate> remCands;
        std::vector<int> remToOrig;
        remCands.reserve(cands.size());
        remToOrig.reserve(cands.size());
        for (size_t i = 0; i < cands.size(); ++i)
        {
            if (!candUsed[i] && !isTimeCovered(cands[i].timeSec, 0.12))
            {
                remCands.push_back(cands[i]);
                remToOrig.push_back(static_cast<int>(i));
            }
        }

        const size_t minRem = hasAnySegment ? 4u : 2u;
        if (remCands.size() < minRem)
            break;

        const double segPeriod = estimateGlobalPeriodSec(remCands, opts.minBpm, opts.maxBpm);
        const int remAnchorIdx = findBestAnchorCandidate(remCands, segPeriod);
        const int anchorIdx = remToOrig[static_cast<size_t>(remAnchorIdx)];

        std::vector<TrackedBeat> forward;
        std::vector<TrackedBeat> backward;

        // Anchor selbst als Beat 0 aufnehmen
        forward.push_back(makeTracked(cands[static_cast<size_t>(anchorIdx)].timeSec,
                                      segPeriod,
                                      anchorIdx));

        // Vorwärts verfolgen (max. 16 Click-Lücken am Stück überbrückbar, stoppt an bereits abgedeckten Segmenten)
        {
            double localPeriod = segPeriod;
            double curT = cands[static_cast<size_t>(anchorIdx)].timeSec;
            std::vector<TrackedBeat> pendingGap;
            const int maxGapBeats = 16;

            while (curT + localPeriod <= songDurationSec + 0.05)
            {
                const double predT = curT + localPeriod;
                if (isTimeCovered(predT, localPeriod * 0.45))
                    break;

                const int mIdx = findMatchingCandidateIndex(cands, candUsed, predT, localPeriod * 0.16);
                if (mIdx >= 0)
                {
                    for (auto& g : pendingGap)
                        forward.push_back(std::move(g));
                    pendingGap.clear();

                    const double mTime = cands[static_cast<size_t>(mIdx)].timeSec;
                    const double measured = mTime - curT;
                    if (std::abs(measured - segPeriod) <= segPeriod * 0.14)
                        localPeriod = juce::jlimit(segPeriod * 0.86, segPeriod * 1.14,
                                                   localPeriod * 0.85 + measured * 0.15);

                    curT = mTime;
                    forward.push_back(makeTracked(curT, localPeriod, mIdx));
                }
                else
                {
                    if (static_cast<int>(pendingGap.size()) >= maxGapBeats)
                        break;
                    curT = predT;
                    pendingGap.push_back(makeTracked(curT, localPeriod, -1));
                }
            }
            // Nach dem letzten echten Click maximal 1 Takt (bis zu beatsPerBar) im Ausklang fortführen
            if (!pendingGap.empty() && cands.back().timeSec < forward.back().marker.timeSec + 0.1)
            {
                const size_t tailKeep = std::min(pendingGap.size(), static_cast<size_t>(std::max(1, map.beatsPerBar - 1)));
                for (size_t k = 0; k < tailKeep; ++k)
                    forward.push_back(std::move(pendingGap[k]));
            }
        }

        // Rückwärts vom Anchor verfolgen (stoppt bei Lücke > 8 Beats oder an bereits abgedecktem Segment)
        {
            double localPeriod = segPeriod;
            double curT = cands[static_cast<size_t>(anchorIdx)].timeSec;
            std::vector<TrackedBeat> pendingGap;
            const int maxGapBeats = 8;

            while (curT - localPeriod >= -0.02)
            {
                const double predT = std::max(0.0, curT - localPeriod);
                if (isTimeCovered(predT, localPeriod * 0.45))
                    break;

                const int mIdx = findMatchingCandidateIndex(cands, candUsed, predT, localPeriod * 0.16);
                if (mIdx >= 0)
                {
                    for (auto& g : pendingGap)
                        backward.push_back(std::move(g));
                    pendingGap.clear();

                    const double mTime = cands[static_cast<size_t>(mIdx)].timeSec;
                    const double measured = curT - mTime;
                    if (std::abs(measured - segPeriod) <= segPeriod * 0.14)
                        localPeriod = juce::jlimit(segPeriod * 0.86, segPeriod * 1.14,
                                                   localPeriod * 0.85 + measured * 0.15);

                    curT = mTime;
                    backward.push_back(makeTracked(curT, localPeriod, mIdx));
                }
                else
                {
                    if (static_cast<int>(pendingGap.size()) >= maxGapBeats || predT <= cands.front().timeSec - localPeriod * 0.5)
                        break;
                    curT = predT;
                    pendingGap.push_back(makeTracked(curT, localPeriod, -1));
                }
            }
        }

        std::vector<TrackedBeat> seg;
        seg.reserve(backward.size() + forward.size());
        for (auto it = backward.rbegin(); it != backward.rend(); ++it)
            seg.push_back(std::move(*it));
        for (auto& tb : forward)
            seg.push_back(std::move(tb));

        size_t segMatched = 0;
        for (const auto& tb : seg)
        {
            if (tb.matchedRealClick)
                ++segMatched;
        }

        if (seg.size() < 2 || (hasAnySegment && segMatched < 4u))
        {
            candUsed[static_cast<size_t>(anchorIdx)] = true;
            if (!hasAnySegment)
                break;
            continue;
        }

        hasAnySegment = true;
        for (const auto& tb : seg)
        {
            if (tb.candIndex >= 0)
                candUsed[static_cast<size_t>(tb.candIndex)] = true;
        }
        coveredRanges.emplace_back(seg.front().marker.timeSec, seg.back().marker.timeSec);

        // Beat-1-Erkennung pro Segment über Pegel + Tonhöhe/HF
        double maxAmp = 1.0e-5;
        double maxPitch = 1.0e-5;
        for (const auto& tb : seg)
        {
            if (tb.matchedRealClick)
            {
                maxAmp = std::max(maxAmp, tb.ampScore);
                maxPitch = std::max(maxPitch, tb.pitchFeature);
            }
        }

        std::vector<double> phaseScore(static_cast<size_t>(bpb), 0.0);
        std::vector<int> phaseCount(static_cast<size_t>(bpb), 0);

        for (size_t i = 0; i < seg.size(); ++i)
        {
            if (!seg[i].matchedRealClick)
                continue;
            const size_t ph = i % static_cast<size_t>(bpb);
            const double normA = seg[i].ampScore / maxAmp;
            const double normP = seg[i].pitchFeature / maxPitch;
            phaseScore[ph] += 0.55 * normA + 0.45 * normP;
            phaseCount[ph] += 1;
        }

        int bestPhase = 0;
        double bestMean = -1.0;
        double secondBestMean = -1.0;
        for (int p = 0; p < bpb; ++p)
        {
            const double mean = (phaseCount[static_cast<size_t>(p)] > 0)
                ? (phaseScore[static_cast<size_t>(p)] / static_cast<double>(phaseCount[static_cast<size_t>(p)]))
                : 0.0;
            if (mean > bestMean)
            {
                secondBestMean = bestMean;
                bestMean = mean;
                bestPhase = p;
            }
            else if (mean > secondBestMean)
            {
                secondBestMean = mean;
            }
        }

        const double segContrast = (bestMean > 1.0e-5 && secondBestMean >= 0.0)
            ? juce::jlimit(0.0, 1.0, (bestMean - secondBestMean) / bestMean * 3.0)
            : 0.5;

        totalMatchedCount += segMatched;
        weightedAccentContrastSum += segContrast * static_cast<double>(seg.size());
        weightedPeriodSum += segPeriod * static_cast<double>(seg.size());
        weightedBeatCount += seg.size();

        for (size_t i = 0; i < seg.size(); ++i)
        {
            BeatMarker bm = seg[i].marker;
            const int shifted = (static_cast<int>(i) - bestPhase + bpb * 4096) % bpb;
            bm.beatInBar = shifted + 1;
            mergedBeats.push_back(bm);
        }
    }

    if (mergedBeats.size() < 2)
        return map;

    std::sort(mergedBeats.begin(), mergedBeats.end(), [](const BeatMarker& a, const BeatMarker& b)
    {
        return a.timeSec < b.timeSec;
    });

    // Near-Duplikate an Segmentgrenzen (< 150 ms) bereinigen
    map.beats.reserve(mergedBeats.size());
    for (const auto& bm : mergedBeats)
    {
        if (!map.beats.empty() && (bm.timeSec - map.beats.back().timeSec) < 0.15)
        {
            if (bm.strength > map.beats.back().strength)
                map.beats.back() = bm;
            continue;
        }
        map.beats.push_back(bm);
    }

    if (map.beats.size() < 2)
        return {};

    const double fallbackPeriod = (weightedBeatCount > 0) ? (weightedPeriodSum / static_cast<double>(weightedBeatCount)) : 0.5;
    map.averageBpm = juce::jlimit(30.0, 300.0, 60.0 / fallbackPeriod);
    map.recomputeBarsAndLocalBpm();

    const double matchFrac = static_cast<double>(totalMatchedCount) / static_cast<double>(map.beats.size());
    const double accentContrast = (weightedBeatCount > 0)
        ? (weightedAccentContrastSum / static_cast<double>(weightedBeatCount))
        : 0.5;
    map.confidence = juce::jlimit(0.0, 1.0, 0.70 * matchFrac + 0.30 * accentContrast);

    return map;
}

BeatMap ClickBeatAnalyzer::analyzeAudioFile(const juce::File& audioFile, const ClickAnalysisOptions& opts)
{
    if (!audioFile.existsAsFile())
        return {};

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(audioFile));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
        return {};

    // Sicherheits-Deckel: max. 25 Minuten je Datei bei Analyse
    const int64_t maxSamples = static_cast<int64_t>(reader->sampleRate * 1500.0);
    const int numSamples = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, maxSamples));
    const int numCh = juce::jlimit(1, 2, static_cast<int>(reader->numChannels));

    juce::AudioBuffer<float> buf(numCh, numSamples);
    if (!reader->read(&buf, 0, numSamples, 0, true, numCh > 1))
        return {};

    return analyzeBuffer(buf, reader->sampleRate, audioFile.getFileName(), opts);
}

juce::File ClickBeatAnalyzer::findClickFileInSongFolder(const juce::File& songFolder,
                                                        const std::vector<AudioTrackDefinition>& audioDefs)
{
    if (!songFolder.isDirectory())
        return {};

    juce::Array<juce::File> files;
    songFolder.findChildFiles(files, juce::File::findFiles, false);

    // 1. Konfigurierte Click/Cue-Audiospur suchen
    for (const auto& def : audioDefs)
    {
        if (def.id.equalsIgnoreCase("click") || def.displayName.containsIgnoreCase("click") || def.displayName.containsIgnoreCase("klick"))
        {
            const auto found = SongLoader::findAudioFileForDef(files, def);
            if (found.existsAsFile())
                return found;
        }
    }

    // 2. Fallback auf Standard-Namen (click / klick / cue)
    AudioTrackDefinition fallback;
    fallback.id = "click";
    fallback.matchStems = { "click", "klick", "click_cue", "klick_cue", "cue", "metronome" };
    return SongLoader::findAudioFileForDef(files, fallback);
}

bool ClickBeatAnalyzer::analyzeAndSaveForSongFolder(const juce::File& songFolder,
                                                    const std::vector<AudioTrackDefinition>& audioDefs,
                                                    BeatMap& outMap,
                                                    juce::String* errOut,
                                                    const ClickAnalysisOptions& opts)
{
    const juce::File clickFile = findClickFileInSongFolder(songFolder, audioDefs);
    if (!clickFile.existsAsFile())
    {
        if (errOut)
            *errOut = utf8("Keine Click-/Klick-Audiodatei in \"") + songFolder.getFileName() + "\" gefunden.";
        return false;
    }

    BeatMap map = analyzeAudioFile(clickFile, opts);
    if (!map.isValid())
    {
        if (errOut)
            *errOut = utf8("Zu wenige eindeutige Click-Impulse in \"") + clickFile.getFileName() + "\" erkannt.";
        return false;
    }

    const juce::File target = BeatMap::getBeatsFileForSongFolder(songFolder);
    if (!map.saveToFile(target))
    {
        if (errOut)
            *errOut = utf8("Konnte beats.json nicht speichern: ") + target.getFullPathName();
        return false;
    }

    outMap = std::move(map);
    return true;
}

} // namespace stage
