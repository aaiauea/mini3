#include "test.h"
#include "mini3/m3_geometry.h"
#include "mini3/m3_material.h"
#include <float.h>
#include <string.h>

static const uint8_t checker[] = {
    255,0,0,255, 0,255,0,128,
    0,0,255,64, 255,255,255,0
};

TEST(uv_storage_and_validation) {
    m3_vec3 pos[] = {{0,0,0},{1,0,0},{0,1,0}};
    uint32_t indices[] = {0,1,2};
    float uv[] = {0,0, 1,0, 0,1};
    m3_mesh_desc d = {.positions=pos, .indices=indices, .vertex_count=3, .index_count=3, .uvs=uv};
    m3_mesh* m = m3_mesh_create(&d);
    CHECK(m != NULL);
    CHECK(m3_mesh_uvs(m) != uv);
    uv[0] = 0.75f;
    CHECK_NEAR(m3_mesh_uvs(m)[0], 0, 0);
    CHECK_NEAR(m3_mesh_uvs(m)[5], 1, 0);
    m3_mesh_destroy(m);
    d.uvs = NULL;
    m = m3_mesh_create(&d);
    CHECK(m != NULL); CHECK(m3_mesh_uvs(m) == NULL);
    m3_mesh_destroy(m);
    CHECK(m3_mesh_uvs(NULL) == NULL);
    d.uvs = uv;
    uv[0] = NAN; CHECK(m3_mesh_create(&d) == NULL);
    uv[0] = INFINITY; CHECK(m3_mesh_create(&d) == NULL);
    uv[0] = -100; m = m3_mesh_create(&d); CHECK(m != NULL); m3_mesh_destroy(m);
    indices[2] = 3; CHECK(m3_mesh_create(&d) == NULL); indices[2] = 2;
    d.vertex_count = SIZE_MAX; CHECK(m3_mesh_create(&d) == NULL); d.vertex_count = 3;
    d.index_count = SIZE_MAX; CHECK(m3_mesh_create(&d) == NULL); d.index_count = 3;
    pos[0].x = NAN; CHECK(m3_mesh_create(&d) == NULL);
}

TEST(primitive_uvs) {
    const float face[] = {0,0, 1,0, 1,1, 0,1};
    m3_mesh* cube = m3_mesh_cube(1);
    CHECK(m3_mesh_vertex_count(cube) == 24);
    for (int f = 0; f < 6; f++)
        CHECK(memcmp(m3_mesh_uvs(cube) + f*8, face, sizeof(face)) == 0);
    m3_mesh_destroy(cube);
    m3_mesh* plane = m3_mesh_plane(2,2);
    CHECK(m3_mesh_vertex_count(plane) == 4);
    CHECK(memcmp(m3_mesh_uvs(plane), face, sizeof(face)) == 0);
    m3_mesh_destroy(plane);
    m3_mesh* sphere = m3_mesh_sphere(1,8,12);
    CHECK(m3_mesh_vertex_count(sphere) == 9*13);
    const float* uv = m3_mesh_uvs(sphere);
    const m3_vec3* pos = m3_mesh_positions(sphere);
    for (int r = 0; r <= 8; r++) {
        CHECK_NEAR(uv[2*r*13], 0, 0);
        CHECK_NEAR(uv[2*(r*13+12)], 1, 0);
        CHECK_NEAR(uv[2*r*13+1], r/8.0f, 0);
        CHECK(memcmp(&pos[r*13], &pos[r*13+12], sizeof(m3_vec3)) == 0);
    }
    const uint32_t* idx = m3_mesh_indices(sphere);
    for (size_t i = 0; i < m3_mesh_index_count(sphere); i+=3) {
        float lo = 1, hi = 0;
        for (int k = 0; k < 3; k++) {
            CHECK(idx[i+k] < m3_mesh_vertex_count(sphere));
            float u = uv[2*idx[i+k]];
            lo = fminf(lo,u); hi = fmaxf(hi,u);
        }
        CHECK(hi-lo <= 1.0f/12 + 1e-6f);
    }
    m3_mesh_destroy(sphere);
    CHECK(m3_mesh_sphere(0,8,12) == NULL);
    CHECK(m3_mesh_sphere(1,UINT32_MAX,UINT32_MAX) == NULL);
    CHECK(m3_mesh_sphere(1,UINT32_MAX-1,UINT32_MAX-1) == NULL);
    CHECK(m3_mesh_cube(NAN) == NULL); CHECK(m3_mesh_plane(1,INFINITY) == NULL);
}

TEST(texture_storage) {
    uint8_t pixels[16]; memcpy(pixels,checker,16);
    m3_texture_desc d = {pixels,2,2,M3_TEXTURE_RGBA8};
    m3_texture* t = m3_texture_create(&d);
    CHECK(t != NULL);
    CHECK(m3_texture_width(t) == 2); CHECK(m3_texture_height(t) == 2);
    CHECK(m3_texture_get_format(t) == M3_TEXTURE_RGBA8);
    CHECK(m3_texture_pixels(t) != pixels);
    pixels[0] = 0; CHECK(m3_texture_pixels(t)[0] == 255);
    CHECK(m3_texture_get_filter(t) == M3_TEXTURE_FILTER_NEAREST);
    CHECK(m3_texture_get_wrap(t) == M3_TEXTURE_WRAP_REPEAT);
    CHECK(!m3_texture_set_filter(t,(m3_texture_filter)99));
    CHECK(!m3_texture_set_wrap(t,(m3_texture_wrap)99));
    CHECK(m3_texture_get_filter(t) == M3_TEXTURE_FILTER_NEAREST);
    m3_texture_destroy(t);
    CHECK(m3_texture_create(NULL) == NULL);
    d.width=0; CHECK(m3_texture_create(&d) == NULL); d.width=2;
    d.height=0; CHECK(m3_texture_create(&d) == NULL); d.height=2;
    d.format=(m3_texture_format)99; CHECK(m3_texture_create(&d) == NULL);
    d.format=M3_TEXTURE_RGBA8; d.pixels=NULL; CHECK(m3_texture_create(&d) == NULL);
    d.pixels=pixels; d.width=UINT32_MAX; d.height=UINT32_MAX;
    CHECK(m3_texture_create(&d) == NULL);
    CHECK(m3_texture_width(NULL) == 0); CHECK(m3_texture_height(NULL) == 0);
    CHECK(m3_texture_pixels(NULL) == NULL);
    CHECK(!m3_texture_set_filter(NULL,M3_TEXTURE_FILTER_LINEAR));
    CHECK(!m3_texture_set_wrap(NULL,M3_TEXTURE_WRAP_CLAMP));
    m3_texture_destroy(NULL);
}

TEST(sampling) {
    m3_texture* t = m3_texture_create(&(m3_texture_desc){checker,2,2,M3_TEXTURE_RGBA8});
    float c[4];
    for (int y=0; y<2; y++) for (int x=0; x<2; x++) {
        CHECK(m3_texture_sample(t,(x+0.5f)/2,(y+0.5f)/2,c));
        for (int k=0;k<4;k++) CHECK_NEAR(c[k],checker[(y*2+x)*4+k]/255.0f,1e-6f);
    }
    m3_texture_sample(t,1.25f,-0.75f,c); CHECK_NEAR(c[0],1,0);
    m3_texture_sample(t,-0.25f,0.25f,c); CHECK_NEAR(c[1],1,0);
    m3_texture_sample(t,1,1,c); CHECK_NEAR(c[0],1,0); CHECK_NEAR(c[1],0,0);
    CHECK(m3_texture_set_wrap(t,M3_TEXTURE_WRAP_CLAMP));
    m3_texture_sample(t,1,1,c); CHECK_NEAR(c[0],1,0); CHECK_NEAR(c[1],1,0);
    m3_texture_sample(t,-10,10,c); CHECK_NEAR(c[2],1,0); CHECK_NEAR(c[0],0,0);
    CHECK(m3_texture_set_filter(t,M3_TEXTURE_FILTER_LINEAR));
    m3_texture_sample(t,0.5f,0.5f,c);
    for (int k=0;k<3;k++) CHECK_NEAR(c[k],0.5f,1e-6f);
    CHECK_NEAR(c[3],(255+128+64)/1020.0f,1e-6f);
    m3_texture_sample(t,0.375f,0.25f,c); CHECK_NEAR(c[0],0.75f,1e-6f); CHECK_NEAR(c[1],0.25f,1e-6f);
    m3_texture_sample(t,0,0,c); CHECK_NEAR(c[0],1,0); CHECK_NEAR(c[1],0,0);
    m3_texture_set_wrap(t,M3_TEXTURE_WRAP_REPEAT);
    m3_texture_sample(t,0,0,c); CHECK_NEAR(c[0],0.5f,1e-6f); CHECK_NEAR(c[1],0.5f,1e-6f);
    CHECK(m3_texture_sample(t,FLT_MAX,-FLT_MAX,c));
    CHECK(!m3_texture_sample(t,NAN,0,c)); CHECK_NEAR(c[0],1,0);
    CHECK(!m3_texture_sample(t,0,INFINITY,c));
    CHECK(!m3_texture_sample(t,0,0,NULL)); CHECK(!m3_texture_sample(NULL,0,0,c));
    m3_texture_destroy(t);
    const uint8_t rgb[] = {25,50,75};
    t=m3_texture_create(&(m3_texture_desc){rgb,1,1,M3_TEXTURE_RGB8});
    CHECK(t != NULL); CHECK(m3_texture_get_format(t) == M3_TEXTURE_RGB8);
    for (int f=0; f<2; f++) for (int w=0; w<2; w++) {
        m3_texture_set_filter(t,(m3_texture_filter)f); m3_texture_set_wrap(t,(m3_texture_wrap)w);
        m3_texture_sample(t,-123.25f,450.7f,c);
        for (int k=0;k<3;k++) CHECK_NEAR(c[k],rgb[k]/255.0f,1e-6f);
        CHECK_NEAR(c[3],1,0);
    }
    m3_texture_destroy(t);
}

TEST(material_borrowing) {
    m3_material* a=m3_material_create(M3_VEC3(1,1,1),M3_SHADING_FLAT);
    m3_material* b=m3_material_create(M3_VEC3(1,1,1),M3_SHADING_GOURAUD);
    m3_texture* t=m3_texture_create(&(m3_texture_desc){checker,2,2,M3_TEXTURE_RGBA8});
    CHECK(m3_material_texture(a) == NULL); CHECK(m3_material_texture(NULL) == NULL);
    m3_material_set_texture(a,t); m3_material_set_texture(b,t);
    CHECK(m3_material_texture(a) == t); CHECK(m3_material_texture(b) == t);
    m3_material_destroy(a); /* does not free the shared texture */
    float c[4]; CHECK(m3_texture_sample(t,0.25f,0.25f,c)); CHECK_NEAR(c[0],1,0);
    m3_material_set_texture(b,NULL); CHECK(m3_material_texture(b) == NULL);
    m3_texture_destroy(t); m3_material_destroy(b);
    m3_material_set_texture(NULL,NULL);
}
TEST_MAIN(RUN(uv_storage_and_validation),RUN(primitive_uvs),RUN(texture_storage),RUN(sampling),RUN(material_borrowing));
