#include "SchemaLoader.h"

#include <cube/Errors.h>

#include <tomlplusplus/toml.hpp>

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace cube::detail {

namespace {

// Read a parameter's default as the type its `type` field declares. TOML
// distinguishes integer and floating literals, so a float param defaulted as
// `1` is read via the integer fallback.
void seedParam(ParamStore& store, const std::string& key, std::string_view type,
               const toml::node& def) {
    if (type == "bool") {
        store.seed(key, def.value_or(false));
    } else if (type == "int") {
        store.seed(key, static_cast<int>(def.value_or<std::int64_t>(0)));
    } else if (type == "float") {
        if (const auto d = def.value<double>()) {
            store.seed(key, static_cast<float>(*d));
        } else {
            store.seed(key, static_cast<float>(def.value_or<std::int64_t>(0)));
        }
    } else if (type == "string" || type == "enum") {
        store.seed(key, def.value_or(std::string{}));
    }
    // color / vec2 / vec3: not representable in ParamStore's scalar variant;
    // skipped (apps read those through dedicated accessors in a later wave).
}

// Seed every [params.NAME] table's typed default into the store.
void seedFromTable(const toml::table& root, ParamStore& store) {
    const auto* params = root["params"].as_table();
    if (params == nullptr) {
        return;  // no [params.*] tables — app has no parameters
    }
    for (const auto& [name, node] : *params) {
        const auto* def = node.as_table();
        if (def == nullptr) {
            continue;
        }
        const auto type = (*def)["type"].value<std::string>();
        const toml::node* defaultNode = def->get("default");
        if (type.has_value() && defaultNode != nullptr) {
            seedParam(store, std::string{name.str()}, *type, *defaultNode);
        }
    }
}

}  // namespace

std::optional<std::string> findSchemaPath() {
    if (const char* env = std::getenv("CUBE_SCHEMA_PATH"); env != nullptr && env[0] != '\0') {
        return std::string{env};
    }
    std::error_code ec;
    if (std::filesystem::exists("schema.toml", ec)) {
        return std::string{"schema.toml"};
    }
    return std::nullopt;
}

void seedFromSchemaToml(std::string_view tomlText, ParamStore& store) {
    try {
        seedFromTable(toml::parse(tomlText), store);
    } catch (const toml::parse_error& e) {
        throw SchemaParseError{std::string{"schema.toml parse error: "} + e.description().data()};
    }
}

void seedFromSchemaFile(ParamStore& store) {
    const std::optional<std::string> path = findSchemaPath();
    if (!path.has_value()) {
        return;
    }
    try {
        seedFromTable(toml::parse_file(*path), store);
    } catch (const toml::parse_error& e) {
        throw SchemaParseError{"schema.toml (" + *path + ") parse error: " +
                               e.description().data()};
    }
}

}  // namespace cube::detail
