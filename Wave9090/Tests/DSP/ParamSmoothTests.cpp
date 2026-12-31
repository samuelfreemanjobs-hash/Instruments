#include "EliteParamSmoothRender.h"

#include <cmath>
#include <iostream>

int main()
{
    constexpr double sr = 44100.0;

    const auto subBefore = wave9090::test::measureSubAutomationZipper<wave9090::test::Pass6MacroVoiceManager> (sr);
    const auto subAfter = wave9090::test::measureSubAutomationZipper<wave9090::engine::VoiceManager> (sr);

    constexpr double kMinSubDiffImproveDb = 1.4;
    constexpr double kMinSubJumpImproveDb = 3.0;

    const double subDiffImprove = subBefore.diffRmsVsSignalRmsDb - subAfter.diffRmsVsSignalRmsDb;
    const double subJumpImprove = subBefore.maxJumpVsSustainRmsDb - subAfter.maxJumpVsSustainRmsDb;

    if (subDiffImprove < kMinSubDiffImproveDb)
    {
        std::cerr << "pass7 sub automation diff improve=" << subDiffImprove << " dB (need " << kMinSubDiffImproveDb
                  << ") before=" << subBefore.diffRmsVsSignalRmsDb << " after=" << subAfter.diffRmsVsSignalRmsDb << '\n';
        return EXIT_FAILURE;
    }
    if (subJumpImprove < kMinSubJumpImproveDb)
    {
        std::cerr << "pass7 sub automation jump improve=" << subJumpImprove << " dB (need " << kMinSubJumpImproveDb
                  << ") before=" << subBefore.maxJumpVsSustainRmsDb << " after=" << subAfter.maxJumpVsSustainRmsDb << '\n';
        return EXIT_FAILURE;
    }

    const auto resBefore = wave9090::test::measureResAutomationZipper<wave9090::test::Pass7RawTanhVoiceManager> (sr);
    const auto resAfter = wave9090::test::measureResAutomationZipper<wave9090::engine::VoiceManager> (sr);

    constexpr double kMinResBlockEdgeImproveDb = 0.35;

    const double resBlockEdgeImprove =
        resBefore.blockEdgeMaxJumpVsSustainRmsDb - resAfter.blockEdgeMaxJumpVsSustainRmsDb;

    if (resBlockEdgeImprove < kMinResBlockEdgeImproveDb)
    {
        std::cerr << "pass8 res block-edge improve=" << resBlockEdgeImprove << " dB (need " << kMinResBlockEdgeImproveDb
                  << ") before=" << resBefore.blockEdgeMaxJumpVsSustainRmsDb
                  << " after=" << resAfter.blockEdgeMaxJumpVsSustainRmsDb << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "ParamSmoothTests OK sub_diff_improve_dB=" << subDiffImprove
              << " sub_jump_improve_dB=" << subJumpImprove << " res_block_edge_improve_dB=" << resBlockEdgeImprove
              << '\n';
    return EXIT_SUCCESS;
}