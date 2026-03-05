/*
   +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
   Copyright (c) 2011 Synaptics, Inc.
   
   Permission is hereby granted, free of charge, to any person obtaining a copy of 
   this software and associated documentation files (the "Software"), to deal in 
   the Software without restriction, including without limitation the rights to use, 
   copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the 
   Software, and to permit persons to whom the Software is furnished to do so, 
   subject to the following conditions:
   
   The above copyright notice and this permission notice shall be included in all 
   copies or substantial portions of the Software.
   
   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR 
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, 
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE 
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER 
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, 
   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE 
   SOFTWARE.
   +++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
*/

#include <linux/module.h>
#include <linux/delay.h>
#include <linux/hrtimer.h>
#include <linux/i2c.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/platform_device.h>
#include <linux/gpio.h>
#include <linux/slab.h>
#include <linux/jiffies.h>
#include <linux/syscalls.h>
#include <linux/uaccess.h>

#include <mach/mt_gpio.h>

#include "s7020_driver.h"


/* Variables for F34 functionality */
unsigned short SynaF34DataBase_EVB;
unsigned short SynaF34QueryBase_EVB;
unsigned short SynaF01DataBase_EVB;
unsigned short SynaF01CommandBase_EVB;
unsigned short SynaF01ControlBase_EVB;
unsigned short SynaF01QueryBase_EVB;

unsigned short SynaF34Reflash_BlockNum_EVB;
unsigned short SynaF34Reflash_BlockData_EVB;
unsigned short SynaF34ReflashQuery_BootID_EVB;
unsigned short SynaF34ReflashQuery_FlashPropertyQuery_EVB;
unsigned short SynaF34ReflashQuery_FirmwareBlockSize_EVB;
unsigned short SynaF34ReflashQuery_FirmwareBlockCount_EVB;
unsigned short SynaF34ReflashQuery_ConfigBlockSize_EVB;
unsigned short SynaF34ReflashQuery_ConfigBlockCount_EVB;

unsigned short SynaFirmwareBlockSize_EVB;
unsigned short SynaFirmwareBlockCount_EVB;
unsigned long SynaImageSize_EVB;

unsigned short SynaConfigBlockSize_EVB;
unsigned short SynaConfigBlockCount_EVB;
unsigned long SynaConfigImageSize_EVB;

unsigned short SynaBootloadID_EVB;

unsigned short SynaF34_FlashControl_EVB;

unsigned char *SynafirmwareImgData_EVB;
unsigned char *SynaconfigImgData_EVB;
unsigned char *SynalockImgData_EVB;
unsigned int SynafirmwareImgVersion_EVB;

unsigned char *my_image_bin_EVB;
unsigned long my_image_size_EVB;


int CompleteReflash_EVB(struct i2c_client *client);
int ConfigBlockReflash_EVB(struct i2c_client *client);
int CompleteReflash_Lockdown_EVB(struct i2c_client *client);
void SynaInitialize_EVB(struct i2c_client *client);
void SynaReadConfigInfo_EVB(struct i2c_client *client);
void SynaReadFirmwareInfo_EVB(struct i2c_client *client);
int SynaEnableFlashing_EVB(struct i2c_client *client);
int SynaProgramFirmware_EVB(struct i2c_client *client);
int SynaProgramConfiguration_EVB(struct i2c_client *client);
int SynaFinalizeReflash_EVB(struct i2c_client *client);
int SynaWaitForATTN_EVB(int time);

extern int s7020_ts_write(struct i2c_client *client, u8 reg, u8 * buf, int len);
extern int s7020_ts_read(struct i2c_client *client, u8 reg, int num, u8 *buf);


int FirmwareUpgrade_EVB(struct i2c_client *client, const char* fw_path, unsigned long fw_size, unsigned char* fw_start)
{
	int ret = 0;
	int fd = -1;
	mm_segment_t old_fs = 0;
	struct stat fw_bin_stat;
	unsigned long read_bytes;
	
	if(unlikely(fw_path[0] != 0)) {
		old_fs = get_fs();
		set_fs(get_ds());

		if ((fd = sys_open((const char __user *) fw_path, O_RDONLY, 0)) < 0) {
			TPD_ERR("Can not read FW binary from %s\n", fw_path);
			ret = -EEXIST;
			goto read_fail;
		}

		if ((ret = sys_newstat((char __user *) fw_path, (struct stat *)&fw_bin_stat)) < 0) {
			TPD_ERR("Can not read FW binary stat from %s\n", fw_path);
			goto fw_mem_alloc_fail;
		}

		my_image_size_EVB = fw_bin_stat.st_size;
		my_image_bin_EVB = kzalloc(sizeof(char) * (my_image_size_EVB+1), GFP_KERNEL);
		if (my_image_bin_EVB == NULL) {
			TPD_ERR("Can not allocate  memory\n");
			ret = -ENOMEM;
			goto fw_mem_alloc_fail;
		}

		read_bytes = sys_read(fd, (char __user *)my_image_bin_EVB, my_image_size_EVB);

		/* for checksum */
		*(my_image_bin_EVB+my_image_size_EVB) = 0xFF;

		TPD_LOG("Touch FW image read %ld bytes from %s\n", read_bytes, fw_path);
		
	} else {
		my_image_size_EVB = fw_size-1;
		my_image_bin_EVB = (unsigned char *)(&fw_start[0]);
	}

	ret = CompleteReflash_Lockdown_EVB(client);
	if(ret < 0) {
		TPD_ERR("CompleteReflash_Lockdown fail\n");
	}

	if(unlikely(fw_path[0] != 0))
		kfree(my_image_bin_EVB);

fw_mem_alloc_fail:
	sys_close(fd);
read_fail:
	set_fs(old_fs);

	return ret;
}

static int writeRMI_EVB(struct i2c_client *client, u8 uRmiAddress, u8 *data, unsigned int length)
{
	return s7020_ts_write(client, uRmiAddress, data, length);
}

static int readRMI_EVB(struct i2c_client *client, u8 uRmiAddress, u8 *data, unsigned int length)
{
	return s7020_ts_read(client, uRmiAddress, length, data);
}

/* SynaSetup scans the Page Description Table (PDT) and sets up the necessary variables
 * for the reflash process. This function is a "slim" version of the PDT scan function in 
 * in PDT.c, since only F34 and F01 are needed for reflash.
 */
void SynaSetup_EVB(struct i2c_client *client)
{
    unsigned char address;
    unsigned char buffer[6];
	memset(buffer, 0, sizeof(buffer));
	TPD_LOG("%s\n", __FUNCTION__);

	for (address = 0xe9; address > 0xd0; address = address - 6)
	{
    	readRMI_EVB(client, address, &buffer[0], 6);

		if(!buffer[5]) break;

		switch (buffer[5])
		{
			case 0x34:
				SynaF34DataBase_EVB = buffer[3];
				SynaF34QueryBase_EVB = buffer[0];
				break;
			case 0x01:
				SynaF01DataBase_EVB = buffer[3];
				SynaF01CommandBase_EVB = buffer[1];
				SynaF01ControlBase_EVB = buffer[2];
				SynaF01QueryBase_EVB = buffer[0];
				break;
		}
	}

	SynaF34Reflash_BlockNum_EVB = SynaF34DataBase_EVB;
	SynaF34Reflash_BlockData_EVB = SynaF34DataBase_EVB + 2;
	SynaF34ReflashQuery_BootID_EVB = SynaF34QueryBase_EVB;
	SynaF34ReflashQuery_FlashPropertyQuery_EVB = SynaF34QueryBase_EVB + 2;
	SynaF34ReflashQuery_FirmwareBlockSize_EVB = SynaF34QueryBase_EVB + 3;
	SynaF34ReflashQuery_FirmwareBlockCount_EVB = SynaF34QueryBase_EVB +5;
	SynaF34ReflashQuery_ConfigBlockSize_EVB = SynaF34QueryBase_EVB + 3;
	SynaF34ReflashQuery_ConfigBlockCount_EVB = SynaF34QueryBase_EVB + 7;

	SynafirmwareImgData_EVB = (unsigned char *)((&my_image_bin_EVB[0])+0x100);
	SynaconfigImgData_EVB   = (unsigned char *)(SynafirmwareImgData_EVB+SynaImageSize_EVB);
	SynafirmwareImgVersion_EVB = (unsigned int)(my_image_bin_EVB[7]);

	switch(SynafirmwareImgVersion_EVB)
	{
		case 2: 
			SynalockImgData_EVB = (unsigned char *)((&my_image_bin_EVB[0]) + 0xD0);
			break;
		case 3:
		case 4:
			SynalockImgData_EVB = (unsigned char *)((&my_image_bin_EVB[0]) + 0xC0);
			break;
		case 5:
			SynalockImgData_EVB = (unsigned char *)((&my_image_bin_EVB[0]) + 0xB0);
			break;
		default: break;
	}
}

/* SynaInitialize sets up the reflahs process
 */
void SynaInitialize_EVB(struct i2c_client *client)
{	
	unsigned char uData[2];
	uData[0] = 0;
	uData[1] = 0;
	
	TPD_LOG("%s\n", __FUNCTION__);

	TPD_LOG("Initializing Reflash Process...\n");
	uData[0] = 0x00;
	writeRMI_EVB(client, 0xff, &uData[0], 1);

	SynaSetup_EVB(client);

	//Set all interrupt enable
	uData[0] = 0x0f;
	writeRMI_EVB(client, SynaF01ControlBase_EVB+1, &uData[0], 1);

	readRMI_EVB(client, SynaF34ReflashQuery_FirmwareBlockSize_EVB, &uData[0], 2);

	SynaFirmwareBlockSize_EVB = uData[0] | (uData[1] << 8);
}

/* SynaReadFirmwareInfo reads the F34 query registers and retrieves the block size and count
 * of the firmware section of the image to be reflashed 
 */
void SynaReadFirmwareInfo_EVB(struct i2c_client *client)
{
	unsigned char uData[2];
	uData[0] = 0;
	uData[1] = 0;

	TPD_LOG("%s\n", __FUNCTION__);

	TPD_LOG("Read Firmware Info\n");

	readRMI_EVB(client, SynaF34ReflashQuery_FirmwareBlockSize_EVB, &uData[0], 2);
	SynaFirmwareBlockSize_EVB = uData[0] | (uData[1] << 8);

	readRMI_EVB(client, SynaF34ReflashQuery_FirmwareBlockCount_EVB, &uData[0], 2);
	SynaFirmwareBlockCount_EVB = uData[0] | (uData[1] << 8);
	SynaImageSize_EVB = SynaFirmwareBlockCount_EVB * SynaFirmwareBlockSize_EVB;
}

/* SynaReadConfigInfo reads the F34 query registers and retrieves the block size and count
 * of the configuration section of the image to be reflashed 
 */
void SynaReadConfigInfo_EVB(struct i2c_client *client)
{
	unsigned char uData[2];
	uData[0] = 0;
	uData[1] = 0;
	TPD_LOG("%s\n", __FUNCTION__);

	TPD_LOG("Read Config Info\n");

	readRMI_EVB(client, SynaF34ReflashQuery_ConfigBlockSize_EVB, &uData[0], 2);
	SynaConfigBlockSize_EVB = uData[0] | (uData[1] << 8);

	readRMI_EVB(client, SynaF34ReflashQuery_ConfigBlockCount_EVB, &uData[0], 2);
	SynaConfigBlockCount_EVB = uData[0] | (uData[1] << 8);
	SynaConfigImageSize_EVB = SynaConfigBlockCount_EVB * SynaConfigBlockSize_EVB;
}

/* SynaReadBootloadID reads the F34 query registers and retrieves the bootloader ID of the firmware
 */
void SynaReadBootloadID_EVB(struct i2c_client *client)
{
	unsigned char uData[2];
	uData[0] = 0;
	uData[1] = 0;
	TPD_LOG("%s\n", __FUNCTION__);

	readRMI_EVB(client, SynaF34ReflashQuery_BootID_EVB, &uData[0], 2);
	SynaBootloadID_EVB = uData[0] + uData[1] * 0x100;
}

/* SynaWriteBootloadID writes the bootloader ID to the F34 data register to unlock the reflash process
 */
void SynaWriteBootloadID_EVB(struct i2c_client *client)
{
	unsigned char uData[2];
	TPD_LOG("%s\n", __FUNCTION__);

	uData[0] = SynaBootloadID_EVB % 0x100;
	uData[1] = SynaBootloadID_EVB / 0x100;

	writeRMI_EVB(client, SynaF34Reflash_BlockData_EVB, &uData[0], 2);
}

/* SynaWaitForATTN waits for ATTN to be asserted within a certain time threshold.
 */
int SynaWaitForATTN_EVB(int time)
{
	int trial_us=0;

	while((mt_get_gpio_in(GPIO_CTP_EINT_PIN) != 0) && (trial_us < (time * 1000))) {
		udelay(1);
		trial_us++;
	}

	if (mt_get_gpio_in(GPIO_CTP_EINT_PIN) != 0)
		return -EBUSY;
	else
		return 0;
}

/* SynaWaitATTN waits for ATTN to be asserted within a certain time threshold.
 * The function also checks for the F34 "Program Enabled" bit and clear ATTN accordingly.
 */
int SynaWaitATTN_EVB(struct i2c_client *client)
{
	int ret;
	unsigned char uData = 0;
	unsigned char uStatus = 0;

	ret = SynaWaitForATTN_EVB(1000);
	if (ret < 0) {
		TPD_ERR("SynaWaitForATTN 1000ms timeout error\n");
		return ret;
	}

	do {
 		readRMI_EVB(client, SynaF34_FlashControl_EVB, &uData, 1);
		readRMI_EVB(client, (SynaF01DataBase_EVB + 1), &uStatus, 1);
	} while (uData!= 0x80);

	return 0;
}

/* SynaEnableFlashing kicks off the reflash process
 */
int SynaEnableFlashing_EVB(struct i2c_client *client)
{
	int ret;
	unsigned char uData = 0;
	unsigned char uStatus = 0;
	TPD_LOG("%s\n", __FUNCTION__);

	TPD_LOG("Enable Reflash...\n");
    
	// Reflash is enabled by first reading the bootloader ID from the firmware and write it back
	SynaReadBootloadID_EVB(client);
	SynaWriteBootloadID_EVB(client);

	// Make sure Reflash is not already enabled
	do {
		readRMI_EVB(client, SynaF34_FlashControl_EVB, &uData, 1);
	} while (((uData & 0x0f) != 0x00));

	// Clear ATTN
	readRMI_EVB (client, SynaF01DataBase_EVB, &uStatus, 1);

	if ((uStatus &0x40) == 0)
	{
		// Write the "Enable Flash Programming command to F34 Control register
		// Wait for ATTN and then clear the ATTN.
		uData = 0x0f;
		writeRMI_EVB(client, SynaF34_FlashControl_EVB, &uData, 1);
		ret = SynaWaitForATTN_EVB(100);
		if (ret < 0) {
			TPD_ERR("SynaWaitForATTN 100ms timeout error\n");
			return ret;
		}
		readRMI_EVB(client, (SynaF01DataBase_EVB + 1), &uStatus, 1);
		// Scan the PDT again to ensure all register offsets are correct
		SynaSetup_EVB(client);
		// Read the "Program Enabled" bit of the F34 Control register, and proceed only if the 
		// bit is set.
		do{
			readRMI_EVB(client, SynaF34_FlashControl_EVB, &uData, 1);
			// In practice, if uData!=0x80 happens for multiple counts, it indicates reflash 
			// is failed to be enabled, and program should quit
		}while (uData != 0x80);
	}

	return 0;
}

/* SynaProgramConfiguration writes the configuration section of the image block by block
 */
int SynaProgramConfiguration_EVB(struct i2c_client *client)
{
	unsigned char uData[2];
	unsigned char *puData = (unsigned char *)&my_image_bin_EVB[0xb100];
	
	unsigned short blockNum;
	TPD_LOG("%s\n", __FUNCTION__);

	TPD_LOG("Program Configuration Section...\n");

	for (blockNum = 0; blockNum < SynaConfigBlockCount_EVB; blockNum++)
	{
	       uData[0] = blockNum & 0xff;
		uData[1] = (blockNum & 0xff00) >> 8;

		//Block by blcok, write the block number and data to the corresponding F34 data registers
		writeRMI_EVB(client, SynaF34Reflash_BlockNum_EVB, &uData[0], 2);
		writeRMI_EVB(client, SynaF34Reflash_BlockData_EVB, puData, SynaConfigBlockSize_EVB);
		puData += SynaConfigBlockSize_EVB;

		// Issue the "Write Configuration Block" command
		uData[0] = 0x06;
		writeRMI_EVB(client, SynaF34_FlashControl_EVB, &uData[0], 1);
		if(SynaWaitATTN_EVB(client) < 0) return -1;
		TPD_LOG(".\n");
	}
	return 0;
}

/* SynaFinalizeReflash finalizes the reflash process
 */
int SynaFinalizeReflash_EVB(struct i2c_client *client)
{
	int ret;
	unsigned char uData = 0;
	unsigned char uStatus = 0;
	TPD_LOG("%s\n", __FUNCTION__);

	TPD_LOG("Finalizing Reflash...\n");

	// Issue the "Reset" command to F01 command register to reset the chip
	// This command will also test the new firmware image and check if its is valid
	uData = 1;
	writeRMI_EVB(client, SynaF01CommandBase_EVB, &uData, 1);

	ret = SynaWaitForATTN_EVB(100);
	if (ret < 0) {
		TPD_ERR("SynaWaitForATTN 100ms timeout error\n");
		return ret;
	}
	readRMI_EVB(client, SynaF01DataBase_EVB, &uData, 1);
	
	// Sanity check that the reflash process is still enabled
	do {
	   readRMI_EVB(client, SynaF34_FlashControl_EVB, &uStatus, 1);
	} while ((uStatus & 0x0f) != 0x00);
	readRMI_EVB(client, (SynaF01DataBase_EVB + 1), &uStatus, 1);

	SynaSetup_EVB(client);
	uData = 0;

	// Check if the "Program Enabled" bit in F01 data register is cleared
	// Reflash is completed, and the image passes testing when the bit is cleared
	do {
		readRMI_EVB(client, SynaF01DataBase_EVB, &uData, 1);
	} while ((uData & 0x40) != 0);

	// Rescan PDT the update any changed register offsets
	SynaSetup_EVB(client);

	TPD_LOG("Reflash Completed. Please reboot.\n");

	return 0;
}

/* SynaFlashFirmwareWrite writes the firmware section of the image block by block
 */
int SynaFlashFirmwareWrite_EVB(struct i2c_client *client)
{
	unsigned char *puFirmwareData = (unsigned char *)&my_image_bin_EVB[0x100];
	unsigned char uData[2];
	unsigned short blockNum;
	TPD_LOG("%s\n", __FUNCTION__);

	for (blockNum = 0; blockNum < SynaFirmwareBlockCount_EVB; ++blockNum)
	{
		if(blockNum%100 == 0)
			TPD_LOG("blockNum = [%d], (SynaFirmwareBlockCount_EVB=%d)\n", blockNum, SynaFirmwareBlockCount_EVB);
		//Block by blcok, write the block number and data to the corresponding F34 data registers
		uData[0] = blockNum & 0xff;
		uData[1] = (blockNum & 0xff00) >> 8;
		writeRMI_EVB(client, SynaF34Reflash_BlockNum_EVB, &uData[0], 2);

		writeRMI_EVB(client, SynaF34Reflash_BlockData_EVB, puFirmwareData, SynaFirmwareBlockSize_EVB);
		puFirmwareData += SynaFirmwareBlockSize_EVB;

		// Issue the "Write Firmware Block" command
		uData[0] = 2;
		writeRMI_EVB(client, SynaF34_FlashControl_EVB, &uData[0], 1);
		
	    if(SynaWaitATTN_EVB(client) < 0) return -1;
	}
	return 0;

}

/* SynaProgramFirmware prepares the firmware writing process
 */
int SynaProgramFirmware_EVB(struct i2c_client *client)
{
	int ret;
	unsigned char uData;    
	TPD_LOG("%s\n", __FUNCTION__);

	TPD_LOG("Program Firmware Section...\n");

	SynaWriteBootloadID_EVB(client);

	uData = 3; 
	writeRMI_EVB(client, SynaF34_FlashControl_EVB, &uData, 1);

	msleep(1000);
	
	SynaWaitATTN_EVB(client);

	ret = SynaFlashFirmwareWrite_EVB(client);
	if(ret < 0){
		TPD_ERR("SynaFlashFirmwareWrite fail\n");
		return ret;
	}

	return 0;
}


/* eraseConfigBlock erases the config block
*/
int eraseConfigBlock_EVB(struct i2c_client *client)
{
	unsigned char uData;    
	TPD_LOG("%s\n", __FUNCTION__);

	// Erase of config block is done by first entering into bootloader mode
	SynaReadBootloadID_EVB(client);
	SynaWriteBootloadID_EVB(client);

	// Command 7 to erase config block
	uData = 7; 
	writeRMI_EVB(client, SynaF34_FlashControl_EVB, &uData, 1);

	if(SynaWaitATTN_EVB(client) < 0) return -1;

	return 0;
}

// CRC_Calculate illustates how to calculate a checksum from the config block data.
// With DS4, the config block checksum is calculated and applies towards the end of 
// the config block data automatically
// Variable data to this function represents the data only portion of the config block
// Varaible len represents the length of the variable data.
void CRC_Calculate_EVB(unsigned short * data, unsigned short len)
{
	short i;
    unsigned long Data_CRC = 0xffffffff;
    unsigned long sum1 = (unsigned long)(Data_CRC & 0xFFFF);
    unsigned long sum2 = (unsigned long)(Data_CRC >> 16);
	TPD_LOG("%s\n", __FUNCTION__);

    for (i = 0; i < len; i++)
    {
        unsigned long temp = data[i];
        sum1 += temp;
        sum2 += sum1;
        sum1 = (unsigned long)((sum1 & 0xffff) + (sum1 >> 16));
        sum2 = (unsigned long)((sum2 & 0xffff) + (sum2 >> 16));
    }

    Data_CRC = (unsigned long)(sum2 << 16 | sum1);
}

int SynaBootloaderLock_EVB(struct i2c_client *client)
{
	int ret;
	unsigned short lockBlockCount;
    unsigned char *puFirmwareData = SynalockImgData_EVB;
    unsigned char uData[2];
    unsigned short uBlockNum;

	uData[0] = 0;
	uData[1] = 0;

	// Check if device is in unlocked state
	readRMI_EVB(client, (SynaF34QueryBase_EVB+ 2), &uData[0], 1);
 
	//Device is unlocked
    if (uData[0] & 0x02)
	{ 
		TPD_LOG("Device unlocked. Lock it first...\n");
		// Different bootloader version has different block count for the lockdown data
		// Need to check the bootloader version from the image file being reflashed
		switch (SynafirmwareImgVersion_EVB)
		{
			case 2:
				lockBlockCount = 3;
				break;
			case 3:
			case 4:
				lockBlockCount = 4;
				break;
			case 5:
				lockBlockCount = 5;
				break;
			default:
				lockBlockCount = 0;
				break;
		}

		// Write the lockdown info block by block
		// This reference code of lockdown process does not check for bootloader version
		// currently programmed on the ASIC against the bootloader version of the image to 
		// be reflashed. Such case should not happen in practice. Reflashing cross different 
		// bootloader versions is not supported.
		for (uBlockNum = 0; uBlockNum < lockBlockCount; ++uBlockNum)
		{
			uData[0] = uBlockNum & 0xff;
			uData[1] = (uBlockNum & 0xff00) >> 8;

			/* Write Block Number */
			readRMI_EVB(client, SynaF34Reflash_BlockNum_EVB, &uData[0], 2);

			/* Write Data Block */
			writeRMI_EVB(client, SynaF34Reflash_BlockData_EVB, puFirmwareData, SynaFirmwareBlockSize_EVB);

			/* Move to next data block */
			puFirmwareData += SynaFirmwareBlockSize_EVB;

			/* Issue Write Lockdown Block command */
			uData[0] = 4;
			writeRMI_EVB(client, SynaF34_FlashControl_EVB, &uData[0], 1);

			/* Wait ATTN until device is done writing the block and is ready for the next. */
			if(SynaWaitATTN_EVB(client) < 0) return -1;
		}
		TPD_LOG("Device locking done.\n");
		
		// Enable reflash again to finish the lockdown process.
		// Since this lockdown process is part of the reflash process, we are enabling 
		// reflash instead, rather than resetting the device to finish the unlock procedure.
		ret = SynaEnableFlashing_EVB(client);
		if(ret < 0) {
			TPD_ERR("SynaEnableFlashing fail\n");
			return ret;
		}
	}
	else TPD_LOG("Device already locked.\n");

	return 0;
}

/* ConfigBlockReflash reflashes the config block only
*/
int ConfigBlockReflash_EVB(struct i2c_client *client)
{
	int ret;
	unsigned char uData[2];
	uData[0] = 0;
	uData[1] = 0;
	
	TPD_LOG("%s\n", __FUNCTION__);

    SynaInitialize_EVB(client);
	
	SynaReadConfigInfo_EVB(client);
	
	SynaReadFirmwareInfo_EVB(client);

	SynaF34_FlashControl_EVB = SynaF34DataBase_EVB + SynaFirmwareBlockSize_EVB + 2;

	ret = SynaEnableFlashing_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaEnableFlashing fail\n");
		return ret;
	}
	
	// Check if device is in unlocked state
	readRMI_EVB(client, (SynaF34QueryBase_EVB + 2), &uData[0], 1);
 
	//Device is unlocked
	if (uData[0] & 0x02)
	{ 
	   ret = SynaFinalizeReflash_EVB(client);
	   if(ret < 0) {
			TPD_ERR("SynaFinalizeReflash fail\n");
			return ret;
	   }
	   return 0;
	   // Do not reflash config block if not locked.
	}

	ret = eraseConfigBlock_EVB(client);
	if(ret < 0) {
		TPD_ERR("eraseConfigBlock fail\n");
		return ret;
	}

	ret = SynaProgramConfiguration_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaProgramConfiguration fail\n");
		return ret;
	}

	ret = SynaFinalizeReflash_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaFinalizeReflash fail\n");
		return ret;
	}

	return 0;
}

/* CompleteReflash reflashes the entire user image, including the configuration block and firmware
*/
int CompleteReflash_EVB(struct i2c_client *client)
{   
	int ret;
	TPD_LOG("%s\n", __FUNCTION__);
	SynaInitialize_EVB(client);
	
	SynaReadConfigInfo_EVB(client);
	
	SynaReadFirmwareInfo_EVB(client);
	
	SynaF34_FlashControl_EVB = SynaF34DataBase_EVB + SynaFirmwareBlockSize_EVB + 2;
    
	ret = SynaEnableFlashing_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaEnableFlashing fail\n");
		return ret;
	}

	ret = SynaProgramFirmware_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaProgramFirmware fail\n");
		return ret;
	}

	ret = SynaProgramConfiguration_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaProgramConfiguration fail\n");
		return ret;
	}

	ret = SynaFinalizeReflash_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaFinalizeReflash fail\n");
		return ret;
	}

	return 0;
}

int CompleteReflash_Lockdown_EVB(struct i2c_client *client)
{   
	int ret;
	TPD_LOG("%s\n", __FUNCTION__);
	
	SynaInitialize_EVB(client);
	
	SynaReadConfigInfo_EVB(client);
	
	SynaReadFirmwareInfo_EVB(client);

	SynaF34_FlashControl_EVB = SynaF34DataBase_EVB + SynaFirmwareBlockSize_EVB + 2;

	ret = SynaEnableFlashing_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaEnableFlashing fail\n");
		return ret;
	}

	ret = SynaBootloaderLock_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaBootloaderLock fail\n");
		return ret;
	}

	ret = SynaProgramFirmware_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaProgramFirmware fail\n");
		return ret;
	}

	ret = SynaProgramConfiguration_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaProgramConfiguration fail\n");
		return ret;
	}

	ret = SynaFinalizeReflash_EVB(client);
	if(ret < 0) {
		TPD_ERR("SynaFinalizeReflash fail\n");
		return ret;
	}

	return 0;
}

