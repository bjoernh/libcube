#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace cube {

namespace detail {
struct ParamSnapshot;
}

/// Read-only view of the atomic parameter snapshot the render thread holds
/// for the current frame. Reads never lock and never tear.
class Params {
public:
    Params();
    explicit Params(std::shared_ptr<const detail::ParamSnapshot> snapshot) noexcept;
    Params(const Params&) = default;
    Params(Params&&) noexcept = default;
    Params& operator=(const Params&) = default;
    Params& operator=(Params&&) noexcept = default;
    ~Params() = default;

    /// Throws UnknownParamError if the key is absent or has a different type.
    [[nodiscard]] bool        getBool(std::string_view key) const;
    [[nodiscard]] int         getInt(std::string_view key) const;
    [[nodiscard]] float       getFloat(std::string_view key) const;
    [[nodiscard]] std::string getString(std::string_view key) const;

    /// Monotonic per-app sequence number; bumps on every set / preset.load.
    [[nodiscard]] std::uint64_t seq() const noexcept;

private:
    std::shared_ptr<const detail::ParamSnapshot> snapshot_;
};

}  // namespace cube
