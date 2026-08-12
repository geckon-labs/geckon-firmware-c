#include "geckon_ble.h"
#include <bluefruit.h>

/*
 * Service UUID : 9e700001-98ab-4abb-8c58-e397652c7a4d
 * RX Char UUID : 9e700002-98ab-4abb-8c58-e397652c7a4d  (app → device, write)
 * TX Char UUID : 9e700003-98ab-4abb-8c58-e397652c7a4d  (device → app, read/notify)
 *
 * UUIDs stored little-endian as required by the nRF SoftDevice.
 * Conversion: reverse the full 128-bit value byte-by-byte.
 */
static const uint8_t kSvcUuid[16] = {
    0x4d, 0x7a, 0x2c, 0x65, 0x97, 0xe3, 0x58, 0x8c,
    0xbb, 0x4a, 0xab, 0x98, 0x01, 0x00, 0x70, 0x9e
};
static const uint8_t kRxUuid[16] = {
    0x4d, 0x7a, 0x2c, 0x65, 0x97, 0xe3, 0x58, 0x8c,
    0xbb, 0x4a, 0xab, 0x98, 0x02, 0x00, 0x70, 0x9e
};
static const uint8_t kTxUuid[16] = {
    0x4d, 0x7a, 0x2c, 0x65, 0x97, 0xe3, 0x58, 0x8c,
    0xbb, 0x4a, 0xab, 0x98, 0x03, 0x00, 0x70, 0x9e
};

static BLEService        s_svc(kSvcUuid);
static BLECharacteristic s_rxChar(kRxUuid);
static BLECharacteristic s_txChar(kTxUuid);

/* Nordic Secure DFU, served by the Adafruit bootloader already on the board.
 *
 * A Geckon is a sealed box: once it ships there is no cable, so without this
 * every firmware fix would be limited to units still on a bench. Writing to
 * this characteristic reboots into the bootloader, which then takes the update
 * over the same radio.
 *
 * Present from v5 on. Boxes flashed with v4 or earlier cannot be reached this
 * way — they were built before the service existed, and that is exactly the
 * problem it stops repeating. */
static BLEDfu s_dfu;

static geckon_ble_write_cb_t s_writeCb = nullptr;

/* BLE write callback — runs in BLE task context */
static void onRxWrite(uint16_t /*conn_hdl*/, BLECharacteristic * /*chr*/,
                      uint8_t *data, uint16_t len)
{
    if (!s_writeCb || len == 0) return;

    geckon_message_t msg;
    if (geckon_proto_decode(data, len, &msg)) {
        s_writeCb(&msg);
    }
}

/* Connect / disconnect callbacks — restart advertising on drop */
static void onConnect(uint16_t /*conn_hdl*/)    {}
static void onDisconnect(uint16_t /*conn_hdl*/, uint8_t /*reason*/)
{
    geckon_ble_start_adv();
}

void geckon_ble_preconfig()
{
    /* Raise the ATT MTU above the SoftDevice's 23-byte default. A DeviceInfo
     * notification is ~26 bytes and would not otherwise fit in one PDU.
     * Must run before Bluefruit.begin() — it sizes the SoftDevice RAM. */
    Bluefruit.configPrphConn(64, BLE_GAP_EVENT_LENGTH_DEFAULT,
                             BLE_GATTS_HVN_TX_QUEUE_SIZE_DEFAULT,
                             BLE_GATTC_WRITE_CMD_TX_QUEUE_SIZE_DEFAULT);
}

void geckon_ble_begin(geckon_ble_write_cb_t cb)
{
    s_writeCb = cb;

    Bluefruit.Periph.setConnectCallback(onConnect);
    Bluefruit.Periph.setDisconnectCallback(onDisconnect);

    /* Before the Geckon service, so DFU keeps a fixed handle range as this
     * protocol grows — an updater that has to rediscover handles after every
     * firmware change is one more thing that can strand a sealed box. */
    s_dfu.begin();

    /* Register GATT service + characteristics */
    s_svc.begin();

    /* setPermission(read_perm, write_perm). This characteristic is write-only,
     * so write must be OPEN — granting read instead silently drops every
     * incoming command: a write-without-response is an ATT Write Command, and
     * the spec has the server discard commands it may not apply rather than
     * return an error, so the app sees a healthy link and no effect. */
    s_rxChar.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
    s_rxChar.setPermission(SECMODE_NO_ACCESS, SECMODE_OPEN);
    s_rxChar.setMaxLen(64);
    s_rxChar.setWriteCallback(onRxWrite);
    s_rxChar.begin();

    /* Device → app. Readable so the app can fetch the layout immediately on
     * connect without a request round-trip; notify keeps it fresh afterwards. */
    s_txChar.setProperties(CHR_PROPS_READ | CHR_PROPS_NOTIFY);
    s_txChar.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
    s_txChar.setMaxLen(GECKON_DEVICE_INFO_MAX_LEN);
    s_txChar.begin();
}

void geckon_ble_publish(const uint8_t *data, uint16_t len)
{
    if (!data || len == 0) return;
    /* write() updates the stored attribute so a plain read returns it;
     * notify() pushes to a subscriber and is a no-op when none exists. */
    s_txChar.write(data, len);
    s_txChar.notify(data, len);
}

void geckon_ble_start_adv()
{
    Bluefruit.Advertising.clearData();
    /* Service UUID in ADV_IND so iOS withServices filter sees it */
    Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
    Bluefruit.Advertising.addService(s_svc);

    Bluefruit.ScanResponse.clearData();
    Bluefruit.ScanResponse.addName();   /* "Geckon Display" in scan response */

    Bluefruit.Advertising.restartOnDisconnect(true);
    Bluefruit.Advertising.setInterval(32, 244);  /* 20 ms fast / 152 ms slow */
    Bluefruit.Advertising.setFastTimeout(30);
    Bluefruit.Advertising.start(0);              /* advertise indefinitely */
}
