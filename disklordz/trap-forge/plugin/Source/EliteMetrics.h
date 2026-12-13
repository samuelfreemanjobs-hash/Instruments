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

} // namespace trapforge::elite