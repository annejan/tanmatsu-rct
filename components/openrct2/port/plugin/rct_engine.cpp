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
#include <openrct2/audio/AudioMixer.h>
#include <openrct2/audio/audio.h>
#include <openrct2/cmdline/CommandLine.hpp>
#include <openrct2/core/rct_port.h>
#include <openrct2/drawing/X8DrawingEngine.h>
#include <openrct2/drawing/rct_store.h>
#include <openrct2/localisation/Date.h>
#include <openrct2/core/rct_pair.h>
#include <openrct2/paint/rct_paint_bound.h>
#include <openrct2/management/Finance.h>
#include <openrct2/peep/Guest.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/platform/platform.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/interface/Widget.h>
#include <openrct2/interface/Window.h>
#include <openrct2/interface/Window_internal.h>
#include <openrct2/ui/UiContext.h>
#include <openrct2/world/Map.h>
#include <strings.h>
#include <sys/stat.h>

void RctSoundFrame(); // rct_sound.cpp

using namespace OpenRCT2;
using namespace OpenRCT2::Drawing;
using namespace OpenRCT2::Ui;

#define RCT_DIR "/sd/rct"

// The toolbars have a plain background (patch_engine.py, TopToolbar.cpp):
// the view under a see-through toolbar is painted again at every step of
// a scroll. seethrough.txt on the card, beginning with "y", gives
// upstream's look back.
bool gRctOpaqueToolbars = true;
extern bool gRctMoveUnderWindows; // interface/Viewport.cpp (patch_engine.py)

namespace
{
    void noteLastPark();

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
            RctSoundFrame();
            noteLastPark();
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

    std::string firstLine(const char* path)
    {
        char line[256] = "";
        if (FILE* f = fopen(path, "r"))
        {
            if (fgets(line, sizeof(line), f) != nullptr)
                line[strcspn(line, "\r\n")] = '\0';
            fclose(f);
        }
        return line;
    }

    bool fileExists(const std::string& path)
    {
        struct stat st;
        return stat(path.c_str(), &st) == 0;
    }

    std::string lastWritten;

    // The park to open. Empty: the title screen.
    // 1. user/next.txt: the park that the player chose in the game's own
    //    windows (RctSwitchPark() below). Used once.
    // 2. user/last.txt: the park or the saved game that was open last. It
    //    is put aside while it loads (last.trying) and written again when
    //    the park is on the panel, so a file that cannot be loaded is not
    //    tried at every start.
    // 3. start.txt, a path written by hand.
    std::string startPark()
    {
        std::string park = firstLine(RCT_DIR "/user/next.txt");
        if (!park.empty())
        {
            remove(RCT_DIR "/user/next.txt");
            if (fileExists(park))
            {
                rct_host_log("The park that was chosen in the game (user/next.txt):");
                return park;
            }
        }
        park = firstLine(RCT_DIR "/user/last.txt");
        if (!park.empty())
        {
            remove(RCT_DIR "/user/last.trying");
            rename(RCT_DIR "/user/last.txt", RCT_DIR "/user/last.trying");
            if (fileExists(park))
            {
                rct_host_log("The park that was open last (user/last.txt):");
                return park;
            }
        }
        park = firstLine(RCT_DIR "/start.txt");
        if (!park.empty() && fileExists(park))
        {
            rct_host_log("The park of start.txt:");
            return park;
        }
        return "";
    }

    // The park on the panel is the one to open at the next start.
    void noteLastPark()
    {
        if (gScreenFlags != SCREEN_FLAGS_PLAYING || gCurrentLoadedPath.empty() || gCurrentLoadedPath == lastWritten)
            return;
        lastWritten = gCurrentLoadedPath;
        if (FILE* f = fopen(RCT_DIR "/user/last.txt", "w"))
        {
            fprintf(f, "%s\n", lastWritten.c_str());
            fclose(f);
        }
        remove(RCT_DIR "/user/last.trying");
    }
} // namespace

// Debug builds: a line of the test script (port/app/rct_script.c), taken
// between two frames (rct_sdl.cpp asks before it reads the input).
//   status           the game's state in one line of the log
//   save <name>      the park to user/save/<name>.sv6
//   load <path>      a park or a saved game
//   windows          the open windows (class, place, size)
//   point <class> <widget>   the pointer to the middle of a window's widget
//   scroll <dx> <dy> <frames>   the main view moves by dx,dy pixels a picture for so many pictures; the
//                    time of a picture goes to the log at the end
//   view <x> <y>     the main view to a place (its top left corner; "status" names the place)
//   windows under|around   a scroll with a window open: the port's way or upstream's
//   redraw           the whole screen is drawn again
//   threads 1|2      the painter's threads (core/rct_pair.h)
//   convert 1|2      the cores that turn a picture into the panel's colours
//   margin full|park the painter looks 2,128 pixels below a rectangle as upstream does, or only at the tiles
//                    that reach it (paint/rct_paint_bound.h)
extern "C" void rct_sdl_point(int x, int y); // rct_sdl.cpp

namespace
{
    struct ScrollRun
    {
        int dx, dy, left, frames;
        int64_t startUs;
        RctPortCounts start;
        unsigned stepFrames; // the pictures drawn at the last step
    } scrollRun;

    // One step of a "scroll" command; true while it runs.
    bool scrollStep()
    {
        if (scrollRun.frames == 0)
            return false;
        rct_window* w = window_get_main();
        if (scrollRun.left > 0 && w != nullptr)
        {
            // One step a picture. The engine asks for input more often than
            // it draws when nothing changed: 60 steps were gone in 17 ms then.
            if (scrollRun.left < scrollRun.frames && gRctPortCounts.frames == scrollRun.stepFrames)
                return true;
            scrollRun.stepFrames = gRctPortCounts.frames;
            w->savedViewPos.x += scrollRun.dx;
            w->savedViewPos.y += scrollRun.dy;
            scrollRun.left--;
            return true;
        }
        const RctPortCounts now = gRctPortCounts;
        const unsigned frames = now.frames - scrollRun.start.frames;
        char text[400];
        snprintf(
            text, sizeof(text),
            "script: scroll %d,%d: %u pictures in %d ms (%.1f a second); a picture: engine draw %.1f ms, all %.1f ms; %u game "
            "updates",
            scrollRun.dx, scrollRun.dy, frames, static_cast<int>((rct_host_time_us() - scrollRun.startUs) / 1000),
            frames * 1e6 / static_cast<double>(rct_host_time_us() - scrollRun.startUs),
            (now.drawUs - scrollRun.start.drawUs) / 1e3 / (frames ? frames : 1),
            (rct_host_time_us() - scrollRun.startUs) / 1e3 / (frames ? frames : 1), now.updates - scrollRun.start.updates);
        rct_host_log(text);
        scrollRun.frames = 0;
        return false;
    }
} // namespace

extern "C" void rct_engine_commands(void)
{
    // The script waits until a scroll is done: its next line is not taken before.
    if (scrollStep())
        return;
    char line[200];
    if (!rct_host_command(line, sizeof(line)))
        return;
    int a = 0, b = 0, c = 0;
    if (sscanf(line, "scroll %d %d %d", &a, &b, &c) == 3 && c > 0)
    {
        scrollRun = { a, b, c, c, rct_host_time_us(), gRctPortCounts };
        return;
    }
    if (sscanf(line, "view %d %d", &a, &b) == 2)
    {
        if (rct_window* w = window_get_main())
        {
            w->savedViewPos = { a, b };
        }
        return;
    }
    if (strncmp(line, "threads ", 8) == 0)
    {
        gRctTwoThreads = atoi(line + 8) == 2;
        rct_host_log(gRctTwoThreads ? "script: two threads paint" : "script: one thread paints");
        return;
    }
    if (strncmp(line, "convert ", 8) == 0)
    {
        rct_host_convert_cores(atoi(line + 8));
        rct_host_log(atoi(line + 8) == 2 ? "script: two cores convert" : "script: one core converts");
        return;
    }
    // "rows upstream|park": how far below a rectangle the painter looks
    // (paint/rct_paint_bound.h). "toolbars see|plain": see-through toolbars
    // as upstream has them, or the plain background.
    if (strncmp(line, "rows ", 5) == 0)
    {
        gRctPaintUpstreamRows = strcmp(line + 5, "upstream") == 0;
        gfx_invalidate_screen();
        char said[96];
        snprintf(said, sizeof(said), "script: rows %s; the painter looked %d pixels below a rectangle", line + 5, static_cast<int>(gRctPaintMargin));
        rct_host_log(said);
        return;
    }
    // "windows under|around": a scroll moves the picture under a plain
    // window (patch_engine.py, Viewport.cpp), or cuts the view around it
    // as upstream does.
    if (strcmp(line, "windows under") == 0 || strcmp(line, "windows around") == 0)
    {
        gRctMoveUnderWindows = strcmp(line + 8, "under") == 0;
        gfx_invalidate_screen();
        rct_host_log(gRctMoveUnderWindows ? "script: windows under" : "script: windows around");
        return;
    }
    if (strcmp(line, "redraw") == 0)
    {
        gfx_invalidate_screen();
        return;
    }
    if (strncmp(line, "toolbars ", 9) == 0)
    {
        gRctOpaqueToolbars = strcmp(line + 9, "see") != 0;
        for (auto cls : { WC_TOP_TOOLBAR, WC_BOTTOM_TOOLBAR })
            if (auto* w = window_find_by_class(cls))
                w->flags = gRctOpaqueToolbars ? (w->flags & ~WF_TRANSPARENT) : (w->flags | WF_TRANSPARENT);
        gfx_invalidate_screen();
        rct_host_log(gRctOpaqueToolbars ? "script: toolbars plain" : "script: toolbars see-through");
        return;
    }
    if (strncmp(line, "margin ", 7) == 0)
    {
        gRctPaintFullMargin = strcmp(line + 7, "full") == 0;
        gfx_invalidate_screen();
        rct_host_log(gRctPaintFullMargin ? "script: margin full (as upstream)" : "script: margin park");
        return;
    }
    // Sound for a test: "sound <number> <loop>" plays an effect at full
    // volume (loop -1: without end), "play <file>" a music file; "off" for
    // the number or the file ends it.
    static void* testEffect = nullptr;
    static void* testMusic = nullptr;
    if (strncmp(line, "sound ", 6) == 0)
    {
        Mixer_Stop_Channel(testEffect);
        testEffect = nullptr;
        if (sscanf(line + 6, "%d %d", &a, &b) >= 1)
        {
            testEffect = Mixer_Play_Effect(static_cast<Audio::SoundId>(a), b, MIXER_VOLUME_MAX, 0.5f, 1.0, 0);
        }
        rct_host_log(testEffect != nullptr ? "script: sound: an effect plays" : "script: sound: no effect plays");
        return;
    }
    if (strncmp(line, "play ", 5) == 0)
    {
        Mixer_Stop_Channel(testMusic);
        testMusic = strcmp(line + 5, "off") == 0 ? nullptr : Mixer_Play_Music(line + 5, MIXER_LOOP_INFINITE);
        rct_host_log(testMusic != nullptr ? "script: play: a music file plays" : "script: play: no music file plays");
        return;
    }
    char text[560];
    int cls = 0, widx = 0;
    if (strcmp(line, "windows") == 0)
    {
        std::string all = "script: windows (class@x,y+w,h/flags):";
        for (const auto& w : g_window_list)
        {
            snprintf(
                text, sizeof(text), " %d@%d,%d+%d,%d/%x", static_cast<int>(w->classification), static_cast<int>(w->windowPos.x),
                static_cast<int>(w->windowPos.y), static_cast<int>(w->width), static_cast<int>(w->height),
                static_cast<unsigned>(w->flags));
            all += text;
        }
        rct_host_log(all.c_str());
    }
    else if (sscanf(line, "item %d", &a) == 1)
    {
        // A line of the open menu (a dropdown): its lines are 12 pixels high.
        rct_window* w = window_find_by_class(WC_DROPDOWN);
        if (w != nullptr)
        {
            rct_sdl_point(w->windowPos.x + w->width / 2, w->windowPos.y + 2 + a * 12 + 6);
        }
        snprintf(text, sizeof(text), "script: item %d: %s", a, w != nullptr ? "pointed at" : "NO menu is open");
        rct_host_log(text);
    }
    else if (strcmp(line, "ridemusic") == 0)
    {
        // For a test of several music files at once: every ride plays music.
        int rides = 0;
        for (auto& ride : GetRideManager())
        {
            ride.lifecycle_flags |= RIDE_LIFECYCLE_MUSIC;
            rides++;
        }
        snprintf(text, sizeof(text), "script: ridemusic: music is on for %d rides", rides);
        rct_host_log(text);
    }
    else if (sscanf(line, "point %d %d %d %d", &cls, &widx, &a, &b) == 4)
    {
        // A place in a widget, counted from its top left corner (a line of a list).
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
            const int x = w->windowPos.x + wd.left + a, y = w->windowPos.y + wd.top + b;
            rct_sdl_point(x, y);
            snprintf(
                text, sizeof(text), "script: point %d %d: at %d,%d (widget %d,%d to %d,%d, type %d, %d widgets)", cls, widx, x, y,
                static_cast<int>(wd.left), static_cast<int>(wd.top), static_cast<int>(wd.right), static_cast<int>(wd.bottom),
                static_cast<int>(wd.type), count);
        }
        rct_host_log(text);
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
            "script: status: tick %u, month %d, guests %u, rides %u, cash %lld, tile elements %u, path elements %u, view %d,%d; store: pack "
            "%llu "
            "bytes (%llu kept, %llu written this run), handles %u, cache hits %u misses %u, read %llu bytes",
            static_cast<unsigned>(gCurrentTicks), static_cast<int>(gDateMonthsElapsed), static_cast<unsigned>(gNumGuestsInPark),
            static_cast<unsigned>(GetRideManager().size()),
            static_cast<long long>(gCash), elements, paths, window_get_main() != nullptr ? window_get_main()->savedViewPos.x : 0,
            window_get_main() != nullptr ? window_get_main()->savedViewPos.y : 0,
            static_cast<unsigned long long>(s.packBytes),
            static_cast<unsigned long long>(s.packKept), static_cast<unsigned long long>(s.packWritten), s.handles, s.hits,
            s.misses, static_cast<unsigned long long>(s.readBytes));
        rct_host_log(text);
    }
}

// A park that the player chose in the scenario list or in the load window
// (context_load_park_from_file(), patch_engine.py). A park loads in the
// memory of a fresh start and not beside another park, so the app starts
// again with it. The park on the panel is saved first, as an autosave: "New
// Game" does not ask.

void RctSwitchPark(const char* path)
{
    // A file that is not there: the game says so itself, in the park that is open.
    if (!fileExists(path))
        return;
    if (gScreenFlags == SCREEN_FLAGS_PLAYING)
    {
        rct_host_log("An autosave of the park that is left");
        game_autosave();
    }
    rct_host_open_park(path);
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
        const std::string dataDir = rct_host_data_dir();
        const std::string pack = dataDir + "/user/sprites.pak";
        rct_store_init(pack.c_str(), 2 * 1024 * 1024);

        const std::string park = startPark();
        // seethrough.txt that begins with "y": upstream's see-through toolbars.
        gRctOpaqueToolbars = firstLine(RCT_DIR "/seethrough.txt").rfind("y", 0) != 0;
#ifndef RCT_RELEASE
        // A test of a park that does not fit: hog.txt holds the megabytes to
        // take away before the load (0 for none; a file on the card cannot
        // be removed over badgelink).
        if (FILE* f = fopen(RCT_DIR "/hog.txt", "r"))
        {
            int mb = 0;
            if (fscanf(f, "%d", &mb) == 1 && mb > 0 && mb <= 16)
            {
                for (int i = 0; i < mb * 4; i++)
                    if (void* piece = malloc(256 * 1024))
                        memset(piece, 1, 16);
                rct_host_log("Test: memory taken away before the load (hog.txt)");
            }
            fclose(f);
        }
#endif
        std::vector<const char*> argv = { "openrct2" };
        if (!park.empty())
            argv.push_back(park.c_str());
        const std::string userArg = "--user-data-path=" + dataDir + "/user";
        const std::string dataArg = "--rct2-data-path=" + dataDir;
        argv.push_back(userArg.c_str());
        argv.push_back("--openrct2-data-path=" RCT_DIR "/openrct2");
        argv.push_back(dataArg.c_str());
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
            noteLastPark(); // a park that was saved on the way out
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
