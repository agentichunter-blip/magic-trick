// P8 SoC: RV32IM CPU, caches on DDR3, PICO-8 RAM, MMIO, video,
// audio FIFO, the audio unit and the HPS loader. Memory map: docs/hardware.md.
//
//   0x0000_0000 - 0x01ff_ffff  DDR3 (cached), 32 MiB at DDR 0x3000_0000
//   0x1000_0000 - 0x1000_ffff  PICO-8 RAM (64 KiB block RAM)
//   0x2000_0000 - 0x2000_0fff  MMIO
//
// The save state port (SS_* registers) reaches MiSTer Main's save state
// area, DDR 0x3400_0000 (four 16 MiB slots), a 64-bit beat at a time.
//
// The CPU is held in reset until a program (the BIOS, or a p8c image:
// runtime + compiled cart) has been downloaded to address 0, and
// while a download is in progress; every download restarts it, and so
// does `reset` (OSD Reset, USER button).

module p8_soc #(
	parameter CLK_HZ = `CLKHZ
) (
	input             clk,
	input             reset,
	input             mem_ready,   // the page table is set up
	output reg        quiet,       // stopped by `reset`, all memory transactions finished
	input      [22:0] file_size,
	output            started,     // the cart has been read from its file

	// HPS download
	input             ioctl_download,
	input      [15:0] ioctl_index,
	input             ioctl_wr,
	input      [26:0] ioctl_addr,
	input       [7:0] ioctl_dout,
	output            ioctl_wait,

	input      [15:0] buttons,      // {player 1, player 0}, PICO-8 bit order
	input             pause,        // BUTTONS bit 31: the firmware waits
	input             menu,         // a pulse: BUTTONS bit 30 until BUTTONS is written (OSD "Cart menu")
	input       [1:0] ss_slot,      // BUTTONS bits 17:16 (OSD option)
	input       [1:0] mouse_speed,  // BUTTONS bits 29:28 (OSD option)
	// mouse and keyboard as hps_io delivers them (MOUSE and KEY registers)
	input      [24:0] ps2_mouse,
	input       [7:0] mouse_wheel,  // ps2_mouse_ext[7:0]
	input      [10:0] ps2_key,
	input      [31:0] frames,       // FRAMES register (0 = run forever)
	input      [32:0] timestamp,    // hps_io TIMESTAMP: bit 32 toggles when MiSTer Main sends the time (CLOCK)
	input             show_fps,     // fps overlay
	input       [2:0] scale,        // CRT scale: 1x, 1.5x, 1.75x, 2x, 3x, 4x (p8_video)

	// save file (p8_save.sv; SAVE_* registers): from the pager before a start, to the MCU at any time
	input             mrst,
	input             sv_we,
	input       [8:0] sv_a,
	input             sv_ss,
	input       [1:0] snap_blk,
	output            ss_fetch,
	input             ss_fetched,
	input      [15:0] sv_d,
	input             snap_t,
	input      [15:0] snap_seq,
	output            snap_ready,
	output     [15:0] snap_ready_seq,
	output            save_dirty,
	input             qclk,
	input      [10:0] qaddr,
	output      [7:0] qdata,

	// DDR3
	output     [28:0] DDRAM_ADDR,
	output      [7:0] DDRAM_BURSTCNT,
	output            DDRAM_RD,
	output            DDRAM_WE,
	output     [63:0] DDRAM_DIN,
	output      [7:0] DDRAM_BE,
	input             DDRAM_BUSY,
	input      [63:0] DDRAM_DOUT,
	input             DDRAM_DOUT_READY,

	// video
	output            ce_pix,
	output      [7:0] r,
	output      [7:0] g,
	output      [7:0] b,
	output            hs,
	output            vs,
	output            hblank,
	output            vblank,

	output     [15:0] audio,

	// status / debug
	output            running,
	output reg        con_wr,
	output reg  [7:0] con_data,
	output reg        exit_wr,
	output reg [31:0] exit_code,
	output reg        frame_wr
);

// ---------------------------------------------------------------- reset control

wire        loaded, ld_busy, arb_idle;
wire [31:0] cart_size, buf_size;
wire        ld_bios, ld_bios_wr;
wire [15:0] cart_seq;
wire  [5:0] cart_slot;
// The CPU and caches stop only between DDR transactions (`hold` lets the
// current one finish): the DDR controller does not see a reset and would
// still deliver the rest of a read burst, or wait for the rest of a write
// burst. A reset pulse is remembered until the CPU has stopped.
reg         cpu_reset = 1'b1;
reg         rst_req = 1'b1;
wire        run_req = loaded && !ld_busy && !rst_req;

always @(posedge clk) begin
	if (reset)                      rst_req <= 1'b1;
	else if (cpu_reset)             rst_req <= 1'b0;
	if (run_req)                    cpu_reset <= 1'b0;
	else if (arb_idle)              cpu_reset <= 1'b1;
end

assign running = !cpu_reset;

// ---------------------------------------------------------------- CPU

wire [31:0] if_addr, if_data, if_data0, if_data1;
wire  [3:0] if_way;
wire        if_valid, if_adv, if_ren, if_reread;
wire [28:0] if_pre0, if_pre1;
wire [14:0] de_addr;
wire        e_ld;
reg         p8_cpu_rd;   // the RAM was read for the CPU
wire [31:0] dm_addr, dm_wdata;
wire        dm_rd, dm_wr, dm_fencei, dm_hfind, dm_hnum, dm_pix, dm_zline;
wire [31:0] dm_hkey, p8heap;
wire  [3:0] dm_be;
wire        dm_stv;
wire  [2:0] dm_tag;
wire [31:0] dm_rdata0, dm_rdata1;
wire        dm_rsel1;
reg         dm_ready, dm_done;

// PICO-8 RAM read ports (see below): the CPU's copy, and the blitter's
// (while it owns the RAM) or the vblank copy's
wire        blt_own, blt_hold, ss_busy;
wire [13:0] cp_addr, blt_raddr, cpu_raddr;

// table unit (p8.hfind), see below
wire        tu_active, tu_rd, tu_done;
wire [31:0] tu_addr, tu_result;
// performance events (rv32_cpu's counters 0-7)
wire  [2:0] ic_pm;
wire  [3:0] dc_pm;
wire        tu_pm;

// Used in the CPU's ports, driven below. They must be declared before that: Gowin makes a one-bit net of an undeclared name
// in a port expression and then drops the later declaration with its assignment (warning EX3638; the core never got past
// its first load on the Chromatic, 2026-12-30).
wire        m_ddr, m_p8, m_ext, px_done, px_xt;
wire [31:0] p8_qc, x_cq, px_result;
reg  [31:0] mmio_q_r;

rv32_cpu cpu (
	.clk(clk), .reset(cpu_reset),
	.if_addr(if_addr), .if_adv(if_adv), .if_ren(if_ren), .if_reread(if_reread), .if_data(if_data), .if_valid(if_valid),
	.if_data0(if_data0), .if_data1(if_data1), .if_pre0(if_pre0), .if_pre1(if_pre1), .if_way(if_way),
	.e_ld(e_ld), .de_addr(de_addr), .ra_addr(cpu_raddr),
	.dm_addr(dm_addr), .dm_rd(dm_rd), .dm_wr(dm_wr), .dm_be(dm_be),
	.dm_wdata(dm_wdata), .dm_fencei(dm_fencei),
	.dm_hfind(dm_hfind), .dm_hnum(dm_hnum), .dm_pix(dm_pix), .dm_zline(dm_zline), .dm_stv(dm_stv), .dm_tag(dm_tag), .dm_hkey(dm_hkey), .p8heap(p8heap),
	.dm_rdata0(dm_rdata0), .dm_rdata1(dm_rdata1), .dm_rsel1(dm_rsel1),
	.dm_pdata(p8_qc), .dm_mdata(m_ext ? x_cq : mmio_q_r), .dm_p8(m_p8 && !m_ext), .dm_mmio(!m_ddr && (!m_p8 || m_ext)),
	.dm_ready(dm_ready), .dm_done(dm_done),
	.dm_hres(px_done ? px_result : tu_result),
	.pm_ev({tu_pm, dc_pm, ic_pm})
);

wire [3:0] m_region = dm_addr[31:28];
assign     m_ddr  = m_region == 4'h0;
assign     m_p8   = m_region == 4'h1;
wire       m_mmio = m_region == 4'h2;
assign     m_ext  = m_p8 && (dm_addr[15] || dm_addr[15:12] == 4'h4);   // PICO-8 RAM outside the chip (p8_ext)

// ---------------------------------------------------------------- caches + DDR

wire        ic_req, ic_gnt, ic_rd, ic_inval_done;
wire [21:0] ic_maddr;
wire        dc_req, dc_gnt, dc_rd, dc_we, dc_ready, dc_flush_done, dc_zl_done;
wire [21:0] dc_maddr;
wire [63:0] dc_mwdata;
wire [31:0] dc_rdata0, dc_rdata1;
wire        dc_rhit1, dc_t_rhit1, dc_t_ready;
wire [63:0] dc_rdata64_0, dc_rdata64_1;
wire        ld_req, ld_gnt, ld_we;
wire [21:0] ld_addr;
wire [63:0] ld_wdata;
wire  [7:0] ld_be;
wire        mem_busy, mem_rvalid;
wire [63:0] mem_rdata;
wire        ss_gnt, xm_req, xm_rd, xm_we;
wire [21:0] xm_addr;
wire [63:0] xm_wd;
wire  [7:0] xm_be;
reg   [1:0] fence_st;

p8_icache #(.WAYS(4)) icache (
	.clk(clk), .reset(cpu_reset),
	.addr(if_addr), .adv(if_adv), .ren(if_ren), .reread(if_reread), .data(if_data), .valid(if_valid),
	.data0(if_data0), .data1(if_data1), .pre0(if_pre0), .pre1(if_pre1), .way_q(if_way),
	.inval(fence_st == 2'd2), .inval_done(ic_inval_done), .pm(ic_pm),
	.mem_req(ic_req), .mem_gnt(ic_gnt), .mem_rd(ic_rd), .mem_addr(ic_maddr),
	.mem_busy(mem_busy), .mem_rdata(mem_rdata), .mem_rvalid(mem_rvalid)
);

// (while the table unit runs, the CPU waits in M with p8.hfind: no load,
// store or p8.zline of its own)
p8_dcache dcache (
	.clk(clk), .reset(cpu_reset),
	.e_addr(de_addr), .m_addr(dm_addr),
	// requesters that wait in M with a fixed address (registered signals)
	.m_hold(tu_active || (dm_zline && m_ddr && !dc_zl_done)),
	.m_rd(dm_rd && m_ddr), .m_wr(dm_wr && m_ddr), .m_zl(dm_zline && m_ddr),
	.m_be(dm_be), .m_wdata(dm_wdata), .m_stv(dm_stv), .m_tag(dm_tag),
	.t_act(tu_active), .t_addr(tu_addr), .t_rd(tu_rd),
	.rdata0(dc_rdata0), .rdata1(dc_rdata1), .rhit1(dc_rhit1), .rdata64_0(dc_rdata64_0), .rdata64_1(dc_rdata64_1),
	.t_rhit1(dc_t_rhit1), .ready(dc_ready), .t_ready(dc_t_ready), .zl_done(dc_zl_done),
	.flush(fence_st == 2'd1), .flush_done(dc_flush_done), .pm(dc_pm),
	.mem_req(dc_req), .mem_gnt(dc_gnt), .mem_rd(dc_rd), .mem_we(dc_we),
	.mem_addr(dc_maddr), .mem_wdata(dc_mwdata),
	.mem_busy(mem_busy), .mem_rdata(mem_rdata), .mem_rvalid(mem_rvalid)
);

// The MCU has put the BIOS and the cart file into the PSRAM (p8_pager maps them): one download into the cart buffer, slot 2.
reg bios_r = 1'b0; always @(posedge clk) if (reset) bios_r <= 1'b0; else if (ld_bios_wr) bios_r <= dm_wdata[0];
assign loaded = mem_ready; assign ld_busy = 1'b0; assign cart_size = 32'd1724272; assign ld_bios = bios_r; assign cart_seq = 16'd1; assign cart_slot = 6'd2; assign buf_size = {9'd0, file_size};
assign ld_req = 1'b0; assign ld_we = 1'b0; assign ld_addr = 22'd0; assign ld_wdata = 64'd0; assign ld_be = 8'd0; assign ioctl_wait = 1'b0;

p8_ddr_arb arb (
	.clk(clk), .hold(!run_req), .idle_caches(arb_idle),
	.c0_req(dc_req), .c0_rd(dc_rd), .c0_we(dc_we), .c0_addr(dc_maddr), .c0_wdata(dc_mwdata), .c0_gnt(dc_gnt),
	.c1_req(ic_req), .c1_rd(ic_rd), .c1_addr(ic_maddr), .c1_gnt(ic_gnt),
	.c2_req(ld_req), .c2_we(ld_we), .c2_addr(ld_addr), .c2_wdata(ld_wdata), .c2_be(ld_be), .c2_gnt(ld_gnt),
	.c3_req(xm_req), .c3_rd(xm_rd), .c3_we(xm_we), .c3_addr(xm_addr), .c3_wdata(xm_wd), .c3_be(xm_be), .c3_gnt(ss_gnt),
	.busy(mem_busy), .rdata(mem_rdata), .rvalid(mem_rvalid),
	.DDRAM_ADDR(DDRAM_ADDR), .DDRAM_BURSTCNT(DDRAM_BURSTCNT), .DDRAM_RD(DDRAM_RD), .DDRAM_WE(DDRAM_WE),
	.DDRAM_DIN(DDRAM_DIN), .DDRAM_BE(DDRAM_BE), .DDRAM_BUSY(DDRAM_BUSY),
	.DDRAM_DOUT(DDRAM_DOUT), .DDRAM_DOUT_READY(DDRAM_DOUT_READY)
);

// p8.hfind
p8_tunit tunit (
	.clk(clk), .reset(cpu_reset),
	.start(dm_hfind), .num(dm_hnum), .base(p8heap), .tab(dm_addr), .key(dm_hkey),
	.done(tu_done), .result(tu_result), .pm_hit(tu_pm),
	.active(tu_active), .addr(tu_addr), .rd(tu_rd), .ready(dc_t_ready),
	.rdata0(dc_rdata64_0), .rdata1(dc_rdata64_1), .rsel1(dc_t_rhit1)
);

// FENCE.I: write back the D$, then invalidate the I$
always @(posedge clk) begin
	if (cpu_reset) fence_st <= 2'd0;
	else case (fence_st)
		2'd0: if (dm_fencei) fence_st <= 2'd1;
		2'd1: if (dc_flush_done) fence_st <= 2'd2;
		2'd2: if (ic_inval_done) fence_st <= 2'd3;
		default: fence_st <= 2'd0;
	endcase
end

// ---------------------------------------------------------------- PICO-8 RAM

wire        cp_req;
wire [31:0] p8_q, p8_qr;
// Two copies with the same writes (the blitter's, or the CPU's stores):
// the CPU reads its own every cycle with E's address (cpu_raddr, its own
// add: the late E-stage address has no mux after it, and the copy's 64 RAM
// blocks serve no other reader); M decides from the registered address
// whether p8_qc is used. The blitter (while it owns the RAM, blt_own, a
// register) reads the other, else the vblank copy. While the blitter runs
// the CPU runs on: its loads and stores to PICO-8 RAM are replayed
// (dm_ready) from the cycle after its CTRL store until the blitter is done
// (blt_hold: own lags the start by two cycles), so software needs no
// fences. A load that read its copy in the cycle of a blitter write saw it
// (the RAM's write bypass) or is replayed (own is high in the next cycle).
// The blitter takes its data without the bypass (p8_qr): the CPU does not
// write while it owns the RAM, and it never reads a word it writes in the
// same cycle.
wire        blt_we;
wire [13:0] blt_waddr;
wire [31:0] blt_wdata;
wire        p8_we     = dm_wr && m_p8 && !blt_hold;
wire        x_frz, x_usex, x_pok, x_cdone, x_wfree, x_vok;
wire [31:0] x_q, x_vq;
wire        blt_hold0;

// p8.pset / p8.pget (p8_pix): while the CPU waits in M for it there are no
// CPU stores and the blitter is idle; it takes the read port for a cycle
// (the vblank copy waits) and the write port for one. It sees every write
// (the blitter's and the CPU's) for its copy of the draw state.
wire        px_rd, px_we;
wire [13:0] px_raddr, px_waddr;
wire  [3:0] px_be;
wire [31:0] px_wdata;
reg         pix_off;
p8_pix pix (
	.clk(clk), .reset(cpu_reset),
	.start(dm_pix), .get(dm_hnum), .x(dm_addr), .y(dm_hkey), .hold(blt_hold), .off(pix_off),
	.sn_we(blt_we || p8_we), .sn_wa(blt_we ? blt_waddr : dm_addr[15:2]), .sn_be(blt_we ? 4'hf : dm_be),
	.sn_wd(blt_we ? blt_wdata : dm_wdata),
	.rd(px_rd), .raddr(px_raddr), .rdata(px_xt ? x_q : p8_q), .xt(px_xt), .xok(x_pok),
	.we(px_we), .waddr(px_waddr), .wbe(px_be), .wdata(px_wdata),
	.done(px_done), .result(px_result)
);

wire        cpu_turn = !blt_own && !px_rd && e_ld;
wire [13:0] p8_ra = blt_own ? blt_raddr : px_rd ? px_raddr : e_ld ? cpu_raddr : cp_addr;
always @(posedge clk) p8_cpu_rd <= cpu_turn;
wire  [3:0] p8_be = blt_we ? 4'hf : px_we ? px_be : p8_we ? dm_be : 4'h0;
wire [13:0] p8_wa = blt_we ? blt_waddr : px_we ? px_waddr : dm_addr[15:2];
wire [31:0] p8_wd = blt_we ? blt_wdata : px_we ? px_wdata : dm_wdata;
`ifdef P8_24K
p8_ram28 p8ram (.clk(clk), .raddr(p8_ra), .rdata(p8_q), .rdata_raw(p8_qr), .be(p8_be), .waddr(p8_wa), .wdata(p8_wd));
`else
p8_ram32 #(.AW(`P8AW), .BYPASS(1)) p8ram (.clk(clk), .raddr(p8_ra[`P8AW-1:0]), .rdata(p8_q), .rdata_raw(p8_qr),
	.be(p8_be), .waddr(p8_wa[`P8AW-1:0]), .wdata(p8_wd));
`endif
assign p8_qc = p8_q;
assign      px_xt = px_raddr[13] || px_raddr[13:10] == 4'b0100;
wire        cp_xt = cp_addr[13] || cp_addr[13:10] == 4'b0100;
wire        cp_gnt = cp_req && !blt_own && !px_rd && !e_ld && (!cp_xt || x_vok);
reg         cp_x; reg [31:0] cp_xq;
always @(posedge clk) begin cp_x <= cp_xt; cp_xq <= x_vq; end
wire x_quiet; initial quiet = 1'b0; always @(posedge clk) quiet <= cpu_reset && x_quiet;
p8_ext xram (.clk(clk), .reset(cpu_reset), .quiet(x_quiet),
	.b_own(blt_own), .b_ra(blt_raddr), .b_we(blt_we), .b_wa(blt_waddr), .b_wd(blt_wdata), .ram_q(p8_qr), .frz(x_frz), .b_usex(x_usex), .xq(x_q),
	.p_rd(px_rd), .p_ra(px_raddr), .p_ok(x_pok), .p_we(px_we), .p_wa(px_waddr), .p_be(px_be), .p_wd(px_wdata),
	.c_rd(dm_rd && m_ext && !blt_hold), .c_wr(dm_wr && m_ext && !blt_hold), .c_a(dm_addr[15:2]), .c_be(dm_be), .c_wd(dm_wdata), .c_done(x_cdone), .c_q(x_cq), .wfree(x_wfree),
	.v_req(cp_req && cp_xt), .v_a(cp_addr), .v_take(cp_gnt), .v_ok(x_vok), .v_q(x_vq),
	.m_req(xm_req), .m_gnt(ss_gnt), .m_rd(xm_rd), .m_we(xm_we), .m_addr(xm_addr), .m_wd(xm_wd), .m_be(xm_be), .m_busy(mem_busy), .m_q(mem_rdata), .m_v(mem_rvalid));

// ---------------------------------------------------------------- MMIO

reg  [63:0] cycles;
wire [31:0] vcount;

// CLOCK (0x080): seconds since 1970-01-01 in MiSTer's local time. Main
// sends hps_io's TIMESTAMP once, when it loads the core (user_io_send_rtc
// in user_io_init); the core counts on from it, at CLK_HZ. 0 until then.
// No reset: the CPU's resets (downloads, the OSD's Reset) keep the time.
// CLOCK_SUB (0x084): clock cycles into the second.
reg  [31:0] clk_sec = 32'd0;
reg  [26:0] clk_sub = 27'd0;
reg         clk_tog = 1'b0;
always @(posedge clk) begin
	if (timestamp[32] != clk_tog) begin
		clk_tog <= timestamp[32];
		clk_sec <= timestamp[31:0];
		clk_sub <= 27'd0;
	end else if (clk_sub == CLK_HZ - 1) begin
		clk_sub <= 27'd0;
		if (clk_sec != 32'd0) clk_sec <= clk_sec + 32'd1;
	end else begin
		clk_sub <= clk_sub + 27'd1;
	end
end

wire [11:0] au_level;
wire  [9:0] mreg    = dm_addr[11:2];
// a store to the blitter's registers (0x100-0x1ff) while it runs waits: it
// is replayed (and has no effect) until the blitter is done, so software
// need not poll BLT_CTRL first (registers only: blt_hold, the M address)
wire        blt_wst = dm_wr && m_mmio && ((mreg[9:6] == 4'd1 && blt_hold) || (mreg[9:3] == 7'd3 && ss_busy));   // (and the state port)
wire        mmio_wr = dm_wr && m_mmio && !blt_wst;
assign ld_bios_wr = mmio_wr && mreg == 10'h018;
assign started = mmio_wr && mreg == 10'h00c && dm_wdata[15];

always @(posedge clk) begin
	cycles   <= cpu_reset ? 64'd0 : cycles + 64'd1;
	con_wr   <= mmio_wr && mreg == 10'h000;
	exit_wr  <= mmio_wr && mreg == 10'h001;
	frame_wr <= mmio_wr && mreg == 10'h003;
	con_data <= dm_wdata[7:0];
	if (mmio_wr && mreg == 10'h001) exit_code <= dm_wdata;
end

wire [31:0] blt_id;
wire        blt_busy;
assign      blt_hold = blt_hold0 || x_frz;

p8_blit blit (
	.clk(clk), .reset(cpu_reset),
	.mmio_wr_in(mmio_wr), .mreg_in(mreg), .wdata_in(dm_wdata), .id(blt_id), .status(blt_busy), .hold(blt_hold0), .frz(x_frz && !cpu_reset),
	.sn_we(blt_we || p8_we), .sn_wa(blt_we ? blt_waddr : dm_addr[15:2]), .sn_be(blt_we ? 4'hf : dm_be),
	.sn_wd(blt_we ? blt_wdata : dm_wdata),
	.own(blt_own), .raddr(blt_raddr), .rdata(x_usex ? x_q : p8_qr),
	.we(blt_we), .waddr(blt_waddr), .wdat(blt_wdata)
);

// Mouse: packet deltas accumulated into wrapping counters, which the
// firmware samples once per frame (MOUSE).
reg [11:0] mouse_x = 12'd0, mouse_y = 12'd0;
reg  [4:0] mouse_w = 5'd0;
reg        mouse_tog = 1'b0;
always @(posedge clk) begin
	mouse_tog <= ps2_mouse[24];
	if (mouse_tog != ps2_mouse[24]) begin
		mouse_x <= mouse_x + {{4{ps2_mouse[4]}}, ps2_mouse[15:8]};
		mouse_y <= mouse_y + {{4{ps2_mouse[5]}}, ps2_mouse[23:16]};
		mouse_w <= mouse_w + mouse_wheel[4:0];
	end
end

// Keyboard: a FIFO of hps_io key events {pressed, extended, code}. KEY
// reads the oldest ({valid, 21'd0, event}); writing KEY drops it.
reg [9:0] kq [0:15];
reg  [4:0] kq_wp = 5'd0, kq_rp = 5'd0;
reg        key_tog = 1'b0;
wire       kq_empty = kq_wp == kq_rp;
always @(posedge clk) begin
	key_tog <= ps2_key[10];
	if (key_tog != ps2_key[10] && kq_wp - kq_rp != 5'd16) begin
		kq[kq_wp[3:0]] <= ps2_key[9:0];
		kq_wp <= kq_wp + 5'd1;
	end
	if (mmio_wr && mreg == 10'h00e && !kq_empty) kq_rp <= kq_rp + 5'd1;
	if (cpu_reset) kq_rp <= kq_wp;
end

// Save file: SAVE_CTRL, SAVE_LBA, SAVE_ADDR and SAVE_DATA (p8_save.sv)
wire        sv_busy, ss_save, ss_load, ss_off; wire [63:0] ssd;
wire [31:0] sv_size, sv_rx;
p8_save save (.clk(clk), .mrst(mrst), .ld_we(sv_we), .ld_a(sv_a), .ld_ss(sv_ss),
	.ssa_wr(mmio_wr && mreg == 10'h01a), .sslo_wr(mmio_wr && mreg == 10'h01b), .sshi_wr(mmio_wr && mreg == 10'h01c), .ssrd_wr(mmio_wr && mreg == 10'h01d),
	.ss_busy(ss_busy), .ssd(ssd), .ss_sv(ss_save), .ss_ld(ss_load), .ss_off(ss_off), .ss_fetch(ss_fetch), .ss_fetched(ss_fetched), .snap_blk(snap_blk), .ld_d(sv_d),
	.ctrl_wr(mmio_wr && mreg == 10'h010), .lba_wr(mmio_wr && mreg == 10'h011), .addr_wr(mmio_wr && mreg == 10'h013),
	.data_wr(mmio_wr && mreg == 10'h014), .wdata(dm_wdata), .busy(sv_busy), .size(sv_size), .rx(sv_rx),
	.snap_t(snap_t), .snap_seq(snap_seq), .snap_ready(snap_ready), .snap_ready_seq(snap_ready_seq), .dirty(save_dirty),
	.qclk(qclk), .qaddr(qaddr), .qdata(qdata));
reg        menu_req = 1'b0;
reg  [1:0] ss_ask = 2'd0;
always @(posedge clk) begin
	if (reset) pix_off <= 1'b0;
	else if (mmio_wr && mreg == 10'h01e) pix_off <= dm_wdata[0];
	// the pause menu asked for from the OSD, until the firmware takes it
	if (menu)                                     menu_req <= 1'b1;
	else if (reset || (mmio_wr && mreg == 10'h007)) menu_req <= 1'b0;
	// a save state to save / load, until the firmware takes it
	if (reset || ss_off || (mmio_wr && mreg == 10'h007)) ss_ask <= 2'd0;
	else if (ss_save)                             ss_ask <= 2'b10;
	else if (ss_load)                             ss_ask <= 2'b01;
end

reg [31:0] mmio_q;
always @* begin
	case (mreg)
		10'h004: mmio_q = cycles[31:0];
		10'h005: mmio_q = cycles[63:32];
		10'h006: mmio_q = cart_size;
		10'h007: mmio_q = {pause, menu_req, mouse_speed, 8'd0, ss_ask, ss_slot, buttons};
		10'h008: mmio_q = frames;
		10'h00a: mmio_q = vcount;
		10'h00b: mmio_q = {20'd0, au_level};
		10'h00d: mmio_q = {mouse_w, ps2_mouse[2:0], mouse_y, mouse_x};
		10'h00e: mmio_q = {!kq_empty, 21'd0, kq[kq_rp[3:0]]};
		10'h010: mmio_q = {1'b1, 30'd0, sv_busy};   // there is always a save file
		10'h012: mmio_q = sv_size;
		10'h014: mmio_q = sv_rx;
		10'h018: mmio_q = {cart_seq, 7'd0, ld_bios, 2'd0, cart_slot};
		10'h019: mmio_q = buf_size;
		10'h01b: mmio_q = ssd[31:0];
		10'h01c: mmio_q = ssd[63:32];
		10'h020: mmio_q = clk_sec;
		10'h021: mmio_q = {5'd0, clk_sub};
		10'h040: mmio_q = blt_id;
		10'h041: mmio_q = {31'd0, blt_busy};
		10'h080: mmio_q = 32'd0;            // audio unit: "APU", version 3 (wave tables, 128-sample RUN / PUSH)
		10'h081: mmio_q = {30'd0, apu_status};
		10'h087: mmio_q = {16'd0, apu_acc};
		default: mmio_q = 32'd0;
	endcase
end

// dm_done: hfind / zline / fence.i, an OR of registered pulses that each
// come only for their own operation (it stalls the whole pipeline, so no
// mux by the operation). A p8.zline outside DDR does nothing and takes a
// cycle. dm_ready: loads and stores (late: D$ hit).
reg zl_skip;
always @(posedge clk) zl_skip <= !cpu_reset && dm_zline && !m_ddr && !zl_skip;
always @* dm_done = tu_done || dc_zl_done || zl_skip || fence_st == 2'd3 || px_done;

// MMIO loads: the register decode (mreg, a 10-bit compare) and its 32-bit
// mux are kept off the load path into the CPU's W value. The first time a
// load is in M its value is registered and it is replayed; it is the next
// MMIO load to reach M (in order: the replay restarts at it), which takes
// the registered value. Its value is from a few cycles before it completes
// (the blitter's busy bit, counters: harmless). A load of SS_LO / SS_HI is
// replayed until the save state port is free.
reg        mmio_pend;
wire       mmio_wait = ss_busy && (mreg == 10'h01b || mreg == 10'h01c);
always @(posedge clk) begin
	if (cpu_reset) mmio_pend <= 1'b0;
	else if (dm_rd && m_mmio) begin
		if (!mmio_pend) mmio_q_r <= mmio_q;
		mmio_pend <= !mmio_pend && !mmio_wait;
	end
end

// Load data: the word from each D$ way and the D$ hit way, which is late;
// outside DDR the PICO-8 RAM's word or the MMIO value (dm_pdata,
// dm_mdata, with dm_p8 / dm_mmio). The CPU aligns each and selects last,
// so the D$ data has no source select in front of it. (p8.hfind's result
// goes to the CPU on its own: dm_hres.)
assign dm_rdata0 = dc_rdata0;
assign dm_rdata1 = dc_rdata1;
assign dm_rsel1  = dc_rhit1;
always @* begin
	if (m_ddr)
		dm_ready = dc_ready;
	else if (m_p8)
		// replayed while the blitter runs (from its start)
		dm_ready = !blt_hold && (m_ext ? (dm_wr ? x_wfree : x_cdone) : (dm_wr || p8_cpu_rd));
	else
		// MMIO: a load is replayed once and takes the registered value; a
		// store to the blitter while it runs is replayed
		dm_ready = (!dm_rd || mmio_pend) && !blt_wst;
end


// ---------------------------------------------------------------- video, audio

p8_video #(.CLK_HZ(CLK_HZ)) video (
	.clk(clk), .reset(reset),
	.cp_addr(cp_addr), .cp_req(cp_req), .cp_gnt(cp_gnt), .cp_rdata(cp_x ? cp_xq : p8_q),
	.present(mmio_wr && mreg == 10'h003), .show_fps(show_fps), .scale(scale), .vcount(vcount),
	.spin_wr(mmio_wr && mreg == 10'h00c), .spin_data(dm_wdata[15:0]),
	.ce_pix(ce_pix), .r(r), .g(g), .b(b), .hs(hs), .vs(vs), .hblank(hblank), .vblank(vblank)
);

// the audio unit pushes its samples into the FIFO when the CPU does not
// write it in the same cycle
wire        au_cpu_wr = mmio_wr && mreg == 10'h00b;
wire  [1:0] apu_status;
wire [15:0] apu_acc, apu_data;
wire        apu_push;

assign apu_status = 2'b00; assign apu_acc = 16'd0; assign apu_data = 16'd0; assign apu_push = 1'b0;   // no audio unit: the BIOS mixes in software

p8_audio #(.CLK_HZ(CLK_HZ)) snd (
	.clk(clk), .reset(cpu_reset),
	.wr(au_cpu_wr || apu_push), .wdata(au_cpu_wr ? dm_wdata[15:0] : apu_data),
	.level(au_level), .out(audio)
);

endmodule
