#include "large_memory.hpp"

#include <windows.h>

#include <imagehlp.h>

#include <cstddef>
#include <cstring>
#include <vector>

#include "report.hpp"

#pragma comment(lib, "imagehlp.lib")

namespace vanacore::large_memory {
namespace {

// Where the two fields are in the file, and what they hold.
struct Header {
    DWORD characteristics_at = 0; // IMAGE_FILE_HEADER.Characteristics
    DWORD checksum_at = 0;        // IMAGE_OPTIONAL_HEADER32.CheckSum
    WORD characteristics = 0;
    DWORD checksum = 0;
};

std::wstring windows_error(DWORD code)
{
    if (code == ERROR_SHARING_VIOLATION || code == ERROR_LOCK_VIOLATION)
        return L"it's in use (a game already running from it?)";
    if (code == ERROR_ACCESS_DENIED)
        return L"no rights to change it (its folder may need administrator rights)";
    return L"Windows error " + std::to_wstring(code);
}

// The whole file: the checksum is over all of it.
bool read_all(HANDLE file, std::vector<BYTE>& bytes, std::wstring& detail)
{
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0x400 || size.QuadPart > (64ll << 20)) {
        detail = L"its size isn't a program's";
        return false;
    }
    bytes.resize(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    if (!ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &got, nullptr) || got != bytes.size()) {
        detail = L"it couldn't be read (" + windows_error(GetLastError()) + L")";
        return false;
    }
    return true;
}

// A 32-bit program's header fields, or false with why.
bool parse(const std::vector<BYTE>& bytes, Header& header, std::wstring& detail)
{
    LONG pe = 0;
    std::memcpy(&pe, bytes.data() + 0x3C, sizeof(pe));
    const size_t optional = static_cast<size_t>(pe) + 4 + sizeof(IMAGE_FILE_HEADER);
    if (bytes[0] != 'M' || bytes[1] != 'Z' || pe < 0x40 || optional + sizeof(IMAGE_OPTIONAL_HEADER32) > bytes.size() ||
        std::memcmp(bytes.data() + pe, "PE\0\0", 4) != 0) {
        detail = L"it isn't a Windows program";
        return false;
    }
    WORD magic = 0;
    std::memcpy(&magic, bytes.data() + optional, sizeof(magic));
    if (magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        detail = L"it isn't a 32-bit program";
        return false;
    }
    header.characteristics_at = static_cast<DWORD>(pe + 4 + offsetof(IMAGE_FILE_HEADER, Characteristics));
    header.checksum_at = static_cast<DWORD>(optional + offsetof(IMAGE_OPTIONAL_HEADER32, CheckSum));
    std::memcpy(&header.characteristics, bytes.data() + header.characteristics_at, sizeof(header.characteristics));
    std::memcpy(&header.checksum, bytes.data() + header.checksum_at, sizeof(header.checksum));
    return true;
}

bool is_set(WORD characteristics)
{
    return (characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
}

// `exe` read and parsed through a handle opened with `access`; INVALID_HANDLE_VALUE (and why) when it couldn't be.
HANDLE open_parsed(const std::wstring& exe, DWORD access, DWORD share, std::vector<BYTE>& bytes, Header& header,
                   std::wstring& detail)
{
    const HANDLE file = CreateFileW(exe.c_str(), access, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        detail = windows_error(GetLastError());
        return INVALID_HANDLE_VALUE;
    }
    if (!read_all(file, bytes, detail) || !parse(bytes, header, detail)) {
        CloseHandle(file);
        return INVALID_HANDLE_VALUE;
    }
    return file;
}

bool write_at(HANDLE file, DWORD at, const void* data, DWORD size)
{
    LARGE_INTEGER to{};
    to.QuadPart = at;
    DWORD wrote = 0;
    return SetFilePointerEx(file, to, nullptr, FILE_BEGIN) && WriteFile(file, data, size, &wrote, nullptr) && wrote == size;
}

// The flag changed in `bytes` and in the file, and the checksum with it when the file has one (0: none, as most have).
bool rewrite(HANDLE file, std::vector<BYTE>& bytes, Header& header, bool want, std::wstring& detail)
{
    header.characteristics = static_cast<WORD>(want ? header.characteristics | IMAGE_FILE_LARGE_ADDRESS_AWARE
                                                    : header.characteristics & ~IMAGE_FILE_LARGE_ADDRESS_AWARE);
    std::memcpy(bytes.data() + header.characteristics_at, &header.characteristics, sizeof(header.characteristics));
    if (header.checksum != 0) {
        DWORD old_sum = 0, new_sum = 0;
        if (CheckSumMappedFile(bytes.data(), static_cast<DWORD>(bytes.size()), &old_sum, &new_sum) == nullptr) {
            detail = L"its checksum couldn't be worked out";
            return false;
        }
        header.checksum = new_sum;
    }
    const bool ok = write_at(file, header.characteristics_at, &header.characteristics, sizeof(header.characteristics)) &&
                    (header.checksum == 0 || write_at(file, header.checksum_at, &header.checksum, sizeof(header.checksum))) &&
                    FlushFileBuffers(file);
    if (!ok)
        detail = L"it couldn't be written (" + windows_error(GetLastError()) + L")";
    return ok;
}

} // namespace

std::wstring backup_path(const std::wstring& exe)
{
    return exe + L".backup";
}

Result apply(const std::wstring& exe, bool want, std::wstring& detail)
{
    std::vector<BYTE> bytes;
    Header header;
    // A look first, open as a running game's file can be: most starts change nothing.
    HANDLE file = open_parsed(exe, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, bytes, header,
                              detail);
    if (file == INVALID_HANDLE_VALUE)
        return Result::kUnchanged;
    CloseHandle(file);
    if (is_set(header.characteristics) == want)
        return Result::kAlready;
    // One copy, pol.exe.backup, of the file as PlayOnline last put it there: replaced at each set, so one an update brought
    // takes the place of the one before (the name NTCore's 4GB Patch keeps too). A clear puts back that file's bytes, so it
    // keeps no copy, which would be the patched one. Nothing is set without it.
    if (want && !CopyFileW(exe.c_str(), backup_path(exe).c_str(), FALSE)) {
        detail = L"no copy of it could be kept (" + windows_error(GetLastError()) + L")";
        return Result::kUnchanged;
    }
    // No one else writing, or running it, meanwhile
    file = open_parsed(exe, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, bytes, header, detail);
    if (file == INVALID_HANDLE_VALUE)
        return Result::kUnchanged;
    const bool changed = is_set(header.characteristics) == want || rewrite(file, bytes, header, want, detail);
    CloseHandle(file);
    return changed ? Result::kChanged : Result::kUnchanged;
}

void apply_at_start(const std::wstring& exe, bool want)
{
    std::wstring detail;
    const wchar_t* memory = want ? L"4 GB" : L"2 GB";
    switch (apply(exe, want, detail)) {
    case Result::kAlready:
        out::note(L"large memory: " + exe + L" already has " + memory + L" ([client] retail.largememory)");
        break;
    case Result::kChanged:
        out::say(stdout, std::wstring(L"PlayOnline can use ") + memory + L" of memory from now on ([client] retail.largememory)",
                 out::kGrey);
        out::note(L"large memory: " + exe + (want ? L" made large address aware (a copy as it was: " + backup_path(exe) + L")"
                                                  : std::wstring(L" no longer large address aware")));
        break;
    case Result::kUnchanged:
        out::note(L"large memory: " + exe + L" left as it is, " + detail);
        break;
    }
}

} // namespace vanacore::large_memory
