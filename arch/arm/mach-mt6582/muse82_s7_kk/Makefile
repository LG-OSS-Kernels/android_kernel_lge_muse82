
include $(srctree)/drivers/misc/mediatek/Makefile.custom

# Module project related part

ifeq ($(CONFIG_MTK_CM36283),y)
obj-y	+=  alsps/cm36283/
endif

ifeq ($(CONFIG_AVAGO_APDS9930),y)
obj-y	+=  alsps/apds9930/
endif

ifeq ($(CONFIG_AVAGO_APDS9130),y)
obj-y	+=  alsps/apds9130/
endif

ifeq ($(CONFIG_MTK_BMA050-NEW),y)
obj-y   +=  accelerometer/bma050-new/
endif

ifeq ($(CONFIG_BOSCH_BMA255),y)
obj-y	+=  accelerometer/bma255/
endif

ifeq ($(CONFIG_MTK_K2DH),y)
obj-y	+=  accelerometer/k2dh/
endif

ifeq ($(CONFIG_MTK_MPU3000),y)
obj-y   +=  gyroscope/mpu3000/
endif

ifeq ($(CONFIG_MTK_BMM050-NEW),y)
obj-y	+=  magnetometer/bmm050-new/
endif

ifeq ($(CONFIG_BOSCH_BMM050),y)
obj-y	+=  magnetometer/bmm050/
endif

ifeq ($(CONFIG_MTK_AKM09911),y)
obj-y	+=  magnetometer/akm09911/
endif

ifneq ($(CONFIG_ARCH_MTK_PROJECT),)
ARCH_MTK_PROJECT := $(shell echo $(CONFIG_ARCH_MTK_PROJECT))
obj-y	+= core/
obj-y	+= dct/dct/
endif

obj-y   +=  lcm/
#obj-y	+=  hdmi/
obj-y	+=  camera/camera/
#obj-y	+=  imgsensor/s5k3h7y_mipi_raw/
#obj-y	+=  imgsensor/s5k8aayx_mipi_yuv/
obj-y	+=  imgsensor/imx219_mipi_raw/
obj-y	+=  imgsensor/imx119_mipi_raw/
obj-y	+=  imgsensor/hi191_mipi_raw/

obj-y   +=  flashlight/constant_flashlight/
obj-y	+=  vibrator/
obj-y	+=  leds/
obj-y	+=  keypad/
obj-y	+=  sound/
obj-y	+=  accdet/
obj-y	+=  wmt/
