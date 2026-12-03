// =============================================================================
// Leaf BSDF v2 ("Real-Time Leaf BSDF: Model Specification", 2026-11-30)
//
// Per-face leaf BSDF fitted by differentiable rendering. Leaves are thin but
// closed geometry: each face is shaded with its own parameter set (one
// LeafV2Material per face). At the shaded face:
//
//   n.l > 0  reflection    f_r = (1 - E(mu_v)) c_r/pi + f_s
//   n.l < 0  transmission  f_t = T * [ (1 - w)(1 - E(mu_l))(1 - E(mu_v)) c_r/pi + w tau_dm ]
//            T (transmittance, RGB, clamped to [0,1] per channel) tints both the diffuse
//            transmission and the dual-microfacet lobe; w (transmission directionality,
//            clamped to [0,1]) blends between them: w = 0 all diffuse, w = 1 all lobe
//            (a thin leaf scatters and absorbs less, so it has less diffuse transmission).
//            tau_dm is unnormalized.
//
//   f_s    = D(h; a_r) V(mu_l, mu_v; a_r) F(F0, v.h)       (GGX Cook-Torrance)
//   E(mu)  = F0 A(mu, a_r) + B(mu, a_r)                    (leaf_albedo_lut.glsl)
//   tau_dm = tau_t^a2 tau_b^(1-a2)                         (dual microfacet, a2 = relative roughness)
//
// GGX D and Frostbite's height-correlated Smith visibility V = G2 / (4 mu_l mu_v) are
// shared between f_s and tau_dm. Fresnel: f_s (and E) use Schlick with
// F0 = ((eta - 1)/(eta + 1))^2; tau_dm uses the exact dielectric Fresnel equations,
// F = (Rs + Rp)/2 (tsv2_fresnelDielectric). a_r / a_t here are GGX alpha; the material exposes
// perceptual roughness (like the rest of the engine) and leaf_v2.glsl squares it.
//
// tau_dm follows Dai et al. 2009, "The Dual-microfacet Model for Capturing Thin
// Transparent Slabs", Eqs. 4-11, as used by Roth et al. (TGRS, Eqs. 9-28). The slab
// blend alpha_2 is the material's relative roughness (0.5 = geometric mean). Conventions are Dai's: z+ is the
// normal of the light-side face (z+ = -n), i = l points to the light, o = v points
// to the viewer on the opposite side. Roth prints omega_o with +z, which taken
// literally makes his Eq. 26 point h_b into -z and zeroes tau_b; Dai's convention
// is used here. Dai's Fresnel transmittances are 1 - F with the exact Fresnel
// equations in Walter et al.'s form, at Dai's cosines (i.h_t, i'.z+, i'.h_b, i.z+)
// with eta for air -> slab and 1/eta for slab -> air. Roth's Beer attenuation is
// replaced by T and w.
// Note: Dai's tau_t / tau_b denominators are asymmetric, so tau_dm is not exactly
// reciprocal (measured 10% median, 35% max relative difference under l <-> v).
//
// All vectors in the same space (view space in leaf_v2.glsl); `normal` faces the
// viewer. Requires fresnel.glsl (fresnelSchlick) and leaf_albedo_lut.glsl to be
// included first. Symbols are prefixed (tsv2_ / V2) so this file never clashes
// with thin_surface_BSDF.glsl or schlick_smith_BRDF.glsl.
// =============================================================================

#ifndef PI
#define PI              3.1415926535897932384626433832795
#endif

const float TSV2_MIN_ALPHA = 1e-3;   // GGX D is 0/0 at alpha = 0
const float TSV2_MIN_COS   = 1e-4;

// Per-fragment surface description of ONE leaf face, filled in by leaf_v2.glsl.
struct                  ThinSurfaceBSDFv2{
    vec3                albedo;         // c_r: diffuse reflectance colour (linear)
    float               opacity;        // Alpha, used by the caller for alpha test / blending
    vec3                normal;         // Shading normal of this face, unit length, facing the viewer
    float               alphaR;         // Reflection roughness (GGX alpha), f_s and both (1 - E)
    float               alphaT;         // Transmission roughness (GGX alpha), tau_dm
    float               relativeRoughness; // alpha_2 in [0,1]: weight of the rough-top slab in tau_dm
    float               eta;            // Slab index of refraction (relative to air)
    float               F0;             // ((eta - 1)/(eta + 1))^2
    vec3                transmittance;  // T: tint of the whole transmission, [0,1] per channel
    float               transDirectionality; // w in [0,1]: weight of the dual-microfacet lobe
    float               ao;             // Ambient occlusion, applied by the caller to ambient light
};

// ---------------------------------------------------------------------------
// Shared microfacet terms
// ---------------------------------------------------------------------------

// GGX normal distribution. NoH = cosine between the microfacet normal and the
// macro normal it is measured against; X+ zeroes back-facing microfacets.
float tsv2_D(float NoH, float alpha) {
    if (NoH <= 0.0) return 0.0;
    float a2 = alpha * alpha;
    float d  = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

// Frostbite V_SmithGGXCorrelated (Lagarde & de Rousiers 2014, listing 2):
// height-correlated Smith G2 divided by (4 mu_l mu_v). alpha = GGX alpha.
float tsv2_V(float muL, float muV, float alpha) {
    float a2      = alpha * alpha;
    float lambdaV = muL * sqrt((-muV * a2 + muV) * muV + a2);
    float lambdaL = muV * sqrt((-muL * a2 + muL) * muL + a2);
    return 0.5 / (lambdaV + lambdaL);
}

// Schlick Fresnel reflectance (fresnel.glsl), scalar F0. Used by the reflection lobe
// (and therefore by E); the transmission lobe uses tsv2_fresnelDielectric.
float tsv2_F(float cosTheta, float F0) {
    return fresnelSchlick(cosTheta, vec3(F0)).x;
}

// Exact unpolarized dielectric Fresnel reflectance, F = (Rs + Rp) / 2, in the form
// Dai et al. 2009 take from Walter et al. 2007 (Eq. 22; Roth et al. Eqs. 21-23):
//   F = 1/2 (g - c)^2/(g + c)^2 * (1 + (c(g + c) - 1)^2 / (c(g - c) + 1)^2),
//   g = sqrt(etaRatio^2 - 1 + c^2)
//   c        : |cosine| between the incident direction and the interface normal,
//              measured on the incident side
//   etaRatio : n_transmitted / n_incident (eta for air -> slab, 1/eta for slab -> air)
// g^2 < 0 is total internal reflection (F = 1).
float tsv2_fresnelDielectric(float c, float etaRatio) {
    c = abs(c);
    float g2 = etaRatio * etaRatio - 1.0 + c * c;
    if (g2 < 0.0) return 1.0;
    float g  = sqrt(g2);
    float a  = (g - c) / (g + c);
    float b  = (c * (g + c) - 1.0) / (c * (g - c) + 1.0);
    return 0.5 * a * a * (1.0 + b * b);
}

// ---------------------------------------------------------------------------
// Directional albedo of the reflection lobe: E(mu) = F0 A + B
// ---------------------------------------------------------------------------

// Bilinear lookup of (A, B) in LEAF_ALBEDO_LUT (grid points at i/(SIZE-1)).
vec2 leafAlbedoAB(float mu, float alpha) {
    const int   SIZE  = LEAF_ALBEDO_LUT_SIZE;
    const float SCALE = float(LEAF_ALBEDO_LUT_SIZE - 1);
    vec2  p  = clamp(vec2(mu, alpha), 0.0, 1.0) * SCALE;
    ivec2 i0 = min(ivec2(p), ivec2(SIZE - 2));
    vec2  f  = p - vec2(i0);
    int   b  = i0.y * SIZE + i0.x;
    vec2  r0 = mix(LEAF_ALBEDO_LUT[b],        LEAF_ALBEDO_LUT[b + 1],        f.x);
    vec2  r1 = mix(LEAF_ALBEDO_LUT[b + SIZE], LEAF_ALBEDO_LUT[b + SIZE + 1], f.x);
    return mix(r0, r1, f.y);
}

float tsv2_E(float mu, float alpha, float F0) {
    vec2 ab = leafAlbedoAB(mu, alpha);
    return F0 * ab.x + ab.y;
}

// ---------------------------------------------------------------------------
// Dual-microfacet transmission lobe (Dai et al. 2009)
// ---------------------------------------------------------------------------
//   l   : unit direction to the light (behind the face: n.l < 0)
//   v   : unit direction to the viewer (n.v > 0)
//   n   : normal of the shaded (viewer-side) face; z+ = -n is the light-side face
// Returns tau_dm (a BTDF value, 1/sr), without the cosine factor.
//   blend : relative roughness alpha_2 in [0,1] (Dai's alpha, Eq. 11): weight of tau_t, the
//           slab whose light-side (entry) face is rough. 1 = only tau_t, 0 = only tau_b,
//           0.5 = geometric mean.
float tsv2_dualMicrofacet(vec3 l, vec3 v, vec3 n, float muL, float muV, float alpha, float eta, float blend) {
    vec3  zp   = -n;
    float eta2 = eta * eta;
    vec3  vt   = v - dot(v, n) * n;     // tangential parts
    vec3  lt   = l - dot(l, n) * n;

    // Masking uses the external directions (Dai's G(i, o, h)). G2 / (mu_l mu_v) = 4 V.
    float vis4 = 4.0 * tsv2_V(muL, muV, alpha);

    // tau_t: rough light-side face, smooth viewer-side face (Dai Eqs. 4-6)
    // o_m = eta o' : the viewer direction refracted into the slab through the smooth face
    vec3  om    = vt + sqrt(max(eta2 - dot(vt, vt), 0.0)) * n;
    vec3  ht    = -normalize(l + om);                       // Eq. 4
    float lht   = dot(l, ht);
    float omht  = dot(om, ht);
    float sumT  = lht + omht;
    float jacT  = abs(dot(v, om)) * abs(omht) / max(eta2 * sumT * sumT, 1e-8);   // Eq. 5
    float opn   = abs(dot(om, n)) / eta;                     // |i'.z+|, i' = -o' (Eq. 15)
    float tauT  = jacT * abs(lht)
                * (1.0 - tsv2_fresnelDielectric(lht, eta))       // F(i.h_t):  rough entry, air -> slab
                * (1.0 - tsv2_fresnelDielectric(opn, 1.0 / eta)) // F(i'.z+):  smooth exit, slab -> air
                * tsv2_D(dot(ht, zp), alpha) * vis4;         // Eq. 6

    // tau_b: smooth light-side face, rough viewer-side face (Dai Eqs. 7-10)
    // i_m = eta i' : the light direction refracted into the slab through the smooth face
    vec3  im    = lt - sqrt(max(eta2 - dot(lt, lt), 0.0)) * n;              // Eq. 8
    vec3  hb    = normalize(im + v);                         // Eq. 7
    float imhb  = dot(im, hb);
    float vhb   = dot(v, hb);
    float sumB  = imhb + vhb;
    float jacB  = abs(vhb) / max(sumB * sumB, 1e-8);         // Eq. 9
    float iphb  = abs(imhb) / eta;                           // |i'.h_b|
    float ipn   = max(abs(dot(im, n)) / eta, TSV2_MIN_COS);  // |i'.z+|
    float tauB  = jacB * iphb
                * (1.0 - tsv2_fresnelDielectric(iphb, 1.0 / eta)) // F(i'.h_b): rough exit,   slab -> air
                * (1.0 - tsv2_fresnelDielectric(muL, eta))        // F(i.z+):   smooth entry, air -> slab
                * tsv2_D(dot(hb, zp), alpha) * vis4 * muL / ipn;              // Eq. 10

    // Eq. 11: ln tau = a ln tau_t + (1 - a) ln tau_b. Endpoints handled explicitly
    // (pow(0, 0) is undefined in GLSL); a zero slab otherwise zeroes the blend.
    float a = clamp(blend, 0.0, 1.0);
    if (a <= 0.0) return max(tauB, 0.0);
    if (a >= 1.0) return max(tauT, 0.0);
    if (tauT <= 0.0 || tauB <= 0.0) return 0.0;
    return exp(a * log(tauT) + (1.0 - a) * log(tauB));
}

// ---------------------------------------------------------------------------
// Full BSDF for one light
// ---------------------------------------------------------------------------
//   wi, wo     : unit directions to the light / to the viewer
//   radiance   : incoming radiance (color * intensity * attenuation * shadow)
//   diffuseIrr : accumulated irradiance of the REFLECTED diffuse term, without c_r/pi:
//                (albedo/PI) * diffuseIrr == the reflected diffuse in the result.
//   backIrr    : accumulated irradiance of the TRANSMITTED diffuse term, same convention.
//   Both feed the screen-space SSS pass (exact-reconstruction rule); f_s and tau_dm
//   are directional and stay out of them. The caller zeroes them before the light loop.
// Returns the outgoing radiance towards wo, cosine factor included.
vec3 evalThinSurfaceBSDFv2(
    vec3 wi,
    vec3 wo,
    vec3 radiance,
    ThinSurfaceBSDFv2 bsdf,
    inout vec3 diffuseIrr,
    inout vec3 backIrr)
    {
    vec3  n      = bsdf.normal;
    float NoL    = dot(n, wi);
    float muV    = max(dot(n, wo), TSV2_MIN_COS);
    float muL    = max(abs(NoL), TSV2_MIN_COS);
    float alphaR = max(bsdf.alphaR, TSV2_MIN_ALPHA);

    vec3  diffuse = bsdf.albedo / PI;
    float Ev      = tsv2_E(muV, alphaR, bsdf.F0);

    if (NoL >= 0.0) {
        // Reflection: (1 - E(mu_v)) c_r/pi + GGX Cook-Torrance
        vec3  h  = normalize(wi + wo);
        float fs = tsv2_D(dot(n, h), alphaR) * tsv2_V(muL, muV, alphaR)
                 * tsv2_F(max(dot(wo, h), 0.0), bsdf.F0);

        diffuseIrr += (1.0 - Ev) * radiance * NoL;
        return ((1.0 - Ev) * diffuse + vec3(fs)) * radiance * NoL;
    }

    // Transmission: T * [ (1 - w)(1 - E(mu_l))(1 - E(mu_v)) c_r/pi + w tau_dm ]
    // Both (1 - E) use this face's alpha_r / F0 (the entry one stands in for the
    // other face's, as in the spec).
    float El     = tsv2_E(muL, alphaR, bsdf.F0);
    float alphaT = max(bsdf.alphaT, TSV2_MIN_ALPHA);
    float tdm    = tsv2_dualMicrofacet(wi, wo, n, muL, muV, alphaT, bsdf.eta, bsdf.relativeRoughness);
    float kd     = (1.0 - El) * (1.0 - Ev);

    float w      = clamp(bsdf.transDirectionality, 0.0, 1.0);

    // Only the diffuse term goes to the SSS pass: (c_r/pi) * backIrr == the
    // transmitted diffuse in the result (exact-reconstruction rule).
    backIrr += bsdf.transmittance * (1.0 - w) * kd * radiance * muL;
    return bsdf.transmittance * ((1.0 - w) * kd * diffuse + vec3(w * tdm)) * radiance * muL;
}
