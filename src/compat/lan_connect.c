#include <winsock2.h>
#include "NETSESSION.H"

DWORD __fastcall WaitForNetworkThread(SOCKET socket, const struct sockaddr *peer, int length)
{
    /* Both callers use datagrams: connect selects the peer without waiting
     * for a reply. The lobby handles the handshake separately. */
    return (DWORD)connect(socket, peer, length);
}
