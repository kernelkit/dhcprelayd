/* dhcprelayd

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

#ifndef __CONF_H__
#define __CONF_H__

#include "queue.h"
#include <ev.h>
#include <time.h>
#include <netinet/in.h>
#include <linux/if_ether.h>

#define OPT82_LEN    255	/* sub-options, each with a two byte header */
#define OPT82_ID_LEN (OPT82_LEN - 2)

typedef enum option82_rid_type_t {
	RID_TYPE_HOSTNAME,
	RID_TYPE_GIADDR,
	RID_TYPE_MANUAL,
} opt82_rid_type_t;

TAILQ_HEAD(server_list, conf_server_t);

struct conf_group_t;

typedef struct conf_iface_t {
	TAILQ_ENTRY(conf_iface_t) link;
	struct conf_group_t *group;
	int ifindex;
	int vid;		/* VLAN of tagged requests, 0 for untagged */
	int bridged;

	char circuit_id[OPT82_ID_LEN];
	int circuit_id_len;
	int trusted;		/* a relay agent or switch, not a client */

	struct {		/* kept over a reload, see status_keep() */
		unsigned long requests;	/* received */
		unsigned long relayed;	/* of them, sent to a server */
		unsigned long dropped;
		unsigned long replies;	/* sent to a client */
		struct {		/* the last one a request was relayed for */
			unsigned char mac[ETH_ALEN];
			unsigned int xid;
			struct in_addr addr, server;	/* from the last ACK */
			time_t time;
		} client;
	} stats;
	ev_io io;
	int sd;			/* sd in io, for clean-up access */
} conf_iface_t;

typedef struct conf_group_t {
	TAILQ_ENTRY(conf_group_t) link;
	TAILQ_HEAD(, conf_iface_t) iface_list;
	struct server_list server_list;
	unsigned int ifindex;
	int giaddr;
	int option82;		/* 0: relay without adding option 82 */
	ev_io io;
	int sd;			/* UDP socket bound to giaddr, in io */
} conf_group_t;

typedef struct conf_server_t {
	TAILQ_ENTRY(conf_server_t) link;
	int addr;
	int port;

	struct {		/* kept over a reload, see status_keep() */
		unsigned long requests;	/* sent to it */
		unsigned long replies;	/* received from it */
		time_t last_reply;
	} stats;
} conf_server_t;

typedef enum option82_policy_t {
	OPT82_REPLACE,
	OPT82_KEEP,
	OPT82_DROP,
} opt82_policy_t;

typedef struct conf_opt82 {
	int enabled;
	opt82_policy_t policy;
	opt82_rid_type_t rid_type;

	char remote_id[OPT82_ID_LEN];
	int remote_id_len;
} conf_opt82_t;

typedef struct conf_t {
	struct server_list server_list;
	TAILQ_HEAD(, conf_group_t) group_list;
	conf_opt82_t opt82;
	int force_server_id;
	int udp_listen_port;
} conf_t;

conf_t *conf_read(const char *file, int quiet);
int conf_same(conf_t *a, conf_t *b);
void conf_free(conf_t *cfg);
#endif
