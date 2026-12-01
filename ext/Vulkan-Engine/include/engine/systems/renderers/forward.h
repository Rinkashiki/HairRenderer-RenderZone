#ifndef FORWARD_H
#define FORWARD_H

#include <engine/core/passes/bloom_pass.h>
#include <engine/core/passes/dof_pass.h>
#include <engine/core/passes/forward_pass.h>
#include <engine/core/passes/hair_scattering_pass.h>
#include <engine/core/passes/hair_voxelization_pass.h>
#include <engine/core/passes/outline_pass.h>
#include <engine/core/passes/postprocess_pass.h>
#include <engine/core/passes/ssao_pass.h>
#include <engine/core/passes/sss_pass.h>
#include <engine/core/passes/variance_shadow_pass.h>

#include <engine/systems/renderers/renderer.h>

VULKAN_ENGINE_NAMESPACE_BEGIN

namespace Systems {

/*
Renders a given scene data to a given window using forward rendering. Fully parametrizable.
*/
class ForwardRenderer : public BaseRenderer
{

    enum RendererPasses
    {
        SHADOW_PASS            = 0,
        HAIR_SCATTER_PASS      = 1,
        HAIR_VOXELIZATION_PASS = 2,
        FORWARD_PASS           = 3,
        SSAO_PASS              = 4,
        SSS_PASS               = 5,
        BLOOM_PASS             = 6,
        DOF_PASS               = 7,
        TONEMAPPIN_PASS        = 8,
        OUTLINE_MASK_PASS      = 9,  // selected object -> mask (needs FORWARD depth)
        OUTLINE_PASS           = 10, // tonemapped image + selection outline
        FXAA_PASS              = 11,
    };

    ShadowResolution m_shadowQuality      = ShadowResolution::MEDIUM;
    bool             m_updateShadows      = false;
    std::string      m_pendingScatterLut;  // deferred until renderer is initialized
    Vec3             m_pendingScatterDistance{0.0f}; // deferred SSS scatter distance
    bool             m_hasPendingScatterDistance = false;
    float            m_pendingMaxScatter = 0.0f;     // deferred SSS max scatter
    bool             m_hasPendingMaxScatter = false;

    // Deferred DoF config — scene JSON is parsed before passes exist, so the
    // requested settings are stashed and flushed in on_before_render().
    struct PendingDoF {
        bool  set = false;
        bool  enabled;
        float focusDistance;
        float focusRange;
        float nearBlurScale;
        float farBlurScale;
        float maxCoC;
    } m_pendingDoF;

  public:
    ForwardRenderer(Core::IWindow* window)
        : BaseRenderer(window) {
    }
    ForwardRenderer(Core::IWindow* window, ShadowResolution shadowQuality = ShadowResolution::MEDIUM, RendererSettings settings = {})
        : BaseRenderer(window, settings)
        , m_shadowQuality(shadowQuality) {
    }

    inline ShadowResolution get_shadow_quality() const {
        return m_shadowQuality;
    }
    inline void set_shadow_quality(ShadowResolution quality) {
        m_shadowQuality = quality;
        if (m_initialized)
            m_updateShadows = true;
    }
    inline float get_bloom_strength() const {
        if (m_passes[BLOOM_PASS])
        {
            return static_cast<Core::BloomPass*>(m_passes[BLOOM_PASS])->get_bloom_strength();
        }
        return 0.0f;
    }
    inline void set_bloom_strength(float st) {
        if (m_passes[BLOOM_PASS])
        {
            static_cast<Core::BloomPass*>(m_passes[BLOOM_PASS])->set_bloom_strength(st);
        }
    }

    // SSAO parameters
    inline float get_ssao_radius() const {
        if (m_passes[SSAO_PASS]) return static_cast<Core::SSAOPass*>(m_passes[SSAO_PASS])->get_radius();
        return 0.5f;
    }
    inline void set_ssao_radius(float r) {
        if (m_passes[SSAO_PASS]) static_cast<Core::SSAOPass*>(m_passes[SSAO_PASS])->set_radius(r);
    }
    inline float get_ssao_bias() const {
        if (m_passes[SSAO_PASS]) return static_cast<Core::SSAOPass*>(m_passes[SSAO_PASS])->get_bias();
        return 0.025f;
    }
    inline void set_ssao_bias(float b) {
        if (m_passes[SSAO_PASS]) static_cast<Core::SSAOPass*>(m_passes[SSAO_PASS])->set_bias(b);
    }
    inline int get_ssao_kernel_size() const {
        if (m_passes[SSAO_PASS]) return static_cast<Core::SSAOPass*>(m_passes[SSAO_PASS])->get_kernel_size();
        return 64;
    }
    inline void set_ssao_kernel_size(int k) {
        if (m_passes[SSAO_PASS]) static_cast<Core::SSAOPass*>(m_passes[SSAO_PASS])->set_kernel_size(k);
    }

    // SSS parameters
    // Scale of the SSS scatter distance (view-space / world units): the leaf
    // ssss.glsl blurs with d = scatter distance colour * max scatter.
    inline float get_sss_max_scatter() const {
        if (m_hasPendingMaxScatter) return m_pendingMaxScatter;
        if (m_passes.size() > SSS_PASS && m_passes[SSS_PASS])
            return static_cast<Core::SSSPass*>(m_passes[SSS_PASS])->get_max_scatter();
        return 0.0f;
    }
    inline void set_sss_max_scatter(float s) {
        if (!m_initialized || m_passes.size() <= SSS_PASS || !m_passes[SSS_PASS]) {
            m_pendingMaxScatter    = s; // defer until passes are created
            m_hasPendingMaxScatter = true;
            return;
        }
        static_cast<Core::SSSPass*>(m_passes[SSS_PASS])->set_max_scatter(s);
    }
    // Global per-channel Burley scatter distance colour (the ratio between
    // channels, scaled by max scatter) that the leaf ssss.glsl blurs with.
    inline Vec3 get_sss_scatter_distance() const {
        if (m_hasPendingScatterDistance) return m_pendingScatterDistance;
        if (m_passes.size() > SSS_PASS && m_passes[SSS_PASS])
            return static_cast<Core::SSSPass*>(m_passes[SSS_PASS])->get_scatter_distance();
        return Vec3(0.0f);
    }
    inline void set_sss_scatter_distance(Vec3 d) {
        if (!m_initialized || m_passes.size() <= SSS_PASS || !m_passes[SSS_PASS]) {
            m_pendingScatterDistance    = d; // defer until passes are created
            m_hasPendingScatterDistance = true;
            return;
        }
        static_cast<Core::SSSPass*>(m_passes[SSS_PASS])->set_scatter_distance(d);
    }
    inline void load_sss_scatter_lut(const std::string& path) {
        if (!m_initialized || m_passes.size() <= SSS_PASS) {
            m_pendingScatterLut = path; // defer until passes are created
            return;
        }
        if (m_passes[SSS_PASS]) {
            auto* sss = static_cast<Core::SSSPass*>(m_passes[SSS_PASS]);
            sss->load_scatter_lut(path);
            // Forward pass samples the same LUT to derive per-channel detail-normal
            // blur biases (d'Eon hybrid normals). Keep both pipelines in sync.
            if (m_passes[FORWARD_PASS]) {
                if (auto* tex = sss->get_scatter_lut_texture()) {
                    static_cast<Core::ForwardPass*>(m_passes[FORWARD_PASS])
                        ->set_scatter_lut_descriptor(*Core::get_image(tex));
                }
            }
        }
    }
    inline float get_sss_extinction_coeff() const {
        if (m_passes[SSS_PASS]) return static_cast<Core::SSSPass*>(m_passes[SSS_PASS])->get_extinction_coeff();
        return 1.0f;
    }
    inline void set_sss_extinction_coeff(float e) {
        if (m_passes[SSS_PASS]) static_cast<Core::SSSPass*>(m_passes[SSS_PASS])->set_extinction_coeff(e);
    }

    // Selection outline (drawn around every Object3D with is_selected() — see OutlineMaskPass)
    inline Core::OutlineCompositePass* outline_pass() const {
        return m_passes.size() > OUTLINE_PASS ? static_cast<Core::OutlineCompositePass*>(m_passes[OUTLINE_PASS]) : nullptr;
    }
    inline bool get_outline_enabled() const {
        auto* p = outline_pass();
        return p ? p->is_outline_enabled() : false;
    }
    inline void set_outline_enabled(bool e) {
        if (auto* p = outline_pass()) p->set_outline_enabled(e);
    }
    inline Vec4 get_outline_color() const {
        auto* p = outline_pass();
        return p ? p->get_outline_color() : Vec4(0.0f);
    }
    inline void set_outline_color(Vec4 c) {
        if (auto* p = outline_pass()) p->set_outline_color(c);
    }
    inline float get_outline_width() const {
        auto* p = outline_pass();
        return p ? p->get_outline_width() : 0.0f;
    }
    inline void set_outline_width(float w) {
        if (auto* p = outline_pass()) p->set_outline_width(w);
    }
    inline float get_outline_hidden_alpha() const {
        auto* p = outline_pass();
        return p ? p->get_hidden_alpha() : 0.0f;
    }
    inline void set_outline_hidden_alpha(float a) {
        if (auto* p = outline_pass()) p->set_hidden_alpha(a);
    }

    // Depth of Field parameters
    inline bool get_dof_active() const {
        if (m_passes[DOF_PASS]) return static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->is_dof_enabled();
        return false;
    }
    inline void set_dof_active(bool v) {
        if (m_passes[DOF_PASS]) m_passes[DOF_PASS]->set_active(v);
    }
    inline float get_dof_focus_distance() const {
        if (m_passes[DOF_PASS]) return static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->get_focus_distance();
        return 3.0f;
    }
    inline void set_dof_focus_distance(float d) {
        if (m_passes[DOF_PASS]) static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->set_focus_distance(d);
    }
    inline float get_dof_focus_range() const {
        if (m_passes[DOF_PASS]) return static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->get_focus_range();
        return 0.5f;
    }
    inline void set_dof_focus_range(float r) {
        if (m_passes[DOF_PASS]) static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->set_focus_range(r);
    }
    inline float get_dof_near_blur_scale() const {
        if (m_passes[DOF_PASS]) return static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->get_near_blur_scale();
        return 6.0f;
    }
    inline void set_dof_near_blur_scale(float s) {
        if (m_passes[DOF_PASS]) static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->set_near_blur_scale(s);
    }
    inline float get_dof_far_blur_scale() const {
        if (m_passes[DOF_PASS]) return static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->get_far_blur_scale();
        return 6.0f;
    }
    inline void set_dof_far_blur_scale(float s) {
        if (m_passes[DOF_PASS]) static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->set_far_blur_scale(s);
    }
    inline float get_dof_max_coc() const {
        if (m_passes[DOF_PASS]) return static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->get_max_coc();
        return 16.0f;
    }
    inline void set_dof_max_coc(float c) {
        if (m_passes[DOF_PASS]) static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS])->set_max_coc(c);
    }
    // One-shot configuration (used by the scene loader). Applies immediately if the
    // passes already exist, otherwise defers until the renderer is initialized.
    inline void configure_dof(bool enabled, float focusDistance, float focusRange, float nearBlurScale, float farBlurScale, float maxCoC) {
        if (m_passes.size() > DOF_PASS && m_passes[DOF_PASS]) {
            auto* dof = static_cast<Core::DepthOfFieldPass*>(m_passes[DOF_PASS]);
            dof->set_focus_distance(focusDistance);
            dof->set_focus_range(focusRange);
            dof->set_near_blur_scale(nearBlurScale);
            dof->set_far_blur_scale(farBlurScale);
            dof->set_max_coc(maxCoC);
            dof->set_active(enabled);
        } else {
            m_pendingDoF = {true, enabled, focusDistance, focusRange, nearBlurScale, farBlurScale, maxCoC};
        }
    }

    // Pass enable/disable
    inline bool get_ssao_active() const {
        if (m_passes[SSAO_PASS]) return m_passes[SSAO_PASS]->is_active();
        return false;
    }
    inline void set_ssao_active(bool v) {
        if (m_passes[SSAO_PASS]) m_passes[SSAO_PASS]->set_active(v);
    }
    inline bool get_sss_active() const {
        if (m_passes[SSS_PASS]) return static_cast<Core::SSSPass*>(m_passes[SSS_PASS])->is_sss_enabled();
        return false;
    }
    inline void set_sss_active(bool v) {
        if (m_passes[SSS_PASS]) m_passes[SSS_PASS]->set_active(v);
    }

  protected:
    virtual void on_before_render(Core::Scene* const scene);

    virtual void on_after_render(RenderResult& renderResult, Core::Scene* const scene);

    virtual void create_passes();
};
} // namespace Systems
VULKAN_ENGINE_NAMESPACE_END

#endif