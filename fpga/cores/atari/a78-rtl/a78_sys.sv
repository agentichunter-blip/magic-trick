// Atari 7800 for the Magic Trick Atari core: Atari7800_MiSTer's top.sv (MIT,
// Jamie Blanks) cut down to the 7800 itself, with one clock and no clock
// enables of its own, so tools/scanify.py can give it save states.
//
// Kept: SALLY, MARIA, TIA (sound, WSYNC, the fire buttons), RIOT, the two 2 KB
// RAMs, INPTCTRL, the cartridge logic (a78_cart.sv: SuperGame, Activision,
// Absolute and ACE banking, one POKEY, 16 KB cartridge RAM). The BIOS is always
// bypassed (MARIA starts in its post-BIOS state, as the MiSTer core's "skip
// BIOS"). Left out: 2600 mode (the mini core runs 2600 games), the ARM mapper,
// BupChip, DDR, the second POKEY, YM2151, Minnie, SN76489, High Score
// Cartridge, composite video and the MiSTer palette/video mux (the board takes
// MARIA's colour codes and draws them with its own palette).
//
// clk runs at the 7800's clk_sys rate, 14.318 MHz (the board gives it a clock
// enable). The cartridge ROM is outside: rom_a is the byte offset in the
// cartridge image, rom_rd says the bus is reading the cartridge this cycle,
// and rom_do must be ROM[rom_a] before the next clock edge whenever rom_rd is
// set (the board holds the clock until it is).
module a78_sys (
	input  logic        clk,
	input  logic        reset,
	input  logic        pal,
	input  logic [15:0] cart_flags,     // A78 header bytes 53-54 (cart type)
	input  logic  [7:0] cart_mapper,    // A78 v4 header byte 64
	input  logic [31:0] cart_size,      // ROM bytes (header removed)
	// ROM
	output logic [24:0] rom_a,
	output logic        rom_rd,
	input  logic  [7:0] rom_do,
	// controls (1 = pressed)
	input  logic        up, down, left, right, b1, b2,
	input  logic        sw_pause, sw_select, sw_reset,
	input  logic  [1:0] diff_a,         // bit 0 left, bit 1 right difficulty: 1 = A
	// video: MARIA colour code {chroma, luma} per pixel (pix on the clocks with a pixel)
	output logic  [7:0] yc,
	output logic        pix, hsync, vsync, hblank, vblank,
	// audio
	output logic [15:0] audio_l, audio_r
);

	wire clk_sys = clk;
	wire pause = 1'b0;
	wire PAL = pal;
	wire bypass_bios = 1'b1;
	wire tia_mode = 1'b0;
	wire cpu_driver = 1'b1;
	wire cart_present = 1'b1;
	wire loading = 1'b0;
	wire [7:0] clearval = 8'h00;

	logic           NMI_n;
	logic           maria_RDY;
	logic           halt_n;
	logic           maria_drive_AB;
	logic [15:0]    maria_AB_out;
	logic           tia_RDY;
	logic           tia_RDY_seen_high;
	logic [3:0]     audv0, audv1;
	logic           RDY;
	logic           IRQ_n;
	logic [15:0]    cpu_AB;
	logic           cpu_halt_n;
	logic           cpu_released;
	logic           maria_en;
	logic           lock_ctrl;
	logic           bios_en_b;
	logic           tia_en;
	logic [1:0]     ctrl_writes;
	logic [7:0]     read_DB;
	logic [7:0]     write_DB;
	logic [15:0]    AB;
	logic           RW;
	wire  [7:0]     physical_write_DB = write_DB;
	logic [7:0]     tia_DB_out, riot_DB_out, maria_DB_out, ram0_DB_out, ram1_DB_out, cart_DB_out;
	logic [7:0]     tia_DB_oe, riot_DB_oe, maria_DB_oe, cart_DB_oe;
	logic           cpu_DB_oe, cpu_AB_oe, cpu_RW_oe;
	logic [15:0]    pokey_audio_r, pokey_audio_l;
	logic           mclk0;
	logic           mclk1;
	logic           cs_ram0, cs_ram1, cs_tia, cs_riot, cs_maria;
	logic [7:0]     open_bus;
	wire            cart_read_flag, ext_audio;
	logic           cpu_rwn;
	logic [15:0]    last_address;
	logic           pclk1, pclk0, pclk1_m, pclk0_m, pclk1_t, pclk0_t;
	logic           pclk1_raw, pclk0_raw;
	logic           phase_source_tia;
	logic           phase_edge_source_tia;
	logic           phase_source_stable;
	logic           phase_valid;
	logic           reset_hold = 1'b1;
	logic [1:0]     reset_phase_wait = 2'd0;
	// 20 ms of held reset at the real clock rate, as upstream (memory clears)
	localparam [18:0] RESET_MIN_CYCLES = 19'd286364;
	logic [18:0]    reset_count = RESET_MIN_CYCLES;
	logic           tia_clk_x2;
	logic [17:0]    cartram_addr;
	logic           cartram_wr, cartram_rd;
	logic [7:0]     cartram_wrdata, cartram_data;
	logic [3:0]     idump, i_out;
	logic [1:0]     ilatch;
	logic [7:0]     PAin, PBin, PAout, PBout;

	wire effective_reset = reset | reset_hold;
	wire phase_source_request_tia = cpu_driver && !effective_reset &&
		ctrl_writes == 2'd2 && tia_en;
	wire first_phase_is_phi1 = 1'b0;   // bypass_bios && tia_mode && ..., tia_mode is 0

	always_ff @(posedge clk_sys) begin
		if (reset) begin
			reset_hold <= 1'b1;
			reset_phase_wait <= 2'd0;
			reset_count <= RESET_MIN_CYCLES;
		end
		else if (|reset_count) begin
			reset_count <= reset_count - 19'd1;
		end
		else if (reset_hold && phase_source_stable && phase_valid &&
			!phase_source_tia) begin
			if (pclk1)
				reset_hold <= 1'b0;
		end
	end

	always_ff @(posedge clk_sys) begin
		if (effective_reset)
			tia_RDY_seen_high <= 1'b1;
		else if (!tia_RDY)
			tia_RDY_seen_high <= 1'b0;
		else if (pclk1)
			tia_RDY_seen_high <= 1'b1;
	end
	assign RDY = maria_RDY && tia_RDY && (~tia_en || tia_RDY_seen_high);
	assign cpu_halt_n = (ctrl_writes == 2'd2) ? halt_n : 1'b1;

	wire [7:0] DB = cpu_DB_oe ? physical_write_DB : read_DB;

	always_ff @(posedge clk_sys) begin
		open_bus <= DB;
		last_address <= AB;
	end

	wire cs_cart = ~|{cs_ram0, cs_ram1, cs_tia, cs_riot, cs_maria};

	always_comb begin
		case ({cpu_AB_oe, maria_drive_AB})
			2'b00 : AB = last_address;
			2'b01 : AB = maria_AB_out;
			2'b10 : AB = cpu_AB;
			2'b11 : AB = cpu_AB & maria_AB_out;
		endcase
		RW = cpu_RW_oe ? cpu_rwn : 1'b1;

		read_DB = open_bus;
		if (RW) begin
			if (cs_ram0)  read_DB = ram0_DB_out;
			if (cs_ram1)  read_DB = ram1_DB_out;
			if (cs_tia)   read_DB = (tia_DB_out   & tia_DB_oe)   | (open_bus & ~tia_DB_oe);
			if (cs_riot)  read_DB = (riot_DB_out  & riot_DB_oe)  | (open_bus & ~riot_DB_oe);
			if (cs_maria) read_DB = (maria_DB_out & maria_DB_oe) | (open_bus & ~maria_DB_oe);
			if (cs_cart && cart_present)
				read_DB = (cart_DB_out & cart_DB_oe) | (open_bus & ~cart_DB_oe);
		end
	end

	cpu_phase_controller phase_controller
	(
		.clk_sys        (clk_sys),
		.request_tia    (phase_source_request_tia),
		.maria_phi1     (pclk1_m),
		.maria_phi2     (pclk0_m),
		.tia_phi1       (pclk1_t),
		.tia_phi2       (pclk0_t),
		.phi1           (pclk1_raw),
		.phi2           (pclk0_raw),
		.active_tia     (phase_source_tia),
		.edge_source_tia(phase_edge_source_tia),
		.source_stable  (phase_source_stable),
		.phase_valid    (phase_valid)
	);

	// Memory: the two 2 KB RAM chips
	spram #(.addr_width(11), .mem_name("RAM0")) ram0
	(
		.clock          (clk_sys),
		.address        (AB[10:0]),
		.data           (write_DB),
		.wren           (~RW & cs_ram0 & pclk0),
		.q              (ram0_DB_out),
		.cs             (1'b1)
	);

	spram #(.addr_width(11), .mem_name("RAM1")) ram1
	(
		.clock          (clk_sys),
		.address        (AB[10:0]),
		.data           (write_DB),
		.wren           (~RW & cs_ram1 & pclk0),
		.q              (ram1_DB_out),
		.cs             (1'b1)
	);

	// MARIA
	logic maria_vblank, maria_vblank_ex, maria_vsync, maria_hblank, maria_hsync;
	logic [3:0] maria_luma, maria_chroma;

	maria maria_inst(
		.ce             (1'b1),
		.mclk0          (mclk0),
		.mclk1          (mclk1),
		.tia_clk_x2     (tia_clk_x2),
		.AB_in          (AB),
		.AB_out         (maria_AB_out),
		.drive_AB       (maria_drive_AB),
		.hide_border    (1'b1),
		.bypass_bios    (bypass_bios),
		.PAL            (PAL),
		.d_in           (DB),
		.DB_out         (maria_DB_out),
		.DB_out_oe      (maria_DB_oe),
		.reset          (effective_reset),
		.clk_sys        (clk_sys),
		.pclk0          (pclk0_m),
		.pclk1          (pclk1_m),
		.pclk2          (pclk0),
		.RW             (RW),
		.maria_en       (maria_en),
		.YC             ({maria_chroma, maria_luma}),
		.cs_ram0        (cs_ram0),
		.cs_ram1        (cs_ram1),
		.cs_riot        (cs_riot),
		.cs_tia         (cs_tia),
		.cs_maria       (cs_maria),
		.NMI_n          (NMI_n),
		.halt_n         (halt_n),
		.ready          (maria_RDY),
		.vsync          (maria_vsync),
		.vblank         (maria_vblank),
		.vblank_ex      (maria_vblank_ex),
		.hsync          (maria_hsync),
		.hblank         (maria_hblank)
	);

	assign yc = {maria_chroma, maria_luma};
	assign pix = mclk1;
	assign hsync = maria_hsync;
	assign vsync = maria_vsync;
	assign hblank = maria_hblank;
	assign vblank = maria_vblank_ex;

	TIA tia_inst
	(
		.clk            (clk_sys),
		.ce             (tia_clk_x2),
		.is_7800        (~(phase_source_tia || phase_edge_source_tia)),
		.phi0           (),
		.phi1           (),
		.phi0_gen       (pclk0_t),
		.phi1_gen       (pclk1_t),
		.phi2           (pclk0),
		.RW_n           (RW),
		.rdy            (tia_RDY),
		.addr           ({(AB[5] & tia_en), AB[4:0]}),
		.d_in           (physical_write_DB),
		.d_out          (tia_DB_out),
		.d_out_oe       (tia_DB_oe),
		.i              (idump),
		.i_out          (i_out),
		.i4             (ilatch[0]),
		.i5             (ilatch[1]),
		.aud0           (audv0),
		.aud1           (audv1),
		.col            (),
		.lum            (),
		.BLK_n          (),
		.sync           (),
		.cs0_n          (~cs_tia),
		.cs2_n          (~cs_tia),
		.rst            (effective_reset),
		.video_ce       (),
		.vblank         (),
		.hblank         (),
		.hgap           (),
		.vsync          (),
		.hsync          (),
		.row            (),
		.column         (),
		.phi1_in        (pclk1),
		.cart_ce        (),
		.decomb         (1'b0),
		.is_pal         (),
		.stabilize      (1'b0),
		.is_f1          (),
		.paddle_read    ()
	);

	// Audio: TIA through upstream's measured mix table, plus POKEY
	logic [15:0] audio_lut[32];
	assign audio_lut = '{
		16'h0000, 16'h0842, 16'h0FFF, 16'h1745, 16'h1E1D, 16'h2492, 16'h2AAA, 16'h306E,
		16'h35E4, 16'h3B13, 16'h3FFF, 16'h44AE, 16'h4924, 16'h4D64, 16'h5173, 16'h5554,
		16'h590A, 16'h5C97, 16'h5FFF, 16'h6343, 16'h6665, 16'h6968, 16'h6C4D, 16'h6F17,
		16'h71C6, 16'h745C, 16'h76DA, 16'h7942, 16'h7B95, 16'h7DD3, 16'h7FFF, 16'hFFFF
	};
	wire [4:0] aud_index = audv0 + audv1;
	wire [15:0] tia_mono = audio_lut[aud_index];
	wire [16:0] audio_mix_r = tia_mono + pokey_audio_r;
	wire [16:0] audio_mix_l = tia_mono + pokey_audio_l;
	assign audio_r = ext_audio ? audio_mix_r[16:1] : audio_mix_r[15:0];
	assign audio_l = ext_audio ? audio_mix_l[16:1] : audio_mix_l[15:0];

	M6532 riot_inst
	(
		.clk          (clk_sys),
		.ce           (pclk0),
		.res_n        (~effective_reset),
		.ram_init     (effective_reset),
		.ram_init_7800(~tia_mode),
		.addr         (AB[6:0]),
		.RW_n         (RW),
		.d_in         (physical_write_DB),
		.d_out        (riot_DB_out),
		.RS_n         (AB[9]),
		.IRQ_n        (),
		.IRQ_n_oe     (),
		.CS1          (AB[7]),
		.CS2_n        (~cs_riot),
		.PA_in        (PAin),
		.PA_out       (PAout),
		.PB_in        (PBin),
		.PB_out       (PBout),
		.oe           (riot_DB_oe),
		.PA_read      ()
	);

	M6502C cpu_inst
	(
		.pclk1        (pclk1_raw),
		.pclk0        (pclk0_raw),
		.phi1_ce      (pclk1),
		.phi2_ce      (pclk0),
		.clk_sys      (clk_sys),
		.reset        (effective_reset),
		.AB           (cpu_AB),
		.DB_IN        (read_DB),
		.DB_OUT       (write_DB),
		.DB_OE        (cpu_DB_oe),
		.AB_OE        (cpu_AB_oe),
		.RW_OE        (cpu_RW_oe),
		.RD           (cpu_rwn),
		.IRQ_n        (IRQ_n),
		.NMI_n        (NMI_n),
		.RDY          (RDY),
		.halt_n       (cpu_halt_n),
		.is_halted    (cpu_released)
	);

	ctrl_reg ctrl
	(
		.clk          (clk_sys),
		.pclk0        (pclk0),
		.d_in         (write_DB[3:0]),
		.cs           (cs_tia),
		.latch_b      (RW | lock_ctrl),
		.rst          (effective_reset),
		.lock_out     (lock_ctrl),
		.bypass_bios  (bypass_bios),
		.maria_en_out (maria_en),
		.bios_en_out  (bios_en_b),
		.tia_en_out   (tia_en),
		.writes       (ctrl_writes),
		.tia_mode     (tia_mode)
	);

	// Cartridge RAM: 16 KB (SuperGame RAM at $4000; larger banked RAM wraps)
	spram #(.addr_width(14), .mem_name("CRAM")) cart_ram
	(
		.clock          (clk_sys),
		.address        (cartram_addr[13:0]),
		.data           (cartram_wrdata),
		.wren           (cartram_wr & mclk1),
		.q              (cartram_data),
		.cs             (1'b1)
	);

	logic [24:0] cart_rom_address;
	a78_cart cart
	(
		.clk_sys        (clk_sys),
		.pclk0          (pclk0),
		.pclk1          (pclk1),
		.IRQ_n          (IRQ_n),
		.halt_n         (cpu_halt_n),
		.reset          (effective_reset),
		.address_in     (AB[15:0]),
		.din            (write_DB),
		.rom_din        (rom_do),
		.cart_flags     (cart_flags),
		.cart_mapper    (cart_mapper),
		.cart_size      (cart_size),
		.cart_save      (8'd0),
		.cart_cs        (cs_cart),
		.cart_xm        (8'd0),
		.cart_read      (cart_read_flag),
		.cartram_addr   (cartram_addr),
		.cartram_wr     (cartram_wr),
		.cartram_rd     (cartram_rd),
		.cartram_wrdata (cartram_wrdata),
		.cartram_data   (cartram_data),
		.rw             (RW),
		.dout           (cart_DB_out),
		.dout_oe        (cart_DB_oe),
		.pokey_audio_r  (pokey_audio_r),
		.pokey_audio_l  (pokey_audio_l),
		.rom_address    (cart_rom_address),
		.external_audio (ext_audio),
		.pokey_irq_en   (1'b0)
	);
	assign rom_a = cart_rom_address;
	assign rom_rd = cart_read_flag;

	// Controls, as the MiSTer core's 7800 joystick: RIOT port A is the
	// directions (low = pressed), the fire buttons go to the TIA's INPT0-5.
	always_comb begin
		PAin = {~right, ~left, ~down, ~up, 4'b1111};
		// two-button mode reads INPT0/1 (player 1: {F1 = right button, F2 = left})
		idump = {1'b0, 1'b0, b1, b2};
		ilatch = {1'b1, ~(b1 || b2)};
		PBin[7] = diff_a[1];
		PBin[6] = diff_a[0];
		PBin[5] = PBout[5];
		PBin[4] = PBout[4];
		PBin[3] = ~sw_pause;
		PBin[2] = PBout[2];
		PBin[1] = ~sw_select;
		PBin[0] = ~sw_reset;
	end
endmodule
