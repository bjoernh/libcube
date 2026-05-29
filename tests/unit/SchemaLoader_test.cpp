// Wave A #9 — seed ParamStore from a schema.toml so SdlBackend params work
// without cubed. Drives the parser directly (no files, no SDL).

#include "ParamStore.h"
#include "schema/SchemaLoader.h"

#include <cube/Errors.h>

#include <gtest/gtest.h>

#include <string>
#include <variant>

namespace {

using cube::detail::ParamStore;
using cube::detail::seedFromSchemaToml;

constexpr const char* kSchema = R"(
schema_version = 1

[params.speed]
key = "speed"
type = "float"
default = 0.5
min = 0.0
max = 1.0

[params.spawnRate]
key = "spawnRate"
type = "int"
default = 4

[params.audio]
key = "audio"
type = "bool"
default = true

[params.palette]
key = "palette"
type = "string"
default = "neon"

[params.gain]
key = "gain"
type = "float"
default = 1
)";

TEST(SchemaLoader, seedsTypedDefaults) {
    ParamStore store;
    seedFromSchemaToml(kSchema, store);
    const auto snap = store.snapshot();

    ASSERT_TRUE(snap.values.contains("speed"));
    EXPECT_FLOAT_EQ(std::get<float>(snap.values.at("speed")), 0.5F);
    EXPECT_EQ(std::get<int>(snap.values.at("spawnRate")), 4);
    EXPECT_TRUE(std::get<bool>(snap.values.at("audio")));
    EXPECT_EQ(std::get<std::string>(snap.values.at("palette")), "neon");
    // A float param whose default is written as an integer literal still seeds
    // as a float (TOML distinguishes 1 from 1.0).
    EXPECT_FLOAT_EQ(std::get<float>(snap.values.at("gain")), 1.0F);
}

TEST(SchemaLoader, seedingDoesNotBumpSeq) {
    ParamStore store;
    seedFromSchemaToml(kSchema, store);
    EXPECT_EQ(store.seq(), 0U);  // seeding is not a runtime change
}

TEST(SchemaLoader, emptyOrNoParamsIsSafe) {
    ParamStore store;
    seedFromSchemaToml("schema_version = 1\n", store);
    EXPECT_EQ(store.snapshot().values.size(), 0U);
}

TEST(SchemaLoader, malformedTomlThrows) {
    ParamStore store;
    EXPECT_THROW(seedFromSchemaToml("this is = = not toml [[[", store),
                 cube::SchemaParseError);
}

}  // namespace
