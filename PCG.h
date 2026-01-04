//
// Created by scien on 31-12-2025.
//

#ifndef MESHTRUST_PCG_H
#define MESHTRUST_PCG_H
#include <cstdint>
#include <limits>
#include <random>


/**
 * @brief Minimal PCG32 Implementation for Embedded Systems.
 * Derived from the official C++ implementation by Melissa O'Neill.
 * * Algorithm: PCG-XSH-RR (Xorshift High, Random Rotate)
 * State size: 64-bit
 * Output size: 32-bit
 * Period: 2^64
 */
struct PCG {
    // Satisfies C++20 Uniform Random Bit Generator concept
    using result_type = uint32_t;

    // --- State (8 Bytes) ---
    uint64_t state;
    uint64_t inc; // Stream selector (must be odd)

    // --- Constants from pcg_random.hpp ---
    // default_multiplier<uint64_t>
    static constexpr uint64_t MULTIPLIER = 6364136223846793005ULL;

    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return std::numeric_limits<result_type>::max(); }

    /**
     * @brief Initialize the generator.
     * @param init_state Seed (entropy).
     * @param init_seq Stream ID. Matches 'specific_stream' logic from reference.
     */
    explicit constexpr PCG(const uint64_t init_state = 0x853c49e6748fea9bULL,
                           const uint64_t init_seq = 0xda3e39cb94b95bdbULL)
        : state(0), inc((init_seq << 1u) | 1u)
    {
        step();           // Pre-advance 1
        state += init_state;
        step();           // Pre-advance 2
    }

    /**
     * @brief Advance the state (LCG Step).
     */
    constexpr void step() {
        state = state * MULTIPLIER + inc;
    }

    /**
     * @brief Generate next random number.
     * Implements xsh_rr_mixin from pcg_random.hpp
     */
    constexpr result_type operator()() {
        uint64_t old_state = state;
        step(); // Advance state

        // 1. Xorshift High (xsh_rr_mixin)
        // xshift = (topspare + xtypebits) / 2 = (5 + 32) / 2 = 18
        auto xorshifted = static_cast<uint32_t>(((old_state >> 18u) ^ old_state) >> 27u);

        // 2. Random Rotate
        // opbits = 5, so shift is 64 - 5 = 59
        const auto rot = static_cast<uint32_t>(old_state >> 59u);

        // 3. Manual Rotate Right (rotr) to avoid dependency
        return (xorshifted >> rot) | (xorshifted << (-rot & 31));
    }
};

// Verify Concept Compliance
static_assert(std::uniform_random_bit_generator<PCG>);


#endif //MESHTRUST_PCG_H