#pragma once
#include <filesystem>
#include <string>

namespace mg {

void log_open(const std::filesystem::path& file);
void log(const std::string& text);

}
