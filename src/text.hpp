#pragma once
#include <string>

namespace mg {

std::wstring normalized(std::wstring path);
std::wstring folded(std::wstring text);
std::string utf8(const std::wstring& text);
std::wstring wide(const char* text);

}
