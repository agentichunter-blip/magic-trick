// Mini core: Atari 2600, Arduboy and CHIP-8 / SUPER-CHIP on the
// Chromatic's 67.108864 MHz xclk, one system at a time (chosen by the info
// block). Each system is a scanned netlist (generated/*_ss.v, from
// tools/scanify.py) that runs only on clock edges with its ss_ce, which gives
// every system exact save states (board-rtl/mini_ss_adapter.sv).
//
// The MCU stages one image in PSRAM, read through the ROM cache (byte offsets):
//   0x0000  info block: bytes 0-3 = 'M','N','C','1'
//           4-7   file size in bytes (little endian)
//           8     system: 1 Atari 2600, 3 CHIP-8, 4 Arduboy (2 was the Watara
//                 Supervision, no longer here: refused)
//           9     2600: bank scheme (force_bs, a26-rtl/A2601top.vhd) in bits
//                 3:0, bit 4 PAL, bit 5 Superchip RAM
//           10    2600 switches: bit 0 left difficulty A, bit 1 right
//                 difficulty A, bit 2 black and white
//           11-12 CHIP-8 instructions per frame (0 = 1)
//           13    CHIP-8 quirks: bit 0 shift, 1 load/store, 2 jump, 3 logic,
//                 4 clip, 5 vblank (c8-rtl/c8_sys.v)
//           14-21 CHIP-8 key for up, down, left, right, A, B, Select, Start
//                 (0-15; bit 7 set = none)
//           22-29 colours 0-3, BGR555 little endian (CHIP-8 background,
//                 foreground; Arduboy pixel off, pixel on)
//   0x1000  the game file as it is on the SD card (Arduboy: the program
//           flash as a binary, converted from .hex by the MCU)
// CHIP-8 programs are copied into the machine's RAM at reset, after the fonts
// (board-rtl/mini_c8_font.hex), and Arduboy programs into its 32 KB flash; the
// 2600 reads its cartridge from PSRAM on demand. Clock enables are fractional
// dividers (2600 colour clock 3.579545 MHz = 229090880/2^32 of xclk, Arduboy
// 16 MHz = 15625/65536); a 2600 tick that needs a ROM byte waits until the
// cache has it and is then made up, so the average rate stays exact.
//
// Timing: the systems were written for slow clocks, so their logic is deep.
// Two ticks are at least GAP xclk apart (2600 4, Arduboy 4, CHIP-8 1) and
// every path that starts in a system is a GAP-cycle multicycle path
// (src/board/evt1_x2/mini_board.sdc). Board logic therefore looks at system
// outputs only when they have settled: the tick decision (dec_*) SETTLE
// clocks after a tick, the video/audio capture (cap_*) GAP clocks after it.
// What the board gives a system (ROM byte, buttons, reset, loader bytes)
// changes at least two clocks before the tick that uses it. The Arduboy's data
// RAM works on the falling clock edge: it has its own enable (ab_cef) two
// clocks after each tick, so its paths have 2 clocks each way.
module mini_board_core(
 input clk, reset_n, quiesce,
 input [7:0] buttons, // up, down, left, right, A, B, select, start (1 = pressed)
 // ROM cache port
 output reg rom_read=0, output reg [23:0] rom_address=0,
 input [7:0] rom_data, input rom_ready,
 // video (board-rtl/mini_video_bridge.sv)
 output reg pix_we=0, output reg [7:0] pix_x=0, output reg [7:0] pix_y=0, output reg [7:0] pix_c=0,
 output reg [1:0] system=0, output [59:0] colors,
 input frame_go,                       // the bridge starts a live panel frame
 output running,
 output reg [15:0] audio_l=0, audio_r=0,
 output reg bad_image=0,
 // save states (lynx_state_engine.sv)
 input save_req, load_req, output state_loaded, output state_busy,
 output [63:0] ss_din, input [63:0] ss_dout, output [25:0] ss_adr,
 output ss_rnw, output ss_ena, input ss_done
);
 localparam [23:0] FILE_BASE=24'h001000;
 localparam [1:0] A26=2'd1, AB=2'd2, C8=2'd3;   // info byte 8: 1, 4, 3

 // ---------------- loader ----------------
 localparam [2:0] S_INFO=0, S_C8LOAD=1, S_RESET=2, S_RUN=3, S_BAD=4, S_SETTLE=5, S_ABLOAD=6;
 reg [2:0] state=S_INFO, after_settle=S_RESET;
 reg [1:0] settle_n=0;   // S_SETTLE: system and the info bytes are steady before anything ticks (SDC)
 reg [15:0] offset=0;
 // the info block as one vector (info_v_* in the SDC; an array gets names it cannot match),
 // read as info[n]
 reg [239:0] info_v=0;
 wire [7:0] info[0:29];
 genvar gi;
 generate for(gi=0;gi<30;gi=gi+1) begin : info_bytes assign info[gi]=info_v[8*gi+:8]; end endgenerate
 // a fetched info byte is stored a clock later (rom_ready is a deep path)
 reg info_we=0; reg [4:0] info_wa=0; reg [7:0] info_wd=0;
 wire [31:0] file_size={info[7],info[6],info[5],info[4]};
 reg [7:0] font[0:511];
 initial $readmemh("mini_c8_font.hex", font);
 reg pending=0;
 wire fetched=pending && rom_ready;
 reg c8_load_we=0; reg [12:0] c8_load_addr=0; reg [7:0] c8_load_data=0;
 reg [13:0] reset_ticks=0; reg c8_restart=0;
 // Arduboy: 0 pixel off, 1 pixel on (both as the display's on/invert/all-on
 // commands make them), 2 the border (colour 0)
 wire [14:0] col0={info[23][6:0],info[22]}, col1={info[25][6:0],info[24]};
 reg cap_ab_on=0, cap_ab_inv=0, cap_ab_allon=0;
 wire [14:0] ab_off=!cap_ab_on ? 15'd0 : (cap_ab_allon || cap_ab_inv) ? col1 : col0;
 wire [14:0] ab_lit=!cap_ab_on ? 15'd0 : (cap_ab_allon || !cap_ab_inv) ? col1 : col0;
 assign colors=system==AB ? {15'd0,col0,ab_lit,ab_off} :
               {info[29][6:0],info[28],info[27][6:0],info[26],col1,col0};
 assign running=state==S_RUN && reset_n;

 // ---------------- the systems ----------------
 // clock enables
 reg [31:0] a26_acc=0; reg [15:0] ab_acc=0;
 wire [32:0] a26_next={1'b0,a26_acc}+33'd229090880;
 wire [16:0] ab_next={1'b0,ab_acc}+17'd15625;
 wire due=system==A26 ? a26_next[32] : system==AB ? ab_next[16] : 1'b1;
 reg [3:0] owed=0;
 wire frozen;                 // the save-state adapter owns the system
 wire ticking=state==S_C8LOAD || state==S_ABLOAD || state==S_RESET || state==S_RUN;
 wire paused=quiesce || frozen || !ticking;
 // GAP: fewest xclk between ticks. SETTLE: clocks after a tick before the
 // ROM address and rom_read are looked at (see the SDC for both).
 wire [2:0] gap=system==C8 ? 3'd1 : 3'd4;
 wire [2:0] settle=system==A26 ? 3'd4 : 3'd1;
 reg dec_fire=0;              // the clock enable: a tick on the next edge
 reg [2:0] since=3'd7;        // edges since the last tick (saturates)
 // ROM byte for the next tick
 wire [15:0] a26_rom_a;
 wire [19:0] need_addr={4'd0,a26_rom_a};
 wire need_rom=system==A26;
 reg [7:0] rom_byte=8'hff; reg [19:0] rom_byte_addr=0; reg rom_byte_valid=0, rom_byte_old=0;
 reg [19:0] req_addr=0;
 // system outputs may be used on this edge (settled since the last tick)
 wire settled=!dec_fire && {1'b0,since}>={1'b0,settle}-4'd1;
 wire rom_ok=!need_rom || (rom_byte_valid && rom_byte_old && rom_byte_addr==need_addr);
 wire gap_ok=gap==3'd1 ? 1'b1 : (!dec_fire && {1'b0,since}+4'd2>={1'b0,gap});
 wire owed_left=owed>(dec_fire ? 4'd1 : 4'd0);
 wire fire_next=owed_left && !paused && state!=S_INFO && gap_ok && (system!=A26 || (settled && rom_ok));
 wire fire=dec_fire;
 wire a26_ce=fire && system==A26, ab_ce=fire && system==AB, c8_ce=fire && system==C8;
 // the Arduboy's falling-edge RAM: two clocks after every tick (also one just before a freeze)
 wire ab_cef=system==AB && since==3'd1;
 always @(posedge clk) begin
  if(!paused) begin a26_acc<=a26_next[31:0]; ab_acc<=ab_next[15:0]; end
  // a tick that waits for the ROM is owed, and made up afterwards
  if(paused) owed<=0;
  else owed<=owed+((due && owed!=4'hf) ? 4'd1 : 4'd0)-(fire ? 4'd1 : 4'd0);
  dec_fire<=fire_next;
  since<=fire ? 3'd0 : since==3'd7 ? 3'd7 : since+1'b1;
 end
 // reset, buttons and the ADC noise change only on a tick edge, so they are steady for GAP clocks
 reg sysin_reset=1; reg [7:0] sysin_btn=0; reg [7:0] sysin_noise=0;
 reg [7:0] noise_count=0;
 always @(posedge clk) noise_count<=noise_count+8'd97;
 always @(posedge clk) if(fire || !ticking) begin
  sysin_reset<=state!=S_RUN; sysin_btn<=buttons; sysin_noise<=noise_count;
 end
 wire sys_reset=sysin_reset;
 wire b_up=sysin_btn[0], b_down=sysin_btn[1], b_left=sysin_btn[2], b_right=sysin_btn[3];
 wire b_a=sysin_btn[4], b_b=sysin_btn[5], b_sel=sysin_btn[6], b_start=sysin_btn[7];
 reg [15:0] c8_keys;
 integer k;
 always @* begin
  c8_keys=0;
  for(k=0;k<8;k=k+1) if(sysin_btn[k] && !info[14+k][7]) c8_keys[info[14+k][3:0]]=1'b1;
 end
 // scan ports, shared: only the running system's are connected
 wire ss_run, ss_scan, ss_in, ss_hold_set, ss_ram_own, ss_ram_we, ss_ram_ce;
 wire [7:0] ss_ram_idx; wire [13:0] ss_ram_ad; wire [31:0] ss_ram_di;
 wire a26_out, ab_out, c8_out; wire [31:0] a26_ram_do, ab_ram_do, c8_ram_do;
 wire mine_a26=system==A26, mine_ab=system==AB, mine_c8=system==C8;

 wire [3:0] aud0, aud1; wire a26_vs, a26_hs, a26_hb, a26_vb; wire [6:0] colu;
 a26_sys_ss a26(.clk(clk), .reset(sys_reset || !mine_a26),
  .joy_n(~{b_a || b_b, b_up, b_down, b_left, b_right}), .p_start(!b_start), .p_select(!b_sel),
  .p_color(!info[10][2]), .p_dif(info[10][1:0]), .pal(info[9][4]), .sc(info[9][5]), .force_bs(info[9][3:0]),
  .rom_size(file_size[16:0]), .rom_a(a26_rom_a), .rom_do(rom_byte),
  .aud0(aud0), .aud1(aud1), .vsync(a26_vs), .hsync(a26_hs), .hblank(a26_hb), .vblank(a26_vb), .colu(colu),
  .ss_ce(a26_ce), .ss_run(mine_a26 ? ss_run : 1'b1), .ss_scan(mine_a26 && ss_scan), .ss_in(ss_in), .ss_out(a26_out),
  .ss_hold_set(mine_a26 && ss_hold_set), .ss_ram_own(mine_a26 && ss_ram_own), .ss_ram_idx(ss_ram_idx),
  .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce), .ss_ram_do(a26_ram_do));

 // Arduboy (ab-rtl/ab_sys.v): program flash loaded through load_* in S_ABLOAD
 reg ab_load_we=0; reg [14:0] ab_load_addr=0; reg [7:0] ab_load_data=0;
 wire ab_we, ab_frame, ab_flip, ab_on, ab_inv, ab_allon, ab_spk_a, ab_spk_b;
 wire [6:0] ab_x; wire [2:0] ab_page; wire [7:0] ab_byte;
 ab_sys_ss ab(.clk(clk), .reset(sys_reset || !mine_ab),
  .btn({b_b, b_a, b_right, b_left, b_down, b_up}), .noise(sysin_noise),
  .load_we(ab_load_we), .load_addr(ab_load_addr), .load_data(ab_load_data),
  .oled_we(ab_we), .oled_frame(ab_frame), .oled_x(ab_x), .oled_page(ab_page), .oled_byte(ab_byte),
  .oled_flip_y(ab_flip), .oled_on(ab_on), .oled_inv(ab_inv), .oled_allon(ab_allon), .spk_a(ab_spk_a), .spk_b(ab_spk_b),
  .ss_ce(ab_ce), .ss_cef(ab_cef), .ss_run(mine_ab ? ss_run : 1'b1), .ss_scan(mine_ab && ss_scan), .ss_in(ss_in), .ss_out(ab_out),
  .ss_hold_set(mine_ab && ss_hold_set), .ss_ram_own(mine_ab && ss_ram_own), .ss_ram_idx(ss_ram_idx),
  .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce), .ss_ram_do(ab_ram_do));

 wire [8:0] c8_vid_addr; wire [15:0] c8_vid_data; wire c8_hires, c8_beep, c8_frame, c8_halted;
 c8_sys_ss c8(.clk(clk), .reset(sys_reset || !mine_c8), .keys(c8_keys),
  .ipf({info[12],info[11]}), .q_shift(info[13][0]), .q_loadstore(info[13][1]), .q_jump(info[13][2]),
  .q_logic(info[13][3]), .q_clip(info[13][4]), .q_vblank(info[13][5]),
  .load_we(c8_load_we), .load_addr(c8_load_addr), .load_data(c8_load_data),
  .vid_addr(c8_vid_addr), .vid_data(c8_vid_data), .hires(c8_hires), .beep(c8_beep), .halted(c8_halted), .frame_tick(c8_frame),
  .ss_ce(c8_ce), .ss_run(mine_c8 ? ss_run : 1'b1), .ss_scan(mine_c8 && ss_scan), .ss_in(ss_in), .ss_out(c8_out),
  .ss_hold_set(mine_c8 && ss_hold_set), .ss_ram_own(mine_c8 && ss_ram_own), .ss_ram_idx(ss_ram_idx),
  .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce), .ss_ram_do(c8_ram_do));

 mini_ss_adapter ss(.clk(clk), .reset(!reset_n || state!=S_RUN), .system(system),
  .save_req(save_req), .load_req(load_req), .state_loaded(state_loaded), .state_busy(state_busy),
  .ss_din(ss_din), .ss_dout(ss_dout), .ss_adr(ss_adr), .ss_rnw(ss_rnw), .ss_ena(ss_ena), .ss_done(ss_done),
  .frozen(frozen), .ss_run(ss_run), .ss_scan(ss_scan), .ss_in(ss_in), .ss_hold_set(ss_hold_set),
  .ss_ram_own(ss_ram_own), .ss_ram_idx(ss_ram_idx), .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di),
  .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce),
  .ss_out(mine_a26 ? a26_out : mine_ab ? ab_out : c8_out),
  .ss_ram_do(mine_a26 ? a26_ram_do : mine_ab ? ab_ram_do : c8_ram_do));

 // ---------------- loader and ROM reads ----------------
 wire [23:0] info_pos={8'd0,offset};
 reg ab_byte_ready=0; reg [7:0] ab_byte_buf=0;
 always @(posedge clk) begin
  c8_load_we<=0; info_we<=0;
  if(!reset_n) begin
   state<=S_INFO; offset<=0; rom_read<=0; pending<=0; bad_image<=0; rom_byte_valid<=0; reset_ticks<=0; c8_restart<=0;
   ab_load_we<=0; ab_byte_ready<=0;
  end else begin
   if(fetched) begin rom_read<=0; pending<=0; end
   case(state)
   S_INFO: begin
    if(info_we) info_v[8*info_wa+:8]<=info_wd;
    if(offset!=16'd30) begin
     if(!pending && !rom_read) begin rom_address<=info_pos; rom_read<=1; pending<=1; end
     else if(fetched) begin info_we<=1; info_wa<=offset[4:0]; info_wd<=rom_data; offset<=offset+1'b1; end
    end else if(!info_we) begin
      // all 30 bytes stored
      offset<=0; system<=info[8]==8'd4 ? AB : info[8][1:0];
      ab_byte_ready<=0; ab_load_we<=0;
      if(info[0]==8'h4d && info[1]==8'h4e && info[2]==8'h43 && info[3]==8'h31 && file_size!=0 &&
         (info[8]==8'd1 ? file_size<=32'h10000 : info[8]==8'd4 ? file_size<=32'h8000 :
          info[8]==8'd3 ? file_size<=32'hE00 : 1'b0))
       begin after_settle<=info[8]==8'd3 ? S_C8LOAD : info[8]==8'd4 ? S_ABLOAD : S_RESET; settle_n<=0; state<=S_SETTLE; end
      else state<=S_BAD;
    end
   end
   S_SETTLE: begin settle_n<=settle_n+1'b1; if(settle_n==2'd3) state<=after_settle; end
   S_C8LOAD: begin
    // 0x000-0x1FF fonts, 0x200.. the program, then zeros up to the flag registers
    if(offset>=16'h200 && {16'd0,offset}<file_size+32'h200) begin   // a program byte
     if(!pending && !rom_read) begin rom_address<=FILE_BASE+{8'd0,offset}-24'h200; rom_read<=1; pending<=1; end
     else if(fetched) begin c8_load_we<=1; c8_load_addr<=offset[12:0]; c8_load_data<=rom_data; offset<=offset+1'b1; end
    end else if(c8_ce) begin
     // one write per system clock (the RAM's write port runs on ss_ce)
     c8_load_we<=1; c8_load_addr<=offset[12:0]; c8_load_data<=offset<16'h200 ? font[offset[8:0]] : 8'h00;
     offset<=offset+1'b1;
     if(offset==(c8_restart ? 16'h102f : 16'h103f)) begin offset<=0; state<=S_RESET; end
    end
   end
   S_ABLOAD: begin
    // the 32 KB program flash: the file, then 0xFF (erased). A byte is fetched into
    // ab_byte_buf, then handed to the system on a tick edge (steady for GAP clocks)
    if({16'd0,offset}<file_size) begin
     if(!ab_byte_ready && !pending && !rom_read) begin rom_address<=FILE_BASE+{8'd0,offset}; rom_read<=1; pending<=1; end
     else if(fetched) begin ab_byte_buf<=rom_data; ab_byte_ready<=1; end
    end
    if(ab_ce) begin
     // the system has taken this tick's write: hand over the next byte
     ab_load_we<=0;
     if(offset==16'h8000) begin offset<=0; state<=S_RESET; end
     else if({16'd0,offset}>=file_size || ab_byte_ready) begin
      ab_load_we<=1; ab_load_addr<=offset[14:0]; ab_load_data<={16'd0,offset}>=file_size ? 8'hff : ab_byte_buf;
      ab_byte_ready<=0; offset<=offset+1'b1;
     end
    end
   end
   S_RESET, S_RUN: begin
    // 256 system ticks in reset (the reset input follows on a tick edge); the
    // Arduboy 8192, for its data RAM to clear (one byte per tick)
    if(state==S_RESET) begin
     if(fire) reset_ticks<=reset_ticks+1'b1;
     if(system==AB ? reset_ticks[13] : reset_ticks[8]) state<=S_RUN;
    end
    // A SUPER-CHIP game that exits (00FD: on the HP-48, back to the calculator; Ant
    // does it after the last life) starts again: loaded afresh as at power-on, but
    // the flag registers (0x1030-0x103F, FX75/FX85) kept, as the calculator kept
    // them. Not while a state is saved or loaded.
    if(state==S_RUN && system==C8 && c8_halted && ss_run && !ss_scan && !frozen) begin
     offset<=0; reset_ticks<=0; c8_restart<=1; state<=S_C8LOAD;
    end
    rom_byte_old<=rom_byte_valid;
    if(system!=C8 && settled && need_rom && !(rom_byte_valid && rom_byte_addr==need_addr) && !pending && !rom_read) begin
     rom_address<=FILE_BASE+{4'd0,need_addr}; req_addr<=need_addr; rom_read<=1; pending<=1;
     rom_byte_valid<=0; rom_byte_old<=0;
    end else if(fetched) begin rom_byte<=rom_data; rom_byte_addr<=req_addr; rom_byte_valid<=1; rom_byte_old<=0; end
   end
   default: begin rom_read<=0; bad_image<=1; end
   endcase
  end
 end

 // ---------------- video front ends ----------------
 // Outputs change on a tick; they are taken GAP clocks later (cap_now, at
 // the earliest next tick, which leaves them unchanged on that edge).
 wire cap_now={1'b0,since}=={1'b0,gap}-4'd1;
 reg a26_d=0, ab_d=0;
 reg cap_hs=0, cap_vs=0, cap_hb=1, cap_vb=1; reg [6:0] cap_colu=0, a26_colu_prev=0;
 reg [3:0] cap_aud0=0, cap_aud1=0;
 reg cap_ab_we=0, cap_ab_frame=0, cap_ab_flip=0, cap_spk_a=0, cap_spk_b=0;
 reg [6:0] cap_ab_x=0; reg [2:0] cap_ab_page=0; reg [7:0] cap_ab_byte=0;
 always @(posedge clk) begin
  a26_d<=0; ab_d<=0;
  if(cap_now) begin
   if(system==A26) begin a26_d<=1; cap_hs<=a26_hs; cap_vs<=a26_vs; cap_hb<=a26_hb; cap_vb<=a26_vb;
    // the TIA's colour runs one pixel ahead of its HBLANK: pair each blank
    // sample with the previous tick's colour, or every line starts a pixel late
    // (Combat's 4-pixel walls showed 3 on the left and 5 on the right)
    cap_colu<=a26_colu_prev; a26_colu_prev<=colu;
    cap_aud0<=aud0; cap_aud1<=aud1; end
   // a display write lasts one tick, so each is captured once
   if(system==AB) begin ab_d<=1; cap_ab_we<=ab_we; cap_ab_frame<=ab_frame; cap_ab_flip<=ab_flip; cap_ab_x<=ab_x;
    cap_ab_page<=ab_page; cap_ab_byte<=ab_byte; cap_ab_on<=ab_on; cap_ab_inv<=ab_inv; cap_ab_allon<=ab_allon;
    cap_spk_a<=ab_spk_a; cap_spk_b<=ab_spk_b; end
  end
 end
 // 2600: 160 pixels per line; the 192 lines from the end of VBLANK make 144
 // panel rows, three for every four lines. Lines 0 and 1 of each group get a
 // row each; lines 2 and 3 share one: line 2 is drawn, then each pixel of line
 // 3 replaces it where line 2 only repeated line 1. So a detail one line tall
 // shows on either line (leaving every fourth line out lost rows of score
 // digits: Pitfall's "2000" read "2UUU").
 reg a26_hs_d=0, a26_vs_d=0, a26_started=0, a26_drew=0; reg [8:0] a26_line=0; reg [7:0] a26_x=0;
 reg [6:0] a26_lb[0:511];                  // lines 1 ({0,x}) and 2 ({1,x}) of the group
 reg a26_lb_we=0; reg [8:0] a26_lb_wa=0, a26_lb_ra=0; reg [6:0] a26_lb_wd=0, a26_lb_q=0;
 always @(posedge clk) begin
  if(a26_lb_we) a26_lb[a26_lb_wa]<=a26_lb_wd;
  a26_lb_q<=a26_lb[a26_lb_ra];
 end
 reg [1:0] a26_m=0; reg [6:0] a26_m1=0; reg [7:0] a26_mx=0, a26_my=0, a26_mc=0;
 // Arduboy: each display RAM write (eight pixels down one column) goes to a
 // copy of the display here, 8 pages x 128 bytes in panel orientation (a
 // flipped display's page and bit order reversed). The CHIP-8 scaler below
 // draws it into the bridge's buffer (about 0.65 ms a pass) once per panel
 // frame (frame_go, 60 Hz), as soon as the game hasn't written the display
 // for 120 us (between its frames, each ~1024 writes in ~1.5 ms), or at the
 // latest 2 ms in, which keeps it ahead of the bridge reaching row 32.
 reg ab_clearing=0; reg [7:0] ab_cx=0, ab_cy=0;
 reg [7:0] ab_shadow[0:1023];
 reg [9:0] ab_sh_a=0; reg [7:0] ab_sh_q=0;
 reg ab_sh_we=0; reg [9:0] ab_sh_wa=0; reg [7:0] ab_sh_wd=0;
 always @(posedge clk) begin
  if(ab_sh_we) ab_shadow[ab_sh_wa]<=ab_sh_wd;
  ab_sh_q<=ab_shadow[ab_sh_a];
 end
 function [7:0] rev8(input [7:0] b); rev8={b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7]}; endfunction
 reg ab_want=0; reg [13:0] ab_quiet=0; reg [17:0] ab_wait=0;
 reg [8:0] ab_rd=0; reg [8:0] ab_rd_i1=0, ab_rd_i2=0; reg [2:0] ab_bit1=0, ab_bit2=0;
 // CHIP-8 (and the Arduboy's display copy): the 128x64 picture scaled by 5/4
 // to 160x80 (rows 32-111), each panel pixel the share of it that lit pixels
 // cover, in 16ths.
 localparam [2:0] C_IDLE=0, C_LOAD=1, C_PIX=2;
 reg [2:0] c_state=C_IDLE; reg [7:0] c_row=0, c_col=0; reg [4:0] c_rd=0;
 reg [5:0] ga=0; reg [2:0] gj=0;           // grid row for this panel row; 4r mod 5
 reg [6:0] gc=0; reg [2:0] cj=0;           // grid column; 4c mod 5
 reg [127:0] row_a=0, row_b=0;             // grid rows ga and ga+1, bit 127 = column 0
 reg [8:0] c8_vid_addr_r=0; assign c8_vid_addr=c8_vid_addr_r;
 // framebuffer reads: address registered here, then the block RAM's own register
 reg c_rd_v1=0, c_rd_v2=0; reg [4:0] c_rd_i1=0, c_rd_i2=0;
 wire [2:0] wa=gj>=3'd2 ? 3'd5-gj : 3'd4;  // ga's share of the row in quarters
 wire [2:0] wc=cj>=3'd2 ? 3'd5-cj : 3'd4;
 wire bit_aa=row_a[7'd127-gc], bit_ab=row_a[7'd127-(gc==7'd127 ? gc : gc+1'b1)];
 wire bit_ba=row_b[7'd127-gc], bit_bb=row_b[7'd127-(gc==7'd127 ? gc : gc+1'b1)];
 wire [4:0] lit16=(bit_aa ? wa*wc : 5'd0)+(bit_ab ? wa*(3'd4-wc) : 5'd0)
                 +(bit_ba ? (3'd4-wa)*wc : 5'd0)+(bit_bb ? (3'd4-wa)*(3'd4-wc) : 5'd0);
 always @(posedge clk) begin
  pix_we<=0;
  ab_sh_we<=0;
  a26_lb_we<=0;
  if(!running) begin a26_started<=0; c_state<=C_IDLE; a26_m<=0; end
  // ---- 2600
  if(system==A26 && a26_d) begin
   a26_hs_d<=cap_hs; a26_vs_d<=cap_vs;
   if(cap_vs && !a26_vs_d) begin a26_started<=0; a26_line<=0; a26_drew<=0; end
   else if(cap_hs && !a26_hs_d) begin
    a26_x<=0;
    if(a26_started) a26_line<=a26_line+1'b1;
    else if(!cap_vb) begin a26_started<=1; a26_line<=0; end
   end
   // The picture starts on the first line with VBLANK off, and starts again
   // if VBLANK comes back on before anything was drawn (pixels drawn during
   // VSYNC don't count: sync lines never show). About 275 of 841 games
   // (Pac-Man among them) turn VBLANK off for a moment after VSYNC, and
   // Asteroids leaves it off during VSYNC in every other frame: starting
   // there put row 0 in the blank, never drawn, so the panel never saw a
   // frame start (dark screen). Some games (Escape from the Mindmaster)
   // draw from inside VSYNC, so it can't simply block the start.
   if(a26_started && !a26_drew && cap_vb) a26_started<=0;
   if(!cap_hb && a26_x<8'd160) begin
    a26_x<=a26_x+1'b1;
    if(a26_started && !cap_vb && a26_line<9'd192) begin
     if(!cap_vs) a26_drew<=1;
     if(a26_line[1:0]!=2'd3) begin
      pix_we<=1; pix_x<=a26_x; pix_y<=8'(a26_line-{2'd0,a26_line[8:2]}); pix_c<={info[9][4],cap_colu};
     end
     if(a26_line[1]^a26_line[0]) begin   // lines 1 and 2: keep for line 3
      a26_lb_we<=1; a26_lb_wa<={a26_line[1],a26_x}; a26_lb_wd<=cap_colu;
     end
     if(a26_line[1:0]==2'd3) begin       // line 3: compare lines 1 and 2 here (ticks are 4+ clocks apart)
      a26_m<=2'd1; a26_lb_ra<={1'b0,a26_x}; a26_mx<=a26_x;
      a26_my<=8'(a26_line-{2'd0,a26_line[8:2]}-1'b1); a26_mc<={info[9][4],cap_colu};
     end
    end
   end
  end
  // line 3 pixel, continued: read line 1's pixel, then line 2's, and draw over line 2 where they match
  if(system==A26) case(a26_m)
   2'd1: begin a26_lb_ra<={1'b1,a26_mx}; a26_m<=2'd2; end
   2'd2: begin a26_m1<=a26_lb_q; a26_m<=2'd3; end
   2'd3: begin
    a26_m<=2'd0;
    if(a26_lb_q==a26_m1) begin pix_we<=1; pix_x<=a26_mx; pix_y<=a26_my; pix_c<=a26_mc; end
   end
   default: ;
  endcase
  // ---- Arduboy
  if(system==AB) begin
   if(state==S_ABLOAD && !ab_clearing && ab_cy==8'd0 && ab_cx==8'd0) ab_clearing<=1;
   if(ab_clearing) begin
    // the whole panel to black and the display copy to off while the program loads
    pix_we<=1; pix_x<=ab_cx; pix_y<=ab_cy; pix_c<=8'd17;
    if(ab_cy<8'd8 && ab_cx<8'd128) begin ab_sh_we<=1; ab_sh_wa<={ab_cy[2:0],ab_cx[6:0]}; ab_sh_wd<=8'd0; end
    if(ab_cx==8'd159) begin
     ab_cx<=0;
     if(ab_cy==8'd143) begin ab_cy<=8'd144; ab_clearing<=0; end else ab_cy<=ab_cy+1'b1;
    end else ab_cx<=ab_cx+1'b1;
   end else if(ab_d && cap_ab_we && running) begin
    ab_quiet<=0;
    ab_sh_we<=1;
    ab_sh_wa<={cap_ab_flip ? 3'd7-cap_ab_page : cap_ab_page, cap_ab_x};
    ab_sh_wd<=cap_ab_flip ? rev8(cap_ab_byte) : cap_ab_byte;
   end
   if(state==S_INFO) begin ab_cx<=0; ab_cy<=0; end
   if(!ab_quiet[13] && !(ab_d && cap_ab_we)) ab_quiet<=ab_quiet+1'b1;
   if(ab_want && ab_wait!=18'h3ffff) ab_wait<=ab_wait+1'b1;
   if(frame_go) begin ab_want<=1; ab_wait<=0; end
  end
  // ---- CHIP-8
  if(system==C8 || system==AB) begin
   c_rd_v1<=0; c_rd_v2<=c_rd_v1; c_rd_i2<=c_rd_i1; ab_rd_i2<=ab_rd_i1; ab_bit2<=ab_bit1;
   case(c_state)
   C_IDLE: if((system==AB ? ab_want && !frame_go && !ab_clearing && state==S_RUN &&
                            (ab_quiet[13] || ab_wait>=18'd134000) : c8_frame) && running) begin
    c_state<=C_PIX; c_row<=0; c_col<=0; ga<=0; gj<=0;
    if(system==AB) ab_want<=0;
   end
   C_LOAD: if(system==AB) begin
    // 256 reads: column x of grid rows ga (even reads) and ga+1 (odd); data two clocks later
    if(ab_rd!=9'd256) begin
     ab_sh_a<={ab_rd[0] ? (ga==6'd63 ? ga[5:3] : 3'(({1'b0,ga}+7'd1)>>3)) : ga[5:3], ab_rd[7:1]};
     ab_bit1<=ab_rd[0] ? (ga==6'd63 ? ga[2:0] : ga[2:0]+3'd1) : ga[2:0];
     c_rd_v1<=1; ab_rd_i1<=ab_rd; ab_rd<=ab_rd+1'b1;
    end else if(!c_rd_v1 && !c_rd_v2) begin c_state<=C_PIX; c_col<=0; gc<=0; cj<=0; end
   end else begin
    // 16 reads: grid row ga (words 0-7), then ga+1; data one clock later
    if(c_rd!=5'd16) begin
     c8_vid_addr_r<={c_rd[3] ? (ga==6'd63 ? ga : ga+1'b1) : ga, c_rd[2:0]};
     c_rd_v1<=1; c_rd_i1<=c_rd; c_rd<=c_rd+1'b1;
    end else if(!c_rd_v1 && !c_rd_v2) begin c_state<=C_PIX; c_col<=0; gc<=0; cj<=0; end
   end
   C_PIX: begin
    if(c_col==0 && c_row>=8'd32 && c_row<8'd112 && (system==AB ? ab_rd==9'd0 : c_rd==5'd0)) begin c_state<=C_LOAD; end
    else begin
     pix_we<=1; pix_x<=c_col; pix_y<=c_row;
     pix_c<=(c_row>=8'd32 && c_row<8'd112) ? {3'd0,lit16} : 8'd17;
     if(c_row>=8'd32 && c_row<8'd112) begin
      if(cj>=3'd1) begin cj<=cj-3'd1; gc<=gc+1'b1; end else begin cj<=3'd4; end   // 4(c+1) mod 5
     end
     if(c_col==8'd159) begin
      c_col<=0; c_rd<=0; ab_rd<=0;
      if(c_row>=8'd32 && c_row<8'd112) begin
       if(gj>=3'd1) begin gj<=gj-3'd1; ga<=ga+1'b1; end else gj<=3'd4;
      end
      if(c_row==8'd143) c_state<=C_IDLE; else c_row<=c_row+1'b1;
     end else c_col<=c_col+1'b1;
    end
   end
   default: c_state<=C_IDLE;
   endcase
   if(c_rd_v2) begin
    if(system==AB) begin
     if(ab_rd_i2[0]) row_b[7'd127-ab_rd_i2[7:1]]<=ab_sh_q[ab_bit2];
     else row_a[7'd127-ab_rd_i2[7:1]]<=ab_sh_q[ab_bit2];
    end
    else if(c_rd_i2[3]) row_b[7'd127-{c_rd_i2[2:0],4'd0} -: 16]<=c8_vid_data;
    else row_a[7'd127-{c_rd_i2[2:0],4'd0} -: 16]<=c8_vid_data;
   end
  end
 end

 // ---------------- audio ----------------
 reg [15:0] beep_t=0; reg beep_sq=0;
 always @(posedge clk) begin
  // CHIP-8 buzzer: a 440 Hz square wave while the sound timer runs
  if(beep_t==16'd0) begin beep_t<=16'd38130; beep_sq<=!beep_sq; end else beep_t<=beep_t-1'b1;
  case(system)
   A26: begin audio_l<={1'b0,{1'b0,cap_aud0}+{1'b0,cap_aud1},10'd0}; audio_r<={1'b0,{1'b0,cap_aud0}+{1'b0,cap_aud1},10'd0}; end
   AB: begin audio_l<=cap_spk_a==cap_spk_b || !running ? 16'd0 : cap_spk_a ? 16'd6000 : -16'sd6000; audio_r<=audio_l; end
   default: begin audio_l<=c8_beep && running ? (beep_sq ? 16'd6000 : -16'sd6000) : 16'd0; audio_r<=audio_l; end
  endcase
 end
endmodule
