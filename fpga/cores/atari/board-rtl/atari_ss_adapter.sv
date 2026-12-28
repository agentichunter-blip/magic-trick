// Save states for the Atari core's scan-chain systems (tools/scanify.py),
// from the mini core's mini_ss_adapter.sv,
// spoken to lynx_state_engine.sv over its MiSTer-style 64-bit word bus.
//
// Image (64-bit words, little endian, at the engine's staging area):
//   word 0      bytes 0-3 'A','S','S','1', byte 4 system (1 7800, 2 5200),
//               byte 5 version (1), bytes 6-7 the image length in words
//               (atari_ss_table.vh)
//   words 1..   the scan chain, bit k (the k-th bit shifted out) in word
//               1 + k/64, bit k%64
//   then        each RAM in order, entries of 2^wshift bits packed from bit 0
// A load is refused (the engine reports a fault, the game is unchanged) unless
// the header matches the running system exactly.
//
// The sequence is the one tests/sim/ss_check.cpp proves on each netlist:
// with the system's clock enable off (frozen, from the request on), eight
// clocks with ss_run let the RAM shadows take the last outputs (system paths
// are multicycle, 2 clocks: atari_board_core.sv), then ss_run stops
// them; the chain is rotated once (save: ss_in = ss_out, bits written
// out) or shifted in from the image (load), and every RAM is read or written
// through port A. The chain moves one bit every 4 clocks (ss_scan is a
// one-clock pulse), for the same reason. Release: one clock of ss_hold_set
// with ss_run still low (the shadows keep the values they hold), then ss_run
// again, and 4 more clocks before the system may tick.
module atari_ss_adapter(
 input clk, input reset,
 input [1:0] system,
 // lynx_state_engine.sv
 input save_req, input load_req,
 output reg state_loaded=0, output state_busy,
 output reg [63:0] ss_din=0, input [63:0] ss_dout, output reg [25:0] ss_adr=0,
 output reg ss_rnw=0, output reg ss_ena=0, input ss_done,
 // the system (generated/*_ss.v)
 output frozen,
 // a request waits (ss_wait) until the board has stopped the system at a
 // quiet edge (stopped: atari_board_core.sv), then freezes it
 output reg ss_wait=0, input stopped,
 output reg ss_run=1, output ss_scan, output ss_in, output reg ss_hold_set=0,
 output reg ss_ram_own=0, output reg [7:0] ss_ram_idx=0, output reg [13:0] ss_ram_ad=0,
 output reg [31:0] ss_ram_di=0, output reg ss_ram_we=0, output reg ss_ram_ce=0,
 input ss_out, input [31:0] ss_ram_do
);
 `include "atari_ss_table.vh"
 localparam [3:0] IDLE=0, FREEZE=1, BUS=2, HEADER=3, CHAIN=4, RAM_READ=5, RAM_WAIT=6, RAM_TAKE=7,
  RAM_WRITE=8, RAM_LAST=9, HOLD=10, RELEASE=11;
 reg [3:0] state=IDLE, after_bus=IDLE;
 reg loading=0, refused=0;
 reg [3:0] wait_n=0;
 reg [1:0] phase=0;          // chain: one shift every 4 clocks
 reg scan_r=0;
 reg [63:0] word=0;          // bits being collected (save) or spent (load)
 reg [6:0] bit_n=0;          // bits of `word` used
 reg [12:0] chain_left=0;
 reg [15:0] word_index=0;    // next image word on the bus
 reg [3:0] ram=0; reg [14:0] entry=0;
 reg old_save=0, old_load=0;
 assign state_busy=state!=IDLE || ss_wait;
 assign frozen=state!=IDLE;
 wire chain_more=chain_left!=0 && bit_n!=7'd64;
 assign ss_scan=scan_r;
 assign ss_in=loading ? word[bit_n[5:0]] : ss_out;
 wire [2:0] wsh=ss_ram_wshift(system,ram);
 wire [6:0] width=7'd1<<wsh;
 wire [31:0] entry_mask=wsh==3'd5 ? 32'hffffffff : (32'd1<<width)-1'b1;
 wire [63:0] word_sh=word>>bit_n;
 wire [31:0] entry_in=word_sh[31:0] & entry_mask;
 wire [15:0] ram_entries=ss_ram_words(system,ram);
 wire last_entry=entry==ram_entries[14:0]-1'b1;
 wire last_ram=ram==ss_ram_count(system)-1'b1;
 wire [63:0] header={ss_image_words(system),8'd1,6'd0,system,8'h31,8'h53,8'h53,8'h41};  // "ASS1"
 wire [63:0] taken=word | ({32'd0,ss_ram_do & entry_mask}<<bit_n);

 always @(posedge clk) begin
  ss_ena<=0; state_loaded<=0; ss_hold_set<=0;
  phase<=state==CHAIN ? phase+1'b1 : 2'd0;
  scan_r<=state==CHAIN && chain_more && phase==2'd2 && !scan_r;
  old_save<=save_req; old_load<=load_req;
  if(reset) begin
   state<=IDLE; ss_wait<=0; ss_run<=1; ss_ram_own<=0; ss_ram_ce<=0; ss_ram_we<=0;
  end else case(state)
   IDLE: begin
    ss_run<=1; ss_ram_own<=0; ss_ram_ce<=0; ss_ram_we<=0;
    word_index<=0; wait_n<=0; refused<=0;
    if((save_req && !old_save) || (load_req && !old_load)) begin
     loading<=load_req && !old_load; ss_wait<=1;
    end
    if(ss_wait && stopped) begin ss_wait<=0; state<=FREEZE; end
   end
   FREEZE: begin
    // clock enable is off from here (one more tick may still come): eight
    // clocks for the shadows, then stop them
    wait_n<=wait_n+1'b1;
    if(wait_n==4'd7) ss_run<=0;
    if(wait_n==4'd8) begin
     chain_left<=ss_chain_len(system); bit_n<=0; ram<=0; entry<=0; word<=0;
`ifdef SS_SKIP_CHAIN
     chain_left<=0;   // (simulation only: which step disturbs the system)
`endif
     ss_din<=header; ss_rnw<=loading; ss_adr<=0; ss_ena<=1;
     after_bus<=loading ? HEADER : CHAIN; state<=BUS;
    end
   end
   BUS: if(ss_done) begin
    // one image word moved; a read lands in `word`
    if(ss_rnw) word<=ss_dout; else word<=0;
    bit_n<=0; word_index<=word_index+1'b1; state<=after_bus;
   end
   HEADER: begin
    // load: the image must be this system's
    if(word!=header) begin refused<=1; state<=HOLD; end
    else begin ss_rnw<=1; ss_adr<={9'd0,word_index,1'b0}; ss_ena<=1; after_bus<=CHAIN; state<=BUS; end
   end
   CHAIN: begin
    if(scan_r) begin
     // the chain shifts on this edge: save records the bit leaving it
     chain_left<=chain_left-1'b1; bit_n<=bit_n+1'b1;
     if(!loading) word[bit_n[5:0]]<=ss_out;
    end else if(chain_more) begin
     // wait for the next shift
    end else if(!loading) begin
     // save: a full word, or the chain's last bits, go out
     if(bit_n!=0) begin ss_din<=word; ss_rnw<=0; ss_adr<={9'd0,word_index,1'b0}; ss_ena<=1;
      after_bus<=chain_left==0 ? RAM_READ : CHAIN; state<=BUS; end
     else state<=RAM_READ;
    end else begin
     // load: the next word holds more chain bits, or the first RAM entries
     ss_rnw<=1; ss_adr<={9'd0,word_index,1'b0}; ss_ena<=1;
     after_bus<=chain_left==0 ? RAM_WRITE : CHAIN; state<=BUS;
    end
   end
   // ---- save: RAM entries, one read at a time through port A
   RAM_READ: begin
`ifdef SS_SKIP_RAM
    state<=HOLD;
`else
    ss_ram_own<=1; ss_ram_idx<={4'd0,ram}; ss_ram_ad<=entry[13:0]; ss_ram_ce<=1; ss_ram_we<=0;
    state<=RAM_WAIT;
`endif
   end
   RAM_WAIT: begin ss_ram_ce<=0; state<=RAM_TAKE; end   // the RAM reads on this clock
   RAM_TAKE: begin
    word<=taken; bit_n<=bit_n+width;
    entry<=last_entry ? 15'd0 : entry+1'b1;
    if(last_entry) ram<=ram+1'b1;
    if(bit_n+width==7'd64) begin
     ss_din<=taken; ss_rnw<=0; ss_adr<={9'd0,word_index,1'b0}; ss_ena<=1;
     after_bus<=last_entry && last_ram ? HOLD : RAM_READ; state<=BUS;
    end else state<=RAM_READ;
   end
   // ---- load: RAM entries from the image, one write per clock
   RAM_WRITE: begin
    ss_ram_own<=1;
    if(bit_n==7'd64) begin
     ss_ram_ce<=0; ss_ram_we<=0;
     ss_rnw<=1; ss_adr<={9'd0,word_index,1'b0}; ss_ena<=1; after_bus<=RAM_WRITE; state<=BUS;
    end else begin
     ss_ram_idx<={4'd0,ram}; ss_ram_ad<=entry[13:0]; ss_ram_di<=entry_in; ss_ram_ce<=1; ss_ram_we<=1;
     bit_n<=bit_n+width;
     entry<=last_entry ? 15'd0 : entry+1'b1;
     if(last_entry) begin ram<=ram+1'b1; if(last_ram) state<=RAM_LAST; end
    end
   end
   RAM_LAST: begin ss_ram_ce<=0; ss_ram_we<=0; state<=HOLD; end   // the last write happens on this clock
   HOLD: begin
    // RAM outputs come from the shadows until each port's next read
    ss_ram_own<=0; ss_ram_ce<=0; ss_ram_we<=0;
    if(!refused) ss_hold_set<=1;
    wait_n<=0; state<=RELEASE;
   end
   RELEASE: begin
    ss_run<=1;
    wait_n<=wait_n+1'b1;
    if(wait_n==4'd3) begin
     if(loading && !refused) state_loaded<=1;
     state<=IDLE;
    end
   end
   default: state<=IDLE;
  endcase
 end
endmodule
