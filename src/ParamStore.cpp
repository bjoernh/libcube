#include "ParamStore.h"

#include <string>
#include <utility>

namespace cube::detail {

void ParamStore::set(std::string_view key, ParamValue value) {
    const std::lock_guard<std::mutex> lock(mutex_);
    values_.insert_or_assign(std::string{key}, std::move(value));
    ++seq_;
}

void ParamStore::setMany(const std::map<std::string, ParamValue>& values) {
    const std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [k, v] : values) {
        values_.insert_or_assign(k, v);
    }
    ++seq_;
}

void ParamStore::seed(std::string_view key, ParamValue value) {
    const std::lock_guard<std::mutex> lock(mutex_);
    values_.insert_or_assign(std::string{key}, std::move(value));
}

ParamSnapshot ParamStore::snapshot() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return ParamSnapshot{.values = values_, .seq = seq_};
}

std::uint64_t ParamStore::seq() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return seq_;
}

}  // namespace cube::detail
