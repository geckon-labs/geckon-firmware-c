#pragma once
#include "geckon_proto.h"

/* Called from BLE task — must be fast, no blocking */
typedef void (*geckon_ble_write_cb_t)(const geckon_message_t *msg);

/* Must be called before Bluefruit.begin() — configures the connection. */
void geckon_ble_preconfig();

void geckon_ble_begin(geckon_ble_write_cb_t cb);
void geckon_ble_start_adv();

/* Publishes [data] on the TX characteristic: stored for reads, and notified
 * to a subscriber if one is listening. */
void geckon_ble_publish(const uint8_t *data, uint16_t len);
