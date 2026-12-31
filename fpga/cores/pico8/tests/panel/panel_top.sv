// The picture path from p8_panel.sv to the panel's pins, with the shell's real panel driver, menu line fetcher and frame buffer
// writer (wired as in vid_system_top.v). The PSRAM is a model of the shell's arbiter (MultiPortRamCtrl.vhd: port 0 first, then
// round robin, one burst at a time). Based on the Neo Geo Pocket core's console/sim/panel_top.sv.
module panel_top (input wire xclk, hclk, gclk, rst, ce, hb, vsy, input wire [14:0] rgb, input wire stretch, output wire fit,
	input wire core_busy, qspi_q,            // the core asks for 32 words again right after each burst (port 0); the MCU, 1 KiB (port 1)
	output wire lp, lv, output wire [1:0] lm, output wire [14:0] ld, output wire [15:0] osdq, output wire uv_de, vs, output wire [17:0] uv,
	output reg [11:0] lead);                 // pixels in the panel driver's line store
	wire lo;
	p8_panel b (.clk(xclk), .reset(rst), .ce(ce), .hb(hb), .vs(vsy), .rgb(rgb), .stretch(stretch), .fit(fit), .hclk(hclk), .hreset(rst), .lcd_pixel(lp), .lcd_data(ld), .lcd_mode(lm), .lcd_on(lo), .lcd_vsync(lv));
	wire [15:0] pix = {1'b0, ld}; reg hs1 = 0, vs1 = 0, v1 = 0; reg [22:0] fa = 0; wire nl = !lm[1] && hs1;
	reg cv = 0, chs = 0, cvs = 0; reg [17:0] cp = 0;
	always @(posedge hclk) begin
		hs1 <= lm[1]; vs1 <= lv; v1 <= lp; cv <= lp; chs <= lm[1]; cvs <= lv; cp <= {pix[14:10], 1'b0, pix[9:5], 1'b0, pix[4:0], 1'b0};
		if (lv && !vs1) fa <= 23'h10000; else if (nl && !lv && fa < 23'h1B2C0) fa <= fa + 23'd320;
	end
	ST7785_panel_master p (.appear_off(1'b0), .gClk(gclk), .nRST(!rst), .hClk(hclk), .hValid(cv), .hHsync(chs), .hVsync(cvs), .hColorPixel(cp), .hColorPixelUVC(cp), .lcd_on(lo), .LCD_EN(1'b1),
		.LCD_DE(uv_de), .LCD_HSYNC(), .LCD_VSYNC(vs), .LCD_GENLOCK(), .LCD_DB(), .LCD_ENABLE_UVC(), .LCD_DB_UVC(uv));
	always @(posedge gclk) lead <= {1'b0, 11'(p.lineBuffer_wa - p.lineBuffer_ra)};
	wire [4:0] rq; wire [22:0] a3, a4; reg [15:0] m [0:131071]; reg [15:0] q = 0; reg qv = 0, dn = 0; wire wn; wire [15:0] wd; reg [2:0] li = 0;
	initial for (int i = 0; i < 131072; i++) m[i] = i < 23040 ? 16'(i) : 16'd0;    // the menu picture: every word is its own number
	reg [2:0] gap = 0; always @(posedge xclk) gap <= (dn && li == 0) || (!core_busy) ? 3'd4 : gap != 0 ? gap - 3'd1 : gap;
	reg asked = 0; always @(posedge xclk) if (dn && li == 0) asked <= 0; else if (rq[0]) asked <= 1;
	assign rq[0] = core_busy && gap == 0 && !asked; assign rq[1] = qspi_q; assign rq[2] = 1'b0;
	mm_burst_read_to_stream #(.base_pointer(23'h0)) f4 (.hClk(hclk), .hVsync(vs1), .hHsync(hs1), .hValid(v1), .xClk(xclk), .xRamReady(1'b1), .xStreamValid(qv && li == 4), .xStreamData(q),
		.xWrBurstDone(dn && li == 4), .xGbReqRead(rq[4]), .hWrBurstQ(osdq), .xGbAddress(a4));
	gb_burst_write f3 (.hClk(hclk), .hVsync(lv), .hNewLine(nl), .hAddress(fa), .hWrite(lp), .hData(pix), .xClk(xclk), .xRdEn(wn && li == 3), .xRamReady(1'b1), .xMcuReqWrite(rq[3]), .xDout(wd), .xAddress(a3));
	reg [4:0] lt = 0; reg [2:0] rrb = 0; reg [1:0] st = 0; reg [5:0] w = 0; reg [9:0] n = 0; reg [16:0] a = 0;
	assign wn = st == 2 && li == 3 && n > 1;
	wire [4:0] act = lt | rq; wire [2:0] pick = act[0] ? 3'd0 : (rrb < 5 && lt[rrb]) ? rrb : act[4] ? 3'd4 : act[3] ? 3'd3 : 3'd1;
	always @(posedge xclk) begin
		lt <= act; qv <= 0; dn <= 0;
		case (st)
			0: begin
				li <= pick; rrb <= (rrb == 4) ? 3'd0 : rrb + 3'd1;
				if (act != 0) begin st <= 1; w <= 6'd22; lt[pick] <= 1'b0; n <= pick == 0 ? 10'd32 : pick == 1 ? 10'd512 : 10'd160; a <= pick == 3 ? a3[17:1] : a4[17:1]; end
			end
			1: begin w <= w - 6'd1; if (w == 0) st <= 2; end
			2: begin n <= n - 10'd1; a <= a + 17'd1; if (li == 4) begin q <= m[a]; qv <= 1; end if (li == 3) m[a] <= wd; if (n == 1) begin st <= 3; w <= 6'd3; end end
			default: begin w <= w - 6'd1; if (w == 0) begin dn <= 1; st <= 0; end end
		endcase
	end
endmodule
module fifo1k (input wire [15:0] Data, input wire WrReset, RdReset, WrClk, RdClk, WrEn, RdEn, output reg [15:0] Q, output wire Almost_Full, Empty, Full);
	reg [15:0] m [0:1023]; reg [10:0] w = 0, r = 0; assign Empty = w == r; assign Full = 0; assign Almost_Full = 0;
	always @(posedge WrClk or posedge WrReset) if (WrReset) w <= 0; else if (WrEn) begin m[w[9:0]] <= Data; w <= w + 1; end
	always @(posedge RdClk or posedge RdReset) if (RdReset) r <= 0; else if (RdEn && !Empty) begin Q <= m[r[9:0]]; r <= r + 1; end
endmodule
