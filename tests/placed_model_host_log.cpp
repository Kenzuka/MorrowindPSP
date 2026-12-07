#include <components/debug/debuglog.hpp>

#include <filesystem>

Log::Log(Debug::Level) : mShouldLog(false) {}
Log::~Log() = default;
Log& Log::operator<<(const std::filesystem::path&) { return *this; }
