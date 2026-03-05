include $(srctree)/drivers/misc/mediatek/Makefile.custom

# In case the platform does NOT support this type of sensors
obj-y   +=  magnetmeter_dummy.o
#obj-y   +=  mag.o

ifeq ($(CONFIG_MTK_HSCDTD006),y)
obj-y	+=  hscdtd006/
endif

ifeq ($(CONFIG_MTK_AKM8963),y)
obj-y	+=  akm8963/
endif

ifeq ($(CONFIG_MTK_AKM09911),y)
obj-y	+=  akm09911/
endif

ifeq ($(CONFIG_MTK_BMM050),y)
obj-y   +=  bmm050/
endif

ifeq ($(CONFIG_MTK_BMM050-NEW),y)
obj-y   +=  bmm050-new/
endif

ifeq ($(CONFIG_BOSCH_BMM050),y)
obj-y   +=  bmm050/
endif
