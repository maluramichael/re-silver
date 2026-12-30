// Windows-Teil von core/file.h: Dateisystem über die Win32-API (auf XP vorhanden). Gegenstück: file_posix.cpp.
#include <windows.h>

#include <stdexcept>

#include "core/file.h"

namespace silver {

bool file_exists(const std::string& path) {
    const DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool directory_exists(const std::string& path) {
    const DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool file_size(const std::string& path, uint64_t& size) {
    WIN32_FILE_ATTRIBUTE_DATA fa = {};
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &fa)) return false;
    size = (uint64_t(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
    return true;
}

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    const char last = a.back();
    if (last == '\\' || last == '/') return a + b;
    return a + "\\" + b;
}

std::string from_utf8(const std::string& text) {
    if (GetACP() == CP_UTF8 || text.empty()) return text;
    std::vector<wchar_t> wide(text.size());
    const int w = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), wide.data(), int(wide.size()));
    std::string out(size_t(w) * 2, '\0');
    const int n = WideCharToMultiByte(CP_ACP, 0, wide.data(), w, &out[0], int(out.size()), nullptr, nullptr);
    out.resize(size_t(n));
    return out;
}

std::string exe_directory() {
    char buf[MAX_PATH * 3] = {};  // UTF-8 (app/utf8.manifest): up to three bytes per character
    const DWORD n = GetModuleFileNameA(nullptr, buf, sizeof(buf));
    const std::string p(buf, n);
    const size_t cut = p.find_last_of("\\/");
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

bool make_directory(const std::string& path) {
    return CreateDirectoryA(path.c_str(), nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool remove_file(const std::string& path) {
    return DeleteFileA(path.c_str()) != 0;
}

bool remove_directory(const std::string& path) {
    return RemoveDirectoryA(path.c_str()) != 0;
}

std::vector<DirEntry> list_directory(const std::string& dir) {
    std::vector<DirEntry> out;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path_join(dir, "*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        const std::string name = fd.cFileName;
        if (name == "." || name == "..") continue;
        out.push_back({name, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0});
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return out;
}

MappedFile::MappedFile(const std::string& path) : path_(path) {
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("Datei nicht lesbar: " + path);
    file_ = file;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.HighPart != 0) {
        CloseHandle(file);
        throw std::runtime_error("Dateigröße nicht nutzbar: " + path);
    }
    size_ = static_cast<size_t>(size.LowPart);
    if (size_ == 0) return;
    HANDLE mapping = CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping) {
        CloseHandle(file);
        throw std::runtime_error("Datei nicht einblendbar: " + path);
    }
    mapping_ = mapping;
    data_ = static_cast<const uint8_t*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
    if (!data_) {
        CloseHandle(mapping);
        CloseHandle(file);
        throw std::runtime_error("Datei nicht einblendbar: " + path);
    }
}

MappedFile::~MappedFile() {
    if (data_) UnmapViewOfFile(data_);
    if (mapping_) CloseHandle(mapping_);
    if (file_) CloseHandle(file_);
}

}  // namespace silver
