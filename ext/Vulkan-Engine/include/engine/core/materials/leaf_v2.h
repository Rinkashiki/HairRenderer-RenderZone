/*
    This file is part of Vulkan-Engine, a simple to use Vulkan based 3D library

    MIT License

    Copyright (c) 2023 Antonio Espinosa Garcia

*/
#ifndef LEAF_V2_H
#define LEAF_V2_H

#include <engine/core/materials/material.h>
#include <engine/graphics/descriptors.h>

VULKAN_ENGINE_NAMESPACE_BEGIN

namespace Core {

/// Leaf material, v2 (leaf_v2.glsl through thin_surface_BSDF_v2.glsl). Holds the
/// parameters of ONE leaf face (adaxial or abaxial); the two faces of a leaf are two
/// materials. Reflection: (1 - E) Lambert + GGX Cook-Torrance. Transmission: T times a
/// (1 - w)-weighted (1 - E)(1 - E) Lambert term plus a w-weighted dual-microfacet lobe (Dai 2009).
/// Roughnesses are perceptual (GGX alpha = roughness^2), like the rest of the engine.
class LeafV2Material : public IMaterial
{
  protected:
    Vec2 m_tileUV = {1.0f, 1.0f};

    Vec4  m_albedo        = {0.5f, 0.5f, 0.5f, 1.0f}; // c_r, w for opacity
    float m_albedoWeight  = 1.0f;                     // Weight between parameter and albedo texture
    float m_opacityWeight = 0.0f;                     // Weight between parameter and albedo texture alpha

    float m_roughness       = 0.7f; // Reflection roughness (perceptual), f_s and both (1 - E)
    float m_roughnessWeight = 1.0f; // Weight between parameter and roughness texture

    float m_occlusion       = 1.0f;
    float m_occlusionWeight = 1.0f; // Weight between parameter and occlusion texture

    float m_transRoughness = 0.7f; // Transmission roughness (perceptual), dual-microfacet lobe
    float m_ior            = 1.45f; // Slab index of refraction; sets F0 for f_s, E and the lobe
    // Relative roughness alpha_2 in [0,1] (Dai's alpha, Eq. 11): weight of the slab whose
    // light-side (entry) face is rough. 0.5 = geometric mean of the two basis slabs.
    float m_relativeRoughness = 0.5f;
    // Transmittance T: per-channel tint of the whole transmission,
    // T [ (1 - w)(1 - E)(1 - E) c_r/pi + w tau_dm ]. Clamped to [0,1] per channel in the shader.
    Vec3  m_transmittance       = {1.0f, 1.0f, 1.0f};
    // Transmission directionality w in [0,1] (clamped in the shader): blends the diffuse
    // transmission (weight 1 - w, direct and ambient) and the dual-microfacet lobe (weight w).
    float m_transDirectionality = 0.5f;

    bool m_hasAlbedoTexture    = false;
    bool m_hasNormalTexture    = false;
    bool m_hasRoughnessTexture = false;
    bool m_hasAOTexture        = false;

    // Channel to sample for maps that may come from a packed atlas (ORM).
    // 0=R 1=G 2=B 3=A. Default R keeps single-channel/grayscale maps working.
    int m_roughnessChannel = 0;
    int m_occlusionChannel = 0;

    enum Textures
    {
        ALBEDO    = 0,
        NORMAL    = 1,
        ROUGHNESS = 2,
        AO        = 3,
    };

    std::unordered_map<int, ITexture*> m_textures{{ALBEDO, nullptr}, {NORMAL, nullptr}, {ROUGHNESS, nullptr}, {AO, nullptr}};
    std::unordered_map<int, bool>      m_textureBindingState;

    virtual Graphics::MaterialUniforms                get_uniforms() const;
    virtual inline std::unordered_map<int, ITexture*> get_textures() const {
        return m_textures;
    }
    virtual std::unordered_map<int, bool> get_texture_binding_state() const {
        return m_textureBindingState;
    }
    virtual void set_texture_binding_state(int id, bool state) {
        m_textureBindingState[id] = state;
    }

  public:
    LeafV2Material(Vec4 albedo = Vec4(0.5f, 0.5f, 0.5f, 1.0f))
        : IMaterial(LEAF_V2_TYPE)
        , m_albedo(albedo) {
    }

    inline Vec2 get_tile() const {
        return m_tileUV;
    }
    inline void set_tile(Vec2 tile) {
        m_tileUV  = tile;
        m_isDirty = true;
    }

    inline Vec3 get_albedo() const {
        return Vec3(m_albedo);
    }
    inline void set_albedo(Vec3 c) {
        m_albedo  = Vec4(c, m_albedo.w);
        m_isDirty = true;
    }
    inline float get_albedo_weight() const {
        return m_albedoWeight;
    }
    inline void set_albedo_weight(float w) {
        m_albedoWeight = w;
        m_isDirty      = true;
    }

    inline float get_opacity() const {
        return m_albedo.a;
    }
    inline void set_opacity(float op) {
        m_albedo.a = op;
        m_isDirty  = true;
    }
    inline float get_opacity_weight() const {
        return m_opacityWeight;
    }
    inline void set_opacity_weight(float w) {
        m_opacityWeight = w;
        m_isDirty       = true;
    }

    inline float get_roughness() const {
        return m_roughness;
    }
    inline void set_roughness(float r) {
        m_roughness = r;
        m_isDirty   = true;
    }
    inline float get_roughness_weight() const {
        return m_roughnessWeight;
    }
    inline void set_roughness_weight(float w) {
        m_roughnessWeight = w;
        m_isDirty         = true;
    }

    inline float get_occlusion() const {
        return m_occlusion;
    }
    inline void set_occlusion(float o) {
        m_occlusion = o;
        m_isDirty   = true;
    }
    inline float get_occlusion_weight() const {
        return m_occlusionWeight;
    }
    inline void set_occlusion_weight(float w) {
        m_occlusionWeight = w;
        m_isDirty         = true;
    }

    inline float get_trans_roughness() const {
        return m_transRoughness;
    }
    inline void set_trans_roughness(float r) {
        m_transRoughness = r;
        m_isDirty        = true;
    }

    inline float get_relative_roughness() const {
        return m_relativeRoughness;
    }
    inline void set_relative_roughness(float a) {
        m_relativeRoughness = a;
        m_isDirty           = true;
    }

    inline float get_ior() const {
        return m_ior;
    }
    inline void set_ior(float ior) {
        m_ior     = ior;
        m_isDirty = true;
    }

    inline Vec3 get_transmittance() const {
        return m_transmittance;
    }
    inline void set_transmittance(Vec3 t) {
        m_transmittance = t;
        m_isDirty   = true;
    }

    inline float get_transmission_directionality() const {
        return m_transDirectionality;
    }
    inline void set_transmission_directionality(float w) {
        m_transDirectionality = w;
        m_isDirty    = true;
    }

    inline ITexture* get_albedo_texture() {
        return m_textures[ALBEDO];
    }
    inline void set_albedo_texture(ITexture* t) {
        m_hasAlbedoTexture            = t ? true : false;
        m_textureBindingState[ALBEDO] = false;
        m_textures[ALBEDO]            = t;
        m_isDirty                     = true;
    }

    inline ITexture* get_normal_texture() {
        return m_textures[NORMAL];
    }
    inline void set_normal_texture(ITexture* t) {
        m_hasNormalTexture            = t ? true : false;
        m_textureBindingState[NORMAL] = false;
        m_textures[NORMAL]            = t;
        m_isDirty                     = true;
    }

    // Roughness map (perceptual).
    inline ITexture* get_roughness_texture() {
        return m_textures[ROUGHNESS];
    }
    inline void set_roughness_texture(ITexture* t) {
        m_hasRoughnessTexture            = t ? true : false;
        m_textureBindingState[ROUGHNESS] = false;
        m_textures[ROUGHNESS]            = t;
        m_isDirty                        = true;
    }

    inline ITexture* get_occlusion_texture() {
        return m_textures[AO];
    }
    inline void set_occlusion_texture(ITexture* t) {
        m_hasAOTexture            = t ? true : false;
        m_textureBindingState[AO] = false;
        m_textures[AO]            = t;
        m_isDirty                 = true;
    }

    // Packed-atlas channel selection (0=R 1=G 2=B 3=A). Set alongside the texture
    // when the map is one channel of a shared image (e.g. ORM: AO=R, rough=G).
    inline void set_roughness_channel(int c) {
        m_roughnessChannel = c;
        m_isDirty          = true;
    }
    inline void set_occlusion_channel(int c) {
        m_occlusionChannel = c;
        m_isDirty          = true;
    }
};

} // namespace Core
VULKAN_ENGINE_NAMESPACE_END
#endif
