#pragma once

#include <stdbool.h>
#include <stdint.h>

/* How to reach the wanted PC mode (USB TRANSFERS, Wi-Fi Files) from what the
 * cartridge engine's ping reports. A cartridge session (value 1) is refused
 * while the slot reads empty, which some 1st Editions' empty slots do: Wi-Fi
 * never started there without a cartridge (issue #23). An SD session (value 3)
 * needs no cartridge, but can't read one, so it is replaced by a cartridge
 * session once a cartridge is in. */
enum {
    kPCSession_Cartridge = 1, /* Enter value: bit 0 USB mode */
    kPCSession_SDOnly = 3,    /* bit 1: no cartridge needed */
    kPCSession_StatusNoCartridge = 5,
};

typedef struct {
    bool Exit;
    uint8_t Enter; /* 0: don't enter */
} PCSessionPlan_t;

/* Owned: this firmware opened the active session (not one left from before an
 * MCU restart). SDOnly: that session is an SD session. */
static inline PCSessionPlan_t PCSession_Plan(bool Enabled, bool HardwareActive, bool CartPresent,
                                             bool Owned, bool SDOnly)
{
    PCSessionPlan_t Plan = {0};
    const bool Keep = Enabled && Owned && !(SDOnly && CartPresent);
    Plan.Exit = HardwareActive && !Keep;
    if (Enabled && (Plan.Exit || !HardwareActive))
        Plan.Enter = CartPresent ? kPCSession_Cartridge : kPCSession_SDOnly;
    return Plan;
}
