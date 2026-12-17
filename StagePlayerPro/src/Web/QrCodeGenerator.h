#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace stage
{

/**
 * Kompakter, standardkonformer ISO/IEC 18004 QR-Code-Generator (Byte-Modus, Versionen 1–4)
 * ohne externe Abhängigkeiten. Reicht problemlos für lokale URLs bis 78 Zeichen
 * (z. B. "http://192.168.178.42:8080").
 */
class QrCode
{
public:
    bool isValid() const noexcept { return size > 0; }
    int getSize() const noexcept { return size; }

    bool getModule(int x, int y) const noexcept
    {
        if (x < 0 || y < 0 || x >= size || y >= size)
            return false;
        return modules[static_cast<size_t>(y * size + x)] != 0;
    }

    static QrCode encodeText(const std::string& text)
    {
        QrCode qr;
        const size_t len = text.size();

        // Single-Block-Konfigurationen (ISO/IEC 18004 Tabelle 9):
        // V1-M (14 Bytes), V2-M (26 Bytes), V3-M (42 Bytes), V4-L (78 Bytes)
        struct VersionSpec
        {
            int version;
            int dataCodewords;
            int ecCodewords;
            int eccFormatBits; // 0 = M (00), 1 = L (01)
            int alignPos;      // 0 = keins
        };

        static constexpr std::array<VersionSpec, 4> specs {{
            { 1, 16, 10, 0, 0  }, // V1-M: max 14 Zeichen
            { 2, 28, 16, 0, 18 }, // V2-M: max 26 Zeichen
            { 3, 44, 26, 0, 22 }, // V3-M: max 42 Zeichen
            { 4, 80, 20, 1, 26 }  // V4-L: max 78 Zeichen
        }};

        const VersionSpec* chosen = nullptr;
        for (const auto& s : specs)
        {
            if (len + 2 <= static_cast<size_t>(s.dataCodewords))
            {
                chosen = &s;
                break;
            }
        }
        if (chosen == nullptr)
            return qr;

        // 1. Bitstream im Byte-Modus (0100) aufbauen
        std::vector<uint8_t> bits;
        auto appendBits = [&](uint32_t val, int count)
        {
            for (int i = count - 1; i >= 0; --i)
                bits.push_back(static_cast<uint8_t>((val >> i) & 1U));
        };

        appendBits(0b0100, 4); // Byte-Modus
        appendBits(static_cast<uint32_t>(len), 8);
        for (unsigned char ch : text)
            appendBits(ch, 8);

        const size_t capBits = static_cast<size_t>(chosen->dataCodewords) * 8;
        const size_t terminator = std::min<size_t>(4, capBits - bits.size());
        appendBits(0, static_cast<int>(terminator));
        while ((bits.size() % 8) != 0)
            bits.push_back(0);

        std::vector<uint8_t> dataBytes;
        dataBytes.reserve(static_cast<size_t>(chosen->dataCodewords));
        for (size_t i = 0; i < bits.size(); i += 8)
        {
            uint8_t b = 0;
            for (int k = 0; k < 8; ++k)
                b = static_cast<uint8_t>((b << 1) | bits[i + static_cast<size_t>(k)]);
            dataBytes.push_back(b);
        }

        // Pad-Bytes (0xEC, 0x11 abwechselnd)
        uint8_t padToggle = 0;
        while (dataBytes.size() < static_cast<size_t>(chosen->dataCodewords))
        {
            dataBytes.push_back((padToggle++ & 1U) == 0 ? 0xEC : 0x11);
        }

        // 2. Reed-Solomon Fehlerkorrektur-Codewörter über GF(256), Polynom 0x11D
        const auto ecBytes = computeReedSolomon(dataBytes, chosen->ecCodewords);

        std::vector<uint8_t> allCodewords = dataBytes;
        allCodewords.insert(allCodewords.end(), ecBytes.begin(), ecBytes.end());

        // 3. Matrix & Funktionsmuster initialisieren
        const int sz = chosen->version * 4 + 17;
        qr.size = sz;
        qr.modules.assign(static_cast<size_t>(sz * sz), 0);
        std::vector<uint8_t> isFunc(static_cast<size_t>(sz * sz), 0);

        auto setFunc = [&](int x, int y, bool dark)
        {
            if (x >= 0 && y >= 0 && x < sz && y < sz)
            {
                qr.modules[static_cast<size_t>(y * sz + x)] = dark ? 1 : 0;
                isFunc[static_cast<size_t>(y * sz + x)] = 1;
            }
        };

        auto drawFinder = [&](int cx, int cy)
        {
            for (int dy = -4; dy <= 4; ++dy)
            {
                for (int dx = -4; dx <= 4; ++dx)
                {
                    const int dist = std::max(std::abs(dx), std::abs(dy));
                    const int x = cx + dx;
                    const int y = cy + dy;
                    if (x >= 0 && y >= 0 && x < sz && y < sz)
                        setFunc(x, y, dist != 2 && dist != 4);
                }
            }
        };

        // Timing-Muster
        for (int i = 0; i < sz; ++i)
        {
            setFunc(6, i, (i % 2) == 0);
            setFunc(i, 6, (i % 2) == 0);
        }

        // 3 Finder-Muster
        drawFinder(3, 3);
        drawFinder(sz - 4, 3);
        drawFinder(3, sz - 4);

        // Alignment-Muster (für Version >= 2)
        if (chosen->alignPos > 0)
        {
            const int ac = chosen->alignPos;
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx)
                    setFunc(ac + dx, ac + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
        }

        // Format-Info-Flächen reservieren (+ Dark Module bei (8, sz-8))
        for (int i = 0; i <= 5; ++i) setFunc(8, i, false);
        setFunc(8, 7, false);
        setFunc(8, 8, false);
        setFunc(7, 8, false);
        for (int i = 9; i < 15; ++i) setFunc(14 - i, 8, false);
        for (int i = 0; i < 8; ++i)  setFunc(sz - 1 - i, 8, false);
        for (int i = 8; i < 15; ++i) setFunc(8, sz - 15 + i, false);
        setFunc(8, sz - 8, true);

        // 4. Daten- & ECC-Bits im Zickzack eintragen
        size_t bitIdx = 0;
        const size_t totalBits = allCodewords.size() * 8;
        for (int right = sz - 1; right >= 1; right -= 2)
        {
            if (right == 6)
                right = 5;

            for (int vert = 0; vert < sz; ++vert)
            {
                for (int j = 0; j < 2; ++j)
                {
                    const int x = right - j;
                    const bool upward = (((right + 1) & 2) == 0);
                    const int y = upward ? (sz - 1 - vert) : vert;
                    if (!isFunc[static_cast<size_t>(y * sz + x)] && bitIdx < totalBits)
                    {
                        const bool bit = ((allCodewords[bitIdx >> 3] >> (7 - (bitIdx & 7))) & 1U) != 0;
                        qr.modules[static_cast<size_t>(y * sz + x)] = bit ? 1 : 0;
                        ++bitIdx;
                    }
                }
            }
        }

        // 5. Beste Maske (0..7) mit niedrigstem Penalty-Score wählen
        int bestMask = 0;
        int bestPenalty = 1'000'000'000;
        std::vector<uint8_t> bestModules;

        for (int mask = 0; mask < 8; ++mask)
        {
            auto cand = qr.modules;
            applyMask(cand, isFunc, sz, mask);
            drawFormatBits(cand, sz, chosen->eccFormatBits, mask);
            const int pen = computePenalty(cand, sz);
            if (pen < bestPenalty)
            {
                bestPenalty = pen;
                bestMask = mask;
                bestModules = std::move(cand);
            }
        }

        (void) bestMask;
        qr.modules = std::move(bestModules);
        return qr;
    }

private:
    static uint8_t gfMul(uint8_t a, uint8_t b) noexcept
    {
        uint8_t res = 0;
        for (int i = 0; i < 8; ++i)
        {
            if (b & 1U)
                res ^= a;
            const bool hi = (a & 0x80U) != 0;
            a = static_cast<uint8_t>(a << 1);
            if (hi)
                a ^= 0x1DU;
            b = static_cast<uint8_t>(b >> 1);
        }
        return res;
    }

    static std::vector<uint8_t> computeReedSolomon(const std::vector<uint8_t>& data, int degree)
    {
        std::vector<uint8_t> coeffs(static_cast<size_t>(degree), 0);
        coeffs.back() = 1;

        uint8_t root = 1;
        for (int i = 0; i < degree; ++i)
        {
            for (size_t j = 0; j < coeffs.size(); ++j)
            {
                coeffs[j] = gfMul(coeffs[j], root);
                if (j + 1 < coeffs.size())
                    coeffs[j] ^= coeffs[j + 1];
            }
            root = gfMul(root, 0x02U);
        }

        std::vector<uint8_t> result(static_cast<size_t>(degree), 0);
        for (uint8_t b : data)
        {
            const uint8_t factor = static_cast<uint8_t>(b ^ result[0]);
            result.erase(result.begin());
            result.push_back(0);
            for (size_t j = 0; j < result.size(); ++j)
                result[j] ^= gfMul(coeffs[j], factor);
        }
        return result;
    }

    static void applyMask(std::vector<uint8_t>& mods, const std::vector<uint8_t>& isFunc, int sz, int mask) noexcept
    {
        for (int y = 0; y < sz; ++y)
        {
            for (int x = 0; x < sz; ++x)
            {
                if (isFunc[static_cast<size_t>(y * sz + x)])
                    continue;
                bool invert = false;
                switch (mask)
                {
                    case 0: invert = ((x + y) % 2) == 0; break;
                    case 1: invert = (y % 2) == 0; break;
                    case 2: invert = (x % 3) == 0; break;
                    case 3: invert = ((x + y) % 3) == 0; break;
                    case 4: invert = ((x / 3 + y / 2) % 2) == 0; break;
                    case 5: invert = ((x * y) % 2 + (x * y) % 3) == 0; break;
                    case 6: invert = (((x * y) % 2 + (x * y) % 3) % 2) == 0; break;
                    case 7: invert = (((x + y) % 2 + (x * y) % 3) % 2) == 0; break;
                    default: break;
                }
                if (invert)
                    mods[static_cast<size_t>(y * sz + x)] ^= 1U;
            }
        }
    }

    static void drawFormatBits(std::vector<uint8_t>& mods, int sz, int eccFormatBits, int mask) noexcept
    {
        const uint32_t data = static_cast<uint32_t>((eccFormatBits << 3) | mask);
        uint32_t rem = data;
        for (int i = 0; i < 10; ++i)
            rem = (rem << 1) ^ ((rem >> 9) * 0x537U);
        const uint32_t bits = ((data << 10) | rem) ^ 0x5412U;

        auto put = [&](int x, int y, uint32_t bit)
        {
            mods[static_cast<size_t>(y * sz + x)] = static_cast<uint8_t>(bit & 1U);
        };

        for (int i = 0; i <= 5; ++i) put(8, i, bits >> i);
        put(8, 7, bits >> 6);
        put(8, 8, bits >> 7);
        put(7, 8, bits >> 8);
        for (int i = 9; i < 15; ++i) put(14 - i, 8, bits >> i);

        for (int i = 0; i < 8; ++i)  put(sz - 1 - i, 8, bits >> i);
        for (int i = 8; i < 15; ++i) put(8, sz - 15 + i, bits >> i);
        put(8, sz - 8, 1U);
    }

    static int computePenalty(const std::vector<uint8_t>& mods, int sz) noexcept
    {
        int penalty = 0;
        // Zeilen- & Spalten-Läufe >= 5
        for (int y = 0; y < sz; ++y)
        {
            int runLen = 1;
            for (int x = 1; x < sz; ++x)
            {
                if (mods[static_cast<size_t>(y * sz + x)] == mods[static_cast<size_t>(y * sz + x - 1)])
                {
                    ++runLen;
                    if (runLen == 5) penalty += 3;
                    else if (runLen > 5) ++penalty;
                }
                else
                {
                    runLen = 1;
                }
            }
        }
        for (int x = 0; x < sz; ++x)
        {
            int runLen = 1;
            for (int y = 1; y < sz; ++y)
            {
                if (mods[static_cast<size_t>(y * sz + x)] == mods[static_cast<size_t>((y - 1) * sz + x)])
                {
                    ++runLen;
                    if (runLen == 5) penalty += 3;
                    else if (runLen > 5) ++penalty;
                }
                else
                {
                    runLen = 1;
                }
            }
        }
        // 2x2 Blöcke gleicher Farbe
        for (int y = 0; y + 1 < sz; ++y)
        {
            for (int x = 0; x + 1 < sz; ++x)
            {
                const uint8_t c = mods[static_cast<size_t>(y * sz + x)];
                if (c == mods[static_cast<size_t>(y * sz + x + 1)]
                    && c == mods[static_cast<size_t>((y + 1) * sz + x)]
                    && c == mods[static_cast<size_t>((y + 1) * sz + x + 1)])
                {
                    penalty += 3;
                }
            }
        }
        return penalty;
    }

    int size { 0 };
    std::vector<uint8_t> modules;
};

} // namespace stage
