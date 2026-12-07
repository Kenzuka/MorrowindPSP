#include <components/debug/debuglog.hpp>

#include <pspdebug.h>

#include <streambuf>
#include <string_view>

namespace
{
    class PspDebugBuffer final : public std::streambuf
    {
    protected:
        int_type overflow(int_type value) override
        {
            if (!traits_type::eq_int_type(value, traits_type::eof()))
            {
                const char character = traits_type::to_char_type(value);
                pspDebugScreenPrintf("%c", character);
            }
            return traits_type::not_eof(value);
        }
    };

    PspDebugBuffer sPspDebugBuffer;
    bool sBufferInstalled = false;

    void write_utf8(std::u8string_view value)
    {
        std::cout.write(reinterpret_cast<const char*>(value.data()),
            static_cast<std::streamsize>(value.size()));
    }
}

Debug::Level Log::sMinDebugLevel = Debug::Warning;
bool Log::sWriteLevel = false;

Log::Log(Debug::Level level)
    : mShouldLog(level <= sMinDebugLevel)
{
    if (!sBufferInstalled)
    {
        std::cout.rdbuf(&sPspDebugBuffer);
        sBufferInstalled = true;
    }

    if (mShouldLog)
    {
        const char* label = level == Debug::Error ? "ERROR"
            : level == Debug::Warning ? "WARNING" : "OPENMW";
        std::cout << "[OpenMW " << label << "] ";
    }
}

Log::~Log()
{
    if (mShouldLog)
        std::cout << '\n';
}

Log& Log::operator<<(const std::filesystem::path& value)
{
    if (mShouldLog)
        std::cout << value.string();
    return *this;
}

Log& Log::operator<<(const std::u8string& value)
{
    return *this << std::u8string_view(value);
}

Log& Log::operator<<(std::u8string_view value)
{
    if (mShouldLog)
        write_utf8(value);
    return *this;
}

Log& Log::operator<<(const char8_t* value)
{
    if (mShouldLog && value != nullptr)
        write_utf8(value);
    return *this;
}
