#ifndef __ACCDET_CUSTOM_H__
#define __ACCDET_CUSTOM_H__

struct headset_mode_settings{
    int pwm_width;	//pwm frequence
    int pwm_thresh;	//pwm duty 
    int fall_delay;	//falling stable time
    int rise_delay;	//rising stable time
    int debounce0;	//hook switch or double check debounce
    int debounce1;	//mic bias debounce
    int debounce3;	//plug out debounce
};

//key press customization: long press time
struct headset_key_custom{
	int headset_long_press_time;
};

#endif  // __ACCDET_CUSTOM_H__
