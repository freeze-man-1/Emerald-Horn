// Starts another program, without a window for its messages; they go to a file.
#pragma once
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace process {

class Running {
public:
    Running(const std::filesystem::path& program, const std::vector<std::filesystem::path>& arguments, const std::filesystem::path& log) {
#ifdef _WIN32
        std::wstring line = L"\"" + program.native() + L"\""; for (const auto& a : arguments) line += L" \"" + a.native() + L"\"";      // paths never end in a backslash here
        SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE}; STARTUPINFOW info{}; info.cb = sizeof info;
        const HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr), in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
        if (out != INVALID_HANDLE_VALUE) { info.dwFlags = STARTF_USESTDHANDLES; info.hStdOutput = info.hStdError = out; info.hStdInput = in; }
        const bool started = CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &info, &info_);
        if (out != INVALID_HANDLE_VALUE) CloseHandle(out); if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
        if (!started) throw std::runtime_error("Could not start " + program.filename().string() + ".");
        CloseHandle(info_.hThread);
#else
        std::vector<std::string> words{program.string()}; for (const auto& a : arguments) words.push_back(a.string());
        std::vector<char*> list; for (auto& w : words) list.push_back(w.data()); list.push_back(nullptr);
        child_ = fork(); if (child_ < 0) throw std::runtime_error("Could not start " + program.filename().string() + ".");
        if (!child_) { const int out = open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644); if (out >= 0) { dup2(out, 1); dup2(out, 2); } execv(list[0], list.data()); _exit(127); }
#endif
    }
    Running(const Running&) = delete;
    // Its result once it has ended. Waits for that at most as long as told.
    std::optional<int> ended(unsigned milliseconds) {
#ifdef _WIN32
        if (!info_.hProcess) return result_;
        if (WaitForSingleObject(info_.hProcess, milliseconds) != WAIT_OBJECT_0) return std::nullopt;
        DWORD code = 1; GetExitCodeProcess(info_.hProcess, &code); CloseHandle(info_.hProcess); info_.hProcess = nullptr; return result_ = int(code);
#else
        for (unsigned waited = 0; !result_; waited += 5) {
            int status = 0; if (waitpid(child_, &status, WNOHANG) == child_) result_ = WIFEXITED(status) ? WEXITSTATUS(status) : 1; else if (waited >= milliseconds) return std::nullopt; else usleep(5000);
        }
        return result_;
#endif
    }
private:
    std::optional<int> result_;
#ifdef _WIN32
    PROCESS_INFORMATION info_{};
#else
    pid_t child_ = -1;
#endif
};
inline int run(const std::filesystem::path& program, const std::vector<std::filesystem::path>& arguments, const std::filesystem::path& log) {
    Running child(program, arguments, log); for (;;) if (const auto code = child.ended(1000)) return *code;
}

} // namespace process
