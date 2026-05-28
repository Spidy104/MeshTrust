#ifndef MESHTRUST_MESHTRUSTCORE_H
#define MESHTRUST_MESHTRUSTCORE_H
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <concepts>
#include <span>
#include <numeric>
#include <random>

#include "PCG.h"

namespace Config {
    inline constexpr auto MAX_PARTICLES = 512UZ;
    inline constexpr float WALKING_SPEED_MPS = 1.5f; // meters per second
    inline constexpr float MAX_GRID_SIZE = 2000.0f; // meters
    inline constexpr float TX_POWER_DBM = 20.0f;
    inline constexpr float NOISE_FLOOR_DBM = -120.0f;
    inline constexpr float LORA_FREQUENCY_MHZ = 915.0f;
    inline constexpr float FSPL_REFERENCE_DB = 27.55f;
    inline constexpr float WEIGHT_FLOOR = 1e-4f;
    inline constexpr float WEIGHT_EPSILON = 1e-9f;
    inline constexpr float SIGMA_MIN = 1.5f;
    inline constexpr float SIGMA_MAX = 25.0f;
    inline constexpr float WEIGHT_DECAY_RATE = 0.85f;
    inline constexpr float HOP_PENALTY_BASE = 0.8f;
}

struct Particle {
    float x {0.0f};
    float y {0.0f};
    float weight {0.0f};
};

struct Packet_Metadata {
    float reported_lat {0.0f};
    float reported_lon {0.0f};
    uint32_t timestamp_ms {0};
    int16_t rssi {0};
    int8_t snr {0};
    uint8_t hop_count {0};
    uint8_t bat_tq {0};
};


template <typename T>
concept PhysicsModel = requires(float distance) {
    { T::calculate_expected_snr(distance) } -> std::convertible_to<float>;
    { T::name() } -> std::same_as<const char*>;
};

struct SubUrbanModel {
    static constexpr const char* name() {
        return "Walfish-Bertoni (Lite)";
    }
    static constexpr float SYSTEM_LOSS_DB = 50.0f;

    static float calculate_expected_snr(float dist_m) {
        dist_m = std::max(dist_m, 1.0f);
        float path_loss = 20.0f * std::log10(dist_m)
            + 20.0f * std::log10(Config::LORA_FREQUENCY_MHZ)
            - Config::FSPL_REFERENCE_DB;
        path_loss += dist_m * 0.08f;
        return Config::TX_POWER_DBM - path_loss - Config::NOISE_FLOOR_DBM - SYSTEM_LOSS_DB;
    }
};

struct UrbanCanyonModel {
    static constexpr const char* name() { return "Deep Urban Canyon"; }
    static constexpr float SYSTEM_LOSS_DB = 44.0f;

    static float calculate_expected_snr(float dist_m) {
        dist_m = std::max(1.0f, dist_m);
        float path_loss = 20.0f * std::log10(dist_m)
            + 20.0f * std::log10(Config::LORA_FREQUENCY_MHZ)
            - Config::FSPL_REFERENCE_DB;
        path_loss += dist_m * 0.25f; // Heavy penalty
        return Config::TX_POWER_DBM - path_loss - Config::NOISE_FLOOR_DBM - SYSTEM_LOSS_DB;
    }
};

template <PhysicsModel Phys>
class ConfidenceEstimator {
public:
    explicit ConfidenceEstimator(const uint64_t seed = 0xDEADBEEF) : rng(seed) {}

    void init(const float start_x, const float start_y, const float uncertainty_radius) {
        std::uniform_real_distribution dist(0.0f, 1.0f);
        std::ranges::for_each(particles, [&](Particle& p) {
            p.x = start_x + (dist(rng) - 0.5f) * 2.0f * uncertainty_radius;
            p.y = start_y + (dist(rng) - 0.5f) * 2.0f * uncertainty_radius;
            p.weight = 1.0f / static_cast<float>(Config::MAX_PARTICLES);
        });
        is_initialized = true;
    }

    void predict(const float dt_seconds) {
        if (!is_initialized) return;
        const float diffusion_distance = Config::WALKING_SPEED_MPS * dt_seconds;
        std::uniform_int_distribution coin_flip(0, 1);
        std::uniform_real_distribution jitter(-0.5f, 0.5f);

        std::ranges::for_each(particles, [&](Particle& p) {
            // Spatial diffusion
            if (coin_flip(rng)) { p.x += jitter(rng) * diffusion_distance; }
            else { p.y += jitter(rng) * diffusion_distance; }
            p.x = std::clamp(p.x, 0.0f, Config::MAX_GRID_SIZE);
            p.y = std::clamp(p.y, 0.0f, Config::MAX_GRID_SIZE);
            const float uniform_weight = 1.0f / static_cast<float>(Config::MAX_PARTICLES);
            p.weight = std::lerp(uniform_weight, p.weight, Config::WEIGHT_DECAY_RATE);
        });
        update_confidence_stats();
    }

    // Recalculate ESS and Confidence
    void update_confidence_stats() {
        const float sum_sq = std::transform_reduce(
            particles.begin(), particles.end(),
            0.0f,
            std::plus<> {},
            [](const Particle& p) { return p.weight * p.weight; });

        effective_sample_size = (sum_sq > Config::WEIGHT_EPSILON)
            ? (1.0f / sum_sq)
            : static_cast<float>(Config::MAX_PARTICLES);

        const float N = static_cast<float>(Config::MAX_PARTICLES);
        const float conf = (N - effective_sample_size) / (N - 1.0f);
        current_confidence = static_cast<uint8_t>(std::clamp(conf * 100.0f, 0.0f, 100.0f));
    }

    void update(const Packet_Metadata& packet) {
        if (!is_initialized) return;
        float total_weight {0.0f};

        const float tq_normalized = static_cast<float>(packet.bat_tq) / 255.0f;
        const float sigma = std::lerp(Config::SIGMA_MAX, Config::SIGMA_MIN, tq_normalized);
        const float sigma_sq = sigma * sigma;

        for (auto& p : particles) {
            float dist = std::hypotf(p.x, p.y);
            const float expected_snr = Phys::calculate_expected_snr(dist);
            const float snr_delta = std::abs(expected_snr - static_cast<float>(packet.snr));
            const float w_phys = std::expf(-(snr_delta * snr_delta) / (2.0f * sigma_sq)) + Config::WEIGHT_FLOOR;
            const float w_hop = std::powf(Config::HOP_PENALTY_BASE, static_cast<float>(packet.hop_count));
            p.weight *= (w_phys * w_hop);
            total_weight += p.weight;
        }

        if (total_weight > Config::WEIGHT_EPSILON) {
            float inv_weight {1.0f / total_weight};
            std::ranges::for_each(particles, [inv_weight](auto& p){ p.weight *= inv_weight; });
        } else {
            float uniform = 1.0f / static_cast<float>(Config::MAX_PARTICLES);
            std::ranges::for_each(particles, [uniform](auto& p){ p.weight = uniform; });
        }

        update_confidence_stats();
        if (effective_sample_size < (static_cast<float>(Config::MAX_PARTICLES) / 4.0f)) {
            resample();
        }
    }

    [[nodiscard]] std::span<const Particle> get_particles_view() const {
        return particles;
    }

    uint8_t get_confidence_score() const {
        return current_confidence;
    }

private:
    std::array<Particle, Config::MAX_PARTICLES> particles;
    bool is_initialized {false};
    PCG rng {};
    float effective_sample_size {static_cast<float>(Config::MAX_PARTICLES)};
    uint8_t current_confidence {0};

    void resample() {
        std::array<Particle, Config::MAX_PARTICLES> new_particles;
        std::uniform_real_distribution dist(0.0f, 1.0f / static_cast<float>(Config::MAX_PARTICLES));

        const float r = dist(rng);
        float c = particles[0].weight;
        size_t i = 0;

        for (size_t m = 0; m < Config::MAX_PARTICLES; m++) {
            const float u = r + static_cast<float>(m) / static_cast<float>(Config::MAX_PARTICLES);
            while (u > c && i < Config::MAX_PARTICLES - 1) {
                i++;
                c += particles[i].weight;
            }
            new_particles[m] = particles[i];
            new_particles[m].weight = 1.0f / static_cast<float>(Config::MAX_PARTICLES);
        }
        particles = new_particles;
    }
};

#endif //MESHTRUST_MESHTRUSTCORE_H