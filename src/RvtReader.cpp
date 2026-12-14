#include "RvtReader.h"
#include "UiText.h"

#include <windows.h>
#include <objbase.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace rvt {
namespace {

using Microsoft::WRL::ComPtr;

constexpr std::array<std::uint8_t, 8> compoundFileSignature{
    0xd0, 0xcf, 0x11, 0xe0, 0xa1, 0xb1, 0x1a, 0xe1
};
constexpr std::size_t maximumMetadataBytes = 256 * 1024;

struct CloseFile {
    void operator()(HANDLE handle) const { CloseHandle(handle); }
};

struct Metadata {
    int year = 0;
    bool conflictingYears = false;
    bool conflictingBuilds = false;
    std::wstring build;

    void RecordYear(int candidate) {
        if (candidate == 0) {
            return;
        }
        conflictingYears |= year != 0 && year != candidate;
        year = candidate;
    }

    void RecordBuild(std::wstring_view candidate) {
        if (candidate.empty()) {
            return;
        }
        conflictingBuilds |= !build.empty() && build != candidate;
        build.assign(candidate);
    }
};

Result Failed(State state) {
    return {state, 0, {}};
}

bool EqualsIgnoreCase(std::wstring_view first, std::wstring_view second) {
    if (first.size() != second.size()) {
        return false;
    }
    if (first.empty()) {
        return true;
    }
    const int length = static_cast<int>(first.size());
    return CompareStringOrdinal(first.data(), length, second.data(), length, TRUE) == CSTR_EQUAL;
}

std::wstring_view Trim(std::wstring_view value) {
    constexpr auto whitespace = L" \t";
    const auto first = value.find_first_not_of(whitespace);
    if (first == std::wstring_view::npos) {
        return {};
    }
    return value.substr(first, value.find_last_not_of(whitespace) - first + 1);
}

bool IsDigit(wchar_t value) {
    return value >= L'0' && value <= L'9';
}

int ParseYear(std::wstring_view value) {
    if (value.size() != 4 || !value.starts_with(L"20")
        || !IsDigit(value[2]) || !IsDigit(value[3])) {
        return 0;
    }
    return 2000 + (value[2] - L'0') * 10 + value[3] - L'0';
}

std::wstring_view ParseBuild(std::wstring_view value) {
    value = Trim(value);
    // Revit can write a shortened build marker, for example "1515(x64)".
    // Keep the build field empty when the full identifier is unavailable.
    if (value.size() < 13 || value[8] != L'_' || !value.starts_with(L"20")
        || !std::all_of(value.begin(), value.begin() + 8, IsDigit)
        || !std::all_of(value.begin() + 9, value.begin() + 13, IsDigit)) {
        return {};
    }
    const auto suffix = value.substr(13);
    if (suffix.starts_with(L"(x64)") || suffix.starts_with(L"(x86)")) {
        return value.substr(0, 18);
    }
    if (suffix.empty() || suffix.front() == L')' || suffix.front() == L' ') {
        return value.substr(0, 13);
    }
    return {};
}

void ParseLegacyProduct(std::wstring_view value, Metadata& found) {
    constexpr std::wstring_view productPrefix = L"Autodesk Revit ";
    if (!EqualsIgnoreCase(value.substr(0, productPrefix.size()), productPrefix)) {
        return;
    }
    const auto product = Trim(value.substr(0, value.find(L'(')));
    const auto separator = product.find_last_of(L" \t");
    if (separator != std::wstring_view::npos) {
        found.RecordYear(ParseYear(product.substr(separator + 1)));
    }
    constexpr std::wstring_view buildKey = L"Build:";
    const auto build = value.find(buildKey);
    if (build != std::wstring_view::npos) {
        found.RecordBuild(ParseBuild(value.substr(build + buildKey.size())));
    }
}

void ParseFields(std::wstring_view text, Metadata& found) {
    constexpr std::wstring_view separators(L"\r\n\0", 3);
    while (!text.empty()) {
        const auto end = text.find_first_of(separators);
        const auto line = text.substr(0, end);
        const auto colon = line.find(L':');
        if (colon != std::wstring_view::npos) {
            const auto key = Trim(line.substr(0, colon));
            const auto value = Trim(line.substr(colon + 1));
            if (EqualsIgnoreCase(key, L"Format")) {
                found.RecordYear(ParseYear(value));
            } else if (EqualsIgnoreCase(key, L"Build")) {
                found.RecordBuild(ParseBuild(value));
            } else if (EqualsIgnoreCase(key, L"Revit Build")) {
                ParseLegacyProduct(value, found);
            }
        }
        if (end == std::wstring_view::npos) {
            break;
        }
        text.remove_prefix(end + 1);
    }
}

Result ParseMetadata(std::span<const std::uint8_t> bytes) {
    Metadata found;
    // A binary prefix precedes the UTF-16LE fields. Its length can be odd.
    for (std::size_t offset = 0; offset < 2; ++offset) {
        std::wstring fields;
        fields.reserve(bytes.size() / 2);
        for (std::size_t index = offset; index + 1 < bytes.size(); index += 2) {
            fields.push_back(static_cast<wchar_t>(bytes[index] | (bytes[index + 1] << 8)));
        }
        ParseFields(fields, found);
    }
    if (found.year == 0 || found.conflictingYears) {
        return Failed(State::UnknownVersion);
    }
    return {State::Recognized, found.year, found.conflictingBuilds ? std::wstring{} : std::move(found.build)};
}

State FileError(DWORD error) {
    switch (error) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        return State::FileNotFound;
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION:
        return State::FileInUse;
    case ERROR_ACCESS_DENIED:
        return State::AccessDenied;
    default:
        return State::ReadError;
    }
}

State StorageError(HRESULT error) {
    switch (error) {
    case STG_E_FILENOTFOUND:
    case STG_E_PATHNOTFOUND:
        return State::FileNotFound;
    case STG_E_SHAREVIOLATION:
    case STG_E_LOCKVIOLATION:
        return State::FileInUse;
    case STG_E_ACCESSDENIED:
        return State::AccessDenied;
    case STG_E_DOCFILECORRUPT:
    case STG_E_INVALIDHEADER:
        return State::DamagedFile;
    default:
        return State::ReadError;
    }
}

Result InspectStorage(const std::wstring& path) {
    ComPtr<IStorage> storage;
    const HRESULT open = StgOpenStorageEx(path.c_str(), STGM_DIRECT | STGM_READ | STGM_SHARE_DENY_WRITE,
        STGFMT_DOCFILE, 0, nullptr, nullptr, IID_PPV_ARGS(storage.GetAddressOf()));
    if (FAILED(open)) {
        return Failed(StorageError(open));
    }

    ComPtr<IStream> stream;
    const HRESULT openStream = storage->OpenStream(L"BasicFileInfo", nullptr,
        STGM_READ | STGM_SHARE_EXCLUSIVE, 0, stream.GetAddressOf());
    if (openStream == STG_E_FILENOTFOUND) {
        return Failed(State::UnknownVersion);
    }
    if (FAILED(openStream)) {
        return Failed(StorageError(openStream));
    }

    STATSTG info{};
    const HRESULT stat = stream->Stat(&info, STATFLAG_NONAME);
    if (FAILED(stat)) {
        return Failed(StorageError(stat));
    }
    if (info.cbSize.QuadPart == 0 || info.cbSize.QuadPart > maximumMetadataBytes) {
        return Failed(State::UnknownVersion);
    }

    const auto size = static_cast<ULONG>(info.cbSize.QuadPart);
    std::vector<std::uint8_t> bytes(size);
    ULONG received = 0;
    const HRESULT read = stream->Read(bytes.data(), size, &received);
    if (FAILED(read)) {
        return Failed(StorageError(read));
    }
    if (received != size) {
        return Failed(State::DamagedFile);
    }
    return ParseMetadata(bytes);
}

} // namespace

std::wstring_view FileName(std::wstring_view path) {
    const auto separator = path.find_last_of(L"\\/");
    return separator == std::wstring_view::npos ? path : path.substr(separator + 1);
}

bool HasRvtExtension(std::wstring_view path) {
    const auto name = FileName(path);
    const auto dot = name.find_last_of(L'.');
    return dot != std::wstring_view::npos && EqualsIgnoreCase(name.substr(dot), L".rvt");
}

Result Inspect(const std::wstring& path) {
    if (!HasRvtExtension(path)) {
        return Failed(State::WrongExtension);
    }

    const HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return Failed(FileError(GetLastError()));
    }
    const std::unique_ptr<void, CloseFile> file(handle);
    if (GetFileType(file.get()) != FILE_TYPE_DISK) {
        return Failed(State::InvalidFile);
    }

    std::array<std::uint8_t, compoundFileSignature.size()> signature{};
    DWORD read = 0;
    if (!ReadFile(file.get(), signature.data(), static_cast<DWORD>(signature.size()), &read, nullptr)) {
        return Failed(FileError(GetLastError()));
    }
    if (signature != compoundFileSignature || read != signature.size()) {
        return Failed(State::InvalidFile);
    }
    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(file.get(), &fileSize)) {
        return Failed(FileError(GetLastError()));
    }
    if (fileSize.QuadPart < 512) {
        return Failed(State::DamagedFile);
    }

    // Keep this shared-read handle open through the OLE read so the file
    // cannot be replaced or written between checking the header and reading.
    return InspectStorage(path);
}

std::wstring VersionText(const Result& result) {
    return result.year == 0 ? L"—" : L"Revit " + std::to_wstring(result.year);
}

const wchar_t* StateText(State state) {
    switch (state) {
    case State::Recognized: return ui::recognized;
    case State::UnknownVersion: return ui::unknownVersion;
    case State::WrongExtension: return ui::wrongExtension;
    case State::InvalidFile: return ui::invalidFile;
    case State::DamagedFile: return ui::damagedFile;
    case State::FileInUse: return ui::fileInUse;
    case State::AccessDenied: return ui::accessDenied;
    case State::FileNotFound: return ui::fileNotFound;
    default: return ui::readError;
    }
}

} // namespace rvt
