// Offline designer for the non-recursive 24 px MiSans predictor.
// Read 484 spatial classes, 32768 base probability codes and 24x24
// monochrome cells on stdin. Output a small map of reference choices and
// a residual CDF. No glyph pixels are stored in the map.
// g++ -O3 -std=c++17 -ffp-contract=off glyph_fit.cpp -o glyph-fit
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <utility>
#include <vector>
using namespace std;
namespace {
constexpr unsigned N=22, Cells=N*N, Anchors=4096, Shortlist=5;
constexpr unsigned Bars[]={7,10,14,18};
constexpr double Pi=3.14159265358979323846;
struct Glyph { uint8_t bit[Cells],code[Cells]; float cost[Cells]; };
using Pixels=array<uint64_t,8>;
struct Candidate { uint16_t id; uint8_t side,band; };
struct Option { float saved=0; int choice=-1; };
struct Histogram { uint32_t n[2]{}; };
struct Probability { float cost[2]; uint16_t zero; };
static vector<Glyph> glyph;
static vector<vector<Candidate>> candidates;
static vector<unsigned> anchors;
static vector<bool> independent;
static Histogram matches[16][64];
static Probability error_table[16][64];
static float base[256];
static void require(bool ok){
    if(!ok){fprintf(stderr,"Bad input or output\n");exit(2);}
}
static void read_font(unsigned count,unsigned start){
    glyph.resize(count);candidates.resize(count);independent.resize(count);
    for(unsigned i=0;i<start;i++)independent[i]=true;
    for(unsigned k=0;k<Anchors;k++){
        unsigned id=start+((k*(count-start))>>12);
        anchors.push_back(id);independent[id]=true;
    }
    uint8_t spatial[Cells],code[32768],in[72];
    require(fread(spatial,1,Cells,stdin)==Cells && fread(code,1,sizeof code,stdin)==sizeof code);
    for(auto x:spatial)require(x<8);
    float costs[2][256];
    for(unsigned i=0;i<256;i++){
        double s=sin(i*Pi/510);
        float p=base[i]=clamp(lround(16384*s*s),1l,16383l)/16384.f;
        costs[0][i]=-log2f(p);costs[1][i]=-log2f(1-p);
    }
    for(auto &g:glyph){
        require(fread(in,1,72,stdin)==72);
        unsigned k=0,a=0,b=0,c=0;
        for(unsigned y=1;y<=N;y++){
            unsigned row=0,src=(in[y*3]*65536u+in[y*3+1]*256u+in[y*3+2])>>1;
            for(int i=N-1;i>=0;i--,k++){
                unsigned ctx=(row&7)|(((a<<2>>i)&31)<<3)|(((b<<1>>i)&7)<<8)|(((c>>i)&1)<<11)|(spatial[k]<<12);
                unsigned z=src>>i&1;
                g.bit[k]=z;g.code[k]=code[ctx];g.cost[k]=costs[z][g.code[k]];
                row=row*2+z;
            }
            c=b;b=a;a=row;
        }
    }
    require(getchar()==EOF);
}
static unsigned orient(unsigned y,unsigned x,unsigned side){
    switch(side){
    case 0:return y*N+x;
    case 1:return y*N+N-1-x;
    case 2:return x*N+y;
    default:return (N-1-x)*N+y;
    }
}
// Hamming distance only proposes candidates. A reference with many
// differing pixels can still be helpful if they are concentrated.
static void find(unsigned side,unsigned band){
    unsigned width=Bars[band],len=N*width,words=(len+63)/64;
    unsigned order[Cells];
    for(unsigned y=0;y<N;y++)for(unsigned x=0;x<width;x++)order[y*width+x]=orient(y,x,side);
    vector<Pixels> packed(glyph.size());
    for(unsigned i=0;i<glyph.size();i++)
        for(unsigned j=0;j<len;j++)packed[i][j/64]|=uint64_t(glyph[i].bit[order[j]])<<(j&63);
    vector<Pixels> dict(Anchors);
    for(unsigned k=0;k<Anchors;k++)dict[k]=packed[anchors[k]];
    for(unsigned i=0;i<glyph.size();i++)if(!independent[i]){
        array<pair<unsigned,unsigned>,Shortlist> best;
        best.fill({Cells+1,0});
        for(unsigned k=0;k<Anchors;k++){
            unsigned d=0;
            for(unsigned j=0;j<words;j++)d+=__builtin_popcountll(packed[i][j]^dict[k][j]);
            if(d<best.back().first){
                unsigned pos=Shortlist-1;
                while(pos && d<best[pos-1].first){best[pos]=best[pos-1];pos--;}
                best[pos]={d,k};
            }
        }
        for(auto &p:best)candidates[i].push_back({uint16_t(p.second),uint8_t(side),uint8_t(band)});
    }
}
static void fit(){
    for(int j=0;j<16;j++)for(int p=0;p<64;p++){
        const auto &a=matches[j][p].n;
        double prior=min(.997,1-(1-base[4*p+2])*min(1.,.005*pow(1.9,j)));
        auto &entry=error_table[j][p];
        entry.zero=uint16_t(clamp(lround(16384.*(a[0]+2*prior)/(a[0]+a[1]+2)),1l,16383l));
        entry.cost[0]=-log2f(entry.zero/16384.f);
        entry.cost[1]=-log2f(1-entry.zero/16384.f);
    }
}
// History is limited to the selected rectangle. Both model contexts
// and the emitted bit always come from the target glyph's own history.
static float gain(const Glyph &g,Candidate r,bool collect){
    const Glyph &h=glyph[anchors[r.id]];
    const unsigned w=Bars[r.band];
    unsigned x0=r.side==1?N-w:0,x1=r.side==0?w:N;
    unsigned y0=r.side==3?N-w:0,y1=r.side==2?w:N;
    unsigned prev=0,prior=0,d=0;
    float saved=-16.f;
    for(unsigned y=y0;y<y1;y++){
        unsigned errors=0;
        for(unsigned x=x0;x<x1;x++){
            unsigned k=y*N+x,i=N-1-x,e=g.bit[k]^h.bit[k];
            unsigned p=(h.bit[k]?255-g.code[k]:g.code[k])>>2;
            unsigned up=(prev<<1>>i)&7;
            unsigned ctx=min(15u,((errors&1)?5u:0u)+((errors&6)?2u:0u)+((up&2)?3u:0u)
                          +((up&5)?2u:0u)+(prior>>i&1)+min(6u,d>>5));
            saved+=g.cost[k]-error_table[ctx][p].cost[e];
            if(collect)matches[ctx][p].n[e]++;
            d=d-(d>>5)+e*32;
            errors=2*errors+e;
        }
        prior=prev;prev=errors<<(N-x1);
    }
    return saved;
}
static void word(unsigned v){
    require(putchar(v&255)!=EOF && putchar((v>>8)&255)!=EOF);
}
}
int main(int argc,char **argv){
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    require(argc==3);
    unsigned count=atoi(argv[1]),start=atoi(argv[2]);
    require(count<=65535 && start<=count && count-start>=Anchors);
    read_font(count,start);
    for(unsigned side=0;side<4;side++)for(unsigned w=0;w<4;w++)find(side,w);
    fit();
    vector<Option> chosen(count);
    for(int pass=0;pass<6;pass++){
        bool collect=pass!=5;
        for(auto &a:matches)for(auto &b:a)b={};
        double bytes=0;unsigned used=0;
        for(unsigned i=0;i<count;i++){
            auto &best=chosen[i];best={};
            auto &choices=candidates[i];
            for(unsigned j=0;j<choices.size();j++){
                float delta=gain(glyph[i],choices[j],false);
                if(delta>best.saved){best.saved=delta;best.choice=int(j);}
            }
            if(best.choice>=0){
                bytes+=best.saved/8;used++;
                if(collect)gain(glyph[i],choices[best.choice],true);
            }
        }
        if(collect)fit();
        fprintf(stderr,"pass %d, %u predicted glyphs, %.0f payload bytes saved (estimate)\n",pass,used,bytes);
    }
    word(count);word(start);
    for(auto &row:error_table)for(auto &x:row)word(x.zero);
    for(unsigned i=0;i<count;i++){
        int j=chosen[i].choice;
        if(j<0){putchar(0);continue;}
        auto r=candidates[i][j];
        putchar(1);word(r.id|(r.band<<12)|(r.side<<14));
    }
    require(!ferror(stdout));
}
