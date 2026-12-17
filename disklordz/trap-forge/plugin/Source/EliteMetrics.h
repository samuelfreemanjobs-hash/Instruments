#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

namespace trapforge::elite
{

struct RenderMetrics
{
    float peakLinear = 0.0f;
    float peakDbfs = -120.0f;
    float glideDfdtJumpHzPerS = 0.0f;
    float aliasEnergyAbove4kDb = -120.0f;
    float maxSampleJump = 0.0f;
    float subBandRatioDb = -120.0f;
};

struct CpuMetrics
{
    double processBlockNsPerSample = 0.0;
    double cpuPercentAt48k512 = 0.0;
};

RenderMetrics analyzeMonoRender (const std::vector<float>& mono, double sampleRate, float glideMs);

float maxSampleToSampleJump (const std::vector<float>& mono);

float aliasEnergyAboveHzDb (const std::vector<float>& mono, double sampleRate, double minHz);

float fundamentalToAliasRatioDb (const std::vector<float>& mono,
                                 double sampleRate,
                                 float fLowHz,
                                 float fHighHz,
                                 float aliasMinHz);

float computeGlideDfdtJumpHzPerS (double sampleRate,
                                  float f0,
                                  float targetHz,
                                  float glideMs,
                                  float glideExponent);

float glideEndWindowMaxJump (const std::vector<float>& mono, double sampleRate, float glideMs);

float glideEndWindowMaxJumpNormalized (const std::vector<float>& mono, double sampleRate, float glideMs);

/** Energy in [fLow, fHigh] vs energy in [bodyLow, bodyHigh] (dB ratio of RMS band powers). */
float bandEnergyRatioDb (const std::vector<float>& mono,
                           double sampleRate,
                           float fLowHz,
                           float fHighHz,
                           float bodyLowHz,
                           float bodyHighHz);

/** Max |Δsample| in the first ±winSeconds around the hit, divided by local peak in that window. */
float attackOnsetMaxJumpNormalized (const std::vector<float>& mono, double sampleRate, float winSeconds);

/** RMS of band-limited energy in [t0,t1]s, reported in dBFS (linear 1.0 = 0 dBFS). */
float bandRmsDbfsInTimeWindow (const std::vector<float>& mono,
                               double sampleRate,
                               float windowStartS,
                               float windowEndS,
                               float fLowHz,
                               float fHighHz);

/** Peak magnitude in wire band minus mean magnitude in reference band (dB), same window. */
float wirePeakProminenceDb (const std::vector<float>& mono,
                            double sampleRate,
                            float windowStartS,
                            float windowEndS,
                            float wireLowHz,
                            float wireHighHz,
                            float refLowHz,
                            float refHighHz);

} // namespace trapforge::elite