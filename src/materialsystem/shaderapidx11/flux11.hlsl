// Copyright (c) 2026 Chest-Software (REKISX)
// SPDX-License-Identifier: LicenseRef-MITNC-1.0
cbuffer Params : register(b0) {
 uint W,H,mode,flags; // bit 0 motion, bit 1 masks
 uint seed,frame,hidden,phase;
 uint OW,OH,sharp,reserved;
};
Texture2D<float4> A:register(t0), B:register(t1), aux:register(t2);
Texture2D<float4> fullHUD:register(t5);
Texture2D<float4> field:register(t3);
StructuredBuffer<float4> weights:register(t4);
SamplerState linearClamp:register(s0);
RWTexture2D<float4> flow:register(u0), result:register(u1);
RWTexture2D<float4> prev:register(u2), curr:register(u3), meta:register(u4), truth:register(u5);
RWStructuredBuffer<float4> samples:register(u6);
float2 uv(float2 p){return (p+.5)/float2(W,H);}
float3 a(float2 p){return A.SampleLevel(linearClamp,uv(p),0).rgb;}
float3 b(float2 p){return B.SampleLevel(linearClamp,uv(p),0).rgb;}
float diff(float3 x,float3 y){return dot(abs(x-y),float3(.25,.5,.25));}
float cost(float2 p,float2 d){
 float2 x=p-d,y=p+d;
 float e=diff(a(x),b(y));
 float2 k=float2(2,1);
 e+=diff(a(x+k),b(y+k))+diff(a(x-k),b(y-k));
 if(mode==2){k=float2(-1,3);e+=diff(a(x+k),b(y+k))+diff(a(x-k),b(y-k));}
 return e/(mode==2?5:3)+.00018*dot(abs(d),float2(1,1));
}
void test(float2 p,float2 d,inout float2 best,inout float score){
 float c=cost(p,d);if(c<score){score=c;best=d;}
}
[numthreads(8,8,1)]
void Estimate(uint2 id:SV_DispatchThreadID){
 uint tile=mode==0?8:4;
 if(any(id*tile>=uint2(W,H)))return;
 float2 p=id*tile+(tile-1)*.5;
 float2 d=0;float s=cost(p,d),base=s;
 if(flags&1){
  float2 v=aux.SampleLevel(linearClamp,uv(p),0).xy*.5;
  test(p,v,d,s);
  test(p,aux.SampleLevel(linearClamp,uv(p+v),0).xy*.5,d,s);
 }
 if(s>.003){
  [loop]for(float step=4;step>= (mode==2?.5:1);step*=.5){
   float2 q=d;
   test(p,q+float2(step,0),d,s);test(p,q-float2(step,0),d,s);
   test(p,q+float2(0,step),d,s);test(p,q-float2(0,step),d,s);
   if(mode){test(p,q+step,d,s);test(p,q-step,d,s);
    test(p,q+float2(step,-step),d,s);test(p,q-float2(step,-step),d,s);}
  }
 }
 flow[id]=float4(d,s,base);
}
#ifdef I8
uint pack8(float4 f){
 uint4 v=uint4(int4(round(clamp(f,-1,1)*127)))&255;
 return v.x|(v.y<<8)|(v.z<<16)|(v.w<<24);
}
#endif
float4 infer(float4 x,float4 y){
 float4 z=weights[0];
 #ifdef I8
 uint X=pack8(x),Y=pack8(y);
 #endif
 [loop]for(uint i=0;i<hidden;i++){
  uint j=1+i*4;
  float4 bias=weights[j+2];
  #ifdef I8
  int sum=dot4add_i8packed(X,asuint(weights[j].x),0);
  sum=dot4add_i8packed(Y,asuint(weights[j+1].x),sum);
  float h=sum*bias.y+bias.x;
  #elif defined(HALF)
  float h=dot(half4(x),half4(weights[j]))+dot(half4(y),half4(weights[j+1]))+bias.x;
  #else
  float h=dot(x,weights[j])+dot(y,weights[j+1])+bias.x;
  #endif
  z+=max(0,h)*weights[j+3];
 }
 float4 r=exp2(clamp(z,-12,12)*1.442695);
 return r/dot(r,float4(1,1,1,1));
}
[numthreads(8,8,1)]
void Resolve(uint2 id:SV_DispatchThreadID){
 if(any(id>=uint2(W,H)))return;
 float t=phase*.25;float2 p=id;uint tile=mode==0?8:4;
 float4 f=field.Load(int3(id/tile,0));
 float3 l=a(p-2*t*f.xy),r=b(p+2*(1-t)*f.xy),u=A[id].rgb,v=B[id].rgb;
  if(mode==2 && diff(l,r)>.025){
  int2 neighbor=clamp(int2(id/tile)+int2((id%4)>=2)*2-1,0,int2((uint2(W,H)-1)/tile));
  float4 g=field.Load(int3(neighbor,0));
  float3 gl=a(p-2*t*g.xy),gr=b(p+2*(1-t)*g.xy);
  if(diff(gl,gr)+.2*g.z<diff(l,r)+.2*f.z){f=g;l=gl;r=gr;}
 }
 float2 mask=0;
 if(flags&2)mask=aux[id].zw;
 float4 x=saturate(float4(diff(l,r),diff(u,v),f.z,f.w)*4);
 float4 y=saturate(float4(diff(l,u)*3,diff(r,v)*3,(flags&1)?length(aux.Load(int3(clamp(round(p+2*(1-t)*f.xy),0,float2(W-1,H-1)),0)).xy*.5-f.xy)*.25:.5,mask.x));
 #ifdef TRAIN
 uint j=(id.y*W+id.x)*7;
 samples[j]=x;samples[j+1]=y;samples[j+2]=float4(l,1);samples[j+3]=float4(r,1);
 samples[j+4]=float4(u,1);samples[j+5]=float4(v,1);samples[j+6]=truth[id];
 #else
 float4 w=float4(.5,.5,0,0);
 if(hidden)w=infer(x,y);
 w*=float4(1-t,t,1-t,t);w/=dot(w,float4(1,1,1,1));
 float3 c=l*w.x+r*w.y+u*w.z+v*w.w;
 c=lerp(c,v,mask.y);
 if(reserved){float3 hud=fullHUD[id].rgb;c=lerp(c,hud,saturate(diff(hud,v)*120));}
 result[id]=float4(c,1);
 #endif
}
// A = synthesized low-res frame, B = current, aux = previous
float3 tap(int2 p){
 int2 q=clamp(p,0,int2(W,H)-1);
 if(phase==4)return B[q].rgb;
 if(phase==0)return aux[q].rgb;
 return A[q].rgb;
}
[numthreads(8,8,1)]
void Upscale(uint2 id:SV_DispatchThreadID){
 if(any(id>=uint2(OW,OH)))return;
 float2 pos=(id+.5)*float2(W,H)/float2(OW,OH)-.5;
 int2 q=int2(floor(pos+.5));
 float2 t=abs(pos-q);
 int2 dx=int2(pos.x>=q.x?1:-1,0),dy=int2(0,pos.y>=q.y?1:-1);
 float3 c=tap(q),h=tap(q+dx),v=tap(q+dy),d=tap(q+dx+dy);
 float3 l=tap(q-dx),u=tap(q-dy);
 float3 base=lerp(lerp(c,h,t.x),lerp(v,d,t.x),t.y);
 float3 low=min(min(c,h),min(v,d)),high=max(max(c,h),max(v,d));
 float3 edge=c-(h+v+l+u)*.25;
 float3 crisp=clamp(base+.7*edge,low,high);
 float gx=diff(h,c),gy=diff(v,c);
 float3 along= gx>gy?lerp(c,v,t.y):lerp(c,h,t.x);
 bool synth=phase>0&&phase<4;
 if(synth) along=clamp(base-.55*edge,low,high);
 float4 x=saturate(float4(t*2,gx*4,gy*4));
 float4 y=saturate(float4(diff(c,l),diff(c,u),diff(c,d),synth?.25:0)*4);
 #ifdef UPTRAIN
 uint j=(id.y*OW+id.x)*7;
 float4 m;
 samples[j]=x;samples[j+1]=y;samples[j+2]=float4(base,1);samples[j+3]=float4(crisp,1);
 samples[j+4]=float4(c,1);samples[j+5]=float4(along,1);
 samples[j+6]=float4(scene(pos,phase*.5-1,m),1);
 #else
 float3 color=base;
 if(hidden){
  float4 w=infer(x,y);
  color=w.x*base+w.y*crisp+w.z*c+w.w*along;
  float contrast=diff(high,low);
  float gain=(synth?.25:.55)*saturate(sharp*.01)*saturate(contrast*20)*(1-saturate(contrast*1.7));
  color=clamp(color+gain*edge,low,high);
 }
 result[id]=float4(color,1);
 #endif
}

