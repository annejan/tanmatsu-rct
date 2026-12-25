// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the engine asks of a PC and the badge does not have: zip archives,
// PNG pictures, OpenSSL, right-to-left text, a home folder, a locale.
// Each of these files of upstream is left out of the build
// (components/openrct2/CMakeLists.txt) and answered here.

#include "rct_host.h"
#include "rct_mini.h"

#include <openrct2-ui/UiContext.h>
#include <openrct2/config/Config.h>
#include <openrct2/core/Crypt.h>
#include <openrct2/core/File.h>
#include <openrct2/core/IStream.hpp>
#include <openrct2/core/Imaging.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/core/RTL.h>
#include <openrct2/core/String.hpp>
#include <openrct2/core/Zip.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/platform/Crash.h>
#include <openrct2/platform/Platform2.h>
#include <openrct2/platform/platform.h>
#include <openrct2/ui/UiContext.h>

// ---- An entity slot is 320 bytes here (patch_engine.py, world/Sprite.h) ----
#include <openrct2/peep/Guest.h>
#include <openrct2/peep/Staff.h>
#include <openrct2/ride/Vehicle.h>
#include <openrct2/world/Sprite.h>
static_assert(sizeof(Guest) <= sizeof(rct_sprite), "a guest does not fit an entity slot");
static_assert(sizeof(Staff) <= sizeof(rct_sprite), "a staff member does not fit an entity slot");
static_assert(sizeof(Vehicle) <= sizeof(rct_sprite), "a vehicle does not fit an entity slot");

// ---- core/Zip.cpp (libzip): .parkobj files are read with rct_mini, none is written ----
static std::string NormaliseZipPath(std::string_view path)
{
    std::string result(path);
    for (auto& ch : result)
    {
        if (ch == '\\')
        {
            ch = '/';
        }
    }
    return result;
}

std::optional<size_t> IZipArchive::GetIndexFromPath(std::string_view path) const
{
    auto normalisedPath = NormaliseZipPath(path);
    if (!normalisedPath.empty())
    {
        auto numFiles = GetNumFiles();
        for (size_t i = 0; i < numFiles; i++)
        {
            if (NormaliseZipPath(GetFileName(i)) == normalisedPath)
            {
                return i;
            }
        }
    }
    return std::nullopt;
}

bool IZipArchive::Exists(std::string_view path) const
{
    return GetIndexFromPath(path).has_value();
}

namespace
{
    class MiniZipArchive final : public IZipArchive
    {
        FILE* _file;
        std::vector<rct_mini::ZipEntry> _entries;

    public:
        explicit MiniZipArchive(std::string_view path)
        {
            _file = fopen(std::string(path).c_str(), "rb");
            if (_file == nullptr)
            {
                throw IOException("Unable to open zip file: " + std::string(path));
            }
            if (!rct_mini::ZipList(_file, _entries))
            {
                fclose(_file);
                throw IOException("Not a zip file that is read here: " + std::string(path));
            }
        }

        ~MiniZipArchive() override
        {
            fclose(_file);
        }

        size_t GetNumFiles() const override
        {
            return _entries.size();
        }

        std::string GetFileName(size_t index) const override
        {
            return index < _entries.size() ? _entries[index].name : std::string();
        }

        uint64_t GetFileSize(size_t index) const override
        {
            return index < _entries.size() ? _entries[index].size : 0;
        }

        std::vector<uint8_t> GetFileData(std::string_view path) const override
        {
            std::vector<uint8_t> data;
            auto index = GetIndexFromPath(path);
            if (index.has_value() && !rct_mini::ZipRead(_file, _entries[*index], data))
            {
                throw IOException("A damaged file in a zip: " + std::string(path));
            }
            return data;
        }

        std::unique_ptr<OpenRCT2::IStream> GetFileStream(std::string_view path) const override
        {
            if (!GetIndexFromPath(path).has_value())
            {
                return nullptr;
            }
            return std::make_unique<OpenRCT2::MemoryStream>(GetFileData(path));
        }

        void SetFileData(std::string_view path, std::vector<uint8_t>&&) override
        {
            throw IOException("Zip archives are not written on the badge: " + std::string(path));
        }

        void DeleteFile(std::string_view path) override
        {
            throw IOException("Zip archives are not written on the badge: " + std::string(path));
        }

        void RenameFile(std::string_view path, std::string_view) override
        {
            throw IOException("Zip archives are not written on the badge: " + std::string(path));
        }
    };
} // namespace

namespace Zip
{
    std::unique_ptr<IZipArchive> Open(std::string_view path, ZIP_ACCESS access)
    {
        if (access != ZIP_ACCESS::READ)
        {
            throw IOException("Zip archives are not written on the badge: " + std::string(path));
        }
        return std::make_unique<MiniZipArchive>(path);
    }

    std::unique_ptr<IZipArchive> TryOpen(std::string_view path, ZIP_ACCESS access)
    {
        try
        {
            return Open(path, access);
        }
        catch (const std::exception&)
        {
            return nullptr;
        }
    }
} // namespace Zip

// ---- core/Imaging.cpp (libpng): PNG pictures are read with rct_mini, none is written ----
namespace Imaging
{
    IMAGE_FORMAT GetImageFormatFromPath(std::string_view path)
    {
        if (String::EndsWith(path, ".png", true))
        {
            return IMAGE_FORMAT::PNG;
        }
        return IMAGE_FORMAT::UNKNOWN;
    }

    Image ReadFromBuffer(const std::vector<uint8_t>& buffer, IMAGE_FORMAT format)
    {
        if (format != IMAGE_FORMAT::PNG && format != IMAGE_FORMAT::PNG_32)
        {
            throw std::runtime_error("Only PNG pictures are read on the badge");
        }
        // As upstream's ReadPng(): Depth and Stride say 8 bits for every
        // picture that was not asked for as 32.
        bool expandTo32 = format == IMAGE_FORMAT::PNG_32;
        rct_mini::Png png;
        const char* error = rct_mini::PngDecode(buffer.data(), buffer.size(), expandTo32, png);
        if (error != nullptr)
        {
            throw std::runtime_error(error);
        }
        Image img;
        img.Width = png.width;
        img.Height = png.height;
        img.Depth = expandTo32 ? 32 : 8;
        img.Stride = png.width * (expandTo32 ? 4 : 1);
        if (!png.rgba)
        {
            // Upstream's block is 4 bytes a pixel for every picture.
            png.pixels.resize(static_cast<size_t>(png.width) * png.height * 4);
        }
        img.Pixels = std::move(png.pixels);
        return img;
    }

    Image ReadFromFile(std::string_view path, IMAGE_FORMAT format)
    {
        if (format == IMAGE_FORMAT::AUTOMATIC)
        {
            format = GetImageFormatFromPath(path);
        }
        return ReadFromBuffer(File::ReadAllBytes(path), format);
    }

    void WriteToFile(std::string_view path, const Image&, IMAGE_FORMAT)
    {
        throw std::runtime_error("Pictures are not written on the badge: " + std::string(path));
    }

    void SetReader(IMAGE_FORMAT, ImageReaderFunc)
    {
    }
} // namespace Imaging

// ---- core/Crypt.OpenSSL.cpp: only network play signs and hashes ----
namespace Crypt
{
    std::unique_ptr<Sha1Algorithm> CreateSHA1()
    {
        throw std::runtime_error("SHA-1 is not on the badge");
    }

    std::unique_ptr<Sha256Algorithm> CreateSHA256()
    {
        throw std::runtime_error("SHA-256 is not on the badge");
    }

    std::unique_ptr<RsaAlgorithm> CreateRSA()
    {
        throw std::runtime_error("RSA is not on the badge");
    }

    std::unique_ptr<RsaKey> CreateRSAKey()
    {
        throw std::runtime_error("RSA is not on the badge");
    }
} // namespace Crypt

// ---- core/RTL.ICU.cpp: text stays in the order it is stored ----
std::string FixRTL(std::string& input)
{
    return input;
}

// ---- platform/Crash.cpp (breakpad): the port kit keeps the crash record ----
CExceptionHandler crash_init()
{
    return nullptr;
}

// ---- platform/Linux.cpp, platform/Platform.Linux.cpp ----
uint16_t platform_get_locale_language()
{
    return LANGUAGE_ENGLISH_UK;
}

CurrencyType platform_get_locale_currency()
{
    return CurrencyType::Pounds;
}

MeasurementFormat platform_get_locale_measurement_format()
{
    return MeasurementFormat::Metric;
}

bool platform_get_steam_path(utf8*, size_t)
{
    return false;
}

namespace Platform
{
    // The three folders are named on the engine's command line
    // (rct_engine.cpp); these are only what stands behind them.
    std::string GetFolderPath(SPECIAL_FOLDER)
    {
        return "/sd/rct/user";
    }

    std::string GetDocsPath()
    {
        return "/sd/rct";
    }

    std::string GetInstallPath()
    {
        return "/sd/rct/openrct2";
    }

    std::string GetCurrentExecutablePath()
    {
        return "/sd/rct/rct.plg";
    }

    utf8* StrDecompToPrecomp(utf8* input)
    {
        return input;
    }

    bool HandleSpecialCommandLineArgument(const char*)
    {
        return false;
    }
} // namespace Platform

// ---- openrct2-ui/UiContext.Linux.cpp: no desktop behind the game ----
namespace OpenRCT2::Ui
{
    class TanmatsuPlatformUiContext final : public IPlatformUiContext
    {
    public:
        void SetWindowIcon(SDL_Window*) override
        {
        }
        bool IsSteamOverlayAttached() override
        {
            return false;
        }
        void ShowMessageBox(SDL_Window*, const std::string& message) override
        {
            rct_host_log(message.c_str());
        }
        bool HasMenuSupport() override
        {
            return false;
        }
        int32_t ShowMenuDialog(const std::vector<std::string>&, const std::string&, const std::string&) override
        {
            return -1;
        }
        void OpenFolder(const std::string&) override
        {
        }
        void OpenURL(const std::string&) override
        {
        }
        std::string ShowFileDialog(SDL_Window*, const FileDialogDesc&) override
        {
            return {};
        }
        std::string ShowDirectoryDialog(SDL_Window*, const std::string&) override
        {
            return {};
        }
        bool HasFilePicker() const override
        {
            return false;
        }
    };

    IPlatformUiContext* CreatePlatformUiContext()
    {
        return new TanmatsuPlatformUiContext();
    }
} // namespace OpenRCT2::Ui

// ---- The C library: one user, no home folder ----
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {

mode_t umask(mode_t)
{
    return 0;
}

// Not 0: the engine warns a user who runs it as root.
uid_t getuid(void)
{
    return 1000;
}

uid_t geteuid(void)
{
    return 1000;
}

struct passwd* getpwuid(uid_t)
{
    return nullptr;
}

} // extern "C"
