#pragma once

#include "Engine/SynthParams.h"

namespace wave9090::test::bench
{

/** PR #202 destructive OS thresholds (pre-pass-4). */
struct Pr202OsPolicy
{
    static bool octDistort (bool, float, float) noexcept { return false; }

    static bool quadDistort (bool destructiveCircuit, float drive, float crush, bool heavy) noexcept
    {
        return heavy && crush > 0.45f;
    }

    static bool heavyDistort (bool destructiveCircuit, float drive, float crush) noexcept
    {
        return destructiveCircuit && (drive > 0.25f || crush > 0.15f);
    }
};

/** Production pass-4 OS thresholds (matches engine::Voice). */
struct CurrentOsPolicy
{
    static bool octDistort (bool destructiveCircuit, float drive, float crush) noexcept
    {
        return destructiveCircuit && crush > 0.24f;
    }

    static bool quadDistort (bool destructiveCircuit, float drive, float crush, bool) noexcept
    {
        return destructiveCircuit && (drive > 0.28f || crush > 0.18f);
    }

    static bool heavyDistort (bool destructiveCircuit, float drive, float crush) noexcept
    {
        return destructiveCircuit && (drive > 0.12f || crush > 0.06f);
    }
};

} // namespace wave9090::test::bench