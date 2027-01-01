#include "fpga_decode.h"
#include "crc8_sae_j1850.h"
#include "esp_log.h"
#include "fpga_rx.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef enum {
    kScanForHeaderMarker,
    kWaitForFullV1Msg,

    kWaitForV2Addr,
    kWaitForV2Len,
    kWaitForV2Payload,
    kWaitForV2CRC,
} RxState_t;

static const char* TAG = "FpgaRx";
static RxState_t _eState = kScanForHeaderMarker;
static uint8_t DecodeBuffer[kSysMgmtConsts_MaxMsgProtoV2Len];
static uint32_t BufferIndex = 0;
static uint8_t Rejected[kSysMgmtConsts_MaxMsgProtoV2Len];
static size_t RejectedLength;

static inline bool IsHeaderMarker(const uint8_t NextByte)
{
    return ((NextByte == kSysMgmtConsts_HeaderV1Marker) || (NextByte == kSysMgmtConsts_HeaderV2Marker));
}

/* The bytes read so far are no message: keep them for FpgaDecode_Feed. */
static void Reject(void)
{
    memcpy(Rejected, DecodeBuffer, BufferIndex);
    RejectedLength = BufferIndex;
    _eState = kScanForHeaderMarker;
    BufferIndex = 0;
}

static bool ReconstructMsg(uint8_t *pBuffer, RxMsg_t *pMsg)
{
    if ((pMsg == NULL) || (pBuffer == NULL))
    {
        return false;
    }

    pMsg->Header  = pBuffer[0];
    pMsg->Addr    = pBuffer[1];

    if (pMsg->Header == kSysMgmtConsts_HeaderV1Marker)
    {
        pMsg->Len = kSysMgmtConsts_MsgProtoV1Len;
        pMsg->Payload[0] = pBuffer[3];
        pMsg->Payload[1] = pBuffer[2];
    }
    else if (pMsg->Header == kSysMgmtConsts_HeaderV2Marker)
    {
        const uint8_t LenOffset = 2;
        const uint8_t Len = pBuffer[LenOffset];

        pMsg->Len = Len;

        memcpy(pMsg->Payload, &pBuffer[LenOffset + 1], Len);
        pMsg->CRC = pBuffer[LenOffset + 1 + Len];
    }

    return true;
}

static bool ProcessByte(uint8_t NextByte, RxMsg_t *pMsg)
{
    static uint8_t MsgLen = 0;

    if (pMsg == NULL)
    {
        return false;
    }

    // printf(" %X\r\n", NextByte);

    switch (_eState)
    {
        case kScanForHeaderMarker:
            if (IsHeaderMarker(NextByte))
            {
                DecodeBuffer[0] = NextByte;
                BufferIndex = 1;
                MsgLen = 0;

                if (NextByte == kSysMgmtConsts_HeaderV2Marker)
                {
                    _eState = kWaitForV2Addr;
                    FPGA_SetProtoV1(false);
                }
                else
                {
                    _eState = kWaitForFullV1Msg;
                    FPGA_SetProtoV1(true);
                }
            }
            break;

        case kWaitForFullV1Msg:
            if (NextByte == kSysMgmtConsts_HeaderV1Marker)
            {
                // We did not receive a complete message. Start over.
                _eState = kScanForHeaderMarker;
                BufferIndex = 0;
                break;
            }

            DecodeBuffer[BufferIndex++] = NextByte;
            if (BufferIndex == kSysMgmtConsts_MaxMsgProtoV1Len)
            {
                _eState = kScanForHeaderMarker;
                BufferIndex = 0;

                return ReconstructMsg(DecodeBuffer, pMsg);
            }
            break;
        case kWaitForV2Addr:
            DecodeBuffer[BufferIndex++] = NextByte;
            _eState = kWaitForV2Len;
            break;
        case kWaitForV2Len:
            if (NextByte > kSysMgmtConsts_MsgProtoV2Len)
            {
                DecodeBuffer[BufferIndex++] = NextByte;
                Reject();
                break;
            }
            DecodeBuffer[BufferIndex++] = NextByte;
            MsgLen = NextByte;
            _eState = kWaitForV2Payload;
            break;
        case kWaitForV2Payload:
            DecodeBuffer[BufferIndex++] = NextByte;
            if (BufferIndex > (kSysMgmtConsts_MsgProtoV2MsgLenOffset + MsgLen))
            {
                _eState = kWaitForV2CRC;
            }
            break;
        case kWaitForV2CRC:
            DecodeBuffer[BufferIndex++] = NextByte;
            if (crc8_sae_j1850_decode(DecodeBuffer, BufferIndex))
            {
                _eState = kScanForHeaderMarker;
                BufferIndex = 0;
                return ReconstructMsg(DecodeBuffer, pMsg);
            }
            else
            {
                ESP_LOGE(TAG, "CRC check failed for addr=%02x", DecodeBuffer[1]);
                if (DecodeBuffer[1] == kRxCmd_CartMaintenance)
                {
                    printf("CARTLINK_RESPONSE_CRC_FAIL length=%lu\n",
                           (unsigned long)BufferIndex);
                }
            }

            Reject();
            break;
        default:
            break;
    }

    return false;  // No valid message reconstructed yet
}

static void Decode(uint8_t Byte, void (*OnMessage)(const RxMsg_t *pMsg))
{
    RxMsg_t Msg = {0};
    RejectedLength = 0;
    if (ProcessByte(Byte, &Msg)) OnMessage(&Msg);
}

/* Offset of the next message's first byte in the rejected bytes, 0 for none. */
static size_t NextHeader(void)
{
    for (size_t i = 1; i < RejectedLength; ++i)
        if (Rejected[i] == kSysMgmtConsts_HeaderV2Marker) return i;
    return 0;
}

void FpgaDecode_Feed(uint8_t Byte, void (*OnMessage)(const RxMsg_t *pMsg))
{
    Decode(Byte, OnMessage);
    size_t Start = NextHeader();
    if (!Start) return;
    uint8_t Again[kSysMgmtConsts_MaxMsgProtoV2Len];
    const size_t Length = RejectedLength - Start;
    memcpy(Again, Rejected + Start, Length);
    for (size_t i = 0; i < Length;)
    {
        Decode(Again[i++], OnMessage);
        /* Rejected again: go on from the next start inside those bytes. */
        Start = NextHeader();
        if (Start) i = i - RejectedLength + Start;
    }
}
