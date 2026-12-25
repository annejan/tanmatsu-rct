// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the engine asks of a PC and the badge does not have: zip archives,
// PNG pictures, OpenSSL, right-to-left text, a home folder, a locale.
// Each of these files of upstream is left out of the build
// (components/openrct2/CMakeLists.txt) and answered here.

#include "rct_host.h"

#include <openrct2-ui/UiContext.h>
#include <openrct2/config/Config.h>
#include <openrct2/core/Crypt.h>
#include <openrct2/core/IStream.hpp>
#include <openrct2/core/Imaging.h>
#include <openrct2/core/RTL.h>
#include <openrct2/core/Zip.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/platform/Crash.h>
#include <openrct2/platform/Platform2.h>
#include <openrct2/platform/platform.h>
#include <openrct2/ui/UiContext.h>

// ---- core/Zip.cpp (libzip): .parkobj and .parkseq files are not read ----
std::optional<size_t> IZipArchive::GetIndexFromPath(std::string_view) const
{
    return std::nullopt;
}

bool IZipArchive::Exists(std::string_view) const
{
    return false;
}

namespace Zip
{
    std::unique_ptr<IZipArchive> Open(std::string_view path, ZIP_ACCESS)
    {
        throw IOException("Zip archives are not read on the badge: " + std::string(path));
    }

    std::unique_ptr<IZipArchive> TryOpen(std::string_view, ZIP_ACCESS)
    {
        return nullptr;
    }
} // namespace Zip

// ---- core/Imaging.cpp (libpng): no PNG pictures, no screenshots ----
namespace Imaging
{
    IMAGE_FORMAT GetImageFormatFromPath(std::string_view)
    {
        return IMAGE_FORMAT::UNKNOWN;
    }

    Image ReadFromFile(std::string_view path, IMAGE_FORMAT)
    {
        throw std::runtime_error("Pictures are not read on the badge: " + std::string(path));
    }

    Image ReadFromBuffer(const std::vector<uint8_t>&, IMAGE_FORMAT)
    {
        throw std::runtime_error("Pictures are not read on the badge");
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

uid_t getuid(void)
{
    return 0;
}

uid_t geteuid(void)
{
    return 0;
}

struct passwd* getpwuid(uid_t)
{
    return nullptr;
}

} // extern "C"
