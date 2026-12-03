#include "mini3/m3_shadow.h"

void m3_shadow_config_init(m3_shadow_config* c) {
    if (!c) return;
    *c = (m3_shadow_config){false, 512, 0.001f, 1,
                          m3_mat4_identity(), m3_mat4_identity()};
}

bool m3_shadow_config_valid(const m3_shadow_config* c) {
    if (!c || c->resolution < 1 || c->resolution > M3_SHADOW_MAX_RESOLUTION ||
        !isfinite(c->bias) || c->bias < 0 || c->pcf_radius < 0 ||
        c->pcf_radius > M3_SHADOW_MAX_PCF_RADIUS) return false;
    for (int i = 0; i < 16; i++)
        if (!isfinite(c->view.m[i]) || !isfinite(c->proj.m[i])) return false;
    return true;
}

bool m3_shadow_directional(m3_shadow_config* c, m3_vec3 eye, m3_vec3 direction,
                           float l, float r, float b, float t, float n, float f) {
    m3_vec3 d;
    if (!c || !isfinite(eye.x) || !isfinite(eye.y) || !isfinite(eye.z) ||
        !isfinite(direction.x) || !isfinite(direction.y) || !isfinite(direction.z) ||
        !m3_vec3_normalize(direction, &d) ||
        !isfinite(l) || !isfinite(r) || !isfinite(b) || !isfinite(t) ||
        !isfinite(n) || !isfinite(f) || r <= l || t <= b || n < 0 || f <= n) return false;
    m3_vec3 up = fabsf(d.y) > 0.99f ? M3_VEC3(0,0,1) : M3_VEC3(0,1,0);
    c->view = m3_mat4_look_at(eye, m3_vec3_sub(eye, d), up);
    c->proj = m3_mat4_orthographic(l, r, b, t, n, f);
    return true;
}

m3_shadow_prepared m3_shadow_prepare(const m3_shadow_config* c) {
    m3_shadow_prepared p = {0};
    if (!m3_shadow_config_valid(c) || !c->enabled) return p; /* active=false: lit */
    p.active = true;
    p.viewproj = m3_mat4_multiply(c->proj, c->view);
    p.resolution = c->resolution;
    p.bias = c->bias;
    p.pcf_radius = c->pcf_radius;
    return p;
}

float m3_shadow_visibility(const m3_shadow_config* c, const float* depths, m3_vec3 p) {
    m3_shadow_prepared prepared = m3_shadow_prepare(c);
    return m3_shadow_visibility_prepared(&prepared, depths, p);
}

float m3_shadow_visibility_prepared(const m3_shadow_prepared* prep, const float* depths, m3_vec3 p) {
    if (!prep || !prep->active || !depths) return 1;
    const m3_mat4* m = &prep->viewproj;
    float w = m->m[3]*p.x + m->m[7]*p.y + m->m[11]*p.z + m->m[15];
    if (!isfinite(w) || w <= 0) return 1;
    float x = (m->m[0]*p.x + m->m[4]*p.y + m->m[8]*p.z + m->m[12])/w;
    float y = (m->m[1]*p.x + m->m[5]*p.y + m->m[9]*p.z + m->m[13])/w;
    float z = (m->m[2]*p.x + m->m[6]*p.y + m->m[10]*p.z + m->m[14])/w;
    if (!isfinite(x) || !isfinite(y) || !isfinite(z) ||
        x < -1 || x > 1 || y < -1 || y > 1 || z < -1 || z > 1) return 1;
    int size = prep->resolution;
    int cx = (int)floorf((x*0.5f+0.5f)*size);
    int cy = (int)floorf((0.5f-y*0.5f)*size);
    if (cx == size) cx--;
    if (cy == size) cy--;
    float lit = 0;
    int radius = prep->pcf_radius;
    for (int dy = -radius; dy <= radius; dy++) for (int dx = -radius; dx <= radius; dx++) {
        int sx = cx+dx, sy = cy+dy;
        if (sx < 0 || sy < 0 || sx >= size || sy >= size ||
            z*0.5f+0.5f-prep->bias <= depths[sy*size+sx]*0.5f+0.5f) lit++;
    }
    return lit / ((2*radius+1)*(2*radius+1));
}
