// The part of PICO-8's 64 KiB that is not on the chip (0x4000-0x4fff, 0x8000-0xffff), kept in the PSRAM at 0x1fc0000 of the
// core's map. One 64-bit word is held and written back when another is needed (the PSRAM port has no byte writes). Four users: the blitter (frozen while it
// waits), the pixel unit, the CPU's loads and stores, the vblank copy.
module p8_ext (input clk, input reset, output quiet,     // in reset, no transaction out
	// blitter: read address of this cycle, write of this cycle; `frz` stops it
	input b_own, input [13:0] b_ra, input b_we, input [13:0] b_wa, input [31:0] b_wd, input [31:0] ram_q, output reg frz, output reg b_usex, output reg [31:0] xq,
	// pixel unit
	input p_rd, input [13:0] p_ra, output reg p_ok, input p_we, input [13:0] p_wa, input [3:0] p_be, input [31:0] p_wd,
	// CPU: `c_rd` / `c_wr` ask while not `c_done` / while `wfree`
	input c_rd, input c_wr, input [13:0] c_a, input [3:0] c_be, input [31:0] c_wd, output reg c_done, output reg [31:0] c_q, output wfree,
	// vblank copy: `v_ok` = v_q is the word at v_a, taken with v_take
	input v_req, input [13:0] v_a, input v_take, output reg v_ok, output reg [31:0] v_q,
	// memory
	output reg m_req, input m_gnt, output reg m_rd, output reg m_we, output [21:0] m_addr, output [63:0] m_wd, output [7:0] m_be, input m_busy, input [63:0] m_q, input m_v);
function automatic ext(input [13:0] a); ext = a[13] || a[13:10] == 4'b0100; endfunction
reg wpend; reg [13:0] wa; reg [3:0] wbe; reg [31:0] wd; assign wfree = !wpend;
reg b_need, f1, p_need, c_need; reg [13:0] b_a, p_a, c_aa;
reg lv, dirty; reg [12:0] la; reg [63:0] lq;
localparam I = 3'd0, T = 3'd1, R = 3'd2, RW = 3'd3, W = 3'd4;
reg [2:0] st; reg [2:0] who; reg [13:0] ta;
assign m_addr = {9'b1_1111_1100, st == W ? la : ta[13:1]};
assign m_wd = lq; assign m_be = 8'hff;
wire hit = lv && la == ta[13:1];
integer i;
wire [31:0] lw = ta[0] ? lq[63:32] : lq[31:0];
wire b_go = b_own && !frz;
always @(posedge clk) begin
	p_ok <= 1'b0;
	if (reset) begin frz <= 1'b0; b_usex <= 1'b0; b_need <= 1'b0; f1 <= 1'b0; p_need <= 1'b0; c_need <= 1'b0; c_done <= 1'b0; wpend <= 1'b0; v_ok <= 1'b0; end
	else begin
		// ---- the blitter's cycle
		if (!frz) begin
			b_usex <= 1'b0;
			if (b_go && (ext(b_ra) || (b_we && ext(b_wa)) || wpend)) begin
				frz <= 1'b1; f1 <= 1'b1; b_usex <= 1'b1; b_need <= ext(b_ra); b_a <= b_ra;
			end
			if (b_go && b_we && ext(b_wa)) begin wpend <= 1'b1; wa <= b_wa; wbe <= 4'hf; wd <= b_wd; end
		end else begin
			f1 <= 1'b0; if (f1 && !b_need) xq <= ram_q;          // (the RAM's answer to the cycle before)
			if (!b_need && !wpend) frz <= 1'b0;
		end
		// ---- the others' requests
		if (p_rd && ext(p_ra)) begin p_need <= 1'b1; p_a <= p_ra; end
		if (p_we && ext(p_wa)) begin wpend <= 1'b1; wa <= p_wa; wbe <= p_be; wd <= p_wd; end
		if (c_wr && !wpend) begin wpend <= 1'b1; wa <= c_a; wbe <= c_be; wd <= c_wd; end
		if (c_rd && !c_need && !c_done) begin c_need <= 1'b1; c_aa <= c_a; end
		if (c_rd && c_done) c_done <= 1'b0;
		if (v_take || !v_req) v_ok <= 1'b0;
		// ---- answers
		if (st == T && hit) case (who)
			3'd0: begin xq <= lw; b_need <= 1'b0; end
			3'd1: begin xq <= lw; p_need <= 1'b0; p_ok <= 1'b1; end
			3'd2: begin c_q <= lw; c_need <= 1'b0; c_done <= 1'b1; end
			3'd3: begin v_q <= lw; v_ok <= v_req; end
			default: wpend <= 1'b0;
		endcase
	end
end
assign quiet = reset && st == I;
// memory side (a transaction always completes: no reset once it is out)
initial begin st = I; m_req = 1'b0; m_rd = 1'b0; m_we = 1'b0; lv = 1'b0; dirty = 1'b0; end
always @(posedge clk) case (st)
	I: begin
		if (reset) begin lv <= 1'b0; dirty <= 1'b0; end
		else if (wpend) begin who <= 3'd4; ta <= wa; st <= T; end
		else if (b_need) begin who <= 3'd0; ta <= b_a; st <= T; end
		else if (p_need) begin who <= 3'd1; ta <= p_a; st <= T; end
		else if (c_need) begin who <= 3'd2; ta <= c_aa; st <= T; end
		else if (v_req && !v_ok && !v_take && ext(v_a)) begin who <= 3'd3; ta <= v_a; st <= T; end
	end
	T: if (hit) begin
			st <= I;
			if (who == 3'd4) begin dirty <= 1'b1; for (i = 0; i < 4; i = i + 1) if (wbe[i]) lq[{ta[0], i[1:0], 3'b000} +: 8] <= wd[8*i +: 8]; end
		end else begin m_req <= 1'b1; st <= dirty ? W : R; end
	R: if (m_gnt) begin m_rd <= 1'b1; if (m_rd && !m_busy) begin m_rd <= 1'b0; st <= RW; end end
	RW: if (m_v) begin lq <= m_q; la <= ta[13:1]; lv <= 1'b1; m_req <= 1'b0; st <= T; end
	W: if (m_gnt) begin m_we <= 1'b1; if (m_we && !m_busy) begin m_we <= 1'b0; m_req <= 1'b0; dirty <= 1'b0; st <= T; end end
	default: st <= I;
endcase
endmodule
