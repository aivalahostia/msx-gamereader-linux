/*
 *	msxGameReader library  
 *	Copyright (C) 2019 Antonio Jose Ramos Marquez (aka bigboss) @psxdev on twitter
 *  Repository https://github.com/psxdev/msxGameReader
 *  
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.

 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307
 * USA.
 */
#include <stdio.h>
#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifdef _WIN32
#include <windows.h>
#define msxSleepMs(ms) Sleep(ms)
#else
#define msxSleepMs(ms) usleep((ms)*1000)
#endif
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/time.h>
#include "autodetect.h"
#include <libusb.h>
#include <debugnet.h>
#include <msxGameReader.h>

libusb_device * dev;

libusb_context * context=NULL;

#define MsxGameReaderMaxSlot 16
#define MsxGameReaderVendorId 0x1125
#define MsxGameReaderProductId 0xAC01
#define MsxGameReaderProductIdSunrise 0xAC02
int msxGameReaderCount=0;
typedef struct MsxGameReader
{
	bool inserted;
	bool enabled;
	int handleId;
	int slot;
	int romType;
	int romSize;
	int sramSize;
	int sramBank;
	unsigned char *rom;
	unsigned char *sram;
}MsxGameReader;

libusb_device **devs;

libusb_device_handle *handle[MsxGameReaderMaxSlot];

/* progress reporting while dumping (enabled only by main) */
static int progEnabled=0;
static int optReset=0;
static int optProbe=0;
static int progVerbose=0;
static size_t progBytes=0;
static size_t progTotal=0;
static void progressReport(const unsigned char *buf,uint16_t address,uint16_t length)
{
	char hex[40];
	int i;
	int n=length<8?length:8;
	unsigned long pct;
	hex[0]=0;
	for(i=0;i<n;i++)
	{
		sprintf(hex+i*3,"%02X ",buf[i]);
	}
	progBytes+=length;
	pct=progTotal?(unsigned long)((progBytes*100)/progTotal):0;
	if(pct>100)
	{
		pct=100;
	}
	fprintf(stderr,"%sReading @0x%04X +%5u bytes | total %lu/%lu KB (%3lu%%) | data: %s%s",
		progVerbose?"":"\r",(unsigned)address,(unsigned)length,
		(unsigned long)(progBytes/1024),(unsigned long)(progTotal/1024),pct,hex,progVerbose?"\n":"   ");
	fflush(stderr);
}

MsxGameReader *mgr[16];
void usbCheckDevices(libusb_device *dev)
{
	int ret;
	struct libusb_device_descriptor desc;
	ret=libusb_get_device_descriptor(dev,&desc);
	if(ret<0)
	{
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s error with descriptor 0x%8x %s\n",__func__,ret,libusb_error_name(ret));
		return;
	}
	if(desc.idVendor==MsxGameReaderVendorId && (desc.idProduct==MsxGameReaderProductId || desc.idProduct==MsxGameReaderProductIdSunrise))
	{
		handle[msxGameReaderCount]=NULL;
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s found new Msx GameReader Device number %d\n",__func__,msxGameReaderCount);
		ret=libusb_open(dev, &handle[msxGameReaderCount]);
		if(ret==0)
		{


			debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s new handle for Msx GameReader Device number %d\n",__func__,msxGameReaderCount);
			mgr[msxGameReaderCount]=(MsxGameReader *)malloc(sizeof(MsxGameReader));
			if(mgr[msxGameReaderCount]!=NULL)
			{
				mgr[msxGameReaderCount]->enabled=false;
				mgr[msxGameReaderCount]->inserted=false;
				mgr[msxGameReaderCount]->slot=-1;
				mgr[msxGameReaderCount]->romType=-1;
				mgr[msxGameReaderCount]->romSize=0;
				mgr[msxGameReaderCount]->sramSize=0;
				mgr[msxGameReaderCount]->handleId=msxGameReaderCount;
				mgr[msxGameReaderCount]->rom=NULL;
				mgr[msxGameReaderCount]->sram=NULL;
				msxGameReaderCount++;
			}
			else
			{
				debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s  memory error\n",__func__);
			}
		}
		else
		{
			debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s error opening handle 0x%8x %s\n",__func__,ret,libusb_error_name(ret));
		}

		
		
	}
}
void usbInit(int logLevel)
{
	int ret;
	int i;

	debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s in\n",__func__);

	ret=libusb_init(&context);
	if(ret<0)
	{
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s error initializing usb stack 0x%8x\n",__func__,ret);
		return;
	}
	debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s usb stack initialized\n",__func__,ret);
	libusb_set_debug(context,logLevel);
	ret=libusb_get_device_list(context,&devs);
	if(ret<0)
	{
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s error retrieving usb devices 0x%8x %s\n",__func__,ret,libusb_error_name(ret));
		return;
	}
	debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s %d devices found\n",__func__,ret);

	for (i=0;devs[i];++i)
	{
		usbCheckDevices(devs[i]);
	}
	
	//libusb_free_device_list(devs, 1);
	debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s out\n",__func__);

}
void usbFinish()
{
	int i;
	for(i=0;i<msxGameReaderCount;i++)
	{
		libusb_close(handle[i]);
	}
	libusb_exit(context);
	return;
}
int msxGameReaderSendCommand(libusb_device_handle *handler,uint8_t nCmd,uint16_t wValue,uint16_t wIndex)
{
	int ret;
	switch(nCmd)
	{
		case 1:
		case 2:
		case 3:
		case 4:
		case 5:
			ret=libusb_control_transfer(handler,0xC0,nCmd,wValue,wIndex,0,0,5000);
			break;
		default:
			debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Unsupported command. (nCmd=%d)\n",__func__,nCmd);
			return -1;
	}
	if(ret!=0)
	{
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s error sending command 0x%8x %s\n",__func__,ret,libusb_error_name(ret));
		fprintf(stderr,"USB control transfer (cmd %d) failed: %s\n",nCmd,libusb_error_name(ret));
	}
	return ret;
}



/*
 * Findings on the Sunrise reader (PID AC02): the vendor request (0xC0, cmd, wValue, wIndex, wLength=0)
 * is executed by the firmware (its answer is waiting on bulk IN 0x82) but the control transfer itself
 * is not completed until the bulk stage has been serviced. So the request is submitted without waiting,
 * the bulk transfer is done, and only then the control transfer is reaped.
 */
typedef struct AsyncCtrl
{
	unsigned char setup[LIBUSB_CONTROL_SETUP_SIZE];
	int done;
	struct libusb_transfer *xfer;
}AsyncCtrl;

static void LIBUSB_CALL asyncCtrlCallback(struct libusb_transfer *t)
{
	AsyncCtrl *c=(AsyncCtrl *)t->user_data;
	c->done=1;
}

static int asyncCtrlBegin(AsyncCtrl *c,libusb_device_handle *handler,uint8_t nCmd,uint16_t wValue,uint16_t wIndex)
{
	int ret;
	c->done=0;
	c->xfer=libusb_alloc_transfer(0);
	if(c->xfer==NULL)
	{
		return -1;
	}
	libusb_fill_control_setup(c->setup,0xC0,nCmd,wValue,wIndex,0);
	libusb_fill_control_transfer(c->xfer,handler,c->setup,asyncCtrlCallback,c,1000);
	ret=libusb_submit_transfer(c->xfer);
	if(ret!=0)
	{
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s submit failed %s\n",__func__,libusb_error_name(ret));
		libusb_free_transfer(c->xfer);
		c->xfer=NULL;
	}
	return ret;
}

static int asyncCtrlEnd(AsyncCtrl *c)
{
	struct timeval tv;
	int i;
	int status;
	if(c->xfer==NULL)
	{
		return -1;
	}
	/* short grace period; on this firmware the control stage normally never completes by itself */
	tv.tv_sec=0;
	tv.tv_usec=10000;
	for(i=0;i<5 && !c->done;i++)
	{
		libusb_handle_events_timeout_completed(context,&tv,&c->done);
	}
	if(!c->done)
	{
		libusb_cancel_transfer(c->xfer);
		tv.tv_usec=100000;
		for(i=0;i<20 && !c->done;i++)
		{
			libusb_handle_events_timeout_completed(context,&tv,&c->done);
		}
	}
	status=c->xfer->status;
	debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s control stage status=%d (0=completed, 2=timed out, 3=cancelled)\n",__func__,status);
	if(c->done)
	{
		libusb_free_transfer(c->xfer);
	}
	c->xfer=NULL;
	return status;
}

/* Discard any bytes left in the reader's bulk IN FIFO (answers nobody read) so replies stay in sync. */
static void flushStaleData(libusb_device_handle *h)
{
	static unsigned char tmp[4096];
	int n;
	int ret;
	int round;
	int total=0;
	int neverIdle=1;
	unsigned char first[16];
	int nFirst=0;
	for(round=0;round<512;round++)
	{
		n=0;
		ret=libusb_bulk_transfer(h,0x82,tmp,sizeof(tmp),&n,20);
		if(n>0)
		{
			int k;
			for(k=0;k<n && nFirst<(int)sizeof(first);k++)
			{
				first[nFirst++]=tmp[k];
			}
			total+=n;
		}
		if(ret!=0 || n==0)
		{
			neverIdle=0;
			break;
		}
	}
	if(total>0)
	{
		int k;
		fprintf(stderr,"Discarded %d stale byte(s) from the reader:",total);
		for(k=0;k<nFirst;k++)
		{
			fprintf(stderr," %02X",first[k]);
		}
		fprintf(stderr,"%s\n",total>nFirst?" ...":"");
		if(neverIdle)
		{
			fprintf(stderr,"Warning: the reader kept sending data; unplug and replug it.\n");
		}
	}
}

int msxGameReaderReadFrom(libusb_device_handle *handler,unsigned char *buffer,uint16_t address,uint16_t length,uint8_t nCmd)
{
	int ret;
	int numBytesTransfered=0;
	int zeroReads=0;
	size_t total=length;
	size_t got=0;
	unsigned char *tmp;
	AsyncCtrl ctrl;
	switch(nCmd)
	{
		case 1:
		case 2:
		case 4:
			break;
		default:
			debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Unsupported command. (nCmd=%d)\n",__func__,nCmd);
			return -1;
	}
	/* bulk IN requests must be multiples of the 64-byte packet size, so read through a bounce buffer */
	tmp=(unsigned char *)malloc(((total+63)&~(size_t)63)+64);
	if(tmp==NULL)
	{
		return -1;
	}
	flushStaleData(handler);
	ret=asyncCtrlBegin(&ctrl,handler,nCmd,address,length);
	if(ret!=0)
	{
		fprintf(stderr,"USB control submit failed: %s\n",libusb_error_name(ret));
		free(tmp);
		return -1;
	}
	while(ret==0 && got<total)
	{
		size_t want=((total-got)+63)&~(size_t)63;
		numBytesTransfered=0;
		ret=libusb_bulk_transfer(handler,0x82,tmp+got,(int)want,&numBytesTransfered,10000);
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s bulk transfer want=%d bytesTransfered=%d return=%d\n",__func__,(int)want,numBytesTransfered,ret);
		if(ret==0 && numBytesTransfered==0 && ++zeroReads>3)
		{
			ret=LIBUSB_ERROR_IO;
		}
		got+=(size_t)numBytesTransfered;
	}
	asyncCtrlEnd(&ctrl);
	if(ret==0)
	{
		if(got>total)
		{
			fprintf(stderr,"Warning: reader sent %lu byte(s) more than requested.\n",(unsigned long)(got-total));
		}
		memcpy(buffer,tmp,total);
	}
	else
	{
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s error in transfer 0x%8x %s\n",__func__,ret,libusb_error_name(ret));
		fprintf(stderr,"USB bulk transfer failed: %s\n",libusb_error_name(ret));
		ret=-1;
	}
	free(tmp);
	return ret;
}
int msxGameReaderReadMemory(int handleId,unsigned char *buffer,uint16_t address,uint16_t length)
{
	int ret;
	if(handle[handleId]==NULL || buffer==NULL)
	{
		return -1;
	}
	ret=msxGameReaderReadFrom(handle[handleId],buffer,address,length,2);
	if(ret==0 && progEnabled)
	{
		progressReport(buffer,address,length);
	}
	debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s   address=%4x length=%d ret=%d\n\n",__func__,address,length,ret);

	return ret;
}
int msxGameReaderReadIo(int handleId,unsigned char *buffer,uint16_t address,uint16_t length)
{
	int ret;
	if(handle[handleId]==NULL || buffer==NULL)
	{
		return -1;
	}
	ret=msxGameReaderReadFrom(handle[handleId],buffer,address,length,4);
	return ret;
}


int msxGameReaderGetSlotStatus(int handleId,unsigned char *buffer)
{
	int ret;
	if(handle[handleId]==NULL || buffer==NULL)
	{
		return -1;
	}
	ret=msxGameReaderReadFrom(handle[handleId],buffer,0,3,1);
	return ret;
}
int msxGameReaderIsSlotEnabled(int handleId)
{
	int ret;
	if(handle[handleId]==NULL)
	{
		return -1;
	}
	ret=mgr[handleId]->enabled;
	return ret;
}
int msxGameReaderIsCartridgeInserted(int handleId)
{
	int ret;
	if(handle[handleId]==NULL)
	{
		return -1;
	}
	unsigned char status[3];
	ret=msxGameReaderGetSlotStatus(handleId,status);

	return !ret&&status[1];
}
int msxGameReaderWriteTo(libusb_device_handle *handler,unsigned char *buffer,uint16_t address,uint16_t length,uint8_t nCmd)
{
	int ret;
	int numBytesTransfered=0;
	int zeroWrites=0;
	AsyncCtrl ctrl;
	switch(nCmd)
	{
		case 3:
		case 5:
			break;
		default:
			debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Unsupported command. (nCmd=%d)\n",__func__,nCmd);
			return -1;
	}
	ret=asyncCtrlBegin(&ctrl,handler,nCmd,address,length);
	if(ret!=0)
	{
		fprintf(stderr,"USB control submit failed: %s\n",libusb_error_name(ret));
		return -1;
	}
	while(ret==0 && length!=0)
	{
		numBytesTransfered=0;
		ret=libusb_bulk_transfer(handler,0x2,buffer,length,&numBytesTransfered,10000);
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s bulk transfer length=%d bytesTransfered=%d return=%d\n",__func__,length,numBytesTransfered,ret);
		if(ret==0 && numBytesTransfered==0 && ++zeroWrites>3)
		{
			ret=LIBUSB_ERROR_IO;
		}
		buffer+=numBytesTransfered;
		length=length-numBytesTransfered;
	}
	asyncCtrlEnd(&ctrl);
	if(ret!=0)
	{
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s error in transfer 0x%8x %s\n",__func__,ret,libusb_error_name(ret));
		fprintf(stderr,"USB bulk transfer failed: %s\n",libusb_error_name(ret));
		ret=-1;
	}
	return ret;
}

int msxGameReaderWriteMemory(int handleId,unsigned char *buffer,uint16_t address,uint16_t length)
{
	int ret;
	if(handle[handleId]==NULL || buffer==NULL)
	{
		return -1;
	}
	ret=msxGameReaderWriteTo(handle[handleId],buffer,address,length,3);
	debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s byteWrite=%2x  address=%4x length=%d ret=%d\n\n",__func__,*buffer,address,length,ret);

	return ret;
}
int msxGameReaderWriteIo(int handleId,unsigned char *buffer,uint16_t address,uint16_t length)
{
	int ret;
	if(handle[handleId]==NULL || buffer==NULL)
	{
		return -1;
	}
	ret=msxGameReaderWriteTo(handle[handleId],buffer,address,length,5);
	return ret;
}
int msxGameReaderInit()
{
	int i;
	int ret;
	unsigned char buf[3];
	if(msxGameReaderCount==0)
	{
		debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s error no Game Reader available\n",__func__);
		return -1;
	}
	for(i=0;i<msxGameReaderCount;i++)
	{
		if(handle[i]!=NULL)
		{
			if(optReset)
			{
				ret=libusb_reset_device(handle[i]);
				fprintf(stderr,"USB reset of the reader: %s\n",ret==0?"ok":libusb_error_name(ret));
				msxSleepMs(500);
			}
			ret=libusb_set_configuration(handle[i],1);
			if(ret!=0)
			{
				debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s error cannot set configuration 1 0x%8x %s\n",__func__,ret,libusb_error_name(ret));

			}
			debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d configuration set\n",__func__,i);

			ret=libusb_claim_interface(handle[i], 0);
				debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s libusb_claim_interface 0x%8x %s\n",__func__,ret,libusb_error_name(ret));


			ret=libusb_set_interface_alt_setting(handle[i], 0, 0);
			libusb_clear_halt(handle[i],0x82);
			libusb_clear_halt(handle[i],0x02);

				debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s libusb_claim_interface 0x%8x %s\n",__func__,ret,libusb_error_name(ret));



			ret=msxGameReaderGetSlotStatus(i,buf);
			if(ret==0)
			{
				mgr[i]->slot=i;
				mgr[i]->inserted=buf[1]?true:false;
				mgr[i]->enabled=buf[0]?true:false;
				debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d status[0]=%2x status[1]=%2x status[2]=%2x\n",__func__,i,buf[0],buf[1],buf[2]);
				fprintf(stderr,"Slot status bytes: %02X %02X %02X\n",buf[0],buf[1],buf[2]);
			}
			else
			{
				fprintf(stderr,"Could not read the slot status from the reader.\n");

			}
		}
	}
	return 0;
	
}
int msxGameReaderAnalyzeRomType(int handleId)
{
	int ret,ret1;
	unsigned char status[3];
	unsigned char byteWrite;
	unsigned char byte16k[16384];
	unsigned char byte16k2[16384];
	unsigned char *piVar2;
	unsigned char *piVar3;
	unsigned char *piVar4;
	bool bVar5;

	if(handleId>-1 && handleId<16 && handle[handleId]!=NULL)
	{
		if(msxGameReaderCount)
		{
			mgr[handleId]->romType=-1;
			ret=msxGameReaderIsSlotEnabled(handleId);
			ret1=msxGameReaderGetSlotStatus(handleId,status);
			if(!ret1 && ret && status[1])
			{
				byteWrite=0;
				ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xbffe,1);
				if(ret==0)
				{
					byteWrite=0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ffe,1);
					if(ret==0)
					{
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff7,1);
						if(ret==0)
						{
							byteWrite=0;
							ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5ffe,1);
							if(ret==0)
							{
								byteWrite=0;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
								if(ret==0)
								{
									byteWrite=0;
									ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
									if(ret==0)
									{
										byteWrite=0;
										ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x4000,1);
										if(ret==0)
										{
											byteWrite=0;
											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5000,1);
											if(ret==0)
											{
												byteWrite=0;
												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x6000,1);
												if(ret==0)
												{
													byteWrite=0;
													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x6800,1);
													if(ret==0)
													{
														byteWrite=0;
														ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
														if(ret==0)
														{
															byteWrite=0;
															ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7800,1);
															if(ret==0)
															{
																byteWrite=0;
																ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
																if(ret==0)
																{
																	byteWrite=0;
																	ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x9000,1);
																	if(ret==0)
																	{
																		byteWrite=0;
																		ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
																		if(ret==0)
																		{
																			byteWrite=0;
																			ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xb000,1);
																			if(((ret==0) &&
                                          										(ret=msxGameReaderReadMemory(handleId,byte16k,0x4000,0x4000),ret==0)) &&
                                         										(ret=msxGameReaderReadMemory(handleId,byte16k2,0xa000,0x2000),ret==0))

                                      										{
                                      											ret=0x800;
                                        										bVar5=true;
                                        										piVar2=byte16k;
                                        										piVar4=byte16k2;
                                        										
                                        										do 
                                        										{
                                          											if(ret==0) break;
                                          											ret=ret-1;
                                          											bVar5=*piVar2==*piVar4;
                                          											piVar2=piVar2+1;
                                          											piVar4=piVar4+1;
                                        										}while(bVar5);
                                        										if(bVar5)
                                        										{
                                        											byteWrite=0xff;
                                          											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
                                          											if(ret!=0) goto LAB_10002307;
                                          											byteWrite=0;
                                          											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                          											if((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0xa000,0x2000),ret!=0)) goto LAB_10002307;
                                          											byteWrite=0;
                                          											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
                                          											if(ret!=0) goto LAB_10002307;
                                          											ret=0x800;
                                          											bVar5=true;
                                          											piVar2=byte16k;
                                          											piVar4=byte16k2;

                                          											do 
                                          											{
                                            											if(ret==0) break;
                                            											ret=ret-1;
                                            											bVar5=*piVar2==*piVar4;
                                            											piVar2=piVar2+1;
                                            											piVar4=piVar4+1;
                                          											} while(bVar5);
                                          											byteWrite=0xff;
                                          											if(!bVar5) //!bVar5
                                          											{
                                          												//loc_10001E05 
                                            											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x4000,1);
                                            											if(ret==0) 
                                            											{
                                              												byteWrite=0;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                              												if((ret==0) && (ret=msxGameReaderReadMemory(handleId,byte16k2,0x4000,0x2000), ret==0)) 
                                              												{
                                                												byteWrite=0;
                                                												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x4000,1);
                                                												if (ret==0) 
                                                												{
                                                  													ret=0x800;
                                                  													bVar5=true;
                                                  													piVar2=byte16k;
                                                  													piVar4=byte16k2;
                                                  													do 
                                                  													{
                                                    													if (ret==0) break;
                                                    													ret=ret-1;
                                                    													bVar5=*piVar2==*piVar4;
                                                    													piVar2=piVar2+1;
                                                    													piVar4=piVar4+1;
                                                  													}while(bVar5);
                                                  													if(bVar5) 
                                                  													{
                                                    													mgr[handleId]->romType=4;
                                                    													byteWrite=1;
                                                    													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x6000,1);
                                                    													if(ret==0) 
                                                    													{
                                                      														byteWrite=2;
                                                      														ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
                                                      														if(ret==0)
                                                      														{
                                                        														byteWrite=3;
                                                        														ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
                                                        														if(ret==0)
                                                        														{
                                                        															debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);

                                                        															return 1;
                                                        															/* neg   eax     ; ZF=1/0 for zero/non-zero, CF=not(ZF)
    																												sbb   eax,eax  ; eax = 0/-1 for CF=0/1
    																												inc   eax      ; 1 when eax was 0 at start, 0 otherwise*/
                                                        														}

                                                      														}
                                                    													}
                                                  													}
                                                  													else 
                                                  													{
                                                  														//loc_10001F22
                                                    													mgr[handleId]->romType=1;
                                                    													debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
                                                    													return 1;
                                                  													}
                                                												}
                                              												}
                                            											}
                                            											goto LAB_10002307;
                                            										}

                                            										ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x9000,1);
                                          											if (ret!=0) goto LAB_10002307;
                                          											byteWrite=0;
                                          											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                          											if ((ret!=0) ||(ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x2000),ret!=0)) goto LAB_10002307;
                                          											byteWrite=0;
                                          											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x9000,1);
                                          											if(ret!=0) goto LAB_10002307;
                                          											ret=0x800;
                                          											bVar5=true;
                                          											piVar2=byte16k;
                                          											piVar4=byte16k2;
                                          											do 
                                          											{
                                            											if (ret==0) break;
                                            											ret=ret-1;
                                            											bVar5=*piVar2==*piVar4;
                                            											piVar2=piVar2+1;
                                            											piVar4=piVar4+1;
                                          											}while(bVar5);
                                          											if (!bVar5) 
                                          											{
                                          												//loc_10001D6B
                                            											mgr[handleId]->romType=3;
                                            											byteWrite=0;
                                            											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5000,1);
                                            											if (ret==0) 
                                            											{
                                              												byteWrite=1;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
                                              												if(ret==0) 
                                              												{
                                                												byteWrite=2;
                                                												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x9000,1);
                                                												if (ret==0) 
                                                												{
                                                  													byteWrite=3;
                                                  													msxGameReaderWriteMemory(handleId,&byteWrite,0xb000,1);
                                                  													if(ret==0)
                                                  													{
                                                  														debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
                                                  														return 1;
                                                  													}
                                                												}
                                              												}
                                            											}
                                            											goto LAB_10002307;
                                          											}
                                          											byteWrite=0xff;
                                          											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x6800,1);
                                          											if(ret!=0) goto LAB_10002307;
                                          											byteWrite=0;
                                          											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                          											if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x6000,0x2000), ret!=0)) goto LAB_10002307;
                                          											byteWrite=0;
                                          											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x6800,1);
                                          											if (ret!=0) goto LAB_10002307;
                                          											ret=0x800;
                                          											bVar5=true;
                                          											piVar2=byte16k;
                                          											piVar4=byte16k2;
                                          											do
                                          											{
                                            											if(ret==0) break;
                                            											ret=ret-1;
                                            											bVar5=*piVar2==*piVar4;
                                            											piVar2=piVar2+1;
                                            											piVar4=piVar4+1;
                                          											}while(bVar5);
                                          											if(!bVar5) 
                                          											{
                                          												//loc_10001D57
                                            											mgr[handleId]->romType=5;
                                            											debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
                                            											return 1;
                                          											}
                                          											mgr[handleId]->romType=-1;
                                          										}
                                          										//loc_10001929
                                        										byteWrite=0;
                                        										ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                        										if((ret==0) &&
                                           											(ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x4000),ret==0))
                                                              					{
                                          											ret=0x1000;
                                          											bVar5=true;
                                          											piVar2=byte16k;
                                          											piVar4=byte16k2;
                                          											do 
                                          											{
                                            											if(ret==0) break;
                                            											ret=ret-1;
                                            											bVar5=*piVar2==*piVar4;
                                            											piVar2=piVar2+1;
                                            											piVar4=piVar4+1;
                                          											}while(bVar5);
                                          											if(bVar5) 
                                          											{

                                            											byteWrite=0xff;
                                            											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
                                            											if (ret!=0) goto LAB_10002307;
                                            											byteWrite=0;
                                            											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                            											if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x4000), ret!=0)) goto LAB_10002307;
                                            											byteWrite = 0;
                                            											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
                                            											if (ret!=0) goto LAB_10002307;
                                            											ret=0x1000;
                                            											bVar5=true;
                                            											piVar2=byte16k;
                                            											piVar4=byte16k2;
                                            											do 
                                            											{
                                              												if(ret==0) break;
                                              												ret=ret-1;
                                              												bVar5=*piVar2==*piVar4;
                                              												piVar2=piVar2+1;
                                              												piVar4=piVar4+1;
                                            											}while(bVar5);
                                            											if(!bVar5) 
                                            											{
                                            												//loc_10001F4A
                                              												mgr[handleId]->romType=2;
                                              												debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
                                              												return 1;
                                            											}
                                            											byteWrite=0xff;
                                            											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
                                            											if(ret!=0) goto LAB_10002307;
                                            											byteWrite=0;
                                            											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                            											if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x4000), ret!= 0)) goto LAB_10002307;
                                            											byteWrite=0;
                                            											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
                                            											if (ret!=0) goto LAB_10002307;
                                            											ret=0x1000;
                                            											bVar5=true;
                                            											piVar2=byte16k;
                                            											piVar4=byte16k2;
                                            											do 
                                            											{
                                              												if(ret==0) break;
                                              												ret=ret-1;
                                              												bVar5=*piVar2==*piVar4;
                                              												piVar2=piVar2+1;
                                              												piVar4=piVar4+1;
                                            											}while(bVar5);
                                            											if(!bVar5) 
                                            											{
                                              												mgr[handleId]->romType=6;
                                              												debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
                                              												return 1;
                                            											}
                                            											mgr[handleId]->romType=-1;
                                          											}
                                          											//loc_10001AE6
                                          											byteWrite=0;
                                          											ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                          											if ((ret==0) && (ret=msxGameReaderReadMemory(handleId,byte16k,0x4000,2),ret==0)) 
                                          											{
                                            											if ((*(short *)byte16k)==0x4241) //AB
                                            											{
                                              												byteWrite=0xff;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
                                              												if (ret!=0) goto LAB_10002307;
                                              												byteWrite=0;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                              												if((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k,0x8000,0x4000), ret !=0)) goto LAB_10002307;
                                              												byteWrite=0;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
                                              												if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x4000), ret!= 0))goto LAB_10002307;
                                              												ret=0x1000;
                                              												bVar5=true;
                                              												piVar2=byte16k;
                                              												piVar4=byte16k2;
                                              												do 
                                              												{
                                                												if(ret==0) break;
                                                												ret=ret-1;
                                                												bVar5=*piVar2==*piVar4;
                                                												piVar2=piVar2+1;
                                                												piVar4= piVar4+1;
                                              												}while(bVar5);
                                              												if(bVar5) 
                                              												{
                                              													//loc_10001F5E
                                                												byteWrite=0;
                                                												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
                                                												if (ret!=0) goto LAB_10002307;
                                                												byteWrite=0;
                                                												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff7,1);
                                                												if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k,0x4000,0x4000), ret!=0))goto LAB_10002307;
                                                												byteWrite=3;
                                                												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff7,1);
                                                												if (ret!=0) goto LAB_10002307;
                                                												byteWrite=0;
                                                												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                                												if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x4000,0x4000), ret!=0)) goto LAB_10002307;
                                                												ret =0x1000;
                                                												bVar5=true;
                                                												piVar2=byte16k;
                                                												piVar4=byte16k2;
                                                												do 
                                                												{
                                                  													if(ret==0) break;
                                                  													ret=ret-1;
                                                  													bVar5=*piVar2==*piVar4;
                                                  													piVar2=piVar2+1;
                                                  													piVar4=piVar4+1;
                                                												}while(bVar5);
                                                												if(!bVar5) 
                                                												{
                                                  													byteWrite=0x10;
                                                  													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff6,1);
                                                  													if (ret!=0) goto LAB_10002307;
                                                  													byteWrite=0;
                                                  													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff6,1);
                                                  													if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x4000,0x2000), ret!=0)) goto LAB_10002307;
                                                  													byteWrite=0;
                                                  													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff7,1);
                                                  													if (ret!=0) goto LAB_10002307;
                                                  													ret=0x800;
                                                  													bVar5=true;
                                                  													piVar2=byte16k;
                                                  													piVar4=byte16k2;
                                                  													do 
                                                  													{
                                                    													if(ret==0) break;
                                                    													ret=ret-1;
                                                    													bVar5=*piVar2==*piVar4;
                                                    													piVar2=piVar2+1;
                                                    													piVar4=piVar4+1;
                                                  													}while(bVar5);
                                                  													if(!bVar5) 
                                                  													{
                                                    													byteWrite = 0x4d;
                                                    													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5ffe,1);
                                                    													if(ret!=0) goto LAB_10002307;
                                                    													byteWrite=0x69;
                                                    													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
                                                    													if(ret!=0) goto LAB_10002307;
                                                    													byteWrite=0;
                                                    													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                                    													if((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x4000,0x2000),ret!=0)) goto LAB_10002307;
                                                    													byteWrite=0;
                                                    													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
                                                    													if(ret!=0) goto LAB_10002307;
                                                    													ret=0x800;
                                                   														bVar5=true;
                                                    													piVar3=byte16k;
                                                    													piVar2=byte16k2;
                                                    													do 
                                                    													{
                                                      														if(ret==0) break;
                                                      														ret=ret-1;
                                                      														bVar5=*piVar3==*piVar2;
                                                      														piVar3=piVar3+1;
                                                      														piVar2=piVar2+1;
                                                    													}while(bVar5);
                                                    													if(!bVar5) 
                                                    													{
                                                      														mgr[handleId]->romType=7;
                                                      														debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
                                                      														return 1;
                                                    													}
                                                  													}
                                                												}

                                              												}
                                              												else 
                                              												{
                                              													
                                                												byteWrite=0xf;
                                                												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
                                                												if(ret!=0) goto LAB_10002307;
                                                												byteWrite=0;
                                                												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                                												if((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x4000), ret!=0)) goto LAB_10002307;
                                                												ret=0x1000;
                                                												bVar5=true;
                                                												piVar2=byte16k;
                                                												piVar4=byte16k2;
                                                												do 
                                                												{
                                                  													if(ret==0) break;
                                                  													ret=ret-1;
                                                  													bVar5=*piVar2==*piVar4;
                                                  													piVar2=piVar2+1;
                                                  													piVar4=piVar4+1;
                                                												}while(bVar5);
                                                												if(bVar5) 
                                                												{
                                                  													byteWrite=0x17;
                                                  													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
                                                  													if (ret!=0) goto LAB_10002307;
                                                  													byteWrite=0;
                                                  													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                                  													if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x4000), ret!=0)) goto LAB_10002307;
                                                  													byteWrite=0;
                                                  													ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
                                                  													if (ret!=0) goto LAB_10002307;
                                                  													ret=0x1000;
                                                  													bVar5=true;
                                                  													piVar3=byte16k;
                                                  													piVar2=byte16k2;
                                                  													do 
                                                  													{
                                                    													if(ret==0) break;
                                                    													ret=ret-1;
                                                    													bVar5=*piVar3==*piVar2;
                                                    													piVar3=piVar3+1;
                                                    													piVar2=piVar2+1;
                                                  													}while(bVar5);
                                                  													if(bVar5) 
                                                  													{
                                                    													mgr[handleId]->romType=6;
                                                    													debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
                                                    													return 1;
                                                  													}
                                                												}
                                              												}
                                              												
                                            											}
                                            											else 
                                            											{
                                              												byteWrite=0;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
                                              												if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k,0x4000,0x2000), ret!=0)) goto LAB_10002307;
                                              												byteWrite=0x4d;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5ffe,1);
                                              												if (ret!=0) goto LAB_10002307;
                                              												byteWrite=0x69;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
                                              												if(ret!=0) goto LAB_10002307;
                                              												byteWrite=0;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                                              												if ((ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x4000,0x2000), ret!=0)) goto LAB_10002307;
                                              												byteWrite=0;
                                              												ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
                                              												if(ret!=0) goto LAB_10002307;
                                              												ret=0x800;
                                              												bVar5=true;
                                              												piVar3=byte16k;
                                              												piVar2=byte16k2;
                                              												do 
                                              												{
                                                												if(ret==0) break;
                                                												ret=ret-1;
                                                												bVar5=*piVar3==*piVar2;
                                                												piVar3=piVar3+1;
                                                												piVar2=piVar2+1;
                                              												}while(bVar5);
                                              												if(!bVar5)
                                              												{
                                                												mgr[handleId]->romType=7;
                                                												debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
                                                												return 1;
                                              												}
                                            											}
                                            											//loc_100022F8
                                                										mgr[handleId]->romType=0;
                                                										debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
                                                										return 1;
                                          											}
                                        
                                                              					}
                                      										}
																		}
																	}
																}
															}
														}
													}
												}
											}
										}
									}
								}
							}						
						}					
					}
				}

			}

		}
	}
	else
	{
        LAB_10002307:
        debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s Msx Game Reader number: %d romType=%d\n",__func__,handleId,mgr[handleId]->romType);
		return -1;
	}
	return -1;
}
int msxGameReaderAnalyzeRomSize(int handleId)
{
	int ret;	
	unsigned char status[3];
	if(handleId>-1 && handleId<16 && handle[handleId]!=NULL)
	{
		mgr[handleId]->romSize=-1;

		if((ret=msxGameReaderIsSlotEnabled(handleId),ret==1) && (ret=msxGameReaderGetSlotStatus(handleId,status),ret==0) && status[1] && mgr[handleId]->romType>-1)
		{
			
			switch(mgr[handleId]->romType)
			{
				case 0:
				case 7:
					mgr[handleId]->romSize=8;
					return 1;
				case 2:
				case 6:
					mgr[handleId]->romSize=256;
					return 1;
				case 3:
					mgr[handleId]->romSize=64;
					return 1;
				default:
					mgr[handleId]->romSize=128;
					return 1;

			}
		}
	}
	return 0;

}

int msxGameReaderAnalyzeSram(int handleId)
{
	int ret;
	unsigned char kk;
	unsigned char byteWrite;
	unsigned char byte16k[16384];
	unsigned char byte16k2[16384];
	unsigned char byte16k3[16384];
	unsigned char status[3];
	bool bVar8;
	unsigned char puVar4;
	unsigned char *piVar4;
	unsigned char *piVar5;
	unsigned char *piVar6;
	unsigned char *piVar7;


	if(handleId>-1 && handleId<16 && handle[handleId]!=NULL)
	{
		if((ret=msxGameReaderIsSlotEnabled(handleId),ret==1) && (ret=msxGameReaderGetSlotStatus(handleId,status),ret==0) && status[1] && mgr[handleId]->romType>-1)
		{
			switch(mgr[handleId]->romType)
			{
				case 4:
					mgr[handleId]->sramSize=0;
					mgr[handleId]->sramBank=0;
					byteWrite=0x10;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
                    if(ret==0)
                    {
                    	byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x0,1);
						if(ret==0 && (ret=msxGameReaderReadMemory(handleId,byte16k,0xb000,0x200),ret==0))
                    	{
                    		do
                    		{
          						byte16k2[ret]=~byte16k[ret];
         						ret=ret+1;
                    		}while(ret<0x200);
                    		ret=msxGameReaderWriteMemory(handleId,byte16k2,0xb000,0x200);
                    		byteWrite=0;
                    		ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x0,1);
                    		if(ret==0 && (ret=msxGameReaderReadMemory(handleId,byte16k2,0xb000,0x200),ret==0) && (ret=msxGameReaderWriteMemory(handleId,byte16k,0xb000,0x200),ret==0))
                    		{
                    			byteWrite=0;
                    			ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x0,1);
                    			if(ret==0)
                    			{
                    				do
                    				{
                    					byte16k2[ret]=~byte16k2[ret];
         								ret=ret+1;
                    				}while(ret<0x200);
                    				ret=0x80;
                    				bVar8=true;
                    				piVar6=byte16k;
                    				piVar5=byte16k2;
                    				do
                    				{
                    					if(ret==0) break;
                    					ret=ret-1;
                    					bVar8=*piVar5==*piVar6;
                    					piVar6=piVar6+1;
                    					piVar5=piVar5+1;
                    				}while(bVar8);
                    				if(bVar8 && (ret=msxGameReaderReadMemory(handleId,byte16k2,0xb000,0x200),ret==0))
                    				{
                    					ret=0x80;
                    					bVar8=true;
                    					piVar6=byte16k;
                    					piVar5=byte16k2;
                    					do
                    					{
                    						if(ret==0) break;
                    						ret=ret-1;
                    						bVar8=*piVar5==*piVar6;
                    						piVar6=piVar6+1;
                    						piVar5=piVar5+1;
                    					}while(bVar8);
                    					if(bVar8)
                    					{
                    						mgr[handleId]->sramSize=2;
											mgr[handleId]->sramBank=16;
											if(mgr[handleId]->romSize>16)
											{
												mgr[handleId]->romSize=16;

											}
                    					}       					
                    				}
                    				return 1;
                    			}
                    		}
                    	}
                    }
                    return 0;
                case 5:
                	puVar4=0x80;
                	//jander=0x80;
                	do
                	{
                		byteWrite=puVar4;
                		ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7800,1);
                		if(ret!=0) return 0;
                		byteWrite=0;
                		ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                		if(ret!=0 || (ret=msxGameReaderReadMemory(handleId,byte16k,0xa000,0x200),ret!=0)) return 0;
                		do
                    	{
          					byte16k2[ret]=~byte16k[ret];
         					ret=ret+1;
                    	}while(ret<0x200);
                    	ret=msxGameReaderWriteMemory(handleId,byte16k2,0xa000,0x200);
                    	if(ret!=0) return 0;
                    	byteWrite=0;
                		ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                		if(ret!=0 || (ret=msxGameReaderReadMemory(handleId,byte16k2,0xa000,0x200),ret!=0) || (ret=msxGameReaderWriteMemory(handleId,byte16k,0xa000,0x200),ret!=0)) return 0;
                		ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                		if(ret!=0) return 0;
                		do
                    	{
          					byte16k2[ret]=~byte16k2[ret];
         					ret=ret+1;
                    	}while(ret<0x200);
                    	ret=0x80;
                    	bVar8=true;
                    	piVar6=byte16k;
                    	piVar5=byte16k2;
                    	do
                    	{
                    		if(ret==0) break;
                    		ret=ret-1;
                    		bVar8=*piVar5==*piVar6;
                    		piVar6=piVar6+1;
                    		piVar5=piVar5+1;
                    	}while(bVar8);
                    	if(bVar8)
                    	{
                    		ret=msxGameReaderReadMemory(handleId,byte16k2,0xa000,0x200);
                    		if(ret!=0) return 0;
                    		ret=0x80;
                    		bVar8=true;
                    		piVar6=byte16k;
                    		piVar5=byte16k2;
                    		do
                    		{
                    			if(ret==0) break;
                    			ret=ret-1;
                    			bVar8=*piVar5==*piVar6;
                    			piVar6=piVar6+1;
                    			piVar5=piVar5+1;
                    		}while(bVar8);
                    		if(bVar8) break;
                    	}
                    	puVar4=puVar4>>1;
                	}while(puVar4!=0);
                	mgr[handleId]->sramSize=0;
					mgr[handleId]->sramBank=puVar4;
					if(puVar4==0) return 1;
					byteWrite=puVar4;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
					if(ret!=0) return 0;
					if(mgr[handleId]->sramBank>1)
					{
						kk=1;
						do
						{
							byteWrite=mgr[handleId]->sramBank+kk;
							ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7800,1);
							if(ret!=0) return 0;
							byteWrite=0;
							ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
							if(ret!=0 || (ret=msxGameReaderReadMemory(handleId,byte16k,0xa000,0x200),ret!=0)) return 0;
							do
                    		{
          						byte16k2[ret]=~byte16k[ret];
         						ret=ret+1;
                    		}while(ret<0x200);
                    		ret=msxGameReaderWriteMemory(handleId,byte16k2,0xa000,0x200);
                    		if(ret!=0) return 0;
                    		byteWrite=0;
                    		ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                    		if(ret!=0 || (ret=msxGameReaderReadMemory(handleId,byte16k2,0xa000,0x200),ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k3,0x8000,0x200),ret!=0) || (ret=msxGameReaderWriteMemory(handleId,byte16k,0xa000,0x200),ret!=0)) return 0;
                			ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                			if(ret!=0) return 0;
                			ret=0x80;
                    		bVar8=true;
                    		piVar7=byte16k3;
                    		piVar5=byte16k2;
                    		do
                    		{
                    			if(ret==0) break;
                    			ret=ret-1;
                    			bVar8=*piVar5==*piVar7;
                    			piVar7=piVar7+1;
                    			piVar5=piVar5+1;
                    		}while(bVar8);
                    		if(bVar8) break;
                    		ret=0;
                    		do
                    		{
          						byte16k2[ret]=~byte16k2[ret];
         						ret=ret+1;
                    		}while(ret<0x200);
                    		ret=0x80;
                    		bVar8=true;
                    		piVar6=byte16k;
                    		piVar5=byte16k2;
                    		do
                    		{
                    			if(ret==0) break;
                    			ret=ret-1;
                    			bVar8=*piVar5==*piVar6;
                    			piVar6=piVar6+1;
                    			piVar5=piVar5+1;
                    		}while(bVar8);
                    		kk=kk*2;
							if(bVar8!=0 || mgr[handleId]->sramBank>=kk ) break;
						}while(true);
					}
					mgr[handleId]->sramSize=kk;
					if(mgr[handleId]->romSize>mgr[handleId]->sramBank)
					{
						mgr[handleId]->romSize=mgr[handleId]->sramBank;
					}
					byteWrite=0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
					if(ret!=0) return 0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7800,1);
					if(ret==0) return 1;
					return 0;
				case 6:
					puVar4=0x80;
					kk=0x80;
					do
					{
						byteWrite=puVar4;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
						if(ret!=0) return 0;
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
						if(ret!=0 || (ret=msxGameReaderReadMemory(handleId,byte16k,0x8000,0x200),ret!=0)) return 0;
						do
                    	{
          					byte16k2[ret]=~byte16k[ret];
         					ret=ret+1;
                    	}while(ret<0x200);
                    	ret=msxGameReaderWriteMemory(handleId,byte16k2,0x8000,0x200);
                    	ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                    	if(ret!=0 || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x200),ret!=0) || (msxGameReaderWriteMemory(handleId,byte16k,0x8000,0x200),ret!=0)) return 0;
                    	ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                    	if(ret!=0) return 0;
                    	do
                    	{
          					byte16k2[ret]=~byte16k2[ret];
         					ret=ret+1;
                    	}while(ret<0x200);
                    	ret=0x80;
                    	bVar8=true;
                    	piVar6=byte16k;
                    	piVar5=byte16k2;
                    	do
                    	{
                    		if(ret==0) break;
                    		ret=ret-1;
                    		bVar8=*piVar5==*piVar6;
                    		piVar6=piVar6+1;
                    		piVar5=piVar5+1;
                    	}while(bVar8);
                    	if(bVar8)
                    	{
                    		ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x200);
                    		if(ret!=0) return 0;
                    		ret=0x80;
                    		bVar8=true;
                    		piVar6=byte16k;
                    		piVar5=byte16k2;
                    		do
                    		{
                    			if(ret==0) break;
                    			ret=ret-1;
                    			bVar8=*piVar5==*piVar6;
                    			piVar6=piVar6+1;
                    			piVar5=piVar5+1;
                    		}while(bVar8);
                    		if(bVar8) break;
                    	}
                    	puVar4=puVar4>>1;

					}while(puVar4!=0);
					mgr[handleId]->sramSize=0;
					mgr[handleId]->sramBank=puVar4;
					if(puVar4==0) return 1;
					byteWrite=puVar4;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x6000,1);
					if(ret!=0) return 0;
					kk=1;
					if(mgr[handleId]->sramBank>1)
					{
						do
						{
							byteWrite=mgr[handleId]->sramBank+kk;
							ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
							if(ret!=0) return 0;
							byteWrite=0;
							ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
							if(ret!=0 || (ret=msxGameReaderReadMemory(handleId,byte16k,0x8000,0x200),ret!=0)) return 0;
							do
                    		{
          						byte16k2[ret]=~byte16k[ret];
         						ret=ret+1;
                    		}while(ret<0x200);
                    		ret=msxGameReaderWriteMemory(handleId,byte16k2,0x8000,0x200);
                    		if(ret!=0) return 0;
                    		byteWrite=0;
                    		ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                    		if(ret!=0 || (ret=msxGameReaderReadMemory(handleId,byte16k2,0x8000,0x200),ret!=0) || (ret=msxGameReaderReadMemory(handleId,byte16k3,0x4000,0x200),ret!=0) || (ret=msxGameReaderWriteMemory(handleId,byte16k,0x8000,0x200),ret!=0)) return 0;
                    		ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                    		if(ret!=0) return 0;
                    		ret=0x80;
                    		bVar8=true;
                    		piVar7=byte16k3;
                    		piVar5=byte16k2;
                    		do
                    		{
                    			if(ret==0) break;
                    			ret=ret-1;
                    			bVar8=*piVar5==*piVar7;
                    			piVar7=piVar7+1;
                    			piVar5=piVar5+1;
                    		}while(bVar8);
                    		if(bVar8) break;
                    		ret=0;
                    		do
                    		{
          						byte16k2[ret]=~byte16k2[ret];
         						ret=ret+1;
                    		}while(ret<0x200);
                    		ret=0x80;
                    		bVar8=true;
                    		piVar6=byte16k;
                    		piVar5=byte16k2;
                    		do
                    		{
                    			if(ret==0) break;
                    			ret=ret-1;
                    			bVar8=*piVar5==*piVar6;
                    			piVar6=piVar6+1;
                    			piVar5=piVar5+1;
                    		}while(bVar8);
                    		kk=kk*2;
							if(bVar8!=0 || mgr[handleId]->sramBank<=kk ) break;
						}while(true);
					}
					mgr[handleId]->sramSize=kk*2;
					if(mgr[handleId]->romSize>mgr[handleId]->sramBank)
					{
						mgr[handleId]->romSize=mgr[handleId]->sramBank*2;
					}
					byteWrite=0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x6000,1);
					if(ret!=0) return 0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
					if(ret==0) return 1;
					return 0;
				case 7:
					mgr[handleId]->sramSize=0;
					mgr[handleId]->sramBank=0;
					byteWrite=0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
					if(ret==0)
					{
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff7,1);
						if(ret==0 && (ret=msxGameReaderReadMemory(handleId,byte16k2,0x4000,0x200),ret==0))
						{
							byteWrite=0x4d;
							ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5ffe,1);
							if(ret==0)
							{
								byteWrite=0x69;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
								if(ret==0)
								{
									byteWrite=0;
									ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
									if(ret==0 && (ret=msxGameReaderReadMemory(handleId,byte16k,0x4000,0x200),ret==0))
									{
										ret=0x80;
                    					bVar8=true;
                    					piVar6=byte16k;
                    					piVar5=byte16k2;
                    					do
                    					{
                    						if(ret==0) break;
                    						ret=ret-1;
                    						bVar8=*piVar5==*piVar6;
                    						piVar6=piVar6+1;
                    						piVar5=piVar5+1;
                    					}while(bVar8);
                    					if(!bVar8)
                    					{
                    						ret=0;
                    						do
                    						{
          										byte16k2[ret]=~byte16k[ret];
         										ret=ret+1;
                    						}while(ret<0x200);
                    						msxGameReaderWriteMemory(handleId,byte16k2,0x4000,0x200);
                    						byteWrite=0;
                    						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
                    						if(ret==0 && (ret=msxGameReaderReadMemory(handleId,byte16k2,0x4000,0x200),ret==0) && (ret=msxGameReaderWriteMemory(handleId,byte16k,0x4000,0x200),ret==0))
                    						{
                    							byteWrite=0;
                    							ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
                    							if(ret==0)
                    							{
                    								do
                    								{
          												byte16k2[ret]=~byte16k2[ret];
         												ret=ret+1;
                    								}while(ret<0x200);
                    								ret=0x80;
                    								bVar8=true;
                    								piVar6=byte16k;
                    								piVar5=byte16k2;
                    								do
                    								{
                    									if(ret==0) break;
                    									ret=ret-1;
                    									bVar8=*piVar5==*piVar6;
                    									piVar6=piVar6+1;
                    									piVar5=piVar5+1;
                    								}while(bVar8);
                    								if(bVar8)
                    								{
                    									mgr[handleId]->sramSize=1;
                    									mgr[handleId]->sramBank=0xff;
                    									return 1;

                    								}
                    					
                    							}
                    						}
                    					}
									}
								}
							}
						}
					}
					return 0;
				default:
					mgr[handleId]->sramSize=0;
                    mgr[handleId]->sramBank=0;
                    return 1;
			}
		}
	}
	return 0;
}


int msxGameReaderReadRomAll(int handleId,unsigned char *buffer)
{
	int ret;
	unsigned char status[3];
	unsigned char byteWrite;
	unsigned char index;
	unsigned char *buf;
	if(handleId>-1 && handleId<16 && handle[handleId]!=NULL)
	{
		if((ret=msxGameReaderIsSlotEnabled(handleId),ret==1) && (ret=msxGameReaderGetSlotStatus(handleId,status),ret==0) && status[1])
		{
			if(mgr[handleId]->romType>-1)
			{
				switch(mgr[handleId]->romType)
				{
					case 0:
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderReadMemory(handleId,buffer,0,0x2000);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderReadMemory(handleId,buffer+0x2000,0x2000,0x2000);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderReadMemory(handleId,buffer+0x4000,0x4000,0x2000);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderReadMemory(handleId,buffer+0x6000,0x6000,0x2000);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderReadMemory(handleId,buffer+0x8000,0x8000,0x2000);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderReadMemory(handleId,buffer+0xa000,0xa000,0x2000);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderReadMemory(handleId,buffer+0xc000,0xc000,0x2000);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0,1);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderReadMemory(handleId,buffer+0xe000,0xe000,0x2000);
						if(ret==0)
						{
							return 1;
						}
						return 1;
					case 1:
						index=0;
						buf=buffer;
						if(mgr[handleId]->romSize>0)
						{
							do
							{
								byteWrite=index;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
								if(ret!=0)
								{
									return 0;
								}
								byteWrite=index+1;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
								if(ret!=0)
								{
									return 0;
								}
								ret=msxGameReaderReadMemory(handleId,buf,0x8000,0x4000);
								if(ret!=0)
								{
									return 0;
								}
								index=index+2;
								buf=buf+0x4000;

							}while(index<mgr[handleId]->romSize);
						}
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
						if(ret!=0)
						{
							return 0;
						}
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
						if(ret==0)
						{
							return 1;
						}
						return 0;
					case 2:
						index=0;
						buf=buffer;
						if(mgr[handleId]->romSize/2>0)
						{
							do
							{
								byteWrite=index;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
								if(ret!=0)
								{
									return 0;
								}
								ret=msxGameReaderReadMemory(handleId,buf,0x8000,0x4000);
								if(ret!=0)
								{
									return 0;
								}
								index=index+1;
								buf=buf+0x4000;

							}while(index<mgr[handleId]->romSize/2);
						}
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
						if(ret==0)
						{
							return 1;
						}
						return 0;
					case 3:
						index=0;
						buf=buffer;
						if(mgr[handleId]->romSize>0)
						{
							do
							{
								byteWrite=index;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5000,1);
								if(ret!=0)
								{
									return 0;
								}
								byteWrite=index+1;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
								if(ret!=0)
								{
									return 0;
								}
								ret=msxGameReaderReadMemory(handleId,buf,0x4000,0x4000);
								if(ret!=0)
								{
									return 0;
								}
								index=index+2;
								buf=buf+0x4000;

							}while(index<mgr[handleId]->romSize);
						}
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5000,1);
						if(ret!=0)
						{
							return 0;
						}
						byteWrite=1;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
						if(ret==0)
						{
							return 1;
						}
						return 0;
					case 4:
						index=0;
						buf=buffer;
						if(mgr[handleId]->romSize>0)
						{
							do
							{
								byteWrite=index;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
								if(ret!=0)
								{
									return 0;
								}
								byteWrite=index+1;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
								if(ret!=0)
								{
									return 0;
								}
								ret=msxGameReaderReadMemory(handleId,buf,0x8000,0x4000);
								if(ret!=0)
								{
									return 0;
								}
								index=index+2;
								debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s index: %d %d\n",__func__,index,index*0x4000);

								buf=buf+0x4000;
								//debugNetPrintf(DEBUG,"[MSXGAMEREADER] %s jur jur\n",__func__);

							}while(index<mgr[handleId]->romSize);
						}
						byteWrite=2;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x8000,1);
						if(ret!=0)
						{
							return 0;
						}
						byteWrite=3;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
						if(ret==0)
						{
							return 1;
						}
						return 0;
					case 5:
						index=0;
						buf=buffer;
						if(mgr[handleId]->romSize>0)
						{
							do
							{
								byteWrite=index;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
								if(ret!=0)
								{
									return 0;
								}
								byteWrite=index+1;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7800,1);
								if(ret!=0)
								{
									return 0;
								}
								ret=msxGameReaderReadMemory(handleId,buf,0x8000,0x4000);
								if(ret!=0)
								{
									return 0;
								}
								index=index+2;
								buf=buf+0x4000;

							}while(index<mgr[handleId]->romSize);
						}
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x6000,1);
						if(ret!=0)
						{
							return 0;
						}
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x6800,1);
						if(ret==0)
						{
							return 1;
						}
						return 0;	
					case 6:
						index=0;
						buf=buffer;
						if(mgr[handleId]->romSize/2>0)
						{
							do
							{
								byteWrite=index;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
								if(ret!=0)
								{
									return 0;
								}
								ret=msxGameReaderReadMemory(handleId,buf,0x8000,0x4000);
								if(ret!=0)
								{
									return 0;
								}
								index=index+1;
								buf=buf+0x4000;

							}while(index<mgr[handleId]->romSize/2);
						}
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
						if(ret==0)
						{
							return 1;
						}
						return 0;
					case 7:
						byteWrite=0x10;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff6,1);
						if(ret!=0)
						{
							return 0;
						}
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff6,1);
						if(ret!=0)
						{
							return 0;
						}
						index=0;
						buf=buffer;
						if(mgr[handleId]->romSize/2>0)
						{
							do
							{
								byteWrite=index;
								ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff7,1);
								if(ret!=0)
								{
									return 0;
								}
								ret=msxGameReaderReadMemory(handleId,buf,0x4000,0x4000);
								if(ret!=0)
								{
									return 0;
								}
								index=index+1;
								buf=buf+0x4000;

							}while(index<mgr[handleId]->romSize/2);
						}
						byteWrite=0;
						ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7ff7,1);
						if(ret==0)
						{
							return 1;
						}
						return 0;
					default:
						return 0;
				}
			}
		}
	}
	return 0;
}



int msxGameReaderReadSramAll(int handleId,unsigned char *buffer)
{
	int ret;
	unsigned char status[3];
	unsigned char byteWrite;
	unsigned char index;
	unsigned char *buf;
	if(handleId>-1 && handleId<16 && handle[handleId]!=NULL)
	{
		if((ret=msxGameReaderIsSlotEnabled(handleId),ret==1) && (ret=msxGameReaderGetSlotStatus(handleId,status),ret==0) && status[1])
		{
			if(mgr[handleId]->sramSize<1 || mgr[handleId]->sramBank<1)
			{
				return 0;
			}
			switch(mgr[handleId]->romType)
			{
				case 4:
					byteWrite=0x10;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
					if(ret!=0)
					{
						return 0;
					}
					ret=msxGameReaderReadMemory(handleId,buffer,0xa000,0x2000);
					if(ret!=0)
					{
						return 0;
					}
					byteWrite=0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
					if(ret!=0)
					{
						return 0;
					}
					ret=msxGameReaderReadMemory(handleId,buffer+0x2000,0xa000,0x2000);
					if(ret!=0)
					{
						return 0;
					}
					byteWrite=0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0xa000,1);
					if(ret==0)
					{
						return 1;
					}
					return 0;
				case 5:
					if(mgr[handleId]->sramSize>0)
					{
						index=0;
						buf=buffer;
						do
						{	
							byteWrite=mgr[handleId]->sramBank+index;
							ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
							if(ret!=0)
							{
								return 0;
							}
							ret=msxGameReaderReadMemory(handleId,buf,0x8000,0x2000);
							if(ret!=0)
							{
								return 0;
							}
							index=index+1;
							buf=buf+0x2000;
						}while(index<mgr[handleId]->sramSize);	
					}
					byteWrite=0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
					if(ret==0)
					{
						return 1;
					}
					return 0;
				case 6:
					if(mgr[handleId]->sramSize/2>0)
					{
						index=0;
						buf=buffer;
						do
						{	
							byteWrite=mgr[handleId]->sramBank+index;
							ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
							if(ret!=0)
							{
								return 0;
							}
							ret=msxGameReaderReadMemory(handleId,buf,0x8000,0x4000);
							if(ret!=0)
							{
								return 0;
							}
							index=index+1;
							buf=buf+0x4000;
						}while(index<mgr[handleId]->sramSize/2);
						
					}
					byteWrite=0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x7000,1);
					if(ret==0)
					{
						return 1;
					}
					return 0;
				case 7:
					byteWrite=0x4d;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5ffe,1);
					if(ret!=0)
					{
						return 0;
					}
					byteWrite=0x69;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
					if(ret!=0)
					{
						return 0;
					}
					ret=msxGameReaderReadMemory(handleId,buffer,0x4000,0x2000);
					if(ret!=0)
					{
						return 0;
					}
					byteWrite=0;
					ret=msxGameReaderWriteMemory(handleId,&byteWrite,0x5fff,1);
					if(ret!=0)
					{
						return 0;
					}
					return 1;
				default:
					return 0;
			}
		}
	}
	return 0;
	
}

static const char *probeName(int r,char *tmp)
{
	if(r<0)
	{
		return libusb_error_name(r);
	}
	sprintf(tmp,"%d bytes",r);
	return tmp;
}
static void probeHex(const unsigned char *b,int n)
{
	int i;
	printf("   data: ");
	for(i=0;i<n;i++)
	{
		printf("%02X ",b[i]);
	}
	printf("\n");
}
/* Read-only diagnostics: standard descriptors plus three consecutive slot-status requests. */
static void probeDevice(libusb_device_handle *h)
{
	unsigned char buf[256];
	unsigned char st[3];
	char t[32];
	int r;
	int k;
	printf("--- USB probe (read-only) ---\n");
	r=libusb_control_transfer(h,0x80,6,0x0100,0,buf,18,2000);
	printf("1) GET_DESCRIPTOR device: %s\n",probeName(r,t));
	if(r>0) probeHex(buf,r);
	r=libusb_control_transfer(h,0x80,6,0x0200,0,buf,255,2000);
	printf("2) GET_DESCRIPTOR configuration: %s\n",probeName(r,t));
	if(r>0) probeHex(buf,r);
	for(k=0;k<3;k++)
	{
		struct timeval t0;
		struct timeval t1;
		long ms;
		memset(st,0,sizeof(st));
		gettimeofday(&t0,NULL);
		r=msxGameReaderGetSlotStatus(0,st);
		gettimeofday(&t1,NULL);
		ms=(long)((t1.tv_sec-t0.tv_sec)*1000+(t1.tv_usec-t0.tv_usec)/1000);
		printf("%d) slot status request: %s in %ld ms\n",k+3,r==0?"ok":"FAILED",ms);
		if(r==0) probeHex(st,3);
	}
}

static uint32_t crc32_buf(const unsigned char *d,size_t n)
{
	uint32_t c=0xFFFFFFFFu;
	size_t i;
	int k;
	for(i=0;i<n;i++)
	{
		c^=d[i];
		for(k=0;k<8;k++)
		{
			c=(c>>1)^(0xEDB88320u&(0u-(c&1u)));
		}
	}
	return ~c;
}

static int adaptRead(void *ctx,unsigned char *buf,uint16_t addr,uint16_t len)
{
	return msxGameReaderReadMemory((int)(intptr_t)ctx,buf,addr,len);
}

static int adaptWrite(void *ctx,uint8_t value,uint16_t addr)
{
	unsigned char b=value;
	return msxGameReaderWriteMemory((int)(intptr_t)ctx,&b,addr,1);
}

int main(int argc,char **argv)
{
	const char *outName=NULL;
	const char *refName=NULL;
	const char *checkName=NULL;
	unsigned char *refData=NULL;
	size_t refBytes=0;
	long sizeArg=0;
	int forceMapper=MSX_MAPPER_AUTO;
	int mapperUsed=MSX_MAPPER_AUTO;
	int verbose=0;
	int lineMode=0;
	int optFast=0;
	int optKeep=0;
	int a;
	int ret;
	int fd;
	size_t romBytes=0;
	size_t done=0;
	unsigned char *rom;
	MsxCartIo io;
	extern int logLevel;
	for(a=1;a<argc;a++)
	{
		if(strcmp(argv[a],"-v")==0)
		{
			verbose=1;
		}
		else if(strcmp(argv[a],"-g")==0)
		{
			lineMode=1;
		}
		else if(strcmp(argv[a],"-f")==0)
		{
			optFast=1;
		}
		else if(strcmp(argv[a],"-k")==0)
		{
			optKeep=1;
		}
		else if(strcmp(argv[a],"-r")==0)
		{
			optReset=1;
		}
		else if(strcmp(argv[a],"-t")==0)
		{
			optProbe=1;
		}
		else if(strcmp(argv[a],"-m")==0 && a+1<argc)
		{
			forceMapper=msxMapperFromName(argv[++a]);
			if(forceMapper==-2)
			{
				fprintf(stderr,"Unknown mapper '%s' (use auto, plain, konami, scc, ascii8, ascii16, ascii8f8 or ascii16f8).\n",argv[a]);
				return 1;
			}
		}
		else if(strcmp(argv[a],"-s")==0 && a+1<argc)
		{
			sizeArg=atol(argv[++a]);
		}
		else if(strcmp(argv[a],"-R")==0 && a+1<argc)
		{
			refName=argv[++a];
		}
		else if(strcmp(argv[a],"-c")==0 && a+1<argc)
		{
			checkName=argv[++a];
		}
		else if(outName==NULL)
		{
			outName=argv[a];
		}
		else
		{
			sizeArg=atol(argv[a]);
		}
	}
	if(checkName!=NULL)
	{
		/* offline: analyse a ROM file, no reader needed */
		FILE *cf=fopen(checkName,"rb");
		unsigned char *cd;
		size_t cn;
		if(cf==NULL)
		{
			fprintf(stderr,"Cannot open %s\n",checkName);
			return 1;
		}
		fseek(cf,0,SEEK_END);
		cn=(size_t)ftell(cf);
		fseek(cf,0,SEEK_SET);
		cd=(unsigned char *)malloc(cn?cn:1);
		if(cd==NULL || fread(cd,1,cn,cf)!=cn)
		{
			fprintf(stderr,"Cannot read %s\n",checkName);
			fclose(cf);
			free(cd);
			return 1;
		}
		fclose(cf);
		msxAnalyzeImage(cd,cn,stdout);
		free(cd);
		return 0;
	}
	if(outName==NULL && !optProbe)
	{
		fprintf(stderr,"Usage: %s [options] output.rom\n",argv[0]);
		fprintf(stderr,"  -m <mapper>  force mapper: auto (default), plain, konami, scc, ascii8, ascii16, ascii8f8, ascii16f8\n");
		fprintf(stderr,"  -c <file>    analyse a ROM file offline (header, size, mapper evidence); no reader needed\n");
		fprintf(stderr,"  -s <KB>      force ROM size in KB (default: detected; empty FF padding at the end is trimmed)\n");
		fprintf(stderr,"  -k           keep trailing empty (FF) banks instead of trimming them\n");
		fprintf(stderr,"  -f           fast: read each bank once, without the consistency check\n");
		fprintf(stderr,"  -R <file>    compare every bank with a known-good ROM image (diagnostics)\n");
		fprintf(stderr,"  -g           line mode for graphical front-ends: one line per bank, no '\\r' redraws\n");
		fprintf(stderr,"  -v           verbose: show every USB/debug message\n");
		fprintf(stderr,"  -r           reset the USB device before talking to it\n");
		fprintf(stderr,"  -t           run read-only USB diagnostics and exit\n");
		return 1;
	}
	setvbuf(stdout,NULL,_IONBF,0);
	progVerbose=verbose||lineMode;
	if(!verbose)
	{
		logLevel=NONE;
	}
	usbInit(0);
	ret=msxGameReaderInit();
	if(ret!=0)
	{
		fprintf(stderr,"No MSX Game Reader found or it could not be opened (expected VID 1125 PID AC01 ASCII or AC02 Sunrise).\n");
		fprintf(stderr,"On Windows bind the device to WinUSB with Zadig first.\n");
		usbFinish();
		return 1;
	}
	if(optProbe)
	{
		probeDevice(handle[0]);
		usbFinish();
		return 0;
	}
	fprintf(stderr,"Reader: enabled=%d inserted=%d\n",mgr[0]->enabled,mgr[0]->inserted);
	if(!msxGameReaderIsCartridgeInserted(0))
	{
		fprintf(stderr,"No cartridge detected in the reader.\n");
		usbFinish();
		return 1;
	}
	if(refName!=NULL)
	{
		FILE *rf=fopen(refName,"rb");
		if(rf==NULL)
		{
			fprintf(stderr,"Cannot open reference file %s\n",refName);
			usbFinish();
			return 1;
		}
		fseek(rf,0,SEEK_END);
		refBytes=(size_t)ftell(rf);
		fseek(rf,0,SEEK_SET);
		refData=(unsigned char *)malloc(refBytes?refBytes:1);
		if(refData==NULL || fread(refData,1,refBytes,rf)!=refBytes)
		{
			fprintf(stderr,"Cannot read reference file %s\n",refName);
			fclose(rf);
			free(refData);
			usbFinish();
			return 1;
		}
		fclose(rf);
		msxAutoSetReference(refData,refBytes);
	}
	io.ctx=(void *)(intptr_t)0;
	io.read=adaptRead;
	io.write=adaptWrite;
	msxAutoSetOptions(optFast,optKeep);
	rom=msxAutoRead(&io,forceMapper,(int)sizeArg,&romBytes,&mapperUsed,stderr,verbose||lineMode);
	if(rom==NULL)
	{
		fprintf(stderr,"Reading the cartridge failed (run again with -v for details).\n");
		usbFinish();
		return 1;
	}
	fd=open(outName,O_WRONLY|O_CREAT|O_TRUNC|O_BINARY,0644);
	if(fd<0)
	{
		fprintf(stderr,"Cannot create %s\n",outName);
		free(rom);
		usbFinish();
		return 1;
	}
	while(done<romBytes)
	{
		int w=(int)write(fd,rom+done,(unsigned int)(romBytes-done));
		if(w<=0)
		{
			fprintf(stderr,"Write error.\n");
			break;
		}
		done+=(size_t)w;
	}
	close(fd);
	msxCodeCheck(rom,romBytes,mapperUsed,stderr);
	fprintf(stderr,"Wrote %lu bytes (%lu KB, %s) to %s  CRC32=%08lX\n",(unsigned long)done,(unsigned long)(done/1024),msxMapperName(mapperUsed),outName,(unsigned long)crc32_buf(rom,done));
	if(refData!=NULL)
	{
		fprintf(stderr,"Reference CRC32=%08lX, size %lu bytes: %s\n",(unsigned long)crc32_buf(refData,refBytes),(unsigned long)refBytes,
			(refBytes==romBytes && memcmp(refData,rom,romBytes)==0)?"the dump is IDENTICAL to the reference":"the dump DIFFERS from the reference");
		free(refData);
	}
	free(rom);
	usbFinish();
	return done==romBytes?0:1;
}
