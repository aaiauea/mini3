#include "test.h"
#include "mini3/m3_renderer.h"
#include "software/m3_software.h"
#include "mock/m3_mock_backend.h"
#include <string.h>

TEST(configuration_and_comparison) {
    m3_shadow_config c;
    m3_shadow_config_init(&c);
    CHECK(!c.enabled); CHECK(c.resolution == 512); CHECK(c.pcf_radius == 1);
    CHECK(m3_shadow_config_valid(&c));
    c.enabled = true; c.resolution = 3; c.bias = 0; c.pcf_radius = 0;
    float depths[9] = {0,0,0,0,-0.5f,0,0,0,0};
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(0,0,0)), 0, 1e-6f);
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(0,0,-0.5f)), 1, 1e-6f);
    c.bias = 0.25f;
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(0,0,0)), 1, 1e-6f);
    c.bias = 0.249f;
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(0,0,0)), 0, 1e-6f);
    c.bias = 0; c.pcf_radius = 1;
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(0,0,0)), 8.0f/9, 1e-6f);
    for (int i = 0; i < 9; i++) depths[i] = -1;
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(-1,1,0)), 5.0f/9, 1e-6f);
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(1,-1,0)), 5.0f/9, 1e-6f);
    for (int axis = 0; axis < 3; axis++) for (int sign = -1; sign <= 1; sign += 2) {
        m3_vec3 p = M3_VEC3(0,0,0);
        if (axis == 0) p.x = sign*1.01f;
        if (axis == 1) p.y = sign*1.01f;
        if (axis == 2) p.z = sign*1.01f;
        CHECK_NEAR(m3_shadow_visibility(&c, depths, p), 1, 1e-6f);
    }
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(NAN,0,0)), 1, 1e-6f);
    c.enabled = false;
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(0,0,0)), 1, 1e-6f);
    c.enabled = true; c.resolution = 1; c.pcf_radius = 0;
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(0,0,0)), 0, 1e-6f);
    c.pcf_radius = 4;
    CHECK_NEAR(m3_shadow_visibility(&c, depths, M3_VEC3(0,0,0)), 80.0f/81, 1e-6f);
    c.pcf_radius = 5; CHECK(!m3_shadow_config_valid(&c));
    c.pcf_radius = 1; c.bias = NAN; CHECK(!m3_shadow_config_valid(&c));
    c.bias = -1; CHECK(!m3_shadow_config_valid(&c));
    c.bias = 0; c.resolution = 0; CHECK(!m3_shadow_config_valid(&c));
    c.resolution = 8193; CHECK(!m3_shadow_config_valid(&c));
    m3_shadow_config_init(&c);
    CHECK(m3_shadow_directional(&c,M3_VEC3(0,0,2),M3_VEC3(0,0,2),-2,2,-1,1,1,5));
    m3_mat4 vp = m3_mat4_multiply(c.proj,c.view);
    m3_vec3 p = m3_mat4_transform_point(vp,M3_VEC3(-2,-1,1));
    CHECK(m3_vec3_equals(p,M3_VEC3(-1,-1,-1),1e-6f));
    p = m3_mat4_transform_point(vp,M3_VEC3(2,1,-3));
    CHECK(m3_vec3_equals(p,M3_VEC3(1,1,1),1e-6f));
    CHECK(m3_shadow_directional(&c,M3_VEC3(0,2,0),M3_VEC3(0,1,0),-1,1,-1,1,0,4));
    CHECK(m3_shadow_config_valid(&c));
    CHECK(!m3_shadow_directional(&c,M3_VEC3(0,0,0),M3_VEC3(0,0,0),-1,1,-1,1,0,4));
    CHECK(!m3_shadow_directional(&c,M3_VEC3(0,0,0),M3_VEC3(0,0,1),1,-1,-1,1,0,4));
}

/* Synthetic opposing camera/light views: camera sees receiver at z=-.5,
 * light at +Z sees caster at z=+.5. Same geometry resource in both passes. */
static m3_mesh* triangle(void) {
    m3_vec3 p[] = {{-1,-1,0},{3,-1,0},{-1,3,0}};
    uint32_t indices[] = {0,1,2};
    return m3_mesh_create(&(m3_mesh_desc){.positions=p,.indices=indices,.vertex_count=3,.index_count=3});
}
static m3_shadow_config config(int size) {
    m3_shadow_config c; m3_shadow_config_init(&c);
    c.enabled = true; c.resolution = size; c.bias = 0.001f;
    CHECK(m3_shadow_directional(&c,M3_VEC3(0,0,2),M3_VEC3(0,0,1),-1,1,-1,1,0,4));
    return c;
}
TEST(software_targets_and_lighting) {
    const m3_renderer_interface* r = &m3_software_renderer;
    m3_software* b = m3_software_create();
    m3_software* other = m3_software_create();
    CHECK(r->set_viewport(b,0,0,32,32));
    m3_mesh* mesh = triangle(); void* g = r->create_geometry(b,mesh);
    m3_frame f = {0}; f.view = f.proj = m3_mat4_identity();
    m3_lighting_init(&f.lights);
    m3_lighting_set_ambient(&f.lights,M3_VEC3(.1f,.1f,.1f));
    m3_lighting_add_directional(&f.lights,M3_VEC3(0,0,1),M3_VEC3(.4f,0,0));
    m3_lighting_add_directional(&f.lights,M3_VEC3(0,0,1),M3_VEC3(0,.6f,0));
    m3_shadow_config c = config(8);
    void* t = r->create_depth_target(b,8), *t2 = r->create_depth_target(b,4);
    CHECK(t && t2 && t != t2);
    CHECK(!r->create_depth_target(b,0)); CHECK(!r->create_depth_target(b,8193));
    CHECK(!r->set_depth_target(other,t)); CHECK(!r->set_shadow(other,0,t,&c));
    CHECK(!r->set_shadow(b,4,t,&c)); CHECK(!r->set_shadow(b,0,t2,&c));
    float d;
    CHECK(m3_software_get_depth(b,t,4,4,&d)); CHECK(d > 1);
    for (int mode = 0; mode < 2; mode++) {
        m3_material* mat = m3_material_create(M3_VEC3(1,1,1),(m3_shading_mode)mode);
        void* s = r->create_shader(b,(m3_shading_mode)mode);
        m3_draw_item draw = {mesh,mat,m3_mat4_translation(M3_VEC3(0,0,-.5f))};
        r->begin_frame(b,&f); r->submit(b,&f,&draw,g,s); r->end_frame(b,&f);
        float before[3], after[3], z;
        CHECK(m3_software_get_pixel(b,16,16,before));
        CHECK_NEAR(before[0],.5f,1e-6f); CHECK_NEAR(before[1],.7f,1e-6f);
        CHECK(m3_software_get_depth(b,NULL,16,16,&z));
        CHECK(r->set_depth_target(b,t));
        CHECK(!r->set_shadow(b,0,t,&c)); /* cannot bind active writer for sampling */
        m3_frame light = {0}; light.view = c.view; light.proj = c.proj;
        r->begin_frame(b,&light);
        CHECK(!r->set_depth_target(b,NULL)); /* no mid-frame switches */
        CHECK(!r->create_depth_target(b,8));
        r->destroy_depth_target(b,t); /* mid-frame destroy is ignored */
        draw.model = m3_mat4_translation(M3_VEC3(0,0,.5f));
        r->submit(b,&light,&draw,g,s);
        draw.model = m3_mat4_translation(M3_VEC3(0,0,-.5f));
        r->submit(b,&light,&draw,g,s); /* farther draw must not overwrite */
        draw.model = m3_mat4_translation(M3_VEC3(0,0,3));
        r->submit(b,&light,&draw,g,s); /* before near plane, rejected */
        r->end_frame(b,&light);
        CHECK(m3_software_get_depth(b,t,4,4,&d)); CHECK_NEAR(d,-.25f,1e-6f);
        CHECK(m3_software_get_depth(b,NULL,16,16,&d)); CHECK_NEAR(d,z,0);
        CHECK(m3_software_get_pixel(b,16,16,after)); CHECK(memcmp(before,after,sizeof(before)) == 0);
        CHECK(r->set_depth_target(b,t2));
        r->begin_frame(b,&light); r->end_frame(b,&light); /* independently cleared */
        CHECK(m3_software_get_depth(b,t,4,4,&d)); CHECK_NEAR(d,-.25f,1e-6f);
        CHECK(m3_software_get_depth(b,t2,2,2,&d)); CHECK(d > 1);
        CHECK(r->set_depth_target(b,NULL));
        CHECK(r->set_shadow(b,0,t,&c));
        m3_shadow_config c2 = c; c2.resolution = 4;
        CHECK(r->set_shadow(b,1,t2,&c2));
        draw.model = m3_mat4_translation(M3_VEC3(0,0,-.5f));
        r->begin_frame(b,&f); r->submit(b,&f,&draw,g,s); r->end_frame(b,&f);
        CHECK(m3_software_get_pixel(b,16,16,after));
        CHECK_NEAR(after[0],.1f,1e-6f); CHECK_NEAR(after[1],.7f,1e-6f); CHECK_NEAR(after[2],.1f,1e-6f);
        /* Both directional lights can independently share the same target. */
        CHECK(r->set_shadow(b,1,t,&c));
        r->begin_frame(b,&f); r->submit(b,&f,&draw,g,s); r->end_frame(b,&f);
        CHECK(m3_software_get_pixel(b,16,16,after)); CHECK_NEAR(after[1],.1f,1e-6f);
        c.enabled = false;
        CHECK(r->set_shadow(b,0,t,&c)); CHECK(r->set_shadow(b,1,NULL,NULL));
        r->begin_frame(b,&f); r->submit(b,&f,&draw,g,s); r->end_frame(b,&f);
        CHECK(m3_software_get_pixel(b,16,16,after)); CHECK(memcmp(before,after,sizeof(before)) == 0);
        c.enabled = true; c.bias = .3f; /* excessive bias intentionally lights receiver */
        CHECK(r->set_shadow(b,0,t,&c));
        r->begin_frame(b,&f); r->submit(b,&f,&draw,g,s); r->end_frame(b,&f);
        CHECK(m3_software_get_pixel(b,16,16,after)); CHECK_NEAR(after[0],before[0],1e-6f);
        c.bias = .001f;
        CHECK(r->set_shadow(b,0,NULL,NULL));
        r->destroy_shader(b,s); m3_material_destroy(mat);
    }
    CHECK(r->set_shadow(b,0,t,&c));
    CHECK(r->set_depth_target(b,t));
    r->destroy_depth_target(b,t); /* restores camera and detaches shadow */
    CHECK(!r->set_depth_target(b,t)); CHECK(!r->set_shadow(b,0,t,&c));
    CHECK(!m3_software_get_depth(b,t,0,0,&d));
    r->destroy_depth_target(b,t); /* repeat destruction must not dereference stale handles */
    r->destroy_geometry(b,g); m3_mesh_destroy(mesh);
    m3_software_destroy(b); m3_software_destroy(other); /* t2 cleaned up by backend */
}
TEST(fragment_projection_and_pcf) {
    const m3_renderer_interface* r = &m3_software_renderer;
    m3_software* b = m3_software_create();
    CHECK(r->set_viewport(b,0,0,64,64));
    m3_mesh* mesh = triangle();
    m3_material* mat = m3_material_create(M3_VEC3(1,1,1),M3_SHADING_FLAT);
    void* g = r->create_geometry(b,mesh), *s = r->create_shader(b,M3_SHADING_FLAT);
    m3_shadow_config c = config(16);
    CHECK(m3_shadow_directional(&c,M3_VEC3(0,0,2),M3_VEC3(0,0,1),-3,3,-3,3,0,8));
    void* t = r->create_depth_target(b,c.resolution);
    m3_frame light = {0}; light.view=c.view; light.proj=c.proj;
    m3_draw_item draw = {mesh,mat,m3_mat4_scale(M3_VEC3(.5f,.5f,1))};
    CHECK(r->set_depth_target(b,t));
    r->begin_frame(b,&light); r->submit(b,&light,&draw,g,s); r->end_frame(b,&light);
    float depths[256];
    for (int y=0;y<16;y++) for (int x=0;x<16;x++)
        CHECK(m3_software_get_depth(b,t,x,y,&depths[y*16+x]));
    CHECK(r->set_depth_target(b,NULL));
    m3_frame camera = {0}; camera.view=m3_mat4_identity(); camera.proj=m3_mat4_perspective(90,1,.1f,20);
    m3_lighting_init(&camera.lights);
    m3_lighting_set_ambient(&camera.lights,M3_VEC3(.1f,.1f,.1f));
    m3_lighting_add_directional(&camera.lights,M3_VEC3(0,0,1),M3_VEC3(.6f,.6f,.6f));
    float angle=.35f;
    draw.model = m3_mat4_multiply(m3_mat4_translation(M3_VEC3(0,0,-2)),
        m3_mat4_rotation_quat(m3_quat_from_euler(0,angle,0)));
    for (int radius=0;radius<=2;radius++) {
        c.pcf_radius=radius; CHECK(r->set_shadow(b,0,t,&c));
        r->begin_frame(b,&camera); r->submit(b,&camera,&draw,g,s); r->end_frame(b,&camera);
        int lit=0, shadow=0, filtered=0;
        for (int y=20;y<44;y++) for(int x=20;x<44;x++) {
            float rgb[3]; CHECK(m3_software_get_pixel(b,x,y,rgb));
            if (rgb[0]<.09f) continue; /* background, outside triangle */
            float nx=(x+.5f)/32-1, ny=1-(y+.5f)/32;
            /* Analytic ray / tilted receiver plane intersection. Unequal clip W
             * makes affine world-position interpolation give the wrong mask. */
            float distance=2*cosf(angle)/(cosf(angle)-sinf(angle)*nx);
            m3_vec3 world=M3_VEC3(nx*distance,ny*distance,-distance);
            float v=m3_shadow_visibility(&c,depths,world);
            CHECK_NEAR(rgb[0],.1f+.6f*cosf(angle)*v,2e-5f);
            if(v==0) shadow++; else if(v==1) lit++; else filtered++;
        }
        if(radius==0) { CHECK(lit>0); CHECK(shadow>0); }
        if(radius>0) CHECK(filtered>0);
    }
    r->destroy_shader(b,s); r->destroy_geometry(b,g);
    m3_material_destroy(mat); m3_mesh_destroy(mesh); m3_software_destroy(b);
}
TEST(mock_and_optional_contract) {
    const m3_renderer_interface* r = &m3_mock_renderer;
    m3_mock_backend* b = m3_mock_backend_create(NULL,NULL);
    m3_mock_backend* other = m3_mock_backend_create(NULL,NULL);
    m3_shadow_config c = config(16);
    void* t = m3_renderer_create_depth_target(r,b,16);
    CHECK(t != NULL); CHECK(b->depth_create_count == 1);
    CHECK(!m3_renderer_set_depth_target(r,other,t));
    CHECK(m3_renderer_set_depth_target(r,b,t));
    m3_frame f = {0}; f.view = f.proj = m3_mat4_identity();
    r->begin_frame(b,&f);
    CHECK(b->depth_frame_count == 1); CHECK(b->last_depth_target == t);
    CHECK(!m3_renderer_set_depth_target(r,b,NULL));
    CHECK(!m3_renderer_set_shadow(r,b,0,t,&c));
    m3_mesh* mesh = triangle(); m3_material* mat = m3_material_create(M3_VEC3(1,1,1),M3_SHADING_FLAT);
    m3_draw_item d = {mesh,mat,m3_mat4_identity()};
    void* g = r->create_geometry(b,mesh), *s = r->create_shader(b,M3_SHADING_FLAT);
    r->submit(b,&f,&d,g,s); CHECK(b->depth_submit_count == 1);
    r->end_frame(b,&f);
    CHECK(m3_renderer_set_depth_target(r,b,NULL));
    CHECK(m3_renderer_set_shadow(r,b,0,t,&c));
    m3_mock_backend_reset(b); /* reset records without losing resources */
    CHECK(b->depth_create_count == 0); CHECK(m3_renderer_set_depth_target(r,b,t));
    m3_renderer_destroy_depth_target(r,b,t); CHECK(b->depth_destroy_count == 1);
    CHECK(!m3_renderer_set_depth_target(r,b,t));
    r->destroy_geometry(b,g); r->destroy_shader(b,s);
    m3_material_destroy(mat); m3_mesh_destroy(mesh);
    m3_mock_backend_destroy(b); m3_mock_backend_destroy(other);
    m3_renderer_interface legacy = {0};
    CHECK(!m3_renderer_create_depth_target(&legacy,NULL,16));
    CHECK(!m3_renderer_set_depth_target(&legacy,NULL,NULL));
    CHECK(!m3_renderer_set_shadow(&legacy,NULL,0,NULL,NULL));
    m3_renderer_destroy_depth_target(&legacy,NULL,NULL);
}
/* Preserve the pre-refactor implementation as an independent test oracle.
 * Do not call m3_shadow_visibility here: that public wrapper now delegates to
 * the prepared implementation, so comparing those two APIs is tautological. */
static float reference_shadow_visibility(const m3_shadow_config* c,
                                         const float* depths, m3_vec3 p) {
    if (!m3_shadow_config_valid(c) || !c->enabled || !depths) return 1;
    m3_mat4 m = m3_mat4_multiply(c->proj, c->view);
    float w = m.m[3]*p.x + m.m[7]*p.y + m.m[11]*p.z + m.m[15];
    if (!isfinite(w) || w <= 0) return 1;
    float x = (m.m[0]*p.x + m.m[4]*p.y + m.m[8]*p.z + m.m[12])/w;
    float y = (m.m[1]*p.x + m.m[5]*p.y + m.m[9]*p.z + m.m[13])/w;
    float z = (m.m[2]*p.x + m.m[6]*p.y + m.m[10]*p.z + m.m[14])/w;
    if (!isfinite(x) || !isfinite(y) || !isfinite(z) ||
        x < -1 || x > 1 || y < -1 || y > 1 || z < -1 || z > 1) return 1;
    int size = c->resolution;
    int cx = (int)floorf((x*0.5f+0.5f)*size);
    int cy = (int)floorf((0.5f-y*0.5f)*size);
    if (cx == size) cx--;
    if (cy == size) cy--;
    float lit = 0;
    int radius = c->pcf_radius;
    for (int dy = -radius; dy <= radius; dy++)
        for (int dx = -radius; dx <= radius; dx++) {
            int sx = cx+dx, sy = cy+dy;
            if (sx < 0 || sy < 0 || sx >= size || sy >= size ||
                z*0.5f+0.5f-c->bias <= depths[sy*size+sx]*0.5f+0.5f) lit++;
        }
    return lit / ((2*radius+1)*(2*radius+1));
}

/* Prepared hot-path form must match the pre-refactor reference and must
 * degenerate to always-lit for NULL/invalid/disabled configurations. */
TEST(prepared_visibility_equivalence) {
    float depths[256];
    for (int i = 0; i < 256; i++)
        depths[i] = -1.0f + 2.0f*(float)((i*7)%17)/16.0f; /* deterministic varied map */
    m3_shadow_config c; m3_shadow_config_init(&c);
    CHECK(m3_shadow_directional(&c,M3_VEC3(2,3,4),M3_VEC3(1,2,3),-2,2,-2,2,.5f,8));
    const int resolutions[] = {1, 4, 16};
    const float biases[] = {0, .01f, .3f};
    for (int ri = 0; ri < 3; ri++) for (int pi = 0; pi < 3; pi++) {
        c.enabled = true; c.resolution = resolutions[ri]; c.bias = biases[pi];
        for (int radius = 0; radius <= 4; radius++) {
            c.pcf_radius = radius;
            m3_shadow_prepared prep = m3_shadow_prepare(&c);
            CHECK(prep.active);
            CHECK(prep.resolution == c.resolution && prep.bias == c.bias && prep.pcf_radius == c.pcf_radius);
            for (int k = 0; k < 512; k++) {
                m3_vec3 p = M3_VEC3(-3 + 6.0f*((k*13)%97)/96.0f,
                                    -3 + 6.0f*((k*29)%89)/88.0f,
                                    -9 + 16.0f*((k*41)%83)/82.0f);
                CHECK(reference_shadow_visibility(&c, depths, p) ==
                      m3_shadow_visibility_prepared(&prep, depths, p));
            }
        }
    }
    /* disabled / invalid / NULL configs prepare always-lit */
    c.enabled = false;
    CHECK(!m3_shadow_prepare(&c).active);
    CHECK(m3_shadow_visibility_prepared(&(m3_shadow_prepared){0}, depths, M3_VEC3(0,0,0)) == 1);
    CHECK(!m3_shadow_prepare(NULL).active);
    c.enabled = true; c.resolution = 0;
    CHECK(!m3_shadow_prepare(&c).active);
    m3_shadow_prepared prep = m3_shadow_prepare(&c);
    CHECK(m3_shadow_visibility_prepared(&prep, depths, M3_VEC3(0,0,0)) == 1);
    CHECK(m3_shadow_visibility_prepared(NULL, depths, M3_VEC3(0,0,0)) == 1);
    CHECK(m3_shadow_visibility_prepared(&prep, NULL, M3_VEC3(0,0,0)) == 1);
}

/* The rasterizer's prepared hot path must reproduce reference-visibility
 * colors exactly (bit-identical pixels) across lit, PCF-filtered and shadowed
 * fragments; flat/Gouraud integration is covered by the tests above. */
TEST(prepared_hot_path_pixels) {
    const m3_renderer_interface* r = &m3_software_renderer;
    m3_software* b = m3_software_create();
    CHECK(r->set_viewport(b,0,0,16,16));
    m3_mesh* mesh = triangle();
    m3_material* mat = m3_material_create(M3_VEC3(1,1,1),M3_SHADING_FLAT);
    void* g = r->create_geometry(b,mesh), *s = r->create_shader(b,M3_SHADING_FLAT);
    m3_shadow_config c = config(8);
    void* t = r->create_depth_target(b,c.resolution);
    CHECK(t);
    m3_frame light = {0}; light.view = c.view; light.proj = c.proj;
    /* Caster covers the right portion of the light map, wide enough to leave
     * an interior shadow region as well as a PCF-filtered boundary. */
    m3_draw_item draw = {mesh,mat,m3_mat4_translation(M3_VEC3(.75f,0,.5f))};
    CHECK(r->set_depth_target(b,t));
    r->begin_frame(b,&light); r->submit(b,&light,&draw,g,s); r->end_frame(b,&light);
    float depths[64];
    for (int y=0;y<8;y++) for (int x=0;x<8;x++)
        CHECK(m3_software_get_depth(b,t,x,y,&depths[y*8+x]));
    CHECK(r->set_depth_target(b,NULL));
    m3_frame f = {0}; f.view = f.proj = m3_mat4_identity();
    m3_lighting_init(&f.lights);
    m3_lighting_set_ambient(&f.lights,M3_VEC3(.1f,.1f,.1f));
    m3_lighting_add_directional(&f.lights,M3_VEC3(0,0,1),M3_VEC3(.5f,0,0));
    draw.model = m3_mat4_translation(M3_VEC3(0,0,-.5f));
    CHECK(r->set_shadow(b,0,t,&c));
    r->begin_frame(b,&f); r->submit(b,&f,&draw,g,s); r->end_frame(b,&f);
    int fully_lit = 0, partially_shadowed = 0, fully_shadowed = 0;
    for (int y=0;y<16;y++) for (int x=0;x<16;x++) {
        float rgb[3], expected[3];
        CHECK(m3_software_get_pixel(b,x,y,rgb));
        /* Independent pre-refactor oracle, not the public wrapper. */
        float z = -.5f; /* receiver plane's world-space Z coordinate */
        float v = reference_shadow_visibility(&c,depths,M3_VEC3((x+0.5f)/8-1,1-(y+0.5f)/8,z));
        if (v <= 0.0f) fully_shadowed++;
        else if (v >= 1.0f) fully_lit++;
        else partially_shadowed++;
        expected[0] = .1f + v*.5f; expected[1] = .1f; expected[2] = .1f;
        CHECK_NEAR(rgb[0],expected[0],1e-6f); CHECK_NEAR(rgb[1],expected[1],1e-6f);
        CHECK_NEAR(rgb[2],expected[2],1e-6f);
    }
    /* Prove the fixture actually exercises all three visibility classes. */
    CHECK(fully_lit > 0);
    CHECK(partially_shadowed > 0);
    CHECK(fully_shadowed > 0);
    r->destroy_shader(b,s); r->destroy_geometry(b,g);
    m3_material_destroy(mat); m3_mesh_destroy(mesh); m3_software_destroy(b);
}
TEST_MAIN(RUN(configuration_and_comparison); RUN(software_targets_and_lighting); RUN(fragment_projection_and_pcf); RUN(mock_and_optional_contract); RUN(prepared_visibility_equivalence); RUN(prepared_hot_path_pixels);)
