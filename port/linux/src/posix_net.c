/*
POSIX_NET.C

BSD socket helpers behind the Winsock layer in xnet.c (see posix.h). Built
with the host ABI.
*/

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <limits.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#include <CoreGraphics/CGEventSource.h>
#endif
#include <crt_externs.h>
#include <uuid/uuid.h>
#include <stdlib.h>
#elif defined(__GLIBC__)
/* (in two steps: without glibc, __GLIBC_PREREQ is no macro, and the
preprocessor cannot read the test) */
#if !__GLIBC_PREREQ(2, 25)
/* glibc before 2.25 (the Steam Link's 2.19) has no getrandom, and its
kernel (3.8) no system call for it: /dev/urandom, below */
#include <errno.h>
#define getrandom(buffer, size, flags) (errno = ENOSYS, (ssize_t)-1)
#else
#include <sys/random.h>
#endif
#else
#include <sys/random.h>
#include <sys/random.h>
#endif
#include <spawn.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#ifdef __FreeBSD__
#include <sys/types.h>
#include <sys/sysctl.h>
#endif
#include <time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include "posix.h"
#include "discord_register.h"
#include "link_register.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#if TARGET_OS_OSX
/* port/macos/src/macos_discord.c */
int macos_register_discord_scheme(const char *application);
#endif
#endif

/* Winsock error codes (winsockx.h) */
#define WSAEINTR 10004
#define WSAEBADF 10009
#define WSAEACCES 10013
#define WSAEFAULT 10014
#define WSAEINVAL 10022
#define WSAEMFILE 10024
#define WSAEWOULDBLOCK 10035
#define WSAEINPROGRESS 10036
#define WSAEALREADY 10037
#define WSAENOTSOCK 10038
#define WSAEDESTADDRREQ 10039
#define WSAEMSGSIZE 10040
#define WSAEPROTOTYPE 10041
#define WSAENOPROTOOPT 10042
#define WSAEPROTONOSUPPORT 10043
#define WSAEOPNOTSUPP 10045
#define WSAEAFNOSUPPORT 10047
#define WSAEADDRINUSE 10048
#define WSAEADDRNOTAVAIL 10049
#define WSAENETDOWN 10050
#define WSAENETUNREACH 10051
#define WSAENETRESET 10052
#define WSAECONNABORTED 10053
#define WSAECONNRESET 10054
#define WSAENOBUFS 10055
#define WSAEISCONN 10056
#define WSAENOTCONN 10057
#define WSAESHUTDOWN 10058
#define WSAETIMEDOUT 10060
#define WSAECONNREFUSED 10061
#define WSAEHOSTDOWN 10064
#define WSAEHOSTUNREACH 10065

/* Winsock SOL_SOCKET option values (winsockx.h) */
#define WINSOCK_SOL_SOCKET 0xffff
#define WINSOCK_SO_REUSEADDR 0x0004
#define WINSOCK_SO_KEEPALIVE 0x0008
#define WINSOCK_SO_BROADCAST 0x0020
#define WINSOCK_SO_LINGER 0x0080
#define WINSOCK_SO_SNDBUF 0x1001
#define WINSOCK_SO_RCVBUF 0x1002
#define WINSOCK_SO_ERROR 0x1007
#define WINSOCK_SO_TYPE 0x1008

static __thread int last_error;

static int fail(void)
{
	switch (errno)
	{
	case EINTR: last_error = WSAEINTR; break;
	case EBADF: last_error = WSAEBADF; break;
	case EACCES: case EPERM: last_error = WSAEACCES; break;
	case EFAULT: last_error = WSAEFAULT; break;
	case EMFILE: case ENFILE: last_error = WSAEMFILE; break;
	case EAGAIN: last_error = WSAEWOULDBLOCK; break;
	case EINPROGRESS: last_error = WSAEINPROGRESS; break;
	case EALREADY: last_error = WSAEALREADY; break;
	case ENOTSOCK: last_error = WSAENOTSOCK; break;
	case EDESTADDRREQ: last_error = WSAEDESTADDRREQ; break;
	case EMSGSIZE: last_error = WSAEMSGSIZE; break;
	case EPROTOTYPE: last_error = WSAEPROTOTYPE; break;
	case ENOPROTOOPT: last_error = WSAENOPROTOOPT; break;
	case EPROTONOSUPPORT: last_error = WSAEPROTONOSUPPORT; break;
	case EOPNOTSUPP: last_error = WSAEOPNOTSUPP; break;
	case EAFNOSUPPORT: last_error = WSAEAFNOSUPPORT; break;
	case EADDRINUSE: last_error = WSAEADDRINUSE; break;
	case EADDRNOTAVAIL: last_error = WSAEADDRNOTAVAIL; break;
	case ENETDOWN: last_error = WSAENETDOWN; break;
	case ENETUNREACH: last_error = WSAENETUNREACH; break;
	case ENETRESET: last_error = WSAENETRESET; break;
	case ECONNABORTED: last_error = WSAECONNABORTED; break;
	/* a send on a connection the other end reset (with MSG_NOSIGNAL):
	Winsock's WSAECONNRESET, which the game takes as the connection lost */
	case ECONNRESET: case EPIPE: last_error = WSAECONNRESET; break;
	case ESHUTDOWN: last_error = WSAESHUTDOWN; break;
	case EHOSTDOWN: last_error = WSAEHOSTDOWN; break;
	case ENOBUFS: case ENOMEM: last_error = WSAENOBUFS; break;
	case EISCONN: last_error = WSAEISCONN; break;
	case ENOTCONN: last_error = WSAENOTCONN; break;
	case ETIMEDOUT: last_error = WSAETIMEDOUT; break;
	case ECONNREFUSED: last_error = WSAECONNREFUSED; break;
	case EHOSTUNREACH: last_error = WSAEHOSTUNREACH; break;
	default: last_error = WSAEINVAL; break;
	}
	return -1;
}

/* A host whose struct sockaddr starts with sa_len (the BSDs'), not with the
family as Winsock's does and Linux's: the game's addresses are converted at the
boundary (to_host_address, from_host_address). port/unix says it for its hosts. */
#if defined(__APPLE__) && !defined(HALO_SOCKADDR_LEN)
#define HALO_SOCKADDR_LEN 1
#endif

#ifdef HALO_SOCKADDR_LEN
static int to_host_address(const void *address, int address_length,
	struct sockaddr_storage *host_address, socklen_t *host_length)
{
	if (!address || address_length < 2)
		return 0;

	if ((size_t)address_length > sizeof(struct sockaddr_storage))
		return 0;

	memcpy(host_address, address, (size_t)address_length);
	*host_length = (socklen_t)address_length;

	const unsigned char *src = (const unsigned char *)address;
	unsigned short family = (unsigned short)(src[0] | (src[1] << 8));

	struct sockaddr *sa = (struct sockaddr *)host_address;
	if (family == AF_INET)
	{
		sa->sa_len = (unsigned char)address_length;
		sa->sa_family = AF_INET;
	}
	else if (src[0] == sizeof(struct sockaddr_in) && src[1] == AF_INET)
	{
		sa->sa_len = src[0];
		sa->sa_family = src[1];
	}
	else
	{
		sa->sa_len = (unsigned char)address_length;
		sa->sa_family = (sa_family_t)family;
	}
	return 1;
}

static void from_host_address(void *address, int *address_length)
{
	if (!address || !address_length || *address_length < 2)
		return;

	unsigned char *dst = (unsigned char *)address;
	unsigned char family = dst[1];
	if (family == AF_INET)
	{
		dst[0] = AF_INET;
		dst[1] = 0;
	}
	else if (dst[0] == AF_INET && dst[1] == 0)
	{
		/* Already Winsock layout */
	}
	else
	{
		dst[0] = family;
		dst[1] = 0;
	}
}
#endif

/* (tests: HALO_TEST_PORT_BASE, set by xnet.c's WSAStartup) the game's ports,
5150 to 5189 (its game and client ports, Delta Peer's 5160, the console
link's 5161, a split-screen game's spare ports), moved to base to base + 39
on this machine's sockets, so that test games on other bases neither meet
nor block each other. The game still sees 5150 and the rest: the ports are
moved going out (bind, connect, sendto) and back coming in (recvfrom,
accept, getsockname, getpeername). 0, off: every port as the game asks */
enum
{
	GAME_PORT_FIRST = 5150,
	GAME_PORT_COUNT = 40
};

static int port_base;

void posix_socket_set_port_base(int base)
{
	port_base = base > 0 && base <= 65535 - GAME_PORT_COUNT ? base : 0;
}

/* an IPv4 address, in Winsock's layout or the host's, at least as long as a
sockaddr_in; its port, in either, is its bytes 2 and 3 */
static int moved_port_address(const void *address, int length)
{
	const unsigned char *bytes = (const unsigned char *)address;

	return address && length >= (int)sizeof(struct sockaddr_in) &&
		((bytes[0] == AF_INET && bytes[1] == 0) || bytes[1] == AF_INET);
}

static const void *port_moved_out(const void *address, int *length, struct sockaddr_storage *copy)
{
	const unsigned char *bytes = (const unsigned char *)address;
	int port;

	if (!port_base || !moved_port_address(address, *length) || (size_t)*length > sizeof(*copy))
		return address;
	port = (bytes[2] << 8) | bytes[3];
	if (port < GAME_PORT_FIRST || port >= GAME_PORT_FIRST + GAME_PORT_COUNT)
		return address;
	memcpy(copy, address, (size_t)*length);
	port += port_base - GAME_PORT_FIRST;
	((unsigned char *)copy)[2] = (unsigned char)(port >> 8);
	((unsigned char *)copy)[3] = (unsigned char)port;
	return copy;
}

static void port_moved_in(void *address, const int *length)
{
	unsigned char *bytes = (unsigned char *)address;
	int port;

	if (!port_base || !length || !moved_port_address(address, *length))
		return;
	port = (bytes[2] << 8) | bytes[3];
	if (port < port_base || port >= port_base + GAME_PORT_COUNT)
		return;
	port += GAME_PORT_FIRST - port_base;
	bytes[2] = (unsigned char)(port >> 8);
	bytes[3] = (unsigned char)port;
}

static int succeed(int result)
{
	if (result < 0)
		return fail();
	last_error = 0;
	return result;
}

int posix_socket_last_error(void)
{
	return last_error;
}

int posix_socket(int family, int type, int protocol)
{
#ifdef SOCK_CLOEXEC
	int result = socket(family, type | SOCK_CLOEXEC, protocol);
#else
	int result = socket(family, type, protocol);

	if (result >= 0)
		fcntl(result, F_SETFD, FD_CLOEXEC);
#endif
#ifdef SO_NOSIGPIPE
	if (result >= 0)
	{
		int set = 1;
		setsockopt(result, SOL_SOCKET, SO_NOSIGPIPE, &set, sizeof(set));
	}
#endif
	return succeed(result);
}

int posix_socket_close(int socket)
{
	return succeed(close(socket));
}

int posix_socket_bind(int socket, const void *address, int address_length)
{
	struct sockaddr_storage moved;

	address = port_moved_out(address, &address_length, &moved);
#ifdef HALO_SOCKADDR_LEN
	struct sockaddr_storage host_address;
	socklen_t host_length = 0;

	if (to_host_address(address, address_length, &host_address, &host_length))
		return succeed(bind(socket, (struct sockaddr *)&host_address, host_length));
#endif
	return succeed(bind(socket, address, (socklen_t)address_length));
}

int posix_socket_connect(int socket, const void *address, int address_length)
{
	int result;
	struct sockaddr_storage moved;

	address = port_moved_out(address, &address_length, &moved);
#ifdef HALO_SOCKADDR_LEN
	struct sockaddr_storage host_address;
	socklen_t host_length = 0;

	if (to_host_address(address, address_length, &host_address, &host_length))
		result = connect(socket, (struct sockaddr *)&host_address, host_length);
	else
#endif
		result = connect(socket, address, (socklen_t)address_length);

	if (result < 0 && errno == EINPROGRESS)
	{
		last_error = WSAEWOULDBLOCK;
		return -1;
	}
	return succeed(result);
}

int posix_socket_listen(int socket, int backlog)
{
	return succeed(listen(socket, backlog));
}

int posix_socket_accept(int socket, void *address, int *address_length)
{
	socklen_t length = address_length ? (socklen_t)*address_length : 0;
#ifdef SOCK_CLOEXEC
	int result = accept4(socket, address, address_length ? &length : NULL, SOCK_CLOEXEC);
#else
	int result = accept(socket, address, address_length ? &length : NULL);

	if (result >= 0)
		fcntl(result, F_SETFD, FD_CLOEXEC);
#endif
#ifdef SO_NOSIGPIPE
	if (result >= 0)
	{
		int set = 1;
		setsockopt(result, SOL_SOCKET, SO_NOSIGPIPE, &set, sizeof(set));
	}
#endif

	if (address_length)
		*address_length = (int)length;
#ifdef HALO_SOCKADDR_LEN
	if (result >= 0 && address && address_length)
		from_host_address(address, address_length);
#endif
	if (result >= 0)
		port_moved_in(address, address_length);
	return succeed(result);
}

/* the bytes this process has sent and received on its sockets, for the
server's health reports (game_events.c): every thread's, so added atomically */
static struct
{
	/* (8-byte aligned: a 32-bit x86 build otherwise aligns them to 4 and calls
	libatomic, which isn't linked, instead of using cmpxchg8b) */
	unsigned long long sent __attribute__((aligned(8)));
	unsigned long long received __attribute__((aligned(8)));
} traffic;

static int traffic_sent(int result)
{
	if (result > 0)
		__atomic_fetch_add(&traffic.sent, (unsigned long long)result, __ATOMIC_RELAXED);
	return result;
}

static int traffic_received(int result)
{
	if (result > 0)
		__atomic_fetch_add(&traffic.received, (unsigned long long)result, __ATOMIC_RELAXED);
	return result;
}

int posix_socket_send(int socket, const void *buffer, int length, int flags)
{
	return traffic_sent(succeed((int)send(socket, buffer, (size_t)length, flags | MSG_NOSIGNAL)));
}

int posix_socket_sendto(int socket, const void *buffer, int length, int flags,
	const void *address, int address_length)
{
	int result;
	struct sockaddr_storage moved;

	address = port_moved_out(address, &address_length, &moved);
#ifdef HALO_SOCKADDR_LEN
	struct sockaddr_storage host_address;
	socklen_t host_length = 0;

	if (to_host_address(address, address_length, &host_address, &host_length))
	{
		result = (int)sendto(socket, buffer, (size_t)length, flags | MSG_NOSIGNAL,
			(struct sockaddr *)&host_address, host_length);
		if (result < 0 && errno == EISCONN)
		{
			result = (int)send(socket, buffer, (size_t)length, flags | MSG_NOSIGNAL);
		}
		return traffic_sent(succeed(result));
	}
#endif
	result = (int)sendto(socket, buffer, (size_t)length, flags | MSG_NOSIGNAL,
		address, (socklen_t)address_length);
	if (result < 0 && errno == EISCONN)
	{
		result = (int)send(socket, buffer, (size_t)length, flags | MSG_NOSIGNAL);
	}
	return traffic_sent(succeed(result));
}

int posix_socket_recv(int socket, void *buffer, int length, int flags)
{
	return traffic_received(succeed((int)recv(socket, buffer, (size_t)length, flags)));
}

int posix_socket_recvfrom(int socket, void *buffer, int length, int flags,
	void *address, int *address_length)
{
	struct iovec vector;
	struct msghdr message;
	int result;

	vector.iov_base = buffer;
	vector.iov_len = (size_t)length;
	memset(&message, 0, sizeof(message));
	message.msg_name = address && address_length ? address : NULL;
	message.msg_namelen = address && address_length ? (socklen_t)*address_length : 0;
	message.msg_iov = &vector;
	message.msg_iovlen = 1;
	result = (int)recvmsg(socket, &message, flags);
	if (address_length)
		*address_length = (int)message.msg_namelen;
	/* a datagram larger than the buffer: both give its start, but Winsock
	with WSAEMSGSIZE, which the game takes as an error, not as the datagram */
	if (result >= 0 && (message.msg_flags & MSG_TRUNC))
	{
		last_error = WSAEMSGSIZE;
		return -1;
	}
#ifdef HALO_SOCKADDR_LEN
	if (result >= 0 && address && address_length)
		from_host_address(address, address_length);
#endif
	if (result >= 0)
		port_moved_in(address, address_length);
	return traffic_received(succeed(result));
}

int posix_socket_shutdown(int socket, int how)
{
	return succeed(shutdown(socket, how));
}

int posix_socket_set_nonblocking(int socket, int nonblocking)
{
	int flags = fcntl(socket, F_GETFL);

	if (flags < 0)
		return fail();
	flags = nonblocking ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
	return succeed(fcntl(socket, F_SETFL, flags));
}

int posix_socket_set_nodelay(int socket)
{
	int value = 1;

	return succeed(setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &value, sizeof(value)));
}

int posix_socket_bytes_available(int socket, posix_ulong *count)
{
	int available = 0;
	int result = ioctl(socket, FIONREAD, &available);

	if (result >= 0)
		*count = (posix_ulong)available;
	return succeed(result);
}

static int translate_option(int level, int name, int *host_level, int *host_name)
{
	if (level != WINSOCK_SOL_SOCKET)
	{
		/* IPPROTO_IP / IPPROTO_TCP option numbers are shared */
		*host_level = level;
		*host_name = name;
		return 0;
	}
	*host_level = SOL_SOCKET;
	switch (name)
	{
	case WINSOCK_SO_REUSEADDR: *host_name = SO_REUSEADDR; return 0;
	case WINSOCK_SO_KEEPALIVE: *host_name = SO_KEEPALIVE; return 0;
	case WINSOCK_SO_BROADCAST: *host_name = SO_BROADCAST; return 0;
	case WINSOCK_SO_LINGER: *host_name = SO_LINGER; return 0;
	case WINSOCK_SO_SNDBUF: *host_name = SO_SNDBUF; return 0;
	case WINSOCK_SO_RCVBUF: *host_name = SO_RCVBUF; return 0;
	case WINSOCK_SO_ERROR: *host_name = SO_ERROR; return 0;
	case WINSOCK_SO_TYPE: *host_name = SO_TYPE; return 0;
	default: return -1;
	}
}

int posix_socket_setsockopt(int socket, int level, int name, const void *value, int length)
{
	int host_level, host_name;

	if (translate_option(level, name, &host_level, &host_name) != 0)
	{
		/* Xbox-only options such as SO_ENCRYPT have nothing to do here */
		last_error = 0;
		return 0;
	}
	return succeed(setsockopt(socket, host_level, host_name, value, (socklen_t)length));
}

int posix_socket_getsockopt(int socket, int level, int name, void *value, int *length)
{
	int host_level, host_name;
	socklen_t socket_length = (socklen_t)*length;
	int result;

	if (translate_option(level, name, &host_level, &host_name) != 0)
	{
		last_error = WSAENOPROTOOPT;
		return -1;
	}
	result = getsockopt(socket, host_level, host_name, value, &socket_length);
	*length = (int)socket_length;
	return succeed(result);
}

int posix_socket_getsockname(int socket, void *address, int *address_length)
{
	socklen_t length = address_length ? (socklen_t)*address_length : 0;
	int result = getsockname(socket, address, address_length ? &length : NULL);

	if (address_length)
		*address_length = (int)length;
#ifdef HALO_SOCKADDR_LEN
	if (result >= 0 && address && address_length)
		from_host_address(address, address_length);
#endif
	if (result >= 0)
		port_moved_in(address, address_length);
	return succeed(result);
}

int posix_socket_getpeername(int socket, void *address, int *address_length)
{
	socklen_t length = address_length ? (socklen_t)*address_length : 0;
	int result = getpeername(socket, address, address_length ? &length : NULL);

	if (address_length)
		*address_length = (int)length;
#ifdef HALO_SOCKADDR_LEN
	if (result >= 0 && address && address_length)
		from_host_address(address, address_length);
#endif
	if (result >= 0)
		port_moved_in(address, address_length);
	return succeed(result);
}

int posix_socket_select(int *read, int *read_count, int *write, int *write_count,
	int *error, int *error_count, posix_long timeout_seconds, posix_long timeout_microseconds, int infinite)
{
	/* poll, which takes any descriptor (select none from FD_SETSIZE on,
	which a process allowed more files has), with select's readiness: read
	for data, the end or an error, write for room or an error, error for
	urgent data or (as Winsock's) a connect that failed */
	static const short events[3] = { POLLIN, POLLOUT, POLLPRI };
	static const short ready[3] = { POLLIN | POLLHUP | POLLERR, POLLOUT | POLLERR, POLLPRI | POLLERR };
	/* (larger sets, as internet play's thread waits on, in a buffer each
	thread keeps: not one allocation each time) */
	static __thread struct pollfd *buffer;
	static __thread int buffer_size;
	int *lists[3] = { read, write, error };
	int *counts[3] = { read_count, write_count, error_count };
	struct pollfd stack[256];
	struct pollfd *descriptors = stack;
	long long milliseconds = (long long)timeout_seconds * 1000 + ((long long)timeout_microseconds + 999) / 1000;
	int total = 0;
	int list, index;
	int result;

	for (list = 0; list < 3; list++)
	{
		if (!lists[list] || !counts[list])
			lists[list] = NULL;
		else
			total += *counts[list];
	}
	if (total > (int)(sizeof(stack) / sizeof(*stack)))
	{
		if (total > buffer_size)
		{
			struct pollfd *larger = realloc(buffer, sizeof(*buffer) * (size_t)total);

			if (!larger)
			{
				errno = ENOMEM;
				return fail();
			}
			buffer = larger;
			buffer_size = total;
		}
		descriptors = buffer;
	}
	total = 0;
	for (list = 0; list < 3; list++)
	{
		for (index = 0; lists[list] && index < *counts[list]; index++, total++)
		{
			descriptors[total].fd = lists[list][index];
			descriptors[total].events = events[list];
			descriptors[total].revents = 0;
		}
	}
	result = poll(descriptors, (nfds_t)total, infinite ? -1 :
		(int)(milliseconds < 0 ? 0 : milliseconds > INT_MAX ? INT_MAX : milliseconds));
	for (index = 0; index < total && result > 0; index++)
	{
		/* (as select fails on a descriptor that is not open) */
		if (descriptors[index].revents & POLLNVAL)
		{
			errno = EBADF;
			result = -1;
		}
	}
	if (result < 0)
		return fail();
	result = 0;
	total = 0;
	for (list = 0; list < 3; list++)
	{
		int kept = 0;

		for (index = 0; lists[list] && index < *counts[list]; index++, total++)
		{
			int descriptor = lists[list][index];
			int pending = 0;
			socklen_t length = sizeof(pending);

			if (!(descriptors[total].revents & ready[list]))
				continue;
			/* Winsock reports a socket writeable once its connect has
			succeeded; one whose connect failed is not (it is in the error
			set), where POSIX reports it writeable with the failure in
			SO_ERROR. The game takes writeable as connected
			(connect_endpoint). */
			if (list == 1 && getsockopt(descriptor, SOL_SOCKET, SO_ERROR, &pending, &length) == 0 && pending)
			{
				errno = pending;
				fail();
				continue;
			}
			lists[list][kept++] = descriptor;
		}
		if (lists[list])
			*counts[list] = kept;
		result += kept;
	}
	/* like Winsock, a select with nothing ready leaves the last error as it
	was: after a connect under way, still WSAEWOULDBLOCK, which the game
	reads as not connected yet */
	if (result > 0)
		last_error = 0;
	return result;
}

/* the first IPv4 address of an interface that is up, running, not
loopback and has these flags; or 0 */
static posix_ulong interface_address(unsigned int flags)
{
	struct ifaddrs *addresses, *entry;
	posix_ulong result = 0;

	if (getifaddrs(&addresses) != 0)
		return 0;
	for (entry = addresses; entry; entry = entry->ifa_next)
	{
		if (entry->ifa_addr && entry->ifa_addr->sa_family == AF_INET &&
			(entry->ifa_flags & (IFF_UP | IFF_RUNNING | flags)) == (IFF_UP | IFF_RUNNING | flags) &&
			!(entry->ifa_flags & IFF_LOOPBACK))
		{
			struct sockaddr_in *address = (struct sockaddr_in *)entry->ifa_addr;

			if ((ntohl(address->sin_addr.s_addr) >> 24) != 127)
			{
				result = address->sin_addr.s_addr;
				break;
			}
		}
	}
	freeifaddrs(addresses);
	return result;
}

posix_ulong posix_local_ipv4_address(void)
{
	struct sockaddr_in route;
	socklen_t length = sizeof(route);
	posix_ulong result = 0;
	int probe;

#ifdef __ANDROID__
	/* a phone's default route may be its mobile data (on Wi-Fi without the
	internet, or sharing its connection), which the local network cannot
	reach: first the local network's interface (Wi-Fi, or the one it
	shares its connection on), which alone of them has broadcasts */
	result = interface_address(IFF_BROADCAST);
	if (result)
		return result;
#endif
	/* the address the default route leaves from: a UDP socket "connected"
	to an internet address (a documentation one; nothing is sent) has it */
#ifdef SOCK_CLOEXEC
	probe = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
#else
	probe = socket(AF_INET, SOCK_DGRAM, 0);
#endif
	if (probe >= 0)
	{
		memset(&route, 0, sizeof(route));
		route.sin_family = AF_INET;
		route.sin_port = htons(9);
		route.sin_addr.s_addr = htonl(0xC6336401);
		if (connect(probe, (struct sockaddr *)&route, sizeof(route)) == 0 &&
			getsockname(probe, (struct sockaddr *)&route, &length) == 0 &&
			route.sin_addr.s_addr != htonl(INADDR_ANY) && (ntohl(route.sin_addr.s_addr) >> 24) != 127)
		{
			result = route.sin_addr.s_addr;
		}
		close(probe);
	}
	/* no route out (a network without the internet): the first interface
	that is up, running and not loopback */
	return result ? result : interface_address(0);
}

void posix_random_bytes(void *buffer, posix_ulong size)
{
#ifdef __APPLE__
	arc4random_buf(buffer, size);
#else
	unsigned char *cursor = buffer;

	while (size)
	{
		ssize_t count = getrandom(cursor, size, 0);

		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			break;
		cursor += count;
		size -= (posix_ulong)count;
	}
	if (size)
	{
		/* a kernel without getrandom, or a sandbox that refuses it */
		int descriptor = open("/dev/urandom", O_RDONLY | O_CLOEXEC);

		while (descriptor >= 0 && size)
		{
			ssize_t count = read(descriptor, cursor, size);

			if (count < 0 && errno == EINTR)
				continue;
			if (count <= 0)
				break;
			cursor += count;
			size -= (posix_ulong)count;
		}
		if (descriptor >= 0)
			close(descriptor);
	}
	/* the keys and invites made from these must not be guessable */
	if (size)
	{
		fputs("no random numbers from the system: cannot continue\n", stderr);
		abort();
	}
#endif
}

posix_ulong posix_resolve_ipv4(const char *host)
{
	struct addrinfo hints, *results;
	posix_ulong address = 0;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_DGRAM;
	if (getaddrinfo(host, NULL, &hints, &results) != 0)
		return 0;
	if (results && results->ai_addr && results->ai_addr->sa_family == AF_INET)
		address = ((struct sockaddr_in *)results->ai_addr)->sin_addr.s_addr;
	freeaddrinfo(results);
	return address;
}

/* macOS has no MSG_NOSIGNAL; its sockets are SO_NOSIGPIPE instead
(posix_socket_create) */
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

/* ---------- the process and the desktop */

int posix_command_line_argument(int index, char *buffer, posix_ulong size)
{
#ifdef __APPLE__
	int argc = *_NSGetArgc();
	char **argv = *_NSGetArgv();

	if (index >= 0 && index < argc && buffer && size > 0)
	{
		snprintf(buffer, size, "%s", argv[index]);
		return 1;
	}
	return 0;
#elif defined(__ANDROID__)
	(void)index;
	(void)buffer;
	(void)size;
	return 0;
#elif defined(HALO_UNIX_PLATFORM_NAME)
	/* (the other Unix hosts': port/unix/src/unix_host.c) */
	return halo_unix_command_line_argument(index, buffer, size);
#else
	char command_line[4096];
	ssize_t length;
	ssize_t offset = 0;
	int descriptor = open("/proc/self/cmdline", O_RDONLY);

	if (descriptor < 0 || !size)
		return descriptor >= 0 ? (close(descriptor), 0) : 0;
	length = read(descriptor, command_line, sizeof(command_line) - 1);
	close(descriptor);
	if (length <= 0)
		return 0;
	command_line[length] = '\0';
	/* the arguments are NUL-separated */
	while (index-- > 0)
	{
		offset += (ssize_t)strlen(command_line + offset) + 1;
		if (offset >= length)
			return 0;
	}
	snprintf(buffer, size, "%s", command_line + offset);
	return 1;
#endif
}

int posix_shift_key_held(void)
{
#if defined(__APPLE__) && TARGET_OS_OSX
	return (CGEventSourceFlagsState(kCGEventSourceStateCombinedSessionState) & kCGEventFlagMaskShift) ? 1 : 0;
#else
	return -1;
#endif
}

posix_ulong posix_process_id(void)
{
	return (posix_ulong)getpid();
}

int posix_user_secret(unsigned char *secret, int size)
{
#ifdef __ANDROID__
	(void)secret;
	(void)size;
	return 0;
#else
	/* in the user's runtime directory (theirs alone), else their home */
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	const char *home = getenv("HOME");
	char path[1024];
	int attempt;

	if (runtime && *runtime)
		snprintf(path, sizeof(path), "%s/halo-ce-universal.key", runtime);
	else if (home && *home)
		snprintf(path, sizeof(path), "%s/.halo-ce-universal.key", home);
	else
		return 0;
	for (attempt = 0; attempt < 3; attempt++)
	{
		struct stat status;
		int descriptor = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
		int ok;

		if (descriptor >= 0)
		{
			/* only one of the user's that no one else can read */
			ok = fstat(descriptor, &status) == 0 && S_ISREG(status.st_mode) && status.st_uid == getuid() &&
				!(status.st_mode & 077);
			if (ok && read(descriptor, secret, (size_t)size) != size)
			{
				/* a key cut short (a write that failed, or was stopped) is made
				again, but not one another copy is writing now */
				ok = 0;
				if (status.st_mtime + 2 < time(NULL) && unlink(path) == 0)
				{
					close(descriptor);
					continue;
				}
			}
			close(descriptor);
			return ok;
		}
		if (errno != ENOENT)
			return 0;
		descriptor = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
		/* (another copy of the game made it first: read that one) */
		if (descriptor < 0)
			continue;
		posix_random_bytes(secret, (posix_ulong)size);
		ok = write(descriptor, secret, (size_t)size) == size;
		close(descriptor);
		if (!ok)
			unlink(path);
		return ok;
	}
	return 0;
#endif
}

#if !defined(__ANDROID__) && !defined(__APPLE__)
/* runs a program with its arguments and waits for it; its exit status, or -1 */
static int run_program(char *const arguments[])
{
	extern char **environ;
	pid_t process;
	int status;

	if (posix_spawnp(&process, arguments[0], NULL, NULL, arguments, environ) != 0)
		return -1;
	if (waitpid(process, &status, 0) < 0)
		return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
#endif

#if !defined(__ANDROID__) && !defined(__APPLE__)
/* the file the desktop runs to start the game: an AppImage's, not the
executable in its mount, which is gone once the game exits */
static int launch_executable(char *executable, size_t size)
{
	const char *appimage = getenv("APPIMAGE");
	ssize_t length = readlink("/proc/self/exe", executable, size - 1);

#ifdef __FreeBSD__
	/* (FreeBSD mounts no /proc of its own by default: the kernel says) */
	if (length <= 0)
	{
		int name[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1 };
		size_t used = size;

		length = sysctl(name, 4, executable, &used, NULL, 0) == 0 && used > 1 ? (ssize_t)used - 1 : -1;
	}
#endif
	if (length <= 0)
		return 0;
	executable[length] = '\0';
	/* (APPIMAGE only for the executable its own mount runs: APPDIR's, which
	the AppImage's runtime sets beside it) */
	if (appimage && *appimage && appimage[0] == '/')
	{
		const char *appdir = getenv("APPDIR");
		size_t appdir_length = appdir ? strlen(appdir) : 0;

		while (appdir_length > 1 && appdir[appdir_length - 1] == '/')
			appdir_length--;
		if (appdir_length > 1 && !strncmp(executable, appdir, appdir_length) && executable[appdir_length] == '/')
			snprintf(executable, size, "%s", appimage);
	}
	return 1;
}

/* the user's desktop entries' folder (XDG_DATA_HOME's applications, else
~/.local/share/applications) */
static int applications_directory(char *directory, size_t size)
{
	const char *data_home = getenv("XDG_DATA_HOME");
	const char *home = getenv("HOME");

	if (data_home && *data_home)
		snprintf(directory, size, "%s/applications", data_home);
	else if (home && *home)
		snprintf(directory, size, "%s/.local/share/applications", home);
	else
		return 0;
	return 1;
}
#endif

#if !defined(__ANDROID__) && !defined(__APPLE__)
/* a small text file's text (cut at size - 1 bytes): 1, or 0 if it can't be
read */
static int read_small_file(const char *path, char *text, size_t size)
{
	FILE *file = fopen(path, "r");
	size_t length;

	if (!file)
		return 0;
	length = fread(text, 1, size - 1, file);
	fclose(file);
	text[length] = 0;
	return 1;
}

static int file_exists(const char *path)
{
	return access(path, F_OK) == 0;
}

/* the text of the desktop entry name in the user's applications folder
(directory) or the system's ($XDG_DATA_DIRS' applications), into text: 1,
or 0 if none has it */
static int find_desktop_entry(const char *directory, const char *name, char *text, size_t size)
{
	const char *data_dirs = getenv("XDG_DATA_DIRS");
	char path[1200];
	const char *cursor;

	if (!name[0])
		return 0;
	snprintf(path, sizeof(path), "%s/%s", directory, name);
	if (read_small_file(path, text, size))
		return 1;
	if (!data_dirs || !*data_dirs)
		data_dirs = "/usr/local/share:/usr/share";
	for (cursor = data_dirs; *cursor;)
	{
		size_t length = strcspn(cursor, ":");

		if (length && length < 1024)
		{
			snprintf(path, sizeof(path), "%.*s/applications/%s", (int)length, cursor, name);
			if (read_small_file(path, text, size))
				return 1;
		}
		cursor += length;
		if (*cursor == ':')
			cursor++;
	}
	return 0;
}

/* runs a program with its arguments, its standard output into text (size
bytes, cut there); its exit status, or -1 if it could not be run */
static int run_program_output(char *const arguments[], char *text, size_t size)
{
	extern char **environ;
	posix_spawn_file_actions_t actions;
	pid_t process;
	int ends[2], status, spawned;
	size_t used = 0;

	text[0] = 0;
	if (pipe(ends) != 0)
		return -1;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, ends[1], STDOUT_FILENO);
	posix_spawn_file_actions_addclose(&actions, ends[0]);
	posix_spawn_file_actions_addclose(&actions, ends[1]);
	spawned = posix_spawnp(&process, arguments[0], &actions, NULL, arguments, environ);
	posix_spawn_file_actions_destroy(&actions);
	close(ends[1]);
	if (spawned != 0)
	{
		close(ends[0]);
		return -1;
	}
	for (;;)
	{
		char buffer[256];
		ssize_t count = read(ends[0], buffer, sizeof(buffer));

		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			break;
		if (used + 1 < size)
		{
			size_t kept = (size_t)count < size - 1 - used ? (size_t)count : size - 1 - used;

			memcpy(text + used, buffer, kept);
			used += kept;
		}
	}
	text[used] = 0;
	close(ends[0]);
	while (waitpid(process, &status, 0) < 0)
	{
		if (errno != EINTR)
			return -1;
	}
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* the default handler of x-scheme-handler/halo, as xdg-open finds it (xdg-mime
query default: the desktop's own mimeapps.list, the system's, and the
handlers' caches), "" for none: 1, or 0 if it can't be asked (no xdg-mime) */
static int current_link_handler(char *name, int size)
{
	char mime_type[] = LINK_REGISTER_MIME_TYPE;
	char *arguments[] = { "xdg-mime", "query", "default", mime_type, NULL };
	char text[512];
	int status = run_program_output(arguments, text, sizeof(text));

	name[0] = 0;
	/* (127: the shell's "not found", for a posix_spawnp that runs one) */
	if (status < 0 || status == 127)
		return 0;
	link_register_query_answer(text, name, size);
	return 1;
}
#endif

int posix_register_url_scheme(const char *scheme, const char *description)
{
#if defined(__ANDROID__) || defined(__APPLE__)
	(void)scheme;
	(void)description;
#ifdef __APPLE__
	/* the application bundle declares it (port/macos/Info.plist) */
	return 1;
#else
	return 0;
#endif
#else
	/* chupathingy-links.desktop, the scheme's handler (as xdg-open reads it),
	unless the user's handler is another program's (link_register.h) */
	char executable[1024], directory[1024], current[256], text[4096];
	int make_default = 0;
	int result;

	(void)description;
	if (strcmp(scheme, LINK_REGISTER_SCHEME) || !launch_executable(executable, sizeof(executable)) ||
		!applications_directory(directory, sizeof(directory)))
	{
		return 0;
	}
	/* (without xdg-mime nothing can say which handler is the user's, nor
	make this one theirs: nothing is written) */
	if (!current_link_handler(current, sizeof(current)))
		return 0;
	mkdir(directory, 0755);
	result = link_register_desktop_file(directory, current,
		find_desktop_entry(directory, current, text, sizeof(text)) ? text : NULL, executable, file_exists,
		&make_default);
	if (make_default)
	{
		char mime_type[] = LINK_REGISTER_MIME_TYPE;
		char name[] = LINK_REGISTER_DESKTOP_NAME;
		char *arguments[] = { "xdg-mime", "default", name, mime_type, NULL };

		run_program(arguments);
	}
	if (result == DISCORD_REGISTER_LEFT)
		return -1;
	return result == DISCORD_REGISTER_WRITTEN || result == DISCORD_REGISTER_UNCHANGED;
#endif
}


int posix_register_discord_launch(const char *application)
{
#if defined(__ANDROID__) || (defined(__APPLE__) && !TARGET_OS_OSX)
	/* (an app declares its links: iOS's and Android's have no Discord) */
	(void)application;
	return DISCORD_REGISTER_NONE;
#elif defined(__APPLE__)
	/* the bundle declares discord-<application> (port/macos/Info.plist):
	made its handler, as the SDK does for a bundle, unless another
	program's is. A games/<application>.json an earlier version wrote, a
	shell command that Discord opened as a page, goes */
	char path[1024], text[512];
	const char *home = getenv("HOME");

	if (!discord_register_application_valid(application))
		return DISCORD_REGISTER_FAILED;
	if (home && *home)
	{
		FILE *file;

		snprintf(path, sizeof(path), "%s/Library/Application Support/discord/games/%s.json", home, application);
		file = fopen(path, "r");
		if (file)
		{
			size_t length = fread(text, 1, sizeof(text) - 1, file);

			fclose(file);
			text[length] = 0;
			if (discord_register_old_json_ours(text))
				remove(path);
		}
	}
	return macos_register_discord_scheme(application);
#else
	/* discord-<application>.desktop, the scheme's handler (as xdg-open
	reads it) */
	char executable[1024], directory[1024], name[128];
	int result;

	if (!launch_executable(executable, sizeof(executable)) || !applications_directory(directory, sizeof(directory)))
		return DISCORD_REGISTER_FAILED;
	mkdir(directory, 0755);
	result = discord_register_desktop_file(directory, application, executable, name, sizeof(name));
	if (result == DISCORD_REGISTER_WRITTEN)
	{
		char mime_type[160];
		char *arguments[] = { "xdg-mime", "default", name, mime_type, NULL };

		snprintf(mime_type, sizeof(mime_type), "x-scheme-handler/discord-%s", application);
		run_program(arguments);
	}
	return result;
#endif
}

/* ---------- Discord's local socket */

int posix_discord_connect(void)
{
#ifdef __ANDROID__
	return -1;
#else
	/* where Discord (and its Flatpak and Snap packages) put discord-ipc-N */
	static const char *const variables[] = { "XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP" };
	static const char *const subdirectories[] = { "", "app/com.discordapp.Discord/", "snap.discord/",
		".flatpak/dev.vencord.Vesktop/xdg-run/" };
	const char *directories[5];
	int directory_count = 0;
	int index;

	for (index = 0; index < (int)(sizeof(variables) / sizeof(*variables)); index++)
	{
		const char *value = getenv(variables[index]);

		if (value && *value)
			directories[directory_count++] = value;
	}
	directories[directory_count++] = "/tmp";
	for (index = 0; index < directory_count; index++)
	{
		int subdirectory;

		for (subdirectory = 0; subdirectory < (int)(sizeof(subdirectories) / sizeof(*subdirectories)); subdirectory++)
		{
			int number;

			for (number = 0; number < 10; number++)
			{
				struct sockaddr_un address;
				int socket_descriptor;
				const char *dir = directories[index];
				const char *subdir = subdirectories[subdirectory];
				size_t dirlen = strlen(dir);
				int has_slash = (dirlen > 0 && dir[dirlen - 1] == '/');

				memset(&address, 0, sizeof(address));
				address.sun_family = AF_UNIX;
				if (has_slash)
				{
					snprintf(address.sun_path, sizeof(address.sun_path), "%s%sdiscord-ipc-%d",
						dir, subdir, number);
				}
				else
				{
					snprintf(address.sun_path, sizeof(address.sun_path), "%s/%sdiscord-ipc-%d",
						dir, subdir, number);
				}
				if (access(address.sun_path, F_OK) != 0)
					continue;
				/* (not blocking: a client that does not take connections is
				passed over) */
#ifdef __APPLE__
				socket_descriptor = socket(AF_UNIX, SOCK_STREAM, 0);
				if (socket_descriptor >= 0)
				{
					int nosigpipe = 1;

					setsockopt(socket_descriptor, SOL_SOCKET, SO_NOSIGPIPE, &nosigpipe, sizeof(nosigpipe));
					fcntl(socket_descriptor, F_SETFL, fcntl(socket_descriptor, F_GETFL) | O_NONBLOCK);
				}
#else
				socket_descriptor = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
#endif
				if (socket_descriptor < 0)
					return -1;

				fcntl(socket_descriptor, F_SETFD, FD_CLOEXEC);

				if (connect(socket_descriptor, (struct sockaddr *)&address, sizeof(address)) == 0)
				{
#ifdef SO_PEERCRED
					/* only this user's Discord (in /tmp another user may make
					the socket, and would be given the invite) */
					struct ucred credentials;
					socklen_t length = sizeof(credentials);

					if (getsockopt(socket_descriptor, SOL_SOCKET, SO_PEERCRED, &credentials, &length) == 0 &&
						credentials.uid == getuid())
					{
						return socket_descriptor;
					}
#elif defined(__APPLE__)
					/* (the same, as macOS tells it: /tmp is everyone's) */
					uid_t user;
					gid_t group;

					if (getpeereid(socket_descriptor, &user, &group) == 0 && user == getuid())
						return socket_descriptor;
#else
					return socket_descriptor;
#endif
				}
				close(socket_descriptor);
			}
		}
	}
	return -1;
#endif
}

int posix_discord_write(int handle, const void *buffer, int length)
{
	for (;;)
	{
#ifdef MSG_NOSIGNAL
		ssize_t written = send(handle, buffer, (size_t)length, MSG_NOSIGNAL | MSG_DONTWAIT);
#else
		/* (SO_NOSIGPIPE on the socket) */
		ssize_t written = send(handle, buffer, (size_t)length, MSG_DONTWAIT);
#endif

		if (written >= 0)
			return (int)written;
		if (errno != EINTR)
			return errno == EAGAIN ? 0 : -1;
	}
}

int posix_discord_read(int handle, void *buffer, int length)
{
#ifdef MSG_DONTWAIT
	ssize_t count = recv(handle, buffer, (size_t)length, MSG_DONTWAIT);
#else
	ssize_t count = recv(handle, buffer, (size_t)length, 0);
#endif

	if (count > 0)
		return (int)count;
	if (count < 0 && (errno == EAGAIN || errno == EINTR))
		return 0;
	return -1;
}

void posix_discord_close(int handle)
{
	if (handle >= 0)
		close(handle);
}

#if defined(__APPLE__) && !defined(HALO_IOS)
/* the Mac's hardware UUID (System Information's, IOPlatformUUID), as text, 0
if it cannot be read (p2p.c's hardware id; Linux has /etc/machine-id, which
macOS does not) */
int posix_hardware_id_source(char *text, int size)
{
	uuid_t identifier;
	struct timespec wait = { 1, 0 };
	uuid_string_t string;

	if (size <= 0 || gethostuuid(identifier, &wait) != 0)
		return 0;
	uuid_unparse_upper(identifier, string);
	snprintf(text, (size_t)size, "%s", string);
	return text[0] != 0;
}
#endif

void posix_socket_traffic(unsigned long long *sent, unsigned long long *received)
{
	*sent = __atomic_load_n(&traffic.sent, __ATOMIC_RELAXED);
	*received = __atomic_load_n(&traffic.received, __ATOMIC_RELAXED);
}
