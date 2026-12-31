// The game's save file (PICO-8 cartdata): one block of 512 bytes, "P8D1", the length and text of the cartdata id, and the
// game's 64 values from byte 0x100 (P8_MiSTer's saves/P8/<cart>.sav has the same format; the BIOS reads and writes it).
// It stays in this block RAM while the game runs: words 0-255 are the file, 256-511 the block the BIOS is putting together.
//  - before a start the pager copies it from the info block the MCU wrote (ld_*); without "P8D1" there is no save yet
//  - the BIOS's SAVE_* registers (docs/hardware.md of P8_MiSTer): block 0 only, which is all a game with one id uses
//  - the MCU reads it through the shell's snapshot port (block 64) at any time. `dirty`: written since the last request
// Save states: the BIOS writes and reads the whole state itself, through the SS_* registers. P8_MiSTer has memory for it; here
// it passes through words 512-1023 in blocks of 1 KiB, and the BIOS waits while the MCU moves a block to or from the SD card.
//  - the MCU starts it with a request for block 65 (save) or 66 (load); 67 ends it: from then on, and before the first
//    request, what the BIOS writes is dropped and what it reads is zero (an empty slot), so it never waits for nothing
//  - a block for the MCU, or one the BIOS wants: ready, with the number {wanted, 1, block}. A wanted block goes into the info
//    block (0xFC00). The MCU answers with a short read at 0x600 + the block's low 9 bits, never touched by reading a block
//  - a state is written from beat 4 of block 0 on, its first four beats last: they come as block 0 once more, the rest of
//    that block is then not valid
module p8_save (
	input clk, input mrst,
	input ld_we, input [8:0] ld_a, input ld_ss, input [15:0] ld_d,
	// save states: the BIOS's port (SS_* registers), one 1 KiB block at a time through the upper half of the RAM
	input ssa_wr, input sslo_wr, input sshi_wr, input ssrd_wr, output ss_busy, output reg [63:0] ssd, output reg ss_sv, output reg ss_ld, output reg ss_off = 1'b1,
	output ss_fetch, input ss_fetched, input [1:0] snap_blk,
	input ctrl_wr, input lba_wr, input addr_wr, input data_wr, input [31:0] wdata,
	output busy, output reg [31:0] size, output [31:0] rx,
	input snap_t, input [15:0] snap_seq, output reg snap_ready, output reg [15:0] snap_ready_seq, output reg dirty,
	input qclk, input [10:0] qaddr, output [7:0] qdata
);
reg [6:0] ptr = 7'd0; reg first = 1'b1, magic = 1'b0;
reg [1:0] fc = 2'd0, wc = 2'd0; reg [6:0] wp; reg [31:0] wq; reg [15:0] lo, hi;
reg copy = 1'b0; reg [8:0] cc = 9'd0;
(* ASYNC_REG="TRUE" *) reg [1:0] ss = 2'd0; reg snd = 1'b0, ask = 1'b0; reg [2:0] sc = 3'd0;
wire [15:0] q;
// ---- save states. SW: a beat into the block; SO: the block waits for the MCU; SN: the MCU puts the block into the info block;
// SL: the pager brings it; SF: a beat from the block
localparam SI = 3'd0, SW = 3'd1, SO = 3'd2, SN = 3'd3, SL = 3'd4, SF = 3'd5;
reg [2:0] sst = SI, hc = 3'd0; reg [20:0] sa = 21'd0; reg [13:0] bt = 14'd0; reg sbv = 1'b0, sbd = 1'b0; reg f_d = 1'b0;
(* ASYNC_REG="TRUE" *) reg [2:0] ak = 3'd0; reg qtog = 1'b0, qhit = 1'b0;
wire qok = qaddr[10:9] == 2'b11 && qaddr[8:0] == bt[8:0];   // bt stands still while the MCU has something to answer
always @(posedge qclk) begin qhit <= qok; if (qok && !qhit) qtog <= !qtog; end
wire ssm = sst == SO || sst == SN;
wire ack = ak[2] != ak[1];
wire other = ld_we || wc != 2'd0 || copy || fc != 2'd0;
wire ssx = !other && (sst == SW || (sst == SF && !hc[2]));
assign ss_busy = sst != SI; assign ss_fetch = sst == SL;
wire [15:0] ss_id = {sst == SN, 1'b1, bt};
always @(posedge clk) begin
	ak <= {ak[1:0], qtog}; ss_sv <= 1'b0; ss_ld <= 1'b0; f_d <= ssx && sst == SF;
	if (sslo_wr) ssd[31:0] <= wdata;
	if (sshi_wr) ssd[63:32] <= wdata;
	if (f_d) ssd <= {q, ssd[63:16]};
	case (sst)
	SI: begin hc <= 3'd0;
		if (ssa_wr) begin sa <= wdata[20:0]; if (sbd && wdata[20:7] != bt) sst <= SO; end
		if (sshi_wr) begin sst <= SW; bt <= sa[20:7]; sbd <= 1'b1; sbv <= 1'b1; end
		if (ssrd_wr) begin sst <= sbv && bt == sa[20:7] ? SF : SN; bt <= sa[20:7]; end end
	SW: if (ssx) begin ssd <= {ssd[15:0], ssd[63:16]}; hc <= hc + 3'd1; if (hc[1:0] == 2'd3) begin sa <= sa + 21'd1; sst <= (&sa[6:0]) || sa == 21'd0 ? SO : SI; end end
	SO: if (ack || ss_off) begin sbd <= 1'b0; sst <= SI; end
	SN: if (ss_off) begin ssd <= 64'd0; sa <= sa + 21'd1; sst <= SI; end else if (ack) sst <= SL;
	SL: if (ss_fetched) begin sbv <= 1'b1; sst <= SF; end
	default: if (!hc[2]) begin if (ssx) hc <= hc + 3'd1; end else if (!f_d) begin sa <= sa + 21'd1; sst <= SI; end
	endcase
	if (ss[1] != snd) begin
		if (snap_blk == 2'd3) ss_off <= 1'b1;
		else if (snap_blk != 2'd0 && ss_off) begin ss_off <= 1'b0; ss_sv <= snap_blk[0]; ss_ld <= snap_blk[1]; end   // a repeated request is none
		if (snap_blk != 2'd0) begin sbv <= 1'b0; sbd <= 1'b0; end end
	if (mrst || (ld_we && !ld_ss)) begin sst <= SI; sbd <= 1'b0; sbv <= 1'b0; ss_off <= 1'b1; end
`ifdef VERILATOR
	if ((ssa_wr || sslo_wr || sshi_wr || ssrd_wr) && sst != SI) begin $display("p8_save: state port used while busy (%b%b%b%b in %0d)", ssa_wr, sslo_wr, sshi_wr, ssrd_wr, sst); $finish; end
`endif
end
// port A: a word from the MCU's block, half of a word from the BIOS, the finished block into the file, or a word for the BIOS
wire we = ld_we || wc != 2'd0 || (copy && cc[0]) || (ssx && sst == SW);
wire [9:0] a = ld_we ? {ld_ss, ld_a} : wc != 2'd0 ? {2'b01, wp, wc == 2'd1} : copy ? {1'b0, !cc[0], cc[8:1]} : ssx ? {1'b1, sa[6:0], hc[1:0]} : {2'b00, ptr, fc != 2'd3};
wire [15:0] d = ld_we ? ld_d : wc == 2'd2 ? wq[15:0] : wc == 2'd1 ? wq[31:16] : copy ? q : ssd[15:0];
assign busy = copy;
assign rx = first ? {fc == 2'd1 ? q : hi, lo} : 32'd0;
always @(posedge clk) begin
	if (ld_we && !ld_ss && ld_a == 9'd0) magic <= ld_d == 16'h3850;
	if (ld_we && !ld_ss && ld_a == 9'd1) begin size <= magic && ld_d == 16'h3144 ? 32'd512 : 32'd0; first <= 1'b1; end
	if (lba_wr) first <= wdata == 32'd0;
	// SAVE_ADDR, then the word is there three cycles later
	if (addr_wr) ptr <= wdata[6:0]; else if (data_wr) ptr <= ptr + 7'd1;
	fc <= addr_wr ? 2'd3 : fc != 2'd0 ? fc - 2'd1 : 2'd0;
	if (fc == 2'd2) lo <= q;
	if (fc == 2'd1) hi <= q;
	if (data_wr) begin wq <= wdata; wp <= ptr; wc <= 2'd2; end else if (wc != 2'd0) wc <= wc - 2'd1;
	// SAVE_CTRL 2: the block becomes the file (read and write in turn, 512 cycles)
	if (ctrl_wr && wdata[1] && first && !copy) begin copy <= 1'b1; cc <= 9'd0; end
	else if (copy && wc == 2'd0) begin cc <= cc + 9'd1; if (&cc) copy <= 1'b0; end
	// the MCU asks for the file: never in the middle of a copy; what is written from here on counts as new
	ss <= {ss[0], snap_t}; snd <= ss[1];
	if (ss[1] != snd) begin ask <= snap_blk == 2'd0; snap_ready <= 1'b0; sc <= 3'd0; end
	else if (ask && !copy) begin
		sc <= sc + 3'd1;
		if (sc == 3'd0) dirty <= 1'b0;
		if (&sc) begin ask <= 1'b0; snap_ready <= 1'b1; end
		snap_ready_seq <= snap_seq;
	end else if (ssm) begin snap_ready <= !ack; snap_ready_seq <= ss_id; end
	if (copy && (&cc)) begin dirty <= 1'b1; size <= 32'd512; end
	if (ld_we && !ld_ss) begin dirty <= 1'b0; copy <= 1'b0; wc <= 2'd0; end
	if (mrst) begin dirty <= 1'b0; ask <= 1'b0; snap_ready <= 1'b0; copy <= 1'b0; wc <= 2'd0; fc <= 2'd0; end
`ifdef VERILATOR
	if (data_wr && (wc == 2'd2 || copy)) begin $display("p8_save: a word came too early"); $finish; end
	if (addr_wr && (wc != 2'd0 || copy)) begin $display("p8_save: an address came too early"); $finish; end
`endif
end
`ifdef VERILATOR
reg [15:0] m [0:1023]; reg [15:0] qa, qb; reg qh; integer i; initial for (i = 0; i < 1024; i = i + 1) m[i] = 16'hdead;
always @(posedge clk) if (we) m[a] <= d; else qa <= m[a];
always @(posedge qclk) begin qb <= m[{ssm, qaddr[9:1]}]; qh <= qaddr[0]; end
assign q = qa; assign qdata = qh ? qb[15:8] : qb[7:0];
`else
wire [15:0] ob; assign qdata = ob[7:0];
DPB #(.READ_MODE0(1'b0), .READ_MODE1(1'b0), .WRITE_MODE0(2'b00), .WRITE_MODE1(2'b00), .BIT_WIDTH_0(16), .BIT_WIDTH_1(8),
	.BLK_SEL_0(3'b000), .BLK_SEL_1(3'b000), .RESET_MODE("SYNC")) ram (
	.DOA(q), .CLKA(clk), .CEA(1'b1), .OCEA(1'b1), .RESETA(1'b0), .WREA(we), .ADA({a, 4'b0011}), .DIA(d), .BLKSELA(3'b000),
	.DOB(ob), .CLKB(qclk), .CEB(1'b1), .OCEB(1'b1), .RESETB(1'b0), .WREB(1'b0), .ADB({ssm, qaddr[9:0], 3'b000}), .DIB(16'd0), .BLKSELB(3'b000));
`endif
endmodule
