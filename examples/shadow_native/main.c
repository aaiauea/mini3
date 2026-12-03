/* Explicit directional depth pass + camera pass using the same resources.
 * Usage: shadow_native [shadow.ppm] [unshadowed.ppm] */
#include <stdio.h>
#include "mini3/m3_renderer.h"
#include "software/m3_software.h"

int main(int argc, char** argv) {
    const m3_renderer_interface* r = &m3_software_renderer;
    m3_software* b = m3_software_create();
    m3_mesh* meshes[2] = {m3_mesh_plane(8,8),m3_mesh_cube(2)};
    m3_material* mats[2] = {
        m3_material_create(M3_VEC3(.7f,.75f,.8f),M3_SHADING_FLAT),
        m3_material_create(M3_VEC3(.9f,.45f,.2f),M3_SHADING_FLAT)
    };
    void* geometries[2] = {NULL,NULL}; void* shader = NULL; void* target = NULL;
    int result = 1;
    if (!b || !meshes[0] || !meshes[1] || !mats[0] || !mats[1]) goto cleanup;
    if (!r->set_viewport(b,0,0,512,512)) goto cleanup;
    shader = r->create_shader(b,M3_SHADING_FLAT);
    for (int i=0;i<2;i++) geometries[i] = r->create_geometry(b,meshes[i]);
    if (!shader || !geometries[0] || !geometries[1]) goto cleanup;
    m3_draw_item draws[2] = {
        {meshes[0],mats[0],m3_mat4_identity()},
        {meshes[1],mats[1],m3_mat4_translation(M3_VEC3(0,1,0))}
    };
    m3_vec3 direction=M3_VEC3(3,6,4);
    m3_shadow_config shadow; m3_shadow_config_init(&shadow);
    shadow.enabled=true; shadow.resolution=512;
    shadow.bias=.008f; /* tuned for this volume, resolution and sloped receivers */
    if (!m3_shadow_directional(&shadow,M3_VEC3(3,6,4),direction,-6,6,-6,6,.1f,20)) goto cleanup;
    target = m3_renderer_create_depth_target(r,b,shadow.resolution);
    if (!target || !m3_renderer_set_depth_target(r,b,target)) goto cleanup;
    m3_frame light={0}; light.view=shadow.view; light.proj=shadow.proj;
    r->begin_frame(b,&light);
    for (int i=0;i<2;i++) r->submit(b,&light,&draws[i],geometries[i],shader);
    r->end_frame(b,&light);
    if (!m3_renderer_set_depth_target(r,b,NULL) || !m3_renderer_set_shadow(r,b,0,target,&shadow)) goto cleanup;
    m3_frame camera={0};
    camera.view=m3_mat4_look_at(M3_VEC3(6,5,8),M3_VEC3(0,.5f,0),M3_VEC3(0,1,0));
    camera.proj=m3_mat4_perspective(50,1,.1f,40);
    m3_lighting_init(&camera.lights);
    m3_lighting_set_ambient(&camera.lights,M3_VEC3(.18f,.18f,.18f));
    m3_lighting_add_directional(&camera.lights,direction,M3_VEC3(.8f,.8f,.8f));
    for (int pass=0;pass<2;pass++) {
        if (pass) m3_renderer_set_shadow(r,b,0,NULL,NULL);
        r->begin_frame(b,&camera);
        for (int i=0;i<2;i++) r->submit(b,&camera,&draws[i],geometries[i],shader);
        r->end_frame(b,&camera);
        const char* path=pass ? (argc>2 ? argv[2] : "unshadowed.ppm") : (argc>1 ? argv[1] : "shadow.ppm");
        if (!m3_software_write_ppm(b,path)) goto cleanup;
        printf("Wrote %s\n",path);
    }
    result=0;
cleanup:
    r->destroy_depth_target(b,target);
    r->destroy_shader(b,shader);
    for (int i=0;i<2;i++) {
        r->destroy_geometry(b,geometries[i]);
        m3_material_destroy(mats[i]); m3_mesh_destroy(meshes[i]);
    }
    m3_software_destroy(b);
    return result;
}
