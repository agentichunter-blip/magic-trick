`timescale 1ns/1ps
module GSR(input GSRI, output GSRO); assign GSRO=GSRI; endmodule
module VCC(output V); assign V=1; endmodule
module GND(output G); assign G=0; endmodule
module INV(input I, output O); assign O=~I; endmodule
module DFFRE(output reg Q=0, input D,CLK,CE,RESET); parameter INIT=1'b0; initial Q=INIT; always @(posedge CLK) if(RESET) Q<=0; else if(CE) Q<=D; endmodule
module DFFSE(output reg Q=1, input D,CLK,CE,SET); parameter INIT=1'b1; initial Q=INIT; always @(posedge CLK) if(SET) Q<=1; else if(CE) Q<=D; endmodule
module DFFCE(output reg Q=0, input D,CLK,CE,CLEAR); parameter INIT=1'b0; initial Q=INIT; always @(posedge CLK or posedge CLEAR) if(CLEAR) Q<=0; else if(CE) Q<=D; endmodule
module LUT2(output F, input I0,I1); parameter [3:0] INIT=0; assign F=INIT[{I1,I0}]; endmodule
module LUT3(output F, input I0,I1,I2); parameter [7:0] INIT=0; assign F=INIT[{I2,I1,I0}]; endmodule
module LUT4(output F, input I0,I1,I2,I3); parameter [15:0] INIT=0; assign F=INIT[{I3,I2,I1,I0}]; endmodule
module MUX2_LUT5(output O, input I0,I1,S0); assign O=S0?I1:I0; endmodule
module MUX2_LUT6(output O, input I0,I1,S0); assign O=S0?I1:I0; endmodule
module MUX2_LUT7(output O, input I0,I1,S0); assign O=S0?I1:I0; endmodule
module MUX2_LUT8(output O, input I0,I1,S0); assign O=S0?I1:I0; endmodule
module ALU(output SUM, COUT, input I0,I1,I3,CIN); parameter ALU_MODE=0;
wire S = ALU_MODE==0 ? I0^I1 : ALU_MODE==2 ? (I3 ? I0^I1 : I0^~I1) : ALU_MODE==3 ? I0^~I1 : I0^~I1;
wire C = ALU_MODE==3 ? 1'b1 : I0; assign SUM=S^CIN, COUT=S?CIN:C; endmodule
module SDPB(output [31:0] DO, input [31:0] DI, input [2:0] BLKSELA,BLKSELB, input [13:0] ADA,ADB, input CLKA,CLKB,CEA,CEB,OCE,RESET);
parameter READ_MODE=0, BIT_WIDTH_0=32, BIT_WIDTH_1=32, BLK_SEL_0=0, BLK_SEL_1=0; parameter RESET_MODE="SYNC";
localparam B=BIT_WIDTH_0, S=$clog2(B); reg [B-1:0] m[0:(16384/B)-1]; reg [B-1:0] q=0; integer i;
initial begin if(BIT_WIDTH_1!=B||READ_MODE!=0) $fatal; for(i=0;i<16384/B;i=i+1) m[i]=0; end
assign DO={{(33-B){1'b0}},q}; wire [13-S:0] wa=ADA[13:S];
generate if(B>=16) begin genvar k; for(k=0;k<B/8;k=k+1) begin:g always @(posedge CLKA) if(CEA && ADA[k]) m[wa][8*k+:8]<=DI[8*k+:8]; end end
else begin always @(posedge CLKA) if(CEA) m[wa]<=DI[B-1:0]; end endgenerate
always @(posedge CLKB) if(RESET) q<=0; else if(CEB) q<=m[ADB[13:S]]; endmodule
module SDPX9B(output [35:0] DO, input [35:0] DI, input [2:0] BLKSELA,BLKSELB, input [13:0] ADA,ADB, input CLKA,CLKB,CEA,CEB,OCE,RESET);
parameter READ_MODE=0, BIT_WIDTH_0=9, BIT_WIDTH_1=9, BLK_SEL_0=0, BLK_SEL_1=0; parameter RESET_MODE="SYNC";
reg [8:0] m[0:2047]; reg [8:0] q=0; integer i; initial begin if(BIT_WIDTH_0!=9||BIT_WIDTH_1!=9) $fatal; for(i=0;i<2048;i=i+1) m[i]=0; end assign DO={27'd0,q};
always @(posedge CLKA) if(CEA) m[ADA[13:3]]<=DI[8:0]; always @(posedge CLKB) if(RESET) q<=0; else if(CEB) q<=m[ADB[13:3]]; endmodule
module MULT27X36(output [62:0] DOUT, input [26:0] A, input [35:0] B, input [25:0] D, input [1:0] CLK,CE,RESET, input PSEL,PADDSUB);
parameter MULT_RESET_MODE="SYNC",OREG_CLK="BYPASS",OREG_CE="CE0",OREG_RESET="RESET0",AREG_CLK="BYPASS",AREG_CE="CE0",AREG_RESET="RESET0",BREG_CLK="BYPASS",BREG_CE="CE0",BREG_RESET="RESET0",DREG_CLK="BYPASS",DREG_CE="CE0",DREG_RESET="RESET0",PREG_CLK="BYPASS",PREG_CE="CE0",PREG_RESET="RESET0",DYN_P_SEL="FALSE",P_SEL=0,DYN_P_ADDSUB="FALSE",P_ADDSUB=0,PADDSUB_IREG_CE="CE0",PADDSUB_IREG_CLK="BYPASS",PADDSUB_IREG_RESET="RESET0",PSEL_IREG_CE="CE0",PSEL_IREG_CLK="BYPASS",PSEL_IREG_RESET="RESET0";
reg [26:0] a=0; reg [35:0] b=0; reg [62:0] o=0; always @(posedge CLK[0]) begin if(RESET[0]) begin a<=0;b<=0;o<=0; end else if(CE[0]) begin a<=A;b<=B;o<=p; end end
wire signed [26:0] x = AREG_CLK=="BYPASS"?A:a; wire signed [35:0] y = BREG_CLK=="BYPASS"?B:b; wire signed [62:0] p = x*y; assign DOUT = OREG_CLK=="BYPASS"?p:o; endmodule
module DPB(output [15:0] DOA,DOB, input [15:0] DIA,DIB, input [2:0] BLKSELA,BLKSELB, input [13:0] ADA,ADB, input CLKA,CLKB,CEA,CEB,OCEA,OCEB,RESETA,RESETB,WREA,WREB);
parameter READ_MODE0=0,READ_MODE1=0,WRITE_MODE0=0,WRITE_MODE1=0,BIT_WIDTH_0=16,BIT_WIDTH_1=8,BLK_SEL_0=0,BLK_SEL_1=0; parameter RESET_MODE="SYNC";
reg [15:0] m[0:1023]; reg [15:0] qa=0; reg [7:0] qb=0; integer i;
initial begin if(BIT_WIDTH_0!=16||BIT_WIDTH_1!=8||READ_MODE0!=0||READ_MODE1!=0||WRITE_MODE0!=0) $fatal; for(i=0;i<1024;i=i+1) m[i]=0; end
assign DOA=qa, DOB={8'd0,qb};
always @(posedge CLKA) if(CEA) begin if(WREA) begin if(ADA[0]) m[ADA[13:4]][7:0]<=DIA[7:0]; if(ADA[1]) m[ADA[13:4]][15:8]<=DIA[15:8]; end else qa<=m[ADA[13:4]]; end
always @(posedge CLKB) if(CEB) begin if(WREB) $fatal; qb<=ADB[3]?m[ADB[13:4]][15:8]:m[ADB[13:4]][7:0]; end
endmodule
