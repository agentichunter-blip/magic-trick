// Both Game Boy Color palettes (64 bytes background, then 64 bytes sprites) in
// one block RAM. The GW5A-25A has no usable LUT RAM (Gowin UG300, chapter 5:
// RAM16S*/RAM16SDP* are not supported on it); building with it anyway lost
// pixels and colors on some units (issue #23).
//
// Port A: CPU, or the save-state sequencer while the machine is paused.
// Port B: the pixel being drawn, background or sprite. Both ports answer one
// clock after the address; their users look at the earliest two clocks (CPU) or
// four clocks (pixels) after an address change.
//
// Save states: the palettes are bits OFFSET.. of the 64-bit words from BASE, as
// before. The engine walks the words in order, so one byte per clock is enough
// as long as consecutive words are at least 12 clocks apart (see done_delay in
// gb.v): a write is unpacked after its strobe, and the next word to be saved is
// collected while the current one is being stored.
module snapshot_palettes_ram #(parameter BASE=60,OFFSET=133)(
 input clk,cpu_we,cpu_bank,input[5:0] cpu_addr,input[7:0] cpu_data,output[7:0] cpu_q,
 input pixel_sprite,input[5:0] pixel_addr,output[15:0] pixel_q,
 input[9:0] ss_addr,input ss_we,input[63:0] ss_data,output[63:0] ss_q,
 output[31:0] bg_colors,ob_colors);

 // First word holding palette bits; the palettes start 5 bits into it.
 localparam FIRST=BASE+OFFSET/64;
 initial if(OFFSET%64!=5)$fatal(1,"the byte sequencer assumes OFFSET%%64 == 5");

 // Byte 0 of a word's sequence is the last byte of the row before it (its low
 // three bits were in the previous word), bytes 1-7 are the first seven bytes of
 // its own row. When saving, byte 8 adds the last byte's low three bits.
 reg[9:0] addr_d=0;
 reg active=0,writing=0,in_range=0,shift=0,shift_valid=0;
 reg[3:0] step=0;
 reg[7:0] pos=0;                       // byte position; bit 7 = outside
 reg[2:0] carry=0;
 reg[71:0] collected=0;
 wire[7:0] q_a;
 wire changed=ss_addr!=addr_d;
 wire[9:0] target=ss_we ? ss_addr : ss_addr+1'b1;
 wire[9:0] word=target-FIRST;
 wire[66:0] packed_in={ss_data,carry};
 wire[7:0] unpacked=packed_in[step[2:0]*8 +: 8];
 always @(posedge clk)begin
  addr_d<=ss_addr;
  shift<=active && !writing;
  shift_valid<=in_range && !pos[7];
  if(shift)collected<={shift_valid ? q_a : 8'd0,collected[71:8]};
  if(ss_we || (changed && !(active && writing)))begin
   active<=1;writing<=ss_we;step<=0;
   in_range<=word<=10'd16;
   pos<={word[4:0]-5'd1,3'b111};
  end else if(active)begin
   step<=step+1'b1;pos<=pos+1'b1;
   if(step==(writing ? 4'd7 : 4'd8))begin
    active<=0;
    if(writing)carry<=ss_data[63:61];
   end
  end
 end
 assign ss_q=collected[66:3];

 wire seq_we=active && writing && in_range && !pos[7];
 wire we_a=active ? seq_we : cpu_we;
 wire[6:0] a_a=active ? pos[6:0] : {cpu_bank,cpu_addr};
 wire[7:0] d_a=active ? unpacked : cpu_data;
 assign cpu_q=q_a;
 wire[7:0] unused_a;
 // Never read an address on port B while port A writes: hold for that clock.
 DPB #(.READ_MODE0(1'b0),.READ_MODE1(1'b0),.WRITE_MODE0(2'b00),.WRITE_MODE1(2'b00),
  .BIT_WIDTH_0(8),.BIT_WIDTH_1(16),.BLK_SEL_0(3'b000),.BLK_SEL_1(3'b000),.RESET_MODE("SYNC"))
 ram(.CLKA(clk),.CEA(1'b1),.OCEA(1'b1),.RESETA(1'b0),.WREA(we_a),
  .ADA({4'd0,a_a,3'd0}),.DIA({8'd0,d_a}),.DOA({unused_a,q_a}),.BLKSELA(3'd0),
  .CLKB(clk),.CEB(!we_a),.OCEB(1'b1),.RESETB(1'b0),.WREB(1'b0),
  .ADB({4'd0,pixel_sprite,pixel_addr[5:1],4'd0}),.DIB(16'd0),.DOB(pixel_q),.BLKSELB(3'd0));

 // The colors the menu shows for a game's default palette.
 reg[63:0] colors=0;
 for(genvar bank=0;bank<2;bank=bank+1)begin: colors_bank
  for(genvar i=0;i<4;i=i+1)begin: colors_byte
   for(genvar j=0;j<8;j=j+1)begin: colors_bit
    localparam ADDR=bank==0 ? 2+i : 74+i;
    localparam PACKED=OFFSET+ADDR*8+j;
    always @(posedge clk)begin
     if(cpu_we && {cpu_bank,cpu_addr}==ADDR)colors[bank*32+i*8+j]<=cpu_data[j];
     if(ss_we && ss_addr==BASE+PACKED/64)colors[bank*32+i*8+j]<=ss_data[PACKED%64];
    end
   end
  end
 end
 assign bg_colors=colors[31:0];assign ob_colors=colors[63:32];
endmodule
