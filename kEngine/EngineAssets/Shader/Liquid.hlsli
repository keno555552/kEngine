/// 液体用の VS 出力（CommonTypes.hlsli の後に include）
struct LiquidVSOutput
{
    float4 position : SV_Position;
    float2 texcoord : TEXCOORD0;
    float3 normal : NORMAL0;
    float3 worldPosition : POSITION0;
    nointerpolation int materialId : TEXCOORD1;
    nointerpolation float3 objectCenter : TEXCOORD2; // モデル原点のワールド座標
    nointerpolation float objectScaleY : TEXCOORD3; // ワールド行列の Y 方向の拡大率
};