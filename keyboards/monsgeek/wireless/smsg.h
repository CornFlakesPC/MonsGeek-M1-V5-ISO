// Copyright 2024 Su (@isuua)
// Copyright 2026 Dennis Marttinen (@twelho)
// SPDX-License-Identifier: GPL-2.0-or-later

/* UART TX message queue — ring buffer of variable-length packets. */

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    smsg_state_free = 0,
    smsg_state_busy,
    smsg_state_retry,
    smsg_state_replied,
} smsg_states_t;

void          smsg_init(void);
bool          smsg_push(uint8_t *buf, uint32_t size);
uint32_t      smsg_peek(uint8_t *buf);
void          smsg_pop(void);
smsg_states_t smsg_get_state(void);
void          smsg_set_state(smsg_states_t state);
bool          smsg_is_busy(void);
