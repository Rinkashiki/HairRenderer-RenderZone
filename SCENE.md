# Scene JSON Module

The renderer loads scenes from a JSON file at runtime. `ZoneRenderer` loads
`resources/scenes/maria.json` (see `SCENE_PATH` in `src/application.h`);
`ZoneExporter` accepts an optional `--scene <path>` flag and falls back to the same
`maria.json` when it is omitted. The parser lives in the application layer
(`src/scene_loader.{h,cpp}`).

---

## 1. Files

| Path | Purpose |
|------|---------|
| `src/scene_loader.h` / `.cpp` | Parser. Returns `{Scene*, Camera*, Mesh* primaryAnimated, Vec4 clearColor}`. |
| `resources/scenes/maria.json` | Default scene (Maria GLB + strand hair/brows/lashes + point light + skybox). |
| `resources/scenes/*.json` | Other scenes (`alex`, `javi`, `nadia`, `neural_tono`, `bust_strands`). |
| `src/application.cpp` | ZoneRenderer wiring (loads `SCENE_PATH`, currently `maria.json`). |
| `src/zoneexporter/exporter_app.cpp` | ZoneExporter wiring (`--scene` flag overrides default). |

Loading entry point:

```cpp
scene_loader::LoadResult result = scene_loader::load_scene_json(
    scenePath,
    resourcesPath,           // trailing slash; root for relative mesh/texture refs
    engineResourcesPath,     // trailing slash; root for engine built-ins (sphere.obj)
    animationOverride,       // empty for ZoneRenderer; ZoneExporter's positional arg otherwise
    renderer);               // optional; receives `renderer.sss_scatter_lut`
```

The parser **tolerates unknown keys** (logs a `WARN` and ignores them) and
**hard-fails on missing required fields** (`name`, mesh `file`, mesh `type`,
material `type`, light `type`).

---

## 2. Top-level schema

```json
{
  "name":     "alex_default",
  "camera":   { ... },
  "lights":   [ ... ],
  "meshes":   [ ... ],
  "scene":    { ... },
  "renderer": { ... }
}
```

| Field | Required | Default | Notes |
|-------|----------|---------|-------|
| `name` | no | `"unnamed"` | Display label. |
| `camera` | no | engine default | See §3. |
| `lights` | no | `[]` | Array. See §4. |
| `meshes` | no | `[]` | Array. See §5. |
| `scene` | no | engine defaults | Ambient, skybox, fog, IBL. See §7. |
| `renderer` | no | — | Clear color, SSS LUT. See §8. |

---

## 3. Camera

```json
"camera": {
  "position": [0.0, 0.0, -16.0],
  "near":     0.1,
  "far":      100.0,
  "fov":      40.0
}
```

All fields optional. `fov` is vertical field-of-view in degrees.

---

## 4. Lights

```json
"lights": [
  { "type": "point", ... },
  { "type": "directional", ... }
]
```

### 4.1 Common fields

| Field | Type | Default | Notes |
|-------|------|---------|-------|
| `type` | string | (required) | `"point"` or `"directional"`. |
| `name` | string | engine default | |
| `position` | vec3 | `[0,0,0]` | |
| `color` | vec3 | `[1,1,1]` | |
| `intensity` | float | engine default | |
| `cast_shadows` | bool | `true` | |
| `shadow_fov` | float | engine default | Degrees. |
| `shadow_bias` | float | engine default (`0.005`) | Constant depth bias in **NDC depth units**, so its world-space reach depends on `shadow_near` (see below). The PBR shader adds a normal-offset + slope-scaled bias on top (`computeShadow` 6-arg overload in `shadow_mapping.glsl`), so this can stay small (`0.0002` in the character scenes). |
| `shadow_near` | float | engine default (`0.5`) | **Keep this as large as the scene allows.** Perspective depth precision at the receiver goes as `near / dist²`, so with the key ~12 units away, `0.1` → `1.0` makes the map 10× finer and shrinks the constant bias's dead zone from ~0.27 to ~0.03 world units — the difference between teeth receiving the lips' shadow or not. Nothing may sit closer to the light than this. |
| `shadow_far` | float | engine default | |
| `dummy_mesh` | string | (none) | Optional marker mesh from the **engine** resources (e.g. `"sphere.obj"`). Loaded as a child of the light with an `UnlitMaterial` and `cast_shadows(false)` — matches the existing light-marker pattern. |
| `dummy_visible` | bool | `true` | Initial active state of the `dummy_mesh` orb. Set to `false` to hide it on load; the GUI checkbox still works to toggle it back on. Ignored when `dummy_mesh` is absent. |

### 4.2 Type-specific

| Type | Extra fields |
|------|--------------|
| `point` | `area_of_effect` (float) |
| `directional` | `direction` (vec3, default `[0,-1,0]`) |

---

## 5. Meshes

```json
"meshes": [
  {
    "name":     "Alex",
    "type":     "glb",
    "file":     "models/alex/alex.glb",
    "glb_mesh_index": 0,
    "position": [0.0, -12.6, 0.2],
    "scale":    10.0,
    "rotation": [0.0, 180.0, 0.0],
    "material": { ... },
    "animation": "animations/test_anim.json",
    "children": [ ... ]
  }
]
```

### 5.1 Loader dispatch

| `type` | Loader | Notes |
|--------|--------|-------|
| `glb` | `Tools::Loaders::load_GLB` | `glb_mesh_index` (int, default `-1` = all). Embedded textures populated for `$GLB[N]` references. |
| `obj` / `ply` / `hair` | `Tools::Loaders::load_3D_file` (sync) | Dispatched by extension. |
| `neural_hair` | `hair_loaders::load_neural_hair` (detached thread) | Project-specific PLY format. Optional flags: `preload`, `verbose`, `calculate_tangents`, `save_output`. |

`file` is **relative to `resourcesPath`**.

### 5.2 Common fields

| Field | Type | Default | Notes |
|-------|------|---------|-------|
| `name` | string | engine default | |
| `position` | vec3 | `[0,0,0]` | World-space (or parent-local if child). |
| `scale` | float \| vec3 | `[1,1,1]` | Scalar = uniform. |
| `rotation` | vec3 | `[0,0,0]` | Euler **degrees**, applied X→Y→Z. |
| `material` | object | (none) | See §6. |
| `animation` | string | (none) | **Optional**. Path to animation JSON (relative to `resourcesPath`). See §9. |
| `active` | bool | `true` | |
| `cast_shadows` | bool | `true` | |
| `affected_by_fog` | bool | `true` | |
| `children` | array | `[]` | Nested meshes. Transforms inherited from this parent. |
| `attach_to` | object | (none) | Parent this mesh to a specific joint of another mesh's skeleton — useful for hair/glasses/hats that should follow an animated bone. Shape: `{ "mesh": "<top-level mesh name>", "joint": "<joint name>" }`. The mesh's `position` / `rotation` / `scale` then act as **local offset relative to that joint**, so existing values may need re-tuning after attaching. Resolved after every mesh is built, so forward references are fine. Requires the referenced mesh to carry skinning data (i.e. a GLB with a skeleton). |
| `bind_to` | string | (none) | **Strand `.hair` only.** Surface-bind this hair onto another mesh's skin so it sits on the scalp and follows **morph + skeletal** deformation (not just a bone). Value = the target head mesh's `name`. Replaces `attach_to` for bound hair (binding reparents the hair onto the head). See CLAUDE.md "Hair-to-Scalp Surface Binding". |
| `binding` | string | `<hair file>.hbnd` | Sidecar binding file path (relative to `resourcesPath`) for `bind_to`. Optional; defaults to the `.hbnd` next to the hair asset. Created in ZoneRenderer's **HAIR BINDING** panel (align → Bind → Save). If absent, the hair loads unbound until bound interactively. |

---

## 6. Materials

Discriminated by `"type"`:

| `type` | Class |
|--------|-------|
| `pbr` | `PhysicallyBasedMaterial` |
| `leaf` | `LeafMaterial` (see §6.8) |
| `leaf_v2` | `LeafV2Material` (see §6.9) |
| `haircard` | `HairCardMaterial` |
| `hairepic` | `HairEpicMaterial` |
| `eyelash` | `EyelashMaterial` (see §6.3) |
| `hair` | `HairMaterial` (Marschner) |
| `hairdisney` | `HairDisneyMaterial` |
| `unlit` | `UnlitMaterial` |

### 6.1 `pbr`

| Field | Type | Default |
|-------|------|---------|
| `albedo` | vec3 | `[1,1,0.5]` |
| `albedo_texture` | texref | (none) |
| `albedo_weight` | float | `1.0` |
| `opacity` | float | `1.0` |
| `opacity_weight` | float | `0.0` |
| `metalness` | float | `0.5` |
| `metallic_texture` | texref | (none) |
| `metalness_weight` | float | `1.0` |
| `roughness` | float | `0.5` |
| `roughness_texture` | texref | (none) |
| `roughness_weight` | float | `1.0` |
| `occlusion` | float | `1.0` |
| `occlusion_texture` | texref | (none) |
| `occlusion_weight` | float | `1.0` |
| `normal_texture` | texref | (none) |
| `emissive_color` | vec3 | `[0,0,0]` |
| `emissive_texture` | texref | (none) |
| `emissive_weight` | float | `1.0` |
| `emission_intensity` | float | `1.0` |
| `reflective` | bool | `false` |
| `culling` | `"back"` \| `"front"` \| `"none"` | `"none"` | Face culling for this material. Off by default (both sides drawn). Use `"front"` for shells authored with inward-facing normals that are only meant to be seen from inside (the mouth-cavity meshes of the teeth model); `"back"` for ordinary closed geometry when you want the back faces gone. |

**Skin realism — authored maps (Layer A).** All optional; absence falls back to the standard non-skin PBR path. Loaded as linear data maps (not sRGB).

| Field | Type | Default | Purpose |
|-------|------|---------|---------|
| `bent_normal_texture` | texref | (none) | Tangent-space bent-normal map. When present, IBL diffuse ambient samples the irradiance cube along the bent normal so crevices read incoming light from the open-sky direction; Fresnel/specular keeps the geometric normal. |
| `curvature_texture` | texref | (none) | Grayscale `0=flat, 1=curved`. Drives the analytical pre-integrated diffuse (Penner GDC 2011) — replaces Lambert NdotL with a curvature-aware per-channel wrapped response. Produces the warm red wraparound at shadow terminators on curved features (nose, cheeks, jaw). |
| `scattering_texture` | texref | (none) | Per-texel SSS modulation. White = full subsurface scatter, black = none. Sampled in the forward pass into `outAlbedoMask.a`; the SSS post-process lerps between local diffuse and scattered diffuse by this value. |
| `clothes_mask_texture` | texref | (none) | Region mask, white = clothes, black = skin. Gates **all** skin-specific effects (pre-integrated diffuse, bent-normal IBL, screen-space SSS) on clothing regions painted into the same mesh material. Smooth lerp across the boundary so no hard seam appears. |

**Skin realism — microdetail (Layer B).** Pore-scale realism on top of the base normal. Detail normal + cavity share the same `detail_tiling` so the cavity dips align with the normal-map indentations.

| Field | Type | Default | Purpose |
|-------|------|---------|---------|
| `detail_normal_texture` | texref | (none) | Tileable high-frequency tangent-space normal. Sampled four times per fragment: once sharp (LOD 0) for specular, plus three pre-blurred copies via `textureLod` for the per-channel diffuse normals (d'Eon hybrid normals — see note below). |
| `detail_cavity_texture` | texref | (none) | Tileable grayscale cavity (white = flat, dark = pore). Feeds the per-light specular occlusion only. SSS is intentionally cavity-agnostic (light still scatters laterally at the bottom of a pore). |
| `detail_tiling` | float | `8.0` | UV multiplier for both detail textures. Higher = smaller pores. `16`–`48` is typical for face close-ups. |
| `detail_normal_strength` | float | `0.5` | Strength of the detail-normal blend, `[0, 1]`. `0` = base normal only, `1` = full detail. |
| `cavity_spec_occlusion` | float | `1.0` | How strongly cavity attenuates the per-light specular term. `0` = no attenuation, `1` = specular zeroed in fully-dark cavity regions. |
| `dual_lobe_mix` | float | `0.0` | Penner GDC 2011 dual-lobe specular weight. `0` = single (default) GGX lobe, `>0` mixes a softer second lobe at `dual_lobe_roughness_soft`. `0.15` is a subtle skin sheen, `0.3` is strong. Gated by clothes mask. |
| `dual_lobe_roughness_soft` | float | `0.55` | Roughness of the soft secondary GGX lobe. |
| `sheen_color` | vec3 | `[1, 1, 1]` | Tint of the Jimenez-style Disney sheen lobe (peach fuzz / vellus hair). A warm pinkish tint like `[1.0, 0.85, 0.78]` reads correctly on light skin; tune toward `[1.0, 0.75, 0.6]` for darker skin. |
| `sheen_intensity` | float | `0.0` | Strength of the sheen lobe. `0` = off (default). `0.2`–`0.4` is a subtle peach-fuzz glaze; `>0.6` reads as cloth. Additive grazing-only term, modulated by the curvature texture (more sheen on nose/cheekbones/ears), gated by clothes mask, and cavity-occluded. |

All Layer A and Layer B fields are **optional** and gated by their respective `has*Texture` flags or `>0` checks. Existing non-skin scenes remain visually identical without changes.

**Note — d'Eon hybrid normals.** When a detail normal map is bound on skin (clothesMask gated), each RGB channel of the diffuse term integrates against a *differently-blurred* version of the detail normal, mimicking wavelength-dependent subsurface scattering at pore scale (Penner GDC 2011 + d'Eon/Hanrahan SIGGRAPH 2007). The per-channel mip-LOD biases are derived in-shader from the renderer's `sss_scatter_lut`, so changing the LUT per character automatically retunes the spectral spread of the hybrid normals — no per-material knob to tune. Specular always samples the sharp (LOD 0) detail normal.

### 6.2 `haircard`

| Field | Type | Default |
|-------|------|---------|
| `hair_color` | vec3 | `[1,1,1]` |
| `alpha_threshold` | float | `0.1` |
| `roughness` | float | `0.4` |
| `specular_intensity` | float | `0.05` |
| `specular_shift` | float | `0.1` |
| `color_variation` | float | `0.1` |
| `root_color` | vec3 | `[0.05,0.03,0.01]` |
| `tip_color` | vec3 | `[0.25,0.15,0.06]` |
| `hair_data_texture` | texref | (none) — RGB-packed mask/gradient/strand-id |
| `tangent_texture` | texref | (none) — RGB-encoded tangent-space flow |

### 6.3 `hairepic`

| Field | Type | Default |
|-------|------|---------|
| `tint_color` | vec3 | `[0.35,0.35,0.35]` |
| `thickness` | float | `0.002` |
| `roughness` | float | `0.4` |
| `specular` | float | `0.5` |
| `metallic` | float | `0.0` |
| `shift` | float | `5.2` (rad) |
| `ior` | float | `1.55` |
| `R`, `TT`, `TRT` | bool | `true` |
| `R_power`, `TT_power`, `TRT_power` | float | `1, 1, 2` |
| `eumelanine` | float | `0.6` |
| `pheomelanine` | float | `0.3` |
| `use_pigmentation` | bool | `false` |
| `use_backlit` | bool | `false` |
| `use_legacy_absorption` | bool | `false` |
| `use_scatter` | bool | `true` |
| `use_glints` | bool | `true` |
| `adv_shadows` | bool | `true` |
| `density_boost` | float | `1.0` |
| `scatter_boost` | float | `1.0` |
| `root_darkening` | float | `0.1` |
| `tip_bleaching` | float | `0.0` |
| `tip_falloff` | float | `8.0` |
| `variability` | float | `0.1` |

`use_legacy_absorption` picks which TT absorption model the Marschner transmission
lobe uses. Off (the default) takes Epic's `exp(-absorption * …)` branch, which for a
**dark** fiber barely absorbs (`Tp ≈ 0.6–0.7` per channel) — combined with a high
`TT_power` it drives every channel past 1.0 at once, and the backlit lobe clips to a
white specular-looking streak. On, it takes `pow(baseColor, …)`, which lands nearer
`0.3` and preserves the colour ratio, so the same lobe stays golden. Worth setting
on dark grooms (lashes, brows, dark hair).

#### `eyelash` — every `hairepic` field, plus a lighting-model selector

Type `"eyelash"` takes **all** the fields above (it is a `HairEpicMaterial` subclass)
but renders through `eyelash_strand.glsl`, which actually reads `R_power` /
`TT_power` / `TRT_power` / `use_backlit` — the epic hair path ignores those. On top
of that it carries four eyelash-only fields:

| Field | Type | Default | Notes |
|-------|------|---------|-------|
| `variant` | int | `0` | Which lighting model to run — see below. |
| `sheen_scale` | float | `0.15` | Damp on the environment specular sheen. Was a hardcoded constant. Ignored by `variant 1`, which has no specular response. |
| `tip_taper` | float | `0.0` | `variant 2` only. Root→tip thinning + transmission ramp. `0` = uniform fiber. |
| `min_pixel_width` | float | `1.0` | `variant 3` only. Pixel floor below which a fiber is widened and its alpha reduced to match. |

| `variant` | Model |
|-----------|-------|
| `0` | **Baseline** — `evalEyelashBSDF`, the original Marschner lobes. |
| `1` | **Matte fiber** — no R, no TRT, no env sheen; wrapped fiber diffuse + forward scatter. |
| `2` | **Tapered** — baseline plus a root→tip thickness and transmission taper. |
| `3` | **Coverage** — baseline plus energy-conserving sub-pixel coverage (hashed MSAA sample masking). |

These are competing candidates under evaluation, not a settled feature — see
`resources/scenes/eyelash_lab.json`, which renders all four side by side. Once one
wins, the losers and this selector go away. Note `variant 3` needs MSAA to have
samples to spend: at `"msaa": 1` it degenerates to the baseline.

### 6.4 `hair`

| Field | Type | Default |
|-------|------|---------|
| `eumelanine` | float | `1.3` |
| `pheomelanine` | float | `0.2` |
| `thickness` | float | `0.003` |
| `density` | float | `0.7` |
| `roughness` | float | `8.5` (deg) |
| `az_roughness` | float | `0.35` |
| `shift` | float | `-5.2` (deg) |
| `ior` | float | `1.55` |
| `R`, `TT`, `TRT` | bool | `true` |
| `R_power`, `TT_power`, `TRT_power` | float | `4, 2, 4` |
| `use_scatter` | bool | `false` |
| `use_pigmentation` | bool | `true` |

### 6.5 `hairdisney`

| Field | Type | Default |
|-------|------|---------|
| `r_color`, `tt_color`, `trt_color` | vec3 | renderer defaults |
| `backscatter_color`, `frontscatter_color` | vec3 | renderer defaults |
| `r_intensity`, `tt_intensity`, `trt_intensity` | float | `1.0` |
| `glints_intensity`, `frontscatter_intensity`, `backscatter_intensity` | float | `1.0` |
| `thickness`, `density`, `roughness`, `az_roughness`, `shift`, `ior` | float | — |
| `R`, `TT`, `TRT` | bool | `true` |
| `use_scatter` | bool | `false` |
| `use_pigmentation` | bool | `true` |

### 6.6 `unlit`

| Field | Type | Default |
|-------|------|---------|
| `color` | vec4 | `[1,1,0.5,1]` (RGBA) |
| `color_texture` | texref | (none) |

### 6.8 `leaf`

Standalone `LeafMaterial` for foliage, rendered by `forward/leaf.glsl` through the
thin-surface BSDF (`scripts/BRDFs/thin_surface_BSDF.glsl`): GGX + Lambert reflection plus
GGX + Lambert transmission through the blade. Dielectric (F0 from IOR 1.5).
Leaf assets are expected to be **thickened** (geometry on both sides) — the shader does
no two-sided normal flipping. Every field is also editable in the HairViewer material panel.

| Field | Type | Default | Purpose |
|-------|------|---------|---------|
| `albedo` | vec3 | `[0.5,0.5,0.5]` | |
| `albedo_texture` | texref | (none) | |
| `albedo_weight` | float | `1.0` | Weight between `albedo` and the texture. |
| `opacity` | float | `1.0` | `< 1` enables alpha test. |
| `opacity_weight` | float | `0.0` | Weight between `opacity` and the albedo texture's alpha. `> 0` enables alpha test. |
| `roughness` | float | `0.5` | |
| `roughness_texture` | texref | (none) | Accepts a packed-atlas channel suffix (`:g`). |
| `roughness_weight` | float | `1.0` | |
| `occlusion` | float | `1.0` | |
| `occlusion_texture` | texref | (none) | Accepts a packed-atlas channel suffix (`:r`). |
| `occlusion_weight` | float | `1.0` | |
| `normal_texture` | texref | (none) | |
| `spec_trans` | vec3 or number | `[1, 1, 1]` | Per-channel fraction of the light hitting the back face that passes through the blade. It alone controls how much light is transmitted (`0` = none). A number applies to all three channels. |
| `diff_trans` | float | `1.0` | `[0, 2]`. Diffuse share of the transmitted light (the rest goes to the specular-transmission lobe), and how much diffuse reflection it takes away. `1` = half diffuse, half specular. |
| `culling` | `"back"` \| `"front"` \| `"none"` | `"none"` | Same as `pbr`. |

### 6.9 `leaf_v2`

`LeafV2Material`, the per-face leaf BSDF of the 2026-11 spec, rendered by `forward/leaf_v2.glsl`
through `scripts/BRDFs/thin_surface_BSDF_v2.glsl`. A material holds **one leaf face**
(adaxial or abaxial); give the two faces separate materials once an asset splits them into
primitives (e.g. via `extra_materials` + `primitive_materials`). Reflection is a Lambert term
weighted by `(1 − E)` plus GGX Cook-Torrance; transmission is `T ⊙ [(1 − w)(1 − E)(1 − E) c_r/π + w τ_dm]`: `w` blends a diffuse term and the
dual-microfacet lobe (Dai et al. 2009), both tinted by `T`.
Roughnesses are **perceptual**, like `leaf` and `pbr` (the shader uses GGX α = roughness²). Ambient is diffuse only:
reflection `(1 − E)·c_r·irradiance(n)` plus transmission `T·(1 − w)·(1 − E)·c_r·irradiance(−n)`. Shadows are still v1's
(see the TODO in `leaf_v2.glsl`). Screen-space SSS (and SSAO) apply as for `leaf`.
Every field is editable in the material panel.

| Field | Type | Default | Purpose |
|-------|------|---------|---------|
| `albedo` | vec3 | `[0.5,0.5,0.5]` | `c_r`, the diffuse reflectance colour. |
| `albedo_texture` | texref | (none) | |
| `albedo_weight` | float | `1.0` | Weight between `albedo` and the texture. |
| `opacity` | float | `1.0` | `< 1` enables alpha test. |
| `opacity_weight` | float | `0.0` | Weight between `opacity` and the albedo texture's alpha. `> 0` enables alpha test. |
| `roughness` | float | `0.7` | Reflection roughness (perceptual; α_r = roughness²). Drives `f_s` and both `(1 − E)` factors. |
| `roughness_texture` | texref | (none) | Perceptual. Accepts a packed-atlas channel suffix (`:g`). |
| `roughness_weight` | float | `1.0` | |
| `trans_roughness` | float | `0.7` | Transmission roughness of the dual-microfacet lobe (perceptual; α_t = trans_roughness²). |
| `relative_roughness` | float | `0.5` | Dual-microfacet slab blend α₂ (Dai's α), `[0, 1]`: `τ_dm = τ_top^α₂ · τ_bot^(1−α₂)`. 1 = rough light-side face / smooth viewed face, 0 = the opposite, 0.5 = geometric mean. |
| `ior` | float | `1.45` | Slab index of refraction η; sets `F0 = ((η−1)/(η+1))²` for `f_s`, `E` and the lobe. |
| `transmittance` | vec3 or number | `[1, 1, 1]` | `T`: tint of the whole transmission, `T ⊙ [(1 − w)(1 − E)(1 − E) c_r/π + w τ_dm]`. Clamped to `[0, 1]` per channel. A number applies to all three channels. |
| `transmission_directionality` | float | `0.5` | `w`, clamped to `[0, 1]` in the shader: blend between diffuse transmission (weight `1 − w`, direct and ambient) and the dual-microfacet lobe (weight `w`). |
| `occlusion` | float | `1.0` | |
| `occlusion_texture` | texref | (none) | Accepts a packed-atlas channel suffix (`:r`). |
| `occlusion_weight` | float | `1.0` | |
| `normal_texture` | texref | (none) | |
| `culling` | `"back"` \| `"front"` \| `"none"` | `"none"` | Same as `pbr`. |

Example: `resources/scenes/plant_test_v2.json`.

### 6.7 Texture references (`texref`)

A `texref` is a JSON string:

- `"path/to/file.png"` — relative to `resourcesPath`; loaded via `Tools::Loaders::load_texture`. Color-channel textures use `TEXTURE_FORMAT_TYPE_COLOR`; normal/tangent maps use `TEXTURE_FORMAT_TYPE_NORMAL`.
- `"path/to/file.png:<r|g|b|a>"` — one channel of a **packed atlas** (see below).
- `"$GLB[<name>]"` — an image embedded in the same mesh's GLB, by glTF image name (only meaningful when the mesh `type` is `"glb"`). Used by **baked** self-contained GLBs (see CLAUDE.md → "Self-Contained Character GLBs").
- `"$GLB[<name>:<r|g|b|a>]"` — one channel of an embedded packed atlas.
- `"$GLB[N]"` — legacy: embedded image by index. Out-of-range indexes log a warning and resolve to null.
- `null` or `""` — no texture.

**Packed atlases.** A `:<channel>` suffix says "this map is one channel of a shared image". It is honoured by the five slots the shader can swizzle — `roughness_texture`, `metallic_texture`, `occlusion_texture`, `curvature_texture`, `scattering_texture` — which then share **one** decoded texture and sample their own channel, e.g.

```json
"occlusion_texture":  "textures/alex/T-Alex-ORM.png:r",
"roughness_texture":  "textures/alex/T-Alex-ORM.png:g",
"metallic_texture":   "textures/alex/T-Alex-ORM.png:b",
"curvature_texture":  "textures/alex/T-Alex-CS.png:r",
"scattering_texture": "textures/alex/T-Alex-CS.png:g"
```

Any other slot logs a warning and ignores the suffix (it always samples R). Without a suffix, behaviour is unchanged: the whole image is loaded and sampled from R.

**Baked GLBs.** When a character GLB has been baked (each glTF material carries an engine block in `extras.vkfw_material`), the mesh's `material` / `extra_materials` / `primitive_materials` fields are **optional** — the baked block is the base and the scene JSON only supplies overrides, merged per-key (`merge_patch`, JSON wins). An unbaked GLB behaves exactly as before (the JSON defines the whole material). See CLAUDE.md and `tools/bake_glb_material.py`.

---

## 7. `scene` (globals)

```json
"scene": {
  "ambient_color":     [0.05, 0.05, 0.05],
  "ambient_intensity": 0.1,
  "use_ibl":           true,
  "fog":   { "enabled": false, "color": [0.2,0.2,0.2], "intensity": 20.0 },
  "skybox": { "hdri": "textures/studio_demo.hdr", "intensity": 1.0, "rotation": 0.0, "blurriness": 0.0 }
}
```

All fields optional. `skybox.hdri` is required if `skybox` is present.
Setting a skybox implicitly enables IBL.

---

## 8. `renderer` (per-scene renderer hooks)

```json
"renderer": {
  "clear_color":     [0.0, 0.0, 0.0, 1.0],
  "sss_scatter_lut": "textures/scatterDistance.png",
  "sss_scatter_distance": [1.0, 1.0, 1.0],
  "sss_max_scatter": 0.05,
  "msaa":            8
}
```

| Field | Notes |
|-------|-------|
| `clear_color` | Returned in `LoadResult.clearColor`; the application is responsible for applying it during renderer construction (ZoneRenderer sets it in `init()` before `setup()`; ZoneExporter does the same). |
| `sss_scatter_lut` | Path applied to `ForwardRenderer::load_sss_scatter_lut` if `renderer` is non-null. Deferred internally if the renderer hasn't initialized yet. Since the leaf SSS rewrite the SSS pass no longer samples it; only `physically_based.glsl` uses it (forward binding 14: d'Eon detail-normal blur, sheen tint). |
| `sss_scatter_distance` | Global **per-channel** Burley scatter distance **colour** (`[r, g, b]`, or one number for all three) for the screen-space SSS blur (`ssss.glsl`): the ratio between channels. The blur uses `d = sss_scatter_distance · sss_max_scatter` (view-space = world units). Applied through `ForwardRenderer::set_sss_scatter_distance` (deferred if the passes don't exist yet). Renderer panel: **Scatter Distance** colour picker. Default `[1, 1, 1]`. |
| `sss_max_scatter` | Scale of `sss_scatter_distance` (world units), as `ssss_humans.glsl` scales its LUT colour. Applied through `ForwardRenderer::set_sss_max_scatter` (deferred if the passes don't exist yet). Renderer panel: **Max Scatter** float. Default `0.05`. |
| `msaa` | Hardware MSAA sample count baked into the renderpasses. Valid values: `1` (off), `4`, `8`. (Higher counts exist in the engine enum but the forward HDR target is `R32G32B32A32_SFLOAT`, which caps at 8× on most GPUs — values >8 are rejected with a warning.) Read via `scene_loader::peek_msaa()` *before* the renderer is constructed (it can't be changed live since MSAA is baked into renderpass attachment descriptions and pipelines). ZoneRenderer honors it automatically; ZoneExporter keeps `--msaa` from the CLI authoritative. The GUI shows the active value read-only in the Forward Renderer panel. |

---

## 9. Animation binding

Per-mesh `"animation"` is **optional**. Behavior:

- **ZoneRenderer**: loads the scene's animation reference as-is. If no mesh declares one, no animation plays (rest pose).
- **ZoneExporter with positional `<animation.json>` arg**: that arg **overrides** the first mesh's `animation` field. If no mesh declares an animation, the first skinned mesh receives the override. If no mesh is animated or skinned, a warning is logged and the scene renders without animation.

Result lookup (`LoadResult.primaryAnimated`) returns the mesh that received the
animation, so ZoneExporter can derive the frame budget from the animation header.

---

## 10. Worked example

`resources/scenes/maria.json` — the current default configuration. The Maria
mesh declares **no `material`** (its PBR materials + skin/eye maps are baked into
`maria.glb`); the strand hair/brows/lashes reference shared materials from the
`materials` library and bind to the head surface via `bind_to`:

```json
{
  "name": "maria",
  "camera": { "position": [0,2.5,-10], "near": 0.1, "far": 100, "fov": 40 },
  "lights": [{
    "type": "point", "name": "PointLight",
    "position": [7,5,-9], "intensity": 10.0,
    "shadow_fov": 120, "shadow_bias": 0.0002, "shadow_near": 0.1,
    "area_of_effect": 30, "dummy_mesh": "sphere.obj", "dummy_visible": false
  }],
  "materials": {
    "maria_hair": {
      "type": "hairepic", "thickness": 0.001, "use_pigmentation": true,
      "eumelanine": 0.4, "pheomelanine": 0.6, "roughness": 0.5,
      "specular": 0.4, "root_darkening": 0.3, "variability": 0.25, "scatter_boost": 0.1
    },
    "maria_eyelashes": {
      "type": "eyelash", "thickness": 0.001, "use_pigmentation": true,
      "eumelanine": 0.45, "pheomelanine": 0.2, "roughness": 0.65,
      "specular": 0.05, "R_power": 0.25, "TT_power": 2.5, "TRT_power": 0.2,
      "use_backlit": true, "scatter_boost": 0.15, "root_darkening": 0.2,
      "variability": 0.2, "use_glints": false
    }
  },
  "meshes": [
    {
      "name": "Maria", "type": "glb", "file": "models/maria/maria.glb",
      "glb_mesh_index": -1,
      "position": [0,-12.6,0.2], "scale": 10, "rotation": [0,180,0],
      "animation": "animations/test_anim.json"
    },
    {
      "name": "Hair", "type": "hair", "file": "models/maria/maria.hair",
      "position": [-0.011,-0.555,-0.04], "scale": 0.01, "rotation": [90,180,180],
      "material": "maria_hair", "bind_to": "Maria"
    },
    {
      "name": "Eyebrows", "type": "hair", "file": "models/maria/eyebrows.hair",
      "position": [-0.01,-0.61,-0.032], "scale": 0.01, "rotation": [90,180,180],
      "material": "maria_hair", "bind_to": "Maria"
    },
    {
      "name": "Eyelashes", "type": "hair", "file": "models/maria/eyelashes.hair",
      "position": [-0.01,-0.61,-0.032], "scale": 0.01, "rotation": [90,180,180],
      "material": "maria_eyelashes", "bind_to": "Maria"
    }
  ],
  "scene": {
    "ambient_color": [0.05,0.05,0.05], "ambient_intensity": 1.0,
    "skybox": { "hdri": "textures/nature_demo.hdr", "intensity": 1.0, "rotation": 290 },
    "use_ibl": true, "fog": { "enabled": false }
  },
  "renderer": {
    "clear_color": [0,0,0,1],
    "sss_scatter_lut": "textures/scatterDistance/monk05.png",
    "msaa": 8,
    "dof": { "enabled": true, "focus_distance": 8, "focus_range": 6,
             "near_blur_scale": 1, "far_blur_scale": 2, "max_blur": 8 }
  }
}
```
