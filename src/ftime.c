/*======================================================================
 * Time Utilities
 *
 * Wrapper for "time.h" library with some helpful functions.
 *======================================================================*/
#include "time.h"

#define MS_PER_SEC  1000
#define NSEC_PER_MS 1000000

// return time in milliseconds since unix epoch
static long long get_time_ms(void) {
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);

    return ts.tv_sec * MS_PER_SEC + ts.tv_nsec / NSEC_PER_MS;
}
