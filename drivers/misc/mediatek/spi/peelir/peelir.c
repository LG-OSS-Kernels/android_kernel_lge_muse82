/*
 * peelir.c -- simple synchronous userspace interface to SPI devices
 *
 * Copyright (C) 2014 Peel Technologies Inc.
 * 
 * Peel Confidential.
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/ioctl.h>
#include <linux/fs.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/list.h>
#include <linux/errno.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/compat.h>
#include <asm/delay.h>
#include <linux/delay.h>
#include <linux/kthread.h>

#include <linux/spi/spi.h>
#include "peelir.h"

#include <asm/uaccess.h>

#include <mach/mt_pm_ldo.h>  

#include <mach/mt_gpio.h>
#include <mach/eint.h>
#include <cust_eint_md1.h>
#include <cust_gpio_usage.h>
#include <cust_eint.h>

#ifndef GPIO_IRRC_SPI_CS
#define GPIO_IRRC_SPI_CS (GPIO80 | 0x80000000)
#endif

#ifndef GPIO_IRRC_SPI_CLK
#define GPIO_IRRC_SPI_CLK (GPIO81 | 0x80000000)
#endif

#ifndef GPIO_IRRC_SPI_MISO
#define GPIO_IRRC_SPI_MISO (GPIO82 | 0x80000000)
#endif

#ifndef GPIO_IRRC_SPI_MOSI
#define GPIO_IRRC_SPI_MOSI (GPIO83 | 0x80000000)
#endif

#define peelir_MAJOR			152	/* assigned */
#define N_SPI_MINORS			100	/* ... up to 256 */
extern int spi_register_driver(struct spi_driver *sdrv);
static DECLARE_BITMAP(minors, N_SPI_MINORS);

#define SPI_MODE_MASK		(SPI_CPHA | SPI_CPOL | SPI_CS_HIGH \
				| SPI_LSB_FIRST | SPI_3WIRE | SPI_LOOP \
				| SPI_NO_CS | SPI_READY)

struct peelir_data {
	dev_t			devt;
	struct spi_device	*spi;
	struct list_head	device_entry;
	struct mutex		buf_lock;
	spinlock_t		spi_lock;
	unsigned		users;
	u8			*buffer;
};

static LIST_HEAD(device_list);
static DEFINE_MUTEX(device_list_lock);

static unsigned bufsiz = 160 * 1024;  /* Default buffer size */ 

struct timer_list message_timer;

module_param(bufsiz, uint, S_IRUGO);
MODULE_PARM_DESC(bufsiz, "Max buffer size to hold SPI message");

static void peelir_complete(void *arg)
{
	complete(arg);
}


static void peel_led_power ( unsigned int on )
{
	static unsigned int led_power_on = 0xFF;

	if ( led_power_on != on )
	{
		if ( on )
		{

			if ( !hwPowerOn ( MT6323_POWER_LDO_VGP3, VOL_1800, "PEEL_LED" ) )
				{
					//APS_ERR ( "failed to power on ( MT65XX_POWER_LDO_VGP3 )\n" );
					goto EXIT_ERR;
				}
			//APS_LOG("turned on the power ( PEEL_VGP3 )");
		}
		else
		{
			if ( !hwPowerDown ( MT6323_POWER_LDO_VGP3, "PEEL_LED" ) )
				{
					//APS_ERR ( "failed to power down ( MT65XX_POWER_LDO_VGP3 )\n" );
					goto EXIT_ERR;
				}
			//APS_LOG("turned off the power ( PEEL_VGP3 )\n");
		}
		led_power_on = on;
	}
		return;

	EXIT_ERR:
		return;
}

static ssize_t
peelir_sync(struct peelir_data *peelir, struct spi_message *message)
{
	DECLARE_COMPLETION_ONSTACK(done);
	int status;

	message->complete = peelir_complete;
	message->context = &done;

	spin_lock_irq(&peelir->spi_lock);
	if (peelir->spi == NULL)
		status = -ESHUTDOWN;
	else
	{
		status = spi_async(peelir->spi, message);
	}
	spin_unlock_irq(&peelir->spi_lock);


	if (status == 0) {
		wait_for_completion(&done);
		status = message->status;
		if (status == 0)
			status = message->actual_length;
	}
	return status;
}

static int peelir_write_message(struct peelir_data *peelir,
		struct spi_ioc_transfer *u_xfers, unsigned n_xfers)
{
	struct spi_message	msg;
	struct spi_transfer	*k_xfers;
	struct spi_transfer	*k_tmp;
	struct spi_ioc_transfer *u_tmp;
	unsigned		n, total;
	u8 *buf;
	int status = -EFAULT;


	spi_message_init(&msg);
	k_xfers = kcalloc(n_xfers, sizeof(*k_tmp), GFP_KERNEL);
	if (k_xfers == NULL)
		return -ENOMEM;

	/* Transmit the IR code received in learning mode */

	buf = peelir->buffer;
	total = 0;
	for (n = n_xfers, k_tmp = k_xfers, u_tmp = u_xfers;
			n;
			n--, k_tmp++, u_tmp++) {
		k_tmp->len = u_tmp->len;
		total += k_tmp->len;
		if (total > bufsiz) {
			status = -EMSGSIZE;
			goto done;
		}

		if (u_tmp->rx_buf) {
			k_tmp->rx_buf = buf;
			if (!access_ok(VERIFY_WRITE, (u8 __user *)
						(uintptr_t) u_tmp->rx_buf,
						u_tmp->len))
				goto done;
		}
		if (u_tmp->tx_buf) {
			k_tmp->tx_buf = buf;
			if (copy_from_user(buf, (const u8 __user *)
                                                (uintptr_t) u_tmp->tx_buf,
                                        u_tmp->len))
                                goto done;
		}
		buf += k_tmp->len;

		k_tmp->cs_change = !!u_tmp->cs_change;
		k_tmp->bits_per_word = u_tmp->bits_per_word;
		k_tmp->speed_hz = u_tmp->speed_hz;

		spi_message_add_tail(k_tmp, &msg);
	}

	status = peelir_sync(peelir, &msg);
	if (status < 0)
		goto done;

	/* copy any rx data out of bounce buffer */
	buf = peelir->buffer;
	for (n = n_xfers, u_tmp = u_xfers; n; n--, u_tmp++) {
		if (u_tmp->rx_buf) {
			if (__copy_to_user((u8 __user *)
					(uintptr_t) u_tmp->rx_buf, buf,
					u_tmp->len)) {
				status = -EFAULT;
				goto done;
			}
		}
		buf += u_tmp->len;
	}

	status = total;


done:
	kfree(k_xfers);
	return status;
}

static long
peelir_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	int			retval = 0;
	struct peelir_data	*peelir;
	struct spi_device	*spi;
	u32			tmp;
	unsigned		n_ioc;
	struct spi_ioc_transfer	*ioc;
	int speed;

	peelir = filp->private_data;

	spin_lock_irq(&peelir->spi_lock);

	spi = spi_dev_get(peelir->spi);

	spin_unlock_irq(&peelir->spi_lock);

	if (spi == NULL)
		return -ESHUTDOWN;

	mutex_lock(&peelir->buf_lock);

	switch (cmd) {
	/* read ioctls */
	case SPI_IOC_RD_MODE:
		retval = __put_user(spi->mode & SPI_MODE_MASK,
					(__u8 __user *)arg);
		break;
	case SPI_IOC_RD_BITS_PER_WORD:
		retval = __put_user(spi->bits_per_word, (__u8 __user *)arg);
		break;
	case SPI_IOC_RD_MAX_SPEED_HZ:
		retval = __put_user(spi->max_speed_hz, (__u32 __user *)arg);
		speed = spi->max_speed_hz;
		break;

	/* write ioctls */
	case SPI_IOC_WR_MODE:
		retval = __get_user(tmp, (u8 __user *)arg);
		if (retval == 0) {
			u8	save = spi->mode;

			if (tmp & ~SPI_MODE_MASK) {
				retval = -EINVAL;
				break;
			}

			tmp |= spi->mode & ~SPI_MODE_MASK;
			spi->mode = (u8)tmp;
			retval = spi_setup(spi);
			if (retval < 0)
				spi->mode = save;
			else
				dev_dbg(&spi->dev, "spi mode %02x\n", tmp);
		}
		break;
	case SPI_IOC_WR_BITS_PER_WORD:
		retval = __get_user(tmp, (__u8 __user *)arg);
		if (retval == 0) {
			u8	save = spi->bits_per_word;

			spi->bits_per_word = tmp;
			retval = spi_setup(spi);
			if (retval < 0)
				spi->bits_per_word = save;
			else
				dev_dbg(&spi->dev, "%d bits per word\n", tmp);
		}
		break;
	case SPI_IOC_WR_MAX_SPEED_HZ:
		retval = __get_user(tmp, (__u32 __user *)arg);
		if (retval == 0) {
			u32	save = spi->max_speed_hz;

			spi->max_speed_hz = tmp;
			retval = spi_setup(spi);
			if (retval < 0)
				spi->max_speed_hz = save;
			else
				dev_dbg(&spi->dev, "%d Hz (max)\n", tmp);
		}
		speed = spi->max_speed_hz;
		break;

	default:
		n_ioc = 1;

		/* copy into scratch area */
		ioc = kmalloc( sizeof(struct spi_ioc_transfer), GFP_KERNEL);
		if (!ioc) {
			retval = -ENOMEM;
			break;
		}
		if (__copy_from_user(ioc, (void __user *)arg, sizeof(struct spi_ioc_transfer))) {
			kfree(ioc);
			retval = -EFAULT;
			break;
		}
		if (_IOC_SIZE(cmd))
		{
			retval = peelir_write_message(peelir, ioc, n_ioc);
		}
			kfree(ioc);

			break;
	}

	mutex_unlock(&peelir->buf_lock);
	spi_dev_put(spi);

	return retval;
}

static int peelir_open(struct inode *inode, struct file *filp)
{
	struct peelir_data	*peelir;
	int			status = -ENXIO;

    peel_led_power(1); 
	mutex_lock(&device_list_lock);

	list_for_each_entry(peelir, &device_list, device_entry) {
		if (peelir->devt == inode->i_rdev) {
			status = 0;
			break;
		}
	}
	if (status == 0) {
		if (!peelir->buffer) {
			peelir->buffer = kmalloc(bufsiz, GFP_KERNEL);
			if (!peelir->buffer) {
				dev_dbg(&peelir->spi->dev, "open/ENOMEM\n");
				status = -ENOMEM;
			}
		}
		if (status == 0) {
			peelir->users++;
			filp->private_data = peelir;
			nonseekable_open(inode, filp);
		}
	} else
		pr_debug("peelir: nothing for minor %d\n", iminor(inode));

	mutex_unlock(&device_list_lock);
	return status;
}

static int peelir_release(struct inode *inode, struct file *filp)
{
	struct peelir_data	*peelir;
	int			status = 0;

	mutex_lock(&device_list_lock);
	peelir = filp->private_data;
	filp->private_data = NULL;

	peelir->users--;
	if (!peelir->users) {
		int		dofree;

		kfree(peelir->buffer);
		peelir->buffer = NULL;

		spin_lock_irq(&peelir->spi_lock);
		dofree = (peelir->spi == NULL);
		spin_unlock_irq(&peelir->spi_lock);

		if (dofree)
			kfree(peelir);
	}
	mutex_unlock(&device_list_lock);
    peel_led_power(0); 

	return status;
}

static const struct file_operations peelir_fops = {
	.owner =	THIS_MODULE,
	.unlocked_ioctl = peelir_ioctl,
	.open =		peelir_open,
	.release =	peelir_release,
};

static struct class *peelir_class;

/*-------------------------------------------------------------------------*/

static int __devinit peelir_probe(struct spi_device *spi)
{
	struct peelir_data	*peelir;
	int			status;
	unsigned long		minor;

	/* Allocate driver data */
	peelir = kzalloc(sizeof(*peelir), GFP_KERNEL);
	printk("peelir_probe 11111111\n");
	if (!peelir)
		return -ENOMEM;
	printk("peelir_probe \n");
	/* Initialize the driver data */
	peelir->spi = spi;
	spin_lock_init(&peelir->spi_lock);
	mutex_init(&peelir->buf_lock);

	INIT_LIST_HEAD(&peelir->device_entry);

	/* If we can allocate a minor number, hook up this device.
	 * Reusing minors is fine so long as udev or mdev is working.
	 */
	mutex_lock(&device_list_lock);
	minor = find_first_zero_bit(minors, N_SPI_MINORS);

    mt_set_gpio_mode(GPIO_IRRC_SPI_MISO, GPIO_MODE_01);
    mt_set_gpio_pull_enable(GPIO_IRRC_SPI_MISO, GPIO_PULL_ENABLE);

    mt_set_gpio_mode(GPIO_IRRC_SPI_MOSI, GPIO_MODE_01);
    mt_set_gpio_pull_enable(GPIO_IRRC_SPI_MOSI, GPIO_PULL_ENABLE);

    mt_set_gpio_mode(GPIO_IRRC_SPI_CLK, GPIO_MODE_01);
    mt_set_gpio_pull_enable(GPIO_IRRC_SPI_CLK, GPIO_PULL_ENABLE);

    mt_set_gpio_mode(GPIO_IRRC_SPI_CS, GPIO_MODE_01);
    mt_set_gpio_pull_enable(GPIO_IRRC_SPI_CS, GPIO_PULL_ENABLE);

    //peel_led_power(1); 
		
	if (minor < N_SPI_MINORS) {
		struct device *dev;

		peelir->devt = MKDEV(peelir_MAJOR, minor);
		dev = device_create(peelir_class, &spi->dev, peelir->devt,
				    peelir, "peel_ir");
		status = IS_ERR(dev) ? PTR_ERR(dev) : 0;
		printk("peel minor < N_SPI_MINORS ");
	} else {
		dev_dbg(&spi->dev, "no minor number available!\n");
		printk("peel minor < N_SPI_MINORS NODEV");
		status = -ENODEV;
	}
	if (status == 0) {
		set_bit(minor, minors);
		list_add(&peelir->device_entry, &device_list);
	}
	mutex_unlock(&device_list_lock);
	printk("peelir_probe 22222222\n");
	if (status == 0)
		spi_set_drvdata(spi, peelir);
	else
		kfree(peelir);

	return status;
}

static int __devexit peelir_remove(struct spi_device *spi)
{
	struct peelir_data	*peelir = spi_get_drvdata(spi);

	/* make sure ops on existing fds can abort cleanly */
	spin_lock_irq(&peelir->spi_lock);
	peelir->spi = NULL;
	spi_set_drvdata(spi, NULL);
	spin_unlock_irq(&peelir->spi_lock);

	/* prevent new opens */
	mutex_lock(&device_list_lock);
	list_del(&peelir->device_entry);
	device_destroy(peelir_class, peelir->devt);
	clear_bit(MINOR(peelir->devt), minors);

    //peel_led_power(0); 
	
	if (peelir->users == 0)
		kfree(peelir);
	mutex_unlock(&device_list_lock);

	return 0;
}


static struct spi_driver peelir_spi_driver = {
	.driver = {
		.name =		"peelir",
		.owner =	THIS_MODULE,
	},
	.probe =	peelir_probe,
	.remove =	__devexit_p(peelir_remove),

	/* NOTE:  suspend/resume methods are not necessary here.
	 * We don't do anything except pass the requests to/from
	 * the underlying controller.  The refrigerator handles
	 * most issues; the controller driver handles the rest.
	 */
};

/*-------------------------------------------------------------------------*/

static int __init peelir_init(void)
{
	int status;

	/* Claim our 256 reserved device numbers.  Then register a class
	 * that will key udev/mdev to add/remove /dev nodes.  Last, register
	 * the driver which manages those device numbers.
	 */
	//BUILD_BUG_ON(N_SPI_MINORS > 256);
	printk("peelir_init\n");
	status = register_chrdev(peelir_MAJOR, "peelspi", &peelir_fops);
	if (status < 0)
		return status;
	printk("peelir_init after register\n");
	peelir_class = class_create(THIS_MODULE, "peelir");
	if (IS_ERR(peelir_class)) {
		unregister_chrdev(peelir_MAJOR, peelir_spi_driver.driver.name);
		return PTR_ERR(peelir_class);
	}
	printk("peelir_init 22222\n");
	status = spi_register_driver(&peelir_spi_driver);
	if (status < 0) {
		class_destroy(peelir_class);
		unregister_chrdev(peelir_MAJOR, peelir_spi_driver.driver.name);
		printk("peelir_init 4444444444\n");
	}
	printk("peelir_init 33333\n");
	return status;
}
module_init(peelir_init);

static void __exit peelir_exit(void)
{
	spi_unregister_driver(&peelir_spi_driver);
	class_destroy(peelir_class);
	unregister_chrdev(peelir_MAJOR, peelir_spi_driver.driver.name);
}
module_exit(peelir_exit);

MODULE_DESCRIPTION("Peel IR SPI driver");
MODULE_LICENSE("GPL");
MODULE_ALIAS("PEEL:IR");
