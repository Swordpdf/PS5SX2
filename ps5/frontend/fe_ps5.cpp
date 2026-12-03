// PS5 port frontend: the console side. The shelf runs on its own Vulkan device (the driver linked
// into the eboot) with a VK_KHR_display swapchain on VideoOut, reads the DualSense, plays its key
// sounds on an audio port of its own, and downloads missing covers over HTTPS with the console's
// own libSceHttp2 (before the jailbreak) and HD texture packs with our own (fe_https.h). Everything
// is torn down again before PCSX2 opens its device, VideoOut and audio.
//
// Copyright (C) 2026 swordpdf
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fe_ps5.h"

#include "fe_app.h"
#include "fe_covers.h"
#include "fe_games.h"
#include "fe_roots.h" // 2026-10-16: usb-games.txt's header, which roots a list was written for
#include "fe_i18n.h"
#include "fe_ingame.h" // 2.31: the in-game menu
#include "ps5/coreorbis/orbis-shims/OrbisInGameUi.h" // 2.31: its atlas and hold ring for the GS
#include "fe_renderer.h"
#include "fe_sound.h"
#include "fe_text.h"
#include "fe_https.h"
#include "fe_texpacks.h"
#include "fe_patchdl.h" // 2026-10-08
#include "fe_update.h"  // 180: System update and Session logs
#include "ps5/coreorbis/orbis-shims/OrbisInstallerLaunch.h" // 180: OrbisStartUpdateInstaller
#include "OrbisExit.h" // 180: OrbisExitApp, once the installer runs
#include "fe_vk.h"
#include "fe_web.h"
#include "ps5/coreorbis/orbis-shims/ProsperoNotify.h" // 2026-10-05: the texture packs' popup
#include "OrbisPaths.h" // live-22: OrbisLogPath for the disc-dump progress file the shelf shows
#include "OrbisGameDb.h" // gamedb (2026-10-30): the eboot's GameIndex.yaml behind resources/
#include "fe_discsettings.h" // gamedb (2026-10-30): a disc's settings file
#include "ps5/coreorbis/orbis-shims/ProsperoDiscDump.h" // gamedb (2026-10-30): OrbisDiscSettingsStem
#include "ps5/coreorbis/orbis-shims/OrbisDiscDrive.h" // gamedb (2026-10-30): SafeSerial
#include "ps5/coreorbis/orbis-shims/ProsperoImeRelay.h" // 2.11: the keyboard through the ELF loader's payload (experiment, flags/imerelay)
#include "ps5/coreorbis/orbis-shims/ProsperoTexWriter.h" // 2026-10-29: the texture packs' writer process
#ifdef PS5SX2_ACHIEVEMENTS
#include "ps5/coreorbis/orbis-shims/ProsperoAchievements.h"
#include "pcsx2/Achievements.h"
#endif
#include "third_party/qrcodegen/qrcodegen.h" // vk-285-113: orbis_web_qr

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <ctime>
#include <dirent.h>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <sys/param.h>
#include <sys/mount.h> // statfs: the texture packs' free space
#include <sys/time.h>
#include <thread>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <vector>

// What sceKernelConvertUtcToLocaltime fills in: 16 bytes (as the open-source KytyPS5 emulator
// implements it), not a struct timezone. vk-285-40 passed an 8-byte struct timezone and an int for
// the DST offset; the call wrote the zone offsets (7200, 3600) over the next stack slot, which held
// the swapchain pointer, and the first vkQueuePresentKHR faulted on it.
struct KernelTimesec
{
	int64_t t;
	uint32_t west_sec; // seconds east of UTC, despite the name
	uint32_t dst_sec;
};

// GitHub #17: main-boot.cpp's 1 when a jailbreak request or port answered. Weak: the PC builds of this file have none (taken as 1).
extern "C" int g_jailbreak_ok __attribute__((weak));

extern "C" {
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance instance, const char* pName);
int scePadInit(void);
int scePadOpen(int32_t userId, int32_t type, int32_t index, const void* param);
int scePadClose(int32_t handle);
int scePadReadState(int32_t handle, void* data);
int sceUserServiceInitialize(const void* params);
int sceUserServiceGetInitialUser(int32_t* userId);
int sceKernelConvertUtcToLocaltime(time_t utc, time_t* local, KernelTimesec* sec, uint64_t* dst_sec);
int sceSystemServiceParamGetInt(int param, int* value);
int sceSystemServiceHideSplashScreen(void);
int sceKernelGetModuleList(int32_t* handles, size_t count, size_t* actual);
int sceKernelGetModuleInfo(int32_t handle, void* info);
int sceKernelLoadStartModule(const char* path, size_t args, const void* argp, uint32_t flags, void* opt, int* res);
int sceKernelDlsym(int handle, const char* symbol, void** addrp);
// 2026-10-05: where the texture packs' threads run (libkernel; orbis-shims/orbis_eeprof.cpp uses the same calls).
int scePthreadGetaffinity(pthread_t thread, unsigned long long* mask);
int scePthreadSetaffinity(pthread_t thread, unsigned long long mask);
int scePthreadGetprio(pthread_t thread, int* prio);
int scePthreadSetprio(pthread_t thread, int prio); // 2.11: 256 (highest) .. 767 (lowest); 700 is the default
int sceKernelGetCurrentCpu(void);
// b176: the flexible memory still free, in bytes (orbis-shims/orbis_memprobe.cpp and main-boot.cpp use the same call): the 7z unpack asks before it takes a dictionary.
int sceKernelAvailableFlexibleMemorySize(unsigned long long* size);
#ifdef PS5SX2_IME_IMPORT
int sceImeDialogInit(void* param, void* extended);
int sceImeDialogGetStatus(void);
int sceImeDialogGetResult(void* result);
int sceImeDialogTerm(void);
#endif

// libSceNet, libSceSsl and libSceHttp2 as the payload SDK's http2_get sample declares them. The
// system loads all three into every app already, so linking them adds nothing at start-up.
int sceNetInit(void);
int sceNetPoolCreate(const char* name, int size, int flags);
int sceNetPoolDestroy(int pool);
int sceSslInit(size_t pool_size);
int sceSslTerm(int ctx);
int sceHttp2Init(int net_pool, int ssl_ctx, size_t pool_size, int max_requests);
int sceHttp2Term(int ctx);
int sceHttp2CreateTemplate(int ctx, const char* user_agent, int http_version, int auto_proxy);
int sceHttp2DeleteTemplate(int tmpl);
int sceHttp2CreateRequestWithURL(int tmpl, const char* method, const char* url, uint64_t content_length);
int sceHttp2DeleteRequest(int req);
int sceHttp2SendRequest(int req, const void* data, size_t size);
int sceHttp2GetStatusCode(int req, int* status);
int sceHttp2ReadData(int req, void* data, size_t size);
int sceHttp2SetResolveTimeOut(int id, uint32_t usec);
int sceHttp2SetConnectTimeOut(int id, uint32_t usec);
int sceHttp2SetSendTimeOut(int id, uint32_t usec);
int sceHttp2SetRecvTimeOut(int id, uint32_t usec);
int sceHttp2AbortRequest(int req);
int sceHttp2SetTimeOut(int id, uint32_t usec);
int sceHttp2SetAutoRedirect(int id, int enable);
int sceNetCtlInit(void);
void sceNetCtlTerm(void);
int sceNetCtlGetState(int* state);

// libSceAudioOut, as orbis-shims/ProsperoAudio.cpp declares it for PCSX2's own output.
int sceAudioOutInit(void);
int sceAudioOutOpen(int userId, int type, int index, unsigned int len, unsigned int freq, unsigned int param);
int sceAudioOutOutput(int handle, const void* p);
int sceAudioOutClose(int handle);
}

// The fonts, embedded: PCSX2's Roboto (Apache-2.0) and PromptFont (OFL-1.1), from its resources.
#ifndef FE_FONT_DIR
#error "FE_FONT_DIR must name PCSX2's bin/resources/fonts"
#endif
#define FE_INCBIN(sym, file) \
	__asm__(".section .rodata." #sym ",\"a\",@progbits\n" \
			".balign 16\n" \
			".global " #sym "\n" #sym ":\n" \
			".incbin \"" FE_FONT_DIR "/" file "\"\n" \
			".global " #sym "_end\n" #sym "_end:\n" \
			".byte 0\n" \
			".previous\n")
FE_INCBIN(fe_font_text, "Roboto-Regular.ttf");
FE_INCBIN(fe_font_icons, "promptfont.otf");
// 2.31 (AI-assisted): Font Awesome Free's solid icons (SIL OFL 1.1; the icons CC BY 4.0), for the in-game menu's rows.
FE_INCBIN(fe_font_symbols, "fa-solid-900.ttf");
extern "C" const uint8_t fe_font_text[], fe_font_text_end[], fe_font_icons[], fe_font_icons_end[], fe_font_symbols[],
	fe_font_symbols_end[];

// vk-285-50: the frontend's own files (frontend/assets): Font Awesome Free's brands font (SIL OFL
// 1.1) for the handles' icons, and the settings page with its two icons (Font Awesome, CC BY 4.0).
#ifndef FE_ASSET_DIR
#error "FE_ASSET_DIR must name frontend/assets"
#endif
#define FE_INCBIN_ASSET(sym, file) \
	__asm__(".section .rodata." #sym ",\"a\",@progbits\n" \
			".balign 16\n" \
			".global " #sym "\n" #sym ":\n" \
			".incbin \"" FE_ASSET_DIR "/" file "\"\n" \
			".global " #sym "_end\n" #sym "_end:\n" \
			".byte 0\n" \
			".previous\n")
FE_INCBIN_ASSET(fe_font_brands, "fonts/fa-brands-400.otf");
FE_INCBIN_ASSET(fe_web_page, "web/index.html");
FE_INCBIN_ASSET(fe_web_discord, "web/discord.svg");
FE_INCBIN_ASSET(fe_web_x, "web/x-twitter.svg");
// vk-285-51: the recommended settings the page's Recommended button restores.
FE_INCBIN_ASSET(fe_presets, "presets.ini");
// 2.11: the community's Google Drive HD texture packs, for the HD texture pack row (fe_texpacks.h ParseExtraTexturePacks).
FE_INCBIN_ASSET(fe_hd_sources, "hd-pack-sources.json");
// 2.11: LaunchBox's art by PS2 serial (fe_launchbox.h; made by tools/make_launchbox_covers.py).
FE_INCBIN_ASSET(fe_launchbox, "launchbox-covers.txt");
// 2.60 (swordpdf, 2026-11-23: "we never ship the ps2 open source bios again. its created a ton of issues"): PS5SX2 carries no open BIOS. The
// eboot no longer embeds OpenPS2BIOS (2.20-2.50 did) nor reads it from the app's folder, so there is nothing to offer: the shelf's BIOS
// question, the settings and every start know only a BIOS of the player's own, dumped from their PS2. An image an older build wrote to
// cache/openps2bios/ is not used either (main-boot.cpp orbis_open_bios_ready asks this).
bool orbis_frontend_open_bios_image(const unsigned char** data, size_t* size, const unsigned char** licence, size_t* licence_size)
{
	*data = nullptr;
	*size = 0;
	*licence = nullptr;
	*licence_size = 0;
	return false;
}
extern "C" const uint8_t fe_font_brands[], fe_font_brands_end[], fe_web_page[], fe_web_page_end[], fe_web_discord[],
	fe_web_discord_end[], fe_web_x[], fe_web_x_end[], fe_presets[], fe_presets_end[], fe_hd_sources[], fe_hd_sources_end[], fe_launchbox[],
	fe_launchbox_end[];

// main-boot.cpp (2026-10-05): the folder the emulator would take a game's texture pack from (a USB drive, the settings
// page's folder, /data), for the HD texture pack row.
std::string OrbisTexturesGameDir(const std::string& serial, std::string& how);

namespace
{
using namespace fe;

// xlenore/ps2-covers, the default set: <serial>.jpg, 512x736 (the same source as the user's Twiso).
constexpr const char* kCoverUrl = "https://raw.githubusercontent.com/xlenore/ps2-covers/main/covers/default/${serial}.jpg";

// The key sounds' output: a port on the main output, float stereo at 48 kHz in 256-frame grains,
// opened the way PCSX2's own output opens it once the game runs (system user, main port, format 4),
// and a thread that mixes whatever is playing into each grain. sceAudioOutOutput blocks until the
// previous grain has been consumed, which paces the thread.
class AudioOut
{
public:
	bool Start(Mixer* mixer)
	{
		const int init = sceAudioOutInit(); // PCSX2's output calls it again later and ignores the error
		m_handle = sceAudioOutOpen(255, 0, 0, kGrain, SoundBank::kRate, 4);
		std::printf("[frontend] sound: sceAudioOutInit %x, port %x\n", static_cast<unsigned>(init), static_cast<unsigned>(m_handle));
		if (m_handle < 0)
			return false;
		m_mixer = mixer;
		m_thread = std::thread([this]() { Run(); });
		return true;
	}

	void Stop()
	{
		m_quit.store(true);
		if (m_thread.joinable())
			m_thread.join();
		if (m_handle >= 0)
			sceAudioOutClose(m_handle);
		m_handle = -1;
	}

private:
	static constexpr unsigned kGrain = 256;

	void Run()
	{
		alignas(64) float buf[kGrain * 2];
		while (!m_quit.load(std::memory_order_relaxed))
		{
			m_mixer->Mix(buf, static_cast<int>(kGrain));
			sceAudioOutOutput(m_handle, buf);
		}
	}

	Mixer* m_mixer = nullptr;
	int m_handle = -1;
	std::atomic<bool> m_quit{false};
	std::thread m_thread;
};

// libScePad's state, as game_select.cpp and main-boot.cpp read it.
struct PadData
{
	uint32_t buttons;
	uint8_t lx, ly, rx, ry, l2, r2, pad0, pad1;
	uint8_t rest[256];
};
constexpr uint32_t kPadRight = 0x20, kPadLeft = 0x80, kPadCross = 0x4000, kPadOptions = 0x8, kPadL1 = 0x400,
				   kPadR1 = 0x800;
// vk-285-114: the options sheet's buttons.
constexpr uint32_t kPadUp = 0x10, kPadDown = 0x40, kPadTriangle = 0x1000, kPadCircle = 0x2000, kPadSquare = 0x8000;
constexpr uint32_t kPadL2 = 0x100, kPadR2 = 0x200; // vk-285-116: the sheet's tabs
constexpr uint32_t kPadR3 = 0x4; // 2.11: the right stick's click: holds the picked case turned over

double Now()
{
	timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return static_cast<double>(ts.tv_sec) + ts.tv_nsec * 1e-9;
}

// The time of day in the console's time zone and clock format.
std::string Clock()
{
	const time_t utc = time(nullptr);
	time_t local = utc;
	// Room to spare after both outputs, so a firmware that writes more cannot reach our locals.
	KernelTimesec sec[2] = {};
	uint64_t dst[2] = {};
	if (sceKernelConvertUtcToLocaltime(utc, &local, &sec[0], &dst[0]) != 0)
		local = utc;
	struct tm tm = {};
	gmtime_r(&local, &tm);
	static int s_format = -1;
	if (s_format < 0)
	{
		int v = 1;
		s_format = sceSystemServiceParamGetInt(3 /* time format */, &v) == 0 ? v : 1;
	}
	char buf[16];
	if (s_format == 0) // 12-hour
		std::snprintf(buf, sizeof(buf), "%d:%02d %s", (tm.tm_hour + 11) % 12 + 1, tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
	else
		std::snprintf(buf, sizeof(buf), "%02d:%02d", tm.tm_hour, tm.tm_min);
	return buf;
}

// ---- HTTPS through libSceHttp2, on the cover worker's thread only ----
struct Http
{
	bool tried = false, ok = false, netctl = false;
	int pool = -1, ssl = -1, ctx = -1, tmpl = -1;
	std::atomic<int> active{-1}; // the request in flight, for Abort from the main thread
	// vk-285-110: set by Abort, so a request that was still being set up when it ran doesn't start
	// (Abort only reaches a request once `active` holds it).
	std::atomic<bool> stopping{false};
	// vk-285-110: Abort's call and the worker's delete of the same request never overlap.
	std::mutex abort_mutex;

	// The worker, done with `req`: out of `active` (after any Abort call on it), then deleted.
	void Release(int req)
	{
		{
			std::lock_guard<std::mutex> lock(abort_mutex);
			active = -1;
		}
		sceHttp2DeleteRequest(req);
	}

	bool Init()
	{
		if (tried)
			return ok;
		tried = true;
		// Is there a network at all? vk-285-41's first download never came back (100+ s): an
		// offline console must not wait on the resolver. State 3 is "IP address obtained"; a state
		// the call cannot tell leaves the decision to the request itself.
		const int nc = sceNetCtlInit();
		netctl = nc == 0;
		int state[4] = {-1, 0, 0, 0}; // room to spare, as with the time call
		const int gs = sceNetCtlGetState(state);
		std::printf("[frontend] netctl: init %#x, state %d (%#x)\n", static_cast<unsigned>(nc), state[0],
			static_cast<unsigned>(gs));
		std::fflush(stdout);
		if (gs == 0 && state[0] >= 0 && state[0] < 3)
		{
			std::printf("[frontend] the console is not connected; no cover downloads this time\n");
			std::fflush(stdout);
			return false;
		}
		const int net = sceNetInit(); // an error here only means it was up already
		pool = sceNetPoolCreate("pcsx2-frontend", 64 * 1024, 0);
		ssl = pool >= 0 ? sceSslInit(256 * 1024) : -1;
		ctx = ssl >= 0 ? sceHttp2Init(pool, ssl, 256 * 1024, 1) : -1;
		tmpl = ctx >= 0 ? sceHttp2CreateTemplate(ctx, "PS5SX2/1.0", 3, 1) : -1;
		std::printf("[frontend] https: net %#x pool %#x ssl %#x http2 %#x template %#x\n", static_cast<unsigned>(net),
			static_cast<unsigned>(pool), static_cast<unsigned>(ssl), static_cast<unsigned>(ctx), static_cast<unsigned>(tmpl));
		std::fflush(stdout);
		if (tmpl < 0)
			return false;
		ok = true;
		return true;
	}

	// Main thread, at shutdown: fails the request in flight so the worker can finish.
	void Abort()
	{
		stopping.store(true); // before reading `active`: Get stores `active`, then reads this
		std::lock_guard<std::mutex> lock(abort_mutex);
		const int req = active.load();
		if (req >= 0)
		{
			const int r = sceHttp2AbortRequest(req);
			std::printf("[frontend] aborted request %#x: %#x\n", static_cast<unsigned>(req), static_cast<unsigned>(r));
			std::fflush(stdout);
		}
	}

	// After the worker has stopped: gives the pools back.
	void Term()
	{
		if (tmpl >= 0)
			sceHttp2DeleteTemplate(tmpl);
		if (ctx >= 0)
			sceHttp2Term(ctx);
		if (ssl >= 0)
			sceSslTerm(ssl);
		if (pool >= 0)
			sceNetPoolDestroy(pool);
		if (netctl)
			sceNetCtlTerm();
		tmpl = ctx = ssl = pool = -1;
		tried = ok = netctl = false;
		stopping = false;
	}

	// The HTTP status, or -1 when the request could not be made at all. Every step is logged with
	// its time: vk-285-41's first request never returned, and the log could not say where.
	int Get(const std::string& url, std::vector<uint8_t>& out)
	{
		if (stopping || !Init())
			return -1;
		const double t0 = Now();
		auto ms = [&] { return (Now() - t0) * 1000.0; };
		const int req = sceHttp2CreateRequestWithURL(tmpl, "GET", url.c_str(), 0);
		std::printf("[frontend] get %s: request %#x\n", url.c_str(), static_cast<unsigned>(req));
		std::fflush(stdout);
		if (req < 0)
			return -1;
		// On the request, as Swordpdf/Twiso's working cover fetcher sets them (microseconds): each
		// phase 10 s, the whole request 20 s, redirects followed.
		const int t_resolve = sceHttp2SetResolveTimeOut(req, 10 * 1000 * 1000);
		const int t_connect = sceHttp2SetConnectTimeOut(req, 10 * 1000 * 1000);
		const int t_send = sceHttp2SetSendTimeOut(req, 10 * 1000 * 1000);
		const int t_recv = sceHttp2SetRecvTimeOut(req, 10 * 1000 * 1000);
		const int t_total = sceHttp2SetTimeOut(req, 20 * 1000 * 1000);
		const int redirect = sceHttp2SetAutoRedirect(req, 1);
		std::printf("[frontend] get: timeouts %#x %#x %#x %#x %#x, redirect %#x\n", static_cast<unsigned>(t_resolve),
			static_cast<unsigned>(t_connect), static_cast<unsigned>(t_send), static_cast<unsigned>(t_recv),
			static_cast<unsigned>(t_total), static_cast<unsigned>(redirect));
		std::fflush(stdout);
		active = req;
		if (stopping) // Abort ran while this request was being set up, before `active` held it
		{
			Release(req);
			std::printf("[frontend] get: stopped before sending\n");
			std::fflush(stdout);
			return -1;
		}
		int status = -1;
		const int sent = sceHttp2SendRequest(req, nullptr, 0);
		const int got = sent == 0 ? sceHttp2GetStatusCode(req, &status) : -1;
		std::printf("[frontend] get: send %#x, status %d (%#x) after %.0f ms\n", static_cast<unsigned>(sent), status,
			static_cast<unsigned>(got), ms());
		std::fflush(stdout);
		if (sent != 0 || got != 0)
			status = -1;
		else if (status == 200)
		{
			std::vector<uint8_t> buf(64 * 1024);
			for (;;)
			{
				const int n = sceHttp2ReadData(req, buf.data(), buf.size());
				if (n < 0)
				{
					std::printf("[frontend] get: read %#x after %zu bytes\n", static_cast<unsigned>(n), out.size());
					status = -1;
					break;
				}
				if (n == 0)
					break;
				out.insert(out.end(), buf.begin(), buf.begin() + n);
				if (out.size() > (16u << 20))
				{
					status = -1;
					break;
				}
			}
			std::printf("[frontend] get: %zu bytes in %.0f ms\n", out.size(), ms());
			std::fflush(stdout);
		}
		Release(req);
		return status;
	}
};
Http g_http;

// ---- 2026-10-05 (AI-assisted): the HD texture packs' downloads (fe_texpacks.h) -----------------------------------------
// archive.org's file list and the packs, in ranges of up to 32 MB that the manager asks for one after another, over our
// own HTTPS (fe_https.h). The console's libSceHttp2 can't do it after the jailbreak: libSceSsl can't reach its certificate
// store there, and with roots handed to it, it still can't follow archive.org's cross-signed chain (texnet3-5 on the
// console). mbedTLS checks each server's chain against Mozilla's roots, and its name; texnet6 fetched the list and a whole
// pack through the download redirect this way on the console. Needs proper testing in the app.
struct TexHttp
{
	explicit TexHttp(const char* name = "pcsx2-texpacks", const char* tag = "texpacks")
		: pool_name(name)
		, log_tag(tag)
	{
	}
	const char* pool_name; // 2026-10-08: a second client for the online patches (its own pool and log tag)
	const char* log_tag;
	std::mutex mutex; // the client's setup
	int pool = -1;
	std::unique_ptr<HttpsClient> client;

	// The client, made once the console is online; null (and tried again next time) when it isn't.
	HttpsClient* Client()
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (client)
			return client.get();
		// NetCtl stays up once started (the covers and DEV9's DNS lookup use it too): no sceNetCtlTerm here.
		(void)sceNetCtlInit();
		int state[4] = {-1, 0, 0, 0};
		const int gs = sceNetCtlGetState(state);
		if (gs == 0 && state[0] >= 0 && state[0] < 3)
		{
			std::printf("[%s] the console is not connected (netctl state %d)\n", log_tag, state[0]);
			std::fflush(stdout);
			return nullptr;
		}
		sceNetInit();
		if (pool < 0)
			pool = sceNetPoolCreate(pool_name, 64 * 1024, 0);
		if (pool < 0)
		{
			std::printf("[%s] no libnet pool (%#x)\n", log_tag, static_cast<unsigned>(pool));
			std::fflush(stdout);
			return nullptr;
		}
		const char* const tag = log_tag;
		auto made = std::make_unique<HttpsClient>(MakeConsoleHttpsPlatform(pool, [tag](const std::string& line) {
			std::printf("[%s] %s\n", tag, line.c_str());
			std::fflush(stdout);
		}));
		std::string error;
		if (!made->Init(error))
			return nullptr; // the client said why
		client = std::move(made);
		return client.get();
	}

	void Term()
	{
		std::lock_guard<std::mutex> lock(mutex);
		client.reset();
		if (pool >= 0)
			sceNetPoolDestroy(pool);
		pool = -1;
	}

	// Fails the request in flight (another thread: Cancel, the shelf's end).
	void Abort()
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (client)
			client->Abort();
	}

	// One GET: the whole answer (ranged false) or bytes [offset, offset + length). The HTTP status, or < 0 (-3: the
	// server ignored a range after the file's start, and nothing was delivered).
	int Get(const std::string& url, bool ranged, uint64_t offset, uint64_t length, const std::function<bool(const void*, size_t)>& sink)
	{
		HttpsClient* c = Client();
		if (!c)
			return -1;
		// A 32 MB range: 15 minutes at most; the list: a minute.
		return c->Get(url, ranged, offset, length, sink, ranged ? 900 * 1000 : 60 * 1000);
	}

	// 2.11: what the last Get's answer said about the file (HttpsClient::LastTotal, LastContentType).
	uint64_t LastTotal()
	{
		HttpsClient* c = Client();
		return c ? c->LastTotal() : 0;
	}
	std::string LastContentType()
	{
		HttpsClient* c = Client();
		return c ? c->LastContentType() : std::string();
	}
};
TexHttp g_texhttp;
TexHttp g_patchhttp("pcsx2-patches", "patches"); // 2026-10-08: the online patches' own client (fe_patchdl.h)
TexHttp g_coverhttp("pcsx2-covers", "covers");   // 2026-10-10: the shelf's cover downloads (CoverGet)
TexHttp g_updhttp("pcsx2-update", "update");     // 180: the System update row's look at GitHub (fe_update.h)

// 2026-10-10 (AI-assisted): the shelf's cover downloads, after the jailbreak, over our own HTTPS. libSceHttp2 fails there
// (0x8095F00C; texnet6 fetched raw.githubusercontent.com with this client on the console), so the shelf's first download
// failed, the network counted as down for the session, and NFS and USB games waited for the prefetch before the
// jailbreak: 30 s a start, about 85 covers. Needs proper testing on the console.
int CoverGet(const std::string& url, std::vector<uint8_t>& out)
{
	HttpsClient* c = g_coverhttp.Client();
	if (!c)
		return -1;
	out.clear();
	return c->Get(url, false, 0, 0, [&out](const void* p, size_t n) {
		const uint8_t* b = static_cast<const uint8_t*>(p);
		out.insert(out.end(), b, b + n);
		return out.size() <= (16u << 20);
	}, 20 * 1000);
}

// 2.11 (AI-assisted; swordpdf: "we can use this for the best covers"): LaunchBox's art by serial. The list built into the app, then the
// player's own (cache/launchbox-covers.txt, same shape) over it. Made once; null with the flag file flags/nolaunchbox. The shelf's covers
// and the prefetch before the jailbreak both take it.
std::shared_ptr<const LaunchboxIndex> LaunchboxArtIndex(const std::string& cache_dir)
{
	static std::shared_ptr<const LaunchboxIndex> s_index;
	static bool s_done = false;
	if (s_done)
		return s_index;
	s_done = true;
	if (OrbisFlag("nolaunchbox"))
	{
		std::printf("[covers] LaunchBox art is off (flags/nolaunchbox)\n");
		std::fflush(stdout);
		return nullptr;
	}
	auto index = std::make_shared<LaunchboxIndex>();
	const size_t built_in = index->Add(std::string(reinterpret_cast<const char*>(fe_launchbox), static_cast<size_t>(fe_launchbox_end - fe_launchbox)));
	size_t own = 0;
	if (!cache_dir.empty())
		if (FILE* f = std::fopen((cache_dir + "/launchbox-covers.txt").c_str(), "rb"))
		{
			std::string text;
			char buf[4096];
			size_t n;
			while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0 && text.size() < (8u << 20))
				text.append(buf, n);
			std::fclose(f);
			own = index->Add(text);
		}
	std::printf("[covers] LaunchBox art for %zu serials (%zu built in, %zu from cache/launchbox-covers.txt)\n", index->Size(), built_in, own);
	std::fflush(stdout);
	s_index = std::move(index);
	return s_index;
}

// The free space of a folder's disk for the texture packs, or UINT64_MAX when the console won't say (the manager then
// skips its room check; a full disk still fails the writes, which it reports). Two ways crashed the app on the console:
// statvfs (pr9f: libSceLibcInternal's jumps through a libkernel import an app doesn't get; klog: SIGSEGV at an address
// with nothing there) and the SDK libc's statfs stub (pr9g: a system call from outside libkernel; no report at all).
// This asks libkernel's own _fstatfs, looked up by name in the loaded modules as orbis-shims/ProsperoKbdMouse.cpp does,
// so a console without it gets a null and an "unknown", never a jump to nowhere. Needs testing on the console.
// Where a thread runs: "cpu N, priority P, cpus MASK".
std::string ThreadPlace()
{
	unsigned long long mask = 0;
	int prio = -1;
	const int got = scePthreadGetaffinity(pthread_self(), &mask);
	scePthreadGetprio(pthread_self(), &prio);
	char buf[96];
	std::snprintf(buf, sizeof(buf), "cpu %d, priority %d, cpus %s%llx", sceKernelGetCurrentCpu(), prio, got == 0 ? "0x" : "? ", mask);
	return buf;
}

// The start of each texture-pack thread (TexturePackPlatform::thread_start). A thread takes the CPUs of the thread that
// made it, and the console's first unpack ran some 25 times slower than the same work in a payload (pr9h: 13,200 files
// in over 30 minutes; a payload wrote about 190 files a second): if the shelf's thread is held to one CPU, the
// texture packs' threads share it with a thread that waits for every frame. So they get all 13 of the title's CPUs (0 to
// 12, as measured for the RPCS3 port). Logged, with what the system answered. Needs testing on the console.
void TexturePackThreadStart(const char* role)
{
	constexpr unsigned long long kTitleCpus = 0x1fffull;
	unsigned long long mask = 0;
	const std::string before = ThreadPlace();
	std::string what;
	if (scePthreadGetaffinity(pthread_self(), &mask) == 0 && mask != 0 && (mask & kTitleCpus) != kTitleCpus)
	{
		const int rc = scePthreadSetaffinity(pthread_self(), kTitleCpus);
		char buf[64];
		std::snprintf(buf, sizeof(buf), "; all the title's CPUs: %s", rc == 0 ? "yes" : "refused");
		what = buf;
		if (rc != 0)
		{
			std::snprintf(buf, sizeof(buf), " (%#x)", static_cast<unsigned>(rc));
			what += buf;
		}
	}
	// 2.11 (swordpdf: "speed up texture pack extraction ... make sure to not slow the menu down"): the unpacking and its writers run at the lowest
	// priority, so the shelf's own thread (and a game's) keeps the CPUs it wants; with 13 CPUs there is room for both. Flag texpack_fullprio leaves them at 700.
	if (!OrbisFlag("texpack_fullprio"))
	{
		const int rc = scePthreadSetprio(pthread_self(), 767);
		char buf[64];
		std::snprintf(buf, sizeof(buf), "; lowest priority: %s", rc == 0 ? "yes" : "refused");
		what += buf;
		if (rc != 0)
		{
			std::snprintf(buf, sizeof(buf), " (%#x)", static_cast<unsigned>(rc));
			what += buf;
		}
	}
	std::printf("[texpacks] %s thread: %s%s\n", role, before.c_str(), what.c_str());
	std::fflush(stdout);
}

// b176: the flexible memory the system still has free (TexturePackPlatform::free_memory); UINT64_MAX when the system doesn't say.
uint64_t TexturePackFreeMemory()
{
	unsigned long long size = 0;
	if (sceKernelAvailableFlexibleMemorySize(&size) != 0)
		return UINT64_MAX;
	return size;
}

uint64_t TexturePackFreeBytes(const std::string& dir)
{
	using FstatfsFn = int (*)(int, struct statfs*);
	static const FstatfsFn fstatfs_fn = [] {
		int32_t handles[256];
		size_t count = 0;
		FstatfsFn found = nullptr;
		if (sceKernelGetModuleList(handles, 256, &count) == 0)
		{
			for (size_t i = 0; i < count && i < 256 && !found; i++)
			{
				void* address = nullptr;
				if (sceKernelDlsym(handles[i], "_fstatfs", &address) == 0 && address)
					found = reinterpret_cast<FstatfsFn>(address);
			}
		}
		std::printf("[texpacks] free space: %s\n", found ? "libkernel's _fstatfs" : "no _fstatfs in this process (no room check)");
		std::fflush(stdout);
		return found;
	}();
	if (!fstatfs_fn)
		return UINT64_MAX;
	const int fd = open(dir.c_str(), O_RDONLY);
	if (fd < 0)
		return UINT64_MAX;
	// Room to spare in case the kernel's struct is bigger than the header's.
	union
	{
		struct statfs s;
		char room[sizeof(struct statfs) + 1024];
	} v;
	std::memset(&v, 0, sizeof(v));
	const int rc = fstatfs_fn(fd, &v.s);
	close(fd);
	if (rc != 0 || v.s.f_bsize == 0 || v.s.f_bavail < 0)
		return UINT64_MAX;
	const uint64_t bytes = static_cast<uint64_t>(v.s.f_bavail) * v.s.f_bsize;
	static std::atomic<bool> said{false};
	if (!said.exchange(true))
	{
		std::printf("[texpacks] free space in %s: %llu MB\n", dir.c_str(), static_cast<unsigned long long>(bytes >> 20));
		std::fflush(stdout);
	}
	return bytes;
}


// ---- The display ----
struct Display
{
	Vk vk;
	VkInstance instance = VK_NULL_HANDLE;
	VkPhysicalDevice pd = VK_NULL_HANDLE;
	VkDevice device = VK_NULL_HANDLE;
	uint32_t qf = 0;
	VkQueue queue = VK_NULL_HANDLE;
	VkSurfaceKHR surface = VK_NULL_HANDLE;
	VkSwapchainKHR swapchain = VK_NULL_HANDLE;
	std::vector<VkImage> images;
	VkExtent2D extent = {};
	VkSemaphore acquired[2] = {}, rendered[2] = {};
	bool high_rate = false; // 2.62: OrbisFrontendPaths::shelf_120hz (PS5SX2/Shelf120Hz): the mode nearest 120 Hz, else the one nearest 60

	bool Fail(const char* what, VkResult r)
	{
		std::printf("[frontend] %s failed: %d\n", what, static_cast<int>(r));
		std::fflush(stdout);
		return false;
	}

	bool Init()
	{
		const char* missing = nullptr;
		if (!vk.LoadGlobal(vk_icdGetInstanceProcAddr, &missing))
		{
			std::printf("[frontend] no %s\n", missing);
			return false;
		}
		const char* inst_ext[2] = {"VK_KHR_surface", "VK_KHR_display"};
		VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
		ai.pApplicationName = "PS5SX2 frontend";
		ai.apiVersion = VK_API_VERSION_1_1;
		VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
		ici.pApplicationInfo = &ai;
		ici.enabledExtensionCount = 2;
		ici.ppEnabledExtensionNames = inst_ext;
		VkResult r = vk.vkCreateInstance(&ici, nullptr, &instance);
		if (r != VK_SUCCESS)
			return Fail("vkCreateInstance", r);
		if (!vk.LoadInstance(instance, true, &missing))
		{
			std::printf("[frontend] no %s\n", missing);
			return false;
		}
		uint32_t count = 1;
		r = vk.vkEnumeratePhysicalDevices(instance, &count, &pd);
		if ((r != VK_SUCCESS && r != VK_INCOMPLETE) || count == 0)
			return Fail("vkEnumeratePhysicalDevices", r);
		uint32_t qcount = 0;
		vk.vkGetPhysicalDeviceQueueFamilyProperties(pd, &qcount, nullptr);
		std::vector<VkQueueFamilyProperties> qfs(qcount);
		vk.vkGetPhysicalDeviceQueueFamilyProperties(pd, &qcount, qfs.data());
		qf = UINT32_MAX;
		for (uint32_t i = 0; i < qcount; i++)
			if (qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
			{
				qf = i;
				break;
			}
		if (qf == UINT32_MAX)
			return Fail("a graphics queue", VK_ERROR_UNKNOWN);
		const float prio = 1.0f;
		VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
		qi.queueFamilyIndex = qf;
		qi.queueCount = 1;
		qi.pQueuePriorities = &prio;
		const char* dev_ext[1] = {"VK_KHR_swapchain"};
		VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
		dci.queueCreateInfoCount = 1;
		dci.pQueueCreateInfos = &qi;
		dci.enabledExtensionCount = 1;
		dci.ppEnabledExtensionNames = dev_ext;
		r = vk.vkCreateDevice(pd, &dci, nullptr, &device);
		if (r != VK_SUCCESS)
			return Fail("vkCreateDevice", r);
		if (!vk.LoadDevice(device, true, &missing))
		{
			std::printf("[frontend] no %s\n", missing);
			return false;
		}
		vk.vkGetDeviceQueue(device, qf, 0, &queue);
		return CreateSurface() && CreateSwapchain();
	}

	// As PCSX2's VKSwapChain does on the PS5: the first display with a mode, its largest mode (of equally
	// large ones the one nearest 60 Hz, vk-285-115), and a plane that can drive it.
	bool CreateSurface()
	{
		uint32_t display_count = 0;
		if (vk.vkGetPhysicalDeviceDisplayPropertiesKHR(pd, &display_count, nullptr) != VK_SUCCESS || !display_count)
			return Fail("vkGetPhysicalDeviceDisplayPropertiesKHR", VK_ERROR_UNKNOWN);
		std::vector<VkDisplayPropertiesKHR> displays(display_count);
		vk.vkGetPhysicalDeviceDisplayPropertiesKHR(pd, &display_count, displays.data());
		uint32_t plane_count = 0;
		if (vk.vkGetPhysicalDeviceDisplayPlanePropertiesKHR(pd, &plane_count, nullptr) != VK_SUCCESS || !plane_count)
			return Fail("vkGetPhysicalDeviceDisplayPlanePropertiesKHR", VK_ERROR_UNKNOWN);
		std::vector<VkDisplayPlanePropertiesKHR> planes(plane_count);
		vk.vkGetPhysicalDeviceDisplayPlanePropertiesKHR(pd, &plane_count, planes.data());
		VkDisplayKHR display = VK_NULL_HANDLE;
		VkDisplayModePropertiesKHR mode = {};
		for (const VkDisplayPropertiesKHR& d : displays)
		{
			uint32_t mode_count = 0;
			if (vk.vkGetDisplayModePropertiesKHR(pd, d.display, &mode_count, nullptr) != VK_SUCCESS || !mode_count)
				continue;
			std::vector<VkDisplayModePropertiesKHR> modes(mode_count);
			vk.vkGetDisplayModePropertiesKHR(pd, d.display, &mode_count, modes.data());
			// 2026-11-24 (AI-assisted; owner: the shelf "doesn't feel smooth at all now"; with 120 Hz "feels good", "yes, make it
			// default"): the mode nearest 120 Hz, where the display offers one (the driver offers 119.88 Hz modes when the title
			// declares high frame rates and the output supports them, else only 59.94 Hz ones); the flag shelf60 keeps the shelf at
			// 60 Hz. On the owner's Pro: at 60 Hz the shelf drew all 300 frames of every 5 s while scrolling (the worst 17-22 ms) and
			// still felt choppy after a game at 120 Hz; at 119.88 Hz it draws 600 (the worst 9-15 ms).
			// 2.62 (owner: "i also dont want 120hz by default at all times. can we make a toggle in the settings"): only with the
			// setting Shelf at 120 Hz (PS5SX2/Shelf120Hz, off by default); else the mode nearest 60 Hz, as before 11-24.
			const int64_t target_mhz = high_rate && !OrbisFlag("shelf60") ? 120000 : 60000;
			auto off_target = [target_mhz](const VkDisplayModePropertiesKHR& x) {
				const int64_t mhz = static_cast<int64_t>(x.parameters.refreshRate);
				return mhz > target_mhz ? mhz - target_mhz : target_mhz - mhz;
			};
			for (const VkDisplayModePropertiesKHR& m : modes)
			{
				const uint64_t area = static_cast<uint64_t>(m.parameters.visibleRegion.width) * m.parameters.visibleRegion.height;
				const uint64_t best = static_cast<uint64_t>(mode.parameters.visibleRegion.width) * mode.parameters.visibleRegion.height;
				if (!display || area > best || (area == best && off_target(m) < off_target(mode)))
				{
					display = d.display;
					mode = m;
				}
			}
			if (display)
				break;
		}
		if (!display)
			return Fail("a display mode", VK_ERROR_UNKNOWN);
		uint32_t plane = UINT32_MAX;
		for (uint32_t i = 0; i < plane_count; i++)
			if (planes[i].currentDisplay == VK_NULL_HANDLE || planes[i].currentDisplay == display)
			{
				plane = i;
				break;
			}
		if (plane == UINT32_MAX)
			return Fail("a display plane", VK_ERROR_UNKNOWN);
		const VkDisplaySurfaceCreateInfoKHR ci = {VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR, nullptr, 0,
			mode.displayMode, plane, planes[plane].currentStackIndex, VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR, 1.0f,
			VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR, mode.parameters.visibleRegion};
		const VkResult r = vk.vkCreateDisplayPlaneSurfaceKHR(instance, &ci, nullptr, &surface);
		if (r != VK_SUCCESS)
			return Fail("vkCreateDisplayPlaneSurfaceKHR", r);
		extent = mode.parameters.visibleRegion;
		std::printf("[frontend] display %ux%u at %.2f Hz, plane %u\n", extent.width, extent.height, mode.parameters.refreshRate / 1000.0,
			plane);
		return true;
	}

	bool CreateSwapchain()
	{
		VkSurfaceCapabilitiesKHR caps = {};
		VkResult r = vk.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, surface, &caps);
		if (r != VK_SUCCESS)
			return Fail("vkGetPhysicalDeviceSurfaceCapabilitiesKHR", r);
		if (caps.currentExtent.width != UINT32_MAX)
			extent = caps.currentExtent;
		uint32_t images_wanted = std::max(2u, caps.minImageCount);
		if (caps.maxImageCount)
			images_wanted = std::min(images_wanted, caps.maxImageCount);
		VkSwapchainCreateInfoKHR sci = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
		sci.surface = surface;
		sci.minImageCount = images_wanted;
		sci.imageFormat = VK_FORMAT_B8G8R8A8_UNORM;
		sci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
		sci.imageExtent = extent;
		sci.imageArrayLayers = 1;
		sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
		sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
		sci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
		sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
		sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
		sci.clipped = VK_TRUE;
		r = vk.vkCreateSwapchainKHR(device, &sci, nullptr, &swapchain);
		if (r != VK_SUCCESS)
			return Fail("vkCreateSwapchainKHR", r);
		uint32_t n = 0;
		vk.vkGetSwapchainImagesKHR(device, swapchain, &n, nullptr);
		images.resize(n);
		vk.vkGetSwapchainImagesKHR(device, swapchain, &n, images.data());
		VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		for (int i = 0; i < 2; i++)
			if (vk.vkCreateSemaphore(device, &si, nullptr, &acquired[i]) != VK_SUCCESS ||
				vk.vkCreateSemaphore(device, &si, nullptr, &rendered[i]) != VK_SUCCESS)
				return Fail("vkCreateSemaphore", VK_ERROR_UNKNOWN);
		std::printf("[frontend] swapchain: %u images %ux%u\n", n, extent.width, extent.height);
		return true;
	}

	void Destroy()
	{
		if (device)
		{
			vk.vkDeviceWaitIdle(device);
			for (int i = 0; i < 2; i++)
			{
				if (acquired[i])
					vk.vkDestroySemaphore(device, acquired[i], nullptr);
				if (rendered[i])
					vk.vkDestroySemaphore(device, rendered[i], nullptr);
				acquired[i] = rendered[i] = VK_NULL_HANDLE;
			}
			if (swapchain)
				vk.vkDestroySwapchainKHR(device, swapchain, nullptr); // ps5vk: closes VideoOut for PCSX2 (RADV keeps it open: the shelf's
				                                                      // last frame, black, stays up until the game's first)
			swapchain = VK_NULL_HANDLE;
			vk.vkDestroyDevice(device, nullptr);
			device = VK_NULL_HANDLE;
		}
		if (surface)
			vk.vkDestroySurfaceKHR(instance, surface, nullptr);
		surface = VK_NULL_HANDLE;
		if (instance)
			vk.vkDestroyInstance(instance, nullptr);
		instance = VK_NULL_HANDLE;
	}
};

std::string ReadLastGame(const std::string& dir)
{
	std::string name;
	if (FILE* f = std::fopen((dir + "/lastgame.txt").c_str(), "r"))
	{
		char buf[512] = {};
		if (std::fgets(buf, sizeof(buf), f))
			name = buf;
		std::fclose(f);
	}
	while (!name.empty() && (name.back() == '\n' || name.back() == '\r'))
		name.pop_back();
	return name;
}

void WriteLastGame(const std::string& dir, const std::string& file)
{
	if (FILE* f = std::fopen((dir + "/lastgame.txt").c_str(), "w"))
	{
		std::fprintf(f, "%s\n", file.c_str());
		std::fclose(f);
	}
}

// ---- Test build 1 (vk-285-55): games on USB drives.

std::string LowerAscii(std::string s)
{
	for (char& c : s)
		if (c >= 'A' && c <= 'Z')
			c = static_cast<char>(c - 'A' + 'a');
	return s;
}

// The disc images (.iso, .chd) straight in `dir`, or -1 when it can't be opened as a folder.
int CountImages(const std::string& dir)
{
	DIR* d = opendir(dir.c_str());
	if (!d)
		return -1;
	int n = 0;
	while (const dirent* e = readdir(d))
		n += IsDiscImageName(e->d_name) ? 1 : 0;
	closedir(d);
	return n;
}

bool OnUsb(const std::string& path)
{
	return path.compare(0, 8, "/mnt/usb") == 0 || path.compare(0, 8, "/mnt/ext") == 0; // 2026-10-08: and the ext/M.2 drives
}

// cache/usb-games.txt, one "<serial>\t<stem>\t<title>" line per USB game: before the jailbreak,
// where covers download, the app may not see the drives, so the covers of the games found on them
// after the jailbreak are fetched at the next start from this list. vk-285-156: NFS shares' games too
// (mounted only after the jailbreak; testers: their covers never came).
// 2026-10-16: a list written for other folders (a games folder set, or since changed; fe_roots.h) is not used: the roots it was written
// for are named in its first line, "#roots <signature>". The usual places' own list ("default") has no such line, as before.
// A list for set folders is written even when empty, so the games of folders no longer set stop downloading covers.
std::string RootsSignature(const OrbisFrontendPaths& p) { return p.roots_signature.empty() ? std::string("default") : p.roots_signature; }

void WriteUsbList(const std::string& path, const std::vector<GameInfo>& games, const std::string& signature)
{
	if (path.empty())
		return;
	std::string body;
	for (const GameInfo& g : games)
		if ((OnUsb(g.path) || OnNetworkShare(g.path)) && !g.serial.empty())
			body += g.serial + "\t" + g.stem + "\t" + g.title + "\n";
	if (body.empty() && signature.compare(0, 7, "default") == 0)
		return; // the usual places found none: the list of an earlier start stays (the drives may just not be in), as always
	const std::string text = signature == "default" ? body : UsbListHeader(signature) + body;
	std::string old;
	if (FILE* f = std::fopen(path.c_str(), "rb"))
	{
		char buf[4096];
		size_t n;
		while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
			old.append(buf, n);
		std::fclose(f);
	}
	if (text == old)
		return;
	const size_t slash = path.rfind('/');
	if (slash != std::string::npos)
		mkdir(path.substr(0, slash).c_str(), 0777);
	if (FILE* f = std::fopen(path.c_str(), "wb"))
	{
		std::fwrite(text.data(), 1, text.size(), f);
		std::fclose(f);
	}
}

// Adds the listed USB games that `games` doesn't hold (by serial), with no image path: enough for the
// cover prefetch, which works from serials. 2026-10-16: only a list written for the roots in use (`signature`, fe_roots.h).
int AddUsbListGames(const std::string& path, std::vector<GameInfo>& games, const std::string& signature)
{
	FILE* f = path.empty() ? nullptr : std::fopen(path.c_str(), "rb");
	if (!f)
		return 0;
	{
		char head[1100] = {}; // the header line, "#roots set:<folders>" (the folders setting is at most 200 characters), or the first line of an old list
		const size_t n = std::fread(head, 1, sizeof(head) - 1, f);
		if (!UsbListMatches(std::string(head, n), signature))
		{
			std::fclose(f);
			return 0;
		}
		std::rewind(f);
	}
	int added = 0;
	char line[1024];
	while (std::fgets(line, sizeof(line), f))
	{
		std::string l = line;
		while (!l.empty() && (l.back() == '\n' || l.back() == '\r'))
			l.pop_back();
		const size_t t1 = l.find('\t'), t2 = t1 == std::string::npos ? t1 : l.find('\t', t1 + 1);
		if (t2 == std::string::npos || t1 == 0)
			continue;
		GameInfo g;
		g.serial = l.substr(0, t1);
		g.stem = l.substr(t1 + 1, t2 - t1 - 1);
		g.title = l.substr(t2 + 1);
		if (std::any_of(games.begin(), games.end(), [&](const GameInfo& x) { return x.serial == g.serial; }))
			continue;
		games.push_back(g);
		added++;
	}
	std::fclose(f);
	return added;
}

// 2026-10-16: the folders the web page, the cover prefetch and the shelf list games from: what main-boot.cpp resolved (fe_roots.h: the
// usual places and the drives, or only the folders the player set, and the NFS shares). A host that fills none gets games/, the top
// folder and the drives as before. With only the set folders (only_set_folders), an empty list is the answer: no fallback.
std::vector<std::string> ScanRoots(const OrbisFrontendPaths& p)
{
	if (!p.game_dirs.empty() || p.only_set_folders)
		return p.game_dirs;
	std::vector<std::string> dirs = {p.games_dir, p.top_dir};
	dirs.insert(dirs.end(), p.usb_dirs.begin(), p.usb_dirs.end()); // test build 1
	return dirs;
}
} // namespace

// 2026-10-05 (AI-assisted): the PS5's own keyboard for the account panel (libSceImeDialog), swordpdf: "use the shell
// keyboard". The parameter block is the PS4 SDK's SceImeDialogParam as shadPS4's reimplementation lays it out (96 bytes);
// its checks there: a password needs the BasicLatin type, the reserved bytes must be zero, the position is in 1920x1080.
// This process may not load the library itself: firmware 11.40 refuses libSceNotification, libSceKeyboard and libSceMouse
// with 0x80020063. So the library is used when it is already in the process (the list of loaded modules is logged once,
// to boot.log), or when the load is allowed; otherwise TextEntryService::open fails and the panel shows its own keyboard.
// With PS5SX2_IME_IMPORT the functions are imported instead (the system loads the library at the app's start, if it will):
// an experiment, since an app whose import is refused doesn't start.
namespace
{
struct ImeDialogParam
{
	int32_t user_id;
	uint32_t type; // 0 default, 1 basic latin, 2 URL, 3 mail, 4 number
	uint64_t supported_languages;
	uint32_t enter_label;
	uint32_t input_method;
	void* filter;
	uint32_t option;
	uint32_t max_text_length;
	char16_t* input_text_buffer;
	float posx, posy;
	uint32_t horizontal_alignment, vertical_alignment; // 0 left/top, 1 centre, 2 right/bottom
	const char16_t* placeholder;
	const char16_t* title;
	int8_t reserved[16];
};
static_assert(sizeof(ImeDialogParam) == 96, "SceImeDialogParam is 96 bytes");
struct ImeDialogResult
{
	uint32_t end_status; // 0 OK, 1 cancelled, 2 aborted
	// The SDKs disagree on the size of what follows (12 bytes, or shadPS4's 12 ints); room for either, so a library
	// that writes all of it can't write past this on the stack.
	int32_t reserved[16];
};
constexpr uint32_t kImeTypeBasicLatin = 1;
constexpr uint32_t kImeOptionNoAutoCapitalization = 0x2, kImeOptionPassword = 0x4, kImeOptionNoLearning = 0x20;
using ImeInitFn = int (*)(ImeDialogParam*, void*);
using ImeStatusFn = int (*)();
using ImeResultFn = int (*)(ImeDialogResult*);
using ImeTermFn = int (*)();

struct SystemKeyboard
{
	bool tried = false;
	ImeInitFn init = nullptr;
	ImeStatusFn status = nullptr;
	ImeResultFn result = nullptr;
	ImeTermFn term = nullptr;
	bool running = false;
	bool relay = false;        // 2.11: the keyboard is up through the ELF loader's payload (ProsperoImeRelay), not in this process
	bool relay_failed = false; // it did not come up once: the panel's own keyboard from then on
	int32_t user = -1;
	char16_t buffer[512 + 1] = {};
	char16_t title[96] = {};
};
SystemKeyboard g_ime;

std::u16string Utf8To16(const std::string& s)
{
	std::u16string out;
	for (size_t i = 0; i < s.size();)
	{
		const unsigned char c = static_cast<unsigned char>(s[i]);
		uint32_t cp = c;
		size_t n = 1;
		if (c >= 0xF0 && i + 3 < s.size())
			cp = ((c & 0x07u) << 18) | ((s[i + 1] & 0x3Fu) << 12) | ((s[i + 2] & 0x3Fu) << 6) | (s[i + 3] & 0x3Fu), n = 4;
		else if (c >= 0xE0 && i + 2 < s.size())
			cp = ((c & 0x0Fu) << 12) | ((s[i + 1] & 0x3Fu) << 6) | (s[i + 2] & 0x3Fu), n = 3;
		else if (c >= 0xC0 && i + 1 < s.size())
			cp = ((c & 0x1Fu) << 6) | (s[i + 1] & 0x3Fu), n = 2;
		i += n;
		if (cp >= 0x10000)
		{
			cp -= 0x10000;
			out += static_cast<char16_t>(0xD800 + (cp >> 10));
			out += static_cast<char16_t>(0xDC00 + (cp & 0x3FF));
		}
		else
			out += static_cast<char16_t>(cp);
	}
	return out;
}

std::string Utf16To8(const char16_t* s)
{
	std::string out;
	for (size_t i = 0; s[i]; i++)
	{
		uint32_t cp = s[i];
		if (cp >= 0xD800 && cp < 0xDC00 && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000)
			cp = 0x10000 + ((cp - 0xD800) << 10) + (s[++i] - 0xDC00);
		if (cp < 0x80)
			out += static_cast<char>(cp);
		else if (cp < 0x800)
			out += static_cast<char>(0xC0 | (cp >> 6)), out += static_cast<char>(0x80 | (cp & 0x3F));
		else if (cp < 0x10000)
			out += static_cast<char>(0xE0 | (cp >> 12)), out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)),
				out += static_cast<char>(0x80 | (cp & 0x3F));
		else
			out += static_cast<char>(0xF0 | (cp >> 18)), out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)),
				out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)), out += static_cast<char>(0x80 | (cp & 0x3F));
	}
	return out;
}

// The modules in this process, by name (logged once), and the handle of `want` among them (-1 if absent).
int LoadedModule(const char* want)
{
	struct ModuleInfo
	{
		uint64_t size;
		char name[256];
		struct
		{
			uint64_t address;
			uint32_t size;
			int32_t prot;
		} segments[4];
		uint32_t num_segments;
		uint8_t fingerprint[20];
	};
	int32_t handles[256];
	size_t count = 0;
	const int rc = sceKernelGetModuleList(handles, 256, &count);
	static bool s_logged = false;
	std::string names;
	int found = -1;
	for (size_t i = 0; rc == 0 && i < count && i < 256; i++)
	{
		ModuleInfo info = {};
		info.size = sizeof(info);
		if (sceKernelGetModuleInfo(handles[i], &info) != 0)
			continue;
		info.name[sizeof(info.name) - 1] = '\0';
		if (!names.empty())
			names += ' ';
		names += info.name;
		if (std::strcmp(info.name, want) == 0)
			found = handles[i];
	}
	if (!s_logged)
	{
		s_logged = true;
		std::printf("[ime] modules in this process (list rc %#x, %zu): %s\n", static_cast<unsigned>(rc), count, names.c_str());
	}
	return found;
}

bool SystemKeyboardReady()
{
	SystemKeyboard& k = g_ime;
	if (k.tried)
		return k.init != nullptr;
	k.tried = true;
#ifdef PS5SX2_IME_IMPORT
	k.init = reinterpret_cast<ImeInitFn>(&sceImeDialogInit);
	k.status = reinterpret_cast<ImeStatusFn>(&sceImeDialogGetStatus);
	k.result = reinterpret_cast<ImeResultFn>(&sceImeDialogGetResult);
	k.term = reinterpret_cast<ImeTermFn>(&sceImeDialogTerm);
	std::printf("[ime] libSceImeDialog imported at start\n");
#else
	int module = LoadedModule("libSceImeDialog.sprx");
	if (module >= 0)
		std::printf("[ime] libSceImeDialog is already loaded (%#x)\n", static_cast<unsigned>(module));
	else
	{
		int res = 0;
		module = sceKernelLoadStartModule("/system/common/lib/libSceImeDialog.sprx", 0, nullptr, 0, nullptr, &res);
		std::printf("[ime] /system/common/lib/libSceImeDialog.sprx: load %#x (start result %d)\n", static_cast<unsigned>(module), res);
	}
	if (module >= 0)
	{
		void* a[4] = {};
		const char* const names[4] = {"sceImeDialogInit", "sceImeDialogGetStatus", "sceImeDialogGetResult", "sceImeDialogTerm"};
		bool ok = true;
		for (int i = 0; i < 4; i++)
			ok = sceKernelDlsym(module, names[i], &a[i]) == 0 && a[i] && ok;
		if (ok)
		{
			k.init = reinterpret_cast<ImeInitFn>(a[0]);
			k.status = reinterpret_cast<ImeStatusFn>(a[1]);
			k.result = reinterpret_cast<ImeResultFn>(a[2]);
			k.term = reinterpret_cast<ImeTermFn>(a[3]);
		}
		else
			std::printf("[ime] libSceImeDialog: a function is missing\n");
	}
#endif
	std::printf("[ime] the PS5's keyboard is %s\n", k.init ? "available" : "not available: the panel's own keyboard is used");
	std::fflush(stdout);
	return k.init != nullptr;
}

bool SystemKeyboardOpen(const std::string& title, const std::string& text, bool password, unsigned max_length)
{
	SystemKeyboard& k = g_ime;
	if (k.running || k.relay || k.user < 0)
		return false;
	if (!SystemKeyboardReady())
	{
		// 2.11 (AI-assisted), EXPERIMENT: firmware 11.40 and later won't load libSceImeDialog here, but a payload the ELF loader starts can
		// (ProsperoImeRelay.cpp). Only with the flag file flags/imerelay, and only until it fails once.
		if (!OrbisFlag("imerelay") || !OrbisImeRelayBuilt() || k.relay_failed)
			return false;
		std::string why;
		if (!OrbisImeRelayStart(title, text, password, max_length, k.user, why))
		{
			k.relay_failed = true;
			std::printf("[ime] relay: not started (%s): the panel's own keyboard\n", why.c_str());
			std::fflush(stdout);
			return false;
		}
		k.relay = true;
		return true;
	}
	max_length = std::min<unsigned>(max_length, 512);
	const std::u16string start = Utf8To16(text), t = Utf8To16(title);
	std::fill(std::begin(k.buffer), std::end(k.buffer), u'\0');
	std::copy_n(start.data(), std::min<size_t>(start.size(), max_length), k.buffer);
	std::fill(std::begin(k.title), std::end(k.title), u'\0');
	std::copy_n(t.data(), std::min<size_t>(t.size(), 95), k.title);
	ImeDialogParam p = {};
	p.user_id = k.user;
	p.type = kImeTypeBasicLatin; // a password needs it, and RetroAchievements names are plain letters and digits
	p.option = kImeOptionNoAutoCapitalization | kImeOptionNoLearning | (password ? kImeOptionPassword : 0);
	p.max_text_length = max_length;
	p.input_text_buffer = k.buffer;
	p.posx = 960.0f;
	p.posy = 300.0f;
	p.horizontal_alignment = 1;
	p.vertical_alignment = 1;
	p.title = k.title;
	const int rc = k.init(&p, nullptr);
	std::printf("[ime] keyboard for %s: init %#x\n", password ? "the password" : "the username", static_cast<unsigned>(rc));
	std::fflush(stdout);
	if (rc < 0)
		return false;
	k.running = true;
	return true;
}

int SystemKeyboardPoll(std::string& text)
{
	SystemKeyboard& k = g_ime;
	if (k.relay)
	{
		std::string why;
		const int r = OrbisImeRelayPoll(text, why);
		if (r == 0)
			return 0;
		k.relay = false;
		if (r < 0 && why != "cancelled")
			k.relay_failed = true; // it never came up (or died): this press ends the attempt, the next one opens the panel's keyboard
		return r;
	}
	if (!k.running)
		return -1;
	const int status = k.status();
	if (status == 1)
		return 0; // still typing
	ImeDialogResult r = {};
	const int rrc = status == 2 ? k.result(&r) : -1;
	const int trc = k.term();
	k.running = false;
	const bool ok = status == 2 && rrc == 0 && r.end_status == 0;
	if (ok)
		text = Utf16To8(k.buffer);
	std::fill(std::begin(k.buffer), std::end(k.buffer), u'\0'); // it may hold the password
	std::printf("[ime] keyboard closed: status %d, result %#x, end %u, term %#x%s\n", status, static_cast<unsigned>(rrc), r.end_status,
		static_cast<unsigned>(trc), ok ? ", text taken" : "");
	std::fflush(stdout);
	return ok ? 1 : -1;
}
} // namespace

std::vector<std::string> orbis_usb_game_dirs(const char* when)
{
	std::vector<std::string> dirs;
	int drives = 0;
	// 2026-10-08 (AI-assisted; testers: "some people want ext/usb or m2"): the PS5's extended storage and M.2 drives
	// (/mnt/ext0, /mnt/ext1) the same way as the USB drives, after them.
	for (int i = 0; i < 10; i++)
	{
		char root[16];
		if (i < 8)
			std::snprintf(root, sizeof(root), "/mnt/usb%d", i);
		else
			std::snprintf(root, sizeof(root), "/mnt/ext%d", i - 8);
		const char* const tag = i < 8 ? "usb" : "drive";
		DIR* d = opendir(root);
		if (!d)
		{
			if (when && errno != ENOENT)
				std::printf("[%s] %s: %s: can't open (errno %d)\n", tag, when, root, errno);
			continue;
		}
		int entries = 0, isos = 0;
		std::vector<std::string> subs;
		while (const dirent* e = readdir(d))
		{
			if (e->d_name[0] == '.')
				continue;
			entries++;
			isos += IsDiscImageName(e->d_name) ? 1 : 0;
			const std::string lower = LowerAscii(e->d_name);
			if (lower == "dvd" || lower == "cd" || lower == "ps5sx2" || lower == "games")
				subs.push_back(e->d_name);
			// vk-285-118 (AI-assisted): a drive laid out like /data/PCSX2 (testers: "games in the games/ folder on the external
			// drive are NOT detected", while PCSX2/textures there works): PCSX2/games/, and PS5SX2/games/, also DVD/ and CD/ in them.
			if (lower == "pcsx2" || lower == "ps5sx2")
			{
				const std::string parent = std::string(root) + "/" + e->d_name;
				if (DIR* pd = opendir(parent.c_str()))
				{
					while (const dirent* pe = readdir(pd))
					{
						const std::string l2 = LowerAscii(pe->d_name);
						if (l2 == "games" || l2 == "dvd" || l2 == "cd")
							subs.push_back(std::string(e->d_name) + "/" + pe->d_name);
					}
					closedir(pd);
				}
			}
		}
		closedir(d);
		if (entries == 0)
			continue; // no drive in this slot (the folder is there either way)
		drives++;
		dirs.push_back(root);
		std::string found = "/ (" + std::to_string(isos) + ")";
		for (const std::string& sub : subs)
		{
			const std::string dir = std::string(root) + "/" + sub;
			const int n = CountImages(dir);
			if (n < 0)
				continue;
			dirs.push_back(dir);
			found += ", " + sub + "/ (" + std::to_string(n) + ")";
		}
		if (when)
			std::printf("[%s] %s: %s: %d entries; disc images in %s\n", tag, when, root, entries, found.c_str());
	}
	if (when && drives == 0)
		std::printf("[usb] %s: no USB drive with files at /mnt/usb0-7 (nor at /mnt/ext0-1)\n", when);
	if (when)
		std::fflush(stdout);
	return dirs;
}

bool orbis_frontend_watermark(const char* line1, const char* line2, const char* line3, float alpha1, float alpha2,
	std::vector<uint32_t>& rgba, int& w, int& h)
{
	Fonts fonts;
	if (!fonts.Init(fe_font_text, static_cast<size_t>(fe_font_text_end - fe_font_text), fe_font_icons,
			static_cast<size_t>(fe_font_icons_end - fe_font_icons)))
		return false;
	RasterWatermark(fonts, line1, line2, line3, alpha1, alpha2, rgba, w, h);
	return true;
}

// vk-285-50: the settings page's server; it lives until the app ends.
static fe::WebServer* g_web = nullptr;

// vk-285-51: the settings log's clock, in the console's time zone (as Clock() above).
static long long SettingsLogLocalTime(long long utc)
{
	time_t local = static_cast<time_t>(utc);
	KernelTimesec sec[2] = {};
	uint64_t dst[2] = {};
	if (sceKernelConvertUtcToLocaltime(static_cast<time_t>(utc), &local, &sec[0], &dst[0]) != 0)
		local = static_cast<time_t>(utc);
	return static_cast<long long>(local);
}

// vk-285-53: sceSystemServiceHideSplashScreen once per process (later calls return the first result).
int orbis_hide_splash()
{
	static std::atomic<int> s_result{1};
	int expected = 1;
	if (s_result.compare_exchange_strong(expected, 2))
		s_result.store(sceSystemServiceHideSplashScreen());
	return s_result.load();
}

int orbis_ps5_language()
{
	static int s_lang = -2;
	if (s_lang == -2)
	{
		int v = 1;
		const int rc = sceSystemServiceParamGetInt(1 /* language */, &v);
		s_lang = rc == 0 ? v : 1;
		std::printf("[i18n] system language: rc=%x value=%d\n", static_cast<unsigned>(rc), v);
		std::fflush(stdout);
	}
	return s_lang;
}

void orbis_frontend_set_language(const std::string& lang_dir)
{
	fe::SetLanguage(orbis_ps5_language(), lang_dir);
}

// vk-285-113: the settings log on a console that shows /data only after the jailbreak. The path given at the start
// is then the top folder's (logs/ isn't visible yet) and every line written before the jailbreak was lost, the
// "app start" line with them (v112's console ...575 on firmware 10.20: sessions with no build and no game). Now:
//   - logs/ is looked for at every write, so the file is logs/settings.log as soon as that folder is there;
//   - a line that can't be written yet waits in a small buffer and goes out, in order, with the next one that can;
//   - the first write of a run first looks at the end of the file for the previous run's closing line and, when
//     there is none, says so: the app was closed from the PS button, the system killed it, the console lost power,
//     or it crashed without a signal.
// All of it is open()/pread()/write() on stack buffers, so the crash handler and the exit hooks can still call it.
static char g_event_log_path[256];     // as given
static char g_event_log_dir_logs[256]; // <dir>/logs, checked at each write ("" when the path already is inside a logs folder)
static char g_event_log_in_logs[256];  // <dir>/logs/<name>
static char g_event_pending[8192];     // formatted lines waiting for a folder
static size_t g_event_pending_len = 0;
static std::atomic<bool> g_event_busy{false};
static bool g_event_previous_checked = false;

void orbis_event_log_init(const std::string& path)
{
	std::snprintf(g_event_log_path, sizeof(g_event_log_path), "%s", path.c_str());
	g_event_log_dir_logs[0] = g_event_log_in_logs[0] = 0;
	const size_t slash = path.rfind('/');
	if (slash != std::string::npos && slash > 0)
	{
		const std::string dir = path.substr(0, slash);
		const size_t dslash = dir.rfind('/');
		const std::string last = dslash == std::string::npos ? dir : dir.substr(dslash + 1);
		if (last != "logs")
		{
			std::snprintf(g_event_log_dir_logs, sizeof(g_event_log_dir_logs), "%s/logs", dir.c_str());
			std::snprintf(g_event_log_in_logs, sizeof(g_event_log_in_logs), "%s/logs/%s", dir.c_str(), path.c_str() + slash + 1);
		}
	}
	fe::g_utc_to_local = &SettingsLogLocalTime;
}

// Whether a log line's text (after the time) says the run that wrote it is over. The lines the app itself writes
// as it ends: main-boot.cpp's exits, the crash printer, the GPU-hang exit and the new signal and exit hooks.
static bool EventEndsARun(const char* text)
{
	static const char* const kEnds[] = {"back to the menu", "the app closed", "GPU hang", "crash:", "no game to start",
		"the game didn't start", "the system ended the app", "app exit"};
	for (const char* e : kEnds)
		if (std::strstr(text, e))
			return true;
	return false;
}

// The note about the previous run, or 0 when it closed itself properly (or there is no earlier log).
static int EventPreviousRunNote(int fd, char* out, size_t out_size)
{
	struct stat st = {};
	if (fstat(fd, &st) != 0 || st.st_size <= 0)
		return 0;
	char tail[2048];
	const off_t from = st.st_size > static_cast<off_t>(sizeof(tail)) ? st.st_size - static_cast<off_t>(sizeof(tail)) : 0;
	const ssize_t got = pread(fd, tail, sizeof(tail) - 1, from);
	if (got <= 0)
		return 0;
	tail[got] = 0;
	// the last line: after the last newline that isn't the final character
	ssize_t end = got;
	while (end > 0 && (tail[end - 1] == '\n' || tail[end - 1] == '\r'))
		end--;
	if (end <= 0)
		return 0;
	ssize_t begin = end;
	while (begin > 0 && tail[begin - 1] != '\n')
		begin--;
	tail[end] = 0;
	const char* last = tail + begin;
	// "YYYY-MM-DD HH:MM:SS  text"
	const bool stamped = end - begin > 21 && last[4] == '-' && last[7] == '-' && last[10] == ' ' && last[13] == ':' && last[16] == ':';
	if (stamped && EventEndsARun(last + 21))
		return 0;
	if (!stamped)
		return 0; // not a line of ours
	return std::snprintf(out, out_size,
		"previous run: its log ends without a closing line (last entry %.19s: \"%.50s\"): the app was closed from the PS button or "
		"by the system, the console lost power, or the app crashed without a signal",
		last, last + 21);
}

extern "C" void orbis_event_log(const char* line)
{
	if (!g_event_log_path[0] || !line)
		return;
	const time_t local = static_cast<time_t>(SettingsLogLocalTime(static_cast<long long>(time(nullptr))));
	struct tm tm = {};
	gmtime_r(&local, &tm);
	char buf[1280];
	int n = std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d  %s\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
		tm.tm_hour, tm.tm_min, tm.tm_sec, line);
	if (n <= 0)
		return;
	if (n >= static_cast<int>(sizeof(buf)))
	{
		n = static_cast<int>(sizeof(buf)) - 1;
		buf[n - 1] = '\n';
	}
	// logs/ once it is there, else the path as given.
	const char* path = g_event_log_path;
	if (g_event_log_dir_logs[0])
	{
		struct stat st = {};
		if (stat(g_event_log_dir_logs, &st) == 0 && S_ISDIR(st.st_mode))
			path = g_event_log_in_logs;
	}
	// One thread at a time in the buffer; a caller that finds it taken (another thread, or a signal that interrupted
	// it) writes its line by itself and leaves the buffer alone.
	const bool own = !g_event_busy.exchange(true, std::memory_order_acquire);
	const int fd = open(path, O_RDWR | O_APPEND | O_CREAT, 0666);
	if (fd < 0)
	{
		if (own)
		{
			if (g_event_pending_len + static_cast<size_t>(n) <= sizeof(g_event_pending))
			{
				std::memcpy(g_event_pending + g_event_pending_len, buf, static_cast<size_t>(n));
				g_event_pending_len += static_cast<size_t>(n);
			}
			g_event_busy.store(false, std::memory_order_release);
		}
		return;
	}
	if (own && !g_event_previous_checked)
	{
		g_event_previous_checked = true;
		char note[400];
		const int m = EventPreviousRunNote(fd, note + 0, sizeof(note) - 1);
		if (m > 0)
		{
			char stamped[480];
			const int k = std::snprintf(stamped, sizeof(stamped), "%04d-%02d-%02d %02d:%02d:%02d  %s\n", tm.tm_year + 1900, tm.tm_mon + 1,
				tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, note);
			if (k > 0)
				(void)!write(fd, stamped, static_cast<size_t>(k < static_cast<int>(sizeof(stamped)) ? k : sizeof(stamped) - 1));
		}
	}
	if (own && g_event_pending_len)
	{
		(void)!write(fd, g_event_pending, g_event_pending_len);
		g_event_pending_len = 0;
	}
	(void)!write(fd, buf, static_cast<size_t>(n));
	close(fd);
	if (own)
		g_event_busy.store(false, std::memory_order_release);
}

namespace
{
// gamedb (2026-10-30, AI-assisted): the game database for the shelf and the page: resources/GameIndex.yaml, else the eboot's own copy
// (OrbisGameDb.h), so a console without the resources folder still gets the games' names and their hardware fixes rows.
void UseGameDb(const OrbisFrontendPaths& paths)
{
	const char* data = nullptr;
	size_t size = 0;
	OrbisBuiltinGameDb(&data, &size);
	SetGameDbFallback(data, size);
	SetGameDbFile(paths.gamedb_file);
}
} // namespace

bool orbis_web_start(const OrbisFrontendPaths& paths, const char* build_tag)
{
	if (g_web)
		return true;
	SetSerialCacheFile(paths.serial_cache); // vk-285-108
	UseGameDb(paths);                       // vk-285-113; gamedb (2026-10-30): with the eboot's copy behind the file
	SetShareRoots(paths.share_roots);       // vk-285-156
	WebConfig cfg;
	cfg.game_dirs = ScanRoots(paths); // 2026-10-16: the same folders as the shelf (games/, the top folder, the drives; or only the folders set)
	cfg.scan_subfolders = paths.scan_subfolders;
	cfg.settings_dir = paths.settings_dir;
	cfg.gs_ini = paths.gs_ini;
	cfg.patches_dir = paths.patches_dir;
	cfg.cheats_dir = paths.online_patches ? paths.cheats_dir : std::string(); // 2026-10-08
	cfg.covers_dir = paths.covers_dir;
	cfg.cache_dir = paths.cache_dir;
	cfg.build_tag = build_tag ? build_tag : "";
	cfg.port = 8844;
	cfg.presets.assign(reinterpret_cast<const char*>(fe_presets), static_cast<size_t>(fe_presets_end - fe_presets));
	cfg.change_log = paths.settings_log;
	// Test build 1 (vk-285-55): the logs download.
	cfg.logs_dir = paths.logs_dir;
	cfg.top_dir = paths.top_dir;
	cfg.memcards_dir = paths.memcards_dir; // vk-285-113
	// 2.12 / 179: a game's tile on the PS5 home screen (the page's row; the PS5SX2 Disc Helper makes it): ON by default (no flag file needed), the
	// helper has the same default; the flag file flags/gametile_off switches it off in both and wins.
	cfg.tiles_dir = !OrbisFlag("gametile_off") ? paths.top_dir + "/tiles" : std::string();
	cfg.own_tile_game = orbis_own_tile_game();
	cfg.report_header = paths.report_header;
	cfg.test_build = paths.test_build;
	cfg.current_disc = orbis_current_disc; // vk-285-139 (main-boot.cpp)
	cfg.disc_set = orbis_disc_set;
	cfg.change_disc = orbis_request_disc;
#ifdef PS5SX2_ACHIEVEMENTS
	cfg.achievements = Achievements::GetPS5GameAchievements;
	cfg.achievement_badge = Achievements::GetPS5AchievementBadge;
#endif
	fe::g_utc_to_local = &SettingsLogLocalTime;
	cfg.assets = {
		{"/", "text/html; charset=utf-8", fe_web_page, static_cast<size_t>(fe_web_page_end - fe_web_page)},
		{"/fonts/roboto.ttf", "font/ttf", fe_font_text, static_cast<size_t>(fe_font_text_end - fe_font_text)},
		{"/icons/discord.svg", "image/svg+xml", fe_web_discord, static_cast<size_t>(fe_web_discord_end - fe_web_discord)},
		{"/icons/x-twitter.svg", "image/svg+xml", fe_web_x, static_cast<size_t>(fe_web_x_end - fe_web_x)},
	};
	fe::WebServer* server = new fe::WebServer();
	if (!server->Start(cfg))
	{
		std::printf("[web] the settings page could not start\n");
		std::fflush(stdout);
		delete server;
		return false;
	}
	g_web = server;
	std::string url, shown;
	std::printf("[web] %s\n", g_web->Address(url, shown) ? ("http://" + shown).c_str() : "no network address yet");
	std::fflush(stdout);
	return true;
}

void orbis_web_now_playing(const std::string& image_path, const std::string& settings_stem, const std::string& serial)
{
	if (g_web)
		g_web->SetNowPlaying(image_path, settings_stem, serial);
}

// vk-285-113: the page's address as a QR code (the one the shelf shows) for the panel drawn over the game.
bool orbis_web_qr(std::vector<unsigned char>& modules, int& size, std::string& shown)
{
	if (!g_web)
		return false;
	std::string url;
	if (!g_web->Address(url, shown))
		return false;
	uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(10)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
	if (!qrcodegen_encodeText(url.c_str(), tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 10, qrcodegen_Mask_AUTO, true))
		return false;
	size = qrcodegen_getSize(qr);
	modules.assign(static_cast<size_t>(size) * size, 0);
	for (int y = 0; y < size; y++)
		for (int x = 0; x < size; x++)
			modules[static_cast<size_t>(y) * size + x] = qrcodegen_getModule(qr, x, y) ? 1 : 0;
	return true;
}

bool orbis_web_browser_url(std::string& url, std::string& shown)
{
	if (!g_web)
		return false;
	if (g_web->Address(url, shown))
		return true;
	if (g_web->Port() == 0)
		return false;
	url = g_web->LoopbackUrl();
	shown = "127.0.0.1:" + std::to_string(g_web->Port());
	return true;
}

void orbis_web_request_stats(uint64_t& count, double& age_s)
{
	count = 0;
	age_s = -1.0;
	if (g_web)
		g_web->RequestStats(count, age_s);
}

void orbis_web_log_next_requests(int n)
{
	if (g_web)
		g_web->LogNextRequests(n);
}

// ---- 2.31 (AI-assisted): the in-game menu (fe_ingame.h) -------------------------------------------------------------------------
namespace
{
std::atomic<fe::InGameMenu*> g_ingame{nullptr};
fe::Fonts* g_ingame_fonts = nullptr; // made once, kept: the GS's hold ring reads it (const) at its presents

// The GS's hold ring (orbis_ui::HoldBuilder): the menu's drawing, in OrbisInGameUi's layout (the same as fe::UiVertex's).
void IngameHoldBuilder(float progress, float w, float h, std::vector<orbis_ui::Vertex>& v, std::vector<orbis_ui::Range>& r)
{
	static_assert(sizeof(orbis_ui::Vertex) == sizeof(fe::UiVertex), "orbis_ui::Vertex is fe::UiVertex");
	v.clear();
	r.clear();
	if (!g_ingame_fonts)
		return;
	fe::InGameFrame f;
	fe::InGameMenu::BuildHold(*g_ingame_fonts, f, w, h, progress);
	v.resize(f.ui.size());
	if (!f.ui.empty())
		std::memcpy(v.data(), f.ui.data(), f.ui.size() * sizeof(fe::UiVertex));
	for (const fe::InGameRange& x : f.ranges)
		r.push_back({x.first, x.count, x.image});
}
} // namespace

std::string orbis_ingame_when(int64_t utc)
{
	const time_t local = static_cast<time_t>(SettingsLogLocalTime(utc));
	const time_t now_local = static_cast<time_t>(SettingsLogLocalTime(static_cast<long long>(time(nullptr))));
	struct tm tm = {}, now_tm = {};
	gmtime_r(&local, &tm);
	gmtime_r(&now_local, &now_tm);
	static int s_format = -1;
	if (s_format < 0)
	{
		int v = 1;
		s_format = sceSystemServiceParamGetInt(3 /* time format */, &v) == 0 ? v : 1;
	}
	char hm[24];
	if (s_format == 0)
		std::snprintf(hm, sizeof(hm), "%d:%02d %s", (tm.tm_hour + 11) % 12 + 1, tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
	else
		std::snprintf(hm, sizeof(hm), "%02d:%02d", tm.tm_hour, tm.tm_min);
	const long day = static_cast<long>(local / 86400), today = static_cast<long>(now_local / 86400);
	char out[64];
	if (day == today)
		std::snprintf(out, sizeof(out), fe::Tr(fe::Str::IngameToday), hm);
	else if (day == today - 1)
		std::snprintf(out, sizeof(out), fe::Tr(fe::Str::IngameYesterday), hm);
	else
	{
		static const char* const kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
		std::snprintf(out, sizeof(out), "%d %s %s", tm.tm_mday, kMonths[tm.tm_mon % 12], hm);
	}
	return out;
}

void orbis_ingame_prepare(const OrbisFrontendPaths& paths)
{
	static std::atomic<bool> s_started{false};
	if (s_started.exchange(true))
		return;
	std::thread([paths]() {
		const double t0 = Now();
		fe::Fonts* fonts = new fe::Fonts();
		const bool ok = fonts->Init(fe_font_text, static_cast<size_t>(fe_font_text_end - fe_font_text), fe_font_icons,
			static_cast<size_t>(fe_font_icons_end - fe_font_icons), fe_font_brands, static_cast<size_t>(fe_font_brands_end - fe_font_brands));
		if (!ok)
		{
			std::printf("[menu] in-game menu: its fonts couldn't be made (the menu combo opens the settings page)\n");
			std::fflush(stdout);
			delete fonts;
			return;
		}
		const int icon_font = fonts->AddFont(fe_font_symbols);
		const int icons = icon_font >= 0 ? fonts->Preload(icon_font, fe::InGameMenu::IconCodepoints()) : 0;
		g_ingame_fonts = fonts;
		orbis_ui::SetAtlas(fonts->AtlasPixels().data(), fonts->AtlasWidth(), fonts->AtlasHeight(), 1 + fonts->AtlasVersion());
		orbis_ui::SetHoldBuilder(IngameHoldBuilder);

		fe::InGameMenu* menu = new fe::InGameMenu();
		fe::InGameMenu::Config cfg;
		cfg.fonts = fonts;
		cfg.icon_font = icon_font;
		cfg.paged_sheet = !OrbisFlag("oldsheet"); // 2.41: the game sheet and the Game tab in the new style (318: unless the flag oldsheet is set)
		// The files the shelf's sheet and the settings page edit, logged as they log.
		cfg.paths.settings_dir = paths.settings_dir;
		cfg.paths.gs_ini = paths.gs_ini;
		cfg.paths.patches_dir = paths.patches_dir;
		cfg.paths.cheats_dir = paths.online_patches ? paths.cheats_dir : std::string();
		cfg.paths.memcards_dir = paths.memcards_dir;
		cfg.paths.presets.assign(reinterpret_cast<const char*>(fe_presets), static_cast<size_t>(fe_presets_end - fe_presets));
		{
			const std::string log_path = paths.settings_log;
			cfg.paths.log = [log_path](const std::string& line) { AppendSettingsLog(log_path, line + " (in-game menu)"); };
		}
#ifdef PS5SX2_ACHIEVEMENTS
		cfg.achievements = Achievements::GetPS5GameAchievements;
#endif
		cfg.clock = []() { return Clock(); };
		cfg.when = [](int64_t utc) { return orbis_ingame_when(utc); };
		menu->Configure(cfg);
		g_ingame.store(menu, std::memory_order_release);
		std::printf("[menu] in-game menu ready: %d of %zu icons, atlas %dx%d, %.0f ms\n", icons, fe::InGameMenu::IconCodepoints().size(),
			fonts->AtlasWidth(), fonts->AtlasHeight(), (Now() - t0) * 1000.0);
		std::fflush(stdout);
	}).detach();
}

fe::InGameMenu* orbis_ingame_menu()
{
	return g_ingame.load(std::memory_order_acquire);
}

int orbis_frontend_prefetch_covers(const OrbisFrontendPaths& paths, double budget_s, void (*notify)(const char*))
{
	if (!paths.allow_download)
		return 0;
	const double t0 = Now();
	SetSerialCacheFile(paths.serial_cache); // vk-285-108
	UseGameDb(paths);                       // vk-285-113; gamedb (2026-10-30): with the eboot's copy behind the file
	SetShareRoots(paths.share_roots);       // chdscan: OnNetworkShare below
	// 2.41 (AI-assisted; the owner: "the first startup takes a bit (it loads games from external hdd)"): the games on USB drives and NFS shares
	// are left to the shelf below anyway, so their folders aren't even listed here (flags/prefetchusb: as before). On the Pro this listing was
	// 2.8 s of a 3.4 s start (an external hard drive waking up, 28 ms when it was awake). Each root's listing time is logged.
	const bool usb_roots_here = OrbisFlag("prefetchusb");
	std::vector<GameInfo> games;
	{
		std::string timing;
		for (const std::string& root : ScanRoots(paths))
		{
			if (!usb_roots_here && (OnUsb(root) || OnNetworkShare(root)))
			{
				timing += " " + root + "=skipped";
				continue;
			}
			const double r0 = Now();
			std::vector<GameInfo> found = ScanGames({root}, paths.scan_subfolders); // test build 1: USB drives, when visible here
			char ms[32];
			std::snprintf(ms, sizeof(ms), "=%.0fms/%zu", (Now() - r0) * 1000.0, found.size());
			timing += " " + root + ms;
			for (GameInfo& g : found) // as one ScanGames call: a file name an earlier root has is not listed again
				if (std::none_of(games.begin(), games.end(), [&](const GameInfo& h) { return h.file == g.file; }))
					games.push_back(std::move(g));
		}
		SortGames(games);
		std::printf("[frontend] prefetch: game folders listed:%s\n", timing.c_str());
	}
	// chdscan (AI-assisted): this all runs before the shelf, on a black screen. A PS5 Pro tester's 390 games on a USB drive: 30.4 s of
	// cover downloads before the shelf at each start until the covers were all there (77 and 96 a start; 2026-10-30), and a first start
	// read every new image here. The shelf fetches the covers of games on USB drives and NFS shares itself, in the background
	// (CoverConfig::download_usb_only; downloads after the jailbreak work since 2026-10-10: 23 of 25 in the reports looked at), so those
	// are left to it (flags/prefetchusb: fetched here too, as before), and the images not read before are read here for at most 2 s (the
	// shelf reads the rest while it shows how far it got).
	const bool usb_here = OrbisFlag("prefetchusb");
	int left_to_shelf = 0, unread = 0;
	for (GameInfo& g : games)
	{
		if (!usb_here && (OnUsb(g.path) || OnNetworkShare(g.path)))
		{
			left_to_shelf++;
			continue;
		}
		std::string known;
		if (KnownSerial(g, known))
			g.serial = known;
		else if (Now() - t0 < 2.0)
			g.serial = ReadSerial(g); // 2.02: through the serial cache, keyed by what ScanGames already has
		else
			unread++;
	}
	// Test build 1: the USB games seen after the jailbreak last time (the drives may not be visible here).
	const int listed = usb_here ? AddUsbListGames(paths.usb_list, games, RootsSignature(paths)) : 0;
	if (left_to_shelf > 0 || unread > 0)
		std::printf("[frontend] prefetch: %d game(s) on USB drives or NFS shares left to the shelf's own downloads, %d image(s) not read in "
					"time (the shelf reads them)\n", left_to_shelf, unread);
	CoverConfig cc;
	cc.manual_dir = paths.covers_dir;
	cc.cache_dir = paths.cache_dir;
	cc.url_template = kCoverUrl;
	cc.launchbox = LaunchboxArtIndex(paths.cache_dir); // 2.11
	cc.launchbox_front_first = OrbisFlag("lbfront"); // 186: the old fronts first, as on the shelf
	const std::vector<int> missing = CoverService::MissingCovers(games, cc);
	std::printf("[frontend] prefetch: %zu of %zu covers to fetch (%d from the USB list; checked in %.0f ms)\n", missing.size(),
		games.size(), listed, (Now() - t0) * 1000.0);
	std::fflush(stdout);
	if (missing.empty())
		return 0;
	if (notify)
	{
		char buf[96];
		std::snprintf(buf, sizeof(buf), fe::Tr(missing.size() == 1 ? fe::Str::NotifyCoversOne : fe::Str::NotifyCoversMany),
			static_cast<int>(missing.size())); // vk-285-110
		notify(buf);
	}
	const int saved = CoverService::Prefetch(games, missing, cc,
		[](const std::string& url, std::vector<uint8_t>& out) { return g_http.Get(url, out); }, budget_s);
	g_http.Term();
	std::printf("[frontend] prefetch: %d saved in %.1f s\n", saved, Now() - t0);
	std::fflush(stdout);
	return saved;
}

// vk-285-144: a launch asked for from outside the shelf (a disc in the drive), taken by the shelf's loop.
static std::mutex g_launch_lock;
static std::string g_launch_request; // under g_launch_lock
static bool g_shelf_up = false;      // under g_launch_lock
// bioscheck: the shelf has no BIOS (App::BiosMissing, each frame): a launch asked from outside is not taken but kept here for the shelf's
// BIOS question (the disc watcher then leaves the disc alone, or asks again for a finished copy). Under g_launch_lock.
static bool g_shelf_no_bios = false;
static std::string g_bios_refused_request;
// 2.04: the question about a disc just put in (orbis_frontend_ask_disc), under g_launch_lock.
static std::string g_ask_title, g_ask_serial;
static bool g_ask_pending = false; // asked and not answered
static int g_ask_answer = 0;       // 0 none yet, 1 copy it, 2 play from the disc, 3 not now
// 2.11: the PS2 disc in the drive that is not copied (listed on the shelf), and the shelf's request to be asked about it again; under g_launch_lock.
static std::string g_drive_title, g_drive_serial;
static bool g_reask = false;

uint64_t orbis_frontend_free_bytes(const std::string& dir)
{
	return TexturePackFreeBytes(dir);
}

bool orbis_frontend_request_launch(const std::string& path)
{
	std::lock_guard<std::mutex> lock(g_launch_lock);
	if (!g_shelf_up)
		return false;
	if (g_shelf_no_bios) // bioscheck
	{
		g_bios_refused_request = path;
		return false;
	}
	g_launch_request = path;
	return true;
}

bool orbis_frontend_ask_disc(const std::string& title, const std::string& serial)
{
	std::lock_guard<std::mutex> lock(g_launch_lock);
	if (!g_shelf_up)
		return false;
	g_ask_title = title;
	g_ask_serial = serial;
	g_ask_answer = 0;
	g_ask_pending = true;
	return true;
}

int orbis_frontend_disc_answer()
{
	std::lock_guard<std::mutex> lock(g_launch_lock);
	if (g_ask_answer != 0)
	{
		const int a = g_ask_answer;
		g_ask_answer = 0;
		g_ask_pending = false;
		return a;
	}
	if (!g_shelf_up)
	{
		g_ask_pending = false;
		return -1;
	}
	return 0;
}

void orbis_frontend_cancel_disc_ask()
{
std::lock_guard<std::mutex> lock(g_launch_lock);
g_ask_pending = false;
g_ask_answer = 0;
}

void orbis_frontend_set_drive_disc(const std::string& title, const std::string& serial)
{
std::lock_guard<std::mutex> lock(g_launch_lock);
g_drive_title = title;
g_drive_serial = serial;
}

bool orbis_frontend_take_reask()
{
std::lock_guard<std::mutex> lock(g_launch_lock);
const bool r = g_reask;
g_reask = false;
return r;
}

static std::string TakeLaunchRequest()
{
	std::lock_guard<std::mutex> lock(g_launch_lock);
	std::string r;
	r.swap(g_launch_request);
	return r;
}

static void SetShelfUp(bool up)
{
	std::lock_guard<std::mutex> lock(g_launch_lock);
	g_shelf_up = up;
	if (!up)
	{
		g_launch_request.clear();
		g_ask_pending = false;
		g_reask = false;
		}
		}

// chdscan (AI-assisted): the shelf's game list made ready: each image's serial (the cache files, else the image), its title from the game
// database, its badges, whether it can be read; logged as before; sorted. On a thread of its own when images not seen before are to be
// read (Start with `unread` > 0), so the shelf can come up meanwhile (AppConfig::scan_progress, App::SetGames). The destructor waits for it.
class ShelfScan
{
public:
	ShelfScan(const OrbisFrontendPaths& paths, double t0)
		: m_paths(paths)
		, m_t0(t0)
	{
	}
	~ShelfScan()
	{
		// 187: the shelf closed (a disc, the PS2 system menu or a BIOS-approved start picked; no controller or display) while images not
		// seen before were still being read: the join waited for the whole scan (up to kScanBudget = 300 s, plus one read), the game's start
		// on a black screen. Run() now stops before its next image, so this waits at most for the read in flight (fe_games' 6 s limit). The
		// rest are read at the next start: an image is named in reading-image.txt only once its read starts, so none goes to bad-images.txt.
		m_cancel.store(true, std::memory_order_release);
		if (m_thread_started)
			pthread_join(m_thread, nullptr);
	}

	void Start(std::vector<GameInfo> games, int unread)
	{
		m_games = std::move(games);
		m_total = unread;
		if (unread == 0)
		{
			Run();
			return;
		}
		pthread_attr_t attr;
		pthread_attr_init(&attr);
		pthread_attr_setstacksize(&attr, 1024 * 1024); // libchdr's codecs, as the cover service's threads
		m_thread_started = pthread_create(&m_thread, &attr, &ShelfScan::ThreadMain, this) == 0;
		pthread_attr_destroy(&attr);
		if (!m_thread_started)
			Run();
	}

	bool Done() const { return m_done.load(std::memory_order_acquire); }

	// Up to `ms` (forever when negative); true when the scan is done.
	bool Wait(int ms)
	{
		for (int waited = 0; !Done() && (ms < 0 || waited < ms); waited += 5)
			usleep(5000);
		return Done();
	}

	// The images read so far of those not seen before; false once the scan is done.
	bool Progress(int& done, int& total) const
	{
		done = m_read.load(std::memory_order_relaxed);
		total = m_total;
		return !Done();
	}

	// The list, once Done().
	std::vector<GameInfo> Take()
	{
		if (m_thread_started)
		{
			pthread_join(m_thread, nullptr);
			m_thread_started = false;
		}
		return std::move(m_games);
	}

private:
	static void* ThreadMain(void* self)
	{
		static_cast<ShelfScan*>(self)->Run();
		return nullptr;
	}

	void Run()
	{
		const OrbisFrontendPaths& paths = m_paths;
		int on_usb = 0, on_nfs = 0, left = 0, skipped = 0;
		double last_line = 0;
		for (GameInfo& g : m_games)
		{
			if (m_cancel.load(std::memory_order_acquire)) // 187: the shelf has closed (~ShelfScan): its list is not used any more
			{
				std::printf("[scan] stopped with the shelf: %d image(s) left for the next start\n",
					std::max(0, m_total - m_read.load(std::memory_order_relaxed) + left));
				std::fflush(stdout);
				m_done.store(true, std::memory_order_release);
				return;
			}
			std::string what;
			if (!KnownSerial(g, g.serial, &what))
			{
				// chd2 (AI-assisted; the PS5 Pro tester's ~1,800 CHDs on a USB hard drive, 2.20: "counting up the games until it stuck when it
				// reached game 778"): each read has a time limit (ReadSerial, fe_games.h), and where the scan is goes to the log, flushed: at
				// most one line a second here, and fe_games' own "[scan]" line for a read that takes over a second. After kScanBudget s the
				// rest are listed by their file names and read at the next start, so the shelf gets its games whatever the drive does.
				const int n = m_read.load(std::memory_order_relaxed);
				if (Now() - m_t0 > kScanBudget)
				{
					if (left++ == 0)
						std::printf("[scan] %d/%d: %.0f s spent reading new images: the other %d are listed by their file names now and read at "
									"the next start\n", n, m_total, kScanBudget, m_total - n);
					m_read.fetch_add(1, std::memory_order_relaxed);
				}
				else
				{
					if (n == 0 || Now() - last_line >= 1.0)
					{
						last_line = Now();
						std::printf("[scan] %d/%d %s (+%.1f s)\n", n + 1, m_total, g.path.c_str(), Now() - m_t0);
						std::fflush(stdout);
					}
					g.serial = ReadSerial(g, &what); // 2.02: through the serial cache, keyed by what ScanGames already has
					skipped += what.rfind("not read", 0) == 0 ? 1 : 0;
					m_read.fetch_add(1, std::memory_order_relaxed);
				}
			}
			// vk-285-113: a CHD (or an ISO) named after its file shows the game's name from the game database.
			const std::string file_title = g.title;
			const bool renamed = ApplyGameDbTitle(g);
			ReadBadges(g, paths.settings_dir, paths.gs_ini, paths.patches_dir);
			on_usb += OnUsb(g.path) ? 1 : 0;
			on_nfs += OnNetworkShare(g.path) ? 1 : 0;
			if (renamed)
				std::printf("[frontend] %s: titled \"%s\" (the file name gave \"%s\")\n", g.file.c_str(), g.title.c_str(), file_title.c_str());
			// Test build 1: the size too (a disc image of an odd size is often a bad dump), and the folder.
			std::printf("[frontend] %s | %s | %s | %llu bytes | %s\n", g.file.c_str(), g.serial.empty() ? "no serial" : g.serial.c_str(),
				g.title.c_str(), static_cast<unsigned long long>(g.bytes), g.path.substr(0, g.path.rfind('/')).c_str());
			// vk-285-109: a CHD without a serial says what it is (chdscan: from the cache file when it was read before).
			if (g.serial.empty())
			{
				if (!what.empty())
					std::printf("[frontend]   chd: %s\n", what.c_str());
				// vk-285-134: libchdr's "invalid file/data" (or a version it doesn't read) is a damaged image; a CHD that needs
				// its parent isn't (PCSX2 finds the parent itself).
				const std::string cant = "libchdr can't open it: ";
				if (what.rfind(cant, 0) == 0 && what.find("parent") == std::string::npos)
					g.damaged = what.substr(cant.size());
			}
		}
		SortGames(m_games); // vk-285-113: by the titles the game database may have changed
		std::printf("[frontend] %zu disc image(s), %d on USB, %d on NFS shares, scanned in %.0f ms (%d image(s) read, the rest from the cache files)\n",
			m_games.size(), on_usb, on_nfs, (Now() - m_t0) * 1000.0, m_read.load());
		if (left > 0 || skipped > 0) // chd2
			std::printf("[scan] %d image(s) left for the next start (time), %d not read (given up on: cache/bad-images.txt), %d read(s) still "
						"stuck\n", left, skipped, SerialReadsStuck());
		std::fflush(stdout);
		m_done.store(true, std::memory_order_release);
	}

	static constexpr double kScanBudget = 300.0; // chd2: seconds of reading new images before the shelf gets its games anyway

	const OrbisFrontendPaths& m_paths;
	const double m_t0;
	std::vector<GameInfo> m_games;
	int m_total = 0;
	std::atomic<int> m_read{0};
	std::atomic<bool> m_done{false};
	std::atomic<bool> m_cancel{false}; // 187: set by the destructor (the shelf closed): Run() stops before its next image
	pthread_t m_thread{};
	bool m_thread_started = false;
};

std::string orbis_frontend_run(const OrbisFrontendPaths& paths, const char* build_tag, bool* ran)
{
	*ran = false;
	const double t0 = Now();
	// 2.03: where the shelf's start goes ("[frontend] +N ms: ..." from the start of this function).
	auto phase = [t0](const char* what) {
		std::printf("[frontend] +%.0f ms: %s\n", (Now() - t0) * 1000.0, what);
		std::fflush(stdout);
	};
	SetSerialCacheFile(paths.serial_cache); // vk-285-108
	UseGameDb(paths);                       // vk-285-113; gamedb (2026-10-30): with the eboot's copy behind the file
	SetShareRoots(paths.share_roots);       // vk-285-156
	// test build 1: USB drives; 2026-10-16: or only the folders set. 2.41: each root timed (an external hard drive waking up shows here).
	std::vector<GameInfo> games;
	{
		std::string timing;
		for (const std::string& root : ScanRoots(paths))
		{
			const double r0 = Now();
			std::vector<GameInfo> found = ScanGames({root}, paths.scan_subfolders);
			char ms[32];
			std::snprintf(ms, sizeof(ms), "=%.0fms/%zu", (Now() - r0) * 1000.0, found.size());
			timing += " " + root + ms;
			for (GameInfo& g : found) // as one ScanGames call: a file name an earlier root has is not listed again
				if (std::none_of(games.begin(), games.end(), [&](const GameInfo& h) { return h.file == g.file; }))
					games.push_back(std::move(g));
		}
		SortGames(games);
		std::printf("[frontend] game folders listed:%s\n", timing.c_str());
		std::fflush(stdout);
	}
	// chdscan (AI-assisted): the images the cache files know (all of them on most starts) take no time; any others are read on a thread
	// (ShelfScan) while the display comes up, and when that takes longer the shelf comes up without its games and counts them in.
	ShelfScan scan(paths, t0);
	int unread = 0;
	for (const GameInfo& g : games)
	{
		std::string serial;
		unread += KnownSerial(g, serial) ? 0 : 1;
	}
	scan.Start(std::move(games), unread);
	if (unread == 0)
		scan.Wait(-1); // (no thread: the list is ready)
	else
	{
		std::printf("[frontend] %d image(s) not seen before: read while the shelf comes up\n", unread);
		std::fflush(stdout);
	}
	// Keep the shelf available without games too, for settings and account sign-in.
	const std::string last = ReadLastGame(paths.top_dir);
	// fix180: "disc:<serial>" (main-boot.cpp writes it for a game started from a drive): a copy of that disc on the shelf is picked now; the drive's own
	// entry, which the watcher reports a few seconds later, is picked when it comes (AppConfig::preselect_disc_serial)
	const std::string last_disc = last.compare(0, 5, "disc:") == 0 ? last.substr(5) : std::string();
	auto finish_scan = [&](std::vector<GameInfo>& out) {
		out = scan.Take();
		phase("games scanned");
		WriteUsbList(paths.usb_list, out, RootsSignature(paths));
		int pick = 0;
		for (size_t i = 0; i < out.size(); i++)
			if (last_disc.empty() ? out[i].file == last : (!out[i].serial.empty() && out[i].serial == last_disc))
				pick = static_cast<int>(i);
		return pick;
	};
	int preselect = 0;
	bool scanning = !scan.Done();
	if (!scanning)
		preselect = finish_scan(games);
	// vk-285-69: one game opens the shelf too, not the game straight away: the shelf's QR code is how
	// testers reach the settings page and its Download logs (swordpdf, 2026-09-26).

	int32_t user = -1;
	(void)sceUserServiceInitialize(nullptr);
	(void)sceUserServiceGetInitialUser(&user);
	(void)scePadInit();
	const int pad = user >= 0 ? scePadOpen(user, 0, 0, nullptr) : -1;
	phase("user service and pad ready");
	if (pad < 0)
	{
		std::printf("[frontend] no controller (%d); the plain list takes over\n", pad);
		return {};
	}

	// 186 (swordpdf, 2026-11-02, on opening PS5SX2 from the home screen: "it can be faster"): the fonts' glyphs and the key sounds need no display, so
	// they are made on a thread of their own while the display comes up (in turn they were ~130 ms of display, ~50 ms of glyphs and ~35 ms of sound
	// before the first frame; the system's launch screen covers the app until that frame).
	Fonts* fonts = new Fonts();
	bool fonts_ok = false;
	int sheet_symbols = -1; // 2.41 newsheet
	Mixer* mixer = nullptr;
	AudioOut* audio = nullptr;
	std::thread beside([&] {
		fonts_ok = fonts->Init(fe_font_text, static_cast<size_t>(fe_font_text_end - fe_font_text), fe_font_icons,
			static_cast<size_t>(fe_font_icons_end - fe_font_icons), fe_font_brands, static_cast<size_t>(fe_font_brands_end - fe_font_brands));
		// 2.41 newsheet: the game sheet's icons (Font Awesome Solid, the in-game menu's font), only with the new sheet
		if (fonts_ok && !OrbisFlag("oldsheet"))
		{
			sheet_symbols = fonts->AddFont(fe_font_symbols);
			if (sheet_symbols >= 0)
				fonts->Preload(sheet_symbols, App::SheetIconCodepoints());
		}
		// The key sounds (vk-285-47). Without an audio port the shelf is simply quiet.
		if (paths.sound)
		{
			const double s0 = Now();
			mixer = new Mixer();
			mixer->Build();
			audio = new AudioOut();
			if (!audio->Start(mixer))
			{
				delete audio;
				audio = nullptr;
				delete mixer;
				mixer = nullptr;
			}
			std::printf("[frontend] sound %s (%.0f ms, beside the display)\n", audio ? "on" : "off", (Now() - s0) * 1000.0);
		}
		else
			std::printf("[frontend] sound off (nomenusound)\n");
	});
	auto stop_sound = [&] {
		if (audio)
		{
			audio->Stop();
			delete audio;
			audio = nullptr;
			delete mixer;
			mixer = nullptr;
		}
	};
	// Heap objects, so a download still running at the end can be left to finish on its own.
	Display* display = new Display();
	display->high_rate = paths.shelf_120hz; // 2.62: PS5SX2/Shelf120Hz
	const bool display_ok = display->Init();
	phase("display (Vulkan instance, device, mode, swapchain) ready");
	beside.join();
	phase("fonts and sound ready (made beside the display)");
	if (!display_ok)
	{
		display->Destroy();
		delete display;
		delete fonts;
		stop_sound();
		scePadClose(pad);
		return {};
	}
	Renderer renderer;
	if (!fonts_ok ||
		!renderer.Init(&display->vk, display->pd, display->device, display->qf, display->queue, display->extent.width,
			display->extent.height, VK_FORMAT_B8G8R8A8_UNORM, display->images, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR))
	{
		std::printf("[frontend] renderer: %s\n", fonts_ok ? renderer.error().c_str() : "the fonts could not be read");
		renderer.Shutdown();
		display->Destroy();
		delete display;
		delete fonts;
		stop_sound();
		scePadClose(pad);
		return {};
	}

	phase("fonts and renderer ready");
	CoverService* covers = new CoverService();
	CoverConfig cc;
	cc.manual_dir = paths.covers_dir;
	cc.cache_dir = paths.cache_dir;
	cc.url_template = kCoverUrl;
	cc.allow_download = paths.allow_download;
	cc.download_usb_only = true; // vk-285-110: the rest came from the prefetch, before the jailbreak
	cc.launchbox = LaunchboxArtIndex(paths.cache_dir); // 2.11: LaunchBox's scans, backs and disc art
	cc.launchbox_front_first = OrbisFlag("lbfront"); // 186: the old fronts (xlenore's) first again, unless the flag file lbfront asks for 2.11's order
	cc.launchbox_upgrade = cc.launchbox_front_first && !OrbisFlag("nolbupgrade");
	cc.back_prefetch = !OrbisFlag("nobackprefetch"); // 2.11: the flag file stops the backs of the cases beside the picked one being fetched ahead
	if (cc.launchbox && cc.back_prefetch)
	{
		std::printf("[covers] back covers: the cases beside the picked one are fetched ahead (flags/nobackprefetch turns it off)\n");
		std::fflush(stdout);
	}
	cc.fit_covers = !OrbisFlag("nocoverfit"); // 2.11: the flag file brings back the old full-bleed stretch of a cover that is not the case's shape
	if (!cc.fit_covers)
	{
		std::printf("[covers] covers are not fitted to the case (flags/nocoverfit)\n");
		std::fflush(stdout);
	}
	// 2.11: back covers have no free source by serial; a player with one names it in backcover-url.txt (the data folder, first line, like
	// "https://example.com/backs/${serial}.jpg"). Without it only the back covers put in covers/ (SLUS-21351_back.jpg) are used.
	{
		const size_t slash = paths.gs_ini.rfind('/');
		if (slash != std::string::npos)
			if (FILE* f = std::fopen((paths.gs_ini.substr(0, slash) + "/backcover-url.txt").c_str(), "r"))
			{
				char line[512] = {};
				if (std::fgets(line, sizeof(line), f))
				{
					std::string url = line;
					while (!url.empty() && (url.back() == '\n' || url.back() == '\r' || url.back() == ' '))
						url.pop_back();
					if (url.compare(0, 8, "https://") == 0 && url.find("${serial}") != std::string::npos)
					{
						cc.back_url_template = url;
						std::printf("[frontend] back covers come from %s\n", url.c_str());
					}
				}
				std::fclose(f);
			}
	}
	// chdscan: the scan's last moments are waited for here (the display took ~150-250 ms of them); longer, and the shelf comes up with it running
	if (scanning && scan.Wait(700))
	{
		scanning = false;
		preselect = finish_scan(games);
	}
	if (!scanning)
		covers->Start(games, fonts, cc, CoverGet); // 2026-10-10: was libSceHttp2 (g_http), which fails after the jailbreak; chdscan: or once the scan is done

	phase("cover service started");

	App app;
	AppConfig acfg;
#ifdef PS5SX2_ACHIEVEMENTS
	acfg.achievements = OrbisAchievementsAccountService();
	acfg.game_achievements = OrbisAchievementsBrowserService();
	g_ime.user = user;
	acfg.text_entry.open = SystemKeyboardOpen;
	acfg.text_entry.poll = SystemKeyboardPoll;
#endif
	acfg.build_tag = build_tag ? build_tag : "";
	acfg.test_build = paths.test_watermark ? paths.test_build : 0; // test build 1: the TESTING watermark (2.41: only with flags/testmark)
	acfg.build_label = paths.build_label;
	acfg.test_note = paths.test_note; // vk-285-105
	acfg.preselect = preselect;
	acfg.preselect_disc_serial = last_disc; // fix180
	acfg.sound = mixer;
	// vk-285-114: the options sheet (Square) edits the files the settings page does, and logs as it does.
	acfg.options.settings_dir = paths.settings_dir;
	acfg.options.gs_ini = paths.gs_ini;
	acfg.options.patches_dir = paths.patches_dir;
	acfg.options.memcards_dir = paths.memcards_dir;
	acfg.options.presets.assign(reinterpret_cast<const char*>(fe_presets), static_cast<size_t>(fe_presets_end - fe_presets));
	{
		const std::string log_path = paths.settings_log;
		acfg.options.log = [log_path](const std::string& line) { AppendSettingsLog(log_path, line); };
	}
	acfg.refresh_game = [paths](GameInfo& g) {
		g.badges.clear();
		ReadBadges(g, paths.settings_dir, paths.gs_ini, paths.patches_dir);
	};
	// 2026-10-05 (AI-assisted): HD texture packs from archive.org, on the sheet's row (fe_texpacks.h). The worker runs while
	// the shelf is up; a download left unfinished goes on at the next shelf.
	TexturePackManager* texpacks = nullptr;
	if (paths.texture_packs && !paths.textures_dir.empty())
	{
		TexturePackPlatform tp;
		tp.get_text = [](const std::string& url, std::string& body) {
			body.clear();
			return g_texhttp.Get(url, false, 0, 0, [&body](const void* d, size_t n) {
				if (body.size() + n > (8u << 20))
					return false;
				body.append(static_cast<const char*>(d), n);
				return true;
			});
		};
		tp.get_range = [](const std::string& url, uint64_t offset, uint64_t length, const std::function<bool(const void*, size_t)>& sink) {
			return g_texhttp.Get(url, true, offset, length, sink);
		};
		// 2.11: a Drive file's size, from a one-byte range of it (Content-Range's total); the sink stops the transfer at once, so a
		// server that ignores the range doesn't send the file.
		tp.probe = [](const std::string& url, uint64_t& total, std::string& type) {
			total = 0;
			type.clear();
			const int status = g_texhttp.Get(url, true, 0, 1, [](const void*, size_t) { return false; });
			total = g_texhttp.LastTotal();
			type = g_texhttp.LastContentType();
			return status;
		};
		tp.abort = [] { g_texhttp.Abort(); };
		tp.free_bytes = [](const std::string& dir) { return TexturePackFreeBytes(dir); };
		tp.thread_start = [](const char* role) { TexturePackThreadStart(role); };
		tp.flag = [](const char* name) { return OrbisFlag(name); }; // 2.11: texpack_sync, texpack_direct (b176: texpack_no7z, texpack_7z_bigdict, texpack_nomemgate)
		tp.free_memory = [] { return TexturePackFreeMemory(); };    // b176: the 7z unpack's memory gate (and its log lines)
		{
			const uint64_t free_mem = TexturePackFreeMemory();
			std::printf("[texpacks] flexible memory free as the shelf starts: %s\n", free_mem == UINT64_MAX ? "unknown" : (std::to_string(free_mem >> 20) + " MiB").c_str());
			std::fflush(stdout);
		}
		// 2.11 (review): the project's Drive list: a short GET, so a blocked host costs the worker 12 s at most
		tp.get_text_quick = [](const std::string& url, std::string& body) {
			body.clear();
			HttpsClient* c = g_texhttp.Client();
			if (!c)
				return -1;
			return c->Get(url, false, 0, 0, [&body](const void* p, size_t n) {
				body.append(static_cast<const char*>(p), n);
				return body.size() <= (4u << 20);
			}, 12 * 1000);
		};
		tp.existing_pack = [](const std::string& serial) {
			std::string how;
			return OrbisTexturesGameDir(serial, how);
		};
		tp.log = [](const std::string& line) {
			std::printf("%s\n", line.c_str());
			std::fflush(stdout);
		};
		tp.notify = [](const std::string& game, bool ok, const std::string& detail) {
			const std::string sub = detail.empty() ? game : game + " \xC2\xB7 " + detail;
			OrbisNotifyRich(Tr(ok ? Str::HdTexturesReady : Str::HdTexturesFailed), sub.c_str(), "");
		};
		tp.now = [] { return Now(); };
		// 2026-10-29: the packs' downloads and pack files written by a process of its own (fe_texwrite.h): the console holds the title's own writes to
		// ~2 MiB/s after its first ~1.3 GiB. Flag texpack_titlewrites: written by the app, as before. The payload says what it did in logs/texwrite.log.
		if (OrbisTexWriterBuilt())
		{
			tp.launch_writer = [](const std::string& request, std::string& why) { return OrbisTexWriterLaunch(request, why); };
			tp.writer_log = OrbisLogPath("texwrite.log");
		}
		const std::string textures = paths.textures_dir;
		texpacks = new TexturePackManager(tp, textures, textures + "/.ps5sx2-downloads", paths.texture_pack_list);
		// 2.11: Drive's packs (built into the app) and the player's own list beside the other files in /data/PCSX2
		{
			const size_t slash = paths.texture_pack_list.rfind('/');
			texpacks->SetExtraSources(std::string(reinterpret_cast<const char*>(fe_hd_sources), static_cast<size_t>(fe_hd_sources_end - fe_hd_sources)),
				slash == std::string::npos ? std::string() : paths.texture_pack_list.substr(0, slash) + "/hd-pack-sources.json",
								// 2.11: and the project's current list, fetched now and then (flag nohdsources: not)
								slash == std::string::npos ? std::string() : paths.texture_pack_list.substr(0, slash) + "/hd-pack-sources.fetched.json",
								"https://raw.githubusercontent.com/Swordpdf/PS5SX2/main/ps5/frontend/assets/hd-pack-sources.json");
		}
		texpacks->Start();
		acfg.texture_packs = texpacks->Service();
	}
	// 2026-10-08 (AI-assisted): a game's patches and cheats from GitHub, on the sheet's "Get patches and cheats" row
	// (fe_patchdl.h), over its own HTTPS client. One small file a source; the worker ends when it has nothing to do.
	OnlinePatches* online = nullptr;
	if (paths.online_patches && !paths.patches_dir.empty() && !paths.cheats_dir.empty())
	{
		OnlinePatchPlatform op;
		op.get_text = [](const std::string& url, std::string& body) {
			body.clear();
			// 2.16: a source's file list (GitHub's tree API, 1.4 MB for PCSX2's in October 2026, and growing) may be bigger than a pnach
			const size_t cap = url.rfind("https://api.github.com/", 0) == 0 ? (8u << 20) : (2u << 20);
			return g_patchhttp.Get(url, false, 0, 0, [&body, cap](const void* d, size_t n) {
				if (body.size() + n > cap)
					return false;
				body.append(static_cast<const char*>(d), n);
				return true;
			});
		};
		op.log = [](const std::string& line) {
			std::printf("%s\n", line.c_str());
			std::fflush(stdout);
		};
		op.thread_start = [] { TexturePackThreadStart("online patches"); };
		online = new OnlinePatches(op, paths.patches_dir, paths.cheats_dir, paths.online_patch_manifest);
		acfg.online_patches = online->Service();
		acfg.options.cheats_dir = paths.cheats_dir;
	}
	acfg.system_menu = true; // 2026-10-08: the sheet for all games offers the PS2 system menu (main-boot.cpp boots it)
	// 2.41: the redesigned sheet (a home and pages). 318 (the owner: "add the ui changes we discussed yesterday - the game settings redesign
	// and make it pretty"): it is the sheet now, for a game and for all games; the flag oldsheet brings the plain list back.
	acfg.paged_sheet = !OrbisFlag("oldsheet");
	acfg.symbol_font = sheet_symbols;
	// 2.12 / 179: the Home screen tile row (see orbis_web_start): ON by default; the flag file flags/gametile_off switches it off. The cover goes to the helper for the tile's art.
	acfg.tiles_dir = !OrbisFlag("gametile_off") ? paths.top_dir + "/tiles" : std::string();
	acfg.own_tile_game = orbis_own_tile_game();
	if (!acfg.tiles_dir.empty())
	{
		const std::string covers_dir = paths.covers_dir, cache_dir = paths.cache_dir;
		acfg.tile_cover = [covers_dir, cache_dir](const GameInfo& g) {
			CoverFinder finder(covers_dir, cache_dir); // the shelf's own lookup (manual, beside the image, the drive's covers/, the cache, OPL ART)
			const std::string best = finder.Best(g).path;
			return gametile::CoverFileOk(best) ? best : std::string();
		};
		std::printf("[tiles] game tiles: on by default (flag gametile_off removes them); the helper and the shelf talk through %s\n", acfg.tiles_dir.c_str());
		std::fflush(stdout);
	}
	// b185: the sheet's "Reload PS2 Disc tile" switch (the helper's flag file flags/disctile_noreload). 186 (the owner, 2026-11-02: "i also wanna get rid
	// of the reload disc tile"): helper 171n makes no Reload tile (one that is there is taken away; the flag disctile_reload brings it back for whoever
	// wants it), so acfg.reload_tile_on and set_reload_tile stay empty and the sheet has no row for it.
	// 180 (AI-assisted; the owner: an in-app updater like PS5SX3's, and nothing to load by hand but ShadowMount and kstuff): the sheet for all games'
	// PS5SX2 group (fe_update.h). System update looks at the latest GitHub release over its own HTTPS client and, asked twice, sends the installer the
	// app ships (OrbisInstallerStart.cpp) and closes; Session logs writes the installer's no-log-upload switch. Not in a game tile's copy: the
	// installer updates the main app. One look when the shelf opens (flags/noupdatecheck: none); a newer release is told in a notification.
	Updater* updater = nullptr;
	if (acfg.own_tile_game.empty())
	{
		static const char* const kWork = "/data/PS5SX2-Installer";
		const std::string tag = build_tag ? build_tag : "";
		UpdatePlatform up;
		up.get_text = [](const std::string& url, std::string& body, std::string& error) {
			body.clear();
			const int st = g_updhttp.Get(url, false, 0, 0, [&body](const void* d, size_t n) {
				if (body.size() + n > (4u << 20))
					return false;
				body.append(static_cast<const char*>(d), n);
				return true;
			});
			if (st < 0)
				error = st == HttpsClient::kConnect ? "no connection: is the console online?" : st == HttpsClient::kAborted ? "stopped" :
					"the transfer broke";
			return st;
		};
		up.start_installer = [tag](const std::string& expect, std::string& detail) {
			return static_cast<int>(OrbisStartUpdateInstaller(tag, expect, detail));
		};
		// installer-dl (owner, 2026-10-30): no PS5SX2Installer.elf beside the eboot: System update fetches it from the release (fe_update.h)
		up.installer_present = [] { return OrbisInstallerPresent(); };
		up.get_file = [](const std::string& url, uint64_t max_bytes, std::vector<uint8_t>& out, std::string& error) {
			out.clear();
			const int st = g_updhttp.Get(url, false, 0, 0, [&out, max_bytes](const void* d, size_t n) {
				if (out.size() + n > max_bytes)
					return false;
				const uint8_t* b = static_cast<const uint8_t*>(d);
				out.insert(out.end(), b, b + n);
				return true;
			});
			if (st < 0)
				error = st == HttpsClient::kConnect ? "no connection: is the console online?" : st == HttpsClient::kAborted ? "stopped" :
					"the transfer broke";
			return st;
		};
		up.write_file = [](const std::string& path, const std::vector<uint8_t>& data, std::string& error) {
			const size_t slash = path.rfind('/');
			if (slash != std::string::npos)
				mkdir(path.substr(0, slash).c_str(), 0777);
			FILE* f = std::fopen(path.c_str(), "wb");
			if (!f)
			{
				error = "can't create " + path + ": errno " + std::to_string(errno);
				return false;
			}
			const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
			const bool closed = std::fclose(f) == 0;
			if (!ok || !closed)
			{
				error = "can't write " + path + ": errno " + std::to_string(errno);
				unlink(path.c_str());
				return false;
			}
			return true;
		};
		up.rename_file = [](const std::string& from, const std::string& to) { return rename(from.c_str(), to.c_str()) == 0; };
		up.exists = [](const std::string& path) {
			struct stat st;
			return stat(path.c_str(), &st) == 0;
		};
		up.set_file = [](const std::string& path, bool on) {
			if (!on)
				return unlink(path.c_str()) == 0 || errno == ENOENT;
			mkdir(kWork, 0777); // the installer makes it at its first run; a console that never ran one has none
			const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_NOFOLLOW, 0666);
			if (fd < 0)
				return false;
			close(fd);
			return true;
		};
		up.notify = [](const std::string& release) {
			char text[512];
			std::snprintf(text, sizeof(text), Tr(Str::NotifyUpdateAvailable), release.c_str());
			OrbisNotifyPlain(text);
		};
		up.log = [](const std::string& line) {
			std::printf("[update] %s\n", line.c_str());
			std::fflush(stdout);
		};
		up.quit = [] { OrbisExitApp(0); };
		up.thread_start = [] { TexturePackThreadStart("update check"); };
		updater = new Updater(up, tag, kWork);
		acfg.updates = updater->Service();
		if (!OrbisFlag("noupdatecheck"))
			updater->Check(true);
		else
			std::printf("[update] no look at start (flag noupdatecheck)\n");
		// Session logs are on by default and no notice says so (owner, 2026-10-29); the Session logs row is the way out.
	}
	// 2.11: the shelf's search and the settings page's search box
	acfg.search_remote = [](std::string& text) { return g_web && g_web->TakeSearchFromPage(text); };
	acfg.search_report = [](const std::string& text) {
		if (g_web)
			g_web->SetSearchReported(text);
	};
	// vk-285-135: the places the sheet's folder picker starts from (those that are folders when it opens).
	// 2026-10-16: and its games folder, the usual place for games, which a games folder set no longer adds to
	acfg.folder_places = {{"PS5SX2's folder", "/data/PCSX2"}, {"PS5SX2's games folder", "/data/PCSX2/games"}};
	for (int i = 0; i < 8; i++)
		acfg.folder_places.push_back({"USB drive " + std::to_string(i + 1), "/mnt/usb" + std::to_string(i)});
	acfg.folder_places.push_back({"Extended storage", "/mnt/ext0"});
	acfg.folder_places.push_back({"Extended storage 2", "/mnt/ext1"});
	acfg.folder_places.push_back({"NFS shares", "/nfs"}); // OrbisNfs.cpp: a folder while shares are set
	acfg.bios_present = paths.bios_check; // vk-285-134
	acfg.bios_problem = paths.bios_problem;
	acfg.bios_dir = paths.bios_dir;
	acfg.gamedb_missing = paths.gamedb_missing; // gamedb (2026-10-30)
	acfg.open_bios_bundled = paths.open_bios_bundled; // bioscheck
	acfg.bios_open_in_use = paths.bios_open_in_use;
	acfg.bios_pending_launch = paths.bios_pending_launch;
	acfg.games_folder_note = paths.games_folder_note; // 2026-10-16: the empty shelf names the folder you set
	// GitHub #17: an empty shelf says why when PS5SX2 is still in its sandbox: no jailbreak answered and /data/PCSX2 can't be listed
	// (the report's "permission to /data was denied"). A setup that reads /data some other way gets no note.
	if (&g_jailbreak_ok && !g_jailbreak_ok)
	{
		DIR* d = opendir("/data/PCSX2");
		if (d)
			closedir(d);
		else
			acfg.no_access_note = Tr(Str::NoGamesNoAccess);
	}
	if (scanning)
		acfg.scan_progress = [&scan](int& done, int& total) { return scan.Progress(done, total); }; // chdscan
	// live-22 (AI-assisted): while a PS2 disc is being copied (orbis-shims/ProsperoDiscDump.cpp), the shelf shows a
	// spinning-disc entry with the live percentage, read from this file (the same path the dumper writes).
	acfg.disc_dump_progress = OrbisLogPath("disc-dump-progress.txt");
	// 2.04: the question the disc watcher asks about a disc just put in (play from the disc, or copy it).
	acfg.disc_ask_poll = [](std::string& title, std::string& serial) {
		std::lock_guard<std::mutex> lock(g_launch_lock);
		if (!g_ask_pending)
			return false;
		title = g_ask_title;
		serial = g_ask_serial;
		return true;
	};
	acfg.disc_ask_answer = [](int answer) {
	std::lock_guard<std::mutex> lock(g_launch_lock);
	g_ask_answer = answer;
	g_ask_pending = false;
	};
	// 2.11: the disc in the drive that is not copied: listed first on the shelf; picking it asks the watcher about it again.
	acfg.drive_disc_poll = [](std::string& title, std::string& serial) {
	std::lock_guard<std::mutex> lock(g_launch_lock);
	if (g_drive_serial.empty())
	return false;
	title = g_drive_title;
	serial = g_drive_serial;
	return true;
	};
	// gamedb (2026-10-30, AI-assisted): the disc entries' sheet writes the file a start from the drive reads (main-boot.cpp, the same rule).
	acfg.disc_settings_stem = [settings_dir = paths.settings_dir](const std::string& serial) {
		if (!OrbisDiscDrive::SafeSerial(serial))
			return std::string();
		return DiscSettingsStem(serial, OrbisDiscSettingsStem(serial),
			[&](const std::string& stem) { return access((settings_dir + "/" + stem + ".ini").c_str(), F_OK) == 0; });
	};
	acfg.drive_disc_reask = [] {
	std::lock_guard<std::mutex> lock(g_launch_lock);
	g_reask = true;
	};
	phase("app configured (sound, texture packs, online patches)");
	bool ok = app.Init(&renderer, fonts, games, covers, acfg);
	phase("app initialised");
	std::printf("[frontend] up in %.0f ms (%s)\n", (Now() - t0) * 1000.0, ok ? "ok" : renderer.error().c_str());
	std::fflush(stdout);
	// vk-285-50: the QR tile's address, looked up again every few seconds in case the IP changes.
	double web_checked = -1e9;
	auto refresh_web = [&](double now) {
		if (!g_web || now - web_checked < 3.0)
			return;
		web_checked = now;
		std::string url, shown;
		g_web->Address(url, shown);
		app.SetWebUrl(url, shown);
	};

	std::printf("[frontend] shelf thread: %s\n", ThreadPlace().c_str()); // 2026-10-05: see TexturePackThreadStart
	FrameDesc frame;
	double last_t = Now(), report_t = last_t;
	unsigned frames = 0, slot = 0;
	double worst = 0;
	// 186: each frame's steps (s), said for a frame of over 100 ms in the shelf's first 10 s (every start from the home screen had one of ~0.9 s)
	double st_start = 0, st_build = 0, st_wait = 0, st_acquire = 0, st_render = 0, st_present = 0;
	bool first_shown = false;
	std::string launch_path; // vk-285-144: a disc's game, asked for from outside
	auto set_no_bios = [&app] { // bioscheck
		std::lock_guard<std::mutex> lock(g_launch_lock);
		g_shelf_no_bios = app.BiosMissing();
	};
	set_no_bios();
	SetShelfUp(ok);
	while (ok && !app.Done())
	{
		const double now = Now();
		launch_path = TakeLaunchRequest();
		// bioscheck: a launch from outside the shelf starts only with a BIOS (App::OfferOutsideLaunch looks again); without one the
		// shelf's BIOS question comes up for it, and picking the open BIOS lets it go (App::TakeApprovedLaunch, after the loop).
		std::string refused;
		{
			std::lock_guard<std::mutex> lock(g_launch_lock);
			refused.swap(g_bios_refused_request);
		}
		if (launch_path.empty() && !refused.empty())
		{
			std::printf("[frontend] launch asked for from outside the shelf with no BIOS: %s\n", refused.c_str());
			std::fflush(stdout);
			if (app.OfferOutsideLaunch(refused))
				launch_path = refused; // a BIOS came meanwhile
		}
		else if (!launch_path.empty() && !app.OfferOutsideLaunch(launch_path))
		{
			std::printf("[frontend] launch asked for from outside the shelf: %s: no BIOS, the shelf asks first\n", launch_path.c_str());
			std::fflush(stdout);
			launch_path.clear();
		}
		set_no_bios();
		if (!launch_path.empty())
		{
			std::printf("[frontend] launch asked for from outside the shelf: %s\n", launch_path.c_str());
			std::fflush(stdout);
			break;
		}
		refresh_web(now);
		const double dt = now - last_t;
		last_t = now;
		worst = std::max(worst, dt);
		if (dt > 0.1 && st_present > 0 && now - t0 < 10.0)
			std::printf("[frontend] slow frame: %.0f ms at +%.0f ms (update and build %.0f, slot %.0f, acquire %.0f, render %.0f, present %.0f, after it %.0f)\n",
				dt * 1000.0, (now - t0) * 1000.0, (st_build - st_start) * 1000.0, (st_wait - st_build) * 1000.0, (st_acquire - st_wait) * 1000.0,
				(st_render - st_acquire) * 1000.0, (st_present - st_render) * 1000.0, (now - st_present) * 1000.0);
		PadData pd;
		std::memset(&pd, 0, sizeof(pd));
		pd.lx = pd.ly = pd.rx = pd.ry = 128;
		Input in;
		if (scePadReadState(pad, &pd) == 0)
		{
			in.rx = (static_cast<float>(pd.rx) - 128.0f) / 127.0f; // 2.11: the right stick turns the picked case over
			in.ry = (static_cast<float>(pd.ry) - 128.0f) / 127.0f;
			in.r3 = (pd.buttons & kPadR3) != 0;
			in.left = (pd.buttons & kPadLeft) || pd.lx < 48;
			in.right = (pd.buttons & kPadRight) || pd.lx > 208;
			in.cross = pd.buttons & kPadCross;
			in.options = pd.buttons & kPadOptions;
			in.l1 = pd.buttons & kPadL1;
			in.r1 = pd.buttons & kPadR1;
			in.up = (pd.buttons & kPadUp) || pd.ly < 48; // vk-285-114
			in.down = (pd.buttons & kPadDown) || pd.ly > 208;
			in.square = pd.buttons & kPadSquare;
			in.triangle = pd.buttons & kPadTriangle;
			in.circle = pd.buttons & kPadCircle;
			in.l2 = (pd.buttons & kPadL2) || pd.l2 > 160; // vk-285-116
			in.r2 = (pd.buttons & kPadR2) || pd.r2 > 160;
		}
		if (scanning && scan.Done())
		{
			// chdscan: the games come
			scanning = false;
			preselect = finish_scan(games);
			covers->Start(games, fonts, cc, CoverGet);
			app.SetGames(games, preselect);
		}
		st_start = Now();
		app.Update(dt, in);
		app.Build(frame, Clock());
		st_build = Now();
		if (!renderer.WaitForSlot())
		{
			ok = false;
			break;
		}
		st_wait = Now();
		uint32_t index = 0;
		VkResult r = display->vk.vkAcquireNextImageKHR(display->device, display->swapchain, UINT64_MAX,
			display->acquired[slot], VK_NULL_HANDLE, &index);
		if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR)
		{
			std::printf("[frontend] vkAcquireNextImageKHR: %d\n", static_cast<int>(r));
			ok = false;
			break;
		}
		st_acquire = Now();
		if (!renderer.Render(frame, index, display->acquired[slot], display->rendered[slot]))
		{
			std::printf("[frontend] render: %s\n", renderer.error().c_str());
			ok = false;
			break;
		}
		VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
		pi.waitSemaphoreCount = 1;
		pi.pWaitSemaphores = &display->rendered[slot];
		pi.swapchainCount = 1;
		pi.pSwapchains = &display->swapchain;
		pi.pImageIndices = &index;
		st_render = Now();
		r = display->vk.vkQueuePresentKHR(display->queue, &pi);
		st_present = Now();
		if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR)
		{
			std::printf("[frontend] vkQueuePresentKHR: %d\n", static_cast<int>(r));
			ok = false;
			break;
		}
		slot ^= 1;
		frames++;
		if (!first_shown)
		{
			first_shown = true;
			// vk-285-53: the launch screen (sce_sys/pic1.dds) covers the app until it is hidden; with
			// it, 52 stayed on the launch screen with the shelf running behind it. Hidden once the
			// shelf's first frame is up, so the screen goes from one straight to the other.
			// 186 (swordpdf, 2026-11-02: "it can be faster"): on a thread of its own. Every start from the home screen had a frame of ~0.9 s right
			// after the first ("251 frames in 5.0 s, worst 870.5 ms"; none after "back to the menu", which has no launch screen), the covers waiting
			// for it: the call is taken to last as long as the system's change from the launch screen to the app. Its time is logged to tell.
			std::thread([] {
				const double h0 = Now();
				const int hide = orbis_hide_splash();
				std::printf("[frontend] launch screen hidden (%d) in %.0f ms (on its own thread)\n", hide, (Now() - h0) * 1000.0);
				std::fflush(stdout);
			}).detach();
			// 176: a start that "back to the menu" made says how long after the press its first frame came (the whole gap the player sees)
			const long long since_press = orbis_leave_press_age_ms();
			char after_press[96] = "";
			if (since_press >= 0)
				std::snprintf(after_press, sizeof(after_press), "; %lld ms after the press of back to the menu", since_press);
			std::printf("[frontend] first frame on screen %.0f ms after start; launch screen being hidden%s\n", (Now() - t0) * 1000.0, after_press);
			std::fflush(stdout);
			if (since_press >= 0)
			{
				char line[128];
				std::snprintf(line, sizeof(line), "back to the menu: the shelf's first frame is %lld ms after the press", since_press);
				orbis_event_log(line);
			}
		}
		if (now - report_t >= 5.0)
		{
			// 2026-10-05: not while a texture pack is being unpacked, installed or removed: its thousands of files keep the
			// disk busy, and this write from the menu's thread then waited for the file system's commits (frames of up to
			// 0.95 s during pr9h's unpack, in a pattern that followed a ~20 s commit cycle).
			bool disk_busy = false;
			if (texpacks)
			{
				const TexturePackActivity a = texpacks->Activity();
				disk_busy = a.active && (a.state == TexturePackStatus::State::Unpacking || a.state == TexturePackStatus::State::Installing ||
											a.state == TexturePackStatus::State::Removing);
			}
			if (!disk_busy)
			{
				std::printf("[frontend] %u frames in %.1f s, worst %.1f ms\n", frames, now - report_t, worst * 1000.0);
				std::fflush(stdout);
			}
			frames = 0;
			worst = 0;
			report_t = now;
		}
	}

	SetShelfUp(false);
	if (launch_path.empty())
		launch_path = app.TakeApprovedLaunch(); // bioscheck: an outside start the BIOS question let go (the open BIOS was picked)
	const int chosen = app.Chosen();
	const bool picked = ok && (app.Done() || !launch_path.empty());
	const bool system_menu = app.SystemMenuChosen(); // 2026-10-08
	// vk-285-325: one black frame last, whichever way the shelf ends (a launch, one from outside the shelf, the system menu). The screen
	// keeps the last frame flipped until the next one: ps5vk closed VideoOut with the swapchain, so the screen went black, but RADV keeps
	// VideoOut open for the process, so the shelf's last frame stayed up until the game's first (seconds, with the game's first read).
	if (ok)
	{
		frame.ui.clear();
		frame.ui_images.clear();
		frame.boxes.clear();
		frame.reflections.clear();
		frame.halo.color[3] = 0.0f;
		frame.fade = 0.0f;
		uint32_t index = 0;
		bool shown = false;
		if (renderer.WaitForSlot() &&
			display->vk.vkAcquireNextImageKHR(display->device, display->swapchain, UINT64_MAX, display->acquired[slot], VK_NULL_HANDLE, &index) ==
				VK_SUCCESS &&
			renderer.Render(frame, index, display->acquired[slot], display->rendered[slot]))
		{
			VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
			pi.waitSemaphoreCount = 1;
			pi.pWaitSemaphores = &display->rendered[slot];
			pi.swapchainCount = 1;
			pi.pSwapchains = &display->swapchain;
			pi.pImageIndices = &index;
			const VkResult r = display->vk.vkQueuePresentKHR(display->queue, &pi);
			shown = r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR;
			slot ^= 1;
		}
		std::printf("[frontend] a black frame presented last: %s\n", shown ? "yes" : "no (the screen keeps the shelf's last frame)");
		std::fflush(stdout);
	}
	renderer.WaitIdle();
	app.Shutdown();
	// The worker may be inside a download: stop it from starting another, fail the one in flight,
	// give it a moment, then leave it behind if need be.
	covers->RequestStop();
	g_http.Abort();
	g_coverhttp.Abort(); // 2026-10-10
	// 2026-10-05: the texture packs stop with the shelf: a download keeps its part for the next one.
	if (texpacks)
	{
		if (texpacks->Stop(1500))
		{
			delete texpacks;
			g_texhttp.Term();
		}
		else
			std::printf("[frontend] a texture pack job is still stopping; leaving it to end on its own\n");
	}
	// 2026-10-08: the online patches stop with the shelf (a request in flight is failed; the job is asked again later).
	if (online)
	{
		g_patchhttp.Abort();
		if (online->Stop(1500))
		{
			delete online;
			g_patchhttp.Term();
		}
		else
			std::printf("[frontend] an online patch request is still stopping; leaving it to end on its own\n");
	}
	// 180: the update look stops with the shelf. The installer started from the row waits for this process: a game picked in the
	// moment before the close does not start (the installer would give up after 90 s and the update would not happen).
	if (updater)
	{
		if (updater->Status().state == UpdateStatus::State::Started)
		{
			std::printf("[frontend] system update: the installer runs, PS5SX2 closes now (not starting the pick)\n");
			std::fflush(stdout);
			OrbisExitApp(0);
		}
		g_updhttp.Abort();
		if (updater->Stop(1500))
		{
			delete updater;
			g_updhttp.Term();
		}
		else
			std::printf("[frontend] the update look is still stopping; leaving it to end on its own\n");
	}
	const bool stopped = covers->Stop(1500);
	renderer.Shutdown();
	display->Destroy();
	delete display;
	if (stopped)
	{
		delete covers;
		delete fonts;
		g_http.Term();
		g_coverhttp.Term(); // 2026-10-10
	}
	else
		std::printf("[frontend] a cover download is still running; leaving it to finish\n");
	scePadClose(pad);
	if (audio)
	{
		// Let the launch sound ring out: it lasts about 0.8 s, the shelf closes 0.6 s after the press.
		const double s0 = Now();
		while (!mixer->Idle() && Now() - s0 < 0.4)
			usleep(5000);
		audio->Stop();
		delete audio;
		delete mixer;
	}

	if (!picked)
	{
		std::printf("[frontend] stopped without a pick; the plain list takes over\n");
		std::fflush(stdout);
		return {};
	}
	*ran = true;
	if (!launch_path.empty())
	{
		const size_t slash = launch_path.rfind('/');
		WriteLastGame(paths.top_dir, slash == std::string::npos ? launch_path : launch_path.substr(slash + 1));
		std::printf("[frontend] started %s (a disc in the drive)\n", launch_path.c_str());
		std::fflush(stdout);
		return launch_path;
	}
	if (system_menu)
	{
		// 2026-10-08: the PS2's own menu, no disc (main-boot.cpp boots the BIOS for kOrbisSystemMenuPath). The last game stays.
		std::printf("[frontend] picked the PS2 system menu (no disc)\n");
		std::fflush(stdout);
		return kOrbisSystemMenuPath;
	}
	if (chosen < 0 || chosen >= static_cast<int>(games.size())) // 2.11 (review): a disc entry is never a pick; whatever the cause, no launch
	{
	std::printf("[frontend] the pick (%d) is no game of the list: nothing started\n", chosen);
	std::fflush(stdout);
	*ran = false;
	return {};
	}
	const GameInfo& g = games[static_cast<size_t>(chosen)];
	WriteLastGame(paths.top_dir, g.file);
	std::printf("[frontend] picked %s (%s)\n", g.file.c_str(), g.serial.c_str());
	std::fflush(stdout);
	return g.path;
}
