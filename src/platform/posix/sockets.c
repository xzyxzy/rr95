#include "internal.h"

#include <winsock2.h>
#include <iphlpapi.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "system_alloc.h"

#undef setsockopt
#undef getsockopt
#undef recvfrom
#undef getsockname
#undef getpeername
#undef accept
#undef select

static int wsa_from_errno(int error)
{
    switch (error) {
    case 0: return 0;
    case EINTR: return WSAEINTR;
    case EBADF: return WSAENOTSOCK;
    case EACCES: return WSAEACCES;
    case EFAULT: return WSAEFAULT;
    case EINVAL: return WSAEINVAL;
    case EMFILE: return WSAEMFILE;
    case EAGAIN:
#if EWOULDBLOCK != EAGAIN
    case EWOULDBLOCK:
#endif
    case EINPROGRESS: return WSAEWOULDBLOCK;
    case EALREADY: return WSAEALREADY;
    case ENOTSOCK: return WSAENOTSOCK;
    case EDESTADDRREQ: return WSAEDESTADDRREQ;
    case EMSGSIZE: return WSAEMSGSIZE;
    case EPROTOTYPE: return WSAEPROTOTYPE;
    case ENOPROTOOPT: return WSAENOPROTOOPT;
    case EPROTONOSUPPORT: return WSAEPROTONOSUPPORT;
    case EOPNOTSUPP: return WSAEOPNOTSUPP;
    case EAFNOSUPPORT: return WSAEAFNOSUPPORT;
    case EADDRINUSE: return WSAEADDRINUSE;
    case EADDRNOTAVAIL: return WSAEADDRNOTAVAIL;
    case ENETDOWN: return WSAENETDOWN;
    case ENETUNREACH: return WSAENETUNREACH;
    case ENETRESET: return WSAENETRESET;
    case ECONNABORTED: return WSAECONNABORTED;
    case ECONNRESET: return WSAECONNRESET;
    case ENOBUFS: return WSAENOBUFS;
    case EISCONN: return WSAEISCONN;
    case ENOTCONN: return WSAENOTCONN;
    case ESHUTDOWN: return WSAESHUTDOWN;
    case ETIMEDOUT: return WSAETIMEDOUT;
    case ECONNREFUSED: return WSAECONNREFUSED;
    case EHOSTDOWN: return WSAEHOSTDOWN;
    case EHOSTUNREACH: return WSAEHOSTUNREACH;
    default: return WSABASEERR + error;
    }
}

int WSAAPI WSAStartup(WORD version, LPWSADATA data)
{
    if (!data) return WSAEFAULT;
    memset(data, 0, sizeof *data);
    data->wVersion = version;
    data->wHighVersion = MAKEWORD(2, 2);
    data->iMaxSockets = 1024;
    data->iMaxUdpDg = 65467;
    snprintf(data->szDescription, sizeof data->szDescription, "%s", "rr95 sockets");
    snprintf(data->szSystemStatus, sizeof data->szSystemStatus, "%s", "Running");
    return 0;
}

int WSAAPI WSACleanup(void)
{
    return 0;
}

int WSAAPI WSAGetLastError(void)
{
    return wsa_from_errno(errno);
}

void WSAAPI WSASetLastError(int error)
{
    errno = error >= WSABASEERR ? EINVAL : error;
}

int WSAAPI closesocket(SOCKET s)
{
    return close(s) ? SOCKET_ERROR : 0;
}

int WSAAPI ioctlsocket(SOCKET s, long command, u_long *argument)
{
    if (!argument) {
        errno = EFAULT;
        return SOCKET_ERROR;
    }
    if (command == (long)FIONBIO) {
        int flags = fcntl(s, F_GETFL, 0);
        if (flags < 0) return SOCKET_ERROR;
        flags = *argument ? flags | O_NONBLOCK : flags & ~O_NONBLOCK;
        return fcntl(s, F_SETFL, flags) ? SOCKET_ERROR : 0;
    }
    if (command == (long)FIONREAD) {
        int available = 0;
        if (ioctl(s, FIONREAD, &available)) return SOCKET_ERROR;
        *argument = (u_long)available;
        return 0;
    }
    errno = EINVAL;
    return SOCKET_ERROR;
}

int WSAAPI rr95_ws_setsockopt(SOCKET s, int level, int name, const char *value, int length)
{
    if (level == SOL_SOCKET && (name == SO_RCVTIMEO || name == SO_SNDTIMEO) && value &&
        length == (int)sizeof(DWORD)) {
        DWORD milliseconds;
        memcpy(&milliseconds, value, sizeof milliseconds);
        struct timeval timeout = {(time_t)(milliseconds / 1000u), (suseconds_t)(milliseconds % 1000u) * 1000};
        return setsockopt(s, level, name, &timeout, sizeof timeout) ? SOCKET_ERROR : 0;
    }
    return setsockopt(s, level, name, value, (socklen_t)length) ? SOCKET_ERROR : 0;
}

int WSAAPI rr95_ws_getsockopt(SOCKET s, int level, int name, char *value, int *length)
{
    if (!length) {
        errno = EFAULT;
        return SOCKET_ERROR;
    }
    if (level == SOL_SOCKET && (name == SO_RCVTIMEO || name == SO_SNDTIMEO) && value &&
        *length >= (int)sizeof(DWORD)) {
        struct timeval timeout;
        socklen_t size = sizeof timeout;
        if (getsockopt(s, level, name, &timeout, &size)) return SOCKET_ERROR;
        DWORD milliseconds = (DWORD)(timeout.tv_sec * 1000 + timeout.tv_usec / 1000);
        memcpy(value, &milliseconds, sizeof milliseconds);
        *length = (int)sizeof milliseconds;
        return 0;
    }
    socklen_t size = (socklen_t)*length;
    if (getsockopt(s, level, name, value, &size)) return SOCKET_ERROR;
    *length = (int)size;
    return 0;
}

int WSAAPI rr95_ws_recvfrom(SOCKET s, char *buffer, int length, int flags, struct sockaddr *from, int *from_length)
{
    socklen_t size = from_length ? (socklen_t)*from_length : 0;
    ssize_t got = recvfrom(s, buffer, (size_t)length, flags, from, from_length ? &size : NULL);
    if (got < 0) return SOCKET_ERROR;
    if (from_length) *from_length = (int)size;
    return (int)got;
}

int WSAAPI rr95_ws_getsockname(SOCKET s, struct sockaddr *name, int *length)
{
    if (!length) {
        errno = EFAULT;
        return SOCKET_ERROR;
    }
    socklen_t size = (socklen_t)*length;
    if (getsockname(s, name, &size)) return SOCKET_ERROR;
    *length = (int)size;
    return 0;
}

int WSAAPI rr95_ws_getpeername(SOCKET s, struct sockaddr *name, int *length)
{
    if (!length) {
        errno = EFAULT;
        return SOCKET_ERROR;
    }
    socklen_t size = (socklen_t)*length;
    if (getpeername(s, name, &size)) return SOCKET_ERROR;
    *length = (int)size;
    return 0;
}

SOCKET WSAAPI rr95_ws_accept(SOCKET s, struct sockaddr *address, int *length)
{
    socklen_t size = length ? (socklen_t)*length : 0;
    int accepted = accept(s, address, length ? &size : NULL);
    if (accepted < 0) return INVALID_SOCKET;
    if (length) *length = (int)size;
    return accepted;
}

int WSAAPI rr95_ws_select(int count, fd_set *read_set, fd_set *write_set, fd_set *except_set,
                          const struct timeval *timeout)
{
    (void)count;
    int highest = -1;
    fd_set *sets[3] = {read_set, write_set, except_set};
    for (int i = 0; i < 3; ++i) {
        for (int fd = 0; sets[i] && fd < FD_SETSIZE; ++fd) {
            if (FD_ISSET(fd, sets[i]) && fd > highest) highest = fd;
        }
    }
    struct timeval copy;
    struct timeval *wait = NULL;
    if (timeout) {
        copy = *timeout;
        wait = &copy;
    }
    return select(highest + 1, read_set, write_set, except_set, wait);
}

static unsigned prefix_of(const struct sockaddr *mask)
{
    if (!mask || mask->sa_family != AF_INET) return 0;
    uint32_t bits = ntohl(((const struct sockaddr_in *)mask)->sin_addr.s_addr);
    unsigned count = 0;
    while (bits & 0x80000000u) {
        ++count;
        bits <<= 1;
    }
    return count;
}

static bool default_gateway(const char *name, uint32_t *gateway)
{
    FILE *routes = fopen("/proc/net/route", "r");
    if (!routes) return false;
    char line[512];
    bool found = false;
    if (fgets(line, sizeof line, routes)) {
        while (fgets(line, sizeof line, routes)) {
            char interface[64];
            unsigned destination, via, flags;
            if (sscanf(line, "%63s %x %x %x", interface, &destination, &via, &flags) == 4 && !destination &&
                (flags & 0x2) && !strcmp(interface, name)) {
                *gateway = via;
                found = true;
                break;
            }
        }
    }
    fclose(routes);
    return found;
}

typedef struct AdapterBlock {
    IP_ADAPTER_ADDRESSES adapter;
    IP_ADAPTER_UNICAST_ADDRESS unicast;
    struct sockaddr_in address;
    IP_ADAPTER_GATEWAY_ADDRESS_LH gateway;
    struct sockaddr_in gateway_address;
    char name[IF_NAMESIZE + 1];
    WCHAR friendly[IF_NAMESIZE + 1];
    WCHAR empty[1];
} AdapterBlock;

ULONG WINAPI GetAdaptersAddresses(ULONG family, ULONG flags, PVOID reserved, PIP_ADAPTER_ADDRESSES addresses,
                                  PULONG size)
{
    (void)reserved;
    if (!size) return ERROR_INVALID_PARAMETER;
    if (family != AF_INET && family != AF_UNSPEC) return ERROR_NO_DATA;
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list)) return ERROR_NOT_ENOUGH_MEMORY;
    size_t count = 0;
    for (struct ifaddrs *item = list; item; item = item->ifa_next) {
        if (item->ifa_addr && item->ifa_addr->sa_family == AF_INET) ++count;
    }
    ULONG needed = (ULONG)(count * sizeof(AdapterBlock));
    if (!count) {
        freeifaddrs(list);
        return ERROR_NO_DATA;
    }
    if (!addresses || *size < needed) {
        *size = needed;
        freeifaddrs(list);
        return ERROR_BUFFER_OVERFLOW;
    }
    AdapterBlock *blocks = (AdapterBlock *)addresses;
    memset(blocks, 0, needed);
    size_t used = 0;
    for (struct ifaddrs *item = list; item; item = item->ifa_next) {
        if (!item->ifa_addr || item->ifa_addr->sa_family != AF_INET) continue;
        AdapterBlock *block = &blocks[used];
        IP_ADAPTER_ADDRESSES *adapter = &block->adapter;
        adapter->Length = sizeof *adapter;
        adapter->IfIndex = if_nametoindex(item->ifa_name);
        snprintf(block->name, sizeof block->name, "%s", item->ifa_name);
        adapter->AdapterName = block->name;
        MultiByteToWideChar(CP_UTF8, 0, block->name, -1, block->friendly, IF_NAMESIZE + 1);
        adapter->FriendlyName = block->friendly;
        adapter->Description = block->friendly;
        adapter->DnsSuffix = block->empty;
        adapter->Mtu = 1500;
        bool loopback = item->ifa_flags & IFF_LOOPBACK;
        adapter->IfType = loopback ? IF_TYPE_SOFTWARE_LOOPBACK
                          : !strncmp(item->ifa_name, "wl", 2) ? IF_TYPE_IEEE80211
                                                              : IF_TYPE_ETHERNET_CSMACD;
        adapter->OperStatus = (item->ifa_flags & IFF_UP) && (item->ifa_flags & IFF_RUNNING) ? IfOperStatusUp
                                                                                          : IfOperStatusDown;
        adapter->Ipv4Metric = loopback ? 75 : 25;
        memcpy(&block->address, item->ifa_addr, sizeof block->address);
        block->unicast.Length = sizeof block->unicast;
        block->unicast.Address.lpSockaddr = (LPSOCKADDR)&block->address;
        block->unicast.Address.iSockaddrLength = sizeof block->address;
        block->unicast.DadState = IpDadStatePreferred;
        block->unicast.OnLinkPrefixLength = (UINT8)prefix_of(item->ifa_netmask);
        adapter->FirstUnicastAddress = &block->unicast;
        uint32_t gateway;
        if ((flags & GAA_FLAG_INCLUDE_GATEWAYS) && default_gateway(item->ifa_name, &gateway)) {
            block->gateway_address.sin_family = AF_INET;
            block->gateway_address.sin_addr.s_addr = gateway;
            block->gateway.Length = sizeof block->gateway;
            block->gateway.Address.lpSockaddr = (LPSOCKADDR)&block->gateway_address;
            block->gateway.Address.iSockaddrLength = sizeof block->gateway_address;
            adapter->FirstGatewayAddress = &block->gateway;
        }
        if (used) blocks[used - 1].adapter.Next = adapter;
        ++used;
    }
    freeifaddrs(list);
    return NO_ERROR;
}

DWORD WINAPI GetBestInterface(IPAddr destination, PDWORD index)
{
    if (!index) return ERROR_INVALID_PARAMETER;
    int probe = socket(AF_INET, SOCK_DGRAM, 0);
    if (probe < 0) return ERROR_GEN_FAILURE;
    struct sockaddr_in target = {0};
    target.sin_family = AF_INET;
    target.sin_port = htons(9);
    target.sin_addr.s_addr = destination;
    struct sockaddr_in local = {0};
    socklen_t length = sizeof local;
    bool ok = !connect(probe, (struct sockaddr *)&target, sizeof target) &&
              !getsockname(probe, (struct sockaddr *)&local, &length);
    close(probe);
    if (!ok) return ERROR_NETWORK_UNREACHABLE;
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list)) return ERROR_GEN_FAILURE;
    DWORD found = 0;
    for (struct ifaddrs *item = list; item; item = item->ifa_next) {
        if (item->ifa_addr && item->ifa_addr->sa_family == AF_INET &&
            ((struct sockaddr_in *)item->ifa_addr)->sin_addr.s_addr == local.sin_addr.s_addr) {
            found = if_nametoindex(item->ifa_name);
            break;
        }
    }
    freeifaddrs(list);
    if (!found) return ERROR_NOT_FOUND;
    *index = found;
    return NO_ERROR;
}
