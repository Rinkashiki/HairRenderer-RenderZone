# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Configure (from repo root)
mkdir build && cd build
cmake ..

# Build (from build/)
cmake --build .

# With Ninja (recommended)
cmake -G Ninja .. && ninja
```

Prerequisites: Vulkan SDK 1.3.* (with VMA and Shaderc), CMake, Git LFS (resources stored via LFS). C++17.

## Architecture Overview

This is a **Vulkan strand-based hair renderer** built on top of a custom Vulkan engine (`ext/Vulkan-Engine/`). The application (`src/`) links against the engine as a library.

### Two-Layer Structure

- **Application layer** (`src/`): `ZoneRenderer` (in `application.h/cpp`) orchestrates the lifecycle — scene setup, camera, lights, materials, neural hair loading. GUI lives in `gui.h/cpp`. Hair-specific asset loading in `hair_loader.h/cpp`.
- **Engine layer** (`ext/Vulkan-Engine/`): Contains the renderer, render passes, materials, RHI (Graphics/), resource management, and shader system. Headers in `include/engine/`, implementations in `src/`.

### Renderer — Forward Pipeline

The renderer is **forward** (not deferred). The `ForwardRenderer` (`systems/renderers/forward.h/cpp`) defines this pass sequence:

| Index | Pass | Type | Purpose |
|-------|------|------|---------|
| 0 | `SHADOW_PASS` | Variance shadow map | Per-light shadow maps |
| 1 | `HAIR_SCATTER_PASS` | Compute | Hair scattering LUT |
| 2 | `HAIR_VOXELIZATION_PASS` | Compute | Hair volume density |
| 3 | `FORWARD_PASS` | Rasterization (MSAA+MRT) | Main scene rendering |
| 4 | `SSAO_PASS` | Post-process | Ambient occlusion + thickness |
| 5 | `SSS_PASS` | Post-process | Subsurface scattering |
| 6 | `BLOOM_PASS` | Post-process | Physically-based bloom (Jimenez 2014) |
| 7 | `DOF_PASS` | Post-process | Depth of field (always runs; UBO flag = passthrough) |
| 8 | `TONEMAPPIN_PASS` | Post-process | HDR tonemapping (always offscreen) |
| 9 | `OUTLINE_MASK_PASS` | Rasterization (1×) | Selected object → RG8 mask (covered / visible) |
| 10 | `OUTLINE_PASS` | Post-process | Tonemapped image + selection outline; **presents** unless FXAA is on |
| 11 | `FXAA_PASS` | Post-process | Optional software AA (`softwareAA`; currently unreachable from either CLI) |

**Selection outline (`outline_pass.{h,cpp}`, `shaders/misc/outline_*.glsl`).** `OutlineMaskPass`
draws every mesh with `Object3D::is_selected()` (or the marker mesh of a selected light) into a
single-sample RG8 mask with its own depth buffer: R = covered, G = visible (fragment depth ≤ the
forward pass's resolved `LinearDepth`, compared linearised with a small relative tolerance — that
attachment holds `gl_FragCoord.z` and is cleared to 1.0). Strand geometry goes through a geometry
shader that widens each segment to a ~5 px quad so a groom masks as one shape. `OutlineCompositePass`
(a `PostProcessPass`) copies the tonemapped image with `texelFetch` and adds an anti-aliased ring
(push constants: colour, width, occluded opacity) — solid where visible, faint where occluded. With
nothing selected it is a plain copy, so ZoneExporter output is unaffected. Runtime knobs:
`ForwardRenderer::{set,get}_outline_{enabled,color,width,hidden_alpha}` (the viewport toolbar's `...`
popup).

Hair rendering uses the forward path because hair fibers benefit from hardware MSAA — TAA is insufficient for fine strands.

**Hair shadowing (deliberate setup, see `hair_strand_epic.glsl` + `variance_shadow_pass.cpp`):** the hair is **not** rendered into the variance shadow map, and its **voxel cone-trace self-shadow is disabled**. Both produced dark, light-dependent streaks/wedges on the hair (hair-as-lines self-shadow acne in the VSM; coarse-256³ path-integral wedges in the voxel cone trace). The hair now takes occlusion from the smooth VSM `solidOcclusion` **only** — so the head/body still shadow the hair, but hair-on-hair self-shadow is off. Trade-offs / how to restore: hair no longer casts a shadow-map shadow onto the face/body (re-add via VSM receiver-bias tuning), and hair-on-hair self-shadow needs a higher-resolution hair voxel volume (e.g. 512³) before the voxel path can be re-enabled cleanly. `computeHairShadow`/`hairShadow`/`computeHairShadowCone` remain defined but uncalled.

### Screen-space SSS (leaf version)

`SSS_PASS` runs `shaders/misc/ssss.glsl`, which is currently written for **leaves only**:
multiple scattering only — the forward pass's diffuse-irradiance MRT is blurred with Burley's
normalized diffusion profile (64 taps importance-sampled for d = 1 in `SSSPass::generate_samples`,
IGN-jittered, laid out in the view-space XY plane and reweighted by the real 3D distance) using one
**global per-channel** scatter distance `d = scatterDistance.rgb · maxScatter`, the same split as
`ssss_humans.glsl` (LUT colour × `maxScatter`). The colour is `renderer.sss_scatter_distance` →
`ForwardRenderer::set_sss_scatter_distance` → `SSSPass::m_scatterDistance` → the UBO's `vec4
scatterDistance` (**appended after `invProjection`** so the skin shader's layout is untouched); the
scale is `renderer.sss_max_scatter` → `set_sss_max_scatter` → `SSSPass::m_maxScatter` → the UBO's
`maxScatter` (shared slot with the skin shader). Both are deferred until the passes exist, and both are
meant to be optimised by inverse rendering. Renderer panel: **Scatter Distance** (colour picker) +
**Max Scatter** (float). Defaults: colour `[1,1,1]`, max scatter `0.05`. Taps are importance-sampled
for the widest channel and each channel is reweighted and normalised separately, as in the skin shader.
The reflected (`outDiffuseIrr`) and transmitted (`outBackIrr`) Lambert irradiances are blurred
**separately** by `blurIrradiance()`, the transmitted one with the kernel radius × `SCATTER_FACTOR`
(shader constant in `ssss.glsl`, > 0, default 2.0: light that crossed the blade travelled further
inside it); the two results are added (2 × `sampleCount` taps per pixel).
No single-scattering term (the thin-surface BSDF's transmission covers light through the blade)
and no thickness / scatter LUT. The skin version (thickness-indexed LUT + single scattering from
`outBackIrr`) is parked as `misc/ssss_humans.glsl`; `SSSPass`'s bindings/UBO were left unchanged
so it is a drop-in swap of the path in `SSSPass::setup_shader_passes`. Physically-based (skin)
pixels also go through the leaf shader now.

**Exact-reconstruction rule.** The pass computes `remainder = hdr − (albedo/π)·diffIrr` and swaps
the local diffuse for the blurred one, so a material that sets `outAlbedoMask.a > 0` must write an
`outDiffuseIrr` and `outBackIrr` with `(albedo/π)·(diffIrr + backIrr)` == exactly the diffuse it summed
into `outColor` (the pass computes `remainder = hdr − (albedo/π)·(diffIrr + backIrr)`). For leaves
`evalThinSurfaceBSDF(…, bsdf, inout vec3 diffuseIrr, inout vec3 backIrr)` accumulates per light the
reflected `weightDR·radiance·max(NoL,0)` into `diffuseIrr` and the transmitted
`weightDT·radiance·specTrans·max(−NoL,0)` into `backIrr` (shadow included); `leaf.glsl` adds the
ambient to `diffuseIrr` (`π·kdIrr·ao`, or `π·ambientColor·intensity·ao`).
Leaf pixels (`leaf` and `leaf_v2`) write mask 1, so they now also receive SSAO (the pass multiplies its output by AO).
Fog applied after shading breaks the rule.

### Adding a New Post-Process Pass

1. **Create the pass class**: Inherit from `PostProcessPass` (or `BasePass` for full control). See `postprocess_pass.h/cpp` for the simplest template — it takes a shader path, binds one input image, and draws a fullscreen quad (`m_vignette`).

2. **Write the shader**: Place in `ext/Vulkan-Engine/resources/shaders/`. Use the unified file format with `#shader fragment` directives. Shaders compile on the fly (no offline compilation needed).

3. **Register in `ForwardRenderer::create_passes()`** (`ext/Vulkan-Engine/src/systems/renderers/forward.cpp`):
   - Add an enum value to `RendererPasses`
   - Resize `m_passes` to accommodate the new slot
   - Instantiate the pass (see tonemapping/FXAA as examples)
   - Set the dependency table via `set_image_dependace_table()` — this links output images from previous passes as inputs

4. **Dependency table format**: `{iVec2(SOURCE_PASS_INDEX, FRAMEBUFFER_INDEX), {ATTACHMENT_IDS...}}` — this tells the engine which framebuffer attachments from a source pass to feed into the new pass via `link_previous_images()`.

5. **Default pass**: The last pass in the chain that renders to the swapchain must have `isDefault = true`. If inserting a pass before the current final pass, update which pass is the default.

### Render Pass Lifecycle (IBasePass)

Each pass implements four virtual setup methods called during `setup()`:
- `setup_attachments()` — declare render targets and subpass dependencies
- `setup_uniforms()` — create descriptor pool, layouts, and allocate descriptor sets
- `setup_shader_passes()` — build graphics/compute pipelines, link shaders
- `render()` — record command buffer for this pass

Resources flow between passes through the dependency table + `link_previous_images()`. There is **no render graph** — passes are manually sequenced.

### Shader System

- **No reflection** — descriptor layouts must be manually defined in C++ pass code
- **Unified files** — vertex + fragment in one `.glsl` file, separated by `#shader fragment`
- **Simple includes** — `#include utils.glsl` (non-recursive, declared in entry-point shader)
- **Nothing before the first `#shader` line** — `ShaderSource::read_file` sends lines to stage `-1`
  until it sees a directive, which crashes (`ss[-1]`). Put file-header comments after `#version`.
- **Include scripts** — reusable modules in `resources/shaders/scripts/` (BRDFs, lighting, camera, etc.)
- **On-the-fly compilation** via Shaderc — no offline `.spv` generation needed

### Key Engine Concepts

- **Resource Manager** (`core/resource_manager.h/cpp`): CPU-to-GPU data upload. Holds shared resources like `VIGNETTE` (fullscreen quad mesh used by all post-process passes).
- **Materials**: `HairEpicMaterial` for hair, `PhysicallyBasedMaterial` for head/eyes. Material classes define their own descriptor layouts and uniform buffers.
  - **`EyelashMaterial`** (subclass of `HairEpicMaterial`, type `HAIR_STR_EYELASH_TYPE`, scene JSON type `"eyelash"`): same params/uniforms/geometry as epic hair but routed to `shaders/forward/eyelash_strand.glsl`, which calls `evalEyelashBSDF` (in `epic_hair_BSDF.glsl`) instead of `evalEpicHairBSDF`. That variant wires up `R_power`/`TT_power`/`TRT_power`/`use_backlit` — which the epic path ignores — so eyelashes can be made less reflective (low `specular`/`R_power`) and more transmissive (higher `TT_power` + `use_backlit`) without affecting scalp hair. Any subsystem that special-cases epic hair (forward draw loop, VSM skip, hair voxelization, resource-manager voxel union, GUI widget) must test `IMaterial::is_epic_hair_family()`, not the exact type, or eyelashes drop out of it. It also carries a **lighting-model selector** — see "Eyelash Shading Models" below.
- **`AttachmentInfo` clear-value gotcha**: its constructor sets `clearValue.depthStencil.depth = 1`
  on the `VkClearValue` *union*, so every **colour** attachment built with it clears to **R = 1**
  (G/B/A from the argument). Harmless for passes that overwrite every pixel; a mask/accumulation
  target must reset `clearValue.color` after construction (see `OutlineMaskPass`).
- **`LeafMaterial`** (`leaf.h/cpp`, standalone `IMaterial`, type `LEAF_TYPE`, scene JSON type `"leaf"`): foliage material rendered by `shaders/forward/leaf.glsl`, which lights through `scripts/BRDFs/thin_surface_BSDF.glsl`: GGX + Lambert reflection, and GGX + Lambert transmission of the light mirrored through the blade. Own compact texture set (albedo, normal, roughness, AO at bindings 0–3) and own UBO layout (slots 1–6, documented in `LeafMaterial::get_uniforms`). Per-material **`spec_trans`** (vec3: the only control on how much back-face light passes through; reflection is independent of it) and **`diff_trans`** (diffuse/specular split of the transmitted light). Shadows are plain PCF on both faces. The IBL ambient (`computeAmbient` / `computeAmbientKdIrradiance`) samples along the **normal-mapped** normal when a normal map is bound (`mat3(camera.invView) * bsdf.normal`), else `v_modelNormal` — same in `leaf_v2.glsl`. Leaves are assumed **thickened** (geometry on both sides), so the shader does no two-sided normal flipping. `thin_surface_BSDF.glsl` and `schlick_smith_BRDF.glsl` define the same GGX helpers — never include both. **Parked experiment (unused, kept to revisit):** `computeShadowDiffused` in `shadow_mapping.glsl` (back-lit shadows blurred with Disney's diffusion profile, 16 importance-sampled taps on the tangent plane, per-pixel rotation; was driven by `scatter_distance`). The older `thin_surface_BSDF_experimental.glsl` was deleted 2026-12-01.
- **`LeafV2Material`** (`leaf_v2.h/cpp`, standalone `IMaterial`, type `LEAF_V2_TYPE` = 9, scene JSON type `"leaf_v2"`, SCENE.md §6.9): the per-face leaf BSDF of the 2026-11 spec ("Real-Time Leaf BSDF"), rendered by `shaders/forward/leaf_v2.glsl` through `scripts/BRDFs/thin_surface_BSDF_v2.glsl`. Lives **alongside** v1 (`leaf`) for comparison. One material = **one leaf face** (front and back are separate materials once an asset splits its faces into primitives). Reflection `(1 − E(μ_v)) c_r/π + f_s`; transmission `T ⊙ [(1 − w)(1 − E(μ_l))(1 − E(μ_v)) c_r/π + w·τ_dm]` (user decisions 2026-12-02): T tints both terms and is clamped to **[0, 1] per channel** (no longer the c_r-dependent energy clamp); the transmission directionality `w` (clamped to [0, 1]) blends diffuse (1 − w) and lobe (w) — a thin leaf scatters/absorbs less, so less diffuse (τ_dm unnormalized). GGX D and **Frostbite's `V_SmithGGXCorrelated`** (= height-correlated G2 / 4μ_lμ_v) are **shared** by `f_s` and `τ_dm`. Fresnel: `f_s` (and E) use Schlick with `F0` from the editable `ior`; `τ_dm` uses the **exact dielectric Fresnel** `F = (Rs + Rp)/2` (`tsv2_fresnelDielectric`, Walter et al.'s form as used by Dai — "for now", user decision 2026-12-02). Roughnesses are **perceptual** like every other GGX material in the engine (skin, `leaf`): `leaf_v2.glsl` squares them into α_r / α_t, and the BSDF + E table work in α. Params: `albedo` (c_r), `roughness`, `trans_roughness`, `relative_roughness` (α₂), `ior`, `transmittance` (T, [0, 1] per channel), `transmission_directionality` (w); same texture set/bindings as v1 (perceptual roughness map). UBO slots 1–7 documented in `LeafV2Material::get_uniforms`.
  - **E table.** `E(μ, α_r) = F0·A + B` comes from a 32×32 `const vec2` table in `scripts/BRDFs/leaf_albedo_lut.glsl`, **generated** by `tools/gen_leaf_albedo_lut.py` from the same D·V·F (no descriptor binding; IOR changes need no regeneration). Regenerate it whenever the reflection lobe's D/V/F change. `leaf_v2.glsl` must include `fresnel.glsl`, then the table, then the BSDF (non-recursive includes).
  - **τ_dm = τ_t^α₂ · τ_b^(1−α₂)** is Dai et al. 2009 Eqs. 4–11; the slab blend α₂ is the material's **`relative_roughness`** (UBO `dataSlot7.y`, default 0.5 = geometric mean; 1 = rough light-side face, 0 = rough viewed face; endpoints special-cased since `pow(0,0)` is undefined in GLSL), which Roth et al. (TGRS, Eqs. 9–28) reuse. **Roth's printed sign convention is wrong** (ω_o written with +z: taken literally his Eq. 26 makes τ_b ≡ 0) — **Dai is authoritative**: z₊ = light-side face = −n, i = l to the light, o = v to the viewer on the far side; Jacobian Eq. 5 uses the external `o`; τ_t's denominator uses external cosines, τ_b's uses `|i′·z₊|`; no η² factor. Fresnel transmittances = `1 − F` (exact Fresnel) at Dai's cosines `i·h_t`, `i′·z₊`, `i′·h_b`, `i·z₊`, with η for air→slab and 1/η for slab→air (TIR → F = 1). Dai's denominators make τ_dm **not exactly reciprocal** (~10% median, 35% max under l↔v; numpy reference check 2026-12-01).
  - **Screen-space SSS: on**, like v1 (mask 1, so v2 leaves also get SSAO). Exact-reconstruction rule holds: `diffuseIrr += (1 − E_v)·rad·NoL`, `backIrr += T(1 − w)(1 − E_l)(1 − E_v)·rad·|NoL|`, plus the ambient diffuse; `f_s` and `τ_dm` stay out of the blur.
  - **Ambient (2026-12-02):** diffuse only (no specular IBL in the engine, so no ambient f_s or lobe): reflection `(1 − E(μ_v))·c_r·irr(n)` + transmission `T·(1 − w)·(1 − E(μ_v))·c_r·irr(−n)`, both × material AO; one `(1 − E_v)`, no entry factor (sky light has no single direction). `irr` = the irradiance cubemap sampled directly (`rotationY(envRotation)`, × `ambientIntensity`; it stores E/π, so `c_r·irr` is Lambert radiance), or the flat `ambientColor × intensity` from both sides when IBL is off. SSS: `diffuseIrr += π(1 − E_v)·ao·irr(n)`, `backIrr += π(1 − E_v)·ao·T(1 − w)·irr(−n)`. Uses the normal-mapped normal when a normal map is bound.
  - **Not v2 yet (TODO in `leaf_v2.glsl`, PLAN.md):** the transmission shadow bias through the leaf thickness (spec open point 4; shadows are still v1's).
- **RHI** (`Graphics/` folder): Low-level Vulkan abstraction (device, swapchain, command buffers, images, descriptors). Should generally remain untouched.
- Uses classic `VkRenderPass` objects, **not** `VK_KHR_dynamic_rendering`.

### Viewport tools: selection, gizmo, outline (ImGuizmo)

Everything that lives *in* the 3D view is one app-layer widget, `ViewportWidget`
(`src/gui.{h,cpp}`), drawn every frame by the overlay — **not** inside a panel, so it
works whatever panels are open or collapsed:
- a floating **toolbar** (top centre, clamped between the EXPLORER and OBJECT PROPERTIES
  panels) shown while something is selected: Move/Rotate/Scale, World/Local, pivot
  Origin/Center, Snap + step, Focus, Undo/Redo, and a `...` popup (outline colour/width/
  occluded opacity, strand pick radius). Second line: selection name/kind + caveats;
- the **ImGuizmo** manipulator on the selection;
- **click-to-select** (CPU raycast, `src/picking.{h,cpp}`) and click-on-background to deselect.

**Selection has one source of truth:** `SceneExplorerWidget::set_selected_object(obj, reveal)`
(engine, `widgets.h`). It keeps `Object3D::is_selected()` in sync (the outline pass reads that),
highlights the Explorer row and scrolls it into view when the change came from the viewport.
`nullptr` deselects. Don't set `m_selectedObject` / `set_selected` directly.

**Hotkeys** (gated on `!io.WantCaptureKeyboard`, never mid-drag): `1/2/3` move/rotate/scale,
`X` world/local, `F` focus (frame the selection's world AABB, keep the view direction, and
re-seat the orbit centre via `Controller::set_orbital_center`), `Ctrl+Z` / `Ctrl+Y`
(`Ctrl+Shift+Z`) undo/redo, **hold `Ctrl` while dragging to invert Snap**. `Esc` deselects if
something is selected, otherwise quits (`application.h::keyboard_callback`). The camera keeps
**W/A/S/D + Q/E + R**; camera mouse-look is suppressed while `ImGuizmo::IsUsing() || IsOver()`.

**Picking** (`picking::pick`) casts the ray from the engine projection directly (Vulkan y-down
NDC, depth 0..1 — no flip needed) against every *effectively* active mesh:
- triangles: Möller–Trumbore in object space (so `t` stays in world units), against the
  **deformed** CPU vertices when present (`GeometricData::deformedVertexData`), else the rest
  vertices with an AABB pre-test (rest bounds are wrong for deformed geometry);
- strands (`IMaterial::is_strand_type`, index pairs = LINE_LIST): ray-vs-segment in world space
  with a constant **pixel** tolerance (default 4 px); surface-bound hair uses
  `HairBinder::current_vertices()` (the reconstructed strands; the geometry's CPU copy is the groom);
- a light's marker mesh returns the light. Nearest hit wins.
A click is press+release with ≤ 4 px of drag (`io.MouseDragMaxDistanceSqr`) that started outside
ImGui windows and the gizmo — left-drag still orbits. ~13–17 ms per click on maria (1.3 M hair
segments, brute force); fine for clicks, too slow for per-frame hover.

**Per-type gizmo rules** (`ViewportWidget::gizmo_target` / `op_allowed`): meshes get every op;
point/spot lights translate only; a directional light translates (dummy/shadow position) and
**rotate aims it** — the gizmo is a frame whose +Z is `get_direction()`, kept across a drag
(`m_lightFrame`) so the rings don't re-roll, and an arrow shows the light's travel direction; the
camera gets no gizmo; a selected light marker mesh manipulates its light. Bound hair shows
"bound to <head> — re-Bind after moving" (moving it offsets it from the scalp).

**Undo/redo** (`TransformHistory`, 128 entries) records `TransformState` (parent, TRS, directional
light direction). The widget watches the selected object: while the user interacts (any ImGui item
active or the gizmo in use) a change marks the edit; when the interaction ends the before/after pair
is pushed. So gizmo drags, Properties fields and the binding sliders all coalesce into one entry per
interaction, and non-user changes (light orbit `L`, a re-bind's reparent) only move the baseline.
Undo/redo re-selects the affected object.

**Integration seam.** `GUIOverlay::render()` does `NewFrame → BeginFrame → viewport widgets →
panels → Render`; viewport widgets are registered with `GUIOverlay::add_viewport_widget()`
(engine, `gui.h`) and own their ImGui windows. That, `ImGuizmo::BeginFrame()` and the
`SceneExplorerWidget` selection API are the only engine couplings.

**Gotchas handled (don't regress these):**
- **Euler order — never use `ImGuizmo::DecomposeMatrixToComponents` for write-back.** It assumes
  `Rz·Ry·Rx`, while `Object3D::get_model_matrix()` composes `T·Rx·Ry·Rz·S`. Writing its angles back
  rewrote every multi-axis rotation on every changed frame (max matrix error 0.97 measured) — this
  was the "gizmo does weird movements" bug (2026-09-28); the characters' 180° Y rotation made it
  near-constant. `transform_utils::decompose` (`src/transform_utils.h`) decomposes in engine order
  and picks, among equivalent Euler triples, the one closest to the current angles (no
  0/180/0 ↔ 180/0/180 flips; continuous across a drag; ±90° gimbal keeps the previous Z).
- **Vulkan Y-flip.** `Camera::get_projection()` carries `m_proj[1][1] *= -1`; ImGuizmo expects a GL
  projection, so the widget undoes the flip on a *copy* before `Manipulate`.
- **World ↔ local.** `Manipulate` works in world space; the widget applies the gizmo's world-space
  **delta** (`gizmoAfter · inverse(gizmoBefore)`) to the object's real world matrix, then converts
  with `inverse(parent->get_model_matrix())` before decomposing.
- **Pivot "Center" is the default** — assets here often sit far from their origin (a groom is ~33
  units off, maria's origin is at her feet), so an origin pivot is usually off-screen. It is
  **non-destructive** (only where the gizmo draws/pivots; union of `Geometry::get_properties()`
  bounds, helper `mesh_geometry_center_local`); ignored for non-mesh targets.

**Key files:** `src/gui.{h,cpp}` (`ViewportWidget`, `TransformState`, `TransformHistory`),
`src/picking.{h,cpp}`, `src/transform_utils.h`, `src/application.h` (Esc + input gate),
`ext/Vulkan-Engine/include/engine/tools/{gui.h,widgets.h,controller.h}` (viewport-widget hook,
selection API, orbit centre), `ext/Vulkan-Engine/{include/engine/core/passes/outline_pass.h,src/core/passes/outline_pass.cpp}`,
`ext/Vulkan-Engine/resources/shaders/misc/outline_{mask,mask_strand,composite}.glsl`, and the
vendored `ext/Vulkan-Engine/thirdparty/imguizmo/` (compiled into the imgui target).

### Asset Loading

All loading goes through `Tools::Loaders::load_3D_file()` (`ext/Vulkan-Engine/src/tools/loaders.cpp`), which dispatches by file extension:

| Format | Extension | Library | Use |
|--------|-----------|---------|-----|
| OBJ | `.obj` | tinyobj_loader | Generic meshes (engine built-ins, lights) |
| PLY | `.ply` | tinyply | Head, eye, and neural-hair meshes |
| HAIR | `.hair` | Custom binary | Strand hair geometry |

`FBX` is defined in `common.h` but **not implemented**.

**Hair loading** has two paths:
- **Standard strands** (`.hair`): `load_hair()` reads the custom binary format (4-byte `"HAIR"` signature, header, packed point/segment arrays). Converts strand segments to triangulated geometry with tangents.
- **Neural hair** (`.ply`): `hair_loaders::load_neural_hair()` (`src/hair_loader.cpp`) parses PLY with tinyply, then applies strand-aware processing (100 verts/strand, tangent = direction to next vertex, random per-strand UV/color).

`load_3D_file()` accepts an `asynCall` flag (default `true`). Most loads in `application.cpp` pass `false` (synchronous). Neural hair is detached onto its own `std::thread`.

Loaded data flows: `Vertex[]` + `uint32_t[]` → `Core::Geometry::fill()` → `Core::Mesh::push_geometry()` → scene.

### Self-Contained Character GLBs (baked materials)

Character `.glb` files can carry their **own materials and textures** so the scene JSON only needs overrides (or nothing). The character GLBs (`nadia`, `alex`, `maria`, `javi`) are **baked** this way; their scene JSONs no longer declare `material` / `extra_materials` / `primitive_materials` for the character mesh.

**How a material is stored in the GLB (hybrid):**
- **Standard glTF slots** — baseColor, metallic-roughness, occlusion, normal, and factors — are written so the GLB opens sensibly in any glTF viewer. Roughness + Metallic + AO live in a single **ORM** image (R=occlusion, G=roughness, B=metallic), as glTF requires.
- **The full engine material block** is written verbatim into each glTF material's `extras.vkfw_material` (a JSON string — the same schema `build_pbr` consumes). Texture references are `$GLB[<image name>]`, or `$GLB[<image>:<r|g|b|a>]` for one channel of a packed atlas. **The engine reads this block**; the standard slots are decoration for external tools.

**Packed atlases (ORM / CS) cost one texture, not one per channel.** The characters ship two packed maps: **ORM** (R=AO, G=roughness, B=metallic) and **CS** (R=curvature, G=scattering). A `$GLB[<image>:<channel>]` reference in a slot the shader can swizzle — roughness, metallic, occlusion, curvature, scattering — resolves to the **whole** decoded image, shared by every slot that names it; the channel index travels to the GPU instead. `PhysicallyBasedMaterial` packs the five 2-bit indices into `dataSlot10.y` (`packedChannels` in `physically_based.glsl` — the old unused `_slot10_pad`, so the UBO layout is unchanged), and each sample site reads `texture(tex, uv)[channel]` rather than `.r`. Result: ORM + CS = 2 decoded 8K textures instead of 5 (~537 MB vs ~1.34 GB of VRAM per character). Slots that *can't* swizzle fall back to the old behaviour — unpack the channel into its own replicated grayscale texture. Un-suffixed references and loose single-channel maps are unaffected (channel defaults to R).

Source paths accept the same suffix, so a non-baked scene JSON can point straight at a packed map: `"roughness_texture": "textures/alex/T-Alex-ORM.png:g"`. `resolve_texture` caches loose paths per mesh, so the atlas is read once there too.

**Loader layering (per material slot, low→high priority)** — see `scene_loader.cpp::assemble_baked_materials`:
1. glTF standard fields
2. `extras.vkfw_material` (the baked base)
3. scene JSON `material` / `extra_materials[i]` — merged over the base via `merge_patch` (**JSON wins per key**)

So the final material equals the JSON wherever the JSON sets a field, and the GLB fills the rest. This makes it **fully backward-compatible**: an unbaked GLB (only baseColor, no `extras`) + a JSON that defines the whole material renders exactly as before (the loader takes the unchanged non-baked path when no geometry carries a baked block). A baked GLB + a slimmed JSON renders identically because the baked block holds the same params and the same (verbatim) texture bytes.

**Geometry→slot mapping.** With `primitive_materials` present the loader uses it (legacy behaviour preserved); otherwise each geometry uses **its own glTF material index** as the slot, so a fully-slimmed scene needs no slot mapping. The baker bakes each glTF material with the block of whatever JSON slot it resolved to, so multi-material characters (e.g. Javi's hearing-aid parts) reconstruct correctly without `primitive_materials`.

**Bake recipes — `tools/bake_recipes/<character>.json`.** Once a scene is slimmed its materials live only in the GLB, so there is nothing left for the baker to read. The recipes are the re-bakeable **source of truth** for each character's material: a small JSON holding just `material` / `extra_materials` / `primitive_materials`, with texture paths pointing at the loose maps under `resources/textures/<char>/`. Edit a recipe, re-run the baker, and the GLB is regenerated — this is how you iterate on a character's materials now.

**Baker — `tools/bake_glb_material.py`** (needs `pygltflib` + `Pillow`):
```bash
# Re-bake a character from its recipe (the normal path today).
# --in-glb must be the UNBAKED original: baking appends images, so baking on top of a
# baked GLB would strand the old ones as orphaned buffer data (the baker refuses unless --force).
git cat-file blob 286078a~1:resources/models/nadia/nadia.glb > /tmp/nadia.orig.glb
python tools/bake_glb_material.py resources/scenes/nadia.json \
    --materials tools/bake_recipes/nadia.json --in-glb /tmp/nadia.orig.glb --inplace

# First-time bake of a scene that still declares its materials (also slims the scene JSON):
python tools/bake_glb_material.py resources/scenes/nadia.json --inplace
# Safe dev output (writes <glb>.baked.glb + <scene>.baked.json, originals untouched):
python tools/bake_glb_material.py resources/scenes/nadia.json
```
It reads the material blocks (recipe if `--materials`, else the scene's `material` / `extra_materials` / `primitive_materials`), embeds the referenced PNGs (original bytes, verbatim — identical pixels), passes pre-packed atlases through as-is while still auto-repacking separate O/R/M maps into an ORM, writes the standard slots + `extras.vkfw_material`, and emits the slimmed scene. Re-runnable. Texture paths in a recipe are used **only at bake time**, but keep their on-disk case exact (several maps are `.PNG`) so re-baking works on Linux too.

**Size note.** These characters use 8K skin maps, so a baked GLB is large (~335–380 MB vs ~21 MB). This is inherent to the source textures (full-res verbatim embedding was chosen for pixel-identical results). `*.glb` under `resources/` is **Git-LFS tracked** (`.gitattributes`) — commit the baked GLBs through LFS, not as plain blobs. Because the maps are baked into the GLB, the **ZoneExporter distributable does not ship the loose `resources/textures/<char>/` folders** (they'd be ~1.2 GB of duplicated bytes) — see the `install(DIRECTORY … resources/textures … PATTERN "<char>" EXCLUDE)` rule in `CMakeLists.txt`.

**Key files:** `tools/bake_glb_material.py` (baker) + `tools/bake_recipes/*.json` (material source of truth), `ext/Vulkan-Engine/src/tools/loaders.cpp` (`load_GLB` + `GLBMaterialAux` + `load_PNG_from_memory`; `SetImagesAsIs` keeps the 8K maps raw and they're decoded on demand), `ext/Vulkan-Engine/include/engine/tools/loaders.h` (`GLBImage` / `GLBMaterialAux`), `src/scene_loader.cpp` (`GLBTexCtx`, `resolve_texture` `$GLB[...]` + channel resolution, `assemble_baked_materials`), and for packed atlases `ext/Vulkan-Engine/{include/engine/core/materials/physically_based.h,src/core/materials/physically_based.cpp}` (`set_*_channel` → `dataSlot10.y`) + `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` (`packedChannels`).

### Teeth / Mouth Model Pipeline (`tools/rig_teeth_glb.py`)

The characters carry a shared, textured mouth model (upper/lower teeth, teeth
interior, mouth cavity, tongue, uvula — maps in `resources/textures/teeth/`)
that replaces the flat-colored SMPL-X teeth. It is placed in Blender and
re-exported, then **must** go through `tools/rig_teeth_glb.py` before baking —
a raw Blender export does not work in this engine for four independent reasons:

1. **No skinning.** The mouth meshes come out as plain static nodes under the
   armature root, so they would never follow the jaw. The script injects
   100%-weight skinning through the face's skin: `*Lower*` + Tongue → `jaw`,
   `*Upper*` + Uvula → `head` (SMPL-X joint names; override with `--jaw/--head`
   or per node with `--bind NODE=jaw|head`).
2. **Node transforms are ignored.** `load_GLB` iterates `gltf.meshes` directly and
   never applies node TRS, so the mouth's node offset is baked into its vertices
   (relative to the face node).
3. **`geometry[0]` must be the face.** `Mesh::advance_animation`,
   `BoundingSphere::setup`, `attach_animation` and the hair binder all take the
   first geometry as "the head". Blender lists the mouth meshes first; the script
   reorders. Getting this wrong shows up as hair not rendering / wrong bounds.
4. **Cavity shells.** `MouthCavity_*` and `Teeth_Interior_*` are authored with
   inward-facing normals and are only meant to be seen from inside (Blender:
   backface culling on). The script detects them (fraction of inward triangles,
   `--cavity-threshold`) and gives them their own glTF material so the bake can
   set `"culling": "front"` on that slot (see SCENE.md). Face culling is off by
   default for every material, so without this they render both sides.

The script also drops the invisible `GumsAttachmentOverlay_*` helpers, strips
Blender's re-embedded images and compacts the buffer (277 MB → 17 MB), orders
materials `0=face, 1=teeth, 2=cavity`, and rewrites the character's bake recipe
(`material` = face, `extra_materials` = [teeth, cavity], `primitive_materials`).

**Per-character workflow:**
```bash
# 1. Blender: open <char>.glb, import the teeth model, place it, export with defaults
#    (keep the raw export OUT of resources/ — it is not committed).
# 2. Rig + update recipe
python tools/rig_teeth_glb.py <export.glb> --out /tmp/<char>.rigged.glb \
    --recipe tools/bake_recipes/<char>.json
# 3. Bake (self-contained GLB, slim scene unchanged)
python tools/bake_glb_material.py resources/scenes/<char>.json \
    --materials tools/bake_recipes/<char>.json --in-glb /tmp/<char>.rigged.glb --inplace
# 4. ZoneRenderer → HAIR BINDING panel: re-seat + Bind + Save every groom.
#    The head's topology changed, so the old .hbnd sidecars point at the wrong
#    triangles (the loader only validates a sidecar against the hair, not the head).
```
Step 4 cannot be automated from the scene JSON's hair transforms — the new
face sits slightly differently, so a scripted bind lands ~0.06 head-units off
the scalp (hair inside the body). The GUI's Save/Load honour a scene's declared
`binding` path, so a test scene with its own sidecars won't overwrite another's.

**Engine fixes that came out of this (both pre-existing gaps):** `load_GLB` now
reconstructs **sparse accessors** (Blender exports morph-target deltas sparse;
`bufferViews[-1]` used to be read → memory corruption, crash at load), and
`load_texture` matches file extensions case-insensitively (`.PNG` was
silently rejected). Both in `ext/Vulkan-Engine/src/tools/loaders.cpp`.

**Status:** all four characters converted (2026-09-16); hair sidecars for `javi`,
`maria`, `nadia` (and alex brows/lashes) re-bound in the GUI afterwards.
Teeth re-seated in all four (2026-09-17, Blender re-export →
same rig+bake pipeline; face topology unchanged so no re-bind was needed). A
re-export of an already-rigged GLB goes through the script unchanged — it
re-skins the mouth meshes by name and strips Blender's re-embedded images.

**Small placement nudges — skip the round trip.** `tools/offset_glb_meshes.py`
translates the vertices of named mesh nodes *inside a baked GLB*, in place
(POSITION data + accessor `min/max`; everything else byte-identical):
```bash
python tools/offset_glb_meshes.py resources/models/*/*.glb --offset 0 0.005 0   # +5 mm up
```
Default mesh set = the 8 mouth parts; `--meshes`, `--out`, `--dry-run`
available. Axes are glTF's (+Y up = Blender +Z; the GLBs carry no node
rotations). It is exactly what moving the object in Blender does, because the
mouth meshes are 100 %-weight skinned and rest-pose `joint × IBM` is the
identity; morph deltas are unaffected. Used 2026-09-18 to raise the teeth
0.005 on all four characters. Note that the Blender scene is now 0.005 behind
the GLBs — re-apply the nudge if the mouth is ever re-exported from Blender.

**LFS gotcha when re-baking.** `.gitattributes` matches `*.png` *and* `*.PNG`
(the uppercase rule was added 2026-09-17; before it, the `*BentNormal.PNG` maps
were committed as raw 133-byte pointer blobs). If a recipe texture is an
un-fetched LFS pointer the baker embeds those 133 bytes **silently** — the only
symptom is a GLB ~65 MB smaller than expected. Check with `git lfs ls-files`
(`-` = not fetched) before baking; the previous baked GLB in `.git/lfs/objects/`
holds every map verbatim, so a missing one can be recovered from there and
verified against the pointer's sha256.

### Shadow-map biasing (classic PCF path)

Scene lights default to `BASIC_SHADOW` (nothing calls `set_shadow_type`), so the
forward path samples the `SHADOW_PASS` output as a plain 3×3 PCF map — the VSM
moments it writes are only consumed by the hair shaders. Two things decide whether
close contact shadows (teeth behind lips, ~1 cm) survive:

- **`shadow_near`** — the constant `shadow_bias` is in NDC depth, and perspective
  depth precision at the receiver is `near / dist²`. The character scenes had
  `0.1` with the key ~12 units away, which turned `shadow_bias: 0.0002` into a
  ~0.27-unit (2.7 cm at scale 10) dead zone behind every occluder. They now use
  `shadow_near: 1.0` (10× finer). Moving the teeth back to escape the dead zone was
  the wrong knob — fixed 2026-09-17.
- **Receiver-side biasing** — with the finer map the 3×3 kernel exposed slope
  acne (per-triangle uniform darkening on surfaces tilted from the light: the
  taps one texel over sit closer to the light by `texel·tanθ`). `computeShadow`
  now has a 6-arg overload (`shadow_mapping.glsl`) that offsets the receiver in
  **world space** along the normal (`texel·reach·sinθ`) and toward the light
  (`texel·reach·tanθ`, clamped), with the texel footprint derived from
  `light.viewProj` and the map size, so it scales with distance/fov/resolution.
  `physically_based.glsl` calls it with the world normal and a world-space `L`
  (via `camera.invView`); `hair_card`/`composition` still use the 4-arg form.

### Eyelash Shading Models (under evaluation)

Four competing eyelash lighting models live behind **one** pipeline, selected per
material by `EyelashMaterial::Variant` (scene JSON `"variant"`, 0–3). One shader
with a switch — not four shader files — so every model can be compared **in the
same frame under identical lighting**, and so a model can be flipped live in the
GUI without a rebuild. This is deliberately temporary: once a winner is picked the
losers get deleted and the selector collapses away.

| `variant` | Model | Where it lives |
|-----------|-------|----------------|
| 0 | **Baseline** — the original `evalEyelashBSDF` Marschner lobes | `epic_hair_BSDF.glsl` |
| 1 | **Matte fiber** — no R/TRT/env-sheen; wrapped fiber diffuse + forward scatter | `evalMatteLash` in `eyelash_strand.glsl` |
| 2 | **Tapered** — root→tip thinning (geometry stage) + transmission ramp (fragment stage) | `eyelash_strand.glsl`, both stages |
| 3 | **Coverage** — energy-conserving sub-pixel width via hashed MSAA sample masking | `eyelash_strand.glsl`, geometry stage (widening) + fragment stage (`gl_SampleMask`) |

Why variant 3 matters: at normal framing a `thickness: 0.001` fiber projects to
roughly **0.15 px**, so the rasterizer either drops it or draws it a full pixel wide
at full opacity — that quantization is a large part of the "shiny wire" read. The
model widens the quad to `min_pixel_width` and spends the inverse as partial MSAA
coverage, so the energy is preserved.

**It does NOT use fixed-function alpha-to-coverage, and must not.** Alpha-to-coverage
derives its sample pattern from the alpha *value* alone. Every fiber in a lash line
carries nearly the same coverage, so they all resolve onto the *same* subsample and
the lash mass never accumulates — at character framing that collapses the whole lash
to 1/8 intensity and the lashes visually vanish. (This is invisible in
`eyelash_lab.json`, whose groom is ~5× larger on screen; it only shows up on a real
character. `alphaToCoverage` is therefore explicitly `false` on the eyelash pass.)
Instead the fragment shader writes `gl_SampleMask[0]` itself, keeping a hashed subset
of `gl_SampleMaskIn` with stochastic rounding. The hash is keyed on the per-strand
random plus `gl_FragCoord` — deliberately not on time or world position, so the
pattern is stable frame to frame and the lashes don't shimmer under animation.
Naturally this needs MSAA to have samples to spend; at `"msaa": 1` there is nothing
to subdivide and the model degenerates to the baseline.

**Landed configuration (maria, 2026-07-22).** `variant: 3` + `min_pixel_width: 1.0`
+ `use_legacy_absorption: true` + **`TT_power: 0.25`** (down from 2.5). The scalp hair
(`maria_hair`) also got `use_legacy_absorption: true`.

**Why the eyelash shader cannot just be the epic hair shader with a different TT value.**
`evalEpicHairBSDF` has **no `Rpower`/`TTpower`/`TRTpower` factors and no `backlit` term at
all** — its lobes are `Mp * Np * Fp * Tp * grazingTerm`, full stop. So a `hairepic`
material would *silently ignore* `TT_power`, which is the single knob the eyelash tuning
now depends on. Exposing those three powers plus `use_backlit` is the entire reason
`evalEyelashBSDF` exists. On top of that the eyelash path carries the variant selector,
and `variant: 3`'s sub-pixel coverage (quad widening + hashed `gl_SampleMask`) has no
equivalent in the epic path — that is what gives the lash line its density. Both are load
bearing; the two shaders cannot be collapsed as things stand.

`use_legacy_absorption`, by contrast, **is** shared: it is a plain `hairepic` field on the
common `EpicHairBSDF`, so it applies to scalp hair, brows and lashes alike. It is the only
easy lever against the white TT blowout on *scalp* hair, since `TT_power` does nothing there.

**Uniform packing.** The eyelash block rides in `dataSlot9` (`variant`,
`sheen_scale`, `tip_taper`, `min_pixel_width`) via an `EyelashMaterial::get_uniforms()`
override — epic hair only uses slots 1–8, so there is no UBO layout change. **Gotcha:**
`MaterialUniforms` is consumed by hand-written GLSL blocks with no reflection, and
the hair block ends `float variability; vec3 tintColor;`. Under std140 that `vec3`
aligns up to offset 128 while the CPU packs the tint at 116 — so anything declared
after it lands a slot late. `eyelash_strand.glsl` therefore declares the tint as
three separate floats. `tintColor` is unused by both hair shaders, so the epic path
was never affected.

**Directional lights and the hair shaders (gotcha).** `DirectionalLight::get_uniforms`
packs the light **direction** (view space, `w = 0`) into `LightUniform::position`,
and `m_direction` points **toward** the light — that is how `physically_based.glsl`
consumes it (`wi = normalize(position.xyz)` under `type == DIRECTIONAL_LIGHT`).
Any shader deriving `L` must branch on the type; treating `position` as a point
puts the light one unit from the view origin, collapsing `L` onto `V`. Both hair
shaders had this bug (fixed 2026-07-22) and now carry the same branch, plus a
`w = 0` transform for the `computeHairShadowCone` direction. While it was broken,
`inBacklit` was pinned at ~0 under any directional key, which **silently disabled
the entire TT lobe** — the dominant lobe on a dark backlit fiber.

**The comparison scenes.** Two, and the distinction matters:

- **`resources/scenes/eyelash_solo.json` — the one to trust.** A single groom
  centred on a `lab_card.obj` backdrop. Compare variants by rendering it repeatedly
  with only the material changed, so every render is the *same* groom at the *same*
  screen position under the *same* light. This is the only fair comparison (see the
  bias note below).
- **`resources/scenes/eyelash_lab.json` — a quick simultaneous eyeball, not a
  measurement.** Five copies of `models/maria/eyelashes.hair` in a 2-column ×
  3-row grid (V0 top-left, V1 top-right, V2 mid-left, V3 mid-right, V4 bottom-left),
  each a different variant.

Notes that apply to both:
- The key is a **far directional light**. For a directional light only `direction`
  affects shading — `position` merely places the dummy and the shadow view — so the
  key is aimed as a 3/4 back rim, deliberately: a front key drives `inBacklit` to 0
  and gates TT off, hiding the very thing being compared. The cards stay readable
  because the IBL lights them, not the key.
- The backdrop card means lashes are judged both in silhouette (in the gaps) and
  against a surface — an isolated groom is backlit in every pixel, which biases tuning.
- **The engine maps world −X to screen-right** (hence the 180° Y rotation on every
  character), so the grid's X positions are mirrored to match the V0…V4 naming.
- **A groom's vertices sit ~33 units from its object origin**, so the model matrix's
  scale term also *translates* it. Every cell must stay at `scale: 0.55` or the grid
  flies apart — this is not a normal "make it bigger" knob.

⚠️ **The grid has a strong vertical positional bias — do not read TT across cells.**
With *identical* material in all five cells, the top row renders ~3.2× the lash
contrast of the bottom row, and under a `TT_power` boost only the top row develops a
highlight at all (the rows below stay at the card value). Verified reproducible with
the mesh declaration order reversed, so it follows **position**, not draw order.
Disabling `adv_shadows` barely changes it, so it is *not* the shared hair voxel volume,
and a long lens (which cuts the `dot(-L,V)` spread to ~10%) does not fix it either —
**the mechanism is still unexplained**. Also note run-to-run renders of this scene are
**not deterministic**: repeating the same render gives ~1.0 mean abs diff per cell, so
small numeric comparisons here are meaningless.

### Hair-to-Scalp Surface Binding

Strand hair (`.hair` — scalp hair, eyebrows, eyelashes) can be bound to a character head's surface so it sits on the skin (no clip / no float), follows the head's **morph + skeletal** animation, and keeps each strand's silhouette. Neural `.ply` hair is out of scope (deprecated).

**How it works.** Each strand root is projected onto the nearest head triangle (rest pose); per strand we store the triangle, the barycentric coords, and every strand vertex expressed in the bind-pose root frame. Each frame the frame is rebuilt from the head's *deformed* surface vertices and the rigid delta is applied to the whole strand (rigid-per-strand → silhouette preserved). The head's deformed vertices are produced CPU-side every frame by `Geometry::apply_deformation`, so binding follows both morphs and skinning. On bind the hair is reparented under the head with an identity local transform (its model matrix equals the head's); all deformation arrives through the surface, not a joint attachment.

**Interactive bind mode (ZoneRenderer "HAIR BINDING" panel):**
1. Pick the hair mesh in the dropdown (head = first morph/skinned mesh, auto-detected).
2. Seat the hair with the **Position / Rotation / Scale** sliders (live preview). Assets are usually grossly misaligned, so this gross alignment is required before binding.
3. **Normal offset** lifts roots along the surface normal (0 = on the skin).
4. **Declip to scalp** (default on) clamps strand vertices to the root's scalp plane so bodies don't sink into a head fatter than the groom (cheap, baked at bind time; accurate for short hairs, approximate for long drapes).
5. **Bind** projects + snaps roots and reparents the hair. Re-bind freely; the console prints a report (`root->surface dist`, `snap`).
6. **Save** writes a sidecar next to the asset (`<hair file>.hbnd`); **Load** re-applies it.

**Sidecar (`.hbnd`).** Binary: header (`HBND`, version, strand/vertex counts, normal offset) + per-strand (triangle indices + barycentric) + per-vertex (local position + tangent). Validated against the hair geometry on load (counts must match) and auto-loaded at startup when present.

**Scene JSON** (a hair mesh entry; see @SCENE.md):
- `"bind_to": "<head mesh name>"` — bind onto that mesh's surface (replaces `attach_to` for bound hair).
- `"binding": "<path.hbnd>"` — optional sidecar path (relative to resources); defaults to `<hair file>.hbnd`.

When no mesh declares `bind_to`, both viewers auto-discover the head (first morph/skinned mesh) and bind every `.hair` mesh, loading each `<hair file>.hbnd` if present. The scene loader only records the request (`LoadResult::hairBindings`); each application builds the `HairBinder`. Both **ZoneRenderer** (`src/application.cpp`) and **ZoneExporter** (`src/zoneexporter/exporter_app.cpp`) run the same `setup_hair_binding()` + per-frame `binder->update()` logic, so `hair_binding.cpp` is linked into both targets (added to `ZONEEXPORTER_SOURCES` in `CMakeLists.txt`). Without this the strand hair renders at its raw unbound groom position (off-frame).

**Engine notes / limitations.**
- `.hair` geometry is marked animatable (CPU-writable VBO) in `load_hair`, which excludes it from the RT BLAS (the forward hair path doesn't use it).
- **Animatable geometry keeps two ring buffers, not one.** Besides the deformed-vertex VBO ring, `Geometry::cycle_animatable_upload` also rings the **position SSBO** (`vao.posSSBO`, one `Vec4`/vertex), because the hair voxelization (`HAIR_VOXELIZATION_PASS`, `OPTICAL_DENSITY` mode), SSAO and SSR read strand positions from that bindless buffer — not the VBO. The bindless descriptor is re-pointed at the live region each frame (`forward_pass`/`hair_voxelization_pass` `update_uniforms` pass `readOffset = posFrameOffset`). Without this the hair's volumetric self-shadow/scattering freezes at the groom pose while the visible strands move (the strand model matrix is ~identity — animation is baked into the vertices). `RING == 3` for both rings (DOUBLE buffering; bump to 4 for TRIPLE).
- Per-frame reconstruction is CPU-side (mirrors `apply_deformation`); fine for moderate strand counts (GPU compute path is possible future work). A static (non-animated) head reconstructs once.
- Declip is a tangent-plane clamp — long strands far from their root may still clip (full surface-collision declip is future work). ZoneExporter headless export now drives the binders too (same `setup_hair_binding()` + per-frame `binder->update()` as ZoneRenderer), so exported video matches the interactive view.
- **ZoneExporter's "bald first frame" (fixed 2026-07-27).** The first captured frame used to have no surface-bound strand hair (bald: no scalp hair, brows or lashes) while frames 1+ were correct. Root cause: geometry is uploaded to the GPU *lazily* on the first `render()` (`ResourceManager::upload_geometry_data` seeds animatable-VBO ring region 0 with the raw groom vertices, then flips `loadedOnGPU=true`). On a cold frame 0 the binder's `update()` ran *before* that upload, so `Geometry::upload_vertices` no-oped (`!loadedOnGPU`) and the hair drew its seeded groom region — off-frame = bald. Fix: `ZoneExporter::init()` now does one **throwaway warm-up `render(m_scene)`** after `setup()` and *before* the capture callback is registered (so nothing is written to disk — `render()` guards a null pre-submit callback, and it neither advances the animation nor the frame counter). That forces the lazy upload, so the first *captured* frame's `binder->update()` actually writes the bound strands. Verified by A/B: with the warm-up off, `mean|frame0−frame1|` ≈ 1.5 (≈7× the ~0.2 run-to-run noise floor); with it on, ≈ 0.2 (noise-level). `frame_00000.png` is now safe to read.
- **Bound-hair "hard lighting seam" under root-motion animation (fixed 2026-07-27).** With an animation that carries the character across world space (e.g. `dance_anim.json` on `nadia`), the groom developed a **hard planar line splitting it into two differently-lit halves** (clearest on a back-of-head view). Root cause: `HairBinder::update()` rebuilds and uploads the deformed strand vertices every frame, but was **not** refreshing the geometry's CPU-side bounds. The hair voxel volume's world AABB is built in `resource_manager.cpp` from `mesh->get_bounding_volume()->min/maxCoords`, which derive (`BoundingSphere::setup`) from those geometry bounds. So the voxel cube stayed **frozen at the bind (rest) pose** while the animation moved the hair through world space **via vertex deformation** (the strand model matrix stays ~identity — the motion is skinning baked into vertices, *not* a matrix transform, so the `model * localAABB` path in resource_manager can't rescue it). As the head translated, the fixed cube's boundary plane swept across the displaced hair; the `getOpticalDensity`/SH lookup (`uvw = (worldPos - minCoord)/(maxCoord - minCoord)` then `clamp`) goes discontinuous at the face — inside varies in 3D, outside is pinned to the face projection — hence the seam. Fix: `update()` now calls `hairGeom->update_bounds(m_workVerts)` + `m_hair->setup_volume()` after the per-frame reconstruction, so the bounds (and thus the voxel world cube + frustum sphere) track the animated hair. Only runs on the animated-head path (the static-head early-return already set bounds once at bind/load). Verified by rendering the full `nadia` + `dance_anim` clip headless (2323 frames) and inspecting front/profile/back/far-translated frames — the seam is gone at every angle.

**Key files:** `src/hair_binding.{h,cpp}` (`HairBinder`: bind / update / sidecar IO), `src/gui.{h,cpp}` (`HairBindWidget`), `src/application.cpp` (`setup_hair_binding()` + per-frame `binder->update()`), `src/scene_loader.{h,cpp}` (`bind_to`/`binding` → `LoadResult::hairBindings`), and engine hooks `Geometry::{get_deformed_vertices,get_strand_offsets,set_animatable,upload_vertices,update_bounds}` + strand-offset capture in `Tools::Loaders::load_hair`.

### Animation format

The animations loaded are in json format. The specifics of this format and its structure are defined in detail in @ANIMATION.md

### Scene format

Scenes are defined in JSON and loaded at runtime by `src/scene_loader.{h,cpp}`. Schema, material types, light types, animation binding rules, and worked examples live in @SCENE.md. Known-good character scenes: `alex`, `javi`, `maria`, `nadia`, `neural_tono`, `bust_strands`. The default scene (used by ZoneExporter when `--scene` is omitted, and by ZoneRenderer) is `resources/scenes/maria.json`.

> **Note:** the old `resources/scenes/default.json` (Alex + `haircard`/OBJ hair) was **removed** — it segfaulted on the haircard hair path. `maria.json` is the default now.

### App display name (single source of truth)

The interactive app's user-facing name is spelled **once**: `APP_DISPLAY_NAME`
in the root `CMakeLists.txt` (`"Zone Renderer"`). It
reaches the code as a compile definition and is exposed by `src/app_info.h`
(`app_info::NAME`, `app_info::name_upper()`), which is what the window title
and the loading screen read. Never write the name as a string literal in `src/`;
changing the CMake variable (and reconfiguring) renames every mention. Target /
binary names (`ZoneRenderer`, `ZoneExporter`) are deliberately separate.
It is deliberately a **plain** variable, not a `CACHE` one: a cached value is
frozen into every already-configured build dir (presets under `build/<preset>/`
included), so a rename would silently not apply there — that bit the
ZoneRenderer rename.

### GUI themes (`src/gui_theme.{h,cpp}`)

The ImGui look is an app-layer theme applied **every frame** through
`GUIOverlay::set_style_callback` (without a callback the overlay re-applies its stock colour
profile each frame, so one-off `ImGui::GetStyle()` edits never stick). Themes: **Slate** (default;
the loading screen's palette), **Warm filament**, **ImGui default** — picked live in EXPLORER →
Interface → Theme. Each theme is a small `Palette` of roles from which every `ImGuiCol` is derived.
Colours are authored as sRGB hex and **linearised** (sRGB swapchain, same as the loading screen).
`Panel`s push their own rounding/padding/border per frame, so panels are registered with
`gui_theme::register_panel` and restyled too. Custom themes switch `io.FontDefault` to Roboto
Medium 15 px (registered with the loading-screen fonts in `setup()`); ImGui default keeps
ProggyClean.

### ZoneRenderer startup + loading screen

`ZoneRenderer::setup()` (`src/application.cpp`) boots in three overlapped steps:
the scene-loader thread starts first; the main thread then calls
`m_renderer->init()` (device + every Shaderc compile — ~2 s) while the worker
decodes; then it draws the **loading screen** until the worker joins. First real
frame at ~6 s on the character scenes (was ~8.5 s of black window when the
renderer initialised lazily inside frame 0, after the load).

- **`LoadingScreenWidget` / `LoadingProgress`** (`src/gui.{h,cpp}`): drawn on
  ImGui's background draw list through a throwaway `GUIOverlay`, while the
  renderer draws an empty camera-only `Scene` through the full pipeline (every
  pass tolerates zero meshes/lights). Fonts: `resources/fonts/Roboto-Medium.ttf`
  (the TTF ImGui ships) is registered *after* `init()` and *before* the first
  `NewFrame` (which builds the atlas); `AddFontDefault()` is called first so the
  regular GUI keeps its font. **ImGui colours are linearised** (`pow 2.2`) in the
  widget — the swapchain is sRGB and ImGui writes vertex colours straight into
  it, so anything authored in sRGB presents washed out otherwise (this is also
  why tiny alphas on the glow read ~3× stronger than the numbers suggest).
- **Progress source:** `scene_loader::load_scene_json(..., ProgressFn)`. Each
  top-level mesh owns a slice of `[0,1]` weighted by its file size on disk;
  inside a mesh the file load is 30 % and each decoded GLB image advances the
  rest (the 8K decodes are the bulk of the load). Stage labels are coarse
  groups (`Loading models` / `Decoding textures`), and the app sets
  `Uploading to GPU` for the final splash frame before the first real frame
  blocks on the ~0.5 GB texture upload (that part isn't chunkable).
- **Thread rule:** the worker gets `renderer = nullptr`. The scene's
  `renderer.sss_scatter_lut` / `renderer.dof` come back in
  `LoadResult::{sssScatterLut,dof}` and are applied on the main thread after the
  join — they touch pass state, and the renderer is initialising/rendering while
  the worker runs. ZoneExporter still passes its renderer (synchronous load).
- **Splash scene lifetime:** never `delete`d — `~Scene` and `~Object3D` both
  free the children (double free; nothing in the app destroys a Scene). Its GPU
  side *is* released (`ResourceManager::clean_scene` after a `device->wait()`),
  because the splash frames give it an empty TLAS that the validation layer
  otherwise reports as leaked at `vkDestroyDevice`. `~Panel` had the same
  double-delete against `~Widget` and was fixed (`widgets.h`).

### Scene Selection

Scenes are JSON-driven (`resources/scenes/*.json` — see @SCENE.md).

- **ZoneRenderer** loads a scene unconditionally (`SCENE_PATH` in `src/application.h`, currently `resources/scenes/maria.json`). To use a different scene, either edit that file or change that constant.
- **ZoneExporter** accepts an optional `--scene <path>` flag; when omitted it falls back to `resources/scenes/maria.json`.

#### Engine example applications

The engine ships four standalone demos under `ext/Vulkan-Engine/examples/`. They are **disabled by default** in the main build (`set(BUILD_EXAMPLES OFF ...)` in root `CMakeLists.txt`). To build them:

```bash
cmake -DBUILD_EXAMPLES=ON ..
cmake --build .
```

This produces four separate executables alongside `ZoneRenderer`:

| Executable | Scene | Renderer |
|------------|-------|----------|
| `RendererApp` | General textured PBR scene, raytracing enabled | ForwardRenderer |
| `LightingTest` | 10×10 grid of 100 point lights, stress test | DeferredRenderer |
| `RaytracingApp` | Environment with torii/tower/droid, raytraced shadows | DeferredRenderer |
| `RotatingKabuto` | Single Kabuto mesh rotating in place | ForwardRenderer |

Each example has its own `main.cpp` + `application.cpp/h` under `ext/Vulkan-Engine/examples/<name>/`. They share the same `-aa`, `-gui` CLI flags as ZoneRenderer but use `EXAMPLES_RESOURCES_PATH` for assets (separate resource directory under `ext/Vulkan-Engine/examples/resources/`).

**No base class is shared** — `ZoneRenderer` and the `Application` classes in the examples are independent parallel implementations of the same lifecycle pattern (`init → setup → tick loop → shutdown`).

## Workflow

The workflow for this project will be mainly driven by the user, and Claude will execute the proposed tasks. But Claude will always double-check the orders and ask any inquiries to the user before performing a task. After finishing a task, Claude will summarize the results and ask the user for validation, and automatically update the PLAN.md to mark the task as done, and summarize the issues found and solutions implemented. It should also update CLAUDE.md if necessary.

**Before writing significant code**, Claude should ask the user questions to validate the plan. Don't assume — ask. **Plans should be fool-proof**, so Claude should make the necessary amount of questions to the user before committing to the plan.

## Debug Test Harness

The project includes a debug test mode for validating the Vulkan pipeline without visual inspection. Claude should use this to verify changes that touch render passes, descriptors, or synchronization.

### Building for test

```bash
cd build
cmake -DCMAKE_BUILD_TYPE=Debug ..
cmake --build .
```

A Debug build enables Vulkan validation layers automatically (`NDEBUG` not defined).

### Running a validation test

```bash
# From build/
./ZoneRenderer --frames 10 --log-level warn
```

This renders 10 frames, captures validation layer messages to `build/debug_trace.log`, then exits cleanly.

### CLI flags

| Flag | Values | Default | Description |
|------|--------|---------|-------------|
| `--frames N` | Any positive integer | No limit (interactive) | Auto-exit after N frames |
| `--log-level` | `error`, `warn`, `verbose` | `warn` | Vulkan validation message severity filter |
| `--log-file` | File path | `build/debug_trace.log` | Where to write the trace (auto-set when `--frames` is used) |

### Verbosity levels

| Level | Vulkan severities captured |
|-------|---------------------------|
| `error` | `ERROR` only |
| `warn` | `WARNING` + `ERROR` |
| `verbose` | `VERBOSE` + `INFO` + `WARNING` + `ERROR` |

### Interpreting results

- **Empty or minimal trace** = clean run, no issues.
- **Errors** = must fix. Typical causes: descriptor mismatches, missing image layout transitions, synchronization issues.
- **Warnings** = fix if from new code, document if pre-existing.
- After fixing, re-run and verify the trace is clean.

### Key files

- Debug callback: `ext/Vulkan-Engine/include/engine/graphics/utilities/utils.h` (`debugCallback`)
- Severity filter wiring: `ext/Vulkan-Engine/src/graphics/utilities/utils.cpp`
- Logger: `ext/Vulkan-Engine/thirdparty/logger/include/logger.h`
- CLI parsing + frame limit: `src/main.cpp`, `src/application.h/cpp`

## Building the ZoneExporter Distributable

The distributable is produced by building in Release mode and running `cmake --install`. The result is a self-contained folder that can be copied to any machine without a Vulkan SDK, IDE, or source tree.

### Linux

```bash
# 1. Configure and build (Release defines NDEBUG — disables validation layers)
cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
cmake --build . --target ZoneExporter -j$(nproc)

# 2. Install into a distribution folder
cmake --install . --prefix ~/ZoneExporter-linux
```

The installed layout:

```
ZoneExporter-linux/
├── ZoneExporter          # ELF binary (shaders baked in as SPIR-V)
├── ffmpeg                # bundled static ffmpeg GPL build (BtbN linux64)
├── THIRD_PARTY_NOTICES.txt
└── resources/
    ├── meshes/           # engine built-in meshes (sphere, cube)
    ├── scenes/           # *.json (maria is the default; no default.json)
    ├── models/<char>/    # <char>.glb (materials + skin/eye maps baked in) + .hair strands
    ├── textures/         # global HDRIs, scatterDistance/ SSS LUTs, skin detail maps, icon
    │                     #   NOTE: per-character folders (alex/ javi/ maria/ nadia/) are
    │                     #   NOT shipped — those maps are baked verbatim into each <char>.glb.
    └── animations/       # test_anim.json, test_morph.json, ...
```

No `resources/shaders/` is shipped — shaders are pre-compiled to SPIR-V at
build time and linked into the binary. See **Embedded SPIR-V for ZoneExporter**
below.

`libvulkan.so.1` is **not bundled**. On Linux the Vulkan loader ships with GPU drivers (`mesa-vulkan-drivers`, `nvidia-driver`, etc.) and is always present on any machine capable of running Vulkan. Bundling an SDK copy of the loader breaks on other machines because the SDK loader looks for ICDs in SDK-specific paths that don't exist there.

**Important**: use `CMAKE_BUILD_TYPE=Release` for distribution. A Debug build requests Vulkan validation layers, which are SDK-only and unavailable on target machines.

### Windows

```bat
rem 1. Configure and build (MSVC; /MT static runtime is set automatically)
cd build
cmake -G "Visual Studio 17 2022" ..
cmake --build . --config Release --target ZoneExporter

rem 2. Install into a distribution folder
cmake --install . --config Release --prefix C:\ZoneExporter-windows
```

The installed layout:

```
ZoneExporter-windows\
├── ZoneExporter.exe      # /MT static MSVC runtime — no VC++ redist. Shaders baked in as SPIR-V.
├── ffmpeg.exe            # bundled static ffmpeg GPL build (BtbN win64)
├── vulkan-1.dll          # Vulkan loader (from %VULKAN_SDK%\Bin\, or System32 fallback)
├── shaderc_shared.dll    # Shaderc — a load-time import even though ZoneExporter never calls it
├── THIRD_PARTY_NOTICES.txt
└── resources\            # same tree as Linux — no shaders\
```

`vulkan-1.dll` and `shaderc_shared.dll` are both located automatically at configure time and bundled next to the exe. If either is missing, CMake emits a warning and the DLL must be copied manually. The MSVC runtime is compiled in statically (`/MT`), so no VC++ Redistributable is required on the target machine.

**Why `shaderc_shared.dll` is bundled even though ZoneExporter uses baked SPIR-V.** The engine is a static lib that links the Shaderc **import** lib (`shaderc_shared`) on Windows, because the SDK's static `shaderc_combined.lib` is built `/MD` and won't link into this `/MT` build (unresolved `__imp_exp2` etc.). So *every* exe linking the engine — ZoneExporter included — carries a **load-time** dependency on `shaderc_shared.dll` and won't launch without it, even though ZoneExporter never actually calls Shaderc (ZoneRenderer does, at runtime). Target machines have no Vulkan SDK, so the DLL is shipped. Linux is unaffected: it links the static `shaderc_combined.a`, so there's no runtime DLL. To drop the dependency entirely, a `/MT`-built static Shaderc would be needed (the SDK doesn't provide one).

**`vulkan-1.dll` source.** Preferred from `%VULKAN_SDK%\Bin\`, but recent SDKs (1.4.x) no longer ship the loader there — it's installed to `System32` by the runtime installer / GPU driver, so the CMake rule falls back to `%WINDIR%\System32\vulkan-1.dll`. Bundling the Windows loader is safe because it discovers ICDs via the registry, not SDK-relative paths (this is why Linux deliberately does *not* bundle `libvulkan.so.1`). Even unbundled, most target machines resolve `vulkan-1.dll` from `System32` via the default DLL search path — which is why a missing loader is rarely the first error seen, but a missing `shaderc_shared.dll` (present nowhere but the SDK) always is.

**Note**: The ffmpeg `.zip` for Windows is downloaded at configure time (same as Linux). If the download fails, system `ffmpeg` on `PATH` is used as a fallback at runtime.

### Embedded SPIR-V for ZoneExporter

ZoneExporter ships with shaders **baked into the binary** as SPIR-V, so no GLSL
source leaves the build tree in the distributable. ZoneRenderer is unchanged —
it still reads `.glsl` from disk and compiles via Shaderc at runtime, which
keeps shader iteration fast for dev work.

**Build pipeline** (driven by `CMakeLists.txt` section 5b):
1. `tools/precompile_shaders.py` walks `ext/Vulkan-Engine/resources/shaders/`,
   mirrors `ShaderSource::read_file`'s splitter (unified `#shader` directives
   with non-recursive `#include` from `scripts/`).
2. Each stage is compiled with `glslc` (Vulkan 1.3 / SPIR-V 1.4 to match the
   runtime Shaderc config), then run through `spirv-opt --strip-debug` so
   reconstructed GLSL loses your original identifiers.
3. The script emits `build/generated/embedded_shaders.cpp` — a registry of
   `(path, stage, uint32_t[])` entries plus a static `AutoRegister`
   constructor that calls `VKFW::set_embedded_shader_registry()`.
4. That `.cpp` is linked **only** into the ZoneExporter target.

**Runtime dispatch** (`shaderpass.cpp`):
- `GraphicShaderPass::build_shader_stages` / `ComputeShaderPass::build_shader_stages`
  call `VKFW::has_embedded_shader_registry()` first.
- If a registry is installed (ZoneExporter), look up the SPIR-V by `(filePath, stage)`
  and feed it straight to `vkCreateShaderModule` — `read_file` and Shaderc are
  skipped. A missing entry **hard-fails** with `"[Shader] No embedded SPIR-V for: ..."`.
- If no registry is installed (ZoneRenderer), the existing GLSL-on-disk +
  Shaderc path runs unchanged.

**Key files**:
- `tools/precompile_shaders.py` — codegen
- `ext/Vulkan-Engine/include/engine/core/shader_registry.h` — registry API
- `ext/Vulkan-Engine/src/core/shader_registry.cpp` — registry storage + lookup
- `ext/Vulkan-Engine/src/graphics/shaderpass.cpp` — runtime branch

**Adding / editing a shader**: just edit the `.glsl` under
`ext/Vulkan-Engine/resources/shaders/`. The custom command in `CMakeLists.txt`
re-runs the precompile script whenever any `.glsl` changes, so the embedded
blobs stay in sync. ZoneRenderer picks up the change at next launch (no rebuild
needed); ZoneExporter picks it up at next build.

**Skipped shaders**: shaders with missing includes (deferred-renderer dead
code) or broken signatures are warned and skipped during codegen. If ZoneExporter
ever requests one, the hard-fail at startup names the file clearly.

## ZoneExporter — Headless Video Export

`ZoneExporter` renders a scene from a JSON animation file and encodes the result as an MP4 using ffmpeg. When `--scene` is omitted it uses `resources/scenes/maria.json`.

### Prerequisites

- `ffmpeg` must be on `PATH` (`sudo apt install ffmpeg` on Ubuntu).
- A Vulkan-capable GPU (no display required — window is created hidden).

### Usage

```bash
# From build/
./ZoneExporter <animation.json> [options]
```

| Argument | Default | Description |
|----------|---------|-------------|
| `<animation.json>` | (required) | Path to the timeline JSON. Overrides the scene's `animation` field on the first mesh that declares one (or on the first skinned mesh). |
| `--scene <file.json>` | `resources/scenes/maria.json` | Scene JSON. Schema in @SCENE.md. |
| `--output <file.mp4>` | `output.mp4` | Output video path |
| `--width N` | 1920 | Render width in pixels |
| `--height N` | 1080 | Render height in pixels |
| `--msaa 1\|4\|8` | `8` | Hardware MSAA sample count. 8× is needed for clean hair fibers; 1× is much faster but heavily aliased. |
| `--keep-frames` | off | Retain the per-frame PNG dump in the temp dir after encoding |
| `--log-level error\|warn\|verbose` | `warn` | Vulkan validation message severity filter |

### Example

```bash
./ZoneExporter ../resources/animations/test_anim.json \
           --scene ../resources/scenes/maria.json \
           --output test_output.mp4 \
           --width 1280 --height 720 \
           --log-level warn
```

This renders 120 frames (4 s × 30 fps) headlessly, writes PNGs to a temp dir (`std::filesystem::temp_directory_path()/zoneexporter_<pid>/` — e.g. `/tmp/zoneexporter_<pid>/` on Linux, `%TEMP%\zoneexporter_<pid>\` on Windows), encodes them with ffmpeg (`libx264`, `yuv420p`, `crf 18`), and deletes the temp dir on success.

### Notes

- If ffmpeg fails, the temp PNG dump is retained automatically for diagnosis.
- The resources path (models, textures, HDR) is auto-discovered relative to the executable via `discover_resources_path()` — no extra flags needed.

## AMASS → Animation JSON Converter

`tools/amass_to_json.py` converts AMASS / SMPL-X motion-capture `.npz` files
into the engine's animation JSON (see `ANIMATION.md`).

The Alex GLB rig is a verbatim SMPL-X 55-joint skeleton (identical joint names
and ordering), so conversion is a **direct skeletal retarget** — no joint
remapping. The script is **numpy-only**: it does not need the SMPL-X model,
identity betas, `torch`, or the `smplx` package (those only generate mesh
vertices; the engine does the skinning from the emitted joint tracks). AMASS
body mocap carries no facial expression animation, so no `morph:` tracks are
produced.

### Prerequisites

- Python 3 with `numpy`. No other dependencies.

### Usage

```bash
# Single file (writes Stefanos_....json next to the .npz)
python3 tools/amass_to_json.py path/to/clip_stageii.npz

# Explicit output path, into the engine's animations dir
python3 tools/amass_to_json.py clip_stageii.npz resources/animations/dance.json

# Batch a directory tree (recursive); mirrors structure into the out dir
python3 tools/amass_to_json.py amass_DanceDB/ resources/animations/danceDB/
```

| Argument / flag | Default | Description |
|-----------------|---------|-------------|
| `INPUT` | (required) | An AMASS `.npz`, or a directory (batch all `*.npz`, recursive). |
| `OUTPUT` | next to input | `.json` path, or a directory to write into. |
| `--channels body,hands,face` | all three | Comma list of joint groups to emit. `body` also covers the pelvis. |
| `--fps N` | `30` | Output sample rate. Source (usually 120 fps) is decimated; real wall-clock timing is preserved. |
| `--no-root-motion` | off (root motion **on**) | Drop the `joint:pelvis/translation` track (animate in place). |
| `--no-up-convert` | off (convert **on**) | Skip the Z-up→Y-up root rotation. AMASS is Z-up; the rig is Y-up — leave conversion on unless the character appears lying down. |
| `--loop` | off (`"loop": false`) | AMASS clips are one-shot; set this to loop playback. |
| `--keep-static` | off | Keep rotation tracks that never leave the rest pose (default drops them to shrink files). |
| `--name NAME` | input file stem | Override the animation `name` field. |

### Notes

- DanceDB folders contain a `*_stagei.npz` **shape-only** identity file (no
  motion) alongside the `*_stageii.npz` motion clips. The shape files have no
  `trans`/pose arrays; batch mode **skips them with a warning** — this is
  expected, not an error.
- Both AMASS layouts are handled: split arrays (`root_orient`, `pose_body`,
  `pose_hand`, `pose_jaw`, `pose_eye`) when present, else the SMPL-X
  `poses` (165) block is sliced.
- Files are dense per-frame mocap: an 80 s clip at 30 fps with hands ≈ several
  MB. Shrink with `--channels body`, a lower `--fps`, or `--no-root-motion`.
- Output is sanity-checkable: every rotation key is `[t, [x,y,z,w]]` with a
  unit-norm quaternion; load any result with `ZoneExporter` or the interactive
  `ZoneRenderer` to verify visually.