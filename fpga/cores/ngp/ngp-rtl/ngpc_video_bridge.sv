// Console picture (160x152 pixels, 4 bits per color) to the shell's framebuffer protocol (160x144).
// The console draws a line every 83.8 us and the panel reads one every 108.7 us: the rows wait in the panel driver's line store, which must
// hold the up to 38 rows this side is ahead at the end of a frame (6144 pixels, patch.py).
// The console leaves only 5.7 us between two lines. The shell fetches the menu row and the previous picture's row in the gap between two rows, and
// that takes 5 to 14 us, so a row is sent in half a line time, starting halfway through the console's line: the gap is then 44 us.
// crop = 0: every 19 console lines become 18, each a weighted mix of two neighbours. crop = 1: four lines are cut at the top and bottom.
// Without a console picture (standby, pause, reset) a local raster repeats the last frame, so the menu keeps drawing.
module ngpc_video_bridge (
	input  wire        clk, reset, crop,
	input  wire        px, de, sp, input wire [11:0] rgb,   // dot strobe, active area, frame start; rgb = R,G,B
	input  wire        hold, output wire resume_ok,         // the console stands still between two frames
	input  wire        hclk, hreset, output wire overflow,
	output reg         lcd_pixel, output reg [14:0] lcd_data, output reg lcd_repeat, output reg [1:0] lcd_mode, output reg lcd_on, output reg lcd_vsync
);
	// local raster: 515 dots x 199 lines of 8 clocks, the console's own frame
	reg [2:0] d8; reg [9:0] gx; reg [7:0] gy; reg gen; reg [20:0] quiet;
	wire dot = (d8 == 3'd7), eol = dot && (gx == 10'd514);
	reg [1:0] g3; wire gpx = gen && dot && (gx < 10'd480) && (gy < 8'd152) && (g3 == 2'd0);
	assign resume_ok = gen && (gy == 8'd198);               // the console waits at its line 0, so frames keep their length across a pause
	reg spq; wire sp_edge = px && sp && !spq;
	always @(posedge clk) begin
		if (px) spq <= sp;
		quiet <= sp_edge ? 21'd0 : quiet[20] ? quiet : quiet + 21'd1;                   // 21 ms without a frame start
		d8 <= d8 + 3'd1;
		if (dot) g3 <= (gx == 10'd514) ? 2'd0 : (g3 == 2'd2) ? 2'd0 : g3 + 2'd1;
		if (eol) begin gx <= 10'd0; gy <= (gy == 8'd198) ? 8'd0 : gy + 8'd1; end else if (dot) gx <= gx + 10'd1;
		if (gen ? (!hold && !quiet[20]) : (hold || quiet[20])) begin gen <= !gen; d8 <= 3'd0; g3 <= 2'd0; gx <= 10'd0; gy <= hold ? 8'd198 : 8'd153; end
		if (reset) begin gen <= 1'b1; d8 <= 3'd0; g3 <= 2'd0; gx <= 10'd0; gy <= 8'd153; quiet <= 21'h100000; spq <= 1'b0; end
	end
	wire        p   = gen ? gpx : (px && de);
	wire        top = gen ? ((eol && (gy == 8'd198)) || (!hold && !quiet[20])) : sp_edge;
	// position of the arriving pixel
	reg  [7:0] x, y; reg [4:0] j;                            // y: line, j: y mod 19
	// the last two lines, line y in half y[0]
	reg        p1; reg [8:0] a1; reg [11:0] c1; wire [11:0] q;
	reg        run, eo, eg; reg [7:0] ex; reg [3:0] et; reg [2:0] w; reg [11:0] o, n;     // the row being sent: pixel ex, step et of 12
	ngpc_sdp #(9, 12) u_line (.wclk(clk), .we(p1), .wa(a1), .wd(c1), .rclk(clk), .ra({(et == 4'd0) ? !eo : eo, ex}), .rd(q));
	// row to emit while line y arrives: made of lines y-1 and y. wb = share of line y in eighths
	wire       row = crop ? ((y >= 8'd5) && (y <= 8'd148)) : (j != 5'd0);
	wire       fst = crop ? (y == 8'd5) : (y == 8'd1);
	reg  [2:0] wb;
	always @(*) case (j)                                     // round(8 * (j - 1) / 18), at most 7
		5'd0, 5'd1, 5'd2:    wb = 3'd0;  5'd3, 5'd4:          wb = 3'd1;  5'd5, 5'd6:   wb = 3'd2;  5'd7, 5'd8, 5'd9: wb = 3'd3;
		5'd10, 5'd11:        wb = 3'd4;  5'd12, 5'd13:        wb = 3'd5;  5'd14, 5'd15: wb = 3'd6;  default:          wb = 3'd7;
	endcase
	function automatic [4:0] mix(input [3:0] a, b, input [2:0] w);      // (a * (8 - w) + b * w) / 8 in 5 bits
		reg [6:0] t;
	begin
		t = {a, 3'b000} + (w[0] ? {3'd0, b} : 7'd0) + (w[1] ? {2'd0, b, 1'b0} : 7'd0) + (w[2] ? {1'b0, b, 2'b00} : 7'd0)
		    - (w[0] ? {3'd0, a} : 7'd0) - (w[1] ? {2'd0, a, 1'b0} : 7'd0) - (w[2] ? {1'b0, a, 2'b00} : 7'd0);
		mix = t[6:2] | {4'd0, t[6]};
	end
	endfunction
	localparam [7:0] START = 8'd84;                         // 84 x 24 + 12 x ex clocks: always behind the arriving pixel ex, and done before the next line
	reg        ev; reg [19:0] ed; reg shown;
	always @(posedge clk) begin
		ev <= 1'b0; p1 <= p;
		if (p) begin
			a1 <= {y[0], x}; c1 <= gen ? 12'd0 : rgb; x <= x + 8'd1;
			if (x == 8'd159) begin if (!gen && (y == 8'd151)) shown <= 1'b1; x <= 8'd0; y <= y + 8'd1; j <= (j == 5'd18) ? 5'd0 : j + 5'd1; end
		end
		// type 01 = row start (bit 15: first row), 00 = pixel (bit 16: repeat the framebuffer's pixel), 10 = row end
		if (run) begin
			et <= (et == 4'd11) ? 4'd0 : et + 4'd1;
			if (et == 4'd1) o <= q;
			if (et == 4'd2) n <= q;
			if (et == 4'd3) begin ev <= 1'b1; ed <= {3'b000, eg, 1'b0, mix(o[3:0], n[3:0], w), mix(o[7:4], n[7:4], w), mix(o[11:8], n[11:8], w)}; end
			if (et == 4'd11) begin ex <= ex + 8'd1; if (ex == 8'd159) begin run <= 1'b0; ev <= 1'b1; ed <= {2'b10, 18'd0}; end end
		end
		if (p && (x == START) && row) begin run <= 1'b1; et <= 4'd0; ex <= 8'd0; eo <= y[0]; eg <= gen && shown; w <= crop ? 3'd0 : wb; end
		// two console pixels (16 panel clocks) earlier: the shell restarts its row counters from this, and a first pixel right behind it was lost
		if (p && (x == START - 8'd2) && row) begin ev <= 1'b1; ed <= {2'b01, 2'b00, fst, 15'd0}; end
		if (top) begin x <= 8'd0; y <= 8'd0; j <= 5'd0; end
		if (reset) begin x <= 8'd0; y <= 8'd0; j <= 5'd0; shown <= 1'b0; run <= 1'b0; p1 <= 1'b0; end
	end
	wire take; wire [19:0] v;
	gg_async_fifo #(.ABITS(4)) fifo (.wclk(clk), .wrst(reset), .wvalid(ev), .wdata(ed), .full(), .overflow(overflow), .rclk(hclk), .rrst(hreset), .rvalid(take), .rdata(v));
	always @(posedge hclk or posedge hreset) begin
		if (hreset) begin lcd_pixel <= 1'b0; lcd_data <= 15'd0; lcd_repeat <= 1'b0; lcd_mode <= 2'd0; lcd_on <= 1'b0; lcd_vsync <= 1'b0; end
		else begin
			lcd_pixel <= 1'b0;
			if (take) case (v[19:18])
				2'b01: begin lcd_mode <= 2'b11; lcd_on <= 1'b1; lcd_vsync <= v[15]; end
				2'b10: lcd_mode <= 2'b00;
				default: begin lcd_data <= v[14:0]; lcd_repeat <= v[16]; lcd_pixel <= 1'b1; end
			endcase
		end
	end
endmodule
