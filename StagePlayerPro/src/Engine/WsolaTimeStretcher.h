#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace stage
{

/**
 * Echtzeit-sicherer, phasenstarrer Stereo-WSOLA Time-Stretcher (ohne Tonhöhenveränderung).
 * Unterstützt direkt beliebige Quell-Sampleraten (rateRatio = fileRate / deviceRate),
 * sodass beim Song-Laden kein zeitaufwändiges Offline-Resampling nötig ist!
 */
class WsolaTrackStretcher
{
public:
    static constexpr int kMaxGrain = 2048;
    static constexpr int kMaxHop   = kMaxGrain / 2;

    WsolaTrackStretcher() noexcept
    {
        reset();
    }

    void reset() noexcept
    {
        initialized = false;
        hopCursor = kMaxHop;
        currentHopSize = kMaxHop;
        prevGrainStart = 0.0;
        overlapTailL.fill(0.0f);
        overlapTailR.fill(0.0f);
        hopOutL.fill(0.0f);
        hopOutR.fill(0.0f);
    }

    inline void nextSample(const float* srcL,
                           const float* srcR,
                           bool isStereo,
                           int totalSrcSamples,
                           double idealSrcPos,
                           double rateRatio,
                           bool shortTransientMode,
                           float& outL,
                           float& outR) noexcept
    {
        if (hopCursor >= currentHopSize)
        {
            synthesizeNextHop(srcL, srcR, isStereo, totalSrcSamples, idealSrcPos, rateRatio, shortTransientMode);
        }

        outL = hopOutL[static_cast<size_t>(hopCursor)];
        outR = isStereo ? hopOutR[static_cast<size_t>(hopCursor)] : outL;
        ++hopCursor;
    }

private:
    struct WindowTables
    {
        std::array<float, 2048> hann2048 {};
        std::array<float, 1024> hann1024 {};

        WindowTables() noexcept
        {
            constexpr float twoPi = 6.28318530717958647692f;
            for (int i = 0; i < 2048; ++i)
                hann2048[static_cast<size_t>(i)] = 0.5f * (1.0f - std::cos(twoPi * static_cast<float>(i) / 2048.0f));
            for (int i = 0; i < 1024; ++i)
                hann1024[static_cast<size_t>(i)] = 0.5f * (1.0f - std::cos(twoPi * static_cast<float>(i) / 1024.0f));
        }
    };

    static const WindowTables& tables() noexcept
    {
        static const WindowTables instance;
        return instance;
    }

    static inline float readSafe(const float* buf, int len, int idx) noexcept
    {
        return (idx >= 0 && idx < len) ? buf[idx] : 0.0f;
    }

    static inline float readFrac(const float* buf, int len, double pos) noexcept
    {
        const int idx = static_cast<int>(pos);
        if (idx < 0 || idx >= len)
            return 0.0f;
        const float frac = static_cast<float>(pos - static_cast<double>(idx));
        const float s0 = buf[idx];
        const float s1 = (idx + 1 < len) ? buf[idx + 1] : 0.0f;
        return s0 + frac * (s1 - s0);
    }

    static float evaluateNormalizedSimilarity(const float* srcL,
                                              const float* srcR,
                                              bool isStereo,
                                              int refPos,
                                              int candPos,
                                              int corrLen) noexcept
    {
        float dot = 0.0f;
        float candEnergy = 1.0e-7f;

        if (isStereo)
        {
            for (int k = 0; k < corrLen; k += 2)
            {
                const float rL = srcL[refPos + k];
                const float rR = srcR[refPos + k];
                const float cL = srcL[candPos + k];
                const float cR = srcR[candPos + k];
                dot += rL * cL + rR * cR;
                candEnergy += cL * cL + cR * cR;
            }
        }
        else
        {
            for (int k = 0; k < corrLen; k += 2)
            {
                const float rL = srcL[refPos + k];
                const float cL = srcL[candPos + k];
                dot += rL * cL;
                candEnergy += cL * cL;
            }
        }

        return dot / std::sqrt(candEnergy);
    }

    void synthesizeNextHop(const float* srcL,
                           const float* srcR,
                           bool isStereo,
                           int totalSrcSamples,
                           double idealSrcPos,
                           double rateRatio,
                           bool shortTransientMode) noexcept
    {
        const int G = shortTransientMode ? 1024 : 2048;
        const int H = G / 2;
        const int searchRadius = shortTransientMode ? 208 : 384;
        const int corrLen      = shortTransientMode ? 160 : 256;
        const float* win       = shortTransientMode ? tables().hann1024.data() : tables().hann2048.data();
        const bool exactUnitRate = (std::abs(rateRatio - 1.0) < 1.0e-4);

        currentHopSize = H;
        hopCursor = 0;

        if (totalSrcSamples <= 0 || srcL == nullptr)
        {
            hopOutL.fill(0.0f);
            hopOutR.fill(0.0f);
            overlapTailL.fill(0.0f);
            overlapTailR.fill(0.0f);
            return;
        }

        const double srcSpanG = static_cast<double>(G) * rateRatio;
        const double srcSpanH = static_cast<double>(H) * rateRatio;

        if (!initialized)
        {
            const double start = std::clamp(idealSrcPos, 0.0, std::max(0.0, static_cast<double>(totalSrcSamples - 1)));
            for (int n = 0; n < H; ++n)
            {
                if (exactUnitRate)
                {
                    const int base = static_cast<int>(start);
                    hopOutL[static_cast<size_t>(n)] = readSafe(srcL, totalSrcSamples, base + n);
                    overlapTailL[static_cast<size_t>(n)] = readSafe(srcL, totalSrcSamples, base + H + n) * win[H + n];
                    if (isStereo && srcR != nullptr)
                    {
                        hopOutR[static_cast<size_t>(n)] = readSafe(srcR, totalSrcSamples, base + n);
                        overlapTailR[static_cast<size_t>(n)] = readSafe(srcR, totalSrcSamples, base + H + n) * win[H + n];
                    }
                }
                else
                {
                    const double p0 = start + static_cast<double>(n) * rateRatio;
                    const double p1 = p0 + srcSpanH;
                    hopOutL[static_cast<size_t>(n)] = readFrac(srcL, totalSrcSamples, p0);
                    overlapTailL[static_cast<size_t>(n)] = readFrac(srcL, totalSrcSamples, p1) * win[H + n];
                    if (isStereo && srcR != nullptr)
                    {
                        hopOutR[static_cast<size_t>(n)] = readFrac(srcR, totalSrcSamples, p0);
                        overlapTailR[static_cast<size_t>(n)] = readFrac(srcR, totalSrcSamples, p1) * win[H + n];
                    }
                }
            }
            prevGrainStart = start;
            initialized = true;
            return;
        }

        const int idealInt = static_cast<int>(std::llround(idealSrcPos));
        int bestStartInt = std::clamp(idealInt, 0, std::max(0, totalSrcSamples - 1));
        const int naturalPos = static_cast<int>(std::llround(prevGrainStart + srcSpanH));
        const int requiredSrcG = static_cast<int>(std::ceil(srcSpanG)) + 2;

        if (naturalPos >= 0 && naturalPos + corrLen < totalSrcSamples && totalSrcSamples > requiredSrcG)
        {
            float refEnergy = 0.0f;
            for (int k = 0; k < corrLen; k += 4)
            {
                const float rL = srcL[naturalPos + k];
                refEnergy += rL * rL;
                if (isStereo && srcR != nullptr)
                {
                    const float rR = srcR[naturalPos + k];
                    refEnergy += rR * rR;
                }
            }

            if (refEnergy > 1.0e-8f)
            {
                const int minCand = std::max(0, idealInt - searchRadius);
                const int maxCand = std::min(totalSrcSamples - requiredSrcG, idealInt + searchRadius);

                if (minCand <= maxCand)
                {
                    float bestScore = -1.0e30f;
                    int coarseBest = std::clamp(idealInt, minCand, maxCand);

                    for (int cand = minCand; cand <= maxCand; cand += 4)
                    {
                        const float sc = evaluateNormalizedSimilarity(srcL, srcR, isStereo && srcR != nullptr,
                                                                      naturalPos, cand, corrLen);
                        if (sc > bestScore)
                        {
                            bestScore = sc;
                            coarseBest = cand;
                        }
                    }

                    const int fineMin = std::max(minCand, coarseBest - 3);
                    const int fineMax = std::min(maxCand, coarseBest + 3);
                    bestStartInt = coarseBest;

                    for (int cand = fineMin; cand <= fineMax; ++cand)
                    {
                        const float sc = evaluateNormalizedSimilarity(srcL, srcR, isStereo && srcR != nullptr,
                                                                      naturalPos, cand, corrLen);
                        if (sc > bestScore)
                        {
                            bestScore = sc;
                            bestStartInt = cand;
                        }
                    }
                }
            }
        }

        const double bestStart = static_cast<double>(bestStartInt);
        for (int n = 0; n < H; ++n)
        {
            const float wHead = win[n];
            const float wTail = win[H + n];

            if (exactUnitRate)
            {
                hopOutL[static_cast<size_t>(n)] = overlapTailL[static_cast<size_t>(n)]
                                                + readSafe(srcL, totalSrcSamples, bestStartInt + n) * wHead;
                overlapTailL[static_cast<size_t>(n)] = readSafe(srcL, totalSrcSamples, bestStartInt + H + n) * wTail;

                if (isStereo && srcR != nullptr)
                {
                    hopOutR[static_cast<size_t>(n)] = overlapTailR[static_cast<size_t>(n)]
                                                    + readSafe(srcR, totalSrcSamples, bestStartInt + n) * wHead;
                    overlapTailR[static_cast<size_t>(n)] = readSafe(srcR, totalSrcSamples, bestStartInt + H + n) * wTail;
                }
            }
            else
            {
                const double p0 = bestStart + static_cast<double>(n) * rateRatio;
                const double p1 = p0 + srcSpanH;

                hopOutL[static_cast<size_t>(n)] = overlapTailL[static_cast<size_t>(n)]
                                                + readFrac(srcL, totalSrcSamples, p0) * wHead;
                overlapTailL[static_cast<size_t>(n)] = readFrac(srcL, totalSrcSamples, p1) * wTail;

                if (isStereo && srcR != nullptr)
                {
                    hopOutR[static_cast<size_t>(n)] = overlapTailR[static_cast<size_t>(n)]
                                                    + readFrac(srcR, totalSrcSamples, p0) * wHead;
                    overlapTailR[static_cast<size_t>(n)] = readFrac(srcR, totalSrcSamples, p1) * wTail;
                }
            }
        }

        prevGrainStart = bestStart;
    }

    bool initialized { false };
    int currentHopSize { kMaxHop };
    int hopCursor { kMaxHop };
    double prevGrainStart { 0.0 };

    std::array<float, kMaxHop> overlapTailL {};
    std::array<float, kMaxHop> overlapTailR {};
    std::array<float, kMaxHop> hopOutL {};
    std::array<float, kMaxHop> hopOutR {};
};

} // namespace stage
