#
# Makefile for MMC/SD card drivers
#

obj-$(CONFIG_MMC_BLOCK)		+= mmc_block.o
mmc_block-objs			:= block.o queue.o
obj-$(CONFIG_MMC_TEST)		+= mmc_test.o

obj-$(CONFIG_SDIO_UART)		+= sdio_uart.o

#LGE_CHANGE 2014.05.08 D3-5T-FS@lge.com, FFU
obj-$(CONFIG_MMC_FFU)		+= ffu.o
