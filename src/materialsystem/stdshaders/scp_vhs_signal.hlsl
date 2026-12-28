float Noise(float2 p)
{
    float3 q = frac(p.xyx * float3(.1031,.11369,.13787));
    q += dot(q, q.yzx + 19.19);
    return frac((q.x + q.y) * q.z);
}

#ifdef BUILD_VHS
float3 ReadFrame(float2 uv)
{
    uint w,h;
    src.GetDimensions(w,h);
    float2 pos = clamp(uv*size,.5,size-.5) / float2(w,h);
    // Approximate video levels for filtering the sRGB-decoded scene.
    return sqrt(saturate(src.SampleLevel(bilinear,pos,0).rgb));
}
#else
float3 ReadFrame(float2 uv)
{
    float2 inset = .5 * Texel.xy / SourceRect.zw;
    return tex2D(Frame, SourceRect.xy + clamp(uv, inset, 1-inset) * SourceRect.zw).rgb;
}

#endif

float Luma(float3 c) { return dot(c, float3(.299,.587,.114)); }

#ifdef BUILD_VHS
float4 VHS(float4 sv:SV_Position):SV_Target
{
    float2 uv = sv.xy/size;
    float frameFraction = min(1.0, size.y*(64.0/45.0)/size.x);
    float4 Settings = float4(strength,720/frameFraction,576,exposure);
#else
float4 main(float2 texcoord : TEXCOORD0) : COLOR
{
    float2 uv = (texcoord - SourceRect.xy) / SourceRect.zw;
    float frameFraction = Framing.x;
#endif
    float mix = Settings.w;
    float field = floor(Settings.x * 50);
    float rowId = floor(uv.y * Settings.z);
    float stripe = Noise(float2(rowId, field)) - .5;
    float phase = frac((rowId + field) * .5) - .25;
    float tail = smoothstep(.982,1,uv.y);
    float2 dx = float2(1 / Settings.y,0);
    float2 dy = float2(0,1 / Settings.z);
    float shift = .34*sin(rowId*.021 + field*.057) + stripe*(.72 + 8*tail) + phase*1.38;
    float2 p = uv + dx * shift;
    p.y = lerp(p.y, (rowId + .5) * dy.y, .46);

    // Narrow luminance core with a soft, negative ringing lobe.
    float3 mid = ReadFrame(p);
    float3 left = ReadFrame(p - dx*1.25);
    float3 right = ReadFrame(p + dx*1.25);
    float3 innerPair = ReadFrame(p - dx*2.65) + ReadFrame(p + dx*2.65);
    float3 outerPair = ReadFrame(p - dx*5.1) + ReadFrame(p + dx*5.1);
    float3 vert = ReadFrame(p - dy*.85) + ReadFrame(p + dy*.85);
    float y = Luma(mid*.39 + (left+right)*.19 + innerPair*.085 + vert*.10 - outerPair*.07);

    // Colour is delayed relative to brightness and spreads along each scanline.
    float3 colour = mid*.16 + left*.16 + right*.08 + innerPair*.14 + outerPair*.09
                  + ReadFrame(p-dx*7.5)*.10 + ReadFrame(p-dx*10)*.04;
    // A delayed, faint copy of highlights trails the main signal.
    float3 trail = ReadFrame(p-dx*13.0);
    float ghost = Luma(trail) - y;
    y += ghost * .038 + max(0, Luma(outerPair)*.5 - .48)*.12;
    float3 rgb = y + (colour - Luma(colour)) * 1.10;
    float echo = Luma(right-left);
    rgb += float3(-.065,.008,.105)*echo;
    float2 pixel = float2(floor(p.x * Settings.y),rowId);
    float grain = Noise(pixel + float2(17,31)*fmod(field,251)) - .5;
    float streak = Noise(float2(floor(pixel.x*.108),rowId) + fmod(field,127)) - .5;
    rgb = rgb * 1.055 - .009;
    rgb += grain*.022 + stripe*.008 + streak*(.013 + tail*.13) + phase*.009;
    // Low frequency colour fluctuations are most visible in the shadows.
    float chromaNoise = Noise(float2(floor(pixel.x/19),floor(rowId/3)) + fmod(field,91)) - .5;
    rgb += float3(.019,-.008,.015) * chromaNoise * saturate(1-y);
    rgb += float3(.003,.005,.011) * saturate(1-y*3);
    float h = abs((p.x-.5)*2/frameFraction);
    float v = abs(uv.y*2-1);
    rgb *= 1 - .075*(h*h + v*v);
    rgb *= 1 - .36*smoothstep(.968,1,h);
    float matte = saturate((1-h)*280 + .5);
    // Preserve fine luminance strokes around gauges and the reticle.
    // Soft masks keep the grain, chroma delay and matte continuous.
    float gauge = smoothstep(.68,.77,h)*smoothstep(.48,.58,uv.y);
    float2 aim = (uv-.5)*float2(1/frameFraction,1);
    float reticle = 1-smoothstep(.018,.043,length(aim));
    float3 original = ReadFrame(uv);
    float detail = Luma(original)-y;
    rgb += detail * max(.52*gauge,.59*reticle);
    float3 outputRGB = lerp(original,saturate(rgb),mix)*matte;
#ifdef BUILD_VHS
    // Like Grade, write encoded values to the UNORM back buffer.
    float3 linearRGB = outputRGB * outputRGB;
    outputRGB = (linearRGB <= .0031308) ? 12.92*linearRGB : 1.055*pow(linearRGB,1/2.4)-.055;
#endif
    return float4(outputRGB,1);
}
