// PICO-8's picture to the Chromatic's panel stream (the Game Boy's LCD signals), in the middle of 160x144: 128x128 1:1, or
// 144x144 with every 8th column and row shown twice (`stretch`, the menu's SCREEN FIT; p8_video.sv's scale 6 draws it).
//
// The core's own scan runs at the panel's pace (p8defs.svh: 448 pixels of 16 clocks in a row, 156 rows), so no second
// frame buffer is needed: rgb is black outside the picture, and the panel's 160x144 is a window around it: the scan's rows
// 0-143 in both modes (p8_video.sv puts the picture in rows 8-135 or 0-143), after row 155, which has vs. A row starts
// with a mark (mode 3, vsync in the first row), then its 160 pixels, then an end mark, which writes it to the frame buffer
// in PSRAM (gb_burst_write.v).
module p8_panel (input clk, input reset, input ce, input hb, input vs, input [14:0] rgb, input stretch, output reg fit = 1'b0, input hclk, input hreset,
	output reg lcd_pixel, output reg [14:0] lcd_data, output reg [1:0] lcd_mode, output reg lcd_on, output reg lcd_vsync);
// x: this pixel's column (0-447, the picture is 0-127 or 0-143); n: rows marked in this frame
reg hb_d = 1'b1; reg [8:0] xq = 9'd0; reg [7:0] n = 8'd144;
wire [8:0] x = !hb && hb_d ? 9'd0 : xq + 9'd1;
// fit: the mode of the next frame, taken in row 155 before the first mark; p8_video takes it at the end of that row
wire [8:0] left = fit ? 9'd440 : 9'd432; wire [8:0] right = fit ? 9'd152 : 9'd144;
reg row = 1'b0, t = 1'b0; reg [16:0] ev = 17'd0;
always @(posedge clk) if (reset) begin hb_d <= 1'b1; row <= 1'b0; n <= 8'd144; fit <= stretch; end else if (ce) begin
	hb_d <= hb; xq <= x;
	if (vs && x == 9'd200) fit <= stretch;
	// the mark at x = 430 is the next row's
	if (x == 9'd430 && (vs || n != 8'd144)) begin row <= 1'b1; n <= vs ? 8'd1 : n + 8'd1; ev <= {2'b01, 14'd0, vs}; t <= !t; end
	else if (row && (x >= left || x < right)) begin ev <= {2'b00, rgb}; t <= !t; end
	else if (row && x == right) begin row <= 1'b0; ev <= {2'b10, 15'd0}; t <= !t; end
end
// one event in 16 clocks at most (4 of hclk's): a toggle carries it over, ev stands still meanwhile
(* ASYNC_REG = "TRUE" *) reg [2:0] tt = 3'd0;
always @(posedge hclk) begin
	tt <= {tt[1:0], t}; lcd_pixel <= 1'b0;
	if (hreset) begin lcd_mode <= 2'd0; lcd_on <= 1'b0; lcd_vsync <= 1'b0; end
	else if (tt[2] ^ tt[1]) case (ev[16:15])
		2'b01: begin lcd_mode <= 2'b11; lcd_on <= 1'b1; lcd_vsync <= ev[0]; end
		2'b10: lcd_mode <= 2'b00;
		default: begin lcd_data <= ev[14:0]; lcd_pixel <= 1'b1; end
	endcase
end
endmodule
