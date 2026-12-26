// Arduboy for the mini core: the ATmega32u4 soft core (Arduboy_MiSTer's
// rtl/avr, vendored with the changes listed in ab-rtl/README.md), its 32 KB
// program flash and the SSD1306 display, on one clock. This module is
// synthesised alone and given save states by tools/scanify.py; the board
// (mini_board_core.sv) runs it at 16 MHz with ss_ce.
//
// The program flash is loaded through load_* while the system is held in
// reset (one byte per system clock, byte 2n is the low byte of word n).
// btn: up, down, left, right, A, B (1 = pressed). spk_a/spk_b are the two
// speaker pins (PC6, PC7).
module ab_sys(
    input clk,
    input reset,
    input [5:0] btn,
    input [7:0] noise,
    input load_we,
    input [14:0] load_addr,
    input [7:0] load_data,
    output oled_we,
    output oled_frame,
    output [6:0] oled_x,
    output [2:0] oled_page,
    output [7:0] oled_byte,
    output oled_flip_y,
    output oled_on,
    output oled_inv,
    output oled_allon,
    output spk_a,
    output spk_b
    );
wire [13:0] pgm_addr, spm_pgm_addr;
wire [15:0] spm_pgm_data;
wire spm_pgm_write;
reg spm_pgm_write_ack;
reg [7:0] pgm_lo, pgm_hi;
reg [7:0] rom_lo[0:16383];
reg [7:0] rom_hi[0:16383];
wire [13:0] rom_a = load_we ? load_addr[14:1] : spm_pgm_write ? spm_pgm_addr : pgm_addr;
// Write-through (a write's data is also the read data): the GW5A's block RAM
// refuses read-before-write, which the plain "q <= mem[a]" form infers.
wire rom_lo_we = load_we ? !load_addr[0] : spm_pgm_write;
wire rom_hi_we = load_we ? load_addr[0] : spm_pgm_write;
wire [7:0] rom_lo_d = load_we ? load_data : spm_pgm_data[7:0];
wire [7:0] rom_hi_d = load_we ? load_data : spm_pgm_data[15:8];
always @(posedge clk) begin
    if (rom_lo_we) begin rom_lo[rom_a] <= rom_lo_d; pgm_lo <= rom_lo_d; end
    else pgm_lo <= rom_lo[rom_a];
end
always @(posedge clk) begin
    if (rom_hi_we) begin rom_hi[rom_a] <= rom_hi_d; pgm_hi <= rom_hi_d; end
    else pgm_hi <= rom_hi[rom_a];
end
always @(posedge clk) spm_pgm_write_ack <= spm_pgm_write;

wire dc, sck, mosi, cs_n;
atmega32u4 cpu(
    .rst(reset),
    .clk(clk),
    .clk_pll(1'b0),
    .pgm_addr(pgm_addr),
    .pgm_data({pgm_hi, pgm_lo}),
    .spm_pgm_addr(spm_pgm_addr),
    .spm_pgm_data(spm_pgm_data),
    .spm_pgm_write(spm_pgm_write),
    .spm_pgm_write_ack(spm_pgm_write_ack),
    .joystick_analog(8'd0),
    .noise(noise),
    .status(1'b0),
    // the Arduboy's button pins (pulled up, a press reads 0)
    .PF7(~btn[0]), .PF4(~btn[1]), .PF5(~btn[2]), .PF6(~btn[3]), .PE6(~btn[4]), .PB4(~btn[5]),
    .PB5(), .PB6(), .PB7(),
    .PC6(spk_a), .PC7(spk_b),
    .PD4(dc),
    .PB1(sck), .PB2(mosi), .PB3(1'b1),
    .PD1(), .PD6(cs_n),
    .PD2(1'b1), .PD3()
    );

ab_oled oled(
    .clk(clk), .rst(reset),
    .cs_n(cs_n), .dc(dc), .sck(sck), .mosi(mosi),
    .oled_we(oled_we), .oled_frame(oled_frame), .oled_x(oled_x), .oled_page(oled_page),
    .oled_byte(oled_byte), .oled_flip_y(oled_flip_y),
    .oled_on(oled_on), .oled_inv(oled_inv), .oled_allon(oled_allon)
    );
endmodule
