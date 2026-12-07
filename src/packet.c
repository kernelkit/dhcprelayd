/* dhcprelayd

   Copyright (c) 2004,2008 Simon Kelley
   Copyright (c) 2018 Westermo Teleindustri AB

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; version 2 dated June, 1991, or
   (at your option) version 3 dated 29 June, 2007.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "config.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/if_arp.h>
#include <linux/if_ether.h>

#include "logging.h"
#include "packet.h"
#include "options.h"
#include "conf.h"
#include <unistd.h>
#include "queue.h"
#include "misc.h"
#include "status.h"

union {
	struct cmsghdr align;	/* this ensures alignment */
	char control[CMSG_SPACE(sizeof(struct in_pktinfo))];
} control_u;

/* The interface or port with @ifindex, NULL if not found */
conf_iface_t *find_iface(conf_t *cfg, int ifindex)
{
	conf_group_t *group;
	conf_iface_t *iface;

	TAILQ_FOREACH(group, &cfg->group_list, link) {
		TAILQ_FOREACH(iface, &group->iface_list, link) {
			if (iface->ifindex == ifindex)
				return iface;
		}
	}
	return NULL;
}

/* Search for group by giaddr. 
 * @Return  NULL if not found. */
conf_group_t *find_group_by_giaddr(conf_t *cfg, struct in_addr giaddr)
{
	conf_group_t *entry;
	conf_iface_t *entry2;

	TAILQ_FOREACH(entry, &cfg->group_list, link) {
		TAILQ_FOREACH(entry2, &entry->iface_list, link) {
			if ((in_addr_t)entry->giaddr == giaddr.s_addr)
				return entry;
		}
	}
	return NULL;
}

/* Is already gatewayed by us? 
 * TODO: Is this needed? Inherited from original dhcp-helper */
static int is_local_gw(conf_t *cfg, in_addr_t s_addr)
{
	conf_group_t *entry;

	TAILQ_FOREACH(entry, &cfg->group_list, link) {
		if (s_addr == (in_addr_t)entry->giaddr)
			return 1;
	}
	return 0;
}

/* The servers of @group, or the global ones */
struct server_list *servers(conf_t *cfg, conf_group_t *group)
{
	return TAILQ_EMPTY(&group->server_list) ? &cfg->server_list : &group->server_list;
}

/*
 * A server on this system, at 127.0.0.1, replies from the gateway address.
 * The kernel drops that source address from the network, as a martian.
 */
static conf_server_t *from_server(conf_t *cfg, conf_group_t *group, in_addr_t src)
{
	conf_server_t *server;

	TAILQ_FOREACH(server, servers(cfg, group), link) {
		if ((in_addr_t)server->addr == src)
			return server;
		if (ntohl(server->addr) >> IN_CLASSA_NSHIFT == IN_LOOPBACKNET && src == (in_addr_t)group->giaddr)
			return server;
	}

	return NULL;
}

/* Count a reply from @server on the port its request was relayed from */
static void count_reply(conf_group_t *group, conf_server_t *server, struct dhcp_packet *packet, ssize_t sz)
{
	conf_iface_t *iface;

	server->stats.replies++;
	server->stats.last_reply = time(NULL);
	status_changed();

	TAILQ_FOREACH(iface, &group->iface_list, link) {
		if (iface->stats.client.xid != packet->xid || memcmp(iface->stats.client.mac, packet->chaddr, ETH_ALEN))
			continue;

		iface->stats.replies++;
		if (packet->yiaddr.s_addr &&
		    !strcmp(message_type((struct dhcp_packet_with_opts *)packet, sz), "ACK")) {
			iface->stats.client.addr = packet->yiaddr;
			iface->stats.client.server.s_addr = server->addr;
		}
		break;
	}
}

static int valid(struct dhcp_packet *packet, ssize_t sz)
{
	if (sz < (ssize_t)sizeof(*packet))
		return 0;

	/* rfc1542 says discard if > 16 */
	if (packet->hops > 16)
		return 0;

	return packet->hlen <= DHCP_CHADDR_MAX;
}

/* What @packet is and who it is from or for, for the log */
static const char *describe(struct dhcp_packet *packet, ssize_t sz)
{
	static char buf[64];
	const char *client = "unknown";

	if (packet->htype == ARPHRD_ETHER && packet->hlen == ETH_ALEN)
		client = mac_ntoa(packet->chaddr);
	snprintf(buf, sizeof(buf), "%s (client %s, xid %08x)",
		 message_type((struct dhcp_packet_with_opts *)packet, sz), client, ntohl(packet->xid));

	return buf;
}

/* A request on @iface is dropped, the format and the rest say why */
static void dropped(conf_iface_t *iface, struct dhcp_packet *packet, ssize_t sz, const char *format, ...)
{
	char ifname[IF_NAMESIZE] = "?", why[96];
	va_list args;

	iface->stats.dropped++;
	if (log_limited())
		return;

	va_start(args, format);
	vsnprintf(why, sizeof(why), format, args);
	va_end(args);

	if_indextoname(iface->ifindex, ifname);
	syslog2(LOG_NOTICE, "Dropping %s on %s: %s", describe(packet, sz), ifname, why);
}

/* @mac is the Ethernet source address, NULL for a request to udp-listen-port, not checked */
int handle_request(conf_t *cfg, conf_iface_t *iface, struct dhcp_packet *packet, ssize_t sz, const unsigned char *mac)
{
	conf_group_t *group = iface->group;
	int ifindex = iface->ifindex;
	struct sockaddr_in saddr;
	conf_server_t *server;
	int direct;

	if (!valid(packet, sz))
		return 1;
	packet->hops++;
	iface->stats.requests++;
	status_changed();

	memset(&saddr, 0, sizeof(saddr));

	/* From the client itself, not through a relay agent or a router */
	direct = mac && packet->htype == ARPHRD_ETHER && packet->hlen == ETH_ALEN &&
		!memcmp(packet->chaddr, mac, ETH_ALEN);
	if (mac && !direct && !iface->trusted) {
		char sender[18];

		/* mac_ntoa() is also used for the client */
		snprintf(sender, sizeof(sender), "%s", mac_ntoa(mac));
		dropped(iface, packet, sz, "sent by %s, port is not trusted", sender);
		return 0;
	}

	/* already relayed ? */
	if (packet->giaddr.s_addr) {
		if (!iface->trusted) {
			dropped(iface, packet, sz, "already relayed by %s, port is not trusted",
				inet_ntoa(packet->giaddr));
			return 0;
		}

		if (is_local_gw(cfg, packet->giaddr.s_addr)) {
			/* RFC3046, 2.1.1, discard if spoofed */
			dropped(iface, packet, sz, "already relayed by this relay agent, or spoofed");
			return 0;
		}

		/* RFC3046, 2.1.1, simply forward if giaddr set, 
		 * without changing giaddr or adding option82.*/
	} else {
		struct dhcp_packet_with_opts *mess = (struct dhcp_packet_with_opts *)packet;
		int add = cfg->opt82.enabled && group->option82;
		struct in_addr addr;

		if (cfg->opt82.enabled && has_option82(mess, sz)) {
			if (iface->trusted || cfg->opt82.policy == OPT82_KEEP) {
				add = 0;
			} else if (cfg->opt82.policy == OPT82_DROP) {
				dropped(iface, packet, sz, "has option 82, policy is drop");
				return 0;
			} else if (!add) {
				/* Replace, with nothing.  Otherwise done by add_options() */
				sz = remove_options(mess, sz);
			}
		}

		/* plug in our address */

		addr.s_addr = packet->giaddr.s_addr = group->giaddr;
		if (add) {
			sz = add_options(mess, sz, addr, iface, cfg);
			if (!sz) {
				dropped(iface, packet, sz, "malformed options");
				return 0;
			}
		}
	}

	TAILQ_FOREACH(server, servers(cfg, group), link) {
		saddr.sin_addr.s_addr = server->addr;
		saddr.sin_port = htons(server->port);
		int rc;

		if (log_debug()) {
			char ifname[IF_NAMESIZE] = "?";

			if_indextoname(ifindex, ifname);
			syslog2(LOG_DEBUG, "Relaying %s on %s to %s", describe(packet, sz), ifname,
				inet_ntoa(saddr.sin_addr));
		}
		do {
			rc = sendto(group->sd, packet, sz, 0, (struct sockaddr *)&saddr, sizeof(saddr));
		} while (rc == -1 && errno == EINTR);
		if (rc != -1)
			server->stats.requests++;
		else if (!log_limited())
			syslog2(LOG_WARNING, "Failed sending %s to server %s: %s", describe(packet, sz),
				inet_ntoa(saddr.sin_addr), strerror(errno));
	}
	iface->stats.relayed++;
	if (packet->htype == ARPHRD_ETHER && packet->hlen == ETH_ALEN) {
		if (memcmp(iface->stats.client.mac, packet->chaddr, ETH_ALEN))
			iface->stats.client.addr.s_addr = 0;
		memcpy(iface->stats.client.mac, packet->chaddr, ETH_ALEN);
		iface->stats.client.xid = packet->xid;
		iface->stats.client.time = time(NULL);
	}
	if (direct && add_fdb_entry(ifindex, packet->chaddr))
		return 1;

	return 0;
}

int handle_reply(conf_t *cfg, struct dhcp_packet *packet, ssize_t sz, struct in_addr src)
{
	struct msghdr msg;
	struct iovec iov;
	struct sockaddr_in saddr;
	struct in_pktinfo *pkt;
	conf_group_t *group;
	conf_server_t *server;
	struct cmsghdr *cmptr;
	int result = 0;

	if (!valid(packet, sz))
		return 1;
	packet->hops++;

	group = find_group_by_giaddr(cfg, packet->giaddr);
	if (!group) {
		if (!log_limited())
			syslog2(LOG_NOTICE, "Dropping %s for another relay agent, %s", describe(packet, sz),
				inet_ntoa(packet->giaddr));
		return 0;
	}
	server = from_server(cfg, group, src.s_addr);
	if (!server) {
		if (!log_limited())
			syslog2(LOG_NOTICE, "Dropping %s from %s: not a configured server", describe(packet, sz),
				inet_ntoa(src));
		return 0;
	}
	count_reply(group, server, packet, sz);
	if (log_debug()) {
		char from[INET_ADDRSTRLEN];

		inet_ntop(AF_INET, &src, from, sizeof(from));
		syslog2(LOG_DEBUG, "Relaying %s from server %s, address %s", describe(packet, sz), from,
			inet_ntoa(packet->yiaddr));
	}

	memset(&saddr, 0, sizeof(saddr));

	memset(&msg, 0, sizeof(msg));
	msg.msg_control = control_u.control;
	msg.msg_controllen = sizeof(control_u);
	msg.msg_name = &saddr;
	msg.msg_namelen = 0;
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;

	saddr.sin_port = htons(DHCP_CLIENT_PORT);
	msg.msg_control = NULL;
	msg.msg_controllen = 0;
	msg.msg_namelen = sizeof(saddr);

	/* I'm the gateway, remove options (option 82) and reset giaddr */
	sz = remove_options((struct dhcp_packet_with_opts *)packet, sz);
	packet->giaddr.s_addr = 0;

	iov.iov_base = packet;
	iov.iov_len = sz;
	if (packet->ciaddr.s_addr)
		saddr.sin_addr = packet->ciaddr;
	else if (ntohs(packet->flags) & 0x8000 || !packet->yiaddr.s_addr || packet->hlen > 14) {
		/* broadcast to 255.255.255.255 */
		msg.msg_controllen = sizeof(control_u);
		msg.msg_control = control_u.control;
		cmptr = CMSG_FIRSTHDR(&msg);
		saddr.sin_addr.s_addr = INADDR_BROADCAST;
		pkt = (struct in_pktinfo *)CMSG_DATA(cmptr);
		if (!pkt)
			return 1;
		pkt->ipi_ifindex = group->ifindex;
		pkt->ipi_spec_dst.s_addr = 0;
		msg.msg_controllen = cmptr->cmsg_len = CMSG_LEN(sizeof(struct in_pktinfo));
		cmptr->cmsg_level = SOL_IP;
		cmptr->cmsg_type = IP_PKTINFO;
	} else {
		/* client not configured and cannot reply to ARP. 
		   Insert arp entry direct. */
		saddr.sin_addr = packet->yiaddr;

		msg.msg_name = &saddr;
		add_arp_entry(group->ifindex, packet->chaddr, saddr);
	}

	do {
		result = sendmsg(group->sd, &msg, 0);
	} while (result == -1 && errno == EINTR);
	if (result == -1 && !log_limited())
		syslog2(LOG_WARNING, "Failed sending %s to the client: %s", describe(packet, sz), strerror(errno));

	return 0;
}
