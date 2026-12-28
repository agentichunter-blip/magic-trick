// Small Verilator models of the Gowin GW5A primitives that tools/scanify.py
// emits (behaviour as in Gowin's prim_sim.v, bypass read mode only, no GSR).
/* verilator lint_off UNUSEDPARAM */
/* verilator lint_off UNUSEDSIGNAL */
/* verilator lint_off WIDTHEXPAND */
/* verilator lint_off WIDTHTRUNC */
module LUT1 #(parameter [1:0] INIT = 0) (output F, input I0); assign F = INIT[I0]; endmodule
module LUT2 #(parameter [3:0] INIT = 0) (output F, input I0, I1); assign F = INIT[{I1, I0}]; endmodule
module LUT3 #(parameter [7:0] INIT = 0) (output F, input I0, I1, I2); assign F = INIT[{I2, I1, I0}]; endmodule
module LUT4 #(parameter [15:0] INIT = 0) (output F, input I0, I1, I2, I3); assign F = INIT[{I3, I2, I1, I0}]; endmodule
module INV (output O, input I); assign O = ~I; endmodule
module MUX2 (output O, input I0, I1, S0); assign O = S0 ? I1 : I0; endmodule
module MUX2_LUT5 (output O, input I0, I1, S0); assign O = S0 ? I1 : I0; endmodule
module MUX2_LUT6 (output O, input I0, I1, S0); assign O = S0 ? I1 : I0; endmodule
module MUX2_LUT7 (output O, input I0, I1, S0); assign O = S0 ? I1 : I0; endmodule
module MUX2_LUT8 (output O, input I0, I1, S0); assign O = S0 ? I1 : I0; endmodule
module ALU #(parameter ALU_MODE = 0) (output SUM, COUT, input I0, I1, I3, CIN);
  reg S, C;
  assign SUM = S ^ CIN;
  assign COUT = S ? CIN : C;
  always @* case (ALU_MODE)
    0: begin S = I0 ^ I1; C = I0; end
    1: begin S = I0 ^ ~I1; C = I0; end
    2: begin S = I3 ? I0 ^ I1 : I0 ^ ~I1; C = I0; end
    3: begin S = I0 ^ ~I1; C = 1'b1; end
    4: begin S = I0 ^ ~I1; C = I0; end
    5: begin S = ~I0 ^ I1; C = I1; end
    6: begin S = I0; C = 1'b0; end
    7: begin S = ~I0; C = 1'b1; end
    8: begin S = I3 ? I0 : ~I0; C = I0; end
    default: begin S = 1'b0; C = 1'b0; end
  endcase
endmodule
// combinational only (scanify.py refuses registered multipliers): signed 12 x 12
module MULT12X12 #(parameter MULT_RESET_MODE = "SYNC", OREG_CLK = "BYPASS", OREG_CE = "CE0", OREG_RESET = "RESET0",
  AREG_CLK = "BYPASS", AREG_CE = "CE0", AREG_RESET = "RESET0", BREG_CLK = "BYPASS", BREG_CE = "CE0",
  BREG_RESET = "RESET0", PREG_CLK = "BYPASS", PREG_CE = "CE0", PREG_RESET = "RESET0")
  (output [23:0] DOUT, input [11:0] A, B, input [1:0] CLK, CE, RESET);
  assign DOUT = $signed({{12{A[11]}}, A}) * $signed({{12{B[11]}}, B});
endmodule
// combinational only (scanify.py refuses registers and anything but DOUT = A * B): signed 27 x 18
module MULTALU27X18 #(
  parameter ACCSEL_IREG_CE = "BYPASS",
  parameter ACCSEL_IREG_CLK = "BYPASS",
  parameter ACCSEL_IREG_RESET = "BYPASS",
  parameter ACCSEL_PREG_CE = "BYPASS",
  parameter ACCSEL_PREG_CLK = "BYPASS",
  parameter ACCSEL_PREG_RESET = "BYPASS",
  parameter ACC_SEL = 0,
  parameter ADDSUB0_IREG_CE = "BYPASS",
  parameter ADDSUB0_IREG_CLK = "BYPASS",
  parameter ADDSUB0_IREG_RESET = "BYPASS",
  parameter ADDSUB0_PREG_CE = "BYPASS",
  parameter ADDSUB0_PREG_CLK = "BYPASS",
  parameter ADDSUB0_PREG_RESET = "BYPASS",
  parameter ADDSUB1_IREG_CE = "BYPASS",
  parameter ADDSUB1_IREG_CLK = "BYPASS",
  parameter ADDSUB1_IREG_RESET = "BYPASS",
  parameter ADDSUB1_PREG_CE = "BYPASS",
  parameter ADDSUB1_PREG_CLK = "BYPASS",
  parameter ADDSUB1_PREG_RESET = "BYPASS",
  parameter ADD_SUB_0 = 0,
  parameter ADD_SUB_1 = 0,
  parameter AREG_CE = "BYPASS",
  parameter AREG_CLK = "BYPASS",
  parameter AREG_RESET = "BYPASS",
  parameter A_SEL = 0,
  parameter BREG_CE = "BYPASS",
  parameter BREG_CLK = "BYPASS",
  parameter BREG_RESET = "BYPASS",
  parameter CASISEL_IREG_CE = "BYPASS",
  parameter CASISEL_IREG_CLK = "BYPASS",
  parameter CASISEL_IREG_RESET = "BYPASS",
  parameter CASISEL_PREG_CE = "BYPASS",
  parameter CASISEL_PREG_CLK = "BYPASS",
  parameter CASISEL_PREG_RESET = "BYPASS",
  parameter CASI_SEL = 0,
  parameter CSEL_IREG_CE = "BYPASS",
  parameter CSEL_IREG_CLK = "BYPASS",
  parameter CSEL_IREG_RESET = "BYPASS",
  parameter CSEL_PREG_CE = "BYPASS",
  parameter CSEL_PREG_CLK = "BYPASS",
  parameter CSEL_PREG_RESET = "BYPASS",
  parameter C_IREG_CE = "BYPASS",
  parameter C_IREG_CLK = "BYPASS",
  parameter C_IREG_RESET = "BYPASS",
  parameter C_PREG_CE = "BYPASS",
  parameter C_PREG_CLK = "BYPASS",
  parameter C_PREG_RESET = "BYPASS",
  parameter C_SEL = 0,
  parameter DREG_CE = "BYPASS",
  parameter DREG_CLK = "BYPASS",
  parameter DREG_RESET = "BYPASS",
  parameter DYN_ACC_SEL = "BYPASS",
  parameter DYN_ADD_SUB_0 = "BYPASS",
  parameter DYN_ADD_SUB_1 = "BYPASS",
  parameter DYN_A_SEL = "BYPASS",
  parameter DYN_CASI_SEL = "BYPASS",
  parameter DYN_C_SEL = "BYPASS",
  parameter DYN_P_ADDSUB = "BYPASS",
  parameter DYN_P_SEL = "BYPASS",
  parameter FB_PREG_EN = "BYPASS",
  parameter MULT12X12_EN = "BYPASS",
  parameter MULT_RESET_MODE = "BYPASS",
  parameter OREG_CE = "BYPASS",
  parameter OREG_CLK = "BYPASS",
  parameter OREG_RESET = "BYPASS",
  parameter PADDSUB_IREG_CE = "BYPASS",
  parameter PADDSUB_IREG_CLK = "BYPASS",
  parameter PADDSUB_IREG_RESET = "BYPASS",
  parameter PREG_CE = "BYPASS",
  parameter PREG_CLK = "BYPASS",
  parameter PREG_RESET = "BYPASS",
  parameter PRE_LOAD = 0,
  parameter PSEL_IREG_CE = "BYPASS",
  parameter PSEL_IREG_CLK = "BYPASS",
  parameter PSEL_IREG_RESET = "BYPASS",
  parameter P_ADDSUB = 0,
  parameter P_SEL = 0,
  parameter SOA_PREG_EN = "BYPASS"
) (output [47:0] DOUT, CASO, output [26:0] SOA, input [26:0] A, SIA, input [17:0] B, input [47:0] C, CASI,
   input [25:0] D, input ACCSEL, PSEL, ASEL, PADDSUB, CSEL, CASISEL, input [1:0] ADDSUB, CLK, CE, RESET);
  assign DOUT = $signed({{21{A[26]}}, A}) * $signed({{30{B[17]}}, B});
  assign CASO = 48'd0;
  assign SOA = 27'd0;
endmodule
module DFFE #(parameter INIT = 1'b0) (output reg Q = INIT, input D, CLK, CE);
  always @(posedge CLK) if (CE) Q <= D; endmodule
module DFFRE #(parameter INIT = 1'b0) (output reg Q = INIT, input D, CLK, CE, RESET);
  always @(posedge CLK) if (RESET) Q <= 1'b0; else if (CE) Q <= D; endmodule
module DFFSE #(parameter INIT = 1'b1) (output reg Q = INIT, input D, CLK, CE, SET);
  always @(posedge CLK) if (SET) Q <= 1'b1; else if (CE) Q <= D; endmodule
module DFFCE #(parameter INIT = 1'b0) (output reg Q = INIT, input D, CLK, CE, CLEAR);
  always @(posedge CLK or posedge CLEAR) if (CLEAR) Q <= 1'b0; else if (CE) Q <= D; endmodule
module DFFPE #(parameter INIT = 1'b1) (output reg Q = INIT, input D, CLK, CE, PRESET);
  always @(posedge CLK or posedge PRESET) if (PRESET) Q <= 1'b1; else if (CE) Q <= D; endmodule

// word address of a 16 Kbit block for a port of width W (AD[13:log2(W)]), and byte enables
module SP #(parameter READ_MODE = 1'b0, parameter [1:0] WRITE_MODE = 2'b00, parameter BIT_WIDTH = 32,
            parameter [2:0] BLK_SEL = 3'b000, parameter RESET_MODE = "SYNC",
  parameter [255:0] INIT_RAM_00 = 0,
  parameter [255:0] INIT_RAM_01 = 0,
  parameter [255:0] INIT_RAM_02 = 0,
  parameter [255:0] INIT_RAM_03 = 0,
  parameter [255:0] INIT_RAM_04 = 0,
  parameter [255:0] INIT_RAM_05 = 0,
  parameter [255:0] INIT_RAM_06 = 0,
  parameter [255:0] INIT_RAM_07 = 0,
  parameter [255:0] INIT_RAM_08 = 0,
  parameter [255:0] INIT_RAM_09 = 0,
  parameter [255:0] INIT_RAM_0A = 0,
  parameter [255:0] INIT_RAM_0B = 0,
  parameter [255:0] INIT_RAM_0C = 0,
  parameter [255:0] INIT_RAM_0D = 0,
  parameter [255:0] INIT_RAM_0E = 0,
  parameter [255:0] INIT_RAM_0F = 0,
  parameter [255:0] INIT_RAM_10 = 0,
  parameter [255:0] INIT_RAM_11 = 0,
  parameter [255:0] INIT_RAM_12 = 0,
  parameter [255:0] INIT_RAM_13 = 0,
  parameter [255:0] INIT_RAM_14 = 0,
  parameter [255:0] INIT_RAM_15 = 0,
  parameter [255:0] INIT_RAM_16 = 0,
  parameter [255:0] INIT_RAM_17 = 0,
  parameter [255:0] INIT_RAM_18 = 0,
  parameter [255:0] INIT_RAM_19 = 0,
  parameter [255:0] INIT_RAM_1A = 0,
  parameter [255:0] INIT_RAM_1B = 0,
  parameter [255:0] INIT_RAM_1C = 0,
  parameter [255:0] INIT_RAM_1D = 0,
  parameter [255:0] INIT_RAM_1E = 0,
  parameter [255:0] INIT_RAM_1F = 0,
  parameter [255:0] INIT_RAM_20 = 0,
  parameter [255:0] INIT_RAM_21 = 0,
  parameter [255:0] INIT_RAM_22 = 0,
  parameter [255:0] INIT_RAM_23 = 0,
  parameter [255:0] INIT_RAM_24 = 0,
  parameter [255:0] INIT_RAM_25 = 0,
  parameter [255:0] INIT_RAM_26 = 0,
  parameter [255:0] INIT_RAM_27 = 0,
  parameter [255:0] INIT_RAM_28 = 0,
  parameter [255:0] INIT_RAM_29 = 0,
  parameter [255:0] INIT_RAM_2A = 0,
  parameter [255:0] INIT_RAM_2B = 0,
  parameter [255:0] INIT_RAM_2C = 0,
  parameter [255:0] INIT_RAM_2D = 0,
  parameter [255:0] INIT_RAM_2E = 0,
  parameter [255:0] INIT_RAM_2F = 0,
  parameter [255:0] INIT_RAM_30 = 0,
  parameter [255:0] INIT_RAM_31 = 0,
  parameter [255:0] INIT_RAM_32 = 0,
  parameter [255:0] INIT_RAM_33 = 0,
  parameter [255:0] INIT_RAM_34 = 0,
  parameter [255:0] INIT_RAM_35 = 0,
  parameter [255:0] INIT_RAM_36 = 0,
  parameter [255:0] INIT_RAM_37 = 0,
  parameter [255:0] INIT_RAM_38 = 0,
  parameter [255:0] INIT_RAM_39 = 0,
  parameter [255:0] INIT_RAM_3A = 0,
  parameter [255:0] INIT_RAM_3B = 0,
  parameter [255:0] INIT_RAM_3C = 0,
  parameter [255:0] INIT_RAM_3D = 0,
  parameter [255:0] INIT_RAM_3E = 0,
  parameter [255:0] INIT_RAM_3F = 0
) (output reg [31:0] DO = 0, input [31:0] DI, input [2:0] BLKSEL, input [13:0] AD, input WRE, CLK, CE, OCE, RESET);
  reg [16383:0] mem = {INIT_RAM_3F, INIT_RAM_3E, INIT_RAM_3D, INIT_RAM_3C, INIT_RAM_3B, INIT_RAM_3A, INIT_RAM_39, INIT_RAM_38, INIT_RAM_37, INIT_RAM_36, INIT_RAM_35, INIT_RAM_34, INIT_RAM_33, INIT_RAM_32, INIT_RAM_31, INIT_RAM_30, INIT_RAM_2F, INIT_RAM_2E, INIT_RAM_2D, INIT_RAM_2C, INIT_RAM_2B, INIT_RAM_2A, INIT_RAM_29, INIT_RAM_28, INIT_RAM_27, INIT_RAM_26, INIT_RAM_25, INIT_RAM_24, INIT_RAM_23, INIT_RAM_22, INIT_RAM_21, INIT_RAM_20, INIT_RAM_1F, INIT_RAM_1E, INIT_RAM_1D, INIT_RAM_1C, INIT_RAM_1B, INIT_RAM_1A, INIT_RAM_19, INIT_RAM_18, INIT_RAM_17, INIT_RAM_16, INIT_RAM_15, INIT_RAM_14, INIT_RAM_13, INIT_RAM_12, INIT_RAM_11, INIT_RAM_10, INIT_RAM_0F, INIT_RAM_0E, INIT_RAM_0D, INIT_RAM_0C, INIT_RAM_0B, INIT_RAM_0A, INIT_RAM_09, INIT_RAM_08, INIT_RAM_07, INIT_RAM_06, INIT_RAM_05, INIT_RAM_04, INIT_RAM_03, INIT_RAM_02, INIT_RAM_01, INIT_RAM_00};
  localparam SH = BIT_WIDTH == 1 ? 0 : BIT_WIDTH == 2 ? 1 : BIT_WIDTH == 4 ? 2 : BIT_WIDTH == 8 ? 3 : BIT_WIDTH == 16 ? 4 : 5;
  wire [13:0] base = (AD >> SH) << SH;
  wire en = CE && BLKSEL == BLK_SEL;
  integer k;
  always @(posedge CLK) begin
    if (RESET) DO <= 0;
    else if (en) begin
      if (WRE) begin
        for (k = 0; k < BIT_WIDTH; k = k + 1)
          if (BIT_WIDTH < 16 || AD[k / 8]) mem[base + k] <= DI[k];
        if (WRITE_MODE == 2'b01) begin for (k = 0; k < BIT_WIDTH; k = k + 1) if (BIT_WIDTH < 16 || AD[k / 8]) DO[k] <= DI[k]; end
        else if (WRITE_MODE == 2'b10) begin for (k = 0; k < BIT_WIDTH; k = k + 1) DO[k] <= mem[base + k]; end
      end else
        for (k = 0; k < BIT_WIDTH; k = k + 1) DO[k] <= mem[base + k];
    end
  end
`ifdef EEP_SIM
  // Arduboy EEPROM (the one 8-bit SP that starts all 0xFF): +eepin=FILE preloads
  // it, +eepout=FILE dumps it at the end (1024 raw bytes).
  localparam IS_EEP = BIT_WIDTH == 8 && INIT_RAM_00 == {256{1'b1}} && INIT_RAM_1F == {256{1'b1}} && INIT_RAM_20 == 0;
  reg [8*256-1:0] eep_name; integer eep_fd, eep_i, eep_c;
  initial if (IS_EEP && $value$plusargs("eepin=%s", eep_name)) begin
    eep_fd = $fopen(eep_name, "rb");
    for (eep_i = 0; eep_i < 1024; eep_i = eep_i + 1) begin eep_c = $fgetc(eep_fd); mem[eep_i*8 +: 8] = eep_c[7:0]; end
    $fclose(eep_fd); $display("EEP_SIM loaded %0s", eep_name);
  end
  reg [10:0] eep_last = 11'h7ff; longint eep_cyc = 0;
  always @(posedge CLK) eep_cyc <= eep_cyc + 1;
  always @(posedge CLK) if (IS_EEP && $test$plusargs("eeptrace") && en) begin
    if ((AD >> 3) != eep_last)
      $display("EEP ram addr=%0d we=%0d di=%02x mem=%02x cyc=%0d", AD >> 3, WRE, DI[7:0], mem[(AD >> 3)*8 +: 8], eep_cyc);
    eep_last <= AD >> 3;
  end
  final if (IS_EEP && $value$plusargs("eepout=%s", eep_name)) begin
    eep_fd = $fopen(eep_name, "wb");
    for (eep_i = 0; eep_i < 1024; eep_i = eep_i + 1) $fwrite(eep_fd, "%c", mem[eep_i*8 +: 8]);
    $fclose(eep_fd);
  end
`endif
endmodule

module DPB #(parameter READ_MODE0 = 1'b0, READ_MODE1 = 1'b0, parameter [1:0] WRITE_MODE0 = 2'b00, WRITE_MODE1 = 2'b00,
             parameter BIT_WIDTH_0 = 16, BIT_WIDTH_1 = 16, parameter [2:0] BLK_SEL_0 = 3'b000, BLK_SEL_1 = 3'b000,
             parameter RESET_MODE = "SYNC",
  parameter [255:0] INIT_RAM_00 = 0,
  parameter [255:0] INIT_RAM_01 = 0,
  parameter [255:0] INIT_RAM_02 = 0,
  parameter [255:0] INIT_RAM_03 = 0,
  parameter [255:0] INIT_RAM_04 = 0,
  parameter [255:0] INIT_RAM_05 = 0,
  parameter [255:0] INIT_RAM_06 = 0,
  parameter [255:0] INIT_RAM_07 = 0,
  parameter [255:0] INIT_RAM_08 = 0,
  parameter [255:0] INIT_RAM_09 = 0,
  parameter [255:0] INIT_RAM_0A = 0,
  parameter [255:0] INIT_RAM_0B = 0,
  parameter [255:0] INIT_RAM_0C = 0,
  parameter [255:0] INIT_RAM_0D = 0,
  parameter [255:0] INIT_RAM_0E = 0,
  parameter [255:0] INIT_RAM_0F = 0,
  parameter [255:0] INIT_RAM_10 = 0,
  parameter [255:0] INIT_RAM_11 = 0,
  parameter [255:0] INIT_RAM_12 = 0,
  parameter [255:0] INIT_RAM_13 = 0,
  parameter [255:0] INIT_RAM_14 = 0,
  parameter [255:0] INIT_RAM_15 = 0,
  parameter [255:0] INIT_RAM_16 = 0,
  parameter [255:0] INIT_RAM_17 = 0,
  parameter [255:0] INIT_RAM_18 = 0,
  parameter [255:0] INIT_RAM_19 = 0,
  parameter [255:0] INIT_RAM_1A = 0,
  parameter [255:0] INIT_RAM_1B = 0,
  parameter [255:0] INIT_RAM_1C = 0,
  parameter [255:0] INIT_RAM_1D = 0,
  parameter [255:0] INIT_RAM_1E = 0,
  parameter [255:0] INIT_RAM_1F = 0,
  parameter [255:0] INIT_RAM_20 = 0,
  parameter [255:0] INIT_RAM_21 = 0,
  parameter [255:0] INIT_RAM_22 = 0,
  parameter [255:0] INIT_RAM_23 = 0,
  parameter [255:0] INIT_RAM_24 = 0,
  parameter [255:0] INIT_RAM_25 = 0,
  parameter [255:0] INIT_RAM_26 = 0,
  parameter [255:0] INIT_RAM_27 = 0,
  parameter [255:0] INIT_RAM_28 = 0,
  parameter [255:0] INIT_RAM_29 = 0,
  parameter [255:0] INIT_RAM_2A = 0,
  parameter [255:0] INIT_RAM_2B = 0,
  parameter [255:0] INIT_RAM_2C = 0,
  parameter [255:0] INIT_RAM_2D = 0,
  parameter [255:0] INIT_RAM_2E = 0,
  parameter [255:0] INIT_RAM_2F = 0,
  parameter [255:0] INIT_RAM_30 = 0,
  parameter [255:0] INIT_RAM_31 = 0,
  parameter [255:0] INIT_RAM_32 = 0,
  parameter [255:0] INIT_RAM_33 = 0,
  parameter [255:0] INIT_RAM_34 = 0,
  parameter [255:0] INIT_RAM_35 = 0,
  parameter [255:0] INIT_RAM_36 = 0,
  parameter [255:0] INIT_RAM_37 = 0,
  parameter [255:0] INIT_RAM_38 = 0,
  parameter [255:0] INIT_RAM_39 = 0,
  parameter [255:0] INIT_RAM_3A = 0,
  parameter [255:0] INIT_RAM_3B = 0,
  parameter [255:0] INIT_RAM_3C = 0,
  parameter [255:0] INIT_RAM_3D = 0,
  parameter [255:0] INIT_RAM_3E = 0,
  parameter [255:0] INIT_RAM_3F = 0
) (output reg [15:0] DOA = 0, DOB = 0, input [15:0] DIA, DIB, input [2:0] BLKSELA, BLKSELB, input [13:0] ADA, ADB,
   input WREA, WREB, CLKA, CLKB, CEA, CEB, OCEA, OCEB, RESETA, RESETB);
  reg [16383:0] mem = {INIT_RAM_3F, INIT_RAM_3E, INIT_RAM_3D, INIT_RAM_3C, INIT_RAM_3B, INIT_RAM_3A, INIT_RAM_39, INIT_RAM_38, INIT_RAM_37, INIT_RAM_36, INIT_RAM_35, INIT_RAM_34, INIT_RAM_33, INIT_RAM_32, INIT_RAM_31, INIT_RAM_30, INIT_RAM_2F, INIT_RAM_2E, INIT_RAM_2D, INIT_RAM_2C, INIT_RAM_2B, INIT_RAM_2A, INIT_RAM_29, INIT_RAM_28, INIT_RAM_27, INIT_RAM_26, INIT_RAM_25, INIT_RAM_24, INIT_RAM_23, INIT_RAM_22, INIT_RAM_21, INIT_RAM_20, INIT_RAM_1F, INIT_RAM_1E, INIT_RAM_1D, INIT_RAM_1C, INIT_RAM_1B, INIT_RAM_1A, INIT_RAM_19, INIT_RAM_18, INIT_RAM_17, INIT_RAM_16, INIT_RAM_15, INIT_RAM_14, INIT_RAM_13, INIT_RAM_12, INIT_RAM_11, INIT_RAM_10, INIT_RAM_0F, INIT_RAM_0E, INIT_RAM_0D, INIT_RAM_0C, INIT_RAM_0B, INIT_RAM_0A, INIT_RAM_09, INIT_RAM_08, INIT_RAM_07, INIT_RAM_06, INIT_RAM_05, INIT_RAM_04, INIT_RAM_03, INIT_RAM_02, INIT_RAM_01, INIT_RAM_00};
  localparam SA = BIT_WIDTH_0 == 1 ? 0 : BIT_WIDTH_0 == 2 ? 1 : BIT_WIDTH_0 == 4 ? 2 : BIT_WIDTH_0 == 8 ? 3 : 4;
  localparam SB = BIT_WIDTH_1 == 1 ? 0 : BIT_WIDTH_1 == 2 ? 1 : BIT_WIDTH_1 == 4 ? 2 : BIT_WIDTH_1 == 8 ? 3 : 4;
  wire [13:0] ba = (ADA >> SA) << SA, bb = (ADB >> SB) << SB;
  wire ena = CEA && BLKSELA == BLK_SEL_0, enb = CEB && BLKSELB == BLK_SEL_1;
  integer k;
  // one clock in the simulations (CLKA = CLKB): port A then port B
  always @(posedge CLKA) begin
    if (RESETA) DOA <= 0;
    else if (ena) begin
      if (WREA) begin
        for (k = 0; k < BIT_WIDTH_0; k = k + 1) if (BIT_WIDTH_0 < 16 || ADA[k / 8]) mem[ba + k] <= DIA[k];
        if (WRITE_MODE0 == 2'b01) begin for (k = 0; k < BIT_WIDTH_0; k = k + 1) DOA[k] <= DIA[k]; end
        else if (WRITE_MODE0 == 2'b10) begin for (k = 0; k < BIT_WIDTH_0; k = k + 1) DOA[k] <= mem[ba + k]; end
      end else for (k = 0; k < BIT_WIDTH_0; k = k + 1) DOA[k] <= mem[ba + k];
    end
    if (RESETB) DOB <= 0;
    else if (enb) begin
      if (WREB) begin
        for (k = 0; k < BIT_WIDTH_1; k = k + 1) if (BIT_WIDTH_1 < 16 || ADB[k / 8]) mem[bb + k] <= DIB[k];
        if (WRITE_MODE1 == 2'b01) begin for (k = 0; k < BIT_WIDTH_1; k = k + 1) DOB[k] <= DIB[k]; end
        else if (WRITE_MODE1 == 2'b10) begin for (k = 0; k < BIT_WIDTH_1; k = k + 1) DOB[k] <= mem[bb + k]; end
      end else for (k = 0; k < BIT_WIDTH_1; k = k + 1) DOB[k] <= mem[bb + k];
    end
  end
endmodule

module pROM #(parameter READ_MODE = 1'b0, parameter BIT_WIDTH = 32, parameter RESET_MODE = "SYNC",
  parameter [255:0] INIT_RAM_00 = 0,
  parameter [255:0] INIT_RAM_01 = 0,
  parameter [255:0] INIT_RAM_02 = 0,
  parameter [255:0] INIT_RAM_03 = 0,
  parameter [255:0] INIT_RAM_04 = 0,
  parameter [255:0] INIT_RAM_05 = 0,
  parameter [255:0] INIT_RAM_06 = 0,
  parameter [255:0] INIT_RAM_07 = 0,
  parameter [255:0] INIT_RAM_08 = 0,
  parameter [255:0] INIT_RAM_09 = 0,
  parameter [255:0] INIT_RAM_0A = 0,
  parameter [255:0] INIT_RAM_0B = 0,
  parameter [255:0] INIT_RAM_0C = 0,
  parameter [255:0] INIT_RAM_0D = 0,
  parameter [255:0] INIT_RAM_0E = 0,
  parameter [255:0] INIT_RAM_0F = 0,
  parameter [255:0] INIT_RAM_10 = 0,
  parameter [255:0] INIT_RAM_11 = 0,
  parameter [255:0] INIT_RAM_12 = 0,
  parameter [255:0] INIT_RAM_13 = 0,
  parameter [255:0] INIT_RAM_14 = 0,
  parameter [255:0] INIT_RAM_15 = 0,
  parameter [255:0] INIT_RAM_16 = 0,
  parameter [255:0] INIT_RAM_17 = 0,
  parameter [255:0] INIT_RAM_18 = 0,
  parameter [255:0] INIT_RAM_19 = 0,
  parameter [255:0] INIT_RAM_1A = 0,
  parameter [255:0] INIT_RAM_1B = 0,
  parameter [255:0] INIT_RAM_1C = 0,
  parameter [255:0] INIT_RAM_1D = 0,
  parameter [255:0] INIT_RAM_1E = 0,
  parameter [255:0] INIT_RAM_1F = 0,
  parameter [255:0] INIT_RAM_20 = 0,
  parameter [255:0] INIT_RAM_21 = 0,
  parameter [255:0] INIT_RAM_22 = 0,
  parameter [255:0] INIT_RAM_23 = 0,
  parameter [255:0] INIT_RAM_24 = 0,
  parameter [255:0] INIT_RAM_25 = 0,
  parameter [255:0] INIT_RAM_26 = 0,
  parameter [255:0] INIT_RAM_27 = 0,
  parameter [255:0] INIT_RAM_28 = 0,
  parameter [255:0] INIT_RAM_29 = 0,
  parameter [255:0] INIT_RAM_2A = 0,
  parameter [255:0] INIT_RAM_2B = 0,
  parameter [255:0] INIT_RAM_2C = 0,
  parameter [255:0] INIT_RAM_2D = 0,
  parameter [255:0] INIT_RAM_2E = 0,
  parameter [255:0] INIT_RAM_2F = 0,
  parameter [255:0] INIT_RAM_30 = 0,
  parameter [255:0] INIT_RAM_31 = 0,
  parameter [255:0] INIT_RAM_32 = 0,
  parameter [255:0] INIT_RAM_33 = 0,
  parameter [255:0] INIT_RAM_34 = 0,
  parameter [255:0] INIT_RAM_35 = 0,
  parameter [255:0] INIT_RAM_36 = 0,
  parameter [255:0] INIT_RAM_37 = 0,
  parameter [255:0] INIT_RAM_38 = 0,
  parameter [255:0] INIT_RAM_39 = 0,
  parameter [255:0] INIT_RAM_3A = 0,
  parameter [255:0] INIT_RAM_3B = 0,
  parameter [255:0] INIT_RAM_3C = 0,
  parameter [255:0] INIT_RAM_3D = 0,
  parameter [255:0] INIT_RAM_3E = 0,
  parameter [255:0] INIT_RAM_3F = 0
) (output reg [31:0] DO = 0, input [13:0] AD, input CLK, CE, OCE, RESET);
  localparam [16383:0] MEM = {INIT_RAM_3F, INIT_RAM_3E, INIT_RAM_3D, INIT_RAM_3C, INIT_RAM_3B, INIT_RAM_3A, INIT_RAM_39, INIT_RAM_38, INIT_RAM_37, INIT_RAM_36, INIT_RAM_35, INIT_RAM_34, INIT_RAM_33, INIT_RAM_32, INIT_RAM_31, INIT_RAM_30, INIT_RAM_2F, INIT_RAM_2E, INIT_RAM_2D, INIT_RAM_2C, INIT_RAM_2B, INIT_RAM_2A, INIT_RAM_29, INIT_RAM_28, INIT_RAM_27, INIT_RAM_26, INIT_RAM_25, INIT_RAM_24, INIT_RAM_23, INIT_RAM_22, INIT_RAM_21, INIT_RAM_20, INIT_RAM_1F, INIT_RAM_1E, INIT_RAM_1D, INIT_RAM_1C, INIT_RAM_1B, INIT_RAM_1A, INIT_RAM_19, INIT_RAM_18, INIT_RAM_17, INIT_RAM_16, INIT_RAM_15, INIT_RAM_14, INIT_RAM_13, INIT_RAM_12, INIT_RAM_11, INIT_RAM_10, INIT_RAM_0F, INIT_RAM_0E, INIT_RAM_0D, INIT_RAM_0C, INIT_RAM_0B, INIT_RAM_0A, INIT_RAM_09, INIT_RAM_08, INIT_RAM_07, INIT_RAM_06, INIT_RAM_05, INIT_RAM_04, INIT_RAM_03, INIT_RAM_02, INIT_RAM_01, INIT_RAM_00};
  localparam SH = BIT_WIDTH == 1 ? 0 : BIT_WIDTH == 2 ? 1 : BIT_WIDTH == 4 ? 2 : BIT_WIDTH == 8 ? 3 : BIT_WIDTH == 16 ? 4 : 5;
  wire [13:0] base = (AD >> SH) << SH;
  integer k;
  always @(posedge CLK) if (RESET) DO <= 0; else if (CE) for (k = 0; k < BIT_WIDTH; k = k + 1) DO[k] <= MEM[base + k];
endmodule

module pROMX9 #(parameter READ_MODE = 1'b0, parameter BIT_WIDTH = 36, parameter RESET_MODE = "SYNC",
  parameter [287:0] INIT_RAM_00 = 0,
  parameter [287:0] INIT_RAM_01 = 0,
  parameter [287:0] INIT_RAM_02 = 0,
  parameter [287:0] INIT_RAM_03 = 0,
  parameter [287:0] INIT_RAM_04 = 0,
  parameter [287:0] INIT_RAM_05 = 0,
  parameter [287:0] INIT_RAM_06 = 0,
  parameter [287:0] INIT_RAM_07 = 0,
  parameter [287:0] INIT_RAM_08 = 0,
  parameter [287:0] INIT_RAM_09 = 0,
  parameter [287:0] INIT_RAM_0A = 0,
  parameter [287:0] INIT_RAM_0B = 0,
  parameter [287:0] INIT_RAM_0C = 0,
  parameter [287:0] INIT_RAM_0D = 0,
  parameter [287:0] INIT_RAM_0E = 0,
  parameter [287:0] INIT_RAM_0F = 0,
  parameter [287:0] INIT_RAM_10 = 0,
  parameter [287:0] INIT_RAM_11 = 0,
  parameter [287:0] INIT_RAM_12 = 0,
  parameter [287:0] INIT_RAM_13 = 0,
  parameter [287:0] INIT_RAM_14 = 0,
  parameter [287:0] INIT_RAM_15 = 0,
  parameter [287:0] INIT_RAM_16 = 0,
  parameter [287:0] INIT_RAM_17 = 0,
  parameter [287:0] INIT_RAM_18 = 0,
  parameter [287:0] INIT_RAM_19 = 0,
  parameter [287:0] INIT_RAM_1A = 0,
  parameter [287:0] INIT_RAM_1B = 0,
  parameter [287:0] INIT_RAM_1C = 0,
  parameter [287:0] INIT_RAM_1D = 0,
  parameter [287:0] INIT_RAM_1E = 0,
  parameter [287:0] INIT_RAM_1F = 0,
  parameter [287:0] INIT_RAM_20 = 0,
  parameter [287:0] INIT_RAM_21 = 0,
  parameter [287:0] INIT_RAM_22 = 0,
  parameter [287:0] INIT_RAM_23 = 0,
  parameter [287:0] INIT_RAM_24 = 0,
  parameter [287:0] INIT_RAM_25 = 0,
  parameter [287:0] INIT_RAM_26 = 0,
  parameter [287:0] INIT_RAM_27 = 0,
  parameter [287:0] INIT_RAM_28 = 0,
  parameter [287:0] INIT_RAM_29 = 0,
  parameter [287:0] INIT_RAM_2A = 0,
  parameter [287:0] INIT_RAM_2B = 0,
  parameter [287:0] INIT_RAM_2C = 0,
  parameter [287:0] INIT_RAM_2D = 0,
  parameter [287:0] INIT_RAM_2E = 0,
  parameter [287:0] INIT_RAM_2F = 0,
  parameter [287:0] INIT_RAM_30 = 0,
  parameter [287:0] INIT_RAM_31 = 0,
  parameter [287:0] INIT_RAM_32 = 0,
  parameter [287:0] INIT_RAM_33 = 0,
  parameter [287:0] INIT_RAM_34 = 0,
  parameter [287:0] INIT_RAM_35 = 0,
  parameter [287:0] INIT_RAM_36 = 0,
  parameter [287:0] INIT_RAM_37 = 0,
  parameter [287:0] INIT_RAM_38 = 0,
  parameter [287:0] INIT_RAM_39 = 0,
  parameter [287:0] INIT_RAM_3A = 0,
  parameter [287:0] INIT_RAM_3B = 0,
  parameter [287:0] INIT_RAM_3C = 0,
  parameter [287:0] INIT_RAM_3D = 0,
  parameter [287:0] INIT_RAM_3E = 0,
  parameter [287:0] INIT_RAM_3F = 0
) (output reg [35:0] DO = 0, input [13:0] AD, input CLK, CE, OCE, RESET);
  localparam [18431:0] MEM = {INIT_RAM_3F, INIT_RAM_3E, INIT_RAM_3D, INIT_RAM_3C, INIT_RAM_3B, INIT_RAM_3A, INIT_RAM_39, INIT_RAM_38, INIT_RAM_37, INIT_RAM_36, INIT_RAM_35, INIT_RAM_34, INIT_RAM_33, INIT_RAM_32, INIT_RAM_31, INIT_RAM_30, INIT_RAM_2F, INIT_RAM_2E, INIT_RAM_2D, INIT_RAM_2C, INIT_RAM_2B, INIT_RAM_2A, INIT_RAM_29, INIT_RAM_28, INIT_RAM_27, INIT_RAM_26, INIT_RAM_25, INIT_RAM_24, INIT_RAM_23, INIT_RAM_22, INIT_RAM_21, INIT_RAM_20, INIT_RAM_1F, INIT_RAM_1E, INIT_RAM_1D, INIT_RAM_1C, INIT_RAM_1B, INIT_RAM_1A, INIT_RAM_19, INIT_RAM_18, INIT_RAM_17, INIT_RAM_16, INIT_RAM_15, INIT_RAM_14, INIT_RAM_13, INIT_RAM_12, INIT_RAM_11, INIT_RAM_10, INIT_RAM_0F, INIT_RAM_0E, INIT_RAM_0D, INIT_RAM_0C, INIT_RAM_0B, INIT_RAM_0A, INIT_RAM_09, INIT_RAM_08, INIT_RAM_07, INIT_RAM_06, INIT_RAM_05, INIT_RAM_04, INIT_RAM_03, INIT_RAM_02, INIT_RAM_01, INIT_RAM_00};
  wire [14:0] word = BIT_WIDTH == 9 ? AD[13:3] : BIT_WIDTH == 18 ? AD[13:4] : AD[13:5];
  wire [14:0] base = word * BIT_WIDTH;
  integer k;
  always @(posedge CLK) if (RESET) DO <= 0; else if (CE) for (k = 0; k < BIT_WIDTH; k = k + 1) DO[k] <= MEM[base + k];
endmodule
/* verilator lint_on WIDTHTRUNC */
/* verilator lint_on WIDTHEXPAND */
/* verilator lint_on UNUSEDSIGNAL */
/* verilator lint_on UNUSEDPARAM */

// Semi-dual-port block RAM: port A writes (CEA), port B reads (CEB). A read of
// the address being written returns the old data (GowinSynthesis adds its own
// bypass logic where the RTL wants the new data).
module SDPB #(parameter READ_MODE = 1'b0, parameter BIT_WIDTH_0 = 32, BIT_WIDTH_1 = 32,
              parameter [2:0] BLK_SEL_0 = 3'b000, BLK_SEL_1 = 3'b000, parameter RESET_MODE = "SYNC",
  parameter [255:0] INIT_RAM_00 = 0,
  parameter [255:0] INIT_RAM_01 = 0,
  parameter [255:0] INIT_RAM_02 = 0,
  parameter [255:0] INIT_RAM_03 = 0,
  parameter [255:0] INIT_RAM_04 = 0,
  parameter [255:0] INIT_RAM_05 = 0,
  parameter [255:0] INIT_RAM_06 = 0,
  parameter [255:0] INIT_RAM_07 = 0,
  parameter [255:0] INIT_RAM_08 = 0,
  parameter [255:0] INIT_RAM_09 = 0,
  parameter [255:0] INIT_RAM_0A = 0,
  parameter [255:0] INIT_RAM_0B = 0,
  parameter [255:0] INIT_RAM_0C = 0,
  parameter [255:0] INIT_RAM_0D = 0,
  parameter [255:0] INIT_RAM_0E = 0,
  parameter [255:0] INIT_RAM_0F = 0,
  parameter [255:0] INIT_RAM_10 = 0,
  parameter [255:0] INIT_RAM_11 = 0,
  parameter [255:0] INIT_RAM_12 = 0,
  parameter [255:0] INIT_RAM_13 = 0,
  parameter [255:0] INIT_RAM_14 = 0,
  parameter [255:0] INIT_RAM_15 = 0,
  parameter [255:0] INIT_RAM_16 = 0,
  parameter [255:0] INIT_RAM_17 = 0,
  parameter [255:0] INIT_RAM_18 = 0,
  parameter [255:0] INIT_RAM_19 = 0,
  parameter [255:0] INIT_RAM_1A = 0,
  parameter [255:0] INIT_RAM_1B = 0,
  parameter [255:0] INIT_RAM_1C = 0,
  parameter [255:0] INIT_RAM_1D = 0,
  parameter [255:0] INIT_RAM_1E = 0,
  parameter [255:0] INIT_RAM_1F = 0,
  parameter [255:0] INIT_RAM_20 = 0,
  parameter [255:0] INIT_RAM_21 = 0,
  parameter [255:0] INIT_RAM_22 = 0,
  parameter [255:0] INIT_RAM_23 = 0,
  parameter [255:0] INIT_RAM_24 = 0,
  parameter [255:0] INIT_RAM_25 = 0,
  parameter [255:0] INIT_RAM_26 = 0,
  parameter [255:0] INIT_RAM_27 = 0,
  parameter [255:0] INIT_RAM_28 = 0,
  parameter [255:0] INIT_RAM_29 = 0,
  parameter [255:0] INIT_RAM_2A = 0,
  parameter [255:0] INIT_RAM_2B = 0,
  parameter [255:0] INIT_RAM_2C = 0,
  parameter [255:0] INIT_RAM_2D = 0,
  parameter [255:0] INIT_RAM_2E = 0,
  parameter [255:0] INIT_RAM_2F = 0,
  parameter [255:0] INIT_RAM_30 = 0,
  parameter [255:0] INIT_RAM_31 = 0,
  parameter [255:0] INIT_RAM_32 = 0,
  parameter [255:0] INIT_RAM_33 = 0,
  parameter [255:0] INIT_RAM_34 = 0,
  parameter [255:0] INIT_RAM_35 = 0,
  parameter [255:0] INIT_RAM_36 = 0,
  parameter [255:0] INIT_RAM_37 = 0,
  parameter [255:0] INIT_RAM_38 = 0,
  parameter [255:0] INIT_RAM_39 = 0,
  parameter [255:0] INIT_RAM_3A = 0,
  parameter [255:0] INIT_RAM_3B = 0,
  parameter [255:0] INIT_RAM_3C = 0,
  parameter [255:0] INIT_RAM_3D = 0,
  parameter [255:0] INIT_RAM_3E = 0,
  parameter [255:0] INIT_RAM_3F = 0
) (output reg [31:0] DO = 0, input [31:0] DI, input [2:0] BLKSELA, BLKSELB, input [13:0] ADA, ADB,
   input CLKA, CLKB, CEA, CEB, OCE, RESET);
  reg [16383:0] mem = {INIT_RAM_3F, INIT_RAM_3E, INIT_RAM_3D, INIT_RAM_3C, INIT_RAM_3B, INIT_RAM_3A, INIT_RAM_39, INIT_RAM_38, INIT_RAM_37, INIT_RAM_36, INIT_RAM_35, INIT_RAM_34, INIT_RAM_33, INIT_RAM_32, INIT_RAM_31, INIT_RAM_30, INIT_RAM_2F, INIT_RAM_2E, INIT_RAM_2D, INIT_RAM_2C, INIT_RAM_2B, INIT_RAM_2A, INIT_RAM_29, INIT_RAM_28, INIT_RAM_27, INIT_RAM_26, INIT_RAM_25, INIT_RAM_24, INIT_RAM_23, INIT_RAM_22, INIT_RAM_21, INIT_RAM_20, INIT_RAM_1F, INIT_RAM_1E, INIT_RAM_1D, INIT_RAM_1C, INIT_RAM_1B, INIT_RAM_1A, INIT_RAM_19, INIT_RAM_18, INIT_RAM_17, INIT_RAM_16, INIT_RAM_15, INIT_RAM_14, INIT_RAM_13, INIT_RAM_12, INIT_RAM_11, INIT_RAM_10, INIT_RAM_0F, INIT_RAM_0E, INIT_RAM_0D, INIT_RAM_0C, INIT_RAM_0B, INIT_RAM_0A, INIT_RAM_09, INIT_RAM_08, INIT_RAM_07, INIT_RAM_06, INIT_RAM_05, INIT_RAM_04, INIT_RAM_03, INIT_RAM_02, INIT_RAM_01, INIT_RAM_00};
  localparam SA = BIT_WIDTH_0 == 1 ? 0 : BIT_WIDTH_0 == 2 ? 1 : BIT_WIDTH_0 == 4 ? 2 : BIT_WIDTH_0 == 8 ? 3 : BIT_WIDTH_0 == 16 ? 4 : 5;
  localparam SB = BIT_WIDTH_1 == 1 ? 0 : BIT_WIDTH_1 == 2 ? 1 : BIT_WIDTH_1 == 4 ? 2 : BIT_WIDTH_1 == 8 ? 3 : BIT_WIDTH_1 == 16 ? 4 : 5;
  wire [13:0] ba = (ADA >> SA) << SA, bb = (ADB >> SB) << SB;
  wire ena = CEA && BLKSELA == BLK_SEL_0, enb = CEB && BLKSELB == BLK_SEL_1;
  integer k;
  always @(posedge CLKA) begin
    if (ena) for (k = 0; k < BIT_WIDTH_0; k = k + 1) if (BIT_WIDTH_0 < 16 || ADA[k / 8]) mem[ba + k] <= DI[k];
    if (RESET) DO <= 0;
    else if (enb) for (k = 0; k < BIT_WIDTH_1; k = k + 1) DO[k] <= mem[bb + k];
  end
endmodule
