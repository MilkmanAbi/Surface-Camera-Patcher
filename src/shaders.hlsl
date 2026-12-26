// All denoising happens on the raw sensor data, before colour. Half-size image, 4 channels = B,G,G,R of each 2x2 block.
cbuffer P:register(b0){ float K,Rd,Ratio,Nmax; float Lo,Hi,Spat,Step; float WbR,WbB,Gain,View; float First,Level,Black,Grain; float ColS,Calm,Speck,Contrast; float Sat,Sharp,Flip,ShowRaw; };
SamplerState Lin:register(s0);
static const int2 S=int2(960,540);
int2 cl(int2 p){p=abs(p);return S-1-abs(S-1-p);}          // mirror at the edges
float4 var(float4 s){return Rd*Rd+K*max(s,0);}           // sensor noise model: read noise + photon noise
#ifdef UNPACK
ByteAddressBuffer Raw:register(t0); RWTexture2D<float4> O:register(u0);
uint by(uint o){return (Raw.Load(o&~3u)>>((o&3)*8))&255;}
float px(uint x,uint y){uint o=y*2400+(x>>2)*5;return float((by(o+(x&3))<<2)|((by(o+4)>>((x&3)*2))&3))-Black;}
[numthreads(8,8,1)] void main(uint3 i:SV_DispatchThreadID){uint2 p=i.xy*2;O[i.xy]=float4(px(p.x,p.y),px(p.x+1,p.y),px(p.x,p.y+1),px(p.x+1,p.y+1));}
#endif
#ifdef DIFF
// difference to the running average, in units of its own expected noise
Texture2D<float4> Cur:register(t0),Hist:register(t1); Texture2D<float> N:register(t2); RWTexture2D<float4> O:register(u0);
[numthreads(8,8,1)] void main(uint3 i:SV_DispatchThreadID){int2 p=i.xy;float4 h=0;[loop]for(int y=-1;y<=1;y++)[loop]for(int x=-1;x<=1;x++)h+=Hist[cl(p+int2(x,y))];
 float n=max(N[p],1);float4 v=var(h/9*Ratio)*(1+1/n);O[i.xy]=clamp((Cur[p]-Hist[p]*Ratio)/sqrt(v),-3.5,3.5);} // one wild pixel is not motion
#endif
#ifdef BLURZ
Texture2D<float4> I:register(t0); RWTexture2D<float4> O:register(u0);
static const float g[4]={.2706,.2167,.1113,.0366};
[numthreads(8,8,1)] void main(uint3 i:SV_DispatchThreadID){int s=(int)Step;float4 a=0;[loop]for(int y=-3;y<=3;y++)[loop]for(int x=-3;x<=3;x++)a+=I[cl(int2(i.xy)+int2(x,y)*s)]*g[abs(x)]*g[abs(y)];O[i.xy]=a;}
#endif
#ifdef ACCUM
Texture2D<float4> Cur:register(t0),Hist:register(t1); Texture2D<float> N:register(t2); Texture2D<float4> Z1:register(t3),Z2:register(t4),Z3:register(t5);
RWTexture2D<float4> O:register(u0); RWTexture2D<float> ON:register(u1);
// sum of squared blur weights, so each test has variance 1 when nothing moves
static const float3 NV=float3(1/.03787,1/.003823,1/.0005176);
float test(int2 p){float4 a=Z1[p],b=Z2[p],c=Z3[p];return max(max(dot(a,a)*NV.x,dot(b,b)*NV.y),dot(c,c)*NV.z)*.25;}
[numthreads(8,8,1)] void main(uint3 i:SV_DispatchThreadID){int2 p=i.xy;float m=0;[loop]for(int y=-1;y<=1;y++)[loop]for(int x=-1;x<=1;x++)m=max(m,test(cl(p+int2(x,y)*2)));
 float n=min(N[p],Nmax-1)*(1-smoothstep(Lo,Hi,m));if(First>0)n=0;
 O[i.xy]=(Hist[p]*Ratio*n+Cur[p])/(n+1);ON[i.xy]=n+1;}
#endif
#ifdef PREP
Texture2D<float4> H:register(t0); Texture2D<float> N:register(t1); RWTexture2D<float4> O:register(u0); RWTexture2D<float4> V:register(u1);
[numthreads(8,8,1)] void main(uint3 i:SV_DispatchThreadID){int2 p=i.xy;float4 a=0;[loop]for(int y=-2;y<=2;y++)[loop]for(int x=-2;x<=2;x++)a+=H[cl(p+int2(x,y))];float4 v=var(a/25)/N[p],lo=1e9,hi=-1e9;
 // single stray dots: pull back to the range of the neighbours (plus what noise allows)
 [loop]for(int j=-1;j<=1;j++)[loop]for(int k=-1;k<=1;k++)if(j||k){float4 q=H[cl(p+int2(k,j))];lo=min(lo,q);hi=max(hi,q);}
 O[i.xy]=clamp(H[p],lo-sqrt(v)*.5,hi+sqrt(v)*.5);float m=dot(v,.25);V[i.xy]=float4(m*.25,m*.75,0,0);}
#endif
#ifdef ATROUS
// edge-aware smoothing within the current picture. Brightness (detail) and colour are handled apart:
// detail is smoothed gently, colour noise is smoothed much harder. V.x = brightness noise, V.y = colour noise
Texture2D<float4> I:register(t0),V:register(t1); RWTexture2D<float4> O:register(u0),OV:register(u1);
static const float k[3]={.375,.25,.0625};
float4 gd(int2 p){float4 a=0;[unroll]for(int y=-1;y<=1;y++)[unroll]for(int x=-1;x<=1;x++)a+=I[cl(p+int2(x,y))]*(x?1:2)*(y?1:2);return a/16;}
[numthreads(8,8,1)] void main(uint3 i:SV_DispatchThreadID){int2 p=i.xy;int s=(int)Step;float4 c=gd(p);float2 vc=V[p].xy;float cy=dot(c,.25);float4 cc=c-cy;float gv=Level>0?.5:.1406;
 float ay=0,wy=0,wc=0;float4 ac=0;float2 av=0;[loop]for(int y=-2;y<=2;y++)[loop]for(int x=-2;x<=2;x++){int2 q=cl(p+int2(x,y)*s);float2 vq=V[q].xy;float4 g=gd(q),v=I[q];float gy=dot(g,.25),vy=dot(v,.25);float4 e=g-gy-cc;
  bool z=x==0&&y==0;float l=(gy-cy)*(gy-cy)/max((vc.x+vq.x)*gv,1e-6),t=dot(e,e)/max(4*(vc.y+vq.y)*gv,1e-6);float kk=k[abs(x)]*k[abs(y)];
  float a=kk*(z?1:exp(-.5*max(l-.5,0)/max(Spat,1e-3))*exp(-.25*max(t-1,0)/max(ColS,1e-3))),b=kk*(z?1:exp(-.12*max(l-1,0)/max(ColS,1e-3))*exp(-.25*max(t-1.5,0)/max(ColS,1e-3)));
  ay+=vy*a;wy+=a;ac+=(v-vy)*b;wc+=b;av+=vq*float2(a*a,b*b);}
 O[i.xy]=ay/wy+ac/wc;OV[i.xy]=float4(av/float2(wy*wy,wc*wc),0,0);}
#endif
#ifdef GRAIN
// put a little of the real grain back so smooth areas do not turn into flat patches
Texture2D<float4> H:register(t0),I:register(t1); RWTexture2D<float4> O:register(u0);
[numthreads(8,8,1)] void main(uint3 i:SV_DispatchThreadID){int2 p=i.xy;O[i.xy]=I[p]+(dot(H[p],.25)-dot(I[p],.25))*Grain;}
#endif
#ifdef DEVELOP
Texture2D<float4> A:register(t0),B:register(t1); Texture2D<float> N:register(t2); RWTexture2D<float4> Out:register(u0);
float m(bool r,int2 q){q=clamp(q,0,int2(1919,1079));q=int2(q.x,q.y);float4 v=r?A[q>>1]:B[q>>1];int c=(q.x&1)+2*(q.y&1);return v[c];}
// Malvar-He-Cutler demosaic
float3 cam(bool r,int2 q){float c=m(r,q);float n1=m(r,q+int2(0,-1)),s1=m(r,q+int2(0,1)),w1=m(r,q+int2(-1,0)),e1=m(r,q+int2(1,0));
 float n2=m(r,q+int2(0,-2)),s2=m(r,q+int2(0,2)),w2=m(r,q+int2(-2,0)),e2=m(r,q+int2(2,0));
 float d=m(r,q+int2(-1,-1))+m(r,q+int2(1,-1))+m(r,q+int2(-1,1))+m(r,q+int2(1,1));
 int t=(q.x&1)+2*(q.y&1);if(t==0||t==3){float g=(4*c+2*(n1+s1+w1+e1)-(n2+s2+w2+e2))/8;float o=(6*c+2*d-1.5*(n2+s2+w2+e2))/8;return t==3?float3(c,g,o):float3(o,g,c);}
 float h=(5*c+4*(w1+e1)-(w2+e2)-d+.5*(n2+s2))/8,v=(5*c+4*(n1+s1)-(n2+s2)-d+.5*(w2+e2))/8;return t==1?float3(v,c,h):float3(h,c,v);}
float3 dev(float3 c){c*=float3(WbR,1,WbB)/959;c=min(c,min(1,min(WbR,WbB))); // a maxed-out sensor is white, not pink
 float3 o=float3(dot(c,float3(1.668,-.6047,-.0633)),dot(c,float3(-.4641,1.6539,-.1899)),dot(c,float3(-.0633,-.7242,1.7875)));
 o=max(o*Gain,0);float l=max(max(o.r,o.g),o.b);float w=clamp(Gain,.7,3);o*=(1+l/(w*w))/(1+l); // sensor maximum lands on white
 o=pow(saturate(o),1/2.2);o=lerp(o,o*o*(3-2*o),Contrast);return saturate(lerp(dot(o,float3(.2126,.7152,.0722)),o,Sat));} // soft highlights, then contrast
// where there is too little light to know the colour, fade towards grey instead of inventing blotches
float4 calm(bool r,int2 q){float3 c=cam(r,q);if(r)return float4(c,0);int2 p=q>>1;float l=0,n=0;[unroll]for(int y=-2;y<=2;y++)[unroll]for(int x=-2;x<=2;x++){l+=dot(B[cl(p+int2(x,y))],.25);n+=1/max(N[cl(p+int2(x,y)*2)],1);}
 l=max(l/25,0);n/=25;float sat=l*l/(l*l+Calm*(Rd*Rd+K*l)*n+1e-4);
 // same for brightness: a lone dark dot below the noise level is pulled to its surroundings
 float keep=l*l/(l*l+Speck*(Rd*Rd+K*l)*n+1e-4);c+=(l-dot(c,float3(.25,.5,.25)))*(1-keep);float3 g=float3(1/WbR,1,1/WbB)*dot(c*float3(WbR,1,WbB),float3(.25,.6,.15));float s2=l*l/(l*l+60*(Rd*Rd+K*l)*n+1e-4);return float4(lerp(g,c,sat),s2);} // a: how far above the noise this spot is
[numthreads(8,8,1)] void main(uint3 i:SV_DispatchThreadID){float4 c=calm(ShowRaw>0,int2(i.xy));Out[i.xy]=float4(dev(c.rgb),c.a);}
#endif
#ifdef FINISH
// sharpen, flip, scale and convert to the video format apps expect (NV12, BT.709, limited range)
Texture2D<float4> I:register(t0); RWTexture2D<float> Y:register(u0); RWTexture2D<float2> C:register(u1); cbuffer Q:register(b1){ float2 Size,Pq; };
static const float3 LU=float3(.2126,.7152,.0722);
float4 at(float2 u){return I.SampleLevel(Lin,u,0);}
// Catmull-Rom in 9 linear taps, kept inside the range of the nearest pixels so edges get no halos. Only for enlarging.
float3 cubic(float2 u){float2 sz=float2(1920,1080),p=u*sz,c=floor(p-.5)+.5,f=p-c,w0=f*(-.5+f*(1-.5*f)),w1=1+f*f*(-2.5+1.5*f),w2=f*(.5+f*(2-1.5*f)),w3=f*f*(-.5+.5*f),w12=w1+w2;float2 a=(c-1)/sz,b=(c+w2/w12)/sz,d=(c+2)/sz;
 float3 r=(at(float2(a.x,a.y)).rgb*w0.x+at(float2(b.x,a.y)).rgb*w12.x+at(float2(d.x,a.y)).rgb*w3.x)*w0.y+(at(float2(a.x,b.y)).rgb*w0.x+at(b).rgb*w12.x+at(float2(d.x,b.y)).rgb*w3.x)*w12.y+(at(float2(a.x,d.y)).rgb*w0.x+at(float2(b.x,d.y)).rgb*w12.x+at(float2(d.x,d.y)).rgb*w3.x)*w3.y;
 int2 q=int2(c-.5);float3 lo=1,hi=0;[unroll]for(int y=0;y<2;y++)[unroll]for(int x=0;x<2;x++){float3 v=I[clamp(q+int2(x,y),0,int2(1919,1079))].rgb;lo=min(lo,v);hi=max(hi,v);}return clamp(r,lo,hi);}
float3 pix(float2 u){if(Flip>0)u.x=1-u.x;float4 o=at(u);float3 c=Size.x>1920?cubic(u):o.rgb;if(Sharp>0){
  // undo a little lens blur in brightness only: difference to a small and a wider blur, less where noise is near, and hardly past the neighbours.
  // n has no one-pixel checker pattern in it, so that is not sharpened along
  float2 d=float2(1/1920.,1/1080.);float y0=dot(c,LU),lo=y0,hi=y0,n=0,f=0;[unroll]for(int y=-1;y<=1;y++)[unroll]for(int x=-1;x<=1;x++)if(x||y){float v=dot(at(u+float2(x,y)*d).rgb,LU);lo=min(lo,v);hi=max(hi,v);n+=v*((x&&y)?.0625:.125);}
  n+=y0*.25;f=(dot(at(u+float2(2,0)*d).rgb,LU)+dot(at(u-float2(2,0)*d).rgb,LU)+dot(at(u+float2(0,2)*d).rgb,LU)+dot(at(u-float2(0,2)*d).rgb,LU))*.25;
  float r=hi-lo,e=((n-f)*3.4+(y0-n)*.5*o.a)*Sharp*o.a,t=clamp(y0+e,lo-r*.12,hi+r*.12);c=saturate(c+(t-y0));}return c;}
[numthreads(8,8,1)] void main(uint3 i:SV_DispatchThreadID){float3 s=0;[unroll]for(int y=0;y<2;y++)[unroll]for(int x=0;x<2;x++){int2 p=i.xy*2+int2(x,y);float3 c=pix((p+.5)/Size);s+=c*.25;Y[p]=(16+219*dot(c,float3(.2126,.7152,.0722)))/255;}
 float l=dot(s,float3(.2126,.7152,.0722));C[i.xy]=(128+224*float2((s.b-l)/1.8556,(s.r-l)/1.5748))/255;}
#endif
