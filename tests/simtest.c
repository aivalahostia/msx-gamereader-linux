/* Simulated cartridges: checks mapper/size detection and ROM reconstruction without hardware. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "autodetect.h"

enum { S_PLAIN, S_KONAMI_WIDE, S_KONAMI_EXACT, S_SCC, S_A8, S_A8F8, S_A16, S_A16F8 };
typedef struct { int kind; unsigned char *rom; size_t size; int b[4]; int plainPage; int noise; int glitch; } Cart;
static unsigned rng=12345;
static unsigned nextr(void){rng=rng*1103515245u+12345u;return rng>>16;}

static unsigned char rd(Cart *c,unsigned a){
	if(a<0x4000||a>0xBFFF) return 0xFF;
	int w=(a-0x4000)>>13; unsigned o=a&0x1FFF;
	if(c->noise&(1<<w)) return (unsigned char)nextr();
	switch(c->kind){
	case S_PLAIN:
		if(c->plainPage==3) return c->rom[a-0x4000];
		if(c->plainPage==1) return a<0x8000?c->rom[a-0x4000]:0xFF;
		if(c->plainPage==2) return a>=0x8000?c->rom[a-0x8000]:0xFF;
		if(c->plainPage==4) return c->rom[(a-0x4000)&0x3FFF];
		return c->rom[a&0x1FFF];
	case S_KONAMI_WIDE: case S_KONAMI_EXACT: case S_SCC: case S_A8: case S_A8F8: {
		size_t nb=c->size/8192; return c->rom[((size_t)c->b[w]%nb)*8192+o]; }
	case S_A16: case S_A16F8: { size_t nb=c->size/16384; int h=(a>=0x8000); return c->rom[((size_t)c->b[h]%nb)*16384+(a&0x3FFF)]; }
	}
	return 0xFF;
}
static int cread(void *ctx,unsigned char *buf,uint16_t a,uint16_t l){Cart*c=ctx;for(unsigned i=0;i<l;i++)buf[i]=rd(c,(unsigned)a+i);return 0;}
static int cwrite(void *ctx,uint8_t v,uint16_t a){Cart*c=ctx; unsigned m=a&0xF800;
	if(c->glitch && (nextr()%100)<(unsigned)c->glitch) return 0; /* lost register write */
	switch(c->kind){
	case S_KONAMI_WIDE: if(a>=0x6000&&a<=0x7FFF)c->b[1]=v; else if(a>=0x8000&&a<=0x9FFF)c->b[2]=v; else if(a>=0xA000&&a<=0xBFFF)c->b[3]=v; break;
	case S_KONAMI_EXACT: if(a==0x6000)c->b[1]=v; else if(a==0x8000)c->b[2]=v; else if(a==0xA000)c->b[3]=v; break;
	case S_SCC: if(m==0x5000)c->b[0]=v; else if(m==0x7000)c->b[1]=v; else if(m==0x9000)c->b[2]=v; else if(m==0xB000)c->b[3]=v; break;
	case S_A8: if(m==0x6000)c->b[0]=v; else if(m==0x6800)c->b[1]=v; else if(m==0x7000)c->b[2]=v; else if(m==0x7800)c->b[3]=v; break;
	case S_A8F8: if(a==0x67F8)c->b[0]=v; else if(a==0x6FF8)c->b[1]=v; else if(a==0x77F8)c->b[2]=v; else if(a==0x7FF8)c->b[3]=v; break;
	case S_A16: if(m==0x6000)c->b[0]=v; else if(m==0x7000)c->b[1]=v; break;
	case S_A16F8: if(a==0x67F8)c->b[0]=v; else if(a==0x77F8)c->b[1]=v; break;
	}
	return 0; }

static int fails=0;
static void test(const char*name,int kind,size_t sizeKB,int plainPage,int expectMapper,size_t expectSize,int offsetIntoRom){
	Cart c; memset(&c,0,sizeof c); c.kind=kind; c.size=sizeKB*1024; c.plainPage=plainPage;
	c.rom=malloc(c.size); for(size_t i=0;i<c.size;i++)c.rom[i]=nextr();
	c.rom[0]='A'; c.rom[1]='B';
	MsxCartIo io={&c,cread,cwrite}; size_t sz=0; int mu=-9;
	unsigned char *out=msxAutoRead(&io,MSX_MAPPER_AUTO,0,&sz,&mu,NULL,0);
	int ok = out && mu==expectMapper && sz==expectSize;
	if(ok && kind!=S_PLAIN) ok = !memcmp(out,c.rom,sz);
	if(ok && kind==S_PLAIN) ok = !memcmp(out,c.rom+offsetIntoRom,sz);
	printf("%-38s -> %-32s %4luKB  %s\n",name,msxMapperName(mu),(unsigned long)(sz/1024),ok?"OK":"FAIL");
	if(!ok) fails++;
	free(out); free(c.rom);
}
static void testNoise(const char*name,int noiseMask,int expectFail,size_t expectSize){
	Cart c; memset(&c,0,sizeof c); c.kind=S_PLAIN; c.size=16*1024; c.plainPage=1; c.noise=noiseMask;
	c.rom=malloc(c.size); for(size_t i=0;i<c.size;i++)c.rom[i]=nextr(); c.rom[0]='A'; c.rom[1]='B';
	MsxCartIo io={&c,cread,cwrite}; size_t sz=0; int mu=-9;
	unsigned char *out=msxAutoRead(&io,MSX_MAPPER_AUTO,0,&sz,&mu,NULL,0);
	int ok = expectFail ? (out==NULL) : (out && mu==MSX_MAPPER_PLAIN && sz==expectSize && !memcmp(out,c.rom,sz));
	printf("%-38s -> %-32s       %s\n",name,out?"image returned":"rejected",ok?"OK":"FAIL");
	if(!ok) fails++;
	free(out); free(c.rom);
}

/* tail of 0xFF padding, lost register writes, forced mapper, -k; expectSizeKB<0 means detection must fail */
static void testEx(const char*name,int kind,size_t sizeKB,size_t ffTailKB,int glitch,int forceMapper,int keep,int expectMapper,long expectSizeKB){
	Cart c; memset(&c,0,sizeof c); c.kind=kind; c.size=sizeKB*1024; c.glitch=glitch;
	c.rom=malloc(c.size); for(size_t i=0;i<c.size;i++)c.rom[i]=nextr(); c.rom[0]='A'; c.rom[1]='B';
	if(ffTailKB) memset(c.rom+c.size-ffTailKB*1024,0xFF,ffTailKB*1024);
	MsxCartIo io={&c,cread,cwrite}; size_t sz=0; int mu=-9;
	msxAutoSetOptions(0,keep);
	unsigned char *out=msxAutoRead(&io,forceMapper,0,&sz,&mu,NULL,0);
	msxAutoSetOptions(0,0);
	int ok = expectSizeKB<0 ? (out==NULL) : (out && mu==expectMapper && sz==(size_t)expectSizeKB*1024 && !memcmp(out,c.rom,sz));
	printf("%-52s -> %-24s %5luKB  %s\n",name,out?msxMapperName(mu):"(failed)",(unsigned long)(sz/1024),ok?"OK":"FAIL");
	if(!ok) fails++;
	free(out); free(c.rom);
}
static void testRef(void){
	Cart c; memset(&c,0,sizeof c); c.kind=S_KONAMI_EXACT; c.size=64*1024;
	c.rom=malloc(c.size); for(size_t i=0;i<c.size;i++)c.rom[i]=nextr(); c.rom[0]='A'; c.rom[1]='B';
	unsigned char *ref=malloc(c.size); memcpy(ref,c.rom,c.size); ref[3*8192+5]^=0xFF;
	msxAutoSetReference(ref,c.size);
	FILE *f=tmpfile(); MsxCartIo io={&c,cread,cwrite}; size_t sz=0; int mu=0;
	unsigned char *out=msxAutoRead(&io,MSX_MAPPER_KONAMI,64,&sz,&mu,f,1);
	char buf[8192]; rewind(f); size_t n=fread(buf,1,sizeof buf-1,f); buf[n]=0;
	int ok = out && strstr(buf,"bank 3 differs") && strstr(buf,"7 of 8 banks identical");
	printf("%-38s -> %s\n","Reference compare (1 bad bank)",ok?"OK":"FAIL"); if(!ok){fails++; puts(buf);}
	msxAutoSetReference(NULL,0); fclose(f); free(out); free(ref); free(c.rom);
}
/* offline guess from code: synthesize a ROM with LD (nnnn),A writes to the given addresses */
static void testGuess(const char*name,const unsigned short*addrs,int n,int expect){
	unsigned char rom[65536]; memset(rom,0,sizeof rom);
	for(int i=0;i<n;i++){ rom[16+i*4]=0x32; rom[17+i*4]=addrs[i]&255; rom[18+i*4]=addrs[i]>>8; }
	int hits[MSX_MAPPER_COUNT]; int g=msxGuessMapperFromImage(rom,sizeof rom,hits);
	int ok=(g==expect);
	printf("%-38s -> %-32s       %s\n",name,msxMapperName(g),ok?"OK":"FAIL"); if(!ok) fails++;
}
static void testCodeCheck(void){
	/* a Konami-style code image read as ASCII8 must produce a warning; as Konami it must not */
	unsigned char rom[65536]; memset(rom,0,sizeof rom);
	unsigned short a[]={0x6000,0x6000,0x8000,0x8000,0xA000};
	for(int i=0;i<5;i++){ rom[16+i*4]=0x32; rom[17+i*4]=a[i]&255; rom[18+i*4]=a[i]>>8; }
	char buf[2048]; FILE *f=tmpfile(); msxCodeCheck(rom,sizeof rom,MSX_MAPPER_ASCII8,f); rewind(f); size_t n=fread(buf,1,sizeof buf-1,f); buf[n]=0; fclose(f);
	int w1=strstr(buf,"Warning")!=NULL;
	f=tmpfile(); msxCodeCheck(rom,sizeof rom,MSX_MAPPER_KONAMI,f); rewind(f); n=fread(buf,1,sizeof buf-1,f); buf[n]=0; fclose(f);
	int w2=strstr(buf,"Warning")!=NULL;
	f=tmpfile(); msxCodeCheck(rom,sizeof rom,MSX_MAPPER_PLAIN,f); rewind(f); n=fread(buf,1,sizeof buf-1,f); buf[n]=0; fclose(f);
	int w3=strstr(buf,"MegaROM")!=NULL;
	int ok=w1&&!w2&&w3;
	printf("%-38s -> %s\n","Code check warnings",ok?"OK":"FAIL"); if(!ok) fails++;
}

int main(){
	test("Konami (wide decode) 128KB",S_KONAMI_WIDE,128,0,MSX_MAPPER_KONAMI,128*1024,0);
	test("Konami (exact 6000/8000/A000) 128KB",S_KONAMI_EXACT,128,0,MSX_MAPPER_KONAMI,128*1024,0);
	test("Konami (exact) 256KB",S_KONAMI_EXACT,256,0,MSX_MAPPER_KONAMI,256*1024,0);
	test("Konami (exact) 32KB (4 banks)",S_KONAMI_EXACT,32,0,MSX_MAPPER_KONAMI,32*1024,0);
	test("Konami SCC 128KB",S_SCC,128,0,MSX_MAPPER_SCC,128*1024,0);
	test("Konami SCC 512KB",S_SCC,512,0,MSX_MAPPER_SCC,512*1024,0);
	test("ASCII8 64KB",S_A8,64,0,MSX_MAPPER_ASCII8,64*1024,0);
	test("ASCII8 1024KB",S_A8,1024,0,MSX_MAPPER_ASCII8,1024*1024,0);
	test("ASCII8F8 (Taito) 256KB",S_A8F8,256,0,MSX_MAPPER_ASCII8F8,256*1024,0);
	test("ASCII8F8 (Taito) 128KB",S_A8F8,128,0,MSX_MAPPER_ASCII8F8,128*1024,0);
	test("ASCII16 32KB",S_A16,32,0,MSX_MAPPER_ASCII16,32*1024,0);
	test("ASCII16 512KB",S_A16,512,0,MSX_MAPPER_ASCII16,512*1024,0);
	test("ASCII16F8 (Taito) 128KB",S_A16F8,128,0,MSX_MAPPER_ASCII16F8,128*1024,0);
	test("Plain 32KB",S_PLAIN,32,3,MSX_MAPPER_PLAIN,32*1024,0);
	test("Plain 16KB page1 (page2 empty)",S_PLAIN,16,1,MSX_MAPPER_PLAIN,16*1024,0);
	test("Plain 16KB mirrored",S_PLAIN,16,4,MSX_MAPPER_PLAIN,16*1024,0);
	test("Plain 16KB page2 only",S_PLAIN,16,2,MSX_MAPPER_PLAIN,16*1024,0);
	test("Plain 8KB mirrored",S_PLAIN,8,5,MSX_MAPPER_PLAIN,8*1024,0);
	testRef();
	/* the real case: 256 KB chip, 128 KB of data, upper half erased (FF) */
	testEx("Konami chip 256KB, upper 128KB empty -> trim",S_KONAMI_WIDE,256,128,0,MSX_MAPPER_AUTO,0,MSX_MAPPER_KONAMI,128);
	testEx("same with -k (keep padding)",S_KONAMI_WIDE,256,128,0,MSX_MAPPER_AUTO,1,MSX_MAPPER_KONAMI,256);
	testEx("ASCII8 128KB, last 24KB empty -> 128KB (pow2)",S_A8,128,24,0,MSX_MAPPER_AUTO,0,MSX_MAPPER_ASCII8,128);
	testEx("ASCII8 1024KB (testable mirror limit)",S_A8,1024,0,0,MSX_MAPPER_AUTO,0,MSX_MAPPER_ASCII8,1024);
	testEx("ASCII8 2048KB: no mirror to measure -> fail",S_A8,2048,0,0,MSX_MAPPER_AUTO,0,MSX_MAPPER_ASCII8,-1);
	testEx("ASCII8 128KB, 6% lost register writes",S_A8,128,0,6,MSX_MAPPER_ASCII8,0,MSX_MAPPER_ASCII8,128);
	testEx("Konami 256KB, 6% lost register writes",S_KONAMI_EXACT,256,0,6,MSX_MAPPER_KONAMI,0,MSX_MAPPER_KONAMI,256);
	testNoise("Plain 16KB, page 2 noisy",0xC,0,16*1024);
	testNoise("Unstable reads (all windows noisy)",0xF,1,0);
	{ unsigned short a[]={0x6000,0x8000,0xA000,0x8000}; testGuess("Code guess: Konami",a,4,MSX_MAPPER_KONAMI); }
	{ unsigned short a[]={0x5000,0x7000,0x9000,0xB000}; testGuess("Code guess: Konami SCC",a,4,MSX_MAPPER_SCC); }
	{ unsigned short a[]={0x6000,0x6800,0x7000,0x7800}; testGuess("Code guess: ASCII8",a,4,MSX_MAPPER_ASCII8); }
	{ unsigned short a[]={0x6000,0x7000}; testGuess("Code guess: ASCII16 (6000/7000 only)",a,2,MSX_MAPPER_ASCII16); }
	{ unsigned short a[]={0x67F8,0x6FF8,0x77F8,0x7FF8}; testGuess("Code guess: ASCII8F8",a,4,MSX_MAPPER_ASCII8F8); }
	{ unsigned short a[]={0x67F8,0x77F8}; testGuess("Code guess: ASCII16F8",a,2,MSX_MAPPER_ASCII16F8); }
	testCodeCheck();
	printf("%s\n",fails?"SOME TESTS FAILED":"ALL TESTS PASSED"); return fails!=0; }
