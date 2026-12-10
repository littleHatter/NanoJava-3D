#include <3ds/gfx.h>
#include <3ds/os.h>
#include <3ds/result.h>
#include <3ds/services/apt.h>
#include <3ds/services/hid.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "probe.h"
#include "game_config.h"
#include "keypad.h"
#include "launcher_view.h"
#include "soundfont.h"
#include "../../src/pal/pal.h"
#include "../../src/vm/vm.h"

#define APP_DIR "sdmc:/3ds/NanoJavaM3G"
enum { TOP_W = 400, TOP_H = 240 };

static FILE *log_file;
static uint64_t start_tick;
static const char *rms_directory;
static bool app_closing, exit_sent, dragon_crystal, native_size, top_dimmed;
static int pan_y;
static uint16_t *pending_frame;
static CanvasSize canvas;
static bool frame_pending, first_frame, input_initialized, new_model, bypass_soundfont;
static uint32_t pressed, released, previous, ignored;
static int64_t present_at, first_frame_ms, display_wait_ms;
static unsigned submitted_frames, presented_frames;

void platform_init(void)
{
    start_tick = svcGetSystemTick();
    gfxInitDefault();
    gfxSetDoubleBuffering(GFX_TOP, true);
    gfxSetDoubleBuffering(GFX_BOTTOM, false);
    mkdir(APP_DIR, 0777);
    mkdir(NANOJAVA_GAMES, 0777);
    mkdir(NANOJAVA_CONFIG, 0777);
    log_file = fopen(APP_DIR "/probe.log", "w");
    nj_log("3DS backend ready");
    nj_log("Upper-screen refreshes batched");
    hidScanInput();
    bypass_soundfont = (hidKeysHeld() & KEY_Y) != 0;
    if (R_SUCCEEDED(APT_CheckNew3DS(&new_model)) && new_model) {
        bool fast_cpu = !(hidKeysHeld() & KEY_R);
        osSetSpeedupEnable(fast_cpu);
        nj_log("New 3DS CPU speedup requested: %s", fast_cpu ? "on" : "off (R held)");
    }
}

unsigned platform_game_heap(void)
{
    return (new_model ? 16u : 12u) << 20;
}

bool platform_set_profile(bool dc, CanvasSize requested)
{
    dragon_crystal = dc;
    canvas = requested;
    native_size = dc && canvas.width == 240 && canvas.height == 320;
    pan_y = native_size ? (canvas.height - TOP_H) / 2 : 0;
    top_dimmed = false;
    pending_frame = malloc((size_t)canvas.width * canvas.height * sizeof(*pending_frame));
    if (!pending_frame) {
        nj_log("Could not allocate video staging buffer");
        return false;
    }
    exit_sent = frame_pending = input_initialized = false;
    first_frame = true;
    pressed = released = previous = ignored = 0;
    hidScanInput();
    ignored = hidKeysHeld();
    input_initialized = true;
    platform_audio_init(bypass_soundfont);
    keypad_reset();
    keypad_draw_if_needed(!native_size, pal_time_ms());
    nj_log("Profile: %s, canvas %dx%d", dc ? "Dragon Crystal" : "Generic",
           canvas.width, canvas.height);
    return true;
}

void platform_prepare_rms(const char *directory)
{
    struct stat info;
    if (mkdir(directory, 0777) == 0 ||
        (errno == EEXIST && stat(directory, &info) == 0 && S_ISDIR(info.st_mode)))
        rms_directory = directory;
    nj_log("RMS storage: %s", rms_directory ? rms_directory : "unavailable");
}

bool platform_running(void)
{
    if (!app_closing && !aptMainLoop())
        app_closing = true;
    return !app_closing;
}

void platform_end_game(void)
{
    platform_audio_shutdown();
    if (submitted_frames)
        nj_log("Video totals: %u submitted, %u presented, %lld ms since first submission, %lld ms waiting for VBlank",
               submitted_frames, presented_frames,
               (long long)(pal_time_ms() - first_frame_ms), (long long)display_wait_ms);
    free(pending_frame);
    pending_frame = NULL;
    rms_directory = NULL;
    frame_pending = false;
    submitted_frames = presented_frames = 0;
    display_wait_ms = 0;
}

void platform_shutdown(void)
{
    platform_end_game();
    nj_log("Closing 3DS backend");
    if (log_file)
        fclose(log_file);
    gfxExit();
}

int64_t pal_time_ms(void)
{
    uint64_t elapsed = svcGetSystemTick() - start_tick;
    return (int64_t)(elapsed * 1000 / SYSCLOCK_ARM11);
}

int64_t pal_epoch_ms(void)
{
    return (int64_t)osGetTime() - INT64_C(2208988800000);
}

void pal_wait(int64_t deadline)
{
    if (frame_pending && (deadline < 0 || present_at < deadline))
        deadline = present_at;
    int64_t delay = deadline < 0 ? 8 : deadline - pal_time_ms();
    if (delay > 0)
        svcSleepThread((delay < 8 ? delay : 8) * INT64_C(1000000));
}

void pal_console_write(const char *s, int len)
{
    if (log_file) {
        fwrite(s, 1, (size_t)len, log_file);
        fflush(log_file);
    }
}

const char *pal_data_dir(void)
{
    return rms_directory;
}

void pal_screen_size(int *w, int *h)
{
    *w = canvas.width;
    *h = canvas.height;
}

void pal_present(const uint16_t *pixels, int w, int h)
{
    int expected_w, expected_h;
    pal_screen_size(&expected_w, &expected_h);
    if (w != expected_w || h != expected_h || app_closing)
        return;
    /* Each submission is the complete MIDP canvas, even after a clipped blit.
     * Let nearby submissions replace it before scanning out the result. */
    if (submitted_frames++ == 0)
        first_frame_ms = pal_time_ms();
    memcpy(pending_frame, pixels, (size_t)w * h * sizeof(*pending_frame));
    if (!frame_pending) {
        present_at = pal_time_ms() + 8;
        frame_pending = true;
    }
}

void platform_present_pending(void)
{
    if (!frame_pending || app_closing || pal_time_ms() < present_at)
        return;
    frame_pending = false;
    /* libctru stores the top screen in columns, with the bottom pixel first. */
    uint8_t *fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    memset(fb, 0, TOP_W * TOP_H * 3);
    const int source_width = native_size && canvas.width > TOP_W ? TOP_W : canvas.width;
    const int source_height = native_size && canvas.height > TOP_H ? TOP_H : canvas.height;
    int width = source_width, height = source_height;
    if (!native_size) {
        if (width * TOP_H > height * TOP_W) {
            height = height * TOP_W / width;
            width = TOP_W;
        } else {
            width = width * TOP_H / height;
            height = TOP_H;
        }
    }
    if (width < 1) width = 1;
    if (height < 1) height = 1;
    const int left = (TOP_W - width) / 2, top = (TOP_H - height) / 2;
    const int source_top = native_size ? pan_y : 0;
    const int source_left = (canvas.width - source_width) / 2;
    for (int x = 0; x < width; ++x) {
        const int src_x = source_left + x * source_width / width;
        uint8_t *dst = fb + ((left + x) * TOP_H + TOP_H - 1 - top) * 3;
        for (int y = 0; y < height; ++y) {
            int src_y = source_top + y * source_height / height;
            uint16_t color = pending_frame[src_y * canvas.width + src_x];
            if (top_dimmed)
                color = (color & 0x7bde) >> 1;
            unsigned red = color & 31;
            unsigned green = (color >> 5) & 31;
            unsigned blue = (color >> 10) & 31;
            dst[-3 * y + 0] = (blue << 3) | (blue >> 2);
            dst[-3 * y + 1] = (green << 3) | (green >> 2);
            dst[-3 * y + 2] = (red << 3) | (red >> 2);
        }
    }
    GSPGPU_FlushDataCache(fb, TOP_W * TOP_H * 3);
    gfxScreenSwapBuffers(GFX_TOP, false);
    /* Wait for scanout to latch the queued flip before writing the old front buffer. */
    int64_t wait_start = pal_time_ms();
    gspWaitForVBlank();
    display_wait_ms += pal_time_ms() - wait_start;
    ++presented_frames;
    if (first_frame) {
        first_frame = false;
        nj_log("First VM frame presented");
    }
}

void pal_soft_labels(const char *left, const char *right)
{
    (void)left;
    (void)right;
}

static const int virtual_keys[] = {
    -1, -2, -3, -4, -5, -6, -7, -8, '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '*', '#',
};

bool pal_poll_event(NjEvent *event)
{
    const size_t count = sizeof virtual_keys / sizeof *virtual_keys;
    if (exit_sent)
        return false;
    if (!(pressed | released)) {
        if (!platform_running()) {
            exit_sent = true;
            nj_log("System exit requested");
            *event = (NjEvent){EV_QUIT, 0, 0};
            return true;
        }
        hidScanInput();
        int64_t now = pal_time_ms();
        touchPosition touch = {0};
        bool touching = (hidKeysHeld() & KEY_TOUCH) != 0;
        if (touching)
            hidTouchRead(&touch);
        int command = keypad_update(touching, (hidKeysDown() & KEY_TOUCH) != 0,
                                    touch.px, touch.py, now);
        if (command == PAD_EXIT) {
            exit_sent = true;
            nj_log("Touch hold exit requested");
            *event = (NjEvent){EV_QUIT, 0, 0};
            return true;
        }
        if (command == PAD_CONFIG) {
            uint64_t pause_start = svcGetSystemTick();
            platform_audio_pause(true);
            top_dimmed = true;
            if (submitted_frames) {
                frame_pending = true;
                present_at = 0;
                platform_present_pending();
            }
            game_config_menu();
            start_tick += svcGetSystemTick() - pause_start;
            platform_audio_pause(false);
            top_dimmed = false;
            frame_pending = submitted_frames != 0;
            present_at = 0;
            keypad_resume();
            hidScanInput();
            ignored |= hidKeysHeld();
        } else if (command == PAD_SCALE || command == PAD_PAN_UP || command == PAD_PAN_DOWN) {
            int limit = canvas.height > TOP_H ? canvas.height - TOP_H : 0;
            if (command == PAD_SCALE) {
                native_size = !native_size;
            } else {
                pan_y += command == PAD_PAN_UP ? -24 : 24;
                if (pan_y < 0) pan_y = 0;
                if (pan_y > limit) pan_y = limit;
            }
            frame_pending = submitted_frames != 0;
            present_at = 0;
        }
        keypad_draw_if_needed(!native_size, pal_time_ms());
        /* Buttons held before the first VM scan are launch controls. */
        const uint32_t held = hidKeysHeld();
        if (!input_initialized)
            ignored = held & ~hidKeysDown();
        ignored &= held;
        uint32_t logical = 0;
        for (unsigned button = 0; button < GAME_KEY_COUNT; ++button) {
            if (!((held & ~ignored) & game_key_masks[button]))
                continue;
            int code = game_config_key(button);
            for (size_t i = 0; i < count; ++i)
                if (code == virtual_keys[i])
                    logical |= 1u << i;
        }
        int touch_key = keypad_phone_key();
        for (size_t i = 0; i < count; ++i)
            if (touch_key == virtual_keys[i])
                logical |= 1u << i;
        pressed = logical & ~previous;
        released = previous & ~logical;
        previous = logical;
        input_initialized = true;
    }
    for (size_t i = 0; i < count; ++i) {
        uint32_t mask = 1u << i;
        if (pressed & mask) {
            pressed &= ~mask;
            *event = (NjEvent){EV_KEY_DOWN, virtual_keys[i], 0};
            return true;
        }
        if (released & mask) {
            released &= ~mask;
            *event = (NjEvent){EV_KEY_UP, virtual_keys[i], 0};
            return true;
        }
    }
    return false;
}

void pal_fatal(const char *message)
{
    nj_log("Fatal: %s", message);
    ui_bottom_begin(0x111927);
    ui_label("NanoJava 3D", 10, 12, 300, 2, 0xffffff, false);
    ui_label("Fatal error", 10, 56, 300, 1, 0xffffff, false);
    ui_label(message, 10, 80, 300, 0, 0xc5d1e2, false);
    ui_label("Press B to close. See probe.log.", 10, 208, 300, 0, 0xc5d1e2, false);
    ui_bottom_end();
    while (platform_running()) {
        hidScanInput();
        if (hidKeysDown() & KEY_B)
            break;
        gspWaitForVBlank();
    }
    platform_shutdown();
    exit(1);
}
