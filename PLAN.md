# Plan

Forward-looking work for this project. Completed features are tracked in git history; reference docs live in `CLAUDE.md`, `ANIMATION.md`, and `SCENE.md`.

---

## Open

### Leaf BSDF v2 — remaining work (2026-12-01)

The v2 model (`leaf_v2`, see the Done entry below) covers direct lights only. Still to do:
- [x] **Diffuse transmission weighted by (1 − w) (user request, 2026-12-02).** `f_t = T ⊙ [(1 − w)(1 − E_l)(1 − E_v) c_r/π + w·τ_dm]`:
  w now blends diffuse and lobe (thin leaves scatter and absorb less, so less diffuse). The ambient transmission gets the
  same `(1 − w)`; `backIrr` (direct + ambient) carries it, so the SSS reconstruction stays exact. Compiles;
  `--frames 10` on `plant_compare.json` exits 0.
- [x] **Ambient for v2 (2026-12-02).** Diffuse only: reflection `(1 − E_v)·c_r·irr(n)`, transmission
  `T·(1 − E_v)·c_r·irr(−n)`, both × AO; flat ambient lights both sides when IBL is off. User decisions: one `(1 − E_v)`
  (no entry factor, not Ē), AO on both, same split for flat ambient; no ambient lobe/specular (no prefiltered env map).
  Irradiance map confirmed to store E/π (`irradiance_compute.glsl`), so no extra π. SSS: reflected → `diffuseIrr`,
  transmitted → `backIrr`, exact. Compiles; `--frames 10` on `plant_compare.json` exits 0.
- [ ] **Transmission shadow bias** (spec open point 4). With the light behind the leaf the opposite
  face is in the shadow map; the test needs a bias through the leaf thickness. Shadows are still v1's.
- [ ] **Visual validation** in ZoneRenderer (`plant_test_v2.json`, front- and back-lit; compare to
  `plant_test.json`). The headless check could not run, see the next item.
- [ ] **ZoneExporter segfault in a Debug preset build** (not leaf-related; reproduced on the default
  `maria.json`): `HairScatteringPass::setup_uniforms` → `set_descriptor_write` of
  `ResourceManager::HAIR_FAR_FIELD_DIST` (binding 2) crashes in the NVIDIA driver during
  `renderer->init()`. Also: `discover_resources_path()` does not find `resources/` from a preset
  build dir (`build/<preset>/`); it only checks `<exe>/resources` and `<exe>/../resources`.
- [ ] Optional: per-face parameters on real assets (front/back faces as separate primitives) once the
  fits exist; τ_dm reciprocity (Dai's asymmetric denominators) if the fits show it matters.

### Viewport selection, outline + gizmo overhaul + GUI theme (2026-09-28) — done, validated by the user

Supersedes the 2026-07-27 deferred "viewport selection + outline" note. User decisions (2026-09-28):
CPU raycast picking, outline = solid where visible + faint where occluded, gizmo controls in a
floating viewport toolbar, and all proposed extras. Full description in CLAUDE.md
("Viewport tools: selection, gizmo, outline").

- [x] **A. Gizmo Euler-order fix** — the "weird movements" bug. `ImGuizmo::DecomposeMatrixToComponents`
  assumes `Rz·Ry·Rx`; `Object3D` composes `Rx·Ry·Rz`, so every changed frame rewrote multi-axis
  rotations (0.97 max matrix error). New `transform_utils::decompose` (engine order + nearest
  equivalent Euler triple + gimbal handling): 200k random round-trips max err 3.6e-6, identity on
  its own angles, smooth through a 360° drag.
- [x] **B. Single selection state** — `SceneExplorerWidget::set_selected_object` (keeps
  `is_selected()` in sync), selected row highlighted + scrolled into view on viewport picks.
- [x] **C. Viewport toolbar** — `ViewportWidget` drawn via the new `GUIOverlay::add_viewport_widget`
  hook, independent of the panels; pivot now defaults to **Center**.
- [x] **D. Click-to-select** — `src/picking.{h,cpp}`; background click deselects; drags still orbit.
- [x] **E. Selection outline** — `OutlineMaskPass` + `OutlineCompositePass` (passes 9/10, FXAA → 11,
  tonemapping always offscreen).
- [x] **F. Extras** — `F` focus, `Esc` deselect-then-quit, Ctrl = invert snap, per-type gizmo rules
  (+ directional-light aim arrow), undo/redo with a toolbar + `Ctrl+Z/Y`.
- [x] **G. GUI stylesheet redesign (2026-09-28).** Options offered: loading-screen match, studio
  graphite, warm filament, glass minimal. User chose **Slate** (loading-screen match) as the
  default and kept the live picker with **Warm filament** and **ImGui default** as alternatives
  (EXPLORER → Interface → Theme). `src/gui_theme.{h,cpp}` + engine hook
  `GUIOverlay::set_style_callback` (replaces the per-frame `StyleColorsDark()`); colours are
  sRGB-authored and linearised (sRGB swapchain); themes also restyle the panels (which push their
  own rounding/padding/border every frame) and switch the body font to Roboto Medium 15 px.
  Not doable with ImGui: letter-spaced ("S C E N E") headers — section headers use the themed
  separator style instead. Validated by the user on their display.

**Issues found + solutions:**
- *No outline at all at first.* `AttachmentInfo`'s constructor writes `clearValue.depthStencil.depth = 1`
  into the `VkClearValue` union → every colour attachment clears to R = 1 → mask read "covered"
  everywhere. The mask now resets `clearValue.color`. (Engine-wide gotcha, documented in CLAUDE.md.)
- *Startup segfault in `ShaderSource::read_file`.* Comments before the first `#shader` go to stage
  index −1. Moved the header comments below `#version` (documented).
- *`active` is a reserved GLSL word* (push-constant field) → renamed `enabled`.
- *`Widget` had a non-virtual destructor* while widgets are deleted through `Widget*` (derived members
  leaked) → made virtual.
- *Toolbar overlapped the Explorer on narrow windows* → clamped between the panels.
- *Gizmo usually off-screen* (maria's origin is at her feet) → pivot default Center.

**Verified (2026-09-28):** Debug `ZoneRenderer --frames 10 --log-level warn` clean (default, and with
FXAA forced on / `-aa none` via a temporary build). Interactive run in a nested Xephyr display driven
by XTest (so the real desktop was untouched): pick face vs hair vs background (nearest-hit correct,
13–17 ms per click), outline around a triangle mesh (faint where hidden under hair) and around the
groom envelope, F focus, rotate ring drag on the 180°-Y character (rigid in-plane rotation),
Ctrl+Z/Ctrl+Y (frames match before/after), background-click deselect, orbit drag doesn't select,
point-light / camera toolbar rules, Esc deselect then quit; no validation errors in the live session.
Release `ZoneExporter` renders all frames through the new chain (encode failed only because the
system `ffmpeg` can't load `libblas.so.3` on this machine — environment, not this change).
**Not verified:** outline *colour* (the Xephyr capture path garbles colour), eyelash/eyebrow picking
at normal framing, bit-exactness of exports vs. the previous build (the composite passthrough is a
`texelFetch` copy, so it should be identical).

**Notes / follow-ups:**
- `F` moves the camera but not the DoF focus distance, so with DoF on the framed object can be
  blurred (seen on maria). Could optionally refocus DoF on focus.
- Picking is brute force; per-frame hover highlighting would need a BVH or a GPU ID pass.

### Eyelash shading study — round 1 awaiting user judgement (2026-07-22)

**Goal (user):** decide what the eyelash shader *should be*, methodically, instead of tuning the existing one further. Approach agreed: an isolated test scene with several competing models rendered side by side, then roll the winner out to all four characters (only maria has an `eyelash` material today).

**Decisions (locked with user):** lashes on a **neutral card backdrop** (not fully isolated — an isolated groom is backlit in every pixel and biases tuning); **four models** V0/V1/V2/V3 as below; **one far directional key + the existing orbit toggle** for front→side→back sweeps; Claude **pre-filters headlessly** via SLViewer before the user looks.

**Built:**
- `EyelashMaterial` gained a `Variant` selector plus `sheen_scale` / `tip_taper` / `min_pixel_width`, packed into the free `dataSlot9` via a `get_uniforms()` override (epic hair uses slots 1–8 → no UBO layout change). JSON keys + GUI controls wired.
- One shader, four models, so all render in the same frame under identical lighting and a model can be flipped live:
  - **V0 Baseline** — original `evalEyelashBSDF`. Control.
  - **V1 Matte fiber** — `evalMatteLash`: no R/TRT/env-sheen, wrapped fiber diffuse + forward scatter.
  - **V2 Tapered** — root→tip thinning (geometry stage) + transmission ramp (fragment stage).
  - **V3 Coverage** — energy-conserving sub-pixel width; resurrects the commented-out projected-width code and spends the inverse as partial MSAA coverage via hashed `gl_SampleMask`.
- `resources/scenes/eyelash_lab.json` (2×2 grid, V0 top-left → V3 bottom-right) + `resources/models/lab_card.obj`.
- **V3 is also live on `maria.json`** (`"variant": 3`) at the user's request, for an in-context look. `SCENE_PATH` is back on `scenes/maria.json`.

**Fixed along the way:**
- `HairTransmittanceMask::visibility` was read unconditionally but only assigned under `advShadows` — an uninitialized read into the scattering term whenever `adv_shadows: false`. Now initialized to 1.0.
- The hair material UBO block ends `float variability; vec3 tintColor;`; under std140 that `vec3` pads to offset 128 while the CPU packs the tint at 116, so anything added after it lands a slot late. The eyelash shader declares the tint as three floats. (`tintColor` is unused by both hair shaders, so the epic path was never affected.)
- **V3 erased the lashes entirely on maria** — visible only once it was put on a real character, not in the lab. Fixed-function `alphaToCoverage` picks its sample pattern from the alpha *value*, so every fiber in a lash line (all at nearly the same ~0.15 px coverage) resolved onto the *same* subsample and the mass never accumulated → the whole lash line at 1/8 intensity. The lab groom is ~5× larger on screen, which hid it completely. Isolated by re-rendering with `min_pixel_width: 0.05` (widening disabled): that matched V0 to within noise, proving the geometry path was fine and the alpha was the culprit. Now `alphaToCoverage` is off and the fragment shader writes `gl_SampleMask[0]` itself — a hashed subset of `gl_SampleMaskIn` with stochastic rounding, keyed on the per-strand random + `gl_FragCoord` so it is temporally stable. **Lesson: validate a screen-space model at real character scale, not just in the lab.**
- V1 first landed **brighter and warmer than the baseline** it exists to calm down — it skipped the dual-scattering bookkeeping and fed `baseColor` (a *scattered* fiber colour) straight into a Lambert-ish lobe. Now applies `globalScattering`/`localScattering`/`opaqueVisibility` and a `MATTE_DIFFUSE_GAIN` (0.3). All four models now sit within the same brightness band.

**Verified:** ZoneRenderer (Debug) and SLViewer both build; eyelash shader compiles under `glslc` (only the 3 documented dead-code skips); `--frames 10` on the lab scene shows only the pre-existing swapchain-semaphore/descriptor-pool messages; `maria.json` re-rendered unchanged (no regression from `alphaToCoverage`). Each grid cell was diffed pixel-wise against a single-variant reference render to prove it shows the model it is labelled with — this caught that **the engine maps world −X to screen-right**, so the grid's X positions are mirrored to match the naming.

**Pending — user judgement.** Which model (or mix) wins. Then: lock params, delete the losing branches and the selector, give alex/javi/nadia `eyelash` materials, restore `SCENE_PATH`.

> ⚠️ **Round 1 above is invalidated and must be re-run.** Two bugs found on 2026-07-22 (see below)
> mean the lab renders were lit with the TT lobe silently disabled, and the maria regression check
> was comparing two bald frames. Neither the V0–V3 ranking nor the "no regression" claim survives.

#### RESOLVED: the "sharp reflection" is the TT lobe clipping to white (2026-07-22)

**User's report:** a sharp reflection on maria's lashes at certain angles; turning `TT` off
makes it go away. **Verdict: the user's instinct was right — it is not a reflection.** It is
the transmission lobe saturating to pure white. Reproduced headlessly and A/B'd; see below.

**What the measurements showed.**
- **R and TRT contribute essentially nothing** on this material. With `specular: 0.05` /
  `R_power: 0.25` / `TRT_power: 0.2`, an isolated-groom probe rendered with R+TRT disabled is
  within ~1% of the full material at every light angle. Backlit, the eyelash *is* the TT lobe.
- **The non-legacy absorption barely absorbs on a dark fiber.** `Tp = exp(-A*2*|1 - (h a)^2/cosThetaD|)`
  with maria's melanin lands around **0.6–0.7 per channel** and nearly flat in `h`; the legacy
  `pow(baseColor, 0.5*sqrt(1-(h a)^2)/cosThetaD)` lands around **0.3** and keeps the colour
  ratio. Multiplied by `TT_power: 2.5`, the non-legacy path drives all three channels past 1.0
  at once — and *clipping all three channels is what turns a warm translucent glow into a
  white specular-looking streak*. The "sharpness" is the clip edge, not a narrow lobe.
- The narrow-`beta[1]` theory from the first pass is **wrong at this roughness**: at
  `roughness: 0.65`, `beta[1] = r^2*0.5 ≈ 0.21`, which is broad. Discard it.
- **The suspect line is not a local transcription error.** `exp(-AbsorptionColor * 2 * abs(1 - Pow2(h*a) / CosThetaD))`
  is what Epic's `HairShading.ush` itself contains — missing `sqrt` and all. So the fix is to
  *select the other branch*, not to "correct" the formula.

**A/B on maria** (camera on the eye, key at `[-9, 4, 6]` — a lateral rim angle where the lashes
clear the head's own shadow; measured over the pixels TT actually changes):

| config | clipped px (>230) | warmth (R−B) | crop mean |
|---|---|---|---|
| as-is | 664 | 49.7 | 74.0 |
| `use_legacy_absorption: true` | **314** | **61.0** | 71.2 |
| `TT_power: 1.0` | 279 | 54.6 | 71.1 |
| `TT: false` | 233 | 56.9 | 67.9 |

Visually: as-is has hard white tips; legacy turns them **golden and keeps the translucency**;
`TT_power: 1.0` still reads white (it scales the lobe but does not restore the colour ratio);
`TT: false` kills the glow and the lashes go dead. **Recommendation: `use_legacy_absorption: true`**,
leaving `TT_power` alone. Not applied — the user picks.

**Scope note (unchanged, now confirmed visually):** `evalEpicHairBSDF` has the same absorption
branch, and `maria_hair` also leaves `use_legacy_absorption` unset — maria's scalp hair blows out
to white streaks in exactly the same way in these renders. Any decision should cover both.

`use_legacy_absorption` is **now settable from scene JSON** (`build_hairepic` in `src/scene_loader.cpp`);
previously only the GUI checkbox could reach it.

#### Round 2 — lab re-run with the light fixed, plus a 5th variant (2026-07-22)

**Done at user request:** re-ran the eyelash comparison now that directional lights work,
and added **legacy absorption as a 5th option**. It is a *material flag*, not a lighting
model, so it did NOT get an enum value — it rides as `use_legacy_absorption` on a
baseline cell. That keeps the `Variant` enum meaning "lighting model" and lets the flag
combine with any variant (which turned out to matter, see below).

**The grid turned out to be untrustworthy — again, and for a new reason.** With
*identical* material in all five cells, the top row renders ~3.2× the lash contrast of
the bottom row, and under a `TT_power` boost only the top row develops a highlight at
all. Reproducible with the mesh declaration order reversed, so it tracks **position**,
not draw order. Ruled out: the shared hair voxel volume (`adv_shadows: false` barely
changes it) and view-vector spread (a 9.5° long lens cuts `dot(-L,V)` variation to ~10%
and does not fix it). **Mechanism still unexplained — open question.** Also: repeat
renders of the same scene differ by ~1.0 mean abs diff per cell, so this scene is **not
deterministic** and small numeric comparisons on it mean nothing.

So the grid is now documented as an eyeball-only tool, and the real comparison moved to
**`resources/scenes/eyelash_solo.json`** — one groom, centred, rendered once per
variant. Same groom, same screen position, same light; only the material changes.

**Results (solo scene, 3/4 back rim key):**

| variant | "ink" (total contrast) | clipped px >200 | warmth (R−B) |
|---|---|---|---|
| V0 baseline | 384 | 392 | 35.0 |
| V1 matte fiber | 297 | **0** | 40.8 |
| V2 tapered | 287 | 487 | 34.7 |
| V3 coverage | **948** | 1214 | 37.1 |
| V4 baseline + legacy abs | 332 | 40 | 41.5 |
| **V3 coverage + legacy abs** | **786** | **159** | **45.4** |

**The two winners fix different, orthogonal problems** — V3 fixes *density* (a
`thickness: 0.001` fiber is sub-pixel, so the rasterizer drops most of the lash line;
coverage widens and pays it back as partial MSAA coverage), and legacy absorption fixes
the *white blowout* (see the RESOLVED section above). Combining them keeps 83% of V3's
density while cutting clipping 8× and giving the warmest highlights — visually a defined
lash line with golden rather than blown-white tips. **Recommended: `variant: 3` +
`use_legacy_absorption: true`.** V1 matte never clips but reads flat and lifeless; V2
tapered is V0 with less mass.

**Not applied to any character yet — awaiting the user's eyeball.** Contact sheets from
this run: `lash_variants.png` (all five) and `lash_best.png` (V0 / V3 / V4 / V3+legacy).

#### LANDED on maria (2026-07-22)

`maria_eyelashes`: `variant: 3`, `min_pixel_width: 1.0`, `use_legacy_absorption: true`,
**`TT_power: 2.5 -> 0.25`** (user dialled it in the GUI and picked 0.25).
`maria_hair`: `use_legacy_absorption: true`.

**Correction to my own recommendation.** I proposed legacy absorption as the fix for the
"too reflective" lashes; it was not sufficient and the user was right to push back. It cuts
`Tp` roughly 0.65 -> 0.30, i.e. **~2x on TT amplitude plus a warmer tint** — but TT was
running 5–10x over the clipping point, so halving it only rescued the pixels that were
marginally over and left the blown core white. The amplitude knob is **`TT_power`**, and
that is what actually solved it. Legacy absorption is still worth keeping: once TT is low
enough not to clip, its warm tint is visible instead of being crushed to white.

**Question answered: can the eyelashes go back to the scalp-hair shader with just a
different TT value? No.** `evalEpicHairBSDF` has no `Rpower`/`TTpower`/`TRTpower` factors
and no `backlit` term — its lobes are `Mp * Np * Fp * Tp * grazingTerm`. A `hairepic`
material would silently ignore `TT_power: 0.25`, which is the knob the whole tuning now
rests on. Exposing those powers is precisely why `evalEyelashBSDF` exists. Additionally
`variant: 3`'s sub-pixel coverage has no epic-path equivalent and is what supplies the lash
density. Both load bearing — the shaders cannot be merged as things stand.

**Also fixed:** `hair_strand_epic.glsl` still had the uninitialized `transMask.visibility`
read (only assigned under `advShadows`, read unconditionally) that was fixed in the eyelash
shader earlier. Now initialized to 1.0 there too.

**Rolled out to all four (2026-07-22).** `alex`/`javi`/`nadia` each gained a
`<char>_eyelashes` material with maria's approved shading block, and their `<char>_hair`
material gained `use_legacy_absorption: true` (which also covers the eyebrows, since those
share it). **Pigmentation is per character, not copied:** each lash material takes its own
character's hair `eumelanine` (alex 0.8, javi 0.9, nadia 1.0) rather than maria's 0.45,
because the eyebrows use the hair material — copying maria's value verbatim would have left
nadia's lashes visibly lighter than her own brows. `pheomelanine` is 0.2 for all, mirroring
maria. Note javi's Eyelashes mesh points at `models/nadia/eyelashes.hair` (shared groom).

**Still open from the study:** the variant selector is still in place with all four models
(nothing deleted), and the grid's positional bias is unexplained.

#### Two bugs found while investigating the above (2026-07-22)

**1. Directional lights were broken for every hair shader — FIXED.**
`Core::DirectionalLight::get_uniforms` packs the light *direction* (view space, `w=0`) into
`LightUniform::position`. `physically_based.glsl` branches on `DIRECTIONAL_LIGHT` and uses it as
a direction; **`hair_strand_epic.glsl` and `eyelash_strand.glsl` did not** — they always did
`normalize(position - fragPos)`, which places the light one unit from the view origin. That
collapses `L` onto `V` (a headlight), which pins `inBacklit = saturate(dot(-L, V))` at ~0 and
**silently disables the entire TT lobe**. Both shaders now use the same branch as the PBR path;
the `computeHairShadowCone` direction was transformed as a point too and is fixed the same way.

*Consequence for the eyelash study:* **`resources/scenes/eyelash_lab.json` was lit by exactly this
broken path**, so its whole V0–V3 comparison ran with TT dead — i.e. with the dominant eyelash lobe
switched off. The lab needs re-rendering before its round-1 conclusions mean anything. Its `direction`
field is also backwards: the engine's convention is **direction points toward the light** (that is how
`physically_based.glsl` consumes it), and the lab sets `-normalize(position)`.

**2. SLViewer's first captured frame renders without surface-bound strand hair — FIXED 2026-07-27.**
Frame 0 of every headless export used to be **bald** (no scalp hair, brows or lashes); frames 1+ were
correct. Binding itself succeeded — it was the first frame only. Proven by making the strand materials
20x brighter and thicker: frame 0 stayed pixel-identical, frame 1 showed the hair.
- *Root cause (confirmed):* geometry is uploaded to the GPU *lazily* on the first `render()`
  (`ResourceManager::upload_geometry_data` → `Device::upload_vertex_arrays` seeds animatable-VBO ring
  region 0 with the raw groom vertices, then sets `loadedOnGPU=true`). On a cold frame 0 the binder's
  `update()` ran *before* that upload, so `Geometry::upload_vertices` bailed on `!loadedOnGPU` and the
  binder's deformed vertices never reached the GPU — the draw showed the seeded groom region (off-frame
  = bald). It was a first-frame warm-up issue, **not** a permanent one-frame lag.
- *Fix:* `SLApplication::init()` now runs one throwaway warm-up `render(m_scene)` after `setup()` and
  *before* the capture callback is registered — it forces the lazy upload, writes nothing to disk
  (`render()` guards a null pre-submit callback), and does not advance the animation or frame counter.
- *Verification (A/B):* warm-up off → `mean|frame0−frame1|` ≈ 1.5 (≈7× the ~0.2 run-to-run noise
  floor); warm-up on → ≈ 0.2 (noise-level). `frame_00000.png` is now safe to read.
- *Impact on the old record:* last session's "maria re-rendered unchanged (no regression)" check and
  the V0-vs-V3 eye-crop diffs were computed from frame 0, i.e. **from two bald renders** — those
  numbers were meaningless. Re-measure from the fixed build if they still matter.
- Both viewers now **log an error** when a hair sidecar is missing or fails to load, instead of
  silently rendering an off-frame groom.

**Round-2 ideas if none of the four is enough:**
- **Shape/clumping.** The groom geometry matters more than the BSDF past a point — clumping, curl and per-strand length variation would do more than further shader work.
- **Sheen falloff.** `sheen_scale` is still a flat damp; a grazing-angle falloff may read cleaner than a constant.
- **Per-character grooms differ** (maria/nadia share an 856-strand groom, alex 816, javi only 321), so the winning params may not transfer unchanged.

### Unify the eyelash and epic-hair shaders (proposed 2026-07-22)

**Recommendation: yes, do this — but only after the variant study is closed out.**
`eyelash_strand.glsl` and `hair_strand_epic.glsl` are ~95% the same file, and they are
**already drifting in ways that cost real debugging time**. Two bugs this session had to be
found and fixed *twice*, once per copy: the uninitialized `transMask.visibility` read, and
the directional-light `L` derivation. The second one silently disabled the whole TT lobe
under a directional key and invalidated a full round of the eyelash study before anyone
noticed. That is the actual argument for merging — not tidiness.

**What genuinely differs today** (checked, not assumed):
1. `evalEpicHairBSDF` has **no `Rpower`/`TTpower`/`TRTpower` factors and no `backlit` term** —
   its lobes are `Mp * Np * Fp * Tp * grazingTerm`. `evalEyelashBSDF` is the same maths with
   those four wired in. That is the whole BSDF-level difference.
2. The eyelash path carries the `Variant` selector and its `dataSlot9` block
   (`variant`, `sheen_scale`, `tip_taper`, `min_pixel_width`).
3. `variant: 3`'s sub-pixel coverage (quad widening + hashed `gl_SampleMask`) exists only on
   the eyelash path.

**Two-step plan:**
- **Step 1 — fold the powers into `evalEpicHairBSDF`.** Add the three power multipliers and
  the backlit gate, defaulting to `1.0` / `1.0` / `1.0` / `backlit = 1.0`. With those defaults
  the expression is *algebraically identical* to today's, so existing hair is unchanged — that
  is the safety property that makes this low risk, and it is verifiable by rendering maria
  before/after and diffing. `evalEyelashBSDF` then becomes redundant and gets deleted.
  Note `TT_power` currently does nothing on `hairepic` materials, so this also *gains* the
  scalp hair a knob it should always have had.
- **Step 2 — promote coverage from a variant to a material flag** on the shared hair path.
  Scalp hair has the identical sub-pixel problem (`thickness: 0.001` projects to ~0.15 px), so
  this likely **improves hair too**, not just lashes. At that point `eyelash_strand.glsl` has no
  reason to exist and `EyelashMaterial` collapses to a thin `HairEpicMaterial` preset.

**Blocker:** the `Variant` enum still holds V1 matte and V2 tapered, which are eyelash-only
experiments that lost. Delete those first (see the study above); what remains is
baseline + coverage, which is a flag, not a shader.

**Watch out for:** `EyelashMaterial::get_uniforms()` packs `dataSlot9`. If the material classes
merge, `HairEpicMaterial` must own those slots (9–11 are free, so no UBO layout change), and
`eyelash_strand.glsl`'s std140 workaround — declaring `tintColor` as three separate floats —
has to survive the merge or every field after it shifts a slot.

### Renderer performance — opportunities for future work (notes 2026-06-24)

After fixing the host-visible-`posSSBO` regression (see Done, 2026-06-24), these are the remaining per-frame costs worth attacking, roughly highest-leverage first. None are started; each notes where it lives and the risk.

**CPU (per-frame, single-threaded — scales with vertex/strand count):**
1. **Hair positions are repacked + uploaded each animating frame.** `cycle_animatable_upload` builds a `Vec4` per vertex into `posStaging` (≈1.35M verts for maria) on top of the interleaved VBO upload, and the voxelization DMA-copies it to the device-local `posSSBO`. This is the live-voxel cost that keeps us a bit below develop2 when animating (see Done, 2026-06-24). To remove it: skin/deform on the **GPU** (compute) writing the packed device `posSSBO` directly — no CPU repack, no host→device copy. Largest payoff, largest effort; pairs with item 3.
2. **`apply_deformation` does two full vertex-array copies/frame** (`geometry.cpp:87` `deformed = vertexData`, then `:154` `deformedVertexData = deformed`). Reorder to upload first, then `deformedVertexData = std::move(deformed)` — saves one `N`-vertex copy per animating mesh per frame. Low risk; the binder reads `deformedVertexData` *after* the head's `apply_deformation` returns, so the move is safe.
3. **CPU skinning/morph + hair-binding reconstruction are scalar `for`-loops** (`apply_deformation`, `HairBinder::update`). For large grooms this dominates. Options, increasing effort: thread over strands/vertices (OpenMP/`std::for_each(par)`), SIMD the skin matrix×vertex, or move the whole deform+bind to a GPU compute pass (the CLAUDE.md hair-binding note already flags "GPU compute path is possible future work").

**GPU memory placement:**
4. **Animatable VBO is still `CPU_TO_GPU` (host-visible).** The hair `posSSBO` was moved to device-local (Done, 2026-06-24), but the VBO ring (~226 MB for maria) is still host-visible and read every frame as vertex input + as the bindless storage buffer for any consumer. Vertex fetch tolerates host-visible better than the voxelization march did, but if profiling shows the forward/shadow passes are PCIe-bound, give the VBO the same device-local + staging-ring treatment. Profile first.

**GPU shading (the bigger overall renderer cost):**
5. **Restored voxel cone-trace hair self-shadow** (`computeHairShadow` + `computeHairShadowCone` in `hair_strand_epic.glsl`) is the per-fragment shadow cost of the current hair look — several volume samples per light per fragment over the 256³ `HAIR_VOXEL_VOLUME`. The cheaper alternatives are already explored: the VSM-only path (`6c635e4`, fast but no hair-on-hair occlusion) and the abandoned Deep Opacity Map (see next entry). Revisit only once the look is locked.
6. **General forward-pass profiling** — the post-process chain (SSAO, SSS, bloom, DoF, tonemap, FXAA) runs full-res every frame; MSAA 8× resolves are not free. A GPU timestamp query per pass (the RHI already records command buffers per `IBasePass`) would show where the frame actually goes before guessing. Worth adding a debug timing readout before any GPU-side optimization.

### Hair self-shadow — Deep Opacity Map attempt (abandoned 2026-06-23, notes for future work)

**Goal.** Replace the voxel cone-trace hair self-shadow (which produced light-dependent
streak/wedge artifacts at 256³) with a directional, artifact-free hair-on-hair self-shadow,
to tame the backlit blonde glow without flattening front-lit colour. A non-directional
density "AO" was tried first and rejected (it dimmed equally in all directions → killed the
blonde, since inter-fiber multiple scattering *is* the blonde look). The directional
requirement led to a **Deep/Opacity Shadow Map** (Yuksel 2008).

**What was built (all reverted; reconstruct from this entry if needed).**
- New `HairDeepOpacityPass` (`core/passes/hair_deep_opacity_pass.{h,cpp}`), modeled on
  `VarianceShadowPass`: renders strand hair from each light's POV into an RGBA16F
  `sampler2DArray` (slice per light) via the same geometry-shader layer fan-out
  (`gl_Layer = lightId`, transform by `lights[i].viewProj`), additive blend, depth test off,
  hair-only (inverse of the VSM hair filter). Registered as `HAIR_DOM_PASS` (enum slot 3,
  shifting FORWARD_PASS→4 …) in `ForwardRenderer::create_passes`; its attachment fed to the
  forward pass via a `ForwardPass::set_hair_dom_descriptor()` setter (binding **15**) called
  once in `on_before_render` (NOT the dependency table — that hardcodes binding 2 for the VSM).
- Shader `resources/shaders/shadows/hair_dom.glsl` + sampling in `hair_strand_epic.glsl`.

**Hard-won findings (these are the value of this entry):**
1. **`read_file()` footgun:** a unified `.glsl` MUST start with a `#shader` directive — any
   line before the first directive is written to `ss[(int)StageType::NONE] == ss[-1]`, an
   out-of-bounds write that segfaults.
2. **`file(GLOB)` is configure-time:** a brand-new engine `.cpp` is not compiled until
   `cmake` is re-run (else link error `vtable ... undefined`).
3. **Depth parameterization is the whole battle.** NDC depth (`gl_FragCoord.z`) is
   perspective-compressed to ~1e-4 across the hair → layering collapses. Linear distance
   from the light works. Normalizing over the shared hair-union AABB compresses the scalp
   hair into a thin slice (eyebrows/lashes stretch the box) → use the **per-mesh** extent,
   packed into the unused `minCoord.w / maxCoord.w / otherParams1.w` lanes by
   `ResourceManager::update_object_data` (min/maxCoord.xyz are taken by the shared union for
   the voxel volume), projected onto the light direction so the depth box auto-sizes per
   light (no fixed-radius "cut" that slides with the light).
4. **Discrete layers always band.** 4 hard `int(t*4)` layers, even smooth-splatted, leave
   slope-kinks at the layer boundaries → a sharp light-relative "cut" line. The fix that
   worked: **moment-based** opacity — accumulate `sum(o), sum(o·t), sum(o·t²)`, reconstruct
   "opacity in front of depth t" with a smooth **logistic CDF** (mean/variance, variance
   floored by `MIN_STDDEV` as a softness knob). Continuous → no banding/cut.
5. **Sparse rasterization → acne.** Thin hair lines hit each shadow texel randomly; a single
   bilinear sample reads per-texel noise → self-shadow acne once opacity is low enough to see
   the colour. Mitigated (not eliminated) by a multi-tap blur of the (linear) moment map on read.
6. **Application / perceived inversion:** routing the DOM transmittance through the dual-
   scattering `hairCount` can *brighten* backlit hair (more layers → stronger forward-scatter
   `Tf·Sf`), reading as inverted self-shadow. Applying `T_dom` as a **direct multiplier on
   the light's contribution** (`color += lighting * T_dom`) darkens reliably.

**Why abandoned:** even after all the above, the opacity sat on a knife-edge — strong enough
to shadow looked too dark / re-introduced acne, weak enough to stay blonde did almost nothing
(`T_dom ≈ 1`). Reverted to the voxel cone-trace baseline at the user's request, keeping only
the per-light **distance attenuation** added on the hair (`computeAttenuation` in
`hair_strand_epic.glsl`) — a genuine win that fixed the runaway hair-vs-skin contrast when the
character moves far from the light (the hair direct term previously ignored distance falloff
while the skin's didn't).

**If resumed:** moment-based DOM (4) + per-mesh adaptive box (3) + direct-multiply
application (6) is the right skeleton; the remaining problem is the huge per-texel strand-
count dynamic range making the opacity un-tunable. Try: normalize opacity by per-texel
coverage, a Fourier opacity map, or a higher-res (512³) hair voxel volume for the cone-trace.

### Skin realism — authored maps + microdetail & pores

Two-layer push on skin realism. **Layer A** surfaces the authored map sets already shipped under `resources/textures/<character>/` — some slots exist in `PhysicallyBasedMaterial` (albedo/normal/roughness/AO/metallic/emissive), others don't (bent normal, curvature, scattering, clothes mask) and need engine + shader work. **Layer B** adds pore-scale detail on top of the base normal — mostly inside `physically_based.glsl`, with a small cavity-aware modulation in `ssss.glsl`. No new render passes, no C++ pass restructure.

**Layer B technique selection** (highest realism-per-effort; Fresnel-in-cavity and detail-roughness perturbation were considered and skipped as marginal):

1. *Detail (pore) normal map* — tiled high-frequency tangent-space normal blended with base normal. Tiling + strength configurable per material.
2. *Cavity map + specular occlusion* — grayscale cavity attenuates specular only, suppressing "shiny pore" artifacts. Same map feeds `ssss.glsl` to shrink scatter weight in crevices.
3. *Dual-lobe specular* — two GGX lobes (sharp ~0.35 + soft ~0.55) mixed for layered oily/dry skin highlight (Penner GDC 2011).

**Assets required from user (for Layer B):**

- `resources/textures/skin/pore_normal.png` — tileable RGB tangent-space normal (Y-up, same convention as the engine's other normal maps).
- `resources/textures/skin/pore_cavity.png` — tileable grayscale cavity aligned with `pore_normal` (white = flat, dark = pore).

Both should come from the same source asset so cavities align with normal-map dips. Free sources: Poly Haven "skin pores", Textures.com tileable skin detail. Per-character overrides can be added later via scene JSON.

**Schema additions** (`pbr` material in `SCENE.md`, all optional):

- Layer A: `bent_normal_texture`, `curvature_texture`, `scattering_texture`, `clothes_mask_texture` (each a path or `$GLB[N]`).
- Layer B: `detail_normal_texture`, `detail_cavity_texture`, `detail_tiling` (float, default `8.0`), `detail_normal_strength` (float `[0,1]`, default `0.5`), `cavity_spec_occlusion` (float `[0,1]`, default `1.0`), `dual_lobe_mix` (float `[0,1]`, default `0.15`), `dual_lobe_roughness_soft` (float, default `0.55`). _(`cavity_sss_attenuation` was originally part of this set; rolled back on 2026-06-03 — see Done entries.)_

**Implementation order** (each step validated before the next):

1. ~~Maria authored maps wiring (Layer A, no engine change).~~ **Done — see `## Done` 2026-06-02.**
2. ~~Engine extension for the remaining 4 maps (Layer A): slots, descriptor layout, samplers, scene_loader.~~ **Done — see `## Done` 2026-06-02.**
3. ~~Curvature → pre-integrated skin diffuse (Penner 2011).~~ **Done — see `## Done` 2026-06-02.**
4. ~~Bent normal → diffuse IBL direction.~~ **Done — see `## Done` 2026-06-02.**
5. ~~Scattering map → per-texel SSS modulation.~~ **Done — see `## Done` 2026-06-02.**
6. ~~Clothes mask → suppress skin SSS / pre-integrated / bent-normal on clothing.~~ **Done — see `## Done` 2026-06-02.**
7. ~~*(User asset drop)* `normal_detail.png` + `cavity_detail.png` in `resources/textures/skin/`.~~ **Done — assets in place.**
8. ~~Detail (pore) normal blended into forward shader.~~ **Done — see `## Done` 2026-06-02.**
9. ~~Cavity map + specular occlusion (Layer B).~~ **Done — see `## Done` 2026-06-02.**
10. ~~Dual-lobe specular (Layer B).~~ **Done — see `## Done` 2026-06-02.**
11. ~~Cavity-aware SSS in `ssss.glsl` (Layer B).~~ **Done — see `## Done` 2026-06-02.**
12. ~~Scene schema + docs.~~ **Done — see `## Done` 2026-06-02.**
13. ~~Regression sweep (uncovered + fixed a pre-existing engine offset bug).~~ **Done — see `## Done` 2026-06-02.** Debug `ZoneRenderer --frames 10 --log-level warn` clean across alex/javi/maria/nadia. Confirm hair, eyes, and non-skin materials unaffected.

As each step completes, move the relevant write-up into `## Done` with a date (matching the existing entries) and record issues found + fixes shipped + verification.

---

### Hair-to-scalp surface binding (`.hair`)

Attach `.hair` assets (scalp hair, eyebrows, eyelashes) to the character head so they (1) don't clip into the skin, (2) don't float above it, (3) follow face **morph-target** animation (not just the head bone), and (4) keep their overall silhouette. Scope: `.hair` only — the neural `.ply` path is deprecated/unused.

**Core idea — bind in head-local space, drop the joint attachment.** The head's deformed vertex positions are computed CPU-side every frame (`Geometry::apply_deformation`, `geometry.cpp:83`), so we bind hair to the head *surface* in head-local space instead of riding the `"head"` bone via `JointAttachment`. The bound hair inherits the head's base model matrix; all skeletal **and** morph motion flows in through the deformed surface verts. The head's untouched `vertexData` is always the rest pose (deformation runs on a copy), so it's available for binding for free.

**Technique — barycentric groom binding.** Per strand root: nearest head triangle + barycentric `(u,v)` + a bind-pose root frame (interpolated normal + tangent basis); strand points stored in that frame. Static fit (snap root to surface, small normal epsilon) solves clip/float. Per-frame: rebuild the root frame from the *deformed* triangle and apply the rigid delta `T = M_frame_deformed · M_frame_bind⁻¹` to the strand (rigid-per-strand preserves silhouette). Static head → computed once.

`.hair` layout (`loaders.cpp:1118-1182`): vertices are strand-contiguous, `segments[i]+1` verts per strand, root = first vert of each strand.

**Decisions (locked):** grossly-misaligned assets → interactive gross alignment needed; in-engine bind mode writing a per-asset sidecar; CPU per-frame deform (compute-pass optimization deferred); alignment UI = transform sliders + live preview (3D gizmo deferred).

**Implementation order** (each phase verified with `ZoneRenderer --frames N --log-level warn`, then a manual visual check):

1. ~~*Phase 0 — plumbing.*~~ **Done.** Retained deformed CPU vertex buffer on `Geometry` (+ `get_deformed_vertices`); per-strand `strandOffsets` captured in `load_hair`; opt-in `set_animatable` flag wired into the upload/BLAS decision (`.hair` marked animatable in `load_hair`). Added `upload_vertices` + `update_bounds`.
2. ~~*Phase 1 — binder core.*~~ **Done.** `src/hair_binding.{h,cpp}` — `HairBinder`: nearest-triangle projection (brute force, one-time), bary + bind-pose root frame, strand points in local frame, root snap + tangent-plane **declip**. Verified: shadow proved roots land on the scalp.
3. *Phase 2 — runtime follow (CPU).* **Implemented, not yet visually validated** — `update()` rebuilds the frame from the deformed head surface and rigidly transforms each strand; needs a morph/skeletal animation to confirm follow (user deferred wiring a test anim).
4. ~~*Phase 3 — bind mode + sidecar.*~~ **Done.** `HairBindWidget` panel (align sliders, normal offset, declip toggle, Bind/Save/Load + bind report). `.hbnd` binary sidecar (auto-loaded next to asset). Scene schema `"bind_to"` / `"binding"` → `LoadResult::hairBindings`; app builds binders (kept out of SLViewer's link). Auto-detect fallback when no `bind_to`.
5. *Phase 4 — roll out + docs.* **Docs done** (`CLAUDE.md` "Hair-to-Scalp Surface Binding", `SCENE.md` `bind_to`/`binding`). **Remaining:** validate Phase 2 follow under animation; consider full surface-collision declip for long drapes; SLViewer headless binder support; then move this entry to `## Done`.

**Known issues / notes:**
- Declip is a tangent-plane clamp (per root triangle) — short hairs good, long drapes far from their root may still clip.
- SLViewer build currently fails at a **pre-existing** embedded-shader codegen error (`evalEpicHairBSDF` overload in `forward_fast_hair_strand_epic.glsl`), unrelated to this work; SLViewer also doesn't drive binders yet.

---

### SLViewer — Windows clean-machine deploy validation

Local Windows smoke test now passes (see Done below). **Still not validated on a clean Windows host** (no Vulkan SDK, no VS), and there is a known blocker for that step:

- `CMakeLists.txt:247-264` only looks for `vulkan-1.dll` at `%VULKAN_SDK%\Bin\vulkan-1.dll`. The LunarG SDK 1.4.x **no longer ships a redistributable `vulkan-1.dll` in the SDK tree** — the installer puts the loader in `C:\Windows\System32\vulkan-1.dll` instead. Result: configure emits the "vulkan-1.dll not found" warning and `cmake --install` produces a folder **without** the loader. It runs fine locally (System32 loader is found) but will fail on a machine with no Vulkan runtime.
- Fix candidates (not yet applied — needs decision): extend the search to `%VULKAN_SDK%\runtime\x64`, then `%SystemRoot%\System32\vulkan-1.dll`; optionally escalate the WIN32 "not found" case to a `FATAL_ERROR` so a broken distributable can't be silently produced.

Remaining steps once the bundling is fixed:
1. Reconfigure/rebuild/install so `vulkan-1.dll` lands in `C:\SLViewer-windows\`.
2. Copy the folder to a clean Windows host (no Vulkan SDK, no VS, no IDE).
3. Run `SLViewer.exe test_anim.json` and confirm `test_anim.mp4` is produced, process exits 0, temp dir cleaned.

---

## Done

### Leaf BSDF v2 — per-face reflection + dual-microfacet transmission (2026-12-01)

Implements Sergio's "Real-Time Leaf BSDF: Model Specification" (2026-11-30) as a new material
next to v1. User decisions: new type (v1 kept); one parameter set per material (one face);
`ior` editable; τ_dm uses the reflection lobe's GGX D, **Frostbite `V_SmithGGXCorrelated`** and
Schlick F; Roth's equations resolved against **Dai et al. 2009**; ambient and shadows left as v1.
- `scripts/BRDFs/thin_surface_BSDF_v2.glsl`: `ThinSurfaceBSDFv2` + `evalThinSurfaceBSDFv2`
  (reflection `(1 − E_v) c_r/π + D·V·F`; transmission `T ⊙ [(1 − E_l)(1 − E_v) c_r/π + w τ_dm]`,
  `τ_dm = √(τ_t τ_b)`, Dai Eqs. 4–11), `leafV2ClampTransmittance` (`T ≤ 1/c_r − 1` per pixel).
- `scripts/BRDFs/leaf_albedo_lut.glsl` (generated, 32×32 `vec2(A, B)`, 65536 GGX samples/cell) +
  `tools/gen_leaf_albedo_lut.py`. `E = F0·A + B`, so IOR edits need no regeneration.
- `forward/leaf_v2.glsl`, `LeafV2Material` (`leaf_v2.h/cpp`, `LEAF_V2_TYPE = 9`, UBO slots 1–7),
  forward-pass pipeline, `build_leaf_v2` (JSON `"leaf_v2"`), GUI block (IOR, transmittance, transmission directionality, roughnesses…),
  `resources/scenes/plant_test_v2.json`. SCENE.md §6.9, CLAUDE.md updated.
- Deleted `thin_surface_BSDF_experimental.glsl` (and its references).
- **Normal-mapped ambient on both leaf shaders (user request, 2026-12-02):** `leaf.glsl` and `leaf_v2.glsl` feed the IBL
  ambient (`computeAmbient` + `computeAmbientKdIrradiance`) with `ambientN = hasNormalTexture ? normalize(mat3(camera.invView)
  * bsdf.normal) : normalize(v_modelNormal)` (bsdf.normal is view space). Shadows still use the geometric normal. Both
  compile; `--frames 10` on `plant_compare.json` exits 0 (its leaves have no normal map, so no visual change there).
- **T bounded to [0, 1] per channel (user request, 2026-12-02):** `leaf_v2.glsl` clamps `transmittance` per channel;
  the GUI colour picker lost its HDR flag. Replaces the removed `1/c_r − 1` energy clamp with a plain unit bound.
- **Transmission reworked, T clamp removed (user request, 2026-12-02):** `f_t = T ⊙ [(1 − E_l)(1 − E_v) c_r/π + w·τ_dm]`
  (first cut had T on the diffuse term only; corrected the same day so T tints the lobe too). T is no longer clamped (`leafV2ClampTransmittance` and its ε removed); w is
  clamped to [0, 1] and weights the lobe directly (the per-channel split `s` is gone). The two terms are
  independent, so w adds light and the earlier `c_r(1 + T) ≤ 1` energy bound no longer applies. `backIrr` carries
  `T(1 − E_l)(1 − E_v)`. Scene values kept (`plant_compare.json` w = 0.3333 now means lobe weight 0.333).
  Verified: leaf_v2 compiles; `--frames 10` on `plant_compare.json` exits 0, no unknown keys.
- **Bounded transmission directionality (user request, 2026-12-02):** `s = w/(w + (1 − w)·max(c_r, ε))` with
  `w ∈ [0, 1]` (was `w/(w + c_r)`, `w ≥ 0`, which could never reach a fully directional result). Same family: the
  old unbounded w is the odds `w/(1 − w)` of the new one; budget, energy bound and unnormalized lobe unchanged.
  Shader clamps w to [0, 1]; GUI slider 0–1; material default 1.0 → 0.5 (= old 1.0). Scene values converted with
  `new = old/(1 + old)` to keep their look: `plant_compare.json` 0.5 → 0.3333, `plant_test_v2.json` 1.0 → 0.5.
  ε = 1e-3 (shared with the T bound).
- **Relative roughness (user request, 2026-12-02):** the dual-microfacet slab blend α₂ is now a material parameter,
  `relative_roughness` (JSON + GUI slider, `dataSlot7.y`, default 0.5 so existing looks are unchanged):
  `ln τ_dm = α₂ ln τ_t + (1 − α₂) ln τ_b` (Dai Eq. 11), τ_t = rough light-side face. α₂ = 0 / 1 return τ_b / τ_t
  directly (`pow(0,0)` is undefined in GLSL). Added explicitly (0.5) to `plant_test_v2.json` and `plant_compare.json`.
  Verified: leaf_v2 compiles; `--frames 10` on `plant_compare.json` exits 0, no unknown keys.
- **Exact Fresnel in τ_dm (user decision, 2026-12-02, "for now"):** the four Fresnel transmittances in τ_t / τ_b use
  the full dielectric equations `F = (Rs + Rp)/2` in Walter et al.'s form (Dai's reference; Roth Eqs. 21–23), at Dai's
  cosines `i·h_t`, `i′·z₊`, `i′·h_b`, `i·z₊`, η air→slab, 1/η slab→air, TIR → 1 (`tsv2_fresnelDielectric`). The
  reflection lobe and E keep Schlick. Verified: matches `(Rs + Rp)/2` to 2e-15; numpy reference unchanged in
  character (finite/≥ 0, peaks 0°→0°, 30°→29.8°, 60°→58.4°, `∫τ_dm μ_v dω` = 0.890, reciprocity 9% median /
  35% max); leaf_v2 compiles; `--frames 10` on `plant_compare.json` exits 0.
- **Transmission as a split budget (spec update, 2026-12-01):** `f_t = T⊙c_r⊙[(1 − s)·D̂ + s·τ_dm]`,
  `D̂ = (1 − E_l)(1 − E_v)/π`, `s = w/(w + c_r)` per channel (was `T⊙[(1 − E_l)(1 − E_v)c_r/π + w·τ_dm]`,
  where w added energy). w now only reshapes transmission; the total is bounded by `T⊙c_r`. τ_dm stays
  unnormalized (the doc's optional `/(1 − F0)²` was not applied). `backIrr` carries the `(1 − s)` diffuse share.
- **Renamed (user request, 2026-12-01):** tint `T` → **transmittance** (JSON `transmittance`), lobe weight `w` →
  **transmission directionality** (JSON `transmission_directionality`), in code, GUI, shaders and docs.
  `plant_compare.json` (v1 | v2 side by side, the launch scene) carries the user's tuned values: SSS scatter
  distance `#DDFF1A`, max scatter 0.037, v1 `spec_trans` = v2 `transmittance` = `#8FB019`.
- **Perceptual roughness (user decision, 2026-12-01):** every other GGX roughness in the engine (skin via
  `schlick_smith_BRDF.glsl`, `leaf` v1, IBL) is perceptual, so v2's are too. JSON keys renamed
  `alpha_r`/`alpha_t` → `roughness` (+ `_texture`/`_weight`) / `trans_roughness`; `leaf_v2.glsl`
  squares them into α_r / α_t (BSDF and E table unchanged, in α). Scenes moved from α 0.5 to
  roughness 0.7 (≈ √0.5, and v1's value).
- **Screen-space SSS kept (user decision, 2026-12-01):** same wiring as v1 (mask 1, `diffuseIrr` /
  `backIrr` accumulated by the BSDF + ambient, exact-reconstruction rule), so v2 leaves also get SSAO.
  It was briefly removed (mask 0) and then restored at the user's request.

**Issues found / solutions:**
- Roth et al. print ω_o with +z; taken literally, Eq. 26 gives `h_b·z < 0` and the X⁺ of GGX zeroes
  τ_b (so τ_dm ≡ 0). Dai's convention (o points to the viewer on the far side) fixes it, and Dai's
  appendix confirms the Eq. 5 Jacobian uses the external `o` and that there is no η² factor.
- The table's Monte Carlo overshoots `A + B > 1` by up to 4e-3 at grazing μ → 0; those cells are
  rescaled to 1 (single-scattering albedo ≤ 1).
- τ_dm is not exactly reciprocal under l↔v (Dai's τ_t / τ_b denominators): ~10% median, 35% max.

**Verified:**
- numpy reference (scratchpad): `4μ_lμ_v·V` = height-correlated G2 to 1e-12; τ_dm finite and ≥ 0
  over a direction grid; `h·z₊ ≥ 0.05` at η = 1.45; peak at straight-through (0°→0°, 30°→29.8°,
  60°→59°); `∫ τ_dm μ_v dω` = 0.89 (normal light, α_t = 0.3).
- glslc compiles `leaf_v2.glsl` (both stages) and `leaf.glsl`; ZoneExporter's precompile embeds it
  (only the 3 known skips). Debug `ZoneRenderer` builds; `--frames 10` on `plant_test_v2.json` exits 0
  with only pre-existing validation message types and no unknown-key warnings.
- **Not verified:** the visual look — the ZoneExporter render crashed for an unrelated reason (see Open).

### Device lost at startup on small screens — passes sized from the requested window, not the swapchain (2026-11-28)

**Issue found:** ZoneRenderer aborted at startup with `VK_ERROR_DEVICE_LOST` (`device.cpp:916`, `wait`), preceded by
`vkCreateFramebuffer(): pAttachments[0] … height (765) smaller than the corresponding framebuffer height (1024)` ×3.
Kernel log: NVIDIA `Xid 13, 3D HEIGHT CT Violation` (rasterising past the bottom of the colour target). The app requests a
fixed 1024×1024 window; over Chrome Remote Desktop the screen is 1536×826, so the window manager shrinks it during
`glfwCreateWindow` — before the size callback is installed, so the event is lost and `m_window->get_extent()` keeps 1024.
The swapchain takes the surface's real extent (765 tall) while `create_passes()` sizes every pass from the window extent,
so the presenting pass's framebuffer was taller than the swapchain image. Latent before: the Oct-13 trace already had the
same error at 1016 vs 1024 (8 px over didn't fault; 259 px did). Not related to the shader edits.

**Solution implemented:** `BaseRenderer::init()` (`renderer.cpp`) syncs the window extent to the swapchain extent right
after `Device::init` and before `create_passes()` (mirrors what `update_passes()` already does on resize).

**Verified:** Debug `./ZoneRenderer --frames 30 --log-level warn` → exit 0, no framebuffer error, no new Xid. Remaining
validation messages (device layers, descriptor pool sizing, semaphore reuse) are pre-existing.

### Leaf SSS: `maxScatter` back in `ssss.glsl`, colour + float in the UI (2026-10-19)

The leaf shader now does what `ssss_humans.glsl` does: the per-channel scatter distance is a
colour scaled by `maxScatter`, `d = scatterDistance.rgb · maxScatter` (the UBO's `_unused0`
became `maxScatter` again; layout unchanged). The UI-only colour/scalar split from 2026-10-13 was
removed (`ForwardRendererWidget::m_scatterColor / m_scatterDistance / m_lastScatterVector`
deleted). The SSS panel now shows **Scatter Distance** (`ColorEdit3`, float display, 0–1) and
**Max Scatter** (`DragFloat`, 0–10), both bound straight to the renderer.
- `SSSPass::m_scatterDistance` default `0.05` → `[1,1,1]` (`m_maxScatter` stays `0.05`, so the
  effective default `d` is unchanged).
- `ForwardRenderer::{get,set}_sss_max_scatter` are now bounds-safe and deferred like the scatter
  distance (flushed in `on_before_render`); before, they indexed `m_passes` unchecked.
- New scene key `renderer.sss_max_scatter` (`LoadResult::{hasSssMaxScatter,sssMaxScatter}`,
  applied by both ZoneRenderer and ZoneExporter). `plant_test.json` migrated to
  `sss_scatter_distance: [1,1,1]` + `sss_max_scatter: 0.05` (same effective `d = 0.05`).
**Verified:** builds; `ZoneRenderer --frames 10` on `plant_test.json` exits cleanly and the shader compiles.
The trace holds only pre-existing messages (no SSS / descriptor entries). Pending: user visual check.

### SSS scatter distance edited as colour + scalar in the UI (2026-10-13)

The renderer panel's SSS section now shows **Scatter Color** (picker) and **Scatter Distance**
(scalar) and sends `normalize(color) · distance` through the unchanged
`ForwardRenderer::set_sss_scatter_distance(Vec3)`. The split is **UI-only**: `SSSPass`, the API,
the scene JSON (`renderer.sss_scatter_distance` vec3) and the shader are as before.
`ForwardRendererWidget` keeps the colour/scalar as members and re-derives them (colour = d/|d|,
distance = |d|) whenever the pass value changes from outside the panel (scene load, code).
A first version moved the split into `SSSPass`/JSON; reverted at the user's request.
**Verified:** builds; `ZoneRenderer --frames 10` on `plant_test.json` clean (known messages only).

### Leaf SSS: transmitted irradiance blurred wider (scatter factor) (2026-10-13)

To mimic light that crossed the blade travelling further inside it, the transmitted diffuse is
blurred with a wider kernel than the reflected one.
- `evalThinSurfaceBSDF(…, inout vec3 diffuseIrr, inout vec3 backIrr)`: reflected Lambert
  irradiance → `diffuseIrr`, transmitted → `backIrr`. `leaf.glsl` writes them to
  `outDiffuseIrr` / `outBackIrr` (ambient stays in `diffuseIrr`).
- `ssss.glsl`: the tap loop is now `blurIrradiance(tex, d, …)`, called for `diffuseIrrTex` with `d`
  and for `backIrrTex` (binding 3, re-declared; already bound by `SSSPass`) with
  `d · SCATTER_FACTOR` (shader constant, 2.0). Results are added; the remainder subtracts
  `(albedo/π)·(diffIrr + backIrr)`. Cost: two tap loops per pixel.
- No C++ changes.

**Verified:** `leaf.glsl`, `ssss.glsl`, `ssss_humans.glsl` compile; `ZoneRenderer --frames 10` on
`plant_test.json` shows only the pre-existing validation messages.

### Leaf screen-space SSS: simplified `ssss.glsl` (2026-10-09)

Scope (user): render as if the scene holds only leaves.
- `misc/ssss.glsl` rewritten for leaves: multiple scattering only, one **global per-channel (vec3)**
  scatter distance (`renderer.sss_scatter_distance`, `[r,g,b]` or a number →
  `ForwardRenderer::set_sss_scatter_distance`, deferred like the LUT → `SSSPass::m_scatterDistance` →
  `vec4 scatterDistance` appended at the end of the UBO). The renderer panel's SSS section now shows
  "Scatter Distance" as a colour picker (the old Extinction / Max Scatter only drive `ssss_humans.glsl`). Per-channel
  weighting as in the skin shader (taps sampled for the widest channel). Removed: single scattering (the BSDF's
  transmission covers it), thickness and the scatter LUT (only used to index by thickness).
  Kernel unchanged (64 Burley-importance-sampled taps, IGN jitter, 3D-distance reweighting).
- Skin version kept verbatim as `misc/ssss_humans.glsl`. The C++ pass layout is unchanged
  (shader-only, user choice), so it remains a drop-in swap.
- `thin_surface_BSDF.glsl`: `evalThinSurfaceBSDF` takes an `inout vec3 diffuseIrr` it
  accumulates per light for both Lambert lobes (a local in `leaf.glsl`, not a struct field). `leaf.glsl` adds the ambient diffuse
  (IBL `π·kdIrr·ao` / flat `π·ambient·ao`) and writes `outAlbedoMask = (albedo, 1)`,
  `outDiffuseIrr = (diffuseIrr, 1)`, so `(albedo/π)·diffIrr` reconstructs the diffuse in `outColor` exactly.
- `plant_test.json`: `sss_scatter_distance: [0.05, 0.05, 0.05]`.

**Side effects (accepted):** skin pixels use the leaf SSS too; leaves now get SSAO; fog breaks the
reconstruction (off in `plant_test`).

**Verified:** `ssss.glsl`, `ssss_humans.glsl`, `leaf.glsl` compile; ZoneRenderer builds;
`--frames 10` on `plant_test.json` shows only the pre-existing validation messages, no unknown keys.
Not done: a numeric check that `sss_scatter_distance ≈ 0` reproduces the pre-SSS image.

### Thin-surface BSDF simplified; experiments parked (2026-10-09)

User-directed rewrite of `thin_surface_BSDF.glsl`:
- Transmission is controlled by **`specTrans` alone, now a vec3** (`radiance *= specTrans`),
  replacing the `colorTrans · (1 − macroRF)` Fresnel-loss + tint. The transmission lobe keeps
  its structure (GGX + diffuse around the mirrored light); `diffTrans` now splits the
  transmitted light (`diffTrans/2` diffuse, `1 − diffTrans/2` specular). Reflection is
  independent of `specTrans` (`(1 − F)(1 − diffTrans/2)` diffuse + GGX).
- Diffuse (both lobes) is plain **Lambert** (`albedo/π`); Hanrahan-Krueger is gone. Wrap
  lighting is gone (`max(±NoL, 0)`).
- Removed from `LeafMaterial`/UBO/JSON/GUI: `color_trans`, `scatter_distance`. `leaf.glsl`
  uses plain PCF for every fragment (no diffused back-lit shadow, no kernel rotation).
  UBO: slot 6 = (specTrans.rgb, diffTrans); slot 7 unused. `spec_trans` accepts a vec3 or a
  number; default `[1,1,1]`. `plant_test.json` → `spec_trans: [1,1,1]`.
- **Parked, unused:** the previous BSDF as `scripts/BRDFs/thin_surface_BSDF_experimental.glsl`
  (verbatim snapshot, incl. its debug overrides), and `computeShadowDiffused` + kernel in
  `shadow_mapping.glsl`. Files under `scripts/` are never compiled standalone, so the
  snapshot costs nothing.

**Verified:** `leaf.glsl` compiles; ZoneRenderer builds; `--frames 10` on `plant_test.json`
exits cleanly with only the pre-existing validation messages.

### Leaf back-lit shadow kernel rotation (2026-10-08)

Back-lit diffusion kernel is rotated per pixel to turn banding into fine noise: angle
`2π · whiteNoiseSample(gl_FragCoord)` → `(cos, sin)` passed to `computeShadowDiffused`
(uniform angles; stable across frames). Blue noise was tried first; the user preferred
white noise.

**Tried and reverted (user):** wrap lighting on the transmission term
(`max((−NoL + w)/(1 + w), 0)`, w = 0.25) to remove the dark line where NoL crosses 0, with
two shadow visibilities (reflection = PCF, transmission = diffused kernel). The BSDF is back
to `max(±NoL, 0)` and `leaf.glsl` to a single shadow factor switched on NoL. The terminator
line is still an open issue.

### Leaf back-lit shadows — Disney diffusion kernel (2026-10-07)

When a leaf fragment is back-lit, its shadow visibility is now averaged with Disney's
normalized diffusion profile, so shadows cast by *other* leaves soften on the transmitted
side (light entering the lit side diffuses sideways through the blade). Per-material scalar
`scatter_distance` (`d`, world units; 0 = off → plain PCF, the previous look).
- `computeShadowDiffused` in `shadow_mapping.glsl`: 16 taps importance-sampled from the
  profile's radial CDF F(r) = 1 − ¼e^(−r/d) − ¾e^(−r/3d) (truncated at 0.99, equal weights,
  golden-angle azimuths), precomputed in units of `d`. Taps are placed on the world-space
  tangent plane and each projected through `light.viewProj`, so tilted leaves and the
  perspective texel footprint are handled. Scale is `max(d, PCF footprint)` to avoid aliasing.
- The 6-arg `computeShadow`'s receiver-bias maths was extracted into `biasShadowReceiver`
  (behaviour-preserving) and is shared by both.
- `leaf.glsl` switches on the same normal-mapped NoL as the BSDF: seam-free, because the BSDF
  weights reflection/transmission by `max(±NoL, 0)`, both 0 at the switch.
- `scatter_distance` in `LeafMaterial` (`dataSlot7.y`), JSON, and the material panel.
- Scope decisions (user): scalar `d` only (a per-channel vec3 would duplicate
  `transmittance`); no thickness term (the receiver bias already prevents self-shadowing).

**Verified:** every forward shader including `shadow_mapping.glsl` compiles;
`ZoneRenderer --frames 10` on `plant_test.json` with `d = 0` and `d = 0.05` shows only the
pre-existing validation messages.

### Leaf material + thin-surface BSDF shader (2026-10-06)

New standalone `LeafMaterial` (`leaf.h/cpp`, `LEAF_TYPE`, scene JSON `"leaf"`) for
foliage, rendered by `forward/leaf.glsl` through `thin_surface_BSDF.glsl`.
- Its own `IMaterial` (like phong / hair_card), **not** a PBR subclass: compact texture
  set (albedo, normal, roughness, AO; ORM channel suffixes supported) and its own UBO
  layout (slots 1–7), plus per-material `spec_trans` / `diff_trans` / `transmittance`.
  Settable in JSON (`build_leaf` in `scene_loader.cpp`) and in the material panel
  (its own block in `widgets.cpp`). Own forward pipeline (no strain attribute).
- `leaf.glsl` was a copy of the skin PBR shader; all skin code was stripped (strain,
  scatter LUT, sheen, bent normal, SSS outputs, eye/clothes masks, detail maps,
  emission, metalness, mask presets). Writes zero SSS gates like the hair/phong shaders.
- No two-sided handling: the leaf assets are thickened (real geometry on both sides),
  so normals, shadow bias and ambient are the plain front-face versions.
- Diffuse reflection **and** diffuse transmission use the Disney (Burley 2012)
  Hanrahan-Krueger approximation (`hanrahanKruegerDiffuse` in `thin_surface_BSDF.glsl`);
  transmission evaluates it with the light mirrored onto the viewer's side. Albedo is
  factored in as `albedo/PI · ss`, matching Disney. Fixed in the HK block: roughness was
  squared (Disney uses perceptual roughness) and unclamped `NoL`/`NoV` gave
  `1/(NoL+NoV) = inf → inf·0 = NaN` on back-lit fragments.
- First iteration subclassed `PhysicallyBasedMaterial`; replaced at the user's request
  by the standalone material (PBR files untouched).

**Issues found / fixed:** `thin_surface_BSDF.glsl` did not compile (`vec3` used as
`NoL`, `float` Fresnel, a stray `:`); fixed without touching the maths. It defines the
same GGX helpers as `schlick_smith_BRDF.glsl`, so the two cannot be included together.
The old leaf shader also sampled a non-existent `tex` for the normal map (now
`normalTex`). Validation trace on `plant_test.json` shows only pre-existing messages.

### Orbit camera vertical jump on first drag (2026-09-28)

As soon as the camera was dragged with the mouse it jumped vertically.

**Issue found:** the ORBITAL controller rebuilds the camera position from its stored yaw/pitch around `m_orbitalCenter` (origin): `y = center.y + r·sin(pitch)`. Scene JSON only sets the camera *position* (`maria`: `(0, 2.5, -10)`) and the rotation stays at the default yaw −90° / pitch 0°, so the first drag put the camera at `y = 0` (a 2.5-unit drop). The `R` reset had the same mismatch (restores the transform but sends the center back to the origin).

**Solution implemented:** `Controller::handle_mouse` (`ext/Vulkan-Engine/src/tools/controller.cpp`) re-seats the orbit center on the drag's first event (ORBITAL only): the closest point on the current view ray to the old center (fallback: old orbit radius if that point is behind the camera). The stored yaw/pitch/radius then reproduce the current view exactly, so the drag is continuous. For `maria` the orbit now pivots at `(0, 2.5, 0)` — the framed head height — instead of the feet. The engine examples get the same fix.

**Verified:** Debug `ZoneRenderer --frames 10 --log-level warn` clean (only the usual loader warnings); interactive drag validated by the user.

---

### SLViewer → ZoneExporter rename (2026-09-28)

Headless exporter renamed to match ZoneRenderer (user choice among ZoneExporter / ZoneRenderCLI / ZoneBatch / ZoneStudio; full rename). Target/binary `SLViewer` → `ZoneExporter`, `src/slviewer/` → `src/zoneexporter/` (`git mv`), `application_sl.{h,cpp}` → `exporter_app.{h,cpp}`, class `SLApplication` → `ZoneExporter`, CMake `BUILD_SLVIEWER` / `SLVIEWER_*` / `SLVIEWER_BUILD` → `BUILD_ZONEEXPORTER` / `ZONEEXPORTER_*` / `ZONEEXPORTER_BUILD`, log file `zoneexporter.log`, temp dir `zoneexporter_<pid>`, install layout + docs (CLAUDE.md, SCENE.md, THIRD_PARTY_NOTICES, comments). Historical PLAN.md entries below still say SLViewer.

**Notes:** existing build dirs keep a stale `BUILD_SLVIEWER` cache entry (harmless) and an old `SLViewer` binary until cleaned. The new option defaults to ON.

**Verified:** reconfigure + Debug build of both targets OK; user built and validated it.

**Pre-existing issue found (not caused by the rename):** in the Debug preset tree (`build/GCC-x86_64-debug/`) the exporter (1) can't find `resources/` — `discover_resources_path()` only checks `<exe>/resources` and `<exe>/../resources`, and the preset dir is one level deeper; (2) with a temporary `resources` symlink it **segfaults** during setup on `test_morph.json` (MSAA 1 and 8), after validation errors `VUID-VkWriteDescriptorSet-descriptorType-02997/00325` (null imageView / sampler in a descriptor write). The old `SLViewer` binary from 2026-09-23 crashes identically. Not yet investigated; the last known-good run is the Release build in `build/`.

---

### Project rename → ZoneRenderer (2026-09-23)

Unified the project name: `APP_DISPLAY_NAME` = `"Zone Renderer"` (window title / loading screen), CMake `project(ZoneRenderer)`, executable target + C++ app class `HairViewer` → `ZoneRenderer`, all docs/comments. `SLViewer` unchanged. GitHub repo and local folder deliberately kept as `HairRenderer-RenderZone` for now (user decision, 2026-09-23).

**Issue found:** `APP_DISPLAY_NAME` was a CMake `CACHE` variable, so the new default never reached already-configured build dirs — the `GCC-x86_64-debug` preset build still showed "Hair Viewer" in the window title and loading screen. **Fix:** made it a plain `set()` so every build dir follows `CMakeLists.txt` on its next (automatic) reconfigure. Old `HairViewer` binaries in the build dirs were deleted.

**Verified:** `ZoneRenderer` target builds (Release) and `./ZoneRenderer --frames 5` exits 0.

---

### Teeth raised 5 mm on all four characters — in-GLB vertex offset (2026-09-18)

**Goal (user):** move the mouth model up by exactly 0.005 (Blender +Z) on
`alex`, `javi`, `maria`, `nadia` without re-exporting from Blender and
re-running rig → bake → re-bind.

**Done:** new `tools/offset_glb_meshes.py` (stdlib only) patches the POSITION
accessors of named mesh nodes inside a GLB in place — data + `min/max` —
and rewrites the file with everything else byte-identical (textures, skins,
morph deltas, layout). Run once:
`python tools/offset_glb_meshes.py resources/models/*/*.glb --offset 0 0.005 0`
(default mesh set = the 8 mouth parts: `Teeth_Upper/Lower`,
`Teeth_Interior_Upper/Lower`, `MouthCavity_Upper/Lower`, `Tongue`, `Uvula`;
`--meshes`, `--out`, `--dry-run` available).

**Why it is equivalent to moving the object in Blender:** the GLBs carry no
rotation anywhere on the node chain (face `minY=0`, +Y up), so Blender +Z is
GLB +Y; the mouth meshes are skinned 100 % to `jaw`/`head` and the rest-pose
`joint × IBM` is the identity, so a bind-space translation of the vertices
moves the skinned result by the same vector. Morph targets are deltas and
need no change (the mouth meshes have none anyway). Face topology untouched →
no `.hbnd` re-bind.

**Verification:** (1) each patched GLB diffed against the LFS original —
only the 8 position accessors differ, every Y exactly +0.005 (float32), X/Z
and all other bytes identical (alex/javi are 4 bytes shorter: JSON-chunk
padding). (2) SLViewer close-up of `maria` with the jaw held open (custom
scene: camera at the mouth, DoF off): lower incisor tips moved from row 717 to
654 (up), and a reference render of the *original* GLB with the whole
character translated by the jaw-rotated equivalent (`0.05·cos30°` up,
`0.05·sin30°` back, world units) lands the tips on the same row 654 — amount
confirmed exactly. (3) `alex`/`javi`/`nadia` scenes load and render clean.
Final in-animation judgement is the user's, manually.

**Gotchas met:** `test_jaw_open.json`'s `[-0.2588,0,0,0.9659]` closes the
jaw into the head on `maria` (chin swallows the lips); `+0.2588` opens it.
`git show HEAD:<glb>` yields the LFS pointer — pipe through `git lfs smudge`
to get the blob. Local `ffmpeg` still lacks `libblas.so.3` (PNG dump via
`--keep-frames` is enough for stills).

### ZoneRenderer loading screen + overlapped startup (2026-09-17)

**Goal (user):** a nice-looking loading screen with a filling progress bar when
ZoneRenderer launches, instead of ~8.5 s of black window.

**Why it was black:** the engine's ImGui context and swapchain only exist after
`BaseRenderer::init()`, which ran lazily inside the *first* `render()` — after
the 5 s scene load. Nothing could be drawn during the load.

**Shipped:**
- `ZoneRenderer::setup()` reordered: the loader thread starts first, then the main
  thread calls `m_renderer->init()` (device + every shader compile, ~2 s that
  used to sit *after* the load), then draws the splash until the worker joins.
  First real frame lands at ~6 s instead of ~8.5 s.
- `LoadingScreenWidget` + `LoadingProgress` (`src/gui.{h,cpp}`): fullscreen
  gradient, soft glow, "HAIR VIEWER" in Roboto (`resources/fonts/`, the TTF
  ImGui ships, Apache-2.0), eased rounded bar with a sheen sweep, grouped stage
  line ("Loading models" / "Decoding textures" / "Uploading to GPU") + percent.
  Drawn on ImGui's background draw list through a throwaway `GUIOverlay` while
  the renderer draws an empty camera-only `Scene`.
- App name de-hardcoded: `APP_DISPLAY_NAME` (root CMake cache var) →
  `src/app_info.h` (`app_info::NAME` / `name_upper()`) drives the window title
  and the splash title. Binary/target names untouched by design.
- `scene_loader::load_scene_json` gained an optional `ProgressFn`; slices are
  weighted by file size on disk and advance per decoded GLB image.
- Thread-safety: the loader no longer touches the renderer when run
  off-thread — `renderer.sss_scatter_lut` / `renderer.dof` are recorded in
  `LoadResult` (`sssScatterLut`, `dof`) and applied on the main thread.
  SLViewer's synchronous path (renderer passed) is unchanged.

**Issues found + solutions:**
- *ImGui colours double-gamma'd.* The swapchain is sRGB and ImGui writes vertex
  colours straight into it, so a `#0b0e13` backdrop presented as `#3a4250`. The
  widget linearises its palette (`pow 2.2`) before handing it to ImGui.
- *`~Panel` double-deleted its children* (`~Widget` walks the same list). Fixed
  in `widgets.h` (`m_children.clear()` after deleting) — previously latent
  because no overlay was ever destroyed.
- *`~Scene` / `~Object3D` both free the children.* Not fixed (nothing in the
  app destroys a Scene); the splash `Scene` is deliberately leaked, but its
  GPU side is released via `ResourceManager::clean_scene` — the splash frames
  give it an empty TLAS that the validation layer otherwise reports as leaked at
  `vkDestroyDevice`.

**Verified:** Debug `ZoneRenderer --frames 10 --log-level warn` → clean trace
(only the two pre-existing loader-manifest warnings). Release run captured via
X11 during load: splash appears at ~2 s, bar tracks decode progress, real scene
+ GUI (default font intact) at ~6 s. `SLViewer` headless render on `maria`
still loads and applies the SSS LUT / DoF hooks.

---

### Bound-hair hard lighting seam under root-motion animation (2026-07-27)

**Symptom (user):** captured from SLViewer with `nadia.json` + `dance_anim.json`
(video `output.mp4`), the groom showed a **hard planar line splitting it into two
differently-lit halves** — clearest on a back-of-head view (dark upper half / lighter
lower half).

**Root cause.** `HairBinder::update()` rebuilds + uploads the deformed strand
vertices every frame but was **not** refreshing the geometry's CPU-side bounds.
The hair voxel volume's world AABB is built in `resource_manager.cpp` from
`mesh->get_bounding_volume()->min/maxCoords`, which derive (`BoundingSphere::setup`)
from those geometry bounds. So the voxel cube stayed **frozen at the bind (rest)
pose** while the animation carried the hair through world space **via vertex
deformation** — the strand model matrix stays ~identity (motion is skinning baked
into vertices, not a matrix transform), so resource_manager's `model * localAABB`
path can't compensate. As the head translated, the fixed cube's boundary plane
swept across the displaced hair, and the volume lookup (`getOpticalDensity` /
SH decode: `uvw = (worldPos - minCoord)/(maxCoord - minCoord)` then `clamp`) went
discontinuous at the face — a seam.

**Fix.** `src/hair_binding.cpp` `HairBinder::update()` now calls
`hairGeom->update_bounds(m_workVerts)` + `m_hair->setup_volume()` after the
per-frame reconstruction, so the bounds (and thus the voxel world cube + the
frustum sphere) track the animated hair. Only the animated-head path runs it —
the static-head early-return already sets bounds once at bind/load. One place,
so both ZoneRenderer and SLViewer (which share `binder->update()`) are fixed.

**Verification.** Rebuilt SLViewer (Release) and rendered the full `nadia` +
`dance_anim` clip headless (2323 frames, 960×720, MSAA 8). Inspected front,
profile, back-of-head, and far-translated mid-dance frames — the seam is gone at
every angle; scattering is smooth across the whole groom.

### Transform gizmos (ImGuizmo) for the selected object (2026-07-27)

**Goal (user):** interactive move/rotate/scale gizmos for scene assets, using
ImGuizmo for now (swappable for a custom system later, so the project isn't
stalled on gizmo tech).

**Implemented:**
- Vendored ImGuizmo (MIT, v1.92.5) at `ext/Vulkan-Engine/thirdparty/imguizmo/`,
  compiled **into the imgui target** so it shares `imgui.h`/`imgui_internal.h` +
  the single `GImGui` context and links wherever imgui does.
- One-line engine seam: `ImGuizmo::BeginFrame()` after `ImGui::NewFrame()` in
  `GUIOverlay::render()` (`ext/Vulkan-Engine/src/tools/gui.cpp`). That is the
  *only* engine coupling — everything else is app-layer, so a custom gizmo later
  is a clean swap.
- `GizmoWidget` (`src/gui.{h,cpp}`) in the OBJECT PROPERTIES panel: reads the
  Scene Explorer selection + active camera, draws the manipulator to the
  background draw list (over 3D, under panels), writes the dragged transform back
  onto the `Object3D`. Move/Rotate/Scale + World/Local + Snap, hotkeys `1/2/3`
  and `X` (camera owns `W/E/R`). Camera mouse-look gated on
  `ImGuizmo::IsUsing() || IsOver()` (`application.h::mouse_callback`).
- **Pivot at geometry center** toggle (user request, "like Blender's Origin to
  Geometry" but non-destructive): re-seats the gizmo at the union of every
  sub-geometry's bounds center (`mesh_geometry_center_local`) — assets here often
  sit ~33 units off their origin. Manipulation switched to a world-space **delta**
  (`gizmoAfter * inverse(gizmoBefore)` applied to the object world matrix) so
  rotate/scale pivot about the gizmo; with the pivot at the origin it collapses
  byte-for-byte to a plain absolute manipulation. Meshes only; lights/camera fall
  back to origin.

**Gotchas handled:** the camera projection's Vulkan Y-flip (`m_proj[1][1] *= -1`)
is undone on the copy handed to ImGuizmo (else mirrored draw + inverted vertical
drag); world↔local conversion goes through `get_parent()` for parented meshes
(bound hair); rotation writeback via `DecomposeMatrixToComponents` (Euler
degrees, XYZ order matches the engine's `get_model_matrix`).

**Verified:** ZoneRenderer builds clean (Debug); `--frames 10` harness shows only
the pre-existing swapchain-semaphore / descriptor-pool messages (ImGuizmo touches
no descriptors/semaphores); user confirmed both the base gizmo and the
geometry-center pivot work interactively. Docs: CLAUDE.md "Transform Gizmos
(ImGuizmo)" section + README CONTROLS. SLViewer links the code but is headless
(never draws a gizmo). Future work (viewport click-select + outline) split into
its own Open entry.

### Dedicated eyelash shader + material (2026-07-20)

**Goal (user):** eyelashes shared `maria_hair` (HairEpicMaterial) with scalp hair/eyebrows and looked wrong — too reflective, not transmissive enough. Chosen approach (user-selected): a **separate eyelash shader + material type**, not just param tuning.

**Root-cause finding that shaped the design:** the active hair shader is `hair_strand_epic.glsl` → `evalEpicHairBSDF` (FAST_HAIR_GEOMETRY=0). In that function `R_power`/`TT_power`/`TRT_power` are uploaded but **never read**, and `useBacklit`/`backlit` is computed but never applied — so transmission was not art-controllable from JSON at all; only `specular` (scales R lobe + env sheen) and melanin/roughness did anything.

**Implemented:**
- New material type `HAIR_STR_EYELASH_TYPE = 7` + `IMaterial::is_epic_hair_family()` helper (`material.h`); `EyelashMaterial : HairEpicMaterial` reusing all params/uniforms via a new protected `HairEpicMaterial(Type,…)` ctor (`hair.h`).
- New `evalEyelashBSDF` in `epic_hair_BSDF.glsl` — a copy of `evalEpicHairBSDF` with the dead knobs wired in: R scaled by `Rpower`, TT scaled by `TTpower`×`backlit` (real translucency, backlit-strongest), TRT scaled by `TRTpower`. Only the eyelash shader calls it, so scalp hair is byte-for-byte unchanged.
- New `eyelash_strand.glsl` = faithful clone of `hair_strand_epic.glsl` calling `evalEyelashBSDF`. Registered as its own `GraphicShaderPass` slot in `forward_pass.cpp` (mirrors the epic pass settings).
- Extended every epic-hair switch site to the family helper so eyelashes behave like epic hair everywhere except the fragment shader: forward-pass draw loop (push constant), `variance_shadow_pass` (VSM skip), `hair_voxelization_pass`, `resource_manager` (shared voxel union AABB), `widgets.cpp` (GUI editor).
- Scene loader: new `"eyelash"` material type (reuses `build_hairepic(jm, eyelash=true)`); exposed `use_backlit` in the parser + allowed-keys.
- `maria.json`: added `maria_eyelashes` (type `eyelash`, specular 0.1, R_power 0.5, TT_power 2.5, TRT_power 0.4, use_backlit true, darker melanin, glints off) and pointed the Eyelashes mesh at it. Hair + eyebrows still share `maria_hair`.

**Verified:** clean build; ZoneRenderer `--frames` run exits 0, eyelash shader compiles at runtime (Shaderc), no validation errors, no unknown-key/material warnings. **Pending user visual validation** in the interactive viewer — the starting parameter values are a first pass meant for tuning (all live in `maria_eyelashes`, no code change needed to adjust). SLViewer picks up the new embedded shader at its next build.

### "Application not responding" on launch — async scene load (2026-07-20)

**Symptom (user, Linux):** on every launch the desktop shows "not responding"; waiting a few seconds lets it run fine, but the dialog reappears each launch.

**Diagnosis (measured with temporary probes):** `init()` breakdown — window+renderer ready at ~36 ms (shaders are *not* compiled in the renderer ctor), then `setup()` blocks the **main thread for ~13.5 s** loading the scene (`scene_loader::load_scene_json` — GLB parse + verbatim 8K texture bytes into RAM), then the **first frame** takes ~3.4 s (lazy pass setup + shader compile + GPU upload). Only the 13.5 s load exceeds the compositor's ~5 s ping timeout, so during it the frozen event loop trips "not responding." The first-frame 3.4 s is under the timeout. (Also found: the checked-out `build/ZoneRenderer` was 20 days stale and segfaulted on frame 1 in `ResourceManager::update_object_data`; a rebuild runs clean — unrelated to the freeze but worth a rebuild.)

**Fix (`src/application.cpp::setup()`):** run `load_scene_json` on a `std::thread`; the main thread pumps `m_window->poll_events()` on a 16 ms tick until the worker signals done (`std::atomic<bool>`), then joins and proceeds. Worker exceptions are captured via `std::exception_ptr` and rethrown on the main thread so load failures surface exactly as before. Safe to thread because the load path is Vulkan/GLFW-free (loaders only fill CPU-side texture caches; GPU images are created lazily at first render — the neural-hair path already loads off-thread, and `load_sss_scatter_lut` only stores `m_pendingScatterLut` at this stage). Deliberately no rendering during the wait (renderer state is being written by the worker → would race); polling alone satisfies the compositor.

**Verified:** clean build, `--frames` run exits 0 with no new validation errors; instrumentation confirmed the window is polled ~860× across the ~13.5 s load (was 0 before). Only ZoneRenderer changed — SLViewer is headless. The ~3.4 s first-frame stall remains (under the timeout); attacking it would need off-thread shader compilation (future work, ties into the renderer-performance notes above).

**Follow-up — random launch segfault (regression from the above, same day):** pumping `poll_events()` during the load exposed a latent ordering bug. The window/mouse/key callbacks are registered in `init()` *before* `setup()`, but they dereference `m_controller` (an uninitialized raw pointer, built only at the end of `setup()`) and `m_interface.overlay` (still `nullptr` until `m_interface.init()` runs after `setup()`). Before async load these callbacks could never fire during startup; now a compositor window-configure event (→ `window_resize_callback` → `overlay->set_extent()`) or any mouse move (→ `mouse_callback`) during the load hit a null/garbage deref — timing-dependent, hence "random." **Fix:** default-initialized the raw pointer members to `nullptr` and added an `m_ready` flag (set true at the end of `init()`); all three callbacks bail out while `!m_ready`. Note: couldn't reproduce headlessly (display `:1`, no mouse/WM events), so the fix is verified by code inspection + 6 clean `--frames` launches; needs a user spot-check (wiggle the mouse over the window during the load).

### Self-contained character GLBs — baked materials + textures (2026-07-20)

Character `.glb` files now carry their own materials + textures; the scene JSON only holds overrides (or nothing). Decisions (locked with user): **hybrid** embed (standard glTF slots + full engine block in `extras.vkfw_material`), **pygltflib** baker, **positional** override schema preserved, shared skin-detail maps embedded, baker reads the existing scene JSON, **full-res verbatim** textures (pixel-identical; ~250–300 MB per GLB — inherent to the 8K skin maps).

**Implemented:**
- `tools/bake_glb_material.py` (pygltflib + Pillow) — embeds original PNG bytes verbatim, packs Roughness+AO into an ORM image (R=occ, G=rough, B=metal), writes standard glTF slots + `extras.vkfw_material` (refs `$GLB[name]` / `$GLB[name:ch]`), emits a slimmed scene. `--inplace` overwrites glb + scene.
- Engine `load_GLB` (`loaders.{h,cpp}`) — `GLBImage`/`GLBMaterialAux`, `SetImagesAsIs(true)` so the 8K maps stay raw (no ~1.3 GB decode spike) and are decoded on demand; per-geometry baked-block capture; `load_PNG_from_memory` (on-demand decode + ORM channel unpack). Fixed `std::thread(load_GLB,…)` to pass the new 5th arg.
- `scene_loader.cpp` — `GLBTexCtx`, `resolve_texture` `$GLB[...]` resolution, `assemble_baked_materials` (3-layer merge: glTF std ← `extras.vkfw_material` ← scene JSON via `merge_patch`, JSON wins per key; geom→slot from `primitive_materials` else glTF material index). Non-baked path unchanged → full backward compat.

**Migration:** `nadia/alex/maria/javi` baked in place + scene JSONs slimmed (`material`/`extra_materials`/`primitive_materials` removed from the character mesh). `.gitattributes` now LFS-tracks `resources/**/*.glb`. Docs in CLAUDE.md ("Self-Contained Character GLBs") + SCENE.md §6.7.

**Verified:** baked `maria` A/B'd against the original (identical) before in-place migration; ZoneRenderer builds clean. **Pending:** user spot-check of `alex`/`javi` in-place, and Git-LFS re-add of the four GLBs (`git add --renormalize resources/models/*/*.glb`) before commit.

### Re-bake with pre-packed ORM / CS maps + bent normals (2026-07-22)

New texture set uploaded for all four avatars: **ORM** (R=AO, G=roughness, B=metallic) and **CS** (R=curvature, G=scattering) replace the separate AO/Roughness/Curvature/Scattering maps, which were deleted; **BentNormal** is now supplied for all four (previously only Maria had one, unused). Channel layouts confirmed by inspecting the images before wiring anything (ORM.B and CS.B are all-zero).

**Problem hit first:** the scenes had already been slimmed by the previous bake, so the baker had no material blocks left to read — the source of truth had effectively been consumed. Fixed structurally, see recipes below.

**Implemented:**
- **Packed atlases cost one texture, not one per channel.** The user asked why binding `metallic_texture` to `ORM:b` would cost anything when the GLB stores one ORM image. It did, because `resolve_texture` unpacked each channel into its own replicated grayscale texture (the shader hard-sampled `.r`). Now: `PhysicallyBasedMaterial` gained `set_{roughness,metallic,occlusion,curvature,scattering}_channel`, packed as five 2-bit fields into `dataSlot10.y` — the previously **unused** `_slot10_pad`, so the UBO layout is unchanged — and `physically_based.glsl` reads `texture(tex, uv)[channel]` at its 6 sample sites. `resolve_texture` gained an `outChannel` out-param: slots that pass it get the whole shared image back, slots that don't keep the old unpack path. Skin VRAM per character ≈ **1.34 GB → 537 MB** (5 8K textures → 2).
- **Channel suffix on plain paths too** (`"textures/alex/T-Alex-ORM.png:g"`), so non-baked scenes can use packed maps directly. Loose paths are now cached per mesh (keyed by path + format), so a shared atlas is read once; the `$GLB` cache key gained the format too (it could previously alias two formats of one image).
- **`tools/bake_recipes/<char>.json`** — the re-bakeable source of truth for each character's material (`material` / `extra_materials` / `primitive_materials`, pointing at the loose maps). Baker gained `--materials <recipe>`, `--in-glb <source>` (bake from the unbaked original), and `--force`; it refuses to bake on top of an already-baked GLB (would strand the old images as orphaned buffer data), passes pre-packed atlases through as-is while still auto-repacking separate O/R/M maps, and skips rewriting an already-slim scene.
- **`bent_normal_texture` wired in** for all four (bent-normal IBL irradiance — the shader already supported it; no scene ever used it).
- `tools/precompile_shaders.py`: replaced a `→` in the summary line with `->`. Pre-existing bug — on a cp1252 Windows console it raised `UnicodeEncodeError` *after* writing the output, failing the SLViewer build with MSB8066.

**Re-baked** all four from the unbaked originals (`git cat-file blob 286078a~1:…`) — `maria` 335 MB, `alex` 358 MB, `nadia` 349 MB, `javi` 381 MB (6 materials incl. the hearing-aid slots). Scene JSONs untouched (already slim).

**Verified:** ZoneRenderer + SLViewer build clean; `physically_based.glsl` compiles under `glslc` (80 stages embedded, only the 3 documented dead-code skips). All four scenes run `--frames 10` with exactly the June baseline of validation messages (5 pre-existing descriptor-pool warnings + 1 pre-existing swapchain-semaphore error) — no missing images, no material errors. **Pending:** user visual check of all four (bent normal is a deliberate look change), and Git-LFS re-add before commit.

### Performance regression from *Fixed shadows on hair* — host-visible hair `posSSBO` (2026-06-24)

FPS dropped from ~35-40 to ~30 after *Fixed shadows on hair* (`6c635e4`); verified by removing that whole commit on a `develop2` branch (→ 35-40 again). The commit's only **net-new per-frame GPU cost** was the position-SSBO change (the `2026-06-19` entry): it moved hair's `posSSBO` from device-local (`GPU_ONLY`, uploaded once) to a host-visible (`CPU_TO_GPU`) ring updated every frame. (Its shader change removed the voxel cone-trace, but that was later reverted, so per-fragment shading matches the `65820d4` baseline — the regression is the buffer, not shading.)

**Root cause:** maria hair is **1.35M vertices**. The animatable VBO ring (~226 MB) **plus** the new host-visible `posSSBO` ring (~65 MB) overflow a non-ReBAR 256 MB BAR, so the `posSSBO` lands in system RAM and `HAIR_VOXELIZATION_PASS` (`DDA_fiber_optical_density.glsl`) marches ~22 MB of strand positions across **PCIe every frame** — present even in a static pose, since the voxelization runs every frame. `develop2` is faster only because its `posSSBO` is device-local (frozen). A first attempt (gating the host-visible ring to hair only, sparing the head) did **not** help: the head's mirror was pure waste, but the *hair* posSSBO — the one actually read by the march — was still host-visible.

**Fix shipped — device-local `posSSBO` + per-frame staging→device copy** (industry-standard pattern for GPU-read-heavy dynamic data; keeps the voxel self-shadow live, unlike `develop2`'s freeze):
- `vao.h` — `posSSBO` is now **always device-local** (`GPU_ONLY`, bound at offset 0 / full size). Live-deformed hair adds `posStaging` (host-visible `CPU_TO_GPU` ring) + flags `posLiveCopy` / `posStagingDirty`.
- `device.cpp` (`upload_vertex_arrays`, gated by the `livePositionSSBO = gd.forceAnimatable` param) — hair allocates device-local `posSSBO` (TRANSFER_DST) + `posStaging` ring (TRANSFER_SRC), seeds both. Static / animatable-not-live geometry (the head) keeps the single device-local upload-once path.
- `geometry.cpp` (`cycle_animatable_upload`) — writes the repacked `Vec4` positions into `posStaging` and sets `posStagingDirty`.
- `command_buffer.{h,cpp}` — new `copy_buffer(src,dst,size,srcOff,dstOff)`.
- `hair_voxelization_pass.cpp` (`render`) — for each live hair geom with `posStagingDirty`: **WAR barrier** (prior reads finish) → `copy_buffer(posStaging[frameOffset] → posSSBO)` → **RAW barrier** (this frame's reads see fresh data), then clear the flag. Skipped when not dirty, so a paused pose (binder early-outs) costs nothing → full `develop2` speed. Recorded outside any renderpass (compute path).
- `forward_pass.cpp` / `hair_voxelization_pass.cpp` (`update_uniforms`) — `posSSBO` descriptor writes reverted to `(size, offset 0)` (no per-frame `readOffset`; the device buffer is always current after the copy).

**Net effect:** the heavy voxelization march reads fast VRAM again. When animating, a ~22 MB DMA copy + the CPU `Vec4` repack remain (so a touch below `develop2` — that's the cost of keeping the voxel self-shadow live; eliminating it needs GPU skinning, see Open item 1). When paused, no copy → `develop2` speed.

**Verified:** clean build; `--frames 40 --log-level warn` with the dance animation playing → EXIT 0, **0** validation errors/hazards (the per-frame copy + WAR/RAW barriers are exercised and clean). SLViewer shares this engine code (picks it up on its next build). **Pending user FPS confirmation** under animation.

### Dark shadow streaks / wedges on the hair (point-light dependent) (2026-06-23)

The strand hair showed dark, light-direction-dependent streaks and hard wedges — strongest at grazing light, and gone when the PointLight was disabled. Diagnosed entirely by GUI isolation + user screenshots (the dev environment can't render: Vulkan-over-VNC isn't screenshot-able and SLViewer crashes at init on the local NVIDIA driver). Two **independent** self-shadow sources on the hair, both fed by the point light:

1. **Voxel cone-trace self-shadow** (`hairShadow` / `computeHairShadowCone` in `hair_strand_epic.glsl`) — cone-marches the 256³ `HAIR_VOXEL` density. Over a large, scene-scaled groom the path integral through the coarse voxelized strands projects as hard streaks/wedges. Bias (normal-offset), mip-floor blur, and `FIBER_SCALE` reduction each only *partly* helped — confirmed not fully fixable at this voxel resolution.
2. **VSM shadow-map self-shadow** — strand hair was rendered into the variance shadow map *as lines* (`vsm_line_geom`), so when the hair sampled the map back (`solidOcclusion = computeVarianceShadow`) its own strands shadowed it → thin line acne. This is why disabling the shadow-map term *alone* didn't clean it (voxel still on) and disabling *both* did.

**Fix shipped** (clean hair, head→hair shadow preserved):
- `hair_strand_epic.glsl` — hair occlusion (both `directFraction` and the multiple-scattering `transMask.visibility`) now uses the smooth VSM `solidOcclusion` **only**; the voxel cone-trace self-shadow is no longer used on the hair. `computeHairShadow`/`hairShadow`/`computeHairShadowCone` are left defined but uncalled (reverted to their original bodies). A block comment records why and that re-enabling needs a higher-res hair voxel volume (e.g. 512³) / tighter per-mesh AABB.
- `variance_shadow_pass.cpp` — skip `HAIR_STR_*_TYPE` meshes when rendering the shadow map, so hair no longer self-shadows via the VSM (head/body still cast → head→hair shadow kept). Trade-off: hair no longer casts a shadow-map shadow onto the face/body (future work: VSM receiver-bias tuning to keep hair→skin shadow without hair-on-hair acne).

**Verified:** user confirmed "the hair looks clean" (PointLight on, HIGH shadows, the previously-worst back/crown grazing views). Earlier `posSSBO`/mip/bias/`FIBER_SCALE` experiments on the voxel path were reverted (dead code once the voxel self-shadow was dropped); the `posSSBO` ring itself is kept for SSAO/SSR.

### Hair self-shadow / scattering frozen under animation — stale `posSSBO` (2026-06-19)

With a moving animation (e.g. `dance_anim.json`) the strand hair rendered and moved correctly, but its volumetric self-shadow / scattering stayed frozen at the groom pose. Root cause: the hair's density comes from `HAIR_VOXELIZATION_PASS` (active mode `OPTICAL_DENSITY == 1`), whose compute shader (`DDA_fiber_optical_density.glsl`) reads strand positions from the bindless **`posSSBO`** and transforms them by the model matrix. `posSSBO` was filled **once at load** (`device.cpp`, GPU-only) and never refreshed. Surface-bound hair animates by the binder rewriting *vertices* every frame (`HairBinder::update → upload_vertices`, which ring-updates `vao.vbo` only) while the strand model matrix stays ~identity — so the voxel density was built from the original positions and froze. Same bug class as the earlier flicker fix (a GPU buffer not following the per-frame CPU deformation); that fix updated the VBO but missed `posSSBO`. `posSSBO` is also read by SSAO and SSR, so those were stale on hair too.

**Fix shipped:** mirror the VBO ring-buffer onto `posSSBO`, no GLSL changes.
- `vao.h` — `posCopies` / `posCopyStride` / `posFrameOffset`, cycled in lockstep with `vboWriteIndex`.
- `device.cpp` (`upload_vertex_arrays`) — animatable geometry allocates `posSSBO` host-visible (`CPU_TO_GPU`), `RING×` sized, region stride aligned to `minStorageBufferOffsetAlignment`, region 0 seeded. Static meshes keep the GPU-only single-region staging path.
- `geometry.cpp` (`cycle_animatable_upload`) — extract `Vec4` positions from the deformed vertices into the matching `posSSBO` ring region (reused `m_posUploadScratch`), record `posFrameOffset`.
- `forward_pass.cpp` + `hair_voxelization_pass.cpp` (`update_uniforms`, run per-frame) — write the bindless `posSSBO` descriptor with `readOffset = posFrameOffset` and range = one region for animatable geometry (offset 0 / whole buffer for static).

**Note (2026-06-23):** this was a real latent fix (the voxel density now tracks the animation, and `posSSBO` was also stale for SSAO/SSR) but it was **not** the artifact the user was actually seeing — see the next entry. The kept value of this change is the SSAO/SSR correctness; the hair's voxel self-shadow that it fed is now disabled on the hair (artifacts), so its effect on hair shading is moot until the voxel volume is re-enabled at higher resolution.

Keeps the no-race guarantee (GPU reads frame N's region while the CPU writes frame N+1's disjoint region — same discipline as the flicker fix). `RING == 3` reused (correct for DOUBLE buffering; bump to 4 if the renderer goes TRIPLE, same note as the VBO ring).

**Verified:** Debug `--frames` harness adds **0** new validation errors vs. the stashed baseline (both show the same 182 pre-existing image-clear WAW hazards in the voxelization pass clears, unrelated to this change; 0 buffer hazards). **Pending user visual confirmation** that the hair shadow now tracks `dance_anim.json` in ZoneRenderer.

### SLViewer exports video with no hair — binders not driven headless (2026-06-18)

`SLViewer` produced videos with the character bald, while ZoneRenderer (same scene) showed the hair. The `.hair` meshes *were* in the scene (the loader adds them and records `bind_to` requests in `result.hairBindings`), but `SLApplication::setup()` ignored `hairBindings` — no `HairBinder` was built and `tick()` had no `binder->update()`. So the strand hair stayed at its raw, unbound groom-space coordinates (grossly misaligned / off-camera) and never appeared in the framed video. `hair_binding.cpp` was historically not even linked into SLViewer.

**Fix shipped:** port the hair surface-binding pipeline into SLViewer, reusing the exact same module ZoneRenderer uses.
- `CMakeLists.txt` — add `src/hair_binding.{cpp,h}` to `SLVIEWER_SOURCES`/`SLVIEWER_HEADERS`.
- `src/slviewer/application_sl.{h,cpp}` — `m_binders` + a `setup_hair_binding()` that mirrors ZoneRenderer (explicit `bind_to` requests, else auto-discover head = first skin/morph mesh and bind every `.hair`; auto-loads the `<hair file>.hbnd` sidecar via `make_binder`). Called from `setup()` after `load_scene_json`; `tick()` runs `binder->update()` for each binder before `render()`.

**Verified:** user confirmed the headless export now renders the hair on the scalp. CLAUDE.md updated (removed the "SLViewer does not drive the binders / hair_binding not linked into SLViewer" limitations).

### Flickering black "strand" lines on animated skin — VBO race under frames-in-flight (2026-06-18)

With `test_anim.json` playing, thin dark flickering lines appeared on the **animated** skin (right arm, face) and nowhere else. They tracked four conditions: present only on animated geometry, present at HIGH shadow quality (gone at lower), present when hair cast shadows, and — the confusing one — they **disappeared when several hair meshes were loaded**.

**Misdirections (ruled out, but left useful changes):** First suspected a missing shadow-map read barrier, then self-shadow acne. Enabling **synchronization validation** (temporarily, via `VkValidationFeaturesEXT` in `bootstrap.cpp`) surfaced real cross-frame `WRITE_AFTER_WRITE` hazards on the single-buffered **shadow depth** and **forward depth** attachments. Serializing those (added barriers in `variance_shadow_pass.cpp` and `forward_pass.cpp`, plus an `aspect` param on `CommandBuffer::pipeline_barrier`) eliminated the hazards (56→0) **but not the visible lines** — so they were real bugs, just not this one. A freeze-pose toggle (P) showed the lines **vanish when the pose is frozen**, and a forced `vkDeviceWaitIdle`-before-deform toggle showed them **vanish with animation still playing** → a CPU/GPU data race, confirmed.

**Root cause:** `Geometry::apply_deformation` / `upload_vertices` re-`memcpy` the deformed vertices into a **single host-mapped VBO** every frame (`geometry.cpp`), but the renderer runs `BufferingType::DOUBLE` (2 frames in flight) with **no per-frame copy and no fence gating the write**. The CPU overwrote the VBO while the GPU was still reading it for an in-flight frame — and even within one frame the shadow pass and forward pass could fetch different poses → the body's depth no longer matched its own shadow map → flickering self-shadow lines on exactly the vertices that moved. Invisible to sync-validation because it's a host `memcpy` racing GPU reads on persistently-mapped memory, not a GPU-command hazard. ("More hair meshes → gone" was just extra GPU work shifting the race window.)

**Fix shipped:** double-buffer animatable VBOs. The VBO now allocates `RING = 3` (≥ frames-in-flight + 1) back-to-back copies of the vertex data; each re-upload advances a ring cursor, writes a different region, and records its byte offset, which the draw binds. CPU writes and GPU reads never touch the same region, and the shadow/forward passes read the same region within a frame.
- `ext/Vulkan-Engine/include/engine/graphics/vao.h` — `vboCopies`/`vboCopyStride`/`vboWriteIndex`/`vboFrameOffset` on `VertexArrays`.
- `ext/Vulkan-Engine/src/graphics/device.cpp::upload_vertex_arrays` — allocate `vboSize * RING` for animatable VBOs (seed region 0).
- `ext/Vulkan-Engine/src/core/geometries/geometry.cpp` — `cycle_animatable_upload()` ring cursor, used by `apply_deformation` (skin/morph) and `upload_vertices` (surface-bound hair).
- `ext/Vulkan-Engine/src/graphics/command_buffer.cpp::draw_geometry` — bind `vao.vboFrameOffset` (0 for static geometry).
- **Note:** `RING = 3` assumes DOUBLE buffering; raise to `framesInFlight + 1` (4) if the renderer is ever switched to `TRIPLE`.

Also added a runtime **freeze-animation toggle (key P)** in `ZoneRenderer` (kept as a feature). **Verified:** user confirmed the lines are gone with animation at full speed.

### d'Eon hybrid normals + SSS cavity rollback (2026-06-03)

Two related refinements to the skin pipeline, validated together by the user against side-by-side renders of Maria.

**(1) Diffuse/specular normal split with d'Eon hybrid normals.** The detail-normal map was previously sampled once at LOD 0 and used by both diffuse and specular, so pore-scale bumps survived into the diffuse term. The screen-space SSS blur cannot un-bake high-frequency normal variation already shaded into per-pixel color, so the skin read as slightly "dry / 3D-printed" even with strong SSS. Implemented the Penner GDC 2011 + d'Eon/Hanrahan SIGGRAPH 2007 hybrid: specular still samples the sharp detail normal, while each RGB channel of the diffuse term integrates against a per-channel *pre-blurred* detail normal — red widest, blue sharpest — mimicking wavelength-dependent subsurface scattering at pore scale. The per-channel mip-LOD biases are derived in-shader from the SSS scatter-distance LUT (e.g. `monk05.png` for Maria) so the spectral profile of the hybrid normals always matches the SSS pass's profile, and so changing the LUT per character automatically retunes the hybrid normals.

**(2) Cavity-attenuated SSS rolled back.** Step 11 of the original Skin realism initiative wired the cavity map into the SSS kernel via `outDiffuseIrr.a = skinMask * mix(1.0, cavity, cavity_sss_attenuation)`. Visual comparison showed this over-attenuated scatter inside pore crevices and broke the spectral smoothness real skin shows — light physically enters and scatters laterally even at the bottom of a pore. Cavity occlusion now lives only in the specular path (`cavity_spec_occlusion`), where the "no shiny pores" effect belongs. The `outDiffuseIrr.a` channel still carries `skinMask` for the SSS early-out and for the `modulatedDiff` / `modulatedSS` lerp; the per-tap multiplication by the alpha has been removed.

**Changes shipped:**

- `ext/Vulkan-Engine/include/engine/core/passes/sss_pass.h` — exposed `get_scatter_lut_texture()` on `SSSPass` so other passes can sample the same LUT image.
- `ext/Vulkan-Engine/src/core/passes/forward_pass.cpp` + `forward_pass.h` — added binding 14 (`scatterDistLUT`) to `GLOBAL_LAYOUT` of the forward pass, initialized to the fallback texture, with a `set_scatter_lut_descriptor(Image)` setter so the scene loader can install the real LUT post-construction.
- `ext/Vulkan-Engine/include/engine/systems/renderers/forward.h` — `load_sss_scatter_lut` now also forwards the LUT image to the forward pass, keeping both pipelines in sync.
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — added `scatterDistLUT` sampler at set=0 binding 14; `setupBRDFProperties` now builds three world-space "diffuse normals" (`diffuseNormalWS_R/G/B`) via `textureLod(detailNormalTex, dUV, bias_c)` with biases derived as `clamp(1.5 * log2(d/d_min), 0, 4)` from the LUT's mid-thickness pixel; the per-light loop's diffuse term became `vec3 NdotL_diff_rgb` consumed by both the lighting recomposition and the SSS irradiance write; `brdf.normal` stays sharp (LOD 0) for specular and the bent-normal/back-light paths; `smoothNormalWS` (base only, no detail) feeds the curvature wrap (Penner pre-integrated diffuse).
- `ext/Vulkan-Engine/resources/shaders/misc/ssss.glsl` — per-sample loop no longer reads `diffuseIrrTex.a` (skin gate still consumed at the early-out and final combine, just not folded into the per-tap diffusion weight).
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — `outDiffuseIrr.a` write reduced to plain `skinMask` (cavity factor removed).
- `ext/Vulkan-Engine/include/engine/core/materials/physically_based.h` + `.cpp` — removed `m_cavitySSSAttenuation` and its getter/setter; `dataSlot10.y` repurposed as padding (writes `0.0f`).
- `ext/Vulkan-Engine/include/engine/graphics/uniforms.h` — no shape change; the `slot11` field added mid-iteration for explicit per-material blur biases was removed once the LUT-derived path landed.
- `src/scene_loader.cpp` — removed JSON parsing of `cavity_sss_attenuation` and its `warn_unknown` entry; per-material `detail_blur_r/g/b` keys were never exposed (LUT-derived instead).
- `resources/scenes/maria.json` — dropped `cavity_sss_attenuation`. (alex/javi/nadia already lacked it.)

**Verified.** User compared two renders of Maria — diffuse-only path with vs. without the cavity multiplier in SSS, plus the hybrid-normals on/off. Confirmed the smoother form (no per-tap alpha gate) closely matches Activision/Weta digital-human references, with pore detail still legible in specular highlights on nose tip / cheekbone.

**Docs.** `SCENE.md` updated to drop `cavity_sss_attenuation` from the Layer B table and to clarify `detail_cavity_texture` is now spec-only. The `## Open` schema additions in this file also patched to mark the param as rolled back.

---

### Skin realism — regression sweep + latent uniform-buffer offset bug fix (step 13) (2026-06-02)

The skin realism initiative was visually verified on Maria, but the regression sweep against alex's scene (`default.json`, no skin maps bound) revealed every non-Maria scene rendering with extreme blocky color corruption across the PBR mesh. Diagnostic bisection ruled out the new shader code paths (gated by `has*Texture` flags that are all false for alex). The culprit was a **latent engine bug** that grew load-bearing only when `MaterialUniforms` got bigger.

**The bug.** Every site that places `MaterialUniforms` into the per-frame OBJECT layout buffer was using `pad_uniform_buffer_size(sizeof(MaterialUniforms))` as the **offset within the mesh's stride slot** where the material data starts. The correct offset is `pad_uniform_buffer_size(sizeof(ObjectUniforms))` — material data sits right after the object data, so the offset is the size of the object portion, not the size of the material portion. Both happened to equal the same value (128 or 256 depending on GPU UBO alignment) when `MaterialUniforms` was 8 Vec4 slots. As soon as it grew to 10 slots (160 bytes), the two padded sizes diverged, and every mesh's material reads bled past its own slot into the *next* mesh's slot — explaining why Maria (single PBR mesh) survived (her material reads adjacent buffer space that happens to be skybox or hair data, but the visual result on the central mesh was OK enough), while Alex with a HairCard mesh laid out next to the PBR mesh produced wild corruption.

**Why this was masked for years.** `pad(128) == pad(256)` on essentially every common GPU because UBO min-alignment rounds both up to 256. The bug only manifests when `sizeof(MaterialUniforms)` crosses an alignment boundary the way ours did. The skin realism initiative was the first growth past 128 bytes.

**Fix shipped** — replaced `pad(MaterialUniforms)` with `pad(ObjectUniforms)` at all 7 sites that compute the material offset within the per-mesh stride:

- `ext/Vulkan-Engine/src/core/resource_manager.cpp:339` (CPU-side upload offset)
- `ext/Vulkan-Engine/src/core/passes/forward_pass.cpp:239` (forward pass descriptor write)
- `ext/Vulkan-Engine/src/core/passes/shadow_pass.cpp:86` (shadow pass descriptor write)
- `ext/Vulkan-Engine/src/core/passes/variance_shadow_pass.cpp:76` (VSM descriptor write)
- `ext/Vulkan-Engine/src/core/passes/geometry_pass.cpp:148` (deferred-pipeline geometry pass descriptor write)
- `ext/Vulkan-Engine/src/core/passes/hair_scattering_pass.cpp:145` (hair LUT compute pass descriptor write)
- `ext/Vulkan-Engine/src/core/passes/hair_voxelization_pass.cpp:172` (hair voxelization compute pass descriptor write)

The stride computation in `ext/Vulkan-Engine/src/systems/renderers/renderer.cpp:275` (`objectStrideSize = pad(ObjectUniforms) + pad(MaterialUniforms)`) was already correct — it's adding both sizes to compute total per-mesh footprint, not an offset.

**Verified.** Alex (default.json) renders correctly. Maria (maria.json, all skin maps) continues to render correctly. User confirmed "the rest of the scenes" also rendering correctly.

**Investigation trail.** Initial false lead: my step 8 normal-blend refactor going through `v_TBN` for materials without normal maps — patched to fall back to `v_normal` directly when neither a base normal map nor a detail normal map is bound. That patch is kept (it removes a real risk of `normalize(zero)` NaN on tangent-less meshes), but it was not the cause of the alex regression.

---

### Skin realism — SCENE.md schema documentation (Layer A + B, step 12) (2026-06-02)

Documented all 12 new `pbr` material fields added by the Skin realism initiative. Two new subsections under `### 6.1 pbr`: one for Layer A (authored maps — bent normal, curvature, scattering, clothes mask) and one for Layer B (microdetail — pore normal/cavity textures plus the 6 tuning scalars). Each field documents its purpose in one sentence so future material authors know *why* it's there, not just *what* it accepts. All new fields are optional with explicit defaults; non-skin scenes remain visually identical without any JSON changes.

**Not done** (intentionally): rolling the maps into alex/javi/nadia scenes. Those characters ship only `<name>.png` (base color) + hair maps under `resources/textures/<name>/` — no authored normal/AO/roughness/etc. The wiring is parked until those assets exist.

**Not done** (intentionally): `CLAUDE.md` updates. The architecture overview (forward pipeline pass table, post-process pass authoring guide, scene format pointer, material-class summary) is still accurate after this work — the additions are all material-internal and surface through the `pbr` schema in `SCENE.md`. Nothing in `CLAUDE.md` describes the previous field list, so nothing is stale.

---

### Cavity-aware SSS (Layer B step 11) (2026-06-02)

The cavity map now also shapes the screen-space SSS blur so light no longer bleeds across pore boundaries. Implemented by repurposing the unused `outDiffuseIrr.a` channel as a **per-pixel SSS sample weight**, baked at forward-pass time. The SSS pass multiplies that weight into each kernel tap's diffusion contribution (both numerator and denominator) so pore crevices contribute proportionally less to their neighbours' scatter.

**Approach.** Avoided binding the cavity texture in the SSS pass — it's a global post-process, doesn't know which material a pixel belongs to. Instead the forward PBR shader writes `outDiffuseIrr.a = skinMask * mix(1.0, cavity, cavity_sss_attenuation)`. Every other shader (hair epic/strand/card/disney, unlit, phong, skybox) already writes `outDiffuseIrr.a = 0` — free benefit: those pixels are now naturally excluded from the SSS blur, which cleans up the hairline edge and silhouette transitions where hair/sky used to contribute to skin scatter via texture filtering.

**Changes shipped:**

- `ext/Vulkan-Engine/include/engine/core/materials/physically_based.h` — added `m_cavitySSSAttenuation` (default `0.0`) with getter/setter.
- `ext/Vulkan-Engine/src/core/materials/physically_based.cpp` — packed into `dataSlot10.y`.
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — writes the modulated weight into `outDiffuseIrr.a`. The slot10.y field (`cavitySSSAttenuation`) was already declared in the uniform block from step 9.
- `ext/Vulkan-Engine/resources/shaders/misc/ssss.glsl` — per-sample blur loop now reads `diffuseIrr.a` and folds it into the diffusion weight for both `scatteredIrr` and `totalWeight` accumulation; the normalize step is unchanged, so a region where many samples have low weight still produces a correctly-averaged result.
- `src/scene_loader.cpp` — parses `cavity_sss_attenuation`.
- `resources/scenes/maria.json` — final tuning landed at `cavity_sss_attenuation: 0.4`, `cavity_spec_occlusion: 0.5` (slightly softer than my initial 0.6/0.7), `detail_normal_strength: 0.4` (down from 1.0).

**Verified.** User confirmed cleaner pore-scale detail (boundaries no longer washed away by SSS), cleaner hairline/clothes edges (non-skin pixels no longer contributing).

---

### Dual-lobe specular (Layer B step 10) (2026-06-02)

Penner GDC 2011: skin's specular response is layered — a sharp oily peak on top of a broader dry-skin reflection. Approximated by mixing two GGX lobes at different roughnesses.

**Approach.** In the per-light loop, when `dualLobeMix * skinMask > 0`, copy the `SchlickSmithBRDF` struct, override only `.roughness` with `dualLobeRoughnessSoft`, re-evaluate the BRDF for the soft lobe, subtract the (unchanged) `diffBase` to isolate the soft specular, and `mix(specSharp, specSoft, effectiveDualMix)`. Order matters: dual-lobe is applied *before* cavity occlusion, so cavity attenuates the final dual-lobe specular. The diffuse-term `kD` depends on Fresnel, not roughness, so both BRDF calls share `diffBase` — no duplicated diffuse evaluation.

**Cost.** One extra BRDF call per light on skin pixels. Acceptable for face-filling renders. Gated by `skinMask` so clothes keep their single sharp lobe.

**Changes shipped:**

- `ext/Vulkan-Engine/include/engine/core/materials/physically_based.h` — added `m_dualLobeMix` (default `0.0` = off), `m_dualLobeRoughnessSoft` (default `0.55`) with getters/setters.
- `ext/Vulkan-Engine/src/core/materials/physically_based.cpp` — packed into `dataSlot10.zw`.
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — second BRDF call + mix in the per-light loop, gated by `effectiveDualMix > 0`.
- `src/scene_loader.cpp` — parses `dual_lobe_mix`, `dual_lobe_roughness_soft`.
- `resources/scenes/maria.json` — `dual_lobe_mix: 0.15`, `dual_lobe_roughness_soft: 0.55`.

**Verified.** User confirmed the layered sharp+soft highlight on cheekbone/nose under directional light.

---

### Cavity map + specular occlusion (Layer B step 9) (2026-06-02)

Pore crevices shouldn't glint — micro-occlusion should attenuate the specular term so the per-pore highlight from step 8's detail normal doesn't read as plastic. Tied to the same `detailTiling` as the detail normal so cavity dips align with normal-map indentations.

**Approach.** Refactored the per-light loop to hoist the diffuse/specular split (compute `F`, `kD`, `diffBase` once per light, derive `specPart = lighting - diffBase`). That split is then reused by both step 3's curvature wrap and step 9's cavity occlusion — cheaper than two independent Fresnel evaluations. Cavity occlusion multiplies only `specPart` by `mix(1.0, cavity, cavity_spec_occlusion)`; diffuse and SSS irradiance are untouched.

**Slot restructuring.** Moved `hasDetailCavityTexture` flag into `dataSlot9.w` (previously padding); slot10 now consistently holds the cavity/dual-lobe scalar weights. Slot10.x = `cavitySpecOcclusion`, the rest reserved for steps 10–11.

**Changes shipped:**

- `ext/Vulkan-Engine/include/engine/core/materials/physically_based.h` — added `DETAIL_CAVITY = 11` slot, `m_hasDetailCavityTexture` flag, `m_cavitySpecOcclusion` (default `1.0`) param with getter/setter.
- `ext/Vulkan-Engine/src/core/materials/physically_based.cpp` — slot9/slot10 packing restructured.
- `ext/Vulkan-Engine/src/core/passes/forward_pass.cpp` — `OBJECT_TEXTURE_LAYOUT` 11 → 12 bindings.
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — `detailCavityTex` sampler at binding 11; uniform block updated; per-light spec/diff split hoisted; cavity occlusion in the per-light loop.
- `src/scene_loader.cpp` — parses `detail_cavity_texture` (linear UNORM), `cavity_spec_occlusion`.
- `resources/scenes/maria.json` — wired cavity at the same tiling as detail normal.

**Verified.** User confirmed pores no longer read as shiny plastic.

---

### Detail (pore) normal blended into forward shader (Layer B step 8) (2026-06-02)

First Layer B step. Adds pore-scale microdetail to skin by sampling a high-frequency tileable normal map at scaled UVs and blending with the existing base normal in tangent space. Pores read clearly on close-ups, vanish at distance, and don't introduce specular sparkle artifacts. Whiteout blend (xy of base + xy of detail scaled by strength, z multiplied) is used over RNM/UDN for robustness at glancing angles.

**Approach.** Refactored `setupBRDFProperties` to decode the base normal into tangent space first, blend the detail normal in tangent space, then transform the combined normal to world space via `v_TBN`. Identity tangent-space normal `(0,0,1)` is used when no base normal map is bound, so the path works uniformly with or without a base normal. `MaterialUniforms` grew from 8 to 10 Vec4 slots (`uniforms.h`) to make room for Layer B parameters — extra trailing bytes are ignored by shaders that don't declare them, so other materials are unaffected.

**Changes shipped:**

- `ext/Vulkan-Engine/include/engine/graphics/uniforms.h` — added `dataSlot9` and `dataSlot10` to `MaterialUniforms`.
- `ext/Vulkan-Engine/include/engine/core/materials/physically_based.h` — added `DETAIL_NORMAL = 10` slot, `m_hasDetailNormalTexture` flag, `m_detailTiling` (default `8.0`), `m_detailNormalStrength` (default `0.5`), getter/setter pairs.
- `ext/Vulkan-Engine/src/core/materials/physically_based.cpp` — `dataSlot9 = (detailTiling, detailNormalStrength, hasDetailNormal, 0)`; `dataSlot10` zeroed (reserved for steps 9-10).
- `ext/Vulkan-Engine/src/core/passes/forward_pass.cpp` — `OBJECT_TEXTURE_LAYOUT` grew 10 → 11 bindings (added `textureBinding11` at binding 10).
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — declared `detailNormalTex` sampler at binding 10; extended `MaterialUniforms` block with `detailTiling`, `detailNormalStrength`, `hasDetailNormalTexture`, padding for slot9, and a reserved `vec4 _slot10`. Replaced the single-line `brdf.normal = ...` with tangent-space decode → optional detail blend → world-space transform.
- `src/scene_loader.cpp` — parses `detail_normal_texture` (linear UNORM), `detail_tiling`, `detail_normal_strength`; added to `warn_unknown` allowlist.
- `resources/scenes/maria.json` — wired `normal_detail.png` with `detail_tiling: 32`, `detail_normal_strength: 1.0` (user-tuned from the 16/0.4 defaults I shipped). Also dropped `roughness_weight` from `0.85` to `0.75` — likely a complementary tweak now that pore micro-occlusion would otherwise read as plastic against the smoother base.

**Verified.** User confirmed close-up pore detail visible, mid-shot subtle, and no artifacts. Tuning landed at higher tiling (denser pores) and full strength.

---

### Clothes mask gates skin-specific effects (2026-06-02)

Layer A step 6 of the Skin realism initiative. Maria's `pbr` material covers both her face and her tank top — a single shader path serves both. The clothes mask now suppresses every skin-specific effect (pre-integrated diffuse, bent-normal IBL, screen-space SSS) on clothing regions so they render as ordinary non-skin PBR, with smooth lerps across the boundary so no hard seam appears at the neckline.

**Approach.** One sample, three gates. The clothes mask is sampled once at the top of `main()` and converted to a `skinMask` scalar (`1.0 = full skin`, `0.0 = clothes`). That scalar is then used to lerp each skin effect's contribution: pre-integrated wrap delta scales by `skinMask`, bent-normal ambient lerps to plain `computeAmbient`, and the SSS pass's `outAlbedoMask.a` is multiplied by `skinMask` so the screen-space scatter is suppressed too. Convention: white = clothes, black = skin (matches the authoring of `T-Maria_ClothesMask.png`).

**Changes shipped (all `physically_based.glsl`):**

- Added `float skinMask = hasClothesMaskTexture ? (1.0 - texture(clothesMaskTex, v_uv).r) : 1.0;` at the top of `main()`, sampled once and reused.
- Pre-integrated diffuse path (step 3) now gated: `(diffWrapped - diffBase) * skinMask` for the direct contribution, `mix(lambertianIrr, wrappedIrr, skinMask)` for the SSS-feeding `diffIrrPerLight`.
- Bent-normal IBL path (step 4) lerps to plain `computeAmbient` by `skinMask`.
- `outAlbedoMask.a` is now `scatterMask * skinMask`, so SSS sees zero on clothes pixels regardless of the scattering map content.

No C++ changes; the `hasClothesMaskTexture` bit was already in `materialFlags` (slot8.y bit 2) from step 5.

**Verified.** User confirmed clothes regions are no longer carrying skin-specific effects and skin regions look identical to before. The smooth lerp at the neckline avoids a hard seam.

---

### Scattering map → per-texel SSS modulation (2026-06-02)

Layer A step 5 of the Skin realism initiative. The screen-space SSS pass previously applied a globally-uniform scatter radius to every "skin" pixel. The scattering map (`T-Maria-Scattering.png`) authored per character now drives a per-pixel modulation so thin/translucent regions (ears, lips, nose tip, eyelids) scatter strongly while thick regions (forehead, mid-cheek, jaw) stay closer to local diffuse.

**Approach.** `outAlbedoMask.a` already existed as a binary skin-vs-non-skin gate in the SSS pass (line 86 of `ssss.glsl`). Generalized that channel to carry a continuous `[0, 1]` per-pixel mask. The SSS pass now lerps between local diffuse `(albedo / PI) * diffIrr` and the blurred `scatteredIrr`, and scales single-scatter, by the per-pixel mask. At mask = 1 the result matches the previous behaviour exactly; below that, the local diffuse and zero single-scatter take over proportionally.

**Slot8 packing decision.** Two more flags needed slots; `slot8` was full. Solution: repurpose `slot8.y` (previously `m_isReflective`, declared but unused in any shader) as a bit-packed `materialFlags` float — bit 0 = `isReflective`, bit 1 = `hasScatteringTexture`, bit 2 = `hasClothesMaskTexture`. Shader extracts via `int flags = int(material.materialFlags); bool hasX = (flags & N) != 0;`. Slots `.z` and `.w` retain curvature and bent-normal flags as plain `bool`s. This pattern can be reused for any future single-bit-per-material flags without growing the uniform.

**Changes shipped:**

- `ext/Vulkan-Engine/src/core/materials/physically_based.cpp` — slot8.y rewritten as the packed `materialFlags` int (cast to float for transport).
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — `MaterialUniforms` (VS + FS) replaces `bool isReflective` with `float materialFlags`. At MRT write, samples `scatteringTex` when the flag is set and writes the value into `outAlbedoMask.a`; without the texture, writes `1.0` (preserves previous full-SSS behaviour).
- `ext/Vulkan-Engine/resources/shaders/misc/ssss.glsl` — final combine now lerps `modulatedDiff = mix(localDiff, scatteredIrr, scatterMask)`, scales `modulatedSS = singleScatter * scatterMask`, and extracts specular by subtracting the modulated diffuse so total energy stays consistent at every mask value.

**Verified.** User confirmed ears/lips/nose-tip read more translucent than before and forehead/jaw closer to base PBR diffuse. Anticipated step 6 behaviour also observed (clothes regions where the scattering map was painted 0 already got skipped from SSS, then made fully consistent in step 6 via the clothes mask).

---

### Bent normal → diffuse IBL direction (2026-06-02)

Layer A step 4 of the Skin realism initiative. When a bent normal map is bound on a `pbr` material, the IBL diffuse ambient lookup samples the irradiance cube along the bent normal (the average unoccluded direction) instead of the geometric normal. Crevices and underhangs now read incoming light from the direction it actually reaches them. Fresnel/specular keep using the geometric normal — that's the correct microfacet response — so this is a diffuse-only redirection.

**Approach.** Added a sibling function in `IBL.glsl` (`computeAmbientBentNormal`) rather than modifying the shared `computeAmbient` signature — three other shaders call it (`hair_card`, deferred `composition`, and the hair card variants), and growing the signature for one use case isn't worth the churn. The shader picks which variant to call based on `material.hasBentNormalTexture`.

**Changes shipped:**

- `ext/Vulkan-Engine/src/core/materials/physically_based.cpp` — packed `m_hasBentNormalTexture` into `dataSlot8.w`. With this, all four Layer A flags from step 2 (curvature, bent normal, scattering, clothes mask) have a uniform path — slot8 currently carries curvature in `.z` and bent normal in `.w`; scattering and clothes mask will need a new packing scheme when their steps land (slot8 is full).
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — added `bool hasBentNormalTexture;` to the `MaterialUniforms` block (both VS and FS copies). In the IBL ambient branch, when the flag is set, decode `bentNormalTex` as tangent-space (same convention as the regular normal map), transform via `v_TBN` to world space, and call the new variant.
- `ext/Vulkan-Engine/resources/shaders/scripts/IBL.glsl` — added `computeAmbientBentNormal(samplerCube, envRotation, worldNormal, bentNormal, camPos, albedo, F0, metalness, roughness, intensity)`. Identical to `computeAmbient` except the irradiance cube is sampled along the rotated bent normal while Fresnel uses the rotated geometric normal.

**Verified.** User confirmed the render is visually similar to the previous step with no broken regions — the expected outcome for Maria's near-uniform studio HDRi, where bent-normal redirection gives subtle results. The effect earns more visual weight in scenes with strong directional environment light (outdoor HDRi with bright sky vs dark ground), so the absence of dramatic change here is not a sign the path is wrong.

**Slot8 packing note (carrying forward).** All four flag fields are now used:
- `.x` = emissionIntensity
- `.y` = isReflective
- `.z` = hasCurvatureTexture
- `.w` = hasBentNormalTexture

Steps 5 (scattering) and 6 (clothes mask) need two more flags. Options: bit-pack into one existing float, repurpose `m_maskType` (currently `int` 0–2 with most bits unused), or extend `MaterialUniforms` to a 9th Vec4. Decision deferred to step 5.

---

### Curvature → pre-integrated skin diffuse (Penner 2011, analytical) (2026-06-02)

Layer A step 3 of the Skin realism initiative. Replaces the per-light Lambertian `NdotL` term with a curvature-aware, per-channel wrapped response for skin materials, so the shadow terminator on curved features (nose bridge, cheekbones, jaw) gets the characteristic warm red wraparound. Composes cleanly with the existing screen-space SSS — pre-integrated handles local curvature, SSS handles broader inter-pixel scatter; the chromatic wrapped value is fed into the `diffuseIrr` MRT so SSS blurs it too.

**Approach.** Chose the analytical Brisebois-Hoffman variant over a baked 2D LUT: ~20 lines of GLSL, no new resources, no engine plumbing, and visually ~95% of the baked version. The chromatic shift falls out naturally from per-channel wrap widths matching skin's relative scatter distances (R=1.0, G=0.4, B=0.2 — Burley defaults) — no explicit tint table.

**Changes shipped:**

- `ext/Vulkan-Engine/src/core/materials/physically_based.cpp` — packed `m_hasCurvatureTexture` into `dataSlot8.z`. Also rewrote slot8 to explicitly cast `m_isReflective` to `1.0f/0.0f` (was an implicit bool→float that other slots already did).
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — extended `MaterialUniforms` (both VS and FS blocks) with `bool isReflective; bool hasCurvatureTexture;` after `emissionIntensity`. Added `preIntegratedSkinDiffuse(NdotL, curvature)` helper. In the per-light loop, when `hasCurvatureTexture` is true, locally recompute `kD` from Fresnel, subtract the Lambertian diffuse contribution embedded in the BRDF call, and add the wrapped contribution. Same wrapped value (without albedo/π prefactor) is written into `diffuseIrr` so the SSS pass blurs it.

**Tuning landed.** Wrap scale constant in `w = 0.35 * curvature * channelWrap`. Initial value `0.5` produced visibly correct wraparound but read too warm on Maria's chin/neck under SSS-on; `0.35` was the natural-looking setting. The constant is the per-skin-author calibration knob for how strongly the curvature map drives wraparound.

**Verified.** User compared SSS-off (clear orange band at terminators on curved features, none on flat forehead — confirms texture is `0=flat, 1=curved` convention, not center-flat) vs SSS-on (warm soft wraparound on cheek/nose/chin, natural). After dropping wrap scale to 0.35 with SSS on, render reads as natural fleshy skin.

**Known caveat for later steps.** Maria's `pbr` material currently covers both skin and clothes — the clothes mask isn't wired into the shader yet (step 6 of the initiative), so any curvature painted into clothing regions will also get the wrap. Effect is mild because clothes typically have low painted curvature, but step 6 will gate this off explicitly.

---

### PBR material extension for BentNormal / Curvature / Scattering / ClothesMask (2026-06-02)

Layer A of the Skin realism initiative: extend `PhysicallyBasedMaterial` with the 4 authored map types shipped under `resources/textures/<character>/` that had no engine slot. Samplers are declared but no shader logic yet — that lands per-map in subsequent steps (curvature → pre-integrated diffuse, bent normal → IBL diffuse direction, scattering → per-texel SSS modulation, clothes mask → SSS gate).

**Changes shipped:**

- `ext/Vulkan-Engine/include/engine/core/materials/physically_based.h` — added `BENT_NORMAL=6`, `CURVATURE=7`, `SCATTERING=8`, `CLOTHES_MASK=9` to the `Textures` enum; added `m_hasBentNormalTexture` / `m_hasCurvatureTexture` / `m_hasScatteringTexture` / `m_hasClothesMaskTexture` flags; added matching `get_*_texture` / `set_*_texture` pairs; expanded the `m_textures` map.
- `ext/Vulkan-Engine/src/core/passes/forward_pass.cpp` — grew `OBJECT_TEXTURE_LAYOUT` from 7 to 10 fragment-stage combined-image-sampler bindings (added `textureBinding8/9/10` at bindings 7/8/9).
- `ext/Vulkan-Engine/resources/shaders/forward/physically_based.glsl` — declared `bentNormalTex`, `curvatureTex`, `scatteringTex`, `clothesMaskTex` samplers at set=2 bindings 6–9. No fragment-shader logic touches them yet.
- `src/scene_loader.cpp` — parses `bent_normal_texture` (linear UNORM, like the main normal map), `curvature_texture` / `scattering_texture` / `clothes_mask_texture` (linear data maps via `TEXTURE_FORMAT_TYPE_LINEAR`); added all four to the `warn_unknown` allowlist.
- `resources/scenes/maria.json` — wired all 4 new maps so the descriptor writes exercise the path.

`geometry_pass` and the deferred path were intentionally skipped: ZoneRenderer uses the forward renderer, and growing the deferred layout adds risk for no current benefit. Uniform `has*Texture` flags weren't packed into `MaterialUniforms` yet — they'll be added one slot at a time as each map gets shader logic, since `MaterialUniforms` has limited free room in `dataSlot8` and packing everything up front would be premature.

**Verified.** User built and ran ZoneRenderer; render is visually identical to the previous step (correct — samplers declared but unread) and no new debug-layer warnings appeared.

---

### Maria authored skin maps wiring + data-map sRGB-vs-linear fix (2026-06-02)

Maria's material was using the GLB-embedded base color (`$GLB[0]`) with no normal/roughness/AO map — skin read as a flat tone. The repo already shipped a full authored map set under `resources/textures/maria/` (`T-Maria_BaseColor.png`, `T-Maria-Normal.png`, `T-Maria-Roughness.png`, `T-Maria-AO.png`, plus four more — BentNormal, Curvature, Scattering, ClothesMask — for which no engine slot exists yet; tracked as step 2 of the Skin realism initiative). Wiring the first four into `resources/scenes/maria.json` surfaced a second bug:

**Issue found.** `src/scene_loader.cpp` was resolving `roughness_texture`, `metallic_texture` and `occlusion_texture` with `TEXTURE_FORMAT_TYPE_COLOR`, which selects `SRGBA_8` in `loaders.cpp::load_PNG`. These are data maps and must sample linearly. The sRGB→linear curve was darkening every value (painted 0.5 → ~0.21 in shader), making Maria's skin look wet and plastic at `roughness_weight = 1.0`.

**Fixes shipped:**

- `ext/Vulkan-Engine/include/engine/common.h` — added `TEXTURE_FORMAT_TYPE_LINEAR` as an alias for `TEXTURE_FORMAT_TYPE_NORMAL` (which was always linear UNORM — the comment at `sss_pass.cpp:218` already confirmed this). Alias is for readability so future readers don't think a roughness map is being treated as a normal map.
- `src/scene_loader.cpp` — `roughness_texture`, `metallic_texture`, `occlusion_texture` now resolved with `TEXTURE_FORMAT_TYPE_LINEAR`. Albedo and emissive stay on `TEXTURE_FORMAT_TYPE_COLOR` (genuinely sRGB).
- `resources/scenes/maria.json` — material now reads the 4 authored maps explicitly (no longer `$GLB[0]`). Tuned `roughness_weight: 0.85` (small bias toward matte over the painted texture).

**Verified.** User confirmed end-to-end visual result on Maria: no more wet-plastic skin on shoulders, subtle remaining specular on cheekbones at `roughness_weight: 0.85`. Wiring + sRGB fix together unlocked using `roughness_weight: 1.0`–level fidelity without the original gloss problem (the 0.85 is a small artistic damp, not a workaround).

---

### Hair phantom shadows + rotation-dependent shadow shape (2026-05-26)

Hair self-shadowing produced shadows where no occluders existed, and the shadows changed size/position as the hair rotated with the head joint during animation. Isolated to the voxel cone-marching path (`computeHairShadowCone` in `hair_strand_epic.glsl`) — setting `material.advShadows = 0` made the artifact disappear.

**Root cause:** classic AABB-under-rotation bug. Two sites computed the hair's world-space AABB by transforming **only the two diagonal corners** of the local AABB:

```cpp
objectData.maxCoord = model * Vec4(boundingVolume->maxCoords, 1.0);
objectData.minCoord = model * Vec4(boundingVolume->minCoords, 1.0);
```

That's correct for translation + uniform scale but degenerate under rotation — the transformed `min`/`max` stop being the extrema of the rotated box. Worst around 45°, where the diagonal-corner approximation deviates most. With the hair parented to the head joint via `JointAttachment`, `get_model_matrix()` returns a rotating matrix every frame, so the "AABB" warped with rotation and the world↔voxel mapping shifted per frame. Writer (voxelization) and reader (cone-marching) used the same broken bounds, so density was written and read at warped texel locations — phantom shadows.

**Fixes shipped:**

- `ext/Vulkan-Engine/src/core/resource_manager.cpp::update_object_data` — transform all 8 corners of the local AABB by the model matrix, then componentwise min/max. Also fix `volumeCenter` to be in world space (the hair shader's `fakeNormal = normalize(g_modelPos - volumeCenter)` expects world coords; it was getting local).
- `ext/Vulkan-Engine/src/core/passes/hair_voxelization_pass.cpp` — same 8-corner fix for the skull-occluder voxelization step, so writer and reader stay consistent.

**Verified:** user confirmed phantom shadows and rotation-induced shadow drift gone after the fix.

---

### Hair pink/magenta flash on certain camera angles (2026-05-26)

Hair would briefly flash a magenta-and-white pattern at certain camera angles (ZoneRenderer only — SLViewer was clean). Bisected with progressively-narrowing shader overrides: a bright-red override at the *end* of `hair_strand_epic.glsl::main()` was apparently being ignored, but the same override at the *top* with an early `return` worked. That ruled out everything in the post-process chain and isolated the bug to the hair fragment shader itself — `color` was being poisoned with NaN/Inf *before* the override line.

**Root cause:** `computeAmbient()` (in `hair_strand_epic.glsl`) declared `vec3 ambient;` and only assigned it in the `else` branch. The `if (scene.useIBL)` branch computed `rotatedNormal` but never set `ambient`. GLSL doesn't zero-initialize locals, so the function returned whatever happened to be in the register — often NaN. Then `color += ambient` poisoned the output. Nadia's scene has `use_ibl: true`, so the bad path ran every frame; whether the register held a NaN at that moment depended on what the BSDF math had just done, which is why it looked angle-correlated.

**Fixes shipped (all in `ext/Vulkan-Engine/resources/shaders/`):**

- `forward/hair_strand_epic.glsl::computeAmbient` — initialize `ambient` to the simple ambient term in both branches; left a TODO in the IBL branch for the actual cubemap sampling that was meant to live there.
- `forward/hair_strand_epic.glsl::main` — defensive guard at the end of main: `if (any(isnan|isinf(color))) color = vec3(0.0); color = clamp(color, 0, 64);` Kept (per user) as belt-and-braces against future degeneracies; cost is one isnan + one clamp per fragment.
- `forward/hair_strand_epic.glsl::buildBasis` — `cross(T, V)` is zero when the strand tangent is parallel to the view direction (a real on-screen case when a strand points at the camera); `normalize(zero)` was NaN. Fall back to a stable arbitrary perpendicular axis. Affects the glints path via `computeMicroTangent`.
- `scripts/BRDFs/epic_hair_BSDF.glsl::evalEpicHairBSDF / evalHairBSDF` — clamp `cosThetaD = max(cosThetaD, 1e-3)`. This is `cos(0.5 * |asin(sinThetaV) - asin(sinThetaL)|)`, which goes to 0 when the strand aligns with V on one side and with L on the other. Multiple downstream terms divide by `cosThetaD` or use it as a `pow` exponent.
- `scripts/BRDFs/epic_hair_BSDF.glsl::computeDualScatteringTerms` — clamp `af.r + af.g + af.b` and `ab.r + ab.g + ab.b` denominators to `1e-5`, and clamp the `sigma_b` denominator. The hair scatter LUT can return zero at corners, which used to produce NaN through `af_weights`/`ab_weights`/`sigma_b`.
- `scripts/BRDFs/epic_hair_BSDF.glsl::evalKajiyaKayDiffuseAttenuation` — projection `V - N * dot(V, N)` is zero when V is parallel to N (the strand tangent); same fallback-to-arbitrary-perpendicular fix as `buildBasis`.

**Also in this initiative (still kept even though it turned out not to be the pink-flash cause):**

- `ext/Vulkan-Engine/src/core/resource_manager.cpp::update_object_data` — the entire ObjectUniforms/MaterialUniforms/VBO upload block was gated on `inFrustum`. Now mirrors the BLAS rule: a still-active, ray-hittable mesh always gets its uniforms refreshed regardless of frustum visibility. Eliminates a real class of staleness bug (a hair mesh briefly leaves frustum during fast orbit → its uniform slot keeps last frame's data) even if it wasn't what caused this specific symptom.

**Verified:** User confirmed pink/black flashes gone after the `computeAmbient` fix. Earlier BSDF clamps were verified by progressive testing — each kept after confirming pink persisted but black flashes appeared (the safety net catching NaN that the clamps hadn't yet addressed), proving each NaN source was real even if not the dominant one.

**Lighting issue (too dark + wrong specular)** — the same BSDF degeneracy fixes plausibly resolve this; user to verify next session, see the Open entry above.

---

### Scene definition → JSON (2026-05-20)

Replaced the duplicated hardcoded `setup()` bodies in `src/application.cpp` (ZoneRenderer) and `src/slviewer/application_sl.cpp` (SLViewer) — previously a `#ifdef USE_GLB_MODELS / LOAD_ALEX|JAVI|MARIA|NADIA / USE_NEURAL_MODELS` ladder — with a JSON scene format loaded at runtime. Both viewers ship `resources/scenes/default.json` (current Alex configuration); SLViewer adds `--scene <path>`. The old C++ paths remain compiled behind `#define USE_HARDCODED_SCENE` as a fallback.

**Shipped:**
- `src/scene_loader.{h,cpp}` — application-layer parser (linked by both targets). Broad schema covering all material classes (`pbr`/`haircard`/`hairepic`/`hair`/`hairdisney`/`unlit`), `point`/`directional` lights, mesh types `glb`/`obj`/`ply`/`hair`/`neural_hair`, nested `children`, skybox, ambient, fog, SSS LUT. Tolerates unknown keys (warn), hard-fails on missing required ones.
- `resources/scenes/default.json` (Alex) plus `javi.json`, `maria.json`, `nadia.json`, `neural_tono.json`, `bust_strands.json` — exercise the broad schema across all variants previously gated by `#ifdef`s.
- SLViewer CLI: `SLViewer <animation.json> [--scene S.json] [other flags]`. Animation arg always overrides the first mesh's `animation` field (or the first skinned mesh if none has one); warning if neither exists.
- `SCENE.md` documents the full schema; `CLAUDE.md` updated.
- CMake: `scene_loader.cpp` + `hair_loader.cpp` explicitly added to SLViewer source list; `resources/scenes` directory installed.

**Issues found + decisions:**
- *Animation in two places confused the override semantics.* Resolved by making the per-mesh `animation` field **optional** (option b). SLViewer-targeted scenes can omit it; ZoneRenderer scenes (and `default.json`) keep it because ZoneRenderer has no animation CLI flag.
- *GLB-embedded textures need a sentinel.* Materials reference GLB-embedded textures via `"$GLB[N]"` (resolves to the Nth element of the GLB's `outTextures` vector). Plain strings are paths relative to the resources root.
- *Children support added late.* Neural avatars parent hair to head — required nesting. `build_mesh` now recurses through `children`, transforms inherit through the engine's existing `Object3D` hierarchy.
- *Frame budget for SLViewer.* When the animation comes from the CLI override (not the scene), the loader doesn't surface duration/fps to SLViewer. Resolved by re-reading the animation JSON header (a few hundred bytes) in `SLApplication::setup()`.

**Verified:** Debug `ZoneRenderer --frames 10 --log-level warn` produced an empty `debug_trace.log` (clean). Release `SLViewer test_anim.json` renders 120 frames and encodes a valid MP4. `--scene javi.json|maria.json|nadia.json|neural_tono.json|bust_strands.json` all load and render without errors.

---

### SLViewer — Windows ffmpeg export fix + local smoke test (2026-05-19)

`SLViewer.exe` rendered all frames but failed at the encode step with *"El nombre de archivo... no son correctos"* (Windows ERROR_INVALID_NAME) and `ffmpeg exited with code 1`.

**Issues found:**
1. `resource_paths.cpp` `get_ffmpeg_path()` looked for a bundled `ffmpeg` with no extension; the actual file is `ffmpeg.exe`, so `std::filesystem::exists()` failed and it fell back to bare `"ffmpeg"` (not on PATH).
2. `video_encoder.cpp` built a Windows command starting with a quote and containing several quoted tokens. `std::system()` runs `cmd.exe /c <str>`; cmd strips the outermost quote pair and corrupted the executable path.

**Solutions implemented:**
1. `get_ffmpeg_path()` now picks `ffmpeg.exe` on `_WIN32` (and falls back to that name for PATH lookup).
2. `VideoEncoder::encode()` wraps the entire Windows command in one extra pair of double quotes so the inner quoting survives `cmd /c`.

**Verified:** Release rebuild + `cmake --install` → `C:\SLViewer-windows`; `SLViewer.exe test_anim.json --output test_anim.mp4` produced a 232 KiB / 120-frame MP4, ffmpeg exit 0, frames sourced from `%TEMP%\slviewer_<pid>\`.

---

## Upcoming

_Add new initiatives below as they come up._
