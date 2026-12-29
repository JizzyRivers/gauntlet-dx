#ifndef ONLINE_LATEST_H
#define ONLINE_LATEST_H
/* asks the store once which version of a game is the newest: the list that Proteus reads too. It comes over plain HTTP, so it is only good for telling somebody, never for
   getting something. Has its own connection, and nothing waits: poll it in every frame. */
enum { LATEST_IDLE, LATEST_BUSY, LATEST_DONE, LATEST_FAILED };
#define LATEST_VERSION 16

void online_latestStart(const char *server, int port, const unsigned char *address);        /* address: when its name is not found */
int  online_latestPoll(void);
void online_latestStop(void);                   /* gives the network back; the answer stays */
int  online_latestFind(const char *name, const char *mine, char *version);      /* 1 and the version, if the answer has a newer one of name than mine */
#endif
