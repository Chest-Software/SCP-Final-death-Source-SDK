// <--- Chest-Software (REKISX) | Changes (c) 2026 | LicenseRef-MITNC-1.0
// Screen-space specular supplement. Probe reflections remain in the scene
// on a miss. Reconstruct the ray in view space from the GTAO depth pass.
Texture2D<float> materialGloss : register(t21);
Texture2D<float4> specBuffer : register(t22);
float3 hitLight(float2 xy) {
    int2 q=edge(int2(xy));
    float3 c=src[q].rgb;
    float3 h=clamp(radiance[q]-1,0,7);
    return c+smoothstep(.58,.98,c)*h/(1+.25*h);
}
float4 TraceSpec(float4 sv) {
    int2 p=edge(int2(sv.xy*2));
    float gloss=materialGloss[p];
    float3 origin=viewPos(p);
    if(gloss<.07 || origin.z<1 || origin.z>2200) return 0;
    float3 n=unpack(p);
    float3 V=normalize(-origin);
    float facing=saturate(dot(V,n));
    float3 up=float3(currentVP[0].z/viewport.z,currentVP[1].z/viewport.w,currentVP[3].z);
    float vertical=dot(up,n);
    float horizontal=smoothstep(.62,.95,vertical);
    float material=max(horizontal*.38,smoothstep(.16,.50,gloss));
    material*=lerp(.06,1.,smoothstep(-.95,-.45,vertical));
    if(material<.01 || facing<.015) return 0;
    float3 dir=reflect(-V,n);
    float reach=dir.z<0?min(1600.,(origin.z-1)/max(-dir.z,.001)):1600.;
    float3 endPos=origin+dir*reach;
    float2 from=p+.5;
    float2 delta=(endPos.xy*viewport.zw/endPos.z*float2(.5,-.5)+.5)*viewport.xy-from;
    float span=max(abs(delta.x),abs(delta.y));
    if(span<5) return 0;
    float iz0=1/origin.z, iz1=1/endPos.z;
    float2 limits=(lerp(0,viewport.xy,step(0,delta))-from)/(sign(delta)*max(abs(delta),.0001)+.00001);
    float finish=min(1,min(abs(limits.x),abs(limits.y)));
    float start=min(.35,2/span);
    if(finish<=start) return 0;
    float lo=start,hi=start;
    bool found=false;
    [loop] for(int i=1;i<=32;i++) {
        float t=i/32.;
        hi=lerp(start,finish,t*(.65+.35*t));
        int2 q=edge(int2(from+delta*hi));
        float z=depth[q];
        float rayZ=rcp(lerp(iz0,iz1,hi));
        if(z>0 && rayZ>z+max(.32,z*.0015)) {found=true; break;}
        lo=hi;
    }
    if(!found) return 0;
    [unroll] for(int j=0;j<6;j++) {
        float mid=(hi+lo)*.5;
        float z=depth[edge(int2(from+delta*mid))];
        if(z>0 && z<rcp(lerp(iz0,iz1,mid))) hi=mid;
        else lo=mid;
    }
    float2 hit=from+delta*hi;
    int2 q=edge(int2(hit));
    float z=depth[q];
    float dz=abs(rcp(lerp(iz0,iz1,hi))-z);
    // Allow for one projected pixel in depth at grazing hits. Reject
    // discontinuities instead of treating the foreground as a mirror.
    float tolerance=1.5+.018*z+min(.038*z,z*z/(viewport.y*72));
    if(z<=0 || dz>tolerance || dot(unpack(q),dir)>-.012) return 0;
    float2 edgeFade=min(hit,viewport.xy-hit)/viewport.xy;
    float fade=smoothstep(0,.055,min(edgeFade.x,edgeFade.y))*smoothstep(4,22,span*hi);
    float dist=length(viewPos(q)-origin);
    fade*=(1-smoothstep(950,1600,dist))*(1-smoothstep(tolerance*.62,tolerance,dz));
    float radius=clamp((1-gloss)*(1-gloss)*viewport.y*.040*dist/max(z,1),.65,viewport.y*.025);
    float2 u=float2(radius,0),v=float2(0,radius*.66);
    float3 color=hitLight(hit)*4;
    color+=2*(hitLight(hit+u)+hitLight(hit-u)+hitLight(hit+v)+hitLight(hit-v));
    color+=hitLight(hit+u+v)+hitLight(hit+u-v)+hitLight(hit-u+v)+hitLight(hit-u-v);
    color*=1./16;
    float y=dot(color,float3(.2126,.7152,.0722));
    float fresnel=.082+.67*pow(1-facing,4);
    float weight=material*(.29+.71*gloss)*fresnel*fade*strength;
    // Prioritize reflected light over dark diffuse walls.
    color*=.50+1.85*smoothstep(.12,1.3,max(y,.62*max(color.r,max(color.g,color.b))));
    return float4(min(color*weight,2.5),1);
}


struct GridLamp {float4 position,energy,axis,lo,hi,extra;};
cbuffer LightSettings : register(b3){
    float4 lightingInfo,tileParams,lightEffects;
    GridLamp lamps[96];
};
// Diffuse one-bounce gather in view space. Source surfaces have to face
// the receiver. Reject discontinuities, long paths and occluded pairs.
float3 GatherDiffuse(int2 p,float3 v,float3 n){
    float3 diffuse=0;
    float2 stepDir=float2(.80,.60);
    float radius=clamp(55*viewport.w*viewport.y/v.z,6,120);
    [loop]for(int k=0;k<14;k++){
        stepDir=float2(-.73737*stepDir.x-.67549*stepDir.y,.67549*stepDir.x-.73737*stepDir.y);
        float scale=(k+1)/14.;
        int2 q=p+int2(round(stepDir*(2+scale*scale*radius)));
        if(any(q!=edge(q)))continue;
        float3 samplePos=viewPos(q);
        float3 d=samplePos-v;
        float len2=dot(d,d);
        if(len2<1 || len2>16384 || samplePos.z<=0)continue;
        float3 L=d*rsqrt(len2);
        float weight=saturate(dot(n,L)-.025)*saturate(dot(unpack(q),-L));
        if(weight<=0)continue;
        float mid=depth[(q+p)>>1];
        if(mid>0 && mid+3<2*samplePos.z*v.z/(samplePos.z+v.z))continue;
        diffuse+=min(hitLight(q),2)*weight*(1-smoothstep(900,16384,len2));
    }
    return min(diffuse*(1./8.)*sqrt(saturate(src[p].rgb+.02)),.21);
}
float Contact(int2 p,float3 origin,float3 n){
    float best=0;
    float3 towards=0;
    [loop]for(int i=0;i<min(8,(int)lightingInfo.y);++i){
        GridLamp l=lamps[i];
        if(((int)l.lo.w&1)!=0)continue;
        float4 proj=mul(currentVP,float4(l.position.xyz,1));
        float3 delta=float3(proj.xy/viewport.zw,proj.w)-origin;
        float d2=dot(delta,delta);
        float radius=l.position.w;
        if(d2<4 || d2>=radius*radius)continue;
        float3 L=delta*rsqrt(d2);
        float score=saturate(dot(n,L))*dot(l.energy.rgb,float3(.3,.6,.1))*saturate(1-d2/(radius*radius))/(1+d2*.00025);
        if(score>best){best=score;towards=L*min(48,sqrt(d2)*.95);}
    }
    if(best<.001)return 0;
    float blocked=0;
    [unroll]for(int j=1;j<=9;++j){
        float t=j/9.;
        float3 ray=origin+n*.55+towards*t*t;
        if(ray.z<=1)break;
        float2 uv=ray.xy*viewport.zw/ray.z*float2(.5,-.5)+.5;
        if(any(uv<0)||any(uv>=1))break;
        int2 q=edge(int2(uv*viewport.xy));
        float z=depth[q];
        if(z<=0||all(q==p))continue;
        float gap=ray.z-z;
        float bias=.3+.001*ray.z;
        float occ=smoothstep(bias,bias+1.5,gap)*(1-smoothstep(3,10,gap));
        blocked=max(blocked,occ*(1-.6*t));
    }
    return .62*blocked*smoothstep(.001,.06,best);
}
float4 TraceGloss(float4 sv:SV_Position):SV_Target {
    int2 p=edge(int2(sv.xy*2));
    float3 v=viewPos(p);
    if(v.z<=1 || v.z>2200)return 0;
    float3 n=unpack(p);
    float3 rgb=0;
    if(strength>0)rgb=TraceSpec(sv).rgb*lerp(.48,1.,smoothstep(.07,.35,materialGloss[p]));
    float occlusion=0;
    if(lightingInfo.x>.5){
        if(lightEffects.y>0)rgb+=GatherDiffuse(p,v,n);
        if(lightEffects.x>0)occlusion=Contact(p,v,n);
    }
    return float4(rgb,occlusion);
}

// ---> Chest-Software
