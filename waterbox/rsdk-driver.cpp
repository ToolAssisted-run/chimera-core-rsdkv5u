/* rsdk-driver.cpp - the Retro Engine v5 decompilation, built as v5U (the
 * "Ultimate" engine of Sonic Origins), playing a v3 or v4 game's data pack
 * - Sonic Origins' Sonic 1, Sonic 2 and Sonic CD - as a machine that is
 * stepped. The engine plays those games in its legacy modes, whose game
 * logic is the scripts in the pack.
 *
 * The engine's own main loop (RSDK::RunRetroEngine) reads events, runs the
 * game for a frame, draws it, and waits for the next sixtieth of a second.
 * The core runs the start-up, then the same pass without the wait, once a
 * step (InitRetroEngine and RunRetroEngineFrame, patches/0001):
 *
 *   - A step is one frame of the engine: one sixtieth of a second of the
 *     machine's time. The machine's clock is the number of frames run, in
 *     microseconds (seams.c answers SDL's counters from it).
 *   - The sound is the engine's own mixer, run once a frame for exactly 735
 *     stereo samples, the frame's share of 44100 a second - by the driver,
 *     in place of the sound device's thread - in the engine's floats, made
 *     16-bit here.
 *   - The controls are the engine's keyboard: each player's buttons are the
 *     bit mask the engine keeps for a keyboard (SKU::keyState), set before
 *     the frame, where key presses would have set it.
 *   - The picture is what the engine's SDL device draws into its window
 *     (240 lines, as wide as the screen setting), with SDL's software
 *     renderer, read back after the frame.
 *
 * The engine is upstream's, built from source with the patches in
 * patches/, its software renderer, mixer and video decoder, and no mod
 * loader (docs/PLAN.md).
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <emulibc.h>

#include "RSDK/Core/RetroEngine.hpp"

#include "rsdk-driver.h"

/* A text a person reads is a key of languages/en.json, each of its
 * arguments after a TEXT_ARG (chimera docs/translations.md). TEXT_ARG is a
 * string of its own so the byte after it is never read as more of its hex. */
#define TEXT_ARG "\x1f"

using namespace RSDK;

namespace {

struct Driver
{
	struct rsdk_settings settings;
	int init_done;

	uint8_t held[RSDK_BTN_COUNT];
	int dev_held, dev_sent;   /* the Dev Menu button, and what the engine was last told of it */

	uint64_t frames;
	uint32_t reads_before;   /* RSDK::chimeraInputReads before the frame (patches/0004) */
	int read;

	SDL_AudioCallback audio_cb;
	void *audio_user;
	float mix[RSDK_AUDIO_SAMPLES * 2];
	int16_t audio[RSDK_AUDIO_SAMPLES * 2];
	int audio_frames;

	int video_w, video_h;
};

Driver g;

/* The picture handed out is in no savestate (ECL_INVISIBLE). A Turbo
 * seek runs frames without drawing them and stores states on the way;
 * each must be the same bytes as a state stored after the same frames
 * drawn. Every frame drawn writes the whole picture again and nothing
 * reads it back, so it is only output. Its size stays in the state and
 * is set on every frame, drawn or not. */
ECL_INVISIBLE uint32_t g_video[RSDK_VIDEO_MAX_WIDTH * RSDK_VIDEO_MAX_HEIGHT];

/* the engine's mask for each button (Input.hpp KeyMasks) */
const int32 k_masks[RSDK_BTN_PER_PLAYER] = {
	KEYMASK_UP, KEYMASK_DOWN, KEYMASK_LEFT, KEYMASK_RIGHT, KEYMASK_A, KEYMASK_B,
	KEYMASK_C, KEYMASK_X, KEYMASK_Y, KEYMASK_Z, KEYMASK_START, KEYMASK_SELECT,
};

/* the picture, as the engine's SDL device draws it into its window - the
 * screens (two, one above the other, in the competition mode), a video, the
 * game's idle dimming - read back from SDL's software renderer after the
 * frame. It is read on every frame, drawn or not: the read allocates and
 * frees memory (SDL converts the pixels through surfaces of its own), and a
 * read only on frames drawn left the heap in a Turbo seek's states different
 * from the heap in states stored while playing */
void read_screen()
{
	int w = 0, h = 0;
	if (!RenderDevice::renderer || SDL_GetRendererOutputSize(RenderDevice::renderer, &w, &h) != 0) return;
	if (w <= 0 || h <= 0 || w > RSDK_VIDEO_MAX_WIDTH || h > RSDK_VIDEO_MAX_HEIGHT) return;
	g.video_w = w;
	g.video_h = h;
	SDL_RenderReadPixels(RenderDevice::renderer, NULL, SDL_PIXELFORMAT_ARGB8888, g_video, w * 4);
}

} // namespace

/* ------------------------------------------------------------ seams.c */

extern "C" uint64_t rsdkdrv_clock_us(void) { return g.frames * 1000000ull / RSDK_FRAME_RATE; }
extern "C" long rsdkdrv_random_seed(void) { return g.settings.random_seed; }
extern "C" void rsdkdrv_audio_open(SDL_AudioCallback cb, void *user)
{
	g.audio_cb = cb;
	g.audio_user = user;
}

/* ------------------------------------------------------------ the exports */

extern "C" {

void gamestate_from_game(void);
void gamestate_to_game(void);

int rsdkdrv_init(char *err, int errsize)
{
	for (int i = 0; i < RSDK_VIDEO_MAX_WIDTH * RSDK_VIDEO_MAX_HEIGHT; i++) g_video[i] = 0xFF000000u;
	rsdk_settings_read(&g.settings);
	if (g.settings.screen_width < 320 || g.settings.screen_width > 424)
	{
		snprintf(err, (size_t)errsize, "error.setting_screenwidth_is_it" TEXT_ARG "%d", g.settings.screen_width);
		return 0;
	}
	g.video_w = g.settings.screen_width;
	g.video_h = RSDK_VIDEO_HEIGHT;
	if (!rsdk_files_load(&g.settings, err, errsize)) return 0;
	/* a v5 game's logic is a program, which this core does not carry (Sonic
	 * Mania's is the rsdkv5 core; Sonic 3 & Knuckles' is inside Sonic
	 * Origins' own executable): only v3 and v4 packs are played */
	const int version = rsdk_pack_version();
	if (version != 3 && version != 4)
	{
		snprintf(err, (size_t)errsize, "error.pack_is_not_v3_or_v4" TEXT_ARG "%s" TEXT_ARG "%d",
		         rsdk_game_firmware(g.settings.game), version);
		return 0;
	}

	/* upstream's RSDK_main: the engine's function table made, then the
	 * engine started (no game logic is linked: the legacy modes run the
	 * pack's scripts) */
	char arg0[] = "chimera";
	char *argv[] = { arg0, NULL };
	linkGameLogic = NULL;
	/* the Origins Plus content, off unless the project's setting asks
	 * (patches/0002 and 0003: the build is RSDK_AUTOBUILD, which would keep
	 * it off) */
	SKU::chimeraPlusSetting = g.settings.plus ? true : false;
	InitCoreAPI();
	InitRetroEngine(1, argv);
	if (!RenderDevice::isRunning || !engine.initialized || (engine.version != 3 && engine.version != 4))
	{
		snprintf(err, (size_t)errsize, "error.engine_did_not_start_legacy");
		return 0;
	}
	if (!g.audio_cb)
	{
		snprintf(err, (size_t)errsize, "error.engine_did_not_open_its");
		return 0;
	}
	g.init_done = 1;
	gamestate_from_game();
	return 1;
}

void rsdkdrv_set_button(int index, int down)
{
	if (index >= 0 && index < RSDK_BTN_COUNT) g.held[index] = down ? 1 : 0;
	if (index == RSDK_BTN_DEV_MENU) g.dev_held = down && g.settings.dev_menu ? 1 : 0;
}

int rsdkdrv_dev_menu(void) { return g.settings.dev_menu; }

/* The engine opens and closes its developer menu when Escape goes down
 * (SDL2RenderDevice.cpp ProcessEvents). This driver does not run
 * ProcessEvents - the players' buttons are set in the keyboard state instead
 * - so a press of the Dev Menu button does here what that key does there,
 * at the same point, before the frame (chimera#302). */
static void dev_menu_button(void)
{
	int press = g.dev_held && !g.dev_sent;
	g.dev_sent = g.dev_held;
	if (!press || !engine.devMenu) return;
	if (Legacy::gameMode == Legacy::ENGINE_DEVMENU)
		CloseDevMenu();
	else
		OpenDevMenu();
}

void rsdkdrv_frame(int render)
{
	(void)render;   /* the picture is read on every frame (read_screen) */
	g.audio_frames = 0;
	if (!RenderDevice::isRunning) return;
	for (int p = 0; p < RSDK_PLAYERS; p++)
	{
		int32 mask = 0;
		for (int b = 0; b < RSDK_BTN_PER_PLAYER; b++)
			if (g.held[p * RSDK_BTN_PER_PLAYER + b]) mask |= k_masks[b];
		SKU::keyState[p] = mask;
	}
	gamestate_to_game();
	dev_menu_button();
	/* a frame read the controls when the engine processed them during it
	 * (patches/0004 counts it): a stage's load frame, a wait, do not */
	g.reads_before = chimeraInputReads;
	RunRetroEngineFrame();
	g.read = chimeraInputReads != g.reads_before;
	g.frames++;
	memset(g.mix, 0, sizeof g.mix);
	g.audio_cb(g.audio_user, (Uint8 *)g.mix, (int)sizeof g.mix);
	for (int i = 0; i < RSDK_AUDIO_SAMPLES * 2; i++)
	{
		float v = g.mix[i] * 32767.0f;
		if (v > 32767.0f) v = 32767.0f;
		if (v < -32768.0f) v = -32768.0f;
		g.audio[i] = (int16_t)v;
	}
	g.audio_frames = RSDK_AUDIO_SAMPLES;
	read_screen();
	gamestate_from_game();
}

const uint32_t *rsdkdrv_video(int *w, int *h)
{
	*w = g.video_w;
	*h = g.video_h;
	return g_video;
}

const int16_t *rsdkdrv_audio(int *samples)
{
	*samples = g.audio_frames;
	return g.audio;
}

/* whether the frame just run read the controls; a stopped engine reads
 * nothing */
int rsdkdrv_input_was_read(void) { return RenderDevice::isRunning ? g.read : 0; }

uint64_t rsdkdrv_frames(void) { return g.frames; }

} // extern "C"
