#pragma once

#include <cstdint>

namespace cube {

class Midi {
public:
    struct Event {
        enum class Type : std::uint8_t { Note, ControlChange, ProgramChange };
        Type type{Type::Note};
        int channel{1};
        int data1{0};
        int data2{0};
    };

    Midi() noexcept = default;

    [[nodiscard]] bool isAvailable() const noexcept;
    /// Returns true and fills `out` if an event is available, false otherwise.
    bool poll(Event& out) noexcept;
};

}  // namespace cube
