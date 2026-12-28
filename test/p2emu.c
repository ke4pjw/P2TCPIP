// Functional P2 emulator (approximate cycle counts) with LAN8720 PHY board model on a TAP device.
// Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <stddef.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <linux/if_tun.h>
typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64; typedef int64_t s64; typedef uint8_t u8;
u8 hub[0x100000+64];
#define HM 0xFFFFF
static u32 rl(u32 a){u32 v;memcpy(&v,hub+(a&HM),4);return v;} static u32 rw(u32 a){uint16_t v;memcpy(&v,hub+(a&HM),2);return v;}
static void oob(u32 a);
static void wl(u32 a,u32 v){ if((a&HM)>=0x80000){static int k;if(k++<3)oob(a);return;} memcpy(hub+(a&HM),&v,4);} static void ww(u32 a,u32 v){memcpy(hub+(a&HM),&v,2);} static void wb(u32 a,u32 v){hub[a&HM]=v;}
typedef struct{ int run; u32 r[512],l[512],pc,stk[8]; int C,Z; u64 cyc;
 u32 q; int setq; int setqAlt; u32 augs,augd; int fs,fd; int as,ad,ar,ai; u32 vs,vd,vr,vi; int xs; u32 xsv;
 u32 repS,repE,repN; int repOn,repInf; u32 skip; int skipfast; int skdepth;
 u32 fifo; int fmode; u32 xb,xb1; int xone; u32 qx[16],qy[16]; int qh,qt; u32 cx,cy; int fx,fy; u32 gx;
 u32 ct1,ct2,ct3; u32 se[4]; int ev; int atn; int id; u64 wait0; int waiting; int alb; } cog;
static u32 xr[256][4]; static int xrn,xrd; cog cogs[8]; static int curc; static void oob(u32 a){cog*c=&cogs[curc];if(!xrd){xrd=1;for(int k=0;k<120;k++){int j=(xrn-120+k)&255;fprintf(stderr,"  bc@%05x %02x x=%x ptra=%x\n",xr[j][0],xr[j][1],xr[j][2],xr[j][3]);}}fprintf(stderr,"cog %d pc %x: hub write beyond end %x x=%x pb=%x ptra=%x fifo=%x w=%x\n",curc,c->pc,a,c->r[0x1d5],c->r[0x1f7],c->r[0x1f8],c->fifo,c->r[0x1d3]);} int locks[16],lalloc[16];
static u32 xo[4]={1,2,3,4}; static u32 rnd(void){u32 t=xo[3];u32 s=xo[0];xo[3]=xo[2];xo[2]=xo[1];xo[1]=s;t^=t<<11;t^=t>>8;return xo[0]=t^s^(s>>19);}
// ---------------- pins
static int BASE=16; static int CPP=4; // clocks per bit pair
u32 pmode[64],px[64],py[64]; static u32 dirv[2],outv[2];
static u64 now;
static int tapfd=-1; static int droprx,droptx; long nrx,ntx,nmiss,nover,nunder,nbadfcs;
static u32 crct[256]; static u32 fcs(const u8*b,int n){u32 c=~0u;while(n--)c=(c>>8)^crct[(c^*b++)&255];return ~c;}
static int DIR(int p){return dirv[p>>5]>>(p&31)&1;} static int OUT(int p){return outv[p>>5]>>(p&31)&1;}
// MDIO slave
static int mdc_o,md_n,md_drv,md_bit; static u32 md_sh; static int md_ones; static u32 md_out;
static uint32_t phyreg[32]={0x3100,0x782D,0x0007,0xC0F1,0x01E1,0x45E1}; static int mdr,mdop,mda;
static int linkup=1;
// I2C slave (24AA02E48 at A0)
static int scl_o=1,sda_o=1,i_on,i_n,i_sh,i_ph,i_ack,i_ptr,i_rd,i_pull,i_sel; static u8 rom[6]={0x00,0x04,0xA3,0x46,0x97,0xE1};
static int mdio_line(void){int p=BASE+2; if(DIR(p)&&pmode[p]==0)return OUT(p); if(md_drv)return md_bit; return 1;}
static int sda_line(void){int p=BASE+3; if(i_pull)return 0; if(DIR(p)){ if(pmode[p]==0) return OUT(p); return OUT(p);} return 1;}
static void pinsChanged(void){
  int mdc=DIR(BASE)?OUT(BASE):0, sda=sda_line(), scl=mdc;
  if(mdc&&!mdc_o){ // MDC rising: sample
    int b=mdio_line();
    if(!md_drv&&md_n<0){ if(b)md_ones++; else {if(md_ones>=32){md_n=1;md_sh=0;} md_ones=0;} }
    else if(md_n>=0){ md_sh=md_sh<<1|b; md_n++;
      if(md_n==14){mdop=md_sh>>10&3;mda=md_sh>>5&31;mdr=md_sh&31;}
      if(md_n==32){ if(mdop==1&&mda==1&&!md_drv){phyreg[mdr]=md_sh&0xffff; if(getenv("VERB"))fprintf(stderr,"mdio write r%d=%04x\n",mdr,md_sh&0xffff);} md_n=-1; md_ones=0; md_drv=0;}
      else if(md_n>=14&&mdop==2&&mda==1){ md_drv=1; if(md_n==14){md_bit=1;} else if(md_n==15) md_bit=0,md_out=(mdr==1?(phyreg[1]&~4)|(linkup<<2):phyreg[mdr]); else {md_bit=md_out>>(31-md_n)&1;} }
    } }
  // I2C
  if(scl&&scl_o){ if(sda_o&&!sda){i_on=1;i_n=0;i_ph=0;i_sel=0;i_rd=0;} else if(!sda_o&&sda){i_on=0;i_pull=0;} }
  else if(i_on&&scl&&!scl_o){ if(i_n<8){ if(!(i_rd&&i_ph)) i_sh=i_sh<<1|sda; } else if(i_rd&&i_ph) i_ack=!sda; i_n++; }
  else if(i_on&&!scl&&scl_o){ i_pull=0;
    if(i_n==8){ if(i_ph==0){ i_sel=((i_sh&0xfe)==0xA0); i_rd=i_sh&1; if(i_sel)i_pull=1; else i_on=0; } else if(!i_rd&&i_sel){ i_ptr=i_sh&255; i_pull=1; } }
    if(i_n==9){ i_n=0; if(i_rd&&i_ph&&!i_ack) i_on=0; if(i_ph)if(i_rd)i_ptr++; i_ph++; i_sh=0; }
    if(i_on&&i_rd&&i_ph&&i_n<8){ int v=(i_ptr>=0xFA&&i_ptr<=0xFF)?rom[i_ptr-0xFA]:0xFF; i_pull=!((v>>(7-i_n))&1); } }
  mdc_o=mdc; scl_o=scl; sda_o=sda_line(); }
// transmit
static u32 tw[3][2000]; static int tn[3]; static int txon; static u64 txT;
static void txWord(int k,u32 v,u64 t){ if(!DIR(BASE+(k==2?1:k==0?2:3)))tn[k]=0; if(tn[k]<2000){ if(txon&&k==0&&0){} tw[k][tn[k]++]=v&0xffff; }
  if(k==2&&txon){ int n=tn[2]-1; /* word n needed at txT+n*16*CPP */ if(t>txT+(u64)n*16*CPP) {nunder++;} } }
static void txEnd(void){ static u8 b[4096]; int n=tn[2]; int bits=0; if(tn[0]<n)n=tn[0]; if(tn[1]<n)n=tn[1];
  static u8 pr[40000]; int np=0; for(int i=0;i<n;i++)for(int j=0;j<16;j++) if(tw[2][i]>>j&1) pr[np++]=(tw[0][i]>>j&1)|(tw[1][i]>>j&1)<<1;
  tn[0]=tn[1]=tn[2]=0; txon=0; if(!np)return; int i=0; while(i<np&&pr[i]==1)i++; if(i<20||i>=np||pr[i]!=3){fprintf(stderr,"TX bad preamble i=%d np=%d\n",i,np);return;} i++;
  int l=(np-i)/4; if((np-i)&3)fprintf(stderr,"TX dribble\n"); for(int k=0;k<l;k++)b[k]=pr[i+4*k]|pr[i+4*k+1]<<2|pr[i+4*k+2]<<4|pr[i+4*k+3]<<6;
  u32 f; memcpy(&f,b+l-4,4); if(l<64||l>1518||fcs(b,l-4)!=f){nbadfcs++;fprintf(stderr,"TX bad frame len %d\n",l);return;}
  ntx++; if((int)(rnd()%1000)>=droptx) if(write(tapfd,b,l-4)<0){} }
// receive: one frame on the wire at a time
static u8 rb[2048]; static int rbn; static u64 rT0,rEnd; static int rst; static u32 sh[3]; static int rpos; static int rk; static int listening,rev1,rev2,rdir; static u64 rWord;
static int pairs(void){return rk+32+rbn*4;}
static int crs(u64 t){return rbn&&t>=rT0&&t<rEnd;}
static void rxPoll(u64 t){ static int n; if(rbn&&t>=rEnd){ if(!rst)nmiss++; rbn=0; }
  if(!rbn){ if(++n&15)return; int l=read(tapfd,rb,1600); if(l<=0)return; if(l<60){memset(rb+l,0,60-l);l=60;} if((int)(rnd()%1000)<droprx)return;
   u32 f=fcs(rb,l); memcpy(rb+l,&f,4); rbn=l+4; rk=2+rnd()%5; u64 g=rEnd+48*CPP; rT0=t+4>g?t+4:g; rEnd=rT0+(u64)pairs()*CPP; rst=0; nrx++; rev1=1; } }
static void rbit(int i){ int d0=0,d1=0,c=0; if(i<rk){c=1;} else if(i<rk+32){c=1;d0=1;d1=(i==rk+31);} else if(i<pairs()){int q=i-rk-32; int v=rb[q>>2]>>((q&3)*2)&3; d0=v&1;d1=v>>1;c=1;}
  sh[0]=sh[0]>>1|(u32)d0<<31; sh[1]=sh[1]>>1|(u32)d1<<31; sh[2]=sh[2]>>1|(u32)c<<31; }
static int getpin(int p,u64 t){ if(p==BASE+2)return mdio_line(); if(p==BASE+3)return sda_line(); if(p==BASE+4||p==BASE+5)return crs(t); return DIR(p)?OUT(p):0; }
static void dirSet(int p,int v,u64 t){ int o=DIR(p); if(v)dirv[p>>5]|=1u<<(p&31); else dirv[p>>5]&=~(1u<<(p&31)); if(o==v)return;
  if(p==BASE+1&&(pmode[p]&0x3e)==0x38){ if(v){txon=1;txT=t;} else if(txon)txEnd(); }
  if(p==BASE+6){ if(v){ rdir=1; rpos=0; sh[0]=sh[1]=sh[2]=0; if(rbn&&t>=rT0){ if(t>rT0+8*CPP) {nmiss++; } rst=1; } rWord=(rbn?rT0:t); } else {rdir=0;} } }
static void wypin(int p,u32 v,u64 t){ py[p]=v; if((pmode[p]&0x3e)==0x38){ if(p==BASE+1)txWord(2,v,t); if(p==BASE+2)txWord(0,v,t); if(p==BASE+3)txWord(1,v,t);} if(p==62&&(pmode[p]&0x3e)==0x3c){putchar(v&255);fflush(stdout);} }
// ---------------- cpu
static u32 ror(u32 v,int n){n&=31;return n?v>>n|v<<(32-n):v;} static u32 rev32(u32 v){u32 r=0;for(int i=0;i<32;i++)r=r<<1|(v>>i&1);return r;}
static int cond(int e,int C,int Z){return e>>((C<<1)|Z)&1;}
static void startcog(int n,u32 pa,u32 pb,int hubx,u64 t){ cog*c=&cogs[n]; memset(c->stk,0,sizeof c->stk); u32 q=c->q; memset((char*)c+offsetof(cog,pc),0,sizeof(cog)-offsetof(cog,pc)); c->id=n; c->run=1; c->cyc=t+500; for(int i=0;i<8;i++)c->stk[i]=0; c->r[0x1f8]=pa; c->r[0x1f9]=pb; if(hubx)c->pc=pb; else {for(int i=0;i<0x1f8;i++)c->r[i]=rl(pb+4*i); c->pc=0;} }
static void qpush(cog*c,u32 x,u32 y){if(c->qh==c->qt)c->fx=c->fy=0;c->qx[c->qt&15]=x;c->qy[c->qt&15]=y;c->qt++;}
static void qpop(cog*c){if(c->qh!=c->qt){c->cx=c->qx[c->qh&15];c->cy=c->qy[c->qh&15];c->qh++;c->fx=c->fy=1;}}
static void push(cog*c,u32 v){for(int i=7;i>0;i--)c->stk[i]=c->stk[i-1];c->stk[0]=v;} static u32 pop(cog*c){u32 v=c->stk[0];for(int i=0;i<7;i++)c->stk[i]=c->stk[i+1];return v;}
static u32 rfb(cog*c){return hub[c->fifo++&HM];} static u32 rfw(cog*c){u32 v=rw(c->fifo);c->fifo+=2;return v;} static u32 rfl(cog*c){u32 v=rl(c->fifo);c->fifo+=4;return v;}
static u32 rfvar(cog*c,int s){u32 v=0;int n=0;u32 b;do{b=rfb(c);if(n<21)v|=(b&127)<<n;else v|=b<<n;n+=n<21?7:8;}while(b&0x80&&n<28&&n!=29);int bits=n; if(s&&bits<32&&(v>>(bits-1)&1))v|=~0u<<bits;return v;}
static void die(cog*c,u32 pc,u32 i,const char*m){fprintf(stderr,"cog %d pc %05x ins %08x: %s\n",c->id,pc,i,m);exit(3);}
static u32 ptrx(cog*c,u32 S,int big,int size,int blk,int skipbug){ // returns address, updates ptr
  u32*p;int U,P;s32 idx; if(big){p=&c->r[0x1f8+(S>>22&1)];U=S>>21&1;P=S>>20&1;idx=(s32)(S<<12)>>12;}
  else{p=&c->r[0x1f8+(S>>7&1)];U=S>>6&1;P=S>>5&1; idx=U?(s32)(S<<27)>>27:(s32)(S<<26)>>26; }
  if(!U&&!big){u32 a=*p+idx*size;return a;} if(!big){ if(idx==-16) idx=16; int st=idx*size; if(blk&&!skipbug)st=idx*4*blk; u32 a=*p; *p+=st; return P?a:a+st; }
  u32 a=*p; if(U){*p+=idx;return P?a:a+idx;} return a+idx; }
static void doxbyte(cog*c);
static void jump(cog*c,u32 t){ c->repOn=0; t&=0xFFFFF; c->pc=t; }
static void doret(cog*c,int wcz){ u32 v=pop(c); if(wcz&2)c->C=v>>31; if(wcz&1)c->Z=v>>30&1; if(c->skdepth)c->skdepth--; u32 t=v&0xFFFFF; if(t>=0x1f8&&t<=0x1ff){push(c,v);c->repOn=0;doxbyte(c);} else jump(c,t); }
 static void doxbyte(cog*c){ if(c->id==0&&!xrd){ if((c->fifo&HM)>atoi(getenv("PEND")?getenv("PEND"):"9999999")){xrd=1;fprintf(stderr,"jump to %x\n",c->fifo&HM);for(int k=0;k<250;k++){int j=(xrn-250+k)&255;fprintf(stderr,"  bc@%05x %02x x=%x ptra=%x\n",xr[j][0],xr[j][1],xr[j][2],xr[j][3]);}} int j=xrn++&255; xr[j][0]=c->fifo&HM; xr[j][1]=hub[c->fifo&HM]; xr[j][2]=c->r[0x1d5]; xr[j][3]=c->r[0x1f8]; }
 u32 cfg=c->xone?c->xb1:c->xb; c->xone=0; u32 b=rfb(c); u32 A=cfg&0x100; int mode=cfg>>1&15; u32 ix; u32 m=cfg>>1&7;
  c->r[0x1f6]=b; c->r[0x1f7]=c->fifo&HM; int B=cfg>>4&15; if((cfg>>1&7)==0){ if(B&&(b>>4)>=B) ix=(B<<4)+((b>>4)-B); else ix=b; ix|=A; } else {fprintf(stderr,"xbyte mode %x\n",cfg);exit(3);}
  (void)mode;(void)m; u32 e=c->l[ix]; if(cfg&1){c->C=b>>1&1;c->Z=b&1;} c->pc=e&0x3ff; c->skip=e>>10; c->skipfast=1; c->skdepth=0; c->repOn=0; c->cyc+=6; }
static int evt(cog*c,int e,u64 t){ switch(e){ case 1:return (s32)((u32)t-c->ct1)>=0&&c->ev&2; case 4: case 5:{ u32 s=c->se[e-4]; int p=s&63; int m=s>>6&7;
   if(p==BASE+4){ rxPoll(t); if(rbn&&rev1&&t>=rT0){return 1;} return 0; } if(p==BASE+2){ return 1; } if(p==BASE+6){ return 1;} (void)m; return 0;} case 14:return c->atn!=0; } return 0; }
static void evclr(cog*c,int e){ if(e==4&&(c->se[0]&63)==BASE+4)rev1=0; if(e==14)c->atn=0; if(e==1)c->ev&=~2; }
static int step(cog*c){
  if(c->repOn&&c->pc==c->repE){ if(c->repInf||--c->repN){c->pc=c->repS;} else c->repOn=0; }
  u32 pc=c->pc,i; int hx=pc>=0x400; u32 inc=hx?4:1;
  if(c->skip&&!c->skdepth){ // fast skip
    while((c->skip&1)){ c->skip>>=1; c->pc+=inc; if(!c->skipfast||hx)c->cyc+=2; if(!c->skip)break; }
    c->skip>>=1; pc=c->pc; if(c->repOn&&pc==c->repE&&0){} }
  i=pc<0x200?c->r[pc]:pc<0x400?c->l[pc-0x200]:rl(pc);
  c->pc=pc+inc; c->cyc+=2;
  if(c->ai){ c->ai=0; i=c->vi; }
  int e=i>>28; int ret=0; if(!e){ if(!i)return 1; e=15; ret=1; }
  u32 op=i>>21&127; int cz=i>>19&3, L=i>>18&1; int WC=cz>>1,WZ=cz&1; u32 df=i>>9&511,sf=i&511;
  int isalt=(op>=0x4a&&op<=0x4d&&!(op==0x4a&&cz<2)&&!(op==0x4d&&cz)); 
  int ok=cond(e,c->C,c->Z);
  if(op>=0x78){ // augs/augd
    if(ok){ if(i>>23&1){c->fd=1;c->augd=(i&0x7fffff)<<9;} else {c->fs=1;c->augs=(i&0x7fffff)<<9;} } return 1; }
  if(c->ad){df=c->vd;c->ad=0;} if(c->as){sf=c->vs;c->as=0;} u32 rf=df; if(c->ar){rf=c->vr;c->ar=0;}
  int sq=c->setq,sq2=c->setqAlt; if(!isalt){c->setq=0;}
  int altbug=c->alb; if(isalt&&sq)altbug=1; else if(!sq)altbug=0; c->alb=altbug;
  if(!ok){ return 1; }
  if(!L&&op<0x6b&&sf>=0x1fe){u32 v=0;for(int k=0;k<32;k++)v|=(u32)getpin((sf&1)*32+k,c->cyc)<<k;c->r[sf]=v;}
  int big=c->fs; u32 S=L?(c->fs?(c->augs|sf):sf):c->r[sf]; u32 D=c->r[df]; if(L)c->fs=0; u32 R=D; int wr=1; int C=c->C,Z=c->Z; int nC=C,nZ=Z; if(c->xs&&0){}
  if(op<0x6b&&c->xs){S=c->xsv;c->xs=0;}
  u64 t; int sn=S&31; int zr=1;
#define DIMM(b) (b?(c->fd?(c->fd=0,c->augd|df):df):D)
  switch(op){
  case 0:R=ror(D,sn);nC=sn?D>>(sn-1)&1:D&1;break; case 1:R=ror(D,32-sn);nC=sn?D>>(32-sn)&1:D>>31;break;
  case 2:R=D>>sn;nC=sn?D>>(sn-1)&1:D&1;break; case 3:R=D<<sn;nC=sn?D>>(32-sn)&1:D>>31;break;
  case 4:R=sn?(D>>sn)|((C?~0u:0)<<(32-sn)):D;nC=sn?D>>(sn-1)&1:D&1;break; case 5:R=sn?(D<<sn)|((C?~0u:0)>>(32-sn)):D;nC=sn?D>>(32-sn)&1:D>>31;break;
  case 6:R=(s32)D>>sn;nC=sn?D>>(sn-1)&1:D&1;break; case 7:R=sn?(D<<sn)|((D&1?~0u:0)>>(32-sn)):D;nC=sn?D>>(32-sn)&1:D>>31;break;
  case 8:t=(u64)D+S;R=t;nC=t>>32&1;break; case 9:t=(u64)D+S+C;R=t;nC=t>>32&1;nZ=Z&&!R;zr=0;break;
  case 10:{s64 x=(s64)(s32)D+(s32)S;R=x;nC=x<0;}break; case 11:{s64 x=(s64)(s32)D+(s32)S+C;R=x;nC=x<0;nZ=Z&&!R;zr=0;}break;
  case 12:R=D-S;nC=D<S;break; case 13:R=D-S-C;nC=(u64)D<(u64)S+C;nZ=Z&&!R;zr=0;break;
  case 14:{s64 x=(s64)(s32)D-(s32)S;R=x;nC=x<0;}break; case 15:{s64 x=(s64)(s32)D-(s32)S-C;R=x;nC=x<0;nZ=Z&&!R;zr=0;}break;
  case 16:nC=D<S;nZ=D==S;zr=0;wr=0;break; case 17:nC=(u64)D<(u64)S+C;nZ=Z&&(D-S-C)==0;zr=0;wr=0;break;
  case 18:nC=(s32)D<(s32)S;nZ=D==S;zr=0;wr=0;break; case 19:nC=(s64)(s32)D<(s64)(s32)S+C;nZ=Z&&(D-S-C)==0;zr=0;wr=0;break;
  case 20:nC=S<D;nZ=D==S;zr=0;wr=0;break; case 21:nC=(D-S)>>31;nZ=D==S;zr=0;wr=0;break;
  case 22:R=S-D;nC=S<D;break; case 23:nC=D>=S;R=nC?D-S:D;break;
  case 24:nC=D<S;if(nC)R=S;break; case 25:nC=D>S;if(nC)R=S;break; case 26:nC=(s32)D<(s32)S;if(nC)R=S;break; case 27:nC=(s32)D>(s32)S;if(nC)R=S;break;
  case 28:R=C?D-S:D+S;break; case 29:R=C?D+S:D-S;break; case 30:R=Z?D-S:D+S;break; case 31:R=Z?D+S:D-S;break;
  case 32:case 33:case 34:case 35:case 36:case 37:case 38:case 39:{
    if(WC!=WZ){ int b=D>>(S&31)&1; if(op&1)b=!b; int k=(op-32)>>1; int cur=WC?C:Z; int v=k==0?b:k==1?(cur&b):k==2?(cur|b):(cur^b); if(WC)c->C=v; else c->Z=v; wr=0; goto noflags; }
    int n=S>>5&31,b0=S&31; if(sq)n=c->q&31; u32 m=0; for(int k=0;k<=n;k++)m|=1u<<((b0+k)&31); int v=0; int orig=D>>b0&1;
    switch(op){case 32:R=D&~m;break;case 33:R=D|m;break;case 34:v=C;R=v?D|m:D&~m;break;case 35:v=!C;R=v?D|m:D&~m;break;case 36:v=Z;R=v?D|m:D&~m;break;case 37:v=!Z;R=v?D|m:D&~m;break;case 38:R=(D&~m)|(rnd()&m);break;case 39:R=D^m;break;}
    if(cz==3){c->C=c->Z=orig;} c->r[rf]=R; goto noflags; }
  case 40:R=D&S;nC=__builtin_parity(R);break; case 41:R=D&~S;nC=__builtin_parity(R);break; case 42:R=D|S;nC=__builtin_parity(R);break; case 43:R=D^S;nC=__builtin_parity(R);break;
  case 44:R=(D&~S)|(C?S:0);nC=__builtin_parity(R);break; case 45:R=(D&~S)|(!C?S:0);nC=__builtin_parity(R);break; case 46:R=(D&~S)|(Z?S:0);nC=__builtin_parity(R);break; case 47:R=(D&~S)|(!Z?S:0);nC=__builtin_parity(R);break;
  case 48:R=S;nC=S>>31;break; case 49:R=~S;nC=R>>31;break; case 50:R=(s32)S<0?-S:S;nC=S>>31;break; case 51:R=-S;nC=R>>31;break;
  case 52:R=C?-S:S;nC=R>>31;break; case 53:R=!C?-S:S;nC=R>>31;break; case 54:R=Z?-S:S;nC=R>>31;break; case 55:R=!Z?-S:S;nC=R>>31;break;
  case 56:nC=D==S;R=nC?0:D+1;break; case 57:nC=D==0;R=nC?S:D-1;break;
  case 58:R=sn==31?D:D&((2u<<sn)-1);nC=D>>sn&1;break; case 59:R=(s32)(D<<(31-sn))>>(31-sn);nC=D>>sn&1;break;
  case 60:R=S?31-__builtin_clz(S):0;nC=S!=0;break; case 61:R=__builtin_popcount(S);nC=R&1;break;
  case 62:nC=__builtin_parity(D&S);nZ=!(D&S);zr=0;wr=0;break; case 63:nC=__builtin_parity(D&~S);nZ=!(D&~S);zr=0;wr=0;break;
  case 64:case 65:{int n=(op&1)<<2|cz;R=(D&~(15u<<4*n))|(S&15)<<4*n;c->r[rf]=R;goto noflags;} case 66:case 67:{int n=(op&1)<<2|cz;c->r[rf]=S>>4*n&15;goto noflags;} case 68:case 69:{int n=(op&1)<<2|cz;c->r[rf]=D<<4|(S>>4*n&15);goto noflags;}
  case 70:c->r[rf]=(D&~(255u<<8*cz))|(S&255)<<8*cz;goto noflags; case 71:c->r[rf]=S>>8*cz&255;goto noflags; case 72:c->r[rf]=D<<8|(S>>8*cz&255);goto noflags;
  case 73:if(cz<2)c->r[rf]=(D&~(0xffffu<<16*cz))|(S&0xffff)<<16*cz;else c->r[rf]=S>>16*(cz&1)&0xffff;goto noflags;
  case 74: if(cz<2){c->r[rf]=D<<16|(S>>16*cz&0xffff);goto noflags;} {u32 a=D+(S&511); int n=a&7; s32 inc2=(s32)(S<<14)>>23; c->r[df]=D+inc2; if(cz==2){c->ad=1;c->vd=a>>3&511;}else{c->as=1;c->vs=a>>3&511;} die(c,pc,i,"altsn n"); (void)n;} goto noflags;
  case 75: die(c,pc,i,"altsb..");
  case 76: { if(cz==3){c->ad=1;c->vd=((D>>5&511)+(S&511))&511;goto noflags;} u32 a=(D+S)&511; s32 inc2=(s32)(S<<14)>>23; if(inc2)c->r[df]=D+inc2; if(cz==0){c->ar=1;c->vr=a;} if(cz==1){c->ad=1;c->vd=a;} if(cz==2){c->as=1;c->vs=a;} goto noflags; }
  case 77: if(cz==0){ if(S!=0x164)die(c,pc,i,"alti"); c->ai=1;c->vi=D; } else if(cz==1) c->r[rf]=(D&~(511u<<19))|(S&511)<<19; else if(cz==2) c->r[rf]=(D&~(511u<<9))|(S&511)<<9; else c->r[rf]=(D&~511u)|(S&511); goto noflags;
  case 78: if(cz==0)c->r[rf]=1u<<sn; else if(cz==1)c->r[rf]=sn==31?~0u:(2u<<sn)-1; else if(cz==2){c->r[rf]=((C^D)&1)?(D>>1)^S:D>>1;} else {u32 d=D;for(int k=0;k<4;k++){d=((c->q>>31^d)&1)?(d>>1)^S:d>>1;c->q<<=1;}c->r[rf]=d;} goto noflags;
  case 79: if(cz==3){u32 v=0;for(int k=0;k<4;k++)v|=(D>>8*(S>>2*k&3)&255)<<8*k;c->r[rf]=v;} else if(cz==2)c->r[rf]=(D&~c->q)|(S&c->q); else if(cz==1){u32 v=D;for(int k=0;k<8;k++)if(S>>4*k&15)v=(v&~(15u<<4*k))|(S&(15u<<4*k));c->r[rf]=v;} else {u32 v=D;for(int k=0;k<16;k++)if(S>>2*k&3)v=(v&~(3u<<2*k))|(S&(3u<<2*k));c->r[rf]=v;} goto noflags;
  case 80: if(cz<2)R=(D&0xffff)*(S&0xffff); else R=(s32)(int16_t)D*(s32)(int16_t)S; if(WZ){c->Z=!(WC?0:0)&&R==0;} c->r[rf]=R; goto noflags;
  case 81: if(cz<2)R=(D&0xffff)*(S&0xffff)>>16; else R=(s32)(int16_t)D*(s32)(int16_t)S>>14; if(WZ)c->Z=!R; c->xs=1;c->xsv=R; goto noflags;
  case 83: if(cz==3)die(c,pc,i,"wmlong"); {u32 v=D+S;c->r[rf]=v;if(cz==0){c->ct1=v;c->ev|=2;}} goto noflags;
  case 84: { int p=S&63; u32 v; c->cyc+=0; if(p>=BASE+5&&p<=BASE+7){v=p==BASE+5?sh[2]:p==BASE+6?sh[0]:sh[1];} else v=0; R=v; nC=0; if(WC)c->C=0; c->r[rf]=R; goto noflags; }
  case 85:{u32 a=S; if(L&&S&0x100)a=ptrx(c,S,big,1,0,0); R=c->l[a&511];nC=R>>31;c->cyc+=1;}break;
  case 86:case 87:case 88:{ int sz=1<<(op-86); u32 a=S; int n=sq?c->q&511:0; if(L&&(big?S>>23&1:S&0x100))a=ptrx(c,S,big,sz,sq?n+1:0,altbug); 
     if(op==88&&sq){ for(int k=0;k<=n;k++){ if(sq2)c->l[(df+k)&511]=rl(a+4*k); else c->r[(df+k)&511]=rl(a+4*k);} c->cyc+=7+n; c->alb=0; goto noflags; }
     R=sz==1?hub[a&HM]:sz==2?rw(a):rl(a); nC=R>>(sz*8-1)&1; c->cyc+=11; }break;
  case 89:{ if(cz==3&&0){} u32 ret2=c->pc|c->C<<31|c->Z<<30; u32 tgt=L?c->pc+((s32)(sf<<23)>>23)*(hx?4:1):S; if(L&&big)tgt=c->pc+((s32)(S<<12)>>12)*(hx?4:1); if(WC)c->C=S>>31;if(WZ)c->Z=S>>30&1; c->r[rf]=ret2; jump(c,tgt); c->cyc+=2; goto noflags;}
  case 90: die(c,pc,i,"callpa");
#define REL (L?(big?c->pc+((s32)(S<<12)>>12)*(hx?4:1):c->pc+((s32)(sf<<23)>>23)*(hx?4:1)):S)
  case 91:case 92:case 93:{ int k=(op-91)*4+cz; int j=0; switch(k){case 0:R=D-1;j=!R;break;case 1:R=D-1;j=!!R;break;case 2:R=D-1;j=R==~0u;break;case 3:R=D-1;j=R!=~0u;break;case 4:R=D+1;j=!R;break;case 5:R=D+1;j=!!R;break;case 6:j=!D;break;case 7:j=!!D;break;case 8:j=D==~0u;break;case 9:j=D!=~0u;break;case 10:j=D>>31;break;case 11:j=!(D>>31);break;}
     c->r[rf]=R; if(j){jump(c,REL);c->cyc+=hx?11:2; if(ret)goto done;} goto noflags; }
  case 94: if(cz==0)die(c,pc,i,"tjv"); if(cz==1){ int k=df&15,n=df>>4&1; int v=evt(c,k,c->cyc); if(v)evclr(c,k); if(v!=n){jump(c,REL);c->cyc+=2;} goto noflags;} die(c,pc,i,"setpat");
  case 96:{ u32 DD=DIMM(WC?0:WZ); if(WC==0){ /* wrpin */ int p=S&63,n=S>>6&31; for(int k=0;k<=n;k++)pmode[(p&32)|((p+k)&31)]=DD; pinsChanged(); } else { DD=DIMM(WZ); int p=S&63,n=S>>6&31; for(int k=0;k<=n;k++)px[(p&32)|((p+k)&31)]=DD; } goto noflags; }
  case 97:{ u32 DD=DIMM(WZ); if(!WC){int p=S&63,n=S>>6&31; for(int k=0;k<=n;k++)wypin((p&32)|((p+k)&31),DD,c->cyc);} else {u32 a=S;if(L&&S&0x100)a=ptrx(c,S,big,1,0,0);c->l[a&511]=DD;} goto noflags; }
  case 98:{ u32 DD=DIMM(WZ); int sz=WC?2:1; u32 a=S; if(L&&(big?S>>23&1:S&0x100))a=ptrx(c,S,big,sz,0,0); if(WC)ww(a,DD);else wb(a,DD); c->cyc+=6; goto noflags;}
  case 99:{ if(!WC){ int n=sq?c->q&511:0; u32 a=S; if(L&&(big?S>>23&1:S&0x100))a=ptrx(c,S,big,4,sq?n+1:0,altbug);
       if(sq){for(int k=0;k<=n;k++)wl(a+4*k,WZ?DIMM(1):sq2?c->l[(df+k)&511]:c->r[(df+k)&511]);c->cyc+=n;c->alb=0;} else wl(a,DIMM(WZ)); c->cyc+=6; }
       else { u32 DD=DIMM(WZ);(void)DD; c->fifo=S;c->fmode=1;c->cyc+=11; } goto noflags; }
  case 100:{ if(!WC){(void)DIMM(WZ);c->fifo=S;c->fmode=2;c->cyc+=8;} else die(c,pc,i,"fblock"); goto noflags;}
  case 101: die(c,pc,i,"xinit");
  case 102:{ if(!WC)die(c,pc,i,"xcont"); u32 DD=DIMM(WZ)&511; c->repS=c->pc;c->repE=c->pc+DD*inc;c->repN=S;c->repInf=!S;c->repOn=DD!=0; goto noflags; }
  case 103:{ u32 DD=DIMM(WZ); int n=DD&15; if(DD&16){n=-1;for(int k=0;k<8;k++)if(!cogs[k].run){n=k;break;}} if(WC)c->C=n<0; if(n>=0){ u32 pp=sq?c->q:0; u32 s=S; startcog(n,pp,s&HM,DD>>5&1,c->cyc);} if(WC&&!WZ)c->r[df]=n<0?15:n; if(n==c->id)return 0; goto noflags; }
  case 104:{ u32 DD=DIMM(WZ); if(!WC){u64 v=(u64)DD*S;qpush(c,v,v>>32);} else {u64 n=(u64)(sq?c->q:0)<<32|DD; if(!S)qpush(c,~0u,DD); else qpush(c,n/S,n%S);} goto noflags; }
  case 105:{ u32 DD=DIMM(WZ); if(!WC){u64 n=(u64)DD<<32|(sq?c->q:0); if(!S)qpush(c,~0u,0);else qpush(c,n/S,n%S);} else {u64 n=(u64)S<<32|DD; u64 r=(u64)sqrtl((long double)n); while(r*r>n)r--; while((r+1)*(r+1)<=n&&r<0xffffffffu)r++; qpush(c,r,0);} goto noflags; }
  case 106:{ u32 DD=DIMM(WZ); double a=(double)S/4294967296.0*2*M_PI; if(!WC){double x=(s32)DD,y=sq?(s32)c->q:0; qpush(c,(s32)llround(x*cos(a)-y*sin(a)),(s32)llround(x*sin(a)+y*cos(a)));} else {double x=(s32)DD,y=(s32)S; double th=atan2(y,x)/(2*M_PI);if(th<0)th+=1; qpush(c,llround(hypot(x,y)),(u32)(th*4294967296.0));} goto noflags; }
  case 107: { u32 DD=DIMM(L); 
    if(sf>=64&&sf<96){ int k=sf-64; int grp=k>>3,b=k&7; int p=DD&63,n=DD>>6&31; if(sq)n=c->q&31;
      if(k<8&&WC!=WZ){ int v=getpin(p,c->cyc-3); if(b&1)v=!v; int kk=b>>1; int cur=WC?C:Z; v=kk==0?v:kk==1?(cur&v):kk==2?(cur|v):(cur^v); if(WC)c->C=v;else c->Z=v; goto noflags; }
      int orig=(grp==0?DIR(p):OUT(p)); for(int j=0;j<=n;j++){ int q=(p&32)|((p+j)&31); int cur=grp==0?DIR(q):OUT(q); int v=b==0?0:b==1?1:b==2?C:b==3?!C:b==4?Z:b==5?!Z:b==6?rnd()&1:!cur;
        if(grp==0)dirSet(q,v,c->cyc); else { if(v)outv[q>>5]|=1u<<(q&31);else outv[q>>5]&=~(1u<<(q&31)); if(grp==2)dirSet(q,0,c->cyc); if(grp==3)dirSet(q,1,c->cyc);} }
      if(cz==3)c->C=c->Z=orig; pinsChanged(); goto noflags; }
    switch(sf){
    case 0:break; case 1:if(WC){c->C=cogs[DD&7].run;}else c->r[df]=c->id;break; case 3:cogs[DD&7].run=0;if((DD&7)==c->id)return 0;break;
    case 4:{int n=-1;for(int k=15;k>=0;k--)if(!lalloc[k]){n=k;}if(n>=0)lalloc[n]=1;if(WC)c->C=n<0;c->r[df]=n<0?15:n;}break; case 5:lalloc[DD&15]=0;break;
    case 6:{int k=DD&15;int g=lalloc[k]&&(!locks[k]||locks[k]==c->id+1);if(g)locks[k]=c->id+1;if(WC)c->C=g;}break; case 7:{int k=DD&15;if(WC){c->C=locks[k]!=0;if(!L)c->r[df]=locks[k]?locks[k]-1:0;}if(locks[k]==c->id+1)locks[k]=0;}break;
    case 14:qpush(c,DD?(u32)(log2((double)DD)*134217728.0):0,0);break; case 15:qpush(c,(u32)llround(pow(2,(double)DD/134217728.0)),0);break;
    case 16:R=rfb(c);if(WC)c->C=R>>7&1;if(WZ)c->Z=!R;c->r[rf]=R;break; case 17:R=rfw(c);if(WC)c->C=R>>15&1;if(WZ)c->Z=!R;c->r[rf]=R;break; case 18:R=rfl(c);if(WC)c->C=R>>31;if(WZ)c->Z=!R;c->r[rf]=R;break;
    case 19:R=rfvar(c,0);if(WC)c->C=0;if(WZ)c->Z=!R;c->r[rf]=R;break; case 20:R=rfvar(c,1);if(WC)c->C=R>>31;if(WZ)c->Z=!R;c->r[rf]=R;break;
    case 21:wb(c->fifo++,DD);break; case 22:ww(c->fifo,DD);c->fifo+=2;break; case 23:wl(c->fifo,DD);c->fifo+=4;break;
    case 24:if(!c->fx)qpop(c);R=c->cx;c->fx=0;if(WC)c->C=R>>31;if(WZ)c->Z=!R;c->r[rf]=R;c->cyc+=20;break; case 25:if(!c->fy)qpop(c);R=c->cy;c->fy=0;if(WC)c->C=R>>31;if(WZ)c->Z=!R;c->r[rf]=R;c->cyc+=10;break;
    case 26:c->r[rf]=WC?(u32)(c->cyc>>32):(u32)c->cyc;break; case 27:R=rnd();if(!(L)) c->r[rf]=R;if(WC)c->C=R>>31;if(WZ)c->Z=R>>30&1;break;
    case 31:c->cyc+=DD;break; case 32:case 33:case 34:case 35:c->se[sf-32]=DD;break;
    case 36:{ int k=df&15,g=df>>4; if(g==0){int v=evt(c,k,c->cyc);if(v)evclr(c,k); if((c->se[1]&63)==BASE+6&&k==5)v=0; if(WC)c->C=v;if(WZ)c->Z=v;}
       else if(g==1){ if(!c->waiting){c->waiting=1;c->wait0=c->cyc;}
          if(k==5&&(c->se[1]&63)==BASE+6){ int n=(px[BASE+6]&31)+1; for(int j=0;j<n;j++)rbit(rpos++); u64 tw2=rT0+(u64)rpos*CPP+6; if(c->cyc>tw2+16*CPP)nover++; if(c->cyc<tw2)c->cyc=tw2; if(rpos>pairs()+64){fprintf(stderr,"rx ran past end\n");} c->waiting=0; }
          else if(k==4&&(c->se[0]&63)==BASE+2){ int n=tn[2]-1; u64 te=txT+(u64)n*16*CPP+2; if(txon&&c->cyc<te)c->cyc=te; c->waiting=0; }
          else { int v=evt(c,k,c->cyc); if(v){evclr(c,k);c->waiting=0;if(WC)c->C=0;} else if(sq&&(s32)((u32)c->cyc-c->q)>=0){c->waiting=0;if(WC)c->C=1;} else {c->pc=pc;c->setq=sq;c->setqAlt=sq2; if((c->se[0]&63)==BASE+4&&k==4){ if(!rbn)c->cyc+=60; else if(c->cyc<rT0)c->cyc=rT0; } return 1;} } }
       }break;
    case 40:c->q=DD;c->setq=1;c->setqAlt=0; if(ret&&0){} c->xb=ret&&c->stk[0]>=0x1f8&&c->stk[0]<=0x1ff?DD&511:c->xb; break;
    case 41:c->q=DD;c->setq=1;c->setqAlt=1; if(ret&&(c->stk[0]&0xfffff)>=0x1f8&&(c->stk[0]&0xfffff)<=0x1ff){c->xone=1;c->xb1=DD&511;c->setq=0;} break;
    case 42:push(c,DD);break; case 43:R=pop(c);c->r[rf]=R;if(WC)c->C=R>>31;if(WZ)c->Z=R>>30&1;break;
    case 44:if(WC)c->C=DD>>31;if(WZ)c->Z=DD>>30&1;jump(c,DD);c->cyc+=2;break;
    case 45:if(L){doret(c,cz);c->cyc+=2;goto done;} push(c,c->pc|c->C<<31|c->Z<<30);if(WC)c->C=DD>>31;if(WZ)c->Z=DD>>30&1;if(c->skip)c->skdepth++;jump(c,DD);c->cyc+=2;break;
    case 46:{u32*p=&c->r[0x1f8]; if(L){*p-=4;u32 v=rl(*p);if(WC)c->C=v>>31;if(WZ)c->Z=v>>30&1;if(c->skdepth)c->skdepth--;jump(c,v);}else{wl(*p,c->pc|c->C<<31|c->Z<<30);*p+=4;if(c->skip)c->skdepth++;jump(c,DD);}c->cyc+=8;}break;
    case 48:jump(c,c->pc+(s32)DD*(int)inc);break;
    case 49:c->skip=DD;c->skipfast=0;c->skdepth=0;break; case 50:c->skip=DD;c->skipfast=1;c->skdepth=0;break; case 51:c->skip=DD>>10;c->skipfast=1;c->skdepth=0;jump(c,DD&0x3ff);c->cyc+=2;break;
    case 52:c->r[rf]=c->fifo&HM;break; case 53:die(c,pc,i,"getbrk"); case 54:break; case 55:break; case 63:for(int k=0;k<8;k++)if(DD>>k&1)cogs[k].atn=1;break;
    case 96:{u32 a=0,b=0;for(int k=0;k<8;k++)for(int j=0;j<4;j++)a|=(D>>(k*4+j)&1)<<(j*8+k);c->r[rf]=a;(void)b;}break; case 97:{u32 a=0;for(int k=0;k<8;k++)for(int j=0;j<4;j++)a|=(D>>(j*8+k)&1)<<(k*4+j);c->r[rf]=a;}break;
    case 98:{u32 a=0;for(int k=0;k<16;k++)a|=(D>>2*k&1)<<k|(D>>(2*k+1)&1)<<(16+k);c->r[rf]=a;}break; case 99:{u32 a=0;for(int k=0;k<16;k++)a|=(D>>k&1)<<2*k|(D>>(16+k)&1)<<(2*k+1);c->r[rf]=a;}break;
    case 104:{u32 s=D; uint16_t a=s,b=s>>16; u32 r=rnd(); b^=a; a=(uint16_t)((a<<13|a>>3)^(b<<5)^b); b=(uint16_t)(b<<10|b>>6); c->r[rf]=a|(u32)b<<16; c->xs=1;c->xsv=r;}break;
    case 105:c->r[rf]=rev32(D);break; case 106:{u32 v=(u32)C<<31|(u32)Z<<30|D>>2;if(WC)c->C=D>>1&1;if(WZ)c->Z=D&1;c->r[rf]=v;}break; case 107:{u32 v=D<<2|C<<1|Z;if(WC)c->C=D>>31;if(WZ)c->Z=D>>30&1;c->r[rf]=v;}break;
    case 108:c->r[rf]=C;break; case 109:c->r[rf]=!C;break; case 110:c->r[rf]=Z;break; case 111:if(L){int cc=df>>4&15,zz=df&15; int ix=C<<1|Z; int a=cc>>ix&1,b=zz>>ix&1; if(WC)c->C=a;if(WZ)c->Z=b;}else c->r[rf]=!Z;break;
    default:die(c,pc,i,"subop"); }
    goto noflags; }
  default:
    L=i>>20&1;
    if(op>=0x6c&&op<=0x6f){ u32 a=i&0xfffff; if(L)a=c->pc+((s32)(a<<12)>>12)/(hx?1:4); a&=0xfffff; int rr=c->skip!=0; if(rr&&op!=0x6c)c->skdepth++;
      if(op==0x6d)push(c,c->pc|c->C<<31|c->Z<<30); else if(op==0x6e||op==0x6f){u32*p=&c->r[0x1f8+(op&1)];wl(*p,c->pc|c->C<<31|c->Z<<30);*p+=4;c->cyc+=4;}
      jump(c,a); c->cyc+=hx?11:2; goto done; }
    if(op>=0x70&&op<=0x73){ u32 a=i&0xfffff; if(L)a=c->pc+((s32)(a<<12)>>12)/(hx?1:4); c->r[0x1f6+(op&3)]=c->pc|c->C<<31|c->Z<<30; jump(c,a);goto noflags; }
    if(op>=0x74&&op<=0x77){ u32 a=i&0xfffff; if(L)a=c->pc+((s32)(a<<12)>>12)/(hx?1:4); c->r[0x1f6+(op&3)]=a&0xfffff; goto noflags; }
    die(c,pc,i,"opcode"); }
  if(zr)nZ=R==0; if(WC)c->C=nC; if(WZ)c->Z=nZ; if(wr)c->r[rf]=R;
noflags:
  if(ret){ doret(c,0); c->cyc+=2; }
done: return 1; }
#include <signal.h>
static volatile int quit_; static void onint(int x){quit_=1;}
int main(int ac,char**av){ signal(SIGINT,onint);
  for(int i=0;i<256;i++){u32 k=i;for(int j=0;j<8;j++)k=k&1?k>>1^0xEDB88320:k>>1;crct[i]=k;}
  FILE*f=fopen(av[1],"rb"); if(!f)return 1; fread(hub,1,0x80000,f); fclose(f); double secs=ac>2?atof(av[2]):10;
  if(getenv("DROPRX"))droprx=atoi(getenv("DROPRX")); if(getenv("DROPTX"))droptx=atoi(getenv("DROPTX")); if(getenv("CPP"))CPP=atoi(getenv("CPP")); if(getenv("SEED")){xo[0]=atoi(getenv("SEED"));for(int i=0;i<20;i++)rnd();}
  struct ifreq r; memset(&r,0,sizeof r); tapfd=open("/dev/net/tun",O_RDWR|O_NONBLOCK); r.ifr_flags=IFF_TAP|IFF_NO_PI; strcpy(r.ifr_name,"tapp2"); if(ioctl(tapfd,TUNSETIFF,&r)<0)perror("tap");
  md_n=-1; startcog(0,0,0,0,0); double hz=CPP*50e6; struct timespec t0,t1; clock_gettime(CLOCK_MONOTONIC,&t0); u32 dbg=0; long trace=getenv("TRACE")?atol(getenv("TRACE")):0; u64 n=0; double el=0;
  if(getenv("VERB"))fprintf(stderr,"run\n");
  for(;;){ cog*c=0; for(int k=0;k<8;k++)if(cogs[k].run&&(!c||cogs[k].cyc<c->cyc))c=&cogs[k]; if(!c){fprintf(stderr,"all cogs stopped\n");break;}
    now=c->cyc; curc=c->id; if(trace>0){trace--; u32 p=c->pc; fprintf(stderr,"%d %05x %08x x=%x pa=%x sk=%x C%dZ%d ptra=%x\n",c->id,p,p<0x200?c->r[p]:p<0x400?c->l[p-0x200]:rl(p),c->r[0x1e1],c->r[0x1f6],c->skip,c->C,c->Z,c->r[0x1f8]);}
    step(c); 
    if(!(++n&0x3fff)){ clock_gettime(CLOCK_MONOTONIC,&t1); el=(t1.tv_sec-t0.tv_sec)+(t1.tv_nsec-t0.tv_nsec)*1e-9; if(el>secs||quit_)break; double sim=now/hz; if(sim>el+0.002)usleep((sim-el)*1e6*0.8); if(rl(0x7EF00)!=dbg){dbg=rl(0x7EF00);fprintf(stderr,"[%.3f] dbg=%d (%x)\n",sim,dbg,dbg);} }
  }
  fprintf(stderr,"in=%d out=%d badsum=%d retrans=%d nosock=%d udpbytes=%d conn1=%d conn2=%d rxgood=%d rxbad=%d rxfull=%d\n",rl(0x7ef10),rl(0x7ef14),rl(0x7ef18),rl(0x7ef1c),rl(0x7ef20),rl(0x7ef24),rl(0x7ef28),rl(0x7ef2c),rl(0x7ef30),rl(0x7ef34),rl(0x7ef38));
  fprintf(stderr,"wall %.1fs simulated %.1fs instr %.0fM rx=%ld tx=%ld rxmissed=%ld rxoverrun=%ld txunderrun=%ld badfcs=%ld\n",el,now/hz,n/1e6,nrx,ntx,nmiss,nover,nunder,nbadfcs); return 0; }
