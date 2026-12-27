#include "ping.h"

#include <netinet/in.h>
#include <netinet/ip_icmp.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define PAYLOAD 56

static long long microseconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000000 + now.tv_nsec / 1000;
}

// waits until "until" for "q", or for the reply if there is a socket to watch
static int wait_for(int fd, long long until, volatile sig_atomic_t* stop, unsigned short sequence)
{
	struct pollfd fds[2] = { { .fd = STDIN_FILENO, .events = POLLIN }, { .fd = fd, .events = POLLIN } };

	while (!*stop)
	{
		long long left = until - microseconds();
		if (left <= 0) break;
		if (poll(fds, 2, (int)(left / 1000) + 1) <= 0) continue;

		if (fds[0].revents != 0)
		{
			char c;
			if (read(STDIN_FILENO, &c, 1) <= 0 || c == 'q' || c == 'Q') *stop = 1;
		}
		if (fds[1].revents != 0)
		{
			unsigned char reply[sizeof(struct icmphdr) + PAYLOAD];
			struct icmphdr header;

			if (recv(fd, reply, sizeof(reply), 0) != (ssize_t)sizeof(reply)) return 0;
			memcpy(&header, reply, sizeof(header));
			if (header.type == ICMP_ECHOREPLY && ntohs(header.un.echo.sequence) == sequence) return 1;
		}
	}
	return 0;
}

void ping_run(const unsigned char address[4], volatile sig_atomic_t* stop)
{
	struct sockaddr_in to = { .sin_family = AF_INET };
	unsigned long sent = 0, answered = 0;
	struct termios old;
	int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, IPPROTO_ICMP);

	if (fd < 0)
	{
		printf("ping: this Linux doesn't let programs ping (see net.ipv4.ping_group_range)\n");
		return;
	}
	memcpy(&to.sin_addr, address, 4);

	// so that "q" needs no Return
	int terminal = tcgetattr(STDIN_FILENO, &old) == 0;
	if (terminal)
	{
		struct termios keys = old;
		keys.c_lflag &= (tcflag_t)~(ICANON | ECHO);
		tcsetattr(STDIN_FILENO, TCSANOW, &keys);
	}

	for (unsigned short sequence = 1; !*stop; sequence++)
	{
		unsigned char echo[sizeof(struct icmphdr) + PAYLOAD] = { ICMP_ECHO };
		struct icmphdr header = { .type = ICMP_ECHO, .un.echo.sequence = htons(sequence) };
		long long start = microseconds();

		memcpy(echo, &header, sizeof(header));
		int ok = sendto(fd, echo, sizeof(echo), 0, (struct sockaddr*)&to, sizeof(to))
				== (ssize_t)sizeof(echo) && wait_for(fd, start + 2000000, stop, sequence);
		long long took = microseconds() - start;
		if (*stop && !ok) break;

		sent++;
		if (ok)
		{
			answered++;
			printf("64 bytes from %u.%u.%u.%u - time: %lld.%lld ms\n", address[0], address[1],
					address[2], address[3], took / 1000, took % 1000 / 100);
		}
		else printf("no reply from %u.%u.%u.%u\n", address[0], address[1], address[2], address[3]);
		fflush(stdout);
		// the rest of the second, deaf to stray replies
		wait_for(-1, start + 1000000, stop, 0);
	}

	if (terminal) tcsetattr(STDIN_FILENO, TCSANOW, &old);
	close(fd);
	*stop = 0;
	printf("%lu sent, %lu answered\n", sent, answered);
}
