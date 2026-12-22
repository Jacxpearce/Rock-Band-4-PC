// RB4Recomp's own: the forward lighting behind CalcTiledFwdLightingOpaque and CalcTiledFwdLightingTransparent
// (TiledFwdLightingUtl.hlsl), as the PS4 programs do it: read from default_alpha's Standard program (transparent)
// and gem's FwdLitOpaque program (opaque), instruction by instruction; the skin and hair models from skin_config's
// and hair_config's FwdLitOpaque programs. A material has one model: the one whose lookup textures it declares.
//
// Included before each pixel program's function (compile_materials.py's prepare() and RB4.exe), where the material
// has declared the lighting resources (gLightIdRanges, gPointLights, gFunctionTable...): a function in a header
// above those declarations could not read them, and a buffer passed to a function needs variable pointers.
#ifndef RB4_TILED_FWD_LIGHTING_IMPL_HLSL
#define RB4_TILED_FWD_LIGHTING_IMPL_HLSL
#if (HX_PROGRAM_TYPE == HX_PROGRAM_TYPE_PIXEL) && defined(HX_USE_BUFFER_gLightIdRanges)

// A light's or probe's index: 16 bits each, two to an element of gLightIds.
uint Rb4LightId(uint i)
{
   return (gLightIds[i >> 1].data >> ((i & 1u) * 16u)) & 0xffffu;
}

// A cube map array's texel position as the PS4 program computes it (v_cubeid, v_cubesc, v_cubetc, v_cubema), in the
// 2D array the cube faces are drawn as (6 a cube: shadPS4's layout).
float3 Rb4CubeArrayCoord(float3 d, float index)
{
   float3 a = abs(d);
   float face, sc, tc, ma;
   if (a.z >= a.x && a.z >= a.y)
   {
      face = d.z < 0.0f ? 5.0f : 4.0f;
      sc = d.z < 0.0f ? -d.x : d.x;
      tc = -d.y;
      ma = d.z;
   }
   else if (a.y >= a.x)
   {
      face = d.y < 0.0f ? 3.0f : 2.0f;
      sc = d.x;
      tc = d.y < 0.0f ? -d.z : d.z;
      ma = d.y;
   }
   else
   {
      face = d.x < 0.0f ? 1.0f : 0.0f;
      sc = d.x < 0.0f ? d.z : -d.z;
      tc = -d.y;
      ma = d.x;
   }
   float r = 1.0f / abs(2.0f * ma);
   return float3(sc * r + 0.5f, tc * r + 0.5f, round(index) * 6.0f + face);
}

// One row of the function table (falloff curves), at u.
float Rb4FunctionTable(float row, float u)
{
   return SampleTextureArray1DLevel(gFunctionTable, gSeparateSampler_Clamp_Bilinear, trunc(row), u, 0.0f).x;
}

#if defined(HX_USE_TEXTURE_gSkinDiffusionTex)
#define RB4_SKIN 1
#elif defined(HX_USE_TEXTURE_gHairReflectanceTex0)
#define RB4_HAIR 1
#endif

// What every light's shading needs of the pixel.
struct Rb4Surface
{
   float3 pos;      // camera space
   float3 n;        // camera space, as the material made it (not normalized)
   float3 posDir;   // normalize(pos): from the eye
   float3 f0;
   float3 diffuse;  // color * (1 - metallicity) / pi
   float alpha;     // (1 - 0.94 * smoothness)^2
   float alpha2;
   float k;         // (2 - smoothness)^2 / 8
   float g1v;
   float3 reflectDir;
#if defined(RB4_SKIN)
   float3 redNormal;
   float3 greenNormal;
   float3 blueNormal;
   float scatterV;     // gSkinDiffusionTex's v, from the surface's curvature
#elif defined(RB4_HAIR)
   float3 across;      // normalize(cross(n, bitangent))
   float3 strand;      // along the hair
   float thetaR;       // the eye's angle out of the plane across the strand, and its angle around the strand
   float phiR;
   float smoothness;
   float3 absorption;
   float3 hairDiffuse;
   float tilt;
   float transmission;
#endif
};

// The standard model's specular and diffuse for one light direction (GGX, Schlick, Smith-Schlick visibility), times
// the light's wrapped N.L. energy: (alpha / alpha') for a sphere light, applied twice.
float3 Rb4StandardBrdf(Rb4Surface s, float3 l, float ndotlw, float energy, int illumType)
{
   float3 h = normalize(l - s.posDir);
   float ndoth = saturate(dot(s.n, h));
   float q = ndoth * (s.alpha2 - 1.0f) * ndoth + 1.0f;
   float d = (1.0f / (kPi * q * q)) * s.alpha2 * energy * energy;
   float fc = saturate(1.0f + dot(s.posDir, h));
   float fc2 = fc * fc;
   float3 f = (fc * fc2 * fc2) * (1.0f - s.f0) + s.f0;
   float g1l = ndotlw * (1.0f - s.k) + s.k;
   float3 specular = f * d * (illumType != 1 ? 1.0f : 0.0f);
   float3 diffuse = s.diffuse * (illumType != 2 ? 1.0f : 0.0f);
   return diffuse + (1.0f / (4.0f * (s.g1v * g1l))) * specular;
}

// A sphere light's representative point (the nearest point of the bulb to the reflected ray), its direction, its
// energy factor and the bulb's part of the roughness.
float3 Rb4SphereLightDir(Rb4Surface s, float3 lightPos, float bulbRadius, out float energy, out float3 toPoint,
                         out float bulb)
{
   float3 lc = lightPos - s.pos;
   float3 ctr = dot(lc, s.reflectDir) * s.reflectDir - lc;
   float ctrLen = sqrt(dot(ctr, ctr));
   float3 offset = 0.0f;
   if (ctrLen > 0.0f)
   {
      offset = ctr * rsqrt(dot(ctr, ctr)) * min(bulbRadius, ctrLen);
   }
   toPoint = (lightPos + offset) - s.pos;
   bulb = bulbRadius * (1.0f / (max(1e-4f, sqrt(dot(lc, lc))) * 2.0f));
   float alphaP = saturate(bulb + s.alpha);
   energy = (1.0f / alphaP) * s.alpha;
   return toPoint * rsqrt(dot(toPoint, toPoint));
}

#if defined(RB4_SKIN)
// Skin: the standard specular, and a diffuse looked up by the wrapped N.L of each channel's own normal (red's the
// softest) and the curvature.
float3 Rb4SkinLight(Rb4Surface s, float3 l, float2 wrap, float energy, int illumType)
{
   float ndotlw = saturate(wrap.x * dot(s.n, l) + wrap.y);
   float3 x = wrap.x * float3(dot(s.redNormal, l), dot(s.greenNormal, l), dot(s.blueNormal, l)) + wrap.y;
   float3 u = 0.5f * sign(x) * pow(abs(x), 0.4f) + 0.5f;
   float3 scatter;
   scatter.r = gSkinDiffusionTex.SampleLevel(gSkinDiffusionSampler, float2(u.r, s.scatterV), 0.0f).r;
   scatter.g = gSkinDiffusionTex.SampleLevel(gSkinDiffusionSampler, float2(u.g, s.scatterV), 0.0f).g;
   scatter.b = gSkinDiffusionTex.SampleLevel(gSkinDiffusionSampler, float2(u.b, s.scatterV), 0.0f).b;
   float3 diffuse = s.diffuse * saturate(1.0f + x.r) * scatter * (illumType != 2 ? 1.0f : 0.0f);
   return illumType != 1 ? diffuse + Rb4StandardBrdf(s, l, ndotlw, energy, 2) * ndotlw : diffuse;
}
#elif defined(RB4_HAIR)
// One reflection lobe along the strand: the standard distribution of the half angle's cosine, for a sphere light.
float Rb4HairLobe(float halfAngle, float smoothness, float bulb)
{
   float roughness = 1.0f - 0.94f * saturate(smoothness);
   float alpha = roughness * roughness;
   float alpha2 = alpha * alpha;
   float c = cos(halfAngle);
   float q = c * c * (alpha2 - 1.0f) + 1.0f;
   float energy = (1.0f / saturate(bulb + alpha)) * alpha;
   return (1.0f / (kPi * q * q)) * alpha2 * energy * energy;
}

// Hair: Marschner's three paths through a strand of index 1.55. The surface reflection is computed; the two inner
// paths' amounts (gHairReflectanceTex0) and refracted angles (gHairReflectanceTex1) are looked up.
float3 Rb4HairLight(Rb4Surface s, float3 l, float2 wrap, float bulb, int illumType)
{
   float sinI = clamp(dot(s.strand, l), -1.0f, 1.0f);
   float3 lp = normalize(l - s.strand * sinI);
   float phiI = sign(dot(s.n, lp)) * acos(clamp(dot(s.across, lp), -1.0f, 1.0f));
   float thetaI = kPi * 0.5f - acos(sinI);
   float phi = kTwoPi * frac((s.phiR - phiI) / kTwoPi + 0.5f) - kPi;
   float thetaSum = thetaI + s.thetaR;
   float thetaDiff = s.thetaR - thetaI;
   float thetaD = 0.5f * thetaDiff;
   float cosD = cos(thetaD);
   float sinD = sin(thetaD);
   const float kIor2 = 1.55f * 1.55f;
   float x = max(1e-4f, cosD) * rsqrt(kIor2 - sinD * sinD);  // 1 over the index across the strand
   float c = asin(x);
   float a1 = 3.0f / kPi * c;
   float a3 = 4.0f / (kPi * kPi * kPi) * c;
   float gammaI = -0.5f * phi;
   float cosGammaI = cos(gammaI);
   float cosGammaT = cos(a1 * gammaI - a3 * gammaI * gammaI * gammaI);
   float cosThetaT = cos(a1 * thetaD - a3 * thetaD * thetaD * thetaD);

   float rs = (cosGammaI - cosGammaT / x) / max(1e-4f, cosGammaI + cosGammaT / x);
   float rp = (cosGammaT - kIor2 * x * cosGammaI) / max(1e-4f, cosGammaT + kIor2 * x * cosGammaI);
   float fresnel = 0.5f * (saturate(rs * rs) + saturate(rp * rp));

   float2 uv = float2(thetaDiff / kTwoPi + 0.5f, phi / kTwoPi + 0.5f);
   float4 amounts = gHairReflectanceTex0.SampleLevel(gHairReflectanceSampler0, uv, 0.0f);
   float4 angles = gHairReflectanceTex1.SampleLevel(gHairReflectanceSampler1, uv, 0.0f) * (kPi * 0.5f);
   float3 absorption = s.absorption / max(1e-4f, cosThetaT);
   float4 path = 1.0f + cos(angles);

   float surface = 0.25f * cosGammaI * fresnel * Rb4HairLobe(0.5f * thetaSum + s.tilt, s.smoothness, bulb);
   float3 through = exp(-8.0f * absorption * path.w) * amounts.w * s.transmission *
                    Rb4HairLobe(0.5f * thetaSum - s.tilt, s.smoothness + 0.15f, bulb);
   float3 inner = (exp(-4.0f * absorption * path.x) * amounts.x + exp(-4.0f * absorption * path.y) * amounts.y +
                   exp(-4.0f * absorption * path.z) * amounts.z) *
                  Rb4HairLobe(0.5f * thetaSum - 1.5f * s.tilt, s.smoothness - 0.15f, bulb);
   float3 specular = (surface + through + inner) / max(1e-4f, cosD * cosD);
   float shade = saturate(0.5f * (wrap.x * dot(s.n, l) + wrap.y) + 0.5f) * cos(thetaI);
   return (s.hairDiffuse * (illumType != 2 ? 1.0f : 0.0f) + specular * (illumType != 1 ? 1.0f : 0.0f)) * shade;
}
#endif

float Rb4ClipPlane(CSPlane p, float3 pos)
{
   return (p.d + pos.x * p.a + pos.y * p.b + pos.z * p.c) >= 0.0f ? 1.0f : 0.0f;
}

float3 Rb4Cookie2D(int cookieIndex, float2 uv)
{
   float layer = float((uint)cookieIndex & 0x7ffu);
   if (((uint)cookieIndex >> 11) != 0u)
   {
      return gLightCookies2DRendered.SampleLevel(gLightCookies2DRenderedSampler, float3(uv, layer), 0.0f).rgb;
   }
   return gLightCookies2D.SampleLevel(gLightCookies2DSampler, float3(uv, layer), 0.0f).rgb;
}

#define RB4_FWD_OPAQUE 0
#define RB4_FWD_NAME Rb4TiledFwdLightingTransparent
#include "TiledFwdLightingBody.hlsl"
#undef RB4_FWD_OPAQUE
#undef RB4_FWD_NAME
#if defined(HX_USE_TEXTURE_gShadowMaps) && defined(HX_USE_TEXTURE_gAmbientOcclusion)
#define RB4_FWD_OPAQUE 1
#define RB4_FWD_NAME Rb4TiledFwdLightingOpaque
#include "TiledFwdLightingBody.hlsl"
#undef RB4_FWD_OPAQUE
#undef RB4_FWD_NAME
#endif

#endif
#endif
