/*
 * session.h - record what really happens between the app and the device,
 * and replay it in the simulator.
 *
 * A recording is a folder:
 *   session.rec    one line per input event, timeout and screen refresh (text)
 *   start-data/    a copy of the app's data folder when recording started
 *
 * session.rec lines (t = time_ms() as the app saw it):
 *   inkapp-session 1
 *   screen W H DPI STYLUS NAME
 *   today DAYS
 *   debug                                       only if the debug version was recorded
 *   E t TYPE X Y PRESSURE TOOL EVTIME TIMEOUT   an input event reached the app
 *   T t TIMEOUT                                 the app waited TIMEOUT ms, nothing came
 *   P t X Y W H MODE CRC                        the app refreshed a screen region
 *   end t
 * TYPE is a name (pen-down, touch-up, key-next...), MODE is ui, fast or full,
 * CRC is the CRC-32 of the region's pixels (gray and colour) in hex.
 *
 * Replaying the events with the same start data, date and clock must give
 * the same refreshes with the same pixels: any difference is a regression or
 * a hidden dependency (real time, files, randomness).
 */
#ifndef MB_SESSION_H
#define MB_SESSION_H

#include "platform.h"

/* Start recording into DIR (created). Copies DATA_DIR into DIR/start-data,
 * except logs and recordings. Returns false (and records nothing) on error. */
bool session_record_start(const char *dir, const char *data_dir, const PlatformInfo *info, int today);
void session_record_stop(void);

/* What the app calls instead of platform_present / platform_wait_event. */
void session_present(const Canvas *c, Rect r, RefreshMode mode);
bool session_wait_event(Event *ev, int timeout_ms);

/* Shared with the simulator's replay. */
uint32_t    session_region_crc(const Canvas *c, Rect r);
const char *session_event_name(EventType t);
EventType   session_event_parse(const char *name); /* EV_NONE if unknown */
const char *session_mode_name(RefreshMode m);
int         session_mode_parse(const char *name); /* -1 if unknown */

#endif
