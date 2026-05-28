#include "ParamStore.h"

#include <cube/Errors.h>
#include <cube/Params.h>

#include <string>
#include <variant>

namespace cube {

namespace {

template <typename T>
[[nodiscard]] T extract(const detail::ParamSnapshot& snap, std::string_view key) {
    const auto it = snap.values.find(key);
    if (it == snap.values.end()) {
        throw UnknownParamError{"unknown parameter: " + std::string{key}};
    }
    if (const auto* p = std::get_if<T>(&it->second)) {
        return *p;
    }
    throw UnknownParamError{"parameter " + std::string{key} + " has a different type"};
}

}  // namespace

Params::Params() : snapshot_(std::make_shared<const detail::ParamSnapshot>()) {}

Params::Params(std::shared_ptr<const detail::ParamSnapshot> snapshot) noexcept
    : snapshot_(std::move(snapshot)) {}

bool Params::getBool(std::string_view key) const { return extract<bool>(*snapshot_, key); }
int Params::getInt(std::string_view key) const { return extract<int>(*snapshot_, key); }
float Params::getFloat(std::string_view key) const { return extract<float>(*snapshot_, key); }
std::string Params::getString(std::string_view key) const {
    return extract<std::string>(*snapshot_, key);
}

std::uint64_t Params::seq() const noexcept { return snapshot_->seq; }

}  // namespace cube
