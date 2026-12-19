#ifndef RANDOM_GENERATOR_H
#define RANDOM_GENERATOR_H

#include <cstdint>
#include <random>
#include <type_traits>

class RandomGenerator {
public:
    explicit RandomGenerator(std::uint64_t seed) : engine_(seed) {}

    RandomGenerator() {
        std::random_device random;
        
        const std::uint64_t seed = (static_cast<std::uint64_t>(random()) << 32) | random();
        engine_.seed(seed);
    }

    RandomGenerator(const RandomGenerator&) = delete;

    RandomGenerator& operator=(const RandomGenerator&) = delete;

    template<typename T>
    T next() {
        if constexpr (std::is_floating_point_v<T>) {
            return std::uniform_real_distribution<T>(T{0}, T{1})(engine_);
        } else if constexpr (std::is_same_v<T, bool>) {
            return (engine_() & 1) != 0;
        } else {
            return static_cast<T>(engine_());
        }
    }

    template<typename T>
    T next(T min, T max) {
        if constexpr (std::is_floating_point_v<T>) {
            return std::uniform_real_distribution<T>(min, max)(engine_);
        } else if constexpr (std::is_unsigned_v<T>) {
            return static_cast<T>(std::uniform_int_distribution<std::uint64_t>(min, max)(engine_));
        } else {
            return static_cast<T>(std::uniform_int_distribution<std::int64_t>(min, max)(engine_));
        }
    }

private:
    std::mt19937_64 engine_;
};

#endif // RANDOM_GENERATOR_H
