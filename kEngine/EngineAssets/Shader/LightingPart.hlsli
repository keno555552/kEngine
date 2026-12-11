/// 多光源のライティング係数（Object3d / Liquid 共通）
/// ※ CommonTypes.hlsli の後に include すること（LightGPU を使うため）
#ifndef LIGHTING_HLSLI
#define LIGHTING_HLSLI

#if defined(LIGHT_MODEL_LAMBERT)
#include "./LightingLambert/Lambert.hlsl"
#endif
#if defined(LIGHT_MODEL_HALF)
#include "./LightingLambert/HalfLambert.hlsl"
#endif
#if defined(LIGHT_MODEL_PHONG)
#include "./LightingLambert/PhongReflection.hlsl"
#endif
#if defined(LIGHT_MODEL_BLINN_PHONG)
#include "./LightingLambert/BlinnPhongReflection.hlsl"
#endif

float3 ComputeLightFactor(StructuredBuffer<LightGPU> lights, uint lightCount,
                          float3 N, float3 worldPos, float3 cameraPos, float shininess)
{
    float3 result = 0;
    float totalWeight = 0.0f;

    [loop]
    for (uint i = 0; i < lightCount; i++)
    {
        LightGPU L = lights[i];
        float3 lightDir = 0;
        float3 lightColor = 0;

        if (L.type == 0)        // Directional
        {
            lightDir = normalize(-L.direction);
            lightColor = L.color * L.intensity;
        }
        else if (L.type == 1)   // Point
        {
            float3 toLight = L.position - worldPos;
            lightDir = normalize(toLight);
            lightColor = L.color * L.intensity * saturate(1.0f - length(toLight) / L.range);
        }
        else if (L.type == 2)   // Spot
        {
            float3 toLight = L.position - worldPos;
            lightDir = normalize(toLight);
            float atten = saturate(1.0f - length(toLight) / L.range);
            float spot = saturate(dot(lightDir, normalize(-L.direction)) / cos(L.angle));
            lightColor = L.color * L.intensity * atten * spot;
        }
        else
        {
            continue;
        }

#if defined(LIGHT_MODEL_LAMBERT)
        result += ApplyLighting_Lambert(N, lightDir, lightColor);
        totalWeight += 1.0f;
#endif
#if defined(LIGHT_MODEL_HALF)
        result += ApplyLighting_HalfLambert(N, lightDir, lightColor);
        totalWeight += 1.0f;
#endif
#if defined(LIGHT_MODEL_PHONG)
        result += ApplyLighting_PhongReflection(N, lightDir, lightColor, worldPos, cameraPos, shininess);
        totalWeight += 1.0f;
#endif
#if defined(LIGHT_MODEL_BLINN_PHONG)
        result += ApplyLighting_BlinnPhongReflection(N, lightDir, lightColor, worldPos, cameraPos, shininess);
        totalWeight += 1.0f;
#endif
    }
    return result / max(totalWeight, 1.0f);
}

#endif