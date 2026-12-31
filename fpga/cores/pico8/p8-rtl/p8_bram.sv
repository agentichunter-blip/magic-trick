// Block RAMs of the P8 core for the GW5A-25 (its LUT RAM is not usable: small RAMs are flip-flops).
module p8_bram #(parameter AW = 10, parameter DW = 8, parameter BYPASS = 1, parameter MLAB = 0, parameter INIT = "") (
	input clk, input re, input [AW-1:0] raddr, output [DW-1:0] rdata, output [DW-1:0] rdata_raw,
	input we, input [AW-1:0] waddr, input [DW-1:0] wdata
);
reg [DW-1:0] q;
generate if (MLAB || AW <= 5 || (DW == 1 && AW <= 7)) begin : g
	reg [DW-1:0] mem [0:(1<<AW)-1] /* synthesis syn_ramstyle = "registers" */;
	always @(posedge clk) if (we) mem[waddr] <= wdata;
	always @(posedge clk) if (re) q <= mem[raddr];
end else begin : g
	reg [DW-1:0] mem [0:(1<<AW)-1] /* synthesis syn_ramstyle = "block_ram" */;
	if (INIT != "") initial $readmemh(INIT, mem);
	always @(posedge clk) if (we) mem[waddr] <= wdata;
	always @(posedge clk) if (re) q <= mem[raddr];
end endgenerate
assign rdata_raw = q;
generate if (BYPASS) begin : b
	reg hit; reg [DW-1:0] d;
	always @(posedge clk) if (re) begin hit <= we && waddr == raddr; d <= wdata; end
	assign rdata = hit ? d : q;
end else begin : b
	assign rdata = q;
end endgenerate
endmodule

// 32-bit wide, byte enables, 1 read 1 write
module p8_ram32 #(parameter AW = 9, parameter BYPASS = 0) (
	input clk, input [AW-1:0] raddr, output [31:0] rdata, output [31:0] rdata_raw,
	input [3:0] be, input [AW-1:0] waddr, input [31:0] wdata
);
wire [31:0] q;
`ifdef VERILATOR
reg [31:0] mem [0:(1<<AW)-1]; reg [31:0] qr; assign q = qr;
integer i;
always @(posedge clk) begin for (i = 0; i < 4; i = i + 1) if (be[i]) mem[waddr][8*i +: 8] <= wdata[8*i +: 8]; qr <= mem[raddr]; end
`else
// 16 bits x 1024 per block, a pair of blocks per 4 KiB
localparam B = AW > 10 ? AW - 10 : 1, N = AW > 10 ? 1 << (AW - 10) : 1;
wire [31:0] qb [0:N-1];
reg [B-1:0] sel;
wire [B-1:0] rs, ws;
wire [9:0] ra = raddr, wa = waddr;
genvar g, h;
generate
	if (AW > 10) begin : hi assign rs = raddr[AW-1:10]; assign ws = waddr[AW-1:10]; end else begin : hi assign rs = 0; assign ws = 0; end
	for (g = 0; g < N; g = g + 1) begin : bk
		for (h = 0; h < 2; h = h + 1) begin : hw
			wire [15:0] nc;
			SDPB #(.READ_MODE(1'b0), .BIT_WIDTH_0(16), .BIT_WIDTH_1(16), .BLK_SEL_0(3'b000), .BLK_SEL_1(3'b000), .RESET_MODE("SYNC")) r (
				.DO({nc, qb[g][16*h +: 16]}), .DI({16'd0, wdata[16*h +: 16]}), .BLKSELA(3'b000), .BLKSELB(3'b000),
				.ADA({wa, 2'b00, be[2*h +: 2]}), .ADB({ra, 4'b0000}),
				.CLKA(clk), .CLKB(clk), .CEA(|be[2*h +: 2] && ws == g), .CEB(1'b1), .OCE(1'b1), .RESET(1'b0));
		end
	end
endgenerate
always @(posedge clk) sel <= rs;
assign q = qb[sel];
`endif
assign rdata_raw = q;
generate if (BYPASS) begin : b
	reg [3:0] h; reg [31:0] d;
	always @(posedge clk) begin h <= be & {4{waddr == raddr}}; d <= wdata; end
	assign rdata = {h[3] ? d[31:24] : q[31:24], h[2] ? d[23:16] : q[23:16], h[1] ? d[15:8] : q[15:8], h[0] ? d[7:0] : q[7:0]};
end else begin : b assign rdata = q; end endgenerate
endmodule

// writes two words at once, reads one
module p8_bram_mw #(parameter AW = 10, parameter DW = 8) (
	input clk, input re, input [AW:0] raddr, output [DW-1:0] rdata, input we, input [AW-1:0] waddr, input [2*DW-1:0] wdata
);
reg [DW-1:0] m0 [0:(1<<AW)-1] /* synthesis syn_ramstyle = "block_ram" */;
reg [DW-1:0] m1 [0:(1<<AW)-1] /* synthesis syn_ramstyle = "block_ram" */;
reg [DW-1:0] q0, q1; reg s;
always @(posedge clk) begin if (we) begin m0[waddr] <= wdata[DW-1:0]; m1[waddr] <= wdata[2*DW-1:DW]; end end
always @(posedge clk) if (re) begin q0 <= m0[raddr[AW:1]]; q1 <= m1[raddr[AW:1]]; s <= raddr[0]; end
assign rdata = s ? q1 : q0;
endmodule

module p8_lutram #(parameter AW = 5, parameter DW = 32) (
	input clk, input [AW-1:0] raddr, output [DW-1:0] rdata, input we, input [AW-1:0] waddr, input [DW-1:0] wdata
);
reg [DW-1:0] mem [0:(1<<AW)-1] /* synthesis syn_ramstyle = "registers" */;
always @(posedge clk) if (we) mem[waddr] <= wdata;
assign rdata = mem[raddr];
endmodule

// the delay lines, 4 x 768 samples in three blocks
module p8_line3k (input clk, input [11:0] raddr, output reg [15:0] rdata_raw, input we, input [11:0] waddr, input [15:0] wdata);
wire [11:0] ra = {raddr[11:10], 8'd0} + {raddr[11:10], 9'd0} + raddr[9:0];
wire [11:0] wa = {waddr[11:10], 8'd0} + {waddr[11:10], 9'd0} + waddr[9:0];
reg [15:0] m0 [0:1023] /* synthesis syn_ramstyle = "block_ram" */;
reg [15:0] m1 [0:1023] /* synthesis syn_ramstyle = "block_ram" */;
reg [15:0] m2 [0:1023] /* synthesis syn_ramstyle = "block_ram" */;
reg [15:0] q0, q1, q2; reg [1:0] s;
always @(posedge clk) begin
	if (we && wa[11:10] == 2'd0) m0[wa[9:0]] <= wdata;
	if (we && wa[11:10] == 2'd1) m1[wa[9:0]] <= wdata;
	if (we && wa[11:10] == 2'd2) m2[wa[9:0]] <= wdata;
end
always @(posedge clk) begin q0 <= m0[ra[9:0]]; q1 <= m1[ra[9:0]]; q2 <= m2[ra[9:0]]; s <= ra[11:10]; end
always @* rdata_raw = s[1] ? q2 : s[0] ? q1 : q0;
endmodule

// 28 KiB of the 64: 0x0000-0x3fff, 0x5000-0x7fff
module p8_ram28 #(parameter BYPASS = 1) (input clk, input [13:0] raddr, output [31:0] rdata, output [31:0] rdata_raw,
	input [3:0] be, input [13:0] waddr, input [31:0] wdata);
wire [31:0] qb [0:6];
reg [2:0] sel;
function automatic [2:0] pg(input [3:0] p); pg = p[3] || p == 4'd4 ? 3'd7 : p[2] ? p[2:0] - 3'd1 : p[2:0]; endfunction
wire [2:0] rs = pg(raddr[13:10]), ws = pg(waddr[13:10]);
genvar g;
generate for (g = 0; g < 7; g = g + 1) begin : bk
	p8_ram32 #(.AW(10)) r (.clk(clk), .raddr(raddr[9:0]), .rdata(qb[g]), .rdata_raw(), .be(be & {4{ws == g}}), .waddr(waddr[9:0]), .wdata(wdata));
end endgenerate
always @(posedge clk) sel <= rs;
wire [31:0] q = sel == 3'd0 ? qb[0] : sel == 3'd1 ? qb[1] : sel == 3'd2 ? qb[2] : sel == 3'd3 ? qb[3] : sel == 3'd4 ? qb[4] : sel == 3'd5 ? qb[5] : qb[6];
reg [3:0] h; reg [31:0] d;
always @(posedge clk) begin h <= be & {4{waddr == raddr}}; d <= wdata; end
assign rdata_raw = q;
assign rdata = {h[3] ? d[31:24] : q[31:24], h[2] ? d[23:16] : q[23:16], h[1] ? d[15:8] : q[15:8], h[0] ? d[7:0] : q[7:0]};
endmodule
