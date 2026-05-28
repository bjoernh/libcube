#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <variant>

namespace cube::detail {

using ParamValue = std::variant<bool, int, float, std::string>;

/// Immutable point-in-time set of parameter values plus the sequence number
/// at which it was taken. The render thread reads one of these per frame with
/// no locking — it cannot tear (spec §5.4 "atomic snapshot").
struct ParamSnapshot {
    std::map<std::string, ParamValue, std::less<>> values;
    std::uint64_t seq{0};
};

/// Live, mutex-guarded parameter store. The control-plane I/O thread writes
/// deltas here; the render thread takes a `snapshot()` once per frame.
class ParamStore {
public:
    ParamStore() = default;

    /// Set one value, bumping the sequence number.
    void set(std::string_view key, ParamValue value);
    /// Apply a batch atomically, bumping the sequence number once.
    void setMany(const std::map<std::string, ParamValue>& values);
    /// Seed a value without bumping the sequence (used during initial fetch).
    void seed(std::string_view key, ParamValue value);

    [[nodiscard]] ParamSnapshot snapshot() const;
    [[nodiscard]] std::uint64_t seq() const;

private:
    mutable std::mutex mutex_;
    std::map<std::string, ParamValue, std::less<>> values_;
    std::uint64_t seq_{0};
};

}  // namespace cube::detail
