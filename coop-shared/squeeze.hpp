// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Sly2 Open Co-op contributors
#pragma once
// Makes a connection's messages small, without loss. Most of them look like the one before of their kind (a body's pose, the
// guards), so only the difference is written, and that with few bits for what is usual at each place of the message.
// Both ends keep the same books; that works because a connection delivers everything, in order. No engine types.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
namespace slycoop::squeeze {
using U8=std::uint8_t;using U16=std::uint16_t;using U32=std::uint32_t;using U64=std::uint64_t;using Bytes=std::vector<U8>;using Span=std::span<const U8>;
inline constexpr std::size_t least=48,most=16*1024,shelves=40;   // shorter messages go as they are
struct Odds{U16 p=32768;};   // of a 0, out of 65536
class Pen{   // a binary range coder
    U64 low_=0;U32 range_=0xFFFFFFFF;U8 cache_=0;std::size_t held_=1;Bytes& out_;
    void shift(){if(U32(low_)<0xFF000000u||low_>>32){U8 c=cache_;do{out_.push_back(U8(c+U8(low_>>32)));c=0xFF;}while(--held_);cache_=U8(low_>>24);}++held_;low_=(low_&0x00FFFFFFu)<<8;}
public:
    explicit Pen(Bytes& o):out_(o){}
    void bit(Odds& o,bool b){const U32 cut=U32((U64(range_)*o.p)>>16);if(!b){range_=cut;o.p=U16(o.p+((65535-o.p)>>5));}else{low_+=cut;range_-=cut;o.p=U16(o.p-(o.p>>5));}if(o.p<64)o.p=64;while(range_<(1u<<24)){range_<<=8;shift();}}
    void end(){for(int i=0;i<5;++i)shift();}
};
class Eye{
    Span in_;std::size_t at_=0;U32 code_=0,range_=0xFFFFFFFF;U8 next(){return at_<in_.size()?in_[at_++]:(++over,U8(0));}
public:
    std::size_t over=0;explicit Eye(Span s):in_(s){next();for(int i=0;i<4;++i)code_=code_<<8|next();}
    bool bit(Odds& o){const U32 cut=U32((U64(range_)*o.p)>>16);bool b;if(code_<cut){range_=cut;o.p=U16(o.p+((65535-o.p)>>5));b=false;}else{code_-=cut;range_-=cut;o.p=U16(o.p-(o.p>>5));b=true;}if(o.p<64)o.p=64;while(range_<(1u<<24)){range_<<=8;code_=code_<<8|next();}return b;}
};
// A body's pose (session-runtime-v05469/skeleton_pose.hpp, "BSP1"): the numbers of every joint, where they stand in the bytes.
struct Joint{unsigned id=0;bool simple=true,head=false;int q[4]{},p[3]{};unsigned s=0x3C00;U16 m[9]{};std::array<U8,6> group{};};   // head: a new group starts here
struct Pose{
    std::size_t start=0;std::vector<Joint> v;
    static unsigned u16(Span b,std::size_t i){return unsigned(b[i]|b[i+1]<<8);}static int s16(Span b,std::size_t i){return std::int16_t(u16(b,i));}
    static int s24(Span b,std::size_t i){return std::int32_t(U32(b[i])<<8|U32(b[i+1])<<16|U32(b[i+2])<<24)>>8;}
    bool read(Span b){
        v.clear();std::size_t i=0;while(i+28<=b.size()&&i<140&&!(b[i]=='B'&&b[i+1]=='S'&&b[i+2]=='P'&&b[i+3]=='1'))++i;if(i+28>b.size()||i>=140||b[i+5]!=1)return false;
        const unsigned count=u16(b,i+6);start=i+=24;unsigned left=0;if(!count||count>600)return false;v.reserve(count);
        for(unsigned n=0;n<count;++n){Joint j;if(!left){if(i+6>b.size())return false;j.head=true;std::copy_n(b.begin()+std::ptrdiff_t(i),6,j.group.begin());left=u16(b,i+4);i+=6;if(!left)return false;}--left;
            if(i+2>b.size())return false;j.id=u16(b,i)&0x7FFF;j.simple=!(b[i+1]&0x80);if(i+(j.simple?21:29)>b.size())return false;i+=2;
            if(j.simple){for(int& q:j.q){q=s16(b,i);if(q&15)return false;q/=16;i+=2;}j.s=u16(b,i);i+=2;}else for(auto& m:j.m){m=U16(u16(b,i));i+=2;}for(int& p:j.p){p=s24(b,i);if(p&15)return false;p/=16;i+=3;}v.push_back(j);}
        return !left&&i==b.size();}
    bool like(const Pose& o)const{if(start!=o.start||v.size()!=o.v.size())return false;for(std::size_t i=0;i<v.size();++i)if(v[i].id!=o.v[i].id||v[i].head!=o.v[i].head||v[i].group!=o.v[i].group)return false;return true;}
    void write(Bytes& b)const{   // everything after the first `start` bytes
        b.resize(start);const auto put=[&](U32 n,int k){for(int i=0;i<k;++i)b.push_back(U8(n>>(8*i)));};
        for(const auto& j:v){if(j.head)b.insert(b.end(),j.group.begin(),j.group.end());put(j.id|(j.simple?0:0x8000),2);if(j.simple){for(int q:j.q)put(U32(q*16),2);put(j.s,2);}else for(U16 m:j.m)put(m,2);for(int p:j.p)put(U32(p*16),3);}}
};
struct Guess{int q[4],p[3];};
// Where joint `a` carried joint `j` since the last pose. One function for both ends, so that they reckon the same.
#if defined(__GNUC__)
__attribute__((noinline))
#endif
inline Guess carried(const Joint& was,const Joint* a0,const Joint* a1){
    Guess g;for(int i=0;i<4;++i)g.q[i]=was.q[i];for(int i=0;i<3;++i)g.p[i]=was.p[i];if(!a0||!a0->simple||!a1->simple)return g;
    const auto unit=[](const int* q,double* o){double l=0;for(int i=0;i<4;++i)l+=double(q[i])*q[i];l=l>0?std::sqrt(l):1;for(int i=0;i<4;++i)o[i]=q[i]/l;};
    const auto times=[](const double* a,const double* b,double* o){o[0]=a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1];o[1]=a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0];o[2]=a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3];o[3]=a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2];};
    double x[4],y[4],t[4];unit(a1->q,x);unit(a0->q,y);for(int i=0;i<3;++i)y[i]=-y[i];times(x,y,t);
    if(was.simple){double w[4],r[4];unit(was.q,w);times(t,w,r);for(int i=0;i<4;++i)g.q[i]=int(std::lround(r[i]*2047));}
    const double d[3]{double(was.p[0]-a0->p[0]),double(was.p[1]-a0->p[1]),double(was.p[2]-a0->p[2])};double c[3]{t[1]*d[2]-t[2]*d[1]+t[3]*d[0],t[2]*d[0]-t[0]*d[2]+t[3]*d[1],t[0]*d[1]-t[1]*d[0]+t[3]*d[2]};
    const double e[3]{t[1]*c[2]-t[2]*c[1],t[2]*c[0]-t[0]*c[2],t[0]*c[1]-t[1]*c[0]};for(int i=0;i<3;++i)g.p[i]=int(std::lround(double(a1->p[i])+d[i]+2*e[i]));return g;
}
// A whole number near zero: is it zero, its sign, how long, its digits.
struct Number{Odds zero,sign,longer[24],digit[24][2];
    template<class B> void run(B&& bit,int& v){bool z=v==0;bit(zero,z);if(z){v=0;return;}bool neg=v<0;bit(sign,neg);U32 m=U32(neg?-v:v);int n=0;while(n<23&&(m>>(n+1)))++n;int k=0;for(;k<23;++k){bool more=k<n;bit(longer[k],more);if(!more)break;}n=k;U32 o=1;for(int i=n-1;i>=0;--i){bool b=m>>i&1;bit(digit[i][i==n-1],b);o=o<<1|U32(b);}v=neg?-int(o):int(o);}};
struct Book{
    Bytes last;std::vector<U8> was;U64 used=0;std::vector<std::array<Odds,256>> odds;
    std::vector<U16> lead;std::vector<std::array<U8,3>> stir;std::vector<Number> numbers;Odds keep,flip,name[10],plain[2];Pose pose;bool posed=false;   // for poses: which joint carries each, and how well that went   // was: how much each place moved last time
    static U8 zig(U8 d){return U8(d<<1^(d&0x80?0xFF:0));}static U8 zag(U8 z){return U8(z>>1^(z&1?0xFF:0));}
    static U8 size(U8 z){return z==0?0:z<=2?1:z<=8?2:z<=32?3:4;}
    void open(std::size_t n){if(odds.empty())odds.resize(5*5);last.resize(n);was.resize(n);}
    template<class Coder> void run(std::size_t n,Coder&& code,std::size_t whole=0){open(whole?whole:n);U8 left=0;for(std::size_t i=0;i<n;++i){const U8 z=code(i,odds[std::size_t(was[i]*5+left)]);left=was[i]=size(z);}}
};
// The joints of a pose, with `bit` writing or reading. now: the pose itself (writing) or the one being filled in (reading).
template<bool Writes,class B> inline void joints(Book& k,const Pose& old,Pose& now,B&& bit){
    const std::size_t n=old.v.size();if(k.lead.size()!=n){k.lead.assign(n,0xFFFF);k.stir.assign(n,{4,4,1});}if(k.numbers.empty())k.numbers.resize(24);
    const auto cost=[](const Joint& j,const Guess& g){long c=0,f=0;if(j.simple&&j.s)for(int i=0;i<4;++i){c+=std::abs(j.q[i]-g.q[i]);f+=std::abs(j.q[i]+g.q[i]);}c=std::min(c,f);for(int i=0;i<3;++i)c+=std::abs(j.p[i]-g.p[i]);return c;};
    const auto guess=[&](std::size_t i,unsigned a){return a<i?carried(old.v[i],&old.v[a],&now.v[a]):carried(old.v[i],nullptr,nullptr);};
    const auto grade=[](long c){return U8(c==0?0:c<=2?1:c<=6?2:c<=20?3:c<=80?4:5);};
    for(std::size_t i=0;i<n;++i){
        Joint& j=now.v[i];unsigned lead=k.lead[i];Guess g=guess(i,lead);
        if constexpr(Writes){long best=cost(j,g);unsigned to=lead;const long had=best;if(had>4){const auto look=[&](unsigned a){const long c=cost(j,guess(i,a));if(c<best){best=c;to=a;}};if(lead==0xFFFF)for(std::size_t a=i>90?i-90:0;a<i;++a)look(unsigned(a));else{look(0xFFFF);if(i)for(unsigned r=0;r<6;++r)look(unsigned((k.used*7+r*31+i*3)%i));}}if(best+12<had*3/4+1){lead=to;g=guess(i,lead);}else to=k.lead[i];}
        bool same=lead==k.lead[i];bit(k.keep,same);if(!same){U32 m=lead==0xFFFF?1023:lead,o=0;for(int b=9;b>=0;--b){bool v=m>>b&1;bit(k.name[b],v);o=o<<1|U32(v);}lead=o==1023?0xFFFF:o;if constexpr(!Writes)g=guess(i,lead);k.lead[i]=U16(lead);}
        auto& st=k.stir[i];
        bool simple=j.simple;bit(k.plain[old.v[i].simple],simple);j.simple=simple;
        if(!simple)for(int c=0;c<9;++c){int d=Writes?int(j.m[c])-int(old.v[i].m[c]):0;k.numbers[16+std::size_t(c%4==0)].run(bit,d);j.m[c]=U16(int(old.v[i].m[c])+d);}   // the turn known last stays for later
        if(simple){
            bool turn=false;if constexpr(Writes){long long d=0;for(int c=0;c<4;++c)d+=(long long)(j.q[c])*g.q[c];turn=d<0;}bit(k.flip,turn);if(turn)for(int& q:g.q)q=-q;
            int big=0;for(int c=1;c<4;++c)if(std::abs(g.q[c])>std::abs(g.q[big]))big=c;long sum=0;long long rest=2047LL*2047;
            for(int c=0;c<4;++c)if(c!=big){int r=Writes?j.q[c]-g.q[c]:0;k.numbers[st[0]].run(bit,r);j.q[c]=g.q[c]+r;sum+=std::abs(r);rest-=(long long)(j.q[c])*j.q[c];}
            const int last=int(std::lround(std::sqrt(double(std::max(rest,0LL)))))*(g.q[big]<0?-1:1);int r=Writes?j.q[big]-last:0;k.numbers[12].run(bit,r);j.q[big]=last+r;st[0]=grade(sum);
            int d=Writes?int(j.s)-int(old.v[i].s):0;k.numbers[13+st[2]].run(bit,d);j.s=unsigned(int(old.v[i].s)+d)&0xFFFF;st[2]=d!=0;
        std::copy_n(old.v[i].m,9,j.m);
        }else{std::copy_n(old.v[i].q,4,j.q);j.s=old.v[i].s;}   // what this form leaves out stays as it was, at both ends
        long sum=0;for(int c=0;c<3;++c){int r=Writes?j.p[c]-g.p[c]:0;k.numbers[std::size_t(6+st[1])].run(bit,r);j.p[c]=g.p[c]+r;sum+=std::abs(r);}st[1]=grade(sum);
    }
}
class Shelf{
protected:
    std::array<std::unique_ptr<Book>,shelves> books_;U64 clock_=0;
    Book& book(std::size_t i){if(!books_[i])books_[i]=std::make_unique<Book>();return *books_[i];}
};
// First byte: the book, 0x80 more when it starts empty, 0x40 more for a pose with the same joints as the last. Then the length (2), then the bits.
class Packer:Shelf{
    std::size_t choose(Span b,const Pose* pose,bool& anew){
        if(pose){std::size_t at=shelves;for(std::size_t i=0;i<shelves;++i)if(books_[i]&&books_[i]->posed&&books_[i]->last[pose->start-20]==b[pose->start-20]&&pose->like(books_[i]->pose)&&(at==shelves||books_[i]->used>books_[at]->used))at=i;if(at!=shelves){anew=false;return at;}}
        std::size_t best=shelves,free_=shelves,old=0;int top=0;const std::size_t step=std::max<std::size_t>(1,b.size()/64);
        for(std::size_t i=0;i<shelves;++i){if(!books_[i]){if(free_==shelves)free_=i;continue;}const auto& l=books_[i]->last;if(books_[i]->used<(books_[old]?books_[old]->used:~U64(0)))old=i;
            int same=l.size()==b.size()?8:0,n=0;const auto m=std::min(l.size(),b.size());for(std::size_t k=0;k<m;k+=step,++n)same+=l[k]==b[k];if(n&&!pose&&!books_[i]->posed&&same*4>n&&same>top){top=same;best=i;}}
        anew=best==shelves;return !anew?best:free_!=shelves?free_:old;}
public:
    Bytes pack(Span b){
        if(b.size()<least||b.size()>most)return {};Pose is;const bool posed=is.read(b);bool anew=false;const auto i=choose(b,posed?&is:nullptr,anew);if(anew)books_[i]=nullptr;Book& k=book(i);k.used=++clock_;
        const bool pose=posed&&!anew;
        Bytes out;out.reserve(b.size()/2+16);out.push_back(U8(i|(anew?0x80:0)|(pose?0x40:0)));out.push_back(U8(b.size()));out.push_back(U8(b.size()>>8));Pen pen(out);
        const auto one=[&](std::size_t n,std::array<Odds,256>& o){const U8 z=Book::zig(U8(b[n]-k.last[n]));k.last[n]=b[n];pen.bit(o[0],z!=0);if(z){unsigned node=1;for(int s=7;s>=0;--s){const bool v=z>>s&1;pen.bit(o[node],v);node=node*2+v;}}return z;};
        k.run(pose?is.start:b.size(),one,b.size());if(pose)joints<true>(k,k.pose,is,[&](Odds& o,bool& v){pen.bit(o,v);});
        k.posed=posed;if(posed){k.last.assign(b.begin(),b.end());k.pose=std::move(is);}
        pen.end();return out;}
};
class Unpacker:Shelf{
public:
    std::optional<Bytes> unpack(Span b){
        if(b.size()<4)return {};const std::size_t i=b[0]&0x3F,n=std::size_t(b[1]|b[2]<<8);const bool anew=b[0]&0x80,pose=b[0]&0x40;if(i>=shelves||n<least||n>most||(!anew&&!books_[i]))return {};if(anew)books_[i]=nullptr;Book& k=book(i);
        if(pose&&(anew||!k.posed))return {};Eye eye(b.subspan(3));const auto one=[&](std::size_t at,std::array<Odds,256>& o){U8 z=0;if(eye.bit(o[0])){unsigned node=1;for(int s=7;s>=0;--s)node=node*2+eye.bit(o[node]);z=U8(node);}k.last[at]=U8(k.last[at]+Book::zag(z));return z;};
        k.run(pose?k.pose.start:n,one,n);if(pose){Pose is=k.pose;joints<false>(k,k.pose,is,[&](Odds& o,bool& v){v=eye.bit(o);});is.write(k.last);if(k.last.size()!=n)return {};k.pose=std::move(is);}else k.posed=k.pose.read(k.last);
        if(eye.over>4)return {};return k.last;}
};
}
