#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <limits>

#include "../LinkTrust.h"
#include "../MeshTrustCore.h"
#include "../PCG.h"

TEST_CASE("LinkEstimator starts empty and initializes on first packet", "[link]") {
    NetworkLogic::LinkEstimator estimator;

    REQUIRE(estimator.get_rq() == 0.0f);

    estimator.update(42);

    REQUIRE(estimator.initialized);
    REQUIRE(estimator.last_seq == 42U);
    REQUIRE(estimator.history_window == 1U);
    REQUIRE(estimator.get_rq() == Catch::Approx(1.0f / NetworkLogic::WINDOW_SIZE));
}

TEST_CASE("LinkEstimator warm start clamps fill ratio safely", "[link]") {
    NetworkLogic::LinkEstimator estimator;

    estimator.warm_start(1.0f, 100);

    REQUIRE(estimator.initialized);
    REQUIRE(estimator.last_seq == 100U);
    REQUIRE(estimator.history_window == std::numeric_limits<uint32_t>::max());
    REQUIRE(estimator.get_rq() == Catch::Approx(1.0f));
}

TEST_CASE("LinkEstimator records sequence gaps as packet loss", "[link]") {
    NetworkLogic::LinkEstimator estimator;

    estimator.update(10);
    estimator.update(13);

    REQUIRE(estimator.last_seq == 13U);
    REQUIRE(estimator.history_window == 0b1001U);
    REQUIRE(estimator.get_rq() == Catch::Approx(2.0f / NetworkLogic::WINDOW_SIZE));
}

TEST_CASE("LinkEstimator penalizes weak SNR links", "[link]") {
    NetworkLogic::LinkEstimator estimator;
    estimator.warm_start(0.5f);

    const uint8_t stable_signal_tq = estimator.get_tq(10);
    const uint8_t weak_signal_tq = estimator.get_tq(-10);

    REQUIRE(stable_signal_tq == 127U);
    REQUIRE(weak_signal_tq < stable_signal_tq);
    REQUIRE(weak_signal_tq == 31U);
}

TEST_CASE("Urban canyon signal decays with distance", "[physics]") {
    const float close_snr = UrbanCanyonModel::calculate_expected_snr(70.0f);
    const float mid_snr = UrbanCanyonModel::calculate_expected_snr(170.0f);
    const float far_snr = UrbanCanyonModel::calculate_expected_snr(5000.0f);

    REQUIRE(close_snr > mid_snr);
    REQUIRE(mid_snr > far_snr);
    REQUIRE(static_cast<int8_t>(close_snr) == 9);
}

TEST_CASE("PCG is deterministic for a fixed seed", "[rng]") {
    PCG first(0x12345ULL);
    PCG second(0x12345ULL);

    for (int i = 0; i < 16; ++i) {
        REQUIRE(first() == second());
    }
}

TEST_CASE("ConfidenceEstimator starts uncertain and gains confidence from trusted matching packets", "[confidence]") {
    ConfidenceEstimator<UrbanCanyonModel> estimator(0x12345ULL);
    estimator.init(70.0f, 0.0f, 10.0f);

    REQUIRE(estimator.get_confidence_score() == 0U);

    const Packet_Metadata packet {
        .timestamp_ms = 0,
        .snr = static_cast<int8_t>(UrbanCanyonModel::calculate_expected_snr(70.0f)),
        .hop_count = 1,
        .bat_tq = 255
    };

    estimator.update(packet);

    REQUIRE(estimator.get_confidence_score() > 0U);
}
