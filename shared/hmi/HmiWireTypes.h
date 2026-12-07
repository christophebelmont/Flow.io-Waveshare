#pragma once
/** @brief UDP v7 protocol constants, packed wire messages and bit masks. */
#include <stddef.h>
#include <stdint.h>
#include "HmiDisplayIdentity.h"

// This is a fixed wire-format constant. The targets assert that their
// ConfigMenuModel::RowsPerPage equals six; do not make packet size board-specific.
static constexpr uint8_t HMI_UDP_MAGIC0 = 'F';
static constexpr uint8_t HMI_UDP_MAGIC1 = 'H';
static constexpr uint8_t HMI_UDP_VERSION = 7;

static constexpr uint16_t HMI_UDP_PORT = 42110;
static constexpr size_t HMI_UDP_MAX_PACKET = 512;
static constexpr size_t HMI_UDP_HOME_TEXT_MAX = 32;
static constexpr size_t HMI_UDP_REMOTE_FW_VERSION_MAX = 40;
static constexpr uint8_t HMI_UDP_CONFIG_SNAPSHOT_ROWS = 6;

static constexpr uint8_t HMI_UDP_FLAG_ACK_REQUIRED = 0x01;
static constexpr uint8_t HMI_UDP_FLAG_IS_ACK = 0x02;

enum class HmiUdpMsgType : uint8_t {
    Hello = 1,
    Welcome = 2,
    Ping = 3,
    Pong = 4,
    Ack = 5,
    // Optional single identity report from RemoteDisplay (legacy peers ignore).
    DisplayIdentity = 6,
    // Optional ESP32 firmware metadata; legacy v7 peers ignore it.
    FirmwareInfo = 7,

    HomeText = 10,
    HomeGauge = 11,
    HomeStateBits = 12,
    HomeAlarmBits = 13,
    FullRefresh = 14,
    HomeV2Needles = 15,
    SleepTimeout = 16, // Optional configuration, independent of the active page.

    HmiEvent = 20,

    ConfigStart = 30,
    ConfigRow = 31,
    ConfigEnd = 32,
    ConfigValues = 33,
    ConfigViewSnapshot = 34,

    RtcReadRequest = 40,
    RtcReadResponse = 41,
    RtcWrite = 42,

    Error = 250
};

#pragma pack(push, 1)
struct HmiUdpHeader {
    uint8_t magic0;
    uint8_t magic1;
    uint8_t version;
    uint8_t type;
    uint16_t seq;
    uint16_t ack;
    uint8_t flags;
    uint16_t len;
    uint16_t crc;
};

struct HmiUdpHelloPayload {
    uint32_t tokenCrc;
    uint16_t displayFw;
    uint16_t protoVersion;
    char nextionVersion[HMI_DISPLAY_VERSION_TEXT_MAX];
    uint8_t flags;
};

static constexpr uint8_t HMI_UDP_HELLO_FLAG_NEXTION_VERSION_VALID = 0x01;
static constexpr uint8_t HMI_UDP_HELLO_FLAG_NEXTION_SLEEPING = 0x02;

// Sent after an accepted Hello, and only on periodic identity refresh. This
// does NOT change the legacy fixed-size Hello or v7 handshake.
struct HmiUdpDisplayIdentityPayload {
    char model[HMI_DISPLAY_MODEL_TEXT_MAX];
    char compatibility[HMI_DISPLAY_MODEL_TEXT_MAX];
    uint16_t deviceFirmwareVersion;
    uint8_t touchType;
};

struct HmiUdpWelcomePayload {
    uint16_t flowFw;
    uint16_t protoVersion;
    uint8_t accepted;
};

// ESP32 firmware metadata, distinct from Nextion model and TFT version.
struct HmiUdpFirmwareInfoPayload {
    char version[HMI_UDP_REMOTE_FW_VERSION_MAX];
};

struct HmiUdpHomeTextPayload {
    uint8_t field;
    char text[HMI_UDP_HOME_TEXT_MAX];
};

struct HmiUdpHomeGaugePayload {
    uint8_t field;
    uint16_t percent;
};

struct HmiUdpHomeV2NeedlesPayload {
    uint8_t flags;
    int8_t phNeedle;
    int8_t orpNeedle;
    uint8_t psiNeedle;
};

static constexpr uint8_t HMI_UDP_V2_NEEDLE_PH = 0x01;
static constexpr uint8_t HMI_UDP_V2_NEEDLE_ORP = 0x02;
static constexpr uint8_t HMI_UDP_V2_NEEDLE_PSI = 0x04;

struct HmiUdpSleepTimeoutPayload {
    uint16_t seconds;
};

struct HmiUdpStateBitsPayload {
    uint32_t stateBits;
};

struct HmiUdpAlarmBitsPayload {
    uint32_t alarmBits;
};

struct HmiUdpEventPayload {
    uint8_t type;
    uint8_t command;
    uint32_t contextRef;
    uint8_t pageId;
    uint8_t row;
    uint8_t value;
    int8_t direction;
    float sliderValue;
    char text[48];
};

struct HmiUdpConfigStartPayload {
    uint8_t page;
    uint8_t pageCount;
    uint8_t flags;
    uint32_t contextRef;
    char title[24];
};

struct HmiUdpConfigRowPayload {
    uint8_t row;
    uint8_t widget;
    uint8_t editType;
    uint8_t flags;
    char label[24];
    char value[24];
};

struct HmiUdpConfigEndPayload {
    uint8_t rowCount;
};

struct HmiUdpConfigViewSnapshotPayload {
    uint8_t page;
    uint8_t pageCount;
    uint8_t flags;
    uint8_t rowCount;
    uint8_t mode;
    uint32_t contextRef;
    char title[24];
    HmiUdpConfigRowPayload rows[HMI_UDP_CONFIG_SNAPSHOT_ROWS];
};

struct HmiUdpRtcPayload {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
};
#pragma pack(pop)

static constexpr uint8_t HMI_UDP_CONFIG_ROW_VISIBLE = 0x01;
static constexpr uint8_t HMI_UDP_CONFIG_ROW_VALUE_VISIBLE = 0x02;
static constexpr uint8_t HMI_UDP_CONFIG_ROW_EDITABLE = 0x04;
static constexpr uint8_t HMI_UDP_CONFIG_ROW_DIRTY = 0x08;
static constexpr uint8_t HMI_UDP_CONFIG_ROW_CAN_ENTER = 0x10;
static constexpr uint8_t HMI_UDP_CONFIG_ROW_CAN_EDIT = 0x20;
static constexpr uint8_t HMI_UDP_CONFIG_MODE_EDIT = 0x40;

static constexpr uint8_t HMI_UDP_CONFIG_VIEW_CAN_HOME = 0x01;
static constexpr uint8_t HMI_UDP_CONFIG_VIEW_CAN_BACK = 0x02;
static constexpr uint8_t HMI_UDP_CONFIG_VIEW_CAN_VALIDATE = 0x04;
static constexpr uint8_t HMI_UDP_CONFIG_VIEW_IS_HOME = 0x08;


static_assert(sizeof(HmiUdpHeader) == 13, "UDP header layout changed");
static_assert(sizeof(HmiUdpDisplayIdentityPayload) == 83, "Nextion identity wire layout changed");
static_assert(sizeof(HmiUdpConfigRowPayload) == 52, "UDP row layout changed");
static_assert(sizeof(HmiUdpConfigViewSnapshotPayload) == 345, "UDP menu snapshot changed");
static_assert(sizeof(HmiUdpHeader) + sizeof(HmiUdpConfigViewSnapshotPayload) <= HMI_UDP_MAX_PACKET,
              "UDP menu snapshot exceeds packet capacity");
