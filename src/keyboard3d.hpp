#pragma once
#include "draw.hpp"
#include "keys.hpp"
#include <array>
#include <cstdint>
#include <vector>

// The mesh uses one switch pitch as the unit. X runs across the keyboard,
// Y runs toward the user and Z is the height above the aluminium plate.
namespace ui::board {
constexpr Rect viewport{24,102,1056,340};
constexpr int width=2112, height=680;
constexpr float midX=11.37f, midY=3.18f;
struct Point { float x,y,z; };
struct Camera {
    int degrees;
    float c,s;
    explicit Camera(int angle=24): degrees(angle), c(std::cos(angle*.017453293f)),
        s(std::sin(angle*.017453293f)) {}
    Point project(float x,float y,float z) const {
        x-=midX; y-=midY;
        const float depth=y*s+z*c;
        const float scale=44.1f*(1-.055f*s)/(1-depth*s/30.f);
        return {552+x*scale,272+(y*c-z*s)*scale,depth};
    }
    Rect projectRect(float x,float y,float w,float h,float z) const {
        const auto center=project(x,y,z);
        const float dx=project(x+w/2,y,z).x-center.x;
        const float dy=project(x,y+h/2,z).y-center.y;
        return {center.x-dx,center.y-dy,2*dx,2*dy};
    }
};
struct Cap {
    float x,y,w,h,z,tilt;
    explicit Cap(const keys::Key& k) : x(k.x+k.w/2),y(k.y+k.h/2),w(k.w),h(k.h) {
        const int row=int(k.y);
        constexpr float profile[]={.77f,.75f,.686f,.65f,.67f,.72f};
        constexpr float slopes[]={-.08f,-.08f,-.045f,.005f,.06f,.105f};
        z=profile[row]; tilt=h>1?0:slopes[row];
    }
    Rect face(const Camera& camera) const {
        return camera.projectRect(x,y,w-.29f,h-.235f,z-.013f);
    }
};
struct RGB {
    float r,g,b;
    RGB operator+(RGB v) const { return {r+v.r,g+v.g,b+v.b}; }
    RGB operator*(float f) const { return {r*f,g*f,b*f}; }
    unsigned pack() const {
        auto channel=[](float f){ return unsigned(std::clamp(f,0.f,255.f)); };
        return 0xff000000u|(channel(r)<<16)|(channel(g)<<8)|channel(b);
    }
};
struct Vertex { Point p; RGB rgb; };

// Render to a supersampled depth buffer once per camera change. The ID
// buffer survives resolve so hit testing and tinting follow visible surfaces.
class Raster {
    static constexpr int W=2*width,H=2*height;
    std::vector<float> z;
    std::vector<unsigned> pixels;
    std::vector<uint16_t> owner;
    Camera cam;
    int code=0;
    Vertex vertex(float x,float y,float h,RGB color) const {
        auto p=cam.project(x,y,h);
        p.x=(p.x-viewport.x)*4-.5f;
        p.y=(p.y-viewport.y)*4-.5f;
        return {p,color};
    }
    void tri(Vertex a,Vertex b,Vertex c) {
        float ux=b.p.x-a.p.x,uy=b.p.y-a.p.y,vx=c.p.x-a.p.x,vy=c.p.y-a.p.y;
        float det=ux*vy-uy*vx;
        if (std::abs(det)<.0001f) return;
        const int x0=std::max(0,int(std::min({a.p.x,b.p.x,c.p.x})));
        const int x1=std::min(W-1,int(std::max({a.p.x,b.p.x,c.p.x})));
        const int y0=std::max(0,int(std::min({a.p.y,b.p.y,c.p.y})));
        const int y1=std::min(H-1,int(std::max({a.p.y,b.p.y,c.p.y})));
        ux/=det; uy/=det; vx/=det; vy/=det;
        for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
            float u=(x-a.p.x)*vy-(y-a.p.y)*vx;
            float v=(y-a.p.y)*ux-(x-a.p.x)*uy;
            if (u<-.00001f || v<-.00001f || u+v>1.00001f) continue;
            const float t=1-u-v;
            int idx=y*W+x;
            const float depth=t*a.p.z+u*b.p.z+v*c.p.z;
            if (depth<=z[idx]) continue;
            owner[idx]=uint16_t(code);
            pixels[idx]=(a.rgb*t+b.rgb*u+c.rgb*v).pack();
            z[idx]=depth;
        }
    }
    void quad(Vertex a,Vertex b,Vertex c,Vertex d) { tri(a,b,c); tri(a,c,d); }
    using Ring=std::array<Vertex,28>;
    template<class VertexFn>
    Ring section(float w,float h,float r,VertexFn make) {
        Ring ring;
        for(int i=0;i<4;i++) for(int j=0;j<=6;j++) {
            float angle=(i-1+j/6.f)*1.570796327f;
            float nx=std::cos(angle),ny=std::sin(angle);
            float x=(i<2?1:-1)*(w/2-r)+r*nx;
            float y=(i==1 || i==2?1:-1)*(h/2-r)+r*ny;
            ring[i*7+j]=make(x,y,nx,ny);
        }
        return ring;
    }
    void join(const Ring& a,const Ring& b) {
        for(size_t i=0;i<a.size();i++) {
            size_t j=(i+1)%a.size();
            quad(a[i],a[j],b[j],b[i]);
        }
    }
    void fill(const Ring& ring, Vertex center) {
        for(size_t i=0;i<ring.size();++i) tri(center,ring[i],ring[(i+1)%ring.size()]);
    }
    void chassis() {
        code=0;
        Ring prev{};
        auto layer=[&](float inset,float h,float light,bool first=false){
            auto ring=section(23.36f-2*inset,7.24f-2*inset,.385f-inset,[&](float x,float y,float nx,float ny){
                float v=light-22*nx-10*ny;
                return vertex(midX+x,midY+y-.105f,h,{v,v+3,v+7});
            });
            if (!first) join(prev,ring);
            prev=ring;
        };
        layer(.13f,-.55f,79,true);
        layer(.055f,-.497f,158);
        layer(.014f,-.15f,208);
        layer(.014f,-.102f,128);
        layer(.004f,-.085f,86);
        layer(0,-.055f,207);
        layer(.012f,-.015f,254);
        layer(.04f,0,221);
        fill(prev,vertex(midX,midY,0,{201,207,211}));

        // Brushed metal and switch shadows.
        // Sample on the deck in object coordinates, then project the grid.
        constexpr int X=468,Y=140;
        std::array<Vertex,X+1> last{};
        for(int j=0;j<=Y;j++) {
            float y=midY-.105f+(j-Y/2)*.05125f;
            std::array<Vertex,X+1> next{};
            for(int i=0;i<=X;i++) {
                float x=midX+(i-X/2)*.04955f;
                float occ=0;
                for(const auto& k:keys::all) {
                    if (k.y<0 || y<k.y-.65f || y>k.y+k.h+.8f || x<k.x-.6f || x>k.x+k.w+.65f) continue;
                    float dx=std::max(0.f,std::abs(x-k.x-k.w/2-.055f)-k.w/2+.24f);
                    float dy=std::max(0.f,std::abs(y-k.y-k.h/2-.16f)-k.h/2+.22f);
                    occ+=std::exp(-11*(dx*dx+dy*dy));
                }
                float val=210+13*std::cos(x*.63f+y*.34f)-y*2-std::min(1.3f,occ)*80;
                float edge=std::max(std::abs(x-midX)-11.25f,std::abs(y-midY+.105f)-3.19f);
                val+=(215-val)*std::clamp(edge*3.f,0.f,1.f);
                auto p=vertex(x,y,.002f,{val,val+2,val+5});
                next[i]=p;
                if(i && j && (std::abs(x-midX)<11.3f || std::abs(y-midY+.105f)<3.23f ||
                    std::hypot(std::abs(x-midX)-11.3f,std::abs(y-midY+.105f)-3.23f)<.29f))
                    quad(last[i-1],last[i],p,next[i-1]);
            }
            last=next;
        }
    }
    void keycap(const keys::Key& k) {
        Cap cap(k);
        code=k.code+1;
        const auto& [cx,cy,w,h,top,slope]=cap;
        // Switch housing is smaller than the skirt, including on stabilized keys.
        auto housing=[&](float x,float z,float b) {
            return section(.63f,.62f,.055f,[&](float dx,float dy,float nx,float ny){
                float v=b-24*nx-19*ny;
                return vertex(x+dx,cy+dy,z,{v,v+6,v+12});
            });
        };
        join(housing(cx,.006f,62),housing(cx,.29f,140));
        if(w>=2) for(float side:{-1.f,1.f}) {
            float x=cx+side*(w/2-.46f);
            join(housing(x,.006f,66),housing(x,.26f,130));
        }
        Ring prev{};
        auto loft=[&](float isoX,float isoY,float r,float ht,float value,float lateral,float front,float blue,bool first=false){
            auto ring=section(w-isoX,h-isoY,r,[&](float dx,float dy,float nx,float ny){
                // Directional key light, diffuse fill and a cool lower bounce.
                float v=value-lateral*nx-front*ny-18*std::abs(nx)*std::abs(ny);
                return vertex(cx+dx,cy+dy,ht+slope*dy,{v,v,v+blue*.12f});
            });
            if(!first) join(prev,ring);
            prev=ring;
        };
        loft(.087f,.08f,.066f,.183f,85,19,10,19,true);
        loft(.057f,.055f,.077f,.204f,114,26,22,27);
        loft(.058f,.056f,.077f,.25f,178,30,22,26);
        loft(.244f,.183f,.083f,top-.061f,236,24,16,10);
        loft(.256f,.196f,.086f,top-.025f,252,14,10,5);
        loft(.276f,.217f,.083f,top-.005f,248,10,7,3);
        loft(.300f,.242f,.080f,top,238,4,3,2);
        // Concave finger dish with a rounded transition to the polished rim.
        auto surface=[&](float dx,float dy){
            float u=dx/(w-.300f)*2,v=dy/(h-.242f)*2;
            float bowl=1-u*u;
            float shine=243-5*v-3*u-4*bowl+std::cos(u*3.1f);
            return vertex(cx+dx,cy+dy,top+slope*dy-.023f*bowl,
                          {shine-2,shine+1,shine+5});
        };
        auto inner=section(w-.33f,h-.27f,.071f,[&](float x,float y,float,float){return surface(x,y);});
        join(prev,inner);
        // Subdivide the broad centre of the dish. End caps are triangle fans.
        const float half=(w-.33f)*.5f-.071f, extent=(h-.27f)*.5f;
        for(int i=0;i<12;i++){
            float a=half*(i/6.f-1),b=half*((i+1)/6.f-1);
            quad(surface(a,-extent),surface(b,-extent),surface(b,extent),surface(a,extent));
        }
        for(int side:{0,14}) for(int i=0;i<13;i++)
            tri(inner[side+i],inner[side+i+1],surface(side?-half:half,0));
    }
public:
    explicit Raster(Camera c) : z(W*H,-100.f),pixels(W*H),owner(W*H),cam(c) {}
    void build(std::vector<unsigned>& colors,std::vector<uint16_t>& ids) {
        chassis();
        for(const auto& k:keys::all) if(k.y>=0) keycap(k);
        colors.resize(width*height);
        ids.resize(width*height);
        for(int y=0;y<height;y++) for(int x=0;x<width;x++) {
            int p=2*y*W+2*x;
            unsigned a=pixels[p],b=pixels[p+1],c=pixels[p+W],d=pixels[p+W+1];
            auto mean=[&](int bit){return ((((a>>bit)&255)+((b>>bit)&255)+((c>>bit)&255)+((d>>bit)&255)+2)/4)<<bit;};
            colors[y*width+x]=mean(0)|mean(8)|mean(16)|mean(24);
            ids[y*width+x]=owner[p];
        }
    }
};

struct Model {
    Camera camera;
    std::vector<unsigned> base,painted;
    std::vector<uint16_t> ids;
    using Palette=std::array<unsigned,keys::Limit+1>;
    Palette last{};
    int pick(float x,float y) const {
        int i=int(2*(x-viewport.x)),j=int(2*(y-viewport.y));
        if(i<0||i>=width||j<0||j>=height||ids.empty()) return -1;
        return int(ids[j*width+i])-1;
    }
    void idle() {
        std::vector<unsigned>().swap(base);
        std::vector<unsigned>().swap(painted);
        std::vector<uint16_t>().swap(ids);
    }
    void draw(Draw& d,int angle,const Palette& colors) {
        const bool rebuild=base.empty() || camera.degrees!=angle;
        if(rebuild) {
            camera=Camera(angle);
            Raster(camera).build(base,ids);
            painted=base;
        }
        const bool changed=rebuild || last!=colors;
        if(changed) {
            for(size_t i=0;i<base.size();++i) {
                unsigned tint=colors[ids[i]];
                if (!rebuild && tint==last[ids[i]]) continue;
                if (!tint) { painted[i]=base[i]; continue; }
                unsigned v=((base[i]>>8)&255);
                auto shade=[&](int bit){return (std::min(255u,(((tint>>bit)&255)*v)/232))<<bit;};
                painted[i]=0xff000000u|shade(0)|shade(8)|shade(16);
            }
            last=colors;
        }
        // Ground shadow remains separate from the key geometry.
        auto front=camera.project(midX,midY+3.46f,-.5f);
        auto rear=camera.project(midX,midY-3.52f,0);
        for(int j=1;j<=18;++j) {
            float n=float(j);
            d.box({55-n,rear.y+18-n,994+2*n,front.y-rear.y-14+2*n},22+n,0x000000,.012f);
        }
        d.bitmap(viewport,width,height,painted.data(),changed);
    }
};
}
