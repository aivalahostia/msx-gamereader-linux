/* Automatic mapper / size detection for MSX cartridges. See include/autodetect.h */
#include <stdlib.h>
#include <string.h>
#include "autodetect.h"

#define WIN 8192
#define NREG 14

static int gFast=0;          /* 1: single read per bank (no verification) */
static int gKeepPadding=0;   /* 1: do not trim empty (0xFF) banks at the end */
static int gRetries=0;       /* banks that needed re-reading */
void msxAutoSetOptions(int fast,int keepPadding)
{
	gFast=fast;
	gKeepPadding=keepPadding;
}

static const unsigned char *gRef=NULL;
static size_t gRefSize=0;
void msxAutoSetReference(const unsigned char *ref,size_t size)
{
	gRef=ref;
	gRefSize=size;
}

/* ------------------------------------------------------------------------------------------ */
/* Mapper definitions (switch addresses per 8 KB window 4000/6000/8000/A000; 0 = no register)   */
/* For 16 KB mappers: reg[0] drives 4000-7FFF and reg[2] drives 8000-BFFF.                       */
/* ------------------------------------------------------------------------------------------ */
typedef struct { uint16_t reg[4]; uint16_t bankSize; int maxBanks; } MapperDef;
static const MapperDef kDef[MSX_MAPPER_COUNT]={
	/* plain     */ {{0,0,0,0},0,0},
	/* konami    */ {{0,0x6000,0x8000,0xA000},0x2000,128},
	/* scc       */ {{0x5000,0x7000,0x9000,0xB000},0x2000,128},
	/* ascii8    */ {{0x6000,0x6800,0x7000,0x7800},0x2000,128},
	/* ascii16   */ {{0x6000,0,0x7000,0},0x4000,64},
	/* ascii8f8  */ {{0x67F8,0x6FF8,0x77F8,0x7FF8},0x2000,128},
	/* ascii16f8 */ {{0x67F8,0,0x77F8,0},0x4000,64}
};

const char *msxMapperName(int m)
{
	switch(m)
	{
		case MSX_MAPPER_PLAIN: return "plain (no mapper)";
		case MSX_MAPPER_KONAMI: return "Konami (8KB banks)";
		case MSX_MAPPER_SCC: return "Konami SCC (8KB banks)";
		case MSX_MAPPER_ASCII8: return "ASCII8 (8KB banks)";
		case MSX_MAPPER_ASCII16: return "ASCII16 (16KB banks)";
		case MSX_MAPPER_ASCII8F8: return "ASCII8F8 (Taito, 8KB banks)";
		case MSX_MAPPER_ASCII16F8: return "ASCII16F8 (Taito, 16KB banks)";
		default: return "unknown";
	}
}

int msxMapperFromName(const char *n)
{
	if(!strcmp(n,"auto")) return MSX_MAPPER_AUTO;
	if(!strcmp(n,"plain")) return MSX_MAPPER_PLAIN;
	if(!strcmp(n,"konami")) return MSX_MAPPER_KONAMI;
	if(!strcmp(n,"scc")) return MSX_MAPPER_SCC;
	if(!strcmp(n,"ascii8")) return MSX_MAPPER_ASCII8;
	if(!strcmp(n,"ascii16")) return MSX_MAPPER_ASCII16;
	if(!strcmp(n,"ascii8f8")) return MSX_MAPPER_ASCII8F8;
	if(!strcmp(n,"ascii16f8")) return MSX_MAPPER_ASCII16F8;
	return -2;
}

/* ------------------------------------------------------------------------------------------ */
/* Hardware probing                                                                              */
/* ------------------------------------------------------------------------------------------ */
/* registers written during the probe (bit0=4000h, bit1=6000h, bit2=8000h, bit3=A000h windows) */
static const uint16_t kRegs[NREG]={0x4000,0x5000,0x6000,0x6800,0x7000,0x7800,0x8000,0x9000,0xA000,0xB000,
                                   0x67F8,0x6FF8,0x77F8,0x7FF8};

static int readWindow32k(MsxCartIo *io,unsigned char *buf)
{
	int w;
	for(w=0;w<4;w++)
	{
		if(io->read(io->ctx,buf+w*WIN,(uint16_t)(0x4000+w*WIN),WIN)!=0) return -1;
	}
	return 0;
}

static void resetRegs(MsxCartIo *io)
{
	int i;
	for(i=0;i<NREG;i++)
	{
		io->write(io->ctx,0,kRegs[i]);
	}
}

/*
 * Writes bank numbers 1 and 2 to each candidate register and records which 8 KB windows change.
 * Windows that already differ between two identical baseline reads (bus noise, open bus) are
 * reported in *noisy and ignored.
 */
static int probeMasks(MsxCartIo *io,uint8_t masks[NREG],uint8_t *noisy)
{
	static unsigned char base[0x8000];
	static unsigned char base2[0x8000];
	static unsigned char cur[0x8000];
	int i,v,w;
	resetRegs(io);
	if(readWindow32k(io,base)!=0) return -1;
	if(readWindow32k(io,base2)!=0) return -1;
	*noisy=0;
	for(w=0;w<4;w++)
	{
		if(memcmp(base+w*WIN,base2+w*WIN,WIN)!=0) *noisy|=(uint8_t)(1<<w);
	}
	for(i=0;i<NREG;i++)
	{
		masks[i]=0;
		for(v=1;v<=2;v++)
		{
			if(io->write(io->ctx,(uint8_t)v,kRegs[i])!=0) return -1;
			if(readWindow32k(io,cur)!=0) return -1;
			for(w=0;w<4;w++)
			{
				if(!(*noisy&(1<<w)) && memcmp(base+w*WIN,cur+w*WIN,WIN)!=0)
				{
					masks[i]|=(uint8_t)(1<<w);
				}
			}
		}
		io->write(io->ctx,0,kRegs[i]);
	}
	return 0;
}

static uint8_t maskOf(const uint8_t masks[NREG],uint16_t reg)
{
	int i;
	for(i=0;i<NREG;i++)
	{
		if(kRegs[i]==reg) return masks[i];
	}
	return 0;
}

/* observed mask equals the expected one, ignoring windows too noisy to judge */
static int eq(const uint8_t masks[NREG],uint16_t reg,uint8_t expected,uint8_t noisy)
{
	return (maskOf(masks,reg)&(uint8_t)~noisy)==(expected&(uint8_t)~noisy);
}

/* Identifies the mapper from which registers moved which windows. Returns -1 if nothing fits. */
static int classify(const uint8_t masks[NREG],uint8_t noisy)
{
	int i;
	uint8_t any=0;
	for(i=0;i<NREG;i++) any|=masks[i];
	if(!any) return MSX_MAPPER_PLAIN;
	if(eq(masks,0x5000,1,noisy)&&eq(masks,0x7000,2,noisy)&&eq(masks,0x9000,4,noisy)&&eq(masks,0xB000,8,noisy))
		return MSX_MAPPER_SCC;
	if(eq(masks,0x6000,1,noisy)&&eq(masks,0x6800,2,noisy)&&eq(masks,0x7000,4,noisy)&&eq(masks,0x7800,8,noisy))
		return MSX_MAPPER_ASCII8;
	if(eq(masks,0x67F8,1,noisy)&&eq(masks,0x6FF8,2,noisy)&&eq(masks,0x77F8,4,noisy)&&eq(masks,0x7FF8,8,noisy))
		return MSX_MAPPER_ASCII8F8;
	if(eq(masks,0x6000,2,noisy)&&eq(masks,0x8000,4,noisy)&&eq(masks,0xA000,8,noisy)&&eq(masks,0x5000,0,noisy))
		return MSX_MAPPER_KONAMI;
	if(eq(masks,0x6000,3,noisy)&&eq(masks,0x7000,12,noisy))
		return MSX_MAPPER_ASCII16;
	if(eq(masks,0x67F8,3,noisy)&&eq(masks,0x77F8,12,noisy))
		return MSX_MAPPER_ASCII16F8;
	return -1;
}

/* ------------------------------------------------------------------------------------------ */
/* Bank reading                                                                                  */
/* ------------------------------------------------------------------------------------------ */
typedef struct { uint16_t reg; uint16_t window; uint16_t bankSize; int maxBanks; } Access;

/* Picks the register/window used to walk through the banks, preferring a window that read cleanly. */
static void makeAccess(int mapper,uint8_t noisy,Access *a)
{
	const MapperDef *d=&kDef[mapper];
	int w;
	a->bankSize=d->bankSize;
	a->maxBanks=d->maxBanks;
	a->reg=0;
	a->window=0;
	if(d->bankSize==0x4000)
	{
		/* 16 KB pages: window 8000-BFFF (windows 2,3) first, then 4000-7FFF (windows 0,1) */
		if(d->reg[2] && !(noisy&0x0C)) { a->reg=d->reg[2]; a->window=0x8000; return; }
		if(d->reg[0] && !(noisy&0x03)) { a->reg=d->reg[0]; a->window=0x4000; return; }
		a->reg=d->reg[2]?d->reg[2]:d->reg[0];
		a->window=d->reg[2]?0x8000:0x4000;
		return;
	}
	for(w=3;w>=0;w--)
	{
		if(d->reg[w] && !(noisy&(1<<w)))
		{
			a->reg=d->reg[w];
			a->window=(uint16_t)(0x4000+w*WIN);
			return;
		}
	}
	for(w=3;w>=0;w--)
	{
		if(d->reg[w])
		{
			a->reg=d->reg[w];
			a->window=(uint16_t)(0x4000+w*WIN);
			return;
		}
	}
}

static int readBank(MsxCartIo *io,const Access *a,int bank,unsigned char *buf)
{
	if(io->write(io->ctx,(uint8_t)bank,a->reg)!=0) return -1;
	return io->read(io->ctx,buf,a->window,a->bankSize);
}

/*
 * Verified read: the bank is read twice, the second time after selecting a different bank first, and
 * both reads must match. This catches the occasional lost bank-register write or shifted read that the
 * reader produces (the previous bank's data would be returned). Returns 0 on success, -1 on I/O error,
 * -2 if the bank never read the same way twice.
 */
static int readBankV(MsxCartIo *io,const Access *a,int bank,unsigned char *buf)
{
	static unsigned char tmp[0x4000];
	int attempt;
	if(gFast) return readBank(io,a,bank,buf);
	for(attempt=0;attempt<8;attempt++)
	{
		if(readBank(io,a,bank,buf)!=0) return -1;
		if(io->write(io->ctx,(uint8_t)(bank^1),a->reg)!=0) return -1;
		if(readBank(io,a,bank,tmp)!=0) return -1;
		if(memcmp(buf,tmp,a->bankSize)==0)
		{
			if(attempt>0) gRetries++;
			return 0;
		}
	}
	return -2;
}

/* Number of banks = smallest power of two p where banks p,p+1,p+2 repeat banks 0,1,2 (address mirroring). */
static int countBanks(MsxCartIo *io,const Access *a,FILE *log)
{
	unsigned char *ref[3];
	unsigned char *t;
	int p,k,ok,result=-1;
	for(k=0;k<3;k++) ref[k]=(unsigned char *)malloc(a->bankSize);
	t=(unsigned char *)malloc(a->bankSize);
	if(!ref[0]||!ref[1]||!ref[2]||!t) goto done;
	for(k=0;k<3;k++)
	{
		if(readBankV(io,a,k,ref[k])!=0) goto done;
	}
	for(p=2;p<=a->maxBanks;p<<=1)
	{
		ok=1;
		for(k=0;k<3 && ok;k++)
		{
			if(readBankV(io,a,p+k,t)!=0) goto done;
			if(memcmp(t,ref[k%p],a->bankSize)!=0) ok=0;
		}
		if(ok)
		{
			result=p;
			break;
		}
	}
	if(result<0 && log) fprintf(log,"No address mirroring found up to %d banks (%lu KB).\n",a->maxBanks,(unsigned long)((size_t)a->maxBanks*a->bankSize/1024));
done:
	for(k=0;k<3;k++) free(ref[k]);
	free(t);
	return result;
}

static int isUniform(const unsigned char *d,size_t n)
{
	size_t i;
	for(i=1;i<n;i++) if(d[i]!=d[0]) return 0;
	return 1;
}

/* No bank switching: decide between 8 KB (mirrored), 16 KB (page 1 or page 2) and 32 KB. */
static unsigned char *readPlain(MsxCartIo *io,int forceSizeKB,size_t *size,FILE *log)
{
	static unsigned char p[0x8000];
	static unsigned char q[0x8000];
	size_t off=0,len=0x8000;
	int ab1,ab2,noisy1,noisy2;
	unsigned char *out;
	if(readWindow32k(io,p)!=0) return NULL;
	if(readWindow32k(io,q)!=0) return NULL;
	noisy1=memcmp(p,q,0x4000)!=0;
	noisy2=memcmp(p+0x4000,q+0x4000,0x4000)!=0;
	ab1=(p[0]=='A' && p[1]=='B');
	ab2=(p[0x4000]=='A' && p[0x4001]=='B');
	if(noisy2 && !noisy1)
	{
		len=0x4000;
	}
	else if(noisy1 && !noisy2)
	{
		off=0x4000;
		len=0x4000;
	}
	else if(!memcmp(p,p+0x4000,0x4000))
	{
		len=!memcmp(p,p+0x2000,0x2000)?0x2000:0x4000;
	}
	else if(ab2 && !ab1)
	{
		off=0x4000;
		len=0x4000;
	}
	else if(ab1 && isUniform(p+0x4000,0x4000))
	{
		len=0x4000;
	}
	if(log) fprintf(log,"Plain ROM: header 'AB' at 4000h:%s, at 8000h:%s%s%s\n",ab1?"yes":"no",ab2?"yes":"no",
		noisy1?" [page 1 unstable]":"",noisy2?" [page 2 unstable]":"");
	if(forceSizeKB>0 && (size_t)forceSizeKB*1024<=0x8000)
	{
		len=(size_t)forceSizeKB*1024;
	}
	out=(unsigned char *)malloc(len);
	if(!out) return NULL;
	memcpy(out,p+off,len);
	*size=len;
	return out;
}

unsigned char *msxAutoRead(MsxCartIo *io,int forceMapper,int forceSizeKB,size_t *size,int *mapperOut,FILE *log,int verbose)
{
	int mapper=forceMapper;
	uint8_t noisy=0;
	int banks=0;
	int b;
	int refOk=0;
	size_t bs;
	gRetries=0;
	Access acc;
	unsigned char *rom;
	*size=0;
	if(mapper==MSX_MAPPER_AUTO)
	{
		uint8_t masks[NREG];
		int i;
		int nNoisy=0;
		if(log) fprintf(log,"Probing bank registers...\n");
		if(probeMasks(io,masks,&noisy)!=0)
		{
			if(log) fprintf(log,"Read/write error while probing the cartridge.\n");
			return NULL;
		}
		if(log)
		{
			fprintf(log,"Windows changed per register (4000/6000/8000/A000):");
			for(i=0;i<NREG;i++)
			{
				fprintf(log," %04X:%c%c%c%c",kRegs[i],(masks[i]&1)?'4':'.',(masks[i]&2)?'6':'.',(masks[i]&4)?'8':'.',(masks[i]&8)?'A':'.');
			}
			fprintf(log,"\n");
		}
		for(i=0;i<4;i++) if(noisy&(1<<i)) nNoisy++;
		if(log && noisy) fprintf(log,"Warning: %d window(s) read differently on two identical reads (unstable bus data).\n",nNoisy);
		if(nNoisy>=3)
		{
			if(log) fprintf(log,"Reads are not repeatable: the reader returns different data for the same address.\n"
				"Unplug and replug the reader (it may hold stale data), reseat the cartridge and retry, or use -m/-s.\n");
			resetRegs(io);
			return NULL;
		}
		mapper=classify(masks,noisy);
		if(mapper<0)
		{
			if(log) fprintf(log,"Mapper not recognised. Use -m konami|scc|ascii8|ascii16|ascii8f8|ascii16f8|plain and -s <KB>.\n");
			resetRegs(io);
			return NULL;
		}
	}
	if(mapperOut) *mapperOut=mapper;
	if(log) fprintf(log,"Mapper: %s\n",msxMapperName(mapper));
	if(mapper==MSX_MAPPER_PLAIN)
	{
		rom=readPlain(io,forceSizeKB,size,log);
		return rom;
	}
	makeAccess(mapper,noisy,&acc);
	bs=acc.bankSize;
	if(log) fprintf(log,"Bank register %04X, window %04X\n",acc.reg,acc.window);
	if(forceSizeKB>0)
	{
		banks=(int)(((size_t)forceSizeKB*1024)/bs);
	}
	else
	{
		banks=countBanks(io,&acc,log);
	}
	if(banks<1)
	{
		if(log) fprintf(log,"Could not determine the ROM size. Use -s <KB> to set it.\n");
		resetRegs(io);
		return NULL;
	}
	if(log) fprintf(log,"Size: %d banks x %lu KB = %lu KB\n",banks,(unsigned long)(bs/1024),(unsigned long)(banks*bs/1024));
	rom=(unsigned char *)malloc((size_t)banks*bs);
	if(!rom)
	{
		resetRegs(io);
		return NULL;
	}
	for(b=0;b<banks;b++)
	{
		int refState=0;
		long refMatch=-1;
		int rr=readBankV(io,&acc,b,rom+(size_t)b*bs);
		if(rr!=0)
		{
			if(log) fprintf(log,"\n%s in bank %d.\n",rr==-2?"The bank never read the same way twice (unstable)":"Read error",b);
			free(rom);
			resetRegs(io);
			return NULL;
		}
		if(gRef && (size_t)(b+1)*bs<=gRefSize)
		{
			const unsigned char *d=rom+(size_t)b*bs;
			if(memcmp(d,gRef+(size_t)b*bs,bs)==0)
			{
				refState=1;
				refOk++;
			}
			else
			{
				size_t k;
				long match=-1;
				for(k=0;(k+1)*bs<=gRefSize;k++)
				{
					if(memcmp(d,gRef+k*bs,bs)==0)
					{
						match=(long)k;
						break;
					}
				}
				refState=2;
				refMatch=match;
			}
		}
		if(log)
		{
			const unsigned char *d=rom+(size_t)b*bs;
			fprintf(log,"%sReading bank %3d/%d @ ROM offset 0x%06lX | data: %02X %02X %02X %02X %02X %02X %02X %02X%s%s",
				verbose?"":"\r",b+1,banks,(unsigned long)((size_t)b*bs),d[0],d[1],d[2],d[3],d[4],d[5],d[6],d[7],
				refState==1?" [= ref]   ":(refState==2?" [DIFFERS] ":"          "),verbose?"\n":"");
			if(refState==2)
			{
				if(refMatch>=0) fprintf(log,"%s  -> bank %d differs from the reference; it equals reference bank %ld.\n",verbose?"":"\n",b,refMatch);
				else fprintf(log,"%s  -> bank %d differs from the reference and matches no reference bank.\n",verbose?"":"\n",b);
			}
			fflush(log);
		}
	}
	if(log && !verbose) fprintf(log,"\n");
	if(log && gRef) fprintf(log,"Reference check: %d of %d banks identical.\n",refOk,banks);
	if(log && gRetries>0) fprintf(log,"Note: %d bank(s) had to be read again to get consistent data.\n",gRetries);
	if(forceSizeKB<=0)
	{
		/* trailing banks that are completely erased (all FF) are padding of a bigger chip: trim them, keeping a power-of-two size */
		int used=banks;
		while(used>1 && isUniform(rom+(size_t)(used-1)*bs,bs) && rom[(size_t)(used-1)*bs]==0xFF) used--;
		if(used<banks)
		{
			int newBanks=1;
			while(newBanks<used) newBanks<<=1;
			if(newBanks<banks)
			{
				if(gKeepPadding)
				{
					if(log) fprintf(log,"Note: the last %d bank(s) (%lu KB) are empty (all FF); kept because of -k. The ROM is probably %lu KB.\n",
						banks-newBanks,(unsigned long)((banks-newBanks)*bs/1024),(unsigned long)(newBanks*bs/1024));
				}
				else
				{
					if(log) fprintf(log,"Trimmed %d empty bank(s) (%lu KB of FF padding): the ROM is %lu KB. Use -k to keep the padding.\n",
						banks-newBanks,(unsigned long)((banks-newBanks)*bs/1024),(unsigned long)(newBanks*bs/1024));
					banks=newBanks;
				}
			}
		}
	}
	resetRegs(io);
	*size=(size_t)banks*bs;
	return rom;
}

/* ------------------------------------------------------------------------------------------ */
/* Offline analysis of a ROM image: which bank registers does the code write to?                 */
/* ------------------------------------------------------------------------------------------ */
typedef struct { uint16_t addr; unsigned set; } RegUse;
#define B(m) (1u<<(m))
static const RegUse kUse[]={
	{0x6000,B(MSX_MAPPER_KONAMI)|B(MSX_MAPPER_ASCII8)|B(MSX_MAPPER_ASCII16)},
	{0x6800,B(MSX_MAPPER_ASCII8)},
	{0x7000,B(MSX_MAPPER_SCC)|B(MSX_MAPPER_ASCII8)|B(MSX_MAPPER_ASCII16)},
	{0x7800,B(MSX_MAPPER_ASCII8)},
	{0x77FF,B(MSX_MAPPER_ASCII16)},
	{0x8000,B(MSX_MAPPER_KONAMI)},
	{0xA000,B(MSX_MAPPER_KONAMI)},
	{0x5000,B(MSX_MAPPER_SCC)},
	{0x9000,B(MSX_MAPPER_SCC)},
	{0xB000,B(MSX_MAPPER_SCC)},
	{0x67F8,B(MSX_MAPPER_ASCII8F8)|B(MSX_MAPPER_ASCII16F8)},
	{0x6FF8,B(MSX_MAPPER_ASCII8F8)},
	{0x77F8,B(MSX_MAPPER_ASCII8F8)|B(MSX_MAPPER_ASCII16F8)},
	{0x7FF8,B(MSX_MAPPER_ASCII8F8)}
};

static int popcount(unsigned v)
{
	int n=0;
	while(v){ n+=v&1; v>>=1; }
	return n;
}

int msxGuessMapperFromImage(const unsigned char *rom,size_t size,int hits[MSX_MAPPER_COUNT])
{
	/* tie-break order: ASCII16 before ASCII8 (ASCII8 normally also uses 6800/7800) */
	static const int order[]={MSX_MAPPER_SCC,MSX_MAPPER_KONAMI,MSX_MAPPER_ASCII16,MSX_MAPPER_ASCII8,
	                          MSX_MAPPER_ASCII16F8,MSX_MAPPER_ASCII8F8};
	size_t i;
	unsigned k;
	int m,best=-1,bestHits=0;
	for(m=0;m<MSX_MAPPER_COUNT;m++) hits[m]=0;
	for(i=0;i+2<size;i++)
	{
		if(rom[i]==0x32)
		{
			uint16_t addr=(uint16_t)(rom[i+1]|(rom[i+2]<<8));
			for(k=0;k<sizeof(kUse)/sizeof(kUse[0]);k++)
			{
				if(kUse[k].addr==addr)
				{
					int w=popcount(kUse[k].set)==1?3:1;
					for(m=1;m<MSX_MAPPER_COUNT;m++)
					{
						if(kUse[k].set&B(m)) hits[m]+=w;
					}
				}
			}
		}
	}
	for(k=0;k<sizeof(order)/sizeof(order[0]);k++)
	{
		if(hits[order[k]]>bestHits)
		{
			bestHits=hits[order[k]];
			best=order[k];
		}
	}
	return best;
}

static int mapperGroup(int m)
{
	switch(m)
	{
		case MSX_MAPPER_KONAMI: return 1;
		case MSX_MAPPER_SCC: return 2;
		case MSX_MAPPER_ASCII8: case MSX_MAPPER_ASCII8F8: return 3;
		case MSX_MAPPER_ASCII16: case MSX_MAPPER_ASCII16F8: return 4;
		default: return 0;
	}
}

static void printEvidence(const int hits[MSX_MAPPER_COUNT],FILE *log)
{
	int m,any=0;
	for(m=1;m<MSX_MAPPER_COUNT;m++)
	{
		if(hits[m]>0)
		{
			fprintf(log,"%s%s %d",any?", ":"",msxMapperName(m),hits[m]);
			any=1;
		}
	}
	if(!any) fprintf(log,"none");
}

void msxCodeCheck(const unsigned char *rom,size_t size,int hwMapper,FILE *log)
{
	int hits[MSX_MAPPER_COUNT];
	int g;
	int hwGroup;
	int hwEvidence=0;
	int m;
	if(!log) return;
	g=msxGuessMapperFromImage(rom,size,hits);
	fprintf(log,"Code check (writes to bank registers found in the ROM): ");
	printEvidence(hits,log);
	fprintf(log,"\n");
	hwGroup=mapperGroup(hwMapper);
	for(m=1;m<MSX_MAPPER_COUNT;m++)
	{
		if(mapperGroup(m)==hwGroup && hits[m]>hwEvidence) hwEvidence=hits[m];
	}
	if(hwMapper==MSX_MAPPER_PLAIN)
	{
		if(g>=0 && hits[g]>=6)
		{
			fprintf(log,"Warning: the code switches banks like %s but only a plain ROM of %lu KB was read. "
				"This may be a MegaROM: try -m and -s.\n",msxMapperName(g),(unsigned long)(size/1024));
		}
	}
	else if(g<0)
	{
		fprintf(log,"Note: no bank-switch writes found in the code (it may use them indirectly).\n");
	}
	else if(mapperGroup(g)!=hwGroup && hits[g]>=3 && hits[g]>=3*hwEvidence)
	{
		fprintf(log,"Warning: the code switches banks like %s, not like %s. The detected mapper may be wrong "
			"(banks could be read in the wrong order).\n",msxMapperName(g),msxMapperName(hwMapper));
	}
}

void msxAnalyzeImage(const unsigned char *rom,size_t size,FILE *log)
{
	int hits[MSX_MAPPER_COUNT];
	int g;
	if(!log) return;
	fprintf(log,"ROM image: %lu bytes (%lu KB)\n",(unsigned long)size,(unsigned long)(size/1024));
	if(size>=10 && rom[0]=='A' && rom[1]=='B')
	{
		fprintf(log,"Header 'AB' at the start: INIT=%04X STATEMENT=%04X DEVICE=%04X TEXT=%04X\n",
			rom[2]|(rom[3]<<8),rom[4]|(rom[5]<<8),rom[6]|(rom[7]<<8),rom[8]|(rom[9]<<8));
	}
	else
	{
		fprintf(log,"No 'AB' header at offset 0.\n");
	}
	if(size%8192)
	{
		fprintf(log,"Note: the size is not a multiple of 8 KB.\n");
	}
	else
	{
		fprintf(log,"Layout: %lu banks of 8 KB (%lu of 16 KB)\n",(unsigned long)(size/8192),(unsigned long)(size/16384));
	}
	g=msxGuessMapperFromImage(rom,size,hits);
	fprintf(log,"Bank-switch writes found (weighted): ");
	printEvidence(hits,log);
	fprintf(log,"\n");
	if(g>=0)
	{
		fprintf(log,"Most plausible mapper: %s\n",msxMapperName(g));
	}
	else if(size<=0x8000)
	{
		fprintf(log,"No bank switching found: looks like a plain %lu KB ROM.\n",(unsigned long)(size/1024));
	}
	else
	{
		fprintf(log,"No bank-switch writes found in a ROM larger than 32 KB: the mapper cannot be guessed from the code.\n");
	}
}
