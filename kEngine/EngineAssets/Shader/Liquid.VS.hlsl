#include "CommonTypes.hlsli"
#include "Liquid.hlsli"

StructuredBuffer<TransformationMatrix> gTransformationMatrices : register(t0);
StructuredBuffer<uint> gMaterialIndexList : register(t1);

cbuffer OffSetGroup : register(b0)
{
    uint gWVPOffset;
    uint gMaterialIndexListOffset;
};

LiquidVSOutput main(VertexShaderInput input, uint instanceId : SV_InstanceID)
{
    TransformationMatrix transform = gTransformationMatrices[gWVPOffset + instanceId];

    LiquidVSOutput output;
    output.position = mul(input.position, transform.WVP);
    output.texcoord = input.texcoord;
    output.normal = normalize(mul(input.normal, (float3x3) transform.worldInverseTranspose));
    output.worldPosition = mul(input.position, transform.world).xyz;
    output.materialId = gMaterialIndexList[gMaterialIndexListOffset + instanceId];

    /// 原点のワールド位置（= 行ベクトル規約の 4 行目）と Y の拡大率（= 2 行目の長さ）
    output.objectCenter = mul(float4(0.0f, 0.0f, 0.0f, 1.0f), transform.world).xyz;
    output.objectScaleY = length(transform.world[1].xyz);
    return output;
}