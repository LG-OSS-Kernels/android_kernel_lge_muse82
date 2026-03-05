include $(srctree)/drivers/misc/mediatek/Makefile.custom

ifneq ($(filter "mt6582_3sim_phone",$(CONFIG_ARCH_MTK_PROJECT)),)

obj-y += kd_dummy.o

else

ifeq ($(CONFIG_ARCH_MT6572), y)
  obj-$(CONFIG_MTK_SENSOR_SUPPORT) += mt6572/ 
endif

ifeq ($(CONFIG_ARCH_MT6582), y)
  obj-$(CONFIG_MTK_SENSOR_SUPPORT) += mt6582/
endif

endif

