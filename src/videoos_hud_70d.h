#ifndef _videoos_hud_70d_h_
#define _videoos_hud_70d_h_

/* Native 70D top LiveView header.  Returns true when it replaced the bar. */
int videoos_hud_70d_redraw(int top, int bottom);

/* Published by mlv_lite from its real write-speed estimate.  Units are
 * hundredths of a MB/s, matching raw.write.speed. */
void videoos_hud_70d_write_speed_update(int speed_x100, int fits);

/* Called from audio_common_task at the stock 50 ms meter cadence. */
void videoos_hud_70d_audio_tick(void);

#endif
