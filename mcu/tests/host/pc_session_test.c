/* PC mode with and without a cartridge (issue #23: Wi-Fi with an empty slot). */
#include <assert.h>
#include <stdio.h>
#include "../../main/pc_session.h"

/* The cartridge engine's own rules (cart_maintenance_engine.sv). */
typedef struct { bool Active, SD, Cart; unsigned Restarts; } Engine_t;
static bool Exit(Engine_t *E) { E->Active = false; ++E->Restarts; return true; }
static bool Enter(Engine_t *E, uint8_t Value)
{
    if (!E->Cart && !(Value & 2)) return false;
    assert(!E->Active);
    E->Active = true; E->SD = (Value & 2) != 0;
    return true;
}
static void SetCart(Engine_t *E, bool Cart)
{
    E->Cart = Cart;
    if (E->Active && !E->SD && !Cart) E->Active = false;
}
typedef struct { bool Owned, SDOnly; } Firmware_t;
static bool Set(Engine_t *E, Firmware_t *F, bool Enabled)
{
    const PCSessionPlan_t P = PCSession_Plan(Enabled, E->Active, E->Cart, F->Owned, F->SDOnly);
    if (P.Exit) Exit(E);
    if (P.Enter) { if (!Enter(E, P.Enter)) return false; F->SDOnly = P.Enter == kPCSession_SDOnly; }
    F->Owned = Enabled;
    return true;
}
int main(void)
{
    /* With a cartridge in and a cartridge session, exactly the earlier behavior. */
    for (int I = 0; I < 8; ++I)
    {
        const bool Enabled = I & 1, Active = I & 2, Owned = I & 4;
        const PCSessionPlan_t P = PCSession_Plan(Enabled, Active, true, Owned, false);
        assert(P.Exit == (Active && (!Enabled || !Owned)));
        assert(P.Enter == (Enabled && (!Active || !Owned) ? kPCSession_Cartridge : 0));
    }
    /* Empty slot: starts, stays open without restarting, and stops. */
    Engine_t E = {0}; Firmware_t F = {0};
    assert(Set(&E, &F, true) && E.Active && E.SD);
    for (int I = 0; I < 50; ++I) assert(Set(&E, &F, true) && E.Active);
    assert(E.Restarts == 0);
    /* A cartridge goes in: one switch to a session that can read it. */
    SetCart(&E, true); assert(Set(&E, &F, true) && E.Active && !E.SD && E.Restarts == 1);
    assert(Set(&E, &F, true) && E.Restarts == 1);
    /* It comes out: the engine drops the session, the next check reopens one. */
    SetCart(&E, false); assert(!E.Active); assert(Set(&E, &F, true) && E.Active && E.SD);
    assert(Set(&E, &F, false) && !E.Active);
    assert(Set(&E, &F, false) && !E.Active);
    /* A session left open by an MCU restart is closed first, either kind. */
    for (int I = 0; I < 4; ++I)
    {
        Engine_t Old = {.Active = true, .Cart = I & 1, .SD = !(I & 1) || (I & 2)}; Firmware_t New = {0};
        assert(Set(&Old, &New, true) && Old.Active && Old.SD == !Old.Cart && Old.Restarts == 1);
    }
    puts("PC mode opens with and without a cartridge");
    return 0;
}
