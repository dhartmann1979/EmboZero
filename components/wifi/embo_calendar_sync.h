#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Embo calendar: once a day, while the WLAN is connected, fetch the public
 *  holidays (date.nager.at) and the user's own ICS calendar (link in
 *  /ext/embo/calendar.txt) into /ext/embo/calendar/. Call from the WLAN
 *  service timer; it never blocks (works in its own task). Opt out with
 *  "Online: off" in /ext/embo/calendar.txt. */
void embo_calendar_sync_poll(bool connected);

#ifdef __cplusplus
}
#endif
