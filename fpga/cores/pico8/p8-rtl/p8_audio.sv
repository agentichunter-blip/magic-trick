// Audio sample FIFO: the firmware synthesises PICO-8 audio and pushes
// signed 16-bit mono samples; they are played at 22050 Hz.
// On underrun the last sample is held.

module p8_audio #(
	parameter CLK_HZ = 100000000,
	parameter RATE   = 22050
) (
	input             clk,
	input             reset,
	input             wr,
	input      [15:0] wdata,
	output     [11:0] level,     // samples queued (0-2047)
	output reg [15:0] out
);

reg [`AFB-1:0] wp, rp;
reg [31:0] acc;
wire [15:0] q;

wire [`AFB-1:0] cnt_w = wp - rp;
// 368 samples (a vblank) fewer than there are: the BIOS keeps two vblanks' worth queued for a 60 fps cart, which
// just runs dry when the cart takes two vblanks for a frame. It fills to 1470 at most, so 1838 of the 2047.
assign level = cnt_w > 12'd368 ? cnt_w - 12'd368 : 12'd0;
wire [`AFB-1:0] wp1 = wp + 1'd1;
wire full  = wp1 == rp;
wire empty = wp == rp;

p8_bram #(.AW(`AFB), .DW(16)) fifo (
	.clk(clk), .re(1'b1), .raddr(rp), .rdata(q), .rdata_raw(),
	.we(wr && !full), .waddr(wp), .wdata(wdata)
);

always @(posedge clk) begin
	if (reset) begin
		wp  <= '0;
		rp  <= '0;
		acc <= 32'd0;
		out <= 16'd0;
	end else begin
		if (wr && !full) wp <= wp + 1'd1;
		if (acc + RATE >= CLK_HZ) begin
			acc <= acc + RATE - CLK_HZ;
			if (!empty) begin
				out <= q;
				rp  <= rp + 1'd1;
			end
		end else begin
			acc <= acc + RATE;
		end
	end
end

endmodule
