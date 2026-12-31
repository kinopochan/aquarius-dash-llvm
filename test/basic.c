#include "rt.h"
static u32 seed=1; static u32 rnd(void){seed=seed*1103515245u+12345u;return seed^(seed>>15);}
#define NI __attribute__((noinline))
NI u32 rotl(u32 x,u32 n){return (x<<(n&31))|(x>>(-n&31));}
NI u32 rotr(u32 x,u32 n){return (x>>(n&31))|(x<<(-n&31));}
NI u32 shl(u32 x,u32 n){return x<<(n&31);} NI u32 shr(u32 x,u32 n){return x>>(n&31);} NI s32 sar(s32 x,u32 n){return x>>(n&31);}
NI u64 shl64(u64 x,u32 n){return x<<(n&63);} NI u64 shr64(u64 x,u32 n){return x>>(n&63);} NI s64 sar64(s64 x,u32 n){return x>>(n&63);}
NI s32 sdiv(s32 a,s32 b){return a/b;} NI s32 smod(s32 a,s32 b){return a%b;} NI u32 udiv(u32 a,u32 b){return a/b;} NI u32 umod(u32 a,u32 b){return a%b;}
NI u32 both(u32 a,u32 b){return a/b*7+a%b;} NI s32 bothS(s32 a,s32 b){return a/b*7+a%b;}
NI u64 udiv64(u64 a,u64 b){return a/b;} NI s64 smod64(s64 a,s64 b){return a%b;}
NI u64 mul64(u64 a,u64 b){return a*b;} NI s64 smulw(s32 a,s32 b){return (s64)a*b;} NI u32 mulh(u32 a,u32 b){return ((u64)a*b)>>32;}
NI s32 mul16(s16 a,s16 b){return a*b;} NI u32 mulu16(u16 a,u16 b){return (u32)a*b;}
NI u64 add64(u64 a,u64 b){return a+b;} NI u64 sub64(u64 a,u64 b){return a-b;} NI u32 carry(u32 a,u32 b){return a+b<a;}
#define CR(n) u32 H##n(u32 x){return (x<<n|x>>(32-n))+(x<<n)*3+(x>>n)*5+(u32)((s32)x>>n)*7+(x>>(32-n)|x<<n)*9;}
NI CR(1) NI CR(2) NI CR(3) NI CR(4) NI CR(5) NI CR(6) NI CR(7) NI CR(8) NI CR(9) NI CR(10) NI CR(11) NI CR(12) NI CR(13) NI CR(14) NI CR(15) NI CR(16)
NI CR(17) NI CR(18) NI CR(19) NI CR(20) NI CR(21) NI CR(22) NI CR(23) NI CR(24) NI CR(25) NI CR(26) NI CR(27) NI CR(28) NI CR(29) NI CR(30) NI CR(31)
static u32 (*const Hs[])(u32)={H1,H2,H3,H4,H5,H6,H7,H8,H9,H10,H11,H12,H13,H14,H15,H16,H17,H18,H19,H20,H21,H22,H23,H24,H25,H26,H27,H28,H29,H30,H31};
NI u32 cmps(s32 a,s32 b){u32 r=0;r=r*2+(a<b);r=r*2+(a<=b);r=r*2+(a>b);r=r*2+(a>=b);r=r*2+(a==b);r=r*2+(a!=b);if((u32)a<(u32)b)r+=100;if((u32)a>=(u32)b)r^=0x55;
 r=r*2+(a<0);r=r*2+(a>=0);r=r*2+(a>0);r=r*2+(a<=0);r=r*2+(a==0);r=r*2+(a!=0);r=r*2+((a&b)==0);r+=a>b?a:b;r^=(u32)a<(u32)b?a:b;r+=-(a<b);r^=(a==b)-1;return r;}
NI u32 cmp64(s64 a,s64 b){u32 r=0;r=r*2+(a<b);r=r*2+(a<=b);r=r*2+(a>b);r=r*2+(a>=b);r=r*2+(a==b);r=r*2+((u64)a<(u64)b);r=r*2+((u64)a>=(u64)b);r+=(u32)(a>b?a:b);return r;}
NI u32 bits(u32 x){return __builtin_popcount(x)*3+(x?__builtin_clz(x)*100+__builtin_ctz(x)*10000:7)+__builtin_bswap32(x)+__builtin_bswap16(x);}
NI u32 narrow(u32 x){s8 a=x;u8 b=x>>3;s16 c=x>>5;u16 d=x>>7;return a*3+b*5+c*7+d*11+(u32)(a<c)+(b<d);}
static u8 mem[512];
NI u32 memory(u32 n){u32 s=0;for(u32 i=0;i<n;i++)mem[i]=i*7;for(u32 i=0;i<n;i++)s=s*31+mem[i];s16*h=(s16*)mem;for(u32 i=n/2;i--;)h[i]+=i;for(u32 i=0;i<n/2;i++)s=s*33+h[i];
 u32*w=(u32*)mem;for(u32 i=0;i<n/4;i++)s^=w[i]+i;u8*p=mem;u32 l=0;while(*p++!=200&&l<400)l++;return s+l;}
struct S{u8 a;s8 b;u16 c;s16 d;u32 e;s64 f;struct{u8 x[5];}g;};
NI u32 str(struct S*s,int i){s->a+=i;s->b-=i;s->c*=3;s->d^=i;s->e+=s->a;s->f-=s->d;s->g.x[i&3]++;return s->a+s->b+s->c+s->d+s->e+(u32)s->f+s->g.x[2];}
NI u32 sw(u32 x){switch(x){case 0:return 5;case 1:return 1000;case 2:return x*7;case 3:return seed;case 4:return 77777;case 5:return ~x;case 9:return 3;case 100:return 4;case 70000:return 1;}return 0;}
NI u32 bigframe(u32 n){volatile u8 b[600];volatile u32 w[90];volatile u16 h[40];for(u32 i=0;i<600;i++)b[i]=i*n;for(u32 i=0;i<90;i++)w[i]=b[i*3]+i;for(u32 i=0;i<40;i++)h[i]=w[i]*n;u32 s=0;for(u32 i=0;i<600;i++)s=s*3+b[i];for(u32 i=0;i<90;i++)s=s*5+w[i]+h[i%40];return s;}
NI u32 vla(u32 n){u32 a[n];for(u32 i=0;i<n;i++)a[i]=i*i;u32 s=0;for(u32 i=0;i<n;i++)s+=a[i]^n;return s+(n>3?vla(n-3):0);}
NI u32 aligned(u32 n){__attribute__((aligned(64))) volatile u8 b[64];b[n&63]=n;return ((u32)b&63)+b[n&63];}
NI u32 many(u32 a,u32 b,u32 c,u32 d,u32 e,u32 f,u64 g,u8 h,s16 i){return a+b*2+c*3+d*4+e*5+f*6+(u32)g*7+(u32)(g>>32)*8+h*9+i*10;}
NI u32 va(int n,...){__builtin_va_list ap;__builtin_va_start(ap,n);u32 s=0;while(n--){s=s*7+__builtin_va_arg(ap,u32);if(n&1)s+=(u32)__builtin_va_arg(ap,u64);}__builtin_va_end(ap);return s;}
void test(void){
 u32 s=0;static const u32 sp[]={0,1,2,0x7fffffff,0x80000000,0xffffffff,0x8000,0xffff,0x10000,255,128,0xffffff80};
#define V(k) ((k)%3?rnd():sp[rnd()%12])
#define T(n,e) s=0;seed=n##_id;for(int i=0;i<3000;i++){u32 a=V(i),b=V(i/3);(void)b;s=s*31+(u32)(e);}rt_kv(#n,s);
 enum{rot_id=1,shf_id,shf64_id,div_id,div64_id,mul_id,add_id,cmp_id,cmp64_id,bits_id,nar_id,sw_id,many_id,va_id,H_id};
 u64 A;
 T(rot,rotl(a,b)*3+rotr(a,b)) T(shf,shl(a,b)*3+shr(a,b)*5+sar(a,b))
 T(shf64,(A=(u64)a<<32|b,shl64(A,a)>>7)+shr64(A,b)*5+sar64(A,a)+(u32)(shl64(A,b)>>32)+(u32)(sar64(A,b)>>32))
 T(div,(b=b?b:1,b==~0u?0:sdiv(a,b)*3+smod(a,b)*5+bothS(a,b))+udiv(a,b)*7+umod(a,b)*11+both(a,b)*13)
 T(div64,(u32)udiv64((u64)a<<32|b,(b>>(a&31))|1)+(u32)smod64((s64)a*(s32)b,(a>>3)|1))
 T(mul,(u32)(mul64((u64)a<<32|b,b)>>13)+(u32)(smulw(a,b)>>9)+mulh(a,b)*3+mul16(a,b)*5+mulu16(a,b)*7)
 T(add,(u32)(add64((u64)a<<32|b,(u64)b<<32|a)>>16)+(u32)(sub64((u64)a<<32|b,(u64)b<<32|a)>>16)+carry(a,b))
 T(cmp,cmps(a,b)+cmps(a,a)) T(cmp64,cmp64((u64)a<<32|b,(u64)b<<32|a)+cmp64((u64)a<<32|b,(u64)a<<32|a))
 T(bits,bits(a)) T(nar,narrow(a)) T(sw,sw(a%12)+sw(b)) T(many,many(a,b,a^b,a+b,a-b,~a,(u64)a*b,a,b)) T(va,va(5,a,b,a,(u64)a*b,b,a^b,(u64)b<<9))
 T(H,Hs[i%31](a))
 for(u32 n=4;n<=400;n+=36)s=s*31+memory(n);rt_kv("mem",s);
 struct S x={1,2,3,4,5,6,{{1,2,3,4,5}}};s=0;for(int i=0;i<500;i++)s=s*31+str(&x,i);rt_kv("str",s);
 s=0;for(int i=1;i<20;i++)s=s*31+bigframe(i)+vla(i)+aligned(i);rt_kv("frame",s);
}
