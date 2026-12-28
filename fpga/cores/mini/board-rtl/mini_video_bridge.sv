// Mini core video to the Chromatic's GB framebuffer/panel protocol.
//
// The system's front end (mini_board_core.sv) has already scaled its picture
// to the panel: it writes 160x144 pixels as 8-bit colour indices into a full
// frame buffer here (pix_we at panel x/y). The meaning of an index depends
// on the system:
//   Atari 2600   {pal, hue[3:0], lum[2:0]}: mini_a26_colors.hex (the TIA's table)
//   CHIP-8 and Arduboy  0-16: share of the pixel lit, in 16ths (scaled
//                picture), mixing colour 0 (background / pixel off) and 1
//                (foreground / on; the board core applies the Arduboy display's
//                invert and off commands to them); 17: black border
//
// Panel frames: the panel reads one row every 7296 xclk, so a frame takes
// about 15.4 ms to emit, while a system writes its 144 rows in anything from
// 0.3 ms (CHIP-8 copies) to ~12 ms (2600 visible lines). A panel frame starts
// MIN_DELAY after the system's first pixel of a frame (so row 0 is complete),
// or later if the last frame took longer to write than the emission does, so
// that the emitter never overtakes the writer; the full buffer then shows each
// system frame whole, without tearing (the next frame overwrites rows only
// after the emitter has read them).
// Arduboy: games run at their own rate (Arduventure's rooms at ~45 fps), and
// panel frames that follow them misshow on hardware (rows shifted sideways,
// flickering: the panel's own row ring wants regular frames). So the
// Arduboy's panel frames run free at 60 Hz (FRAME_XCLK apart, as CHIP-8's
// are), each a live copy of this buffer. frame_go marks each one's start: the
// board core then redraws the buffer from its copy of the display once the
// game isn't writing it (within ~2 ms, before the emitter reaches the picture
// at row 32), so every panel frame shows one whole game frame.
// Atari 2600: some games draw shorter frames than the usual 262 lines (Hobo's
// title, 254 lines; James Bond 007, Frogger...), up to ~62 Hz. Panel frames
// that come faster than 60 Hz show split, sideways-shifted rows on hardware
// (Hobo, 2026-12-27). So a 2600 panel frame starts no sooner than FRAME_XCLK
// after the last one; it may wait up to LATE_XCLK past its usual start (the
// emitter still reads each row before the next game frame rewrites it: that
// frame's row 143 comes ~28 ms after this one's first pixel, the emitter's by
// ~22 ms), and a frame that would have to wait longer is
// skipped: the panel keeps the previous picture, about two frames a second
// for a 62 Hz game.
// While the core is paused (menu, save state) or produces no frames, the
// bridge repeats the previous picture from the PSRAM framebuffer (lcd_repeat)
// at 60 Hz so the menu overlay keeps drawing (as lynx_video_bridge.sv).
module mini_video_bridge #(
 parameter integer ROW_XCLK=7168,      // panel row period is 7296 xclk
 parameter integer PIXEL_XCLK=12,      // one pixel event per 3 hclk
 parameter integer MIN_DELAY=16384,
 parameter integer MARGIN=16384,
 parameter integer REPEAT_XCLK=1118481, // 60 Hz (2^26/60)
 parameter integer FRAME_XCLK=1118481,  // Arduboy panel frames, 60 Hz
 parameter integer LATE_XCLK=402653,    // 6 ms: longest wait for a 2600 panel frame
 parameter integer TIMEOUT_XCLK=2013265 // 30 ms without a frame
)(
 input wire xclk,xreset,hclk,hreset,enable,
 input wire paused,
 input wire [1:0] system,              // 1 2600, 2 Arduboy, 3 CHIP-8 (constant while running)
 input wire [59:0] colors,             // 4 x BGR555 (Arduboy off/on/border, CHIP-8 background/foreground)
 input wire pix_we, input wire [7:0] pix_x, input wire [7:0] pix_y, input wire [7:0] pix_c,
 output wire overflow,
 output reg lcd_pixel,output reg [14:0] lcd_data,output reg lcd_repeat,
 output reg [1:0] lcd_mode,output reg lcd_on,output reg lcd_vsync,
 output reg frame_go);                 // a live panel frame starts (one xclk)

 // ---------------- frame buffer ----------------
 function [14:0] index_of(input [7:0] y, input [7:0] x);
  index_of={y,7'd0}+{2'd0,y,5'd0}+{7'd0,x};   // y*160 + x
 endfunction
 reg [7:0] fb[0:23039];
 always @(posedge xclk) if(pix_we && pix_x<8'd160 && pix_y<8'd144) fb[index_of(pix_y,pix_x)]<=pix_c;
 reg [14:0] a26_colors[0:255];
 initial $readmemh("mini_a26_colors.hex", a26_colors);

 // ---------------- frame timing ----------------
 localparam integer EMIT_SPAN=143*ROW_XCLK;
 reg [23:0] since0=0;          // xclk since this frame's first pixel
 reg [23:0] last_write=0;      // since0 at the frame's last pixel write
 reg [23:0] frame_len=24'd0;   // first to last pixel write, last frame
 reg in_frame=0, triggered=0, start_live=0;
 reg [23:0] since_start=0;     // xclk since the last panel frame started (emission below)
 wire first_pixel=pix_we && pix_x==0 && pix_y==0;
 wire slot_free=system!=2'd1 || since_start>=FRAME_XCLK;   // 2600: at most 60 Hz
 wire [24:0] late_raw={1'b0,frame_len}+MARGIN-EMIT_SPAN;
 wire [23:0] start_delay=(late_raw[24] || late_raw[23:0]<MIN_DELAY) ? 24'(MIN_DELAY) : late_raw[23:0];
 wire [24:0] give_up={1'b0,start_delay}+LATE_XCLK;
 always @(posedge xclk or posedge xreset) begin
  if(xreset) begin since0<=0;last_write<=0;frame_len<=0;in_frame<=0;triggered<=0;start_live<=0;end
  else begin
   start_live<=0;
   if(!enable) begin in_frame<=0;triggered<=0;end
   else begin
    if(since0!=24'hffffff) since0<=since0+1'b1;
    if(first_pixel) begin
     // Ignore implausible lengths (a frame cut by a pause or reset).
     if(in_frame && last_write<24'd2400000) frame_len<=last_write;
     since0<=0;last_write<=0;in_frame<=1;triggered<=0;
    end else begin
     if(pix_we && in_frame) last_write<=since0;
     if(in_frame && !triggered && since0>=start_delay) begin
      if(slot_free) begin triggered<=1;start_live<=1;end
      else if({1'b0,since0}>=give_up) triggered<=1;   // too late: skip this frame
     end
    end
   end
  end
 end

 // ---------------- emission ----------------
 reg busy=0, live=0, have_picture=0;
 reg [7:0] row=0; reg [12:0] row_t=0; reg [7:0] col=0; reg [3:0] pix_t=0;
 reg [23:0] idle_t=0;
 reg event_valid=0; reg [19:0] event_data=0;
 reg [14:0] rd_index=0; reg [7:0] q=0; reg [14:0] a26_q=0;
 always @(posedge xclk) begin
  q<=fb[rd_index];
  a26_q<=a26_colors[q];
 end
 // CHIP-8 mix: (fg*c + bg*(16-c))/16 per 5-bit channel
 function [4:0] mix16(input [4:0] fg, input [4:0] bg, input [4:0] c);
  reg [9:0] t;
  begin t=fg*c+bg*(5'd16-c); mix16=t[8:4]; end
 endfunction
 wire [14:0] bg=colors[14:0], fg=colors[29:15];
 reg [7:0] q_d=0;
 wire [14:0] rgb=system==2'd1 ? a26_q :
                 q_d>8'd16 ? 15'd0 : {mix16(fg[14:10],bg[14:10],q_d[4:0]),mix16(fg[9:5],bg[9:5],q_d[4:0]),mix16(fg[4:0],bg[4:0],q_d[4:0])};
 always @(posedge xclk or posedge xreset) begin
  if(xreset) begin busy<=0;live<=0;have_picture<=0;row<=0;row_t<=0;col<=0;pix_t<=0;
   idle_t<=0;event_valid<=0;event_data<=0;rd_index<=0;q_d<=0;since_start<=0;frame_go<=0;end
  else begin
   event_valid<=0; frame_go<=0;
   if(since_start!=24'hffffff) since_start<=since_start+1'b1;
   if(!busy) begin
    if(idle_t!=24'hffffff) idle_t<=idle_t+1'b1;
    if(!enable) begin idle_t<=0;have_picture<=0;end
    else if(system==2'd2 ? (!paused && since_start>=FRAME_XCLK) : (start_live && !paused)) begin
     busy<=1;live<=1;have_picture<=1;row<=0;row_t<=0;idle_t<=0;since_start<=0;frame_go<=1;
    end else if((paused && idle_t>=REPEAT_XCLK) || idle_t>=TIMEOUT_XCLK) begin
     // Repeat the last picture (black if there never was one).
     busy<=1;live<=0;row<=0;row_t<=0;idle_t<=0;since_start<=0;
    end
   end else begin
    row_t<=row_t+1'b1;
    if(row_t==0) begin
     // Row start; bit 15 marks the first row (lcd_vsync).
     event_valid<=1;event_data<={2'b01,2'b00,row==0,15'd0};
     col<=0;pix_t<=0;
    end else if(row_t>=8 && col<160) begin
     pix_t<=pix_t==PIXEL_XCLK-1 ? 4'd0 : pix_t+1'b1;
     case(pix_t)
      0: rd_index<=index_of(row,col);
      // 1: frame buffer read
      2: q_d<=q;            // and the 2600 colour read
      // 3: colour ready
      4: begin
       event_valid<=1;
       // Bit 16: show the framebuffer's previous pixel.
       if(!live) event_data<={3'b0,have_picture,1'b0,15'd0};
       else event_data<={3'b0,1'b0,1'b0,rgb};
      end
      PIXEL_XCLK-1: col<=col+1'b1;
      default: ;
     endcase
    end else if(col==160 && pix_t==0) begin
     event_valid<=1;event_data<={2'b10,18'd0};col<=161;
    end
    if(row_t==ROW_XCLK-1) begin
     row_t<=0;
     if(row==143) begin busy<=0;live<=0;idle_t<=0;end
     else row<=row+1'b1;
    end
   end
  end
 end

 wire take;wire [19:0] value;
 // At most one event per 3 hclk against one read per hclk: 8 entries.
 gg_async_fifo #(.ABITS(3)) fifo(.wclk(xclk),.wrst(xreset),.wvalid(event_valid),.wdata(event_data),
  .full(),.overflow(overflow),.rclk(hclk),.rrst(hreset),.rvalid(take),.rdata(value));
 always @(posedge hclk or posedge hreset) begin
  if(hreset) begin lcd_pixel<=0;lcd_data<=0;lcd_repeat<=0;lcd_mode<=0;lcd_on<=0;lcd_vsync<=0;end
  else begin
   lcd_pixel<=0;
   if(take) case(value[19:18])
    2'b01: begin lcd_mode<=2'b11;lcd_on<=1;lcd_vsync<=value[15];end
    2'b10: begin lcd_mode<=0;end
    2'b00: begin lcd_data<=value[14:0];lcd_repeat<=value[16];lcd_pixel<=1;end
    default: lcd_pixel<=0;
   endcase
  end
 end
endmodule
