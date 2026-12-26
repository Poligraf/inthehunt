/* Pandory DX: the Direct3D 12 view of In the Hunt (CRT shader presets, light transport, camera offsets, VRR) does
 * not exist on a Mali-400 (GLES2 only). This file answers the world_gpu.h interface with "not available", so the
 * game's own CPU picture is shown by world_window_sdl.c. The preset names stay so saved settings keep their
 * indices; none of them can be switched on (world_window_set_crt refuses a preset). */
#include <string.h>
#include "world_gpu.h"

#define WORLD_CRT_PRESET(name, path) name,
const char *const world_gpu_preset_name[WORLD_GPU_PRESETS] = {
#include "world_crt_presets.inc"
};
#undef WORLD_CRT_PRESET
#define WORLD_CRT_PRESET(name, path) path,
const char *const world_gpu_preset_path[WORLD_GPU_PRESETS] = {
#include "world_crt_presets.inc"
};
#undef WORLD_CRT_PRESET

double world_gpu_present_ms[5];

int world_gpu_find_shaders(const char *data_dir, char *out, size_t size) { (void)data_dir; (void)out; (void)size; return 0; }
int world_gpu_open(void *parent, char *error, size_t error_size)
{
    (void)parent;
    if (error && error_size) strncpy(error, "no GPU view on the Pandory DX", error_size);
    return 0;
}
void world_gpu_close(void) {}
int world_gpu_active(void) { return 0; }
int world_gpu_transport_available(void) { return 0; }
void world_gpu_prepare_lights(const WorldLightScene *scene) { (void)scene; }
void world_gpu_camera_offsets(const float *offsets) { (void)offsets; }
void world_gpu_light_frame(const WorldLightScene *frame) { (void)frame; }
void world_gpu_show(int show) { (void)show; }
int world_gpu_visible(void) { return 0; }
int world_gpu_set_preset(const char *path, char *error, size_t error_size)
{
    (void)path;
    if (error && error_size) strncpy(error, "no GPU view on the Pandory DX", error_size);
    return 0;
}
int world_gpu_preset_status(char *message, size_t size) { (void)message; (void)size; return 0; }
void world_gpu_set_options(int scaling, int beam, int vsync) { (void)scaling; (void)beam; (void)vsync; }
void world_gpu_present(const uint32_t *frame, int k, double source_time, unsigned source_w)
{
    (void)frame; (void)k; (void)source_time; (void)source_w;
}
int world_gpu_request_vrr(int enable) { (void)enable; return 0; }
double world_gpu_refresh_hz(void) { return 0.0; }
int world_gpu_sync_sample(int64_t *qpc, unsigned *refresh) { (void)qpc; (void)refresh; return 0; }
void world_gpu_wait_frame(void) {}
int world_gpu_frame_statistics(unsigned *present_count, unsigned *present_refresh, unsigned *last_present)
{
    (void)present_count; (void)present_refresh; (void)last_present;
    return 0;
}
int world_gpu_camera_offscreen(const float offsets[4], const uint32_t *pixels, uint32_t *out, unsigned source_w,
                               unsigned scale, char *error, size_t size)
{
    (void)offsets; (void)pixels; (void)out; (void)source_w; (void)scale; (void)error; (void)size;
    return 0;
}
int world_gpu_vrr_failed(void) { return 0; }
void world_gpu_retry_vrr(void) {}
void world_gpu_set_ambient_borders(int on) { (void)on; }
void world_gpu_set_curvature(int on) { (void)on; }
int world_gpu_light_offscreen(const WorldLightScene *scene, const uint32_t *pixels, uint32_t *out, unsigned source_w,
                              char *error, size_t size)
{
    (void)scene; (void)pixels; (void)out; (void)source_w; (void)error; (void)size;
    return 0;
}
int world_gpu_light_benchmark(const WorldLightScene *const *scenes, const uint32_t *const *pixels, unsigned count,
                              const char *const *sources, unsigned variants, unsigned runs, double (*pass_ms)[8],
                              uint32_t *const *shaded, char *error, size_t size)
{
    (void)scenes; (void)pixels; (void)count; (void)sources; (void)variants; (void)runs; (void)pass_ms; (void)shaded;
    (void)error; (void)size;
    return 0;
}
int world_gpu_render_offscreen(const uint32_t *frame, unsigned source_w, const char *preset, int scaling,
                               unsigned width, unsigned height, uint32_t *out, char *error, size_t error_size)
{
    (void)frame; (void)source_w; (void)preset; (void)scaling; (void)width; (void)height; (void)out; (void)error;
    (void)error_size;
    return 0;
}
