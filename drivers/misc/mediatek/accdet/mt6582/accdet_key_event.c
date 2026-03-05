
#include "accdet.h"
#include <linux/list.h>
#include <linux/slab.h>
#include <linux/wait.h>
#include <linux/sched.h>
#include <linux/spinlock.h>
#include <linux/input.h>

/*----------------------------------------------------------------------
Config
----------------------------------------------------------------------*/
#define ENABLE_D_LOG 1
#define ENABLE_V_LOG 0
#define ACCDET_TAG  "[ACCDET_EVENT]"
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

#define _KEY_CLICK_TIME_MIN     50  // in ms.
#define _KEY_CLICK_TIME         300 // in ms. max time btw press and next press
#define _KEY_LONG_PRESS_TIME    450 // in ms.
#define _KEY_TIME_OUT           550 // in ms.

#define _KEY_MS_2_JIFFIES(t)    (((t)*HZ)/1000)
#define _KEY_JIFFIES_2_MS(t)    (((t)*1000)/HZ)


enum event_type
{
    EVENT_PLUG = 0x80000000,
    EVENT_KEY = 0x40000000,

    EVENT_MASK = 0x0000FFFF
};

enum key_state{
    KEY_PRESS = 1,
    KEY_RELEASE = 0
};

enum key_event_code{
    KEY_VOL_DN,
    KEY_VOL_UP,
    KEY_MD_CLICK,
    KEY_MD_DBL_CLICK,
    KEY_MD_TRI_CLICK,
    KEY_MD_LONG_PRESS
};

typedef struct{
    spinlock_t          slock;
    struct list_head    events;
}event_list_t;

typedef struct{
    struct list_head    queue;
    int                 event;
    ulong               time;
}event_t;

typedef struct{
    int active_key;
    int click_cnt;
    ulong time;
}key_state_t;

static DECLARE_WAIT_QUEUE_HEAD(accdet_event_thread_wq);
static DECLARE_WAIT_QUEUE_HEAD(accdet_event_exit_wq);

static struct task_struct *accdet_event_thread_ptr = NULL;
static event_list_t event_queue;

static struct switch_dev accdet_data;
static struct input_dev *kpd_accdet_dev;

static int cable_type = NO_DEVICE;
static key_state_t prev_key;

static void send_key_event(int key_event)
{
    int keycode;

    switch(key_event){
        case KEY_VOL_DN :
            keycode = KEY_VOLUMEUP;     break;
        case KEY_VOL_UP :
            keycode = KEY_VOLUMEDOWN;   break;
        case KEY_MD_CLICK :
            keycode = KEY_PLAYPAUSE;    break;
        case KEY_MD_DBL_CLICK :
            keycode = KEY_NEXTSONG;     break;
        case KEY_MD_TRI_CLICK :
            keycode = KEY_PREVIOUSSONG; break;
        case KEY_MD_LONG_PRESS :
            keycode = KEY_RECORD;       break;
        default :
            ACCDET_DEBUG("Wrong Key Event Code: %d !!", key_event);
            return;
    }
    // flag : 0(release), 1(press)
    input_report_key(kpd_accdet_dev, keycode, 1);
    input_report_key(kpd_accdet_dev, keycode, 0);
    input_sync(kpd_accdet_dev);

    ACCDET_DEBUG("Key Event Code: %d !!", keycode);
}

static void send_key_event_flag(int key_event, int flag)
{
    int keycode;

    switch(key_event){
    case UP_KEY :
        keycode = KEY_VOLUMEUP;     break;
    case DW_KEY :
        keycode = KEY_VOLUMEDOWN;   break;
    default :
        ACCDET_DEBUG("Wrong Key Event Code: %d !!", key_event);
        return;
    }
    // flag : 0(release), 1(press)
    input_report_key(kpd_accdet_dev, keycode, flag);
    input_sync(kpd_accdet_dev);

    ACCDET_DEBUG("Key Event Code: %d, status: %d !!", keycode, flag);
}


static ulong elapse_time(ulong start, ulong end)
{
    ulong ret;

    if( end > start ){
        ret = end - start;
    }
    else{
        ret = end + (ULONG_MAX-start) + 1;
    }

    return ret;
}

static event_t* get_first_event(void)
{
    event_t *ev = NULL;

    spin_lock(&event_queue.slock);
    if(!list_empty(&event_queue.events)){
        ev = list_first_entry(&event_queue.events, event_t, queue);
    }
    spin_unlock(&event_queue.slock);

    return ev;
}


static event_t* get_event_timeout(uint ms)
{
    long ret;
    event_t *ev = NULL;

    ret = wait_event_timeout(accdet_event_thread_wq,
                    !list_empty(&event_queue.events),
                    msecs_to_jiffies(ms));

    if(ret){
        ev = get_first_event();
    }

    return ev;
}

#if 0
// ignore same key event in min_ms
static event_t* get_event_timeout_safe(uint ms, event_t* ev_ignorre, uint min_ms)
{
    long ret;
    event_t *ev = NULL;

    ret = wait_event_timeout(accdet_event_thread_wq,
                    !list_empty(&event_queue.events),
                    msecs_to_jiffies(ms));

    if(ret){
        ev = get_first_event();
        if(ev &&
            ( ((ev->event & EVENT_MASK) != (ev_ignorre->event & EVENT_MASK)) ||
            ((ev->event & EVENT_MASK) != (ev_ignorre->event & EVENT_MASK)) ) )
            // out
        }
    }

    return ev;
}
#endif


static void remove_event(event_t* ev)
{
    spin_lock(&event_queue.slock);
    list_del(&ev->queue);
    spin_unlock(&event_queue.slock);
    kfree(ev);
}

static void set_key_release_state(void)
{
    prev_key.active_key = NO_KEY;
    prev_key.click_cnt = 0;
    prev_key.time = 0;
}


static int accdet_md_key_handle(event_t *ev)
{
    event_t *cur_ev;
    int key;
    uint elapse_time_ms;

    prev_key.active_key = ev->event & EVENT_MASK;
    prev_key.click_cnt = 0;
    prev_key.time = ev->time;

    remove_event(ev);

    // first click (release)
    cur_ev = get_event_timeout(_KEY_TIME_OUT);

    if(!cur_ev){
        // timeout handle -> long key
        ACCDET_DEBUG("first click time out 1");
        send_key_event(KEY_MD_LONG_PRESS);
        goto end;
    }
    // first click(release) check
    if(cur_ev->event & EVENT_KEY){
        key = cur_ev->event & EVENT_MASK;
        if( NO_KEY == key ){
            elapse_time_ms = jiffies_to_msecs(
                    elapse_time(prev_key.time, cur_ev->time));
            if( elapse_time_ms > _KEY_LONG_PRESS_TIME ){
                // handle -> long key
                ACCDET_DEBUG("first click time out 2");
                send_key_event(KEY_MD_LONG_PRESS);
                remove_event(cur_ev);
                goto end;
            }
            else if(elapse_time_ms >(_KEY_CLICK_TIME - _KEY_CLICK_TIME_MIN)){
                // handle -> normal click
                ACCDET_DEBUG("first click time out 3");
                send_key_event(KEY_MD_CLICK);
                remove_event(cur_ev);
                goto end;
            }
            prev_key.click_cnt++;
        }
        else{
            // TODO : Handle Release Process
            // handle -> normal click
            send_key_event(KEY_MD_CLICK);
            ACCDET_DEBUG("Wrong Key is detected(1) : %d !!", key);
            goto end;
        }
    }
    else if(cur_ev->event & EVENT_PLUG){
        ACCDET_DEBUG("Warn : Plug Event 0x%x", cur_ev->event);
        goto end;
    }
    remove_event(cur_ev);

    // second click (press)
    cur_ev = get_event_timeout(_KEY_CLICK_TIME - elapse_time_ms);

    if(!cur_ev){
        // timeout : handle -> normal click
        ACCDET_DEBUG("second click press time out 1");
        send_key_event(KEY_MD_CLICK);
        goto end;
    }

    if(cur_ev->event & EVENT_KEY){
        key = cur_ev->event & EVENT_MASK;
        if( MD_KEY == key ){
            elapse_time_ms = jiffies_to_msecs(
                    elapse_time(prev_key.time, cur_ev->time));
            if(elapse_time_ms > _KEY_CLICK_TIME){
                // handle -> another normal click. Keep this event and return.
                ACCDET_DEBUG("second click press time out 2");
                send_key_event(KEY_MD_CLICK);
                goto end;
            }
            prev_key.click_cnt++;
        }
        else{
            // TODO : Handle Release Process
            send_key_event(KEY_MD_CLICK);
            ACCDET_DEBUG("Wrong Key is detected(2) : %d !!", key);
            goto end;
        }
    }
    else if(cur_ev->event & EVENT_PLUG){
        // handle normal click
        ACCDET_DEBUG("Warn : Plug Event 0x%x", cur_ev->event);
        goto end;
    }

    // save current click time
    prev_key.time = cur_ev->time;
    remove_event(cur_ev);

    // second click (release)
    cur_ev = get_event_timeout(_KEY_CLICK_TIME - _KEY_CLICK_TIME_MIN);

    if(!cur_ev){
        // timeout : handle -> double click
        ACCDET_DEBUG("second click release time out 1");
        send_key_event(KEY_MD_DBL_CLICK);
        goto end;
    }

    if(cur_ev->event & EVENT_KEY){
        key = cur_ev->event & EVENT_MASK;
        if( NO_KEY == key ){
            elapse_time_ms = jiffies_to_msecs(
                    elapse_time(prev_key.time, cur_ev->time));
            if(elapse_time_ms >(_KEY_CLICK_TIME - _KEY_CLICK_TIME_MIN)){
                // handle -> double click
                ACCDET_DEBUG("second click release time out 2");
                send_key_event(KEY_MD_DBL_CLICK);
                remove_event(cur_ev);
                ACCDET_DEBUG("Click Key : %d !!", key);
                goto end;
            }
            prev_key.click_cnt++;
        }
        else{
            // TODO : Handle Release Process
            // handle -> double click
            send_key_event(KEY_MD_DBL_CLICK);
            ACCDET_DEBUG("Wrong Key is detected(3) : %d !!", key);
            goto end;
        }
    }
    else if(cur_ev->event & EVENT_PLUG){
        ACCDET_DEBUG("Warn : Plug Event 0x%x", cur_ev->event);
        goto end;
    }
    remove_event(cur_ev);

    // third click (press)
    cur_ev = get_event_timeout(_KEY_CLICK_TIME - elapse_time_ms);

    if(!cur_ev){
        // timeout : handle -> double click
        ACCDET_DEBUG("third click press time out 1");
        send_key_event(KEY_MD_DBL_CLICK);
        goto end;
    }

    if(cur_ev->event & EVENT_KEY){
        key = cur_ev->event & EVENT_MASK;
        if( MD_KEY == key ){
            elapse_time_ms = jiffies_to_msecs(
                    elapse_time(prev_key.time, cur_ev->time));
            if(elapse_time_ms > _KEY_CLICK_TIME){
                // handle -> another normal click. Keep this event and return.
                ACCDET_DEBUG("third click press time out 2");
                send_key_event(KEY_MD_DBL_CLICK);
                goto end;
            }
            prev_key.click_cnt++;
        }
        else{
            // TODO : Handle Release Process
            // Handle double click
            ACCDET_DEBUG("third click press time out 3");
            send_key_event(KEY_MD_DBL_CLICK);
            ACCDET_DEBUG("Wrong Key is detected(3) : %d !!", key);
            goto end;
        }
    }
    else if(cur_ev->event & EVENT_PLUG){
        ACCDET_DEBUG("Warn : Plug Event 0x%x", cur_ev->event);
        goto end;
    }

    // save current click time
    remove_event(cur_ev);

    // third click (release)
    send_key_event(KEY_MD_TRI_CLICK);
    // consume some event to prevent more click events

end:
    set_key_release_state();

    return 0;
}

static int accdet_event_thread(void *unuse)
{
    event_t *ev;


    prev_key.active_key = NO_KEY;
    prev_key.click_cnt = 0;
    prev_key.time = jiffies;

    while(1){
        wait_event_interruptible(accdet_event_thread_wq, !list_empty(&event_queue.events));

        // TDOD: interrupt handle
        spin_lock(&event_queue.slock);
        ev = list_first_entry(&event_queue.events, event_t, queue);
        spin_unlock(&event_queue.slock);

        if(ev->event & EVENT_PLUG){
            int new_cable_type = ev->event & EVENT_MASK;
            if( new_cable_type != cable_type){
                switch_set_state((struct switch_dev *)&accdet_data, new_cable_type);
                cable_type = new_cable_type;
                ACCDET_DEBUG("Cable Type changed! : %d", cable_type);
            }
            remove_event(ev);
            ACCDET_DEBUG("Plug Event : %d, in %lu, out %lu", new_cable_type, ev->time, jiffies);
        }
        else if(ev->event & EVENT_KEY){
            int key = ev->event & EVENT_MASK;
            unsigned long time = ev->time;

            ACCDET_DEBUG("Key %d, pre Key %d", key, prev_key.active_key);
            switch(key){
            case NO_KEY :
                if( NO_KEY != prev_key.active_key ){
                    send_key_event_flag(prev_key.active_key, KEY_RELEASE);
                    prev_key.active_key = key;
                    prev_key.time = ev->time;
                }
                set_key_release_state();
                remove_event(ev);
                break;

            case UP_KEY :
            case DW_KEY :
                if( NO_KEY == prev_key.active_key ){
                    send_key_event_flag(key, KEY_PRESS);
                    prev_key.active_key = key;
                    prev_key.time = ev->time;
                    remove_event(ev);
                }
                else{
                    // TODO : if MD_KEY == prev_key.active_key (?)

                    if( key != prev_key.active_key ){
                        send_key_event_flag(prev_key.active_key, KEY_RELEASE);
                        set_key_release_state();
                    }
                    else{
                        remove_event(ev);
                    }
                }
                break;

            case MD_KEY :
                if( key != prev_key.active_key ){
                    accdet_md_key_handle(ev);
                }
                break;

            default :
                ACCDET_ERROR("Wrong Key Value : %d", key);
                break;
            }

            ACCDET_DEBUG("Key Event : %d, in %lu, out %lu", key, time, jiffies);
        }
        else{
            ACCDET_DEBUG("Unknown Event : %d, in %lu, out %lu", ev->event, ev->time, jiffies);
            remove_event(ev);
        }
    }

    return 0;
}

int accdet_start_event_thread( void )
{
    int error=0;

    init_waitqueue_head(&accdet_event_thread_wq);

    spin_lock_init(&event_queue.slock);
    INIT_LIST_HEAD(&event_queue.events);


    // register accdet plug switch class
    accdet_data.name = "h2w";
    accdet_data.index = 0;
    accdet_data.state = NO_DEVICE;
    error = switch_dev_register(&accdet_data);
    if(error < 0)
    {
        ACCDET_DEBUG("[Accdet]switch_dev_register returned:%d!\n", error);
        return error;
    }

    // Create input device
    kpd_accdet_dev = input_allocate_device();
    if (!kpd_accdet_dev)
    {
        ACCDET_DEBUG("kpd_accdet_dev : fail!\n");
        error = -ENOMEM;
        goto err_input_allocate_device;
    }

    //define multi-key keycode
    __set_bit(EV_KEY, kpd_accdet_dev->evbit);
    __set_bit(KEY_CALL, kpd_accdet_dev->keybit);
    __set_bit(KEY_ENDCALL, kpd_accdet_dev->keybit);
    __set_bit(KEY_NEXTSONG, kpd_accdet_dev->keybit);
    __set_bit(KEY_PREVIOUSSONG, kpd_accdet_dev->keybit);
    __set_bit(KEY_PLAYPAUSE, kpd_accdet_dev->keybit);
    __set_bit(KEY_STOPCD, kpd_accdet_dev->keybit);
    __set_bit(KEY_VOLUMEDOWN, kpd_accdet_dev->keybit);
    __set_bit(KEY_VOLUMEUP, kpd_accdet_dev->keybit);

    // register input device
    kpd_accdet_dev->id.bustype = BUS_HOST;
    kpd_accdet_dev->name = "ACCDET";
    error = input_register_device(kpd_accdet_dev);
    if(error){
        ACCDET_ERROR("kpd_accdet_dev register : fail!\n");
        goto err_input_register_device;
    }

    // create event thread
    accdet_event_thread_ptr = kthread_run(accdet_event_thread, 0, "Accdet_Event");
    if (IS_ERR(accdet_event_thread_ptr))
    {
        error = PTR_ERR(accdet_event_thread);
        ACCDET_ERROR( "failed to create kernel thread \"Accdet_Event\": %d\n", error);
        goto err_kthread_run;
    }

    return 0;

err_kthread_run:
    input_unregister_device(kpd_accdet_dev);
err_input_register_device:
    input_free_device(kpd_accdet_dev);
err_input_allocate_device:
    switch_dev_unregister(&accdet_data);
    return error;
}

int accdet_exit_event_thread( void )
{

    kthread_stop(accdet_event_thread_ptr);

    input_unregister_device(kpd_accdet_dev);
    input_free_device(kpd_accdet_dev);
    switch_dev_unregister(&accdet_data);

    return 0;
}

int accdet_send_key_event( int key )
{
    event_t *ev;

    ev = kmalloc(sizeof(event_t), GFP_KERNEL);
    if (NULL == ev)
        return -ENOMEM;

    ev->event = key | EVENT_KEY;
    ev->time = jiffies;

    spin_lock(&event_queue.slock);
    list_add_tail(&ev->queue, &event_queue.events);
    spin_unlock(&event_queue.slock);

    wake_up(&accdet_event_thread_wq);

    return 0;
}

int accdet_send_plug_event( int plug )
{
    event_t *ev;

    ev = kmalloc(sizeof(event_t), GFP_KERNEL);
    if (NULL == ev)
        return -ENOMEM;

    ev->event = plug | EVENT_PLUG;
    ev->time = jiffies;

    spin_lock(&event_queue.slock);
    list_add_tail(&ev->queue, &event_queue.events);
    spin_unlock(&event_queue.slock);

    wake_up(&accdet_event_thread_wq);

    return 0;
}

