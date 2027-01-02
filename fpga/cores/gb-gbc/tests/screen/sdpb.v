// The chip's simple dual-port memory block, as dead_line_ram (32 bits in, 4 out) and
// crosstalk_ram (16 and 16) use it.
module SDPB #(parameter READ_MODE = 0, BIT_WIDTH_0 = 32, BIT_WIDTH_1 = 4, BLK_SEL_0 = 0, BLK_SEL_1 = 0, RESET_MODE = "SYNC")
(
    output [31:0] DO, input [31:0] DI, input [2:0] BLKSELA, BLKSELB, input [13:0] ADA, ADB,
    input CLKA, CLKB, CEA, CEB, OCE, RESET
);
    reg [3:0] mem [0:4095];
    reg [15:0] q = 0;
    integer i;
    initial for (i = 0; i < 4096; i = i + 1) mem[i] = 0;
    always @(posedge CLKA) if (CEA)
        if (BIT_WIDTH_0 == 32) begin for (i = 0; i < 8; i = i + 1) if (ADA[i / 2]) mem[{ADA[13:5], i[2:0]}] <= DI[4 * i +: 4]; end
        else                   begin for (i = 0; i < 4; i = i + 1) if (ADA[i / 2]) mem[{ADA[13:4], i[1:0]}] <= DI[4 * i +: 4]; end
    always @(posedge CLKB)
        if (RESET)    q <= 16'd0;
        else if (CEB) q <= BIT_WIDTH_1 == 4 ? {12'd0, mem[ADB[13:2]]}
                         : {mem[{ADB[13:4], 2'd3}], mem[{ADB[13:4], 2'd2}], mem[{ADB[13:4], 2'd1}], mem[{ADB[13:4], 2'd0}]};
    assign DO = {16'd0, q};
endmodule
