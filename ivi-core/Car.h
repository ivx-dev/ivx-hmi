#pragma once

namespace ivx {

// Whether the car stands, as State Management has it. Not known is not parked.
enum class CarState { Unknown, Parked, Ready, Driving };

}  // namespace ivx
