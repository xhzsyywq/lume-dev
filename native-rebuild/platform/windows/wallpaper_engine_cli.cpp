#include "platform/windows/wallpaper_engine_cli.h"

#include <windows.h>

namespace lume::platform::windows {
namespace {

std::wstring Wide(const std::string& value) {
    if (value.empty()) return {};
    const int characters = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                                               nullptr, 0);
    if (characters <= 0) return {};
    std::wstring result(static_cast<std::size_t>(characters), L'\0');
    if (MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                            result.data(), characters) != characters)
        return {};
    return result;
}

// CreateProcessW takes one command line, so every argument that contains a space or
// a quote has to be quoted the way CommandLineToArgvW will read it back.
void Append(std::wstring& line, const std::wstring& argument) {
    if (!line.empty()) line.push_back(L' ');
    if (argument.find_first_of(L" \t\"") == std::wstring::npos) {
        line += argument;
        return;
    }
    line.push_back(L'"');
    std::size_t backslashes = 0;
    for (const wchar_t character : argument) {
        if (character == L'\\') {
            ++backslashes;
            continue;
        }
        if (character == L'"') {
            line.append(backslashes * 2 + 1, L'\\');
            line.push_back(L'"');
        } else {
            line.append(backslashes, L'\\');
            line.push_back(character);
        }
        backslashes = 0;
    }
    line.append(backslashes * 2, L'\\');
    line.push_back(L'"');
}

}  // namespace

bool RunEngineCommand(const std::string& executable, const std::vector<std::string>& arguments,
                      unsigned timeoutMs, std::string& error) {
    error.clear();
    const auto path = Wide(executable);
    if (path.empty()) {
        error = "WALLPAPER_ENGINE_MISSING";
        return false;
    }
    std::wstring line;
    Append(line, L"\"" + path + L"\"");
    for (const auto& argument : arguments) {
        const auto value = Wide(argument);
        if (value.empty() && !argument.empty()) {
            error = "WALLPAPER_ENGINE_COMMAND";
            return false;
        }
        Append(line, value);
    }
    std::vector<wchar_t> mutableLine(line.begin(), line.end());
    mutableLine.push_back(L'\0');
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    // The control process only speaks to the running engine and must never flash a
    // console window over the user's desktop.
    if (!CreateProcessW(path.c_str(), mutableLine.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
        error = "WALLPAPER_ENGINE_SPAWN";
        return false;
    }
    const auto wait = WaitForSingleObject(process.hProcess, timeoutMs);
    if (wait != WAIT_OBJECT_0) {
        // The engine may keep running as the desktop wallpaper; only the control
        // process is ours to stop, and only when it failed to exit in time.
        TerminateProcess(process.hProcess, 1);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        error = "WALLPAPER_ENGINE_TIMEOUT";
        return false;
    }
    DWORD exitCode = 0;
    const bool read = GetExitCodeProcess(process.hProcess, &exitCode) != FALSE;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (!read || exitCode != 0) {
        error = "WALLPAPER_ENGINE_COMMAND";
        return false;
    }
    return true;
}

}  // namespace lume::platform::windows
