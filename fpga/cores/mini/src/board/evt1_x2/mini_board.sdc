create_generated_clock -name xclk2 -source [get_ports {CLK_FPGA}] -master_clock exclk -divide_by 1 -multiply_by 4 [get_pins {u_Gowin_PLL/PLLA_inst/CLKOUT0}]
create_generated_clock -name pclk -source [get_ports {CLK_FPGA}] -master_clock exclk -divide_by 1 -multiply_by 1 [get_pins {u_Gowin_PLL/PLLA_inst/CLKOUT1}]
create_generated_clock -name hclk -source [get_ports {CLK_FPGA}] -master_clock exclk -divide_by 2 -multiply_by 1 [get_pins {u_Gowin_PLL/PLLA_inst/CLKOUT2}]
create_generated_clock -name gclk -source [get_ports {CLK_FPGA}] -master_clock exclk -divide_by 4 -multiply_by 1 [get_pins {u_Gowin_PLL/PLLA_inst/CLKOUT3}]
create_generated_clock -name xclk -source [get_ports {CLK_FPGA}] -master_clock exclk -divide_by 1 -multiply_by 2 [get_pins {u_Gowin_PLL/PLLA_inst/CLKOUT4}]

// Audio serialization uses gclk with an alternate-cycle enable (ModRetro 18.11):
// there is no divided audio clock domain any more.

create_clock -name sclk -period 25 [get_ports {QSPI_CLK}]
create_clock -name exclk -period 29.802322 [get_ports {CLK_FPGA}]

set_clock_groups -asynchronous -group [get_clocks {pclk}] -group [get_clocks {hclk}]
set_clock_groups -asynchronous -group [get_clocks {pclk}] -group [get_clocks {gclk}]
set_clock_groups -asynchronous -group [get_clocks {hclk}] -group [get_clocks {gclk}]

set_max_delay -from [get_ports {CART_D[*]}] -to [get_clocks {hclk}] 13
set_max_delay -from [get_clocks {hclk}] -to  [get_ports {CART_A[*]}] 14
set_max_delay -from [get_clocks {hclk}] -to  [get_ports {CART_WR}] 14
set_max_delay -from [get_clocks {hclk}] -to  [get_ports {CART_RD}] 14
set_max_delay -from [get_clocks {hclk}] -to  [get_ports {CART_CS}] 14
set_max_delay -from [get_clocks {hclk}] -to  [get_ports {LINK_SD}] 14
set_max_delay -from [get_clocks {hclk}] -to  [get_ports {CART_D[*]}] 14

create_clock -name ck24 -period 41.666667 -waveform {0 20.833333} [get_ports {CLK_24MHz}]

set_clock_groups -asynchronous -group [get_clocks {pclk}] -group [get_clocks {hclk}]
set_clock_groups -asynchronous -group [get_clocks {pclk}] -group [get_clocks {gclk}]
set_clock_groups -asynchronous -group [get_clocks {hclk}] -group [get_clocks {gclk}]

// USB Clocks

# Board bridge additions (from the Game Gear core). Review resolved collections in vendor STA.
# Never false-path the bundled audio data bus: held data has a bounded budget.
set_max_delay -from [get_regs {u_emu_system_top/audio_cdc/held_*_s0}] -to [get_regs {u_emu_system_top/audio_cdc/sample_*_s0}] 20
# Gray pointer bits must arrive within one source cycle (xclk ~14.9 ns).
set_max_delay -from [get_regs {u_emu_system_top/video_cdc/fifo/wgray_*_s0}] -to [get_regs {u_emu_system_top/video_cdc/fifo/wm_*_s0}] 14
set_max_delay -from [get_regs {u_emu_system_top/video_cdc/fifo/rgray_*_s0}] -to [get_regs {u_emu_system_top/video_cdc/fifo/rm_*_s0}] 50

# Mini core (mini_board_core.sv): the 2600 and Supervision netlists were written for
# slow clocks. Their ticks are spaced (GAP) and the board reads their outputs only
# after they settle, so these paths have several xclk. CHIP-8 ticks every clock
# (single-cycle). The ROM byte is held 2 clocks before a tick; buttons and reset
# change on a tick edge; the info block is static while a game runs.
# a26: ticks at least 4 xclk apart; outputs used 4 (tick decision, ROM request) or 4 (capture) clocks after a tick
set_multicycle_path -from [get_regs {u_emu_system_top/core/a26/*}] -to [get_regs {u_emu_system_top/core/a26/*}] -setup -end 4
set_multicycle_path -from [get_regs {u_emu_system_top/core/a26/*}] -to [get_regs {u_emu_system_top/core/a26/*}] -hold -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/a26/*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/a26/*/CE*}] -setup -end 4
set_multicycle_path -from [get_regs {u_emu_system_top/core/a26/*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/a26/*/CE*}] -hold -end 3
set_multicycle_path -through [get_pins {u_emu_system_top/core/a26/*/DO*}] -to [get_regs {u_emu_system_top/core/a26/*}] -setup -end 4
set_multicycle_path -through [get_pins {u_emu_system_top/core/a26/*/DO*}] -to [get_regs {u_emu_system_top/core/a26/*}] -hold -end 3
set_multicycle_path -through [get_pins {u_emu_system_top/core/a26/*/DO*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/a26/*/CE*}] -setup -end 4
set_multicycle_path -through [get_pins {u_emu_system_top/core/a26/*/DO*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/a26/*/CE*}] -hold -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/a26/*}] -to [get_regs {u_emu_system_top/core/cap_*}] -setup -end 4
set_multicycle_path -from [get_regs {u_emu_system_top/core/a26/*}] -to [get_regs {u_emu_system_top/core/cap_*}] -hold -end 3
set_multicycle_path -through [get_pins {u_emu_system_top/core/a26/*/DO*}] -to [get_regs {u_emu_system_top/core/cap_*}] -setup -end 4
set_multicycle_path -through [get_pins {u_emu_system_top/core/a26/*/DO*}] -to [get_regs {u_emu_system_top/core/cap_*}] -hold -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/a26/*}] -to [get_regs {u_emu_system_top/core/dec_fire_s* u_emu_system_top/core/rom_address_* u_emu_system_top/core/req_addr_* u_emu_system_top/core/rom_read_s* u_emu_system_top/core/pending_s* u_emu_system_top/core/rom_byte_valid_s* u_emu_system_top/core/rom_byte_old_s*}] -setup -end 4
set_multicycle_path -from [get_regs {u_emu_system_top/core/a26/*}] -to [get_regs {u_emu_system_top/core/dec_fire_s* u_emu_system_top/core/rom_address_* u_emu_system_top/core/req_addr_* u_emu_system_top/core/rom_read_s* u_emu_system_top/core/pending_s* u_emu_system_top/core/rom_byte_valid_s* u_emu_system_top/core/rom_byte_old_s*}] -hold -end 3
set_multicycle_path -through [get_pins {u_emu_system_top/core/a26/*/DO*}] -to [get_regs {u_emu_system_top/core/dec_fire_s* u_emu_system_top/core/rom_address_* u_emu_system_top/core/req_addr_* u_emu_system_top/core/rom_read_s* u_emu_system_top/core/pending_s* u_emu_system_top/core/rom_byte_valid_s* u_emu_system_top/core/rom_byte_old_s*}] -setup -end 4
set_multicycle_path -through [get_pins {u_emu_system_top/core/a26/*/DO*}] -to [get_regs {u_emu_system_top/core/dec_fire_s* u_emu_system_top/core/rom_address_* u_emu_system_top/core/req_addr_* u_emu_system_top/core/rom_read_s* u_emu_system_top/core/pending_s* u_emu_system_top/core/rom_byte_valid_s* u_emu_system_top/core/rom_byte_old_s*}] -hold -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_regs {u_emu_system_top/core/a26/*}] -setup -end 4
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_regs {u_emu_system_top/core/a26/*}] -hold -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/a26/*/CE*}] -setup -end 4
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/a26/*/CE*}] -hold -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_regs {u_emu_system_top/core/a26/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_regs {u_emu_system_top/core/a26/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/a26/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/a26/*/CE*}] -hold -end 1
# sv: ticks at least 3 xclk apart; outputs used 2 (tick decision, ROM request) or 3 (capture) clocks after a tick
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv/*}] -to [get_regs {u_emu_system_top/core/sv/*}] -setup -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv/*}] -to [get_regs {u_emu_system_top/core/sv/*}] -hold -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv/*}] -to [get_pins {u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/sv/*/CE*}] -setup -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv/*}] -to [get_pins {u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/sv/*/CE*}] -hold -end 2
set_multicycle_path -through [get_pins {u_emu_system_top/core/sv/*/DO*}] -to [get_regs {u_emu_system_top/core/sv/*}] -setup -end 3
set_multicycle_path -through [get_pins {u_emu_system_top/core/sv/*/DO*}] -to [get_regs {u_emu_system_top/core/sv/*}] -hold -end 2
set_multicycle_path -through [get_pins {u_emu_system_top/core/sv/*/DO*}] -to [get_pins {u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/sv/*/CE*}] -setup -end 3
set_multicycle_path -through [get_pins {u_emu_system_top/core/sv/*/DO*}] -to [get_pins {u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/sv/*/CE*}] -hold -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv/*}] -to [get_regs {u_emu_system_top/core/cap_*}] -setup -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv/*}] -to [get_regs {u_emu_system_top/core/cap_*}] -hold -end 2
set_multicycle_path -through [get_pins {u_emu_system_top/core/sv/*/DO*}] -to [get_regs {u_emu_system_top/core/cap_*}] -setup -end 3
set_multicycle_path -through [get_pins {u_emu_system_top/core/sv/*/DO*}] -to [get_regs {u_emu_system_top/core/cap_*}] -hold -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv/*}] -to [get_regs {u_emu_system_top/core/dec_fire_s* u_emu_system_top/core/rom_address_* u_emu_system_top/core/req_addr_* u_emu_system_top/core/rom_read_s* u_emu_system_top/core/pending_s* u_emu_system_top/core/rom_byte_valid_s* u_emu_system_top/core/rom_byte_old_s*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv/*}] -to [get_regs {u_emu_system_top/core/dec_fire_s* u_emu_system_top/core/rom_address_* u_emu_system_top/core/req_addr_* u_emu_system_top/core/rom_read_s* u_emu_system_top/core/pending_s* u_emu_system_top/core/rom_byte_valid_s* u_emu_system_top/core/rom_byte_old_s*}] -hold -end 1
set_multicycle_path -through [get_pins {u_emu_system_top/core/sv/*/DO*}] -to [get_regs {u_emu_system_top/core/dec_fire_s* u_emu_system_top/core/rom_address_* u_emu_system_top/core/req_addr_* u_emu_system_top/core/rom_read_s* u_emu_system_top/core/pending_s* u_emu_system_top/core/rom_byte_valid_s* u_emu_system_top/core/rom_byte_old_s*}] -setup -end 2
set_multicycle_path -through [get_pins {u_emu_system_top/core/sv/*/DO*}] -to [get_regs {u_emu_system_top/core/dec_fire_s* u_emu_system_top/core/rom_address_* u_emu_system_top/core/req_addr_* u_emu_system_top/core/rom_read_s* u_emu_system_top/core/pending_s* u_emu_system_top/core/rom_byte_valid_s* u_emu_system_top/core/rom_byte_old_s*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_regs {u_emu_system_top/core/sv/*}] -setup -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_regs {u_emu_system_top/core/sv/*}] -hold -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_pins {u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/sv/*/CE*}] -setup -end 3
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_pins {u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/sv/*/CE*}] -hold -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_regs {u_emu_system_top/core/sv/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_regs {u_emu_system_top/core/sv/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_pins {u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/sv/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_pins {u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/sv/*/CE*}] -hold -end 1
# The info block, the system number and the Supervision mask are written while nothing
# ticks (S_INFO), then held for 4 clocks (S_SETTLE) before any use; they never change while
# a game runs.
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/core/a26/* u_emu_system_top/core/sv/* u_emu_system_top/core/c8/* u_emu_system_top/core/ss/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/core/a26/* u_emu_system_top/core/sv/* u_emu_system_top/core/c8/* u_emu_system_top/core/ss/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/CE* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/CE* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/c8/*/AD* u_emu_system_top/core/c8/*/DI* u_emu_system_top/core/c8/*/CE* u_emu_system_top/core/c8/*/WRE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/CE* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/CE* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/c8/*/AD* u_emu_system_top/core/c8/*/DI* u_emu_system_top/core/c8/*/CE* u_emu_system_top/core/c8/*/WRE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv_mask_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/core/a26/* u_emu_system_top/core/sv/* u_emu_system_top/core/c8/* u_emu_system_top/core/ss/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv_mask_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/core/a26/* u_emu_system_top/core/sv/* u_emu_system_top/core/c8/* u_emu_system_top/core/ss/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv_mask_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/CE* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/CE* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/c8/*/AD* u_emu_system_top/core/c8/*/DI* u_emu_system_top/core/c8/*/CE* u_emu_system_top/core/c8/*/WRE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sv_mask_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/CE* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/CE* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/c8/*/AD* u_emu_system_top/core/c8/*/DI* u_emu_system_top/core/c8/*/CE* u_emu_system_top/core/c8/*/WRE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/core/a26/* u_emu_system_top/core/sv/* u_emu_system_top/core/c8/* u_emu_system_top/core/ss/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/core/a26/* u_emu_system_top/core/sv/* u_emu_system_top/core/c8/* u_emu_system_top/core/ss/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/CE* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/CE* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/c8/*/AD* u_emu_system_top/core/c8/*/DI* u_emu_system_top/core/c8/*/CE* u_emu_system_top/core/c8/*/WRE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_pins {u_emu_system_top/core/a26/*/AD* u_emu_system_top/core/a26/*/DI* u_emu_system_top/core/a26/*/CE* u_emu_system_top/core/a26/*/WRE* u_emu_system_top/core/sv/*/AD* u_emu_system_top/core/sv/*/DI* u_emu_system_top/core/sv/*/CE* u_emu_system_top/core/sv/*/WRE* u_emu_system_top/core/c8/*/AD* u_emu_system_top/core/c8/*/DI* u_emu_system_top/core/c8/*/CE* u_emu_system_top/core/c8/*/WRE*}] -hold -end 1
# one system runs at a time
set_false_path -from [get_regs {u_emu_system_top/core/a26/*}] -to [get_regs {u_emu_system_top/core/sv/* u_emu_system_top/core/c8/*}]
set_false_path -from [get_regs {u_emu_system_top/core/sv/*}] -to [get_regs {u_emu_system_top/core/a26/* u_emu_system_top/core/c8/*}]
set_false_path -from [get_regs {u_emu_system_top/core/c8/*}] -to [get_regs {u_emu_system_top/core/a26/* u_emu_system_top/core/sv/*}]


