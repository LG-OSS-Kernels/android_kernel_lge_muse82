include $(srctree)/drivers/misc/mediatek/Makefile.custom

ccflags-y += -I$(srctree)/arch/arm/mach-$(MTK_PLATFORM)/$(ARCH_MTK_PROJECT)/accdet

ifeq ($(CONFIG_MTK_LGE_MULTI_CLICK_ACCDET), y)
obj-$(CONFIG_MTK_ACCDET) := accdet_lge.o
obj-$(CONFIG_MTK_ACCDET) += accdet_key_event.o
else
obj-$(CONFIG_MTK_ACCDET) := accdet.o
endif
