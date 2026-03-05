#ifndef __ACCDET_KEY_EVENT__
#define __ACCDET_KEY_EVENT__

#include "accdet.h"

int accdet_start_event_thread( void );
int accdet_exit_event_thread( void );

int accdet_send_key_event( int key );
int accdet_send_plug_event( int plug );

#endif  // __ACCDET_KEY_EVENT__
