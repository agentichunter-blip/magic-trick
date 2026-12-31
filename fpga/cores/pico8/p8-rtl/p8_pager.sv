// The core's 32 MiB on the board's 8 MiB PSRAM: a page table of 16 KiB pages in one block RAM.
// Pages are handed out on the first write that is not zero; a page nobody wrote reads as zeros. Pages 0-7 belong to the
// shell. All handed-out memory is zeroed first (at `init`, and the cart file's pages when `drop` gives them back).
module p8_pager (input clk, input mrst, input reset, input drop, output ready, output reg full, output idle, output reg [22:0] file_size, output reg bad,
	input [21:0] a, input [7:0] bc, input rd, input we, input [63:0] din, input [7:0] be, output busy, output reg [63:0] dout, output reg dv,
	output reg x_request, output reg x_read, output reg [22:0] x_address, output [15:0] x_wdata, output reg [10:0] x_length,
	input x_write_next, input x_done, input x_valid, input [15:0] x_rdata,
	output reg sv_we, output reg [8:0] sv_a, output reg [15:0] sv_d, input ss_fetch, output reg ss_fetched);   // the save file, on its way to p8_save.sv
localparam INFO = 4'd13, INFOW = 4'd14, INFOK = 4'd15, CLR = 4'd0, IDLE = 4'd1, LOOK = 4'd2, RD = 4'd3, WR = 4'd4, RZ = 4'd5, WZ = 4'd6, ZERO = 4'd7, ZWR = 4'd8, UNMAP = 4'd9, GO = 4'd10, LOOK2 = 4'd11, WZ2 = 4'd12;
reg [3:0] st = INFO; reg xb = 1'b0, rq = 1'b1;
// page table
reg [8:0] pt [0:2047] /* synthesis syn_ramstyle = "block_ram" */; reg [8:0] q; reg [10:0] ra; reg ptw; reg [10:0] pta; reg [8:0] ptd;
always @(posedge clk) begin if (ptw) pt[pta] <= ptd; q <= pt[ra]; end
reg [11:0] cnt; reg [8:0] next, last, z, zend, fbase; reg [8:0] fend; reg spare, dropping, filed; reg [9:0] zo;
reg ssf = 1'b0;   // the info block again, a block of a save state
reg accept; assign busy = !accept;
reg [21:0] ca; reg [3:0] left; reg [1:0] h; reg [63:0] w, nx; reg have; reg isrd; reg [8:0] pg; reg dropq;
assign x_wdata = (st == ZWR) ? 16'd0 : w[15:0]; assign idle = !x_request && !xb && (st == IDLE || rq); assign ready = (ssf || (st != INFO && st != INFOW && st != INFOK)) && st != CLR && st != ZERO && st != ZWR && !dropq;
wire dz = !(|{din[63:56] & {8{be[7]}}, din[55:48] & {8{be[6]}}, din[47:40] & {8{be[5]}}, din[39:32] & {8{be[4]}}, din[31:24] & {8{be[3]}}, din[23:16] & {8{be[2]}}, din[15:8] & {8{be[1]}}, din[7:0] & {8{be[0]}}});
reg din_z; reg [63:0] din_m;
// xb: the controller has a request of ours. It is finished also in reset; `idle` says when (the shell waits for that before
// the MCU writes the next game).
always @(posedge clk) begin rq <= reset; if (mrst) xb <= 1'b0; else if (x_request) xb <= 1'b1; else if (x_done) xb <= 1'b0; end
always @* ra = (st == UNMAP) ? cnt[10:0] : a[21:11];
integer i;
always @(posedge clk) begin
	sv_we <= st == INFOW && x_valid && (ssf || !cnt[8]) && !reset; sv_a <= cnt[8:0]; ss_fetched <= 1'b0; sv_d <= x_rdata;
	x_request <= 1'b0; accept <= 1'b0; dv <= 1'b0; ptw <= 1'b0; if (drop) dropq <= 1'b1;
	for (i = 0; i < 8; i = i + 1) din_m[i*8 +: 8] <= din[i*8 +: 8] & {8{be[i]}};
	if (reset) begin ssf <= 1'b0; st <= INFO; bad <= 1'b0; file_size <= 23'd0; cnt <= 12'd0; full <= 1'b0; dropq <= 1'b0; spare <= 1'b0; filed <= 1'b0; dropping <= 1'b0; last <= 9'd511; have <= 1'b0; end
	else case (st)
	// 1 KiB at 0xfc00 (between the shell's two pictures): the save file (512 bytes, or zeros), and at 0xfff0 "P8M1", the cart file's
	// size. The BIOS lies in pages 8-113, the file after it.
	INFO: if (!xb && !x_request) begin x_request <= 1'b1; x_read <= 1'b1; x_address <= 23'h00fc00; x_length <= 11'd1024; cnt <= 12'd0; st <= INFOW; end
	INFOW: begin if (x_valid) begin cnt <= cnt + 12'd1; if (cnt[8:2] == 7'd126) dout <= {x_rdata, dout[63:16]}; end
		if (x_done) st <= INFOK; end       // (done comes with the last word)
	INFOK: if (ssf) begin ssf <= 1'b0; ss_fetched <= 1'b1; st <= IDLE; end else begin file_size <= dout[54:32]; bad <= dout[31:0] != 32'h314d3850 || dout[63:55] != 9'd0; fend <= 9'd113 + dout[54:46] + {8'd0, |dout[45:32]}; cnt <= 12'd0; st <= CLR; end
	CLR: begin ptw <= 1'b1; pta <= cnt[10:0]; cnt <= cnt + 12'd1;
		ptd <= cnt[10:0] < 11'd106 ? cnt[8:0] + 9'd8 : cnt[10] && {1'b0, cnt[9:0]} + 11'd114 <= {2'b00, fend} ? cnt[8:0] + 9'd114 : 9'd0;
		if (bad) cnt <= 12'd0;
		if (&cnt[10:0]) begin st <= ZERO; z <= fend + 9'd1; next <= fend + 9'd1; fbase <= 9'd114; filed <= 1'b1; zend <= 9'd511; zo <= 10'd0; end end
	// write zeros over pages z..zend, 128 bytes at a time
	ZERO: begin x_request <= 1'b1; x_read <= 1'b0; x_address <= {z, zo[6:0], 7'd0}; x_length <= 11'd128; st <= ZWR; end
	ZWR: if (x_done) begin zo[6:0] <= zo[6:0] + 7'd1; st <= ZERO; if (&zo[6:0]) begin z <= z + 9'd1; if (z == zend) st <= IDLE; end end
	IDLE: if (dropq) begin dropq <= 1'b0; if (filed) begin st <= UNMAP; cnt <= 12'd1024; end end
		else if ((rd || we) && !accept) st <= LOOK;
		else if (ss_fetch && !ss_fetched) begin ssf <= 1'b1; st <= INFO; end      // the table's answer is there in LOOK
	LOOK: begin ca <= a; left <= bc[3:0]; isrd <= rd; h <= 2'd0; din_z <= dz; pg <= q; w <= din_m; st <= LOOK2; end
	LOOK2: if (isrd) begin accept <= 1'b1; st <= pg == 9'd0 ? RZ : GO; end
		else if (pg != 9'd0) begin accept <= 1'b1; st <= GO; end
		else if (din_z) begin accept <= 1'b1; left <= left - 4'd1; ca <= ca + 22'd1; st <= left == 4'd1 ? IDLE : WZ; end
		else if (full) begin accept <= 1'b1; left <= left - 4'd1; st <= left == 4'd1 ? IDLE : WZ; end
		else begin                                     // hand out a page
			pg <= next; ptw <= 1'b1; pta <= ca[21:11]; ptd <= next; accept <= 1'b1; st <= GO;
			if (next == last) begin if (spare) begin next <= fbase; last <= fend; spare <= 1'b0; end else full <= 1'b1; end else next <= next + 9'd1;
		end
	WZ: if (!accept && we) st <= WZ2;                // (din_m follows din a cycle later)
	WZ2: begin din_z <= dz; w <= din_m; st <= LOOK2; end
	GO: begin x_request <= 1'b1; x_read <= isrd; x_address <= {pg, ca[10:0], 3'b000}; x_length <= {4'd0, left, 3'b000}; if (!isrd) left <= left - 4'd1; have <= 1'b0; st <= isrd ? RD : WR; end
	RD: begin if (x_valid) begin dout <= {x_rdata, dout[63:16]}; h <= h + 2'd1; dv <= &h; end if (x_done) st <= IDLE; end
	RZ: begin dout <= 64'd0; dv <= 1'b1; left <= left - 4'd1; if (left == 4'd1) st <= IDLE; end
	WR: begin
		if (!have && !accept && we && left != 4'd0) begin nx <= din; have <= 1'b1; accept <= 1'b1; left <= left - 4'd1; end
		if (x_write_next) begin h <= h + 2'd1; if (&h) begin w <= nx; have <= 1'b0; end else w <= {16'd0, w[63:16]}; end
		if (x_done) st <= IDLE;
	end
	UNMAP: begin ptw <= 1'b1; pta <= cnt[10:0]; ptd <= 9'd0; cnt <= cnt + 12'd1;
		if (cnt == 12'd1407) begin st <= ZERO; z <= fbase; zend <= fend; zo <= 10'd0; filed <= 1'b0; if (full) begin full <= 1'b0; next <= fbase; last <= fend; end else spare <= 1'b1; end end
	default: st <= IDLE;
	endcase
end
endmodule
