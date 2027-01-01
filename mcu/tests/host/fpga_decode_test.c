/* The FPGA message decoder, above all after a message that lost a byte (fpga_decode.c). */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fpga_decode.h"

void FPGA_SetProtoV1(const bool V1) { assert(!V1); }

static RxMsg_t Got[4096];
static size_t Count;
static void OnMessage(const RxMsg_t *pMsg) { assert(Count < 4096); Got[Count++] = *pMsg; }
static void Feed(const uint8_t *p, size_t n) { for (size_t i = 0; i < n; ++i) FpgaDecode_Feed(p[i], OnMessage); }

static size_t Make(uint8_t *p, uint8_t Address, const uint8_t *pPayload, uint8_t Length)
{
    size_t n = 0; uint8_t Crc = 0xff;
    p[n++] = 0x8f; p[n++] = Address; p[n++] = Length;
    memcpy(p + n, pPayload, Length); n += Length;
    for (size_t i = 0; i < n; ++i) { Crc ^= p[i]; for (int b = 0; b < 8; ++b) Crc = Crc & 0x80 ? (uint8_t)(Crc << 1) ^ 0x1d : (uint8_t)(Crc << 1); }
    p[n++] = Crc;
    return n;
}

int main(void)
{
    /* As recorded on the device: a button message one byte short, then the cartridge's answer, then buttons again. */
    static const uint8_t Seen[] = {0x8f,0x02,0x02,0x00,0x57, 0x8f,0x0a,0x08,0x02,0xe8,0x00,0x04,0x9a,0xaf,0xc3,0xa9,0x78,
                                   0x8f,0x02,0x02,0x02,0x00,0x0c};
    Feed(Seen, sizeof(Seen));
    assert(Count == 2 && Got[0].Addr == 0x0a && Got[0].Len == 8 && Got[0].Payload[1] == 0xe8 && Got[0].Payload[7] == 0xa9);
    assert(Got[1].Addr == 0x02 && Got[1].Payload[0] == 0x02);

    /* The wake-up zeros before a message are skipped. */
    uint8_t Zeros[20] = {0}; Count = 0; Feed(Zeros, sizeof(Zeros)); Feed(Seen + 5, 12); assert(Count == 1);

    /* Any one byte missing from a message: it is lost, the two after it are not, except where the
     * damaged bytes happen to pass the 8-bit check (1 in 256). */
    unsigned Rounds = 0, Lost = 0;
    srand(1);
    for (unsigned Round = 0; Round < 20000; ++Round)
    {
        uint8_t Line[64], Payload[3][10]; size_t At[3], n = 0; uint8_t Length[3];
        for (unsigned m = 0; m < 3; ++m)
        {
            Length[m] = (uint8_t)(1 + rand() % 10);
            for (unsigned i = 0; i < 10; ++i) Payload[m][i] = (uint8_t)(rand() % 0x8a);   /* no header bytes in it */
            At[m] = n; n += Make(Line + n, (uint8_t)(1 + rand() % 14), Payload[m], Length[m]);
        }
        const size_t Drop = (size_t)rand() % At[1];
        memmove(Line + Drop, Line + Drop + 1, n - Drop - 1);
        /* (A check byte of 8a would be read as the old protocol's start once the decoder is between messages.) */
        bool Old = false; for (size_t i = 0; i < n - 1; ++i) Old |= Line[i] == 0x8a;
        if (Old) continue;
        Count = 0; Feed(Line, n - 1);
        Feed(Zeros, sizeof(Zeros));   /* whatever follows completes an over-long length */
        size_t Found = 0;
        for (size_t i = 0; i < Count && Found < 2; ++i)
            if (Got[i].Len == Length[1 + Found] && !memcmp(Got[i].Payload, Payload[1 + Found], Got[i].Len)) ++Found;
        ++Rounds; Lost += Found != 2;
    }
    printf("%u of %u lost a message after the damaged one\n", Lost, Rounds);
    assert(Rounds > 15000 && Lost * 100 < Rounds);
    /* Random bytes never run past the buffers, and a good message after them arrives. */
    for (unsigned Round = 0; Round < 20000; ++Round)
    {
        for (unsigned i = 0; i < 40; ++i) { uint8_t b = (uint8_t)rand(); if (b == 0x8a) b = 0x8f; if (rand() % 3 == 0) b = 0x8f; Count = 0; FpgaDecode_Feed(b, OnMessage); }
        Feed(Zeros, sizeof(Zeros)); Count = 0; Feed(Seen + 5, 12); Feed(Zeros, sizeof(Zeros));
        assert(Count >= 1 && Got[Count - 1].Addr == 0x0a);
    }
    puts("PASS: messages after a damaged one are kept");
    return 0;
}
