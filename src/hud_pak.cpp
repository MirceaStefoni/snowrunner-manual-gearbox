#include "hud_pak.hpp"
#include "hud_abc.hpp"
#include "log.hpp"
#include "text.hpp"
#include <miniz.h>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>

namespace mg::hud {

namespace {

constexpr const char* class_name = "ManualGearboxHud";
constexpr const char* container_name = "gearBoxContainer";
constexpr const char* placeholder = "MANUAL_GEARBOX_BRIDGE";
constexpr const char* bundle_entry = "[gfx]/gfxbundle.gfxbundle";
constexpr std::size_t bundle_limit = 512u * 1024 * 1024;

std::mutex mutex;
std::filesystem::path cache_folder;
Bytes prepared_abc;
std::map<std::wstring, std::filesystem::path> results;

struct Tag {
    int code{};
    std::size_t start{}, body{}, end{};
};

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::uint32_t read32(const Bytes& data, std::size_t at) {
    require(at + 4 <= data.size(), "Truncated data");
    return std::uint32_t(data[at]) | std::uint32_t(data[at + 1]) << 8 | std::uint32_t(data[at + 2]) << 16 | std::uint32_t(data[at + 3]) << 24;
}

std::uint16_t read16(const Bytes& data, std::size_t at) {
    require(at + 2 <= data.size(), "Truncated data");
    return std::uint16_t(data[at] | data[at + 1] << 8);
}

void put16(Bytes& out, std::uint32_t value) {
    out.push_back(std::uint8_t(value));
    out.push_back(std::uint8_t(value >> 8));
}

void put32(Bytes& out, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) out.push_back(std::uint8_t(value >> (8 * i)));
}

void put_text(Bytes& out, const std::string& text) {
    out.insert(out.end(), text.begin(), text.end());
    out.push_back(0);
}

std::string read_text(const Bytes& data, std::size_t& at, std::size_t end) {
    const auto* begin = data.data() + at;
    const auto* zero = static_cast<const std::uint8_t*>(std::memchr(begin, 0, end - at));
    require(zero != nullptr, "Unterminated string");
    std::string text(reinterpret_cast<const char*>(begin), zero - begin);
    at += text.size() + 1;
    return text;
}

std::uint32_t read_u30(const Bytes& data, std::size_t& at) {
    std::uint32_t value = 0;
    for (int i = 0; i < 5; ++i) {
        require(at < data.size(), "Truncated bytecode");
        const auto byte = data[at++];
        value |= std::uint32_t(byte & 0x7F) << (7 * i);
        if (!(byte & 0x80)) return value;
    }
    throw std::runtime_error("Invalid bytecode integer");
}

void put_u30(Bytes& out, std::uint32_t value) {
    do {
        std::uint8_t byte = value & 0x7F;
        value >>= 7;
        out.push_back(byte | (value ? 0x80 : 0));
    } while (value);
}

std::vector<Tag> read_tags(const Bytes& data, std::size_t at, std::size_t end) {
    std::vector<Tag> tags;
    while (at + 2 <= end) {
        Tag tag;
        tag.start = at;
        const auto header = read16(data, at);
        at += 2;
        tag.code = header >> 6;
        std::size_t length = header & 63;
        if (length == 63) {
            length = read32(data, at);
            at += 4;
        }
        require(length <= end - at, "Truncated movie tag");
        tag.body = at;
        tag.end = at + length;
        at = tag.end;
        tags.push_back(tag);
        if (tag.code == 0) break;
    }
    return tags;
}

void put_tag(Bytes& out, int code, const Bytes& body) {
    put16(out, std::uint32_t(code << 6 | 63));
    put32(out, std::uint32_t(body.size()));
    out.insert(out.end(), body.begin(), body.end());
}

void copy_tag(Bytes& out, const Bytes& data, const Tag& tag) {
    out.insert(out.end(), data.begin() + tag.start, data.begin() + tag.end);
}

bool defines_character(int code) {
    static const std::set<int> codes{2, 6, 7, 10, 11, 14, 20, 21, 22, 32, 33, 34, 35, 36, 37, 39, 46, 48, 60, 75, 83, 84, 87, 90, 91,
                                     1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008, 1009};
    return codes.contains(code);
}

void collect_imports(const Bytes& data, const Tag& tag, std::set<int>& used) {
    std::size_t at = tag.body;
    read_text(data, at, tag.end);
    if (tag.code == 71) at += 2;
    const int count = read16(data, at);
    at += 2;
    for (int i = 0; i < count && at + 2 <= tag.end; ++i) {
        used.insert(read16(data, at));
        at += 2;
        read_text(data, at, tag.end);
    }
}

Bytes empty_sprite(int id) {
    Bytes body;
    put16(body, std::uint32_t(id));
    put16(body, 1);
    put16(body, 1 << 6);
    put16(body, 0);
    return body;
}

Bytes sprite_with_child(const Bytes& data, const Tag& sprite, int child) {
    auto inner = read_tags(data, sprite.body + 4, sprite.end);
    int depth = 0;
    std::size_t insert = inner.size();
    for (std::size_t i = 0; i < inner.size(); ++i) {
        const auto& tag = inner[i];
        if (tag.code == 4 && tag.body + 4 <= tag.end) depth = std::max<int>(depth, read16(data, tag.body + 2));
        if (tag.code == 26 && tag.body + 3 <= tag.end) depth = std::max<int>(depth, read16(data, tag.body + 1));
        if (tag.code == 70 && tag.body + 4 <= tag.end) depth = std::max<int>(depth, read16(data, tag.body + 2));
        if ((tag.code == 1 || tag.code == 0) && insert == inner.size()) insert = i;
    }
    require(insert < inner.size(), "Gearbox widget has no frames");
    Bytes place;
    place.push_back(0x22);
    put16(place, std::uint32_t(depth + 1));
    put16(place, std::uint32_t(child));
    put_text(place, "manualGearboxHud");

    Bytes body(data.begin() + sprite.body, data.begin() + sprite.body + 4);
    for (std::size_t i = 0; i < inner.size(); ++i) {
        if (i == insert) put_tag(body, 26, place);
        copy_tag(body, data, inner[i]);
    }
    return body;
}

std::uint64_t fingerprint(const Bytes& data, std::uint64_t seed) {
    std::uint64_t hash = 1469598103934665603ull ^ seed;
    for (auto byte : data) hash = (hash ^ byte) * 1099511628211ull;
    return hash;
}

struct ZipReader {
    mz_zip_archive zip{};
    FILE* file{};
    explicit ZipReader(const std::filesystem::path& path) {
        file = _wfopen(path.c_str(), L"rb");
        require(file && mz_zip_reader_init_cfile(&zip, file, 0, 0), "Cannot open gfx.pak");
    }
    ~ZipReader() {
        mz_zip_reader_end(&zip);
        if (file) std::fclose(file);
    }
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;
    std::string name(mz_uint index) {
        char buffer[1024]{};
        mz_zip_reader_get_filename(&zip, index, buffer, sizeof(buffer));
        return buffer;
    }
};

struct ZipWriter {
    mz_zip_archive zip{};
    FILE* file{};
    bool open{};
    explicit ZipWriter(const std::filesystem::path& path) {
        file = _wfopen(path.c_str(), L"wb");
        require(file && mz_zip_writer_init_cfile(&zip, file, 0), "Cannot create HUD archive");
        open = true;
    }
    ~ZipWriter() {
        if (open) mz_zip_writer_end(&zip);
        if (file) std::fclose(file);
    }
    ZipWriter(const ZipWriter&) = delete;
    ZipWriter& operator=(const ZipWriter&) = delete;
    void finish() {
        require(mz_zip_writer_finalize_archive(&zip), "Cannot finish HUD archive");
        mz_zip_writer_end(&zip);
        open = false;
        std::fclose(file);
        file = nullptr;
    }
};

std::string entry_key(std::string name) {
    for (auto& c : name) {
        if (c == '\\') c = '/';
        else if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return name;
}

}

Bytes bridge_abc(const std::string& bridge_url) {
    const Bytes data(abc.begin(), abc.end());
    std::size_t at = 4;
    for (int pool = 0; pool < 2; ++pool) {
        const auto count = read_u30(data, at);
        for (std::uint32_t i = 1; i < count; ++i) read_u30(data, at);
    }
    const auto doubles = read_u30(data, at);
    if (doubles) at += std::size_t(doubles - 1) * 8;
    const auto strings = read_u30(data, at);
    Bytes out(data.begin(), data.begin() + at);
    bool replaced = false;
    for (std::uint32_t i = 1; i < strings; ++i) {
        const auto length = read_u30(data, at);
        require(at + length <= data.size(), "Truncated bytecode string");
        std::string text(reinterpret_cast<const char*>(data.data() + at), length);
        at += length;
        if (text == placeholder) {
            text = bridge_url;
            replaced = true;
        }
        put_u30(out, std::uint32_t(text.size()));
        out.insert(out.end(), text.begin(), text.end());
    }
    require(replaced, "HUD bytecode has no bridge placeholder");
    out.insert(out.end(), data.begin() + at, data.end());
    return out;
}

Bytes inject_movie(const Bytes& movie, const Bytes& code) {
    require(movie.size() > 16 && (!std::memcmp(movie.data(), "GFX", 3) || !std::memcmp(movie.data(), "FWS", 3)), "Unsupported HUD movie format");
    const std::size_t header = 8 + (5 + 4 * (movie[8] >> 3) + 7) / 8 + 4;
    require(header < movie.size(), "Invalid HUD movie header");
    const auto tags = read_tags(movie, header, movie.size());

    int container = -1;
    std::set<int> used;
    std::size_t sprite = tags.size(), last_code = tags.size(), last_symbols = tags.size();
    for (std::size_t i = 0; i < tags.size(); ++i) {
        const auto& tag = tags[i];
        if (tag.code == 76) {
            last_symbols = i;
            std::size_t at = tag.body;
            const int count = read16(movie, at);
            at += 2;
            for (int n = 0; n < count; ++n) {
                const int id = read16(movie, at);
                at += 2;
                const auto name = read_text(movie, at, tag.end);
                require(name != class_name, "HUD already contains the manual gearbox");
                if (name == container_name) container = id;
            }
        }
        if (tag.code == 72 || tag.code == 82) last_code = i;
        if (tag.code == 57 || tag.code == 71) collect_imports(movie, tag, used);
        if (defines_character(tag.code) && tag.body + 2 <= tag.end) used.insert(read16(movie, tag.body));
    }
    require(container >= 0, "Gearbox widget not found in HUD");
    require(last_code < tags.size() && last_symbols < tags.size(), "HUD has no ActionScript 3 code");
    for (std::size_t i = 0; i < tags.size(); ++i) {
        if (tags[i].code == 39 && read16(movie, tags[i].body) == container) sprite = i;
    }
    require(sprite < tags.size(), "Gearbox widget definition not found");
    const int id = used.empty() ? 1 : *used.rbegin() + 1;
    require(id < 65000, "No free character id in HUD");

    Bytes code_body;
    put32(code_body, 1);
    put_text(code_body, "manualgearbox");
    code_body.insert(code_body.end(), code.begin(), code.end());

    Bytes symbol_body;
    put16(symbol_body, 1);
    put16(symbol_body, std::uint32_t(id));
    put_text(symbol_body, class_name);

    Bytes out(movie.begin(), movie.begin() + header);
    for (std::size_t i = 0; i < tags.size(); ++i) {
        if (i == sprite) {
            put_tag(out, 39, empty_sprite(id));
            put_tag(out, 39, sprite_with_child(movie, tags[i], id));
        } else {
            copy_tag(out, movie, tags[i]);
        }
        if (i == last_code) put_tag(out, 82, code_body);
        if (i == last_symbols) put_tag(out, 76, symbol_body);
    }
    const auto size = std::uint32_t(out.size());
    std::memcpy(out.data() + 4, &size, 4);
    return out;
}

Bytes patch_bundle(const Bytes& bundle, const Bytes& code) {
    require(bundle.size() > 20 && !std::memcmp(bundle.data(), "S3DB", 4), "Unsupported HUD bundle format");
    const auto count = read32(bundle, 11);
    require(count >= 1 && count <= 4096, "Invalid HUD bundle");
    std::size_t at = 20;
    std::vector<std::string> names;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto length = read32(bundle, at);
        at += 4;
        require(length >= 1 && length <= 256 && at + length <= bundle.size(), "Invalid HUD bundle entry");
        names.emplace_back(reinterpret_cast<const char*>(bundle.data() + at), length);
        at += length;
    }
    require(at < bundle.size() && bundle[at] == 1, "Unsupported HUD bundle table");
    ++at;
    const std::size_t sizes = at;
    at += std::size_t(count) * 4;
    require(at <= bundle.size(), "Invalid HUD bundle table");

    Bytes out(bundle.begin(), bundle.begin() + at);
    bool found = false;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto size = read32(bundle, sizes + i * 4);
        require(at + size <= bundle.size(), "Invalid HUD bundle movie");
        if (names[i] == "hud_lib.gfx") {
            const Bytes movie(bundle.begin() + at, bundle.begin() + at + size);
            const auto patched = inject_movie(movie, code);
            const auto patched_size = std::uint32_t(patched.size());
            std::memcpy(out.data() + sizes + i * 4, &patched_size, 4);
            out.insert(out.end(), patched.begin(), patched.end());
            found = true;
        } else {
            out.insert(out.end(), bundle.begin() + at, bundle.begin() + at + size);
        }
        at += size;
    }
    require(found, "hud_lib.gfx not found in HUD bundle");
    require(at == bundle.size(), "Unexpected data after HUD bundle");
    return out;
}

void build_pak(const std::filesystem::path& source, const std::filesystem::path& target, const Bytes& code) {
    ZipReader reader(source);
    const mz_uint entries = mz_zip_reader_get_num_files(&reader.zip);
    mz_uint bundle = entries;
    for (mz_uint i = 0; i < entries; ++i) {
        if (entry_key(reader.name(i)) == bundle_entry) {
            require(bundle == entries, "Duplicate HUD bundle in gfx.pak");
            bundle = i;
        }
    }
    require(bundle < entries, "HUD bundle not found in gfx.pak");
    mz_zip_archive_file_stat info{};
    require(mz_zip_reader_file_stat(&reader.zip, bundle, &info), "Cannot read HUD bundle entry");
    require(info.m_uncomp_size > 0 && info.m_uncomp_size < bundle_limit, "Unexpected HUD bundle size");
    Bytes original(std::size_t(info.m_uncomp_size));
    require(mz_zip_reader_extract_to_mem(&reader.zip, bundle, original.data(), original.size(), 0), "Cannot extract HUD bundle");
    const auto patched = patch_bundle(original, code);

    ZipWriter writer(target);
    const mz_uint level = info.m_method == 0 ? MZ_NO_COMPRESSION : MZ_BEST_SPEED;
    for (mz_uint i = 0; i < entries; ++i) {
        const bool ok = i == bundle
            ? mz_zip_writer_add_mem(&writer.zip, info.m_filename, patched.data(), patched.size(), level)
            : mz_zip_writer_add_from_zip_reader(&writer.zip, &reader.zip, i);
        require(ok, "Cannot copy gfx.pak entry");
    }
    writer.finish();
}

void init(const std::filesystem::path& cache, const std::string& bridge_url) {
    std::lock_guard lock(mutex);
    cache_folder = cache;
    try {
        prepared_abc = bridge_abc(bridge_url);
    } catch (const std::exception& error) {
        log(std::string("HUD code unavailable: ") + error.what());
    }
}

std::filesystem::path patched_gfx(const std::filesystem::path& source) {
    std::lock_guard lock(mutex);
    const auto key = folded(source.wstring());
    if (auto found = results.find(key); found != results.end()) return found->second;
    std::filesystem::path result;
    try {
        require(!prepared_abc.empty(), "HUD code unavailable");
        const auto size = std::filesystem::file_size(source);
        const auto stamp = std::uint64_t(std::filesystem::last_write_time(source).time_since_epoch().count());
        const auto hash = fingerprint(prepared_abc, size * 31 + stamp);
        char name[40]{};
        std::snprintf(name, sizeof(name), "gfx-%016llx.pak", static_cast<unsigned long long>(hash));
        const auto target = cache_folder / name;
        std::error_code error;
        if (!std::filesystem::is_regular_file(target, error) || std::filesystem::file_size(target, error) < size / 2) {
            log("Preparing the manual gearbox HUD (first launch after installing or a game update)");
            std::filesystem::create_directories(cache_folder, error);
            for (const auto& entry : std::filesystem::directory_iterator(cache_folder, error)) {
                const auto file = entry.path().filename().wstring();
                if (file.starts_with(L"gfx-") && (file.ends_with(L".pak") || file.ends_with(L".tmp"))) std::filesystem::remove(entry.path(), error);
            }
            auto temporary = target;
            temporary.replace_extension(L".tmp");
            build_pak(source, temporary, prepared_abc);
            std::filesystem::rename(temporary, target);
            log("Manual gearbox HUD prepared");
        }
        result = target;
        log("Game HUD archive redirected to " + utf8(target.wstring()));
    } catch (const std::exception& error) {
        log(std::string("Game HUD left unchanged: ") + error.what());
    }
    results[key] = result;
    return result;
}

}
