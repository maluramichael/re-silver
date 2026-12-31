#include "game_check.h"

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>

#include <re/file.h>
#include <re/ini.h>
#else
#include <sys/stat.h>

#include <fstream>
#include <vector>

#include <re/ci_path.h>

#include "re/launcher/canvas.h"  // append_utf8
#include "sha256.h"
#endif

// SDK 7.1A blendet CALG_SHA_256 bei _WIN32_WINNT=0x0501 aus (gilt dort erst ab XP SP3). Der Anbieter PROV_RSA_AES
// kann SHA256 ab XP SP3, der Mindestversion des Projekts. ALG_SID_SHA_256 = 12 laut wincrypt.h.
#if defined(_WIN32) && !defined(CALG_SHA_256)
#define CALG_SHA_256 (ALG_CLASS_HASH | ALG_TYPE_ANY | 12)
#endif

namespace silver::setup {
namespace {

// Bekannte Fassungen. Belegt an der GOG-Fassung 1.23 deutsch (Build 22789, Installer
// setup_silver_1.23_(german)_(22789).exe), Hashes gemessen am 4.12.2026 mit Get-FileHash. Weitere Fassungen
// kommen hinzu, sobald ein Tester seine Hashes aus dem Setup-Fenster schickt.
struct KnownVersion {
    const wchar_t* name;
    const char* exe_sha256;
    const char* text_sha256;
};
const KnownVersion kKnown[] = {
    {L"GOG 1.23 German", "0fa0b60761dbb0ed7aa1c6e500f6b297c963e3dc0c256cff012d5f662ae3d507",
     "d209c975e36c8670918b30583f053aabb330d9fec68b5c6544ea89530f14e3a2"},
    // Same silver.exe, only global.eng differs. Measured on 2026-12-20 from the GOG installers, build 22789.
    {L"GOG 1.23 English", "0fa0b60761dbb0ed7aa1c6e500f6b297c963e3dc0c256cff012d5f662ae3d507",
     "265fca763169871fc895d64c7700978d292d60d4327191774da50e33b68cdf6f"},
    {L"GOG 1.23 Russian", "0fa0b60761dbb0ed7aa1c6e500f6b297c963e3dc0c256cff012d5f662ae3d507",
     "bd8ac92fda9c8b8ee906cb36748a51831915b5aa57ff43135ad08b2b6f8b6168"},
};

const wchar_t* const kRequired[] = {L"fixed.pal", L"silver\\levels\\menu.raw",
                                    L"silver\\levels\\global\\global\\global.eng"};

#ifndef _WIN32
// The names in here are Windows paths, and the game data may be spelled in any case (Linux tells them apart).
std::string native(const std::wstring& path) {
    std::string out;
    for (const wchar_t c : path) re::launcher::ui::append_utf8(&out, static_cast<uint32_t>(c));
    return re::ci_path(out);
}
#endif

bool is_file(const std::wstring& path) {
#ifdef _WIN32
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st = {};
    return stat(native(path).c_str(), &st) == 0 && S_ISREG(st.st_mode);
#endif
}

std::wstring join(std::wstring dir, const wchar_t* rel) {
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
    return dir + rel;
}

#ifdef _WIN32
std::string utf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), &out[0], n, nullptr, nullptr);
    return out;
}

std::wstring wide(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), &out[0], n);
    return out;
}
#endif

}  // namespace

#ifdef _WIN32
std::string sha256_file(const std::wstring& path) {
    std::string hex;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return hex;
    HCRYPTPROV prov = 0;
    HCRYPTHASH hash = 0;
    bool ok = CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
              CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash);
    static BYTE buf[1 << 16];
    DWORD got = 0;
    while (ok && ReadFile(f, buf, sizeof(buf), &got, nullptr) && got > 0) ok = CryptHashData(hash, buf, got, 0) != 0;
    BYTE digest[32];
    DWORD len = sizeof(digest);
    if (ok && CryptGetHashParam(hash, HP_HASHVAL, digest, &len, 0) && len == sizeof(digest)) {
        static const char kHex[] = "0123456789abcdef";
        for (BYTE b : digest) hex += kHex[b >> 4], hex += kHex[b & 15];
    }
    if (hash) CryptDestroyHash(hash);
    if (prov) CryptReleaseContext(prov, 0);
    CloseHandle(f);
    return hex;
}
#else
std::string sha256_file(const std::wstring& path) {
    std::ifstream file(native(path), std::ios::binary);
    if (!file) return std::string();
    Sha256 hash;
    std::vector<char> part(1 << 16);
    while (file) {
        file.read(part.data(), std::streamsize(part.size()));
        hash.update(reinterpret_cast<const uint8_t*>(part.data()), size_t(file.gcount()));
    }
    return file.bad() ? std::string() : hash.finish();
}
#endif

GameCheck check_game_dir(const std::wstring& dir) {
    GameCheck c;
    if (dir.empty()) return c;
    for (const wchar_t* rel : kRequired) {
        if (!is_file(join(dir, rel))) {
            c.missing = rel;
            return c;
        }
    }
    c.exe_sha256 = sha256_file(join(dir, L"silver.exe"));
    c.text_sha256 = sha256_file(join(dir, kRequired[2]));
    c.state = GameState::Unknown;
    for (const KnownVersion& k : kKnown) {
        if (c.exe_sha256 == k.exe_sha256 && c.text_sha256 == k.text_sha256) {
            c.state = GameState::Known;
            c.version = k.name;
        }
    }
    return c;
}

#ifdef _WIN32
void upgrade_ansi_ini(const std::wstring& path) {
    const std::string file = utf8(path);
    std::string old;
    if (!re::read_file(file, &old) || old.compare(0, 2, "\xFF\xFE") == 0) return;
    if (old.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, old.data(), int(old.size()), nullptr, 0) > 0)
        return;
    DWORD cp = CP_ACP;  // the system code page, even in a process whose own is UTF-8 (anvil's from_ansi takes CP_ACP)
    GetLocaleInfoW(LOCALE_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER,
                   reinterpret_cast<LPWSTR>(&cp), sizeof(cp) / sizeof(wchar_t));
    std::wstring text(old.size(), L'\0');  // never more UTF-16 units than bytes
    text.resize(size_t(MultiByteToWideChar(cp, 0, old.data(), int(old.size()), &text[0], int(text.size()))));
    re::write_file(file, "\xEF\xBB\xBF" + utf8(text));  // read-only folder: stays as it is
}

std::wstring find_gog_dir() {
    // 32-Bit-Prozess: HKLM\SOFTWARE landet unter 64-Bit-Windows in WOW6432Node, wo GOG schreibt (belegt auf dem
    // Entwicklungsrechner, Wert "path" = Installationsordner).
    wchar_t buf[MAX_PATH] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\GOG.com\\Games\\1207659041", 0, KEY_READ, &key) != ERROR_SUCCESS)
        return L"";
    DWORD type = 0;
    LONG r = RegQueryValueExW(key, L"path", nullptr, &type, reinterpret_cast<BYTE*>(buf), &size);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS || type != REG_SZ) return L"";
    return buf;
}

std::wstring read_launcher_game(const std::wstring& exe_dir) {
    const std::wstring file = join(exe_dir, L"launcher.ini");
    upgrade_ansi_ini(file);
    re::IniFile ini;
    ini.load(utf8(file));
    return wide(ini.get("launcher", "game").value_or(""));
}

bool write_launcher_game(const std::wstring& exe_dir, const std::wstring& game_dir) {
    const std::wstring file = join(exe_dir, L"launcher.ini");
    upgrade_ansi_ini(file);
    re::IniFile ini;
    ini.load(utf8(file));
    ini.set("launcher", "game", utf8(game_dir));
    return ini.save(utf8(file));
}

std::wstring pick_game_dir(const std::wstring& exe_dir, const std::wstring& gog_dir) {
    for (const std::wstring& dir : {exe_dir, read_launcher_game(exe_dir), gog_dir})
        if (!dir.empty() && is_file(join(dir, kRequired[0]))) return dir;
    return exe_dir;
}

bool is_full_path(const std::wstring& p) {
    return p.size() >= 3 && ((p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) || (p[0] == L'\\' && p[1] == L'\\'));
}
#endif

}  // namespace silver::setup
