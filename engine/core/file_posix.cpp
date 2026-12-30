// POSIX-Teil von core/file.h (macOS): Dateisystem über stat, opendir, mmap. Gegenstück: file_win32.cpp.
#include <dirent.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include <cerrno>
#include <climits>
#include <stdexcept>

#include <re/ci_path.h>

#include "core/file.h"

namespace silver {

bool file_exists(const std::string& path) {
    struct stat st;
    return ::stat(re::ci_path(path).c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool directory_exists(const std::string& path) {
    struct stat st;
    return ::stat(re::ci_path(path).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool file_size(const std::string& path, uint64_t& size) {
    struct stat st;
    if (::stat(re::ci_path(path).c_str(), &st) != 0) return false;
    size = uint64_t(st.st_size);
    return true;
}

std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (a.back() == '/' || a.back() == '\\') return a + b;
    return a + "/" + b;
}

std::string from_utf8(const std::string& text) {
    return text;
}

std::string exe_directory() {
    char buf[PATH_MAX] = {};
#ifdef __APPLE__
    uint32_t n = sizeof(buf);
    if (_NSGetExecutablePath(buf, &n) != 0) return ".";
#else
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return ".";
    buf[n] = 0;
#endif
    std::string p(buf);
    const size_t cut = p.find_last_of('/');
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

bool make_directory(const std::string& path) {
    return ::mkdir(path.c_str(), 0777) == 0 || errno == EEXIST;
}

bool remove_file(const std::string& path) {
    return ::unlink(path.c_str()) == 0;
}

bool remove_directory(const std::string& path) {
    return ::rmdir(path.c_str()) == 0;
}

std::vector<DirEntry> list_directory(const std::string& dir) {
    std::vector<DirEntry> out;
    DIR* d = ::opendir(re::ci_path(dir).c_str());
    if (!d) return out;
    while (const dirent* e = ::readdir(d)) {
        const std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        bool is_dir = e->d_type == DT_DIR;
        if (e->d_type == DT_UNKNOWN || e->d_type == DT_LNK) {
            struct stat st;
            is_dir = ::stat(re::ci_path(path_join(dir, name)).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
        }
        out.push_back({name, is_dir});
    }
    ::closedir(d);
    return out;
}

MappedFile::MappedFile(const std::string& path) : path_(path) {
    const int fd = ::open(re::ci_path(path).c_str(), O_RDONLY);
    if (fd < 0) throw std::runtime_error("Datei nicht lesbar: " + path);
    struct stat st;
    if (::fstat(fd, &st) != 0) {
        ::close(fd);
        throw std::runtime_error("Dateigröße nicht nutzbar: " + path);
    }
    size_ = static_cast<size_t>(st.st_size);
    if (size_ > 0) {
        void* p = ::mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd, 0);
        if (p == MAP_FAILED) {
            ::close(fd);
            throw std::runtime_error("Datei nicht einblendbar: " + path);
        }
        data_ = static_cast<const uint8_t*>(p);
    }
    ::close(fd);  // die Einblendung bleibt auch ohne offenen Dateideskriptor gültig
}

MappedFile::~MappedFile() {
    if (data_) ::munmap(const_cast<uint8_t*>(data_), size_);
}

}  // namespace silver
