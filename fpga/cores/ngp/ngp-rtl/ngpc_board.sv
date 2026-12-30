// The console without its memories: clocks, K2 chip with the small CPU, cartridge flash logic, launcher.
// Launch block at PSRAM 0x430000 (written by the MCU): 'N','G','P','1'; size (4 bytes); flags (bit 0 first chip is 8 Mbit, bit 1 monochrome,
// bit 2 crop); patch count; 6 spare; then per patch: work RAM offset (2 bytes), value, 0. The patches are the BIOS setup bytes
// (language, colours, checksum): they go in after the BIOS's own cold start, then the power button is pressed.
module ngpc_board (
	input  wire        clk, reset, quiet, input wire [6:0] btn,
	output wire        bios_rd, output wire [14:0] bios_a, input wire [15:0] bios_q, input wire bios_ok,
	output wire        c_req, c_we, output wire [21:0] c_addr, output wire [15:0] c_wdata, output wire [1:0] c_be, input wire [15:0] c_rdata, input wire c_done,
	output reg         l_rd, output reg [14:0] l_a, input wire [15:0] l_q, input wire l_done,
	output wire        px, de, sp, output wire [11:0] rgb, output wire [15:0] audio_l, audio_r,
	output reg         hold, input wire resume_ok, output wire paused, output reg bad_image, output reg crop
);
	// ---- pause between two frames, or at once when no frames come
	reg spq; reg [20:0] nosp; wire top = px && sp && !spq;
	always @(posedge clk) begin
		if (px) spq <= sp;
		nosp <= top ? 21'd0 : nosp[20] ? nosp : nosp + 21'd1;
		if (!hold && quiet && (top || nosp[20])) hold <= 1'b1;
		if (hold && !quiet && resume_ok) hold <= 1'b0;
		if (reset) begin hold <= 1'b0; spq <= 1'b0; nosp <= 21'd0; end
	end
	wire flash_busy; assign paused = hold && !flash_busy && !c_req;
	// ---- launcher
	localparam HEAD = 3'd0, CLEAR = 3'd1, CONF = 3'd2, COLD = 3'd3, PATCH = 3'd4, PRESS = 3'd5, RUN = 3'd6, FAIL = 3'd7;
	reg [2:0] st; reg [21:0] size; reg f8, mono; reg [7:0] left; reg [13:0] wa; reg [7:0] wd; reg we; reg [24:0] pw; reg mrst, conf, half;
	wire ready; wire pwr = (st == PRESS);
	always @(posedge clk) begin
		we <= 1'b0; conf <= 1'b0;
		if (l_done) begin l_rd <= 1'b0; l_a <= l_a + 15'd1; end
		case (st)
			HEAD: begin
				if (!l_rd && !l_done) l_rd <= 1'b1;
				if (l_done) case (l_a[2:0])
					3'd0: if (l_q != 16'h474E) st <= FAIL;
					3'd1: if (l_q != 16'h3150) st <= FAIL;
					3'd2: size[15:0] <= l_q;
					3'd3: size[21:16] <= (l_q[7:0] >= 8'h40) ? 6'h3F : l_q[5:0];
					default: begin {crop, mono, f8} <= l_q[2:0]; left <= l_q[15:8]; st <= CLEAR; wa <= 14'd0; wd <= 8'd0; we <= 1'b1; end
				endcase
			end
			CLEAR: begin we <= 1'b1; wa <= wa + 14'd1; if (wa == 14'h2FFF) begin we <= 1'b0; st <= CONF; conf <= 1'b1; end end
			CONF: begin st <= COLD; half <= 1'b0; l_a <= 15'd8; end
			COLD: begin mrst <= 1'b0; if (!mrst && ready) st <= (left == 8'd0) ? PRESS : PATCH; end
			PATCH: begin
				if (left == 8'd0) st <= PRESS;
				else if (!l_rd && !l_done) l_rd <= 1'b1;
				if (l_done) begin half <= !half; if (!half) wa <= l_q[13:0]; else begin wd <= l_q[7:0]; we <= 1'b1; left <= left - 8'd1; end end
			end
			// held 24 frames like the original: the BIOS re-reads the button for 150-300 ms and switches off if it was let go
			PRESS: begin pw <= pw + 25'd1; if (pw == 25'd19_677_143) st <= RUN; end
			default: ;
		endcase
		bad_image <= (st == FAIL);
		if (reset) begin st <= HEAD; l_rd <= 1'b0; l_a <= 15'd0; mrst <= 1'b1; pw <= 25'd0; crop <= 1'b0; mono <= 1'b0; f8 <= 1'b0; bad_image <= 1'b0; end
	end
	wire [24:0] bytes = (size[21:16] == 6'h3F) ? 25'h0400000 : {3'd0, size};
	// ---- the machine
	wire [2:0] gear; wire ce_6m144, ce_3m072, ce_cpu, ce_t900, ce_32k768;
	ngp_clocks clocks (.clk(clk), .reset(mrst), .hold(hold), .gear(gear), .ce_6m144(ce_6m144), .ce_3m072(ce_3m072), .ce_cpu(ce_cpu), .ce_t900(ce_t900), .ce_32k768(ce_32k768));
	wire [20:0] cart_a; wire [7:0] cart_d_i, cart_d_o; wire cart_rdy, nce0, nce1, noe, nwe;
	k2_soc soc (
		.clk_sys(clk), .reset(mrst), .ce_x1(ce_6m144), .ce_x1_div2(ce_3m072), .ce_cpu(ce_cpu), .ce_t900(ce_t900), .ce_xt1(ce_32k768), .gear(gear),
		.mono_strap(mono), .palette_frame_boundary(1'b0), .bios_wr(1'b0), .bios_sel(1'b0), .bios_addr(15'd0), .bios_data(16'd0),
		.bios_rd(bios_rd), .bios_a(bios_a), .bios_q(bios_q), .bios_ok(bios_ok),
		.cheat_load_begin(1'b0), .cheat_invalidate(1'b0), .cheat_commit_req(1'b0), .cheat_commit_done(), .cheat_code(129'd0),
		.cart_a(cart_a), .cart_d_i(cart_d_i), .cart_rd_ready(cart_rdy), .cart_d_o(cart_d_o), .cart_d_oe(), .cart_nce0(nce0), .cart_nce1(nce1), .cart_noe(noe), .cart_nwe(nwe),
		.lcd_r(rgb[11:8]), .lcd_g(rgb[7:4]), .lcd_b(rgb[3:0]), .lcd_dclk_ce(px), .lcd_de(de), .lcd_hs(), .lcd_vs(), .lcd_lp(), .lcd_sp(sp),
		.dac_l(), .dac_r(), .audio_l(audio_l), .audio_r(audio_r), .btn_n(~btn), .pwr_btn_n(!pwr), .mpoff_n(), .bios_setup_ready(ready), .bios_mono_active(),
		.an0(10'h3FF), .led(), .inp0(1'b1), .link_txd(), .link_rxd(1'b1), .link_rts_n(), .link_cts_n(1'b1), .link_present(1'b0),
		.ss_bus_adr(10'h3FF), .ss_bus_din(64'd0), .ss_bus_wren(1'b0), .ss_bus_dout(), .ss_mem_type(2'd0), .ss_mem_active(we), .ss_mem_addr(wa), .ss_mem_wdata(wd),
		.ss_mem_wren(we), .ss_mem_rden(1'b0), .ss_mem_rdata(), .loading_savestate(1'b0), .pause_req(1'b0), .pause_ready());
	wire [24:0] ca; assign c_addr = ca[21:0];
	ngp_cart cart (
		.clk(clk), .ce(1'b1), .reset(reset), .image_bytes(bytes), .config_load(conf), .force_8m_die0(f8), .force_flash_read(1'b0), .size_code0(), .size_code1(), .cart_bytes(), .cart_present(),
		.A(cart_a), .d_in(cart_d_o), .nCE0(nce0), .nCE1(nce1), .nOE(noe), .nWE(nwe), .d_out(cart_d_i), .d_oe(), .rd_ready(cart_rdy),
		.mem_req(c_req), .mem_we(c_we), .mem_addr(ca), .mem_wdata(c_wdata), .mem_be(c_be), .mem_lane(), .mem_tag(), .mem_flash(), .mem_rdata(c_rdata), .mem_rvalid(c_done && !c_we), .mem_done(c_done),
		.dirty_pulse(), .dirty0(), .dirty1(), .dirty0_event(), .dirty0_block(), .dirty1_event(), .dirty1_block(), .dirty_clear(1'b0), .flash_busy(flash_busy), .die_busy(),
		.ss_bus_adr(10'h3FF), .ss_bus_din(64'd0), .ss_bus_wren(1'b0), .ss_bus_rst(1'b0), .ss_bus_dout(), .ss_restore_is_rewind(1'b0), .pause_req(1'b0), .pause_ready());
endmodule
