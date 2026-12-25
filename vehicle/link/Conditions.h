#pragma once

// What is refused as the car is now (the table: nina-narratives, ontology/fields/car-conditions.yaml; the owner's words stand there).
// One place for everybody who sets: a card, Nina's deed, a plugin that comes later. A person at the handle and the car's own button
// are not asked. The vehicle's own protection stays above it.

#include "Readings.h"

#include <cstdint>
#include <string_view>

namespace ivx::vehicle {

// As State Management says it. Ready: it stands and is not parked. Nobody has said: Unknown, and that is never as good as parked.
enum class Car : uint8_t { Unknown, Parked, Ready, Driving };

namespace conditions {

enum class Shape : uint8_t { Switch, YesOpens, YesShuts, Place };
struct Held {
    std::string_view path;
    Shape shape;
    uint8_t open, shut;  // a bit for each state in which it is refused
};
constexpr uint8_t in(Car car) { return uint8_t(1u << unsigned(car)); }

inline constexpr Held All[] = {
#include "CarConditions.inc"
};

constexpr const Held* of(std::string_view path) {
    for (const auto& one : All)
        if (one.path == path) return &one;
    return nullptr;
}

// Whether this value for this row is refused while the car is so. What cannot be told apart is refused if either deed is: nobody has
// said which end of a place is the open one.
inline bool refused(const Row& row, float value, Car car) {
    const auto* held = of(row.path);
    if (!held) return false;
    const bool open = held->open & in(car), shut = held->shut & in(car);
    switch (held->shape) {
        case Shape::Switch: {
            if (row.kind != Kind::Word || !(value >= 0) || size_t(value) >= row.words.size()) break;
            const auto word = row.words[size_t(value)];
            if (word == "INACTIVE") return false;  // it stops what moves
            if (word == "OPEN" || word == "ONE_SHOT_OPEN" || word == "TILT_UP") return open;
            if (word == "CLOSE" || word == "ONE_SHOT_CLOSE" || word == "TILT_DOWN") return shut;
            break;
        }
        case Shape::YesOpens:
        case Shape::YesShuts:
            if (row.kind == Kind::Switch) return (value != 0) == (held->shape == Shape::YesOpens) ? open : shut;
            break;
        case Shape::Place: break;
    }
    return open || shut;
}

}  // namespace conditions
}  // namespace ivx::vehicle
