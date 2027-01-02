#include "EliteDestructOsTierRender.h"

#include <cmath>
#include <iostream>

int main()
{
    const double rates[] = { 44100.0, 48000.0, 96000.0 };
    double worstJumpImprove = 1.0e9;

    for (double sr : rates)
    {
        const auto before =
            wave9090::test::measureDestructOsTierAutomation<wave9090::test::Pass7ControlRateTierVoiceManager> (sr);
        const auto after = wave9090::test::measureDestructOsTierAutomation<wave9090::engine::VoiceManager> (sr);
        const double jumpImprove = before.maxJumpVsSustainRmsDb - after.maxJumpVsSustainRmsDb;
        const double diffImprove = before.diffRmsVsSignalRmsDb - after.diffRmsVsSignalRmsDb;
        worstJumpImprove = std::min (worstJumpImprove, jumpImprove);

        constexpr double kMinJumpImproveDb = 1.0;
        if (jumpImprove < kMinJumpImproveDb)
        {
            std::cerr << "destruct OS tier jump improve sr=" << sr << " dB=" << jumpImprove << " before="
                      << before.maxJumpVsSustainRmsDb << " after=" << after.maxJumpVsSustainRmsDb << '\n';
            return EXIT_FAILURE;
        }
        if (diffImprove < 0.3)
        {
            std::cerr << "destruct OS tier diff improve sr=" << sr << " dB=" << diffImprove << '\n';
            return EXIT_FAILURE;
        }
    }

    std::cout << "DestructOsTierTests OK worst_jump_improve_dB=" << worstJumpImprove << '\n';
    return EXIT_SUCCESS;
}