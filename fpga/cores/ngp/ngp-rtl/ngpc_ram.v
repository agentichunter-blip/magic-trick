// Block RAM behind NGPC_MiSTer's cache_ram_dp_be ports, built from Gowin primitives: 16-bit words, two ports, byte enables.
// A write shows the new data on its own port, as in the portable model. Up to 4,096 words.
module cache_ram_dp_be #(parameter ADDR_WIDTH = 10, DATA_WIDTH = 16, MEM_INIT_FILE = " ", DEVICE_FAMILY = " ", SIM_INIT_FILE = " ") (
	input  wire clk_i,
	input  wire [ADDR_WIDTH-1:0] addr_a_i, input wire wren_a_i, input wire [1:0] be_a_i, input wire [15:0] wdata_a_i, output wire [15:0] q_a_o,
	input  wire [ADDR_WIDTH-1:0] addr_b_i, input wire wren_b_i, input wire [1:0] be_b_i, input wire [15:0] wdata_b_i, output wire [15:0] q_b_o
);
`ifdef GOWIN
	genvar i;
	generate
	if (ADDR_WIDTH <= 10) begin : g10
		wire [9:0] a = addr_a_i, b = addr_b_i;
		DPB #(.READ_MODE0(1'b0), .READ_MODE1(1'b0), .WRITE_MODE0(2'b01), .WRITE_MODE1(2'b01), .BIT_WIDTH_0(16), .BIT_WIDTH_1(16),
		      .BLK_SEL_0(3'b000), .BLK_SEL_1(3'b000), .RESET_MODE("SYNC"))
		r (.CLKA(clk_i), .CLKB(clk_i), .CEA(1'b1), .CEB(1'b1), .OCEA(1'b1), .OCEB(1'b1), .RESETA(1'b0), .RESETB(1'b0), .BLKSELA(3'b000), .BLKSELB(3'b000),
		   .WREA(wren_a_i), .WREB(wren_b_i), .ADA({a, 2'b00, be_a_i | {2{!wren_a_i}}}), .ADB({b, 2'b00, be_b_i | {2{!wren_b_i}}}),
		   .DIA(wdata_a_i), .DIB(wdata_b_i), .DOA(q_a_o), .DOB(q_b_o));
	end else if (ADDR_WIDTH == 11) begin : g11
		for (i = 0; i < 2; i = i + 1) begin : by
			wire [7:0] xa, xb;
			DPB #(.READ_MODE0(1'b0), .READ_MODE1(1'b0), .WRITE_MODE0(2'b01), .WRITE_MODE1(2'b01), .BIT_WIDTH_0(8), .BIT_WIDTH_1(8),
			      .BLK_SEL_0(3'b000), .BLK_SEL_1(3'b000), .RESET_MODE("SYNC"))
			r (.CLKA(clk_i), .CLKB(clk_i), .CEA(1'b1), .CEB(1'b1), .OCEA(1'b1), .OCEB(1'b1), .RESETA(1'b0), .RESETB(1'b0), .BLKSELA(3'b000), .BLKSELB(3'b000),
			   .WREA(wren_a_i & be_a_i[i]), .WREB(wren_b_i & be_b_i[i]), .ADA({addr_a_i, 3'b000}), .ADB({addr_b_i, 3'b000}),
			   .DIA({8'd0, wdata_a_i[8*i +: 8]}), .DIB({8'd0, wdata_b_i[8*i +: 8]}), .DOA({xa, q_a_o[8*i +: 8]}), .DOB({xb, q_b_o[8*i +: 8]}));
		end
	end else begin : g12
		for (i = 0; i < 4; i = i + 1) begin : nib
			wire [11:0] xa, xb;
			DPB #(.READ_MODE0(1'b0), .READ_MODE1(1'b0), .WRITE_MODE0(2'b01), .WRITE_MODE1(2'b01), .BIT_WIDTH_0(4), .BIT_WIDTH_1(4),
			      .BLK_SEL_0(3'b000), .BLK_SEL_1(3'b000), .RESET_MODE("SYNC"))
			r (.CLKA(clk_i), .CLKB(clk_i), .CEA(1'b1), .CEB(1'b1), .OCEA(1'b1), .OCEB(1'b1), .RESETA(1'b0), .RESETB(1'b0), .BLKSELA(3'b000), .BLKSELB(3'b000),
			   .WREA(wren_a_i & be_a_i[i/2]), .WREB(wren_b_i & be_b_i[i/2]), .ADA({addr_a_i, 2'b00}), .ADB({addr_b_i, 2'b00}),
			   .DIA({12'd0, wdata_a_i[4*i +: 4]}), .DIB({12'd0, wdata_b_i[4*i +: 4]}), .DOA({xa, q_a_o[4*i +: 4]}), .DOB({xb, q_b_o[4*i +: 4]}));
		end
	end
	endgenerate
`else
	reg [15:0] m [0:(1<<ADDR_WIDTH)-1] /* verilator public_flat_rw */; reg [15:0] qa, qb; integer b;
	assign q_a_o = qa; assign q_b_o = qb;
	initial for (b = 0; b < (1<<ADDR_WIDTH); b = b + 1) m[b] = 16'd0;
	always @(posedge clk_i) for (b = 0; b < 2; b = b + 1) begin
		if (wren_a_i && be_a_i[b]) begin m[addr_a_i][8*b +: 8] <= wdata_a_i[8*b +: 8]; qa[8*b +: 8] <= wdata_a_i[8*b +: 8]; end else qa[8*b +: 8] <= m[addr_a_i][8*b +: 8];
		if (wren_b_i && be_b_i[b]) begin m[addr_b_i][8*b +: 8] <= wdata_b_i[8*b +: 8]; qb[8*b +: 8] <= wdata_b_i[8*b +: 8]; end else qb[8*b +: 8] <= m[addr_b_i][8*b +: 8];
	end
`endif
endmodule
