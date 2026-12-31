// The PICO-8 core (P8_MiSTer, cut down) on the board's PSRAM port, panel stream and audio.
module p8_board (input clk, input mrst, input reset, input pause, input stretch,   // mrst: the memory controller is in reset (it forgets requests)
	 input [8:0] buttons, input hclk, input hreset,
	output x_request, output x_read, output [22:0] x_address, output [15:0] x_wdata, output [10:0] x_length,
	input x_write_next, input x_done, input x_valid, input [15:0] x_rdata, output idle,
	output [15:0] audio, output running,
	output bad,               // no valid game image in memory: the core does not start
	// the save file for the MCU (p8_save.sv)
	input [1:0] snap_blk, input snap_t, input [15:0] snap_seq, output snap_ready, output [15:0] snap_ready_seq, output save_dirty, input qclk, input [10:0] qaddr, output [7:0] qdata,
	output lcd_pixel, output [14:0] lcd_data, output [1:0] lcd_mode, output lcd_on, output lcd_vsync);
wire [28:0] a; wire [7:0] bc; wire rd, we; wire [63:0] din; wire ce, hs, vs, hb, vb; wire [7:0] r, g, b;
reg menu_d = 1'b1; always @(posedge clk) menu_d <= buttons[6];
wire [63:0] rq; wire rv; wire [7:0] be;
wire sv_we; wire [8:0] sv_a; wire ss_fetch, ss_fetched; wire [15:0] sv_d;
wire fit;   // 144x144 instead of 128x128 from the next frame on (p8_panel.sv)
wire quiet, pidle; wire pb, pready, pfull, drop, fw; wire [22:0] fsize;
p8_soc soc (.clk(clk), .reset(reset), .mem_ready(pready), .quiet(quiet), .file_size(fsize), .started(drop), .ioctl_download(1'b0), .ioctl_index(16'd0), .ioctl_wr(1'b0), .ioctl_addr(27'd0), .ioctl_dout(8'd0), .ioctl_wait(),
	.buttons({10'd0, buttons[5], buttons[4], buttons[1], buttons[0], buttons[3], buttons[2]}), .pause(pause), .menu(buttons[6] && !menu_d), .ss_slot(2'd0), .mouse_speed(2'd0), .ps2_mouse(25'd0), .mouse_wheel(8'd0), .ps2_key(11'd0),
	.frames(32'd0), .timestamp(33'd0), .show_fps(1'b0), .scale({fit, fit, 1'b0}), .mrst(mrst), .sv_we(sv_we), .sv_a(sv_a), .sv_ss(ss_fetch), .sv_d(sv_d), .snap_blk(snap_blk), .ss_fetch(ss_fetch), .ss_fetched(ss_fetched),
	.snap_t(snap_t), .snap_seq(snap_seq), .snap_ready(snap_ready), .snap_ready_seq(snap_ready_seq), .save_dirty(save_dirty), .qclk(qclk), .qaddr(qaddr), .qdata(qdata),
	.DDRAM_ADDR(a), .DDRAM_BURSTCNT(bc), .DDRAM_RD(rd), .DDRAM_WE(we), .DDRAM_DIN(din), .DDRAM_BE(be), .DDRAM_BUSY(pb), .DDRAM_DOUT(rq), .DDRAM_DOUT_READY(rv),
	.ce_pix(ce), .r(r), .g(g), .b(b), .hs(hs), .vs(vs), .hblank(hb), .vblank(vb), .audio(audio), .running(running), .con_wr(), .con_data(), .exit_wr(), .exit_code(), .frame_wr(fw));
// the 32 MiB map on the 8 MiB PSRAM; once the cart has started, its file's pages are free
// A stop in the middle of a transaction: the caches first finish it (p8_soc.sv), so the pager serves them until the core is
// quiet and only then goes back to its start; `idle` in reset means that, and nothing is written from then on.
// From power-on (or a reset of the controller) the pager stays in reset until the core has reported quiet once: a request made
// while the controller is still in reset is lost, and the pager would wait for its end for ever.
reg pwr = 1'b1; always @(posedge clk) if (mrst) pwr <= 1'b1; else if (quiet) pwr <= 1'b0;
wire preset = pwr || (reset && quiet); reg preset_q = 1'b0; always @(posedge clk) preset_q <= preset;
assign idle = pidle && (!reset || preset_q);
p8_pager pager (.clk(clk), .mrst(mrst), .reset(preset), .drop(drop), .ready(pready), .full(pfull), .file_size(fsize), .bad(bad), .idle(pidle),
	.a(a[21:0]), .bc(bc), .rd(rd), .we(we), .din(din), .be(be), .busy(pb), .dout(rq), .dv(rv),
	.x_request(x_request), .x_read(x_read), .x_address(x_address), .x_wdata(x_wdata), .x_length(x_length),
	.x_write_next(x_write_next), .x_done(x_done), .x_valid(x_valid), .x_rdata(x_rdata), .sv_we(sv_we), .sv_a(sv_a), .sv_d(sv_d), .ss_fetch(ss_fetch), .ss_fetched(ss_fetched));
p8_panel panel (.clk(clk), .reset(reset), .ce(ce), .hb(hb), .vs(vs), .rgb({b[7:3], g[7:3], r[7:3]}), .stretch(stretch), .fit(fit), .hclk(hclk), .hreset(hreset),
	.lcd_pixel(lcd_pixel), .lcd_data(lcd_data), .lcd_mode(lcd_mode), .lcd_on(lcd_on), .lcd_vsync(lcd_vsync));
endmodule
