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


#ifndef __STATUS_H__
#define __STATUS_H__

#include <ev.h>
#include "conf.h"

void status_init(struct ev_loop *loop, const char *path);
void status_exit(void);
void status_changed(void);
void status_keep(conf_t *old, conf_t *cfg);

#endif
