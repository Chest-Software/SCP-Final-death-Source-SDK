// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
struct Light {
    row_major float4x4 clip;
    float4 position, color, attenuation;
};
cbuffer Frame : register(b0) {
    row_major float4x4 inverseVP, currentVP;
    float4 camera, viewport, ao, fog, height, modes, temporal;
    Light points[4];
    float4 sun, sunColor;
    row_major float4x4 previousVP;
    float4 state; // frame, valid history, spots, points
    Light spots[4];
};
Texture2D<float> raw : register(t0);
Texture2DMS<float> multi : register(t1);
Texture2D<float> depth : register(t2);
Texture2D<float2> normals : register(t3);
Texture2D<float> visibility : register(t4);
Texture2D<float4> volume : register(t5);
Texture2D<float> oldDepth : register(t6);
Texture2D<float> oldAO : register(t7);
Texture2D<float4> oldFog : register(t8);
Texture2D<float> shadowMap[4] : register(t9);
Texture2D<float> blue : register(t18);
SamplerComparisonState shadowCmp : register(s0);
static const float PI=3.14159265;
float4 VS(uint id:SV_VertexID):SV_Position {
    return float4(id==2?3:-1,id==1?3:-1,0,1);
}
int2 edge(int2 p) { return clamp(p,0,int2(viewport.xy)-1); }
float2 ndc(float2 p) { return (p+.5)/viewport.xy*float2(2,-2)+float2(-1,1); }
float3 viewPos(int2 p) { return float3(ndc(p)/viewport.zw,1)*depth[p]; }
float3 worldRay(int2 p) {
    float4 a=mul(inverseVP,float4(ndc(p),0,1));
    return a.xyz-camera.xyz*a.w;
}
float linearize(int2 p,float d) {
    if(d>=1) return 0;
    return rcp(max(1e-8,dot(inverseVP[3],float4(ndc(p),d,1))));
}
float Depth(float4 sv:SV_Position):SV_Target { int2 p=sv.xy; return linearize(p,raw[p]); }
float DepthMS(float4 sv:SV_Position):SV_Target {
    int2 p=sv.xy;
    uint w,h,n;
    multi.GetDimensions(w,h,n);
    float d=1;
    for(uint i=0;i<n;++i) d=min(d,multi.Load(p,i));
    return linearize(p,d);
}
// Select the same surface on each axis at silhouettes. Store the hemisphere
// facing the camera using two signed octahedral coordinates (fold positive Z).
float3 derivative(int2 p,int2 axis,float3 center) {
    int2 a=edge(p-axis), b=edge(p+axis);
    float3 l=viewPos(a),r=viewPos(b);
    if(all(p==a)||l.z==0) return r-center;
    if(all(p==b)||r.z==0) return center-l;
    return abs(center.z-l.z)<abs(center.z-r.z)?center-l:r-center;
}
float2 signs(float2 v) { return float2(v.x<0?-1:1,v.y<0?-1:1); }
float2 Normal(float4 sv:SV_Position):SV_Target {
    int2 p=sv.xy;
    float3 c=viewPos(p);
    if(c.z==0) return 0;
    float3 n=cross(derivative(p,int2(1,0),c),derivative(p,int2(0,1),c));
    if(dot(n,c)>0) n=-n;
    n/=max(1e-10,dot(abs(n),1.0.xxx));
    return n.z>0?(1-abs(n.yx))*signs(n.xy):n.xy;
}
float3 unpack(int2 p) {
    float2 xy=normals[p];
    float3 n=float3(xy,1-abs(xy.x)-abs(xy.y));
    n.xy-=signs(xy)*saturate(-n.z);
    n.z=-n.z;
    return normalize(n);
}
float samplePhase(int2 k,float stepPerFrame) {
    float rank=(blue[k&63]*255+.5)/256;
    return frac(rank+stepPerFrame*state.x);
}
int2 centerPixel(int2 p,int scale) { return edge(p*scale+(scale>>1)); }
bool history(int2 p,float z,out int2 q) {
    float4 prev=mul(previousVP,float4(camera.xyz+worldRay(p)*z,1));
    float2 uv=prev.xy/max(.001,prev.w)*float2(.5,-.5)+.5;
    q=int2(uv*viewport.xy);
    if(!state.y || z==0 || prev.w<=0 || any(uv<0)||any(uv>=1)) return false;
    return abs(oldDepth[q]-prev.w)<max(.5,.015*prev.w);
}
// Integral of cos(theta-n)*abs(sin(theta)) over the two visible arcs.
float GTAO(float4 sv:SV_Position):SV_Target {
    int2 p=centerPixel(int2(sv.xy),modes.x);
    float3 c=viewPos(p);
    if(c.z<=0) return 1;
    float3 V=normalize(-c),N=unpack(p);
    float radius=min(viewport.y*.35,.5*viewport.y*viewport.w*ao.x/c.z);
    // Distribute samples on the AO grid. Taking only odd pixels of the
    // full-resolution sequence leaves visible diagonals at half resolution.
    int2 k=int2(sv.xy);
    float jitter=samplePhase(k,.75487767*temporal.x);
    float radial=samplePhase(int2(k.y,-k.x)+int2(17,41),.56984030*temporal.x);
    int slices=2+(int)ao.w, taps=3+2*(int)ao.w;
    float sum=0,unoccluded=0;
    [loop] for(int s=0;s<slices;++s) {
        float phi=PI*(s+jitter)/slices;
        float2 dir=float2(cos(phi),sin(phi));
        float3 axis=normalize(cross(float3(dir.x,-dir.y,0),V));
        float3 tangent=cross(V,axis);
        float3 projected=N-axis*dot(N,axis);
        float len=max(length(projected),1e-5);
        float cosN=saturate(dot(projected,V)/len);
        float orientation=dot(projected,tangent)<0?-1:1;
        float n=acos(cosN)*orientation;
        float sinN=sqrt(saturate(1-cosN*cosN))*orientation;
        // The visible hemisphere of an inclined plane varies with the slice
        // angle. Normalize by its integral for these exact sample directions.
        unoccluded+=len*(cosN+n*sinN);
        float offset=frac(radial+s*.618034);
        [unroll] for(int side=-1;side<=1;side+=2) {
            float openHorizon=-side*sinN;
            float horizon=openHorizon;
            [loop] for(int j=0;j<taps;++j) {
                float t=(j+.15+.85*offset)/taps;
                int2 q=p+int2(round(side*dir*max(1.0,radius*t*t)));
                if(any(q<0)||any(q>=int2(viewport.xy))) break;
                float3 other=viewPos(q);
                if(other.z==0) continue;
                float3 delta=other-c;
                float dist=max(.001,length(delta));
                float weight=1-smoothstep(ao.x*ao.z,ao.x,dist);
                // Rounding a tap to a texel shifts it off the ideal slice.
                // A point on/below the actual receiver plane cannot occlude it.
                weight*=saturate((dot(delta,N)/dist-.02)*32);
                float candidate=dot(delta,V)/dist-.035;
                horizon=max(horizon,lerp(openHorizon,candidate,weight));
            }
            float h=side*acos(clamp(horizon,-1,1));
            sum+=len*.25*(cosN+2*h*sinN-cos(2*h-n));
        }
    }
    return saturate(sum/max(unoccluded,1e-5));
}
float bilateral(float a,float b) {
    if(a==0||b==0) return a==b?1:0;
    float diff=(a-b)/max(.5,.018*a);
    return rcp(1+diff*diff);
}
float Filter(float4 sv:SV_Position):SV_Target {
    int2 k=sv.xy,p=centerPixel(k,modes.x);
    float z=depth[p],total=0,sum=0,lo=1,hi=0;
    if(!z) return 1;
    float3 n=unpack(p);
    float3 center=viewPos(p);
    [unroll] for(int y=-2;y<=2;y++) [unroll] for(int x=-2;x<=2;x++) {
        int2 t=clamp(k+int2(x,y),0,int2(ceil(viewport.xy/modes.x))-1);
        int2 q=centerPixel(t,modes.x);
        // Filter in the tangent plane so steep floors and walls keep a full
        // kernel while depth discontinuities and corners stay separate.
        float separation=dot(viewPos(q)-center,n)/max(.5,.018*z);
        float agreement=saturate(dot(n,unpack(q)));
        float kernel=rcp((1+.5*x*x)*(1+.5*y*y));
        float w=depth[q] ? kernel*agreement*agreement/(1+separation*separation) : 0;
        float v=visibility[t];
        sum+=w*v; total+=w;
        if(w>.01) { lo=min(lo,v); hi=max(hi,v); }
    }
    float result=sum/max(.001,total);
    int2 prev;
    if(temporal.x && history(p,z,prev))
        result=lerp(result,clamp(oldAO[(uint2)prev/(uint)modes.x],lo,hi),.78);
    return result;
}
float phase(float mu) {
    float g=clamp(fog.z,-.95,.95);
    return (1-g*g)/(4*PI*pow(max(.0001,1+g*g-2*g*mu),1.5));
}
float shadow(int i,float3 uv) {
    if(!height.w) return 1;
    float z=uv.z-.0004;
    if(i==0) return shadowMap[0].SampleCmpLevelZero(shadowCmp,uv.xy,z);
    if(i==1) return shadowMap[1].SampleCmpLevelZero(shadowCmp,uv.xy,z);
    if(i==2) return shadowMap[2].SampleCmpLevelZero(shadowCmp,uv.xy,z);
    return shadowMap[3].SampleCmpLevelZero(shadowCmp,uv.xy,z);
}
// No depth atlas entry (unshadowed projector or point light). Only test
// short visible crossings, since a depth buffer has no back-face information.
float localVisibility(float3 p,float3 lightPos) {
    float3 eyeDelta=lightPos-camera.xyz;
    if(!height.w || dot(eyeDelta,eyeDelta)<1024) return 1;
    float4 a=mul(currentVP,float4(p,1)), b=mul(currentVP,float4(lightPos,1));
    float blocked=0;
    [unroll] for(int i=1;i<=3;i++) {
        float4 clip=lerp(a,b,i*.25);
        float2 uv=clip.xy/max(.01,clip.w)*float2(.5,-.5)+.5;
        if(clip.w<=0 || any(uv<0) || any(uv>=1)) continue;
        float z=depth[edge(int2(uv*viewport.xy))];
        float behind=clip.w-z;
        if(z>0) blocked=max(blocked,smoothstep(1,5,behind)*(1-smoothstep(16,48,behind)));
    }
    return 1-.8*blocked;
}
float4 Fog(float4 sv:SV_Position):SV_Target {
    int2 p=centerPixel(int2(sv.xy),modes.y);
    float3 ray=worldRay(p);
    float z=depth[p];
    float pathLength=z>0?min(z*length(ray),fog.y):fog.y;
    // Stop oversampling short indoor paths. Keep the full budget for
    // long rays, projected shadows and small local light volumes.
    float steps=height.z;
    if(state.w>0 && state.z==0 && height.z>12){
        float spacing=min(24.,fog.y/height.z);
        [unroll]for(int k=0;k<4;k++)if(k<state.w)
            spacing=min(spacing,points[k].position.w/9.);
        steps=clamp(ceil(pathLength/max(1.,spacing)),12.,height.z);
    }
    float stepLen=pathLength/steps;
    ray=normalize(ray);
    // Stratify within each interval. For local emitters, cluster samples near
    // the camera so the player's cone isn't skipped by long sky rays.
    float offset=lerp(.5,samplePhase(int2(sv.xy)+int2(35,13),.618034*temporal.y),temporal.y?.95:.65);
    float warp=(state.z+state.w)>0?.65:0;
    float3 scattered=0;
    float trans=1;
    float3 ambient=float3(.12,.14,.17)+sunColor.rgb*phase(clamp(dot(ray,sun.xyz),-1,1));
    [loop] for(int j=0;j<(int)steps && trans>.01;++j) {
        float t=j/steps;
        float start=j*stepLen*lerp(1,t,warp);
        float span=stepLen*lerp(1,2*t+1/steps,warp);
        float3 pos=camera.xyz+ray*(start+offset*span);
        float density=fog.x*exp(-max(0,pos.z-height.x)*height.y);
        float extinction=exp(-density*span);
        float3 source=ambient;
        [loop] for(int i=0;i<(int)state.z;++i) {
            Light l=spots[i];
            float4 clip=mul(l.clip,float4(pos,1));
            if(clip.w<=0) continue;
            float3 uv=clip.xyz/clip.w*float3(.5,-.5,1)+float3(.5,.5,0);
            float cone=1-length(2*uv.xy-1);
            if(cone<=0||uv.z<0||uv.z>1) continue;
            float3 toLight=l.position.xyz-pos;
            float d=max(.01,length(toLight));
            // Source common_flashlight_fxc.h uses inverse-distance coefficients.
            float att=saturate(dot(l.attenuation.xyz,float3(1,1/d,1/(d*d))));
            att*=1-smoothstep(.8,1,d/max(.01,l.position.w));
            float visible;
            [branch] if(l.attenuation.w) visible=localVisibility(pos,l.position.xyz);
            else visible=shadow(i,uv);
            source+=l.color.rgb*lerp(phase(dot(ray,toLight)/d),1/(4*PI),.18)*att*visible*smoothstep(0,.25,cone);
        }
        [loop] for(int k=0;k<(int)state.w;k++) {
            float3 L=points[k].position.xyz-pos;
            float d2=dot(L,L);
            if(d2>=points[k].position.w*points[k].position.w)continue;
            float dist=max(.01,sqrt(d2));
            float fade=saturate(1-dist/points[k].position.w);
            if(fade<=0) continue;
            // <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
            if(points[k].attenuation.w>=-1 && dot(points[k].attenuation.xyz,points[k].attenuation.xyz)>.25)
                fade*=smoothstep(points[k].attenuation.w,max(points[k].color.w,points[k].attenuation.w+.001),
                    dot(-L/dist,points[k].attenuation.xyz));
            // ---> Chest-Software
            if(fade<=0)continue;
            source+=points[k].color.rgb*fade*fade*localVisibility(pos,points[k].position.xyz)*lerp(phase(dot(ray,L)/dist),1/(4*PI),.18);
        }
        scattered+=source*trans*(1-extinction);
        trans*=extinction;
    }
    float4 result=float4(scattered*fog.w*sunColor.w,trans);
    int2 prev;
    if(temporal.y && history(p,z,prev)) {
        float4 old=oldFog[(uint2)prev/(uint)modes.y];
        float4 range=.25*abs(result)+.004;
        result=lerp(result,clamp(old,result-range,result+range),.72);
    }
    return result;
}
float4 upscale(int2 p,int scale,bool isAO) {
    float2 grid=(float2(p)-(scale>>1))/scale;
    int2 base=floor(grid);
    float2 f=frac(grid);
    float4 sum=0;
    float total=0;
    [unroll] for(int i=0;i<4;i++) {
        int2 offset=int2(i&1,i>>1);
        int2 k=clamp(base+offset,0,int2(ceil(viewport.xy/scale))-1);
        float2 weights=lerp(1-f,f,offset);
        int2 q=centerPixel(k,scale);
        float w=weights.x*weights.y*bilateral(depth[p],depth[q]);
        if(isAO) w*=saturate(dot(unpack(p),unpack(q)));
        sum+=w*(isAO?visibility[k].xxxx:volume[k]);
        total+=w;
    }
    return total<.001?(isAO?1.0.xxxx:float4(0,0,0,1)):sum/total;
}
// ONE, SRC_ALPHA in linear space. Leave destination alpha for Source.
float4 Composite(float4 sv:SV_Position):SV_Target {
    int2 p=sv.xy;
    float v=1;
    if(modes.x && depth[p]) v=modes.x==1?visibility[p]:upscale(p,modes.x,true).x;
    float4 f=float4(0,0,0,1);
    if(modes.y) f=modes.y==1?volume[p]:upscale(p,modes.y,false);
    if(modes.z==1) return float4(v.xxx,0);
    if(modes.z==2) return float4((depth[p]/(depth[p]+512)).xxx,0);
    if(modes.z==3) return float4(depth[p]?unpack(p)*.5+.5:0,0);
    if(modes.w==1) return float4(f.rgb,0);
    if(modes.w==2) return float4(f.aaa,0);
    return float4(f.rgb,f.a*max(.25,1-ao.y*(1-v)));
}
