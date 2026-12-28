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

# Atari core (atari_board_core.sv): the 7800 and 5200 netlists were written
# for slower clocks. Their ticks are at least 2 xclk apart and the board takes
# their outputs two clocks after a tick (ROM requests, the 5200's memory
# requests, video and audio capture), so paths from a system are 2-cycle; the
# ROM cache reads the 7800's address directly and acts on it only from two
# clocks after a tick. What the board gives a system (sysin_*, the ROM byte)
# changes on a tick edge or two clocks before the tick that uses it; the info
# block, system and PAL are static while a game runs. Paths into the
# save-state adapter (core/ss) stay single-cycle: it reads RAMs a clock after
# their read.
# a78
set_multicycle_path -from [get_regs {u_emu_system_top/core/a78/*}] -to [get_regs {u_emu_system_top/core/a78/* u_emu_system_top/core/info_* u_emu_system_top/core/offset* u_emu_system_top/core/settle_n* u_emu_system_top/core/state_* u_emu_system_top/core/addr_r* u_emu_system_top/core/rd_r* u_emu_system_top/core/pending* u_emu_system_top/core/bad_image* u_emu_system_top/core/reset_ticks* u_emu_system_top/core/dec_fire* u_emu_system_top/core/rom_byte* u_emu_system_top/core/r78_read* u_emu_system_top/core/byte_* u_emu_system_top/core/a52_* u_emu_system_top/core/cap_* u_emu_system_top/core/hb_d* u_emu_system_top/core/vb_d* u_emu_system_top/core/line_any* u_emu_system_top/core/frame_on* u_emu_system_top/core/sx_* u_emu_system_top/core/sy_* u_emu_system_top/core/ly_* u_emu_system_top/core/vacc* u_emu_system_top/core/row_* u_emu_system_top/core/second* u_emu_system_top/core/p0_* u_emu_system_top/core/m_* u_emu_system_top/core/m1_* u_emu_system_top/core/mx_* u_emu_system_top/core/my_* u_emu_system_top/core/mc_* u_emu_system_top/core/lb_* u_emu_system_top/core/pix_* u_emu_system_top/core/audio_* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/a78/*}] -to [get_regs {u_emu_system_top/core/a78/* u_emu_system_top/core/info_* u_emu_system_top/core/offset* u_emu_system_top/core/settle_n* u_emu_system_top/core/state_* u_emu_system_top/core/addr_r* u_emu_system_top/core/rd_r* u_emu_system_top/core/pending* u_emu_system_top/core/bad_image* u_emu_system_top/core/reset_ticks* u_emu_system_top/core/dec_fire* u_emu_system_top/core/rom_byte* u_emu_system_top/core/r78_read* u_emu_system_top/core/byte_* u_emu_system_top/core/a52_* u_emu_system_top/core/cap_* u_emu_system_top/core/hb_d* u_emu_system_top/core/vb_d* u_emu_system_top/core/line_any* u_emu_system_top/core/frame_on* u_emu_system_top/core/sx_* u_emu_system_top/core/sy_* u_emu_system_top/core/ly_* u_emu_system_top/core/vacc* u_emu_system_top/core/row_* u_emu_system_top/core/second* u_emu_system_top/core/p0_* u_emu_system_top/core/m_* u_emu_system_top/core/m1_* u_emu_system_top/core/mx_* u_emu_system_top/core/my_* u_emu_system_top/core/mc_* u_emu_system_top/core/lb_* u_emu_system_top/core/pix_* u_emu_system_top/core/audio_* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/a78/*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE* u_emu_system_top/rom_bridge/*/AD* u_emu_system_top/rom_bridge/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/a78/*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE* u_emu_system_top/rom_bridge/*/AD* u_emu_system_top/rom_bridge/*/CE*}] -hold -end 1
set_multicycle_path -through [get_pins {u_emu_system_top/core/a78/*/DO*}] -to [get_regs {u_emu_system_top/core/a78/* u_emu_system_top/core/info_* u_emu_system_top/core/offset* u_emu_system_top/core/settle_n* u_emu_system_top/core/state_* u_emu_system_top/core/addr_r* u_emu_system_top/core/rd_r* u_emu_system_top/core/pending* u_emu_system_top/core/bad_image* u_emu_system_top/core/reset_ticks* u_emu_system_top/core/dec_fire* u_emu_system_top/core/rom_byte* u_emu_system_top/core/r78_read* u_emu_system_top/core/byte_* u_emu_system_top/core/a52_* u_emu_system_top/core/cap_* u_emu_system_top/core/hb_d* u_emu_system_top/core/vb_d* u_emu_system_top/core/line_any* u_emu_system_top/core/frame_on* u_emu_system_top/core/sx_* u_emu_system_top/core/sy_* u_emu_system_top/core/ly_* u_emu_system_top/core/vacc* u_emu_system_top/core/row_* u_emu_system_top/core/second* u_emu_system_top/core/p0_* u_emu_system_top/core/m_* u_emu_system_top/core/m1_* u_emu_system_top/core/mx_* u_emu_system_top/core/my_* u_emu_system_top/core/mc_* u_emu_system_top/core/lb_* u_emu_system_top/core/pix_* u_emu_system_top/core/audio_* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -through [get_pins {u_emu_system_top/core/a78/*/DO*}] -to [get_regs {u_emu_system_top/core/a78/* u_emu_system_top/core/info_* u_emu_system_top/core/offset* u_emu_system_top/core/settle_n* u_emu_system_top/core/state_* u_emu_system_top/core/addr_r* u_emu_system_top/core/rd_r* u_emu_system_top/core/pending* u_emu_system_top/core/bad_image* u_emu_system_top/core/reset_ticks* u_emu_system_top/core/dec_fire* u_emu_system_top/core/rom_byte* u_emu_system_top/core/r78_read* u_emu_system_top/core/byte_* u_emu_system_top/core/a52_* u_emu_system_top/core/cap_* u_emu_system_top/core/hb_d* u_emu_system_top/core/vb_d* u_emu_system_top/core/line_any* u_emu_system_top/core/frame_on* u_emu_system_top/core/sx_* u_emu_system_top/core/sy_* u_emu_system_top/core/ly_* u_emu_system_top/core/vacc* u_emu_system_top/core/row_* u_emu_system_top/core/second* u_emu_system_top/core/p0_* u_emu_system_top/core/m_* u_emu_system_top/core/m1_* u_emu_system_top/core/mx_* u_emu_system_top/core/my_* u_emu_system_top/core/mc_* u_emu_system_top/core/lb_* u_emu_system_top/core/pix_* u_emu_system_top/core/audio_* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -hold -end 1
set_multicycle_path -through [get_pins {u_emu_system_top/core/a78/*/DO*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE* u_emu_system_top/rom_bridge/*/AD* u_emu_system_top/rom_bridge/*/CE*}] -setup -end 2
set_multicycle_path -through [get_pins {u_emu_system_top/core/a78/*/DO*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE* u_emu_system_top/rom_bridge/*/AD* u_emu_system_top/rom_bridge/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_regs {u_emu_system_top/core/a78/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_pins {u_emu_system_top/core/a78/*/AD* u_emu_system_top/core/a78/*/DI* u_emu_system_top/core/a78/*/WRE* u_emu_system_top/core/a78/*/CE*}] -hold -end 1
# a52
set_multicycle_path -from [get_regs {u_emu_system_top/core/a52/*}] -to [get_regs {u_emu_system_top/core/a52/* u_emu_system_top/core/info_* u_emu_system_top/core/offset* u_emu_system_top/core/settle_n* u_emu_system_top/core/state_* u_emu_system_top/core/addr_r* u_emu_system_top/core/rd_r* u_emu_system_top/core/pending* u_emu_system_top/core/bad_image* u_emu_system_top/core/reset_ticks* u_emu_system_top/core/dec_fire* u_emu_system_top/core/rom_byte* u_emu_system_top/core/r78_read* u_emu_system_top/core/byte_* u_emu_system_top/core/a52_* u_emu_system_top/core/cap_* u_emu_system_top/core/hb_d* u_emu_system_top/core/vb_d* u_emu_system_top/core/line_any* u_emu_system_top/core/frame_on* u_emu_system_top/core/sx_* u_emu_system_top/core/sy_* u_emu_system_top/core/ly_* u_emu_system_top/core/vacc* u_emu_system_top/core/row_* u_emu_system_top/core/second* u_emu_system_top/core/p0_* u_emu_system_top/core/m_* u_emu_system_top/core/m1_* u_emu_system_top/core/mx_* u_emu_system_top/core/my_* u_emu_system_top/core/mc_* u_emu_system_top/core/lb_* u_emu_system_top/core/pix_* u_emu_system_top/core/audio_* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/a52/*}] -to [get_regs {u_emu_system_top/core/a52/* u_emu_system_top/core/info_* u_emu_system_top/core/offset* u_emu_system_top/core/settle_n* u_emu_system_top/core/state_* u_emu_system_top/core/addr_r* u_emu_system_top/core/rd_r* u_emu_system_top/core/pending* u_emu_system_top/core/bad_image* u_emu_system_top/core/reset_ticks* u_emu_system_top/core/dec_fire* u_emu_system_top/core/rom_byte* u_emu_system_top/core/r78_read* u_emu_system_top/core/byte_* u_emu_system_top/core/a52_* u_emu_system_top/core/cap_* u_emu_system_top/core/hb_d* u_emu_system_top/core/vb_d* u_emu_system_top/core/line_any* u_emu_system_top/core/frame_on* u_emu_system_top/core/sx_* u_emu_system_top/core/sy_* u_emu_system_top/core/ly_* u_emu_system_top/core/vacc* u_emu_system_top/core/row_* u_emu_system_top/core/second* u_emu_system_top/core/p0_* u_emu_system_top/core/m_* u_emu_system_top/core/m1_* u_emu_system_top/core/mx_* u_emu_system_top/core/my_* u_emu_system_top/core/mc_* u_emu_system_top/core/lb_* u_emu_system_top/core/pix_* u_emu_system_top/core/audio_* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/a52/*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE* u_emu_system_top/rom_bridge/*/AD* u_emu_system_top/rom_bridge/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/a52/*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE* u_emu_system_top/rom_bridge/*/AD* u_emu_system_top/rom_bridge/*/CE*}] -hold -end 1
set_multicycle_path -through [get_pins {u_emu_system_top/core/a52/*/DO*}] -to [get_regs {u_emu_system_top/core/a52/* u_emu_system_top/core/info_* u_emu_system_top/core/offset* u_emu_system_top/core/settle_n* u_emu_system_top/core/state_* u_emu_system_top/core/addr_r* u_emu_system_top/core/rd_r* u_emu_system_top/core/pending* u_emu_system_top/core/bad_image* u_emu_system_top/core/reset_ticks* u_emu_system_top/core/dec_fire* u_emu_system_top/core/rom_byte* u_emu_system_top/core/r78_read* u_emu_system_top/core/byte_* u_emu_system_top/core/a52_* u_emu_system_top/core/cap_* u_emu_system_top/core/hb_d* u_emu_system_top/core/vb_d* u_emu_system_top/core/line_any* u_emu_system_top/core/frame_on* u_emu_system_top/core/sx_* u_emu_system_top/core/sy_* u_emu_system_top/core/ly_* u_emu_system_top/core/vacc* u_emu_system_top/core/row_* u_emu_system_top/core/second* u_emu_system_top/core/p0_* u_emu_system_top/core/m_* u_emu_system_top/core/m1_* u_emu_system_top/core/mx_* u_emu_system_top/core/my_* u_emu_system_top/core/mc_* u_emu_system_top/core/lb_* u_emu_system_top/core/pix_* u_emu_system_top/core/audio_* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -through [get_pins {u_emu_system_top/core/a52/*/DO*}] -to [get_regs {u_emu_system_top/core/a52/* u_emu_system_top/core/info_* u_emu_system_top/core/offset* u_emu_system_top/core/settle_n* u_emu_system_top/core/state_* u_emu_system_top/core/addr_r* u_emu_system_top/core/rd_r* u_emu_system_top/core/pending* u_emu_system_top/core/bad_image* u_emu_system_top/core/reset_ticks* u_emu_system_top/core/dec_fire* u_emu_system_top/core/rom_byte* u_emu_system_top/core/r78_read* u_emu_system_top/core/byte_* u_emu_system_top/core/a52_* u_emu_system_top/core/cap_* u_emu_system_top/core/hb_d* u_emu_system_top/core/vb_d* u_emu_system_top/core/line_any* u_emu_system_top/core/frame_on* u_emu_system_top/core/sx_* u_emu_system_top/core/sy_* u_emu_system_top/core/ly_* u_emu_system_top/core/vacc* u_emu_system_top/core/row_* u_emu_system_top/core/second* u_emu_system_top/core/p0_* u_emu_system_top/core/m_* u_emu_system_top/core/m1_* u_emu_system_top/core/mx_* u_emu_system_top/core/my_* u_emu_system_top/core/mc_* u_emu_system_top/core/lb_* u_emu_system_top/core/pix_* u_emu_system_top/core/audio_* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -hold -end 1
set_multicycle_path -through [get_pins {u_emu_system_top/core/a52/*/DO*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE* u_emu_system_top/rom_bridge/*/AD* u_emu_system_top/rom_bridge/*/CE*}] -setup -end 2
set_multicycle_path -through [get_pins {u_emu_system_top/core/a52/*/DO*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE* u_emu_system_top/rom_bridge/*/AD* u_emu_system_top/rom_bridge/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/sysin_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/rom_byte_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_regs {u_emu_system_top/core/a52/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_pins {u_emu_system_top/core/a52/*/AD* u_emu_system_top/core/a52/*/DI* u_emu_system_top/core/a52/*/WRE* u_emu_system_top/core/a52/*/CE*}] -hold -end 1
# info block and system: static, written before any use
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/info_v_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/system_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -hold -end 1
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/pal_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -hold -end 1
# a78_base (the 7800 file's start, header or not) follows the info block, so
# it is static while a game runs too.
set_multicycle_path -from [get_regs {u_emu_system_top/core/a78_base_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/a78_base_*}] -to [get_regs {u_emu_system_top/core/* u_emu_system_top/rom_bridge/* u_emu_system_top/state_engine/*}] -hold -end 1
# one system runs at a time
set_false_path -from [get_regs {u_emu_system_top/core/a78/*}] -to [get_regs {u_emu_system_top/core/a52/*}]
set_false_path -from [get_regs {u_emu_system_top/core/a52/*}] -to [get_regs {u_emu_system_top/core/a78/*}]
# The state engine reads through the ROM cache only while it owns it (the
# system frozen, its outputs still): a system's address reaches the engine's
# logic through the cache's ready only on paths that are never live.
set_multicycle_path -from [get_regs {u_emu_system_top/core/a78/* u_emu_system_top/core/a52/*}] -to [get_regs {u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -from [get_regs {u_emu_system_top/core/a78/* u_emu_system_top/core/a52/*}] -to [get_regs {u_emu_system_top/state_engine/*}] -hold -end 1
set_multicycle_path -through [get_pins {u_emu_system_top/core/a78/*/DO* u_emu_system_top/core/a52/*/DO*}] -to [get_regs {u_emu_system_top/state_engine/*}] -setup -end 2
set_multicycle_path -through [get_pins {u_emu_system_top/core/a78/*/DO* u_emu_system_top/core/a52/*/DO*}] -to [get_regs {u_emu_system_top/state_engine/*}] -hold -end 1
