#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace mg::hud {

using Bytes = std::vector<std::uint8_t>;

void init(const std::filesystem::path& cache, const std::string& bridge_url);
std::filesystem::path patched_gfx(const std::filesystem::path& source);

Bytes bridge_abc(const std::string& bridge_url);
Bytes inject_movie(const Bytes& movie, const Bytes& abc);
Bytes patch_bundle(const Bytes& bundle, const Bytes& abc);
void build_pak(const std::filesystem::path& source, const std::filesystem::path& target, const Bytes& abc);

}
