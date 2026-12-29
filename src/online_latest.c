/* which version is the newest? See online_latest.h. The answer is a line for each name: name, tab, version */
#include <xtl.h>
#include <winsockx.h>
#include "online_net.h"
#include "online_latest.h"

#define PATIENCE 20000                          /* milliseconds for all of it */
#define ROOM 2048

struct {
    int state, up, sent, got;
    SOCKET socket;
    XNDNS *lookup;
    DWORD since;
    int port, looked;
    unsigned char address[4];
    char name[64], ask[160], answer[ROOM + 1];
} online_latest = { LATEST_IDLE };

void online_latestStop(void)
{
    if (!online_latest.up)
        return;
    if (online_latest.lookup)
        XNetDnsRelease(online_latest.lookup);
    if (online_latest.socket != INVALID_SOCKET)
        closesocket(online_latest.socket);
    online_latest.lookup = NULL;
    online_latest.socket = INVALID_SOCKET;
    online_net_down();
    online_latest.up = 0;
    if (online_latest.state == LATEST_BUSY)
        online_latest.state = LATEST_IDLE;
}

static int online_latestEnd(int state)
{
    online_latest.state = state;
    online_latestStop();
    return state;
}

void online_latestStart(const char *server, int port, const unsigned char *address)
{
    if (online_latest.state == LATEST_BUSY)
        return;
    memset(&online_latest, 0, sizeof(online_latest));
    online_latest.socket = INVALID_SOCKET;
    online_latest.port = port;
    memcpy(online_latest.address, address, 4);
    strncpy(online_latest.name, server, sizeof(online_latest.name) - 1);
    strcpy(online_latest.ask, "GET /api/recomps/v1/latest HTTP/1.0\r\nHost: ");
    strcat(online_latest.ask, online_latest.name);
    strcat(online_latest.ask, "\r\nConnection: close\r\n\r\n");
    online_latest.since = GetTickCount();
    online_latest.up = online_net_up();
    online_latest.state = online_latest.up ? LATEST_BUSY : LATEST_FAILED;
}

int online_latestPoll(void)
{
    XNADDR mine;
    SOCKADDR_IN to;
    u_long yes = 1;
    int n, k;

    if (online_latest.state != LATEST_BUSY)
        return online_latest.state;
    if (GetTickCount() - online_latest.since > PATIENCE)
        return online_latestEnd(LATEST_FAILED);
    if (online_latest.socket == INVALID_SOCKET) {
        if (!online_latest.looked) {            /* an address of our own first */
            if (!(XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) || XNetGetTitleXnAddr(&mine) == XNET_GET_XNADDR_PENDING || !mine.ina.s_addr)
                return LATEST_BUSY;
            online_latest.looked = 1;
            if (online_latest.name[0] && XNetDnsLookup(online_latest.name, NULL, &online_latest.lookup))
                online_latest.lookup = NULL;
        }
        if (online_latest.lookup) {
            if (online_latest.lookup->iStatus == WSAEINPROGRESS)
                return LATEST_BUSY;
            if (online_latest.lookup->iStatus == 0 && online_latest.lookup->cina)
                memcpy(online_latest.address, &online_latest.lookup->aina[0], 4);
            XNetDnsRelease(online_latest.lookup);
            online_latest.lookup = NULL;
        }
        online_latest.socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (online_latest.socket == INVALID_SOCKET)
            return online_latestEnd(LATEST_FAILED);
        memset(&to, 0, sizeof(to));
        to.sin_family = AF_INET;
        to.sin_port = htons((u_short)online_latest.port);
        memcpy(&to.sin_addr, online_latest.address, 4);
        if (ioctlsocket(online_latest.socket, FIONBIO, &yes) ||
            connect(online_latest.socket, (const struct sockaddr *)&to, sizeof(to)) && WSAGetLastError() != WSAEWOULDBLOCK)
            return online_latestEnd(LATEST_FAILED);
        return LATEST_BUSY;
    }
    n = strlen(online_latest.ask);
    if (online_latest.sent < n) {
        struct timeval none = { 0, 0 };
        fd_set can, bad;

        FD_ZERO(&can);
        FD_ZERO(&bad);
        FD_SET(online_latest.socket, &can);
        FD_SET(online_latest.socket, &bad);
        k = select(0, NULL, &can, &bad, &none);
        if (k < 0 || k && FD_ISSET(online_latest.socket, &bad))
            return online_latestEnd(LATEST_FAILED);
        if (!k)
            return LATEST_BUSY;
        k = send(online_latest.socket, online_latest.ask + online_latest.sent, n - online_latest.sent, 0);
        if (k > 0)
            online_latest.sent += k;
        else if (k == 0 || WSAGetLastError() != WSAEWOULDBLOCK)
            return online_latestEnd(LATEST_FAILED);
        return LATEST_BUSY;
    }
    while (online_latest.got < ROOM && (k = recv(online_latest.socket, online_latest.answer + online_latest.got, ROOM - online_latest.got, 0)) > 0)
        online_latest.got += k;
    if (online_latest.got < ROOM && k < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
        return LATEST_BUSY;
    online_latest.answer[online_latest.got] = 0;
    if (online_latest.got >= ROOM || k < 0 || memcmp(online_latest.answer, "HTTP/1.", 7) || memcmp(online_latest.answer + 8, " 200", 4))
        return online_latestEnd(LATEST_FAILED);
    return online_latestEnd(LATEST_DONE);
}

/* the next number of a version like 1.2.3, at most six digits; -1 for anything else. 0 when there are no more */
static int online_latestNumber(const char **text)
{
    int value = 0, digits = 0;

    if (!**text)
        return 0;
    for (; **text >= '0' && **text <= '9'; ++*text, digits++)
        value = value * 10 + **text - '0';
    if (!digits || digits > 6 || **text && **text != '.' || **text == '.' && !(*text)[1])
        return -1;
    if (**text)
        ++*text;
    return value;
}

int online_latestFind(const char *name, const char *mine, char *version)
{
    const char *line, *its;
    int length = strlen(name), i, a, b;
    char found[LATEST_VERSION];

    version[0] = 0;
    if (online_latest.state != LATEST_DONE || (line = strstr(online_latest.answer, "\r\n\r\n")) == NULL)
        return 0;
    for (line += 3; line && *++line; line = strchr(line, '\n')) {
        if (memcmp(line, name, length) || line[length] != '\t')
            continue;
        for (i = 0, line += length + 1; i < LATEST_VERSION - 1 && (line[i] >= '0' && line[i] <= '9' || line[i] == '.'); i++)
            found[i] = line[i];
        found[i] = 0;
        if (line[i] != '\n' && line[i] != '\r' && line[i] != '\t')      /* too long, cut off, or no version */
            return 0;
        for (its = found; *its || *mine;) {
            a = online_latestNumber(&its);
            b = online_latestNumber(&mine);
            if (a < 0 || b < 0 || a < b)
                return 0;
            if (a > b) {
                strcpy(version, found);
                return 1;
            }
        }
        return 0;
    }
    return 0;
}
