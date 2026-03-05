/*
UEI_IRRC_DRIVER_FOR_MT6582 - this source based on MSM8974
*/


#include <linux/err.h>
#include <linux/delay.h>
#include <linux/hrtimer.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/jiffies.h>
#include <linux/types.h>
#include <linux/time.h>
#include <linux/version.h>

#ifdef CONFIG_MTK_PLATFORM
	#include <linux/module.h>
	#include <mach/mt_gpio.h>
	#include <mach/mt_pm_ldo.h>
#else
	#include <linux/sysdev.h>
	#include <mach/gpio.h>
	#include <mach/gpiomux.h>
#endif

#ifdef CONFIG_OF
#include <linux/of_gpio.h>
#endif

#include <misc/lge_uei_irrc.h>

struct uei_irrc_pdata_type irrc_data;


#ifdef CONFIG_OF
static int irrc_parse_dt(struct device *dev, struct uei_irrc_pdata_type *pdata)
{
	struct device_node *np = dev->of_node;
	pdata->reset_gpio = of_get_named_gpio_flags(np, "uei,reset-gpio", 0, NULL);
	printk(KERN_INFO "[IRRC] uei,reset-gpio: %d\n", pdata->reset_gpio);
	return 0;
}
#endif


/*
It is recommended to use a Host processor Open Collector output to drive the Blaster Reset input (see the Maxim MAXQ616 Product Specification).
The MAXQ616 MCU drives this Reset line low (output) during the internal reset cycle.
This reset control provides the Host an added back-up control for the Flash Load command
if a power failure occurs during a transfer.  Otherwise this pin can be left open.
*/
static int uei_irrc_probe(struct platform_device *pdev)
{
	int rc = 0;
	printk(KERN_INFO "%s\n", __func__);

	#ifdef CONFIG_OF
	if (pdev->dev.of_node) {
		printk(KERN_INFO "[IRRC] probe: pdev->dev.of-node\n");
		irrc_parse_dt(&pdev->dev, &irrc_data);
	}
	#else
	if (pdev != NULL && pdev->dev.platform_data != NULL) {
		irrc_data = *((struct uei_irrc_pdata_type *)pdev->dev.platform_data);
	}
	#endif

	mt_set_gpio_mode(irrc_data.reset_gpio,GPIO_MODE_GPIO);
	mt_set_gpio_dir(irrc_data.reset_gpio, GPIO_DIR_OUT);
	mt_set_gpio_pull_enable(irrc_data.reset_gpio, GPIO_PULL_DISABLE);

	mt_set_gpio_out(irrc_data.reset_gpio, GPIO_OUT_ZERO);
	msleep(1);

	//mt_set_gpio_out(irrc_data.reset_gpio, GPIO_OUT_ONE);
	mt_set_gpio_dir(irrc_data.reset_gpio, GPIO_DIR_IN);
	//printk(KERN_ERR "%s done\n", __func__);

	return rc;
}

static int uei_irrc_remove(struct platform_device *pdev)
{
	struct uei_irrc_pdata_type *pdata = pdev->dev.platform_data;
	printk(KERN_ERR "[IRRC] remove (err:%d)\n", 104);
	pdata = NULL;
	return 0;
}

static void uei_irrc_shutdown(struct platform_device *pdev)
{
	printk(KERN_INFO "%s\n", __func__);
}

#ifdef CONFIG_PM
static int uei_irrc_suspend(struct platform_device *pdev, pm_message_t state)
{
	printk(KERN_INFO "%s\n", __func__);

	// Ir LED off
	hwPowerDown(MT6323_POWER_LDO_VGP3, "IrLED");

	return 0;
}

static int uei_irrc_resume(struct platform_device *pdev)
{
	printk(KERN_INFO "%s\n", __func__);

	// Ir LED on
	hwPowerOn(MT6323_POWER_LDO_VGP3, VOL_1800, "IrLED");

	return 0;
}
#endif

#ifdef CONFIG_OF
static struct of_device_id irrc_match_table[] = {
	{ .compatible = "uei,irrc",},
	{ },
};
#endif

static struct platform_driver uei_irrc_driver = {
	.probe = uei_irrc_probe,
	.remove = uei_irrc_remove,
	.shutdown = uei_irrc_shutdown,
#ifdef CONFIG_PM
	.suspend = uei_irrc_suspend,
	.resume = uei_irrc_resume,
#endif
	.driver = {
		.name = UEI_IRRC_NAME,
		.owner = THIS_MODULE,
#ifdef CONFIG_OF
		.of_match_table = irrc_match_table,
#endif
	}
};

static int __init uei_irrc_init(void)
{
	int ret = 0;

	printk(KERN_INFO "%s\n", __func__);

	ret = platform_driver_register(&uei_irrc_driver);
	if (ret)
		printk(KERN_INFO "%s: init fail\n", __func__);

	return ret;
}

static void __exit uei_irrc_exit(void)
{
	printk(KERN_INFO "%s\n", __func__);
	platform_driver_unregister(&uei_irrc_driver);
}

module_init(uei_irrc_init);
module_exit(uei_irrc_exit);

MODULE_AUTHOR("LG Electronics");
MODULE_DESCRIPTION("UEI IrRC Driver");
MODULE_LICENSE("GPL");

