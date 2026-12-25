// One triangle that covers the viewport
struct Vertex { float4 pos : SV_POSITION; float2 tex : TEXCOORD0; };
Vertex main(uint id : SV_VertexID)
{
    Vertex v;
    v.tex = float2((id << 1) & 2, id & 2);
    v.pos = float4(v.tex * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}
