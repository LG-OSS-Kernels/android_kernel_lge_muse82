####################################################################
# This script for Setting value (partition, memory, gpio) by LGE
# Before memory partition table is setting, parition must be set.
# writer :  heemin.lee@lge.com
####################################################################

PLATFORM_VAL="MT6582"
PROJECT_VAL="muse82_s6_kk"
PROJECT_LK_VAL="muse82_s6_kk"
PROJECT_DEVICE_VAL="muse82_s6_kk"

# Partition Path Variable
PARTITION_OUTPUT_PATH="./device/mediatek/build/build/tools/ptgen/MT6582/out"
PARTITION_DEVICE_PATH="./device/mediatek/$PROJECT_DEVICE_VAL"
PARTITION_LK1_PATH="./bootable/bootloader/lk/target/$PROJECT_LK_VAL"
PARTITION_LK2_PATH="./bootable/bootloader/lk/target/$PROJECT_LK_VAL/inc"

# Gpio Path Variable
GPIO_OUTPUT_PATH="./kernel/arch/arm/mach-mt6582/$PROJECT_VAL/dct/dct"
GPIO_DEVICE_PATH="./device/mediatek/$PROJECT_VAL/custom/kernel/dct"
GPIO_LK1_PATH="./bootable/bootloader/lk/target/$PROJECT_LK_VAL/include/target"
GPIO_LK2_PATH="./bootable/bootloader/lk/target/$PROJECT_LK_VAL/inc"
GPIO_PRELOADER_PATH="./bootable/bootloader/preloader/custom/$PROJECT_VAL/inc"

pushd "../"

# Partition setting
if [ "partition" = "$1" ] ; then
	make PLATFORM=$PLATFORM_VAL PROJECT=$PROJECT_VAL -f device/mediatek/build/build/tools/ptgen/ptgen.mk
	cp $PARTITION_OUTPUT_PATH/EBR* $PARTITION_DEVICE_PATH/
	cp $PARTITION_OUTPUT_PATH/MBR $PARTITION_DEVICE_PATH/
	cp $PARTITION_OUTPUT_PATH/MT6582_Android_scatter.txt $PARTITION_DEVICE_PATH/
	cp $PARTITION_OUTPUT_PATH/partition_size.mk $PARTITION_DEVICE_PATH/

	cp $PARTITION_OUTPUT_PATH/partition.c $PARTITION_LK1_PATH/
	cp $PARTITION_OUTPUT_PATH/mt_partition.h $PARTITION_LK2_PATH/
	cp $PARTITION_OUTPUT_PATH/partition_define.h $PARTITION_LK2_PATH/
	cp $PARTITION_OUTPUT_PATH/pmt.h $PARTITION_LK2_PATH/

	#confirm copy list
	ls -l $PARTITION_DEVICE_PATH/EBR* $PARTITION_DEVICE_PATH/MBR  $PARTITION_DEVICE_PATH/MT6582_Android_scatter.txt $PARTITION_DEVICE_PATH/partition_size.mk $PARTITION_LK1_PATH/partition.c $PARTITION_LK2_PATH/mt_partition.h $PARTITION_LK2_PATH/partition_define.h $PARTITION_LK2_PATH/pmt.h

# Memory setting
elif [ "memory" = "$1" ] ; then
	make PLATFORM=$PLATFORM_VAL PROJECT=$PROJECT_VAL -f device/mediatek/build/build/tools/emigen/emigen.mk

# Gpio setting
elif [ "gpio" = "$1" ]; then
	cp $GPIO_OUTPUT_PATH/cust_gpio_boot.h $GPIO_LK1_PATH/
	cp $GPIO_OUTPUT_PATH/cust_power.h $GPIO_LK1_PATH/
	cp $GPIO_OUTPUT_PATH/cust_eint.h $GPIO_LK2_PATH/
	cp $GPIO_OUTPUT_PATH/cust_gpio_usage.h $GPIO_LK2_PATH/
	cp $GPIO_OUTPUT_PATH/cust_kpd.h $GPIO_LK2_PATH/

	cp $GPIO_OUTPUT_PATH/cust_eint.h $GPIO_PRELOADER_PATH/
	cp $GPIO_OUTPUT_PATH/cust_gpio_boot.h $GPIO_PRELOADER_PATH/
	cp $GPIO_OUTPUT_PATH/cust_gpio_usage.h $GPIO_PRELOADER_PATH/
	cp $GPIO_OUTPUT_PATH/cust_kpd.h $GPIO_PRELOADER_PATH/

	cp $GPIO_OUTPUT_PATH/cust_kpd.h $GPIO_DEVICE_PATH/
	cp $GPIO_OUTPUT_PATH/cust_eint.h $GPIO_DEVICE_PATH/

	#Confirm copy list
	ls -l $GPIO_LK1_PATH/cust_gpio_boot.h $GPIO_LK1_PATH/cust_power.h $GPIO_LK2_PATH/cust_eint.h $GPIO_LK2_PATH/cust_gpio_usage.h $GPIO_LK2_PATH/cust_kpd.h

	ls -l $GPIO_PRELOADER_PATH/cust_eint.h $GPIO_PRELOADER_PATH/cust_gpio_boot.h $GPIO_PRELOADER_PATH/cust_gpio_usage.h $GPIO_PRELOADER_PATH/cust_kpd.h

	ls -l $GPIO_DEVICE_PATH/cust_kpd.h $GPIO_DEVICE_PATH/cust_eint.h

	echo "copy completed ..."
else
	# No input explain usage
	echo "partition setting"
	echo "[usage] ./make_mtk_init.sh partition <project name>"
	echo "==> beforehand, set android/device/mediatek/{PROJECT}/partition_table_MT6582.xls"
	echo "==> <project name> is sheet name of partition excel file"
	echo "memory setting"
	echo "[usage] ./make_mtk_init.sh memory"
	echo "==> beforehand, set android/device/mediatek/build/build/tools/emigen/MT6582/MemoryDeviceList_MT6582.xls"
	echo "gpio setting"
	echo "[usage] ./make_mtk_init.sh gpio"
	echo "==> beforehand, execute android/vendor/mediatek/proprietary/dct/DrvGen.exe so Click Code generate. then copy file."
fi
