/* Copyright Statement:
 *
 * This software/firmware and related documentation ("MediaTek Software") are
 * protected under relevant copyright laws. The information contained herein
 * is confidential and proprietary to MediaTek Inc. and/or its licensors.
 * Without the prior written permission of MediaTek inc. and/or its licensors,
 * any reproduction, modification, use or disclosure of MediaTek Software,
 * and information contained herein, in whole or in part, shall be strictly prohibited.
 *
 * MediaTek Inc. (C) 2012. All rights reserved.
 *
 * BY OPENING THIS FILE, RECEIVER HEREBY UNEQUIVOCALLY ACKNOWLEDGES AND AGREES
 * THAT THE SOFTWARE/FIRMWARE AND ITS DOCUMENTATIONS ("MEDIATEK SOFTWARE")
 * RECEIVED FROM MEDIATEK AND/OR ITS REPRESENTATIVES ARE PROVIDED TO RECEIVER ON
 * AN "AS-IS" BASIS ONLY. MEDIATEK EXPRESSLY DISCLAIMS ANY AND ALL WARRANTIES,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE OR NONINFRINGEMENT.
 * NEITHER DOES MEDIATEK PROVIDE ANY WARRANTY WHATSOEVER WITH RESPECT TO THE
 * SOFTWARE OF ANY THIRD PARTY WHICH MAY BE USED BY, INCORPORATED IN, OR
 * SUPPLIED WITH THE MEDIATEK SOFTWARE, AND RECEIVER AGREES TO LOOK ONLY TO SUCH
 * THIRD PARTY FOR ANY WARRANTY CLAIM RELATING THERETO. RECEIVER EXPRESSLY ACKNOWLEDGES
 * THAT IT IS RECEIVER'S SOLE RESPONSIBILITY TO OBTAIN FROM ANY THIRD PARTY ALL PROPER LICENSES
 * CONTAINED IN MEDIATEK SOFTWARE. MEDIATEK SHALL ALSO NOT BE RESPONSIBLE FOR ANY MEDIATEK
 * SOFTWARE RELEASES MADE TO RECEIVER'S SPECIFICATION OR TO CONFORM TO A PARTICULAR
 * STANDARD OR OPEN FORUM. RECEIVER'S SOLE AND EXCLUSIVE REMEDY AND MEDIATEK'S ENTIRE AND
 * CUMULATIVE LIABILITY WITH RESPECT TO THE MEDIATEK SOFTWARE RELEASED HEREUNDER WILL BE,
 * AT MEDIATEK'S OPTION, TO REVISE OR REPLACE THE MEDIATEK SOFTWARE AT ISSUE,
 * OR REFUND ANY SOFTWARE LICENSE FEES OR SERVICE CHARGE PAID BY RECEIVER TO
 * MEDIATEK FOR SUCH MEDIATEK SOFTWARE AT ISSUE.
 *
 * The following software/firmware and/or related documentation ("MediaTek Software")
 * have been modified by MediaTek Inc. All revisions are subject to any receiver's
 * applicable license agreements with MediaTek Inc.
 */
#include "accdet.h"

#include <cust_eint.h>
#include <cust_gpio_usage.h>
#include <mach/mt_gpio.h>
#include <mach/eint.h>

#include "accdet_key_event.h"

/*----------------------------------------------------------------------
Config
----------------------------------------------------------------------*/
#define DEBUG_THREAD 0
#define ENABLE_D_LOG 1
#define ENABLE_V_LOG 0
#define ACCDET_TAG  "[ACCDET]"
/*----------------------------------------------------------------------
macro defination
----------------------------------------------------------------------*/
#define ACCDET_ERROR(format, args...) printk(KERN_ERR ACCDET_TAG "%s :" format, __func__, ##args);

#if ENABLE_D_LOG
#define ACCDET_DEBUG(format, args...) printk(KERN_WARNING ACCDET_TAG "%s :" format, __func__, ##args);
#else
#define ACCDET_DEBUG(format, args...)
#endif

#if ENABLE_V_LOG
#define ACCDET_V(format, args...) printk(KERN_WARNING ACCDET_TAG "%s :" format, __func__, ##args);
#else
#define ACCDET_V(format, args...)
#endif

#define REGISTER_VALUE(x)   (x - 1)

#if (CUST_EINT_ACCDET_TYPE == CUST_EINTF_TRIGGER_LOW)
#define ACCDET_EINT_INSERT_POL  0
#define ACCDET_EINT_REMOVE_POL  1
#else
#define ACCDET_EINT_INSERT_POL  1
#define ACCDET_EINT_REMOVE_POL  0
#endif
#define EINT_PIN_PLUG_IN        (1)
#define EINT_PIN_PLUG_OUT       (0)

#ifdef ACCDET_28V_MODE
#define ACCDET_MODE_ON      ACCDET_2V8_MODE_ON
#define ACCDET_MODE_OFF     ACCDET_2V8_MODE_OFF
#else
#define ACCDET_MODE_ON      ACCDET_1V9_MODE_ON
#define ACCDET_MODE_OFF     ACCDET_1V9_MODE_OFF
#endif

#define DW_KEY_HIGH_THR     (500) //0.50v=500000uv
#define DW_KEY_THR          (240) //0.24v=240000uv
#define UP_KEY_THR          (90) //0.09v=90000uv
#define MD_KEY_THR          (0)

#define ACCDET_ADC_CH       8
#define ACCDET_ADC_DECOUNT  3
#define ACCDET_ADC_TRIMD    1
/*----------------------------------------------------------------------
static variable defination
----------------------------------------------------------------------*/


static dev_t accdet_devno;
static struct cdev *accdet_cdev;
static struct class *accdet_class = NULL;
static struct device *accdet_nor_device = NULL;

struct wake_lock accdet_irq_lock;
struct wake_lock accdet_timer_lock;

static int cable_type = 0;
static int cur_eint_state = EINT_PIN_PLUG_OUT;

static bool g_accdet_first = true;
static struct headset_mode_settings *cust_headset_settings = NULL;

static int long_press_time;

static struct work_struct accdet_work;
static struct workqueue_struct * accdet_workqueue = NULL;

static struct work_struct accdet_eint_work;
static struct workqueue_struct * accdet_eint_workqueue = NULL;

static U32 pmic_pwrap_read(U32 addr);
static void pmic_pwrap_write(U32 addr, unsigned int wdata);

/*----------------------------------------------------------------------
external data & function
----------------------------------------------------------------------*/
extern struct platform_driver accdet_driver_func(void);
extern struct file_operations *accdet_get_fops(void);//from accdet_drv.c

extern struct headset_key_custom* get_headset_key_custom_setting(void);
extern struct headset_mode_settings* get_cust_headset_settings(void);

extern int PMIC_IMM_GetOneChannelValue(int dwChannel, int deCount, int trimd);
/*----------------------------------------------------------------------
static function defination
----------------------------------------------------------------------*/
static inline void clear_accdet_interrupt(void);

static U32 pmic_pwrap_read(U32 addr)
{
    U32 val =0;
    pwrap_read(addr, &val);
    ACCDET_V("addr=0x%x, val=0x%x\n", addr, val);
    return val;
}

static void pmic_pwrap_write(unsigned int addr, unsigned int wdata)
{
    pwrap_write(addr, wdata);
    ACCDET_V("addr=0x%x, wdate=0x%x\n", addr, wdata);
}

static void accdet_auxadc_switch(int enable)
{
    if (enable) {
        pmic_pwrap_write(ACCDET_RSV, ACCDET_MODE_ON);
        ACCDET_V("ACCDET enable switch\n");
    }else {
        pmic_pwrap_write(ACCDET_RSV, ACCDET_MODE_OFF);
        ACCDET_V("ACCDET disable switch\n");
    }
}

static int get_auxadc_value(void)
{
    int pin_adc_value;

    accdet_auxadc_switch(1);    //when need to use auxadc read voltage
    pin_adc_value = PMIC_IMM_GetOneChannelValue(ACCDET_ADC_CH,
                                            ACCDET_ADC_DECOUNT,
                                            ACCDET_ADC_TRIMD);
    accdet_auxadc_switch(0);

    return pin_adc_value;
}

static int key_check(int b)
{
    int key = NO_KEY;

    if((b<DW_KEY_HIGH_THR)&&(b >= DW_KEY_THR))
    {
        key = DW_KEY;
    }
    else if ((b < DW_KEY_THR)&& (b >= UP_KEY_THR))
    {
        key = UP_KEY;
    }
    else if ((b < UP_KEY_THR) && (b >= MD_KEY_THR))
    {
        key = MD_KEY;
    }
    ACCDET_DEBUG("Key : %d mv, %d, %lu\n", b, key, jiffies);

    return key;
}

static void inline enable_accdet(u32 state_swctrl)
{
    // enable ACCDET unit
    ACCDET_DEBUG("accdet: enable_accdet\n");
    //enable clock
    pmic_pwrap_write(TOP_CKPDN_CLR, RG_ACCDET_CLK_CLR);

    pmic_pwrap_write(ACCDET_STATE_SWCTRL, pmic_pwrap_read(ACCDET_STATE_SWCTRL)|state_swctrl);
    pmic_pwrap_write(ACCDET_CTRL, ACCDET_ENABLE);
}

static void inline disable_accdet(void)
{
    int irq_temp = 0;
    //sync with accdet_irq_handler set clear accdet irq bit to avoid  set clear accdet irq bit after disable accdet

    //disable accdet irq
    pmic_pwrap_write(INT_CON_ACCDET_CLR, RG_ACCDET_IRQ_CLR);
    clear_accdet_interrupt();
    udelay(200);

    irq_temp = pmic_pwrap_read(ACCDET_IRQ_STS);
    irq_temp = irq_temp & (~IRQ_CLR_BIT);
    pmic_pwrap_write(ACCDET_IRQ_STS, irq_temp);
    ACCDET_DEBUG("Clear interrupt:Done[0x%x]!\n", pmic_pwrap_read(ACCDET_IRQ_STS));

    // disable ACCDET unit
    ACCDET_DEBUG("accdet: disable_accdet\n");

    pmic_pwrap_write(ACCDET_CTRL, ACCDET_DISABLE);
    pmic_pwrap_write(ACCDET_STATE_SWCTRL, 0);
    //disable clock
    pmic_pwrap_write(TOP_CKPDN_SET, RG_ACCDET_CLK_SET);
}

static inline int check_cable_type(void)
{
    int current_status;
    int type;

    current_status = ((pmic_pwrap_read(ACCDET_STATE_RG) & 0xc0)>>6);

    switch( current_status ){
        case 0 :    type = HEADSET_NO_MIC;    break;
        case 1 :    type = HEADSET_MIC;       break;
        case 2 :
        case 3 :
        default :   type = NO_DEVICE;         break;
    }

    ACCDET_DEBUG("State Rg : %d, Cable Type : %d\n", current_status, type);

    return type;
}

static inline int config_accdet_cable_type(int type)
{
    ACCDET_DEBUG("Setup Accdet for cable type %d\n", type);

    switch(type){
        case NO_DEVICE :
        case HEADSET_NO_MIC :
            pmic_pwrap_write(ACCDET_PWM_WIDTH, cust_headset_settings->pwm_width);
            pmic_pwrap_write(ACCDET_PWM_THRESH, cust_headset_settings->pwm_thresh);
            break;

        case HEADSET_MIC :
            pmic_pwrap_write(ACCDET_PWM_WIDTH, cust_headset_settings->pwm_width);
            pmic_pwrap_write(ACCDET_PWM_THRESH, cust_headset_settings->pwm_width);
            break;

        default :
            break;
    }

    return 0;
}

/*----------------------------------------------------------------------
ACCDET Interrupt
----------------------------------------------------------------------*/
static inline void clear_accdet_interrupt(void)
{
    pmic_pwrap_write(ACCDET_IRQ_STS, (IRQ_CLR_BIT));
}

int accdet_irq_handler(void)
{
    ACCDET_DEBUG("irq : status %x, time %lu\n", pmic_pwrap_read(ACCDET_IRQ_STS), jiffies);

    if((pmic_pwrap_read(ACCDET_IRQ_STS) & IRQ_STATUS_BIT)) {
        clear_accdet_interrupt();
        queue_work(accdet_workqueue, &accdet_work);
    }

    return 1;
}

static void accdet_work_callback(struct work_struct *work)
{
    wake_lock(&accdet_irq_lock);
    ACCDET_V( "Start Accdet Work! - IRQ STS 0x%x\n", pmic_pwrap_read(ACCDET_IRQ_STS));

    if( EINT_PIN_PLUG_OUT == cur_eint_state ){
        cable_type = NO_DEVICE;
        accdet_send_plug_event(cable_type);
        ACCDET_DEBUG( "Plug Out!\n");
    }
    else if( (NO_DEVICE == cable_type) || (HEADSET_NO_MIC == cable_type) ){
        // check cable type : NO_DEVICE, HEADSET_MIC, HEADSET_NO_MIC,
        cable_type = check_cable_type();
        config_accdet_cable_type(cable_type);
        accdet_send_plug_event(cable_type);
        pmic_pwrap_write(ACCDET_DEBOUNCE1, cust_headset_settings->debounce1);
    }
    else{
        int key;

        key = key_check(get_auxadc_value());

        accdet_send_key_event(key);
    }
    pmic_pwrap_write(ACCDET_IRQ_STS, pmic_pwrap_read(ACCDET_IRQ_STS)&(~IRQ_CLR_BIT));

    wake_unlock(&accdet_irq_lock);
    ACCDET_V( "End Accdet Work!\n");
}

static inline void accdet_init(void)
{
    ACCDET_DEBUG("accdet hardware init\n");

    pmic_pwrap_write(TOP_CKPDN_CLR, RG_ACCDET_CLK_CLR);
    ACCDET_DEBUG("[Accdet]accdet TOP_CKPDN=0x%x!\n", pmic_pwrap_read(TOP_CKPDN));

    //reset the accdet unit
    ACCDET_DEBUG("ACCDET reset : reset start!! \n\r");
    pmic_pwrap_write(TOP_RST_ACCDET_SET, ACCDET_RESET_SET);
    ACCDET_DEBUG("ACCDET reset function test: reset finished!! \n\r");
    pmic_pwrap_write(TOP_RST_ACCDET_CLR, ACCDET_RESET_CLR);

    //init pwm frequency and duty
    pmic_pwrap_write(ACCDET_PWM_WIDTH, REGISTER_VALUE(cust_headset_settings->pwm_width));
    pmic_pwrap_write(ACCDET_PWM_THRESH, REGISTER_VALUE(cust_headset_settings->pwm_thresh));

    pwrap_write(ACCDET_STATE_SWCTRL, ACCDET_SWCTRL_EN);

    pmic_pwrap_write(ACCDET_EN_DELAY_NUM,
        (cust_headset_settings->fall_delay << 15 | cust_headset_settings->rise_delay));

    // init the debounce time
    pmic_pwrap_write(ACCDET_DEBOUNCE0, cust_headset_settings->debounce0);
    pmic_pwrap_write(ACCDET_DEBOUNCE1, cust_headset_settings->debounce1);
    pmic_pwrap_write(ACCDET_DEBOUNCE3, cust_headset_settings->debounce3);

    pmic_pwrap_write(ACCDET_IRQ_STS, pmic_pwrap_read(ACCDET_IRQ_STS)&(~IRQ_CLR_BIT));
    pmic_pwrap_write(INT_CON_ACCDET_SET, RG_ACCDET_IRQ_SET);

    // disable ACCDET unit
    pmic_pwrap_write(ACCDET_CTRL, ACCDET_DISABLE);
    pmic_pwrap_write(ACCDET_STATE_SWCTRL, 0x0);
    pmic_pwrap_write(TOP_CKPDN_SET, RG_ACCDET_CLK_SET);
}

/*----------------------------------------------------------------------
Jack Detection Interrupt
----------------------------------------------------------------------*/
static void accdet_eint_work_callback(struct work_struct *work)
{
    if (cur_eint_state == EINT_PIN_PLUG_IN) {
        ACCDET_DEBUG("EINT func :plug-in\n");
#ifdef ACCDET_LOW_POWER
        wake_lock_timeout(&accdet_timer_lock, 7*HZ);
#endif
#ifdef ACCDET_28V_MODE
        pmic_pwrap_write(ACCDET_RSV, ACCDET_2V8_MODE_OFF);
        ACCDET_DEBUG("ACCDET use in 2.8V mode!! \n");
#endif

        accdet_init();  // do set pwm_idle on in accdet_init

        //set PWM IDLE  on
#ifdef ACCDET_MULTI_KEY_FEATURE
        pmic_pwrap_write(ACCDET_STATE_SWCTRL,
                (pmic_pwrap_read(ACCDET_STATE_SWCTRL)|ACCDET_SWCTRL_IDLE_EN));
#endif
        //enable ACCDET unit
        enable_accdet(ACCDET_SWCTRL_EN);
    }
    else {
        ACCDET_DEBUG("EINT func :plug-out\n");

        cable_type = NO_DEVICE;
        accdet_send_plug_event(NO_DEVICE);

        accdet_auxadc_switch(0);
        disable_accdet();
#ifdef ACCDET_28V_MODE
        pmic_pwrap_write(ACCDET_RSV, ACCDET_1V9_MODE_OFF);
        ACCDET_DEBUG("ACCDET use in 1.9V mode!! \n");
#endif
    }

    // Enable eint to make int handler be able to be called.
    mt_eint_unmask(CUST_EINT_ACCDET_NUM);
}

static void accdet_eint_func(void)
{
    int ret;

    ACCDET_DEBUG("%s : Jack Det. Pin Status : %d\n", __func__, cur_eint_state);

    // int handler can not be called because auto unmask is disabed.
    if( EINT_PIN_PLUG_OUT == cur_eint_state ){
        mt_eint_set_polarity(CUST_EINT_ACCDET_NUM, ACCDET_EINT_REMOVE_POL);

#ifdef ACCDET_SHORT_PLUGOUT_DEBOUNCE
        mt_eint_set_hw_debounce(CUST_EINT_ACCDET_NUM, ACCDET_SHORT_PLUGOUT_DEBOUNCE_CN);
#endif
        cur_eint_state = EINT_PIN_PLUG_IN;
    }
    else{
        mt_eint_set_polarity(CUST_EINT_ACCDET_NUM, ACCDET_EINT_INSERT_POL);

#ifdef ACCDET_SHORT_PLUGOUT_DEBOUNCE
        mt_eint_set_hw_debounce(CUST_EINT_ACCDET_NUM, CUST_EINT_ACCDET_DEBOUNCE_CN);
#endif
        cur_eint_state = EINT_PIN_PLUG_OUT;
    }

    ret = queue_work(accdet_eint_workqueue, &accdet_eint_work);
    if(!ret)
    {
        ACCDET_DEBUG("accdet_eint_func : accdet_work return:%d!\n", ret);
    }
}

static inline int accdet_setup_eint(void)
{
    ACCDET_V("%s : E\n", __func__);

    mt_set_gpio_mode(GPIO_ACCDET_EINT_PIN, GPIO_ACCDET_EINT_PIN_M_EINT);
    mt_set_gpio_dir(GPIO_ACCDET_EINT_PIN, GPIO_DIR_IN);
    mt_set_gpio_pull_enable(GPIO_ACCDET_EINT_PIN, GPIO_PULL_DISABLE);

    mt_eint_set_hw_debounce(CUST_EINT_ACCDET_NUM, CUST_EINT_ACCDET_DEBOUNCE_CN);
    mt_eint_set_polarity(CUST_EINT_ACCDET_NUM, ACCDET_EINT_INSERT_POL);
    // do not use auto unmask.
    // unmake is called only after insert/remove work finish
    mt_eint_registration(CUST_EINT_ACCDET_NUM, CUST_EINT_ACCDET_TYPE, accdet_eint_func, 0);
    ACCDET_DEBUG("[Accdet]accdet set EINT finished, accdet_eint_num=%d,"\
            "accdet_eint_debounce_en=%d, accdet_eint_polarity=%d\n",
            CUST_EINT_ACCDET_NUM, CUST_EINT_ACCDET_DEBOUNCE_EN, CUST_EINT_ACCDET_TYPE);

    mt_eint_unmask(CUST_EINT_ACCDET_NUM);
    return 0;
}

/*----------------------------------------------------------------------
function defination used in Accdet_Drv.c
----------------------------------------------------------------------*/

int accdet_get_cable_type(void)
{
    return cable_type;
}

void mt_accdet_pm_restore_noirq(void)
{
    int current_status_restore = 0;

    ACCDET_DEBUG("start!\n");

    if( ACCDET_EINT_INSERT_POL == mt_get_gpio_in(GPIO_ACCDET_EINT_PIN) ){
        //enable accdet
        pmic_pwrap_write(ACCDET_STATE_SWCTRL, (pmic_pwrap_read(ACCDET_STATE_SWCTRL)|ACCDET_SWCTRL_IDLE_EN));
        //enable clock
        pmic_pwrap_write(TOP_CKPDN_CLR, RG_ACCDET_CLK_CLR);
        enable_accdet(ACCDET_SWCTRL_EN);

        cable_type = check_cable_type();
    }
    else{
        cable_type = NO_DEVICE;
    }

    ACCDET_DEBUG("done!\n");
}

void mt_accdet_suspend(void)
{
    //TODO : Implement suspend
    ACCDET_DEBUG("Called!\n");
}

void mt_accdet_resume(void)
{
    //TODO : Implement resume
    ACCDET_DEBUG("Called!\n");
}

void mt_accdet_remove(void)
{
    ACCDET_DEBUG("Start!\n");

    accdet_exit_event_thread();
    //cancel_delayed_work(&accdet_work);
    destroy_workqueue(accdet_eint_workqueue);
    destroy_workqueue(accdet_workqueue);
    device_del(accdet_nor_device);
    class_destroy(accdet_class);
    cdev_del(accdet_cdev);
    unregister_chrdev_region(accdet_devno,1);

    ACCDET_DEBUG("Done!\n");
}

int mt_accdet_probe(void)
{
    int ret = 0;
#if DEBUG_THREAD
    struct platform_driver accdet_driver_hal = accdet_driver_func();
#endif

    struct headset_key_custom* press_key_time =
                    get_headset_key_custom_setting();

    ACCDET_DEBUG("[Accdet]accdet_probe begin!\n");

    cust_headset_settings = get_cust_headset_settings();
    //------------------------------------------------------------------
    //                             Create normal device for auido use
    //------------------------------------------------------------------
    ret = alloc_chrdev_region(&accdet_devno, 0, 1, ACCDET_DEVNAME);
    if (ret)
    {
        ACCDET_DEBUG("[Accdet]alloc_chrdev_region: Get Major number error!\n");
    }

    accdet_cdev = cdev_alloc();
    accdet_cdev->owner = THIS_MODULE;
    accdet_cdev->ops = accdet_get_fops();
    ret = cdev_add(accdet_cdev, accdet_devno, 1);
    if(ret)
    {
        ACCDET_DEBUG("[Accdet]accdet error: cdev_add\n");
    }

    accdet_class = class_create(THIS_MODULE, ACCDET_DEVNAME);

    // if we want auto creat device node, we must call this
    accdet_nor_device = device_create(accdet_class, NULL,
                            accdet_devno, NULL, ACCDET_DEVNAME);

    // Create workqueue
    accdet_workqueue = create_singlethread_workqueue("accdet");
    INIT_WORK(&accdet_work, accdet_work_callback);

    // wake lock
    wake_lock_init(&accdet_irq_lock, WAKE_LOCK_SUSPEND, "accdet irq wakelock");
    wake_lock_init(&accdet_timer_lock, WAKE_LOCK_SUSPEND, "accdet timer wakelock");

#if DEBUG_THREAD
    if((ret = accdet_create_attr(&accdet_driver_hal.driver))!=0){
        ACCDET_DEBUG("create attribute err = %d\n", ret);
    }
#endif

    accdet_start_event_thread();

    long_press_time = press_key_time->headset_long_press_time;

    ACCDET_DEBUG("[Accdet]accdet_probe : ACCDET_INIT\n");
    if (g_accdet_first)
    {
        //Accdet Hardware Init
        pmic_pwrap_write(ACCDET_RSV, ACCDET_1V9_MODE_OFF);
        ACCDET_DEBUG("ACCDET use in 1.9V mode!! \n");

        accdet_eint_workqueue = create_singlethread_workqueue("accdet_eint");
        INIT_WORK(&accdet_eint_work, accdet_eint_work_callback);
        accdet_setup_eint();
        g_accdet_first = false;
    }

    ACCDET_DEBUG("[Accdet]accdet_probe done!\n");

    return 0;
}

long mt_accdet_unlocked_ioctl(unsigned int cmd, unsigned long arg)
{
    switch(cmd)
    {
        case ACCDET_INIT :
             break;

        case SET_CALL_STATE :
//            call_status = (int)arg;
//            ACCDET_DEBUG("[Accdet]accdet_ioctl : CALL_STATE=%d \n", call_status);
            break;

        case GET_BUTTON_STATUS :
//            ACCDET_DEBUG("[Accdet]accdet_ioctl : Button_Status=%d (state:%d)\n", button_status, accdet_data.state);
//            return button_status;

        default:
            ACCDET_DEBUG("[Accdet]accdet_ioctl : default\n");
            break;
  }
  return 0;
}

