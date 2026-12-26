#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>

namespace wave9090::dsp
{

constexpr std::size_t kClassicWavetableCount = 64;
constexpr std::size_t kTrapWavetableCount = 50;
constexpr std::size_t kWavetableCount = kClassicWavetableCount + kTrapWavetableCount;
constexpr std::size_t kWavetableSize = 2048;
constexpr std::size_t kMipLevels = 11;
constexpr std::size_t kHarmSafetyBins = 2;

using WavetableFrame = std::array<float, kWavetableSize>;

struct MorphContext
{
    std::size_t waveIndex0 = 0;
    std::size_t waveIndex1 = 0;
    float morphFrac = 0.0f;
    int mipLow = 0;
    int mipHigh = 0;
    float mipXf = 0.0f;
};

/** 64 classic + 50 trap morph waves with FFT band-limited mip tables (heap-backed). */
class WavetableBank
{
public:
    WavetableBank();
    ~WavetableBank() = default;

    WavetableBank (const WavetableBank&) = delete;
    WavetableBank& operator= (const WavetableBank&) = delete;

    void rebuild() noexcept;

    MorphContext buildMorphContext (float positionNorm, double phaseInc) const noexcept;
    float sampleMorphContext (double phase01, const MorphContext& ctx) const noexcept;
    float sampleSineContext (double phase01, const MorphContext& ctx) const noexcept;

    const WavetableFrame& getTable (std::size_t index, std::size_t mip = 0) const noexcept
    {
        const auto idx = std::min (index, kWavetableCount - 1);
        const auto lvl = std::min (mip, kMipLevels - 1);
        return mipLevels_[lvl][idx];
    }

    const WavetableFrame& getLegacyTable (std::size_t index) const noexcept
    {
        return legacyTables_[std::min (index, kWavetableCount - 1)];
    }

    static float sampleAt (const WavetableFrame& table, double phase01) noexcept
    {
        phase01 -= std::floor (phase01);
        const double pos = phase01 * static_cast<double> (kWavetableSize);
        const auto i0 = static_cast<std::size_t> (pos) % kWavetableSize;
        const auto i1 = (i0 + 1) % kWavetableSize;
        const float frac = static_cast<float> (pos - std::floor (pos));

        const float y0 = table[i0];
        const float y1 = table[i1];
        const float ym1 = table[(i0 + kWavetableSize - 1) % kWavetableSize];
        const float y2 = table[(i1 + 1) % kWavetableSize];

        const float c0 = y0;
        const float c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    float mipBlend (double phaseInc) const noexcept;

    float sampleMorph (double phase01, float positionNorm, double phaseInc) const noexcept;
    float sampleLegacyMorph (double phase01, float positionNorm, double phaseInc) const noexcept;
    float sampleSine (double phase01, double phaseInc) const noexcept;

private:
    static void buildFullCycle (std::size_t waveIndex, WavetableFrame& out) noexcept;
    static void buildClassicWave (std::size_t waveIndex, WavetableFrame& out) noexcept;
    static void buildTrapWave (std::size_t trapIndex, WavetableFrame& out) noexcept;
    static int harmonicsForWave (std::size_t waveIndex) noexcept;
    static void removeDc (WavetableFrame& table) noexcept;
    static void normalize (WavetableFrame& table) noexcept;

    static constexpr double juceTwoPi = 6.283185307179586;

    std::vector<std::unique_ptr<WavetableFrame[]>> mipLevels_;
    std::unique_ptr<WavetableFrame[]> legacyTables_;
};

} // namespace wave9090::dsp