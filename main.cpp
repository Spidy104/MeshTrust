#include <print>
#include <vector>
#include <format>
#include <ranges>
#include <algorithm> // Required for std::fill_n and std::min

#include "LinkTrust.h"
#include "MeshTrustCore.h"

// Simulation metrics tracking
struct SimMetrics {
    std::vector<uint8_t> confidence_history;
    int packets_received = 0;
    int packets_lost = 0;
    float avg_snr = 0.0f;
    float avg_tq = 0.0f;
    uint8_t min_confidence = 255;
    uint8_t max_confidence = 0;
};
void print_confidence_bar(const uint8_t confidence) {
    const int bars = confidence / 5;
    std::string progress_bar(20, '.'); // Pre-fill with dots
    std::fill_n(progress_bar.begin(), std::min(bars, 20), '#'); // Fill bars
    std::print("[{}] {:3d}% ", progress_bar, confidence);
}

// Helper to classify signal quality
constexpr std::string_view classify_snr(int8_t snr) {
    if (snr > 10) return "EXCELLENT";
    if (snr > 0) return "GOOD";
    if (snr > -10) return "FAIR";
    if (snr > -20) return "POOR";
    return "CRITICAL";
}

constexpr std::string_view classify_tq(uint8_t tq) {
    if (tq > 200) return "*****";
    if (tq > 150) return "**** ";
    if (tq > 100) return "***  ";
    if (tq > 50) return "**   ";
    return "*    ";
}

// Encapsulated Simulation Logic
void run_simulation(std::string_view title, float warm_start_ratio) {
    std::println("\n");
    std::println("+{:=>64}+", "");
    std::println("|{:^64}|", title);
    std::println("+{:=>64}+\n", "");

    // 1. Initialize Components
    ConfidenceEstimator<UrbanCanyonModel> engine(0x12345ULL);
    NetworkLogic::LinkEstimator link_monitor;
    SimMetrics metrics;

    if (warm_start_ratio > 0.0f) {
        link_monitor.warm_start(warm_start_ratio);
        std::println("[*] Config: Warm Start ACTIVE ({:.0f}% pre-fill)", warm_start_ratio * 100.0f);
    } else {
        std::println("[*] Config: COLD START (No history)");
    }
    
    // Hiker starts at 70m
    engine.init(70.0f, 0.0f, 30.0f);

    uint32_t seq_num = 1;
    float current_distance = 50.0f;

    std::println("[~] Simulation Phase: Distance-based Signal Degradation");
    std::println("{:-^67}", "");

    for (int t : std::views::iota(0, 21)) {
        current_distance += 20.0f;
        engine.predict(10.0f);

        bool packet_received = true;
        int8_t sim_snr = -120;
        std::string_view scenario = "Unknown";

        if (t < 5) {
            scenario = "Close Range";
            sim_snr = static_cast<int8_t>(UrbanCanyonModel::calculate_expected_snr(current_distance));
        }
        else if (t < 12) {
            scenario = "Mid Range";
            packet_received = (t % 2 == 0);
            sim_snr = static_cast<int8_t>(UrbanCanyonModel::calculate_expected_snr(current_distance));
        }
        else {
            scenario = "Far Range";
            packet_received = false;
        }

        uint8_t confidence = 0;
        uint8_t tq = 0;
        float rq = 0.0f;

        if (packet_received) {
            link_monitor.update(seq_num);
            tq = link_monitor.get_tq(sim_snr);
            rq = link_monitor.get_rq();

            Packet_Metadata pkg {
                .reported_lat = 0.0f,
                .reported_lon = 0.0f,
                .timestamp_ms = static_cast<uint32_t>(t * 10000),
                .rssi = static_cast<int16_t>(-90 + (sim_snr / 2)),
                .snr = sim_snr,
                .hop_count = 1,
                .bat_tq = tq
            };

            engine.update(pkg);
            metrics.packets_received++;
            metrics.avg_snr += sim_snr;
            metrics.avg_tq += tq;

            confidence = engine.get_confidence_score();

            std::print("T+{:3d}s | Dist:{:4.0f}m | {:<11} | RX SNR:{:3d}dB | TQ:{:3d} | ", 
                t * 10, current_distance, scenario, static_cast<int>(sim_snr), tq);
            print_confidence_bar(confidence);
            std::println("");
        }
        else {
            confidence = engine.get_confidence_score();
            metrics.packets_lost++;

            std::print("T+{:3d}s | Dist:{:4.0f}m | {:<11} | LOSS             |        | ", 
                 t * 10, current_distance, scenario);
            print_confidence_bar(confidence);
            std::println("");
        }
        
        metrics.confidence_history.push_back(confidence);
        seq_num++;
    }
}

// CASE 3: The "Teleportation" Attack (Security Validation)
void run_teleport_attack() {
    std::println("\n");
    std::println("+{:=>64}+", "");
    std::println("|{:^64}|", " CASE 3: TELEPORTATION ATTACK (Security Check) ");
    std::println("+{:=>64}+\n", "");

    ConfidenceEstimator<UrbanCanyonModel> engine(0xBADF00D); // Malicious seed?
    NetworkLogic::LinkEstimator link_monitor;
    
    // Start Trusted (Warm Start)
    uint32_t seq = 1000;
    link_monitor.warm_start(0.95f, seq); // Pre-warm with matching sequence
    engine.init(70.0f, 0.0f, 10.0f); // Tightly locked on 70m
    
    float real_distance = 70.0f;

    std::println("[!] ATTACK SIMULATION: Node Jumps 1000m in 1 Second");
    std::println("{:-^67}", "");

    for (int t : std::views::iota(0, 15)) {
        engine.predict(1.0f); // 1 Second time step

        // ATTACK TRIGGER at T=5s
        std::string status = "Normal";
        if (t == 5) {
            real_distance = 5000.0f; // INSTANT TELEPORT to 5km
            status = "** JUMP **";
        } else if (t > 5) {
            status = "Post-Jump";
        }

        // Physics with Clamping to prevent Overflow
        float raw_snr = UrbanCanyonModel::calculate_expected_snr(real_distance);
        int8_t snr = static_cast<int8_t>(std::clamp(raw_snr, -128.0f, 127.0f));
        
        // Link Logic
        seq++; // Increment BEFORE update to match gap logic
        link_monitor.update(seq);
        uint8_t tq = link_monitor.get_tq(snr);
        
        // Packet
        Packet_Metadata pkg {
            .timestamp_ms = static_cast<uint32_t>(t * 1000),
            .snr = snr,
            .hop_count = 1,
            .bat_tq = tq
        };

        engine.update(pkg);
        uint8_t conf = engine.get_confidence_score();

        std::print("T+{:2d}s | Dist:{:4.0f}m | {:<11} | SNR:{:4d}dB | TQ:{:3d} | ", 
            t, real_distance, status, snr, tq);
        print_confidence_bar(conf);
        std::println("");
    }
}

int main() {
    std::println(R"(
  __  __           _   _______             _   
 |  \/  |         | | |__   __|           | |  
 | \  / | ___  ___| |__  | |_ __ _   _ ___| |_ 
 | |\/| |/ _ \/ __| '_ \ | | '__| | | / __| __|
 | |  | |  __/\__ \ | | || | |  | |_| \__ \ |_ 
 |_|  |_|\___||___/_| |_||_|_|   \__,_|___/\__|
                                               
    >>> High-Fidelity Trust Simulation <<<
    )");

    // CASE 1: Warm Start
    run_simulation("CASE 1: WARM START (Ideal)", 0.95f);

    // CASE 2: Cold Start
    run_simulation("CASE 2: COLD START (No History)", 0.0f);
    
    // CASE 3: Surprise Attack
    run_teleport_attack();

    return 0;
}

