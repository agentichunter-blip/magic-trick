// The ATmega's data RAM for the mini core (used instead of upstream's
// mega-ram.v): 4096 x 8, one read/write port (a) and one read port (a2), on
// the falling clock edge as upstream (the address is set on the rising edge
// and the data is back for the next one). Two Gowin DPB blocks, one per
// nibble, so both ports share one copy (inferred, the second read port made a
// second copy of the RAM). tools/scanify.py runs a memory on the inverted
// system clock with its own half-tick clock enable (ss_cef).
// While rst is high the RAM is cleared, one byte per clock, as upstream.
// Port A is write-through (a written byte is also the read data): the GW5A
// refuses read-before-write, and the core ignores read data on a write.
module ab_ram(
    input rst,
    input clk,               // the system clock (the RAM uses ~clk)
    input we,
    input [11:0] a,
    input [7:0] d_in,
    output [7:0] d_out,
    input [11:0] a2,
    output [7:0] d_out2
);
reg [11:0] clear_cnt = 12'd0;
always @(posedge clk) clear_cnt <= rst ? clear_cnt + 12'd1 : 12'd0;
wire [11:0] wa = rst ? clear_cnt : a;
wire [7:0] wd = rst ? 8'd0 : d_in;
wire nclk = ~clk;
genvar n;
generate for (n = 0; n < 2; n = n + 1) begin : nib
    wire [15:0] doa, dob;
    DPB #(.READ_MODE0(1'b0), .READ_MODE1(1'b0), .WRITE_MODE0(2'b01), .WRITE_MODE1(2'b00),
          .BIT_WIDTH_0(4), .BIT_WIDTH_1(4), .BLK_SEL_0(3'b000), .BLK_SEL_1(3'b000), .RESET_MODE("SYNC"))
    ram(.DOA(doa), .DOB(dob), .DIA({12'd0, wd[4*n+:4]}), .DIB(16'd0), .BLKSELA(3'b000), .BLKSELB(3'b000),
        .ADA({wa, 2'b00}), .ADB({a2, 2'b00}), .WREA(rst | we), .WREB(1'b0), .CLKA(nclk), .CLKB(nclk),
        .CEA(1'b1), .CEB(1'b1), .OCEA(1'b1), .OCEB(1'b1), .RESETA(1'b0), .RESETB(1'b0));
    assign d_out[4*n+:4] = doa[3:0];
    assign d_out2[4*n+:4] = dob[3:0];
end endgenerate
endmodule
