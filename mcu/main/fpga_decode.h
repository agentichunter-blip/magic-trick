#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "fpga_common.h"

typedef struct __attribute__((packed)) RxMsg {
    uint8_t Header;
    uint8_t Addr;
    uint8_t Len;
    union {
        uint8_t Payload[kSysMgmtConsts_MsgProtoV2Len];
        uint32_t PayloadU32;
    };
    uint8_t CRC;
} RxMsg_t;

/* Takes the next byte from the FPGA and calls OnMessage for every complete message.
 * A message that fails its check is searched for the start of the next one: with the
 * menu closed the FPGA's button message often arrives a byte short, and the decoder
 * used to take the next message's first byte for it and lose that message too, such
 * as a cartridge answer (2026-12-31). */
void FpgaDecode_Feed(uint8_t Byte, void (*OnMessage)(const RxMsg_t *pMsg));
