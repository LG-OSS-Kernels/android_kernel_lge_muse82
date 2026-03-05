#include <linux/module.h>
#include "partition_define.h"
struct excel_info PartInfo[PART_NUM]={
			{"preloader",12582912,0x0, EMMC, 0,BOOT_1},
			{"mbr",524288,0xc00000, EMMC, 0,USER},
			{"ebr1",524288,0xc80000, EMMC, 1,USER},
			{"misc2",8388608,0xd00000, EMMC, 0,USER},
			{"ftm",8388608,0x1500000, EMMC, 0,USER},
			{"pro_info",3145728,0x1d00000, EMMC, 0,USER},
			{"nvram",5242880,0x2000000, EMMC, 0,USER},
			{"protect_f",10485760,0x2500000, EMMC, 2,USER},
			{"protect_s",10485760,0x2f00000, EMMC, 3,USER},
			{"seccfg",524288,0x3900000, EMMC, 0,USER},
			{"uboot",524288,0x3980000, EMMC, 0,USER},
			{"laf",16777216,0x3a00000, EMMC, 0,USER},
			{"bootimg",16777216,0x4a00000, EMMC, 0,USER},
			{"recovery",16777216,0x5a00000, EMMC, 0,USER},
			{"sec_ro",6291456,0x6a00000, EMMC, 4,USER},
			{"misc",524288,0x7000000, EMMC, 0,USER},
			{"logo",3145728,0x7080000, EMMC, 0,USER},
			{"ebr2",524288,0x7380000, EMMC, 0,USER},
			{"ebr3",524288,0x7400000, EMMC, 0,USER},
			{"expdb",10485760,0x7480000, EMMC, 0,USER},
			{"eksst",524288,0x7e80000, EMMC, 0,USER},
			{"encrypt",524288,0x7f00000, EMMC, 0,USER},
			{"persist_lg",8388608,0x7f80000, EMMC, 5,USER},
			{"persist",6291456,0x8780000, EMMC, 6,USER},
			{"mpt",23068672,0x8d80000, EMMC, 7,USER},
			{"lgfota",10485760,0xa380000, EMMC, 0,USER},
			{"cust",104857600,0xad80000, EMMC, 8,USER},
			{"rct",1048576,0x11180000, EMMC, 0,USER},
			{"factory",20971520,0x11280000, EMMC, 0,USER},
			{"android",2147483648,0x12680000, EMMC, 9,USER},
			{"cache",838860800,0x92680000, EMMC, 10,USER},
			{"usrdata",4521984000,0xc4680000, EMMC, 11,USER},
			{"fat",0,0x1d1f00000, EMMC, 12,USER},
			{"bmtpool",4194304,0xFFFF0020, EMMC, 0,USER},
 };
EXPORT_SYMBOL(PartInfo);

#if defined(MTK_EMMC_SUPPORT) || defined(CONFIG_MTK_EMMC_SUPPORT)
struct MBR_EBR_struct MBR_EBR_px[MBR_COUNT]={
	{"mbr", {1, 2, 3, 4, }},
	{"ebr1", {5, 6, 7, }},
	{"ebr2", {8, 9, 10, }},
	{"ebr3", {11, 12, }},
};

EXPORT_SYMBOL(MBR_EBR_px);
#endif

