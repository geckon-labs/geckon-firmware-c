#include "geckon_ble.h"
#include <bluefruit.h>

/*
 * Service UUID : 9e700001-98ab-4abb-8c58-e397652c7a4d
 * RX Char UUID : 9e700002-98ab-4abb-8c58-e397652c7a4d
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

static BLEService        s_svc(kSvcUuid);
static BLECharacteristic s_rxChar(kRxUuid);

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

void geckon_ble_begin(geckon_ble_write_cb_t cb)
{
    s_writeCb = cb;

    Bluefruit.Periph.setConnectCallback(onConnect);
    Bluefruit.Periph.setDisconnectCallback(onDisconnect);

    /* Register GATT service + characteristic */
    s_svc.begin();

    s_rxChar.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
    s_rxChar.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
    s_rxChar.setMaxLen(64);
    s_rxChar.setWriteCallback(onRxWrite);
    s_rxChar.begin();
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
