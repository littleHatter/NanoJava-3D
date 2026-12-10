#include <stdio.h>

#include "probe.h"
#include "../../src/vm/vm.h"
#include "../../src/midp/midp.h"
#include "../../src/util/zip.h"

extern const unsigned char classlib_start[], classlib_end[];

static void poll_session(void)
{
    midp_poll();
    if (!vm.exit_requested)
        platform_present_pending();
}

int run_midlet(const char *jar_path)
{
    const VMOptions options = {
        .heap_size = platform_game_heap(),
        .stack_slots = 16384,
        .max_frames = 512,
        .trace_exceptions = true,
    };
    nj_log("Allocating VM heap: %u KiB", (unsigned)(options.heap_size >> 10));
    vm_init(&options);
    m3g_gpu_open();
    midp_init();
    nj_log("VM and MIDP initialized");

    int status = 1;
    Zip *classlib = zip_open_mem(classlib_start, (uint32_t)(classlib_end - classlib_start));
    if (!classlib) {
        nj_log("ERROR: embedded NanoJava class library could not be opened");
        goto cleanup;
    }
    res_set_system(classlib);
    nj_log("Embedded class library loaded");
    nj_log("Opening %s", jar_path);
    Zip *app = zip_open_file(jar_path);
    if (!app) {
        nj_log("ERROR: could not read JAR or parse ZIP directory");
        goto cleanup;
    }
    res_add_app_zip(app);
    nj_log("JAR loaded");

    const char *args[] = {"-midlet", ""};
    if (!vm_boot(args, 2)) {
        nj_log("ERROR: VM bootstrap failed");
        goto cleanup;
    }
    nj_log("Boot thread ready; entering VM scheduler");
    vm_poll_hook = poll_session;
    status = vm_run();
    if (vm.uncaught)
        status = 1;
    nj_log("VM stopped; status=%d uncaught=%d", status, vm.uncaught);

cleanup:
    m3g_gpu_close();
    midp_shutdown();
    platform_audio_shutdown();
    vm_shutdown();
    nj_log("VM and MIDP shutdown complete");
    return status;
}
