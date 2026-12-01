/* dhcprelayd

   Copyright (c) 2026 KernelKit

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


#include <errno.h>
#include <libgen.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <sys/stat.h>

#include "conf.h"
#include "logging.h"
#include "misc.h"
#include "packet.h"
#include "status.h"

#define STATUS_DELAY 1.		/* seconds, a burst of requests is one write */

static char file[128];
static ev_timer timer;
static struct ev_loop *evloop;

static const char *timestamp(time_t t)
{
	static char buf[32];

	strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", gmtime(&t));

	return buf;
}

static void write_servers(FILE *fp, struct server_list *list, const char *indent)
{
	conf_server_t *server;
	const char *sep = "";

	fprintf(fp, "%s\"servers\": [", indent);
	TAILQ_FOREACH(server, list, link) {
		struct in_addr addr = { server->addr };

		fprintf(fp, "%s\n%s  { \"address\": \"%s\", \"port\": %d, \"requests\": %lu, \"replies\": %lu",
			sep, indent, inet_ntoa(addr), server->port, server->stats.requests, server->stats.replies);
		if (server->stats.last_reply)
			fprintf(fp, ", \"last-reply\": \"%s\"", timestamp(server->stats.last_reply));
		fprintf(fp, " }");
		sep = ",";
	}
	fprintf(fp, "\n%s]", indent);
}

static void write_port(FILE *fp, conf_iface_t *iface)
{
	char ifname[IF_NAMESIZE] = "";

	if_indextoname(iface->ifindex, ifname);
	fprintf(fp, "        { \"name\": \"%s\", \"vid\": %d, \"requests\": %lu, \"relayed\": %lu, "
		"\"dropped\": %lu, \"replies\": %lu", ifname, iface->vid, iface->stats.requests, iface->stats.relayed,
		iface->stats.dropped, iface->stats.replies);
	if (iface->stats.client.time) {
		fprintf(fp, ",\n          \"client\": { \"mac\": \"%s\", \"time\": \"%s\"",
			mac_ntoa(iface->stats.client.mac), timestamp(iface->stats.client.time));
		if (iface->stats.client.addr.s_addr) {
			fprintf(fp, ", \"address\": \"%s\"", inet_ntoa(iface->stats.client.addr));
			fprintf(fp, ", \"server\": \"%s\"", inet_ntoa(iface->stats.client.server));
		}
		fprintf(fp, " }");
	}
	fprintf(fp, " }");
}

/* Replace the status file in one go, a reader never sees half of it */
static void status_write(conf_t *cfg)
{
	char tmp[sizeof(file) + 8];
	conf_group_t *group;
	const char *gsep = "";
	FILE *fp;

	snprintf(tmp, sizeof(tmp), "%s.tmp", file);
	fp = fopen(tmp, "w");
	if (!fp) {
		static int warned;

		if (!warned++)
			syslog2(LOG_WARNING, "Cannot write status to %s: %s", file, strerror(errno));
		return;
	}

	fprintf(fp, "{\n");
	write_servers(fp, &cfg->server_list, "  ");
	fprintf(fp, ",\n  \"interfaces\": [");
	TAILQ_FOREACH(group, &cfg->group_list, link) {
		struct in_addr addr = { group->giaddr };
		char ifname[IF_NAMESIZE] = "";
		conf_iface_t *iface;
		const char *sep = "";

		if_indextoname(group->ifindex, ifname);
		fprintf(fp, "%s\n    { \"name\": \"%s\", \"gateway-address\": \"%s\",\n", gsep, ifname, inet_ntoa(addr));
		write_servers(fp, &group->server_list, "      ");
		fprintf(fp, ",\n      \"ports\": [");
		TAILQ_FOREACH(iface, &group->iface_list, link) {
			fprintf(fp, "%s\n", sep);
			write_port(fp, iface);
			sep = ",";
		}
		fprintf(fp, "\n      ] }");
		gsep = ",";
	}
	fprintf(fp, "\n  ]\n}\n");

	if (fclose(fp) || rename(tmp, file))
		unlink(tmp);
}

static void timer_cb(struct ev_loop *loop, ev_timer *w __attribute__ ((unused)),
		     int revents __attribute__ ((unused)))
{
	conf_t *cfg = ev_userdata(loop);

	if (cfg)
		status_write(cfg);
}

/* Something in the status changed, write it out shortly */
void status_changed(void)
{
	if (evloop && !ev_is_active(&timer))
		ev_timer_start(evloop, &timer);
}

static conf_server_t *same_server(struct server_list *list, conf_server_t *server)
{
	conf_server_t *old;

	TAILQ_FOREACH(old, list, link) {
		if (old->addr == server->addr && old->port == server->port)
			return old;
	}

	return NULL;
}

static void keep_servers(struct server_list *from, struct server_list *to)
{
	conf_server_t *server, *old;

	TAILQ_FOREACH(server, to, link) {
		old = same_server(from, server);
		if (!old)
			continue;

		server->stats = old->stats;
	}
}

/* The counters of @old live on in @cfg, for what is in both */
void status_keep(conf_t *old, conf_t *cfg)
{
	conf_group_t *group, *og;
	conf_iface_t *iface, *oi;

	if (!old)
		return;

	keep_servers(&old->server_list, &cfg->server_list);
	TAILQ_FOREACH(group, &cfg->group_list, link) {
		TAILQ_FOREACH(og, &old->group_list, link) {
			if (og->ifindex == group->ifindex)
				break;
		}
		if (!og)
			continue;

		keep_servers(&og->server_list, &group->server_list);
		TAILQ_FOREACH(iface, &group->iface_list, link) {
			TAILQ_FOREACH(oi, &og->iface_list, link) {
				if (oi->ifindex != iface->ifindex || oi->vid != iface->vid)
					continue;

				iface->stats = oi->stats;
				break;
			}
		}
	}
}

void status_init(struct ev_loop *loop, const char *path)
{
	char dir[sizeof(file)];

	snprintf(file, sizeof(file), "%s", path);
	snprintf(dir, sizeof(dir), "%s", path);
	mkdir(dirname(dir), 0755);

	evloop = loop;
	ev_timer_init(&timer, timer_cb, STATUS_DELAY, 0.);
}

void status_exit(void)
{
	if (evloop)
		unlink(file);
}
