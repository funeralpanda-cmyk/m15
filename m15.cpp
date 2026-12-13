// M15 | Synthetic near-IR, from the HST ACS GC Survey stellar catalog only.
// g++ -std=c++17 -O3 m15.cpp -lz -o m15
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <zlib.h>
using namespace std;
constexpr double pi=3.141592653589793, ra0=322.49304, dec0=12.16700;
constexpr double ebv=.10, Av=3.10*ebv, Ai=1.85*ebv;
constexpr double lambda[3]={2.4,1.65,1.05}, extinction[3]={.30*ebv,.56*ebv,1.20*ebv};
double sq(double x){return x*x;}
double planckNu(double um,double T){ // proportional to B_nu, common constants cancel
    return 1/(um*um*um*expm1(14387.77/(um*T)));
}
double tempK(double vi){
    double ratio=3636./2416.*pow(10.,-.4*(vi-(Av-Ai)));
    double a=2500,b=40000;
    for(int k=0;k<32;++k){
        double m=(a+b)/2;
        if(planckNu(.55,m)/planckNu(.806,m)<ratio) a=m; else b=m;
    }
    return (a+b)/2;
}
double irJy(double T,double I,int band){
    double I0=2416*pow(10.,-.4*(I-Ai));
    return I0*planckNu(lambda[band],T)/planckNu(.806,T)*pow(10.,-.4*extinction[band]);
}
struct Star {
    int id; double ra,dec,x,y,I,V,T;
    array<double,3> jy;
};
vector<Star> readCatalog(string name){
    ifstream in(name);
    if(!in) throw runtime_error("Cannot read "+name);
    string line;
    vector<Star> stars;
    int total=0;
    while(getline(in,line)){
        istringstream row(line);
        Star s{};
        if(!(row>>s.id)) continue;
        double x,y,v606,err606,col,errcol,i814,err814,skip;
        row>>x>>y>>v606>>err606>>col>>errcol>>i814>>err814>>s.V>>s.I;
        for(int k=11;k<21;++k) row>>skip;
        if(!(row>>s.ra>>s.dec)) throw runtime_error("Malformed row "+to_string(s.id));
        ++total;
        if(s.I<=10 || s.V<=10 || errcol>.40 || s.V-s.I<=-.4 || s.V-s.I>=3.3) continue;
        s.T=tempK(s.V-s.I);
        for(int k=0;k<3;++k) s.jy[k]=irJy(s.T,s.I,k);
        // Small-field offsets (arcsec), west positive, then counterclockwise on the page.
        double west=(ra0-s.ra)*3600*cos(dec0*pi/180),north=(s.dec-dec0)*3600;
        double a=16*pi/180;
        s.x=west*cos(a)-north*sin(a);
        s.y=west*sin(a)+north*cos(a);
        stars.push_back(s);
    }
    cout<<"Table rows "<<total<<", selected "<<stars.size()<<endl;
    if(total!=270678) throw runtime_error("Expected complete M15.zpt from MAST");
    return stars;
}

struct RGB {
    float v[3]{};
    RGB operator*(float s) const {return {v[0]*s,v[1]*s,v[2]*s};}
    RGB& operator+=(RGB b){ for(int k=0;k<3;++k) v[k]+=b.v[k]; return *this; }
    RGB operator+(RGB b) const {RGB c=*this;return c+=b;}
};
template<class T> struct Grid {
    int w,h;vector<T> p;
    Grid(int W,int H):w(W),h(H),p(w*h){}
    T& at(int x,int y){return p[x+y*w];}
    void add(int x,int y,T val){if(x>=0&&x<w&&y>=0&&y<h) at(x,y)+=val;}
    T sample(double x,double y) const {
        int i=floor(x),j=floor(y);
        float f=x-i,g=y-j;
        if(i<0||j<0||i>=w-1||j>=h-1) return {};
        int a=i+j*w;
        return (p[a]*(1-f)+p[a+1]*f)*(1-g)+(p[a+w]*(1-f)+p[a+w+1]*f)*g;
    }
    // Normalized, separable Gaussian. Maps are padded beyond visible frame.
    void blur(double sigma){
        int r=ceil(4*sigma);
        vector<float> weights(2*r+1);
        double sum=0;
        for(int i=-r;i<=r;++i) sum+=(weights[i+r]=exp(-.5*sq(i/sigma)));
        for(auto& f:weights) f/=sum;
        vector<T> buf(p.size());
        for(int pass=0;pass<2;++pass){
            int stride=pass?w:1;
            for(int y=0;y<h;++y) for(int x=0;x<w;++x){
                int c=pass?y:x, lim=pass?h:w;
                T acc{};
                int n=x+y*w;
                for(int i=max(-r,-c);i<=min(r,lim-c-1);++i) acc+=p[n+i*stride]*weights[i+r];
                buf[n]=acc;
            }
            buf.swap(p);
        }
    }
};
struct Density {
    // 0.25 arcsec cells; bright tracer sample less affected by crowding.
    Grid<float> g{1201,1201};
    explicit Density(const vector<Star>& stars){
        for(auto &s:stars) if(s.I<18) g.add(lround(600+4*s.x),lround(600+4*s.y),16);
        g.blur(2.2*4);
    }
    double operator()(double x,double y) const {return g.sample(600+x*4,600+y*4);}
};

// Standalone PNG writer, 8 bits per display channel, sRGB.
using Bytes=vector<unsigned char>;
void put32(Bytes& b,uint32_t v){for(int i=24;i>=0;i-=8)b.push_back((v>>i)&255);}
void chunk(Bytes& png,const char* name,const Bytes& body){
    put32(png,body.size());size_t p=png.size();
    png.insert(png.end(),name,name+4);png.insert(png.end(),body.begin(),body.end());
    put32(png,crc32(0,png.data()+p,body.size()+4));
}
void pngWrite(string name,int w,int h,const Bytes& scan){
    Bytes png{137,80,78,71,13,10,26,10},hdr;
    put32(hdr,w);put32(hdr,h);hdr.insert(hdr.end(),{8,2,0,0,0});
    chunk(png,"IHDR",hdr);chunk(png,"sRGB",{0});
    uLongf n=compressBound(scan.size()); Bytes z(n);
    if(compress2(z.data(),&n,scan.data(),scan.size(),4)!=Z_OK) throw runtime_error("zlib");
    z.resize(n);chunk(png,"IDAT",z);chunk(png,"IEND",{});
    ofstream file(name,ios::binary);
    if(!file.write((char*)png.data(),png.size())) throw runtime_error("write failed");
}

struct Camera {
    int W,H;
    bool closeup;
    double scale;  // arcsec/pixel
    Grid<RGB> light,scatter;
    static constexpr int step=8,pad=80;
    Camera(int w,int h,double fov):W(w),H(h),closeup(fov<50),scale(fov/w),light(w,h),
        scatter(w/step+2*pad+1,h/step+2*pad+1){}
    void expose(const Star& s,double x,double y){
        // Balance at 5500 K. Stretch spectral contrast in log space.
        double flux=s.jy[1]/irJy(5500,20,1);
        RGB hue;
        for(int k=0;k<3;++k){
            double ratio=s.jy[k]/irJy(5500,20,k)/flux;
            hue.v[k]=exp(1.88*tanh(5.15*log(ratio)));
        }
        // Gentle split toning of the middle channel.
        hue.v[1]*=pow(hue.v[2],.24);
        hue=hue*(3/(hue.v[0]+hue.v[1]+hue.v[2]));
        double f=pow(flux,.965)*(closeup?1.5:.92);
        scatter.add(lround(x/step)+pad,lround(y/step)+pad,hue*(f/(step*step)));
        // Approximate point-spread function (PSF): core, ring and scattered wings.
        double size=closeup?1.85:1.;
        int r=clamp(int(size*(6+4.8*pow(f,.36))),6,360);
        for(int j=max(0,int(y)-r);j<=min(H-1,int(y)+r);++j)
        for(int i=max(0,int(x)-r);i<=min(W-1,int(x)+r);++i){
            double rr=(sq(i-x)+sq(j-y))/sq(size);
            if(rr>sq(r/size))continue;
            double a=1+rr/6.5, b=1+rr/26.;
            double psf=exp(-rr/2.65)+.124/(a*a)+.005/(b*sqrt(b));
            if(rr<324) psf*=1+(closeup?.14:.21)*cos(2.55*sqrt(rr))*(1-exp(-rr/8.))*exp(-rr/96.);
            light.at(i,j)+=hue*(f*psf);
        }
        if(f<50)return;
        // A stylized six-ray diffraction pattern. No extra point sources.
        int len=min(440,int(5*sqrt(f)));
        for(int axis=0;axis<3;++axis){
            double angle=(90.+60*axis)*pi/180;
            double u=cos(angle),v=sin(angle);
            bool vertical=abs(v)>abs(u);
            double slope=vertical?u/v:v/u;
            int m=ceil(len*max(abs(u),abs(v)));
            double start=vertical?y:x,origin=vertical?x:y;
            for(int j=int(start)-m;j<=int(start)+m;++j){
                double pos=origin+(j-start)*slope;
                double d=abs(j-start)/max(abs(v),abs(u));
                double mod=.83+.13*cos(.27*d)+.04*cos(1.16*d);
                double lum=f*.027*min(1.,f/950.)/(1+sq(d/5.))*exp(-3*sq(d/len))*mod;
                for(int i=int(pos)-6;i<=int(pos)+6;++i){
                    double off=(i-pos)*max(abs(v),abs(u));
                    double beam=exp(-sq(off)/(closeup?1.3:.66))+.09*exp(-sq(off)/8)+.06*exp(-sq(abs(off)-1.6-.012*d)/.65);
                    RGB ray=hue*(lum*beam);
                    for(int k=0;k<3;k++) ray.v[k]*=1+.25*cos(.44*d*1.65/lambda[k]);
                    light.add(vertical?i:j,vertical?j:i,ray);
                }
            }
        }
    }
    void make(const vector<Star>& stars,const Density& rho,string name,bool csv){
        ofstream out;
        if(csv) {
            out.open("stars.csv");
            out<<"id,ra_deg,dec_deg,x_px,y_px,V_mag,I_mag,Tcolor_K,Fnu_1.05_Jy,Fnu_1.65_Jy,Fnu_2.40_Jy,rho_Ilt18_arcsec-2\n";
        }
        vector<double> temps;
        int limit=0;
        for(auto &s:stars){
            double x=s.x/scale+W*.5-.5,y=H*.5-.5-s.y/scale;
            if(x< -500||y< -500||x>W+500||y>H+500) continue;
            if(x>=-.5&&x<W-.5&&y>=-.5&&y<H-.5){
                temps.push_back(s.T);
                limit+=s.T<2500.1||s.T>39999.9;
                if(csv) out<<s.id<<','<<fixed<<setprecision(7)<<s.ra<<','<<s.dec<<','<<setprecision(3)
                   <<x<<','<<y<<','<<s.V<<','<<s.I<<','<<lround(s.T)<<','<<scientific<<setprecision(6)
                   <<s.jy[2]<<','<<s.jy[1]<<','<<s.jy[0]<<','<<fixed<<setprecision(5)<<rho(s.x,s.y)<<'\n';
            }
            expose(s,x,y);
        }
        sort(temps.begin(),temps.end());
        cout<<name<<": "<<temps.size()<<" in frame, clamped "<<limit<<", T p10/50/90 ";
        for(double p:{.1,.5,.9})cout<<temps.at(size_t(temps.size()*p))<<" ";
        cout<<endl;
        Grid<RGB> wide=scatter;
        scatter.blur(20./step); wide.blur(135./step);
        Bytes scan((3*W+1)*H);
        uint32_t seed=10775;
        auto noise=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed/4294967296.-.5;};
        for(int j=0;j<H;++j) for(int i=0;i<W;++i){
            double u=double(i)/step+pad,v=double(j)/step+pad;
            double density=rho((i+.5-W*.5)*scale,(H*.5-j-.5)*scale);
            double gain=.84+.32*tanh(.7*density);
            RGB local=scatter.sample(u,v),broad=wide.sample(u,v);
            RGB L=light.at(i,j)+local*(closeup?.42:.13)+broad*(closeup?.52:.22);
            double diffuse=(closeup?.014:.048)*pow(density,1.04);
            L+=RGB{.92,1.,1.29}*diffuse;
            double grain=(noise()+noise()+noise())*2.4;
            constexpr double black[3]={2.,3.,7.};
            for(int k=0;k<3;++k){
                double z=L.v[k]*gain;
                double val=pow(z/(1+z),.84);
                double code=black[k]+(255-black[k])*val+grain+noise();
                scan[(3*W+1)*j+1+3*i+k]=clamp(lround(code),0L,255L);
            }
        }
        pngWrite(name,W,H,scan);
    }
};
int main(int argc,char** argv)try{
    auto stars=readCatalog(argc>1?argv[1]:"M15.zpt");
    Density rho(stars);
    cout<<"I<18 Gaussian density at origin "<<rho(0,0)<<"/arcsec^2\n";
    for(auto [a,b]:{pair{0,5},pair{5,15},pair{15,30},pair{30,45},pair{45,60}}){
        int n=0;
        for(auto& s:stars) if(s.I<18 && hypot(s.x,s.y)>=a&&hypot(s.x,s.y)<b) ++n;
        cout<<a<<"-"<<b<<" arcsec: "<<n<<", "<<n/(pi*(b*b-a*a))<<"/arcsec^2\n";
    }
    Camera(5120,3840,157).make(stars,rho,"M15.png",true);
    if(argc>2 && string(argv[2])=="--core") Camera(3840,2880,42).make(stars,rho,"M15-core.png",false);
}catch(const exception& e){cerr<<e.what()<<endl;return 1;}
