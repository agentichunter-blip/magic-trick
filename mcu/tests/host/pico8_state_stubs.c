/* virtual_cart.c's PICO-8 save states use these; the tests of the other systems never get there. */
#include <assert.h>
#include <stdbool.h>
#include "cart_bulk.h"
#include "state_save_branch.h"
#define UNUSED_HERE __attribute__((weak))
UNUSED_HERE esp_err_t CartBulk_ReadVirtualStatus(bool *pReady, uint16_t *pSequence) { (void)pReady; (void)pSequence; assert(false); return ESP_FAIL; }
UNUSED_HERE esp_err_t CartBulk_AnswerVirtualBlock(uint16_t Sequence) { (void)Sequence; assert(false); return ESP_FAIL; }
UNUSED_HERE bool SDCard_IsVirtual(void) { return false; }
UNUSED_HERE int StateSaveBranch_Create(const char *S, const char *R, size_t N, char *O, size_t Z) { (void)S; (void)R; (void)N; (void)O; (void)Z; assert(false); return -1; }
/* Every load sends the settings again after PREPARE (GG SCREEN / SCREEN FIT share a bit). */
unsigned SettingsSent;
UNUSED_HERE void FPGA_Tx_SendSysCtl(void) { ++SettingsSent; }
