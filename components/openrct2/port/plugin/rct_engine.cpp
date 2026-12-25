// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The engine's entry on the badge, in place of openrct2-ui/Ui.cpp, and its
// drawing engine: upstream's software engine (8 bits a pixel), whose picture
// goes to the app, which turns it into the panel's colours.

#include "rct_host.h"

#include <dirent.h>
#include <openrct2-ui/UiContext.h>
#include <openrct2-ui/drawing/engines/DrawingEngineFactory.hpp>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/cmdline/CommandLine.hpp>
#include <openrct2/core/rct_port.h>
#include <openrct2/drawing/X8DrawingEngine.h>
#include <openrct2/drawing/rct_store.h>
#include <openrct2/localisation/Date.h>
#include <openrct2/management/Finance.h>
#include <openrct2/peep/Guest.h>
#include <openrct2/platform/platform.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/interface/Widget.h>
#include <openrct2/interface/Window.h>
#include <openrct2/interface/Window_internal.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/world/Map.h>
#include <strings.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Drawing;
using namespace OpenRCT2::Ui;

#define RCT_DIR "/sd/rct"

namespace
{
    class TanmatsuDrawingEngine final : public X8DrawingEngine
    {
        static constexpr uint32_t panelWidth = 800, panelHeight = 480;
        bool _started = false;

    public:
        explicit TanmatsuDrawingEngine(const std::shared_ptr<IUiContext>& uiContext)
            : X8DrawingEngine(uiContext)
        {
        }

        void Initialise() override
        {
        }

        // The engine asks for the size in its settings first (640x480) and
        // for the window's size after that: only pictures of the panel's
        // size are shown.
        void Resize(uint32_t width, uint32_t height) override
        {
            ConfigureBits(width, height, width);
        }

        void SetPalette(const GamePalette& palette) override
        {
            uint8_t rgbx[PALETTE_SIZE * 4];
            for (int i = 0; i < PALETTE_SIZE; i++)
            {
                rgbx[i * 4 + 0] = palette.Colour[i].Red;
                rgbx[i * 4 + 1] = palette.Colour[i].Green;
                rgbx[i * 4 + 2] = palette.Colour[i].Blue;
                rgbx[i * 4 + 3] = 0;
            }
            rct_host_palette(rgbx, 0, PALETTE_SIZE);
        }

        void EndDraw() override
        {
            if (_width != panelWidth || _height != panelHeight)
                return;
            if (!_started)
            {
                if (!rct_host_video_start(panelWidth, panelHeight))
                    throw std::runtime_error("No memory for the picture");
                _started = true;
            }
            rct_host_present(_bits, static_cast<int>(_pitch));
            static RctPortCounts last;
            const RctPortCounts now = gRctPortCounts;
            rct_host_frame_stats(
                now.updates - last.updates, static_cast<unsigned>(now.updateUs - last.updateUs),
                static_cast<unsigned>(now.drawUs - last.drawUs));
            last = now;
        }
    };

    template<typename T> std::shared_ptr<T> toShared(std::unique_ptr<T>&& src)
    {
        return std::shared_ptr<T>(std::move(src));
    }

    // The park to open: the first line of start.txt, else the first scenario
    // in Scenarios. Empty: the title screen.
    std::string startPark()
    {
        char line[256] = "";
        if (FILE* f = fopen(RCT_DIR "/start.txt", "r"))
        {
            if (fgets(line, sizeof(line), f) != nullptr)
                line[strcspn(line, "\r\n")] = '\0';
            fclose(f);
        }
        if (line[0] != '\0')
            return line;
        std::string found;
        if (DIR* dir = opendir(RCT_DIR "/Scenarios"))
        {
            while (const dirent* e = readdir(dir))
            {
                const char* dot = strrchr(e->d_name, '.');
                if (dot != nullptr && (strcasecmp(dot, ".sea") == 0 || strcasecmp(dot, ".sc6") == 0))
                {
                    found = std::string(RCT_DIR "/Scenarios/") + e->d_name;
                    break;
                }
            }
            closedir(dir);
        }
        return found;
    }
} // namespace

// Debug builds: a line of the test script (port/app/rct_script.c), taken
// between two frames (rct_sdl.cpp asks before it reads the input).
//   status           the game's state in one line of the log
//   save <name>      the park to user/save/<name>.sv6
//   load <path>      a park or a saved game
//   windows          the open windows (class, place, size)
//   point <class> <widget>   the pointer to the middle of a window's widget
extern "C" void rct_sdl_point(int x, int y); // rct_sdl.cpp

extern "C" void rct_engine_commands(void)
{
    char line[200];
    if (!rct_host_command(line, sizeof(line)))
        return;
    char text[400];
    int cls = 0, widx = 0;
    if (strcmp(line, "windows") == 0)
    {
        std::string all = "script: windows (class@x,y+w,h):";
        for (const auto& w : g_window_list)
        {
            snprintf(
                text, sizeof(text), " %d@%d,%d+%d,%d", static_cast<int>(w->classification), static_cast<int>(w->windowPos.x),
                static_cast<int>(w->windowPos.y), static_cast<int>(w->width), static_cast<int>(w->height));
            all += text;
        }
        rct_host_log(all.c_str());
    }
    else if (sscanf(line, "point %d %d", &cls, &widx) == 2)
    {
        rct_window* w = window_find_by_class(static_cast<rct_windowclass>(cls));
        int count = 0;
        if (w != nullptr && w->widgets != nullptr)
        {
            while (w->widgets[count].type != WindowWidgetType::Last)
                count++;
        }
        if (w == nullptr || widx < 0 || widx >= count)
        {
            snprintf(text, sizeof(text), "script: point %d %d: NO such window or widget (%d widgets)", cls, widx, count);
        }
        else
        {
            const rct_widget& wd = w->widgets[widx];
            const int x = w->windowPos.x + (wd.left + wd.right) / 2, y = w->windowPos.y + (wd.top + wd.bottom) / 2;
            rct_sdl_point(x, y);
            snprintf(
                text, sizeof(text), "script: point %d %d: at %d,%d (widget type %d, %d widgets)", cls, widx, x, y,
                static_cast<int>(wd.type), count);
        }
        rct_host_log(text);
    }
    if (strncmp(line, "save ", 5) == 0)
    {
        const std::string path = std::string(RCT_DIR "/user/save/") + (line + 5) + ".sv6";
        const int64_t t0 = rct_host_time_us();
        const int ok = scenario_save(path.c_str(), 0x80000000);
        snprintf(
            text, sizeof(text), "script: save %s: %s in %d ms", path.c_str(), ok ? "done" : "FAILED",
            static_cast<int>((rct_host_time_us() - t0) / 1000));
        rct_host_log(text);
    }
    else if (strncmp(line, "load ", 5) == 0)
    {
        const int64_t t0 = rct_host_time_us();
        const bool ok = context_load_park_from_file(line + 5);
        snprintf(
            text, sizeof(text), "script: load %s: %s in %d ms", line + 5, ok ? "done" : "FAILED",
            static_cast<int>((rct_host_time_us() - t0) / 1000));
        rct_host_log(text);
    }
    if (strcmp(line, "status") == 0 || strncmp(line, "save ", 5) == 0 || strncmp(line, "load ", 5) == 0)
    {
        unsigned paths = 0, elements = 0;
        tile_element_iterator it;
        tile_element_iterator_begin(&it);
        while (tile_element_iterator_next(&it))
        {
            elements++;
            if (it.element->GetType() == TILE_ELEMENT_TYPE_PATH)
                paths++;
        }
        rct_store_stats s{};
        rct_store_get_stats(&s);
        snprintf(
            text, sizeof(text),
            "script: status: tick %u, month %d, guests %u, cash %lld, tile elements %u, path elements %u; store: pack %llu "
            "bytes (%llu kept, %llu written this run), handles %u, cache hits %u misses %u, read %llu bytes",
            static_cast<unsigned>(gCurrentTicks), static_cast<int>(gDateMonthsElapsed), static_cast<unsigned>(gNumGuestsInPark),
            static_cast<long long>(gCash), elements, paths, static_cast<unsigned long long>(s.packBytes),
            static_cast<unsigned long long>(s.packKept), static_cast<unsigned long long>(s.packWritten), s.handles, s.hits,
            s.misses, static_cast<unsigned long long>(s.readBytes));
        rct_host_log(text);
    }
}

std::unique_ptr<IDrawingEngine> OpenRCT2::Ui::CreateSoftwareDrawingEngine(const std::shared_ptr<IUiContext>& uiContext)
{
    return std::make_unique<TanmatsuDrawingEngine>(uiContext);
}

std::unique_ptr<IDrawingEngine> OpenRCT2::Ui::CreateHardwareDisplayDrawingEngine(const std::shared_ptr<IUiContext>& uiContext)
{
    return std::make_unique<TanmatsuDrawingEngine>(uiContext);
}

extern "C" int rct_engine_main(void)
{
    int rc = 1;
    try
    {
        // Sprite pixels stay on the card (drawing/rct_store.h): 2 MB of them in memory.
        rct_store_init(RCT_DIR "/user/sprites.pak", 2 * 1024 * 1024);

        const std::string park = startPark();
        std::vector<const char*> argv = { "openrct2" };
        if (!park.empty())
            argv.push_back(park.c_str());
        argv.push_back("--user-data-path=" RCT_DIR "/user");
        argv.push_back("--openrct2-data-path=" RCT_DIR "/openrct2");
        argv.push_back("--rct2-data-path=" RCT_DIR);
        // For a look at a start that fails: every step of the engine in the
        // log, when verbose.txt begins with a "v" (a file on the card cannot
        // be removed over badgelink, so its text is the switch).
        if (FILE* f = fopen(RCT_DIR "/verbose.txt", "r"))
        {
            int first = fgetc(f);
            fclose(f);
            if (first == 'v')
            {
                argv.push_back("--verbose");
            }
        }
        const auto argc = static_cast<int>(argv.size());
        argv.push_back(nullptr);
        rct_host_log(park.empty() ? "No park named: the title screen" : park.c_str());

        const int runGame = cmdline_run(argv.data(), argc);
        core_init();
        if (runGame == EXITCODE_CONTINUE)
        {
            auto env = toShared(CreatePlatformEnvironment());
            auto audioContext = toShared(Audio::CreateDummyAudioContext());
            auto uiContext = toShared(CreateUiContext(env));
            auto context = CreateContext(env, audioContext, uiContext);
            rc = context->RunOpenRCT2(argc, argv.data());
        }
        else
            rc = runGame == EXITCODE_FAIL ? 1 : 0;
    }
    catch (const std::exception& e)
    {
        rct_host_log("The engine stopped on an exception:");
        rct_host_log(e.what());
    }
    return rc;
}
