#pragma once

// Scratch files for tests that touch the disk: a fresh folder per test, and whole-file reads and writes.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

namespace fr::test {

// A fresh, empty directory under the system temp folder, named for its test and removed at scope exit.
struct TempDir {
    std::filesystem::path path;

    explicit TempDir(const char* p_Name) : path(std::filesystem::temp_directory_path() / p_Name) {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }

    ~TempDir() {
        std::error_code s_Error;
        std::filesystem::remove_all(path, s_Error);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

inline void WriteFile(const std::filesystem::path& p_Path, const std::string& p_Text) {
    std::ofstream s_Out(p_Path, std::ios::binary);
    s_Out << p_Text;
}

inline std::string ReadFile(const std::filesystem::path& p_Path) {
    std::ifstream s_In(p_Path, std::ios::binary);
    return {std::istreambuf_iterator<char>(s_In), std::istreambuf_iterator<char>()};
}

inline std::vector<uint8_t> Bytes(const std::string& p_Text) {
    return {p_Text.begin(), p_Text.end()};
}

} // namespace fr::test
