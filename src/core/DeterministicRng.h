#pragma once

#include <cstdint>
#include <algorithm>
#include <vector>

namespace flipdna
{

// Deterministic SplitMix64 + xoshiro256** PRNG for 100% reproducible flips across platforms.
class DeterministicRng
{
public:
    explicit DeterministicRng (uint64_t seed = 429187ULL)
    {
        reseed (seed);
    }

    void reseed (uint64_t seed)
    {
        uint64_t x = seed + 0x9E3779B97F4A7C15ULL;
        for (int i = 0; i < 4; ++i)
        {
            x += 0x9E3779B97F4A7C15ULL;
            uint64_t z = x;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            state[i] = z ^ (z >> 31);
        }
    }

    uint64_t nextUint64()
    {
        const uint64_t result = rotl (state[1] * 5ULL, 7) * 9ULL;
        const uint64_t t = state[1] << 17;

        state[2] ^= state[0];
        state[3] ^= state[1];
        state[1] ^= state[2];
        state[0] ^= state[3];
        state[2] ^= t;
        state[3] = rotl (state[3], 45);
        return result;
    }

    // Uniform [0.0, 1.0)
    double nextDouble()
    {
        return static_cast<double> (nextUint64() >> 11) * (1.0 / 9007199254740992.0);
    }

    float nextFloat()
    {
        return static_cast<float> (nextDouble());
    }

    // Uniform [minVal, maxVal]
    float nextRange (float minVal, float maxVal)
    {
        return minVal + nextFloat() * (maxVal - minVal);
    }

    // Uniform integer in [minInclusive, maxInclusive]
    int nextInt (int minInclusive, int maxInclusive)
    {
        if (maxInclusive <= minInclusive)
            return minInclusive;
        const uint64_t span = static_cast<uint64_t> (maxInclusive - minInclusive + 1);
        return minInclusive + static_cast<int> (nextUint64() % span);
    }

    bool chance (double probability)
    {
        return nextDouble() < std::clamp (probability, 0.0, 1.0);
    }

    int weightedPick (const std::vector<float>& weights)
    {
        if (weights.empty())
            return -1;
        double sum = 0.0;
        for (float w : weights)
            sum += std::max (0.0f, w);
        if (sum <= 1.0e-12)
            return nextInt (0, static_cast<int> (weights.size()) - 1);
        double r = nextDouble() * sum;
        double acc = 0.0;
        for (size_t i = 0; i < weights.size(); ++i)
        {
            acc += std::max (0.0f, weights[i]);
            if (r <= acc)
                return static_cast<int> (i);
        }
        return static_cast<int> (weights.size()) - 1;
    }

private:
    static inline uint64_t rotl (uint64_t x, int k)
    {
        return (x << k) | (x >> (64 - k));
    }

    uint64_t state[4] {};
};

} // namespace flipdna
