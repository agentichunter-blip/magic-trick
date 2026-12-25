// Watara Supervision system for the Chromatic mini core: the openGateware /
// MiSTer core with the link port unused. One clock (16 MHz in the original,
// a clock enable after scan insertion). The ROM data is held here between
// reads (the CPU also samples it while rom_read is low), so the held byte is
// part of the scanned state and the board only has to supply it during reads.
module sv_sys (
    input clk, input reset,
    input [7:0] joystick,          // 1 = pressed: right, left, down, up, B, A, select, start
    input [7:0] rom_dout, input large_rom, input compat60,
    output hsync, output hblank, output vsync, output vblank,
    output [15:0] audio_r, output [15:0] audio_l,
    output [1:0] pixel, output pix_ce,
    output [18:0] addr_bus, output rom_read);
    wire [7:0] link_ddr, link_data;
    reg [7:0] rom_q = 8'hff;
    always @(posedge clk) if (rom_read) rom_q <= rom_dout;
    wire [7:0] rom_data = rom_read ? rom_dout : rom_q;
    supervision sv (
        .clk_sys(clk), .reset(reset), .joystick(joystick), .rom_dout(rom_data), .user_in(4'hf),
        .large_rom(large_rom), .compat60(compat60),
        .hsync(hsync), .hblank(hblank), .vsync(vsync), .vblank(vblank),
        .audio_r(audio_r), .audio_l(audio_l), .pixel(pixel), .pix_ce(pix_ce),
        .addr_bus(addr_bus), .rom_read(rom_read), .link_ddr(link_ddr), .link_data(link_data));
endmodule
