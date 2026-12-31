// tb BIOS CART SECONDS NAME (ST=S: save states, from S seconds on: one given up after 60 blocks, 0.25 s later a whole one, 0.25 s after that it is loaded; NAME.sts = the blocks as the MCU got them, times in NAME.snd; FIT=1: SCREEN FIT on, FIT=2: switched every 0.09 s) : same memory model for source and netlist; NAME.req = every memory request, NAME.sav = the save the game wrote (SAV=FILE: the one it starts with), NAME.snd = every change of the sound and a hash of the panel's signals at every frame (lcd_mode's two bits are always equal, the circuit has one), NAME.ppm = last frame
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <string>
#include "Vp8_board.h"
#include "verilated.h"
typedef uint64_t u64; typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
static u64 rs=88172645463325252ull; static u32 rnd(){rs^=rs<<13;rs^=rs>>7;rs^=rs<<17;return (u32)(rs>>8);}
static u32 r2=2463534242u; static u32 rnd2(){r2^=r2<<13;r2^=r2>>17;r2^=r2<<5;return r2;}
static std::vector<u8> rf(const char*p){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(2);}std::vector<u8>d;u8 b[65536];size_t n;while((n=fread(b,1,sizeof b,f))>0)d.insert(d.end(),b,b+n);fclose(f);return d;}
int main(int c_,char**v){ const double hz=67108864; std::vector<u8> ps(8<<20),b=rf(v[1]),p=rf(v[2]); double sec=atof(v[3]); std::string out=v[4];
 for(auto&x:ps)x=rnd(); u32 n=p.size(); memcpy(&ps[0x20000],b.data(),b.size()); memset(&ps[0x20000+b.size()],0,(-b.size())&1023); memcpy(&ps[0x1c8000],p.data(),n); memset(&ps[0x1c8000+n],0,(-n)&1023);
 memset(&ps[0xfc00],0,1024); if(getenv("SAV")){auto s=rf(getenv("SAV"));memcpy(&ps[0xfc00],s.data(),512);} memcpy(&ps[0xfff0],"P8M1",4); memcpy(&ps[0xfff4],&n,4);
 int seed=getenv("RSEED")?atoi(getenv("RSEED")):0; if(seed){Verilated::randReset(2);Verilated::randSeed(seed);}
 auto*t=new Vp8_board; t->reset=1;t->hreset=1;t->mrst=1;t->buttons=0;t->pause=0; const int fit=getenv("FIT")?atoi(getenv("FIT")):0; t->stretch=fit==1;
 enum{IDLE,RW_,RD,WW,WD,WE}st=IDLE; bool lat=false; int xn=0; u32 xa=0; u64 until=0,nreq=0,over=0; FILE*rq=fopen((out+".req").c_str(),"w"),*sf=fopen((out+".snd").c_str(),"w"); u16 la=0;
 std::vector<u16> fb(160*144),shown,fifo; int row=0; bool pm=0,pv=0,lh=0; u64 frames=0,nb=0,firstnb=0; u16 amin=0xffff,amax=0; u64 rel=60000,end=rel+(u64)(sec*hz);
 for(u64 c=0;c<end;c++){ if(c==rel){t->reset=0;t->hreset=0;} t->mrst=c<100; if(fit==2)t->stretch=c/6000001&1; t->clk=0; t->hclk=c>>1&1; t->x_valid=t->x_done=t->x_write_next=0;
  if(t->x_request){ if(st!=IDLE||lat)over++; lat=true; } if(c<100)lat=false;
  switch(st){ case IDLE: if(lat){lat=false;xa=t->x_address;xn=t->x_length;st=t->x_read?RW_:WW;until=c+(t->x_read?14+(rnd()%100<5?5:0):9); if(nreq++<4000000)fprintf(rq,"%llu %c %06x %d\n",(unsigned long long)c,t->x_read?'r':'w',xa,xn);} break;
   case RW_: if(c<until)break; st=RD; case RD: t->x_valid=1;t->x_rdata=ps[xa]|ps[xa+1]<<8;xa+=2;xn-=2;if(xn<=0){t->x_done=1;st=IDLE;}break;
   case WW: if(c<until)break; st=WD; case WD: t->x_write_next=xn>2;ps[xa]=t->x_wdata;ps[xa+1]=t->x_wdata>>8;xa+=2;xn-=2;if(xn<=0)st=WE;break; case WE:t->x_done=1;st=IDLE;break;}
  if((c&0xffff)==0&&c>rel){double g=(c-rel)/hz;u32 h=(u32)(g*8)*2654435761u+12345;h^=h>>13;h*=0x5bd1e995;h^=h>>15;t->buttons=g>0.6?(h&0x3f):0;}
  t->eval(); int ph=t->hclk; t->clk=1; t->eval();
  if(ph&&!lh){ bool m=t->lcd_mode>>1&1,vs=t->lcd_vsync; static u64 fh=0; if(vs&&!pv)fprintf(sf,"%llu frame %016llx\n",(unsigned long long)c,(unsigned long long)fh);
   fh=(fh^(t->lcd_pixel?t->lcd_data|0x8000:0)^(u64)m<<16^(u64)vs<<18)*1099511628211ull; if(vs&&!pv){row=0;frames++;shown=fb;u64 k=0;for(u16 x:shown)k+=x!=0; if(k&&!firstnb)firstnb=c; nb=k;fifo.clear();}
   if(t->lcd_pixel)fifo.push_back(t->lcd_data); if(!m&&pm){ if(fifo.size()>=160&&row<144)std::copy(fifo.begin(),fifo.begin()+160,fb.begin()+row*160); fifo.clear();row++;} pm=m;pv=vs; }
  if(t->audio!=la){la=t->audio;fprintf(sf,"%llu %d\n",(unsigned long long)c,(int16_t)la);}
  // the save: 1000 clocks after the game wrote it, as the MCU reads it (NAME.sav; its time and the flag go to NAME.snd)
  { static bool d=0; static u64 at=0; if(t->save_dirty!=d){d=t->save_dirty;fprintf(sf,"%llu dirty %d\n",(unsigned long long)c,d);if(d)at=c+1000;}
    if(at&&c==at){t->snap_blk=0;t->snap_t=!t->snap_t;t->snap_seq=0x5a31;}
    if(at&&c>at+20&&t->snap_ready){at=0;fprintf(sf,"%llu block %04x\n",(unsigned long long)c,t->snap_ready_seq);FILE*f=fopen((out+".sav").c_str(),"wb");
     for(int i=0;i<1024;i++){t->qaddr=i;t->qclk=0;t->eval();t->qclk=1;t->eval();fputc(t->qdata,f);}fclose(f);} }
  { static const double sta=getenv("ST")?atof(getenv("ST")):1e9; static const u64 s0=rel+(u64)(std::min(sta,1e6)*hz); static std::vector<u8> img(8<<20); static int run=0; static u32 blk=0,len=0; static u64 due=0; static u32 last=0; static FILE*ss=nullptr;
    auto q=[&](u32 a){t->qaddr=a;t->qclk=0;t->eval();t->qclk=1;t->eval();}; auto cmd=[&](int b){t->snap_blk=b;t->snap_t=!t->snap_t;fprintf(sf,"%llu state command %d\n",(unsigned long long)c,b);};
    const u64 at_[3]={s0,s0+(u64)(0.25*hz),s0+(u64)(0.5*hz)}; if(sta<1e6)for(int i=0;i<3;i++){ if(c==at_[i])cmd(3); if(c==at_[i]+100){cmd(i==2?2:1);run=i+1;blk=0;last=0;due=0;} }
    if(run&&c>at_[run-1]+200&&t->snap_ready&&(t->snap_ready_seq&0x4000)&&t->snap_ready_seq!=last&&!due)due=c+200+rnd2()%200;
    if(due&&c==due){ due=0;u32 id=t->snap_ready_seq,k=id&0x3fff; last=id; if(!ss)ss=fopen((out+".sts").c_str(),"wb"); fwrite(&id,1,4,ss);
      if(id>>15)memcpy(&ps[0xfc00],&img[k*1024],1024); else {u8 d[1025];for(int i=0;i<=1024;i++){q(i);d[i]=t->qdata;}q(0);bool head=k==0&&blk;if(k==0&&!head)memset(d,0,32); /* not written yet: whatever the RAM held */ fwrite(d,1,head?32:1024,ss);memcpy(&img[k*1024],d,head?32:1024);if(head){len=blk;run=0;fprintf(sf,"%llu state saved, %u blocks\n",(unsigned long long)c,blk);printf("state saved, %u blocks\n",blk);}} blk++;
      if(run==1&&blk==60){cmd(3);run=0;} else for(int i=0;i<24;i++)q(0x600|(k&0x1ff)); q(0);q(0); if(run==3&&blk==len){run=0;fprintf(sf,"%llu state loaded\n",(unsigned long long)c);printf("state loaded\n");} fflush(ss); fflush(stdout); } }
  lh=ph; if(c>rel+1000){u16 a=t->audio^0x8000;if(a<amin)amin=a;if(a>amax)amax=a;}
  if(c>rel&&(c-rel)%6710886==0){ {char fn[300];sprintf(fn,"%s.%02d.ppm",out.c_str(),(int)((c-rel)/6710886));FILE*f=fopen(fn,"wb");fprintf(f,"P6\n160 144\n255\n");for(u16 x:shown){u8 q[3]={(u8)((x&31)<<3),(u8)((x>>5&31)<<3),(u8)((x>>10&31)<<3)};fwrite(q,1,3,f);}fclose(f);} printf("%.1f s: frames %llu, lit pixels %llu (first picture %.3f s), audio range %d, requests %llu, overlaps %llu, bad %d\n",(c-rel)/hz,(unsigned long long)frames,(unsigned long long)nb,firstnb?(firstnb-rel)/hz:0.0,amax-amin,(unsigned long long)nreq,(unsigned long long)over,t->bad);fflush(stdout);fflush(rq);} }
 fclose(rq); fclose(sf); FILE*f=fopen((out+".ppm").c_str(),"wb");fprintf(f,"P6\n160 144\n255\n");for(u16 x:shown){u8 q[3]={(u8)((x&31)<<3),(u8)((x>>5&31)<<3),(u8)((x>>10&31)<<3)};fwrite(q,1,3,f);}fclose(f); }
