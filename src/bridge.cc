#include "bridge.h"
#include <cstring>
#include <system_error>
#include <stdexcept>
#include "proto.h"

extern "C" {
#include <sys/socket.h>
#include <unistd.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/ethernet.h>
#include <linux/ip.h>
#include <linux/ipv6.h>
}

using namespace std;


const uint8_t mac_bcast[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
const uint8_t mac_0[6] = {0, 0, 0, 0, 0, 0};


Bridge::Bridge(const string& port_a, const string& port_b)
	: port_a(port_a), port_b(port_b)
{
	try
	{
		initialize();
	}
	catch (...)
	{
		cleanup();
		throw;
	}
}

Bridge::~Bridge()
{
	cleanup();
}


void Bridge::initialize()
{
	/* Open network interfaces */
	fd_a = socket(AF_PACKET, SOCK_RAW, 0);
	if (fd_a < 0)
		throw system_error(errno, generic_category(), "socket()");

	ifindex_a = if_nametoindex(port_a.c_str());
	if (ifindex_a == 0)
		throw runtime_error("Unknown interface for port A.");

	struct sockaddr_ll bind_addr{};
	bind_addr.sll_family = AF_PACKET;
	bind_addr.sll_protocol = htons(ETH_P_ALL);
	bind_addr.sll_ifindex = ifindex_a;

	if (bind(fd_a, (const sockaddr*) &bind_addr, sizeof(bind_addr)) < 0)
		throw system_error(errno, generic_category(), "bind()");


	fd_b = socket(AF_PACKET, SOCK_RAW, 0);
	if (fd_b < 0)
		throw system_error(errno, generic_category(), "socket()");

	ifindex_b = if_nametoindex(port_b.c_str());
	if (ifindex_b == 0)
		throw runtime_error("Unknown interface for port B.");

	bind_addr.sll_ifindex = ifindex_b;

	if (bind(fd_b, (const sockaddr*) &bind_addr, sizeof(bind_addr)) < 0)
		throw system_error(errno, generic_category(), "bind()");

	/* Read MAC addresses of ports */
	struct ifreq ifr{};

	strncpy(ifr.ifr_name, port_a.c_str(), IFNAMSIZ);
	ifr.ifr_name[IFNAMSIZ - 1] = '\0';

	if (ioctl(fd_a, SIOCGIFHWADDR, &ifr) < 0)
		throw system_error(errno, generic_category(), "ioctl(SIOCGIFHWADDR)");

	memcpy(&mac_a, ifr.ifr_hwaddr.sa_data, ETH_ALEN);


	strncpy(ifr.ifr_name, port_b.c_str(), IFNAMSIZ);
	ifr.ifr_name[IFNAMSIZ - 1] = '\0';

	if (ioctl(fd_b, SIOCGIFHWADDR, &ifr) < 0)
		throw system_error(errno, generic_category(), "ioctl(SIOCGIFHWADDR)");

	memcpy(&mac_b, ifr.ifr_hwaddr.sa_data, ETH_ALEN);
}

void Bridge::cleanup()
{
	if (fd_a >= 0)
		close(fd_a);

	if (fd_b >= 0)
		close(fd_b);
}


void Bridge::main()
{
	struct pollfd pfds[2]{};
	pfds[0].fd = fd_a;
	pfds[0].events = POLLIN;
	pfds[1].fd = fd_b;
	pfds[1].events = POLLIN;

	for (;;)
	{
		pfds[0].revents = 0;
		pfds[1].revents = 0;

		auto ret = poll(pfds, sizeof(pfds) / sizeof(*pfds), -1);
		if (ret < 0)
			throw system_error(errno, generic_category(), "poll()");
		if (ret == 0)
			continue;

		if (pfds[0].revents & POLLIN)
			handle_ingress(fd_a);

		if (pfds[1].revents & POLLIN)
			handle_ingress(fd_b);
	}
}


void Bridge::handle_ingress(int fd)
{
	char err_buf[256];

	/* Read a packet */
	auto len = recv(fd, ingress_buffer.ptr(), ingress_buffer.get_size(), 0);

	if (len <= 0)
	{
		fprintf(stderr, "Reading from port %s failed: %s\n",
				fd == fd_a ? "A" : "B",
				strerror_r(errno, err_buf, sizeof(err_buf) / sizeof(*err_buf)));

		return;
	}

	auto eth = (struct ether_header*) ingress_buffer.ptr();

	/* Filter packets that shall not be forwarded and adapt packet */
	auto& port_mac = fd == fd_a ? mac_a : mac_b;
	auto& other_mac = fd == fd_a ? mac_b : mac_a;

	bool is_mcast = eth->ether_dhost[0] & 0x01;
	if (memcmp(eth->ether_dhost, port_mac, ETH_ALEN) != 0 && !is_mcast)
		return;

	if (eth->ether_type == htons(ETHERTYPE_ARP))
	{
		auto arp = (struct arphdr*) (eth + 1);

		if (arp->ar_op == htons(1))
		{
			/* Request */
			cache_ip(
					*((const ip_addr_t*) arp->ar_sip),
					*((const ether_addr_t*) arp->ar_sha)
			);

			memcpy(arp->ar_sha, other_mac, ETH_ALEN);

			if (!is_mcast)
			{
				memcpy(
						eth->ether_dhost,
						resolve_ip_or_bcast(*((const ip_addr_t*) &arp->ar_tip)).a,
						ETH_ALEN);
			}
		}
		else if (arp->ar_op == htons(2))
		{
			/* Reply */
			cache_ip(
					*((const ip_addr_t*) arp->ar_sip),
					*((const ether_addr_t*) arp->ar_sha)
			);

			memcpy(arp->ar_sha, other_mac, ETH_ALEN);

			auto tmac = resolve_ip(*((const ip_addr_t*) arp->ar_tip));
			memcpy(arp->ar_tha, tmac.a, ETH_ALEN);

			if (!is_mcast)
				memcpy(eth->ether_dhost, tmac.a, ETH_ALEN);
		}
		else
		{
			return;
		}
	}
	else if (eth->ether_type == htons(ETHERTYPE_IP))
	{
		auto ip = (struct iphdr*) (eth+1);

		if (!is_mcast)
		{
			memcpy(
					eth->ether_dhost,
					resolve_ip_or_bcast(*((const ip_addr_t*) &ip->daddr)).a,
					ETH_ALEN);
		}
	}
	else if (eth->ether_type == htons(ETHERTYPE_IPV6))
	{
		return;

		auto ip6 = (struct ipv6hdr*) (eth+1);

		if (ip6->nexthdr != 0x3a)
			return;
	}
	else
	{
		return;
	}

	memcpy(eth->ether_shost, other_mac, ETH_ALEN);

	/* Forward the packet to port ~X */
	struct sockaddr_ll daddr{};
	daddr.sll_family = AF_PACKET;
	daddr.sll_ifindex = fd == fd_a ? ifindex_b : ifindex_a;

	auto ret = sendto(
			fd == fd_a ? fd_b : fd_a,
			ingress_buffer.ptr(),
			len,
			0,
			(const sockaddr*) &daddr, sizeof(daddr));

	if (ret != len)
	{
		fprintf(stderr, "Sending on port %s failed: %s\n",
				fd == fd_a ? "B" : "A",
				strerror_r(errno, err_buf, sizeof(err_buf) / sizeof(*err_buf)));

		return;
	}
}


void Bridge::cache_ip(const ip_addr_t& ip, const ether_addr_t& mac)
{
	arp_cache[ip] = mac;
}

Bridge::ether_addr_t Bridge::resolve_ip(const ip_addr_t& ip)
{
	auto i = arp_cache.find(ip);
	if (i != arp_cache.end())
		return i->second;

	return ether_addr_t{};
}

Bridge::ether_addr_t Bridge::resolve_ip_or_bcast(const ip_addr_t& ip)
{
	auto i = arp_cache.find(ip);
	if (i != arp_cache.end())
		return i->second;

	return ether_addr_bcast;
}
