/* ANetSlots -- send every frame at once.
 *
 * OpenDoors turns Nagle's algorithm on for the caller's socket: a small piece
 * of data then waits until the other end has confirmed the one before, 40 ms
 * or, with Windows there, up to 200.  Good for a door that sends character by
 * character, but this one sends whole frames, and the reels stop for that
 * long.  OpenDoors puts the socket back as it was when the door ends. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#endif
#include "nodelay.h"
void socket_nodelay(long handle)
{
    int on = 1;
#ifdef _WIN32
    setsockopt((SOCKET)handle, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof on);
#else
    setsockopt((int)handle, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
#endif
}
