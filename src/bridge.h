#ifndef __SRC_BRIDGE_H
#define __SRC_BRIDGE_H

#include <cstdint>
#include <string>
#include <map>
#include "fixed_buffer.h"


class Bridge final
{
protected:
	struct ip_addr_t
	{
		uint8_t a[4];

		inline ip_addr_t& operator=(const ip_addr_t& o)
		{
			memcpy(a, o.a, sizeof(a) / sizeof(*a));

			return *this;
		}

		inline bool operator<(const ip_addr_t& o) const
		{
			for (unsigned i = 0; i < sizeof(a) / sizeof(*a); i++)
			{
				if (a[i] < o.a[i])
					return true;
				if (a[i] > o.a[i])
					return false;
			}

			return false;
		}

	} __attribute__((__packed__));

	struct ether_addr_t
	{
		uint8_t a[6];

		inline ether_addr_t& operator=(const ether_addr_t& o)
		{
			memcpy(a, o.a, sizeof(a) / sizeof(*a));

			return *this;
		}

	} __attribute__((__packed__));

	const ether_addr_t ether_addr_bcast{.a = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};


	const std::string port_a;
	const std::string port_b;

	int fd_a = -1;
	int fd_b = -1;

	unsigned ifindex_a = -1;
	unsigned ifindex_b = -1;

	uint8_t mac_a[6]{};
	uint8_t mac_b[6]{};

	void initialize();
	void cleanup();

	void handle_ingress(int fd);

	fixed_buffer ingress_buffer{9214};

	std::map<ip_addr_t, ether_addr_t> arp_cache;
	void cache_ip(const ip_addr_t& ip, const ether_addr_t& mac);
	ether_addr_t resolve_ip(const ip_addr_t& ip);
	ether_addr_t resolve_ip_or_bcast(const ip_addr_t& ip);

public:
	Bridge(const std::string& port_a, const std::string& port_b);
	~Bridge();

	void main();
};

#endif /* __SRC_BRIDGE_H */
