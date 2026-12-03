/* Native backend-private resource/state bookkeeping, not a rasterizer. */
#ifndef M3_DEPTH_TARGETS_H
#define M3_DEPTH_TARGETS_H
#include "mini3/m3_shadow.h"
#include "mini3/m3_light.h"
#include <stdlib.h>

typedef struct m3_depth_target {
    int size;
    float* depths; /* software only; mock never allocates pixel storage */
    struct m3_depth_target* next;
} m3_depth_target;
typedef struct {
    m3_depth_target* target;
    m3_shadow_config config;
    m3_shadow_prepared prepared; /* cached at bind time; immutable while bound */
} m3_shadow_binding;
typedef struct {
    m3_depth_target *targets, *active;
    m3_shadow_binding shadows[M3_MAX_DIRECTIONAL_LIGHTS];
    bool in_frame;
} m3_depth_state;

static bool m3_depth_has(m3_depth_state* s, void* t) {
    for (m3_depth_target* p = s->targets; p; p = p->next) if (p == t) return true;
    return false;
}
static void* m3_depth_create(m3_depth_state* s, int size, bool pixels) {
    if (size < 1 || size > M3_SHADOW_MAX_RESOLUTION || s->in_frame) return NULL;
    m3_depth_target* t = calloc(1, sizeof(*t));
    if (!t) return NULL;
    t->size = size;
    if (pixels) {
        t->depths = malloc(sizeof(float)*(size_t)size*size);
        if (!t->depths) { free(t); return NULL; }
        for (size_t i = 0; i < (size_t)size*size; i++) t->depths[i] = 2;
    }
    t->next = s->targets; s->targets = t;
    return t;
}
static bool m3_depth_set(m3_depth_state* s, void* target) {
    if (s->in_frame || (target && !m3_depth_has(s, target))) return false;
    s->active = target;
    return true;
}
static bool m3_depth_shadow(m3_depth_state* s, size_t i, void* target,
                             const m3_shadow_config* c) {
    if (s->in_frame || i >= M3_MAX_DIRECTIONAL_LIGHTS) return false;
    if (!target) { s->shadows[i].target = NULL; s->shadows[i].prepared.active = false; return true; }
    if (!m3_depth_has(s, target) || !m3_shadow_config_valid(c) ||
        ((m3_depth_target*)target)->size != c->resolution || s->active == target) return false;
    s->shadows[i] = (m3_shadow_binding){target, *c, m3_shadow_prepare(c)};
    return true;
}
static void m3_depth_destroy(m3_depth_state* s, void* target) {
    if (!target || s->in_frame) return;
    m3_depth_target** p = &s->targets;
    while (*p && *p != target) p = &(*p)->next;
    if (!*p) return;
    m3_depth_target* t = *p;
    *p = t->next;
    if (s->active == t) s->active = NULL;
    for (int i = 0; i < M3_MAX_DIRECTIONAL_LIGHTS; i++)
        if (s->shadows[i].target == t) s->shadows[i].target = NULL;
    free(t->depths); free(t);
}
static void m3_depth_cleanup(m3_depth_state* s) {
    s->in_frame = false;
    while (s->targets) m3_depth_destroy(s, s->targets);
}
#endif
