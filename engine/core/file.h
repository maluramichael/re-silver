#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace silver {

// Liest eine ganze Datei. Wirft std::runtime_error mit Pfad, wenn das nicht geht.
std::vector<uint8_t> read_file(const std::string& path);
void write_file(const std::string& path, const std::vector<uint8_t>& data);

bool file_exists(const std::string& path);
// Gibt es diesen Ordner?
bool directory_exists(const std::string& path);
// Größe einer Datei in Bytes; false, wenn es sie nicht gibt.
bool file_size(const std::string& path, uint64_t& size);

// Verbindet zwei Pfadteile mit genau einem Pfadtrenner (Windows: Backslash, sonst Schrägstrich). Eingaben dürfen beide
// Trenner enthalten.
std::string path_join(const std::string& a, const std::string& b);

// A UTF-8 string in the encoding these functions take. Windows: the code page of the process, which is UTF-8 from
// Windows 10 1903 (app/utf8.manifest) and the ANSI one on XP. Goes away with the move to re/file.h (UTF-8 everywhere).
std::string from_utf8(const std::string& text);

// Verzeichnis der laufenden Exe (ohne abschließenden Trenner).
std::string exe_directory();

// Legt einen Ordner an (eine Ebene). true auch, wenn es ihn schon gibt.
bool make_directory(const std::string& path);
// Löscht eine Datei bzw. einen leeren Ordner. false, wenn es sie nicht gibt oder es nicht ging.
bool remove_file(const std::string& path);
bool remove_directory(const std::string& path);

struct DirEntry {
    std::string name;  // nur der Name, ohne Pfad
    bool is_directory = false;
};
// Inhalt eines Ordners ohne "." und "..", unsortiert. Leer, wenn es den Ordner nicht gibt.
std::vector<DirEntry> list_directory(const std::string& dir);

// Nur lesend in den Speicher eingeblendete Datei (große Dateien wie Filme und Raumarchive:
// einblenden statt einlesen, das System lädt nur die Seiten, die gebraucht werden).
class MappedFile {
public:
    explicit MappedFile(const std::string& path);
    ~MappedFile();
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    ByteView view() const { return {data_, size_}; }
    const std::string& path() const { return path_; }

private:
    std::string path_;
    void* file_ = nullptr;
    void* mapping_ = nullptr;
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
};

}  // namespace silver
