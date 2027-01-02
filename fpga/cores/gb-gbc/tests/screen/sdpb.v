// The chip's simple dual-port memory block, as dead_line_ram uses it (32 bits in, 4 out).
module SDPB #(parameter READ_MODE = 0, BIT_WIDTH_0 = 32, BIT_WIDTH_1 = 4, BLK_SEL_0 = 0, BLK_SEL_1 = 0, RESET_MODE = "SYNC")
(
    output [31:0] DO, input [31:0] DI, input [2:0] BLKSELA, BLKSELB, input [13:0] ADA, ADB,
    input CLKA, CLKB, CEA, CEB, OCE, RESET
);
    reg [3:0] mem [0:4095];
    reg [3:0] q = 0;
    integer i;
    initial for (i = 0; i < 4096; i = i + 1) mem[i] = 0;
    always @(posedge CLKA) if (CEA) for (i = 0; i < 8; i = i + 1) if (ADA[i / 2]) mem[{ADA[13:5], i[2:0]}] <= DI[4 * i +: 4];
    always @(posedge CLKB) if (CEB) q <= mem[ADB[13:2]];
    assign DO = {28'd0, q};
endmodule
