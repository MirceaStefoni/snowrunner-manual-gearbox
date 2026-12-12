#include "text.hpp"
#include <windows.h>
#include <algorithm>

namespace mg {

namespace {

int hex(wchar_t c) {
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}

std::wstring decoded(const std::wstring& text) {
    if (text.find(L'%') == std::wstring::npos) return text;
    std::string bytes;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'%' && i + 2 < text.size() && hex(text[i + 1]) >= 0 && hex(text[i + 2]) >= 0) {
            bytes.push_back(char(hex(text[i + 1]) * 16 + hex(text[i + 2])));
            i += 2;
        } else {
            bytes += utf8(std::wstring(1, text[i]));
        }
    }
    return wide(bytes.c_str());
}

}

std::wstring normalized(std::wstring path) {
    if (path.starts_with(L"file:///")) path.erase(0, 8);
    else if (path.starts_with(L"file://")) path.erase(0, 7);
    if (path.starts_with(L"\\\\?\\") || path.starts_with(L"\\??\\")) path.erase(0, 4);
    if (auto query = path.find(L'?'); query != std::wstring::npos) path.resize(query);
    path = decoded(path);
    std::replace(path.begin(), path.end(), L'\\', L'/');
    return path;
}

std::wstring folded(std::wstring text) {
    if (!text.empty()) CharLowerBuffW(text.data(), DWORD(text.size()));
    return text;
}

std::string utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string result(std::max(size, 0), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring wide(const char* text) {
    if (!text || !*text) return {};
    UINT page = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0) > 0 ? CP_UTF8 : CP_ACP;
    const int size = MultiByteToWideChar(page, 0, text, -1, nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(size, L'\0');
    MultiByteToWideChar(page, 0, text, -1, result.data(), size);
    result.pop_back();
    return result;
}

}
