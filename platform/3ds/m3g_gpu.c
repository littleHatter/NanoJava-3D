#define Thread LibctruThread
#include <3ds.h>
#include <citro3d.h>
#undef Thread
#include <string.h>
#include <math.h>
#include "../../src/vm/vm.h"
#include "../../src/pal/pal.h"

#include "game_config.h"

enum { MAX_GPU_EDGE = 512 };
#define CAPACITY 12288
#define MAX_TEXTURES 128
#define TEXTURE_BUDGET (8u * 1024u * 1024u)
#define MASCOT_CLASS "com/mascotcapsule/micro3d/v3/Graphics3D"
#define GPU_CLASS "javax/microedition/m3g/Graphics3D"

typedef struct { float xyzw[4], uv[2], rgba[4]; } Vertex;
typedef struct { int id; C3D_Tex tex; } Texture;

extern const u32 m3g_shader_start[], m3g_shader_end[];
static DVLB_s *shader;
static shaderProgram_s program;
static C3D_RenderTarget *target;
static Vertex *vertices;
static u32 *readback;
static Texture textures[MAX_TEXTURES];
static unsigned texture_count, texture_bytes, used, calls;
static int canvas_width, canvas_height, target_width, target_height;
static bool init_attempted, oversized_reported;
static unsigned binds, gpu_passes, triangles, fallbacks, software_draws, presents;
static u64 submit_ticks, readback_ticks;
static u64 mascot_submit_ticks, mascot_read_ticks;
static unsigned mascot_triangles, mascot_transfers;
static C3D_Tex *mascot_texture;
static unsigned mascot_first;
static int mascot_clip[4];
enum { INTERVAL_CAP = 4096 };
static unsigned interval_bins[INTERVAL_CAP + 1], interval_count;
static int64_t interval_worst, post_gpu_release_ms;
static int64_t opened_ms, first_pass_ms, first_present_ms, last_present_ms;
static unsigned approx_draws, skipped_draws;
static bool initialized, have_program, running, rendered, reset_depth;
static Field *triangle_vertices, *triangle_uv, *triangle_colors, *triangle_invw;

static void finish_batch(void)
{
    if (running) {
        C3D_FrameEnd(GX_CMDLIST_FLUSH);
        running = false;
    }
}

static unsigned tile_index(unsigned x, unsigned y, unsigned width)
{
    return (y & ~7u) * width + (x & ~7u) * 8 +
        (x & 1u) + ((x & 2u) << 1) + ((x & 4u) << 2) +
        ((y & 1u) << 1) + ((y & 2u) << 2) + ((y & 4u) << 3);
}

static C3D_Tex *get_texture(int id, int w, int h, const u32 *pixels, const u8 *indices, bool key)
{
    for (unsigned i = 0; i < texture_count; ++i)
        if (textures[i].id == id)
            return &textures[i].tex;
    if (w < 8 || h < 8 || w > 1024 || h > 1024 ||
        (w & (w-1)) || (h & (h-1)) || texture_count == MAX_TEXTURES ||
        (unsigned)(w*h*4) > TEXTURE_BUDGET - texture_bytes)
        return NULL;
    Texture *entry = &textures[texture_count];
    if (!C3D_TexInit(&entry->tex, w, h, GPU_RGBA8))
        return NULL;
    entry->id = id;
    for (unsigned y = 0; y < (unsigned)h; ++y) {
        for (unsigned x = 0; x < (unsigned)w; ++x) {
            unsigned offset = y*w+x;
            unsigned index = indices ? indices[offset] : 0;
            u32 argb = indices ? (key && !index ? 0 : (pixels[index] | 0xff000000u))
                               : pixels[offset];
            ((u32 *)entry->tex.data)[tile_index(x, h-1-y, w)] = (argb << 8) | (argb >> 24);
        }
    }
    C3D_TexFlush(&entry->tex);
    texture_count++;
    texture_bytes += w*h*4;
    return &entry->tex;
}

static bool begin_batch(void)
{
    if (!C3D_FrameBegin(0))
        return false;
    running = true;
    C3D_FrameDrawOn(target);
    if (!rendered) {
        C3D_RenderTargetClear(target, reset_depth ? C3D_CLEAR_ALL : C3D_CLEAR_COLOR, 0, 0);
        reset_depth = false;
    }
    used = calls = 0;
    return true;
}

static void initialize_gpu(int width, int height);

static int Gpu_begin(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    ret->i = 0;
    int width = args[0].i, height = args[1].i;
    if (!game_config_gpu_enabled())
        return NATIVE_OK;
    if (width <= 0 || height <= 0 || width > MAX_GPU_EDGE || height > MAX_GPU_EDGE) {
        if (!oversized_reported) {
            nj_log("M3G canvas %dx%d outside GPU limits, using software", width, height);
            oversized_reported = true;
        }
        return NATIVE_OK;
    }
    if (!init_attempted)
        initialize_gpu(width, height);
    ret->i = target && have_program && vertices && readback &&
             width > 0 && width <= target_width &&
             height > 0 && height <= target_height && !rendered && !running;
    if (ret->i) {
        reset_depth = true;
        canvas_width = args[0].i;
        canvas_height = args[1].i;
        if (binds++ == 0)
            nj_log("M3G GPU canvas: %dx%d", canvas_width, canvas_height);
        ret->i = 3;
    }
    return NATIVE_OK;
}

static int Gpu_draw(Thread *t, Slot *args, Slot *ret)
{
    (void)t;
    u64 start = svcGetSystemTick();
    Object *list = args[0].ref, *pixels = args[2].ref;
    int ntri = args[1].i, w = args[4].i, h = args[5].i, flags = args[6].i;
    ret->i = false;
    if (!list || ntri <= 0 || ntri > CAPACITY / 3 || ARRAY_LEN(list) < ntri)
        goto fallback;
    if (args[7].i >= args[9].i || args[8].i >= args[10].i) {
        ret->i = true;
        return NATIVE_OK;
    }
    Object *const *tris = ARRAY_DATA(list, Object *);
    if (!triangle_vertices) {
        if (!tris[0]) goto fallback;
        Class *cls = tris[0]->cls;
        triangle_vertices = class_find_field(cls, "v", "[F");
        triangle_uv = class_find_field(cls, "t", "[[F");
        triangle_colors = class_find_field(cls, "colors", "[I");
        triangle_invw = class_find_field(cls, "invW", "[F");
    }
    if (!triangle_vertices || !triangle_uv || !triangle_colors || !triangle_invw)
        goto fallback;

    C3D_Tex *texture = NULL;
    if (pixels) {
        if (w < 8 || h < 8 || w > 1024 || h > 1024 || ARRAY_LEN(pixels) < w*h)
            goto fallback;
        texture = get_texture(args[3].i, w, h, ARRAY_DATA(pixels, u32), NULL, false);
        if (!texture)
            goto fallback;
    }
    int count = ntri * 3;
    if (used + count > CAPACITY || calls >= 96)
        finish_batch();
    if (!running && !begin_batch())
        goto fallback;

    float tex_scale_s = texture ? 1.0f / w : 0;
    float tex_scale_t = texture ? 1.0f / h : 0;
    float ox = args[12].i, oy = args[13].i;
    float depth_units = args[15].f, depth_factor = args[16].f;
    bool perspective = flags & 256;
    for (int i = 0; i < ntri; ++i) {
        Object *tri = tris[i];
        const float *v = ARRAY_DATA(GET_REF(tri, triangle_vertices), float);
        const float *iw = ARRAY_DATA(GET_REF(tri, triangle_invw), float);
        const u32 *colors = ARRAY_DATA(GET_REF(tri, triangle_colors), u32);
        const float *uv = NULL;
        if (texture) {
            Object *units = GET_REF(tri, triangle_uv);
            if (units && ARRAY_LEN(units)) {
                Object *unit = ARRAY_DATA(units, Object *)[0];
                if (unit) uv = ARRAY_DATA(unit, float);
            }
        }
        float depth_bias = depth_units * 1.0e-7f;
        if (depth_factor != 0) {
            float bx = v[4]-v[0], by = v[5]-v[1], bz = v[6]-v[2];
            float cx = v[8]-v[0], cy = v[9]-v[1], cz = v[10]-v[2];
            float area = bx*cy-cx*by;
            if (fabsf(area) > 1e-6f)
                depth_bias += depth_factor * fmaxf(fabsf((bz*cy-cz*by)/area),
                                                   fabsf((bx*cz-cx*bz)/area));
        }
        for (int j = 0; j < 3; ++j) {
            const float *pos = v + 4*j;
            float clip_w = perspective && iw[j] > 1.e-9f ? 1.0f / iw[j] : 1.0f;
            float depth = (pos[2] + depth_bias) * (1.0f/32200.0f);
            if (depth < 0.0f) depth = 0.0f;
            if (depth > 1.0f) depth = 1.0f;
            u32 color = flags & 512 ? colors[j] : (u32)args[14].i;
            vertices[used+i*3+j] = (Vertex){
                {((pos[0]+ox)*(2.0f/target_width)-1.0f)*clip_w,
                 (1.0f-(pos[1]+oy)*(2.0f/target_height))*clip_w, (depth-1.0f)*clip_w, clip_w},
                {uv ? uv[j*2]*clip_w*tex_scale_s : 0,
                 uv ? uv[j*2+1]*clip_w*tex_scale_t : 0},
                {((color>>16)&255)*(1.f/255), ((color>>8)&255)*(1.f/255),
                 (color&255)*(1.f/255), flags & 16 ? (color>>24)*(1.f/255) : 1.0f}
            };
        }
    }
    GSPGPU_FlushDataCache(vertices + used, count * sizeof(Vertex));
    C3D_SetScissor(GPU_SCISSOR_NORMAL, args[7].i, target_height - args[10].i,
                   args[9].i, target_height - args[8].i);
    C3D_DepthTest(flags & 1, GPU_GEQUAL,
                  ((flags & 8) ? GPU_WRITE_COLOR : 0) | ((flags & 2) ? GPU_WRITE_DEPTH : 0));
    C3D_AlphaTest(args[11].i > 0, GPU_GEQUAL, args[11].i);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD,
                   flags & 16 ? GPU_SRC_ALPHA : GPU_ONE,
                   flags & 16 ? GPU_ONE_MINUS_SRC_ALPHA : GPU_ZERO,
                   GPU_ONE, flags & 16 ? GPU_ONE_MINUS_SRC_ALPHA : GPU_ZERO);
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    if (texture) {
        C3D_TexSetFilter(texture, flags & 32 ? GPU_LINEAR : GPU_NEAREST,
                        flags & 32 ? GPU_LINEAR : GPU_NEAREST);
        C3D_TexSetWrap(texture, flags & 64 ? GPU_REPEAT : GPU_CLAMP_TO_EDGE,
                      flags & 128 ? GPU_REPEAT : GPU_CLAMP_TO_EDGE);
        C3D_TexBind(0, texture);
        C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
        C3D_TexEnvFunc(env, C3D_Both, flags & 4 ? GPU_REPLACE : GPU_MODULATE);
    } else {
        C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, 0, 0);
        C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    }
    /* REPLACE RGB is opaque for the MIDP target. Keep incoming alpha
       for threshold-tested draws so cutout fragments can still be rejected. */
    C3D_TexEnv *coverage = C3D_GetTexEnv(1);
    C3D_TexEnvInit(coverage);
    if (!(flags & 16) && args[11].i == 0) {
        C3D_TexEnvSrc(coverage, C3D_Alpha, GPU_CONSTANT, 0, 0);
        C3D_TexEnvFunc(coverage, C3D_Alpha, GPU_REPLACE);
        C3D_TexEnvColor(coverage, 0xffffffffu);
    }
    C3D_DrawArrays(GPU_TRIANGLES, used, count);
    used += count;
    calls++;
    triangles += count / 3;
    if (flags & 1024) approx_draws++;
    rendered = true;
    ret->i = true;
    submit_ticks += svcGetSystemTick() - start;
    return NATIVE_OK;

fallback:
    fallbacks++;
    return NATIVE_OK;
}

/* Source-over batches accumulate premultiplied RGBA on a transparent target. */
static u32 composite_readback(u32 rgba, u32 background)
{
    unsigned alpha = rgba & 255;
    if (!alpha) return background;
    if (alpha == 255) return (rgba >> 8) | 0xff000000u;
    unsigned inv = 255 - alpha;
    unsigned r = (rgba >> 24) + (((background >> 16) & 255) * inv + 127) / 255;
    unsigned g = ((rgba >> 16) & 255) + (((background >> 8) & 255) * inv + 127) / 255;
    unsigned b = ((rgba >> 8) & 255) + ((background & 255) * inv + 127) / 255;
    return 0xff000000u | ((r > 255 ? 255 : r) << 16) |
           ((g > 255 ? 255 : g) << 8) | (b > 255 ? 255 : b);
}

static void composite_batch(Object *out)
{
    finish_batch();
    u32 dims = GX_BUFFER_DIM(target_width, target_height);
    C3D_SyncDisplayTransfer(target->frameBuf.colorBuf, dims, readback, dims,
      GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
    GSPGPU_InvalidateDataCache(readback, target_width * target_height * sizeof(u32));
    if (out && ARRAY_LEN(out) >= canvas_width * canvas_height) {
        u32 *argb = ARRAY_DATA(out, u32);
        for (int y = 0; y < canvas_height; ++y) {
            for (int x = 0; x < canvas_width; ++x) {
                u32 rgba = readback[y*target_width+x];
                if (rgba & 255)
                    argb[y * canvas_width + x] = composite_readback(rgba, argb[y * canvas_width + x]);
            }
        }
    }
    rendered = false;
}

static int Gpu_flush(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    if (args[1].i) reset_depth = true;
    if (args[2].i) software_draws++;
    if (!rendered)
        return NATIVE_OK;
    u64 start = svcGetSystemTick();
    composite_batch(args[0].ref);
    gpu_passes++;
    readback_ticks += svcGetSystemTick() - start;
    if (gpu_passes == 1) {
        first_pass_ms = pal_time_ms();
        nj_log("M3G first GPU pass after %lld ms", (long long)(first_pass_ms - opened_ms));
    }
    if (gpu_passes == 1 || gpu_passes % 15 == 0)
        nj_log("M3G GPU passes=%u triangles=%u submit_ms=%lld readback_ms=%lld software_draws=%u native_fallbacks=%u omitted=%u since_first_ms=%lld",
               gpu_passes, triangles, (long long)(submit_ticks / CPU_TICKS_PER_MSEC),
               (long long)(readback_ticks / CPU_TICKS_PER_MSEC), software_draws, fallbacks, skipped_draws,
               (long long)(pal_time_ms() - first_pass_ms));
    return NATIVE_OK;
}

static int Gpu_presented(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)args; (void)ret;
    int64_t now = pal_time_ms();
    if (gpu_passes) {
        if (post_gpu_release_ms) {
            int64_t elapsed = now - post_gpu_release_ms;
            if (elapsed >= 0) {
                unsigned bin = elapsed < INTERVAL_CAP ? (unsigned)elapsed : INTERVAL_CAP;
                interval_bins[bin]++;
                interval_count++;
                if (elapsed > interval_worst) interval_worst = elapsed;
            }
        }
        post_gpu_release_ms = now;
    }
    presents++;
    if (presents == 1) {
        first_present_ms = now;
        nj_log("M3G first target release after %lld ms", (long long)(now - opened_ms));
    }
    if (presents % 15 == 0)
        nj_log("M3G target releases=%u average_ms=%lld latest_ms=%lld",
               presents, (long long)((now - first_present_ms) / (presents-1)),
               (long long)(now - last_present_ms));
    last_present_ms = now;
    return NATIVE_OK;
}

int m3g_fallback_reason;
static unsigned fallback_counts[9];

static int Gpu_fallback(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)ret;
    int reason = args[0].i;
    if (reason >= 0 && reason < 9) {
        m3g_fallback_reason = reason;
        ++fallback_counts[reason];
    }
    return NATIVE_OK;
}

static int Gpu_skip_blend(Thread *t, Slot *args, Slot *ret)
{
    (void)t; (void)args; (void)ret;
    skipped_draws++;
    return NATIVE_OK;
}

static int Mascot_begin(Thread *t, Slot *args, Slot *ret)
{
    int width = args[0].i, height = args[1].i;
    ret->i = 0;
    if (!game_config_gpu_enabled() || width <= 0 || height <= 0 ||
        width > MAX_GPU_EDGE || height > MAX_GPU_EDGE || rendered || running)
        return NATIVE_OK;
    if (!init_attempted)
        initialize_gpu(width, height);
    if (!target || !have_program || !vertices || !readback ||
        width > target_width || height > target_height)
        return NATIVE_OK;
    canvas_width = width;
    canvas_height = height;
    ret->i = 1;
    return NATIVE_OK;
}

/* Consecutive triangles with identical texture and clip share one draw call.
 * The sorted order also holds across state changes and software barriers. */
static void mascot_draw_pending(void)
{
    if (!mascot_texture)
        return;
    GSPGPU_FlushDataCache(vertices + mascot_first, (used - mascot_first) * sizeof(Vertex));
    C3D_SetScissor(GPU_SCISSOR_NORMAL, mascot_clip[0], target_height - mascot_clip[3],
                   mascot_clip[2], target_height - mascot_clip[1]);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaTest(true, GPU_GEQUAL, 128);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    C3D_TexSetFilter(mascot_texture, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(mascot_texture, GPU_REPEAT, GPU_REPEAT);
    C3D_TexBind(0, mascot_texture);
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, 0, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    C3D_TexEnvInit(C3D_GetTexEnv(1));
    C3D_DrawArrays(GPU_TRIANGLES, mascot_first, used - mascot_first);
    mascot_texture = NULL;
    calls++;
}

static int Mascot_triangle(Thread *t, Slot *args, Slot *ret)
{
    u64 start = svcGetSystemTick();
    Object *indices = args[0].ref, *palette = args[1].ref;
    int id = args[2].i, w = args[3].i, h = args[4].i, shade = args[5].i;
    bool key = args[6].i;
    int clip[] = {args[19].i, args[20].i, args[21].i, args[22].i};
    ret->i = false;
    if (!indices || !palette || w < 8 || h < 8 || w > 1024 || h > 1024 ||
        id <= 0 || id > 0xffffff || shade < 0 || shade > 31*256 ||
        ARRAY_LEN(indices) < w*h || ARRAY_LEN(palette) < shade+256)
        return NATIVE_OK;
    for (int j = 0; j < 3; ++j) {
        int u = args[13+j*2].i, v = args[14+j*2].i;
        if (u < 0 || u > w*4096 || v < 0 || v > h*4096)
            return NATIVE_OK;
    }
    if (clip[0] >= clip[2] || clip[1] >= clip[3]) {
        ret->i = true;
        return NATIVE_OK;
    }
    int cache_id = -(id*64 + shade/128 + key);
    C3D_Tex *texture = get_texture(cache_id, w, h, ARRAY_DATA(palette, u32) + shade,
                                   ARRAY_DATA(indices, u8), key);
    if (!texture)
        return NATIVE_OK;
    if (mascot_texture != texture || memcmp(clip, mascot_clip, sizeof clip) ||
        used + 3 > CAPACITY)
        mascot_draw_pending();
    if (used + 3 > CAPACITY || calls >= 96)
        finish_batch();
    if (!running && !begin_batch())
        return NATIVE_OK;
    if (!mascot_texture) {
        mascot_texture = texture;
        mascot_first = used;
        memcpy(mascot_clip, clip, sizeof clip);
    }
    for (int j = 0; j < 3; ++j) {
        float x = args[7+j*2].i, y = args[8+j*2].i;
        vertices[used++] = (Vertex){
            {x * (2.0f / target_width) - 1.0f,
             1.0f - y * (2.0f / target_height), -0.5f, 1.0f},
            {args[13+j*2].i * (1.0f / (4096*w)),
             args[14+j*2].i * (1.0f / (4096*h))},
            {1,1,1,1}
        };
    }
    rendered = true;
    mascot_triangles++;
    mascot_submit_ticks += svcGetSystemTick() - start;
    ret->i = true;
    return NATIVE_OK;
}

static int Mascot_flush(Thread *t, Slot *args, Slot *ret)
{
    if (rendered) {
        u64 start = svcGetSystemTick();
        mascot_draw_pending();
        composite_batch(args[0].ref);
        mascot_read_ticks += svcGetSystemTick() - start;
        if (++mascot_transfers == 1 || mascot_transfers % 600 == 0)
            nj_log("Mascot GPU triangles=%u transfers=%u submit_ms=%lld transfer_ms=%lld",
                   mascot_triangles, mascot_transfers,
                   (long long)(mascot_submit_ticks / CPU_TICKS_PER_MSEC),
                   (long long)(mascot_read_ticks / CPU_TICKS_PER_MSEC));
    }
    return NATIVE_OK;
}

static const NativeEntry natives[] = {
    {MASCOT_CLASS, "gpuBegin", "(II)I", Mascot_begin},
    {MASCOT_CLASS, "gpuTriangle", NULL, Mascot_triangle},
    {MASCOT_CLASS, "gpuFlush", "([I)V", Mascot_flush},
    {GPU_CLASS, "gpuBegin", "(II)I", Gpu_begin},
    {GPU_CLASS, "gpuDraw", NULL, Gpu_draw},
    {GPU_CLASS, "gpuFlush", "([IZZ)V", Gpu_flush},
    {GPU_CLASS, "gpuPresented", "()V", Gpu_presented},
    {GPU_CLASS, "gpuFallback", "(I)V", Gpu_fallback},
    {GPU_CLASS, "gpuSkipBlend", "()V", Gpu_skip_blend},
    {NULL, NULL, NULL, NULL}
};

void m3g_gpu_open(void)
{
    triangle_vertices = triangle_uv = triangle_colors = triangle_invw = NULL;
    native_register(natives);
    init_attempted = oversized_reported = false;
    approx_draws = skipped_draws = 0;
    memset(interval_bins, 0, sizeof interval_bins);
    interval_count = 0;
    interval_worst = post_gpu_release_ms = 0;
    memset(fallback_counts, 0, sizeof fallback_counts);
    m3g_fallback_reason = 0;
    opened_ms = pal_time_ms();
    first_pass_ms = 0;
    submit_ticks = readback_ticks = mascot_submit_ticks = mascot_read_ticks = 0;
    mascot_triangles = mascot_transfers = 0;
    mascot_texture = NULL;
    binds = gpu_passes = triangles = fallbacks = software_draws = presents = 0;
    nj_log("M3G mode: %s", game_config_gpu_enabled() ? "GPU requested" : "software");
}

static int padded_edge(int size)
{
    int edge = 64;
    while (edge < size)
        edge *= 2;
    return edge;
}

static void initialize_gpu(int width, int height)
{
    init_attempted = true;
    int screen_width, screen_height;
    pal_screen_size(&screen_width, &screen_height);
    if (screen_width > width && screen_width <= MAX_GPU_EDGE)
        width = screen_width;
    if (screen_height > height && screen_height <= MAX_GPU_EDGE)
        height = screen_height;
    target_width = padded_edge(width);
    target_height = padded_edge(height);
    initialized = C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    if (!initialized)
        goto failed;
    target = C3D_RenderTargetCreate(target_width, target_height, GPU_RB_RGBA8, GPU_RB_DEPTH24);
    vertices = linearAlloc(CAPACITY * sizeof(Vertex));
    readback = linearAlloc(target_width * target_height * sizeof(u32));
    shader = DVLB_ParseFile((u32 *)m3g_shader_start, (m3g_shader_end - m3g_shader_start) * sizeof(u32));
    if (!target || !vertices || !readback || !shader || R_FAILED(shaderProgramInit(&program)))
        goto failed;
    have_program = true;
    if (R_FAILED(shaderProgramSetVsh(&program, &shader->DVLE[0]))) {
        shaderProgramFree(&program);
        have_program = false;
        goto failed;
    }
    C3D_BindProgram(&program);
    C3D_AttrInfo *attrs = C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs, 0, GPU_FLOAT, 4);
    AttrInfo_AddLoader(attrs, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(attrs, 2, GPU_FLOAT, 4);
    C3D_BufInfo *info = C3D_GetBufInfo();
    BufInfo_Init(info);
    BufInfo_Add(info, vertices, sizeof(Vertex), 3, 0x210);
    C3D_CullFace(GPU_CULL_NONE);
    nj_log("M3G GPU target %dx%d (omit unsupported blends)", target_width, target_height);
    return;
failed:
    nj_log("M3G mode: GPU initialization failed, software selected");
}

static unsigned interval_percentile(unsigned rank)
{
    unsigned total = 0;
    for (unsigned i = 0; i <= INTERVAL_CAP; ++i) {
        total += interval_bins[i];
        if (total >= rank) return i;
    }
    return INTERVAL_CAP;
}

void m3g_gpu_close(void)
{
    nj_log("M3G total target releases=%u", presents);
    if (interval_count)
        nj_log("M3G post-GPU release intervals: n=%u median_ms=%u p95_ms=%u worst_ms=%lld capped_quantiles=%u",
               interval_count, interval_percentile((interval_count + 1) / 2),
               interval_percentile(interval_count - interval_count / 20),
               (long long)interval_worst, INTERVAL_CAP);
    nj_log("M3G approximated blend draws=%u omitted=%u", approx_draws, skipped_draws);
    nj_log("M3G fallback draws: target %u sprite %u stages %u size %u mutable %u dimensions %u blend %u groupAlpha %u native %u",
           fallback_counts[0], fallback_counts[1], fallback_counts[2],
           fallback_counts[3], fallback_counts[4], fallback_counts[5],
           fallback_counts[6], fallback_counts[7], fallback_counts[8]);
    if (!initialized)
        return;
    if (mascot_triangles)
        nj_log("Mascot GPU final triangles=%u transfers=%u submit_ms=%lld transfer_ms=%lld",
               mascot_triangles, mascot_transfers,
               (long long)(mascot_submit_ticks / CPU_TICKS_PER_MSEC),
               (long long)(mascot_read_ticks / CPU_TICKS_PER_MSEC));
    finish_batch();
    C3D_Fini();
    /* Fini owns render target deletion and waits for pending commands. */
    for (unsigned i = 0; i < texture_count; ++i)
        C3D_TexDelete(&textures[i].tex);
    if (have_program) shaderProgramFree(&program);
    if (shader) DVLB_Free(shader);
    if (vertices) linearFree(vertices);
    if (readback) linearFree(readback);
    nj_log("M3G GPU final binds=%u passes=%u triangles=%u submit_ms=%lld readback_ms=%lld software_draws=%u native_fallbacks=%u",
           binds, gpu_passes, triangles, (long long)(submit_ticks / CPU_TICKS_PER_MSEC),
               (long long)(readback_ticks / CPU_TICKS_PER_MSEC), software_draws, fallbacks);
    shader = NULL;
    vertices = NULL;
    readback = NULL;
    target = NULL;
    texture_count = texture_bytes = used = calls = 0;
    initialized = have_program = running = rendered = false;
}
