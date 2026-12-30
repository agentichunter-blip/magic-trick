// TLCS-900/H microcoded engine: full instruction set, interrupts, micro-DMA and HALT (build step 3 of DESIGN.md).
// The instructions live in microcode.py. Missing on purpose: pause and the save-state port.
//
// Interrupt and DMA requests are sampled once per state, one clock after `ce`, and decided in the next clock,
// the one that also looks up the microcode address of the next instruction. An accepted event starts at a fixed
// microcode word: 0 reset, 1 interrupt, 2 micro-DMA, 3 a repeated string instruction broken off by a request.
//
// One Toshiba state = one `ce` = 16 clocks. A micro-op takes 2 clocks:
//   A: micro-word is out of its RAM, register RAM is addressed
//   B: operands -> ALU -> register RAM / latches, next micro-word is addressed
// Decoding an instruction byte takes 2 clocks (D1: table lookup, D2: micro-word lookup).
module t9m_engine #(parameter REQ2 = 1) (   // REQ2: second set of address/data latches for a request the bus has not taken yet
	input  wire        clk, ce, reset,
	// bus unit
	output wire        dreq, dwe,
	output wire [23:0] daddr,
	output wire [2:0]  dbytes,
	output wire [31:0] dwdata,
	input  wire [31:0] drdata,
	input  wire        ddone, d_act, d_bus_t1,
	output wire        q_flush, q_redirect, q_pop,
	output wire [23:0] q_new_pc,
	output wire        prefetch_hold, chain_hold,
	input  wire [7:0]  q_byte,
	input  wire [2:0]  q_count,
	// retirement trace, same meaning as the reference core
	output reg         trace_valid,
	output wire [23:0] trace_pc,
	output wire [15:0] trace_sr,
	output wire        halted,
	// interrupt controller and micro-DMA requests, same meaning as the reference core
	input  wire        int_req, input wire [2:0] int_level, input wire [7:0] int_vector, output wire int_ack,
	input  wire        halt_release,
	input  wire [3:0]  dma_req, output wire [3:0] dma_ack, dma_end,
	input  wire        wait_gfx,             // this wait state is graphics arbitration, not slow memory
	// microcode / table load port: also keeps synthesis from folding unused bits away
	input  wire        ld_u, ld_t,
	input  wire [9:0]  ld_a,
	input  wire [53:0] ld_d
);
	// ------------------------------------------------------------------ control stores
	reg  [2:0]  st;
	localparam D1 = 3'd0, D2 = 3'd1, UA = 3'd2, UB = 3'd3, DONE = 3'd4, BOOT = 3'd5, FRAME = 3'd6, HALT = 3'd7;

	reg  [1:0]  map;
	wire [53:0] u, t;
	wire [9:0]  unext;
	wire        u_re, u_rep;
	t9m_store #("generated/microcode.hex") u_rom (.clk(clk), .re(u_re), .ra(unext), .rd(u), .we(ld_u), .wa(ld_a), .wd(ld_d));
	t9m_store #("generated/dispatch.hex")  u_tab (.clk(clk), .re(st == D1), .ra({map, q_byte}), .rd(t), .we(ld_t), .wa(ld_a), .wd(ld_d));

	wire [9:0] u_nx  = u[9:0];
	wire [2:0] u_seq = {1'b0, u[11:10]};
	wire       u_syn = u[12];                    // wait until `swait` has run out
	wire [2:0] u_cnd = u[15:13];
	wire [1:0] u_hs  = u[17:16];
	wire [1:0] u_sz  = u[19:18];
	wire [4:0] u_alu = u[24:20];
	wire [2:0] u_as  = u[27:25];
	wire [3:0] u_ar  = u[31:28];
	wire [2:0] u_bs  = u[34:32];
	wire [3:0] u_br  = u[38:35];
	wire       u_rw  = u[39];
	wire [2:0] u_dst = u[42:40];
	wire [3:0] u_fl  = u[46:43];
	wire [2:0] u_bus = u[49:47];
	wire [2:0] u_shc = u[52:50];
	wire       u_tk  = u[53];

	wire [9:0] t_ua  = t[9:0];
	wire [4:0] t_alu = t[14:10];
	wire [1:0] t_osz = t[16:15];
	wire [1:0] t_csz = t[18:17];
	wire [1:0] t_nm  = t[20:19];
	wire [3:0] t_fr  = t[24:21];
	wire [5:0] t_sB  = t[30:25], t_sW = t[36:31], t_sL = t[42:37];
	wire       t_pfx = t[46], t_dir = t[47];

	// ------------------------------------------------------------------ instruction latches
	reg  [2:0] ir_r;             // register field of the class byte
	reg  [3:0] ir_R;             // low nibble of the opcode byte
	reg  [1:0] csz, osz;
	reg  [4:0] ir_alu;
	reg  [3:0] ir_fr;
	reg  [7:0] ib, rc;           // last popped byte; latched register code
	reg        half, cc, zacc, pacc, sgn, zlast;
	reg        rcf, ss, sd, an, halt;            // r comes from `rc`; divide signs and 17th remainder bit; HALT seen
	reg  [23:0] pc;
	reg  [31:0] mar;
	reg  [31:0] mdr, sh;
	reg        shc, shrun, cntld;
	reg  [4:0] cnt;
	reg  [2:0] ifl; reg [1:0] rfp; reg [5:0] f;     // f = S Z H V N C
	wire fS = f[5], fZ = f[4], fH = f[3], fV = f[2], fN = f[1], fC = f[0];
	assign trace_sr = {1'b1, ifl, 1'b1, 1'b0, rfp, fS, fZ, 1'b0, fH, 1'b0, fV, fN, fC};
	assign trace_pc = pc;
	// ------------------------------------------------------------------ events between instructions
	reg        c0, c1;                       // first two clocks of a state
	reg        ih, hr; reg [2:0] il; reg [3:0] dh;                                // requests as sampled for this state
	reg        shadow, sarm;                 // one instruction without interrupts after interrupt entry and RETI
	reg  [1:0] evk;                          // which fixed microcode word to start at
	reg        iack, dack, dmae, tck, tcp;   // acknowledges for the end of this state; in a DMA transfer; count written, look at zlast next; its count ran out
	reg  [1:0] ch; reg [2:0] evl;            // DMA channel; accepted interrupt level
	reg        rfl, rflp, hp;                // flush the queue in the next state, without a redirect; HALT pin
	reg        bnd, boot;
	wire       irqw  = ih && (il >= ifl);
	wire       irqk  = irqw && !shadow;
	wire       dmak  = (dh != 4'd0) && (ifl != 3'd7);
	wire       sirq  = irqw || dmak;         // string instructions ignore the shadow
	wire       bndy  = c1 && bnd && !boot && ((st == D1) || (st == D2));
	wire       ev_d  = bndy && dmak && !(irqk && (il == 3'd7));
	wire       ev_i  = irqk && ((bndy && !ev_d) || (c1 && (st == HALT)));
	wire       ev    = ev_d || ev_i;
	assign int_ack  = ce && iack;
	assign dma_ack  = {4{ce && dack}} & (4'd1 << ch);
	assign dma_end  = {4{ce && tcp}}  & (4'd1 << ch);
	assign halted   = hp;

	// ------------------------------------------------------------------ sizes and halves
	wire       is_long_addr = (u_hs == 2'd3);
	wire [1:0] rsz = (u_sz == 2'd0) ? osz : (u_sz == 2'd3) ? csz : (u_sz - 2'd1);   // 0 B, 1 W, 2 L
	wire       byt = !is_long_addr && (rsz == 2'd0);
	assign     u_rep = !half && (is_long_addr || ((u_hs == 2'd2) && (rsz == 2'd2)));
	wire       hi  = half || (u_hs == 2'd1);

	// ------------------------------------------------------------------ register addressing
	function automatic [9:0] regaddr(input [3:0] k, input [7:0] q);   // {no such register, 0, byte lane, address[6:0]}
		reg [7:0] c; reg [2:0] r; reg [1:0] bank; reg sh_f, pr, up, no;
	begin
		r = ir_R[2:0]; sh_f = 1'b1; c = 8'd0; pr = (k[3:1] == 3'b101);
		case (k)
			4'd0:    r = ir_R[2:0];
			4'd1:    begin r = ir_r; sh_f = !rcf; c = rc; end
			4'd2:    begin sh_f = 1'b0; c = rc; end
			4'd3:    begin sh_f = 1'b0; c = q; end
			4'd4:    begin sh_f = 1'b0; c = 8'hE0; end           // XWA / A
			4'd5:    begin sh_f = 1'b0; c = 8'hE4; end           // XBC
			4'd6:    begin sh_f = 1'b0; c = 8'hFC; end           // XSP
			4'd7:    begin sh_f = 1'b0; c = 8'hEC; end           // XHL
			4'd8:    begin sh_f = 1'b0; c = 8'hE8; end           // XDE
			4'd9:    r = ir_r - 3'd1;
			4'd10:   r = (osz == 2'd0) ? {1'b0, ir_R[2:1]} : ir_R[2:0];              // multiply/divide pair, halves by u_hs
			4'd11:   begin r = (osz == 2'd0) ? {1'b0, ir_r[2:1]} : ir_r; sh_f = !rcf; c = rc; end
			default: ;
		endcase
		if (sh_f) c = (byt && !pr) ? {4'hE, r[2:1], 1'b0, ~r[0]} : {3'b111, r[2], r[1:0], 2'b00};
		bank = c[7] ? (c[5] ? rfp : rfp - 2'd1) : c[5:4];
		up   = (hi && (is_long_addr || (rsz == 2'd2) || (pr && !byt) || (k == 4'd14))) ||
		       (c[1] && !is_long_addr && (rsz != 2'd2) && !(pr && (osz != 2'd0)));
		no   = (c[7] ^ c[6]) || (c[7:4] == 4'hC);
		case (k)
			4'd12:   regaddr = {3'b000, 2'b01, q[5:2], q[1] | (hi && (rsz == 2'd2))};   // control registers
			4'd13:   regaddr = {3'b000, 7'd62};                                       // INTNEST
			4'd14:   regaddr = {3'b000, 6'd36, up};                                   // F' and a scratch word
			4'd15:   regaddr = {3'b000, 7'd74};                                       // scratch
			// in a DMA transfer kinds 4-7 are the channel's source, destination, count and mode
			default: regaddr = (dmae && (k[3:2] == 2'b01)) ? {3'b000, 2'b01, k[1], k[0] & ~k[1], ch, (k[1] & k[0]) | hi} : no ? {3'b100, 7'd127} : {1'b0, 1'b0, pr ? hi : c[0], (c[7:4] == 4'hF) ? {4'b1000, c[3:2], up} : {2'b00, bank, c[3:2], up}};
		endcase
	end
	endfunction
	wire [9:0] aa = regaddr(u_ar, q_byte);
	wire [9:0] ab = regaddr(u_br, q_byte);
	reg        la, lb;

	// ------------------------------------------------------------------ operands
	localparam SINC = 3'd0, SJMP = 3'd1, SDSP = 3'd2, SEND = 3'd3;
	wire [15:0] doa, dob, res;
	wire [15:0] ra = byt ? {8'd0, la ? doa[15:8] : doa[7:0]} : doa;
	wire [15:0] rb = byt ? {8'd0, lb ? dob[15:8] : dob[7:0]} : dob;
	wire [15:0] dr = hi ? drdata[31:16] : drdata[15:0];
	wire [15:0] shh = hi ? sh[31:16] : sh[15:0];
	reg  [15:0] a0, b0;
	always @(*) begin
		case (u_as)
			3'd0: a0 = ra;
			3'd1: a0 = 16'd0;
			3'd2: a0 = hi ? {8'd0, pc[23:16]} : pc[15:0];
			3'd3: a0 = shh;
			3'd4: a0 = trace_sr;
			3'd5: a0 = dr;
			3'd6: a0 = {sh[30:16], byt ? sh[7] : sh[15]};                         // divide step
			3'd7: a0 = hi ? mar[31:16] : mar[15:0];
		endcase
	end
	// decimal adjust constant
	wire [7:0] di = ra[7:0];
	wire       dl9 = di[3:0] > 4'h9;
	reg  [7:0] fix;
	always @(*) begin
		if (fC)       fix = (fH || dl9) ? 8'h66 : 8'h60;
		else if (fH)  fix = (di < 8'h9a) ? 8'h06 : 8'h66;
		else if (dl9) fix = (di[7:4] > 4'h8) ? 8'h66 : 8'h06;
		else          fix = (di[7:4] > 4'h9) ? 8'h60 : 8'h00;
	end
	reg [15:0] misc;
	reg  [3:0] top;                                                               // highest set bit of sh, for the bit search
	integer n;
	always @(*) begin top = 4'd0; for (n = 1; n < 16; n = n + 1) if (sh[n]) top = n[3:0]; end
	wire [3:0] bitno = {cnt[3] & (u_nx[3] | !byt), cnt[2:0]};
	always @(*) begin
		casez (u_nx[3:0])
			4'd0: misc = {12'd0, ir_R[2:0] == 3'd0, ir_R[2:0]};                   // 1-8
			4'd1: misc = {8'd0, fix};
			4'b?010: misc = 16'd1 << bitno;
			4'd3: misc = {11'd0, osz != 2'd0, osz == 2'd0, 3'd0};                 // 8 or 16
			4'd4: misc = {13'd0, ir_R[2:0]};
			4'd5: misc = {13'd0, rsz == 2'd2, rsz == 2'd1, rsz == 2'd0};          // operand size in bytes
			4'd6: misc = {12'd0, 4'd1 << q_byte[1:0]};
			4'd7: misc = {11'd0, ir_R[2:0], 2'd0};
			4'd8: misc = {16{sgn}};
			default: misc = {12'd0, top ^ {4{!ir_R[0]}}};                        // bit search result
		endcase
	end
	always @(*) begin
		case (u_bs)
			3'd0: b0 = rb;
			3'd1: b0 = dr;
			3'd2: b0 = (half || (u_seq == SJMP)) ? 16'd0 : {6'd0, u_nx};
			3'd3: b0 = half ? {16{sgn}} : {q_byte, ib};
			3'd4: b0 = half ? {16{sgn}} : {{8{q_byte[7]}}, q_byte};
			3'd5: b0 = half ? 16'd0 : {8'd0, q_byte};
			3'd6: b0 = shh;
			3'd7: b0 = half ? 16'd0 : misc;
		endcase
	end
	wire [15:0] opa = {a0[15:8] & {8{!byt}}, a0[7:0]};
	wire [15:0] opb = {b0[15:8] & {8{!byt}}, b0[7:0]};

	// ------------------------------------------------------------------ ALU
	wire [4:0] op   = (u_alu == 5'd31) ? ir_alu : u_alu;
	wire       aop  = !op[3];
	wire       daa  = (op[2:0] == 3'd7);
	wire       t16  = byt ? sh[23] : sh[31];                                      // bit shifted out of the partial remainder
	wire       sdiv = op[4] & op[1];                                              // signed divide step: add or subtract by sign
	wire       sub  = daa ? fN : (op[2] & !(sdiv & t16));
	wire       cin  = (half || (op[4] && !op[1])) ? cc : (op[2:0] == 3'd1) ? fC : (op[2:0] == 3'd5) ? ~fC : (op[2:0] == 3'd2) ? 1'b1 : sub;
	wire [15:0] bg  = opb & {16{(op[2:0] != 3'd3) | sh[0]}};                    // multiply gates the addend
	wire [15:0] bi  = bg ^ {{8{sub & !byt}}, {8{sub}}};
	wire [16:0] sum = {1'b0, opa} + {1'b0, bi} + {16'd0, cin};
	wire       cry  = byt ? sum[8] : sum[16];
	reg  [15:0] lg;
	integer i;
	always @(*) begin
		lg = opb;
		case (op[2:0])
			3'd0: lg = opa & opb;
			3'd1: lg = opa | opb;
			3'd2: lg = opa ^ opb;
			3'd3: lg = opb;
			3'd4: lg = op[4] ? {8'd0, opb[3:0], opa[3:0]} : ~opa;                 // nibble merges for RLD and RRD
			3'd5: lg = op[4] ? {8'd0, opa[3:0], opb[7:4]} : (opa & ~opb);
			3'd6: for (i = 0; i < 16; i = i + 1) lg[i] = opb[15-i];
			3'd7: lg = {{8{opb[7]}}, opb[7:0]};
		endcase
	end
	assign res = aop ? sum[15:0] : lg;
	wire sa = byt ? opa[7] : opa[15], sb = byt ? bi[7] : bi[15], sr_ = byt ? res[7] : res[15];
	wire z_now = (res[7:0] == 8'd0) && (byt || (res[15:8] == 8'd0));
	wire z_all = z_now && (!half || zacc);
	wire p_now = (^res[7:0]) ^ (!byt & ^res[15:8]) ^ (half & pacc);
	wire v_add = (sa == sb) && (sa != sr_);
	wire h_add = opa[4] ^ opb[4] ^ sum[4];
	wire lng   = (rsz == 2'd2);

	// ------------------------------------------------------------------ sequencing
	reg  q_pop_r, bflush, redir;      // bflush holds the queue empty through reset
	reg  [4:0] swait;                    // states to let pass: the original's shifter, multiplier and multi-access sequences
	wire byte_ok  = (q_count != 3'd0) && !q_pop_r && !bflush && !rfl;
	reg  mreq, mreq_c, mpend, mwe, mwe_r, rdbusy, mlong, mlong_r;
	reg  [1:0] mn;
	wire mar_busy = mreq || ((REQ2 == 0) && mpend && !d_act && !ddone);
	reg  [23:0] mar2; reg [31:0] mdr2; reg [1:0] mn2;
	wire take     = u_tk && !half;
	wire stall    = (take && !byte_ok) || shrun || cntld || (u_syn && (swait != 5'd0)) ||
	                (((u_bs == 3'd1) || (u_as == 3'd5)) && rdbusy) ||
	                (((u_dst == 3'd2) || (u_dst == 3'd3) || ((u_bus != 3'd0) && (u_bus < 3'd5))) && mar_busy);
	reg  cc_t;
	always @(*) begin
		case (ir_R[2:0])
			3'd0: cc_t = 1'b0;
			3'd1: cc_t = fS ^ fV;
			3'd2: cc_t = (fS ^ fV) | fZ;
			3'd3: cc_t = fZ | fC;
			3'd4: cc_t = fV;
			3'd5: cc_t = fS;
			3'd6: cc_t = fZ;
			3'd7: cc_t = fC;
		endcase
	end
	reg cond, cx;
	always @(*) begin
		case (u_br)
			4'd0:    cx = (q_byte[1:0] == 2'd0);     // forms of the indexed address byte
			4'd1:    cx = (q_byte == 8'h13);
			4'd2:    cx = (q_byte[7:3] == 5'd0) && (q_byte[1:0] == 2'd3);
			4'd3:    cx = q_byte[2];
			4'd4:    cx = ss;
			4'd5:    cx = sd;
			4'd6:    cx = an;
			4'd7:    cx = cc;
			4'd8:    cx = fC;
			4'd9:    cx = fV;
			4'd10:   cx = sh[0];
			4'd11:   cx = an ^ sd;
			default: cx = ss ^ sd;
		endcase
	end
	always @(*) begin
		case (u_cnd)
			3'd0: cond = 1'b1;
			3'd1: cond = ~(cc_t ^ ir_R[3]);          // condition code false
			3'd2: cond = (osz == 2'd0);
			3'd3: cond = zlast;
			3'd4: cond = (cnt != 5'd1);              // loop
			3'd5: cond = lng;
			3'd6: cond = fZ;
			3'd7: cond = cx;
		endcase
	end
	reg [9:0] upc;
	wire go_b  = (st == UB);
	wire last  = go_b && !u_rep;
	assign unext = (st == BOOT) ? {8'd0, evk} : (st == D2) ? t_ua : ((u_seq == SJMP) && cond) ? u_nx : (upc + 10'd1);
	assign u_re  = (st == BOOT) || (st == D2) || last;

	// state accounting: `bal` is the number of states this instruction still owes
	reg  signed [7:0] bal;
	reg  [4:0] mgfx;                     // states of the running access lost to graphics arbitration
	reg  ist, str_on;                    // string instructions do not pay for those
	reg  [3:0] u_nxf;                    // states of the next string iteration
	reg  mrun; reg [4:0] mtick;
	wire mem_free = !mpend || ddone;
	wire iss      = mreq && mem_free;
	wire over     = mrun && !ddone && (mtick >= ((mlong_r ? 5'd5 : 5'd3) + (str_on ? mgfx : 5'd0)));
	wire settled  = (st == DONE) && (!mreq || mem_free) && (swait == 5'd0);
	wire retire   = ce && settled && (boot || (bal + $signed({7'd0, over})) <= 8'sd1);
	// 16-bit multiply and divide start late by the previous instruction's bus transactions, less one
	reg  [1:0] tc, pk; reg tod, tfst, tmem;
	wire [2:0] tcn = {1'b0, tc} + {2'd0, q_pop_r && !tod && !tfst} + {2'd0, tmem};
	wire       frame_ok = ce && (st == FRAME) && ((bal + $signed({7'd0, over})) <= 8'sd1);
	wire [1:0] nosz = (t_osz == 2'd3) ? csz : t_osz;
	reg  [7:0] badd;
	always @(*) begin
		badd = 8'd0;
		if (ev)                            badd = 8'd0;
		else if (st == D2)                 badd = t_pfx ? {5'd0, t[45:43]} : {2'd0, (nosz == 2'd0) ? t_sB : (nosz == 2'd1) ? t_sW : t_sL};
		else if (cntld)                    badd = {5'd0, cnt[4:2]};
		else if (last && (u_bus == 3'd5))  badd = {{4{u_nx[3]}}, u_nx[3:0]};     // -8 to 7
		else if (last && (u_bus == 3'd7) && !u_nx[9]) badd = {6'd0, pk};
	end

	assign q_pop      = q_pop_r;
	assign q_redirect = redir;
	assign q_flush    = redir | bflush | rfl;
	assign q_new_pc   = pc;
	// a taken branch stops prefetch chaining, but only once its last byte is the next one
	reg    ch_r, ph_r;
	assign chain_hold = ((st == UA || st == UB) && u_tk && ((u_dst == 3'd1) || (u_shc == 3'd5)) && (half || !q_pop_r)) || ch_r;
	assign prefetch_hold = (mpend && !ddone && mreq && (!mwe || mreq_c)) || ph_r;
	assign dreq   = (mpend && !ddone) || iss;
	assign dwe    = iss ? mwe : mwe_r;
	wire   cur    = (REQ2 == 0) || iss;
	wire [1:0] mnx = cur ? mn : mn2;
	assign daddr  = cur ? mar[23:0] : mar2;
	assign dbytes = (mnx == 2'd0) ? 3'd1 : (mnx == 2'd1) ? 3'd2 : 3'd4;
	assign dwdata = cur ? mdr : mdr2;

	// ------------------------------------------------------------------ shift pair
	wire [2:0] so   = ir_R[2:0];
	wire       smsb = byt_s ? sh[7] : wrd_s ? sh[15] : sh[31];
	wire       byt_s = (osz == 2'd0), wrd_s = (osz == 2'd1);
	reg        fill;
	always @(*) begin
		case (so)
			3'd0:    fill = smsb;
			3'd1:    fill = sh[0];
			3'd2, 3'd3: fill = shc;
			3'd5:    fill = smsb;
			default: fill = 1'b0;
		endcase
	end
	wire [3:0]  cn  = res[3:0];
	wire        dq  = sdiv ? ~sr_ : (cry ^ t16);                                  // divide: quotient bit
	wire        dw  = dq | sdiv;
	wire        sdir = so[0];                                                     // 1 = right

	integer j;
	always @(posedge clk) begin
		trace_valid <= retire ? !boot : (ce ? 1'b0 : trace_valid);
		c0 <= ce; c1 <= c0;
		tck <= 1'b0; if (tck && zlast) tcp <= 1'b1;
		if (c0) begin ih <= int_req; il <= int_level; hr <= halt_release; dh <= dma_req; end
		if (ce) begin
			iack <= 1'b0; dack <= 1'b0; tcp <= 1'b0; rfl <= rflp; rflp <= 1'b0;
			hp <= halt && !((st == HALT) && hr);
			str_on <= ist && (st != DONE);
			if (iack) evl <= il;
			if (retire) begin
				evk <= 2'd0; dmae <= 1'b0; ist <= 1'b0;
				if (!dmae) begin shadow <= sarm && !boot; sarm <= 1'b0; end
			end
		end
		// ---- once per state
		if (ce) begin
			mreq_c <= mreq && !iss;
			if (q_pop_r) begin ib <= q_byte; q_pop_r <= 1'b0; end
			if (iack) ib <= int_vector;
			redir <= 1'b0; ch_r <= 1'b0; ph_r <= 1'b0;
			if (iss) begin mpend <= 1'b1; mreq <= 1'b0; mwe_r <= mwe; mlong_r <= mlong; mar2 <= mar[23:0]; mdr2 <= mdr; mn2 <= mn; end
			else if (ddone) mpend <= 1'b0;
			if (mrun && !ddone) begin mtick <= mtick + 5'd1; if (wait_gfx) mgfx <= mgfx + 5'd1; end
			if (((mpend && !(mrun && !ddone)) || iss) && d_bus_t1) begin mrun <= 1'b1; mtick <= 5'd2; mgfx <= 5'd0; end
			else if (ddone) mrun <= 1'b0;
			bflush <= boot;
		end
		// data of a finished read may be used until the next read goes out
		if (ce && iss && !mwe) rdbusy <= 1'b1;
		else if (ddone && !mwe_r && mpend) rdbusy <= 1'b0;
		if (((st == D2) && !ev) || (last && u_tk && (u_dst != 3'd1))) pc <= pc + 24'd1;
		if (ce) begin
			if (retire && !boot) begin pk <= tcn[2] ? 2'd3 : tcn[1:0]; tc <= 2'd0; tod <= 1'b0; tfst <= 1'b1; tmem <= 1'b0; end
			else if (q_pop_r) begin tod <= ~tod; tfst <= 1'b0; if (!tod && !tfst && (tc != 2'd3)) tc <= tc + 2'd1; end
		end
		// states owed
		if (ce && retire && !boot) bal <= 8'd0;
		else if (frame_ok) bal <= {4'd0, u_nxf};
		else               bal <= bal + badd + {8{ce && !bnd && !over}} + {7'd0, ce && bnd && over};

		cntld <= 1'b0;
		if (cntld) begin shrun <= 1'b1; if (cnt[4:2] != 3'd0) swait <= {2'd0, cnt[4:2]}; end
		else if (ce && swait != 5'd0) swait <= swait - 5'd1;
		if (shrun) begin
			cnt <= cnt - 5'd1;
			if (cnt == 5'd1) shrun <= 1'b0;
			shc <= so[0] ? sh[0] : smsb;
			if (sdir) sh <= {byt_s | wrd_s ? sh[31] : fill, sh[31:17], wrd_s ? fill : sh[16], sh[15:9], byt_s ? fill : sh[8], sh[7:1]};
			else       sh <= {sh[30:0], fill};
		end

		case (st)
			BOOT: begin st <= UA; upc <= {8'd0, evk}; end
			D1:   if (byte_ok) st <= D2;
			D2: begin
				q_pop_r <= 1'b1;
				bnd     <= 1'b0;
				half    <= 1'b0;
				upc     <= t_ua;
				ir_R    <= q_byte[3:0];
				if (t_pfx) begin
					ir_r <= q_byte[2:0]; csz <= t_csz; map <= t_nm; rcf <= 1'b0;
				end else begin
					osz <= nosz; ir_alu <= t_alu; ir_fr <= t_fr; map <= 2'd0; ist <= t[48];
				end
				st <= t_dir ? D1 : UA;
			end
			UA: if (!stall) begin
				la <= aa[7]; lb <= ab[7];
				st <= UB;
			end
			UB: begin
				cc   <= cry;
				zacc <= z_all;
				pacc <= p_now;
				if (!half) sgn <= byt ? opb[7] : opb[15];
				zlast <= z_all;
				if (take) q_pop_r <= 1'b1;
				half <= u_rep;
				st   <= UA;
				if (last) begin
					upc <= unext;
					case (u_seq)
						SDSP: st <= D1;
						SEND: st <= DONE;
						default: ;
					endcase
					case (u_bus)
						3'd1, 3'd2, 3'd3, 3'd4: begin
							mreq  <= 1'b1;
							mwe   <= !u_bus[0];
							if (u_bus[0]) rdbusy <= 1'b1;
							if (u_shc == 3'd7) mreq_c <= 1'b1; else tmem <= 1'b1;
							mn    <= (u_bus > 3'd2) ? 2'd2 : rsz;
							mlong <= (u_bus > 3'd2) || (rsz == 2'd2);
						end
						3'd6: swait <= u_nx[4:0];
						3'd7: if (u_nx[9]) begin u_nxf <= u_nx[3:0]; if (sirq) begin st <= BOOT; evk <= 2'd3; end else st <= FRAME; end else swait <= {3'd0, pk};
						default: ;
					endcase
				end
				case (u_dst)
					3'd1: begin
						if (hi) pc[23:16] <= res[7:0]; else pc[15:0] <= res;
						if (last) begin if (evk == 2'd3) rflp <= 1'b1; else if ((u_hs == 2'd3) || (u_seq == SEND)) redir <= !boot; end   // not for half of an address: the console sees the bus between states
					end
					3'd2: if (hi) mar[31:16] <= res; else mar[15:0] <= res;
					3'd3: if (hi) mdr[31:16] <= res; else mdr[15:0] <= res;
					3'd4: if (hi) sh[31:16] <= res; else sh[15:0] <= res;
					3'd5: begin ifl <= res[14:12]; rfp <= res[9:8]; f <= {res[7:6], res[4], res[2:0]}; end
					3'd6: begin cnt <= {cn == 4'd0, cn}; cntld <= (u_shc == 3'd1); shc <= fC; end
					3'd7: case (u_nx[2:0])
						3'd0: ifl <= q_byte[2:0];
						3'd1: rfp <= q_byte[1:0];
						3'd2: rfp <= rfp + 2'd1;
						3'd3: rfp <= rfp - 2'd1;
						3'd4: halt <= 1'b1;
						3'd5: ss <= byt ? opb[7] : opb[15];
						3'd6: sd <= byt ? opb[7] : opb[15];
						default: if (dmae) osz <= {opb[1], opb[0] & ~opb[1]};        // DMA transfer size
						         else ifl <= evl + {2'd0, evl != 3'd7};             // interrupt entry: mask up to its own level
					endcase
					default: ;
				endcase
				if (u_rw && (u_ar == 4'd13)) sarm <= 1'b1;
				if (u_rw && dmae && (u_ar == 4'd6)) tck <= 1'b1;
				case (u_shc)
					3'd2: begin                                                    // multiply step
						if (byt) sh <= {8'd0, cry, res[7:1], 8'd0, res[0], sh[7:1]};
						else     sh <= {cry, res, sh[15:1]};
						cnt <= cnt - 5'd1;
					end
					3'd3: begin                                                    // divide step
						if (byt) sh <= {8'd0, dw ? res[7:0] : opa[7:0], 8'd0, sh[6:0], dq};
						else     sh <= {dw ? res : opa, sh[14:0], dq};
						an  <= t16 ^ cry ^ sub;
						cnt <= cnt - 5'd1;
					end
					3'd4: begin rc <= q_byte; rcf <= 1'b1; end
					3'd5: ch_r <= !ce;
					3'd6: ph_r <= !ce;
					default: ;
				endcase
				// flags: S Z H V N C
				case ((u_fl == 4'd15) ? ir_fr : u_fl)
					4'd1: f <= {sr_, z_all, h_add & !lng, v_add, sub, cry ^ sub};          // add, subtract, compare
					4'd2: if (byt) f <= {sr_, z_all, h_add, v_add, sub, fC};               // INC/DEC register
					4'd3: f <= {sr_, z_all, h_add, v_add, sub, fC};                        // INC/DEC memory
					4'd4: f <= {sr_, z_all, 1'b1, ~p_now & !lng, 2'b00};                   // AND
					4'd5: f <= {sr_, z_all, 1'b0, ~p_now & !lng, 2'b00};                   // OR, XOR
					4'd6: begin f[3] <= 1'b1; f[1] <= 1'b1; end                            // CPL
					4'd7: f <= {sr_, z_all, 1'b0, ~p_now, 1'b0, shc};                      // shifts
					4'd8: f[0] <= (ir_alu[1:0] == 2'd0) ? (fC & !z_now) : (ir_alu[1:0] == 2'd1) ? (fC | !z_now) : (ir_alu[1:0] == 2'd2) ? (fC ^ !z_now) : !z_now;   // bit into carry
					4'd9: f <= {res[7:6], res[4], res[2:0]};                               // load F
					4'd10: f <= {sr_, z_all, h_add, ~p_now, fN, fC | (cry ^ sub)};         // DAA
					4'd11: f <= {sr_, z_all, 1'b1, fV, 1'b0, fC};                          // BIT
					4'd12: f[2] <= cry | ((u_as == 3'd6) & t16);                           // V from the carry
					4'd13: begin f[3] <= 1'b0; f[1] <= 1'b0; f[0] <= res[0]; end
					4'd14: f <= {fS, z_all, 1'b1, fV, 1'b0, fC};                           // TSET
					default: ;
				endcase
			end
			FRAME: if (sirq) begin st <= BOOT; evk <= 2'd3; end else if (frame_ok) st <= UA;
			HALT: if (ce && hr) begin st <= D1; halt <= 1'b0; end
			DONE: if (retire) begin st <= halt ? HALT : D1; bnd <= 1'b1; map <= 2'd0; boot <= 1'b0; end
			default: st <= BOOT;
		endcase
		if (ev) begin
			st <= BOOT; evk <= ev_d ? 2'd2 : 2'd1; iack <= ev_i; dack <= ev_d; dmae <= ev_d; halt <= 1'b0;
			ch <= dh[0] ? 2'd0 : dh[1] ? 2'd1 : dh[2] ? 2'd2 : 2'd3;
			bnd <= 1'b0; q_pop_r <= 1'b0; map <= 2'd0; half <= 1'b0; ist <= 1'b0;
		end
		if (reset) begin
			c0 <= 1'b0; c1 <= 1'b0; ih <= 1'b0; hr <= 1'b0; dh <= 4'd0; shadow <= 1'b0; sarm <= 1'b0; evk <= 2'd0; iack <= 1'b0; dack <= 1'b0; dmae <= 1'b0;
			tck <= 1'b0; tcp <= 1'b0; rfl <= 1'b0; rflp <= 1'b0; hp <= 1'b0; ist <= 1'b0; str_on <= 1'b0;
			st <= BOOT; map <= 2'd0; half <= 1'b0; upc <= 10'd0; boot <= 1'b1; bnd <= 1'b1; bflush <= 1'b1;
			q_pop_r <= 1'b0; ch_r <= 1'b0; ph_r <= 1'b0; halt <= 1'b0; rcf <= 1'b0; pk <= 2'd0; tc <= 2'd0; tod <= 1'b0; tfst <= 1'b1; tmem <= 1'b0; ir_alu <= 5'd0; redir <= 1'b0; mreq <= 1'b0; mreq_c <= 1'b0; mpend <= 1'b0; mrun <= 1'b0;
			rdbusy <= 1'b0; mwe <= 1'b0; mwe_r <= 1'b0; shrun <= 1'b0; cntld <= 1'b0; swait <= 5'd0; bal <= 8'd0; trace_valid <= 1'b0;
			ifl <= 3'd7; rfp <= 2'd0; f <= 6'd0; osz <= 2'd0; csz <= 2'd0;
		end
	end

	t9m_regs u_regs (.clk(clk), .cea(st == UA || (go_b && u_rw)), .wea(go_b && u_rw && !aa[9]), .be(byt ? {la, !la} : 2'b11),
	                 .aa(aa[6:0]), .dia({byt ? res[7:0] : res[15:8], res[7:0]}), .doa(doa),
	                 .ceb(st == UA), .ab(ab[6:0]), .dob(dob));
endmodule

// 1,024 x 54 control store: three block RAMs, one read port and one load port.
module t9m_store #(parameter INIT = "") (
	input wire clk, re, we, input wire [9:0] ra, wa, input wire [53:0] wd, output reg [53:0] rd
);
	reg [53:0] m [0:1023] /* synthesis syn_ramstyle = "block_ram" */;
	initial $readmemh(INIT, m);
	always @(posedge clk) begin
		if (we) m[wa] <= wd;
		if (re) rd <= m[ra];
	end
endmodule

// Register RAM: port A reads then writes back, port B reads. One block RAM.
module t9m_regs (
	input wire clk, cea, wea, ceb, input wire [1:0] be, input wire [6:0] aa, ab,
	input wire [15:0] dia, output wire [15:0] doa, dob
);
`ifdef GOWIN
	DPB #(.READ_MODE0(1'b0), .READ_MODE1(1'b0), .WRITE_MODE0(2'b00), .WRITE_MODE1(2'b00),
	      .BIT_WIDTH_0(16), .BIT_WIDTH_1(16), .BLK_SEL_0(3'b000), .BLK_SEL_1(3'b000), .RESET_MODE("SYNC"))
	r (.CLKA(clk), .CLKB(clk), .CEA(cea), .CEB(ceb), .OCEA(1'b1), .OCEB(1'b1), .RESETA(1'b0), .RESETB(1'b0),
	   .WREA(wea), .WREB(1'b0), .BLKSELA(3'b000), .BLKSELB(3'b000),
	   .ADA({3'd0, aa, 2'b00, be}), .ADB({3'd0, ab, 4'b0011}), .DIA(dia), .DIB(16'd0), .DOA(doa), .DOB(dob));
`else
	reg [15:0] m [0:127] /* verilator public_flat_rd */;
	reg [15:0] qa, qb;
	assign doa = qa; assign dob = qb;
	always @(posedge clk) begin
		if (cea) begin
			if (wea) begin if (be[0]) m[aa][7:0] <= dia[7:0]; if (be[1]) m[aa][15:8] <= dia[15:8]; end
			else qa <= m[aa];
		end
		if (ceb) qb <= m[ab];
	end
`endif
endmodule
