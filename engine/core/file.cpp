#include <re/ci_path.h>

#include "core/file.h"

#include <climits>
#include <cstdio>
#include <memory>
#include <stdexcept>

namespace silver {

std::vector<uint8_t> read_file(const std::string& path) {
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(re::ci_path(path).c_str(), "rb"), &std::fclose);
    if (!f) throw std::runtime_error("Datei nicht lesbar: " + path);
    std::fseek(f.get(), 0, SEEK_END);
    long size = std::ftell(f.get());
    std::fseek(f.get(), 0, SEEK_SET);
    // LONG_MAX: Linux opens a folder like a file and reports this as its size.
    if (size < 0 || size == LONG_MAX) throw std::runtime_error("Dateigröße unbekannt: " + path);
    std::vector<uint8_t> data(static_cast<size_t>(size));
    if (size > 0 && std::fread(data.data(), 1, data.size(), f.get()) != data.size())
        throw std::runtime_error("Datei unvollständig gelesen: " + path);
    return data;
}

void write_file(const std::string& path, const std::vector<uint8_t>& data) {
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(path.c_str(), "wb"), &std::fclose);
    if (!f) throw std::runtime_error("Datei nicht schreibbar: " + path);
    if (!data.empty() && std::fwrite(data.data(), 1, data.size(), f.get()) != data.size())
        throw std::runtime_error("Datei unvollständig geschrieben: " + path);
}

}  // namespace silver
