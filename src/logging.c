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

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "logging.h"

#define LOG_BURST    10
#define LOG_INTERVAL 10		/* seconds */

static int console = 0;

/*
 * Makes it possible to log to console only for debugging.
 */
static void vlog(int prio, const char *format, va_list args)
{
	if (console) {
		vprintf(format, args);
		printf("\n");
	} else
		vsyslog(prio, format, args);
}

void syslog2 (int prio, const char *format, ...)
{
	va_list args;

	va_start(args, format);
	vlog(prio, format, args);
	va_end(args);
}

/* Is debug logged?  Then nothing is rate limited either. */
int log_debug(void)
{
	return console || (setlogmask(0) & LOG_MASK(LOG_DEBUG));
}

/*
 * For what a client can make us log, at most LOG_BURST messages per
 * LOG_INTERVAL.  Returns non-zero when the message is to be skipped,
 * check before building it.
 */
int log_limited(void)
{
	static int count, skipped;
	static time_t start;
	struct timespec now;

	if (log_debug())
		return 0;

	clock_gettime(CLOCK_MONOTONIC, &now);
	if (now.tv_sec - start >= LOG_INTERVAL) {
		if (skipped)
			syslog(LOG_NOTICE, "Suppressed %d messages", skipped);
		start = now.tv_sec;
		count = skipped = 0;
	}
	if (count++ < LOG_BURST)
		return 0;

	skipped++;
	return 1;
}

void log_console(int enable)
{
	console = enable;
}

/* Highest level sent to syslog, returns non-zero for an unknown @name */
int log_level(const char *name)
{
	static const char *names[] = { "error", "warning", "notice", "info", "debug" };
	size_t i;

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		if (strcmp(name, names[i]))
			continue;

		setlogmask(LOG_UPTO(LOG_ERR + i));
		return 0;
	}

	return 1;
}
