#include "Randomizer.hpp"
#include <algorithm>

namespace CrashSimulator {

Randomizer::Randomizer(unsigned int seed) 
    : seed_(seed), rng_(seed_) {
    initializeDefaultWeights();
}

void Randomizer::initializeDefaultWeights() {
    // IMPORTANT: must match CrashCategory enum order exactly (18 entries = COUNT)
    category_weights_ = {
        0.10,  //  0 SEGMENTATION_FAULT
        0.07,  //  1 DIVISION_BY_ZERO
        0.06,  //  2 ILLEGAL_INSTRUCTION
        0.07,  //  3 STACK_OVERFLOW
        0.07,  //  4 HEAP_CORRUPTION
        0.04,  //  5 DEADLOCK
        0.06,  //  6 ASSERTION_FAILURE
        0.06,  //  7 RANDOM_MATH_FAULT
        0.05,  //  8 SYSTEM_CALL_FAILURE
        0.05,  //  9 ACCESS_VIOLATION
        0.04,  // 10 INVALID_HANDLE
        0.05,  // 11 STACK_BUFFER_OVERFLOW
        0.06,  // 12 BUS_ERROR
        0.06,  // 13 DOUBLE_FREE
        0.06,  // 14 USE_AFTER_FREE
        0.07,  // 15 ABORT
        0.05,  // 16 KILL_SIGNAL
        0.05   // 17 TIMEOUT
    };
    // Sanity check: weights.size() must equal CrashCategory::COUNT (18)
    // Total = 1.02 → discrete_distribution normalise automatiquement
}

void Randomizer::setCategoryWeights(const std::vector<double>& weights) {
    if (weights.size() == static_cast<size_t>(CrashCategory::COUNT)) {
        category_weights_ = weights;
    }
}

CrashCategory Randomizer::getRandomCrashCategory() {
    std::discrete_distribution<> dist(category_weights_.begin(), category_weights_.end());
    return static_cast<CrashCategory>(dist(rng_));
}

int Randomizer::getRandomRecursionDepth(int minDepth, int maxDepth) {
    std::uniform_int_distribution<int> dist(minDepth, maxDepth);
    return dist(rng_);
}

size_t Randomizer::getRandomMemorySize(size_t minSize, size_t maxSize) {
    std::uniform_int_distribution<size_t> dist(minSize, maxSize);
    return dist(rng_);
}

void* Randomizer::getRandomPointer() {
    std::uniform_int_distribution<uintptr_t> dist(1, UINTPTR_MAX - 1);
    return reinterpret_cast<void*>(dist(rng_));
}

int Randomizer::getRandomIntensity(int minIntensity, int maxIntensity) {
    std::uniform_int_distribution<int> dist(minIntensity, maxIntensity);
    return dist(rng_);
}

uint32_t Randomizer::getRandomExceptionCode() {
    std::vector<uint32_t> exception_codes = {
        0xC0000005,  // EXCEPTION_ACCESS_VIOLATION
        0xC0000094,  // EXCEPTION_INT_DIVIDE_BY_ZERO
        0xC0000095,  // EXCEPTION_INT_OVERFLOW
        0xC000001D,  // EXCEPTION_ILLEGAL_INSTRUCTION
        0xC00000FD,  // EXCEPTION_STACK_OVERFLOW
        0xC0000374,  // HEAP_CORRUPTION
        0x40010006   // ASSERTION_FAILURE
    };
    std::uniform_int_distribution<size_t> dist(0, exception_codes.size() - 1);
    return exception_codes[dist(rng_)];
}

} // namespace CrashSimulator