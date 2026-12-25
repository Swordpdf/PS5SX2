// pcsx2-orbis boot smoke: VMManager init + Execute on worker + pc sampling.
#include <atomic>
#include <memory> // 2.02: orbis_probe_game_read
#include <cstdarg>
#include <vector>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <csignal>
#include <dirent.h>
#include <fcntl.h>
#include <thread>
#include <chrono>
#include <pthread.h>
#include <unistd.h>
#include <sys/stat.h>
#include <strings.h> // 2026-10-08: strcasecmp (an .elf from the shelf)
#include <sys/mman.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "Config.h"
#include "GameDatabase.h" // vk-285-115: the GameDB's MTVU for the live apply
#include "USB/USB.h"               // (AI-assisted) the Buzz! buzzers (OrbisBuzzPump)
#include "VMManager.h"
#include "R5900.h"
#include "R3000A.h"
#include "Memory.h"
#include "GS/GS.h"
#include "GS/Renderers/Vulkan/VKOrbisTiming.h"
#ifdef ORBIS_VULKAN
#include "../frontend/fe_ps5.h"
#include "../frontend/fe_i18n.h" // vk-285-110: the notifications' text
#include "../frontend/fe_bios.h" // vk-285-134: the BIOS before the shelf
#include "../frontend/fe_games.h" // vk-285-139: fe::DiscSet
#include "../frontend/fe_discsettings.h" // gamedb (2026-10-30): a disc's settings file, the same rule as the shelf's
#include "../frontend/fe_roots.h"    // 2026-10-16: the folders games are listed from (the ones you set only, or the usual places)
#include "../frontend/fe_options.h"  // 2026-10-16: fe::SplitFolderList (PS5SX2/GameFolders)
#include "../frontend/fe_gametile.h" // 2.12: a game tile's marker, its launch check and its folder (fe::gametile)
#include "../frontend/fe_ingame.h"   // 2.31: the in-game menu
#include "../frontend/fe_covers.h"   // build 190: the achievements' badges for the in-game menu (CoverService::Decode, as the shelf)
#include "orbis-shims/OrbisInGameUi.h" // 2.31: its frames for the GS, the hold ring
#include "MTGS.h"                    // 2.31: idle presents while the menu is up
#include "SaveState.h"               // 2.31: the save states' screenshots
#include "PerformanceMetrics.h"      // 2.31: the menu's FPS chip
#include "ps2/BiosTools.h"       // vk-285-134: IsBIOS, IsBIOSAvailable
#include "orbis-shims/OrbisOpenBios.h" // bioscheck: the BIOS before every start; OpenPS2BIOS, shipped for players without one
#endif // vk-285-36/38: [vkwait], [shaders]
extern volatile unsigned long long g_orbis_map_addr;
#include "vtlb.h"
#include "Host.h"
#ifdef PS5SX2_ACHIEVEMENTS
#include "Achievements.h" // pr9n: OrbisFlushBeforeExit
#include "orbis-shims/ProsperoAchievements.h"
#include "orbis-shims/ProsperoNotify.h" // 2026-10-05: OrbisNotifyHold
#endif
#include "common/Error.h"
#include "common/HostSys.h"
#include "common/CrashHandler.h"
#include "common/FileSystem.h"
#include "common/MemorySettingsInterface.h"
#include "common/SettingsWrapper.h" // eerec-285
#include "debug_overlay.h"
#include "OrbisPaths.h" // vk-285-33: the /data/PCSX2 folder layout
#include "OrbisGameDb.h" // gamedb (2026-10-30): GameIndex.yaml in the eboot, for a console without resources/
#include "OrbisDev9Send.h" // killzone-online (2026-10-30): the ticker's stall line names a DEV9 send that waits
#include "OrbisStall.h"    // killzone-online (2026-10-30): the stall line itself
#include "OrbisDriver.h" // vk-285-115: ps5vk or RADV
#include "SIO/Pad/Pad.h"
#include "SIO/Pad/PadDualshock2.h"
#include "SIO/Memcard/MemoryCardFile.h" // vk-285-48: FileMcd_EmuClose/Open
#include "CDVD/CDVD.h"                  // vk-285-48: cdvdSaveNVRAM
#include "SPU2/spu2.h"                  // vk-285-48: SPU2::SetOutputPaused
#include "VUmicro.h"                    // vk-285-76: CpuVU0/CpuVU1->Reset() after a VU codegen switch
#include "DebugTools/Breakpoints.h"     // 187: CBreakPoints (a breakpoint's pause is not the error pause)
#include "OrbisEEDiag.h"                // vk-285-100: OrbisCoreCyclesPerTsc
#include "OrbisDeferredLog.h"            // vk-285-104: orbis_log_drain (the ticker)
#include "orbis-shims/OrbisTextureRoots.h" // vk-285-113: a game's texture pack on a USB drive
#include "orbis-shims/ProsperoKbdMouse.h" // vk-285-72, vk-285-113: the PS5's USB keyboard and mouse
#include "orbis-shims/OrbisPadMap.h"     // vk-285-116: the controller remapping
#include "orbis-shims/OrbisBuzzMap.h"    // (AI-assisted) the Buzz! buzzers' buttons
#include "orbis-shims/ProsperoUsbPad.h"  // vk-285-140: USB guitars and pads the PS5 doesn't take as controllers
#include "orbis-shims/ProsperoDiscDump.h" // vk-285-144: PS2 discs in the drive
#include "orbis-shims/OrbisDiscDrive.h"   // PR #34: PS2 discs played straight from a drive (flag bootdisc)
#include "orbis-shims/ProsperoRelaunch.h" // 2.11: "back to the menu" closes the app and a payload starts it again (relaunch/relaunch.c)
#include "orbis-shims/OrbisLeavePlan.h"   // 2.11: how the process is left (relaunch payload, the old exec, or the plain close), as pure logic
#include "orbis-shims/OrbisSelfExec.h"    // 186: an exec of the app's own eboot names /app0/eboot.bin, the path the shell's spawn can see
#include "orbis-shims/OrbisDiscTileStart.h" // fix180: a disc tile press: the dump by serial, else the disc, never the question
#include "orbis-shims/OrbisDiscExec.h"    // 2.11 (dumpxmb): when the disc helper's exec signal is honoured; how old a disc-launch.txt may be
#include "orbis-shims/OrbisVideoOutMode.h" // 2.11: the app's own 120 Hz output for frame generation (flag fg120)
#include "orbis-shims/OrbisPlayTuned.h"    // 2026-11-24: a PlayTuned recording build's counts (empty calls in other builds)
#include "SIO/Pad/PadGuitar.h"
#include "OrbisNfs.h"                     // vk-285-135: games on NFS shares
#include <mutex>
#include <set> // vk-285-134
// vk-285-108 (GSRenderer.cpp): the helper threads' CPUs and the ticker's heartbeat for the GS thread's watchdog.
void OrbisHelperThreadAdd(pthread_t thread);
extern "C" const int orbis_ps5vk_war_shim __attribute__((weak)); // vk-285-119 (orbis-shims/orbis_ps5vk_war.c)
extern std::atomic<unsigned long long> g_orbis_ticker_beat;
extern std::atomic<int> g_orbis_ticker_step, g_orbis_ticker_cpu;
extern pthread_t g_orbis_ticker_thread;
extern "C" int sceKernelGetCurrentCpu(void);
#include <dlfcn.h>

// Orbis: DualSense -> PCSX2 port 1 DualShock2 via libScePad (polled on its own thread).
// eerec-278: SW renderer frames presented by GSDeviceOGL (GPU upscale) when /data/PCSX2/swgl exists.
bool g_orbis_sw_on_gl = false;
// eerec-278: bumped by the pad thread when L3+R3 are held ~0.4 s (cycles the present filter).
std::atomic<int> g_orbis_filter_cycle{0};
extern std::atomic<int> g_orbis_state_request; // eerec-282 (StubHost.cpp)

// 2026-11-24 (AI-assisted; owner: "goptimize sotc"; test builds, branch ps5sx2-sotc): a hands-off bench run, as PS5SX3's goptimize
// does it. logs/bench.txt, read and deleted when a game starts, names the savestate the game starts in ("state=<path>"), how long the
// run lasts ("seconds=<n>") and a name for it ("tag=<name>"). Each second of the run goes to logs/bench-result.txt (emulation speed,
// vsyncs and game frames a second, the EE, GS and VU threads' loads, frame times), then the game goes back to the shelf, so the next
// run starts the same way (disc-launch.txt + disc-launch-exec.txt). Without bench.txt nothing changes.
static std::string s_bench_state, s_bench_tag;
static int s_bench_seconds = 0;
static bool s_bench_session = false; // "session=1": after the first run the game stays and takes more runs from logs/bench-cmd.txt
// 2026-11-25 (AI-assisted; owner: "we do them properly this time"): a game started INTO a savestate lost Tekken Tag's stage (black
// behind the fighters, also after the session's reloads), while the same state loaded in a game started as usual (the in-game menu)
// shows it. "boot=plain": the game starts as usual; the session's runs then load slot 1 the way the menu does (the first run, the
// game's own start, is not a measurement).
static bool s_bench_boot_plain = false;
static void orbis_bench_read()
{
  const std::string path = OrbisLogPath("bench.txt");
  FILE* f = fopen(path.c_str(), "r");
  if (!f)
    return;
  char line[1024];
  while (fgets(line, sizeof(line), f))
  {
    std::string l(line);
    while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' '))
      l.pop_back();
    if (l.rfind("state=", 0) == 0)
      s_bench_state = l.substr(6);
    else if (l.rfind("seconds=", 0) == 0)
      s_bench_seconds = atoi(l.c_str() + 8);
    else if (l.rfind("tag=", 0) == 0)
      s_bench_tag = l.substr(4);
    else if (l == "session=1")
      s_bench_session = true;
    else if (l == "boot=plain")
      s_bench_boot_plain = true;
  }
  fclose(f);
  unlink(path.c_str());
  struct stat st = {};
  if (!s_bench_state.empty() && stat(s_bench_state.c_str(), &st) != 0)
  {
    printf("[bench] %s: not there (errno %d): the game starts without it\n", s_bench_state.c_str(), errno);
    s_bench_state.clear();
  }
  printf("[bench] run '%s': state %s%s, %d s, then back to the shelf\n", s_bench_tag.c_str(),
    s_bench_state.empty() ? "(none)" : s_bench_state.c_str(),
    s_bench_boot_plain ? " (boot=plain: the game starts as usual, the session's runs load it)" : "", s_bench_seconds);
  fflush(stdout);
}
static void orbis_bench_start()
{
  if (s_bench_seconds <= 0)
    return;
  std::thread([]() {
    // One run: its seconds into logs/bench-result.txt (written over by each run).
    const auto one_run = [](const std::string& tag, int seconds) {
      const std::string out = OrbisLogPath("bench-result.txt");
      FILE* f = fopen(out.c_str(), "w");
      if (f)
      {
        fprintf(f, "tag=%s\nstate=%s\nseconds=%d\n", tag.c_str(), s_bench_state.c_str(), seconds);
        fflush(f);
      }
      printf("[bench] run '%s': %d s\n", tag.c_str(), seconds);
      fflush(stdout);
      for (int t = 1; t <= seconds; t++)
      {
        sleep(1);
        if (!f)
          continue;
        fprintf(f, "t=%d frame=%llu speed=%.1f vps=%.2f fps=%.2f ee=%.1f gs=%.1f vu=%.1f gpu=%.1f ft=%.2f/%.2f/%.2f\n", t,
          static_cast<unsigned long long>(PerformanceMetrics::GetFrameNumber()), PerformanceMetrics::GetSpeed(),
          PerformanceMetrics::GetFPS(), PerformanceMetrics::GetInternalFPS(), PerformanceMetrics::GetCPUThreadUsage(),
          PerformanceMetrics::GetGSThreadUsage(), PerformanceMetrics::GetVUThreadUsage(), PerformanceMetrics::GetGPUUsage(),
          PerformanceMetrics::GetMinimumFrameTime(), PerformanceMetrics::GetAverageFrameTime(), PerformanceMetrics::GetMaximumFrameTime());
        fflush(f);
      }
      if (f)
      {
        fprintf(f, "end\n");
        fclose(f);
      }
      printf("[bench] run '%s': done\n", tag.c_str());
      fflush(stdout);
      OrbisPlayTunedWrite("bench run end"); // 2026-11-24: a PlayTuned recording build's counts (OrbisPlayTuned.h)
    };
    one_run(s_bench_tag, s_bench_seconds);
    // 2026-11-24: session mode. Two kernel panics came at a shelf process's exec into the next run, so a batch now runs in one game:
    // logs/bench-cmd.txt ("tag=<name>" + "seconds=<n>", or "quit") is read once a second; a run reloads slot 1 (request 2: the
    // bench's state is the game's slot 1) after the PC wrote that run's settings (the game's settings file is applied live).
    // Nothing for 15 minutes, or "quit": back to the shelf.
    if (s_bench_session && s_bench_state.find(".01.p2s") != std::string::npos)
    {
      const std::string cmd_path = OrbisLogPath("bench-cmd.txt");
      int idle = 0;
      while (idle < 900)
      {
        sleep(1);
        FILE* c = fopen(cmd_path.c_str(), "r");
        if (!c)
        {
          idle++;
          continue;
        }
        std::string tag, text;
        int seconds = 0;
        char line[512];
        while (fgets(line, sizeof(line), c))
        {
          std::string l(line);
          while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' '))
            l.pop_back();
          text += l + ";";
          if (l.rfind("tag=", 0) == 0)
            tag = l.substr(4);
          else if (l.rfind("seconds=", 0) == 0)
            seconds = atoi(l.c_str() + 8);
        }
        fclose(c);
        if (text.find("quit") != std::string::npos)
        {
          unlink(cmd_path.c_str());
          break;
        }
        if (tag.empty() || seconds <= 0)
          continue; // still being written
        unlink(cmd_path.c_str());
        idle = 0;
        g_orbis_state_request.store(2, std::memory_order_release); // StubHost.cpp: load slot 1 at the next vsync
        printf("[bench] session: run '%s' (slot 1 reloaded)\n", tag.c_str());
        fflush(stdout);
        sleep(2);
        one_run(tag, seconds);
      }
    }
    printf("[bench] back to the shelf\n");
    fflush(stdout);
    g_orbis_state_request.store(3, std::memory_order_release); // StubHost.cpp: back to the menu at the next vsync
  }).detach();
}

std::atomic<int> g_orbis_ingame_request{0}; // 2.31: the in-game menu combo asks; StubHost.cpp pauses the game for it
// 2026-11-15 (diagnostic, flag lsfgdump; AI-assisted): how far player 1's sticks are from their centres (0-127, the larger axis of the
// two), for the frame capture that waits until the player moves (GSDeviceVK.cpp, OrbisFrameGenRecord).
std::atomic<unsigned> g_orbis_stick_deflection{0};
bool OrbisVkUiReady(); // 2.31 (GSDeviceVK.cpp): the in-game menu's pipeline was made
// vk-285-48: back to the menu. The pad thread asks with request 3: since vk-285-49 on a touchpad
// click with L1+R1 held (48 used L3+R3 + D-pad Left). StubHost's PumpMessagesOnCPUThread then calls
// OrbisBackToMenuCpu() at vsync on the CPU thread, which stops the VM; main() writes the memory
// cards and the NVRAM back and re-executes the eboot, whose startup ends in the frontend again.
static std::atomic<bool> g_orbis_menu_request{false};
// 176: when "back to the menu" was pressed (OrbisBackToMenuCpu; steady clock in microseconds, 0 = not pressed): the notes of logs/leave.txt count from it, and
// the next start is told its wall clock (open-shelf.txt), so that one tester log has the whole gap from the press to the shelf. The second is the first note
// of a leave that was not pressed (a game that failed to start).
static std::atomic<long long> g_orbis_leave_press_us{0};
static std::atomic<long long> g_orbis_leave_first_us{0};

// vk-285-51: the settings log (frontend/fe_ps5.h orbis_event_log): what the app did, beside what
// the settings page changed, so a setting that breaks a game shows up in one place.
static void orbis_eventf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void orbis_eventf(const char* fmt, ...)
{
#ifdef ORBIS_VULKAN
  char line[1024];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  orbis_event_log(line);
#else
  (void)fmt;
#endif
}

// vk-285-51: the last sessions' logs are kept: <name> is this session's, <name>.1 the one before,
// up to <name>.<keep-1> (boot.1.log, stderr.1.log, emulog.1.txt). 285..50 truncated them at every
// start, so a crash's log was gone once the app was started again.
static void orbis_rotate_log(const std::string& path, int keep)
{
  const size_t slash = path.rfind('/'), dot = path.rfind('.');
  const bool ext = dot != std::string::npos && (slash == std::string::npos || dot > slash);
  const std::string stem = ext ? path.substr(0, dot) : path, suffix = ext ? path.substr(dot) : std::string();
  for (int i = keep - 1; i >= 1; i--)
  {
    const std::string from = i == 1 ? path : stem + "." + std::to_string(i - 1) + suffix;
    rename(from.c_str(), (stem + "." + std::to_string(i) + suffix).c_str());
  }
}

// vk-285-113: boot.log on a console that shows /data only after the jailbreak (v112's console ...575 on firmware
// 10.20: its Helper's hook on the mount didn't take, and the sandbox has no /data before the jailbreak). The
// freopen() of stdout onto a file that can't be created closed it, so the whole boot log of that session was empty:
// nothing was kept of what the app printed until it could write. Now, when boot.log can't be created at the start,
// stdout and stderr go into a pipe that a thread empties into memory (8 MiB at most, then it just throws the rest
// away), and orbis_boot_log_release() writes what was held at the top of boot.log as soon as /data is there.
static bool orbis_boot_log_open(bool rotate)
{
  const std::string boot_log = OrbisLogPath("boot.log");
  // vk-285-51: keep the last 8 sessions' logs (orbis_rotate_log): a crash's log survives a restart.
  if (rotate)
    for (const char* name : {"boot.log", "stderr.log", "emulog.txt"})
      orbis_rotate_log(OrbisLogPath(name), 8);
  // vk-285-51: both streams append, so neither writes over the other. With "w" they still had
  // separate offsets on the console despite the dup2 below: vk-285-50's boot logs start with
  // "[boot] stderr-ok" and the driver's first stderr lines, written over the boot header, and on
  // 2026-09-25 the "[boot] game:"/settings lines vanished under the shelf's driver profile.
  FILE* t = fopen(boot_log.c_str(), "w");
  if (!t)
    return false; // stdout and stderr are as they were: no freopen() that would close them
  fclose(t);
  freopen(boot_log.c_str(), "a", stdout);
  freopen(boot_log.c_str(), "a", stderr);
  // Orbis: the two freopen()s give independent file offsets, so stdout and
  // stderr overwrite each other (crash-time stderr peeks land on top of the
  // boot header). Merge them onto one description: everything appends in
  // order. NOTE: use fileno(), not assumed 1/2 (no console here, so the fds
  // are whatever was free - dup2(1,2) aliased the wrong pair).
  dup2(fileno(stdout), fileno(stderr));
  return true;
}

namespace
{
struct OrbisBootLogHold
{
  std::mutex mutex;
  std::string text;
  size_t dropped = 0;
  int read_fd = -1;
  bool done = false; // the pump saw the end of the pipe
};
OrbisBootLogHold* g_boot_hold = nullptr; // never freed: the pump thread may still be running at exit
std::atomic<bool> g_boot_held{false};
constexpr size_t kBootHoldMax = 8u << 20;
} // namespace

static void* orbis_boot_log_pump(void* arg)
{
  OrbisBootLogHold* h = static_cast<OrbisBootLogHold*>(arg);
  const int fd = h->read_fd;
  char buf[4096];
  for (;;)
  {
    const ssize_t n = read(fd, buf, sizeof(buf));
    if (n < 0 && errno == EINTR)
      continue;
    if (n <= 0)
      break;
    std::lock_guard<std::mutex> lock(h->mutex);
    if (h->text.size() + static_cast<size_t>(n) <= kBootHoldMax)
      h->text.append(buf, static_cast<size_t>(n));
    else
      h->dropped += static_cast<size_t>(n);
  }
  close(fd);
  std::lock_guard<std::mutex> lock(h->mutex);
  h->done = true;
  return nullptr;
}

static void orbis_boot_log_hold()
{
  int p[2];
  if (pipe(p) != 0)
    return;
  // Both ends well above 0-2: those numbers are free in this process (no console), and stdout and stderr
  // are about to be dup2()ed onto them.
  const int rd = fcntl(p[0], F_DUPFD, 64), wr = fcntl(p[1], F_DUPFD, 64);
  close(p[0]);
  close(p[1]);
  if (rd < 0 || wr < 0)
  {
    if (rd >= 0)
      close(rd);
    if (wr >= 0)
      close(wr);
    return;
  }
  // A full pipe must never stop the app: the write end doesn't block, the pump empties the other end.
  fcntl(wr, F_SETFL, fcntl(wr, F_GETFL, 0) | O_NONBLOCK);
  OrbisBootLogHold* h = new OrbisBootLogHold;
  h->read_fd = rd;
  pthread_t pump;
  if (pthread_create(&pump, nullptr, &orbis_boot_log_pump, h) == 0)
    pthread_detach(pump);
  else
    close(rd); // nobody reads: writes now fail (SIGPIPE is ignored) instead of filling the pipe and blocking
  dup2(wr, fileno(stdout));
  dup2(wr, fileno(stderr));
  close(wr);
  g_boot_hold = h;
  g_boot_held.store(true, std::memory_order_release);
}

// Called after the jailbreak, and again at the later steps of the start: when boot.log can be created now, the held
// lines go to the top of it and stdout and stderr are the file's, as they are at a normal start.
static void orbis_boot_log_release(const char* when)
{
  if (!g_boot_held.load(std::memory_order_acquire))
    return;
  struct stat st = {};
  if (stat("/data/PCSX2", &st) != 0 || !S_ISDIR(st.st_mode))
    return; // still not there
  OrbisBootLogHold* h = g_boot_hold;
  fflush(stdout);
  fflush(stderr);
  if (!orbis_boot_log_open(true))
    return; // the folder is there but boot.log can't be made: keep holding
  g_boot_held.store(false, std::memory_order_release);
  setvbuf(stdout, nullptr, _IOFBF, 1 << 20);
  // The pipe's write ends are gone now (freopen() closed them): the pump reads what is left and stops.
  for (int i = 0; i < 100; i++)
  {
    {
      std::lock_guard<std::mutex> lock(h->mutex);
      if (h->done)
        break;
    }
    usleep(10000);
  }
  std::string text;
  size_t dropped;
  {
    std::lock_guard<std::mutex> lock(h->mutex);
    text.swap(h->text);
    dropped = h->dropped;
  }
  printf("[boot] the next %zu bytes were printed before /data could be written to and are written here (%s)\n", text.size(), when);
  if (dropped)
    printf("[boot] (%zu more bytes of them were dropped: the hold is 8 MiB)\n", dropped);
  fwrite(text.data(), 1, text.size(), stdout);
  printf("[boot] end of the held lines; boot.log goes on directly from here (%s)\n", when);
  // pf.log: the page-fault handler's file, named in logs/ now that it's visible; a fresh one, as at a normal start.
  snprintf(g_orbis_pf_log, sizeof(g_orbis_pf_log), "%s", OrbisLogPath("pf.log").c_str());
  if (FILE* pflog = fopen(g_orbis_pf_log, "w"))
    fclose(pflog);
  fflush(stdout);
}

// live-15 (AI-assisted): the Lapy owned-root daemon rejects a target with more
// than one thread and consumes the request marker either way, so the elevation
// request must be sent before any other thread exists. On a console whose /data
// is visible at boot, boot.log is opened directly (no thread) and this is moot.
// On a console whose /data shows only after elevation, orbis_boot_log_hold()
// would start the pipe-drain pump thread -- so it is deferred to AFTER elevation
// (orbis_boot_log_begin_deferred below). In that window the eboot's own early
// lines (the build and pid lines the installer's report parses, and the Lapy
// step lines) are kept in memory here -- a plain string written by this sink, no
// thread -- and flushed into boot.log once the log is live. Third-party stdout in
// that window is not captured; it goes to the klog only, which is acceptable.
namespace
{
std::string g_boot_early;          // the eboot's own early lines, deferred path only
bool g_boot_defer_hold = false;    // /data not visible at boot: the pump is deferred past elevation
bool g_boot_early_active = false;  // the early sink also keeps lines in memory
} // namespace

extern "C" void orbis_boot_early_log(const char* line)
{
  // Normal boot: stdout is boot.log, so this lands there as usual. Deferred boot:
  // stdout is not the log yet, so also keep the line in memory for the flush below.
  printf("%s\n", line);
  fflush(stdout);
  if (g_boot_early_active)
  {
    g_boot_early.append(line);
    g_boot_early.push_back('\n');
  }
}

// After elevation (deferred path only): now that /data should be writable, open
// boot.log and write the held early lines at its top; if /data still is not
// writable, fall back to the pipe+pump hold, seeded with those early lines so
// orbis_boot_log_release writes them when the folder finally appears.
static void orbis_boot_log_begin_deferred()
{
  if (!g_boot_defer_hold)
    return;
  g_boot_defer_hold = false;
  g_boot_early_active = false;
  if (orbis_boot_log_open(true))
  {
    setvbuf(stdout, nullptr, _IOFBF, 1 << 20);
    if (!g_boot_early.empty())
    {
      printf("[boot] the %zu bytes below were kept in memory before the boot log was live "
             "(deferred so the Lapy elevation request stayed single-threaded)\n",
             g_boot_early.size());
      fwrite(g_boot_early.data(), 1, g_boot_early.size(), stdout);
      printf("[boot] end of the held early lines; boot.log goes on directly from here\n");
    }
    fflush(stdout);
  }
  else
  {
    orbis_boot_log_hold();
    if (g_boot_held.load(std::memory_order_acquire) && g_boot_hold && !g_boot_early.empty())
    {
      std::lock_guard<std::mutex> lock(g_boot_hold->mutex);
      g_boot_hold->text.insert(0, g_boot_early); // the early lines first, then the captured stream
    }
  }
  g_boot_early.clear();
}

// vk-285-113: signals. The crash printer (orbis-shims/ProsperoCrash.cpp) covered SIGABRT, SIGILL and SIGFPE (SIGSEGV is the
// page-fault handler's, which hands what it can't map to the printer). Many of v112's sessions ended with no closing
// line at all; they could have died of any of the others: SIGBUS (a file mapped past its end, a misaligned access),
// SIGTRAP (int3), SIGSYS (a system call the kernel refuses), SIGXCPU and SIGXFSZ, or of the system asking the app to end
// (SIGTERM, SIGHUP, SIGINT, SIGQUIT). The first group goes to the printer; the second writes one line to the settings log
// and to boot.log and then ends the app as it would have ended (the handler resets itself, and the signal is raised
// again). SIGKILL can't be caught: the next start says the log had no closing line (fe_ps5.cpp, orbis_event_log).
static int g_orbis_stdout_fd = -1;

static void orbis_quit_signal(int sig)
{
#ifdef ORBIS_VULKAN
  char line[96];
  snprintf(line, sizeof(line), "the system ended the app (signal %d)", sig);
  orbis_event_log(line);
#endif
  if (g_orbis_stdout_fd >= 0)
  {
    static const char msg[] = "[boot] the system ended the app (a signal)\n"; // a raw write: stdio's lock may be held by the thread this interrupted
    (void)!write(g_orbis_stdout_fd, msg, sizeof(msg) - 1);
  }
  raise(sig); // SA_RESETHAND: the default action, once this returns
}

static void orbis_exit_hook()
{
#ifdef ORBIS_VULKAN
  orbis_event_log("app exit (the process is ending)");
#endif
}

static void orbis_install_signal_handlers()
{
  g_orbis_stdout_fd = fileno(stdout);
  struct sigaction fatal;
  memset(&fatal, 0, sizeof(fatal));
  fatal.sa_flags = SA_SIGINFO;
  fatal.sa_sigaction = &CrashHandler::CrashSignalHandler;
  for (const int sig : {SIGABRT, SIGILL, SIGFPE, SIGBUS, SIGTRAP, SIGSYS, SIGXCPU, SIGXFSZ})
    sigaction(sig, &fatal, nullptr);
  // 2026-10-05 (AI-assisted): SIGSEGV too, for the shelf: the page-fault handler (which hands what it can't map to the
  // printer) is installed only after the shelf, so a crash there left nothing but the kernel's report in klog (pr9f).
  // Only while nothing else has SIGSEGV: this function runs again after PageFaultHandler::Install (just before the
  // game), and pr9h set the printer there over the page-fault handler, so a game's first fastmem fault (its first
  // write to a GS register, a second in) went to the printer and ended every game.
  struct sigaction current;
  memset(&current, 0, sizeof(current));
  if (sigaction(SIGSEGV, nullptr, &current) == 0 && !(current.sa_flags & SA_SIGINFO) && current.sa_handler == SIG_DFL)
    sigaction(SIGSEGV, &fatal, nullptr);
  struct sigaction quit;
  memset(&quit, 0, sizeof(quit));
  quit.sa_flags = SA_RESETHAND;
  quit.sa_handler = &orbis_quit_signal;
  for (const int sig : {SIGTERM, SIGHUP, SIGINT, SIGQUIT})
    sigaction(sig, &quit, nullptr);
  signal(SIGPIPE, SIG_IGN);
  static bool s_exit_hook = false;
  if (!s_exit_hook)
  {
    s_exit_hook = true;
    atexit(&orbis_exit_hook);
  }
}

// vk-285-51: "key=value, key=value" from a settings file, for the settings log's game start line.
static std::string orbis_ini_summary(const std::string& path)
{
  FILE* f = fopen(path.c_str(), "r");
  if (!f)
    return "no file";
  std::string out;
  char line[256];
  while (fgets(line, sizeof(line), f))
  {
    std::string l(line);
    while (!l.empty() && (l.back() == '\n' || l.back() == '\r' || l.back() == ' ' || l.back() == '\t'))
      l.pop_back();
    size_t b = 0;
    while (b < l.size() && (l[b] == ' ' || l[b] == '\t'))
      b++;
    l.erase(0, b);
    if (l.empty() || l[0] == '#' || l[0] == ';' || l.find('=') == std::string::npos)
      continue;
    if (l.compare(0, 11, "EmuCore/GS/") == 0)
      l.erase(0, 11);
    out += (out.empty() ? "" : ", ") + l;
  }
  fclose(f);
  return out.empty() ? "nothing set" : out;
}

// vk-285-113: rumble. PCSX2's DualShock 2 hands its two motors (the big one's strength, the small one on or off) to
// InputManager::SetPadVibrationIntensity, which went nowhere with no input source bound. Input/InputManager.cpp now
// passes the values of PS2 ports 1 and 2 to orbis_pad_vibration; the pad thread sends the changes to the controllers
// with scePadSetVibration. PS5SX2/Rumble=false (the settings page's Controller group) turns it off.
static std::atomic<u32> g_orbis_rumble_state[8]; // (big << 8) | small, each 0..255; by PCSX2's pad index (vk-285-118: all 8)
static std::atomic<int> g_orbis_rumble_on{1};
// vk-285-118: PS5SX2/RumbleStrength (0.25..2, the Controller group's Strength): each motor's value times this, at most full.
static std::atomic<int> g_orbis_rumble_pct{100};
// vk-285-118: PS5SX2/FastSpeed, how fast fast forward runs: 0 as fast as it can, else that many times full speed (StubHost.cpp).
std::atomic<int> g_orbis_fast_speed{0};
// vk-285-116 (AI-assisted): the controller remapping (orbis-shims/OrbisPadMap.h: PS5SX2/Button*, SwapSticks, InvertLeft,
// InvertRight, LeftStickDpad; vk-285-117: the save and load state combos, SaveButton1/2, LoadButton1/2, StateHold; the
// Controls tab). orbis_ps5opts_from sets it at boot and at every live apply; the pad thread copies it when the version
// moves.
static std::mutex g_orbis_padmap_mutex;
static orbis_padmap::Config g_orbis_padmap;
static std::atomic<unsigned> g_orbis_padmap_version{0};
// (AI-assisted) the Buzz! buzzers (orbis-shims/OrbisBuzzMap.h: PS5SX2/Buzz, BuzzRed..BuzzYellow). g_orbis_buzz: PCSX2's Buzz
// device is on a PS2 USB port for this game (set at boot); the controllers then press its buttons instead of a DualShock 2's.
// The map is set by orbis_ps5opts_from like the remapping; the pad thread writes what each player holds into
// g_orbis_buzz_held (5 bits a player, players 1 to 4) and OrbisBuzzPump hands it to the device on the CPU thread.
static std::atomic<bool> g_orbis_buzz{false};
static std::mutex g_orbis_buzzmap_mutex;
static orbis_buzzmap::Config g_orbis_buzzmap;
static std::atomic<unsigned> g_orbis_buzzmap_version{0};
static std::atomic<uint32_t> g_orbis_buzz_held{0};
extern "C" void orbis_pad_vibration(unsigned pad_index, float large, float small)
{
  if (pad_index > 7)
    return;
  const auto to_byte = [](float v) { return static_cast<u32>(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f); };
  g_orbis_rumble_state[pad_index].store((to_byte(large) << 8) | to_byte(small), std::memory_order_relaxed);
}
// vk-285-113: the settings page's QR code over the game (GSRenderer.cpp): the fallback when the PS5's browser can't be opened.
extern std::atomic<int> g_orbis_qr_show;

// The settings-page combo (PS5SX2/WebButton1/2, default L2 + D-pad down, held 2 s) opens the settings page in the PS5's
// own web browser (SceShellCore's launcher, libSceSystemService). The game keeps running behind it (the page is served by
// this app's own web thread). The thread below logs what the console answers and then whether the page loads and how often
// it asks; if the console refuses to open the browser, the page's QR code goes over the game instead (the same hold hides it).
extern "C" int sceSystemServiceLaunchWebBrowser(const char* url, const void* param);
static std::atomic<bool> g_orbis_browser_busy{false};

static double orbis_mono_seconds()
{
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 2.02 (AI-assisted; users: the black screen before the shelf got longer in 2.01): "[boot] t+N ms: <phase>" for each
// startup phase, from main()'s first line, so a log shows where the time before the shelf goes. Through
// orbis_boot_early_log, so the lines before elevation are kept on a console whose boot log starts only after it.
static double g_boot_t0 = 0.0;
static void orbis_boot_phase(const char* fmt, ...)
{
  char what[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(what, sizeof(what), fmt, ap);
  va_end(ap);
  char line[240];
  snprintf(line, sizeof(line), "[boot] t+%.0f ms: %s", (orbis_mono_seconds() - g_boot_t0) * 1000.0, what);
  orbis_boot_early_log(line);
}

static void orbis_browser_qr_fallback(const char* why)
{
  printf("[browser] %s: the settings page's QR code goes over the game instead\n", why);
  fflush(stdout);
  g_orbis_qr_show.store(1, std::memory_order_relaxed);
}

static void* orbis_browser_thread(void*)
{
  std::string url, shown;
  if (!orbis_web_browser_url(url, shown))
  {
    orbis_browser_qr_fallback("no web server or no network address");
    g_orbis_browser_busy.store(false);
    return nullptr;
  }
  orbis_web_log_next_requests(40); // who loads the page (the console's browser comes from its own address or 127.0.0.1)
  uint64_t base = 0;
  double age = 0.0;
  orbis_web_request_stats(base, age);
  const double t0 = orbis_mono_seconds();
  printf("[browser] opening http://%s/ in the PS5's browser\n", shown.c_str());
  fflush(stdout);
  const int rc = sceSystemServiceLaunchWebBrowser(url.c_str(), nullptr);
  printf("[browser] sceSystemServiceLaunchWebBrowser returned 0x%x after %.0f ms\n", static_cast<unsigned>(rc),
    (orbis_mono_seconds() - t0) * 1000.0);
  fflush(stdout);
  if (rc != 0)
  {
    orbis_browser_qr_fallback("the console refused to open its browser");
    g_orbis_browser_busy.store(false);
    return nullptr;
  }
  // Watch for a minute: does the page load, and does this app keep running while the browser is in front? A gap
  // between these lines longer than 5 s means the system stopped the app.
  double prev = orbis_mono_seconds();
  for (int i = 0; i < 12; i++)
  {
    usleep(5000000);
    const double now = orbis_mono_seconds();
    uint64_t count = 0;
    orbis_web_request_stats(count, age);
    printf("[browser] +%.0f s: %llu page requests since, the last %.0f s ago%s\n", now - t0,
      static_cast<unsigned long long>(count - base), age, now - prev > 8.0 ? " (this app was stopped for a while)" : "");
    fflush(stdout);
    prev = now;
  }
  g_orbis_browser_busy.store(false);
  return nullptr;
}

static void orbis_open_settings_browser()
{
  pthread_t th;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 256 * 1024);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  const int rc = pthread_create(&th, &attr, &orbis_browser_thread, nullptr);
  pthread_attr_destroy(&attr);
  if (rc != 0)
  {
    orbis_browser_qr_fallback("the browser thread could not start");
    g_orbis_browser_busy.store(false);
  }
}

namespace {
struct OrbisPadData { uint32_t buttons; uint8_t lx, ly, rx, ry, l2, r2, pad0, pad1; uint8_t rest[256]; };

static void orbis_pad_axis(u32 port, u32 pos, u32 neg, int v, int center)
{
  // v: 0..255, center ~128. Small deadzone; PCSX2 applies its own on top.
  const int d = v - center;
  const float dz = 10.0f;
  float fp = 0.0f, fn = 0.0f;
  if (d > dz) fp = std::min(1.0f, (d - dz) / (127.0f - dz));
  if (d < -dz) fn = std::min(1.0f, (-d - dz) / (128.0f - dz));
  Pad::SetControllerState(port, pos, fp);
  Pad::SetControllerState(port, neg, fn);
}

extern "C" {
int scePadInit(void);
int scePadOpen(int32_t userId, int32_t type, int32_t index, const void *param);
int scePadGetHandle(int32_t userId, int32_t type, int32_t index);
int scePadReadState(int32_t handle, void *data);
int scePadSetVibration(int32_t handle, const void *param); // vk-285-113: { uint8_t big, small }
int scePadSetVibrationMode(int32_t handle, int32_t mode);   // vk-285-117: see orbis_pad_rumble_mode
int sceUserServiceInitialize(const void *params);
int sceUserServiceGetInitialUser(int32_t *userId);
// vk-285-109: the users logged in on the PS5, four ids, -1 for none (how the PS5 SDL port's joystick code
// reads it: ps5-payload-dev/SDL src/joystick/ps5/SDL_ps5joystick.c).
int sceUserServiceGetLoginUserIdList(int32_t *userIds);
}

// ---- Orbis sampling profiler (flag /data/PCSX2/prof): ITIMER_PROF -> SIGPROF on the running thread,
// histogram of interrupted RIP (PS5 mcontext: rip at ctx+0xe0). Reports every 20 s.
#include <sys/time.h>
static constexpr unsigned long long kProfElfBase = 0x400000ULL, kProfElfSize = 0x2000000ULL;
static std::atomic<unsigned> g_prof_elf[kProfElfSize >> 8];
static std::atomic<unsigned> g_prof_jit[256];   // 0x900000000 + i*1MB
static std::atomic<unsigned> g_prof_other, g_prof_lib, g_prof_total;
static void orbis_prof_handler(int, siginfo_t*, void* ctx)
{
  if (!ctx) return;
  const unsigned long long rip = static_cast<const unsigned long long*>(ctx)[0xe0 / 8];
  g_prof_total.fetch_add(1, std::memory_order_relaxed);
  if (rip >= kProfElfBase && rip < kProfElfBase + kProfElfSize)
    g_prof_elf[(rip - kProfElfBase) >> 8].fetch_add(1, std::memory_order_relaxed);
  else if (rip >= 0x900000000ULL && rip < 0x910000000ULL)
    g_prof_jit[(rip - 0x900000000ULL) >> 20 & 255].fetch_add(1, std::memory_order_relaxed);
  else if (rip >= 0x800000000ULL && rip < 0x880000000ULL)
    g_prof_lib.fetch_add(1, std::memory_order_relaxed);
  else
    g_prof_other.fetch_add(1, std::memory_order_relaxed);
}
static void* orbis_prof_report_thread(void*)
{
  for (;;)
  {
    std::this_thread::sleep_for(std::chrono::seconds(20));
    const unsigned total = g_prof_total.exchange(0);
    std::vector<std::pair<unsigned, unsigned>> top;
    for (unsigned i = 0; i < (kProfElfSize >> 8); i++)
    {
      const unsigned c = g_prof_elf[i].exchange(0);
      if (c) top.emplace_back(c, i);
    }
    std::sort(top.begin(), top.end(), [](auto& a, auto& b) { return a.first > b.first; });
    unsigned elf_sum = 0;
    for (auto& t : top) elf_sum += t.first;
    printf("[prof] total=%u elf=%u lib=%u other=%u\n", total, elf_sum, g_prof_lib.exchange(0), g_prof_other.exchange(0));
    for (unsigned i = 0; i < 256; i++)
    {
      const unsigned c = g_prof_jit[i].exchange(0);
      if (c) printf("[prof] jit 0x%llx-MB c=%u\n", 0x900000000ULL + ((unsigned long long)i << 20), c);
    }
    for (size_t i = 0; i < top.size() && i < 60; i++)
      printf("[prof] elf 0x%llx c=%u\n", kProfElfBase + ((unsigned long long)top[i].second << 8), top[i].first);
    fflush(stdout);
  }
  return nullptr;
}
static void orbis_prof_start()
{
  if (!OrbisFlag("prof")) return; // vk-285-33
  struct sigaction sa;
  memset(&sa, 0, sizeof(sa));
  sa.sa_sigaction = orbis_prof_handler;
  sa.sa_flags = SA_SIGINFO | SA_RESTART;
  sigemptyset(&sa.sa_mask);
  const int r1 = sigaction(SIGPROF, &sa, nullptr);
  struct itimerval it;
  it.it_interval.tv_sec = 0; it.it_interval.tv_usec = 1000;
  it.it_value = it.it_interval;
  const int r2 = setitimer(ITIMER_PROF, &it, nullptr);
  printf("[prof] start sigaction=%d setitimer=%d errno=%d\n", r1, r2, errno);
  fflush(stdout);
  pthread_t t;
  if (pthread_create(&t, nullptr, orbis_prof_report_thread, nullptr) == 0) pthread_detach(t);
}

// vk-285-109: player 2. The PS5 ties each controller to a logged-in user; when a second user is logged in
// at game start, PS2 port 2 gets a DualShock 2 and the pad thread reads that user's controller too (a
// tester: "No second controller recognized in Fifa Street 2"). -1: one user, port 2 stays empty.
static int32_t g_orbis_second_user = -1;
// vk-285-118 (AI-assisted): players 2..4, PS5SX2/Multitap (0 off, 1 a multitap in PS2 port 1, 2 in port 2; read at game
// start). Off: player 2 on port 2, as vk-285-109. Port 1: players 1..4 on 1A..1D (PCSX2's pad indices 0, 2, 3, 4). Port 2:
// player 1 on port 1, players 2..4 on 2A..2C (1, 5, 6). Each extra player is the next logged-in user, with their controller.
static int g_orbis_multitap = 0;
static int g_orbis_extra_count = 0;
// vk-285-140 (AI-assisted): PS2 port 1 is PCSX2's Guitar controller (a USB guitar found at the start, or Pad1/Type=Guitar in
// gs.ini or the game's file): the pad thread then sets the guitar's inputs instead of a DualShock 2's.
static std::atomic<bool> g_orbis_port1_guitar{false};
static std::atomic<bool> g_orbis_guitar_usual_frets{false}; // 2.41: PS5SX2/GuitarFrets=usual (the USB guitar's yellow and blue as 143 had them, swapped back)
static int32_t g_orbis_extra_user[3] = {-1, -1, -1};
static u32 g_orbis_extra_index[3] = {1, 0, 0};

static int32_t orbis_find_second_user(int32_t first)
{
  int32_t ids[16]; // four used; room to spare in case the list is longer on some firmware
  for (int32_t &id : ids)
    id = -1;
  if (sceUserServiceGetLoginUserIdList(ids) != 0)
    return -1;
  for (int i = 0; i < 4; i++)
    if (ids[i] != -1 && ids[i] != first)
      return ids[i];
  return -1;
}

// vk-285-118: the logged-in users other than the first, in the PS5's order (up to 3).
static int orbis_find_other_users(int32_t first, int32_t out[3])
{
  int32_t ids[16];
  for (int32_t &id : ids)
    id = -1;
  if (sceUserServiceGetLoginUserIdList(ids) != 0)
    return 0;
  int n = 0;
  for (int i = 0; i < 4 && n < 3; i++)
    if (ids[i] != -1 && ids[i] != first)
      out[n++] = ids[i];
  return n;
}

// vk-285-109: one controller's buttons, triggers and sticks into a PS2 port (port 0 was the only one).
struct OrbisPadPort
{
  u32 port = 0;
  int32_t handle = -1;
  // vk-285-116: what each PS2 input was last set to (released at the start) and the sticks; only changes are sent.
  float last_value[orbis_padmap::T_COUNT] = {};
  uint8_t last_stick[4] = {128, 128, 128, 128};
};

// vk-285-109: whether the controller behind a handle is connected: the byte 76 bytes into the pad data (after
// the buttons, sticks, triggers, padding, quaternion, velocity, acceleration and touch data; ScePadData's
// "connected", which the PS5 SDL port reads as PS5_PadData.connected). A second user often stays logged in
// with the controller off: player 2 then gets a neutral pad rather than whatever the read returns.
static_assert(offsetof(OrbisPadData, rest) == 12, "OrbisPadData: the fields before rest are 12 bytes");
static bool orbis_pad_connected(const OrbisPadData &d)
{
  return d.rest[76 - 12] != 0;
}

// vk-285-116 (AI-assisted): the buttons go through the remapping (orbis-shims/OrbisPadMap.h); with nothing set it is
// what vk-285-109..115 did: each button on its own, the touchpad's click and the keyboard's Backspace on Select, the
// triggers analog, the sticks as they are. Each PS2 input is set when its value changes (the pressure modifier and the
// analog button act on a change only).
// The pad thread's copy of the controls (it is the only reader: the combos and both ports).
static const orbis_padmap::Config &orbis_padmap_current()
{
  static orbis_padmap::Config s_cfg;
  static unsigned s_version = 0;
  const unsigned version = g_orbis_padmap_version.load(std::memory_order_acquire);
  if (version != s_version)
  {
    std::lock_guard<std::mutex> lock(g_orbis_padmap_mutex);
    s_cfg = g_orbis_padmap;
    s_version = version;
  }
  return s_cfg;
}

static void orbis_pad_apply(OrbisPadPort &p, const OrbisPadData &d)
{
  using namespace orbis_padmap;
  static const u32 bind[T_COUNT] = {
    PadDualshock2::Inputs::PAD_CROSS, PadDualshock2::Inputs::PAD_CIRCLE, PadDualshock2::Inputs::PAD_SQUARE,
    PadDualshock2::Inputs::PAD_TRIANGLE, PadDualshock2::Inputs::PAD_L1, PadDualshock2::Inputs::PAD_R1,
    PadDualshock2::Inputs::PAD_L2, PadDualshock2::Inputs::PAD_R2, PadDualshock2::Inputs::PAD_L3,
    PadDualshock2::Inputs::PAD_R3, PadDualshock2::Inputs::PAD_START, PadDualshock2::Inputs::PAD_SELECT,
    PadDualshock2::Inputs::PAD_UP, PadDualshock2::Inputs::PAD_DOWN, PadDualshock2::Inputs::PAD_LEFT,
    PadDualshock2::Inputs::PAD_RIGHT, PadDualshock2::Inputs::PAD_ANALOG, PadDualshock2::Inputs::PAD_PRESSURE,
  };
  const Config &cfg = orbis_padmap_current();
  State st;
  st.buttons = d.buttons;
  st.l2 = d.l2;
  st.r2 = d.r2;
  st.lx = d.lx;
  st.ly = d.ly;
  st.rx = d.rx;
  st.ry = d.ry;
  {
    const unsigned touches = d.rest[40];
    uint16_t tx = 0xffffu;
    memcpy(&tx, &d.rest[48], sizeof(tx));
    st.touch = (touches == 0 || tx >= 4096u) ? 0 : (tx < 640u) ? 1 : (tx >= 1280u) ? 2 : 0;
    st.half = (touches == 0 || tx >= 4096u) ? 0 : (tx < 960u) ? 1 : 2; // 2.02: a click's side (the pad is 1920 wide)
  }
  const Out o = Apply(cfg, st);
  for (int t = 0; t < T_COUNT; t++)
  {
    if (o.value[t] != p.last_value[t])
    {
      Pad::SetControllerState(p.port, bind[t], o.value[t]);
      p.last_value[t] = o.value[t];
    }
  }
  uint8_t *const last = p.last_stick;
  if (o.lx != last[0]) orbis_pad_axis(p.port, PadDualshock2::Inputs::PAD_L_RIGHT, PadDualshock2::Inputs::PAD_L_LEFT, o.lx, 128);
  if (o.ly != last[1]) orbis_pad_axis(p.port, PadDualshock2::Inputs::PAD_L_DOWN, PadDualshock2::Inputs::PAD_L_UP, o.ly, 128);
  if (o.rx != last[2]) orbis_pad_axis(p.port, PadDualshock2::Inputs::PAD_R_RIGHT, PadDualshock2::Inputs::PAD_R_LEFT, o.rx, 128);
  if (o.ry != last[3]) orbis_pad_axis(p.port, PadDualshock2::Inputs::PAD_R_DOWN, PadDualshock2::Inputs::PAD_R_UP, o.ry, 128);
  last[0] = o.lx; last[1] = o.ly; last[2] = o.rx; last[3] = o.ry;
}

// vk-285-140 (AI-assisted): PS2 port 1 as PCSX2's Guitar. The DualSense plays it with PCSX2's default guitar bindings (R2 green,
// Circle red, Triangle yellow, Cross blue, Square orange, the D-pad's up and down strum, the left stick's up the whammy, L2 tilt,
// the touchpad's click Select, Options Start); a USB guitar adds its own frets, strum, whammy, star power and tilt. Only changes
// are sent, as for the DualShock 2.
static void orbis_pad_apply_guitar(OrbisPadPort &p, const OrbisPadData &d, const OrbisUsbPadOut *usb)
{
  float v[PadGuitar::Inputs::LENGTH] = {};
  const uint32_t b = d.buttons;
  v[PadGuitar::Inputs::GREEN] = ((b & 0x200u) || d.r2 >= 64) ? 1.0f : 0.0f;
  v[PadGuitar::Inputs::RED] = (b & 0x2000u) ? 1.0f : 0.0f;
  v[PadGuitar::Inputs::YELLOW] = (b & 0x1000u) ? 1.0f : 0.0f;
  v[PadGuitar::Inputs::BLUE] = (b & 0x4000u) ? 1.0f : 0.0f;
  v[PadGuitar::Inputs::ORANGE] = (b & 0x8000u) ? 1.0f : 0.0f;
  v[PadGuitar::Inputs::STRUM_UP] = (b & 0x10u) ? 1.0f : 0.0f;
  v[PadGuitar::Inputs::STRUM_DOWN] = (b & 0x40u) ? 1.0f : 0.0f;
  v[PadGuitar::Inputs::SELECT] = (b & 0x40100000u) ? 1.0f : 0.0f;
  v[PadGuitar::Inputs::START] = (b & 0x8u) ? 1.0f : 0.0f;
  v[PadGuitar::Inputs::TILT] = ((b & 0x100u) || d.l2 >= 64) ? 1.0f : 0.0f;
  // PadGuitar::Set takes the whammy's value times 255 off 127: 0.5 is all the way down.
  v[PadGuitar::Inputs::WHAMMY] = d.ly < 118 ? std::min(1.0f, (118.0f - d.ly) / 118.0f) * 0.5f : 0.0f;
  if (usb && usb->guitar)
  {
    const orbis_usbpad::GuitarOut &g = usb->strings;
    if (g.green) v[PadGuitar::Inputs::GREEN] = 1.0f;
    if (g.red) v[PadGuitar::Inputs::RED] = 1.0f;
    const bool usual = g_orbis_guitar_usual_frets.load(std::memory_order_relaxed); // 2.41: PS5SX2/GuitarFrets
    if (usual ? g.blue : g.yellow) v[PadGuitar::Inputs::YELLOW] = 1.0f;
    if (usual ? g.yellow : g.blue) v[PadGuitar::Inputs::BLUE] = 1.0f;
    if (g.orange) v[PadGuitar::Inputs::ORANGE] = 1.0f;
    if (g.strum_up) v[PadGuitar::Inputs::STRUM_UP] = 1.0f;
    if (g.strum_down) v[PadGuitar::Inputs::STRUM_DOWN] = 1.0f;
    if (g.select) v[PadGuitar::Inputs::SELECT] = 1.0f;
    if (g.start) v[PadGuitar::Inputs::START] = 1.0f;
    if (g.tilt) v[PadGuitar::Inputs::TILT] = 1.0f;
    v[PadGuitar::Inputs::WHAMMY] = std::max(v[PadGuitar::Inputs::WHAMMY], g.whammy * 0.5f);
  }
  static_assert(static_cast<int>(PadGuitar::Inputs::LENGTH) <= static_cast<int>(orbis_padmap::T_COUNT), "the guitar's inputs fit OrbisPadPort's last values");
  for (int i = 0; i < PadGuitar::Inputs::LENGTH; i++)
  {
    if (v[i] != p.last_value[i])
    {
      Pad::SetControllerState(p.port, static_cast<u32>(i), v[i]);
      p.last_value[i] = v[i];
    }
  }
}

// (AI-assisted) a controller as buzzer `player` (0..3): the buttons the Buzz! map picks, into that player's 5 bits of
// g_orbis_buzz_held. The pad thread's own copy of the map, as orbis_padmap_current.
static void orbis_buzz_apply(int player, const OrbisPadData &d)
{
  static orbis_buzzmap::Config s_cfg;
  static unsigned s_version = 0;
  const unsigned version = g_orbis_buzzmap_version.load(std::memory_order_acquire);
  if (version != s_version)
  {
    std::lock_guard<std::mutex> lock(g_orbis_buzzmap_mutex);
    s_cfg = g_orbis_buzzmap;
    s_version = version;
  }
  const uint32_t held = orbis_buzzmap::Apply(s_cfg, d.buttons, d.l2, d.r2);
  const unsigned shift = static_cast<unsigned>(player) * orbis_buzzmap::COUNT;
  const uint32_t mask = 0x1Fu << shift;
  uint32_t cur = g_orbis_buzz_held.load(std::memory_order_relaxed);
  while (!g_orbis_buzz_held.compare_exchange_weak(cur, (cur & ~mask) | (held << shift), std::memory_order_relaxed))
  {
  }
}

// vk-285-113: one controller's rumble: what the game last asked for (or nothing: Rumble off, or leaving for the menu),
// sent when it changes. The first few changes and any failure are logged (a DualSense in PS4 mode takes the same
// two-motor call).
struct OrbisRumbleOut
{
  u32 sent = 0;
  unsigned logged = 0;
};
static void orbis_rumble_send(int index, int32_t handle, OrbisRumbleOut &out)
{
  if (handle < 0)
    return;
  const bool on = g_orbis_rumble_on.load(std::memory_order_relaxed) != 0 && !g_orbis_menu_request.load(std::memory_order_relaxed);
  u32 want = on ? g_orbis_rumble_state[index].load(std::memory_order_relaxed) : 0u;
  const u32 pct = static_cast<u32>(g_orbis_rumble_pct.load(std::memory_order_relaxed));
  if (want != 0u && pct != 100u)
  {
    const u32 big = std::min<u32>(255u, ((want >> 8) * pct + 50u) / 100u), small = std::min<u32>(255u, ((want & 0xFFu) * pct + 50u) / 100u);
    want = (big << 8) | small;
  }
  if (want == out.sent)
    return;
  const uint8_t param[2] = {static_cast<uint8_t>(want >> 8), static_cast<uint8_t>(want & 0xFFu)};
  const int rc = scePadSetVibration(handle, param);
  if (out.logged < 8u || rc != 0)
  {
    out.logged++;
    if (out.logged <= 12u)
    {
      printf("[pad] rumble port %d: big %u small %u -> rc=%x\n", index + 1, want >> 8, want & 0xFFu, static_cast<unsigned>(rc));
      fflush(stdout);
    }
  }
  out.sent = want;
}

// vk-285-117 (AI-assisted): the DualSense didn't rumble. Every scePadSetVibration answered 0 (4,355 "[pad] rumble" lines in
// the testers' reports) and nothing was felt: a PS5 title's controllers start in haptics mode, where the actuators play
// the vibration audio port and the two-motor values go nowhere, until scePadSetVibrationMode puts the pad in rumble mode
// (libScePad's modes as the PC libScePad has them: 1 haptics, 2 rumble). Needs checking on a console with a DualSense and
// a DualShock 4: flags rumble_mode0 to rumble_mode3 try another value, rumble_mode_off leaves the pad as it is.
static void orbis_pad_rumble_mode(int32_t handle, const char *who)
{
  if (handle < 0)
    return;
  if (OrbisFlag("rumble_mode_off"))
  {
    printf("[pad] %s: vibration mode left as it is (flag rumble_mode_off)\n", who);
    fflush(stdout);
    return;
  }
  int mode = 2;
  for (int m = 0; m <= 3; m++)
  {
    char name[32];
    snprintf(name, sizeof(name), "rumble_mode%d", m);
    if (OrbisFlag(name))
      mode = m;
  }
  const int rc = scePadSetVibrationMode(handle, mode);
  printf("[pad] %s: vibration mode %d%s -> rc=%x\n", who, mode, mode == 2 ? " (rumble)" : "", static_cast<unsigned>(rc));
  fflush(stdout);
}

// ---- 2.31 (AI-assisted): the in-game menu (ps5/frontend/fe_ingame.h), the pad thread's part -----------------------------------
// The settings page combo (PS5SX2/WebButton1/2, L2 + D-pad down by default) held for a second asks for the menu; it opened the
// settings page in the PS5's browser before, and the menu has that page's address and QR code. StubHost.cpp's
// PumpMessagesOnCPUThread pauses the game for it at the next vsync (OrbisInGameMenuPauseCpu) and the main loop runs it while the
// VM is paused (orbis_ingame_menu_run). From the request until the menu has closed, the pad thread hands it the controller and
// gives the game nothing; the buttons still held when it closes reach the game once they have been let go.
static std::atomic<bool> s_ingame_active{false};  // asked for, open or closing
static std::atomic<bool> s_ingame_running{false}; // the menu loop runs (the pause took)
static std::atomic<long long> s_ingame_asked_ms{0};
static std::atomic<uint64_t> s_ingame_pad{0};     // the buttons held (triggers past 200 as L2 / R2), lx << 32, ly << 40
static std::atomic<uint32_t> s_ingame_pressed{0}; // pressed since the menu last looked
static bool s_ingame_had_pad = false;             // pad thread: the menu had the controller (the next read starts the mask)
constexpr int kIngameHoldMs = 1000;

static bool orbis_ingame_available()
{
  return orbis_ingame_menu() != nullptr && OrbisVkUiReady();
}

static uint32_t orbis_ingame_buttons(const OrbisPadData &d)
{
  uint32_t b = d.buttons;
  if (d.l2 >= 200)
    b |= 0x100u;
  if (d.r2 >= 200)
    b |= 0x200u;
  return b;
}

static long long orbis_ingame_now_ms()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// True while the menu has the controller: what is held goes to the menu, released buttons and centred sticks to the game.
static bool orbis_ingame_take_pad(OrbisPadPort &port1, const OrbisPadData &d)
{
  if (!s_ingame_active.load(std::memory_order_acquire))
    return false;
  // A request the CPU thread never took (the game stopped on an error, a state was loading): given up after 1.5 s.
  if (!s_ingame_running.load(std::memory_order_acquire) && orbis_ingame_now_ms() - s_ingame_asked_ms.load() > 1500)
  {
    g_orbis_ingame_request.store(0);
    s_ingame_active.store(false, std::memory_order_release);
    printf("[menu] in-game menu: the game didn't pause for it (request dropped)\n");
    fflush(stdout);
    return false;
  }
  const uint32_t b = orbis_ingame_buttons(d);
  const uint32_t prev = static_cast<uint32_t>(s_ingame_pad.load(std::memory_order_relaxed));
  s_ingame_pressed.fetch_or(b & ~prev, std::memory_order_acq_rel);
  s_ingame_pad.store(static_cast<uint64_t>(b) | (static_cast<uint64_t>(d.lx) << 32) | (static_cast<uint64_t>(d.ly) << 40),
    std::memory_order_release);
  OrbisPadData idle;
  memset(&idle, 0, sizeof(idle));
  idle.lx = idle.ly = idle.rx = idle.ry = 128;
  if (g_orbis_port1_guitar.load(std::memory_order_relaxed))
    orbis_pad_apply_guitar(port1, idle, nullptr);
  else
    orbis_pad_apply(port1, idle);
  s_ingame_had_pad = true;
  return true;
}

// After the menu: a button still held from it is kept from the game until it is let go.
static void orbis_ingame_mask(OrbisPadData &d)
{
  static uint32_t s_mask = 0;
  if (s_ingame_had_pad)
  {
    s_ingame_had_pad = false;
    s_mask = orbis_ingame_buttons(d);
  }
  if (!s_mask)
    return;
  s_mask &= orbis_ingame_buttons(d) | (d.l2 ? 0x100u : 0u) | (d.r2 ? 0x200u : 0u);
  d.buttons &= ~s_mask;
  if (s_mask & 0x100u)
    d.l2 = 0;
  if (s_mask & 0x200u)
    d.r2 = 0;
}

static void *orbis_pad_thread(void *)
{
  auto p_read = [](int32_t h, OrbisPadData *d) { return scePadReadState(h, d); };
  void *pad = (void *)&scePadInit, *us = (void *)&sceUserServiceInitialize;
  int32_t user = -1;
  int rc_ui = sceUserServiceInitialize(nullptr);
  int rc_uu = sceUserServiceGetInitialUser(&user);
  int rc_pi = scePadInit();
  int handle = user >= 0 ? scePadOpen(user, 0, 0, nullptr) : -999;
  if (handle < 0 && user >= 0)
    handle = scePadGetHandle(user, 0, 0);
  printf("[pad] lib=%p us=%p ui=%x uu=%x user=%d init=%x handle=%d\n", pad, us, rc_ui, rc_uu, user, rc_pi, handle);
  fflush(stdout);
  if (handle < 0)
    return nullptr;
  orbis_pad_rumble_mode(handle, "player 1"); // vk-285-117
  OrbisPadPort port1;
  port1.port = 0;
  port1.handle = handle;
  // vk-285-109: player 2's controller, when a second user was logged in at game start (main() gave PS2
  // port 2 a DualShock 2 then). vk-285-118: players 3 and 4 too with a multitap (g_orbis_extra_*).
  OrbisPadPort extra[3];
  for (int i = 0; i < g_orbis_extra_count; i++)
  {
    extra[i].port = g_orbis_extra_index[i];
    extra[i].handle = scePadOpen(g_orbis_extra_user[i], 0, 0, nullptr);
    if (extra[i].handle < 0)
      extra[i].handle = scePadGetHandle(g_orbis_extra_user[i], 0, 0);
    char who[16];
    snprintf(who, sizeof(who), "player %d", i + 2);
    printf("[pad] %s: user=%d handle=%d (PCSX2 pad %u)\n", who, g_orbis_extra_user[i], extra[i].handle, extra[i].port + 1);
    fflush(stdout);
    orbis_pad_rumble_mode(extra[i].handle, who); // vk-285-117
  }
  unsigned reads = 0;
  for (;;)
  {
    OrbisPadData d;
    memset(&d, 0, sizeof(d));
    int rc = p_read(handle, &d);
    OrbisUsbPadOut usb_now; // vk-285-140
    bool have_usb = false;
    // vk-285-113: the PS5's USB keyboard and mouse as the PS2 controller (orbis-shims/ProsperoKbdMouse.cpp): the keys held,
    // the mouse's buttons and its aim are added to what the DualSense reports (a button held on either is held; a stick the
    // keyboard or mouse moves is theirs while they move it). With no DualSense data at all they stand alone.
    {
      static bool s_kbm_was_active = false;
      OrbisKbdMousePad kp;
      const bool kbm = OrbisKbdMousePadState(kp);
      const bool active = kbm && (kp.buttons != 0 || kp.l2 != 0 || kp.r2 != 0 || kp.lx != 128 || kp.ly != 128 ||
                                  kp.rx != 128 || kp.ry != 128);
      if (rc != 0 && (active || s_kbm_was_active))
      {
        memset(&d, 0, sizeof(d));
        d.lx = d.ly = d.rx = d.ry = 128;
        rc = 0;
      }
      if (kbm)
      {
        d.buttons |= kp.buttons;
        d.l2 = std::max(d.l2, kp.l2);
        d.r2 = std::max(d.r2, kp.r2);
        if (kp.lx != 128) d.lx = kp.lx;
        if (kp.ly != 128) d.ly = kp.ly;
        if (kp.rx != 128) d.rx = kp.rx;
        if (kp.ry != 128) d.ry = kp.ry;
      }
      s_kbm_was_active = active;
      // vk-285-140 (AI-assisted): a USB pad or guitar the PS5 doesn't take as a controller (orbis-shims/ProsperoUsbPad.cpp),
      // added the same way. A guitar on a port that is PCSX2's Guitar goes to orbis_pad_apply_guitar instead.
      {
        const bool usb = OrbisUsbPadState(usb_now);
        have_usb = usb;
        if (usb && !(usb_now.guitar && g_orbis_port1_guitar.load(std::memory_order_relaxed)))
        {
          const orbis_usbpad::PadOut &up = usb_now.pad;
          if (rc != 0)
          {
            memset(&d, 0, sizeof(d));
            d.lx = d.ly = d.rx = d.ry = 128;
            rc = 0;
          }
          d.buttons |= up.buttons;
          d.l2 = std::max(d.l2, up.l2);
          d.r2 = std::max(d.r2, up.r2);
          if (up.lx < 118 || up.lx > 138) d.lx = up.lx;
          if (up.ly < 118 || up.ly > 138) d.ly = up.ly;
          if (up.rx < 118 || up.rx > 138) d.rx = up.rx;
          if (up.ry < 118 || up.ry > 138) d.ry = up.ry;
        }
        else if (usb && rc != 0)
        {
          memset(&d, 0, sizeof(d));
          d.lx = d.ly = d.rx = d.ry = 128;
          rc = 0;
        }
      }
      if (const int hotkey = OrbisKbdMouseTakeHotkey())
      {
        g_orbis_state_request.store(hotkey, std::memory_order_release);
        printf("[pad] keyboard: %s\n", hotkey == 1 ? "F1, save the state" : hotkey == 2 ? "F3, load the state" : "Esc held, back to the menu");
        fflush(stdout);
      }
    }
    {
      // 2026-11-15 (flag lsfgdump): the sticks' deflection, for the capture that waits for movement.
      const auto off = [](uint8_t v) { return static_cast<unsigned>(v > 128 ? v - 128 : 128 - v); };
      g_orbis_stick_deflection.store(
        rc == 0 ? std::max(std::max(off(d.lx), off(d.ly)), std::max(off(d.rx), off(d.ry))) : 0u, std::memory_order_relaxed);
    }
    if (rc == 0 && orbis_ingame_take_pad(port1, d))
    {
      // 2.31: the in-game menu has the controller (above); the game gets nothing.
    }
    else if (rc == 0)
    {
      orbis_ingame_mask(d); // 2.31: buttons held from the menu reach the game once they are let go
      // vk-285-117 (AI-assisted): save and load the state (slot 1) with the combos the Controls tab chose (two buttons each,
      // held together for PS5SX2/StateHold; orbis-shims/OrbisPadMap.h ComboWatch). By default L3+R3 + D-pad up saves and
      // + D-pad down loads, at once, as since eerec-282 (now the D-pad press that does it is kept from the game). The
      // touchpad's sides are eerec-284's zones (1.51's touch + Cross is TouchLeft/TouchRight + Cross here). They read the
      // controller's real buttons (and the keyboard's), before the remapping.
      bool state_fired = false;
      {
        const orbis_padmap::Config &cfg = orbis_padmap_current();
        static orbis_padmap::ComboWatch s_save, s_load, s_fast, s_disc, s_web;
        orbis_padmap::ComboState cs;
        cs.buttons = d.buttons;
        cs.l2 = d.l2;
        cs.r2 = d.r2;
        const unsigned touches = d.rest[40];
        uint16_t tx = 0xffffu;
        memcpy(&tx, &d.rest[48], sizeof(tx));
        cs.touch = (touches == 0 || tx >= 4096u) ? 0 : (tx < 640u) ? 1 : (tx >= 1280u) ? 2 : 0;
        const long long now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch()).count();
        uint32_t block = 0;
        const bool save = s_save.Update(cfg.save, cfg.hold_ms, cs, now_ms, block);
        const bool load = s_load.Update(cfg.load, cfg.hold_ms, cs, now_ms, block) && !save;
        // vk-285-118: the fast forward combo (StubHost.cpp turns it on or off on the CPU thread).
        const bool fast = s_fast.Update(cfg.fast, cfg.hold_ms, cs, now_ms, block) && !save && !load;
        // vk-285-139: the change disc combo (the next disc of the game's set; StubHost.cpp runs it on the CPU thread).
        const bool disc = s_disc.Update(cfg.disc, cfg.hold_ms, cs, now_ms, block) && !save && !load && !fast;
        // the open-settings-page combo (WebButton1/2, 2 s hold fixed): replaces the old hardcoded L2+D-pad down.
        // 2.31 (AI-assisted): the in-game menu, held for a second (its ring fills meanwhile, GSRenderer.cpp); the settings page in
        // the PS5's browser as before when the menu can't be shown (its fonts or the GS's pipeline failed).
        {
          const bool menu = orbis_ingame_available();
          const int web_hold = menu ? kIngameHoldMs : 2000;
          {
            // How far the combo has been held, for the ring (all its buttons down; nothing set, or one button twice: one button).
            static long long s_web_since = -1;
            bool all = false;
            int n = 0;
            orbis_padmap::ComboButton list[2] = {orbis_padmap::CB_NONE, orbis_padmap::CB_NONE};
            for (orbis_padmap::ComboButton x : cfg.web)
              if (x != orbis_padmap::CB_NONE && x < orbis_padmap::CB_COUNT && (n == 0 || list[0] != x))
                list[n++] = x;
            if (n > 0)
            {
              all = true;
              for (int i = 0; i < n; i++)
                all = all && orbis_padmap::ComboHeld(list[i], cs);
            }
            if (!all || !s_web.armed || s_ingame_active.load(std::memory_order_relaxed))
              s_web_since = -1;
            else if (s_web_since < 0)
              s_web_since = now_ms;
            orbis_ui::SetHold(menu && s_web_since >= 0 ? std::min(1.0f, static_cast<float>(now_ms - s_web_since) / web_hold) : 0.0f);
          }
          uint32_t web_block = 0;
          if (s_web.Update(cfg.web, web_hold, cs, now_ms, web_block))
          {
            if (menu)
            {
              orbis_ui::SetHold(0.0f);
              if (!s_ingame_active.exchange(true))
              {
                s_ingame_pad.store(static_cast<uint64_t>(orbis_ingame_buttons(d)) | (static_cast<uint64_t>(d.lx) << 32) |
                  (static_cast<uint64_t>(d.ly) << 40));
                s_ingame_pressed.store(0);
                s_ingame_running.store(false);
                s_ingame_asked_ms.store(now_ms);
                g_orbis_ingame_request.store(1, std::memory_order_release);
                printf("[pad] menu combo: opening the in-game menu (%s)\n", orbis_padmap::DescribeCombo(cfg.web, web_hold).c_str());
                fflush(stdout);
              }
            }
            else if (g_orbis_qr_show.load(std::memory_order_relaxed))
            {
              g_orbis_qr_show.store(0, std::memory_order_relaxed);
              printf("[pad] web combo: settings QR hidden (%s)\n", orbis_padmap::DescribeCombo(cfg.web, 2000).c_str());
              fflush(stdout);
              orbis_eventf("settings page QR code hidden (%s)", orbis_padmap::DescribeCombo(cfg.web, 2000).c_str());
            }
            else if (!g_orbis_browser_busy.exchange(true))
            {
              printf("[pad] web combo: opening the settings page (%s)\n", orbis_padmap::DescribeCombo(cfg.web, 2000).c_str());
              fflush(stdout);
              orbis_eventf("settings page: opening it in the PS5's browser (%s)", orbis_padmap::DescribeCombo(cfg.web, 2000).c_str());
              orbis_open_settings_browser();
            }
          }
        }
        if (disc)
        {
          g_orbis_state_request.store(6, std::memory_order_release);
          state_fired = true;
          printf("[pad] change disc: %s\n", orbis_padmap::DescribeCombo(cfg.disc, cfg.hold_ms).c_str());
          fflush(stdout);
        }
        if (fast)
        {
          g_orbis_state_request.store(4, std::memory_order_release);
          state_fired = true;
          printf("[pad] fast forward on/off: %s\n", orbis_padmap::DescribeCombo(cfg.fast, cfg.hold_ms).c_str());
          fflush(stdout);
        }
        if (save || load)
        {
          g_orbis_state_request.store(save ? 1 : 2, std::memory_order_release);
          state_fired = true;
          printf("[pad] %s the state (slot 1): %s\n", save ? "save" : "load",
            orbis_padmap::DescribeCombo(save ? cfg.save : cfg.load, cfg.hold_ms).c_str());
          fflush(stdout);
        }
        d.buttons &= ~block;
        if (block & 0x100u)
          d.l2 = 0;
        if (block & 0x200u)
          d.r2 = 0;
      }
      // eerec-282: L3+R3 held ~0.4 s and let go without the D-pad (or a save or load) cycles the present filter
      // (eerec-278 fired while held). (vk-285-73's notification test on D-pad Right/Left is gone in vk-285-74.)
      {
        static unsigned combo = 0;
        static bool used = false;
        static uint32_t prev_dpad = 0;
        const uint32_t dpad = d.buttons & 0xF0u; // Up 0x10, Right 0x20, Down 0x40, Left 0x80
        if ((d.buttons & 0x6u) == 0x6u)
        {
          combo++;
          if (((dpad & ~prev_dpad) & 0x50u) || state_fired)
            used = true;
        }
        else
        {
          if (combo >= 100u && !used)
            g_orbis_filter_cycle.fetch_add(1, std::memory_order_relaxed);
          combo = 0;
          used = false;
        }
        prev_dpad = dpad;
      }
      // vk-285-49: L1+R1 held and a touchpad click = back to the menu (the user's choice). The click
      // that triggers it is held back from the game (it is Select there) until it is released.
      {
        static bool s_prev_click = false, s_click_consumed = false;
        const bool click = (d.buttons & 0x00100000u) != 0; // the touchpad button
        if (click && !s_prev_click && (d.buttons & 0x00000C00u) == 0x00000C00u) // L1 0x400, R1 0x800
        {
          g_orbis_state_request.store(3, std::memory_order_release);
          s_click_consumed = true;
          printf("[pad] L1+R1+touchpad click: back to the menu\n");
          fflush(stdout);
        }
        if (!click)
          s_click_consumed = false;
        s_prev_click = click;
        if (s_click_consumed)
          d.buttons &= ~0x00100000u;
      }
      if (g_orbis_buzz.load(std::memory_order_relaxed))
        orbis_buzz_apply(0, d); // (AI-assisted) buzzer 1 only: PS2 port 1's DualShock 2 stays untouched
      else if (g_orbis_port1_guitar.load(std::memory_order_relaxed))
        orbis_pad_apply_guitar(port1, d, have_usb ? &usb_now : nullptr); // vk-285-140
      else
        orbis_pad_apply(port1, d);
    }
    {
      static OrbisRumbleOut s_rumble1, s_rumble_extra[3];
      orbis_rumble_send(0, handle, s_rumble1);
      // (AI-assisted) with the buzzers on, players 2..4 have no PS2 pad behind them: nothing to rumble.
      for (int i = 0; i < g_orbis_extra_count && !g_orbis_buzz.load(std::memory_order_relaxed); i++)
        orbis_rumble_send(static_cast<int>(extra[i].port), extra[i].handle, s_rumble_extra[i]);
    }
    if (++reads == 250u || (rc != 0 && reads % 1000u == 0u))
      printf("[pad] read rc=%x buttons=%08x lx=%u ly=%u\n", rc, d.buttons, d.lx, d.ly);
    for (int i = 0; i < g_orbis_extra_count; i++)
    {
      OrbisPadPort &px = extra[i];
      if (px.handle < 0)
        continue;
      OrbisPadData d2;
      memset(&d2, 0, sizeof(d2));
      const int rc2 = p_read(px.handle, &d2);
      const bool on = rc2 == 0 && orbis_pad_connected(d2);
      // (AI-assisted) with the buzzers on, player i + 2 is buzzer i + 2 and no PS2 pad.
      const bool buzz = g_orbis_buzz.load(std::memory_order_relaxed);
      if (on)
      {
        if (buzz)
          orbis_buzz_apply(i + 1, d2);
        else
          orbis_pad_apply(px, d2);
      }
      else
      {
        // Released buttons, centred sticks: nothing held on this port while its controller is off.
        OrbisPadData idle;
        memset(&idle, 0, sizeof(idle));
        idle.lx = idle.ly = idle.rx = idle.ry = 128;
        if (buzz)
          orbis_buzz_apply(i + 1, idle);
        else
          orbis_pad_apply(px, idle);
      }
      static int s_on[3] = {-1, -1, -1};
      if (s_on[i] != (on ? 1 : 0))
      {
        printf("[pad] player %d controller %s (rc=%x)\n", i + 2, on ? "connected" : "not connected", rc2);
        s_on[i] = on ? 1 : 0;
      }
      if (reads == 250u || (rc2 != 0 && reads % 1000u == 0u))
        printf("[pad] player %d read rc=%x buttons=%08x lx=%u ly=%u connected=%u\n", i + 2, rc2, d2.buttons, d2.lx, d2.ly,
          static_cast<unsigned>(d2.rest[76 - 12]));
    }
    usleep(4000);
  }
  return nullptr;
}
} // namespace

// (AI-assisted) at each vsync on the CPU thread (StubHost.cpp, after OrbisKbdMousePump): the buzzer buttons that changed
// since the last call, to PCSX2's Buzz device on whichever PS2 USB port holds it. Needs proper testing on a console with
// the Buzz! games.
// 2.41: usb-buzz.h's BuzzControlID (CID_BUZZ_PLAYER1_RED = 0 .. CID_BUZZ_COUNT = 20, player by player in OrbisBuzzMap.h's color order). That
// header needs the qemu USB headers, so the two numbers are here; tests/buzzmap/test-buzzmap.sh fails if the enum changes.
static constexpr u32 kBuzzFirstBind = 0, kBuzzBinds = 20;
void OrbisBuzzPump()
{
  if (!g_orbis_buzz.load(std::memory_order_relaxed))
    return;
  static const s32 buzz_type = USB::DeviceTypeNameToIndex("BuzzDevice");
  static uint32_t s_sent = 0;
  const uint32_t held = g_orbis_buzz_held.load(std::memory_order_relaxed);
  const uint32_t changed = held ^ s_sent;
  if (changed == 0)
    return;
  for (u32 port = 0; port < USB::NUM_PORTS; port++)
  {
    if (EmuConfig.USB.Ports[port].DeviceType != buzz_type)
      continue;
    for (u32 i = 0; i < kBuzzBinds; i++)
      if (changed & (1u << i))
        USB::SetDeviceBindValue(port, kBuzzFirstBind + i, (held & (1u << i)) ? 1.0f : 0.0f);
  }
  s_sent = held;
}

extern "C" volatile unsigned long long orbis_fault_count;
volatile unsigned long long orbis_fault_count = 0;

extern "C" int g_jailbreak_ok = 0;
#ifndef ORBIS_VULKAN
extern "C" void orbis_gl_probe();
#endif
// The renderer the GPU device runs: OpenGL in the GL build, Vulkan (GSDeviceVK on
// the linked Swordpdf/PS5HB_Vulkan driver) in the Vulkan build (Makefile.vk).
#ifdef ORBIS_VULKAN
static constexpr GSRendererType ORBIS_GPU_RENDERER = GSRendererType::VK;
#else
static constexpr GSRendererType ORBIS_GPU_RENDERER = GSRendererType::OGL;
#endif
// Orbis: true = PCSX2 OpenGL renderer (GPU) + no CPU overlay; false = SW renderer + overlay.
// Orbis: SW renderer + CPU overlay is the known-good demo path (correct output,
// slow). The OpenGL path (GPU) needs the ps5-opengl driver's per-draw cost
// fixed; eerec-83 tests the driver patch that removes the per-draw pipeline
// drain and the 1ms poll floor.
static bool g_use_gl_renderer = true;
// Orbis test switches (files in /data/PCSX2, read once at boot):
//   sw_renderer  -> PCSX2 software rasterizer (GL device still presents)
//   nospeedhacks -> vu1Instant/vuFlagHack off
// vk-285-32: per-game settings. /data/PCSX2/settings/<the disc image's name>.ini (e.g.
// "settings/Ratchet & Clank 3.ini") holds lines like gs.ini's and is applied after it, so its values
// win. Its path is set once the game selector has picked the image; GSRenderer.cpp's live reload
// watches it next to gs.ini (OrbisGameIniPath).
static std::string s_game_ini_path;
const char* OrbisGameIniPath() { return s_game_ini_path.c_str(); }

// Orbis: lines "Section/Key=value" (Section defaults to EmuCore/GS); '#' or ';' starts a comment.
static void orbis_apply_ini_file(MemorySettingsInterface& si, const char* path, const char* tag, bool quiet = false)
{
  FILE* f = fopen(path, "r");
  if (!f) return;
  const auto trim = [](std::string& t) {
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' ' || t.back() == '\t')) t.pop_back();
    size_t b = 0;
    while (b < t.size() && (t[b] == ' ' || t[b] == '\t')) b++;
    t.erase(0, b);
  };
  char line[256];
  while (fgets(line, sizeof(line), f))
  {
    std::string l(line);
    trim(l); // vk-285-32: spaces around the line and around '=' are fine
    if (l.empty() || l[0] == '#' || l[0] == ';') continue;
    const size_t eq = l.find('=');
    if (eq == std::string::npos) continue;
    std::string key = l.substr(0, eq), val = l.substr(eq + 1), sec = "EmuCore/GS";
    trim(key);
    trim(val);
    const size_t sl = key.rfind('/');
    if (sl != std::string::npos) { sec = key.substr(0, sl); key = key.substr(sl + 1); }
    // pr9n (AI-assisted), PR #9 review item 4: nothing in [Achievements] from gs.ini or a game's file (the settings page
    // writes these files for anyone on the LAN): Achievements/Host would have had the next sign-in send the token to
    // another server. The account comes from the sign-in and achievements-secrets.ini only.
    {
      std::string first = sec.substr(0, sec.find('/'));
      for (char& c : first)
        c = static_cast<char>(tolower((unsigned char)c));
      if (first == "achievements")
      {
        printf("[boot] %s %s/%s ignored: RetroAchievements settings come from the sign-in only\n", tag, sec.c_str(), key.c_str());
        continue;
      }
    }
    // vk-285-34: PCSX2's patch and cheat lists ("Patches/Enable=60 FPS" turns on a pnach's [60 FPS]
    // group): each line adds one name, so a game can list several.
    if ((sec == "Patches" || sec == "Cheats") && (key == "Enable" || key == "Disable"))
    {
      si.AddToStringList(sec.c_str(), key.c_str(), val.c_str());
      if (!quiet)
        printf("[boot] %s %s/%s += %s\n", tag, sec.c_str(), key.c_str(), val.c_str());
      continue;
    }
    if (val == "true" || val == "false") si.SetBoolValue(sec.c_str(), key.c_str(), val == "true");
    else if (!val.empty() && (isdigit((unsigned char)val[0]) || val[0] == '-') && val.find_first_not_of("-0123456789") == std::string::npos)
      si.SetIntValue(sec.c_str(), key.c_str(), atoi(val.c_str()));
    // vk-285-54: one dot at most, so an IP address (DEV9/Eth/DNS1=67.222.156.250) stays a string;
    // as a float it became 67.222 and PCSX2 read no address.
    else if (!val.empty() && val.find_first_not_of("-0123456789.") == std::string::npos &&
             std::count(val.begin(), val.end(), '.') <= 1)
      si.SetFloatValue(sec.c_str(), key.c_str(), (float)atof(val.c_str()));
    else si.SetStringValue(sec.c_str(), key.c_str(), val.c_str());
    if (!quiet)
      printf("[boot] %s %s/%s=%s\n", tag, sec.c_str(), key.c_str(), val.c_str());
  }
  fclose(f);
  fflush(stdout);
}

// 2026-11-24 (AI-assisted; SotC goptimize, owner: "Yes, make it default"): a game's built-in settings, applied between gs.ini and the
// game's own file: they win over the settings for all games (gs.ini's EE cycle rate, say) and lose to anything the player set for
// this game. PS5SX2/GameTuning=false (gs.ini or the game's file) leaves them out, as it does R&C1's tuning.
// Shadow of the Colossus: the set that held 100% speed and 60 fps (min 59.8) at its heaviest spot on the owner's PS5 Pro with RADV
// (tests 338 and 339 at 6x; 120 on screen with Lossless): EE cycle rate 180% (it draws a frame per vsync only with enough EE
// cycles, else it locks to 30: 130% is 100% speed at 30 fps, 300% is EE-bound at ~88%), MTVU with its thread's spin off (+2
// points), Instant DMA, the VU's fast min/max, and the VU and FPU overflow clamps off. Its looks (patches, resolution, texture
// downloads, frame generation) stay the player's. Not run on a base PS5 yet.
static std::string s_game_image_path; // the game being started, for its serial (orbis_apply_game_defaults)
static const char* s_game_defaults_name = nullptr; // whose built-in settings were applied, for the [boot] game tuning line

static void orbis_apply_game_defaults(MemorySettingsInterface& si, bool quiet)
{
  if (s_game_image_path.empty() || s_game_ini_path.empty() ||
      (s_game_image_path.size() > 4 && strcasecmp(s_game_image_path.c_str() + s_game_image_path.size() - 4, ".elf") == 0))
    return;
  static std::string s_read_path, s_serial; // the disc's serial, read once per game
  if (s_read_path != s_game_image_path)
  {
    s_read_path = s_game_image_path;
    s_serial = fe::ReadSerial(s_game_image_path);
  }
  static const char* const sotc[] = {"SCUS-97472", "SCES-53326", "SCPS-15097", "SCPS-19320", "SCPS-19335", // the releases
                                     "SCUS-97505", "SCED-53962"};                                       // the demos
  bool is_sotc = false;
  for (const char* s : sotc)
    is_sotc = is_sotc || s_serial == s;
  if (!is_sotc)
    return;
  // on unless gs.ini (already in si) or the game's own file turns game tuning off
  MemorySettingsInterface own;
  orbis_apply_ini_file(own, s_game_ini_path.c_str(), "game ini", true);
  if (!own.GetBoolValue("PS5SX2", "GameTuning", si.GetBoolValue("PS5SX2", "GameTuning", true)))
  {
    if (!quiet)
      printf("[boot] game defaults: Shadow of the Colossus's left out (PS5SX2/GameTuning=false)\n");
    return;
  }
  si.SetIntValue("EmuCore/Speedhacks", "EECycleRate", 2);
  si.SetIntValue("EmuCore/Speedhacks", "EECycleSkip", 0);
  si.SetBoolValue("EmuCore/Speedhacks", "vuThread", true);
  si.SetBoolValue("EmuCore/Speedhacks", "OrbisMTVUSpin", false);
  si.SetBoolValue("EmuCore/Gamefixes", "InstantDMAHack", true);
  si.SetBoolValue("EmuCore/CPU/Recompiler", "OrbisVUFastMinMax", true);
  for (const char* k : {"vu0Overflow", "vu0ExtraOverflow", "vu0SignOverflow", "vu1Overflow", "vu1ExtraOverflow", "vu1SignOverflow",
                        "fpuOverflow", "fpuExtraOverflow", "fpuFullMode"})
    si.SetBoolValue("EmuCore/CPU/Recompiler", k, false);
  s_game_defaults_name = "Shadow of the Colossus";
  if (!quiet)
  {
    printf("[boot] game defaults: Shadow of the Colossus (%s): EE cycle rate 180%%, MTVU with its spin off, Instant DMA, VU fast "
           "min/max, VU and FPU overflow clamps off (over gs.ini, under the game's own file; PS5SX2/GameTuning=false leaves them out)\n",
           s_serial.c_str());
    fflush(stdout);
  }
}

static void orbis_apply_gs_ini(MemorySettingsInterface& si, bool quiet = false)
{
  orbis_apply_ini_file(si, "/data/PCSX2/gs.ini", "gs.ini", quiet);
  orbis_apply_game_defaults(si, quiet); // 2026-11-24: a game's built-in settings, between the two
  if (!s_game_ini_path.empty()) // vk-285-32: then the game's own
    orbis_apply_ini_file(si, s_game_ini_path.c_str(), "game ini", quiet);
#ifdef PS5SX2_ACHIEVEMENTS
  OrbisAchievementsRestoreAccount(si); // pr9n: the account's keys as the secrets file has them, whatever a merge did
#endif
}

// vk-285-64: pcsx2/Memory.cpp's choice of memory for the recompilers' code (the flag file jitdirect).
extern "C" int g_orbis_code_direct;

static bool orbis_flag(const char *name)
{
  const bool on = OrbisFlag(name); // vk-285-33: flags/<name>, or the top folder
  printf("[boot] flag %s=%d\n", name, (int)on);
  fflush(stdout);
  return on;
}
static bool g_sw_renderer = false;
static bool g_no_speedhacks = false;
static bool g_vu_interp = false;
static bool g_ee_interp = false;
static bool g_iop_interp = false;
extern "C" int sceSystemServiceLoadExec(const char* path, const char* argv[]);
// 2026-10-08 (AI-assisted): frame generation's 120 Hz output outlives the process that asked for it (PS5_Vulkan R51), so
// every way out of the process that leaves the GS's swapchain open (the menu, a restart, the exit, a new build) puts the
// default output back first (the driver's ps5vk_output_restore_default, vk-285-131; nothing without it or at 60 Hz).
// 2.11: the linked driver has no such function (2.03 to 2.10 had no output code at all); then the app's own switch (flag fg120,
// OrbisVideoOutMode.cpp) puts the output back when it was the one that changed it, and does nothing when it did not.
// vk-285-325: PS5SX2's RADV has it too (wsi_videoout_restore_default): OrbisDriverRestoreOutput asks whichever driver is linked.
static void orbis_output_default()
{
  if (!OrbisDriverRestoreOutput())
    OrbisVideoOutRestore();
}

// etaHEN non-whitelist jailbreak: send JAILBREAK_CMD to the legacy CMD server
// (127.0.0.1:9028). Grants the process full ucred/caps (JIT, direct memory...).
static bool orbis_try_jailbreak() // 2.02: true when a port answered (orbis_elevate's last resort)
{
    struct HijackerCommand
    {
        int magic = 0xDEADBEEF;
        int cmd;
        int PID;
        int ret = -1337;
        char msg1[0x500];
        char msg2[0x500];
    } cmd;

    cmd.magic = 0xDEADBEEF;
    cmd.cmd = 5; // JAILBREAK_CMD
    cmd.PID = (int)getpid();
    memset(cmd.msg1, 0, sizeof(cmd.msg1));
    memset(cmd.msg2, 0, sizeof(cmd.msg2));

    // Try the etaHEN legacy CMD server (9028) and the SharpProspero unjail
    // daemon (9069). Both use the same 0xDEADBEEF / cmd 5 protocol.
    for (int port : {9028, 9069})
    {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0)
        {
            printf("[jailbreak] socket failed errno=%d\n", errno);
            fflush(stdout);
            return false;
        }
        sockaddr_in sa = {};
        sa.sin_family = AF_INET;
        sa.sin_port = htons(port);
        sa.sin_addr.s_addr = htonl(0x7F000001); // 127.0.0.1
        if (connect(fd, (sockaddr*)&sa, sizeof(sa)) < 0)
        {
            printf("[jailbreak] connect port %d failed errno=%d\n", port, errno);
            fflush(stdout);
            close(fd);
            continue;
        }
        if (send(fd, (const void*)&cmd, sizeof(cmd), 0) != (int)sizeof(cmd))
        {
            printf("[jailbreak] send failed errno=%d\n", errno);
            fflush(stdout);
            close(fd);
            continue;
        }
        int got = 0;
        while (got < (int)sizeof(cmd))
        {
            int r = recv(fd, (char*)&cmd + got, sizeof(cmd) - got, 0);
            if (r <= 0)
                break;
            got += r;
        }
        close(fd);
        printf("[jailbreak] port %d ret=%d got=%d\n", port, cmd.ret, got);
        fflush(stdout);
        if (cmd.ret == 0 || cmd.ret == -1337)
        {
            g_jailbreak_ok = 1;
            return true;
        }
    }
    printf("[jailbreak] all ports failed\n");
    fflush(stdout);
    return false;
}

// 2.02 (AI-assisted): the step VMManager::Initialize is in, and since when, for the boot watchdog's lines. A 2.01 tester's
// starts all hung after "Opening CDVD..." and the watchdog could only say "still in Initialize". Callers pass string
// literals, so keeping the pointer is safe.
static std::atomic<const char*> s_orbis_stage{nullptr};
static std::atomic<long long> s_orbis_stage_ms{0};
static long long orbis_now_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
extern "C" void orbis_stage(const char* stage)
{
    s_orbis_stage_ms.store(orbis_now_ms(), std::memory_order_relaxed);
    s_orbis_stage.store(stage, std::memory_order_release);
    ps5::debug::set_line(5, "stage: %s", stage);
}

static u8 g_worker_stack[16 * 1024 * 1024];
static void* worker_main(void*)
{
    printf("[boot] Execute begin\n");
    fflush(stdout);
    ps5::debug::set_line(2, "Execute begin");
    ps5::debug::set_line(3, "booting...");
    VMManager::Execute();
    printf("[boot] Execute returned\n");
    fflush(stdout);
    ps5::debug::set_line(2, "Execute returned");
    return nullptr;
}

static MemorySettingsInterface s_base_si;
static MemorySettingsInterface s_game_si;
static MemorySettingsInterface s_input_si;

// vk-285-75: EmuCore/Speedhacks/OrbisVU1Speed (percent, 25..800, default 100) from the settings as
// gs.ini and the game's file left them, into pcsx2/MTVU.cpp's g_orbis_vu1_speed. It only matters with
// Instant VU1 off: the EE then sees VU1 busy for the recent programs' cycles divided by it.
extern std::atomic<u32> g_orbis_vu1_speed;
// vk-285-76: EmuCore/CPU/Recompiler/OrbisVUFastMinMax (bool, default off): VU MAX/MINI as SSE float
// max/min (pcsx2/x86/microVU_Misc.inl). Returns true when it changed, so a live apply can recompile.
extern std::atomic<int> g_orbis_vu_fast_minmax;
static bool orbis_vu1_speed_from(const SettingsInterface& si)
{
  int v = 100;
  si.GetIntValue("EmuCore/Speedhacks", "OrbisVU1Speed", &v);
  const u32 speed = static_cast<u32>(std::clamp(v, 25, 800));
  if (speed != g_orbis_vu1_speed.load(std::memory_order_relaxed))
    printf("[boot] VU1 speed %u%% (EmuCore/Speedhacks/OrbisVU1Speed; with Instant VU1 off)\n", speed);
  g_orbis_vu1_speed.store(speed, std::memory_order_relaxed);

  // vk-285-79: EmuCore/Gamefixes/OrbisVIF1ExecEarly (bool, default off): a program queued by VIF1's MSCAL
  // runs before the next unpack instead of after up to 3 (pcsx2/Vif_Unpack.cpp). Takes effect at once.
  {
    extern std::atomic<int> g_orbis_vif1_exec_early;
    bool early = false;
    si.GetBoolValue("EmuCore/Gamefixes", "OrbisVIF1ExecEarly", &early);
    if (g_orbis_vif1_exec_early.exchange(early ? 1 : 0, std::memory_order_relaxed) != (early ? 1 : 0))
      printf("[boot] VIF1 queued program before the next unpack: %s (EmuCore/Gamefixes/OrbisVIF1ExecEarly)\n", early ? "on" : "off");
  }

  // vk-285-84: EmuCore/Speedhacks/OrbisMTVUSpin (default on: the VU thread spins ~50 us for work before
  // it sleeps) and OrbisMTVUBatch (default off: a VIF1 transfer wakes the VU thread once, at its end).
  // pcsx2/MTVU.cpp; both take effect at once.
  {
    extern std::atomic<int> g_orbis_mtvu_spin;
    extern std::atomic<int> g_orbis_mtvu_batch;
    bool spin = true, batch = false;
    si.GetBoolValue("EmuCore/Speedhacks", "OrbisMTVUSpin", &spin);
    si.GetBoolValue("EmuCore/Speedhacks", "OrbisMTVUBatch", &batch);
    const int old_spin = g_orbis_mtvu_spin.exchange(spin ? 1 : 0, std::memory_order_relaxed);
    const int old_batch = g_orbis_mtvu_batch.exchange(batch ? 1 : 0, std::memory_order_relaxed);
    if (old_spin != (spin ? 1 : 0) || old_batch != (batch ? 1 : 0))
      printf("[boot] MTVU: VU thread spin %s, kick batching %s (EmuCore/Speedhacks/OrbisMTVUSpin, OrbisMTVUBatch)\n",
        spin ? "on" : "off", batch ? "on" : "off");
    // vk-285-90: EmuCore/Speedhacks/OrbisMTVURingKB (256..16384, default 16384 = the whole buffer): the
    // EE-to-VU ring's length, taken at its next wrap (pcsx2/MTVU.cpp).
    extern std::atomic<u32> g_orbis_mtvu_ring_kb;
    int ring_kb = 16384;
    si.GetIntValue("EmuCore/Speedhacks", "OrbisMTVURingKB", &ring_kb);
    const u32 ring = static_cast<u32>(std::clamp(ring_kb, 256, 16384));
    if (g_orbis_mtvu_ring_kb.exchange(ring, std::memory_order_relaxed) != ring)
      printf("[boot] MTVU ring %u KB (EmuCore/Speedhacks/OrbisMTVURingKB)\n", ring);
  }

  bool fast = false;
  si.GetBoolValue("EmuCore/CPU/Recompiler", "OrbisVUFastMinMax", &fast);
  const int prev = g_orbis_vu_fast_minmax.exchange(fast ? 1 : 0, std::memory_order_relaxed);
  if (prev != (fast ? 1 : 0))
  {
    printf("[boot] fast VU MIN/MAX %s (EmuCore/CPU/Recompiler/OrbisVUFastMinMax)\n", fast ? "on" : "off");
    return true;
  }
  return false;
}

// vk-285-113: PS5SX2/Overlay, PS5SX2/FpsGraph and PS5SX2/Rumble from gs.ini and the game's file, live (the settings
// page's Overlay and Controller groups). Overlay: 0 no box, 1 FPS, 2 FPS and the EE/GS/VU loads; unset, or anything
// else: live.ini's fps= and perf= decide, as before. GSRenderer.cpp draws the box and the graph; the pad thread sends
// the rumble.
extern std::atomic<int> g_orbis_overlay_mode;
extern std::atomic<int> g_orbis_fps_graph;
extern std::atomic<int> g_orbis_ra_challenge; // 2026-10-08: PS5SX2/RAChallengeIcons (GSRenderer.cpp OrbisDrawChallengeIcons)
// 2026-10-08 (AI-assisted): the overlay picture (GSRenderer.cpp OrbisDrawBezel): PS5SX2/Bezel and PS5SX2/BezelDir, live.
extern std::atomic<int> g_orbis_bezel;
extern std::atomic<u32> g_orbis_bezel_gen;
static std::mutex g_orbis_bezel_mutex;
static std::string g_orbis_bezel_dir;
std::string OrbisBezelDirectory()
{
  std::lock_guard<std::mutex> lock(g_orbis_bezel_mutex);
  return g_orbis_bezel_dir;
}
static void orbis_set_bezel(bool on, const std::string& dir)
{
  {
    std::lock_guard<std::mutex> lock(g_orbis_bezel_mutex);
    if (on == (g_orbis_bezel.load(std::memory_order_relaxed) != 0) && dir == g_orbis_bezel_dir)
      return;
    g_orbis_bezel_dir = dir;
    g_orbis_bezel.store(on ? 1 : 0, std::memory_order_relaxed);
  }
  g_orbis_bezel_gen.fetch_add(1, std::memory_order_release);
  printf("[boot] overlay picture %s (PS5SX2/Bezel), from %s\n", on ? "on" : "off",
    dir.empty() ? "/data/PCSX2/overlays" : (dir + ", then /data/PCSX2/overlays (PS5SX2/BezelDir)").c_str());
  fflush(stdout);
}

// vk-285-113: a game's texture pack outside /data/PCSX2/textures: a USB drive's PS5SX2/textures, PCSX2/textures or
// textures folder (orbis-shims/OrbisTextureRoots.h; GSTextureReplacements.cpp asks when a game starts).
// 2026-10-16 (AI-assisted; swordpdf: the texture replacement folder should be the one the player sets, "the default should be the
// default we have now"): gs.ini's PS5SX2/TexturesDir, read once at start (the folders code below, before the GS thread runs), is now
// the textures folder itself when it is an absolute path: PCSX2 (EmuFolders::Textures), the HD pack installer (fe.textures_dir) and
// this lookup use that folder only, no drive. Unset: the old order, as before.
static std::string g_orbis_textures_root;
static bool g_orbis_textures_only = false;
std::string OrbisTexturesGameDir(const std::string& serial, std::string& how)
{
  if (g_orbis_textures_only)
    return OrbisTextures::FindGameDirOnly(g_orbis_textures_root, serial, &how);
  return OrbisTextures::FindGameDir(OrbisTextures::UsbRoots("/mnt"), std::string(), serial, &how);
}

static void orbis_ps5opts_from(const SettingsInterface& si)
{
  s32 overlay = -1;
  if (!si.GetIntValue("PS5SX2", "Overlay", &overlay) || overlay < 0 || overlay > 2)
    overlay = -1;
  bool graph = false, rumble = true, challenge = true;
  si.GetBoolValue("PS5SX2", "FpsGraph", &graph);
  si.GetBoolValue("PS5SX2", "Rumble", &rumble);
  si.GetBoolValue("PS5SX2", "RAChallengeIcons", &challenge); // 2026-10-08 (AI-assisted): the RetroAchievements challenge icons
  {
    // GitHub #75 (2.41, AI-assisted): PS5SX2/CrtFlat, the CRT display filter's tube flat (no bezel, no curve) instead of curved.
    // GSDeviceVK::PresentRect hands it to present.glsl as u_orbis_flat; live, like the filter itself.
    extern float g_orbis_present_param[4];
    bool flat = false;
    si.GetBoolValue("PS5SX2", "CrtFlat", &flat);
    g_orbis_present_param[2] = flat ? 1.0f : 0.0f;
  }
  {
    bool bezel = false; // 2026-10-08 (AI-assisted): the overlay picture
    std::string bezel_dir;
    si.GetBoolValue("PS5SX2", "Bezel", &bezel);
    si.GetStringValue("PS5SX2", "BezelDir", &bezel_dir);
    orbis_set_bezel(bezel, bezel_dir);
  }
  if (g_orbis_ra_challenge.exchange(challenge ? 1 : 0, std::memory_order_relaxed) != (challenge ? 1 : 0))
  {
    printf("[boot] RetroAchievements challenge icons %s (PS5SX2/RAChallengeIcons)\n", challenge ? "on" : "off");
    fflush(stdout);
  }
  const int old_overlay = g_orbis_overlay_mode.exchange(overlay, std::memory_order_relaxed);
  const int old_graph = g_orbis_fps_graph.exchange(graph ? 1 : 0, std::memory_order_relaxed);
  const int old_rumble = g_orbis_rumble_on.exchange(rumble ? 1 : 0, std::memory_order_relaxed);
  int rumble_pct = 100;
  {
    std::string v;
    if (si.GetStringValue("PS5SX2", "RumbleStrength", &v))
    {
      char *end = nullptr;
      const double k = std::strtod(v.c_str(), &end);
      if (end != v.c_str() && k >= 0.1 && k <= 3.0)
        rumble_pct = static_cast<int>(k * 100.0 + 0.5);
    }
  }
  const int old_rumble_pct = g_orbis_rumble_pct.exchange(rumble_pct, std::memory_order_relaxed);
  {
    const int fast = si.GetIntValue("PS5SX2", "FastSpeed", 0);
    g_orbis_fast_speed.store(fast >= 2 && fast <= 8 ? fast : 0, std::memory_order_relaxed);
  }
  // 2026-10-16: PS5SX2/TexturesDir is no longer read here (live, per game): it is the textures folder, read once at start.
  // vk-285-113: the USB keyboard and mouse as the PS2 controller (orbis-shims/ProsperoKbdMouse.cpp): PS5SX2/KeyboardMouse
  // 0 Auto, 1 Controller only, 2 USB devices only, 3 Off; MouseAim 0 nothing, 1 right stick, 2 left stick; MouseSpeed 1..4;
  // MouseButtons 0 R1 and L1, 1 R2 and L2.
  OrbisKbdMouseConfigure(si.GetIntValue("PS5SX2", "KeyboardMouse", 0), si.GetIntValue("PS5SX2", "MouseAim", 1),
    si.GetIntValue("PS5SX2", "MouseSpeed", 2), si.GetIntValue("PS5SX2", "MouseButtons", 0));
  // vk-285-116 (AI-assisted): the remapping and (vk-285-117) the save and load combos (the Controls tab).
  {
    const orbis_padmap::Config map = orbis_padmap::FromSettings([&](const char* key, std::string& value) {
      return si.GetStringValue("PS5SX2", key, &value);
    });
    bool changed = false;
    {
      std::lock_guard<std::mutex> lock(g_orbis_padmap_mutex);
      if (map != g_orbis_padmap)
      {
        g_orbis_padmap = map;
        changed = true;
      }
    }
    if (changed)
    {
      g_orbis_padmap_version.fetch_add(1, std::memory_order_release);
      printf("[boot] controls: %s (PS5SX2/Button*, SwapSticks, InvertLeft, InvertRight, LeftStickDpad, DeadzoneLeft, DeadzoneRight, SaveButton*, LoadButton*, StateHold)\n",
        orbis_padmap::Describe(map).c_str());
      fflush(stdout);
    }
  }
  // (AI-assisted) the Buzz! buzzers' buttons (the Controls tab's Buzz! buzzers group), live like the remapping.
  {
    const orbis_buzzmap::Config map = orbis_buzzmap::FromSettings([&](const char* key, std::string& value) {
      return si.GetStringValue("PS5SX2", key, &value);
    });
    bool changed = false;
    {
      std::lock_guard<std::mutex> lock(g_orbis_buzzmap_mutex);
      if (map != g_orbis_buzzmap)
      {
        g_orbis_buzzmap = map;
        changed = true;
      }
    }
    if (changed)
    {
      g_orbis_buzzmap_version.fetch_add(1, std::memory_order_release);
      printf("[boot] buzzers: %s (PS5SX2/BuzzRed..BuzzYellow)\n", orbis_buzzmap::Describe(map).c_str());
      fflush(stdout);
    }
  }
  if (old_overlay != overlay || old_graph != (graph ? 1 : 0) || old_rumble != (rumble ? 1 : 0) || old_rumble_pct != rumble_pct)
  {
    printf("[boot] on-screen box %s, FPS graph %s, rumble %s at %d%% (PS5SX2/Overlay, FpsGraph, Rumble, RumbleStrength)\n",
      overlay < 0 ? "as live.ini says" : overlay == 0 ? "off" : overlay == 1 ? "FPS" : "FPS and loads", graph ? "on" : "off",
      rumble ? "on" : "off", rumble_pct);
    fflush(stdout);
  }
}

// vk-285-113: PS5SX2/KeyboardMouse 1 (Controller only) and 3 (Off) take the PS2's USB keyboard and mouse off the ports
// (0 Auto and 2 USB devices only leave them where boot put them: USB1 hidkbd, USB2 hidmouse, unless the game's own file
// says otherwise). Applied to the base settings at boot and to every live reload, so the setting plugs them in and out of
// a running game.
static void orbis_usb_kbm_for_mode(SettingsInterface& si)
{
  const int mode = si.GetIntValue("PS5SX2", "KeyboardMouse", 0);
  if (mode != 1 && mode != 3)
    return;
  std::string type;
  if (si.GetStringValue("USB1", "Type", &type) && type == "hidkbd")
    si.SetStringValue("USB1", "Type", "None");
  if (si.GetStringValue("USB2", "Type", &type) && type == "hidmouse")
    si.SetStringValue("USB2", "Type", "None");
}

// eerec-285: gs.ini re-read while running (GSRenderer.cpp OrbisLiveTune sees the change, StubHost's
// PumpMessagesOnCPUThread calls this at vsync on the CPU thread).
static MemorySettingsInterface s_base_pre_gsini; // the base layer as it was before boot applied gs.ini
extern std::atomic<int> g_orbis_live_reapply;
void OrbisOSDLabel(const char* text);

// vk-285-115 (AI-assisted): MTVU as the running game will have it: the game database's mtvu speed hack wins over the
// settings while game fixes are on (VMManager::ApplyGameFixes). Comparing the settings' value alone made every live
// change in such a game (PCSX2's 67 "mtvu: 0" entries, and now PS5SX2's own for Contra, GT3 PAL and Castlevania) read
// as an MTVU switch: "nothing applied ... a relaunch applies them".
static bool orbis_mtvu_after_gamedb(bool from_settings)
{
  if (!EmuConfig.EnableGameFixes)
    return from_settings;
  const GameDatabaseSchema::GameEntry* game = GameDatabase::findGame(VMManager::GetDiscSerial());
  if (game)
  {
    for (const auto& hack : game->speedHacks)
    {
      if (hack.first == SpeedHack::MTVU)
        return hack.second != 0;
    }
  }
  return from_settings;
}

#ifdef ORBIS_VULKAN
// 2026-10-08 (AI-assisted): frame generation's latency hold (see the boot's "frame generation" block): the game runs 0.08% slow so that
// two presents a frame at 120 Hz never fill the swapchain's queue. Applied to the settings layer at the boot and at each live reload
// (which rebuilds the layer from the files).
extern bool g_orbis_fg_wanted;
extern bool g_orbis_game_120hz; // 2.62: GSDeviceVK.cpp; PS5SX2/Game120Hz, read with frame generation before the GS opens
static bool orbis_gs_ini_bool(const char* key, bool def); // 2.62: the leave path reads PS5SX2/Shelf120Hz (defined with the folders)
// 2026-11-14 (AI-assisted): PS5SX2/FrameGenMethod (GSDeviceVK.cpp): "PS5SX2" (the default) or "Lossless" (Lossless Scaling's frame
// generation, from the player's own /data/PCSX2/lossless/Lossless.dll). Read with PS5SX2/FrameGeneration, before the GS opens: the
// device is made with what the method needs.
extern int g_orbis_fg_method;
static int orbis_fg_method_from(MemorySettingsInterface& si)
{
  std::string v;
  si.GetStringValue("PS5SX2", "FrameGenMethod", &v);
  return v == "Lossless" ? 1 : 0;
}
static void orbis_fg_hold(MemorySettingsInterface& si)
{
  if (!g_orbis_fg_wanted)
    return;
  const float scalar = si.GetFloatValue("Framerate", "NominalScalar", 1.0f);
  si.SetFloatValue("Framerate", "NominalScalar", scalar * 0.9992f);
}
#endif

void orbis_reload_gs_ini_cpu();
// vk-285-118 (AI-assisted): GPU readbacks to Don't wait for the rest of the game, asked for by GSRenderer.cpp's
// OrbisReadbackAutoSecond (older firmware's readback stall). Not when gs.ini or the game's file sets HWDownloadMode: that
// choice stays. Put under gs.ini in the base layer, so a live reload keeps it and a later HWDownloadMode in those files
// still wins.
extern std::atomic<int> g_orbis_rb_auto_kind; // vk-285-119 (GSRenderer.cpp): 1 each wait 10 ms+, 2 many short waits
void OrbisReadbackAutoCpu()
{
  const bool many = g_orbis_rb_auto_kind.load(std::memory_order_relaxed) == 2;
  MemorySettingsInterface peek;
  orbis_apply_gs_ini(peek, true);
  if (peek.ContainsValue("EmuCore/GS", "HWDownloadMode"))
  {
    printf("[readbacks] not switched: HWDownloadMode=%d is set in gs.ini or the game's file\n",
      peek.GetIntValue("EmuCore/GS", "HWDownloadMode", 0));
    orbis_eventf(many ? "readbacks: they take 300 ms a second or more and the game is slow, but HWDownloadMode is set in "
                        "gs.ini or the game's file: left as it is" :
                        "readbacks: each one takes 10 ms or more and the game is slow, but HWDownloadMode is set in gs.ini or the "
                        "game's file: left as it is");
    fflush(stdout);
    return;
  }
  s_base_pre_gsini.SetIntValue("EmuCore/GS", "HWDownloadMode", static_cast<int>(GSHardwareDownloadMode::Unsynchronized));
  orbis_reload_gs_ini_cpu();
  OrbisOSDLabel("READBACKS: DON'T WAIT (AUTO)");
  orbis_eventf(many ? "readbacks: waiting for them took 300 ms a second or more and slowed the game, so GPU readbacks are on "
                      "Don't wait (auto) for this game; set GPU readbacks to Accurate to keep them, or add the flag noautoreadback" :
                      "readbacks: each one took 10 ms or more and slowed the game, so GPU readbacks are on Don't wait (auto) "
                      "for this game; set GPU readbacks to Accurate to keep them, or add the flag noautoreadback");
  printf("[readbacks] GPU readbacks set to Don't wait (HWDownloadMode 3) for this game\n");
  fflush(stdout);
}

void orbis_reload_gs_ini_cpu()
{
  MemorySettingsInterface trial = s_base_pre_gsini;
  orbis_apply_gs_ini(trial);
#ifdef ORBIS_VULKAN
  orbis_fg_hold(trial); // 2026-10-08
#endif
  orbis_usb_kbm_for_mode(trial); // vk-285-113
  Pcsx2Config next;
  {
    SettingsLoadWrapper slw(trial);
    next.LoadSave(slw);
  }
  bool kept = false;
  if (next.GS.Renderer != EmuConfig.GS.Renderer || !next.GS.RestartOptionsAreEqual(EmuConfig.GS) ||
      orbis_mtvu_after_gamedb(next.Speedhacks.vuThread) != EmuConfig.Speedhacks.vuThread)
  {
    // vk-285-50: the settings page can change a relaunch-only option (MTVU, the renderer, a GS
    // device option) together with live ones. Those keep their running values and the rest
    // applies now; 285..49 refused the whole change, so a pending MTVU switch blocked every other
    // live change to the game until the next launch.
    static const char* const restart_keys[][2] = {
      {"EmuCore/GS", "Renderer"}, {"EmuCore/GS", "Adapter"}, {"EmuCore/GS", "UseDebugDevice"},
      {"EmuCore/GS", "UseBlitSwapChain"}, {"EmuCore/GS", "DisableShaderCache"},
      {"EmuCore/GS", "DisableFramebufferFetch"}, {"EmuCore/GS", "DisableVertexShaderExpand"},
      {"EmuCore/GS", "OverrideTextureBarriers"}, {"EmuCore/GS", "DepthFeedbackMode"}, {"EmuCore/GS", "HWAA1"},
      {"EmuCore/GS", "ExclusiveFullscreenControl"}, {"EmuCore/Speedhacks", "vuThread"}};
    for (const auto& k : restart_keys)
    {
      std::string v;
      if (s_base_si.GetStringValue(k[0], k[1], &v))
        trial.SetStringValue(k[0], k[1], v.c_str());
      else
        trial.DeleteValue(k[0], k[1]);
    }
    next = Pcsx2Config();
    {
      SettingsLoadWrapper slw(trial);
      next.LoadSave(slw);
    }
    if (next.GS.Renderer != EmuConfig.GS.Renderer || !next.GS.RestartOptionsAreEqual(EmuConfig.GS) ||
        orbis_mtvu_after_gamedb(next.Speedhacks.vuThread) != EmuConfig.Speedhacks.vuThread)
    {
      printf("[gsini] not applied: the renderer, a GS device option or MTVU changed - those need a relaunch\n");
      fflush(stdout);
      orbis_eventf("live apply: nothing applied, the renderer, a GS device option or MTVU changed (a relaunch applies them)");
      OrbisOSDLabel("GS.INI: RELAUNCH");
      return;
    }
    printf("[gsini] the renderer, GS device options and MTVU keep their running values until the next launch\n");
    kept = true;
  }
#ifdef ORBIS_VULKAN
  // 2026-10-10: frame generation is read once, before the GS opens (the boot's "frame generation" block; the 120 Hz mode is
  // picked with the swapchain), so a change to PS5SX2/FrameGeneration waits for the next launch: say so rather than "applied"
  // (a GoW II tester turned it off mid-game and frames went on being generated for the rest of the session).
  if ((trial.GetBoolValue("PS5SX2", "FrameGeneration", false) && !g_sw_renderer) != g_orbis_fg_wanted)
  {
    printf("[gsini] frame generation stays %s until the next launch\n", g_orbis_fg_wanted ? "on" : "off");
    kept = true;
  }
  if (trial.GetBoolValue("PS5SX2", "Game120Hz", true) != g_orbis_game_120hz) // 2.62: the display's mode is picked with the swapchain too
  {
    printf("[gsini] 120 Hz in games stays %s until the next launch\n", g_orbis_game_120hz ? "on" : "off");
    kept = true;
  }
  if (orbis_fg_method_from(trial) != g_orbis_fg_method) // 2026-11-14: the same for its method
  {
    printf("[gsini] the frame generation method stays %s until the next launch\n", g_orbis_fg_method == 1 ? "Lossless Scaling" : "PS5SX2's own");
    kept = true;
  }
#endif
  {
    std::unique_lock<std::mutex> lock = Host::GetSettingsLock();
    s_base_si = trial;
  }
  const bool vu_codegen_changed = orbis_vu1_speed_from(trial); // vk-285-75, vk-285-76
  orbis_ps5opts_from(trial); // vk-285-113
  VMManager::ApplySettings();
  if (vu_codegen_changed)
  {
    // vk-285-76: recompile the VU programs with the new MAX/MINI code (we are on the CPU thread at vsync;
    // recMicroVU1::Reset waits for the VU thread first).
    CpuVU0->Reset();
    CpuVU1->Reset();
    printf("[gsini] VU recompilers reset (fast VU MIN/MAX %s)\n", g_orbis_vu_fast_minmax.load() ? "on" : "off");
  }
  // vk-285-34: a changed patch list (Patches/Enable) or a new pnach applies live too; PCSX2 only
  // re-reads them on its own when one of the patch switches changes.
  VMManager::ReloadPatches(true, true, false, true);
  g_orbis_live_reapply.store(1, std::memory_order_release);
  {
    extern std::atomic<int> g_orbis_mtvu_spin;
    extern std::atomic<int> g_orbis_mtvu_batch;
    extern std::atomic<u32> g_orbis_mtvu_ring_kb;
    printf("[gsini] applied: EECycleRate=%d FrameratePAL=%.2f extrathreads=%d TVShader=%d vuThread=%d vu1Instant=%d vu1Speed=%u mtvuSpin=%d mtvuBatch=%d mtvuRingKB=%u\n",
      (int)EmuConfig.Speedhacks.EECycleRate, (double)EmuConfig.GS.FrameratePAL, (int)EmuConfig.GS.SWExtraThreads,
      (int)EmuConfig.GS.TVShader, (int)EmuConfig.Speedhacks.vuThread, (int)EmuConfig.Speedhacks.vu1Instant,
      g_orbis_vu1_speed.load(std::memory_order_relaxed), g_orbis_mtvu_spin.load(std::memory_order_relaxed),
      g_orbis_mtvu_batch.load(std::memory_order_relaxed), g_orbis_mtvu_ring_kb.load(std::memory_order_relaxed)); // vk-285-84/90
  }
  fflush(stdout);
  orbis_eventf(kept ? "live apply: applied in the running game; MTVU, frame generation and the other relaunch-only options wait for the next launch" :
                      "live apply: applied in the running game");
  OrbisOSDLabel(kept ? "APPLIED (SOME AT NEXT LAUNCH)" : "GS.INI APPLIED");
}

typedef struct notify_request
{
  char useless1[45];
  char message[3075];
} notify_request_t;

extern "C" int sceKernelSendNotificationRequest(int, notify_request_t*, size_t, int);
extern "C" int sceKernelConfiguredFlexibleMemorySize(unsigned long long* size);
extern "C" int sceKernelAvailableFlexibleMemorySize(unsigned long long* size);
extern "C" int sceKernelAvailableDirectMemorySize(unsigned long long start, unsigned long long end,
                                                  unsigned long long alignment, long long* phys,
                                                  unsigned long long* size);
extern "C" void* mmap(void*, unsigned long, int, int, int, long);
extern "C" int munmap(void*, unsigned long);

static void sys_notify(const char* msg)
{
  notify_request_t req;
  memset(&req, 0, sizeof(req));
  strncpy(req.message, msg, sizeof(req.message) - 1);
  sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

#ifndef ORBIS_BUILD_TAG
#ifndef ORBIS_BUILD_TAG
#define ORBIS_BUILD_TAG "eerec-285-live"
#endif
#endif

// Test build 1 (vk-285-55): link-vk.sh's ORBIS_TEST_BUILD=N makes testing build N. It says so on
// the shelf and over the game (the TESTING watermark), in the logs and on the settings page, which
// also offers the logs as one file for the testers' Discord. 0: a normal build.
#ifndef ORBIS_TEST_BUILD
#define ORBIS_TEST_BUILD 0
#endif
extern "C" int g_orbis_test_build = ORBIS_TEST_BUILD;
// The in-game watermark (GSRenderer.cpp OrbisWatermark), made once the game is picked.
std::vector<uint32_t> g_orbis_watermark;
int g_orbis_watermark_w = 0, g_orbis_watermark_h = 0;

// "Test build 1 · vk-285-55", or the plain tag.
static std::string orbis_build_label()
{
  if (g_orbis_test_build <= 0)
    return ORBIS_BUILD_TAG;
  return "Test build " + std::to_string(g_orbis_test_build) + " \xC2\xB7 " ORBIS_BUILD_TAG;
}

// vk-285-105 (swordpdf): testing builds point at the testers' Discord, in smaller text under the build
// on the shelf and over the game. Empty in a normal build.
static std::string orbis_test_note()
{
  if (g_orbis_test_build <= 0)
    return std::string();
  return "Join: https://discord.gg/7gZxXt4PM";
}

// Test build 1: what the console is, for the logs. Only calls every app may make; the SoC id
// call gets a pointer too, so it works whichever of the two forms it has (the value comes back
// either as the result or through the pointer).
extern "C" {
int sceKernelGetProsperoSystemSwVersion(void* version);
unsigned long long sceKernelGetCpuFrequency(void);
int sceKernelGetMainSocId(unsigned int* id);
int sceKernelGetCpumode(void);
int sysctlbyname(const char* name, void* oldp, size_t* oldlenp, const void* newp, size_t newlen);
}

// vk-285-101: the CPU clocks, for the question whether the PS5 Pro's 3.85 GHz CPU mode is on for this app. The
// TSC measured against steady_clock over 50 ms, and this thread's core clock from a chain of dependent adds
// (OrbisCoreCyclesPerTsc, the best of 3): user-mode timing only. vk-285-100 also called five kernel mode getters
// (sceKernelIsNeoMode and others, with guessed signatures) here; one of them faulted at boot on the Pro, and the
// console panicked after tearing the app down. No kernel calls here. The EE and GS threads' cores are measured
// again in play ([cpuclk] every 5 s, OrbisEEDiag.cpp).
static void orbis_clock_survey()
{
  // 2.03: the 50 ms busy wait that measured the TSC was most of the 60 ms between elevation and the surveyed console on every start.
  // The kernel states the TSC rate (machdep.tsc_freq: 1596291202 Hz where it was measured as 1596.29 MHz); it is measured only when
  // the kernel does not say.
  double tsc_mhz = 0.0;
  {
    unsigned long long tsc = 0;
    size_t len = sizeof(tsc);
    if (sysctlbyname("machdep.tsc_freq", &tsc, &len, nullptr, 0) == 0 && tsc > 100000000ULL)
      tsc_mhz = static_cast<double>(tsc) / 1e6;
  }
  if (tsc_mhz <= 0.0)
  {
    const auto t0 = std::chrono::steady_clock::now();
    const unsigned long long c0 = __builtin_ia32_rdtsc();
    auto t1 = t0;
    while ((t1 = std::chrono::steady_clock::now()) - t0 < std::chrono::milliseconds(50))
    {
    }
    const unsigned long long c1 = __builtin_ia32_rdtsc();
    const double sec = std::chrono::duration<double>(t1 - t0).count();
    tsc_mhz = sec > 0.0 ? static_cast<double>(c1 - c0) / sec / 1e6 : 0.0;
  }
  double ratio = 0.0;
  for (int i = 0; i < 3; i++)
    ratio = std::max(ratio, OrbisCoreCyclesPerTsc());
  printf("[cpuclk] boot: measured TSC %.2f MHz, main-thread core %.0f MHz (%.4f cycles/tick)\n", tsc_mhz,
    ratio * tsc_mhz, ratio);
}
static std::string s_console_info; // "firmware 11.40 · SoC ... · CPU ..." (one line)

// pr9n (AI-assisted): the product part of RetroAchievements' User-Agent (pcsx2/Host.cpp, PR #9 review item 10):
// "PS5SX2/vk-285-128-pr9n (PS5 11.40)". The firmware is the survey's (orbis_console_survey runs before any RA call).
std::string OrbisUserAgentProduct()
{
  std::string fw = "?";
  const size_t at = s_console_info.find("firmware ");
  if (at != std::string::npos)
  {
    fw = s_console_info.substr(at + 9);
    fw = fw.substr(0, fw.find(' '));
  }
  return std::string("PS5SX2/") + ORBIS_BUILD_TAG + " (PS5 " + fw + ")";
}

// 186: the console's firmware as sceKernelGetProsperoSystemSwVersion gives it, BCD (0x04030000 = 4.03; 0 unknown), for frame generation
// (GSDeviceVK.cpp: a GPU submission only starts at a vblank below 9.00).
unsigned g_orbis_fw_version = 0;

static std::string orbis_console_survey()
{
  std::string info;
  // The firmware: {size_t size = 0x28; char text[0x1C]; uint32 version}, as on the PS4. The buffer
  // is bigger than that in case the console's structure is.
  alignas(8) unsigned char sw[256] = {};
  *reinterpret_cast<unsigned long long*>(sw) = 0x28;
  const int sw_rc = sceKernelGetProsperoSystemSwVersion(sw);
  char fw_text[0x1D] = {};
  memcpy(fw_text, sw + 8, 0x1C);
  unsigned int fw_ver = 0;
  memcpy(&fw_ver, sw + 0x24, 4);
  if (sw_rc == 0)
    g_orbis_fw_version = fw_ver; // 186
  printf("[console] firmware: rc=%#x text=\"%s\" version=%#x\n", (unsigned)sw_rc, fw_text, fw_ver);
  char buf[160];
  if (sw_rc == 0 && fw_text[0])
  {
    // "11.40", from "11.400.001" or similar.
    std::string t = fw_text;
    const size_t dot = t.find('.');
    if (dot != std::string::npos && t.size() >= dot + 3)
      t = t.substr(0, dot + 3);
    while (t.size() > 1 && t[0] == '0' && t[1] != '.')
      t.erase(0, 1);
    info += "firmware " + t;
  }
  else
  {
    snprintf(buf, sizeof(buf), "firmware ? (rc %#x)", (unsigned)sw_rc);
    info += buf;
  }
  unsigned int soc_out = 0;
  const int soc_rc = sceKernelGetMainSocId(&soc_out);
  printf("[console] main SoC id: result=%#x out=%#x\n", (unsigned)soc_rc, soc_out);
  snprintf(buf, sizeof(buf), " \xC2\xB7 SoC %#x/%#x", (unsigned)soc_rc, soc_out);
  info += buf;
  const unsigned long long hz = sceKernelGetCpuFrequency();
  const int cpumode = sceKernelGetCpumode();
  printf("[console] CPU: %llu Hz, cpumode %d\n", hz, cpumode);
  orbis_clock_survey(); // vk-285-100
  if (hz != 0)
    snprintf(buf, sizeof(buf), " \xC2\xB7 CPU %.2f GHz, mode %d", static_cast<double>(hz) / 1e9, cpumode);
  else
  {
    // vk-285-72: some consoles answer 0 here (every 12.00 one in the test reports, and some at 8.40
    // and 10.01), which the header showed as "CPU 0.00 GHz". The kernel's own clock numbers go to
    // boot.log for comparison; the header leaves the clock out rather than show a wrong one.
    unsigned long long tsc = 0;
    size_t len = sizeof(tsc);
    const int tsc_rc = sysctlbyname("machdep.tsc_freq", &tsc, &len, nullptr, 0);
    int clockrate = 0;
    len = sizeof(clockrate);
    const int rate_rc = sysctlbyname("hw.clockrate", &clockrate, &len, nullptr, 0);
    printf("[console] CPU clock not reported; machdep.tsc_freq rc=%d %llu Hz, hw.clockrate rc=%d %d MHz\n", tsc_rc,
           tsc_rc == 0 ? tsc : 0ULL, rate_rc, rate_rc == 0 ? clockrate : 0);
    snprintf(buf, sizeof(buf), " \xC2\xB7 CPU mode %d", cpumode);
  }
  info += buf;
  {
    char model[128] = {};
    size_t len = sizeof(model) - 1;
    if (sysctlbyname("hw.model", model, &len, nullptr, 0) == 0 && model[0])
    {
      printf("[console] hw.model: %s\n", model);
      info += std::string(" (") + model + ")";
    }
    else
      printf("[console] hw.model: unavailable (errno %d)\n", errno);
    int sdk = 0;
    len = sizeof(sdk);
    if (sysctlbyname("kern.sdk_version", &sdk, &len, nullptr, 0) == 0)
      printf("[console] kern.sdk_version: %#x\n", (unsigned)sdk);
  }
  printf("[console] %s\n", info.c_str());
  fflush(stdout);
  return info;
}

// vk-285-48: at vsync on the CPU thread (StubHost.cpp, request 3): stop the VM. Execute returns at
// the next event test and main() takes it from there (orbis_back_to_menu).
extern "C" unsigned long sceKernelGetProcessTime(void); // libkernel: microseconds since the process started (declared again at main())

static long long orbis_steady_us()
{
  return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static long long orbis_wall_ms()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// 176: where the leave's clock starts: the press, else the first note of the leave, else now.
static long long orbis_leave_base_us()
{
  const long long press = g_orbis_leave_press_us.load(std::memory_order_relaxed);
  if (press)
    return press;
  const long long first = g_orbis_leave_first_us.load(std::memory_order_relaxed);
  return first ? first : orbis_steady_us();
}

// 2.41 (AI-assisted; loligerpoper, 2026-11-10: NFS Carbon's career save lost to L1+R1+Touch during an autosave): "back to the menu" waits
// while the game is still writing a memory card (a page write or erase in the last kSaveQuietFrames emulated frames), the game running
// meanwhile, up to kSaveWaitFrames; then it leaves anyway. Counted in emulated frames, so time spent in the in-game menu (the game paused)
// is not taken for a quiet card. The CPU thread's vsync hook (StubHost.cpp) calls OrbisBackToMenuCpu again each frame while
// OrbisLeaveWaitingForSave() is true. Flag noleavesavewait: leave at once, as before.
extern std::atomic<u32> g_orbis_mcd_last_write_frame; // MemoryCardFile.cpp
extern std::atomic<bool> g_orbis_mcd_any_write;
extern unsigned int g_FrameCount; // Counters.cpp
static constexpr unsigned kSaveQuietFrames = 90, kSaveWaitFrames = 720;
static std::atomic<bool> s_leave_waiting_for_save{false};
static unsigned s_leave_wait_from = 0;
bool OrbisLeaveWaitingForSave() { return s_leave_waiting_for_save.load(std::memory_order_relaxed); }
static bool orbis_card_being_written()
{
  if (!g_orbis_mcd_any_write.load(std::memory_order_relaxed))
    return false;
  return g_FrameCount - g_orbis_mcd_last_write_frame.load(std::memory_order_relaxed) < kSaveQuietFrames;
}

void OrbisBackToMenuCpu()
{
  if (!g_orbis_menu_request.load(std::memory_order_relaxed) && !orbis_flag("noleavesavewait"))
  {
    const bool writing = orbis_card_being_written();
    if (writing && !s_leave_waiting_for_save.load(std::memory_order_relaxed))
    {
      s_leave_wait_from = g_FrameCount;
      s_leave_waiting_for_save.store(true, std::memory_order_relaxed);
      printf("[menu] back to the menu: the game is writing its memory card (last write %u frame(s) ago): leaving once it stops\n",
        g_FrameCount - g_orbis_mcd_last_write_frame.load(std::memory_order_relaxed));
      fflush(stdout);
      orbis_eventf("back to the menu: waiting for the game's save");
      OrbisOSDLabel("SAVING - BACK TO MENU WHEN DONE");
      if (VMManager::GetState() == VMState::Paused)
        VMManager::SetPaused(false); // from the in-game menu: the game must run to finish its save
    }
    if (s_leave_waiting_for_save.load(std::memory_order_relaxed))
    {
      const unsigned waited = g_FrameCount - s_leave_wait_from;
      if (writing && waited < kSaveWaitFrames)
        return; // the next frame asks again
      s_leave_waiting_for_save.store(false, std::memory_order_relaxed);
      printf("[menu] back to the menu: %s after %u frame(s)\n", writing ? "the card is still being written: leaving anyway" : "the save is done", waited);
      fflush(stdout);
    }
  }
  if (g_orbis_menu_request.exchange(true))
    return;
  g_orbis_leave_press_us.store(orbis_steady_us(), std::memory_order_relaxed); // 176: first of all, before any line is written
  printf("[menu] back to the menu: stopping the VM\n");
  fflush(stdout);
  orbis_eventf("back to the menu");
  OrbisOSDLabel("BACK TO MENU");
  VMManager::SetState(VMState::Stopping);
}

// vk-285-109: the end of the process without the static destructors and exit handlers, which abort when
// PCSX2 is only half started (a failed start, or no game): the logs out first.
// vk-285-115 (AI-assisted): through the system, not _exit(). On the console a title's _exit() (and a return from
// main, exit()) ends in SIGSYS inside libkernel: 1.50 (vk-285-113), the first build with a SIGSYS handler, reported
// a crash for every start that found no game (1,537 of the 1,554 crash reports of 2026-09-28..10-01: "signal 12 at
// eboot+0x7ffc003ac", right after "[boot] no game to start: closing"); 112 died of the same signal without a line.
// sceSystemServiceLoadExec("exit") ends the app properly (RPCS3-PS5 does it: its klog shows sceApplicationExitSpawn3,
// "Kill for LoadExec", "Terminating pid"). It works asynchronously: wait for it, and _exit() only if it never comes.
[[noreturn]] void OrbisExitApp(int status)
{
  // 192: the console's keyboard and mouse closed first (see orbis_leave_kbm_closed)
  if (OrbisKbdMouseStop(1000) != 0)
    printf("[boot] exit %d: the keyboard and mouse were open: closed before the exit\n", status);
  OrbisPlayTunedWrite("exit"); // 2026-11-24: a PlayTuned recording build's counts (OrbisPlayTuned.h)
  orbis_output_default();
  orbis_log_drain();
  fflush(stdout);
  fflush(stderr);
  const int rc = sceSystemServiceLoadExec("exit", nullptr);
  printf("[boot] exit %d: sceSystemServiceLoadExec(\"exit\") returned 0x%08x; waiting for the system to close the app\n", status,
    (unsigned)rc);
  orbis_log_drain();
  fflush(stdout);
  if (rc == 0)
    for (int i = 0; i < 100; i++)
      usleep(100000);
  printf("[boot] exit %d: the system didn't close the app in 10 s; _exit()\n", status);
  orbis_log_drain();
  fflush(stdout);
  _exit(status);
}

[[noreturn]] static void orbis_exit_quietly(int status)
{
  OrbisExitApp(status);
}

// vk-285-144 (AI-assisted): the next start is a re-exec into the shelf, not the user opening the app: a PS2 disc still in the drive
// doesn't start its game again then (orbis-shims/ProsperoDiscDump.cpp reads and deletes this file).
static void orbis_mark_relaunch()
{
  if (FILE *f = fopen(OrbisLogPath("relaunch.txt").c_str(), "wb"))
  {
    fprintf(f, "%lld\n", static_cast<long long>(time(nullptr)));
    fclose(f);
  }
}

// 2.11 (AI-assisted; testers: "L1 + R1 + Touch gets you into XMB instead of the shelf"): a disc tile is a COPY of this app under another title
// ID (/data/homebrew/PPSA9923x, its disc-tile.txt naming the drive; orbis-shims and the disc payload make it). Started from its tile, this process
// is that title, and "back to the menu" re-executed PPSA99203's eboot from inside it: another title's file, which the system need not start for
// this one (the tester ended at the home screen), and when it did, the tile's marker started the disc again instead of the shelf.
// So a tile re-executes ITS OWN eboot (found by the marker file /app0 showed before the jailbreak), and leaves a note (logs/open-shelf.txt)
// that the next start, whatever the marker says, opens the shelf.
static std::string s_tile_marker_drive;      // main(): the first line of /app0/disc-tile.txt, read before the jailbreak ("" outside a tile)
static struct stat s_tile_marker_st = {};    // that file as /app0 showed it then
static bool s_tile_marker_seen = false;
// 2.12 (a game tile: a copy of this app whose /app0/game-tile.txt names ONE game to start with no shelf; the helper's tile6/gametile.c makes it, fe_gametile.h reads
// it): the marker read in main(), before the jailbreak. The helper also writes disc-tile.txt = "game" there, so every test above that asks "is this process a tile?"
// (s_tile_marker_seen && !s_tile_marker_drive.empty()) is true for it, and an app that knows nothing of game tiles reads "game" as a drive that does not exist and
// opens the shelf. s_tile_marker_drive stays "game" (it is compared with the disc markers); the game's path is kept apart.
static bool s_tile_is_game = false;          // /app0/game-tile.txt was there
static std::string s_tile_game_path;         // its first line ("(unreadable)" when there was none)
static std::string s_tile_game_id;           // tile=PPSA992nn
static struct stat s_tile_game_st = {};      // that file as /app0 showed it then
static bool s_game_tile_started = false;     // the game of this tile was chosen to start (no shelf)

// 2.11 (swordpdf on build 175: "framegen at 50fps doesn't seem to work"): how this process was started, for the frame generation lines
// ("[boot] frame generation", GSDeviceVK.cpp's "[fg] status"): the app's own tile, or a disc tile (a copy of the app under another title ID).
// Whether the console takes the 120 Hz output can depend on the title it started, and every console log of it so far was the app's own.
const char* OrbisLaunchPathText()
{
  static std::string text;
  if (text.empty())
    text = s_tile_marker_seen && !s_tile_marker_drive.empty() ? "disc tile " + s_tile_marker_drive : "main app";
  return text.c_str();
}

#ifdef ORBIS_VULKAN
static std::string orbis_own_game_tile_dir()
{
  fe::gametile::Marker m;
  m.path = s_tile_game_path;
  m.tile_id = s_tile_game_id;
  return fe::gametile::FindOwnTileDir("/data/homebrew", m, s_tile_game_st);
}
#endif
static std::string orbis_own_tile_dir()
{
  if (!s_tile_marker_seen || s_tile_marker_drive.empty() || s_tile_marker_drive == "reload")
    return {};
#ifdef ORBIS_VULKAN
  if (s_tile_is_game)
    return orbis_own_game_tile_dir(); // 2.12: the folder of the game tile (its game-tile.txt), never a disc tile's
#endif
  std::string by_content;
  int by_content_n = 0;
  for (int slot = 1; slot <= 8; slot++)
  {
    const std::string dir = "/data/homebrew/PPSA9923" + std::to_string(slot);
    const std::string marker = dir + "/disc-tile.txt";
    struct stat st = {};
    if (stat(marker.c_str(), &st) != 0)
      continue;
    // the same file seen through the tile's mount and from here: the same inode, size and time
    if (st.st_ino == s_tile_marker_st.st_ino && st.st_size == s_tile_marker_st.st_size && st.st_mtime == s_tile_marker_st.st_mtime)
      return dir;
    char line[128] = {};
    if (FILE* f = fopen(marker.c_str(), "r"))
    {
      if (fgets(line, sizeof(line), f))
      {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' '))
          line[--n] = '\0';
      }
      fclose(f);
    }
    if (s_tile_marker_drive == line)
    {
      by_content = dir;
      by_content_n++;
    }
  }
  return by_content_n == 1 ? by_content : std::string(); // not sure which tile this is: not guessed
}

// The eboot "back to the menu" starts again: this app's own.
// 186: named as the shell sees it, /app0/eboot.bin (orbis-shims/OrbisSelfExec.h: the /data/homebrew path is not in the sandbox the new process starts in,
// errno 2, and nothing came back). A disc tile's /app0 is the tile's own folder. Only a tile whose folder was not found still names PPSA99203's eboot.
static std::string orbis_menu_exec_path()
{
  const std::string tile = orbis_own_tile_dir();
  struct stat st = {};
  if (!tile.empty() && stat((tile + "/eboot.bin").c_str(), &st) == 0)
  {
    printf("[menu] this process is the disc tile %s (drive %s): its own eboot starts again (%s)\n", tile.c_str(), s_tile_marker_drive.c_str(),
      orbis_self_exec::kOwnEbootPath);
    return orbis_self_exec::kOwnEbootPath;
  }
  if (s_tile_marker_seen && !s_tile_marker_drive.empty())
  {
    printf("[menu] this process is a disc tile (drive %s) but its folder under /data/homebrew wasn't found: PPSA99203's eboot is used\n",
      s_tile_marker_drive.c_str());
    return "/data/homebrew/PPSA99203/eboot.bin";
  }
  return orbis_self_exec::kOwnEbootPath;
}

// The note for the next start: the shelf opens, though the tile's marker (or the bootdisc flag) would start the disc again.
// 176: "<time> <wall clock ms now> <wall clock ms of the press>" (orbis-shims/OrbisLeavePlan.h ShelfMark): the start that follows tells how long ago both were.
// fix180: and the title the leave starts (orbis_leave::TargetOf), so that only that title's start takes it (orbis_take_open_shelf_mark): a tile pressed after
// a leave of the main app (whose own exec may not bring it back) starts its game instead of the shelf.
static void orbis_mark_open_shelf(const char* target)
{
  if (FILE* f = fopen(OrbisLogPath("open-shelf.txt").c_str(), "wb"))
  {
    const long long now_ms = orbis_wall_ms();
    fprintf(f, "%lld %lld %lld %s\n", static_cast<long long>(time(nullptr)), now_ms, now_ms - (orbis_steady_us() - orbis_leave_base_us()) / 1000,
      target && target[0] ? target : orbis_leave::kMainTitle);
    fclose(f);
  }
}

// The note this start took (zeros when it took none or it was an older file without the times), for orbis_leave_press_age_ms().
static orbis_leave::ShelfMark s_leave_mark;

// fix180: this process's title for the note (orbis_leave::NoteIsFor): PPSA99203 for the main app, the tile's folder name for a disc or game tile ("" when
// its folder was not found; a game tile then goes by the tile= line of its marker). Asked after the jailbreak (orbis_own_tile_dir looks in /data/homebrew).
static bool orbis_is_tile_start()
{
  return s_tile_marker_seen && !s_tile_marker_drive.empty() && s_tile_marker_drive != "reload";
}
static std::string orbis_own_title()
{
  if (!orbis_is_tile_start())
    return orbis_leave::kMainTitle;
  const std::string tile = orbis_own_tile_dir();
  if (!tile.empty())
    return tile.substr(tile.find_last_of('/') + 1);
  return s_tile_is_game ? s_tile_game_id : std::string();
}

// Read and removed by the start that follows; true when it was left in the last three minutes. `out` (main() only) gets the note's numbers.
// fix180: with `for_this_start` (main() only), true only when the note is also addressed to this process (orbis_leave::NoteIsFor); a fresh note for another
// title is said in boot.log and removed all the same (the leave it was written for is over: this start is the user's).
static bool orbis_take_open_shelf_mark(orbis_leave::ShelfMark* out = nullptr, bool for_this_start = false)
{
  const std::string path = OrbisLogPath("open-shelf.txt");
  bool fresh = false;
  if (FILE* f = fopen(path.c_str(), "rb"))
  {
    char text[128] = {};
    const size_t got = fread(text, 1, sizeof(text) - 1, f);
    text[got] = '\0';
    orbis_leave::ShelfMark mark;
    if (orbis_leave::ParseShelfMark(text, mark))
    {
      fresh = mark.sec > 0 && time(nullptr) - mark.sec >= 0 && time(nullptr) - mark.sec < 180;
      if (fresh && for_this_start)
      {
        const std::string own = orbis_own_title();
        if (!orbis_leave::NoteIsFor(mark, own.c_str(), orbis_is_tile_start()))
        {
          printf("[boot] a \"back to the menu\" note of %lld s ago is for %s, not for this start (%s): not taken, %s\n",
            static_cast<long long>(time(nullptr) - mark.sec), mark.target[0] ? mark.target : "the main app (a note without a title)",
            own.empty() ? "a tile whose folder was not found" : own.c_str(),
            s_tile_is_game ? "the game tile starts its game" : orbis_is_tile_start() ? "the disc tile starts its disc" : "the start goes on as usual");
          fflush(stdout);
          fresh = false;
        }
      }
      if (fresh && out)
        *out = mark;
    }
    fclose(f);
    unlink(path.c_str());
  }
  return fresh;
}

// 2.41 (AI-assisted; the owner: "returning from game to shelf took its sweet time once"): whether this start follows "back to the menu" (a
// fresh note), read without removing it (orbis_take_open_shelf_mark takes it after the jailbreak). Seconds since the note, or -1.
static long long orbis_peek_open_shelf_mark_age()
{
  if (FILE* f = fopen(OrbisLogPath("open-shelf.txt").c_str(), "rb"))
  {
    char text[128] = {};
    const size_t got = fread(text, 1, sizeof(text) - 1, f);
    text[got] = '\0';
    fclose(f);
    orbis_leave::ShelfMark mark;
    if (orbis_leave::ParseShelfMark(text, mark) && mark.sec > 0)
    {
      const long long age = static_cast<long long>(time(nullptr) - mark.sec);
      if (age >= 0 && age < 180)
        return age;
    }
  }
  return -1;
}

// 176: ms since "back to the menu" was pressed, in the process that was started by it (the shelf says so with its first frame); -1 for any other start, and
// for a note without the press time.
long long orbis_leave_press_age_ms()
{
  if (s_leave_mark.press_ms <= 0)
    return -1;
  const long long age = orbis_wall_ms() - s_leave_mark.press_ms;
  return age >= 0 ? age : -1;
}

// One re-exec. It does not come back when it works; this returns when it did not take (LoadExec's error, or 10 s with the process still here).
// 2.11: returns LoadExec's code: 0 = accepted (the kill is under way, the process merely outlived the wait), else refused at once.
static int orbis_exec_for_menu(const std::string& path)
{
  const int rc = sceSystemServiceLoadExec(path.c_str(), nullptr);
  if (rc == 0)
    for (int i = 0; i < 100; i++)
      usleep(100000);
  printf("[menu] LoadExec(%s) returned %x%s\n", path.c_str(), (unsigned)rc, rc == 0 ? " and the process is still here" : "");
  fflush(stdout);
  return rc;
}

// 2.11 (AI-assisted; testers: "L1 + R1 + Touch sometimes crashes the console, it should always return you to the shelf"): "back to the menu" was one
// LoadExec of the app's own eboot, the least certain thing the app does (the cause of the crashes is NOT proven: no log has a crash with a [menu] line).
// Now the app closes the way the Reload tile and every game-less start do (LoadExec("exit"), known to be harmless here) while a payload started
// before it through the ELF loader (relaunch/relaunch.c, ProsperoRelaunch.cpp) starts the main app again once the system has closed this one. The
// shelf opens through the notes below (open-shelf.txt, relaunch.txt). orbis-shims/OrbisLeavePlan.h chooses the way; flag files: menuexec = the old
// exec exactly, menuclose = the close only, leavelog = logs/leave.txt is also synced to disk by a thread (test builds), nowatcher = see the eboot watcher.
struct OrbisLeaveFlags
{
  bool menuexec;
  bool menuclose;
  bool menufast;    // 176: the main app leaves by the old exec (instant); a disc tile ignores it
  bool menurelaunch; // 176: the main app leaves by the relaunch payload, whatever orbis_leave::kMainAppExecByDefault says
  int settle_ms;    // 176: the flag menusettle (its content in ms; the payload's wait after the shell has forgotten the closing title)
};

static OrbisLeaveFlags orbis_leave_flags()
{
  OrbisLeaveFlags fl;
  fl.menuexec = orbis_flag("menuexec");
  fl.menuclose = orbis_flag("menuclose");
  fl.menufast = orbis_flag("menufast");
  fl.menurelaunch = orbis_flag("menurelaunch");
  std::string settle_text;
  const bool has_settle = orbis_flag("menusettle") && OrbisCachedRead(OrbisFlagPath("menusettle").c_str(), settle_text);
  fl.settle_ms = orbis_leave::SettleMs(has_settle ? settle_text.c_str() : nullptr);
  return fl;
}

// 176: what orbis_leave::Decide and WantRelay are asked, from the flags and how this process was started (relay_started and tile_dir_found are the caller's).
static orbis_leave::In orbis_leave_inputs(const OrbisLeaveFlags& fl)
{
  orbis_leave::In in = {};
  in.flag_menuexec = fl.menuexec;
  in.flag_menuclose = fl.menuclose;
  in.flag_menufast = fl.menufast;
  in.flag_menurelaunch = fl.menurelaunch;
  in.is_tile = s_tile_marker_seen && !s_tile_marker_drive.empty();
  return in;
}

// A breadcrumb for the way out (logs/leave.txt): how far a leave came, for a console that ends at the home screen or freezes. Plain appends only: an
// fsync on the exit path can block on a busy /data (the texture-pack writer); with the flag leavelog a thread syncs the file (it may be stuck, harmlessly).
// 176: each line is "<epoch s>.<ms> +<ms since the press> age=<the process's age in ms> <what>"; a leave that was not pressed counts from its first note.
static void orbis_leave_note(const char* what)
{
  static int count = 0;
  long long none = 0;
  g_orbis_leave_first_us.compare_exchange_strong(none, orbis_steady_us(), std::memory_order_relaxed);
  const long ms = (long)((orbis_steady_us() - orbis_leave_base_us()) / 1000);
  const long long wall_ms = orbis_wall_ms();
  const std::string path = OrbisLogPath("leave.txt");
  struct stat st = {};
  const bool restart = count++ == 0 && stat(path.c_str(), &st) == 0 && st.st_size > 32768; // an old file grown long starts again
  if (FILE* f = fopen(path.c_str(), restart ? "w" : "a"))
  {
    fprintf(f, "%lld.%03d +%ldms age=%lums %s\n", wall_ms / 1000, static_cast<int>(wall_ms % 1000), ms, sceKernelGetProcessTime() / 1000UL, what);
    fclose(f);
  }
  if (OrbisFlag("leavelog"))
    std::thread([path] {
      const int fd = open(path.c_str(), O_RDONLY);
      if (fd >= 0)
      {
        fsync(fd);
        close(fd);
      }
    }).detach();
}

// 176: a note that says how long its step took ("<what> (<ms> ms)"), `since_us` being the steady clock at the step's start.
static void orbis_leave_note_ms(const char* what, long long since_us)
{
  char text[96];
  snprintf(text, sizeof(text), "%s (%lld ms)", what, (orbis_steady_us() - since_us) / 1000);
  orbis_leave_note(text);
}

// fix180: a guard payload is up for this leave (orbis_leave::WantGuard): called off when the process stays (the exec refused, back to the game).
static bool s_leave_guard_up = false;

// The relaunch payload, sent before the saves so its start overlaps them (at most 3 s; the picture is frozen anyway). True when it answered.
static bool orbis_leave_start_relay(const OrbisLeaveFlags& fl)
{
  const orbis_leave::In want = orbis_leave_inputs(fl);
  if (!orbis_leave::WantRelay(want))
  {
    // 176: the main app leaves by the exec of its own eboot (menufast) or a flag chooses the old way or the close: no payload
    if (orbis_leave::MainAppExec(want))
      printf("[menu] no relaunch payload: the main app leaves by the exec of its own eboot (%s)\n", fl.menufast ? "flag menufast" : "the default");
    // fix180: but a GUARD payload, which starts the main app if the exec brings nothing back (180: twice the home screen). It returns false all the
    // same: the way out stays the exec (orbis_leave::Decide is asked with relay_started = false).
    s_leave_guard_up = false;
    if (orbis_leave::WantGuard(want) && OrbisRelaunchBuilt())
    {
      std::string closing = orbis_leave::kMainTitle;
      const std::string tile = orbis_own_tile_dir();
      if (!tile.empty())
        closing = tile.substr(tile.find_last_of('/') + 1);
      else if (s_tile_marker_seen && !s_tile_marker_drive.empty())
        closing.clear();
      OrbisRelaunchTiming timing;
      timing.settle_ms = fl.settle_ms;
      timing.guard_ms = orbis_leave::kGuardMs;
      timing.hard_ms = orbis_leave::kGuardHardMs;
      std::string why;
      const long long t_guard = orbis_steady_us();
      s_leave_guard_up = OrbisRelaunchStart(closing.c_str(), orbis_leave::kMainTitle, static_cast<int>(getpid()), why, timing);
      printf("[menu] guard payload (closing title '%s'; it starts %s if the exec brings nothing back %d ms after this process went): %s\n", closing.c_str(),
        orbis_leave::kMainTitle, timing.guard_ms, s_leave_guard_up ? "up" : why.c_str());
      fflush(stdout);
      orbis_leave_note_ms(s_leave_guard_up ? "guard: up" : "guard: none", t_guard);
    }
    return false;
  }
  if (!OrbisRelaunchBuilt())
    return false;
  // The title the system will close: this tile's (its folder's name), the main app's, or unknown (a tile whose folder was not found: the payload then
  // goes by the id of the running big app).
  std::string closing = "PPSA99203";
  const std::string tile = orbis_own_tile_dir();
  if (!tile.empty())
    closing = tile.substr(tile.find_last_of('/') + 1);
  else if (s_tile_marker_seen && !s_tile_marker_drive.empty())
    closing.clear();
  std::string why;
  OrbisRelaunchTiming timing;
  timing.settle_ms = fl.settle_ms;
  const bool ok = OrbisRelaunchStart(closing.c_str(), "PPSA99203", static_cast<int>(getpid()), why, timing);
  printf("[menu] relaunch payload (closing title '%s', settle %d ms, not before %d ms after the process exit, retry %d ms): %s\n", closing.c_str(), timing.settle_ms,
    timing.min_exit_ms, timing.retry_ms, ok ? "up" : why.c_str());
  fflush(stdout);
  return ok;
}

// Leaves the process by the way orbis_leave::Decide gives. Returns only when it did not work: false = nothing took, the caller goes on (back to the
// game, or the plain exit); true = a LoadExec (the close, or an eboot) was ACCEPTED and the process merely outlived the wait: the kill is under way, the
// payload (if any) starts the app when it lands, and the notes for the next start must stay.
static bool orbis_leave_process(bool relay, const OrbisLeaveFlags& fl)
{
  using orbis_leave::How;
  static const char* const kHow[] = {"the relaunch payload and the plain close", "the tile's own eboot", "this app's eboot", "the plain close"};
  const std::string tile = orbis_own_tile_dir();
  struct stat st = {};
  const bool tile_found = !tile.empty() && stat((tile + "/eboot.bin").c_str(), &st) == 0;
  orbis_leave::In in = orbis_leave_inputs(fl);
  const bool is_tile = in.is_tile;
  in.relay_started = relay;
  in.tile_dir_found = tile_found;
  How how = orbis_leave::Decide(in);
  // fix181: the switches a tester sets to find what slows the main app's own exec down since 179 (177: the new process 0.98 s after the exit, median of
  // 291 exits on 92 consoles; 179: 3.1-4.4 s; 180/181: 3.5 s to never). Each is a file in /data/PCSX2/flags; with menufast the main app leaves by its
  // exec (the guard behind it), so each try shows in the next start's "back to the menu: this start is N ms ... after the exit" line.
  printf("[menu] exec bisect switches: menufast %d | helper_noautoload %d logger_noautoload %d noupdatecheck %d menu_keepoutput %d nodiscdump %d "
    "disc_lockeject %d disc_nopread64 %d\n", orbis_flag("menufast"), orbis_flag("helper_noautoload"), orbis_flag("logger_noautoload"),
    orbis_flag("noupdatecheck"), orbis_flag("menu_keepoutput"), orbis_flag("nodiscdump"), orbis_flag("disc_lockeject"), orbis_flag("disc_nopread64"));
  const std::string own_tile = tile_found ? tile.substr(tile.find_last_of('/') + 1) : std::string(); // fix180: the note's title for the tile's own eboot
  orbis_mark_open_shelf(orbis_leave::TargetOf(how, own_tile.c_str()));
  printf("[menu] leaving by %s (payload %d, disc tile %d, its eboot found %d, flags menuexec %d menuclose %d menufast %d menurelaunch %d, main app exec by default %d)\n",
    kHow[static_cast<int>(how)], relay, is_tile, tile_found, fl.menuexec, fl.menuclose, fl.menufast, fl.menurelaunch, orbis_leave::kMainAppExecByDefault);
  orbis_leave_note(kHow[static_cast<int>(how)]);
  OrbisPlayTunedWrite("leaving"); // 2026-11-24: a PlayTuned recording build's counts before the exec (OrbisPlayTuned.h)
  const long long t_output = orbis_steady_us();
  // fix181 (bisect of the exec regression, owner: "introduced in like 2.00"; 2.00 added this call before the exec): flag menu_keepoutput skips it (the next
  // start puts a 120 Hz output back itself, OrbisVideoOutBootCheck)
  // 2026-11-24: so does an output at 119.88 Hz now, unless the flag shelf60 is set: the shelf takes the 119.88 Hz mode itself when it
  // is offered (fe_ps5.cpp), so a game's 120 Hz output goes on into the shelf without a change to 60 Hz and back on the way. An output
  // at 59.94 Hz (or anything else) is put back as before.
  // 2.62: only with Shelf at 120 Hz on (PS5SX2/Shelf120Hz, off by default): the shelf takes the 59.94 Hz mode otherwise.
  const uint32_t output_mhz = OrbisDriverOutputMilliHz();
  const bool shelf_120 = orbis_gs_ini_bool("Shelf120Hz", false);
  const bool keep_for_shelf = output_mhz == 119880 && shelf_120 && !orbis_flag("shelf60");
  if (keep_for_shelf)
    printf("[menu] the output stays at 119.88 Hz: the shelf takes that mode too (Shelf at 120 Hz is on; flag shelf60: back to 59.94 Hz)\n");
  else if (output_mhz == 119880)
    printf("[menu] the output goes back to 59.94 Hz as the game leaves (%s)\n",
      shelf_120 ? "flag shelf60" : "Shelf at 120 Hz, PS5SX2/Shelf120Hz, is off");
  if (!orbis_flag("menu_keepoutput") && !keep_for_shelf)
  {
    orbis_output_default(); // before the exit, never after: frame generation's 120 Hz output (and the PAL modes) go back to the default first
    orbis_leave_note_ms("output default restored", t_output); // 176: with frame generation's 120 Hz this is an HDMI mode change
  }
  else
    orbis_leave_note("output default NOT restored (flag menu_keepoutput)");
  orbis_log_drain();      // the lines above reach boot.log before the process can end
  fflush(stdout);
  fflush(stderr);
  if (how == How::Relaunch || how == How::ExitOnly)
  {
    orbis_leave_note("exec: exit issued");
    const int rc = orbis_exec_for_menu("exit");
    char note[64];
    snprintf(note, sizeof(note), "exec: exit returned %x", static_cast<unsigned>(rc));
    orbis_leave_note(note);
    if (orbis_leave::AfterExecReturn(rc) == orbis_leave::AfterExec::KeepWaiting)
    {
      // Accepted: the shell has begun the kill and this process only outlived the wait. No second exec and the payload is NOT called off: it launches
      // when the process finally goes (its own limit is 45 s).
      printf("[menu] LoadExec(exit) accepted, process still here\n");
      fflush(stdout);
      return true;
    }
    printf("[menu] LoadExec(exit) did not take\n");
    fflush(stdout);
    if (relay)
      OrbisRelaunchCancel();
    how = how == How::Relaunch ? orbis_leave::FallBackTo(in) : How::ExitOnly;
    if (how == How::ExitOnly)
      return false; // nothing else to try (the close was the last way)
    printf("[menu] the old way follows: %s\n", kHow[static_cast<int>(how)]);
    fflush(stdout);
  }
  // The old way (a disc tile's own eboot, then the app's; the main app's): "It doesn't come back when it works; allow for one that returns first and ends the process later."
  const std::string path = orbis_menu_exec_path();
  // 186: /app0/eboot.bin in a tile whose folder was found is the tile's own eboot (OrbisSelfExec.h)
  const bool tile_own_eboot = tile_found && path == orbis_self_exec::kOwnEbootPath;
  // fix180: the note names the title this eboot is (the tile's own, else the main app's)
  orbis_mark_open_shelf(tile_own_eboot ? own_tile.c_str() : orbis_leave::kMainTitle);
  printf("[menu] re-executing %s\n", path.c_str());
  orbis_leave_note("exec: eboot issued");
  fflush(stdout);
  int exec_rc = orbis_exec_for_menu(path);
  // Only a LoadExec that was REFUSED tries the next eboot: one that was accepted (rc 0) has the kill under way, and a second ExitSpawn on top of it would be
  // two spawns at once (the same rule as for the close above).
  if (orbis_leave::AfterExecReturn(exec_rc) == orbis_leave::AfterExec::FallBack && tile_own_eboot)
  {
    printf("[menu] the tile's own eboot didn't take: PPSA99203's is tried\n"); // 2.11
    fflush(stdout);
    orbis_mark_open_shelf(orbis_leave::kMainTitle); // fix180
    exec_rc = orbis_exec_for_menu("/data/homebrew/PPSA99203/eboot.bin");
  }
  orbis_leave_note("exec: eboot returned");
  const bool waiting = orbis_leave::AfterExecReturn(exec_rc) == orbis_leave::AfterExec::KeepWaiting; // accepted, merely outlived the wait: the notes stay
  if (!waiting && s_leave_guard_up)
  {
    // fix180: the exec was refused and this process stays (back to the game): the guard must not start the app when the game ends later
    OrbisRelaunchCancel();
    s_leave_guard_up = false;
    printf("[menu] the exec was refused: the guard payload is called off\n");
    fflush(stdout);
  }
  return waiting;
}

// 192: before the exec, the console's keyboard and mouse handles closed (two consoles' processes never ended with them open), with a note.
static void orbis_leave_kbm_closed()
{
  const long long t_kbm = orbis_steady_us();
  const int r = OrbisKbdMouseStop(1000);
  if (r != 0)
    orbis_leave_note_ms(r > 0 ? "keyboard and mouse closed" : "keyboard and mouse: no answer", t_kbm);
}

// vk-285-109: our own eboot again, into the shelf, after a start that failed (the VM never ran, so no memory
// card or NVRAM to write back). Returns when LoadExec doesn't take.
static void orbis_restart_to_menu()
{
  printf("[menu] the game didn't start: leaving for the shelf\n");
  fflush(stdout);
  orbis_leave_note("begin: the game didn't start");
  const OrbisLeaveFlags fl = orbis_leave_flags();
  const long long t_relay = orbis_steady_us();
  const bool relay = orbis_leave_start_relay(fl); // 2.11: the relaunch payload, or the old exec
  orbis_leave_note_ms(relay ? "relay: up" : "relay: none", t_relay);
  orbis_mark_relaunch(); // vk-285-144
  orbis_leave_kbm_closed(); // 192
  // 2.11: open-shelf.txt (fix180: written by orbis_leave_process, with the title its way starts)
  const bool waiting = orbis_leave_process(relay, fl);
  if (!waiting)
    orbis_take_open_shelf_mark(); // still here: the note is not for a later start
  printf("[menu] closing instead\n");
}

// 2.11 (disc lag round; pcsx2/CDVD/CDVDdiscThread.cpp): the CDVD thread of a game played from a disc drive stops starting reads (no-ops for any other game)
void cdvdQuiesce(int max_ms);
void cdvdResume();

// vk-285-48: the VM has stopped for the menu. The memory cards' RAM cache and the NVRAM go back to
// disk, then the app leaves (2.11: closed by the system while a payload starts it again; see orbis_leave_process):
// its startup (the jailbreak included, as for the eboot watcher's new builds) ends in the frontend, with this
// game preselected. When that does not take, the game carries on where it stopped.
static void orbis_back_to_menu()
{
  printf("[menu] VM stopped; writing the memory cards and the NVRAM back\n");
  fflush(stdout);
  orbis_leave_note("begin: VM stopped");
  SPU2::SetOutputPaused(true); // first: no looping sound while the payload's handshake below waits
  const OrbisLeaveFlags fl = orbis_leave_flags();
  const long long t_relay = orbis_steady_us();
  const bool relay = orbis_leave_start_relay(fl); // 2.11: at most 3 s (the picture is frozen anyway), its start overlaps the saves
  orbis_leave_note_ms(relay ? "relay: up" : "relay: none", t_relay);
  const long long t_saves = orbis_steady_us();
  FileMcd_EmuClose();
  cdvdSaveNVRAM();
#ifdef PS5SX2_ACHIEVEMENTS
  // pr9n (AI-assisted), PR #9 review item 9: unlocks and leaderboard entries still being sent went with the process.
  // Up to 5 s for them (a retry of one that failed included), on this thread, the one that polled them in the game;
  // a notification says so when they don't make it. Returns at once when nothing is waiting.
  Achievements::OrbisFlushBeforeExit(5000);
#endif
  orbis_leave_note_ms("saves done", t_saves);
  orbis_leave_kbm_closed(); // 192
  // disc speed restore hook (disc work)
  cdvdQuiesce(400); // 2.11 (disc lag round): a game from a disc drive: no new drive read from here on (and none half done when the process goes); nothing is sent to the drive and no lock taken
  orbis_mark_relaunch(); // vk-285-144
  // 2.11: the shelf opens next, not the tile's disc again (open-shelf.txt; fix180: written by orbis_leave_process, with the title its way starts)
  // It doesn't come back when it works; allow for one that returns first and ends the process later.
  const bool waiting = orbis_leave_process(relay, fl);
  if (!waiting)
    orbis_take_open_shelf_mark(); // we're still here: the note is not for a later start
  orbis_leave_note("still here: back to the game");
  printf("[menu] we're still here: back to the game\n");
  fflush(stdout);
  sys_notify(fe::Tr(fe::Str::NotifyMenuFailed));
  cdvdResume(); // 2.11: the game goes on, so does its disc
  FileMcd_EmuOpen();
  SPU2::SetOutputPaused(false);
  g_orbis_menu_request.store(false);
  VMManager::SetState(VMState::Running);
}

// 187: the last error PCSX2 reported, "<title>: <message>" (Host::ReportErrorAsync in StubHost.cpp hands it here; any thread), for the
// error pause's note below. Empty until one is reported.
static std::mutex s_host_error_mutex;
static std::string s_host_error;
void OrbisNoteHostError(std::string_view title, std::string_view message)
{
  std::lock_guard<std::mutex> lock(s_host_error_mutex);
  s_host_error.assign(title.data(), title.size()).append(": ").append(message.data(), message.size());
}

static std::string orbis_last_host_error()
{
  std::lock_guard<std::mutex> lock(s_host_error_mutex);
  return s_host_error;
}

// 187: a guest exception (recError, iopRecError, a TLB miss with PauseOnTLBMiss) pauses the VM for good: the picture froze with nothing
// said, L1+R1+Touch waited for a vsync that never came, and the PS button lost the last memory card writes and the NVRAM. main()'s loop
// calls this every 10 ms of that pause (`first`: once). It is said once, and L1+R1+Touch stops the VM for orbis_back_to_menu (true then),
// which writes them back; other requests are dropped (a save would put the broken state over slot 1). flags/noerrmenu: as before.
static bool orbis_error_pause(bool first)
{
  static bool s_menu = true;
  if (first)
  {
    s_menu = !orbis_flag("noerrmenu");
    const std::string err = orbis_last_host_error();
    printf("[pause] the game stopped on an emulation error (EE pc %08x, IOP pc %08x)%s%s; %s\n", cpuRegs.pc, psxRegs.pc,
      err.empty() ? "" : ": ", err.c_str(), s_menu ? "L1+R1+touchpad click goes back to the shelf" : "flags/noerrmenu: left as it is");
    fflush(stdout);
    orbis_eventf("the game stopped on an emulation error (EE pc %08x, IOP pc %08x)%s%s", cpuRegs.pc, psxRegs.pc, err.empty() ? "" : ": ",
      err.c_str());
    if (s_menu)
    {
      const std::string note = "PS5SX2: the game stopped on an emulation error" + (err.empty() ? std::string(".") : ":\n" + err) +
        "\nL1+R1 + touchpad click: back to the shelf (your memory card saves are kept)";
      sys_notify(note.c_str());
    }
  }
  if (!s_menu)
    return false;
  const int req = g_orbis_state_request.exchange(0, std::memory_order_acq_rel);
  if (req == 3)
  {
    printf("[pause] L1+R1+touchpad click: back to the menu from the error pause\n");
    fflush(stdout);
    g_orbis_menu_request.store(false); // no leave runs while paused: one the pause overtook (Stopping, then the error) left it set
    OrbisBackToMenuCpu();
    return true;
  }
  if (req != 0)
  {
    printf("[pause] request %d dropped: the game stopped on an error (only L1+R1+touchpad click is taken)\n", req);
    fflush(stdout);
  }
  return false;
}

#ifdef ORBIS_VULKAN
// Test build 1 (vk-285-55): the folders games are listed from, looked up before the jailbreak
// (for the cover prefetch; the sandbox may not show the drives yet) and again after it.
// 2026-10-16 (AI-assisted; swordpdf, a tester: the game folders you set must be the only ones listed, "do not scan default paths if
// custom path set"): fe_roots.h decides, for the shelf, the settings page, the cover prefetch and an ELF's disc: PS5SX2/GameFolders
// unset = games/, /data/PCSX2 and the drives as always; set = those folders and the NFS shares only. PS5SX2/ScanUsb off leaves the
// drives out of the usual places and out of the BIOS search; PS5SX2/ScanSubfolders off lists only the files directly in each folder.
static fe::GameRoots s_roots;
// Read once at start (the folders code below), asked by BiosTools.cpp's search and orbis_bios_places(): the player named a BIOS folder,
// which is then the only place the BIOS is looked for; and whether the drives (/mnt/usb0-7, /mnt/ext0-1) are looked through at all.
bool g_orbis_bios_only = false;
bool g_orbis_scan_usb = true;

// 2026-10-08 (AI-assisted; testers: "have users select their bios and games scan path (across the entire possible paths)
// some people want ext/usb or m2"): gs.ini's PS5SX2/GameFolders, folders separated by ';' (the settings page, all games),
// listed like the drives' (with one level of folders in them), and PS5SX2/BiosFolder, where the BIOS is looked for first.
// The drives themselves (/mnt/usb0-7, /mnt/ext0-1) are looked through without them (orbis_usb_game_dirs, BiosTools.cpp).
static std::string orbis_gs_ini_string(const char* key)
{
  MemorySettingsInterface peek;
  orbis_apply_ini_file(peek, "/data/PCSX2/gs.ini", "gs.ini", true);
  std::string value;
  peek.GetStringValue("PS5SX2", key, &value);
  return value;
}

// A switch of gs.ini's PS5SX2 section (the settings page and the sheet write true/false); `def` when it isn't there.
// 2026-10-16: PS5SX2/ScanUsb, PS5SX2/ScanSubfolders.
static bool orbis_gs_ini_bool(const char* key, bool def)
{
  const std::string v = orbis_gs_ini_string(key);
  for (const char* off : {"false", "0", "off", "no"})
    if (strcasecmp(v.c_str(), off) == 0)
      return false;
  for (const char* on : {"true", "1", "on", "yes"})
    if (strcasecmp(v.c_str(), on) == 0)
      return true;
  return def;
}

// 2026-10-16: PS5SX2/GameFolders as a list (';' or '|' between the folders, blanks and a last '/' off, no folder twice). Nothing is
// checked here: fe::ResolveGameRoots says which are folders, once the NFS shares are mounted (a folder under /nfs/ is there only then).
static std::vector<std::string> orbis_game_folder_list()
{
  return fe::SplitFolderList(orbis_gs_ini_string("GameFolders"));
}

// vk-285-135 (AI-assisted; testers: "nfs mounting"): gs.ini's PS5SX2/NfsShares, nfs:// addresses separated by ';' (the
// settings page's Folders group, the shelf's folder picker), mounted after the jailbreak (orbis-shims/OrbisNfs.cpp: the
// app's own NFS client) and listed like the drives: each share's folder under /nfs/<host>/<path>. All at once, each try
// giving up after 5 s; a share that didn't mount is said in boot.log and left out, and the shelf starts without it.
static std::vector<std::string> orbis_nfs_game_folders(const char* when)
{
  std::vector<std::string> dirs;
  const std::string list = orbis_gs_ini_string("NfsShares");
  if (list.find_first_not_of(" \t\r\n;") == std::string::npos)
  {
    OrbisNfs::SetShares(std::string());
    return dirs;
  }
  std::vector<std::string> problems;
  OrbisNfs::SetShares(list, &problems);
  for (const std::string& p : problems)
    printf("[boot] %s: NFS share left out (PS5SX2/NfsShares): %s\n", when, p.c_str());
  const auto t0 = std::chrono::steady_clock::now();
  for (const OrbisNfs::ShareInfo& s : OrbisNfs::MountAll(5000))
  {
    printf("[boot] %s: NFS share %s: %s%s\n", when, s.url.c_str(), s.state.c_str(),
      s.mounted ? (", its games listed from " + s.mount_point).c_str() : "");
    if (s.mounted)
      dirs.push_back(s.mount_point);
  }
  printf("[boot] %s: NFS shares looked at in %.2f s\n", when,
    std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
  fflush(stdout);
  return dirs;
}

static void orbis_scan_usb(const char* when)
{
  // 2026-10-16: the folders games are listed from (fe_roots.h; s_roots). Games folders set (2026-10-08): only those, and the NFS
  // shares. None set: games/, /data/PCSX2 and the drives (PS5SX2/ScanUsb off: not the drives), as before.
  const std::vector<std::string> set = orbis_game_folder_list();
  fe::RootOptions options;
  options.scan_usb = orbis_gs_ini_bool("ScanUsb", true);
  options.scan_subfolders = orbis_gs_ini_bool("ScanSubfolders", true);
  std::vector<std::string> defaults, drives;
  if (set.empty())
  {
    defaults = {OrbisDir("games"), "/data/PCSX2"};
    if (options.scan_usb)
      drives = orbis_usb_game_dirs(when);
    else
      printf("[boot] %s: the USB and extended-storage drives are not looked through (PS5SX2/ScanUsb is off)\n", when);
  }
  // vk-285-135: the NFS shares, once the jailbreak gave the app the network's sockets and /data. 2026-10-16: before the folders
  // you set are looked at: one under /nfs/<host>/... is there only when its share is mounted.
  std::vector<std::string> shares;
  if (std::strcmp(when, "after the jailbreak") == 0)
    shares = orbis_nfs_game_folders(when);
  s_roots = fe::ResolveGameRoots(set, defaults, drives, shares, options);
  for (const std::string& dir : set)
  {
    const bool missing = std::find(s_roots.missing.begin(), s_roots.missing.end(), dir) != s_roots.missing.end();
    printf("[boot] %s: game folder %s (PS5SX2/GameFolders)%s\n", when, dir.c_str(), missing ? ": not a folder here, left out" : "");
  }
  if (s_roots.only_set)
    printf("[boot] %s: games are listed from the folders you set only (%zu of %zu are there), not from /data/PCSX2/games, /data/PCSX2 or the drives\n",
      when, set.size() - s_roots.missing.size(), set.size());
  if (!options.scan_subfolders)
    printf("[boot] %s: only the files directly in each folder are listed, not the folders in them (PS5SX2/ScanSubfolders is off)\n", when);
  fflush(stdout);
  // The PS2 disc copier (orbis-shims/ProsperoDiscDump.cpp) puts a copy in the first folder set that can take one, and looks for a copy in them.
  OrbisSetGameDirs(s_roots.only_set, s_roots.dirs, s_roots.copy_to);
}

// Test build 1: the logs report's first lines (the settings page's Download logs).
static std::string orbis_report_header()
{
  std::string h = "Build: " + orbis_build_label();
#if defined(ORBIS_DRIVER_REV) && defined(ORBIS_PCSX2_REV)
  h += " (sources: driver " ORBIS_DRIVER_REV ", pcsx2 " ORBIS_PCSX2_REV ")";
#endif
  h += "\nConsole: " + (s_console_info.empty() ? std::string("not surveyed yet") : s_console_info) + "\n";
  return h;
}

// The frontend's folders (vk-285-44: used twice, for the cover prefetch and for the shelf).
// vk-285-134 (AI-assisted): the BIOS before the shelf (build 130's logs: 961 starts on 235 consoles without one). When PCSX2
// finds none, a BIOS in a .zip/.rar/.7z in the BIOS folder, /data/PCSX2 or a drive is taken out into the BIOS folder; when
// there's still none, s_bios_problem says what was found instead, and the shelf shows it and won't start a game.
static std::string s_bios_problem;
static std::set<std::string> s_bios_archives_tried;
static bool orbis_is_bios(const std::string& path)
{
  u32 version = 0, region = 0;
  std::string description, zone;
  return IsBIOS(path.c_str(), version, description, region, zone);
}
static std::vector<std::string> orbis_bios_places()
{
  std::vector<std::string> dirs = {EmuFolders::Bios};
  if (g_orbis_bios_only) // 2026-10-16: the BIOS folder the player set is the only place (PS5SX2/BiosFolder)
    return dirs;
  if (EmuFolders::Bios != "/data/PCSX2")
    dirs.push_back("/data/PCSX2");
  for (int i = 0; i < 10 && g_orbis_scan_usb; i++) // 2026-10-16: PS5SX2/ScanUsb off: no drive
  {
    const std::string root = i < 8 ? "/mnt/usb" + std::to_string(i) : "/mnt/ext" + std::to_string(i - 8);
    struct stat st = {};
    if (stat(root.c_str(), &st) == 0 && S_ISDIR(st.st_mode))
      dirs.push_back(root);
  }
  return dirs;
}
static bool orbis_check_bios()
{
  if (IsBIOSAvailable(std::string()))
  {
    s_bios_problem.clear();
    return true;
  }
  std::string from;
  const std::string taken = fe::ExtractBiosFromArchives(orbis_bios_places(), EmuFolders::Bios, orbis_is_bios,
    &s_bios_archives_tried, &from);
  if (!taken.empty())
  {
    printf("[bios] %s taken out of %s\n", taken.c_str(), from.c_str());
    fflush(stdout);
    if (IsBIOSAvailable(std::string()))
    {
      s_bios_problem.clear();
      return true;
    }
  }
  s_bios_problem = fe::DescribeBiosProblem(EmuFolders::Bios, "/data/PCSX2", orbis_bios_places(), orbis_is_bios);
  printf("[bios] no PS2 BIOS: %s\n", s_bios_problem.c_str());
  fflush(stdout);
  return false;
}

// bioscheck (2026-10-29, AI-assisted; owner: "a clear PS2 BIOS check before any game start"; 2.15's logs: 367 no-starts on 128 consoles came
// from disc starts, 56 of 60 sampled no-starts were "requires a PlayStation 2 BIOS", 52 of them disc starts that never passed the shelf's
// check). One check before every start (orbis_bios_gate): the player's own BIOS as PCSX2 finds it (orbis_check_bios: the same folders and
// the same IsBIOS PCSX2's LoadBIOS uses); else OpenPS2BIOS, the open-source BIOS this build carries (Tamariba Devs, MIT;
// orbis-shims/OrbisOpenBios.h), when the player chose it (gs.ini PS5SX2/OpenBios, set by the shelf's BIOS question or the settings).
// Its image is written to cache/openps2bios/ (never into the player's bios/), and only the start that uses it points PCSX2 there.
static bool s_bios_open = false;      // the last look found no BIOS of the player's own and the open one in use
static std::string s_open_bios_dir;   // where the open BIOS's image was written
static std::string s_bios_refused;    // a start without the shelf refused for want of a BIOS: the shelf asks about it at once
static std::string s_own_bios_dir_shown = "/data/PCSX2/bios/"; // the player's BIOS folder, for messages once the open BIOS is in use
static bool orbis_open_bios_ready()
{
  const unsigned char *data = nullptr, *licence = nullptr;
  size_t size = 0, licence_size = 0;
  if (!orbis_frontend_open_bios_image(&data, &size, &licence, &licence_size))
    return false;
  const std::string dir = OrbisDir("cache") + "/" + OrbisBios::kOpenBiosDir;
  const std::string path = dir + "/" + OrbisBios::kOpenBiosFile;
  if (!OrbisBios::WriteIfDifferent(path, data, size))
  {
    printf("[bios] %s: %s couldn't be written (errno %d)\n", OrbisBios::kOpenBiosName, path.c_str(), errno);
    fflush(stdout);
    return false;
  }
  if (licence_size)
    OrbisBios::WriteIfDifferent(dir + "/LICENSE", licence, licence_size);
  s_open_bios_dir = dir;
  return true;
}
static OrbisBios::Use orbis_bios_use()
{
  const bool own = orbis_check_bios();
  const bool chosen = !own && orbis_gs_ini_bool(OrbisBios::kOpenBiosKey, false);
  const OrbisBios::Use use = OrbisBios::Choose(own, chosen, chosen && orbis_open_bios_ready());
  s_bios_open = use == OrbisBios::Use::Open;
  if (s_bios_open)
  {
    s_bios_problem.clear();
    printf("[bios] no BIOS of the player's own; %s (chosen: PS5SX2/OpenBios) from %s\n", OrbisBios::kOpenBiosName, s_open_bios_dir.c_str());
    fflush(stdout);
  }
  return use;
}
static bool orbis_bios_usable() { return orbis_bios_use() != OrbisBios::Use::None; }
// The BIOS folder as the messages name it (/data/PCSX2/bios, or the folder the player set).
static std::string orbis_bios_dir_shown() { return EmuFolders::Bios == "/data/PCSX2" ? "/data/PCSX2/bios" : EmuFolders::Bios; }
// Every start goes through here before PCSX2 is asked to boot. Not started: the shelf asks (the start waits there as s_bios_refused, when
// it came from outside the shelf), or, with no shelf to open, a notification says why.
static OrbisBios::Verdict orbis_bios_gate(OrbisBios::StartFrom from, const std::string& path, bool shelf_can_open)
{
  const OrbisBios::Use use = orbis_bios_use();
  const OrbisBios::Verdict v = OrbisBios::Gate(from, use, shelf_can_open);
  printf("[bios] start from %s (%s): %s: %s\n", OrbisBios::StartFromName(from), path.c_str(), OrbisBios::UseName(use),
    v.start ? "it starts" : v.to_shelf ? "not started; the shelf asks what to do" : "not started; the app closes");
  fflush(stdout);
  if (v.start)
    return v;
  orbis_eventf("no PS2 BIOS: a start from %s was not started (%s)", OrbisBios::StartFromName(from), v.to_shelf ? "the shelf asks" : "closed");
  if (v.notify)
  {
    char msg[640];
    snprintf(msg, sizeof(msg), fe::Tr(v.to_shelf ? fe::Str::NotifyNoBiosChoice : fe::Str::NotifyNoBios), (orbis_bios_dir_shown() + "/").c_str());
    sys_notify(msg);
  }
  if (v.to_shelf && from != OrbisBios::StartFrom::Shelf && from != OrbisBios::StartFrom::ShelfOutside)
    s_bios_refused = path;
  return v;
}

static OrbisFrontendPaths orbis_frontend_paths(bool allow_download)
{
  OrbisFrontendPaths fe;
  // vk-285-134: the BIOS, for the shelf's line and its check at each start.
  fe.bios_check = []() { return orbis_bios_usable(); };
  fe.bios_dir = orbis_bios_dir_shown();
  fe.bios_problem = [](){ return s_bios_problem; };
  // bioscheck: the open BIOS this build carries, whether games start with it now, and a start refused before the shelf came up.
  {
    const unsigned char *data = nullptr, *licence = nullptr;
    size_t size = 0, licence_size = 0;
    fe.open_bios_bundled = orbis_frontend_open_bios_image(&data, &size, &licence, &licence_size);
  }
  fe.bios_open_in_use = []() { return s_bios_open; };
  fe.bios_pending_launch = s_bios_refused;
  // Test build 1 (vk-285-55): USB drives, the testing label and the logs download.
  // 2026-10-16: the folders games are listed from, all of them (fe_roots.h; was usb_dirs after games/ and /data/PCSX2).
  fe.game_dirs = s_roots.dirs;
  fe.only_set_folders = s_roots.only_set;
  fe.scan_subfolders = s_roots.scan_subfolders;
  fe.shelf_120hz = orbis_gs_ini_bool("Shelf120Hz", false); // 2.62: the shelf at 120 Hz only with the setting (fe_ps5.cpp Display)
  fe.roots_signature = s_roots.signature;
  fe.games_folder_note = s_roots.only_set ? s_roots.first_set : std::string();
  fe.usb_list = OrbisDir("cache") + "/usb-games.txt";
  for (const OrbisNfs::ShareInfo& s : OrbisNfs::Shares()) // vk-285-156: a share's covers/ and ART/ folders, like a drive's
    fe.share_roots.push_back(s.mount_point);
  fe.serial_cache = OrbisDir("cache") + "/chd-serials.txt"; // vk-285-108
  fe.gamedb_file = OrbisDir("resources") + "/GameIndex.yaml"; // vk-285-113: the games' names, for the shelf and the page
  {
    // gamedb (2026-10-30, AI-assisted): no usable resources/GameIndex.yaml (a store package, an eboot copied by hand): games get this
    // build's own copy (OrbisGameDb.h), and the shelf says the folder is incomplete. OrbisDir answers /data/PCSX2 without the folder.
    std::string why;
    if (OrbisGameDbFolderProblem(OrbisDir("resources"), &why))
    {
      fe.gamedb_missing = "/data/PCSX2/resources/GameIndex.yaml";
      printf("[boot] game database: %s: games use this build's own copy; the shelf says so\n", why.c_str());
    }
  }
  fe.memcards_dir = OrbisDir("memcards"); // vk-285-113: the settings page's memory card list and creator
  fe.test_build = g_orbis_test_build;
  fe.test_watermark = g_orbis_test_build > 0 && orbis_flag("testmark"); // 2.41: the TESTING watermarks only on request
  fe.build_label = orbis_build_label();
  fe.test_note = orbis_test_note(); // vk-285-105
  fe.logs_dir = OrbisDir("logs");
  fe.report_header = orbis_report_header();
  fe.games_dir = OrbisDir("games");
  fe.top_dir = "/data/PCSX2";
  fe.settings_dir = "/data/PCSX2/settings";
  fe.gs_ini = "/data/PCSX2/gs.ini";
  fe.patches_dir = OrbisDir("patches");
  fe.covers_dir = OrbisDir("covers");
  fe.cache_dir = OrbisDir("cache") + "/covers";
  fe.allow_download = allow_download;
  fe.sound = !orbis_flag("nomenusound"); // vk-285-47
  fe.settings_log = OrbisLogPath("settings.log"); // vk-285-51
  // 2026-10-05: HD texture packs from archive.org, in the folder PCSX2 reads them from (EmuFolders::Textures, set below
  // to /data/PCSX2/textures). Not OrbisDir("textures"): that answers /data/PCSX2 itself when the folder isn't there yet
  // (swordpdf's PS5 had none), and pr9h installed a pack as /data/PCSX2/<serial> where no game looks. The manager makes
  // the folder when it first needs it.
  // 2026-10-16: or the folder the player set (PS5SX2/TexturesDir: EmuFolders::Textures, set at start). The prefetch before the
  // jailbreak runs earlier than that assignment: it gets the usual folder (it doesn't use it).
  fe.textures_dir = EmuFolders::Textures.empty() ? std::string("/data/PCSX2/textures") : EmuFolders::Textures;
  fe.texture_pack_list = OrbisDir("cache") + "/texture-packs.json";
  fe.texture_packs = !orbis_flag("notexpacks");
  // 2026-10-08 (AI-assisted): a game's patches and cheats from GitHub (the sheet's "Get patches and cheats"), into the
  // folders PCSX2 reads them from (EmuFolders::Patches and ::Cheats below).
  fe.cheats_dir = OrbisDir("cheats");
  fe.online_patch_manifest = OrbisDir("cache") + "/online-patches.txt";
  fe.online_patches = !orbis_flag("noonlinepatches");
  return fe;
}

// 2026-10-08 (AI-assisted): an ELF's disc image (PS5SX2/ElfDisc in its settings file): a full path, or a file name the shelf
// lists, looked for in the folders it lists games from (games/, /data/PCSX2, the drives' and the extra folders) and one folder
// down in each, the first found winning as on the shelf. "" when unset or not found.
static std::string orbis_find_image(const std::string& want, const char* what);
static std::string orbis_elf_disc()
{
  if (s_game_ini_path.empty())
    return {};
  MemorySettingsInterface peek;
  orbis_apply_ini_file(peek, s_game_ini_path.c_str(), "game ini", true);
  std::string want;
  if (!peek.GetStringValue("PS5SX2", "ElfDisc", &want) || want.empty())
    return {};
  return orbis_find_image(want, "the ELF's disc");
}

// A disc image by the name the shelf's rows store (its file name: found in the game folders and one folder down), or a
// full path. "" when it isn't there (and the log says so).
static std::string orbis_find_image(const std::string& want, const char* what)
{
  struct stat st = {};
  const auto is_file = [&](const std::string& p) { return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); };
  if (want.find('/') != std::string::npos)
  {
    if (is_file(want) || (OrbisDiscDrive::IsDrivePath(want) && stat(want.c_str(), &st) == 0)) // PR #34: or a drive, "/dev/cd1"
      return want;
    printf("[boot] %s %s isn't there\n", what, want.c_str());
    return {};
  }
  // 2026-10-16: the folders the shelf lists games from (s_roots: games/, /data/PCSX2 and the drives, or only the folders you set, and
  // the NFS shares); one folder down in each unless PS5SX2/ScanSubfolders is off.
  std::vector<std::string> dirs = s_roots.dirs;
  if (dirs.empty() && !s_roots.only_set) // not looked up yet (orbis_scan_usb): the usual two
    dirs = {OrbisDir("games"), "/data/PCSX2"};
  for (const std::string& dir : dirs)
  {
    if (is_file(dir + "/" + want))
      return dir + "/" + want;
    if (!s_roots.scan_subfolders)
      continue;
    DIR* d = opendir(dir.c_str());
    if (!d)
      continue;
    std::string found;
    int subdirs = 0;
    while (const dirent* e = readdir(d))
    {
      if (e->d_name[0] == '.' || ++subdirs > 64)
        continue;
      const std::string p = dir + "/" + e->d_name + "/" + want;
      if (is_file(p))
      {
        found = p;
        break;
      }
    }
    closedir(d);
    if (!found.empty())
      return found;
  }
  printf("[boot] %s %s isn't in the game folders\n", what, want.c_str());
  return {};
}

// vk-285-139 (AI-assisted; swordpdf: "multi-disc and disc-change support (to even support gameshark iso)", the cheat disc "would
// have to be disc 1 at all times"). The discs the running game can change to: the cheat disc first when the game starts from
// it (PS5SX2/CheatDiscStart, its own file or gs.ini; PS5SX2/CheatDisc in gs.ini), then the game's own (fe::DiscSet: "(Disc N)"
// beside it, or an .m3u). The change disc combo (request 6) puts the next one in, the settings page any image (request 5).
// Needs proper testing on the console (a GameShark's disc swap, a two-disc game).
static std::mutex s_disc_mutex;
static std::vector<std::string> s_disc_set;
static std::string s_disc_current, s_disc_request;

std::string orbis_current_disc()
{
  std::lock_guard<std::mutex> lock(s_disc_mutex);
  return s_disc_current;
}

// 2.12: the game this process was started from a home screen game tile for, "" otherwise (AppConfig/WebConfig::own_tile_game: the sheet and the page do not take
// off the tile this process runs from; the helper would have to close it under the player).
std::string orbis_own_tile_game()
{
  return s_tile_is_game && !s_tile_game_path.empty() && s_tile_game_path[0] == '/' ? s_tile_game_path : std::string();
}

std::vector<std::string> orbis_disc_set()
{
  std::lock_guard<std::mutex> lock(s_disc_mutex);
  return s_disc_set;
}

bool orbis_request_disc(const std::string& path)
{
  {
    std::lock_guard<std::mutex> lock(s_disc_mutex);
    if (s_disc_current.empty())
      return false; // no game (or the PS2 menu, or an ELF with no disc)
    s_disc_request = path;
  }
  g_orbis_state_request.store(5, std::memory_order_release);
  return true;
}

// The CPU thread (StubHost.cpp's PumpMessagesOnCPUThread), between frames.
void OrbisChangeDiscCpu(int req)
{
  std::string to;
  int number = 0, count = 0;
  {
    std::lock_guard<std::mutex> lock(s_disc_mutex);
    count = static_cast<int>(s_disc_set.size());
    if (req == 6)
    {
      if (count < 2)
      {
        OrbisOSDLabel("ONE DISC");
        printf("[disc] change disc: this game has one disc\n");
        fflush(stdout);
        return;
      }
      const auto at = std::find(s_disc_set.begin(), s_disc_set.end(), s_disc_current);
      const int i = at == s_disc_set.end() ? -1 : static_cast<int>(at - s_disc_set.begin());
      to = s_disc_set[static_cast<size_t>((i + 1) % count)];
    }
    else
    {
      to.swap(s_disc_request);
    }
    const auto in = std::find(s_disc_set.begin(), s_disc_set.end(), to);
    number = in == s_disc_set.end() ? 0 : static_cast<int>(in - s_disc_set.begin()) + 1;
  }
  if (to.empty())
    return;
  // PR #34 (AI-assisted port): to or from a disc drive's disc too (the cheat disc's game, in the drive), played from the
  // disc itself; the disc watcher leaves that drive alone from then on (ProsperoDiscDump.cpp), so changing back to it
  // never meets a copy.
  const bool to_drive = OrbisDiscDrive::IsDrivePath(to);
  if (to_drive && !OrbisDiscDumpClaim(to))
  {
    OrbisOSDLabel("DISC BEING COPIED");
    printf("[disc] change disc: %s: its disc is being copied; try again when the copy ends\n", to.c_str());
    fflush(stdout);
    return;
  }
  const bool ok = VMManager::ChangeDisc(to_drive ? CDVD_SourceType::Disc : CDVD_SourceType::Iso, to);
  if (ok)
  {
    std::lock_guard<std::mutex> lock(s_disc_mutex);
    s_disc_current = to;
  }
  char label[48];
  if (!ok)
    std::snprintf(label, sizeof(label), "DISC CHANGE FAILED");
  else if (number > 0 && count > 1)
    std::snprintf(label, sizeof(label), "DISC %d OF %d", number, count);
  else
    std::snprintf(label, sizeof(label), "DISC CHANGED");
  OrbisOSDLabel(label);
  printf("[disc] %s: %s (%s)\n", req == 6 ? "change disc combo" : "settings page", to.c_str(), ok ? label : "failed");
  orbis_eventf("change disc: %s%s", to.substr(to.rfind('/') + 1).c_str(), ok ? "" : " (failed)");
  fflush(stdout);
}

// ---- 2.31 (AI-assisted): the in-game menu (ps5/frontend/fe_ingame.h), the VM thread's part ----------------------------------
// OrbisInGameMenuPauseCpu (StubHost.cpp's PumpMessagesOnCPUThread, at a vsync) pauses the game for it: the CPU leaves Execute and
// the main loop runs orbis_ingame_menu_run while the VM is paused. MTGS's idle presents (SetRunIdle) draw it all along
// (GSRenderer::PresentCurrentFrame). What the menu asks for runs here, on the VM thread with the VM paused, as PCSX2's own pause
// menu runs it: states saved and loaded, the fast forward switch and a disc change through the requests the combos use (they take
// effect once the game goes on), back to the shelf as L1 + R1 + touchpad does it.
static bool s_ingame_paused = false;    // the VM is paused for the menu
static std::string s_ingame_path;       // the game's image (main's s_game_path)
static std::string s_ingame_stem;       // the game's settings file's stem ("" with no game file: the sheets for all games only)
static std::string s_ingame_serial;
static double s_ingame_started_at = 0;  // steady seconds when the game started (the menu's "played")

void OrbisInGameMenuPauseCpu()
{
  if (!orbis_ingame_available() || VMManager::GetState() != VMState::Running)
  {
    s_ingame_active.store(false, std::memory_order_release);
    printf("[menu] in-game menu: not now (%s)\n", orbis_ingame_available() ? "the game isn't running" : "not ready");
    fflush(stdout);
    return;
  }
  s_ingame_paused = true;
  s_ingame_running.store(true, std::memory_order_release);
  printf("[menu] in-game menu: pausing the game\n");
  fflush(stdout);
  VMManager::SetPaused(true);
  MTGS::RunOnGSThread([]() { MTGS::SetRunIdle(true); });
}

static const char* orbis_ingame_aspect_chip()
{
  switch (EmuConfig.CurrentAspectRatio)
  {
    case AspectRatioType::Stretch: return "Stretch";
    case AspectRatioType::R16_9: return "16:9";
    case AspectRatioType::R10_7: return "10:7";
    default: return "4:3";
  }
}

// The game and what the menu can do with it, read when it opens (the sheets' files and the slots' times; not the screenshots).
static fe::InGameSession orbis_ingame_session()
{
  fe::InGameSession s;
  s.has_game = !s_ingame_stem.empty();
  s.game.path = s_ingame_path;
  s.game.file = s_ingame_path.substr(s_ingame_path.rfind('/') + 1);
  s.game.stem = s_ingame_stem;
  s.game.serial = !s_ingame_serial.empty() ? s_ingame_serial : VMManager::GetDiscSerial();
  {
    std::string stem = s.game.file;
    const size_t dot = stem.rfind('.');
    if (dot != std::string::npos && dot > 0)
      stem.erase(dot);
    fe::MakeTitle(stem, s.game.title, s.game.region, s.game.extra);
    const std::string db = VMManager::GetTitle(true);
    if (!db.empty())
      s.game.title = db;
    if (s.game.title.empty())
      s.game.title = s.has_game ? stem : "PS2 system menu";
  }
  s.discs = orbis_disc_set();
  s.disc = orbis_current_disc();
  const std::string serial = VMManager::GetDiscSerial();
  const u32 crc = VMManager::GetDiscCRC();
  s.slots.resize(orbis_ui::kSlots);
  for (int i = 0; i < orbis_ui::kSlots; i++)
  {
    const std::string f = VMManager::GetSaveStateFileName(serial.c_str(), crc, i + 1);
    struct stat st = {};
    if (!f.empty() && stat(f.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0)
    {
      s.slots[static_cast<size_t>(i)].used = true;
      s.slots[static_cast<size_t>(i)].mtime = static_cast<int64_t>(st.st_mtime);
    }
  }
  s.fast_forward = VMManager::GetLimiterMode() != LimiterModeType::Nominal;
  s.hardcore = Achievements::IsHardcoreModeActive();
  if (!orbis_web_qr(s.qr, s.qr_size, s.web_address))
  {
    s.qr.clear();
    s.qr_size = 0;
    s.web_address.clear();
  }
  if (EmuConfig.GS.UpscaleMultiplier > 1.0f)
  {
    char b[16];
    snprintf(b, sizeof(b), "%gx", EmuConfig.GS.UpscaleMultiplier);
    s.chips.push_back(b);
  }
  s.chips.push_back(orbis_ingame_aspect_chip());
  const float fps = PerformanceMetrics::GetFPS();
  if (fps > 1.0f)
  {
    char b[24];
    snprintf(b, sizeof(b), "%.0f FPS", fps);
    s.chips.push_back(b);
  }
  if (s_ingame_started_at > 0)
    s.played_s = orbis_mono_seconds() - s_ingame_started_at;
  return s;
}

// Runs one of the menu's requests (VM thread, VM paused). True: the menu is left without the game going on (back to the shelf).
static bool orbis_ingame_request_run(fe::InGameMenu &menu, const fe::InGameRequest &r)
{
  using K = fe::InGameRequest::Kind;
  char msg[320];
  switch (r.kind)
  {
    case K::SaveState:
    {
      std::string err;
      VMManager::SaveStateToSlot(r.slot, false, [&err](const std::string &e) { err = e; });
      printf("[menu] save state, slot %d: %s\n", r.slot, err.empty() ? "saved" : err.c_str());
      fflush(stdout);
      if (err.empty())
      {
        menu.SlotSaved(r.slot, static_cast<int64_t>(time(nullptr)));
        orbis_ui::SetSlotShot(r.slot - 1, 0, 0, {}); // the paused picture is its picture now
        snprintf(msg, sizeof(msg), fe::Tr(fe::Str::IngameSaved), r.slot);
        menu.Done(true, msg, false);
      }
      else
      {
        snprintf(msg, sizeof(msg), fe::Tr(fe::Str::IngameSaveFailed), err.c_str());
        menu.Done(false, msg, false);
      }
      return false;
    }
    case K::LoadState:
    {
      Error e;
      const bool ok = VMManager::LoadStateFromSlot(r.slot, false, &e);
      printf("[menu] load state, slot %d: %s\n", r.slot, ok ? "loaded" : e.GetDescription().c_str());
      fflush(stdout);
      if (ok)
        menu.Done(true, std::string(), true);
      else
      {
        snprintf(msg, sizeof(msg), fe::Tr(fe::Str::IngameLoadFailed), e.GetDescription().c_str());
        menu.Done(false, msg, false);
      }
      return false;
    }
    case K::FastForward:
      g_orbis_state_request.store(4, std::memory_order_release); // switched at the game's next vsync (StubHost.cpp)
      printf("[menu] fast forward: switching it\n");
      fflush(stdout);
      menu.Done(true, std::string(), true);
      return false;
    case K::ChangeDisc:
    {
      const bool ok = orbis_request_disc(r.text); // put in at the game's next vsync (request 5, OrbisChangeDiscCpu)
      printf("[menu] change disc to %s: %s\n", r.text.c_str(), ok ? "asked" : "no game");
      fflush(stdout);
      menu.Done(ok, std::string(), ok);
      return false;
    }
    case K::Note:
    {
      printf("[note] %s\n", r.text.c_str());
      fflush(stdout);
      orbis_eventf("tester note: %s", r.text.c_str());
      const std::string clock = orbis_ingame_when(static_cast<int64_t>(time(nullptr)));
      snprintf(msg, sizeof(msg), fe::Tr(fe::Str::IngameNoted), clock.c_str());
      menu.Done(true, msg, false);
      return false;
    }
    case K::BackToShelf:
      printf("[menu] back to the shelf, from the in-game menu\n");
      fflush(stdout);
      return true;
    default:
      return false;
  }
}

// The menu, while the VM is paused for it, until it has closed. Then the game goes on (or the app leaves for the shelf).
static void orbis_ingame_menu_run()
{
  fe::InGameMenu *menu = orbis_ingame_menu();
  bool leave = false;
  if (menu)
  {
    const double t0 = orbis_mono_seconds();
    const fe::InGameSession session = orbis_ingame_session();
    menu->SetSession(session);
    static_assert(fe::kInGameSaveSlots == orbis_ui::kSlots && fe::kInGameBadges == orbis_ui::kBadges, "the menu's pictures are OrbisInGameUi's");
    for (int i = 0; i < orbis_ui::kPictures; i++)
      orbis_ui::SetSlotShot(i, 0, 0, {});
    orbis_ui::Begin();
    s_ingame_pressed.store(0);
    menu->Open(orbis_mono_seconds(), static_cast<uint32_t>(s_ingame_pad.load()));
    int used = 0;
    for (const fe::InGameSlot &sl : session.slots)
      used += sl.used ? 1 : 0;
    printf("[menu] in-game menu open: %s (%s), %d saved states, %zu discs, %.0f ms to read its files\n", session.game.title.c_str(),
      session.game.serial.c_str(), used, session.discs.size(), (orbis_mono_seconds() - t0) * 1000.0);
    fflush(stdout);
    orbis_eventf("in-game menu opened");
    const std::string serial = VMManager::GetDiscSerial();
    const u32 crc = VMManager::GetDiscCRC();
    int next_shot = 0;
    fe::InGameFrame frame;
    for (;;)
    {
      const double now = orbis_mono_seconds();
      const uint64_t pad = s_ingame_pad.load(std::memory_order_acquire);
      fe::InGamePad in;
      in.held = static_cast<uint32_t>(pad);
      in.pressed = s_ingame_pressed.exchange(0, std::memory_order_acq_rel);
      in.lx = static_cast<uint8_t>(pad >> 32);
      in.ly = static_cast<uint8_t>(pad >> 40);
      menu->Update(now, in);
      if (menu->Closed())
        break;
      float rect[4] = {0, 0, 0, 0}, w = 0, h = 0;
      orbis_ui::GetPresent(rect, w, h);
      if (w < 16.0f || h < 16.0f)
      {
        w = 1920.0f;
        h = 1080.0f;
        rect[0] = rect[1] = 0.0f;
        rect[2] = w;
        rect[3] = h;
      }
      menu->Build(frame, w, h, rect);
      static_assert(sizeof(fe::UiVertex) == sizeof(orbis_ui::Vertex) && sizeof(fe::InGameRange) == sizeof(orbis_ui::Range),
        "the menu's layouts are OrbisInGameUi's");
      orbis_ui::Publish(reinterpret_cast<const orbis_ui::Vertex *>(frame.ui.data()), frame.ui.size(),
        reinterpret_cast<const orbis_ui::Range *>(frame.ranges.data()), frame.ranges.size());
      // The save states' screenshots, one a frame (a state's file opens slowly on /data), once the menu shows.
      while (next_shot < orbis_ui::kSlots && !session.slots[static_cast<size_t>(next_shot)].used)
        next_shot++;
      if (next_shot < orbis_ui::kSlots && now - t0 > 0.12)
      {
        const std::string f = VMManager::GetSaveStateFileName(serial.c_str(), crc, next_shot + 1);
        u32 sw = 0, sh = 0;
        std::vector<u32> px;
        if (SaveState_ReadScreenshot(f, &sw, &sh, &px) && sw > 0 && sh > 0 && px.size() >= static_cast<size_t>(sw) * sh)
        {
          orbis_ui::SetSlotShot(next_shot, static_cast<int>(sw), static_cast<int>(sh), std::vector<uint32_t>(px.begin(), px.end()));
          menu->SlotShot(next_shot + 1, static_cast<int>(sw), static_cast<int>(sh));
        }
        next_shot++;
      }
      // Build 190: the Achievements tab's badges, two a frame at most, from the pictures the achievements code keeps in
      // achievement_images (the web page's; a missing one is downloaded, and IdleUpdate lets that go on while the game is paused).
      if (now - t0 > 0.12)
      {
        int loaded = 0;
        for (const fe::InGameBadgeWant &b : menu->WantedBadges(now))
        {
          const std::vector<u8> png = Achievements::GetPS5AchievementBadge(b.id);
          if (png.empty())
          {
            menu->BadgeDone(b, false, false, now); // not there yet: asked again in a second
            continue;
          }
          fe::CoverImage img;
          if (!fe::CoverService::Decode(png, 96, img, 512) || img.width <= 0 || img.height <= 0 ||
              img.rgba.size() < static_cast<size_t>(img.width) * static_cast<size_t>(img.height) * 4)
          {
            printf("[menu] achievement %u: its badge (%zu bytes) does not decode\n", b.id, png.size());
            menu->BadgeDone(b, false, true, now);
            continue;
          }
          std::vector<uint32_t> px(static_cast<size_t>(img.width) * static_cast<size_t>(img.height));
          std::memcpy(px.data(), img.rgba.data(), px.size() * 4);
          orbis_ui::SetSlotShot(orbis_ui::kSlots + b.index, img.width, img.height, px);
          menu->BadgeDone(b, true, false, now);
          if (++loaded >= 2)
            break;
        }
        Achievements::IdleUpdate();
      }
      fe::InGameRequest r;
      while (menu->TakeRequest(r))
        leave = orbis_ingame_request_run(*menu, r) || leave;
      if (leave)
        break;
      std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
  }
  orbis_ui::End();
  MTGS::RunOnGSThread([]() { MTGS::SetRunIdle(false); });
  s_ingame_paused = false;
  s_ingame_running.store(false, std::memory_order_release);
  s_ingame_active.store(false, std::memory_order_release);
  if (leave)
  {
    OrbisBackToMenuCpu(); // the VM stops; the main loop leaves for the shelf (orbis_back_to_menu)
    return;
  }
  printf("[menu] in-game menu closed: the game goes on\n");
  fflush(stdout);
  VMManager::SetPaused(false);
}

// At the game's start: the set, and the disc it starts from (the cheat disc, when it's on and found).
static std::string orbis_disc_boot(const std::string& game)
{
  // PR #34: a drive is the disc in it (another goes in by hand); fe::DiscSet would look through /dev for "(Disc N)".
  std::vector<std::string> set = OrbisDiscDrive::IsDrivePath(game) ? std::vector<std::string>{game} : fe::DiscSet(game);
  std::string start = game;
  MemorySettingsInterface peek;
  orbis_apply_ini_file(peek, "/data/PCSX2/gs.ini", "gs.ini", true);
  if (!s_game_ini_path.empty())
    orbis_apply_ini_file(peek, s_game_ini_path.c_str(), "game ini", true);
  std::string on, want;
  if (peek.GetStringValue("PS5SX2", "CheatDiscStart", &on) && (on == "true" || on == "1"))
  {
    MemorySettingsInterface global;
    orbis_apply_ini_file(global, "/data/PCSX2/gs.ini", "gs.ini", true);
    if (!global.GetStringValue("PS5SX2", "CheatDisc", &want) || want.empty())
      printf("[disc] Start from the cheat disc is on, but no cheat disc is set (Cheat disc, the sheet for all games)\n");
    else
    {
      const std::string cheat = orbis_find_image(want, "the cheat disc");
      if (!cheat.empty() && cheat != game)
      {
        set.erase(std::remove(set.begin(), set.end(), cheat), set.end());
        set.insert(set.begin(), cheat);
        start = cheat;
      }
    }
  }
  {
    std::lock_guard<std::mutex> lock(s_disc_mutex);
    s_disc_set = set;
    s_disc_current = start;
  }
  std::string list;
  for (size_t i = 0; i < set.size(); i++)
    list += (i ? " | " : "") + set[i].substr(set[i].rfind('/') + 1);
  printf("[disc] %zu disc(s): %s; starts from %s\n", set.size(), list.c_str(), start.substr(start.rfind('/') + 1).c_str());
  fflush(stdout);
  return start;
}

// vk-285-45: the flags folder before and after the jailbreak. Before it, the sandbox answers
// access() with EPERM for a file that exists (stat() works), so vk-285-43/44 read every flag there
// as absent ("flag vk_renderer=0"), set the driver's environment from that, and PCSX2 ran without
// PS5VK_FULL_STATE, the WAR barrier, the live flags and the 8192 extent -- the GPU hang in Return
// of the King about 5 s in, and 3x instead of 6x. vk-285-46 reads flags with stat(); this still
// logs what the app can see.
static void orbis_log_flag_access(const char* when)
{
  struct stat st{};
  const int rc = stat("/data/PCSX2/flags", &st);
  const int stat_errno = rc ? errno : 0;
  const int acc = access("/data/PCSX2/flags", R_OK | X_OK);
  const int acc_errno = acc ? errno : 0;
  printf("[boot] flags folder %s: stat rc=%d errno=%d mode=%o uid=%u, access rc=%d errno=%d\n", when, rc,
         stat_errno, rc ? 0u : (unsigned)(st.st_mode & 07777), rc ? 0u : (unsigned)st.st_uid, acc, acc_errno);
  fflush(stdout);
}

// vk-285-115 (AI-assisted): the release's switch files when the flags folder is missing or empty. The installer writes
// them on a first install only, so a console set up by hand (the eboot and the folders copied over) ran with none: the
// recompilers' code in JIT shared memory (105 MiB of the ~190 MiB flexible budget), the 8192 texture limit, two
// swapchain images, no wide memory and the driver's conservative live flags. 1.50's logs: "Failed to initialize GS."
// in 285 sessions on 23 such consoles (the GS device ran out of memory at its last pipelines), and Need for Speed:
// Most Wanted's recompiler crash. Not when flags/ holds any file (a tester's own set, even a single file: that is
// also how to keep a folder of no switches) or when a release switch sits in the top folder (the layout before
// vk-285-33, which OrbisFlag still reads). games/ is created too, for the disc images; bios/ is not, since OrbisDir
// falls back to the top folder only while there is no bios/ (older setups keep their BIOS there).
static const char* const kOrbisReleaseFlags[] = {"fastmem", "jitdirect", "sw_renderer", "vk_16k", "vk_async",
                                                 "vk_deferflush", "vk_depthwait", "vk_fastpoll", "vk_gpuwait",
                                                 "vk_latewait", "vk_nocrumbs", "vk_noevict", "vk_renderer",
                                                 "vk_triple", "vk_widemem"};

// 2026-10-24 (AI-assisted): the cards a console without memcards/ kept in the top folder (OrbisDir("memcards") answered it),
// moved into the new memcards/ so its saves aren't left behind: files ending .ps2, .mcr, .mcd or .mc2 and folder cards
// (_pcsx2_superblock); not .bin (BIOS dumps end so too). Tested on a PS5 on firmware 13.40.
static void orbis_move_top_cards(const std::string& top, const std::string& memcards)
{
  DIR* d = opendir(top.c_str());
  if (!d)
    return;
  std::vector<std::string> names;
  while (const dirent* e = readdir(d))
    if (e->d_name[0] != '.')
      names.push_back(e->d_name);
  closedir(d);
  for (const std::string& name : names)
  {
    const std::string from = top + "/" + name, to = memcards + "/" + name;
    struct stat st{};
    if (stat(from.c_str(), &st) != 0)
      continue;
    bool card = false;
    if (S_ISREG(st.st_mode))
    {
      for (const char* ext : {".ps2", ".mcr", ".mcd", ".mc2"})
        card = card || (name.size() > 4 && name.compare(name.size() - 4, 4, ext) == 0);
    }
    else if (S_ISDIR(st.st_mode))
      card = stat((from + "/_pcsx2_superblock").c_str(), &st) == 0;
    if (!card)
      continue;
    const int rc = rename(from.c_str(), to.c_str());
    printf("[boot] data layout: moved the card %s into memcards/ (rc=%d errno=%d)\n", name.c_str(), rc, rc ? errno : 0);
  }
}

static void orbis_ensure_data_layout()
{
  static const char kRoot[] = "/data/PCSX2";
  struct stat st{};
  if (stat(kRoot, &st) != 0 || !S_ISDIR(st.st_mode))
  {
    printf("[boot] data layout: no %s folder (errno %d)\n", kRoot, errno);
    fflush(stdout);
    return;
  }
  const std::string games = std::string(kRoot) + "/games";
  if (stat(games.c_str(), &st) != 0)
  {
    const int rc = mkdir(games.c_str(), 0777);
    printf("[boot] data layout: created %s (rc=%d errno=%d)\n", games.c_str(), rc, rc ? errno : 0);
    if (rc == 0)
      orbis_eventf("created /data/PCSX2/games/ for the disc images");
  }
  // vk-285-121 (AI-assisted): settings/ as well. The shelf's sheet and the settings page write a game's own settings
  // there and nothing made the folder: two testers' 1.7 logs had every save fail with errno 2 ("[web] writing
  // /data/PCSX2/settings/... failed (errno 2)"). The writers make it too now (fe_settings.cpp, WriteFileAtomic).
  const std::string settings = std::string(kRoot) + "/settings";
  if (stat(settings.c_str(), &st) != 0)
  {
    const int rc = mkdir(settings.c_str(), 0777);
    printf("[boot] data layout: created %s (rc=%d errno=%d)\n", settings.c_str(), rc, rc ? errno : 0);
    if (rc == 0)
      orbis_eventf("created /data/PCSX2/settings/ for the games' own settings");
  }
  // 2026-10-24 (AI-assisted): memcards/ and the folder card memcards/MemoryCard/ (PCSX2 keeps each game's saves in a folder of
  // their own in it) are made when missing, so both are offered in a slot (fe_settings.cpp, ListCards). PCSX2 takes any folder
  // in memcards/ for a folder card and formats it the first time a game saves. MemoryCard/ gets the empty _pcsx2_superblock
  // PCSX2's FileMcd_CreateNewCard writes: save sync tools (argosy-sigil) tell a folder card by the files in it.
  const std::string memcards = std::string(kRoot) + "/memcards";
  if (stat(memcards.c_str(), &st) != 0)
  {
    const int rc = mkdir(memcards.c_str(), 0777);
    printf("[boot] data layout: created %s (rc=%d errno=%d)\n", memcards.c_str(), rc, rc ? errno : 0);
    if (rc == 0)
      orbis_move_top_cards(kRoot, memcards);
  }
  const std::string folder_card = memcards + "/MemoryCard";
  if (stat(memcards.c_str(), &st) == 0 && S_ISDIR(st.st_mode) && stat(folder_card.c_str(), &st) != 0)
  {
    int rc = mkdir(folder_card.c_str(), 0777);
    if (rc == 0)
    {
      const int fd = open((folder_card + "/_pcsx2_superblock").c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
      rc = fd >= 0 ? close(fd) : -1;
    }
    printf("[boot] data layout: created %s with its _pcsx2_superblock (rc=%d errno=%d)\n", folder_card.c_str(), rc, rc ? errno : 0);
  }
  const std::string flags = std::string(kRoot) + "/flags";
  const bool have_dir = stat(flags.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
  int entries = 0;
  if (have_dir)
  {
    DIR* d = opendir(flags.c_str());
    if (!d)
    {
      printf("[boot] data layout: can't list %s (errno %d); switch files left as they are\n", flags.c_str(), errno);
      fflush(stdout);
      return;
    }
    while (const dirent* e = readdir(d))
      entries += e->d_name[0] != '.' ? 1 : 0;
    closedir(d);
  }
  if (entries > 0)
  {
    fflush(stdout);
    return;
  }
  for (const char* name : kOrbisReleaseFlags)
  {
    if (stat((std::string(kRoot) + "/" + name).c_str(), &st) == 0)
    {
      printf("[boot] data layout: flags/ is %s but %s/%s is there (the older layout): switch files left as they are\n",
             have_dir ? "empty" : "missing", kRoot, name);
      fflush(stdout);
      return;
    }
  }
  if (!have_dir && mkdir(flags.c_str(), 0777) != 0)
  {
    printf("[boot] data layout: can't create %s (errno %d)\n", flags.c_str(), errno);
    fflush(stdout);
    return;
  }
  int made = 0;
  for (const char* name : kOrbisReleaseFlags)
  {
    const int fd = open((flags + "/" + name).c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0)
    {
      close(fd);
      made++;
    }
  }
  const int total = static_cast<int>(sizeof(kOrbisReleaseFlags) / sizeof(kOrbisReleaseFlags[0]));
  printf("[boot] data layout: flags/ was %s: wrote the release's switch files (%d of %d)\n", have_dir ? "empty" : "missing",
         made, total);
  fflush(stdout);
  orbis_eventf("flags/ was %s: PS5SX2 wrote the release's %d switch files (as the installer does)",
               have_dir ? "empty" : "missing", made);
}

// vk-285-115 (AI-assisted): PCSX2's Vulkan shader and pipeline caches renamed to *.bad after a GS device that didn't
// start, so the next start makes new ones (VKShaderCache keeps the first index entry of a shader, so one bad blob came
// back at every start). Renamed, not deleted: the last set stays for a report.
static void orbis_set_aside_shader_caches()
{
  // vk-285-325: and the RADV eboot's (VKShaderCache.cpp names them *_radv), with RADV's own cache of compiled shaders.
  static const char* const kNames[] = {"vulkan_shaders.idx", "vulkan_shaders.bin", "vulkan_pipelines.bin", "vulkan_shaders_radv.idx",
                                       "vulkan_shaders_radv.bin", "vulkan_pipelines_radv.bin", "radv-shader-cache"};
  int moved = 0;
  for (const char* name : kNames)
  {
    const std::string path = EmuFolders::Cache + "/" + name;
    struct stat st{};
    if (stat(path.c_str(), &st) != 0)
      continue;
    const int rc = rename(path.c_str(), (path + ".bad").c_str());
    printf("[boot] GS didn't start: %s set aside as %s.bad (rc=%d errno=%d)\n", path.c_str(), name, rc, rc ? errno : 0);
    moved += rc == 0 ? 1 : 0;
  }
  fflush(stdout);
  if (moved > 0)
    orbis_eventf("the GS didn't start: PCSX2's shader caches set aside (*.bad); the next start makes new ones");
}

// The Vulkan driver's environment: only setenv()s of flags, after the jailbreak, where they can
// be read (vk-285-43 made this a function).
//
// vk-285-113 (AI-assisted): the HW renderer's variables follow the renderer that was CHOSEN (!g_sw_renderer), not
// the flag file vk_renderer. A console with no flags/ folder (a manual copy of the eboot: the installer writes the
// flags only on a first install) picks the HW renderer -- sw_renderer is absent -- but got none of these, i.e. the
// driver ran without PS5VK_FULL_STATE, the state-leak fix of vk-285-16. vk-285-112's Hitman: Contracts (5x) and GTA
// Vice City (2x) hung that way ("completion marker not written within 2 s", the vk-285-13..15 signature) on the one
// console with no flags. The opt-in flags (vk_widemem, vk_triple, vk_recordthread, vk_fullstatecopy, vk_16k and the
// vk_no* switches) still need their files.
// vk-285-133 (AI-assisted): the title's param.json for ps5vk's 120 Hz mode (frame generation). The driver offers the 119.88 Hz
// mode only when the title's param.json declares high frame rates (attribute3 0x80040), and it read /app0/sce_sys/param.json,
// which after the jailbreak doesn't lead to our folder: vk-285-131 on the console never offered the mode, and the TV stayed at
// 60 Hz. PS5VK_PARAM_JSON names the first of these that opens instead: the running app's own folder as the sandbox mounts it
// (what the system sees), /app0, then the install folder. What it declares is logged here, since the driver's own lines go to
// stderr.log.
// vk-285-134 (AI-assisted): build 130's logs had ~27 starts that failed with "Requested filename '...' does not exist" for a
// file the shelf had just listed (and the same game started before and after on the same console, from internal storage and
// USB drives alike). Before the VM looks, the file is stat'ed here: when it isn't seen, up to 3 s of retries, and boot.log
// gets errno, whether its folder opens and whether a file of that name is in it.
static void orbis_wait_for_game_file(const std::string& path)
{
  if (path.empty() || path[0] != '/')
    return;
  struct stat st = {};
  if (stat(path.c_str(), &st) == 0)
    return;
  const int first = errno;
  const size_t slash = path.find_last_of('/');
  const std::string dir = slash == 0 ? "/" : path.substr(0, slash), name = path.substr(slash + 1);
  bool listed = false;
  int dir_errno = 0;
  if (DIR* d = opendir(dir.c_str()))
  {
    while (const dirent* e = readdir(d))
      listed |= name == e->d_name;
    closedir(d);
  }
  else
    dir_errno = errno;
  printf("[boot] game file not seen: stat errno %d; its folder %s %s%s; retrying for up to 3 s\n", first, dir.c_str(),
    dir_errno ? "doesn't open, errno " : "opens", dir_errno ? std::to_string(dir_errno).c_str() : (listed ? ", the name is in it" : ", the name isn't in it"));
  fflush(stdout);
  for (int i = 1; i <= 15; i++)
  {
    usleep(200000);
    if (stat(path.c_str(), &st) == 0)
    {
      printf("[boot] game file seen after %d ms\n", i * 200);
      fflush(stdout);
      return;
    }
  }
  printf("[boot] game file still not seen (errno %d)\n", errno);
  fflush(stdout);
}

// 2.02 (AI-assisted): a 2.01 tester's games on a USB drive (bridge 14cd:1661) all hung at a black screen from one minute on,
// across app restarts and reboots: emulog.txt (flushed every line) stopped at "Opening CDVD...", i.e. inside the image's
// first read, and closing the app then crashed the PS5 (a thread can't leave a read the drive never answers). Before the VM
// starts, the image's first 128 KiB are read here on a thread of their own: if they haven't come in 5 s, boot.log and
// settings.log say so and a notification asks for the drive to be unplugged and plugged back in (a removed drive fails the
// read, which lets the start carry on to a proper error). The read also leaves those sectors in the cache for the VM's own.
static void orbis_probe_game_read(const std::string& path)
{
  struct stat st = {};
  if (path.empty() || path[0] != '/' || stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode))
    return;
  struct Probe
  {
    std::atomic<bool> done{false};
    ssize_t got = 0;
    int err = 0;
  };
  auto probe = std::make_shared<Probe>();
  const long long t0 = orbis_now_ms();
  std::thread([probe, path]() {
    const int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0)
      probe->err = errno;
    else
    {
      std::vector<char> buf(128 * 1024);
      probe->got = pread(fd, buf.data(), buf.size(), 0);
      if (probe->got < 0)
        probe->err = errno;
      close(fd);
    }
    probe->done.store(true, std::memory_order_release);
  }).detach();
  long long next_warn = t0 + 5000;
  bool notified = false;
  while (!probe->done.load(std::memory_order_acquire))
  {
    usleep(50000);
    const long long now = orbis_now_ms();
    if (now < next_warn)
      continue;
    next_warn = now + 30000;
    printf("[boot] game file: its first 128 KiB haven't come in %lld s: the drive isn't answering (%s)\n", (now - t0) / 1000,
      path.c_str());
    fflush(stdout);
    if (!notified)
    {
      notified = true;
      orbis_eventf("the game's drive isn't answering: the image's first read hasn't returned (%s)", path.c_str());
      sys_notify("PS5SX2: the drive with this game isn't answering. Unplug it and plug it back in (don't close PS5SX2 while "
                 "it waits).");
    }
  }
  const long long took = orbis_now_ms() - t0;
  if (probe->got <= 0 || took >= 1000 || notified)
  {
    printf("[boot] game file: first read %s in %lld ms (%zd bytes, errno %d)\n", probe->got > 0 ? "done" : "failed", took,
      probe->got, probe->err);
    fflush(stdout);
  }
}

static void orbis_vk_param_json()
{
  static const char* const paths[] = {"/mnt/sandbox/PPSA99203_000/app0/sce_sys/param.json", "/app0/sce_sys/param.json",
                                      "/data/homebrew/PPSA99203/sce_sys/param.json"};
  std::string tried;
  for (const char* path : paths)
  {
    FILE* const file = fopen(path, "rb");
    if (!file)
    {
      const int error = errno;
      tried += std::string(tried.empty() ? "" : ", ") + path + " (errno " + std::to_string(error) + ")";
      continue;
    }
    static char text[16384];
    const size_t length = fread(text, 1, sizeof(text) - 1, file);
    fclose(file);
    text[length] = '\0';
    const char* at = strstr(text, "\"attribute3\"");
    if (at)
      at = strchr(at, ':');
    const unsigned long attribute3 = at ? strtoul(at + 1, nullptr, 0) : 0;
    const bool declared = at && (attribute3 & 0x80040ul) == 0x80040ul;
    setenv("PS5VK_PARAM_JSON", path, 0);
    printf("[boot] param.json for the 120 Hz mode: %s, attribute3 %s0x%lx: %s\n", path, at ? "" : "absent, ", attribute3,
      declared ? "high frame rates declared (whether the console and the driver take the 120 Hz output is in the [display] swapchain "
                 "line)"
               : "high frame rates (0x80040) not declared, so the console refuses the 120 Hz output (the param.json that "
                 "comes with this build declares them; whether the driver offers it is in the [display] line)");
    fflush(stdout);
    return;
  }
  printf("[boot] param.json for the 120 Hz mode: none opened (%s); the display stays at 60 Hz\n", tried.c_str());
  fflush(stdout);
}

// 2026-11-24 (AI-assisted; SotC goptimize): the CPU RADV's recording thread runs on, from PS5SX2/RecorderCpu and PS5SX2/ThreadLayout.
// Unset: CPU 0 with the default layout ("auto" or unset; owner 2026-11-24 "make it default": core 0 is the one core of the first group of
// four the layout EE 2 / GS 6 / VU 4 leaves free; SotC at 180%: 100.0% twice, lowest 97 and 100, against 99.4-99.7% unpinned, lowest
// 94-96, and 96.8-97.2% on CPU 8, the other group), anywhere with any other layout. "off" or -1: anywhere; 0-12: that CPU. -1: anywhere.
static int orbis_recorder_cpu(const std::string& rec, const std::string& layout, bool hw)
{
  if (rec.empty())
    return (hw && (layout.empty() || layout == "auto")) ? 0 : -1;
  if (rec == "off")
    return -1;
  const int cpu = atoi(rec.c_str());
  return (cpu >= 0 && cpu <= 12) ? cpu : -1;
}

static void orbis_vk_environment()
{
  const bool hw = !g_sw_renderer;
  // vk-285-115, vk-285-325 (AI-assisted): the RADV eboot (link-radv.sh; PS5SX2's RADV, Mihawk's PS5 Mesa with our patches). RADV
  // reads none of the PS5VK_* variables below. What it takes before the device is made:
  if (OrbisDriverIsRADV())
  {
    // Its disk cache of compiled shaders. Mesa keeps one only for a "normal user", whose real and effective ids are equal
    // (util/u_debug.h __normal_user, util/disk_cache_os.c); leaving the sandbox leaves the effective group apart from the real one
    // (egid 1, gid 0 on the Pro), so the effective group goes back to the real one first: an effective user may set it.
    const unsigned gid = static_cast<unsigned>(getgid()), egid = static_cast<unsigned>(getegid());
    const bool regrouped = egid != gid && setegid(getgid()) == 0;
    const bool normal_user = geteuid() == getuid() && getegid() == getgid();
    setenv("MESA_SHADER_CACHE_DIR", (OrbisDir("cache") + "/radv-shader-cache").c_str(), 0);
    // The temporary files of the driver's platform layer (tmpfile, mkstemp) go to TMPDIR, /app0 without it, which a title outside
    // the sandbox cannot write to.
    const std::string tmp = OrbisDir("cache") + "/tmp";
    if (mkdir(tmp.c_str(), 0777) == 0 || errno == EEXIST)
      setenv("TMPDIR", tmp.c_str(), 0);
    // Command recording on the driver's own thread (Mihawk's threaded layer, RADV_THREADED_RECORDING), for the hardware renderer:
    // the GS thread copies the commands' arguments, the driver's thread records them. Our driver queues the push descriptors PCSX2
    // writes for nearly every draw too (they made the GS thread wait for the recording thread at each draw). flags/vk_norecordthread
    // records on the GS thread. flags/vk_zeroflush clears new buffers the old way (memset + cache flush, not streaming stores).
    if (hw && !orbis_flag("vk_norecordthread"))
      setenv("RADV_THREADED_RECORDING", "1", 0);
    if (orbis_flag("vk_zeroflush"))
      setenv("RADV_PS5_ZERO_FLUSH", "1", 0);
    // 2026-11-24 (SotC goptimize): the CPU RADV's recording thread starts on (orbis_recorder_cpu), from gs.ini here: a device made
    // now (the shelf's) gets it. The game's tuning below decides again with the game's own file, before the game's device is made.
    {
      const int cpu = orbis_recorder_cpu(orbis_gs_ini_string("RecorderCpu"), orbis_gs_ini_string("ThreadLayout"), hw);
      if (cpu >= 0)
        setenv("RADV_PS5_RECORD_CPU", std::to_string(cpu).c_str(), 1);
      else
        unsetenv("RADV_PS5_RECORD_CPU");
    }
    // The 120 Hz mode: the driver reads attribute3 from /app0/sce_sys/param.json unless PS5_VIDEOOUT_PARAM_JSON names the file.
    orbis_vk_param_json();
    if (const char* const declared = getenv("PS5VK_PARAM_JSON"))
      setenv("PS5_VIDEOOUT_PARAM_JSON", declared, 0);
    const char* const cache = getenv("MESA_SHADER_CACHE_DIR");
    const char* const threaded = getenv("RADV_THREADED_RECORDING");
    const char* const param = getenv("PS5_VIDEOOUT_PARAM_JSON");
    const char* const tmpdir = getenv("TMPDIR");
    printf("[boot] RADV: shader cache %s (%s; gid %u, egid %u%s), recording on %s, new buffers cleared %s, param.json %s, TMPDIR %s\n",
      normal_user ? "on" : "OFF", cache ? cache : "-", gid, egid,
      egid == gid ? "" : regrouped ? ", effective group set to the real one" : ", the effective group could not be changed",
      threaded ? "the driver's thread" : "the GS thread", orbis_flag("vk_zeroflush") ? "with memset and a flush" : "with streaming stores",
      param ? param : "-", tmpdir ? tmpdir : "-");
    fflush(stdout);
    return;
  }
  // The driver keeps its compiled shaders next to PCSX2's caches, not in /app0.
  setenv("PS5VK_SHADER_CACHE_DIR", (OrbisDir("cache") + "/ps5vk-shader-cache").c_str(), 0); // vk-285-33: cache/
  orbis_vk_param_json(); // vk-285-133: before the frontend's swapchain, the driver's first look at the modes
  // The driver's queue profile (a stderr.log line every 10 s) unless novkprof.
  if (!orbis_flag("novkprof")) setenv("PS5VK_PROFILE", "1", 0);
  // vk-285-14: on a GPU hang the driver writes the hung step's words and register tables here
  // (ps5vk-hang.bin/.txt) before the device is marked lost.
  setenv("PS5VK_HANG_DUMP", OrbisLogPath("ps5vk-hang").c_str(), 0); // vk-285-33: logs/
  // vk-285-15: GPU breadcrumbs (the driver writes each draw's serial after it completes) while
  // the HW renderer is being brought up, so a hang dump says which draw the GPU stopped at.
  if (hw) setenv("PS5VK_BREADCRUMBS", "1", 0);
  // vk-285-16: full per-draw state in the driver for the HW renderer: every draw programs its
  // blend word (no more inheriting the last draw's dual-source blend), a colour-only rendering
  // unbinds the depth surface, and a depth rendering ends its submission step so the next pass
  // starts on a drained GPU -- the fix for the vk-285-14/15 hang at the first gameplay frame.
  // The flag file vk_nofullstate turns it off (A/B).
  if (hw && !orbis_flag("vk_nofullstate")) setenv("PS5VK_FULL_STATE", "1", 0);
  // vk-285-17: the driver evicts the render targets' CPU cache lines only at a submission's ends
  // and around CPU work, not around each of the ~230 GPU syncs per frame (6.4 GiB, 97 ms a frame
  // in vk-285-16). The flag file vk_eagerflush restores the per-step eviction (A/B).
  if (hw && !orbis_flag("vk_eagerflush")) setenv("PS5VK_LAZY_TARGET_FLUSH", "1", 0);
  // vk-285-22: live flag files, read by the driver about once a second while the game runs:
  // vk_gpuwait turns on the in-stream colour barrier (a GPU-side wait for the colour flush in
  // place of the ~220 CPU round trips a frame PCSX2's full-barrier draws caused, vk-285-21), and
  // vk_nocrumbs turns the per-draw breadcrumbs off. A barrier wait that never passes is released
  // by the driver after ~200 ms, which also turns the barrier off for the rest of the run.
  if (hw) setenv("PS5VK_LIVE_DIR", OrbisDir("flags").c_str(), 0); // vk-285-33: flags/
  // vk-285-23: the driver reports 8192 for its image, framebuffer and viewport extent (4096 by
  // default): PCSX2 caps upscale_multiplier at maxImageDimension2D / 1280, so 4096 stopped it at
  // 3x and 6x ("4K") needs 7680.
  // vk-285-66: 16384 with the flag file vk_16k, so PCSX2 offers 8x (16384 / 1280 = 12.8; at 8192 it
  // stops at 6x). The descriptor and target size fields hold 14 bits (the driver's ps5vk_max_extent_2d).
  // vk-285-134d (swordpdf: "also have a selectable option for 8x native"): 16384 by default, so the Resolution row's 8x
  // applies (vk-285-66 ran R&C at 8x and 60 fps with it, and the 12 GiB heap it wants is the default since); the flag
  // file vk_8k keeps 8192 (PCSX2 then stops at 6x).
  if (hw) setenv("PS5VK_MAX_EXTENT_2D", orbis_flag("vk_8k") ? "8192" : "16384", 0);
  // vk-285-66: VkDeviceMemory outside the 4 GiB window and a 12 GiB heap (Mihawk's R86-R88) with the
  // flag file vk_widemem.
  if (hw && orbis_flag("vk_widemem")) setenv("PS5VK_WIDE_MEMORY", "1", 0);
  // vk-285-24: two more live flag files the driver reads from PS5VK_LIVE_DIR: vk_noevict stops the
  // per-frame CPU-cache eviction of every render target (0.65 ms a frame at 1x, 9.5 ms at 6x), and
  // vk_async runs the queue on a worker thread, so the GS thread no longer waits for the GPU, and
  // vk_deferflush evicts the draws' register/descriptor tables once per submission (on that worker)
  // instead of 5-6 clflush+mfence runs per draw on the GS thread.
  // vk-285-25: the driver's write-after-read drain. A draw that renders into an image an earlier
  // draw sampled (since the GPU last drained) waits for those samples first: R&C's frame starts by
  // copying the back buffer out and then clearing it, and at 3x+ the clear overtook the copy's last
  // strip, so 32x32 blocks of the displayed frame showed the clear (sky) colour. The live flag file
  // vk_nowar switches it off again for comparison.
  if (hw && !orbis_flag("vk_nowarenv")) setenv("PS5VK_WAR_BARRIER", "1", 0);
  // vk-285-62: three swapchain images with the flag file vk_triple (read when the swapchain is
  // created, so it applies from the next start). The original PS5 at firmware 4.03 started about a
  // third of R&C's frames ~15.7 ms late (vk-285-61's GPU trace: ~4.3 ms of GPU work, then the wait
  // for the display); with two images every late start cost a vblank, with three it has slack.
  if (hw && orbis_flag("vk_triple")) setenv("PS5VK_SWAPCHAIN_IMAGES", "3", 0);
  // vk-285-72: texture uploads as GPU copies in the frame (CP DMA) instead of CPU copies at a
  // submission split. PCSX2 records an update of a texture the frame already drew with into the
  // frame's own command buffer; each such split was a step, and on a tester's original PS5 at 8.40
  // every step waited about a vblank (Gran Turismo 4: 2.4-3 steps a frame, 25-29 ms). The live flag
  // file vk_cpuupload puts the uploads back on the CPU while a game runs.
  if (hw) setenv("PS5VK_GPU_UPLOAD", "1", 0);
  // vk-285-86: the flag file vk_recordthread moves the driver's command encoding off the GS thread:
  // PCSX2's vkCmd* calls copy their arguments and return, and the driver's own thread encodes them
  // (~22% of the GS thread in Shadow of the Colossus's heavy views, vk-285-84). Read when the
  // device is created, so it applies from the next start; the live flag file vk_recordsync keeps
  // new recordings on the GS thread for an A/B within a run. Needs proper testing.
  if (hw && orbis_flag("vk_recordthread")) setenv("PS5VK_RECORD_THREAD", "1", 0);
  // vk-285-86: the flag file vk_fullstatecopy binds pipelines with Mesa's whole dynamic-state copy
  // instead of the driver's per-group copy (A/B for the per-draw state cost).
  if (hw && orbis_flag("vk_fullstatecopy")) setenv("PS5VK_FULL_STATE_COPY", "1", 0);
  // vk-285-113: which of them the driver will see, so a report shows whether a console ran with the environment.
  {
    static const char* const names[] = {"PS5VK_FULL_STATE", "PS5VK_WAR_BARRIER", "PS5VK_LAZY_TARGET_FLUSH", "PS5VK_LIVE_DIR",
                                        "PS5VK_MAX_EXTENT_2D", "PS5VK_GPU_UPLOAD", "PS5VK_BREADCRUMBS", "PS5VK_WIDE_MEMORY",
                                        "PS5VK_SWAPCHAIN_IMAGES", "PS5VK_HANG_DUMP", "PS5VK_PARAM_JSON"};
    std::string line;
    for (const char* name : names)
    {
      const char* value = getenv(name);
      line += std::string(" ") + name + "=" + (value ? value : "-");
    }
    printf("[boot] ps5vk environment (hardware renderer %s):%s\n", hw ? "yes" : "no", line.c_str());
    fflush(stdout);
  }
}
#endif


extern "C" unsigned long sceKernelGetProcessTime(void); // libkernel: microseconds since the process started
// The process time at the first static constructor of the eboot (priority 101: before the other initialisers of this file's program): the
// OS had loaded the app and libc.prx by then; what lies between this and main() is the static initialisers of everything linked in.
static unsigned long g_first_ctor_us = 0;
__attribute__((constructor(101))) static void orbis_first_static_constructor()
{
  g_first_ctor_us = sceKernelGetProcessTime();
}

int main()
{
  g_boot_t0 = orbis_mono_seconds(); // 2.02: the origin of the [boot] t+ lines
  // Bigapp: no elfldr socket. Log to file (read back over FTP) + notify.
  // vk-285-33: in logs/ when that folder exists (OrbisPaths.h).
  // vk-285-113: a broken pipe (a network peer that went away) is an error return, not the end of the app.
  signal(SIGPIPE, SIG_IGN);
  // stdout and stderr go to boot.log; when /data isn't visible yet (a console whose Helper's mount hook didn't take),
  // into memory until it is (orbis_boot_log_release, after the jailbreak).
  if (!orbis_boot_log_open(true))
    orbis_boot_log_hold(); // back to before live-15: no elevation request needs the process single-threaded any more
  // Orbis: fresh fault history per run (pf.log otherwise appends forever).
  {
    snprintf(g_orbis_pf_log, sizeof(g_orbis_pf_log), "%s", OrbisLogPath("pf.log").c_str()); // vk-285-33
    FILE* pflog = fopen(g_orbis_pf_log, "w");
    if (pflog)
      fclose(pflog);
  }
  // Orbis: was _IONBF (every printf = storage write, idled the CPU), then
  // _IOFBF 1MB (fast but hid the log tail on silent death), then _IOLBF
  // (bench: 0.72ms PER LINE - block compiles cost 1.44ms in prints alone,
  // tens of percent of wall time). Back to _IOFBF 1MB: the 1s ticker thread
  // below printf+fflushes every second (periodic flush), and the crash
  // handler flushes on death, so worst case we lose ~1s of hot-path lines.
  setvbuf(stdout, nullptr, _IOFBF, 1 << 20);
  fprintf(stderr, "[boot] stderr-ok\n");
  printf("[boot] main=%p\n", (void*)&main);
  orbis_boot_early_log("[boot] build=" ORBIS_BUILD_TAG); // live-15: kept in memory on the deferred-log path
  orbis_boot_phase("main started%s", g_boot_defer_hold ? " (boot log held until after elevation)" : "");
  // 2.03: how long the process had run when main() began: the OS starting the app (its sandbox, mapping the eboot and libc.prx, the
  // static initialisers), which the t+ lines below cannot see. The black screen after a click is this plus the t+ time to the shelf.
  {
    const unsigned long at_main = sceKernelGetProcessTime();
    orbis_boot_phase("the process had run %lu ms when main started: %lu ms before the first static constructor (the OS loading the app), "
      "%lu ms of static initialisers after it",
      at_main / 1000UL, g_first_ctor_us / 1000UL, (at_main - g_first_ctor_us) / 1000UL);
  }
  // 187: the bring-up benchmarks (this one, the BIOS folder listing and the [boot] bench lines before the first Execute) run only with
  // flags/bootbench: nothing reads their lines, and on every start they cost 0.3-0.45 s of black screen (500 flushed printf lines took
  // 217-365 ms, the 10M-iteration loops 70-80 ms in console logs) and ~37 KB of boot.log. Read here, before the jailbreak: a console that
  // shows /data only after it doesn't see the flag for this one.
  const bool vzu_bench = orbis_flag("bootbench");
  if (vzu_bench)
  {
    // vk-285-91: what VZEROUPPER costs on this CPU. The GS thread's profiles (vk-285-89/90) had 5-7% of
    // their samples on the instruction right after one, so the eboot is now built with -mno-vzeroupper
    // (no SSE/AVX transition penalty to avoid on Zen 2, which keeps the upper halves apart). Two short
    // loops of a 256-bit add, one with a VZEROUPPER after each add; the best of three, in TSC ticks.
    const auto loop = [](bool vzu) {
      unsigned long long best = ~0ull;
      for (int rep = 0; rep < 3; rep++)
      {
        const unsigned long long t0 = __builtin_ia32_rdtsc();
        if (vzu)
          for (int i = 0; i < 1000000; i++)
            asm volatile("vpaddd %%ymm1, %%ymm1, %%ymm1\n\tvzeroupper" ::: "xmm0", "xmm1", "xmm2", "xmm3", "xmm4",
              "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15", "memory");
        else
          for (int i = 0; i < 1000000; i++)
            asm volatile("vpaddd %%ymm1, %%ymm1, %%ymm1" ::: "xmm1", "memory");
        const unsigned long long dt = __builtin_ia32_rdtsc() - t0;
        if (dt < best)
          best = dt;
      }
      return static_cast<double>(best) / 1e6;
    };
    const double with = loop(true), without = loop(false);
    printf("[vzubench] ticks per iteration: 256-bit add + vzeroupper %.2f, 256-bit add alone %.2f (TSC)\n", with, without);
  }
  if (g_orbis_test_build > 0)
    printf("[boot] testing build: %s\n", orbis_build_label().c_str()); // test build 1 (vk-285-55)
#ifdef ORBIS_VULKAN
  orbis_event_log_init(OrbisLogPath("settings.log")); // vk-285-51
#endif
  orbis_boot_phase(vzu_bench ? "vzeroupper benchmark and event log done" : "event log done");
  orbis_eventf("app start: %s (pid %d)", orbis_build_label().c_str(), (int)getpid());
  OrbisPlayTunedStart(); // 2026-11-24: a PlayTuned recording build names this run's counts file (OrbisPlayTuned.h)
  {
    // vk-285-51: the crash printer (orbis-shims/ProsperoCrash.cpp) from the start, so the shelf and
    // the settings page's thread are covered too; it was installed only just before PCSX2 started.
    orbis_install_signal_handlers(); // vk-285-113: more signals, and the ones that end the app
  }
#if defined(ORBIS_DRIVER_REV) && defined(ORBIS_PCSX2_REV)
  // vk-285-35: the exact sources (link-vk.sh; a trailing + marks uncommitted changes).
  printf("[boot] sources: driver %s, pcsx2 %s\n", ORBIS_DRIVER_REV, ORBIS_PCSX2_REV);
#endif
  printf("[boot] Vulkan driver: %s\n", OrbisDriverName()); // vk-285-115: link-vk.sh links ps5vk, link-radv.sh RADV
  if (&orbis_ps5vk_war_shim != nullptr) // vk-285-119: link-vk.sh linked orbis-shims/orbis_ps5vk_war.c
    printf("[boot] ps5vk write-after-read list: AVX2 lookup (orbis_ps5vk_war.c)\n");
  fflush(stdout);
  printf("[boot] main tid=%llu\n", (unsigned long long)pthread_self());
  {
    void* sp = nullptr;
#if defined(__x86_64__)
    asm volatile("mov %%rsp, %0" : "=r"(sp));
#endif
    printf("[boot] main rsp=%p\n", sp);
    ps5::debug::set_line(6, "main rsp=%p", sp);
  }
  fflush(stdout);
  {
    FILE* f = fopen("/data/PCSX2/pid.txt", "w");
    if (f) { fprintf(f, "%d", (int)getpid()); fclose(f); }
    char line[32];
    snprintf(line, sizeof(line), "[boot] pid=%d", (int)getpid());
    orbis_boot_early_log(line); // live-15: kept in memory on the deferred-log path (the report parses it)
    fflush(stdout);
  }

  // Claim flexible memory before PCSX2 allocates its direct/code regions so
  // pthread stacks remain outside the emulation maps.
  void* guard = mmap(nullptr, 0x8000000, PROT_READ | PROT_WRITE, 0 /*ANON*/, -1, 0);
  printf("[boot] stack guard=%p (errno=%d)\n", guard, (guard == (void*)-1) ? errno : 0);
#ifdef ORBIS_VULKAN
  {
    extern void orbis_vk_window_survey(const char* when);
    orbis_vk_window_survey("at start");
  }
#endif
  fflush(stdout);
  orbis_boot_phase("signal handlers, driver names, pid file, stack guard, memory window survey done");

  // On-screen debug overlay (VideoOut canvas, separate thread).
  ps5::debug::set_line(1, "main started");
  // vk-285-110: the shelf's and the notifications' text in the PS5's language (fe_i18n.cpp), with testers'
  // fixes from lang/<code>.txt when /data is readable here (again after the jailbreak).
  orbis_frontend_set_language(OrbisDir("lang"));
  orbis_boot_phase("language set");
  // 2.04 (AI-assisted): the disc tile's marker is read HERE, before the jailbreak. After it /app0 no longer leads to this app's own folder (the
  // same thing vk-285-133 found for param.json), so the read further down (vk-285-169) never found disc-tile.txt and every press on a tile
  // ended on the shelf's question (a console run: boot.log had no "disc tile" line). Only its first line is kept; what it names is acted on below.
  std::string tile_drive;
  if (FILE* tf = fopen("/app0/disc-tile.txt", "r"))
  {
    char line[128] = {};
    if (fgets(line, sizeof(line), tf))
    {
      size_t n = strlen(line);
      while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' '))
        line[--n] = '\0';
      tile_drive = line;
    }
    // 2.11: the file itself, to find this tile's folder again after the jailbreak (orbis_own_tile_dir)
    s_tile_marker_seen = fstat(fileno(tf), &s_tile_marker_st) == 0;
    s_tile_marker_drive = tile_drive;
    fclose(tf);
  }
  printf("[boot] disc tile marker (/app0/disc-tile.txt before the jailbreak): %s\n", tile_drive.empty() ? "none" : tile_drive.c_str());
  fflush(stdout);
#ifdef ORBIS_VULKAN
  // 2.12 (swordpdf: "add a game from the shelf to the xmb"): a game tile. The helper's copy of this app has /app0/game-tile.txt naming ONE game (and tile=<its ID>);
  // read here, before the jailbreak, for the same reason as the disc marker, and whatever disc-tile.txt said (the helper writes "game" there as well). Its first line
  // is the game's path; an empty or too long first line is "(unreadable)", which the start below refuses and the shelf opens instead. Nothing here starts anything.
  if (FILE* gf = fopen("/app0/game-tile.txt", "r"))
  {
    char gbuf[1600] = {};
    const size_t gn = fread(gbuf, 1, sizeof(gbuf) - 1, gf);
    fe::gametile::Marker gm;
    const bool gok = fe::gametile::ParseMarker(std::string(gbuf, gn), gm);
    s_tile_is_game = true;
    s_tile_game_path = gok ? gm.path : std::string("(unreadable)");
    s_tile_game_id = gok ? gm.tile_id : std::string();
    memset(&s_tile_game_st, 0, sizeof(s_tile_game_st));
    if (fstat(fileno(gf), &s_tile_game_st) != 0)
      memset(&s_tile_game_st, 0, sizeof(s_tile_game_st));
    fclose(gf);
    if (s_tile_marker_drive.empty())
    {
      s_tile_marker_seen = true; // every "is this process a tile?" test below holds for a game tile: the leave plan, the relaunch's closing title, the eboot watcher off
      s_tile_marker_drive = "game";
    }
    printf("[boot] game tile marker (/app0/game-tile.txt before the jailbreak): %s (tile id %s)\n", s_tile_game_path.c_str(),
      s_tile_game_id.empty() ? "unknown" : s_tile_game_id.c_str());
    fflush(stdout);
  }
#endif
  // 2.05 (AI-assisted): the "Reload PS2 Disc" tile (its disc-tile.txt says "reload"). There is nothing to start. A note is left for the disc payload
  // (it cleans up the stale sandboxes, has ShadowMount+ scan again and makes the disc tiles afresh) and the app closes at once, before the
  // start-up notification, the shelf and the jailbreak. If /data cannot be written from here (the helper's mount hook did not take), the payload
  // sees this app's sandbox appear instead.
  if (tile_drive == "reload")
  {
    printf("[boot] reload tile: leaving a note for the disc payload and closing\n");
    if (FILE* rf = fopen("/data/PCSX2/reload.req", "w"))
    {
      fprintf(rf, "%lld\n", (long long)time(nullptr));
      fclose(rf);
    }
    else
      printf("[boot] reload tile: /data/PCSX2/reload.req cannot be written (errno %d): the payload will see the sandbox instead\n", errno);
    fflush(stdout);
    OrbisExitApp(0);
  }
  sys_notify(fe::Tr(g_orbis_test_build > 0 ? fe::Str::NotifyStartingTest : fe::Str::NotifyStarting)); // vk-285-50: the new name
  orbis_boot_phase("start-up notification sent");
  // vk-285-44: only the cover downloads run before the HEN jailbreak. HTTPS from the frontend
  // failed after it (vk-285-41/42: the handshake to raw.githubusercontent.com hung, or ended in
  // 0x8095F00C, "unknown CA") and worked before it (vk-285-43, and the user's Twiso, which fetches
  // covers before it asks for the jailbreak). vk-285-43 ran the whole frontend there, and the
  // first game after it hung the GPU (cause not established), so the frontend and its Vulkan
  // device are back after the jailbreak, where they ran in vk-285-40..42; they read the covers
  // from the cache this fills. At most 30 s, and only when covers are missing.
  static std::string s_game_path;
  bool frontend_ran = false;
#ifdef ORBIS_VULKAN
  orbis_log_flag_access("before the jailbreak");
  orbis_boot_phase("flag folder looked at");
  orbis_scan_usb("before the jailbreak"); // test build 1: whether the sandbox shows USB drives yet
  orbis_boot_phase("cover prefetch starting");
  // 2.41: back from a game, the covers were looked at when the app started, and the shelf fetches what is missing itself. On the Pro the
  // look took 2.7 s once after 4 minutes of play (28 ms the next time): the whole wait before the shelf. Flag prefetchonreturn: as before.
  const long long back_age = orbis_is_tile_start() ? -1 : orbis_peek_open_shelf_mark_age();
  if (back_age >= 0 && !orbis_flag("prefetchonreturn"))
  {
    printf("[boot] back from a game (the note is %lld s old): no cover prefetch (the shelf fetches missing covers itself)\n", back_age);
    fflush(stdout);
  }
  else if (!s_tile_is_game && !orbis_flag("nofrontend") && !orbis_flag("nomenu") && !orbis_flag("nocoverdl")) // 2.12: a game tile starts its game at once: no shelf, so no covers to fetch
    orbis_frontend_prefetch_covers(orbis_frontend_paths(true), 30.0, sys_notify);
  orbis_boot_phase("cover prefetch done");
#endif

  // Primary: etaHEN/OnionHEN download0 file-broker jailbreak (needs PPSA99203
  // in the HEN app_jailbreak allowlist). Falls back to the legacy CMD ports.
  // (Back to this: the Lapy owned-root daemon request of live-15 and 2.02's
  // orbis_elevate are gone; orbis-shims/ProsperoHenJailbreak.cpp is the 0ca9214 one.)
  extern bool orbis_hen_jailbreak();
  extern bool orbis_probe_jit();
  extern void orbis_log_hen_config();
  orbis_log_hen_config();
  const double t_elev = orbis_mono_seconds();
  bool hen_ok = orbis_hen_jailbreak();
  // 180: nobody answered the request: the PS5SX2 Helper (OnionHEN-based: it answers it) is not running, as when the user loads only
  // kstuff and ShadowMount(Plus). Send the helper the app ships to the ELF loader on 127.0.0.1:9021 now, from the sandbox, and ask
  // again (OrbisHelperAutoload.cpp). Not with the flag file helper_noautoload, when it can be read this early.
  {
    extern bool OrbisHelperStartBeforeJailbreak();
    if (!hen_ok && OrbisHelperStartBeforeJailbreak())
    {
      usleep(1500 * 1000); // the helper's broker starts watching for requests
      hen_ok = orbis_hen_jailbreak();
      orbis_boot_phase("elevation after sending the helper: %s", hen_ok ? "answered" : "still not answered");
    }
  }
  if (hen_ok)
    g_jailbreak_ok = 1;
  else
    orbis_try_jailbreak();
  orbis_boot_phase("elevation took %.0f ms (etaHEN/OnionHEN request %s)", (orbis_mono_seconds() - t_elev) * 1000.0,
    hen_ok ? "answered" : "not answered; the ports were tried");
  orbis_boot_log_begin_deferred(); // a no-op now (the pump is held at once again); kept so the function is still used
#ifdef ORBIS_VULKAN
  orbis_log_flag_access("after the jailbreak");
#endif
  orbis_boot_log_release("after the jailbreak"); // vk-285-113: boot.log's first lines, when /data wasn't there yet
  // fix180: a guard of the "back to the menu" that re-executed this process is told it came back (it then starts nothing), and the payload's steps of the
  // last leave go to boot.log, so a session report shows which way out worked (the exec, the guard's launch, the relay).
  {
    const std::string back = OrbisRelaunchConfirmCameBack();
    if (!back.empty())
      printf("[menu] %s\n", back.c_str());
    // fix181: logs/leave.txt's last leave (from its "begin:" line): how far the old process came and how long each step took
    if (FILE* lf = fopen(OrbisLogPath("leave.txt").c_str(), "rb"))
    {
      std::vector<std::string> leave;
      char lbuf[400];
      while (fgets(lbuf, sizeof(lbuf), lf))
      {
        std::string l = lbuf;
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r'))
          l.pop_back();
        if (l.find(" begin:") != std::string::npos)
          leave.clear();
        leave.push_back(l);
      }
      fclose(lf);
      for (size_t i = leave.size() > 20 ? leave.size() - 20 : 0; i < leave.size(); i++)
        printf("[menu] leave.txt: %s\n", leave[i].c_str());
    }
    const std::string last = OrbisRelaunchLastLog();
    if (!last.empty())
    {
      size_t at = 0;
      while (at < last.size())
      {
        const size_t eol = last.find('\n', at);
        printf("[menu] relaunch.log: %s\n", last.substr(at, (eol == std::string::npos ? last.size() : eol) - at).c_str());
        at = eol == std::string::npos ? last.size() : eol + 1;
      }
    }
    fflush(stdout);
  }
  // 179: load the PS5SX2 Disc Helper ourselves (PS5SX3-style, 127.0.0.1:9021) so the user need not load it by hand
  // (OrbisHelperAutoload.cpp; the flag file helper_noautoload skips it, and it never replaces a newer or a busy helper).
  { extern void OrbisHelperAutoStart(); OrbisHelperAutoStart(); }
  // 180: and the PS5SX2 Installer as the session logger (OrbisInstallerStart.cpp: never an install from here; skipped with the
  // installer's no-log-upload switch, the flag file logger_noautoload, or when a logger already runs), so the user loads neither ELF.
  { extern void OrbisLoggerAutoStart(const char*); OrbisLoggerAutoStart(ORBIS_BUILD_TAG); }
  // 195 (AI-assisted, test builds): the session watch (relaunch.c's watch mode): the kernel log (logs/session-klog.txt) and the app's and the disc
  // helper's process records (logs/session-watch.log) for the app's whole life and 150 s after it: an 8.60 console froze for good when the app was
  // closed from the shelf, and a hard power-off keeps nothing else. Sent from a thread (the loader's answer can take seconds). Flag nosessionwatch:
  // not sent; flag sessionwatch: sent in a release build too.
  if ((g_orbis_test_build && !orbis_flag("nosessionwatch")) || orbis_flag("sessionwatch"))
  {
    const int self = static_cast<int>(getpid());
    std::thread([self] {
      std::string why;
      const bool up = OrbisSessionWatchStart(self, why);
      printf("[watch] the session watch %s: %s\n", up ? "is up" : "did not start", why.c_str());
      fflush(stdout);
    }).detach();
  }
  else
    printf("[watch] no session watch (%s)\n", g_orbis_test_build ? "flag nosessionwatch" : "a release build; flag sessionwatch sends it");
#ifdef ORBIS_VULKAN
  orbis_ensure_data_layout(); // vk-285-115: the release's switch files on a console set up by hand
#endif
  orbis_frontend_set_language(OrbisDir("lang")); // vk-285-110: lang/<code>.txt may only be readable now
  // Test build 1 (vk-285-55): what the console is, in boot.log and the settings log.
  orbis_boot_phase("data layout and language ready");
  s_console_info = orbis_console_survey();
  orbis_boot_phase("console surveyed");
  orbis_eventf("console: %s", s_console_info.c_str());
  // geteuid() may keep reporting 1 even with working creds; the JIT page
  // probe is the ground truth for privilege on this firmware.
  const bool jit_probe_ok = orbis_probe_jit();
  if (jit_probe_ok)
    g_jailbreak_ok = 1;
  orbis_boot_phase("boot log live, console surveyed, JIT probe %s", jit_probe_ok ? "ok" : "failed");
  // vk-285-62: the memory probe (orbis-shims/orbis_memprobe.cpp): what direct memory can hold
  // (executable code, aliased guest pages, fixed mappings), with the flag file memprobe.
  if (orbis_flag("memprobe"))
  {
    extern void orbis_memprobe();
    orbis_memprobe();
  }
  // vk-285-64: the recompilers' code in direct memory (pcsx2/Memory.cpp, g_orbis_code_direct) with
  // the flag file jitdirect; without it, JIT shared memory out of the flexible budget, as before.
  //
  // vk-285-115 (AI-assisted): direct memory without the flag too. 1.50's sessions ran it on 5,892 of 6,325 (the
  // release's flags have jitdirect); the 433 in JIT shared memory had 105 MiB less of the ~190 MiB flexible budget
  // and were most of the "Failed to initialize GS." starts. JIT shared memory now only with the flag file jitshared,
  // and only when the JIT probe worked (where it fails, that memory can't hold code at all).
  {
    const bool want_shared = orbis_flag("jitshared");
    g_orbis_code_direct = (want_shared && jit_probe_ok) ? 0 : 1;
    const char* why = !g_orbis_code_direct ? "JIT shared memory (jitshared)"
                    : want_shared          ? "direct memory (jitshared asked, but the JIT probe failed)"
                    : orbis_flag("jitdirect") ? "direct memory (jitdirect)"
                                              : "direct memory (the default)";
    printf("[boot] recompiler code in %s\n", why);
    fflush(stdout);
  }
  // Orbis dev-loop auto-restart: watch our own eboot; when a new build is
  // uploaded (size/mtime change, stable across two polls so partial FTP
  // writes don't trigger), re-exec into it via sceSystemServiceLoadExec.
  // The new image re-runs this whole startup (HEN jailbreak included).
  {
    std::thread([]() {
      // 2.11 (AI-assisted): this watcher is for the FTP dev loop of the MAIN app and is hard-wired to PPSA99203's eboot. In a disc tile (a copy of this
      // app under another title ID) it could only ever LoadExec another title's eboot if that file changed: not there. The flag nowatcher turns it off anywhere.
      if (s_tile_marker_seen && !s_tile_marker_drive.empty())
      {
        printf("[boot] eboot watcher: off in a disc tile\n");
        fflush(stdout);
        return;
      }
      if (OrbisFlag("nowatcher"))
      {
        printf("[boot] eboot watcher: off (flag nowatcher)\n");
        fflush(stdout);
        return;
      }
      const char* path = "/data/homebrew/PPSA99203/eboot.bin";
      struct stat st0{};
      int rc0 = stat(path, &st0);
      printf("[boot] eboot watcher: path=%s rc=%d errno=%d size=%lld mtime=%lld\n", path, rc0,
             rc0 ? errno : 0, (long long)st0.st_size, (long long)st0.st_mtime);
      fflush(stdout);
      if (rc0 != 0)
      {
        path = "/app0/eboot.bin";
        rc0 = stat(path, &st0);
        printf("[boot] eboot watcher: fallback path=%s rc=%d errno=%d size=%lld\n", path, rc0,
               rc0 ? errno : 0, (long long)st0.st_size);
        fflush(stdout);
        if (rc0 != 0)
          return;
      }
      for (;;)
      {
        sleep(2);
        struct stat st1{};
        if (stat(path, &st1) != 0)
          continue;
        if (st1.st_mtime == st0.st_mtime && st1.st_size == st0.st_size)
          continue;
        printf("[boot] eboot watcher: change size %lld->%lld mtime %lld->%lld\n", (long long)st0.st_size,
               (long long)st1.st_size, (long long)st0.st_mtime, (long long)st1.st_mtime);
        fflush(stdout);
        sleep(2); // stability: ignore in-flight uploads
        struct stat st2{};
        if (stat(path, &st2) != 0)
          continue;
        if (st2.st_mtime != st1.st_mtime || st2.st_size != st1.st_size || st2.st_size == 0)
          continue; // still being written: keep the original baseline and re-check
        printf("[boot] new eboot detected (%lld bytes), restarting into it\n", (long long)st2.st_size);
        fflush(stdout);
        sys_notify("PS5SX2: new build, restarting");
        ps5::debug::set_line(2, "NEW BUILD - RESTARTING");
        sleep(1);
        orbis_output_default();
        // 186: the file watched is the /data path; the exec names it as the shell sees it (OrbisSelfExec.h: the /data path is not in the sandbox)
        int rc = sceSystemServiceLoadExec(orbis_self_exec::kOwnEbootPath, nullptr);
        printf("[boot] LoadExec(%s) failed rc=%d, staying on current build\n", orbis_self_exec::kOwnEbootPath, rc);
        fflush(stdout);
        st0 = st2;
      }
    }).detach();
  }
  ps5::debug::set_line(2, "setting up folders...");
  EmuFolders::AppRoot = "/data/PCSX2";
  EmuFolders::DataRoot = "/data/PCSX2";
  // vk-285-33: sub-folders when they exist, else the top folder as before (OrbisPaths.h).
  EmuFolders::Bios = OrbisDir("bios");
  g_orbis_scan_usb = orbis_gs_ini_bool("ScanUsb", true); // 2026-10-16: off: the drives are not looked through for a BIOS either
  {
    // 2026-10-08 (AI-assisted): PS5SX2/BiosFolder (gs.ini, the settings page), when it is a folder, is looked through first.
    // 2026-10-16 (swordpdf: the BIOS folder you set must be the only place the BIOS is looked for): when set it is the only place: its
    // own folders (BiosTools.cpp, three levels down), not /data/PCSX2/bios, /data/PCSX2 or the drives. When it is no folder here, no BIOS
    // is found (the shelf names the folder wanted), instead of another one being used without a word.
    std::string dir = orbis_gs_ini_string("BiosFolder");
    while (!dir.empty() && (dir.back() == ' ' || dir.back() == '\t'))
      dir.pop_back();
    while (!dir.empty() && (dir.front() == ' ' || dir.front() == '\t'))
      dir.erase(0, 1);
    while (dir.size() > 1 && dir.back() == '/')
      dir.pop_back();
    struct stat st = {};
    if (!dir.empty())
    {
      const bool ok = dir[0] == '/' && stat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
      EmuFolders::Bios = dir;
      g_orbis_bios_only = true;
      if (ok)
        printf("[boot] BIOS folder %s (PS5SX2/BiosFolder): only this folder and the folders in it are searched for the BIOS\n", dir.c_str());
      else if (dir.compare(0, 5, "/nfs/") == 0) // review 2026-10-16: the NFS shares are mounted a little later (orbis_scan_usb), before the BIOS check
        printf("[boot] BIOS folder %s (PS5SX2/BiosFolder) is on an NFS share, which is mounted a little later: the BIOS is looked for in it then, and in no other folder\n",
          dir.c_str());
      else
        printf("[boot] BIOS folder %s (PS5SX2/BiosFolder) is not a folder here: no BIOS will be found until it is (/data/PCSX2/bios and the drives are not looked in)\n",
          dir.c_str());
      fflush(stdout);
    }
    else if (!g_orbis_scan_usb)
    {
      printf("[boot] the drives are not looked through for a BIOS (PS5SX2/ScanUsb is off)\n");
      fflush(stdout);
    }
  }
  EmuFolders::Settings = "/data/PCSX2";
  EmuFolders::Logs = OrbisDir("logs");
  EmuFolders::MemoryCards = OrbisDir("memcards");
  EmuFolders::Snapshots = OrbisDir("snapshots");
  EmuFolders::Savestates = OrbisDir("savestates");
  EmuFolders::Cheats = OrbisDir("cheats");
  EmuFolders::Patches = OrbisDir("patches");
  EmuFolders::Cache = OrbisDir("cache");
  EmuFolders::Covers = OrbisDir("covers");
  EmuFolders::GameSettings = "/data/PCSX2";
  EmuFolders::Textures = "/data/PCSX2/textures"; // vk-285-12: packs in textures/<serial>/replacements (HW renderer only)
  {
    // 2026-10-16 (swordpdf: the texture replacements folder should be the one you set, the default the one we have): PS5SX2/TexturesDir
    // (gs.ini only, the Folders group), a full path, is the textures folder: PCSX2 reads its packs from it, the sheet's HD texture pack
    // goes into it, and no drive is looked in (OrbisTexturesGameDir). Unset: /data/PCSX2/textures and the drives' texture folders, as before.
    std::string dir = orbis_gs_ini_string("TexturesDir");
    while (!dir.empty() && (dir.back() == ' ' || dir.back() == '\t'))
      dir.pop_back();
    while (!dir.empty() && (dir.front() == ' ' || dir.front() == '\t'))
      dir.erase(0, 1);
    while (dir.size() > 1 && dir.back() == '/')
      dir.pop_back();
    if (dir.size() > 1 && dir[0] == '/')
    {
      g_orbis_textures_root = dir;
      g_orbis_textures_only = true;
      EmuFolders::Textures = dir;
      printf("[boot] textures folder %s (PS5SX2/TexturesDir): texture packs are read from it, and HD packs go into it, only\n", dir.c_str());
      fflush(stdout);
    }
    else if (!dir.empty())
    {
      printf("[boot] PS5SX2/TexturesDir %s is not a full path (it starts with /): /data/PCSX2/textures is used\n", dir.c_str());
      fflush(stdout);
    }
  }
  EmuFolders::InputProfiles = "/data/PCSX2";
  // Orbis: GL renderer loads shaders from <Resources>/shaders/opengl/*.glsl.
  EmuFolders::Resources = OrbisDir("resources"); // vk-285-33: GameIndex.yaml, shaders/
  printf("[boot] folders: bios %s | memcards %s | savestates %s | patches %s | resources %s | cache %s | logs %s | flags %s\n",
    EmuFolders::Bios.c_str(), EmuFolders::MemoryCards.c_str(), EmuFolders::Savestates.c_str(), EmuFolders::Patches.c_str(),
    EmuFolders::Resources.c_str(), EmuFolders::Cache.c_str(), EmuFolders::Logs.c_str(), OrbisDir("flags").c_str());
  fflush(stdout);

  // Orbis: OpenGL renderer (GPU rasterization via ps5-opengl) when enabled,
  // else SW renderer + CPU GSDeviceOrbis presenting through the overlay.
  g_sw_renderer = orbis_flag("sw_renderer");
#ifdef ORBIS_VULKAN
  // Vulkan build: vk_renderer selects PCSX2's hardware renderer on GSDeviceVK even
  // when sw_renderer is there for the GL build (both builds read these flags).
  // Without it, sw_renderer + swgl is the SW renderer presented by GSDeviceVK.
  if (orbis_flag("vk_renderer")) g_sw_renderer = false;
  // vk-285-45: after the jailbreak again (vk-285-43/44 set it before, where every flag read as
  // absent: no PS5VK_FULL_STATE, WAR barrier, live flags or 8192 extent -- see
  // orbis_log_flag_access).
  orbis_vk_environment();
#endif
  // vk-285-30: the game selector (orbis-shims/game_select.cpp): the disc images in /data/PCSX2 on a
  // screen of their own, before PCSX2 opens the display. Ratchet & Clank when there are none.
  // vk-285-40: after the driver's environment above, because the frontend runs on the same driver.
  extern std::string orbis_select_game(const char* games_dir, const char* top_dir, const char* build_tag);
#ifdef PS5SX2_ACHIEVEMENTS
  OrbisAchievementsInit(s_base_si, "/data/PCSX2");
#endif
  ps5::debug::set_line(2, "game selector...");
#ifdef ORBIS_VULKAN
  // vk-285-40: the frontend (../frontend/fe_ps5.cpp): the disc images as PS2 cases on a cover-flow
  // shelf, drawn through the Vulkan driver, with covers found by serial -- the user's own in
  // covers/, else the ones the prefetch above downloaded into cache/covers/ (vk-285-44: it no
  // longer downloads itself). The plain list below takes over when it can't start, and always
  // with the nofrontend flag.
  // vk-285-50: the settings page (frontend/fe_web.cpp) for phones and PCs, before the shelf that
  // shows its QR code; it keeps running in the game. The nowebui flag leaves it off.
  orbis_boot_phase("looking at USB drives and NFS shares");
  orbis_scan_usb("after the jailbreak"); // test build 1: games on USB drives
  orbis_boot_phase("USB drives and NFS shares looked at; checking the BIOS");
  orbis_bios_usable(); // vk-285-134: after the drives are seen, before the shelf (bioscheck: the open BIOS too, when chosen)
  orbis_boot_phase("BIOS checked");
  orbis_boot_log_release("before the settings page starts"); // vk-285-113: still holding? (the folder can show up late)
  // vk-285-144 (AI-assisted): a PS2 DVD in the drive, copied to games/ and started (orbis-shims/ProsperoDiscDump.cpp).
  OrbisDiscNoteTile(s_tile_marker_seen && !s_tile_marker_drive.empty()); // 2.11 (dumpxmb): a disc tile never honours the disc helper's exec signal
  {
    // gamedb (2026-10-30, AI-assisted): the disc watcher and a disc start name a disc after the database (OrbisDiscSettingsStem: its copy's
    // name and its settings file's); it was set only by the settings page's start, so with nowebui a disc's file was "PS2 disc (<serial>)"
    // here and "<Title> (<serial>)" on the shelf. Set before either, with the eboot's copy behind resources/.
    const char* db = nullptr;
    size_t db_size = 0;
    OrbisBuiltinGameDb(&db, &db_size);
    fe::SetGameDbFallback(db, db_size);
    fe::SetGameDbFile(OrbisDir("resources") + "/GameIndex.yaml");
  }
  OrbisDiscDumpStart();
  if (!orbis_flag("nowebui"))
    orbis_web_start(orbis_frontend_paths(false), orbis_build_label().c_str());
  orbis_boot_phase("settings page started");
  // vk-285-110: the shelf tries the missing covers of games on USB drives (the prefetch above can't see
  // the drives) in the background, after the covers on disk. Nothing else downloads after the jailbreak.
  // HTTPS failed there on vk-285-41/42, with etaHEN's jailbreak; with the PS5SX2 Helper's it hasn't been
  // tried, and boot.log's "[frontend] cover ..." lines will show it. When it fails, the next start's
  // prefetch fetches them from cache/usb-games.txt, as before.
  // 2.04 (AI-assisted): a disc tile. The disc tile payload makes a copy of this app under another title ID (/data/homebrew/PPSA9923x) for each
  // PS2 disc in a drive, with a disc-tile.txt in its folder (the app's /app0) naming the drive. Started from the home screen, that app starts
  // the disc with no shelf: its copy in games/ when there is a whole one, else straight from the drive (and settings under the disc's name).
  // Nothing is copied from here. The file is read, not deleted: it belongs to the tile.
  // 2.11: a start that follows "back to the menu" (L1 + R1 + touchpad, or a game that failed to start): the shelf opens. Neither the tile's
  // marker nor the bootdisc flag starts the disc in the drive again then. Taken once, and only when it is fresh.
  const bool open_shelf = orbis_take_open_shelf_mark(&s_leave_mark, true); // fix180: only a note addressed to this title (a tile press after a leave of the main app starts its game)
  if (open_shelf)
  {
    printf("[boot] opened by \"back to the menu\": the shelf opens, the disc in the drive isn't started again%s\n",
      s_tile_is_game ? " (this is a game tile)" : tile_drive.empty() ? "" : " (this is a disc tile)");
    // vk-285-327: the leave put the output back to 59.94 Hz (orbis_output_default) and may still be switching: PS5SX2's RADV is told
    // not to measure the vblanks for an output left at 120 Hz, which would wait out that switch before the shelf's first frame.
    if (OrbisDriverIsRADV())
      setenv("PS5_VIDEOOUT_LEFTOVER_CHECK", "0", 1);
    // 176: the gap, from the press and from the exit being issued to here (the process had run so many ms before main(): see the line at the start); the shelf's
    // first frame adds its own ("[frontend] first frame on screen"). The same line goes to settings.log.
    if (s_leave_mark.mark_ms > 0)
    {
      const long long now_ms = orbis_wall_ms();
      char gap[200];
      if (s_leave_mark.press_ms > 0 && now_ms >= s_leave_mark.press_ms)
        snprintf(gap, sizeof(gap), "this start is %lld ms after the press and %lld ms after the exit was issued", now_ms - s_leave_mark.press_ms,
          now_ms - s_leave_mark.mark_ms);
      else
        snprintf(gap, sizeof(gap), "this start is %lld ms after the exit was issued", now_ms - s_leave_mark.mark_ms);
      printf("[boot] back to the menu: %s\n", gap);
      orbis_eventf("back to the menu: %s", gap);
    }
    fflush(stdout);
  }
  // bioscheck: where a start without the shelf came from (the BIOS gate below, before the shelf).
  OrbisBios::StartFrom pre_from = OrbisBios::StartFrom::PlainList;
  if (s_game_path.empty() && !open_shelf)
  {
    std::string drive = tile_drive; // read before the jailbreak (above): after it /app0 does not lead to this app's folder
    if (drive.empty())
    {
      if (FILE* tf = fopen("/app0/disc-tile.txt", "r"))
      {
        char line[128] = {};
        if (fgets(line, sizeof(line), tf))
        {
          size_t n = strlen(line);
          while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' '))
            line[--n] = '\0';
          drive = line;
        }
        fclose(tf);
      }
    }
    if (!drive.empty() && OrbisDiscDrive::IsDrivePath(drive))
    {
      std::string why;
      if (!OrbisDiscDrive::WaitReady(drive, 10000, &why))
        printf("[disc] disc tile: %s: %s\n", drive.c_str(), why.c_str());
      else
      {
        const std::string serial = fe::ReadSerial(drive);
        std::string copy = serial.empty() ? std::string() : OrbisFindDiscCopy(serial, drive);
        // fix180 (owner): no copy under its own name or at the disc's size: any game of the shelf's folders with the disc's serial (any format, any size;
        // not a half-finished or damaged one: orbis-shims/OrbisDiscTileStart.h). NFS shares are left out (a large share takes long to read); the serial
        // cache keeps the scan quick for the rest.
        if (copy.empty() && !serial.empty())
        {
          const double t_scan = orbis_mono_seconds();
          fe::SetSerialCacheFile(OrbisDir("cache") + "/chd-serials.txt");
          std::vector<std::string> dirs;
          for (const std::string& dir : s_roots.dirs)
          {
            bool share = false;
            for (const OrbisNfs::ShareInfo& s : OrbisNfs::Shares())
              share = share || dir.compare(0, s.mount_point.size(), s.mount_point) == 0;
            if (!share)
              dirs.push_back(dir);
          }
          std::vector<orbis_disc::TileCandidate> cands;
          for (const fe::GameInfo& g : fe::ScanGames(dirs, s_roots.scan_subfolders))
          {
            orbis_disc::TileCandidate c;
            c.path = g.path;
            c.serial = g.serial.empty() ? fe::ReadSerial(g) : g.serial;
            c.unreadable = !g.damaged.empty();
            cands.push_back(c);
          }
          const auto exists = [](const std::string& p) { struct stat st = {}; return stat(p.c_str(), &st) == 0; };
          const std::string scanned = orbis_disc::PickTileCopy(cands, serial, exists);
          printf("[disc] disc tile: %s: no copy by its own name; the shelf's folders (%zu games, %zu folders) %s (%.0f ms)\n", serial.c_str(), cands.size(),
            dirs.size(), scanned.empty() ? "have no whole dump of it either" : ("have " + scanned).c_str(), (orbis_mono_seconds() - t_scan) * 1000.0);
          copy = scanned;
        }
        switch (orbis_disc::DecideTileStart(serial, copy))
        {
          case orbis_disc::TileStart::Copy:
            s_game_path = copy;
            pre_from = OrbisBios::StartFrom::DiscTile;
            printf("[disc] disc tile: %s holds %s: its copy %s starts (a tile press asks nothing)\n", drive.c_str(), serial.c_str(), copy.c_str());
            break;
          case orbis_disc::TileStart::Disc:
            s_game_path = drive;
            pre_from = OrbisBios::StartFrom::DiscTile;
            printf("[disc] disc tile: %s holds %s: no copy, so it starts from the drive (a tile press asks nothing)\n", drive.c_str(), serial.c_str());
            break;
          case orbis_disc::TileStart::Nothing:
            printf("[disc] disc tile: %s holds no PS2 game any more: the shelf opens\n", drive.c_str());
            break;
        }
        orbis_eventf("disc tile: %s %s", drive.c_str(), s_game_path.empty() ? "(nothing to start)" : s_game_path.c_str());
        fflush(stdout);
      }
    }
  }
  // 2.12 (swordpdf: "add a game from the shelf to the xmb"): a GAME tile (a copy of this app the helper made for one game of the shelf; its /app0/game-tile.txt, read
  // before the jailbreak, names the game). Started from the home screen it starts exactly that game, with no shelf: its settings under the game's name as from the
  // shelf, its serial and discs as from the shelf. A game that is not there (a USB drive that is out or late: /mnt drives get 5 x 0.4 s, the shares were mounted
  // above) or no game at all (a marker that names nothing PS5SX2 can start) says so in a notification and opens the shelf. After "back to the menu" (open_shelf)
  // the shelf opens as for a disc tile. No serial search, no USB renumbering: the exact path or nothing.
  if (s_game_path.empty() && !open_shelf && s_tile_is_game)
  {
    std::string why;
    bool good = fe::gametile::CheckLaunchPath(s_tile_game_path, &why, fe::IsDiscImageName);
    for (int attempt = 0; !good && why == "missing" && attempt < 5 && s_tile_game_path.compare(0, 5, "/mnt/") == 0; attempt++)
    {
      usleep(400000);
      good = fe::gametile::CheckLaunchPath(s_tile_game_path, &why, fe::IsDiscImageName);
    }
    if (good)
    {
      s_game_path = s_tile_game_path;
      s_game_tile_started = true;
      pre_from = OrbisBios::StartFrom::GameTile;
      printf("[tile] game tile: %s starts\n", s_game_path.c_str());
      orbis_eventf("game tile: %s starts", s_game_path.c_str());
    }
    else
    {
      printf("[tile] game tile: %s: %s: the shelf opens\n", s_tile_game_path.c_str(), why.c_str());
      orbis_eventf("game tile: %s: %s (the shelf opens)", s_tile_game_path.c_str(), why.c_str());
      char note[640];
      if (why == "invalid")
        snprintf(note, sizeof(note), "%s", fe::Tr(fe::Str::NotifyTileGameInvalid));
      else
        snprintf(note, sizeof(note), fe::Tr(fe::Str::NotifyTileGameMissing), fe::gametile::FileNameOf(s_tile_game_path).c_str());
      sys_notify(note);
    }
    fflush(stdout);
  }
  // vk-285-160 (AI-assisted): the disc-auto daemon ELF (ps5/disclaunch/disc_launch.c) found the ISO
  // for the disc in the drive and wrote its full path here.  Read and delete the file immediately
  // (it is always transient) so the next normal start uses the shelf.
  //
  // vk-285-160d: if disc-launch-exec.txt is also present the daemon wrote both files because
  // PS5SX2 was not already running when the disc was inserted; the disc watcher will soon consume
  // exec.txt and self-exec so PS5SX2 comes to the foreground.  Skip disc-launch.txt now to avoid
  // starting the game twice (once here in the background and again on the foreground boot).
  // Leave disc-launch.txt on disk; the disc watcher's self-exec boot will pick it up cleanly.
  // 2026-11-24: the watcher now starts that game from the shelf in this process instead of a self-exec (ProsperoDiscDump.cpp),
  // so the deferred file is read there, once the shelf is up; the self-exec stays for a shelf that isn't up (flag discselfexec).
  {
      OrbisDiscLogSignalFiles("at start"); // 2.11 (dumpxmb): which of the helper's files were there when this process started, and how old
      const std::string dlp = OrbisLogPath("disc-launch.txt");
      const std::string dep = OrbisLogPath("disc-launch-exec.txt");
      struct stat exec_st{};
      const bool exec_pending = stat(dep.c_str(), &exec_st) == 0;
      if (exec_pending) {
          printf("[boot] disc-launch: exec.txt present — self-exec imminent; deferring disc-launch.txt\n");
          fflush(stdout);
      } else if (s_game_tile_started) {
          // 2.12: a game tile starts the game it was made for; a note the helper left for a disc is not read now (the file stays for the next normal start)
          printf("[boot] disc-launch: a game tile started its game; disc-launch.txt is left for the next normal start\n");
          fflush(stdout);
      } else if (FILE* f = fopen(dlp.c_str(), "r")) {
          // 2.11 (dumpxmb): a note the helper left long ago (an app that never took it, a helper from before this check) must not start a game days later or take over a tile's start.
          struct stat dst0 {};
          const bool stale = fstat(fileno(f), &dst0) == 0 && orbis_disc::StaleLaunchFile(static_cast<long long>(time(nullptr)), static_cast<long long>(dst0.st_mtime));
          if (stale)
              printf("[boot] disc-launch: %s was written %lld s ago: left over, ignored\n", dlp.c_str(), static_cast<long long>(time(nullptr)) - static_cast<long long>(dst0.st_mtime));
          char buf[1024] = {};
          if (!stale && fgets(buf, sizeof(buf), f)) {
              // strip trailing newline / whitespace
              size_t n = strlen(buf);
              while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' '))
                  buf[--n] = '\0';
              if (n) {
                  struct stat dst {};
                  if (stat(buf, &dst) == 0) {
                      s_game_path = buf;
                      pre_from = OrbisBios::StartFrom::DiscLaunch;
                      printf("[boot] disc-launch: starting %s\n", buf);
                      fflush(stdout);
                      // vk-285-160d/e: write the autostart guard so the disc watcher (which starts
                      // after us) doesn't queue the same game a second time. The daemon puts the
                      // disc's serial on line 2 (dumps are named "Title (SERIAL).iso", so it can't
                      // be read off the file name).
                      char serial[64] = {};
                      if (fgets(serial, sizeof(serial), f)) {
                          size_t sn = strlen(serial);
                          while (sn && (serial[sn - 1] == '\n' || serial[sn - 1] == '\r' || serial[sn - 1] == ' '))
                              serial[--sn] = '\0';
                      }
                      if (serial[0]) {
                          if (FILE* af = fopen(OrbisLogPath("disc-autostart.txt").c_str(), "w")) {
                              fprintf(af, "%s %lld\n", serial, static_cast<long long>(time(nullptr)));
                              fclose(af);
                          }
                      }
                  } else {
                      printf("[boot] disc-launch: %s: stat failed (errno %d) — ignored\n", buf, errno);
                  }
              }
          }
          fclose(f);
          unlink(dlp.c_str());
      }
  }
  // PR #34 (Heyde Moura; AI-assisted port): the bootdisc flag (flags/bootdisc). A PS2 disc in a disc drive (a USB DVD or BD
  // drive on a PS5 without one of its own, or the PS5's drive) starts straight away, without the shelf, and plays from the
  // disc itself (orbis-shims/OrbisIOCtlSrc.cpp), as a PS2 starts the disc it holds. A disc-launch request above goes first
  // (it names a copy already made); with no PS2 disc in a drive the shelf opens as usual. The drives are looked at here
  // only, once, because the flag asks for it; the disc watcher (ProsperoDiscDump.cpp) then leaves the drive alone. Not
  // frontend_ran: a start that fails closes the app rather than coming back here in a loop.
  if (s_game_path.empty() && orbis_flag("bootdisc") && !open_shelf)
  {
    const std::vector<std::string> drives = OrbisDiscDrive::List();
    if (drives.empty())
      printf("[disc] bootdisc: no disc drive (/dev/cd0 to /dev/cd7); the shelf opens\n");
    for (const std::string& drive : drives)
    {
      std::string why;
      if (!OrbisDiscDrive::WaitReady(drive, 10000, &why))
      {
        printf("[disc] bootdisc: %s: %s\n", drive.c_str(), why.c_str());
        continue;
      }
      if (!OrbisDiscDumpClaim(drive))
      {
        printf("[disc] bootdisc: %s: its disc is being copied; not started from the drive\n", drive.c_str());
        continue;
      }
      const std::string serial = fe::ReadSerial(drive);
      if (serial.empty())
      {
        printf("[disc] bootdisc: %s: the disc in it isn't a PS2 game (no SYSTEM.CNF naming its executable)\n", drive.c_str());
        OrbisDiscDumpRelease(drive);
        continue;
      }
      s_game_path = drive;
      pre_from = OrbisBios::StartFrom::BootDisc;
      const char* shown = OrbisDiscDrive::SafeSerial(serial) ? serial.c_str() : "a PS2 game";
      printf("[disc] bootdisc: %s holds %s; starting it from the drive without the shelf\n", drive.c_str(), shown);
      orbis_eventf("bootdisc: starting the disc in %s (%s) without the shelf", drive.c_str(), shown);
      break;
    }
    fflush(stdout);
  }
  // 2.11: a last run that left the console's output at 119.88 Hz (the app's own switch, flag fg120; a crash, the console's menu)
  // is put back before the shelf draws; flag videoprobe asks the console about its output selectors. A marker file and a flag:
  // nothing happens, and VideoOut is not touched, without them.
  OrbisVideoOutBootCheck();
  // bioscheck: a start chosen without the shelf (a game or disc tile, the disc helper, bootdisc) needs a BIOS like the shelf's picks. Without one
  // it doesn't start: the shelf opens and asks (the open-source BIOS, or your own), and picking the open BIOS starts it from there.
  if (!s_game_path.empty())
  {
    const bool shelf_can_open = !orbis_flag("nofrontend") && !orbis_flag("nomenu");
    const OrbisBios::Verdict bios = orbis_bios_gate(pre_from, s_game_path, shelf_can_open);
    if (!bios.start)
    {
      if (pre_from == OrbisBios::StartFrom::BootDisc)
        OrbisDiscDumpRelease(s_game_path);
      s_game_path.clear();
      s_game_tile_started = false;
      if (!bios.to_shelf)
        orbis_exit_quietly(0);
    }
  }
  orbis_boot_phase("shelf starting (its game scan and first frame are timed in its own [frontend] lines)");
  if (s_game_path.empty() && !orbis_flag("nofrontend") && !orbis_flag("nomenu"))
    s_game_path = orbis_frontend_run(orbis_frontend_paths(!orbis_flag("nocoverdl")), ORBIS_BUILD_TAG, &frontend_ran);
#endif
#ifdef ORBIS_VULKAN
  // vk-285-53: the system's launch screen (sce_sys/pic1.dds) covers the app until it is hidden. The
  // shelf hides it on its first frame; without the shelf this does, before the plain list or the game.
  orbis_hide_splash();
#endif
  orbis_boot_log_release("after the shelf"); // vk-285-113
#ifdef PS5SX2_ACHIEVEMENTS
  OrbisAchievementsWaitForLogin();
  OrbisAchievementsStopBrowser(); // pr9n: the shelf's achievement list isn't needed now (was: wait out its requests)
#endif
  if (s_game_path.empty() && !frontend_ran)
  {
    // 2026-10-16: with games folders set, the plain list reads those (and the NFS shares) only, each flat, not games/ and /data/PCSX2.
    if (s_roots.only_set)
    {
      extern std::string orbis_select_game_dirs(const std::vector<std::string>& dirs, const char* top_dir, const char* build_tag);
      s_game_path = orbis_select_game_dirs(s_roots.dirs, "/data/PCSX2", ORBIS_BUILD_TAG);
    }
    else
      s_game_path = orbis_select_game(OrbisDir("games").c_str(), "/data/PCSX2", ORBIS_BUILD_TAG); // vk-285-33: games/ too
  }
  if (s_game_path.empty())
  {
    // vk-285-109: no game to start (none found, or none picked). This fell back to games/Ratchet & Clank.iso,
    // which failed wherever that file isn't ("VM init failed"), and the process then aborted on its way out:
    // the signal 6 crashes in the testers' logs (vk-285-71 to 105, consoles with no image visible at start,
    // e.g. games only on a USB drive not mounted yet). Now it says so and closes without the crash.
    printf("[boot] no game to start: closing\n");
    orbis_eventf("no game to start (no disc image found, or none picked): the app closed");
    sys_notify(fe::Tr(fe::Str::NotifyNoGame));
    orbis_exit_quietly(0);
  }
  // 2.11 (dumpxmb): a game is chosen (the shelf's pick, disc-launch.txt, a tile, bootdisc, the plain list, the system menu): from here on the disc helper's
  // disc-launch-exec.txt does not kill it by re-executing the app (ProsperoDiscDump.cpp; flag discexec brings the old behaviour back).
  // bioscheck: the last look, whatever chose the game (the shelf asks on its own; the plain list doesn't). Not started: back to the shelf (it
  // asks) when the shelf ran, else closed with a notification.
  {
    const OrbisBios::Verdict bios = orbis_bios_gate(frontend_ran ? OrbisBios::StartFrom::Shelf : OrbisBios::StartFrom::PlainList, s_game_path, false);
    if (!bios.start)
    {
      if (!bios.notify)
      {
        char msg[640];
        snprintf(msg, sizeof(msg), fe::Tr(fe::Str::NotifyNoBios), (orbis_bios_dir_shown() + "/").c_str());
        sys_notify(msg);
      }
      if (frontend_ran || s_game_tile_started)
        orbis_restart_to_menu();
      orbis_exit_quietly(1);
    }
    if (s_bios_open)
    {
      // The open BIOS: PCSX2 looks in its folder only (FindBiosImage takes it there; the BIOS by region below finds no other).
      s_own_bios_dir_shown = orbis_bios_dir_shown() + "/";
      EmuFolders::Bios = s_open_bios_dir;
      g_orbis_bios_only = true;
      printf("[bios] this start uses %s: BIOS folder %s\n", OrbisBios::kOpenBiosName, EmuFolders::Bios.c_str());
      orbis_eventf("BIOS: %s (no BIOS of the player's own; chosen in PS5SX2/OpenBios)", OrbisBios::kOpenBiosName);
      fflush(stdout);
    }
  }
  OrbisDiscNoteGameStarting("main-boot: a game is chosen");
  // fix180 (tester on 180: back from a disc game the shelf showed the first entry): the shelf picks the game played last (lastgame.txt). A game from a
  // drive is "disc:<serial>" (the shelf picks a copy of that disc, or the drive's entry when it comes); any other start its file name, as the shelf writes.
  if (!s_game_path.empty() && s_game_path != kOrbisSystemMenuPath)
  {
    std::string last;
    if (OrbisDiscDrive::IsDrivePath(s_game_path))
    {
      const std::string serial = fe::ReadSerial(s_game_path);
      if (OrbisDiscDrive::SafeSerial(serial))
        last = "disc:" + serial;
    }
    else
      last = s_game_path.substr(s_game_path.rfind('/') + 1);
    if (!last.empty())
      if (FILE* lf = fopen("/data/PCSX2/lastgame.txt", "w"))
      {
        fprintf(lf, "%s\n", last.c_str());
        fclose(lf);
        printf("[boot] last game for the shelf: %s\n", last.c_str());
      }
  }
  // 2026-10-08 (AI-assisted; testers asked for the PS2's own boot and menu): the sheet's "PS2 system menu" (fe_ps5.h
  // kOrbisSystemMenuPath): no disc, so VMManager boots the BIOS into its menu (AutoDetectSource: an empty file name is
  // CDVD_SourceType::NoDisc); gs.ini's settings, no game's file. Needs proper testing on the console.
  const bool system_menu = s_game_path == kOrbisSystemMenuPath;
  [[maybe_unused]] std::string web_stem, web_serial; // 2.11: for the settings page, which lists a game played from a drive (no file of its list) by them
  if (system_menu)
  {
    s_game_path.clear();
    s_game_ini_path.clear();
    s_game_image_path.clear();
    printf("[boot] the PS2 system menu (no disc); settings: gs.ini only\n");
    orbis_eventf("game start: the PS2 system menu (no disc) | all games (gs.ini): %s", orbis_ini_summary("/data/PCSX2/gs.ini").c_str());
    fflush(stdout);
  }
  else
  {
    // vk-285-32: its settings file, named after the image without the extension.
    std::string stem = s_game_path.substr(s_game_path.rfind('/') + 1);
    const size_t dot = stem.rfind('.');
    if (dot != std::string::npos && dot > 0)
      stem.erase(dot);
    // PR #34: a game played from a drive ("/dev/cd1"): its settings file named after the disc's serial (checked fit for a
    // file name), so each game put in the drive keeps its own. The disc watcher leaves the drive alone from here on.
    // 2.11: settings/<serial>.ini still when that file is there (2.04 to 2.10 named every disc's file so); else the name the disc's copy
    // in games/ gets ("Title (SERIAL)"), so the copy, once the shelf has made it, starts with the settings the disc had, and the settings
    // page (which found no game for a disc and showed another one's) lists the disc's game under it.
    if (OrbisDiscDrive::IsDrivePath(s_game_path))
    {
      if (!OrbisDiscDumpClaim(s_game_path))
        printf("[disc] %s: started while its disc is being copied: both read the drive\n", s_game_path.c_str());
      const std::string serial = fe::ReadSerial(s_game_path);
      const bool safe = OrbisDiscDrive::SafeSerial(serial);
      if (safe)
      {
        // gamedb (2026-10-30): the rule is fe::DiscSettingsStem's, which the shelf's disc entry uses for the file its sheet writes.
        stem = fe::DiscSettingsStem(serial, OrbisDiscSettingsStem(serial),
          [](const std::string& s) { return access(("/data/PCSX2/settings/" + s + ".ini").c_str(), F_OK) == 0; });
        web_serial = serial;
      }
      else
        stem = "Disc drive " + stem;
      printf("[disc] game from the drive %s: %s; its settings file is settings/%s.ini\n", s_game_path.c_str(),
        safe ? serial.c_str() : serial.empty() ? "no serial read" : "a serial unfit for a file name (not used)", stem.c_str());
    }
    web_stem = stem;
    s_game_ini_path = "/data/PCSX2/settings/" + stem + ".ini";
    s_game_image_path = s_game_path; // 2026-11-24: the game's built-in settings (orbis_apply_game_defaults) go by its serial
  }
#ifdef ORBIS_VULKAN
  if (!system_menu)
    orbis_web_now_playing(s_game_path, web_stem, web_serial); // vk-285-50: the page marks it and applies its changes live
  // 2.31: the in-game menu: the same game's files, and its fonts made meanwhile (fe_ps5.cpp, on a thread of its own).
  s_ingame_path = s_game_path;
  s_ingame_stem = system_menu ? std::string() : web_stem;
  s_ingame_serial = web_serial;
  if (!orbis_flag("noingamemenu"))
    orbis_ingame_prepare(orbis_frontend_paths(false));
#endif
  if (!system_menu)
  {
    printf("[boot] game: %s\n[boot] game settings: %s (%s)\n", s_game_path.c_str(), s_game_ini_path.c_str(),
      access(s_game_ini_path.c_str(), F_OK) == 0 ? "found" : "none");
    fflush(stdout);
    // Test build 1 (vk-285-55): where the image is, when it isn't in games/ (a USB drive, say).
    const std::string dir = s_game_path.substr(0, s_game_path.rfind('/'));
    const std::string from = dir == OrbisDir("games") ? std::string() : " (from " + dir + ")";
    orbis_eventf("game start: %s%s | its settings: %s | all games (gs.ini): %s", // vk-285-51
      s_game_path.substr(s_game_path.rfind('/') + 1).c_str(), from.c_str(), orbis_ini_summary(s_game_ini_path).c_str(),
      orbis_ini_summary("/data/PCSX2/gs.ini").c_str());
  }
  // 2026-10-05 (AI-assisted): rich toasts (RetroAchievements' login and game summary) wait for the game's first 12 s:
  // sent in its first seconds, they showed without their pictures (orbis-shims/ProsperoNotify.cpp, the pacing).
  OrbisNotifyHold(12);
#ifdef ORBIS_VULKAN
  if (g_orbis_test_build > 0 && orbis_flag("testmark")) // 2.41 (owner: "no need to add a testing watermark"): only with flags/testmark
  {
    // Test build 1 (vk-285-55): the watermark over the game (GSRenderer.cpp OrbisWatermark):
    // TESTING and the build, faint, in the middle of the screen; vk-285-105: the Discord note under them.
    const std::string label = orbis_build_label(), note = orbis_test_note();
    const bool wm = orbis_frontend_watermark("TESTING", label.c_str(), note.c_str(), 0.20f, 0.45f, g_orbis_watermark,
      g_orbis_watermark_w, g_orbis_watermark_h);
    printf("[boot] testing watermark: %s (%dx%d)\n", wm ? "ready" : "no font", g_orbis_watermark_w, g_orbis_watermark_h);
    fflush(stdout);
  }
#endif

  // vk-285-118 (AI-assisted): PS5SX2/Renderer per game (or for all games in gs.ini): Hardware or Software, read at game
  // start (the renderer can't change while a game runs here). Software renders on the CPU and GSDeviceVK presents it, as
  // swgl does; PCSX2's own EmuCore/GS/Renderer=13 in those files means the same. Unset: the flags decide, as before.
  bool sw_by_setting = false;
  {
    MemorySettingsInterface peek;
    orbis_apply_gs_ini(peek, true);
    std::string r;
    peek.GetStringValue("PS5SX2", "Renderer", &r);
    const int pcsx2_renderer = peek.GetIntValue("EmuCore/GS", "Renderer", -1);
    if (r == "Software" || r == "software" || r == "sw" || (r.empty() && pcsx2_renderer == static_cast<int>(GSRendererType::SW)))
    {
      g_sw_renderer = true;
      sw_by_setting = true;
    }
    else if ((r == "Hardware" || r == "hardware" || r == "hw") && g_sw_renderer)
    {
      g_sw_renderer = false;
#ifdef ORBIS_VULKAN
      orbis_vk_environment(); // the hardware renderer's driver variables, which the sw_renderer flag left out
#endif
    }
    if (!r.empty() || pcsx2_renderer >= 0)
    {
      printf("[boot] renderer: %s (PS5SX2/Renderer=%s, EmuCore/GS/Renderer=%d)\n", g_sw_renderer ? "software" : "hardware",
        r.empty() ? "(unset)" : r.c_str(), pcsx2_renderer);
      fflush(stdout);
    }
  }
  g_orbis_sw_on_gl = g_sw_renderer && (orbis_flag("swgl") || sw_by_setting);
  // SW path: CPU GSDeviceOrbis + debug overlay presents, unless swgl (GSDeviceOGL presents the SW frames).
  if (g_sw_renderer && !g_orbis_sw_on_gl) g_use_gl_renderer = false;
  g_no_speedhacks = orbis_flag("nospeedhacks");
  g_vu_interp = orbis_flag("vuinterp");
  g_ee_interp = orbis_flag("eeinterp");
  g_iop_interp = orbis_flag("iopinterp");
  EmuConfig.GS.Renderer = (g_use_gl_renderer && !g_sw_renderer) ? ORBIS_GPU_RENDERER : GSRendererType::SW;
  EmuConfig.GS.SWExtraThreads = g_sw_renderer ? 4 : 2;

  {
    std::unique_lock<std::mutex> lock = Host::GetSettingsLock();
#ifndef PS5SX2_ACHIEVEMENTS
    Host::Internal::SetBaseSettingsLayer(&s_base_si);
#endif
    Host::Internal::SetGameSettingsLayer(&s_game_si, lock);
    Host::Internal::SetInputSettingsLayer(&s_input_si, lock);
  }
  printf("[boot] settings layers installed\n");
  fflush(stdout);
  ps5::debug::set_line(2, "settings layers installed");

  // Orbis: run the interpreters for now. The x86 JIT dispatcher generation
  // crashes in the bigapp (likely JIT/RWX or code-cache allocation), so boot
  // the VM with the interpreter paths first. These must be set through the
  // settings interface because VMManager::Initialize -> ApplySettings()
  // reloads EmuConfig from the settings layers (defaults re-enable rec).
    s_base_si.SetBoolValue("EmuCore/CPU/Recompiler", "EnableEE", !g_ee_interp);
    s_base_si.SetBoolValue("EmuCore/CPU/Recompiler", "EnableIOP", !g_iop_interp);
    s_base_si.SetBoolValue("EmuCore/CPU/Recompiler", "EnableVU0", !g_vu_interp);
    s_base_si.SetBoolValue("EmuCore/CPU/Recompiler", "EnableVU1", !g_vu_interp);
    // Orbis: fastmem crashes in memReset on PS5 (pc=0 in a spawned thread;
    // likely mprotect/VirtualAlloc-style reservation or a startup race).
    // Keep off until that init path is diagnosed. See eerec-58.
    // vk-285-64: the cause was the area itself -- views of the guest pages need memory that can be
    // mapped twice, and the area was flexible memory (or nothing). With the guest's data in direct
    // memory the area is a reservation filled with direct mappings (common/Linux/LnxHostSys.cpp);
    // on with the flag file fastmem.
    s_base_si.SetBoolValue("EmuCore/CPU/Recompiler", "EnableFastmem", orbis_flag("fastmem"));
    printf("[boot] fastmem %s\n", orbis_flag("fastmem") ? "on (flag fastmem)" : "off");
    s_base_si.SetBoolValue("EmuCore/CPU/Recompiler", "EnableEECache", false);
    s_base_si.SetBoolValue("EmuCore/Speedhacks", "WaitLoop", true);
    s_base_si.SetBoolValue("EmuCore/Speedhacks", "IntcStat", true);
    s_base_si.SetBoolValue("EmuCore/Speedhacks", "vu1Instant", !g_no_speedhacks);
    s_base_si.SetBoolValue("EmuCore/Speedhacks", "vuFlagHack", !g_no_speedhacks);
    s_base_si.SetBoolValue("EmuCore/Speedhacks", "vuThread", false);
  s_base_si.SetIntValue("EmuCore/GS", "Renderer", (s32)((g_use_gl_renderer && !g_sw_renderer) ? ORBIS_GPU_RENDERER : GSRendererType::SW));
  s_base_si.SetIntValue("EmuCore/GS", "extrathreads", g_sw_renderer ? 4 : 2); // eerec-285: PCSX2's key; "SWExtraThreads" never applied
  s_base_si.SetStringValue("EmuCore", "Filename", s_game_path.c_str()); // vk-285-30: the selector's pick
  // vk-285-72: a USB keyboard on the PS2's USB port 1 and a USB mouse on port 2, fed from the PS5's own
  // (orbis-shims/ProsperoKbdMouse.cpp), for the games that take them (Half-Life, Unreal Tournament, the
  // online games' chat). The flag file nousbkbm leaves both ports empty; a game's settings file can set
  // USB1/Type or USB2/Type itself (None to take one off).
  if (!orbis_flag("nousbkbm"))
  {
    s_base_si.SetStringValue("USB1", "Type", "hidkbd");
    s_base_si.SetStringValue("USB2", "Type", "hidmouse");
  }
  printf("[boot] USB keyboard and mouse %s\n", orbis_flag("nousbkbm") ? "off (flag nousbkbm)" : "on ports 1 and 2");
  // vk-285-141 (AI-assisted): the controller's microphone as a PS2 USB microphone (orbis-shims/ProsperoMic.cpp captures it,
  // ProsperoAudio.cpp hands it to PCSX2's USB microphone). PS5SX2/Microphone, the game's file or gs.ini: auto (the default:
  // on for the games that won't start without one: Lifeline, Operator's Side), 0 off, 1 a USB microphone (PCSX2's
  // "singstar" device as Logitech's), 2 a USB headset (Logitech's; what the game sends its speaker plays nowhere). It takes
  // the PS2's USB port 2, the mouse's; a game's own USB2/Type still wins.
  {
    MemorySettingsInterface peek = s_base_si;
    orbis_apply_gs_ini(peek, true);
    const std::string mode = peek.GetStringValue("PS5SX2", "Microphone", "auto");
    const std::string serial = fe::ReadSerial(s_game_path);
    static const char* const needs_mic[] = {"SLUS-20848", "SCPS-15038", "SCPS-15039", "SCPS-19213"};
    bool needs = false;
    for (const char* s : needs_mic)
      needs = needs || serial == s;
    const int mic = mode == "1" ? 1 : mode == "2" ? 2 : mode == "0" ? 0 : (needs ? 1 : 0);
    if (mic == 1)
    {
      s_base_si.SetStringValue("USB2", "Type", "singstar");
      s_base_si.SetUIntValue("USB2", "singstar_subtype", 1u); // MIC_LOGITECH: one microphone, Logitech's USB IDs
      s_base_si.SetStringValue("USB2", "singstar_input_device_name", "DualSense");
    }
    else if (mic == 2)
    {
      s_base_si.SetStringValue("USB2", "Type", "headset");
      s_base_si.SetStringValue("USB2", "headset_input_device_name", "DualSense");
    }
    printf("[boot] microphone: %s (PS5SX2/Microphone %s, serial %s%s)\n",
      mic == 1 ? "a USB microphone on USB port 2" : mic == 2 ? "a USB headset on USB port 2" : "off", mode.c_str(),
      serial.empty() ? "unknown" : serial.c_str(), needs ? ", a game that needs one" : "");
    fflush(stdout);
  }
  // GitHub #37 (2.41, AI-assisted): PS5SX2/CVifUnpack, the game's file or gs.ini: auto (the default: on for Mafia, whose geometry the
  // SSE unpack loop corrupts on the PS5 while the C unpackers draw it right: reporter's PAL German SLES-52279, the other releases
  // taken to be the same code), 1 on, 0 off. On: every VIF unpack of the game through the C unpackers (pcsx2/Vif_Unpack.cpp), what
  // the global flag cvif does for all games; it costs a little speed. Read once, before the game starts.
  {
    extern bool g_orbis_cvif_game;
    MemorySettingsInterface peek = s_base_si;
    orbis_apply_gs_ini(peek, true);
    const std::string mode = peek.GetStringValue("PS5SX2", "CVifUnpack", "auto");
    const std::string serial = fe::ReadSerial(s_game_path);
    static const char* const needs_cvif[] = {"SLES-52278", "SLES-52279", "SLES-52280", "SLES-52281", "SLES-52282", "SLUS-20671"};
    bool needs = false;
    for (const char* s : needs_cvif)
      needs = needs || serial == s;
    g_orbis_cvif_game = mode == "1" || mode == "true" ? true : mode == "0" || mode == "false" ? false : needs;
    if (g_orbis_cvif_game || mode != "auto")
      printf("[boot] VIF unpacking: %s (PS5SX2/CVifUnpack %s, serial %s%s)\n", g_orbis_cvif_game ? "the C unpackers" : "the SSE unpackers",
        mode.c_str(), serial.empty() ? "unknown" : serial.c_str(), needs ? ", a game whose geometry needs them" : "");
    fflush(stdout);
  }
  // live-7 (AI-assisted): swordpdf: a PAL disc's "PlayStation 2" logo came out scrambled on full boot with his only BIOS, a
  // USA one; a European BIOS fixed it ("the fix was the region bios"; the logo on the disc is encrypted per region, as on a
  // real PS2). When the BIOS folder holds BIOSes of several regions, the one matching the game's region (from its serial)
  // is used for that game; the configured one (Filenames/BIOS, else the one PCSX2 would pick) when it already matches or
  // there's no match. Its own .nvm keeps each BIOS's settings. PS5SX2/BiosByRegion=false turns it off.
  {
    MemorySettingsInterface peek = s_base_si;
    orbis_apply_gs_ini(peek, true);
    const bool on = peek.GetBoolValue("PS5SX2", "BiosByRegion", true);
    const bool disc_game = !s_game_path.empty() &&
      !(s_game_path.size() > 4 && strcasecmp(s_game_path.c_str() + s_game_path.size() - 4, ".elf") == 0);
    const std::string serial = disc_game ? fe::ReadSerial(s_game_path) : std::string();
    // the BIOS region (BiosTools' numbering: 0 Japan, 1 USA, 2 Europe, 4 Asia, 6 China) a serial's prefix asks for
    int want = -1;
    if (serial.size() >= 4)
    {
      const std::string p = serial.substr(0, 4);
      if (p == "SLUS" || p == "SCUS" || p == "PBPX" || p == "LSP-")
        want = 1;
      else if (p == "SLES" || p == "SCES" || p == "SCED" || p == "SLED")
        want = 2;
      else if (p == "SLPM" || p == "SLPS" || p == "SCPS" || p == "SCPM" || p == "SCAJ" || p == "SLAJ")
        want = (p == "SCAJ" || p == "SLAJ") ? 4 : 0;
      else if (p == "SCKA" || p == "SLKA")
        want = 4;
      else if (p == "SCCS")
        want = 6;
    }
    if (on && want >= 0)
    {
      struct Found { std::string rel; u32 region; std::string zone; };
      std::vector<Found> found;
      FileSystem::FindResultsArray results;
      if (FileSystem::FindFiles(EmuFolders::Bios.c_str(), "*", FILESYSTEM_FIND_FILES | FILESYSTEM_FIND_RECURSIVE, &results))
      {
        for (const FILESYSTEM_FIND_DATA& fd : results)
        {
          if (fd.Size < 4u * 1024 * 1024 || fd.Size > 8u * 1024 * 1024)
            continue;
          u32 version = 0, region = 0;
          std::string description, zone;
          if (!IsBIOS(fd.FileName.c_str(), version, description, region, zone))
            continue;
          if (description == OrbisBios::kOpenBiosName) // bioscheck: OpenPS2BIOS (USA by its ROMVER) is no region's BIOS to switch to
            continue;
          std::string rel = fd.FileName;
          if (rel.compare(0, EmuFolders::Bios.size() + 1, EmuFolders::Bios + "/") == 0)
            rel = rel.substr(EmuFolders::Bios.size() + 1);
          found.push_back({rel, region, zone});
        }
      }
      const std::string configured = peek.GetStringValue("Filenames", "BIOS", "");
      const Found* current = nullptr;
      for (const Found& f : found)
        if (!configured.empty() && f.rel == configured)
          current = &f;
      if (!current && !found.empty())
        current = &found.front(); // roughly what PCSX2 picks with none configured
      const Found* match = nullptr;
      if (current && static_cast<int>(current->region) == want)
        match = current;
      for (const Found& f : found)
        if (!match && static_cast<int>(f.region) == want)
          match = &f;
      if (match && (!current || match != current))
      {
        s_base_si.SetStringValue("Filenames", "BIOS", match->rel.c_str());
        printf("[boot] BIOS by region: %s is a %s game, using %s (%s) instead of %s\n", serial.c_str(), match->zone.c_str(),
          match->rel.c_str(), match->zone.c_str(), current ? (current->rel + " (" + current->zone + ")").c_str() : "none");
      }
      else
      {
        printf("[boot] BIOS by region: %s wants region %d; %s (%zu BIOS file%s in %s)\n", serial.c_str(), want,
          match ? ("already using " + match->rel).c_str() : "no BIOS of that region, keeping the configured one",
          found.size(), found.size() == 1 ? "" : "s", EmuFolders::Bios.c_str());
      }
    }
    else
    {
      printf("[boot] BIOS by region: %s\n", !on ? "off (PS5SX2/BiosByRegion)" : serial.empty() ? "no disc serial" : "region unknown for this serial");
    }
    fflush(stdout);
  }
#ifdef ORBIS_VULKAN
  // live-9 (AI-assisted; swordpdf: "just have this setting be the standard for rac1 for everyone"): Ratchet & Clank (1) gets the
  // setup that held 60 fps / 100% at its heavy spot on his base PS5 (fw 4.03, 2026-10-10; claude/rac1-base-ps5.md), where the
  // frame passed 4400 draws and became two submissions (the second waits for a vblank on that firmware): a 4800-draw
  // submission budget (GSDeviceVK.cpp; flags/vk_drawbudget still wins), the driver's recorder thread (PS5VK_RECORD_THREAD, as
  // the flag file vk_recordthread) with its batched hand-off (the driver's live flag file vk_recbatch), and pin=3's thread
  // layout EE 2, GS 6, VU 4, recorder 8, queue 10 (GSRenderer.cpp; any pin key in live.ini replaces it). Resolution, frame
  // generation and the rest stay the user's. The vk_recbatch file is made for the game and removed again at the next start of
  // another game (the marker logs/auto-vk_recbatch.txt says it was made here); one the user made stays. PS5SX2/GameTuning=false
  // (gs.ini or the game's file) turns it off.
  {
    MemorySettingsInterface peek = s_base_si;
    orbis_apply_gs_ini(peek, true);
    const bool on = peek.GetBoolValue("PS5SX2", "GameTuning", true);
    const bool disc_game = !s_game_path.empty() &&
      !(s_game_path.size() > 4 && strcasecmp(s_game_path.c_str() + s_game_path.size() - 4, ".elf") == 0);
    const std::string serial = disc_game ? fe::ReadSerial(s_game_path) : std::string();
    static const char* const rac1[] = {"SCUS-97199", "SCES-50916", "SCAJ-20001", "SCPS-15037",  // the releases
                                       "SCED-50916", "SCED-51075", "SCUS-97209", "SCUS-97240"}; // their demos
    bool is_rac1 = false;
    for (const char* s : rac1)
      is_rac1 = is_rac1 || serial == s;
    const std::string recbatch = OrbisDir("flags") + "/vk_recbatch";
    const std::string marker = OrbisLogPath("auto-vk_recbatch.txt");
    const bool tune = on && is_rac1 && !g_sw_renderer && !OrbisDriverIsRADV();
    // vk-285-325: with RADV, the thread layout only: the draw budget and the recorder thread are ps5vk's, the layout of the EE, GS
    // and VU threads is not (RADV's own threads are not in it).
    const bool tune_radv = on && is_rac1 && !g_sw_renderer && OrbisDriverIsRADV();
    // 2026-11-24: its EE, GS and VU CPUs only: the recorder 8 and queue 10 were ps5vk's threads, and RADV's recording thread is now
    // in the layout too (the default below, CPU 0: on CPU 8, in the other group of cores, it cost SotC ~3% with dips).
    if (tune_radv)
      setenv("PS5SX2_PIN_LAYOUT", "2 6 4 -1 -1", 0);
    // 2026-11-24 (AI-assisted; SotC goptimize, owner: "they all run amazingly" with the pins on 3 more games): with RADV, every game
    // gets the thread layout EE 2, GS 6, VU 4: a core each, all three in the first group of four cores (one L3). SotC at its heavy
    // spot: 94% speed unpinned, 99.7% with it (EE 4 / GS 8 / VU 10, across the groups: 74%). PS5SX2/ThreadLayout (gs.ini or the
    // game's file): "auto" (the default), "off", or three CPUs "ee gs vu"; a pin key in live.ini still wins (GSRenderer.cpp).
    // PS5SX2/RecorderCpu: the CPU RADV's recording thread runs on (orbis_recorder_cpu: unset is CPU 0 with this layout, in the same
    // group of cores; "off" anywhere). PS5SX2/KeepCoresFree: every other thread off the layout's cores.
    if (OrbisDriverIsRADV() && !g_sw_renderer)
    {
      // gs.ini and then the game's own file (peek): unset or "auto" is the default layout.
      const std::string layout = peek.GetStringValue("PS5SX2", "ThreadLayout", "");
      // RADV's recording thread (orbis_recorder_cpu), decided again with the game's file. The game's device is made after this,
      // so the driver's thread starts there; the app's layout pins it too (radv_ps5_recorder_thread) and keeps its core free.
      const int rec = orbis_recorder_cpu(peek.GetStringValue("PS5SX2", "RecorderCpu", ""), layout, true);
      if (rec >= 0)
        setenv("RADV_PS5_RECORD_CPU", std::to_string(rec).c_str(), 1);
      else
        unsetenv("RADV_PS5_RECORD_CPU");
      int ee = 2, gs = 6, vu = 4;
      const bool custom = sscanf(layout.c_str(), "%d %d %d", &ee, &gs, &vu) == 3;
      if (layout.empty() || layout == "auto" || custom)
      {
        char b[64];
        snprintf(b, sizeof(b), "%d %d %d %d -1", ee, gs, vu, rec);
        setenv("PS5SX2_PIN_LAYOUT", b, 0); // a game's own layout (R&C1's, above) stays
      }
      // PS5SX2/KeepCoresFree (gs.ini or the game's file; default off while it is benched): every other thread of the app off the
      // layout's cores, as live.ini's pin_all=1.
      const bool keep_free = peek.GetBoolValue("PS5SX2", "KeepCoresFree", false);
      if (keep_free)
        setenv("PS5SX2_PIN_ALL", "1", 1);
      else
        unsetenv("PS5SX2_PIN_ALL");
      const char* const pins = getenv("PS5SX2_PIN_LAYOUT");
      printf("[boot] thread layout: %s (\"ee gs vu recorder queue\"; PS5SX2/ThreadLayout %s); RADV's recording thread: %s; other "
             "threads %s (PS5SX2/KeepCoresFree)\n",
        pins ? pins : "none", layout.empty() ? "unset: auto" : layout.c_str(),
        rec >= 0 ? ("cpu " + std::to_string(rec)).c_str() : "anywhere (PS5SX2/RecorderCpu off, or not the default layout)",
        keep_free ? "kept off the layout's cores" : "anywhere else");
      fflush(stdout);
    }
    struct stat st;
    if (tune)
    {
      setenv("PS5SX2_DRAW_BUDGET", "6000", 0); // live-10: 4800 -> 6000 (a view past 4800, "still the same issue"); the words guard in GSDeviceVK.cpp
      setenv("PS5VK_RECORD_THREAD", "1", 0);
      setenv("PS5SX2_PIN_LAYOUT", "2 6 4 8 10", 0);
      if (stat(recbatch.c_str(), &st) != 0)
      {
        if (FILE* f = fopen(recbatch.c_str(), "w"))
        {
          fclose(f);
          if (FILE* m = fopen(marker.c_str(), "w"))
          {
            fprintf(m, "flags/vk_recbatch made for %s at start; removed at the next start of another game\n", serial.c_str());
            fclose(m);
          }
        }
      }
    }
    else if (stat(marker.c_str(), &st) == 0)
    {
      unlink(recbatch.c_str());
      unlink(marker.c_str());
    }
    printf("[boot] game tuning: %s\n", tune ? "Ratchet & Clank (draw budget 6000, recorder thread + vk_recbatch, thread layout 2 6 4 8 10)" :
      tune_radv ? "Ratchet & Clank (thread layout EE 2 GS 6 VU 4; its draw budget and recorder thread setting are ps5vk's)" :
      !on ? "off (PS5SX2/GameTuning)" :
      s_game_defaults_name ? "Shadow of the Colossus (its built-in settings: the [boot] game defaults line)" : "none for this game");
    fflush(stdout);
  }
#endif
  // 2026-10-05 (AI-assisted; swordpdf: the network adapter on for every game, after a tester went online in Resident Evil
  // Outbreak with SOCOM II's lines): the PS2's network adapter as SOCOM II's file sets it (claude/socom2-online.md):
  // PCSX2's sockets backend on the console's own connection, its DHCP server giving the game an address, and the DNS the
  // PS5 uses (pcsx2/DEV9/AdapterUtils.cpp GetDNS). DEV9's receive thread starts only once a game sends (net.cpp), so games
  // that never use the network don't pay for it. gs.ini, a game's file or the sheet's Network adapter row
  // (DEV9/Eth/EthEnable=false) turn it off; so does the flag file nonetwork, for every game.
  if (!orbis_flag("nonetwork"))
  {
    s_base_si.SetBoolValue("DEV9/Eth", "EthEnable", true);
    s_base_si.SetStringValue("DEV9/Eth", "EthApi", "Sockets");
    s_base_si.SetStringValue("DEV9/Eth", "EthDevice", "Auto");
    s_base_si.SetBoolValue("DEV9/Eth", "InterceptDHCP", true);
  }
  printf("[boot] PS2 network adapter %s\n", orbis_flag("nonetwork") ? "off (flag nonetwork)" : "on by default (sockets, DHCP)");
  // vk-285-140 (AI-assisted): USB guitars and pads the PS5 doesn't take as controllers (orbis-shims/ProsperoUsbPad.cpp). Started
  // here so that a guitar plugged in before the game can make PS2 port 1 a Guitar below (up to a second's wait for it).
  bool guitar_game = false;
  bool buzz_game = false; // (AI-assisted) a Buzz! game: the game database's titles all start "Buzz!"
  {
    // vk-285-142: in a Guitar Hero / Rock Band game a USB device known only by its reports' shape is taken as a guitar.
    fe::GameInfo gi;
    gi.path = s_game_path;
    gi.serial = fe::ReadSerial(s_game_path);
    const size_t slash = s_game_path.rfind('/');
    gi.title = s_game_path.substr(slash == std::string::npos ? 0 : slash + 1);
    fe::ApplyGameDbTitle(gi);
    std::string low = gi.title + " " + s_game_path;
    for (char &ch : low)
      ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    guitar_game = low.find("guitar hero") != std::string::npos || low.find("rock band") != std::string::npos ||
                  low.find("band hero") != std::string::npos;
    buzz_game = low.find("buzz!") != std::string::npos;
    OrbisUsbPadSetGuitarHint(guitar_game);
    printf("[boot] USB pads: %s (\"%s\")\n", guitar_game ? "a Guitar Hero or Rock Band game" : "not a guitar game", gi.title.c_str());
  }
  // (AI-assisted) the Buzz! buzzers: PS5SX2/Buzz, the game's file or gs.ini: auto (the default: on for a Buzz! game), 0 off,
  // 1 on. PCSX2's Buzz device (4 buzzers on one USB device) goes on the PS2's USB port 1, the keyboard's; a game's own
  // USB1/Type still wins. Player 1's controller is buzzer 1 and the other logged-in users' controllers buzzers 2 to 4 (the
  // users block below); they press only the buzzers then. Takes a restart of the game. Needs proper testing on a console.
  {
    MemorySettingsInterface peek = s_base_si;
    orbis_apply_gs_ini(peek, true);
    const std::string mode = peek.GetStringValue("PS5SX2", "Buzz", "auto");
    const bool want = mode == "1" || mode == "true" || (mode != "0" && mode != "false" && buzz_game);
    if (want)
      s_base_si.SetStringValue("USB1", "Type", "BuzzDevice");
    MemorySettingsInterface after = s_base_si;
    orbis_apply_gs_ini(after, true);
    const bool on = after.GetStringValue("USB1", "Type", "") == "BuzzDevice" || after.GetStringValue("USB2", "Type", "") == "BuzzDevice";
    g_orbis_buzz.store(on, std::memory_order_relaxed);
    printf("[boot] Buzz! buzzers: %s (PS5SX2/Buzz %s%s)\n",
      on ? (want ? "on USB port 1, in place of the USB keyboard" : "on, from the game's own USB1/USB2 Type") :
           (want ? "off: the game's own file sets USB1/Type" : "off"),
      mode.c_str(), buzz_game ? ", a Buzz! game" : "");
    fflush(stdout);
  }
  OrbisUsbPadStart();
  const bool usb_guitar_at_start = OrbisUsbPadWaitGuitar(1000);
  {
    // vk-285-109: player 2 (see g_orbis_second_user).
    int32_t first = -1;
    (void)sceUserServiceInitialize(nullptr);
    (void)sceUserServiceGetInitialUser(&first);
    g_orbis_second_user = orbis_find_second_user(first);
    // vk-285-118 (AI-assisted): PS5SX2/Multitap from gs.ini and the game's file (a copy: the base keeps them out, as the
    // live reload expects), or PCSX2's own Pad/MultitapPort1 or MultitapPort2 there. Pad types and the multitap go into
    // the base, so they stay through live reloads; a change takes a restart of the game.
    {
      MemorySettingsInterface peek = s_base_si;
      orbis_apply_gs_ini(peek, true);
      int mt = peek.GetIntValue("PS5SX2", "Multitap", 0);
      if (mt < 0 || mt > 2)
        mt = 0;
      if (mt == 0 && peek.GetBoolValue("Pad", "MultitapPort1", false))
        mt = 1;
      if (mt == 0 && peek.GetBoolValue("Pad", "MultitapPort2", false))
        mt = 2;
      g_orbis_multitap = mt;
      // (AI-assisted) the buzzers take the other users' controllers: no multitap, no PS2 pads for them.
      if (g_orbis_buzz.load(std::memory_order_relaxed))
        g_orbis_multitap = 0;
    }
    int32_t others[3] = {-1, -1, -1};
    const int n_others = orbis_find_other_users(first, others);
    static const u32 slots[3][3] = {{1, 0, 0}, {2, 3, 4}, {1, 5, 6}};
    const bool buzz = g_orbis_buzz.load(std::memory_order_relaxed);
    g_orbis_extra_count = (g_orbis_multitap == 0 && !buzz) ? std::min(n_others, 1) : n_others;
    for (int i = 0; i < 3; i++)
    {
      g_orbis_extra_user[i] = i < g_orbis_extra_count ? others[i] : -1;
      g_orbis_extra_index[i] = slots[g_orbis_multitap][i];
    }
    if (buzz)
    {
      // buzzers 2..4: nothing to plug into the PS2's controller ports
    }
    else if (g_orbis_multitap != 0)
    {
      s_base_si.SetBoolValue("Pad", g_orbis_multitap == 1 ? "MultitapPort1" : "MultitapPort2", true);
      // the multitap's other slots answer as DualShock 2s with no controller behind them yet, so games count 4 ports
      for (int i = 0; i < 3; i++)
        s_base_si.SetStringValue(("Pad" + std::to_string(slots[g_orbis_multitap][i] + 1)).c_str(), "Type", "DualShock2");
    }
    else if (g_orbis_extra_count > 0)
      s_base_si.SetStringValue("Pad2", "Type", "DualShock2");
    std::string who;
    for (int i = 0; i < g_orbis_extra_count; i++)
      who += " player " + std::to_string(i + 2) + "=user " + std::to_string(g_orbis_extra_user[i]) +
             (buzz ? " on buzzer " + std::to_string(i + 2) : " on pad " + std::to_string(g_orbis_extra_index[i] + 1));
    printf("[boot] users: first %d, %d more; multitap %s (PS5SX2/Multitap);%s\n", first, n_others,
      g_orbis_multitap == 0 ? "off" : g_orbis_multitap == 1 ? "in port 1" : "in port 2",
      who.empty() ? " PS2 port 2 stays empty" : who.c_str());
  }
  {
    // vk-285-140: a USB guitar at the start makes PS2 port 1 PCSX2's Guitar, unless gs.ini or the game's file sets Pad1's type.
    MemorySettingsInterface peek = s_base_si;
    orbis_apply_gs_ini(peek, true);
    std::string own_type;
    const bool typed = peek.GetStringValue("Pad1", "Type", &own_type) && !own_type.empty();
    // vk-285-155 (AI-assisted): only make port 1 a Guitar when this is a guitar game, or the usbguitar flag is set. A real
    // guitar left plugged in while a normal game runs used to turn port 1 into a Guitar for that game too, and PadGuitar
    // masks the first button byte, so the game saw the D-pad held left and no sticks: unplayable. gs.ini or the game's file
    // can still set Pad1/Type=Guitar by hand.
    const bool want_guitar = usb_guitar_at_start && (guitar_game || orbis_flag("usbguitar"));
    if (want_guitar && !typed)
      s_base_si.SetStringValue("Pad1", "Type", "Guitar");
    MemorySettingsInterface after = s_base_si;
    orbis_apply_gs_ini(after, true);
    const std::string type = after.GetStringValue("Pad1", "Type", "DualShock2");
    g_orbis_port1_guitar.store(type == "Guitar", std::memory_order_relaxed);
    // 2.41 (AI-assisted; israelneves, 2026-10-27: "the Blue button trigger the Yellow button" in Guitar Hero 3): which face buttons are
    // yellow and blue differs between guitars. vk-285-143 made Square / X yellow for the tester's two guitars (OrbisUsbPadDecode.h
    // ToGuitar); a guitar with the usual layout (yellow on Triangle / Y) then has the two swapped. PS5SX2/GuitarFrets: "swapped" (the
    // default, 143's) or "usual".
    {
      const std::string frets = after.GetStringValue("PS5SX2", "GuitarFrets", "swapped");
      g_orbis_guitar_usual_frets.store(frets == "usual", std::memory_order_relaxed);
      if (usb_guitar_at_start)
        printf("[boot] USB guitar frets: %s (PS5SX2/GuitarFrets)\n", frets == "usual" ? "yellow on Triangle / Y, blue on Square / X" : "yellow on Square / X, blue on Triangle / Y");
    }
    printf("[boot] PS2 port 1: %s%s\n", type.c_str(),
      usb_guitar_at_start ? (typed ? " (a USB guitar is connected, but gs.ini or the game's file sets Pad1's type)"
                                    : want_guitar ? " (a USB guitar is connected)"
                                                  : " (a USB guitar is connected, but this isn't a guitar game: use the usbguitar flag)")
                          : "");
    fflush(stdout);
  }
  s_base_pre_gsini = s_base_si; // eerec-285
  orbis_apply_gs_ini(s_base_si);
#ifdef PS5SX2_ACHIEVEMENTS
  OrbisAchievementsConfigure(s_base_si);
#endif
  orbis_usb_kbm_for_mode(s_base_si); // vk-285-113
  orbis_vu1_speed_from(s_base_si); // vk-285-75
  orbis_ps5opts_from(s_base_si); // vk-285-113
#ifdef ORBIS_VULKAN
  {
    // 2026-10-08 (AI-assisted): PS5SX2/FrameGeneration, per game (or in gs.ini): a frame generated between two of the game's and
    // presented before the second (GSDeviceVK.cpp, "frame generation"), with the TV in its 120 Hz mode for the game (VKSwapChain.cpp
    // picks the mode when the swapchain is made, so it is read here, before the GS opens). Needs proper testing.
    g_orbis_fg_wanted = s_base_si.GetBoolValue("PS5SX2", "FrameGeneration", false) && !g_sw_renderer;
    // 2.62 (owner: a toggle for 120 Hz in games): PS5SX2/Game120Hz, per game or in gs.ini, on by default. Off: frame generation keeps
    // the TV at 60 Hz (VKSwapChain.cpp picks the mode nearest 60), so only games at 30 fps or less get generated frames.
    g_orbis_game_120hz = s_base_si.GetBoolValue("PS5SX2", "Game120Hz", true);
    // The latency hold (RPCS3-PS5 m74): at 120 Hz each game frame brings two presents, which fill every refresh; a game a hair
    // faster than half the display's rate would fill the swapchain's queue and show every frame later from then on. The game
    // runs 0.08% slow instead (59.89 fps for NTSC's 59.94): the queue stays empty, and once in a while a refresh repeats.
    orbis_fg_hold(s_base_si);
    // 2.11: where the setting comes from and how this process was started, so that a bare "off" no longer hides an unset key, a game
    // played from the disc drive whose settings file is not the one the shelf wrote, and a software-renderer game.
    {
      MemorySettingsInterface gs_only, game_only;
      orbis_apply_ini_file(gs_only, "/data/PCSX2/gs.ini", "gs.ini", true);
      if (!s_game_ini_path.empty())
        orbis_apply_ini_file(game_only, s_game_ini_path.c_str(), "game ini", true);
      const bool in_game = game_only.ContainsValue("PS5SX2", "FrameGeneration");
      const bool in_gs = gs_only.ContainsValue("PS5SX2", "FrameGeneration");
      const std::string where = in_game ? s_game_ini_path : in_gs ? std::string("gs.ini") : std::string();
      const bool setting = s_base_si.GetBoolValue("PS5SX2", "FrameGeneration", false);
      const std::string from = where.empty() ? std::string("the base settings") : where;
      std::string why;
      if (g_orbis_fg_wanted)
        why = "on (PS5SX2/FrameGeneration is on in " + from + "; started as: " + OrbisLaunchPathText() +
              "; the display rate it gets is in the [display] and [fg] lines)";
      else if (setting)
        why = "off (PS5SX2/FrameGeneration is on in " + from + ", but this game uses the software renderer, which has no frame generation)";
      else if (!where.empty())
        why = "off (PS5SX2/FrameGeneration is off in " + where + ")";
      else
        why = "off (PS5SX2/FrameGeneration is not set in " +
              (s_game_ini_path.empty() ? std::string("a game file (there is none: the PS2 system menu)") :
                                         s_game_ini_path + (access(s_game_ini_path.c_str(), F_OK) == 0 ? " (found)" : " (none)")) +
              " or in gs.ini)";
      printf("[boot] frame generation: %s\n", why.c_str());
      if (g_orbis_fg_wanted) // 2.62
        printf("[boot] 120 Hz in games: %s (PS5SX2/Game120Hz%s)\n",
               g_orbis_game_120hz ? "on: the TV switches to 120 Hz for the generated frames"
                                  : "off: the TV stays at 60 Hz, so only games at 30 fps or less get generated frames",
               s_base_si.ContainsValue("PS5SX2", "Game120Hz") ? "" : " not set: the default");
      // 2026-11-14: its method (GSDeviceVK.cpp reads the DLL and logs "[fg] lsfg:" lines when it is Lossless Scaling).
      g_orbis_fg_method = orbis_fg_method_from(s_base_si);
      if (g_orbis_fg_wanted || g_orbis_fg_method == 1)
        printf("[boot] frame generation method: %s (PS5SX2/FrameGenMethod%s)\n",
               g_orbis_fg_method == 1 ? "Lossless Scaling, with your own /data/PCSX2/lossless/Lossless.dll" : "PS5SX2's own",
               s_base_si.ContainsValue("PS5SX2", "FrameGenMethod") ? "" : " not set: the default");
      // 2.50: the driver's cache wait after each compute pass, for Lossless Scaling only (orbis_paths.cpp)
      extern bool OrbisComputeBarrierWanted();
      if (OrbisDriverIsRADV()) // vk-285-325: a ps5vk switch; RADV orders compute passes by the pipeline barriers between them
        printf("[boot] the driver's wait after each compute pass: RADV orders the passes by their pipeline barriers\n");
      else
        printf("[boot] the driver's wait after each compute pass: %s\n",
               OrbisComputeBarrierWanted() ? "on (Lossless Scaling's passes read what the pass before stored)"
                                           : "off (only Lossless Scaling needs it; flag vk_csbarrier keeps it on)");
    }
    fflush(stdout);
    // 2.11: with a driver that has no 120 Hz output of its own (2.03 to 2.10's), the app's switch (flag fg120, opt-in; flag nofg120
    // turns it off) runs on a thread of its own from here, beside the VM's boot; the swapchain waits for it (VKSwapChain.cpp).
    OrbisVideoOutStart(g_orbis_fg_wanted && g_orbis_game_120hz); // 2.62: not with 120 Hz in games off
  }
#endif
  {
    // vk-285-110: the PS2 system language games are told (pcsx2/CDVD/CDVD.cpp): the PS5SX2/GameLanguage
    // setting (0 Japanese .. 7 Portuguese, from gs.ini or the game's settings file), else the PS5's own
    // language, mapped by fe::Ps2LanguageFor. PAL games with several languages start in it.
    extern int g_orbis_ps2_language;
    const int ps5 = orbis_ps5_language();
    const int set = s_base_si.GetIntValue("PS5SX2", "GameLanguage", -1);
    const bool fixed = set >= 0 && set <= 7;
    g_orbis_ps2_language = fixed ? set : fe::Ps2LanguageFor(ps5);
    printf("[boot] game language: %s (%s; PS5 language %d)\n", fe::Ps2LanguageName(g_orbis_ps2_language),
      fixed ? "PS5SX2/GameLanguage" : "the PS5's", ps5);
  }

  {
    Error pf_err;
    const bool pf_ok = PageFaultHandler::Install(&pf_err);
    printf("[boot] PageFaultHandler::Install=%d %s\n", (int)pf_ok, pf_err.GetDescription().c_str());
    fflush(stdout);
  }

  VMBootParameters params;
  params.filename = s_game_path; // vk-285-30
  // vk-285-139: a game's discs (and the cheat disc as disc 1 when the game starts from it).
  if (!s_game_path.empty() && !(s_game_path.size() > 4 && strcasecmp(s_game_path.c_str() + s_game_path.size() - 4, ".elf") == 0))
  {
    params.filename = orbis_disc_boot(s_game_path);
    // PR #34: a disc drive plays from the disc itself, through PCSX2's disc reader (orbis-shims/OrbisIOCtlSrc.cpp).
    if (OrbisDiscDrive::IsDrivePath(params.filename))
      params.source_type = CDVD_SourceType::Disc;
    else if (params.filename != s_game_path)
      params.source_type = CDVD_SourceType::Iso;
  }
  // 2026-10-08 (AI-assisted; testers: "mount ELFs", "ELF properties: disc path"): an .elf from the shelf boots as PCSX2 boots
  // an ELF (VMBootParameters::elf_override, always fast booted; host: is its folder when EmuCore/HostFs is on), with the disc
  // image its settings file names (PS5SX2/ElfDisc: a file name the shelf lists, or a full path), else with no disc. Needs
  // proper testing on the console.
  if (s_game_path.size() > 4 && strcasecmp(s_game_path.c_str() + s_game_path.size() - 4, ".elf") == 0)
  {
    params.elf_override = s_game_path;
    const std::string disc = orbis_elf_disc();
    if (!disc.empty())
    {
      params.filename = disc;
      // PR #34: the ELF's disc in a drive ("/dev/cd1"), played from the drive
      const bool drive = OrbisDiscDrive::IsDrivePath(disc);
      if (drive && !OrbisDiscDumpClaim(disc))
        printf("[disc] %s: started while its disc is being copied: both read the drive\n", disc.c_str());
      params.source_type = drive ? CDVD_SourceType::Disc : CDVD_SourceType::Iso;
      std::lock_guard<std::mutex> lock(s_disc_mutex); // vk-285-139: the page can change it
      s_disc_set = {disc};
      s_disc_current = disc;
    }
    else
    {
      params.filename.clear();
      params.source_type = CDVD_SourceType::NoDisc;
    }
    printf("[boot] ELF %s, %s\n", s_game_path.c_str(), disc.empty() ? "no disc (PS5SX2/ElfDisc not set or not found)" : ("disc " + disc).c_str());
    fflush(stdout);
  }
  // 2026-11-24 (goptimize bench, test builds): a bench run starts the game in its savestate (orbis_bench_read).
  if (!s_game_path.empty())
  {
    orbis_bench_read();
    if (!s_bench_state.empty() && !s_bench_boot_plain) // boot=plain: started as usual, the runs load the state
      params.save_state = s_bench_state;
  }

  // The PS5 account service uses native notifications instead of ImGui overlays.
#ifndef PS5SX2_ACHIEVEMENTS
  EmuConfig.Achievements.Enabled = false;
#endif
  GSConfig.Renderer = (g_use_gl_renderer && !g_sw_renderer) ? ORBIS_GPU_RENDERER : GSRendererType::SW;
  GSConfig.SWExtraThreads = g_sw_renderer ? 4 : 2;
  // EE+IOP+VU recompilers (JIT memory + emitter >4GB fixes in).
  EmuConfig.Cpu.Recompiler.EnableEE = !g_ee_interp;
  EmuConfig.Cpu.Recompiler.EnableIOP = !g_iop_interp;
  EmuConfig.Cpu.Recompiler.EnableVU0 = !g_vu_interp;
  EmuConfig.Cpu.Recompiler.EnableVU1 = !g_vu_interp;
  EmuConfig.Speedhacks.WaitLoop = true;
  EmuConfig.Speedhacks.IntcStat = true;
  EmuConfig.Speedhacks.vu1Instant = !g_no_speedhacks;
  EmuConfig.Speedhacks.vuFlagHack = !g_no_speedhacks;
  EmuConfig.Speedhacks.vuThread = false;
#ifdef PS5SX2_ACHIEVEMENTS
  printf("[boot] achievements available (softcore, native notifications)\n");
#else
  printf("[boot] achievements disabled (no ImGui backend)\n");
#endif
  fflush(stdout);
  printf("[boot] initializing...\n");
  fflush(stdout);
  ps5::debug::set_line(2, "VMManager::Initialize running...");

  std::atomic<bool> init_done{false};
  std::thread watchdog([&init_done]() {
    for (int i = 0; i < 40 && !init_done.load(); i++)
    {
      std::this_thread::sleep_for(std::chrono::seconds(5));
      if (!init_done.load())
      {
        // 2.02: the step it's in (orbis_stage), so a stuck start's log names the call.
        const char* stage = s_orbis_stage.load(std::memory_order_acquire);
        const long long in_ms = orbis_now_ms() - s_orbis_stage_ms.load(std::memory_order_relaxed);
        printf("[boot] watchdog t+%ds: still in Initialize, step: %s (for %lld s)\n", (i + 1) * 5,
          stage ? stage : "before the first step", stage ? in_ms / 1000 : 0ll);
        fflush(stdout);
      }
    }
  });
  watchdog.detach();

  const bool boot_bench = orbis_flag("bootbench"); // 187: this listing and the [boot] bench lines below (see vzu_bench)
  if (boot_bench)
  {
    printf("[boot] BIOS dir scan:\n");
    fflush(stdout);
    {
      DIR* d = opendir("/data/PCSX2");
      printf("[boot]   opendir(/data/PCSX2)=%p errno=%d\n", (void*)d, errno);
      if (d)
      {
        int n = 0;
        struct dirent* e;
        while ((e = readdir(d)) != nullptr && n < 20)
        {
          printf("[boot]     entry: %s\n", e->d_name);
          n++;
        }
        closedir(d);
      }
      fflush(stdout);
    }
    {
      DIR* d = opendir("/data");
      printf("[boot]   opendir(/data)=%p errno=%d\n", (void*)d, errno);
      if (d) { closedir(d); }
      fflush(stdout);
    }
    FileSystem::FindResultsArray results;
    if (FileSystem::FindFiles("/data/PCSX2", "*", FILESYSTEM_FIND_FILES, &results))
    {
      for (const auto& fd : results)
        printf("[boot]   found: %s (%lld bytes)\n", fd.FileName.c_str(), (long long)fd.Size);
    }
    else
    {
      printf("[boot]   FindFiles FAILED\n");
    }
    fflush(stdout);
    printf("[boot] BIOS exists: %d\n", (int)FileSystem::FileExists((EmuFolders::Bios + "/SCPH-90001_BIOS_V18_USA_230.ROM0").c_str()));
    fflush(stdout);
  }

  // Catch assert/abort/ud2 crashes: log PC then die.
  {
    freopen(OrbisLogPath("stderr.log").c_str(), "w", stderr); // vk-285-33: logs/
#ifdef ORBIS_VULKAN
    // The driver writes its refusals and its queue profile to stderr. Line-buffered:
    // each finished line is one write, so an abort still keeps it. Not _IONBF (vk-285-6):
    // unbuffered, the profile's 177-character line held the present 128-133 ms every
    // 10 s, the 47-48 fps dips -- 0.72 ms a character, the cost of one write to /data
    // (see stdout above), so the libc writes an unbuffered stream a character at a time.
    setvbuf(stderr, nullptr, _IOLBF, 4096);
#endif
    orbis_install_signal_handlers();
    printf("[boot] crash handlers installed\n");
    fflush(stdout);
  }

  // Memory budget probe: measure what the bigapp actually grants.
  {
    unsigned long long cfg = 0, avail = 0, dphys = 0, dsize = 0;
    sceKernelConfiguredFlexibleMemorySize(&cfg);
    sceKernelAvailableFlexibleMemorySize(&avail);
    long long pa = 0;
    sceKernelAvailableDirectMemorySize(0, ~0ULL, 0x1000, &pa, &dsize);
    printf("[boot] mem: configured_flexible=%llu avail_flexible=%llu direct=%llu\n", cfg, avail, dsize);
    fflush(stdout);
  }

  Error err;
  // Init CPU providers (rec LUTs etc.) + allocate the host memory map, as the
  // normal CPU-thread path does. The recompiler's rec reset (ClearCPUExecutionCaches)
  // needs both BEFORE VMManager::Initialize's SysMemory::Reset runs.
  {
    printf("[boot] CPUThreadInitialize (pre-init)\n");
    fflush(stdout);
    if (VMManager::Internal::CPUThreadInitialize())
      printf("[boot] CPUThreadInitialize OK\n");
    else
      printf("[boot] CPUThreadInitialize FAILED\n");
    fflush(stdout);
    // Orbis: the CPU overlay owns VideoOut and presents the frame the GL
    // renderer reads back (GSDeviceOGL::PresentRect -> orbis_present_frame).
    // ps5-opengl's own flip path is not used (it kernel-panicked when driven
    // from the MTGS thread). The capability probe is GL-renderer-only.
#ifndef ORBIS_VULKAN
    if (!g_use_gl_renderer && !OrbisFlag("glprobe.off"))
    {
      ps5::debug::set_line(1, "GL probe running");
      orbis_gl_probe();
    }
#endif
    // Orbis: the GL renderer's runtime owns VideoOut (MAIN bus) and presents
    // via eglSwapBuffers; the CPU overlay would fight it for the display. The
    // overlay is only used by the SW renderer path.
    if (!g_use_gl_renderer && !OrbisFlag("nooverlay"))
    {
      ps5::debug::start_overlay();
      ps5::debug::set_build(ORBIS_BUILD_TAG);
      ps5::debug::set_line(1, "overlay started " ORBIS_BUILD_TAG);
    }
    else
    {
      printf("[boot] overlay disabled (GL renderer owns VideoOut)\n");
      fflush(stdout);
    }
  }
  // Orbis: VMManager::Initialize's SysMemory::Reset (memReset -> vtlb_Init) is
  // skipped/reached too late in this flow; the recompiler's first memory access
  // then calls an uninitialized RWFT handler (0x55). Do the full memory reset
  // (vtlb init + RAM/ROM mappings + handlers) up front, before any recompile.
  printf("[boot] SysMemory::Reset (pre-initialize)\n");
  fflush(stdout);
  SysMemory::Reset();
  printf("[boot] SysMemory::Reset done\n");
  fflush(stdout);
  orbis_wait_for_game_file(params.filename); // vk-285-134
  orbis_stage("game file: first read");
  orbis_probe_game_read(params.filename); // 2.02
  const VMBootResult res = VMManager::Initialize(params, &err);
  init_done = true;
  printf("[boot] Initialize=%d err=%s\n", (int)res, err.GetDescription().c_str());
  fflush(stdout);
  if (res == VMBootResult::StartupSuccess)
    orbis_bench_start(); // 2026-11-24 (goptimize bench, test builds): the run's seconds, then back to the shelf

  // bioscheck: OpenPS2BIOS starts PS2 discs only (its README): a PS1 disc, an audio CD or a DVD video is said so and not run.
  if (res == VMBootResult::StartupSuccess && s_bios_open && !system_menu && !s_game_path.empty() &&
      !(s_game_path.size() > 4 && strcasecmp(s_game_path.c_str() + s_game_path.size() - 4, ".elf") == 0))
  {
    CDVDDiscType type = CDVDDiscType::Other;
    cdvdGetDiscInfo(nullptr, nullptr, nullptr, nullptr, nullptr, &type);
    const OrbisBios::Disc disc = type == CDVDDiscType::PS2Disc ? OrbisBios::Disc::Ps2 : type == CDVDDiscType::PS1Disc ? OrbisBios::Disc::Ps1 :
                                 cdvd.DiscType == CDVD_TYPE_DVDV ? OrbisBios::Disc::DvdVideo : cdvd.DiscType == CDVD_TYPE_CDDA ? OrbisBios::Disc::AudioCd :
                                 OrbisBios::Disc::Other;
    if (!OrbisBios::OpenBiosCanStart(disc))
    {
      printf("[bios] %s can't start this disc (%s): not run\n", OrbisBios::kOpenBiosName,
        disc == OrbisBios::Disc::Ps1 ? "a PS1 disc" : disc == OrbisBios::Disc::DvdVideo ? "a DVD video" : "an audio CD");
      orbis_eventf("the game didn't start: %s can't start a %s", OrbisBios::kOpenBiosName,
        disc == OrbisBios::Disc::Ps1 ? "PS1 disc" : disc == OrbisBios::Disc::DvdVideo ? "DVD video" : "audio CD");
      char msg[640];
      snprintf(msg, sizeof(msg), fe::Tr(fe::Str::NotifyOpenBiosCantStart), s_own_bios_dir_shown.c_str());
      sys_notify(msg);
      fflush(stdout);
      if (frontend_ran || s_game_tile_started)
        orbis_restart_to_menu();
      orbis_exit_quietly(1);
    }
  }
  // vk-285-47: the game's name and how it runs, instead of "VM init OK".
  if (res == VMBootResult::StartupSuccess)
  {
    s_ingame_started_at = orbis_mono_seconds(); // 2.31: the in-game menu's "played"
    std::string title = VMManager::GetTitle(true);
    if (title.empty() && system_menu)
      title = "PS2 system menu"; // 2026-10-08
    if (title.empty())
    {
      title = s_game_path.substr(s_game_path.rfind('/') + 1);
      const size_t dot = title.rfind('.');
      if (dot != std::string::npos && dot > 0)
        title.erase(dot);
    }
    const GSRendererType renderer = EmuConfig.GS.Renderer;
    const char* api = renderer == GSRendererType::VK ? "Vulkan" : renderer == GSRendererType::OGL ? "OpenGL" : nullptr;
    char how[64];
    // vk-285-110: in the PS5's language (fe_i18n.cpp).
    if (!api)
      snprintf(how, sizeof(how), "%s", fe::Tr(fe::Str::HowSoftware));
    else if (EmuConfig.GS.UpscaleMultiplier > 1.0f)
      snprintf(how, sizeof(how), "%gx %s", EmuConfig.GS.UpscaleMultiplier, api);
    else
      snprintf(how, sizeof(how), fe::Tr(fe::Str::HowNative), api);
    char msg[512];
    snprintf(msg, sizeof(msg), fe::Tr(fe::Str::NotifyNowPlaying), title.c_str(), how);
    sys_notify(msg);
  }
  else
  {
    // vk-285-109: the reason too (a missing or unreadable image, an unknown disc type).
    const std::string why = err.GetDescription();
    char msg[512];
    // vk-285-115 (AI-assisted): the two commonest failures of 1.50's starts said briefly, in the PS5's language: no
    // BIOS (689 failed starts on 146 consoles) and the GS device (439 on 28). After a GS failure the shader caches are
    // set aside, so the next start builds them again (one console's cache held a blob the driver refused, 30 failed
    // starts in a row).
    if (why.find("requires a PlayStation 2 BIOS") != std::string::npos)
    {
      snprintf(msg, sizeof(msg), fe::Tr(fe::Str::NotifyNoBios), (EmuFolders::Bios + "/").c_str());
    }
    else if (why.find("Failed to initialize GS") != std::string::npos)
    {
      orbis_set_aside_shader_caches();
      snprintf(msg, sizeof(msg), "%s", fe::Tr(fe::Str::NotifyGsFailed));
    }
    else
    {
      snprintf(msg, sizeof(msg), fe::Tr(fe::Str::NotifyNotStarted), why.c_str()); // vk-285-110
    }
    sys_notify(msg);
    orbis_eventf("the game didn't start: VM init failed (%s)", why.c_str()); // vk-285-51
  }
  ps5::debug::set_line(1, "Initialize=%d", (int)res);
  ps5::debug::set_line(2, "%s", res == VMBootResult::StartupSuccess ? "VM INIT OK" : "VM INIT FAILED");
  ps5::debug::set_line(3, "%s", err.GetDescription().c_str());
  if (res != VMBootResult::StartupSuccess)
  {
    // vk-285-109: back to the shelf rather than out: returning from main here aborted (signal 6) with PCSX2
    // half started, a crash on top of the failed start. Only when the game came from the shelf, which waits
    // for a pick: the plain list's automatic picks (the only image, the nomenu flag, no controller or
    // display) would choose the same image again, and fail again, in a loop.
    // 2.12: and a game tile's game (also not picked on the shelf): the shelf opens (in the main app through the relaunch payload, else in the tile). open-shelf.txt is
    // written before the leave, so the next start does not start the tile's game again: no loop.
    if (frontend_ran || s_game_tile_started)
      orbis_restart_to_menu();
    orbis_exit_quietly(1);
  }

  // Must be Running before Execute: IsExecutionInterrupted() returns true for any
  // other state, which makes the first event test exit the interpreter immediately.
  VMManager::SetState(VMState::Running);
  {
    pthread_t pad_thread;
    if (pthread_create(&pad_thread, nullptr, orbis_pad_thread, nullptr) == 0)
      pthread_detach(pad_thread);
  }
  // vk-285-72: the PS5's USB keyboard and mouse, read for the PS2's (orbis-shims/ProsperoKbdMouse.cpp).
  // 192 (AI-assisted; two fat consoles, 8.60 and 9.00, hung at every back to the menu with them open; in 2.30/2.40's reports every console
  // restart after a back to the menu below firmware 11 came from a session that had them open, none where the system refuses them): the
  // console's keyboard and mouse libraries are loaded only when Keyboard and mouse is Controller or USB devices (or with the flag usbkbm);
  // Auto and Off leave them alone. Read at the game's start. OrbisKbdMouseStop closes them before every way out.
  {
    const int kbm_mode = s_base_si.GetIntValue("PS5SX2", "KeyboardMouse", 0);
    const bool kbm_wanted = !orbis_flag("nousbkbm") && (kbm_mode == 1 || kbm_mode == 2 || orbis_flag("usbkbm"));
    printf("[kbm] the console's keyboard and mouse libraries: %s (PS5SX2/KeyboardMouse %d%s)\n",
      kbm_wanted ? "loaded" : "not loaded", kbm_mode, orbis_flag("nousbkbm") ? ", flag nousbkbm" : orbis_flag("usbkbm") ? ", flag usbkbm" : "");
    fflush(stdout);
    if (kbm_wanted)
      OrbisKbdMouseStart();
  }
  orbis_prof_start();
  // Benchmark raw memory reads + arithmetic (isolates interpreter slowness). 187: only with flags/bootbench (see vzu_bench).
  if (boot_bench)
  {
    volatile unsigned long long acc = 0;
    auto b0 = std::chrono::steady_clock::now();
    for (unsigned long long i = 0; i < 10000000ULL; i++)
      acc += i;
    auto b1 = std::chrono::steady_clock::now();
    printf("[boot] bench: 10M adds = %.1fms\n",
      std::chrono::duration<double, std::milli>(b1 - b0).count());
    fflush(stdout);

    volatile u32* buf = (volatile u32*)malloc(4096 * 4);
    u32 sum = 0;
    auto r0 = std::chrono::steady_clock::now();
    for (unsigned long long i = 0; i < 10000000ULL; i++)
      sum += buf[i & 0x3FF];
    auto r1 = std::chrono::steady_clock::now();
    printf("[boot] bench: 10M host reads = %.1fms (sum=%u)\n",
      std::chrono::duration<double, std::milli>(r1 - r0).count(), sum);
    fflush(stdout);
    free((void*)buf);

    // vmap probe: 0x9FC42 (KSEG1 ROM) vs 0x1FC42 (phys ROM)
    if (vtlb_private::vtlbdata.vmap)
    {
      auto e1 = vtlb_private::vtlbdata.vmap[0x1FC42];
      auto e9 = vtlb_private::vtlbdata.vmap[0x9FC42];
      printf("[boot] vmap[0x1FC42]=%llx h1=%d vmap[0x9FC42]=%llx h9=%d\n",
        (unsigned long long)e1.raw(), (int)e1.isHandler(0x1FC42BE0),
        (unsigned long long)e9.raw(), (int)e9.isHandler(0x9FC42BE0));
      fflush(stdout);
      u32 sumA = 0, sumB = 0;
      auto a0 = std::chrono::steady_clock::now();
      for (unsigned long long i = 0; i < 10000000ULL; i++)
        sumA += memRead32(0x1FC42BE0ULL + ((u32)i & 0x3FF) * 4);
      auto a1 = std::chrono::steady_clock::now();
      for (unsigned long long i = 0; i < 10000000ULL; i++)
        sumB += memRead32(0x9FC42BE0ULL + ((u32)i & 0x3FF) * 4);
      auto a2 = std::chrono::steady_clock::now();
      printf("[boot] bench: 10M phys-rom reads = %.1fms, 10M kseg1-rom reads = %.1fms\n",
        std::chrono::duration<double, std::milli>(a1 - a0).count(),
        std::chrono::duration<double, std::milli>(a2 - a1).count());
      fflush(stdout);
    }

    u32 sum2 = 0;
    auto v0 = std::chrono::steady_clock::now();
    for (unsigned long long i = 0; i < 10000000ULL; i++)
      sum2 += memRead32(0x1FC42BE0ULL + ((u32)i & 0x3FF) * 4);
    auto v1 = std::chrono::steady_clock::now();
    printf("[boot] bench: 10M vtlb memRead32 = %.1fms (sum=%u)\n",
      std::chrono::duration<double, std::milli>(v1 - v0).count(), sum2);
    fflush(stdout);
    // Orbis: clock granularity (quantized per-slice timings?) + log write cost.
    {
      auto c0 = std::chrono::steady_clock::now();
      unsigned long long cmin = ~0ULL, cmax = 0, csum = 0;
      for (int i = 0; i < 2000; i++)
      {
        auto t1 = std::chrono::steady_clock::now();
        auto t2 = std::chrono::steady_clock::now();
        unsigned long long d = (unsigned long long)std::chrono::duration<double, std::nano>(t2 - t1).count();
        if (d < cmin) cmin = d; if (d > cmax) cmax = d; csum += d;
      }
      auto c1 = std::chrono::steady_clock::now();
      // Consecutive-clock delta distribution: how many distinct nonzero values?
      unsigned long long distinct = 0, lastd = ~0ULL;
      for (int i = 0; i < 2000; i++)
      {
        auto t1 = std::chrono::steady_clock::now();
        auto t2 = std::chrono::steady_clock::now();
        unsigned long long d = (unsigned long long)std::chrono::duration<double, std::nano>(t2 - t1).count();
        if (d != lastd) { distinct++; lastd = d; }
      }
      printf("[boot] bench: 2000x now() min=%lluns max=%lluns avg=%lluns wall=%.1fms distinct=%llu\n",
        cmin, cmax, csum / 2000,
        std::chrono::duration<double, std::milli>(c1 - c0).count(), distinct);
      fflush(stdout);
      auto p0 = std::chrono::steady_clock::now();
      for (int i = 0; i < 500; i++)
      {
        printf("[boot] bench: printf probe line %d abcdefghijklmnopqrstuvwxyz 0123456789\n", i);
        fflush(stdout);
      }
      auto p1 = std::chrono::steady_clock::now();
      printf("[boot] bench: 500x printf+fflush = %.1fms (%.3fms each)\n",
        std::chrono::duration<double, std::milli>(p1 - p0).count(),
        std::chrono::duration<double, std::milli>(p1 - p0).count() / 500.0);
      fflush(stdout);
    }
  }

  printf("[boot] state=%d pc=%08x\n", (int)VMManager::GetState(), cpuRegs.pc);
  fflush(stdout);
  ps5::debug::set_line(1, "state=%d pc=%08x", (int)VMManager::GetState(), cpuRegs.pc);

  // Run Execute on the MAIN thread: its stack is the process stack (safe, not
  // flexible) so the EE RAM writes can't clobber it (worker pthread stacks were
  // placed inside the memory map -> stack corruption -> NULL calls).
  ps5::debug::set_line(2, "Execute begin");
  ps5::debug::set_line(3, "booting...");
  {
    unsigned long long stk = 0;
    asm volatile("mov %%rsp, %0" : "=r"(stk));
    printf("[boot] Execute: self=%p rsp=%p\n", (void*)pthread_self(), (void*)stk);
    fflush(stdout);
  }
  VMManager::Execute();
  printf("[boot] Execute returned (first tenure)\n");
  fflush(stdout);
  ps5::debug::set_line(2, "Execute returned");

  // Orbis: Cpu->Execute() runs until the first JIT exit (reset, exception,
  // SIF LoadELF...) then RETURNS. Stock re-enters via its emu-thread loop;
  // without re-entry the VM silently stops after the ELF-load reset (pc and
  // cycles freeze, state stays Running). Ticker thread samples, main thread
  // drives re-entry until the smoke window ends.
  std::thread ticker([]() {
    // Runs for the whole session: 1s sampling + doubles as the periodic
    // log flusher (stdout is fully buffered; crash handler flushes on death).
    // vk-285-108: each pass's steps are timed (a [ticker] line when a pass runs long) and published for the
    // GS thread's watchdog (GSRenderer.cpp OrbisTickerWatch): the step, the CPU and the time of the last pass.
    using TickClock = std::chrono::steady_clock;
    const auto ms_between = [](TickClock::time_point a, TickClock::time_point b) {
      return std::chrono::duration<double, std::milli>(b - a).count();
    };
    for (int i = 0; ; i++)
    {
      g_orbis_ticker_step.store(0, std::memory_order_relaxed);
      const TickClock::time_point t_sleep = TickClock::now();
      std::this_thread::sleep_for(std::chrono::seconds(1));
      const int cpu_start = sceKernelGetCurrentCpu();
      g_orbis_ticker_cpu.store(cpu_start, std::memory_order_relaxed);
      g_orbis_ticker_step.store(1, std::memory_order_relaxed);
      const TickClock::time_point t_flags = TickClock::now();
      // vk-285-105: the flags folder and the polled settings files, read here for the emulation threads
      // (OrbisFlag and OrbisCachedRead answer from this snapshot; OrbisPaths.h).
      OrbisFlagsRefresh();
      // 2026-11-24: a profiling build's counts so far, once a minute, on a thread of its own (a write of some MB to /data would
      // hold this pass, which the GS thread's watchdog times; OrbisPlayTuned.h). Nothing in other builds.
      if (OrbisPlayTunedRecording() && i % 60 == 59)
        std::thread([] { OrbisPlayTunedWrite("every minute"); }).detach();
      g_orbis_ticker_step.store(2, std::memory_order_relaxed);
      const TickClock::time_point t_drain = TickClock::now();
      // vk-285-104: the GS thread's deferred lines (OrbisDeferredLog.h) out first, from this thread.
      orbis_log_drain();
      g_orbis_ticker_step.store(3, std::memory_order_relaxed);
      const TickClock::time_point t_lines = TickClock::now();
      {
        extern unsigned long long g_orbis_gs_idle_ticks, g_orbis_ee_waitgs_ticks, g_orbis_ee_stall_ticks, g_orbis_ee_waitgs_n, g_orbis_ee_stall_n;
        extern unsigned long long g_orbis_hwdraw_n;
        static unsigned long long p0, p1, p2, p3, p4, p5;
        printf("[threads] draws=%llu gs_idle_ms=%.0f ee_waitgs_ms=%.0f(%llu) ee_ringfull_ms=%.0f(%llu) ticker_cpu=%d\n",
          g_orbis_hwdraw_n - p5, (g_orbis_gs_idle_ticks - p0) / 1596000.0, (g_orbis_ee_waitgs_ticks - p1) / 1596000.0, g_orbis_ee_waitgs_n - p3,
          (g_orbis_ee_stall_ticks - p2) / 1596000.0, g_orbis_ee_stall_n - p4, cpu_start);
        p0 = g_orbis_gs_idle_ticks; p1 = g_orbis_ee_waitgs_ticks; p2 = g_orbis_ee_stall_ticks; p3 = g_orbis_ee_waitgs_n; p4 = g_orbis_ee_stall_n; p5 = g_orbis_hwdraw_n;
      }
#ifdef ORBIS_VULKAN
      {
        // vk-285-36: where the GS thread waited on the Vulkan side this second (VKOrbisTiming.h,
        // g_orbis_vkw_*): a command buffer's fence before reuse, an explicit wait after a
        // submission, a fence counter (stream buffers, texture copies), the swapchain acquire,
        // vkQueueSubmit, vkQueuePresentKHR and vkDeviceWaitIdle; milliseconds (calls).
        static unsigned long long prev_ns[ORBIS_VKW_KINDS], prev_n[ORBIS_VKW_KINDS];
        double ms[ORBIS_VKW_KINDS], max_ms[ORBIS_VKW_KINDS];
        unsigned long long calls[ORBIS_VKW_KINDS];
        for (int k = 0; k < ORBIS_VKW_KINDS; k++)
        {
          const unsigned long long ns = g_orbis_vkw_ns[k], n = g_orbis_vkw_n[k];
          ms[k] = (ns - prev_ns[k]) / 1e6;
          calls[k] = n - prev_n[k];
          prev_ns[k] = ns;
          prev_n[k] = n;
          max_ms[k] = g_orbis_vkw_max_ns[k] / 1e6;
          g_orbis_vkw_max_ns[k] = 0;
        }
        printf("[vkwait] reuse=%.1fms(%llu) sync=%.1fms(%llu) counter=%.1fms(%llu) acquire=%.1fms(%llu) "
               "submit=%.1fms(%llu) present=%.1fms(%llu) idle=%.1fms(%llu)\n",
               ms[0], calls[0], ms[1], calls[1], ms[2], calls[2], ms[3], calls[3], ms[4], calls[4], ms[5], calls[5],
               ms[6], calls[6]);
        // vk-285-38: new shaders this second, only when there were any -- pipelines created
        // (the driver's cache lookups, and its compiles and stores on a miss: its own
        // "[ps5vk] shader timing" lines split those) and GLSL compiled to SPIR-V; the longest
        // single one of each is the hitch it made.
        if (calls[7] || calls[8])
          printf("[shaders] pipelines=%llu %.1fms (max %.1fms) | glsl=%llu %.1fms (max %.1fms)\n",
                 calls[7], ms[7], max_ms[7], calls[8], ms[8], max_ms[8]);
      }
      {
        // vk-285-39: GSDeviceVK::CopyRect's copies this second (VKOrbisTiming.h), only when there
        // were any: the ones made as convert draws, then the image copies left, which the driver
        // runs on the CPU, by kind; count (MB).
        static unsigned long long prev_n[ORBIS_COPY_KINDS], prev_bytes[ORBIS_COPY_KINDS];
        unsigned long long n[ORBIS_COPY_KINDS];
        double mb[ORBIS_COPY_KINDS];
        bool any = false;
        for (int k = 0; k < ORBIS_COPY_KINDS; k++)
        {
          n[k] = g_orbis_copy_n[k] - prev_n[k];
          mb[k] = (g_orbis_copy_bytes[k] - prev_bytes[k]) / 1048576.0;
          prev_n[k] = g_orbis_copy_n[k];
          prev_bytes[k] = g_orbis_copy_bytes[k];
          any = any || n[k] != 0;
        }
        if (any)
          printf("[copies] draw=%llu(%.0fMB) | image rt>rt=%llu(%.0fMB) rt>tex=%llu(%.0fMB) ds>ds=%llu(%.0fMB) "
                 "ds>tex=%llu(%.0fMB) other=%llu(%.0fMB)\n",
                 n[ORBIS_COPY_DRAW], mb[ORBIS_COPY_DRAW], n[ORBIS_COPY_RT_RT], mb[ORBIS_COPY_RT_RT],
                 n[ORBIS_COPY_RT_TEX], mb[ORBIS_COPY_RT_TEX], n[ORBIS_COPY_DS_DS], mb[ORBIS_COPY_DS_DS],
                 n[ORBIS_COPY_DS_TEX], mb[ORBIS_COPY_DS_TEX], n[ORBIS_COPY_OTHER], mb[ORBIS_COPY_OTHER]);
      }
      {
        // vk-285-113: the GS's readbacks this second, only when there were any: copies recorded (MB), and the GS thread's
        // waits for them -- how many, their total and the longest (GSDownloadTextureVK, VKOrbisTiming.h).
        static unsigned long long prev_n, prev_bytes, prev_wait_ns, prev_wait_n;
        const unsigned long long n = g_orbis_readback_n - prev_n, wn = g_orbis_readback_wait_n - prev_wait_n;
        const double mb = (g_orbis_readback_bytes - prev_bytes) / 1048576.0, wms = (g_orbis_readback_wait_ns - prev_wait_ns) / 1e6;
        const double max_ms = g_orbis_readback_wait_max_ns / 1e6;
        prev_n = g_orbis_readback_n;
        prev_bytes = g_orbis_readback_bytes;
        prev_wait_ns = g_orbis_readback_wait_ns;
        prev_wait_n = g_orbis_readback_wait_n;
        g_orbis_readback_wait_max_ns = 0;
        if (n || wn)
          printf("[readbacks] copies=%llu(%.1fMB) waits=%llu %.1fms (max %.1fms) mode=%d\n", n, mb, wn, wms, max_ms,
                 static_cast<int>(EmuConfig.GS.HWDownloadMode));
      }
#endif
      {
        // killzone-online (2026-10-30, AI-assisted): the emulation stopped (the EE's cycle count still while the VM runs). Killzone online froze
        // ~34 s and nothing in the logs said where; now boot.log says it while it lasts (after 2 s, then every 5 s) and settings.log once it
        // ends, with the EE's and IOP's pc and a DEV9 TCP send that waits (OrbisDev9Send.h), if any.
        static OrbisStallWatch s_stall;
        const long long dev9_since = g_orbis_dev9_send_since_us.load(std::memory_order_acquire);
        OrbisStallSample smp;
        smp.running = VMManager::GetState() == VMState::Running;
        smp.ee_cycle = cpuRegs.cycle;
        smp.ee_pc = cpuRegs.pc;
        smp.iop_pc = psxRegs.pc;
        smp.dev9_wait_ms = dev9_since ? (OrbisDev9NowUs() - dev9_since) / 1000 : -1;
        smp.dev9_port = g_orbis_dev9_send_port.load(std::memory_order_relaxed);
        smp.dev9_kept = g_orbis_dev9_kept.load(std::memory_order_relaxed);
        smp.dev9_wait_max_ms = g_orbis_dev9_wait_max_us.exchange(0, std::memory_order_relaxed) / 1000;
        std::string boot_line, event_line;
        s_stall.Second(smp, &boot_line, &event_line);
        if (!boot_line.empty())
          printf("%s\n", boot_line.c_str());
        if (!event_line.empty())
        {
          printf("[stall] %s\n", event_line.c_str());
          OrbisDeferredEvent(event_line.c_str());
        }
      }
      printf("[boot] t+%ds state=%d eepc=%08x eecy=%llu ioppc=%08x iopcy=%llu rec=%d/%d\n", i + 1,
        (int)VMManager::GetState(), cpuRegs.pc, (unsigned long long)cpuRegs.cycle,
        psxRegs.pc, (unsigned long long)psxRegs.cycle,
        (int)EmuConfig.Cpu.Recompiler.EnableEE, (int)EmuConfig.Cpu.Recompiler.EnableIOP);
      fflush(stdout);
      g_orbis_ticker_step.store(4, std::memory_order_relaxed);
      const TickClock::time_point t_overlay = TickClock::now();
      ps5::debug::set_line(4, "t+%ds st=%d ee=%08x/%llu io=%08x rec=%d%d", i + 1, (int)VMManager::GetState(),
        cpuRegs.pc, (unsigned long long)cpuRegs.cycle, psxRegs.pc,
        (int)EmuConfig.Cpu.Recompiler.EnableEE, (int)EmuConfig.Cpu.Recompiler.EnableIOP);
      const TickClock::time_point t_end = TickClock::now();
      const int cpu_end = sceKernelGetCurrentCpu();
      // vk-285-108: a pass whose sleep overran by 250 ms or whose work took 250 ms, step by step.
      const double sleep_ms = ms_between(t_sleep, t_flags), work_ms = ms_between(t_flags, t_end);
      if (sleep_ms > 1250.0 || work_ms > 250.0)
      {
        printf("[ticker] slow pass %d: sleep %.0f flags %.0f drain %.0f lines %.0f overlay %.0f ms (cpu %d -> %d)\n",
          i + 1, sleep_ms, ms_between(t_flags, t_drain), ms_between(t_drain, t_lines), ms_between(t_lines, t_overlay),
          ms_between(t_overlay, t_end), cpu_start, cpu_end);
        fflush(stdout);
      }
      g_orbis_ticker_cpu.store(cpu_end, std::memory_order_relaxed);
      g_orbis_ticker_beat.store(__builtin_ia32_rdtsc(), std::memory_order_release);
    }
  });
  // vk-285-108: this (the CPU) thread may already be pinned to the EE's CPU (pin=3 applies during the first
  // Execute), and a new thread starts with its creator's CPUs: the ticker goes to the layout's helper CPUs
  // (GSRenderer.cpp OrbisHelperThreadAdd), and the GS thread's watchdog starts from now.
  g_orbis_ticker_thread = ticker.native_handle();
  OrbisHelperThreadAdd(ticker.native_handle());
  g_orbis_ticker_beat.store(__builtin_ia32_rdtsc(), std::memory_order_release);
  ticker.detach();

  {
    auto t0 = std::chrono::steady_clock::now();
    unsigned exits = 0;
    (void)t0;
    // Orbis: re-enter forever. Execute() returns on every JIT exit (game reset, new ELF, pause);
    // stopping after a fixed window froze the game on New Game / load.
    bool error_pause_seen = false; // 187: this pause's first pass is done (orbis_error_pause)
    for (;;)
    {
      const VMState st = VMManager::GetState();
      if (st == VMState::Running)
      {
        error_pause_seen = false;
        VMManager::Execute();
        exits++;
        if (exits < 200 || (exits % 1000) == 0)
          printf("[boot] re-enter #%u state=%d eepc=%08x eecy=%llu\n", exits,
            (int)VMManager::GetState(), cpuRegs.pc, (unsigned long long)cpuRegs.cycle);
        continue;
      }
      if (st == VMState::Stopping && g_orbis_menu_request.load())
      {
        orbis_back_to_menu(); // returns only when the re-exec failed, with the VM running again
        continue;
      }
      if (st == VMState::Shutdown || st == VMState::Stopping)
        break;
      // 187: a pause no breakpoint made is a guest exception's: L1+R1+Touch leaves it for the shelf (orbis_error_pause). The port's other
      // SetPaused(true) callers can't run: the hotkeys (pause, frame advance) get no input events here, nothing starts an input recording,
      // and there is no debugger (its breakpoints, and their pauses, are told apart all the same).
      // 2.31: paused for the in-game menu (OrbisInGameMenuPauseCpu): it runs here until it closes, then the game goes on.
      if (st == VMState::Paused && s_ingame_paused)
      {
        orbis_ingame_menu_run();
        continue;
      }
      if (st == VMState::Paused && !CBreakPoints::GetBreakpointTriggered() && !CBreakPoints::GetCorePaused())
      {
        const bool first = !error_pause_seen;
        error_pause_seen = true;
        if (orbis_error_pause(first))
          continue; // stopped for the menu: the branch above takes it
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(10)); // paused / resetting
    }
    printf("[boot] execute loop done exits=%u\n", exits);
    fflush(stdout);
  }

  printf("[boot] smoke test window done - keeping emulator running\n");
  fflush(stdout);
  sys_notify(fe::Tr(fe::Str::NotifyStopped));
  ps5::debug::set_line(2, "GAME RUNNING");
  ps5::debug::set_line(3, "keep-alive (no shutdown)");
  // Keep the VM running: VMManager::Shutdown would stop the emulation.
  for (;;)
  {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    printf("[boot] running - still alive\n");
    fflush(stdout);
  }
}
