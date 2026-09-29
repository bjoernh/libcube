# Vendored third-party headers

- `nlohmann/` — [nlohmann/json](https://github.com/nlohmann/json) 3.11.3 (MIT).
  JSON codec for the control-plane wire format. Vendored from the
  `nlohmann-json3-dev` 3.11.3-1 Debian/Ubuntu package so the build is hermetic
  (no system dependency on the Pi cross-build or CI).
- `tomlplusplus/` — [toml++](https://github.com/marzer/tomlplusplus) 3.4.0 (MIT),
  single-header TOML parser used for `schema.toml` / `manifest.toml` handling.

License texts: `nlohmann/LICENSE.MIT` and `tomlplusplus/LICENSE` (the toml++
header also carries its license inline). libcube itself is MIT — see the
top-level `LICENSE`.
