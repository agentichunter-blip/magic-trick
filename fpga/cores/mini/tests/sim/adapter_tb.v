// mini_ss_adapter.sv on a scanned system (C8 by default), for adapter_check.cpp
module adapter_tb(
 input clk, input run_ce, input save_req, input load_req,
 output state_loaded, output state_busy,
 output [63:0] ss_din, input [63:0] ss_dout, output [25:0] ss_adr, output ss_rnw, output ss_ena, input ss_done,
 input [15:0] keys, input [8:0] vid_addr, output [15:0] vid_data, output beep, output hires,
 input reset, input load_we, input [12:0] load_addr, input [7:0] load_data);
 wire frozen, ss_run, ss_scan, ss_in, ss_hold_set, ss_ram_own, ss_ram_we, ss_ram_ce, ss_out;
 wire [7:0] ss_ram_idx; wire [13:0] ss_ram_ad; wire [31:0] ss_ram_di, ss_ram_do;
 mini_ss_adapter a(.clk(clk), .reset(1'b0), .system(2'd3), .save_req(save_req), .load_req(load_req),
  .state_loaded(state_loaded), .state_busy(state_busy), .ss_din(ss_din), .ss_dout(ss_dout), .ss_adr(ss_adr),
  .ss_rnw(ss_rnw), .ss_ena(ss_ena), .ss_done(ss_done), .frozen(frozen), .ss_run(ss_run), .ss_scan(ss_scan),
  .ss_in(ss_in), .ss_hold_set(ss_hold_set), .ss_ram_own(ss_ram_own), .ss_ram_idx(ss_ram_idx), .ss_ram_ad(ss_ram_ad),
  .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce), .ss_out(ss_out), .ss_ram_do(ss_ram_do));
 c8_sys_ss s(.clk(clk), .reset(reset), .keys(keys), .ipf(16'd200), .q_shift(1'b0), .q_loadstore(1'b0), .q_jump(1'b0),
  .q_logic(1'b0), .q_clip(1'b0), .q_vblank(1'b0), .load_we(load_we), .load_addr(load_addr), .load_data(load_data),
  .vid_addr(vid_addr), .vid_data(vid_data), .hires(hires), .beep(beep), .halted(), .frame_tick(),
  .ss_ce(run_ce && !frozen), .ss_run(ss_run), .ss_scan(ss_scan), .ss_in(ss_in), .ss_out(ss_out), .ss_hold_set(ss_hold_set),
  .ss_ram_own(ss_ram_own), .ss_ram_idx(ss_ram_idx), .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we),
  .ss_ram_ce(ss_ram_ce), .ss_ram_do(ss_ram_do));
endmodule
