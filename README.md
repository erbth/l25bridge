A layer 2.5 bridge to connect two layer 2 network segments while masquerading
MAC addresses.


# How it works

The bridge has exactly two ports (let's call them A and B), each of which is
connected to a network segment that that usually belongs to a single layer 2
network. However to not couple the two segments directly, no MAC addresses from
one segment may be used in the other. However layer 3 addresses shall be
exchanged, and typically both segments belong to the same set of layer 3
networks. In fact the two segments shall be invisible to layer 3, which means
that layer 3 shall not have to care in which segment a station lives.

Assume that all traffic across the bridge uses a layer 3 protocol, i.e. in our
case IPv4 or IPv6. For now, ignore address resolution/neighbor disovery on
layer 2. If a packet arrives at port X (which might be A or B), it is either a
unicast of multicast packet (and we treat broadcast simply as multicast). If it
is a unicast packet, it would not have arrived at the bridge if it belongs to
the segment of port X. Therefore, we forward it to segment ~X (which is A in
case X is B and vice versa) and rewrite it's source MAC address to be the one
of bridge port ~X. Also, we need to rewrite the destination MAC address to the
correct one. Since we assumed neighbor discovery is trivial, we know that MAC
address from our database and can therefore set it accordingly. If the packet's
destination was a multicast address, we do the same, but keep the target MAC
address in place - if it is a non-broadcast multicast MAC address, it follows
from the layer 3 address (both IPv4 and IPv6 use a scheme to derive the layer 2
multicast address from a layer 3 multicast address) and is therefore the same
in both segments. And the broadcast address is of course the same, too.

In practice, however, it turns out that neighbor discovery is neither trivial
nor can it be ignored. This is the result of asking the following two
questions:

  (a) What do we do if the target IP's MAC address is not known?

  (b) What do we do if someone asks about a MAC address mapping in the segment
      of port X?

As for (a), we do what every multiport Ethernet bridge (commonly referred to as
'switch' these days) does: we flood the packet. However we only have two ports,
and one was the ingress port of the packet, which means we have to find a way
to make all downstream switches flood the packet. One would be using a
non-existent MAC address as destination address, but then no station would
accept the packet and it would get lost (apart from that it is expensive to
find a universally non-existent MAC address - one would have to acquire an OUI
for that, and then still hope that noone reuses one's MAC addresses...).
Therefore, we set the destination to the broadcast layer 2 address and hope for
the best. Note that an alternative would be simply dropping the packet, as at
some point neighbor discovery will have happened and therefore a retried
transmission by the source station will reach its target - however broadcasting
the packet seems as good a solution as this.

(b) is harder to answer. If we receive an ARP request or a Neighbor
Solicitation on port X, we forward it to port ~X and replace the source
address. If the destination address is a multicast address, we leave it in
place, and if not, we replace it as per our mapping table. However if the
destination address is a unicast address and we don't know its mapping, we drop
the packet.

If we receive an ARP reply or a Neighbor Advertisement on port X, we forward it
on port ~X and replace its source address, therefore making us the target of
traffic to the corresponding layer 3 address. The interesting question is how
to rewrite the destination address. We could not include it in the ARP request
that caused this reply, therefore we cannot guess who asked for it. Therefore,
just replace it with the broadcast address and hope for the best - in the worst
case we can always transform it into an gratuitous ARP reply or an unsolicited
neighbor advertisement. Note that everything we described for ARP here works
for NDP in a similar way.

## Populating the internal layer 3 -> layer 2 address table

We don't send ARP/NDP requests ourselves, but observe that we observe all
requests that cross the bridge, since we are the bridge. Therefore we can
populate our database transparently as we see ARP replies. Note that we don't
need to oudate our table (except to keep it within memory bounds) since we
never send ARP/NDP replies - we can "piggyback" on the stations themselves
refreshing their neighbor databases.


Disclaimer: Obviously RFC1925 §3 applies to this work.
