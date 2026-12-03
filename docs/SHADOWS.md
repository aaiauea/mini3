# Directional shadow maps

Mini3 supports conventional depth shadow maps with comparison-result PCF.
The API is renderer-independent (`m3_shadow.h`, optional callbacks appended to
`m3_renderer_interface`). No scene, frame, material or light layout changes are
required. Shadows are opt-in; without `set_shadow`, the old lighting path remains.
Existing custom backends can leave the new callbacks NULL; convenience wrappers
return NULL/false for unsupported operations. Rebuild consumers: extending a C
vtable is source-compatible with zero/designated/short aggregate initialization,
not a guarantee of binary compatibility with precompiled structs.

## Native usage

Resources belong to the backend that created them. Geometry and shader resources
are reused for both passes. A map is a distinct depth-only render target, **never
the camera z-buffer**. Example (check each allocation / boolean result):

```c
m3_shadow_config shadow;
m3_shadow_config_init(&shadow); /* disabled, 512px, bias .001, radius 1 */
shadow.enabled = true;
shadow.resolution = 1024;
shadow.bias = .002f;
shadow.pcf_radius = 1;          /* 3x3; 0 = hard comparison, up to 4 = 9x9 */
m3_shadow_directional(&shadow,
    M3_VEC3(3,6,4),             /* eye in world space */
    M3_VEC3(3,6,4),             /* surfaces TOWARD light, same as lighting */
    -6,6,-6,6,                 /* light-view XY bounds */
    .1f,20);                   /* positive near/far distances from eye */
void* map = m3_renderer_create_depth_target(renderer, backend, shadow.resolution);

/* Light pass: choose which geometry casts by which draws you submit. */
m3_frame light_frame = {0};
light_frame.view = shadow.view;
light_frame.proj = shadow.proj;
m3_renderer_set_depth_target(renderer, backend, map);
m3_renderer_begin_frame(renderer, backend, &light_frame);
/* submit casting draws with the SAME geometry/shader handles as camera draws */
m3_renderer_end_frame(renderer, backend, &light_frame);

/* Camera pass: restore camera target BEFORE binding map for sampling. */
m3_renderer_set_depth_target(renderer, backend, NULL);
m3_renderer_set_shadow(renderer, backend, 0, map, &shadow); /* directional[0] */
m3_renderer_begin_frame(renderer, backend, &camera_frame);
/* submit visible draws */
m3_renderer_end_frame(renderer, backend, &camera_frame);

/* Disable: pass NULL, or rebind a config with enabled=false. */
m3_renderer_set_shadow(renderer, backend, 0, NULL, NULL);
m3_renderer_destroy_depth_target(renderer, backend, map);
```

`set_shadow` copies config and borrows the map. It does not render a pass, infer
a scene, or automatically synchronize the lighting direction. Set the light's
direction consistently with `m3_shadow_directional`. Repeat a pass when casters or
the light move; cached maps need not be regenerated for camera movement alone.

- Maps are square, resolution 1..8192 (also limited by GPU `MAX_TEXTURE_SIZE`).
  Resolution changes require a new target and a matching config.
- Target creation, destruction, binding and shadow changes happen **between**
  frames. Mid-frame mutation is rejected (void destruction is ignored).
- Each `begin_frame` clears **only** the currently bound target. Binding a target
  does not clear it. Newly allocated maps are empty/lit.
- A depth-only pass still submits a normal shader handle. The software backend
  bypasses shading/color writes; WebGL uses the existing shader/draw machinery
  with shadow/texture sampling disabled and no color attachment.
- Multiple targets can coexist; each of four light slots can borrow a different
  target, or share one. Rendering an already-bound shadow map again is safe:
  depth-only passes never sample shadows. Binding an active writer with
  `set_shadow` is rejected. Restore the camera before binding a completed map.
- Destruction detaches all references to that map and restores the camera if it
  was active. Backend destruction releases all remaining targets. NULL/stale or
  foreign handles are rejected/ignored. As with other opaque resources, handles
  must not be reused after destruction (an allocator can recycle addresses).
- Ambient stays unshadowed. Visibility attenuates only the corresponding
  directional contribution. Flat normals stay per-face; Gouraud directional
  contributions stay vertex-lit/interpolated, with **per-fragment** visibility.
  Texture/diffuse/vertex-color modulation and opaque behavior are preserved.

See the complete runnable [`shadow_native`](../examples/shadow_native/main.c):
`make shadow-demo` writes `shadow.ppm` and `unshadowed.ppm`. CMake builds the same
example. Bias is tuned for that example's light volume and sloped surfaces.

## Comparison and PCF contract

Matrices use existing OpenGL conventions: right-handed, column-major,
`proj * view * model`, NDC Z in [-1,1]. World positions are interpolated
perspective-correctly for shadow evaluation, independently of legacy Gouraud
color interpolation. Fragments outside light XYZ projection or behind it are
fully lit. The CPU reference stores top-origin NDC depths; GL stores native
bottom-origin normalized depth. Both compare normalized depths using:

```
receiver_depth - bias <= nearest_caster_depth
```

Bias is nonnegative, in normalized [0,1] **depth units**, not world units. It must
be tuned to light volume, map resolution and surface slope: too small gives
acne, too large separates the shadow from its caster (peter-panning). No automatic
slope/normal bias is implemented.

PCF averages comparisons, not depths. Default radius 1 samples a 3x3 box at
integer texel offsets around the nearest texel (`floor(uv * size)`, with the
projection's exact upper boundary selecting the last texel). Taps outside the
map count as lit, not repeated/clamped occluders. Radius 0 is one comparison.
`m3_shadow_visibility` is the allocation-free CPU reference; GLSL implements the
same policy using nearest `texelFetch`, not hardware depth interpolation.

### Hot paths: prepare once, evaluate per fragment

`m3_shadow_visibility` validates the configuration and recomputes `proj * view`
on every call, which is correct but wasteful per fragment: a bound
configuration is immutable while the backend holds it. `m3_shadow_prepare`
validates and combines once; `m3_shadow_visibility_prepared` then evaluates
fragments without re-validating or re-multiplying, with bit-identical results.
The software backend prepares each binding when it is attached via `set_shadow`
and evaluates the prepared form per fragment; custom backends with per-fragment
shadow evaluation should do the same. A NULL, invalid or disabled configuration
prepares an always-lit form.

## Backends and scope

- **Software:** the existing `sw_submit` transforms, barycentrics, depth
  interpolation and LESS test write either camera depth or a dedicated depth
  array. No second rasterizer. The camera's original depth behavior is preserved.
  Depth-only passes additionally reject fragments outside NDC Z. The rasterizer's
  existing lack of full triangle/near-plane clipping remains; directional
  orthographic shadow passes have constant positive W.
- **WebGL2 JS mirror:** independent DEPTH_COMPONENT24 textures and checked
  depth-only framebuffer objects, with native clipping/rasterization/LESS test.
  Allocation returns null if unsupported/incomplete. Targets, viewport and
  sampling bindings are selected explicitly; both shader modes evaluate PCF in
  fragments. As before, this mirror **lights only directional[0]**, so only slot
  zero affects its pixels; slots 1..3 can hold/validate maps for future expansion.
  C/software honors all four. The JS implementation is not a C/wasm binding.
- **Mock:** native target ownership/state validation shared with software;
  allocation/bind/pass/submit/destruction metrics, no GPU or pixel rasterization.
  `reset` clears records without losing live target state.

No cascades, point lights/cubemaps, automatic light-volume fitting, transparent
casters, or advanced soft shadows. Casting is selected by the explicit light-pass
submission list, not new scene flags. Generic depth targets and independent map
bindings leave room for future cubemap face passes without core GPU concepts.

## Verification

`test_shadow.c` covers validation, allocation/lifecycle, orthographic transforms,
nearest light depth, bias, exact comparisons, PCF radii/borders/outside coordinates,
multiple targets and light slots, camera color/depth preservation, flat/Gouraud
integration, bit-identical disabled output, perspective-correct fragment
coordinates on a tilted receiver, mock state and unsupported legacy backends,
and prepared-form equivalence with a pre-refactor reference oracle across resolutions,
biases and PCF radii.
`make test-webgl2` adds real shader/FBO/depth/PCF pixel-readback checks (see
[setup](WEBGL2_DEMO.md#automated-webgl2-tests-optional-development-dependencies)).
