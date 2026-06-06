#pragma once
#include "geckon_proto.h"

/* Called from BLE task — must be fast, no blocking */
typedef void (*geckon_ble_write_cb_t)(const geckon_message_t *msg);

void geckon_ble_begin(geckon_ble_write_cb_t cb);
void geckon_ble_start_adv();
