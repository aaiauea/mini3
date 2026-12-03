/* Renderer-independent directional shadow configuration and CPU PCF reference. */
#ifndef M3_SHADOW_H
#define M3_SHADOW_H
#include "mini3/m3_math.h"
#include <stdbool.h>

#define M3_SHADOW_MAX_RESOLUTION 8192
#define M3_SHADOW_MAX_PCF_RADIUS 4

typedef struct {
    bool enabled;
    int resolution;          /* square depth target; default 512 */
    float bias;              /* normalized [0,1] depth units; default 0.001 */
    int pcf_radius;           /* 0 = single comparison, 1 = 3x3 (default), max 4 */
    m3_mat4 view;
    m3_mat4 proj;             /* orthographic for directional lights */
} m3_shadow_config;

/* Initialized disabled; matrices identity. No resource ownership. */
void m3_shadow_config_init(m3_shadow_config* config);
bool m3_shadow_config_valid(const m3_shadow_config* config);
/* Direction points FROM surfaces TOWARD the light, as in m3_directional_light.
 * Bounds are light-view-space XY; near/far are positive distances from eye.
 * Does not change enabled, resolution, bias or filtering. Returns false on bad input. */
bool m3_shadow_directional(m3_shadow_config* config, m3_vec3 eye,
                           m3_vec3 direction, float left, float right,
                           float bottom, float top, float near, float far);
/* CPU reference: top-origin rows, OpenGL NDC depths [-1,1], clear depth >= 1.
 * Converts comparison/bias to normalized depth. Out-of-projection positions and
 * out-of-map PCF taps are lit. No allocations. Invalid input returns lit. */
float m3_shadow_visibility(const m3_shadow_config* config, const float* depths,
                            m3_vec3 world_position);

/* ---- precomputed form for fragment hot paths ----
 * m3_shadow_visibility validates the configuration and combines proj*view for
 * EVERY call, which is wasteful inside a per-fragment loop: a bound
 * configuration is immutable while a backend holds it. Prepare once (per
 * binding or frame), then evaluate fragments with the prepared form; results
 * are bit-identical to m3_shadow_visibility. A NULL, invalid or disabled
 * configuration prepares an always-lit form. */
typedef struct {
    m3_mat4 viewproj;        /* proj * view; identity when not active */
    int resolution;
    float bias;
    int pcf_radius;
    bool active;             /* false: visibility is always 1 */
} m3_shadow_prepared;

m3_shadow_prepared m3_shadow_prepare(const m3_shadow_config* config);
float m3_shadow_visibility_prepared(const m3_shadow_prepared* prepared,
                                    const float* depths, m3_vec3 world_position);
#endif
