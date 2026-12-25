// Mini core: Atari 2600, Watara Supervision and CHIP-8 / SUPER-CHIP on the
// Chromatic's 67.108864 MHz xclk, one system at a time (chosen by the info
// block). Each system is a scanned netlist (generated/*_ss.v, from
// tools/scanify.py) that runs only on clock edges with its ss_ce, which gives
// every system exact save states (board-rtl/mini_ss_adapter.sv).
//
// The MCU stages one image in PSRAM, read through the ROM cache (byte offsets):
//   0x0000  info block: bytes 0-3 = 'M','N','C','1'
//           4-7   file size in bytes (little endian)
//           8     system: 1 Atari 2600, 2 Supervision, 3 CHIP-8
//           9     2600: bank scheme (force_bs, a26-rtl/A2601top.vhd) in bits
//                 3:0, bit 4 PAL, bit 5 Superchip RAM; Supervision: bit 0
//                 large (Magnum) cartridge
//           10    2600 switches: bit 0 left difficulty A, bit 1 right
//                 difficulty A, bit 2 black and white
//           11-12 CHIP-8 instructions per frame (0 = 1)
//           13    CHIP-8 quirks: bit 0 shift, 1 load/store, 2 jump, 3 logic,
//                 4 clip, 5 vblank (c8-rtl/c8_sys.v)
//           14-21 CHIP-8 key for up, down, left, right, A, B, Select, Start
//                 (0-15; bit 7 set = none)
//           22-29 colours 0-3, BGR555 little endian (Supervision shades;
//                 CHIP-8 background, foreground)
//   0x1000  the game file as it is on the SD card
// CHIP-8 programs are copied into the machine's RAM at reset, after the fonts
// (board-rtl/mini_c8_font.hex); the other systems read their cartridge from
// PSRAM on demand. Their clock enable is a fractional divider (2600 colour
// clock 3.579545 MHz = 229090880/2^32 of xclk, Supervision 16 MHz =
// 15625/65536); a tick that needs a ROM byte waits until the cache has it and
// is then made up, so the average rate stays exact.
//
// Timing: the systems were written for slow clocks, so their logic is deep.
// Two ticks are at least GAP xclk apart (2600 4, Supervision 3, CHIP-8 1)
// and every path that starts in a system is a GAP-cycle multicycle path
// (src/board/evt1_x2/mini_board.sdc). Board logic therefore looks at system
// outputs only when they have settled: the tick decision (dec_*) SETTLE
// clocks after a tick, the video/audio capture (cap_*) GAP clocks after it.
// What the board gives a system (ROM byte, buttons, reset) changes at least
// two clocks before the tick that uses it.
module mini_board_core(
 input clk, reset_n, quiesce,
 input [7:0] buttons, // up, down, left, right, A, B, select, start (1 = pressed)
 // ROM cache port
 output reg rom_read=0, output reg [23:0] rom_address=0,
 input [7:0] rom_data, input rom_ready,
 // video (board-rtl/mini_video_bridge.sv)
 output reg pix_we=0, output reg [7:0] pix_x=0, output reg [7:0] pix_y=0, output reg [7:0] pix_c=0,
 output reg [1:0] system=0, output [59:0] colors,
 output running,
 output reg [15:0] audio_l=0, audio_r=0,
 output reg bad_image=0,
 // save states (lynx_state_engine.sv)
 input save_req, load_req, output state_loaded, output state_busy,
 output [63:0] ss_din, input [63:0] ss_dout, output [25:0] ss_adr,
 output ss_rnw, output ss_ena, input ss_done
);
 localparam [23:0] FILE_BASE=24'h001000;
 localparam [1:0] A26=2'd1, SV=2'd2, C8=2'd3;

 // ---------------- loader ----------------
 localparam [2:0] S_INFO=0, S_C8LOAD=1, S_RESET=2, S_RUN=3, S_BAD=4, S_SETTLE=5;
 reg [2:0] state=S_INFO, after_settle=S_RESET;
 reg [1:0] settle_n=0;   // S_SETTLE: system and the info bytes are steady before anything ticks (SDC)
 reg [12:0] offset=0;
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
 reg [8:0] reset_ticks=0;
 assign colors={info[29][6:0],info[28],info[27][6:0],info[26],info[25][6:0],info[24],info[23][6:0],info[22]};
 assign running=state==S_RUN && reset_n;

 // ---------------- the systems ----------------
 // clock enables
 reg [31:0] a26_acc=0; reg [15:0] sv_acc=0;
 wire [32:0] a26_next={1'b0,a26_acc}+33'd229090880;
 wire [16:0] sv_next={1'b0,sv_acc}+17'd15625;
 wire due=system==A26 ? a26_next[32] : system==SV ? sv_next[16] : 1'b1;
 reg [3:0] owed=0;
 wire frozen;                 // the save-state adapter owns the system
 wire paused=quiesce || frozen || !(state==S_C8LOAD || state==S_RESET || state==S_RUN);
 // GAP: fewest xclk between ticks. SETTLE: clocks after a tick before the
 // ROM address and rom_read are looked at (see the SDC for both).
 wire [2:0] gap=system==A26 ? 3'd4 : system==SV ? 3'd3 : 3'd1;
 wire [2:0] settle=system==A26 ? 3'd4 : system==SV ? 3'd2 : 3'd1;
 reg dec_fire=0;              // the clock enable: a tick on the next edge
 reg [2:0] since=3'd7;        // edges since the last tick (saturates)
 // ROM byte for the next tick
 wire [15:0] a26_rom_a; wire [18:0] sv_addr; wire sv_rom_read;
 reg [19:0] sv_mask=0;
 wire [19:0] need_addr=system==A26 ? {4'd0,a26_rom_a} : {1'b0,sv_addr} & sv_mask;
 wire need_rom=system==A26 || (system==SV && sv_rom_read);
 reg [7:0] rom_byte=8'hff; reg [19:0] rom_byte_addr=0; reg rom_byte_valid=0, rom_byte_old=0;
 reg [19:0] req_addr=0;
 // system outputs may be used on this edge (settled since the last tick)
 wire settled=!dec_fire && {1'b0,since}>={1'b0,settle}-4'd1;
 wire rom_ok=!need_rom || (rom_byte_valid && rom_byte_old && rom_byte_addr==need_addr);
 wire gap_ok=gap==3'd1 ? 1'b1 : (!dec_fire && {1'b0,since}+4'd2>={1'b0,gap});
 wire owed_left=owed>(dec_fire ? 4'd1 : 4'd0);
 wire fire_next=owed_left && !paused && state!=S_INFO && gap_ok && (system==C8 || (settled && rom_ok));
 wire fire=dec_fire;
 wire a26_ce=fire && system==A26, sv_ce=fire && system==SV, c8_ce=fire && system==C8;
 always @(posedge clk) begin
  if(!paused) begin a26_acc<=a26_next[31:0]; sv_acc<=sv_next[15:0]; end
  // a tick that waits for the ROM is owed, and made up afterwards
  if(paused) owed<=0;
  else owed<=owed+((due && owed!=4'hf) ? 4'd1 : 4'd0)-(fire ? 4'd1 : 4'd0);
  dec_fire<=fire_next;
  since<=fire ? 3'd0 : since==3'd7 ? 3'd7 : since+1'b1;
 end
 // reset and buttons change only on a tick edge, so they are steady for GAP clocks
 reg sysin_reset=1; reg [7:0] sysin_btn=0;
 always @(posedge clk) if(fire || !(state==S_C8LOAD || state==S_RESET || state==S_RUN)) begin
  sysin_reset<=state!=S_RUN; sysin_btn<=buttons;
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
 wire a26_out, sv_out, c8_out; wire [31:0] a26_ram_do, sv_ram_do, c8_ram_do;
 wire mine_a26=system==A26, mine_sv=system==SV, mine_c8=system==C8;

 wire [3:0] aud0, aud1; wire a26_vs, a26_hs, a26_hb, a26_vb; wire [6:0] colu;
 a26_sys_ss a26(.clk(clk), .reset(sys_reset || !mine_a26),
  .joy_n(~{b_a || b_b, b_up, b_down, b_left, b_right}), .p_start(!b_start), .p_select(!b_sel),
  .p_color(!info[10][2]), .p_dif(info[10][1:0]), .pal(info[9][4]), .sc(info[9][5]), .force_bs(info[9][3:0]),
  .rom_size(file_size[16:0]), .rom_a(a26_rom_a), .rom_do(rom_byte),
  .aud0(aud0), .aud1(aud1), .vsync(a26_vs), .hsync(a26_hs), .hblank(a26_hb), .vblank(a26_vb), .colu(colu),
  .ss_ce(a26_ce), .ss_run(mine_a26 ? ss_run : 1'b1), .ss_scan(mine_a26 && ss_scan), .ss_in(ss_in), .ss_out(a26_out),
  .ss_hold_set(mine_a26 && ss_hold_set), .ss_ram_own(mine_a26 && ss_ram_own), .ss_ram_idx(ss_ram_idx),
  .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce), .ss_ram_do(a26_ram_do));

 wire sv_hs, sv_hb, sv_vs, sv_vb, sv_pix_ce; wire [1:0] sv_pixel; wire [15:0] sv_al, sv_ar;
 sv_sys_ss sv(.clk(clk), .reset(sys_reset || !mine_sv),
  .joystick({b_start, b_sel, b_a, b_b, b_up, b_down, b_left, b_right}),
  .rom_dout(rom_byte), .large_rom(info[9][0]), .compat60(1'b1),
  .hsync(sv_hs), .hblank(sv_hb), .vsync(sv_vs), .vblank(sv_vb), .audio_r(sv_ar), .audio_l(sv_al),
  .pixel(sv_pixel), .pix_ce(sv_pix_ce), .addr_bus(sv_addr), .rom_read(sv_rom_read),
  .ss_ce(sv_ce), .ss_run(mine_sv ? ss_run : 1'b1), .ss_scan(mine_sv && ss_scan), .ss_in(ss_in), .ss_out(sv_out),
  .ss_hold_set(mine_sv && ss_hold_set), .ss_ram_own(mine_sv && ss_ram_own), .ss_ram_idx(ss_ram_idx),
  .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce), .ss_ram_do(sv_ram_do));

 wire [8:0] c8_vid_addr; wire [15:0] c8_vid_data; wire c8_hires, c8_beep, c8_frame;
 c8_sys_ss c8(.clk(clk), .reset(sys_reset || !mine_c8), .keys(c8_keys),
  .ipf({info[12],info[11]}), .q_shift(info[13][0]), .q_loadstore(info[13][1]), .q_jump(info[13][2]),
  .q_logic(info[13][3]), .q_clip(info[13][4]), .q_vblank(info[13][5]),
  .load_we(c8_load_we), .load_addr(c8_load_addr), .load_data(c8_load_data),
  .vid_addr(c8_vid_addr), .vid_data(c8_vid_data), .hires(c8_hires), .beep(c8_beep), .halted(), .frame_tick(c8_frame),
  .ss_ce(c8_ce), .ss_run(mine_c8 ? ss_run : 1'b1), .ss_scan(mine_c8 && ss_scan), .ss_in(ss_in), .ss_out(c8_out),
  .ss_hold_set(mine_c8 && ss_hold_set), .ss_ram_own(mine_c8 && ss_ram_own), .ss_ram_idx(ss_ram_idx),
  .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di), .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce), .ss_ram_do(c8_ram_do));

 mini_ss_adapter ss(.clk(clk), .reset(!reset_n || state!=S_RUN), .system(system),
  .save_req(save_req), .load_req(load_req), .state_loaded(state_loaded), .state_busy(state_busy),
  .ss_din(ss_din), .ss_dout(ss_dout), .ss_adr(ss_adr), .ss_rnw(ss_rnw), .ss_ena(ss_ena), .ss_done(ss_done),
  .frozen(frozen), .ss_run(ss_run), .ss_scan(ss_scan), .ss_in(ss_in), .ss_hold_set(ss_hold_set),
  .ss_ram_own(ss_ram_own), .ss_ram_idx(ss_ram_idx), .ss_ram_ad(ss_ram_ad), .ss_ram_di(ss_ram_di),
  .ss_ram_we(ss_ram_we), .ss_ram_ce(ss_ram_ce),
  .ss_out(mine_a26 ? a26_out : mine_sv ? sv_out : c8_out),
  .ss_ram_do(mine_a26 ? a26_ram_do : mine_sv ? sv_ram_do : c8_ram_do));

 // ---------------- loader and ROM reads ----------------
 wire [23:0] info_pos={11'd0,offset};
 always @(posedge clk) begin
  c8_load_we<=0; info_we<=0;
  if(!reset_n) begin
   state<=S_INFO; offset<=0; rom_read<=0; pending<=0; bad_image<=0; rom_byte_valid<=0; reset_ticks<=0;
  end else begin
   if(fetched) begin rom_read<=0; pending<=0; end
   case(state)
   S_INFO: begin
    if(info_we) info_v[8*info_wa+:8]<=info_wd;
    if(offset!=13'd30) begin
     if(!pending && !rom_read) begin rom_address<=info_pos; rom_read<=1; pending<=1; end
     else if(fetched) begin info_we<=1; info_wa<=offset[4:0]; info_wd<=rom_data; offset<=offset+1'b1; end
    end else if(!info_we) begin
      // all 30 bytes stored
      offset<=0; system<=info[8][1:0];
      // Supervision cartridges are mirrored up to the next power of two
      sv_mask<=file_size>32'h40000 ? 20'h7ffff : file_size>32'h20000 ? 20'h3ffff : file_size>32'h10000 ? 20'h1ffff :
               file_size>32'h8000 ? 20'h0ffff : file_size>32'h4000 ? 20'h07fff : 20'h03fff;
      if(info[0]==8'h4d && info[1]==8'h4e && info[2]==8'h43 && info[3]==8'h31 && file_size!=0 &&
         (info[8]==8'd1 ? file_size<=32'h10000 : info[8]==8'd2 ? file_size<=32'h80000 :
          info[8]==8'd3 ? file_size<=32'hE00 : 1'b0))
       begin after_settle<=info[8]==8'd3 ? S_C8LOAD : S_RESET; settle_n<=0; state<=S_SETTLE; end
      else state<=S_BAD;
    end
   end
   S_SETTLE: begin settle_n<=settle_n+1'b1; if(settle_n==2'd3) state<=after_settle; end
   S_C8LOAD: begin
    // 0x000-0x1FF fonts, 0x200.. the program, then zeros up to the flag registers
    if(offset>=13'h200 && {19'd0,offset}<file_size+32'h200) begin   // a program byte
     if(!pending && !rom_read) begin rom_address<=FILE_BASE+{11'd0,offset}-24'h200; rom_read<=1; pending<=1; end
     else if(fetched) begin c8_load_we<=1; c8_load_addr<=offset; c8_load_data<=rom_data; offset<=offset+1'b1; end
    end else if(c8_ce) begin
     // one write per system clock (the RAM's write port runs on ss_ce)
     c8_load_we<=1; c8_load_addr<=offset; c8_load_data<=offset<13'h200 ? font[offset[8:0]] : 8'h00;
     offset<=offset+1'b1;
     if(offset==13'h103f) begin offset<=0; state<=S_RESET; end
    end
   end
   S_RESET, S_RUN: begin
    // 256 system ticks in reset (the reset input follows on a tick edge)
    if(state==S_RESET) begin
     if(fire) reset_ticks<=reset_ticks+1'b1;
     if(reset_ticks[8]) state<=S_RUN;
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
 reg a26_d=0, sv_d=0, sv_pix_due=0;
 reg cap_hs=0, cap_vs=0, cap_hb=1, cap_vb=1, cap_pix_ce=0; reg [6:0] cap_colu=0; reg [1:0] cap_pixel=0;
 reg [3:0] cap_aud0=0, cap_aud1=0; reg [15:0] cap_al=0, cap_ar=0;
 always @(posedge clk) begin
  a26_d<=0; sv_d<=0;
  if(cap_now) begin
   if(system==A26) begin a26_d<=1; cap_hs<=a26_hs; cap_vs<=a26_vs; cap_hb<=a26_hb; cap_vb<=a26_vb; cap_colu<=colu;
    cap_aud0<=aud0; cap_aud1<=aud1; end
   // pix_ce before a tick means the tick makes a new pixel
   if(system==SV) begin sv_d<=1; sv_pix_due<=cap_pix_ce; cap_hs<=sv_hs; cap_vs<=sv_vs; cap_hb<=sv_hb; cap_vb<=sv_vb; cap_pix_ce<=sv_pix_ce;
    cap_pixel<=sv_pixel; cap_al<=sv_al; cap_ar<=sv_ar; end
  end
 end
 // 2600: 160 pixels per line; the 192 lines from the end of VBLANK make 144
 // panel rows (every fourth line left out).
 reg a26_hs_d=0, a26_vs_d=0, a26_started=0; reg [8:0] a26_line=0; reg [7:0] a26_x=0;
 // Supervision: 160x160, every tenth line left out.
 reg sv_hb_d=1, sv_in_line=0; reg [7:0] sv_x=0, sv_row=0; reg [3:0] sv_ten=0;
 // CHIP-8: the 128x64 framebuffer scaled by 5/4 to 160x80 (rows 32-111),
 // each panel pixel the share of it that lit pixels cover, in 16ths.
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
  if(!running) begin a26_started<=0; sv_in_line<=0; c_state<=C_IDLE; end
  // ---- 2600
  if(system==A26 && a26_d) begin
   a26_hs_d<=cap_hs; a26_vs_d<=cap_vs;
   if(cap_vs && !a26_vs_d) begin a26_started<=0; a26_line<=0; end
   else if(cap_hs && !a26_hs_d) begin
    a26_x<=0;
    if(a26_started) a26_line<=a26_line+1'b1;
    else if(!cap_vb) begin a26_started<=1; a26_line<=0; end
   end
   if(!cap_hb && a26_x<8'd160) begin
    a26_x<=a26_x+1'b1;
    if(a26_started && !cap_vb && a26_line<9'd192 && a26_line[1:0]!=2'd3) begin
     pix_we<=1; pix_x<=a26_x; pix_y<=8'(a26_line-{2'd0,a26_line[8:2]}); pix_c<={info[9][4],cap_colu};
    end
   end
  end
  // ---- Supervision
  if(system==SV && sv_d && sv_pix_due) begin
   sv_hb_d<=cap_hb;
   if(cap_vb) begin sv_row<=0; sv_ten<=0; sv_in_line<=0; end
   else if(!cap_hb) begin
    sv_in_line<=1;
    if(!sv_in_line) sv_x<=0; else sv_x<=sv_x+1'b1;
    if(sv_ten!=4'd9) begin pix_we<=1; pix_x<=sv_in_line ? sv_x+1'b1 : 8'd0; pix_y<=sv_row; pix_c<={6'd0,cap_pixel}; end
   end else if(sv_in_line) begin
    // end of a line
    sv_in_line<=0;
    if(sv_ten==4'd9) sv_ten<=0; else begin sv_ten<=sv_ten+1'b1; sv_row<=sv_row+1'b1; end
   end
  end
  // ---- CHIP-8
  if(system==C8) begin
   c_rd_v1<=0; c_rd_v2<=c_rd_v1; c_rd_i2<=c_rd_i1;
   case(c_state)
   C_IDLE: if(c8_frame && running) begin c_state<=C_PIX; c_row<=0; c_col<=0; ga<=0; gj<=0; end
   C_LOAD: begin
    // 16 reads: grid row ga (words 0-7), then ga+1; data one clock later
    if(c_rd!=5'd16) begin
     c8_vid_addr_r<={c_rd[3] ? (ga==6'd63 ? ga : ga+1'b1) : ga, c_rd[2:0]};
     c_rd_v1<=1; c_rd_i1<=c_rd; c_rd<=c_rd+1'b1;
    end else if(!c_rd_v1 && !c_rd_v2) begin c_state<=C_PIX; c_col<=0; gc<=0; cj<=0; end
   end
   C_PIX: begin
    if(c_col==0 && c_row>=8'd32 && c_row<8'd112 && c_rd==5'd0) begin c_state<=C_LOAD; end
    else begin
     pix_we<=1; pix_x<=c_col; pix_y<=c_row;
     pix_c<=(c_row>=8'd32 && c_row<8'd112) ? {3'd0,lit16} : 8'd17;
     if(c_row>=8'd32 && c_row<8'd112) begin
      if(cj>=3'd1) begin cj<=cj-3'd1; gc<=gc+1'b1; end else begin cj<=3'd4; end   // 4(c+1) mod 5
     end
     if(c_col==8'd159) begin
      c_col<=0; c_rd<=0;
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
    if(c_rd_i2[3]) row_b[7'd127-{c_rd_i2[2:0],4'd0} -: 16]<=c8_vid_data;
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
   SV: begin audio_l<=cap_al; audio_r<=cap_ar; end
   default: begin audio_l<=c8_beep && running ? (beep_sq ? 16'd6000 : -16'sd6000) : 16'd0; audio_r<=audio_l; end
  endcase
 end
endmodule
