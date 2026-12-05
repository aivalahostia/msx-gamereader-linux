/*
 * Automatic mapper / size detection and ROM reading for MSX cartridges.
 * Pure logic: it only needs "read memory" and "write memory" callbacks, so it can be
 * tested against a simulated cartridge without any USB hardware.
 * License: GPL-2.0 (same as the rest of the project).
 *
 * Mapper names and switch addresses follow SofaROM's documentation (Louthrax):
 *   ASCII16   6000 7000            ASCII16F8  67F8 77F8   (Taito)
 *   ASCII8    6000 6800 7000 7800  ASCII8F8   67F8 6FF8 77F8 7FF8 (Taito)
 *   Konami    6000 8000 A000 (4000 fixed)   Konami SCC 5000 7000 9000 B000
 */
#ifndef MSX_AUTODETECT_H
#define MSX_AUTODETECT_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

typedef enum
{
	MSX_MAPPER_AUTO      = -1,
	MSX_MAPPER_PLAIN     = 0,   /* no bank switching: 8/16/32 KB */
	MSX_MAPPER_KONAMI    = 1,
	MSX_MAPPER_SCC       = 2,
	MSX_MAPPER_ASCII8    = 3,
	MSX_MAPPER_ASCII16   = 4,
	MSX_MAPPER_ASCII8F8  = 5,
	MSX_MAPPER_ASCII16F8 = 6,
	MSX_MAPPER_COUNT     = 7
} MsxMapper;

typedef struct MsxCartIo
{
	void *ctx;
	/* both return 0 on success */
	int (*read)(void *ctx,unsigned char *buf,uint16_t address,uint16_t length);
	int (*write)(void *ctx,uint8_t value,uint16_t address);
} MsxCartIo;

const char *msxMapperName(int mapper);
/* "auto","plain","konami","scc","ascii8","ascii16","ascii8f8","ascii16f8" -> MsxMapper, or -2 if unknown */
int msxMapperFromName(const char *name);

/*
 * Detects the mapper (unless forceMapper != MSX_MAPPER_AUTO) and the size (unless forceSizeKB > 0)
 * and returns a malloc'd image of the whole ROM, or NULL on failure.
 * Progress/diagnostics go to 'log' (may be NULL). verbose=1 prints one line per bank instead of '\r'.
 */
unsigned char *msxAutoRead(MsxCartIo *io,int forceMapper,int forceSizeKB,size_t *size,int *mapperOut,FILE *log,int verbose);

/* Options: fast=1 reads each bank once (no verification); keepPadding=1 keeps trailing empty (FF) banks. */
void msxAutoSetOptions(int fast,int keepPadding);

/* Optional: compare every bank read against a known-good ROM image and report differences. */
void msxAutoSetReference(const unsigned char *ref,size_t size);

/*
 * Offline helpers working on a ROM image (no hardware needed).
 * msxGuessMapperFromImage: counts bank-switch writes (LD (nnnn),A) and returns the most plausible mapper
 *   or -1 when there is no evidence; hits[] (MSX_MAPPER_COUNT entries) receives the weighted evidence.
 * msxCodeCheck: compares that guess with the mapper chosen from the hardware and prints warnings.
 * msxAnalyzeImage: prints a report about a ROM file (header, size in banks, mapper evidence).
 */
int msxGuessMapperFromImage(const unsigned char *rom,size_t size,int hits[MSX_MAPPER_COUNT]);
void msxCodeCheck(const unsigned char *rom,size_t size,int hwMapper,FILE *log);
void msxAnalyzeImage(const unsigned char *rom,size_t size,FILE *log);

#endif
