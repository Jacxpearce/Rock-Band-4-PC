// RB4Recomp's own: one of TiledFwdLightingImpl.hlsl's two lighting functions, RB4_FWD_NAME, opaque when
// RB4_FWD_OPAQUE (per-light shadow masks from gShadowMaps, ambient occlusion) or transparent. No include guard: the
// impl includes it twice.

float3 RB4_FWD_NAME(TiledFwdLightingParams p, MaterialParams m)
{
   float3 pos = p.camspacePos;
   float3 n = p.camspaceNormal;
   float3 posDir = pos * rsqrt(dot(pos, pos));

   // The tile's light list: 32x32 pixel tiles, depth slices over the camera's range.
   float sliceDepth = saturate((pos.y - gCameraNearFarParams.x) / gCameraNearFarParams.w);
   uint slice = min(p.numTileDepthSlices - 1u, uint(float(p.numTileDepthSlices) * sliceDepth));
   uint2 tile = uint2(floor(p.targetDimensions * p.screenUV)) / p.tileSize;
   CSLightIdRange range = gLightIdRanges[tile.x + p.tileCounts.x * (tile.y + slice * p.tileCounts.y)];

   uint environMask = p.environIndex != -1 ? (1u << (uint)p.environIndex) : 0u;
   float smoothness = m.smoothness;
   float3 f0 = m.metallicity * (m.color - m.dielectricSpecularReflectance) + m.dielectricSpecularReflectance;
   float3 diffuseColor = m.color * (1.0f - m.metallicity);

   // Light probes, in world space (the cube maps' y and z swapped), blended by their falloff weights.
   float3x4 camXfm = GetCameraXfm(gCameraRTSlicedData, 0);
   float3 nw = mul((float3x3)camXfm, n);
   nw *= rsqrt(dot(nw, nw));
   float3 vw = mul((float3x3)camXfm, -posDir);
   vw *= rsqrt(dot(vw, vw));
   float ndotvw = dot(nw, vw);
   float3 rw = 2.0f * ndotvw * nw - vw;
   float cosEnv = lerp(0.251f * ndotvw + 0.25f, ndotvw, smoothness);
   float fcEnv = 1.0f - cosEnv;
   float fcEnv2 = fcEnv * fcEnv;
   float3 fEnv = (abs(fcEnv) * fcEnv2 * fcEnv2) * (1.0f - f0) + f0;
   float3 specEnvColor = (smoothness * (ndotvw - 0.25f) + 0.25f) * fEnv;
   float specLod = smoothness * -5.0f + 5.0f;
   float3 probeSum = 0.0f;
   float probeWeight = 0.0f;
   uint id = range.startIndex;
   for (uint k = 0; k < range.numProbes; ++k)
   {
      CSLightProbe probe = gLightProbes[Rb4LightId(id + k)];
      float3 pl = mul(probe.camToLightXfm, float4(pos, 1.0f));
      float w = Rb4FunctionTable(probe.falloffParams.z, probe.falloffParams.x * sqrt(dot(pl, pl)) + probe.falloffParams.y);
      float3 irrA = gLightProbeDiffuseTextures.SampleLevel(gLightProbeDiffuseTexturesSampler,
         Rb4CubeArrayCoord(nw.xzy, float(probe.indexA)), 0.0f).rgb;
      float3 irrB = gLightProbeDiffuseTextures.SampleLevel(gLightProbeDiffuseTexturesSampler,
         Rb4CubeArrayCoord(nw.xzy, float(probe.indexB)), 0.0f).rgb;
      float3 specA = gLightProbeSpecularTextures.SampleLevel(gLightProbeSpecularTexturesSampler,
         Rb4CubeArrayCoord(rw.xzy, float(probe.indexA)), specLod).rgb;
      float3 specB = gLightProbeSpecularTextures.SampleLevel(gLightProbeSpecularTexturesSampler,
         Rb4CubeArrayCoord(rw.xzy, float(probe.indexB)), specLod).rgb;
      float3 irr = irrA + (irrB - irrA) * probe.blendAmount;
      float3 spec = specA + (specB - specA) * probe.blendAmount;
      probeSum += (diffuseColor * irr + spec * specEnvColor) * w;
      probeWeight += w;
   }
   id += range.numProbes;
   float3 radiance = probeSum * ((1.0f / max(1.0f, probeWeight)) * (environMask != 0u ? 1.0f : 0.0f));

   // The lights.
   Rb4Surface s;
   s.pos = pos;
   s.n = n;
   s.posDir = posDir;
   s.f0 = f0;
   s.diffuse = (1.0f / kPi) * diffuseColor;
   float sl = saturate(max(0.0f, smoothness));
   float roughness = 1.0f - 0.94f * sl;
   s.alpha = roughness * roughness;
   s.alpha2 = s.alpha * s.alpha;
   float kk = (2.0f - sl) * (2.0f - sl);
   s.k = 0.125f * kk;
   s.g1v = (1.0f - s.k) * min(1.0f, max(0.0f, -dot(n, posDir))) + s.k;
   s.reflectDir = 2.0f * dot(n, posDir) * n - posDir;
#if defined(RB4_SKIN)
   s.redNormal = p.lightingModelExtra0.xyz;
   s.greenNormal = p.lightingModelExtra1.xyz;
   s.blueNormal = p.lightingModelExtra2.xyz;
   s.scatterV = sqrt(saturate((p.lightingModelExtra0.w - 0.001f) / (0.08f - 0.001f)));
#elif defined(RB4_HAIR)
   s.across = normalize(cross(n, p.camspaceVertexBitangent));
   s.strand = cross(s.across, n);
   float sinR = clamp(-dot(s.strand, posDir), -1.0f, 1.0f);
   float3 eyeAcross = normalize(-posDir - s.strand * sinR);
   s.thetaR = kPi * 0.5f - acos(sinR);
   s.phiR = sign(dot(n, eyeAcross)) * acos(clamp(dot(s.across, eyeAcross), -1.0f, 1.0f));
   s.smoothness = smoothness;
   s.absorption = log(m.color) * (-1.0f / 12.0f);
   // hair_config, the game's one hair material, has a cuticle tilt of 1, an opacity of 0.75 and a diffuse of 0.5:
   // 12 degrees, 1 - 0.75 and 0.2 a unit are what its PS4 program's constants (0.20944, 0.25 and 0.1) fit. // inferred
   s.tilt = m.hairCuticleTilt * (12.0f * kPi / 180.0f);
   s.transmission = 1.0f - m.opacity;
   s.hairDiffuse = m.color * (0.2f * m.hairDiffuseMult);
#endif
#if RB4_FWD_OPAQUE
   float2 shadowUV = p.screenUV;
#endif
#if RB4_FWD_OPAQUE && RAY_TRACING
   // The rays of the stage's own pixels: a material of another scene over it (the highway's gems) finds none of its own.
   bool traced = LoadRays(uint2(floor(p.targetDimensions * p.screenUV)), pos.y / gCameraNearFarParams.y, normalize(n),
                          smoothness);
   if (traced)
   {
#if defined(RB4_HAIR)
      radiance = radiance * sRayOpen + (environMask != 0u ? 0.5f : 0.0f) * m.color * sRayBounce;
#else
      radiance = radiance * sRayOpen + (environMask != 0u ? 1.0f : 0.0f) * diffuseColor * sRayBounce;
#endif
   }
#endif

   // Point lights.
   for (uint i = 0; i < range.numLights[0]; ++i)
   {
      CSLightPoint l = gPointLights[Rb4LightId(id + i)];
      if ((environMask & l.environBits) == 0u)
      {
         continue;
      }
      float shadow = 1.0f;
#if RB4_FWD_OPAQUE
      if (l.shadowMapIndex != -1)
      {
         shadow = gShadowMaps.SampleLevel(gSeparateSampler_Clamp_Bilinear, float3(shadowUV, round(float(l.shadowMapIndex))), 0.0f).x;
      }
#endif
      float3 pl = mul(l.camToLightXfm, float4(pos, 1.0f));
      float3 color = l.color;
      if (l.cookieIndex != -1)
      {
         color *= gLightCookiesCube.SampleLevel(gLightCookiesCubeSampler, Rb4CubeArrayCoord(pl.xzy, float(l.cookieIndex)), 0.0f).rgb;
      }
      float energy, bulb;
      float3 toPoint;
      float3 ld = Rb4SphereLightDir(s, l.posCamSpace, l.bulbRadius, energy, toPoint, bulb);
      float falloff = Rb4FunctionTable(l.falloffParams.z, l.falloffParams.x * sqrt(dot(pl, pl)) + l.falloffParams.y);
#if RB4_FWD_OPAQUE && RAY_TRACING
      shadow *= RaySeen(Rb4LightId(id + i), false);
#endif
      float atten = falloff * shadow * Rb4ClipPlane(l.clipPlaneCamSpace, pos);
#if defined(RB4_SKIN)
      radiance += Rb4SkinLight(s, ld, l.lightWrapParams, energy, l.illumType) * (color * atten);
#elif defined(RB4_HAIR)
      radiance += Rb4HairLight(s, ld, l.lightWrapParams, bulb, l.illumType) * (color * atten);
#else
      float ndotlw = saturate(l.lightWrapParams.x * dot(n, ld) + l.lightWrapParams.y);
      radiance += Rb4StandardBrdf(s, ld, ndotlw, energy, l.illumType) * (color * atten * ndotlw);
#endif
   }
   id += range.numLights[0];

   // Spot lights.
   for (uint i = 0; i < range.numLights[2]; ++i)
   {
      CSLightSpot l = gSpotLights[Rb4LightId(id + i)];
      if ((environMask & l.environBits) == 0u)
      {
         continue;
      }
      float shadow = 1.0f;
#if RB4_FWD_OPAQUE
      if (l.shadowMapIndex != -1)
      {
         shadow = gShadowMaps.SampleLevel(gSeparateSampler_Clamp_Bilinear, float3(shadowUV, round(float(l.shadowMapIndex))), 0.0f).x;
      }
#endif
#if RB4_FWD_OPAQUE && RAY_TRACING
      shadow *= RaySeen(Rb4LightId(id + i), true);
#endif
      float3 pl = mul(l.camToLightXfm, float4(pos, 1.0f));
      float plLen2 = dot(pl, pl);
      float distF = Rb4FunctionTable(l.distanceFalloffParams.z,
         l.distanceFalloffParams.y + max(0.0f, sqrt(plLen2) - l.distanceFalloffParams.w) * l.distanceFalloffParams.x);
      float angF = Rb4FunctionTable(l.angleFalloffParams.z, l.angleFalloffParams.x * rsqrt(plLen2) * -pl.z + l.angleFalloffParams.y);
      float front = -l.distanceFalloffParams.w >= pl.z ? 1.0f : 0.0f;
      float atten = distF * angF * front * Rb4ClipPlane(l.clipPlaneCamSpace, pos) * shadow;
      if (!(atten <= 0.0f))
      {
         float energy, bulb;
         float3 toPoint;
         float3 ld = Rb4SphereLightDir(s, l.posCamSpace, l.bulbRadius, energy, toPoint, bulb);
#if !defined(RB4_SKIN) && !defined(RB4_HAIR)
         float ndotlw = saturate(l.lightWrapParams.x * dot(n, ld) + l.lightWrapParams.y);
         if (!(ndotlw <= 0.0f))
#endif
         {
            float3 color = l.color;
            if (l.cookieIndex != -1)
            {
               color *= Rb4Cookie2D(l.cookieIndex, l.cookieParams.xy * (1.0f / pl.z) * pl.xy + l.cookieParams.zw);
            }
#if defined(RB4_SKIN)
            radiance += Rb4SkinLight(s, ld, l.lightWrapParams, energy, l.illumType) * (color * atten);
#elif defined(RB4_HAIR)
            radiance += Rb4HairLight(s, ld, l.lightWrapParams, bulb, l.illumType) * (color * atten);
#else
            radiance += Rb4StandardBrdf(s, ld, ndotlw, energy, l.illumType) * ((ndotlw * color) * atten);
#endif
         }
      }
   }
   id += range.numLights[2];

   // Directional lights: every one, not by tile.
   for (uint i = 0; i < p.numDirectionalLights; ++i)
   {
      CSLightDirectional l = gDirectionalLights[i];
      if ((environMask & l.environBits) == 0u)
      {
         continue;
      }
      float3 color = l.color;
      if (l.cookieIndex != -1)
      {
         float4 pos1 = float4(pos, 1.0f);
         float2 uv = float2(dot(l.camToLightXfm[0], pos1), dot(l.camToLightXfm[2], pos1)) * l.cookieScale + 0.5f;
         color *= Rb4Cookie2D(l.cookieIndex, uv);
      }
#if defined(RB4_SKIN)
      radiance += Rb4SkinLight(s, l.directionCamSpace, l.lightWrapParams, 1.0f, l.illumType) * color;
#elif defined(RB4_HAIR)
      radiance += Rb4HairLight(s, l.directionCamSpace, l.lightWrapParams, 0.0f, l.illumType) * color;
#else
      float ndotlw = saturate(l.lightWrapParams.x * dot(l.directionCamSpace, n) + l.lightWrapParams.y);
      radiance += Rb4StandardBrdf(s, l.directionCamSpace, ndotlw, 1.0f, l.illumType) * (color * ndotlw);
#endif
   }

#if RB4_FWD_OPAQUE
   float2 aoUV = p.screenUV + 0.5f / p.targetDimensions;
#if RAY_TRACING
   if (!traced)
#endif
   radiance = gAmbientOcclusion.SampleLevel(gSeparateSampler_Clamp_Bilinear, aoUV, 0.0f).x * radiance;
#endif
   radiance += m.emissive;

   // Multiplying point lights (a color below 1 darkens).
   for (uint i = 0; i < range.numLights[1]; ++i)
   {
      CSLightPoint l = gPointLights[Rb4LightId(id + i)];
      if ((environMask & l.environBits) == 0u)
      {
         continue;
      }
      float shadow = 1.0f;
#if RB4_FWD_OPAQUE
      if (l.shadowMapIndex != -1)
      {
         shadow = gShadowMaps.SampleLevel(gSeparateSampler_Clamp_Bilinear, float3(shadowUV, round(float(l.shadowMapIndex))), 0.0f).x;
      }
#endif
      float3 pl = mul(l.camToLightXfm, float4(pos, 1.0f));
      float3 color = l.color;
      if (l.cookieIndex != -1)
      {
         color *= gLightCookiesCube.SampleLevel(gLightCookiesCubeSampler, Rb4CubeArrayCoord(pl.xzy, float(l.cookieIndex)), 0.0f).rgb;
      }
      float energy, bulb;
      float3 toPoint;
      Rb4SphereLightDir(s, l.posCamSpace, l.bulbRadius, energy, toPoint, bulb);
      float ndotlw = saturate(l.lightWrapParams.y + dot(toPoint, n) * (l.lightWrapParams.x * rsqrt(dot(toPoint, toPoint))));
      float falloff = Rb4FunctionTable(l.falloffParams.z, l.falloffParams.x * sqrt(dot(pl, pl)) + l.falloffParams.y);
      float atten = falloff * shadow * Rb4ClipPlane(l.clipPlaneCamSpace, pos) * ndotlw;
      radiance += (color - 1.0f) * (radiance * atten);
   }
   id += range.numLights[1];

   // Multiplying spot lights.
   for (uint i = 0; i < range.numLights[3]; ++i)
   {
      CSLightSpot l = gSpotLights[Rb4LightId(id + i)];
      if ((environMask & l.environBits) == 0u)
      {
         continue;
      }
      float shadow = 1.0f;
#if RB4_FWD_OPAQUE
      if (l.shadowMapIndex != -1)
      {
         shadow = gShadowMaps.SampleLevel(gSeparateSampler_Clamp_Bilinear, float3(shadowUV, round(float(l.shadowMapIndex))), 0.0f).x;
      }
#endif
      float3 pl = mul(l.camToLightXfm, float4(pos, 1.0f));
      float plLen2 = dot(pl, pl);
      float distF = Rb4FunctionTable(l.distanceFalloffParams.z,
         l.distanceFalloffParams.y + max(0.0f, sqrt(plLen2) - l.distanceFalloffParams.w) * l.distanceFalloffParams.x);
      float angF = Rb4FunctionTable(l.angleFalloffParams.z, l.angleFalloffParams.x * rsqrt(plLen2) * -pl.z + l.angleFalloffParams.y);
      float front = -l.distanceFalloffParams.w >= pl.z ? 1.0f : 0.0f;
      float atten = distF * angF * front * Rb4ClipPlane(l.clipPlaneCamSpace, pos) * shadow;
      if (!(atten <= 0.0f))
      {
         float energy, bulb;
         float3 toPoint;
         Rb4SphereLightDir(s, l.posCamSpace, l.bulbRadius, energy, toPoint, bulb);
         float ndotlw = saturate(dot(toPoint, n) * (l.lightWrapParams.x * rsqrt(dot(toPoint, toPoint))) + l.lightWrapParams.y);
         if (!(ndotlw <= 0.0f))
         {
            float3 color = l.color;
            if (l.cookieIndex != -1)
            {
               color *= Rb4Cookie2D(l.cookieIndex, l.cookieParams.xy * (1.0f / pl.z) * pl.xy + l.cookieParams.zw);
            }
            radiance *= (ndotlw * atten) * (color - 1.0f) + 1.0f;
         }
      }
   }

   return max(0.0f, radiance);
}
