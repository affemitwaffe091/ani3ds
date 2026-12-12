#ifndef ANI3DS_DOWNLOAD_RETRY_H
#define ANI3DS_DOWNLOAD_RETRY_H
/* Three retries per worker lifetime, no unbounded retry loop. Rate limiting
 * takes precedence over storage recovery; unknown/long cooldowns need manual
 * intervention instead of retrying before the provider allows it. */
#define DOWNLOAD_RETRY_MAX 3
static inline int download_retry_delay(int attempts,int cancelled,int sd,int limited,int after)
{
    if(cancelled||attempts>=DOWNLOAD_RETRY_MAX)return 0;
    if(limited)return after>0&&after<=300?(after<10?10:after):0;
    return sd?10:0;
}
#endif
