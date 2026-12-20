#ifndef _videoos_hud_h_
#define _videoos_hud_h_

struct event;

/* True when the custom Video OS bar owns the bottom LiveView HUD. */
int videoos_hud_redraw(void);

/* Consume one touch event if it belongs to the Video OS LiveView controls.
 * Returns 0 when consumed, 1 to let the normal ML event path continue. */
int videoos_hud_handle_event(struct event *event);

#endif
