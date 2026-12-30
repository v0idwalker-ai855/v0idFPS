/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef VF_ORDER_H
#define VF_ORDER_H
#include <stddef.h>
#include <stdint.h>
#define ORDER_MOST 5000                 /* times 50 us and what the system adds: half a second at most */
typedef struct { uint64_t submit, sleep; uint32_t go, late, seen, waited; } order_t;      /* late: the word did not come */
#endif
