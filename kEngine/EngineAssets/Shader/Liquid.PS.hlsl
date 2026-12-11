#include "CommonTypes.hlsli"
#include "Liquid.hlsli"
#include "LightingPart.hlsli"

ConstantBuffer<Camera> gCamera : register(b0);
cbuffer LightCountCB : register(b1)
{
    uint gLightCount;
};
StructuredBuffer<MaterialGroup> gMaterialList : register(t1);
StructuredBuffer<LightGPU> gLights : register(t2);
TextureCube<float4> gEnvironmentTexture : register(t3);
SamplerState gSampler : register(s0);

PixelShaderOutput main(LiquidVSOutput input, bool isFront : SV_IsFrontFace)
{
    MaterialLayer m = gMaterialList[input.materialId].layers[0];
    float3 wp = input.worldPosition;
    float3 c = input.objectCenter;

    /// 水量（0～1）→ 中心からの高さ。半分の高さ = モデルの半高 × 拡大率
    float localY = lerp(m.color3.w, m.color3.z, m.heightScale);
    float surface = c.y + localY * input.objectScaleY
                  + m.color3.x * (wp.x - c.x)
                  + m.color3.y * (wp.z - c.z);
    if (wp.y > surface)
    {
        discard;
    }

    float3 V = normalize(gCamera.position - wp);
    float3 N;
    float4 baseColor;
    if (isFront)
    {
        N = normalize(input.normal); // 容器の表面
        baseColor = m.color;
    }
    else
    {
        N = normalize(float3(-m.color3.x, 1.0f, -m.color3.y)); // 液面（傾いた平面）の法線
        baseColor = m.color2;
    }

    float3 color = baseColor.rgb;

    /// ライティング（enableLighting / lightModelType / shininess に従う）
    if (m.enableLighting == 1)
    {
        color *= ComputeLightFactor(gLights, gLightCount, N, wp, gCamera.position, m.shininess);
    }

#if defined(USE_ENVIRONMENT_REFLECTION)
    /// 環境反射（reflectiveStrength）
    color += gEnvironmentTexture.Sample(gSampler, reflect(-V, N)).rgb * m.reflectiveStrength;
#endif

    /// 縁の光は表面だけ
    if (isFront)
    {
        float rim = pow(1.0f - saturate(dot(N, V)), 3.0f);
        color += rim * m.intensity;
    }

    PixelShaderOutput output;
    output.color = float4(color, baseColor.a);
    return output;
}