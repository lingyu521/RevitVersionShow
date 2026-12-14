#pragma once

#include <string>
#include <string_view>

namespace rvt {

enum class State {
    Recognized,
    UnknownVersion,
    WrongExtension,
    InvalidFile,
    DamagedFile,
    FileInUse,
    AccessDenied,
    FileNotFound,
    ReadError
};

struct Result {
    State state = State::UnknownVersion;
    int year = 0;
    std::wstring build;
};

// The calling thread must initialize COM.
Result Inspect(const std::wstring& path);
bool HasRvtExtension(std::wstring_view path);
std::wstring_view FileName(std::wstring_view path);
std::wstring VersionText(const Result& result);
const wchar_t* StateText(State state);

} // namespace rvt
