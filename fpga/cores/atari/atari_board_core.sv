// Atari core: the Atari 7800 and the Atari 5200 on the Chromatic's
// 67.108864 MHz xclk, one system at a time (chosen by the info block). Each
// system is a scanned netlist (generated/*_ss.v, from tools/scanify.py) that
// runs only on clock edges with its ss_ce, which gives both exact save states
// (board-rtl/atari_ss_adapter.sv). Built like the mini core (mini_board_core.sv).
//
// The MCU stages one image in PSRAM, read through the ROM cache (byte offsets):
//   0x0000  info block: bytes 0-3 = 'A','T','R','1'
//           4-7   file size in bytes (little endian)
//           8     system: 1 Atari 7800, 2 Atari 5200
//           9     7800: bit 0 the file starts with a 128-byte A78 header
//                 5200: cartridge type, MiSTer's numbers (0x04 32K, 0x06 16K
//                 two chip, 0x07 Bounty Bob 40K, 0x10 16K one chip, 0x13 8K,
//                 0x14 4K, 0x47-0x4A SuperCart 64K-512K)
//           10-11 7800 cartridge type word (A78 header bytes 53-54), little endian
//           12    7800 mapper (A78 v4 header byte 64; 5 = ACE)
//           13    7800: bit 0 PAL, bit 1 left difficulty A, bit 2 right difficulty A
//                 5200: bit 0 Bounty Bob file in the "type 1" order
//                 (its first byte is 0x2F, as MiSTer's loader checks)
//   0x0800  5200: the BIOS, 2 KB (AltirraOS 5200, put there by the MCU)
//   0x1000  the game file as it is on the SD card
//
// Clock enables are fractional dividers of xclk: 7800 14.318182 MHz (PAL
// 14.18758), 5200 28.636364 MHz. Ticks are at least GAP=2 xclk apart and
// every path that starts in a system is a 2-cycle multicycle path
// (src/board/evt1_x2/atari_board.sdc); the board looks at system outputs only
// SETTLE=2 clocks after a tick, and what it gives a system changes on a tick
// edge or at least two clocks before the tick that uses it.
//
// Cartridge reads.
//   7800: the cartridge is a ROM with no latency, as on the real console: a
//   tick that reads it (rom_rd) waits until rom_byte holds the byte at rom_a.
//   rom_byte is fetched through the cache with the system's own address on
//   the cache's port (no register in between: ~4 clocks for a hit), and a
//   byte at the same address as the last one costs nothing, so a CPU read
//   (eight ticks on one address) or MARIA's DMA (a new address every two
//   ticks at most) keep up. A tick that waits is owed and made up after.
//   5200: the console asks for memory with a request and waits for an
//   answer (Atari800_MiSTer's SDRAM handshake). The answer comes exactly
//   A52_LAT ticks after the request, from the cache, the BIOS window or $FF;
//   only a miss that takes longer holds the clock. Fixed latency keeps the
//   timing the same with a hit or a miss, and in a loaded state.
module atari_board_core(
 input clk, reset_n, quiesce,
 input [7:0] buttons, // up, down, left, right, A, B, select, start (1 = pressed)
 input buttons_hidden,  // the menu or the Menu button hides them (all read 0)
 // ROM cache port (rom_address is the system's own address while the 7800 reads)
 output rom_read, output [23:0] rom_address,
 input [7:0] rom_data, input rom_ready,
 // video (board-rtl/atari_video_bridge.sv)
 output reg pix_we=0, output reg [7:0] pix_x=0, output reg [7:0] pix_y=0, output reg [7:0] pix_c=0,
 output reg [1:0] system=0, output reg pal=0,
 output running,
 output reg [15:0] audio_l=0, audio_r=0,
 output reg bad_image=0,
 // save states (lynx_state_engine.sv)
 input save_req, load_req, output state_loaded, output state_busy,
 output [63:0] ss_din, input [63:0] ss_dout, output [25:0] ss_adr,
 output ss_rnw, output ss_ena, input ss_done
);
 localparam [23:0] FILE_BASE=24'h001000, BIOS_BASE=24'h000800;
 localparam [1:0] A78=2'd1, A52=2'd2;
 localparam [1:0] A52_LAT=2'd3;     // 5200 memory answers, in ticks after the request

 // ---------------- loader ----------------
 localparam [2:0] S_INFO=0, S_SETTLE=1, S_RESET=2, S_RUN=3, S_BAD=4;
 reg [2:0] state=S_INFO;
 reg [1:0] settle_n=0;
 reg [4:0] offset=0;
 // the info block as one vector (info_v_* in the SDC), read as info[n]
 reg [127:0] info_v=0;
 wire [7:0] info[0:15];
 genvar gi;
 generate for(gi=0;gi<16;gi=gi+1) begin : info_bytes assign info[gi]=info_v[8*gi+:8]; end endgenerate
 reg info_we=0; reg [3:0] info_wa=0; reg [7:0] info_wd=0;
 wire [31:0] file_size={info[7],info[6],info[5],info[4]};
 wire a78_hdr=info[9][0];
 wire [31:0] a78_rom_size=file_size-(a78_hdr ? 32'd128 : 32'd0);
 wire [7:0] a52_type=info[9];
 reg rd_r=0; reg [23:0] addr_r=0;   // registered cache requests (loader, 5200)
 reg pending=0;
 wire fetched=pending && rom_ready;
 reg [8:0] reset_ticks=0;
 assign running=state==S_RUN && reset_n;
 wire a52_type_ok=a52_type==8'h04 || a52_type==8'h06 || a52_type==8'h07 || a52_type==8'h10 ||
                  a52_type==8'h13 || a52_type==8'h14 || (a52_type>=8'h47 && a52_type<=8'h4A);

 // ---------------- ticks ----------------
 reg [31:0] acc=0;
 wire [31:0] inc=system==A52 ? 32'd1832727273 : pal ? 32'd908005120 : 32'd916363636;
 wire [32:0] acc_next={1'b0,acc}+{1'b0,inc};
 wire due=acc_next[32];
 reg [5:0] owed=0;          // up to 63: a cache miss (~80 xclk) is made up after
 wire frozen;                 // the save-state adapter owns the system
 wire ticking=state==S_RESET || state==S_RUN;
 // The 5200's memory handshake (a52_busy .. sysin_ack below) is outside the
 // scan chain, so the system may only stop where none is under way: a pause
 // (menu or state engine) or a save/load waits for a quiet edge, ticking on
 // until then. quiet: no tick on this edge, the last tick's outputs readable
 // (settled), no request raised and none being answered. Stopping there
 // blocks the next tick, so the system stays quiet, and a state is always
 // taken, and loaded, with the board idle. (A gap of three clocks between
 // ticks gives a quiet edge; ticks come every 2.3 clocks on average.)
 reg dec_fire=0;              // the clock enable: a tick on the next edge
 reg [2:0] since=3'd7;        // edges since the last tick (saturates)
 wire mine_a78=system==A78, mine_a52=system==A52;
 wire ss_wait;                // the adapter has a request waiting for `stopped`
 reg a52_busy=0;
 reg sysin_ack=0;             // 5200 memory answer (with sysin_mem below)
 wire a52_req;
 wire a52_req_raw;   // (the system's request, holes included: see a52_hole)
 wire quiet=!mine_a52 || state!=S_RUN || (!dec_fire && since>=3'd1 && !a52_req_raw && !a52_busy && !sysin_ack);
 wire stop_req=quiesce || ss_wait;
 reg stopped_r=0;
 wire stopped=stop_req && (stopped_r || quiet);
 always @(posedge clk) stopped_r<=stopped;
 wire paused=stopped || frozen || !ticking;
 wire fire=dec_fire;
 // outputs of a system may be used on this edge (two clocks after the tick)
 wire settled=!dec_fire && since>=3'd1;
 wire owed_left=owed>(dec_fire ? 6'd1 : 6'd0);
 // registers may take a system's outputs on this edge: two clocks after its
 // last tick (once per tick, even when the next tick is on this edge too)
 wire sample=since==3'd1;

 // ---------------- the systems ----------------
 wire ss_run, ss_scan, ss_in, ss_hold_set, ss_ram_own, ss_ram_we, ss_ram_ce;
 wire [7:0] ss_ram_idx; wire [13:0] ss_ram_ad; wire [31:0] ss_ram_di;
 wire a78_out, a52_out; wire [31:0] a78_ram_do, a52_ram_do;
 wire a78_ce=fire && mine_a78, a52_ce=fire && mine_a52;

 // inputs: change only on a tick edge (steady for GAP clocks)
 reg sysin_reset=1;
 reg [5:0] sysin_joy=0;         // 7800: up, down, left, right, b1, b2
 reg [2:0] sysin_sw=0;          // 7800: pause, select, reset
 reg [20:0] sysin_k=0;          // 5200: MiSTer's joystick word (a52-rtl/a52_sys.vhd)
 reg [7:0] rom_byte=8'hff;      // 7800 cartridge byte (held two clocks before a tick)
 reg [7:0] sysin_mem=8'hff;     // 5200 memory answer (with sysin_ack above)

 wire [24:0] a78_rom_a; wire a78_rom_rd;
 wire [7:0] a78_yc; wire a78_pix, a78_hs, a78_vs, a78_hb, a78_vb;
 wire [15:0] a78_al, a78_ar;
 a78_sys_ss a78(.clk(clk), .reset(sysin_reset || !mine_a78), .pal(pal),
  .cart_flags({info[11],info[10]}), .cart_mapper(info[12]), .cart_size(a78_rom_size),
  .rom_a(a78_rom_a), .rom_rd(a78_rom_rd), .rom_do(rom_byte),
  .up(sysin_joy[0]), .down(sysin_joy[1]), .left(sysin_joy[2]), .right(sysin_joy[3]),
  .b1(sysin_joy[4]), .b2(sysin_joy[5]),
  .sw_pause(sysin_sw[2]), .sw_select(sysin_sw[1]), .sw_reset(sysin_sw[0]), .diff_a(info[13][2:1]),
  .yc(a78_yc), .pix(a78_pix), .hsync(a78_hs), .vsync(a78_vs), .hblank(a78_hb), .vblank(a78_vb),
  .audio_l(a78_al), .audio_r(a78_ar),
  .ss_ce(a78_ce), .ss_run(mine_a78 ? ss_run : 1'b1), .ss_scan(mine_a78 && ss_scan), .ss_in(ss_in), .ss_out(a78_out),
  .ss_hold_set(mine_a78 && ss_hold_set), .ss_ram_own(mine_a78 && ss_ram_own), .ss_ram_idx(ss_ram_idx),
  .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce), .ss_ram_do(a78_ram_do));

 wire [24:0] a52_addr;   // (a52_req above)
 // Atari800_MiSTer's 5200 decoder completes accesses to the unused $D000-$D3FF and
 // $D500-$E7FF at once (reading $00) but still pulses its memory request (its
 // default branch selects memory for them). Nothing waits for that answer, and
 // serving it would swallow the CPU's next request and hand it this one's byte
 // (Galaxian's `sta $D302` turned its next opcode into a ROM byte, 2026-12-27).
 wire a52_hole=a52_addr[24:16]==9'd0 && (a52_addr[15:10]==6'b110100 ||
                (a52_addr[15:0]>=16'hD500 && a52_addr[15:0]<16'hE800));
 assign a52_req=a52_req_raw && !a52_hole;
 wire [7:0] a52_col; wire a52_pix, a52_hs, a52_vs, a52_hb, a52_vb;
 wire [15:0] a52_al, a52_ar;
 a52_sys_ss a52(.clk(clk), .reset_n(!sysin_reset && mine_a52), .cart_select(a52_type),
  .mem_req(a52_req_raw), .mem_addr(a52_addr), .mem_ack(sysin_ack), .mem_data(sysin_mem),
  .joy(sysin_k),
  .colour(a52_col), .pix(a52_pix), .hsync(a52_hs), .vsync(a52_vs), .hblank(a52_hb), .vblank(a52_vb),
  .audio_l(a52_al), .audio_r(a52_ar),
  .ss_ce(a52_ce), .ss_run(mine_a52 ? ss_run : 1'b1), .ss_scan(mine_a52 && ss_scan), .ss_in(ss_in), .ss_out(a52_out),
  .ss_hold_set(mine_a52 && ss_hold_set), .ss_ram_own(mine_a52 && ss_ram_own), .ss_ram_idx(ss_ram_idx),
  .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce), .ss_ram_do(a52_ram_do));

 atari_ss_adapter ss(.clk(clk), .reset(!reset_n || state!=S_RUN), .system(system),
  .save_req(save_req), .load_req(load_req), .state_loaded(state_loaded), .state_busy(state_busy),
  .ss_din(ss_din), .ss_dout(ss_dout), .ss_adr(ss_adr), .ss_rnw(ss_rnw), .ss_ena(ss_ena), .ss_done(ss_done),
  .frozen(frozen), .ss_wait(ss_wait), .stopped(stopped), .ss_run(ss_run), .ss_scan(ss_scan), .ss_in(ss_in), .ss_hold_set(ss_hold_set),
  .ss_ram_own(ss_ram_own), .ss_ram_idx(ss_ram_idx), .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di),
  .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce),
  .ss_out(mine_a78 ? a78_out : a52_out),
  .ss_ram_do(mine_a78 ? a78_ram_do : a52_ram_do));

 // ---------------- 7800 cartridge ----------------
 // While the 7800 runs, the cache reads the system's own address. r78_read
 // asks it only between SETTLE and the tick, so the cache never acts on an
 // address that is still changing (its registers see the address through a
 // 2-cycle path).
 // (both registered: they only change while the system is held, and they sit
 // in front of the cache's address and ready paths)
 reg live=0;
 reg [23:0] a78_base=FILE_BASE;
 always @(posedge clk) begin live<=mine_a78 && state==S_RUN; a78_base<=FILE_BASE+(a78_hdr ? 24'd128 : 24'd0); end
 wire [23:0] a78_addr=a78_base+{4'd0,a78_rom_a[19:0]};
 reg r78_read=0;
 reg [19:0] byte_addr=0; reg byte_ok=0;
 wire a78_same=byte_ok && byte_addr==a78_rom_a[19:0];
 assign rom_address=live ? a78_addr : addr_r;
 assign rom_read=live ? r78_read : rd_r;
 wire a78_rom_ok=!a78_rom_rd || a78_same;
 always @(posedge clk) begin
  r78_read<=live && !fire && !paused && (r78_read || (settled && a78_rom_rd && !a78_same));
  // the byte arrives: held from here, and the tick may come two clocks later
  if(!live) byte_ok<=0;
  else if(r78_read && rom_ready && !fire) begin rom_byte<=rom_data; byte_addr<=a78_rom_a[19:0]; byte_ok<=1; r78_read<=0; end
 end

 // ---------------- 5200 memory ----------------
 // Address map (Atari800_MiSTer address_decoder.vhdl, system 10, and MiSTer's
 // 5200 loader, which puts the cartridge at $4000 and repeats it to fill the
 // space): $70xxxx is the BIOS ($704000-$707FFF, 2 KB repeated) or $FF.
 reg [1:0] a52_left=0; reg a52_got=0; reg [7:0] a52_byte=8'hff;   // (a52_busy above)
 wire [15:0] s16=a52_addr[15:0];
 wire bb1=info[13][0];
 reg [19:0] a52_off; reg a52_rom, a52_ff;
 always @* begin
  a52_rom=1'b1; a52_ff=1'b0;
  case(a52_type)
   8'h06: a52_off={6'd0,s16[15],s16[12:0]};
   8'h10: a52_off={6'd0,s16[13:0]};
   8'h13: a52_off={7'd0,s16[12:0]};
   8'h14: a52_off={8'd0,s16[11:0]};
   8'h47: a52_off={4'd0,16'(s16-16'h4000)};
   8'h48: a52_off={3'd0,17'(a52_addr[16:0]-17'h04000)};
   8'h49: a52_off={2'd0,18'(a52_addr[17:0]-18'h04000)};
   8'h4A: a52_off={1'd0,19'(a52_addr[18:0]-19'h04000)};
   8'h07: begin
    if(s16<16'h8000) a52_off=20'((bb1 ? 20'h0000 : 20'h2000)+{6'd0,s16[13:0]});
    else if(s16<16'hC000) a52_off=20'((bb1 ? 20'h8000 : 20'h0000)+{7'd0,s16[12:0]});
    else a52_off=20'((bb1 ? 20'h4000 : 20'h6000)+{6'd0,s16[13:0]});
   end
   default: a52_off={4'd0,16'(s16-16'h4000)};
  endcase
  if(a52_addr[24:20]==5'b00111) begin
   a52_rom=1'b0;
   a52_ff=a52_addr[24:14]!=11'b00111000001;
  end
 end

 // ---------------- loader, cache requests and ticks ----------------
 wire a52_hold=mine_a52 && a52_busy && !sysin_ack && a52_left==2'd1 && !a52_got;
 wire fire_next=owed_left && !paused && !dec_fire &&
                (!mine_a78 || state!=S_RUN || (settled && a78_rom_ok)) &&
                (!mine_a52 || !a52_hold);
 always @(posedge clk) begin
  if(!paused) acc<=acc_next[31:0];
  if(paused) owed<=0;
  else owed<=owed+((due && owed!=6'h3f) ? 6'd1 : 6'd0)-(fire ? 6'd1 : 6'd0);
  dec_fire<=fire_next;
  since<=fire ? 3'd0 : since==3'd7 ? 3'd7 : since+1'b1;
 end

 always @(posedge clk) begin
  info_we<=0;
  if(!reset_n) begin
   state<=S_INFO; offset<=0; rd_r<=0; pending<=0; bad_image<=0; reset_ticks<=0;
   a52_busy<=0; a52_got<=0; sysin_ack<=0;
  end else begin
   if(fetched) begin rd_r<=0; pending<=0; end
   case(state)
   S_INFO: begin
    if(info_we) info_v[8*info_wa+:8]<=info_wd;
    if(offset!=5'd16) begin
     if(!pending && !rd_r) begin addr_r<={19'd0,offset}; rd_r<=1; pending<=1; end
     else if(fetched) begin info_we<=1; info_wa<=offset[3:0]; info_wd<=rom_data; offset<=offset+1'b1; end
    end else if(!info_we) begin
     offset<=0; system<=info[8][1:0]; pal<=info[8]==8'd1 && info[13][0];
     if(info[0]==8'h41 && info[1]==8'h54 && info[2]==8'h52 && info[3]==8'h31 && file_size!=0 &&
        (info[8]==8'd1 ? file_size<=32'h100080 && (!info[9][0] || file_size>32'd128) :
         info[8]==8'd2 ? file_size<=32'h80000 && a52_type_ok : 1'b0))
      begin settle_n<=0; state<=S_SETTLE; end
     else state<=S_BAD;
    end
   end
   S_SETTLE: begin settle_n<=settle_n+1'b1; if(settle_n==2'd3) state<=S_RESET; end
   S_RESET, S_RUN: begin
    // 256 ticks in reset (the reset input follows on a tick edge)
    if(state==S_RESET) begin
     if(fire) reset_ticks<=reset_ticks+1'b1;
     if(reset_ticks[8]) state<=S_RUN;
    end
    // 5200: a request seen (settled) is fetched now and answered A52_LAT ticks later
    if(mine_a52) begin
     if(fire) begin
      if(sysin_ack) begin sysin_ack<=0; a52_busy<=0; a52_got<=0; end
      else if(a52_busy) begin
       if(a52_left==2'd1) begin sysin_ack<=1; sysin_mem<=a52_byte; end
       a52_left<=a52_left-1'b1;
      end
     end
     // (when a tick falls on this edge it is the first of the A52_LAT)
     if(sample && a52_req && !a52_busy && state==S_RUN) begin
      a52_busy<=1; a52_left<=fire ? A52_LAT-2'd1 : A52_LAT; a52_got<=a52_ff;
      a52_byte<=8'hff;
      if(!a52_ff) begin addr_r<=a52_rom ? FILE_BASE+{4'd0,a52_off} : BIOS_BASE+{13'd0,a52_addr[10:0]}; rd_r<=1; pending<=1; end
     end
     if(fetched && a52_busy) begin a52_byte<=rom_data; a52_got<=1; end
    end
   end
   default: begin rd_r<=0; bad_image<=1; end
   endcase
   if(state!=S_RUN) begin a52_busy<=0; a52_got<=0; sysin_ack<=0; end
  end
 end

 // ---------------- controls ----------------
 // A combination of Select or Start must be held 30 ms before it counts, so
 // that pressing two buttons together never shows the console the first one
 // alone for a moment (a 7800 Reset would restart the game).
 reg [7:0] b_now=0; reg [2:0] ss_stable=0, ss_last=0; reg [20:0] ss_t=0;
 reg sel_used=0; reg sel_was=0; reg [22:0] pause_t=0;
 always @(posedge clk) begin
  b_now<=buttons;
  ss_last<={b_now[7:6],b_now[4]};
  if({b_now[7:6],b_now[4]}!=ss_last) ss_t<=0;
  else if(ss_t!=21'h1fffff) ss_t<=ss_t+1'b1;
  if(ss_t==21'd2000000) ss_stable<=ss_last;
  // 5200: Select pressed and released alone is the Pause key (~100 ms)
  sel_was<=ss_stable[1];
  if(ss_stable[1] && |{b_now[5:0],b_now[7]}) sel_used<=1;
  // Select let go because the buttons were hidden is no Pause: Menu+Select is
  // the save shortcut, and Select often goes down first (2026-12-27).
  if(buttons_hidden) sel_used<=1;
  if(pause_t!=0) pause_t<=pause_t-1'b1;
  if(sel_was && !ss_stable[1]) begin if(!sel_used) pause_t<=23'd6710886; sel_used<=0; end
  if(!sel_was && ss_stable[1]) sel_used<=0;
 end
 // 7800: Start is the console's Reset switch, Select its Select switch,
 // Select+A its Pause switch (never Select+Start: the menu's).
 wire st=ss_stable[2], se=ss_stable[1], sa=ss_stable[0];
 always @(posedge clk) if(fire || !ticking) begin
  sysin_reset<=state!=S_RUN;
  sysin_joy<={b_now[5],b_now[4] && !b_now[6],b_now[3],b_now[2],b_now[1],b_now[0]};
  sysin_sw<={se && sa, se && !sa, st && !se};
  if(se) begin
   // Select held: up 1, right 2, down 3, left 4, A *, B #, Start reset
   sysin_k<=21'd0;
   sysin_k[12]<=b_now[0]; sysin_k[13]<=b_now[3]; sysin_k[14]<=b_now[1]; sysin_k[15]<=b_now[2];
   sysin_k[6]<=b_now[4]; sysin_k[7]<=b_now[5]; sysin_k[10]<=b_now[7];
  end else begin
   sysin_k<=21'd0;
   sysin_k[0]<=b_now[3]; sysin_k[1]<=b_now[2]; sysin_k[2]<=b_now[1]; sysin_k[3]<=b_now[0];
   sysin_k[4]<=b_now[4]; sysin_k[5]<=b_now[5]; sysin_k[8]<=b_now[7]; sysin_k[9]<=pause_t!=0;
  end
 end

 // ---------------- video ----------------
 // Outputs change on a tick; they are taken two clocks later (cap_now).
 wire cap_now=sample;
 reg cap_d=0, cap_pix=0, cap_hb=1, cap_vb=1, cap_vs=0; reg [7:0] cap_c=0;
 reg [15:0] cap_al=0, cap_ar=0;
 always @(posedge clk) begin
  cap_d<=0;
  if(cap_now && running) begin
   cap_d<=1;
   if(mine_a78) begin cap_pix<=a78_pix; cap_c<=a78_yc; cap_hb<=a78_hb; cap_vb<=a78_vb; cap_vs<=a78_vs; cap_al<=a78_al; cap_ar<=a78_ar; end
   else begin cap_pix<=a52_pix; cap_c<=a52_col; cap_hb<=a52_hb; cap_vb<=a52_vb; cap_vs<=a52_vs; cap_al<=a52_al; cap_ar<=a52_ar; end
  end
 end
 // The picture: X0.. 320 source pixels across (pairs make 160), and H lines from Y0 down,
 // H/144 lines per panel row (one or two). Where two lines share a row the
 // first is drawn, then the second replaces it at each pixel where the first
 // only repeated the line above it, so a one-line detail shows on either line
 // (as the mini core's 2600 picture).
 // Of a pair that differs, the pixel kept is the one that differs from the pixel
 // to its left, so 320-mode text survives whether it is lighter or darker than
 // what is behind it; when that doesn't decide, the brighter. Keeping only the
 // brighter broke dark text on a light background into dots (Pole Position II's
 // score and lap times on its sky, 2026-12-28).
 wire [8:0] X0=mine_a78 ? 9'd0 : 9'd16;
 wire [8:0] Y0=mine_a78 ? (pal ? 9'd1 : 9'd0) : 9'd24;
 wire [8:0] H=mine_a78 ? (pal ? 9'd272 : 9'd224) : 9'd192;
 reg hb_d=1, vb_d=1, line_any=0, frame_on=0;
 reg [9:0] sx=0; reg [8:0] sy=0, ly=0; reg [8:0] vacc=0; reg [7:0] row=0; reg second=0;
 reg [7:0] p0=0, pl=0;     // the pair's first pixel; the pixel before it
 reg [7:0] lb[0:1023];
 reg lb_we=0; reg [9:0] lb_wa=0, lb_ra=0; reg [7:0] lb_wd=0, lb_q=0;
 always @(posedge clk) begin
  if(lb_we) lb[lb_wa]<=lb_wd;
  lb_q<=lb[lb_ra];
 end
 reg [1:0] m=0; reg [7:0] m1=0, mx=0, my=0, mc=0;
 wire [9:0] px=sx-{1'b0,X0};
 wire [7:0] pc=p0==cap_c ? p0 : p0==pl ? cap_c : cap_c==pl ? p0 :
               p0[3:0]>=cap_c[3:0] ? p0 : cap_c;
 wire in_rows=frame_on && sy>=Y0 && sy<Y0+H;
 always @(posedge clk) begin
  pix_we<=0; lb_we<=0;
  if(!running) begin frame_on<=0; m<=0; end
  if(cap_d) begin
   hb_d<=cap_hb; vb_d<=cap_vb;
   // a frame: from the end of vertical blank
   if(cap_vb && !vb_d) frame_on<=0;
   if(!cap_vb && vb_d) begin frame_on<=1; sy<=0; ly<=0; vacc<=0; row<=0; second<=0; line_any<=0; end
   // a line: from the end of horizontal blank; the line count moves at its start
   if(!cap_hb && hb_d) begin
    sx<=0;
    if(line_any) begin
     sy<=sy+1'b1;
     if(in_rows) begin
      ly<=ly+1'b1;
      if({1'b0,vacc}+10'd144>={1'b0,H}) begin vacc<=9'({1'b0,vacc}+10'd144-{1'b0,H}); row<=row+1'b1; second<=0; end
      else begin vacc<=vacc+9'd144; second<=1; end
     end
    end
    line_any<=1;
   end
   if(cap_pix && !cap_hb && !cap_vb) begin
    sx<=sx+1'b1;
    if(sx>={1'b0,X0} && px<10'd320 && in_rows && row<8'd144) begin
     if(!px[0]) begin p0<=cap_c; if(px==10'd0) pl<=cap_c; end
     else begin
      pl<=cap_c;
      lb_we<=1; lb_wa<={ly[1:0],px[8:1]}; lb_wd<=pc;
      if(!second) begin pix_we<=1; pix_x<=px[8:1]; pix_y<=row; pix_c<=pc; end
      else begin m<=2'd1; lb_ra<={ly[1:0]-2'd1,px[8:1]}; mx<=px[8:1]; my<=row; mc<=pc; end
     end
    end
   end
  end
  // second line of a row, continued: the first line's pixel, the one above it, then the decision
  case(m)
   2'd1: begin lb_ra<={lb_ra[9:8]-2'd1,mx}; m<=2'd2; end
   2'd2: begin m1<=lb_q; m<=2'd3; end
   2'd3: begin m<=2'd0; if(lb_q==m1) begin pix_we<=1; pix_x<=mx; pix_y<=my; pix_c<=mc; end end
   default: ;
  endcase
 end

 // ---------------- audio ----------------
 // The filter after this takes signed 16-bit. The 7800 mix is unsigned (halved
 // into the positive range); the 5200's pokey_mixer_simple is already signed and
 // quartered (+-8K), so it passes as is: halving it as unsigned turned every
 // negative sample into a large positive one (crunchy sound, 2026-12-27).
 always @(posedge clk) begin
  audio_l<=!running ? 16'd0 : mine_a52 ? cap_al : {1'b0,cap_al[15:1]};
  audio_r<=!running ? 16'd0 : mine_a52 ? cap_ar : {1'b0,cap_ar[15:1]};
 end
`ifdef ATARI_DEBUG
 reg [31:0] q_n=0, q_settled=0, q_req=0, q_busy=0, q_ack=0, q_quiet=0;
 always @(posedge clk) if(ss_wait) begin
  q_n<=q_n+1; q_settled<=q_settled+(settled?1:0); q_req<=q_req+(a52_req?1:0);
  q_busy<=q_busy+(a52_busy?1:0); q_ack<=q_ack+(sysin_ack?1:0); q_quiet<=q_quiet+(quiet?1:0);
  if(q_n[15:0]==16'hffff) $display("ss_wait %0d clocks: settled %0d req %0d busy %0d ack %0d quiet %0d stopped %0d frozen %0d paused %0d quiesce %0d state %0d",
   q_n, q_settled, q_req, q_busy, q_ack, q_quiet, stopped, frozen, paused, quiesce, state);
 end
`endif
`ifdef ATARI_DEBUG
 // simulation: one line per system frame
 integer d_ticks=0, d_pix=0, d_lit=0, d_lines=0, d_rom=0, d_wait=0, d_frames=0, d_we=0, d_req=0, d_bios=0, d_cart=0, d_ff=0, d_nmi=0, d_irq=0;
 reg [24:0] d_last=0; integer d_total=0, d_tr=0, d_pen=0, d_pdump=0; reg d_tr_on=0;
`ifndef ATARI_TRACE_FROM
`define ATARI_TRACE_FROM 100
`endif
`ifdef ATARI_TRACE
 wire d_trace=1;
`else
 wire d_trace=0;
`endif
 always @(posedge clk) begin
  if(fire) d_ticks<=d_ticks+1;
  if(r78_read && rom_ready && !fire) d_rom<=d_rom+1;
  if(owed>6'd2) d_wait<=d_wait+1;
  if(pix_we) d_we<=d_we+1;
  if(mine_a52 && sample && a52_req && !a52_busy && state==S_RUN) begin
   d_req<=d_req+1; d_last<=a52_addr;
   if(a52_addr==25'h704FFA) d_nmi<=d_nmi+1;
   if(a52_addr==25'h000B1D7 || a52_addr==25'h000B1F0) $display("  potcopy frame %0d", d_frames);
   if(a52_addr==25'h000BAE0) $display("  centre-read frame %0d", d_frames);
   if(a52_addr==25'h000BABA) $display("  stick-off frame %0d", d_frames);
   if(a52_addr==25'h000BB09) $display("  stick-on frame %0d", d_frames);
   if(a52_addr==25'h704FFE) d_irq<=d_irq+1;
   if(d_total<600 || (d_tr_on && d_tr<800)) $display("req %0d: addr %h ff %0d rom %0d off %h", d_total, a52_addr, a52_ff, a52_rom, a52_off);
   // ATARI_TRACE: also trace 800 requests from the first cartridge read after frame 100
   if(d_tr_on) d_tr<=d_tr+1; else if(d_trace && a52_rom && d_frames>=`ATARI_TRACE_FROM) d_tr_on<=1;
  if(d_tr_on && d_tr<800 && sysin_ack && fire) $display("  ack %h", sysin_mem);
   d_total<=d_total+1;
   if(a52_ff) d_ff<=d_ff+1; else if(a52_rom) d_cart<=d_cart+1; else d_bios<=d_bios+1;
  end
`ifdef ATARI_POTDEBUG   // netlist net names: recheck after build_netlists.sh a52
  if(mine_a52 && a52.n27) d_pen<=d_pen+1;
  if(mine_a52 && a52.n26 && !a52.n25) d_pdump<=d_pdump+1;
`endif
  if(cap_d && cap_pix && !cap_hb && !cap_vb) begin d_pix<=d_pix+1; if(cap_c!=0) d_lit<=d_lit+1; end
  if(cap_d && !cap_hb && hb_d) d_lines<=d_lines+1;
  if(cap_d && cap_vb && !vb_d) begin
   d_frames<=d_frames+1;
`ifdef ATARI_POTDEBUG
   if(d_frames<400 && mine_a52) $display("potsig: consol %b skctl2 %b en_cycles %0d dump_cycles %0d", {a52.n27,a52.n3,a52.n4}, a52.n25, d_pen, d_pdump);
   d_pen<=0; d_pdump<=0;
   if(d_frames<400 && mine_a52) $display("pots: pot0 %0d pot1 %0d", {a52.n1609,a52.n3368,a52.n3468,a52.n1728,a52.n3550,a52.n1646,a52.n3494,a52.n3561}, {a52.n1610,a52.n3459,a52.n3471,a52.n1729,a52.n3551,a52.n1647,a52.n3495,a52.n3564});
`endif
   if(d_frames<400) $display("frame %0d: ticks %0d lines %0d pix %0d lit %0d we %0d rom %0d owed>2 %0d state %0d req %0d bios %0d cart %0d ff %0d nmi %0d irq %0d last %h", d_frames, d_ticks, d_lines, d_pix, d_lit, d_we, d_rom, d_wait, state, d_req, d_bios, d_cart, d_ff, d_nmi, d_irq, d_last);
   d_ticks<=0; d_pix<=0; d_lit<=0; d_lines<=0; d_rom<=0; d_wait<=0; d_we<=0; d_req<=0; d_bios<=0; d_cart<=0; d_ff<=0; d_nmi<=0; d_irq<=0;
  end
 end
`endif
endmodule
