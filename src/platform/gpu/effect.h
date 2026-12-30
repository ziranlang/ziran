#ifndef ZIRAN_GPU_EFFECT_H
#define ZIRAN_GPU_EFFECT_H
#include "../../ui/effect.h"

/* A layer's effect as a shader. DATA: the kind, a mode and a mipmap, the area that the
 * layer has drawn, a deviation and a way in parts of the texture, a color, and from 4
 * on the rows of a matrix with their fifth numbers in 8. The rules of blending are
 * those of Compositing and Blending Level 1. The CPU has the same ones in effect_cpu.h.
 */
static const char *const gpu_effect_shader =
    "uniform sampler2D under;"
    "vec4 layer(vec2 p){return p.x>=data[1].x&&p.y>=data[1].y&&p.x<=data[1].z&&"
    "p.y<=data[1].w?texture(image,p):vec4(0.);}"
    /* Samples lie half a deviation apart. The mipmap in data[0].z holds what is between
     * them, so that a sharp edge doesn't show in steps. */
    "vec4 near(vec2 p){return p.x>=data[1].x&&p.y>=data[1].y&&p.x<=data[1].z&&"
    "p.y<=data[1].w?textureLod(image,p,data[0].z):vec4(0.);}"
    "vec4 soft(vec2 p){if(data[2].x<=0.)return layer(p);vec4 sum=vec4(0.);float "
    "all=0.;for(int y=-6;y<=6;y++)for(int x=-6;x<=6;x++){float "
    "w=exp(-float(x*x+y*y)*.125);sum+=w*near(p+vec2(x,y)*.5*data[2].xy);all+=w;}"
    "return sum/all;}"
    "float lum(vec3 c){return dot(c,vec3(.3,.59,.11));}"
    "float sat(vec3 c){return max(c.r,max(c.g,c.b))-min(c.r,min(c.g,c.b));}"
    "vec3 withLum(vec3 c,float l){c+=l-lum(c);float n=min(c.r,min(c.g,c.b)),"
    "x=max(c.r,max(c.g,c.b));if(n<0.)c=l+(c-l)*l/(l-n);"
    "if(x>1.)c=l+(c-l)*(1.-l)/(x-l);return c;}"
    "vec3 withSat(vec3 c,float s){float n=min(c.r,min(c.g,c.b)),d=sat(c);"
    "return d>0.?(c-n)*s/d:vec3(0.);}"
    "vec3 hard(vec3 b,vec3 s){return "
    "mix(2.*b*s,1.-2.*(1.-b)*(1.-s),step(.5,s));}"
    "float dodge(float b,float s){return b<=0.?0.:s>=1.?1.:min(1.,b/(1.-s));}"
    "float burn(float b,float s){return b>=1.?1.:s<=0.?0.:1.-min(1.,(1.-b)/s);}"
    "float gentle(float b,float s){if(s<=.5)return b-(1.-2.*s)*b*(1.-b);float "
    "d=b<=.25?((16.*b-12.)*b+4.)*b:sqrt(b);return b+(2.*s-1.)*(d-b);}"
    "vec3 blend(int m,vec3 b,vec3 s){"
    "if(m==1)return b*s;if(m==2)return b+s-b*s;if(m==3)return hard(s,b);"
    "if(m==4)return min(b,s);if(m==5)return max(b,s);"
    "if(m==6)return vec3(dodge(b.r,s.r),dodge(b.g,s.g),dodge(b.b,s.b));"
    "if(m==7)return vec3(burn(b.r,s.r),burn(b.g,s.g),burn(b.b,s.b));"
    "if(m==8)return hard(b,s);"
    "if(m==9)return vec3(gentle(b.r,s.r),gentle(b.g,s.g),gentle(b.b,s.b));"
    "if(m==10)return abs(b-s);if(m==11)return b+s-2.*b*s;"
    "if(m==12)return withLum(withSat(s,sat(b)),lum(b));"
    "if(m==13)return withLum(withSat(b,sat(s)),lum(b));"
    "if(m==14)return withLum(s,lum(b));if(m==15)return withLum(b,lum(s));return s;}"
    "vec4 shade(vec2 uv,vec2 extent){int kind=int(data[0].x);"
    "if(kind==2)return soft(uv);vec4 c=layer(uv);"
    "if(kind==3){float a=soft(uv-data[2].zw).a*data[3].a;"
    "return c+vec4(data[3].rgb*a,a)*(1.-c.a);}"
    "vec3 own=c.a>0.?c.rgb/c.a:vec3(0.);"
    "if(kind==1){vec4 "
    "v=vec4(own,c.a);v=clamp(vec4(dot(data[4],v),dot(data[5],v),dot(data[6],v),"
    "dot(data[7],v))+data[8],0.,1.);return vec4(v.rgb*v.a,v.a);}"
    "vec4 b=texture(under,uv);int mode=int(data[0].y);"
    /* The renderer adds what is below times 1 - alpha. */
    "if(mode==16)return vec4(min(c.rgb+b.rgb,1.)-b.rgb*(1.-c.a),c.a);"
    "vec3 below=b.a>0.?b.rgb/b.a:vec3(0.);"
    "return vec4(c.a*mix(own,clamp(blend(mode,below,own),0.,1.),b.a),c.a);}";
#endif
