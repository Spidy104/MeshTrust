#ifndef MESHTRUST_LINKTRUST_H
#define MESHTRUST_LINKTRUST_H
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace NetworkLogic {
    inline constexpr int WINDOW_SIZE = 32; // Track last 32 packets
    /**
     * @brief Passive Link Quality Estimator (BATMAN-IV Inspired)
     * Tracks sequence numbers to detect packet loss without active pinging.
     */
    class LinkEstimator {
    public:
        // Window of received packets (1 = received, 0 = missed)
        // LSB is most recent.
        uint32_t history_window = 0;
        uint32_t last_seq = 0;
        bool initialized = false;

        /**
         * @brief Warm start: Pre-fill history window with good packets
         * Useful for short simulations where we want to skip the "cold start" phase.
         * @param fill_ratio Percentage of window to pre-fill (0.0 to 1.0)
         */
        void warm_start(const float fill_ratio = 0.75f, uint32_t start_seq = 0) {
            // Fill lower bits with 1s (received packets)
            const int bits_to_set = static_cast<int>(WINDOW_SIZE * std::clamp(fill_ratio, 0.0f, 1.0f));
            history_window = bits_to_set == WINDOW_SIZE
                ? std::numeric_limits<uint32_t>::max()
                : ((1U << bits_to_set) - 1U);  // Create mask with N lower bits set
            last_seq = start_seq;
            initialized = true;
        }

        /**
         * @brief Process a new packet sequence number.
         * @param seq_num The 'id' of the packet from the mesh header.
         */
        void update(const uint32_t seq_num) {
            if (!initialized) {
                last_seq = seq_num;
                history_window = 1; // Mark current as received
                initialized = true;
                return;
            }
            // Calculate gap (handling uint32 wrapping roughly)
            if (int32_t gap = seq_num - last_seq; gap == 0) {
                return;
            }
            else if (gap > 0 && gap < WINDOW_SIZE) {
                const int shift_amount = std::min(gap, WINDOW_SIZE - 1);
                history_window <<= shift_amount;
                // Mark the newest bit as 1 (received)
                history_window |= 1;
                last_seq = seq_num;
            }
            else if (gap >= WINDOW_SIZE) {
                // Huge gap (network outage): Reset window
                history_window = 1;
                last_seq = seq_num;
            }
            // (Negative gap implies out-of-order packet; ignored for simple sliding window)
        }
        /**
         * @brief Calculate 'Receive Quality' (RQ)
         * @return 0.0 to 1.0 (Percentage of packets received in window)
         */
        constexpr float get_rq() const {
            if (history_window == 0) return 0.0f;
            // C++20: efficient hardware population count
            const int received = std::popcount(history_window);
            return static_cast<float>(received) / WINDOW_SIZE;
        }
        /**
         * @brief Get BATMAN TQ Score (0-255)
         * Combines Packet Loss (RQ) with an Asymmetry Penalty.
         * * @param snr The SNR of the latest packet (dB)
         */
        uint8_t get_tq(const int8_t snr) const {
            const float rq = get_rq();

            // BATMAN IV Asymmetry Penalty Logic:
            // If SNR is low (< -5 dB), the link is likely unstable/asymmetric.
            // Apply cubic penalty to emphasize the poor signal quality.
            float tq_score = rq;
            if (snr < -5) {
                tq_score = rq * std::powf(rq, 2.0f);  // Equivalent to rq^3
            }
            return static_cast<uint8_t>(std::clamp(tq_score * 255.0f, 0.0f, 255.0f));
        }
    };
}// namespace NetworkLogic





#endif //MESHTRUST_LINKTRUST_H