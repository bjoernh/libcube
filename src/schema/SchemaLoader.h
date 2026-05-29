#pragma once

#include "ParamStore.h"

#include <optional>
#include <string>
#include <string_view>

namespace cube::detail {

// SdlBackend parameter seeding (spec §5.3, Wave A #9). With no cubed to answer
// describe/get-all, the SDL dev path seeds the ParamStore with the defaults
// declared in the app's schema.toml so params().getFloat(...) works locally.
// Parses the same [params.NAME] {type, default} shape cubed reads.

/// Resolve the schema path: $CUBE_SCHEMA_PATH, else ./schema.toml if it exists,
/// else nullopt (an app may legitimately have no parameters).
[[nodiscard]] std::optional<std::string> findSchemaPath();

/// Seed `store` from schema.toml text. Throws SchemaParseError on malformed
/// TOML. Unknown/odd param types are skipped.
void seedFromSchemaToml(std::string_view tomlText, ParamStore& store);

/// Read `findSchemaPath()` (if any) and seed `store`. No-op when no schema is
/// found. Throws SchemaParseError if a found schema cannot be parsed.
void seedFromSchemaFile(ParamStore& store);

}  // namespace cube::detail
