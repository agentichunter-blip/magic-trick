// Console memory in the shell's PSRAM: BIOS ROM, cartridge flash and the launcher's block, one request at a time.
//   0x020000-0x41FFFF cartridge (4 MiB)   0x420000-0x42FFFF BIOS   0x430000 launch block (ngpc_board.sv)
// The console side runs on `clk` (49 MHz), the cache and the PSRAM port on `xclk` (67 MHz). A request crosses as a toggle with its
// address and data held still; the answer comes back the same way.
module ngpc_mem #(parameter LINES = 9) (          // 2^LINES cache lines of 32 bytes
	input  wire        clk,
	// BIOS: a level; bios_ok says bios_q belongs to bios_a
	input  wire        bios_rd, input wire [14:0] bios_a, output reg [15:0] bios_q, output wire bios_ok,
	// cartridge backing store (ngp_cart's mem_* port)
	input  wire        c_req, c_we, input wire [21:0] c_addr, input wire [15:0] c_wdata, input wire [1:0] c_be, output wire [15:0] c_rdata, output reg c_done,
	// launcher: a level until l_done
	input  wire        l_rd, input wire [14:0] l_a, output wire [15:0] l_q, output reg l_done,
	// PSRAM side
	input  wire        xclk, xreset, flush, output wire idle,
	output reg         x_req, x_rd, output reg [22:0] x_addr, output wire [15:0] x_wdata, output reg [10:0] x_len,
	input  wire        x_done, x_valid, input wire [15:0] x_rdata,
	// save read-back for the MCU: copies 1 KiB of the cartridge to a buffer; the block number is {snap_seq[15:11], snap_block}.
	// `dirty` has one bit per 64 KiB of cartridge that the game has written since that block's first KiB was last read back
	input  wire        snap_t, input wire [6:0] snap_block, input wire [15:0] snap_seq, output reg snap_ready, output reg [15:0] snap_ready_seq,
	input  wire        qclk, input wire [9:0] qaddr, output wire [7:0] qdata, output reg [63:0] dirty
);
	// ---------------------------------------------------------------- console side
	reg        rt = 1'b0; reg [21:0] ra = 22'd0; reg rw = 1'b0; reg [1:0] rbe = 2'd0; reg [15:0] rwd = 16'd0;    // word address
	(* ASYNC_REG = "TRUE" *) reg [1:0] as = 2'd0; reg xack = 1'b0; reg [15:0] xq;
	reg        busy = 1'b0; reg [1:0] who = 2'd0;                // 0 BIOS, 1 cartridge, 2 launcher
	reg        bv = 1'b0; reg [14:0] ba = 15'd0;
	assign bios_ok = bv && (ba == bios_a);
	assign c_rdata = xq; assign l_q = xq;                          // still until the next request is answered
	wire       fin = busy && (as[1] == rt);
	always @(posedge clk) begin
		as <= {as[0], xack}; c_done <= 1'b0; l_done <= 1'b0;
		if (busy) begin
			if (fin) begin
				busy <= 1'b0;
				if (who == 2'd0) begin bv <= 1'b1; bios_q <= xq; end
				if (who == 2'd1) c_done <= 1'b1;
				if (who == 2'd2) l_done <= 1'b1;
			end
		end else if (bios_rd && !bios_ok && !c_done) begin
			busy <= 1'b1; who <= 2'd0; rt <= !rt; ra <= {7'b1000010, bios_a}; ba <= bios_a; bv <= 1'b0; rw <= 1'b0;
		end else if (c_req && !c_done) begin
			busy <= 1'b1; who <= 2'd1; rt <= !rt; ra <= {1'b0, c_addr[21:1]} + 22'h010000; rw <= c_we; rbe <= c_be; rwd <= c_wdata;
		end else if (l_rd && !l_done) begin
			busy <= 1'b1; who <= 2'd2; rt <= !rt; ra <= {7'b1000011, l_a}; rw <= 1'b0;
		end
	end
	// ---------------------------------------------------------------- PSRAM side
	localparam TB = 22 - 4 - LINES;
	(* ASYNC_REG = "TRUE" *) reg [1:0] rs = 2'd0;
	localparam IDLE = 3'd0, LOOK = 3'd1, CHK = 3'd2, FILL = 3'd3, WR = 3'd4, SNAP = 3'd5, FLUSH = 3'd6;
	reg  [2:0] st = FLUSH; reg [LINES:0] fc = 0; reg [3:0] wc; reg wrap, got;
	reg  [8:0] sc; reg snd = 1'b0, fd = 1'b0; (* ASYNC_REG = "TRUE" *) reg [1:0] ss = 2'd0;
	reg  [21:0] fa; reg frw, ans;                                    // the request being filled: `ra` may already hold the next one
	reg  [15:0] wd;
	wire [LINES-1:0] idx = ra[LINES+3:4]; wire [TB-1:0] tag = ra[21:LINES+4];
	// data and tags in block RAM
	wire       mwe = ((st == FILL) && x_valid && !wrap) || ((st == WR) && got);
	wire [LINES+3:0] mwa = (st == FILL) ? {fa[LINES+3:4], wc} : ra[LINES+3:0];
	wire [15:0] mwd = (st == FILL) ? x_rdata : wd; wire [15:0] mq;
	ngpc_sdp #(LINES + 4, 16) u_data (.wclk(xclk), .we(mwe), .wa(mwa), .wd(mwd), .rclk(xclk), .ra(ra[LINES+3:0]), .rd(mq));
	wire [TB:0] tq;                                                  // {valid, tag}
	wire       twe = (st == FLUSH) || ((st == FILL) && x_done);
	ngpc_sdp #(LINES, TB + 1) u_tag (.wclk(xclk), .we(twe), .wa((st == FLUSH) ? fc[LINES-1:0] : fa[LINES+3:4]), .wd({(st == FILL), fa[21:LINES+4]}), .rclk(xclk), .ra(idx), .rd(tq));
	wire       hit = tq[TB] && (tq[TB-1:0] == tag);
	assign x_wdata = wd;
	assign idle = (st == IDLE) && (rs[1] == xack) && (fd || !flush);
	always @(posedge xclk) begin
		rs <= {rs[0], rt}; ss <= {ss[0], snap_t}; x_req <= 1'b0; got <= 1'b0;
		case (st)
			FLUSH: begin fc <= fc + 1'b1; if (&fc[LINES-1:0]) st <= IDLE; end
			IDLE: begin
				fc <= 0;
				if (!flush) fd <= 1'b0;
				if (flush && !fd) begin st <= FLUSH; fd <= 1'b1; dirty <= 64'd0; end
				else if (rs[1] != xack) st <= LOOK;
				else if (ss[1] != snd) begin
					snd <= ss[1]; snap_ready <= 1'b0; st <= SNAP; sc <= 9'd0;
					if (snap_block[5:0] == 6'd0) dirty[{snap_seq[15:11], snap_block[6]}] <= 1'b0;   // a copy starts: from here on a write counts as new
					x_req <= 1'b1; x_rd <= 1'b1; x_len <= 11'd1024; x_addr <= {1'b0, snap_seq[15:11], snap_block, 10'd0} + 23'h020000;
				end
			end
			LOOK: st <= CHK;
			CHK: begin
				wc <= 4'd0; wrap <= 1'b0; fa <= ra; frw <= rw; ans <= 1'b0;
				if (rw && (rbe == 2'b11)) begin wd <= rwd; got <= hit; st <= WR; x_req <= 1'b1; x_rd <= 1'b0; x_len <= 11'd2; x_addr <= {ra, 1'b0}; end
				else if (hit) begin
					xq <= mq;
					if (!rw) begin xack <= rs[1]; st <= IDLE; end
				end else begin st <= FILL; x_req <= 1'b1; x_rd <= 1'b1; x_len <= 11'd32; x_addr <= {ra[21:4], 5'd0}; end
				if (rw && (rbe != 2'b11) && hit) begin                    // one byte: the word around it is in the cache
					wd <= {rbe[1] ? rwd[15:8] : mq[15:8], rbe[0] ? rwd[7:0] : mq[7:0]}; got <= 1'b1;
					st <= WR; x_req <= 1'b1; x_rd <= 1'b0; x_len <= 11'd2; x_addr <= {ra, 1'b0};
				end
			end
			FILL: begin
				if (x_valid) begin
					{wrap, wc} <= {wrap, wc} + 5'd1;
					if ((wc == fa[3:0]) && !wrap && !ans) begin ans <= 1'b1; if (!frw) begin xq <= x_rdata; xack <= !xack; end end      // answer as soon as the word is here
				end
				if (x_done) st <= frw ? LOOK : IDLE;                          // a byte write starts over, now with the line present
			end
			WR: if (x_done) begin
				st <= IDLE; xack <= rs[1]; dirty[ra[20:15] - 6'd2] <= 1'b1;
			end
			SNAP: begin
				if (x_valid) sc <= sc + 9'd1;
				if (x_done) begin st <= IDLE; snap_ready <= 1'b1; snap_ready_seq <= snap_seq; end
			end
			default: st <= IDLE;
		endcase
		if (xreset) begin st <= FLUSH; fc <= 0; dirty <= 64'd0; snap_ready <= 1'b0; snd <= ss[1]; fd <= 1'b0; end
	end
	wire [15:0] sq; reg qh; always @(posedge qclk) qh <= qaddr[0];
	ngpc_sdp #(9, 16) u_snap (.wclk(xclk), .we((st == SNAP) && x_valid), .wa(sc), .wd(x_rdata), .rclk(qclk), .ra(qaddr[9:1]), .rd(sq));
	assign qdata = qh ? sq[15:8] : sq[7:0];
endmodule

module ngpc_sdp #(parameter A = 9, D = 16) (input wire wclk, we, input wire [A-1:0] wa, input wire [D-1:0] wd, input wire rclk, input wire [A-1:0] ra, output reg [D-1:0] rd);
	reg [D-1:0] m [0:(1<<A)-1] /* synthesis syn_ramstyle = "block_ram" */;
	always @(posedge wclk) if (we) m[wa] <= wd;
	always @(posedge rclk) rd <= m[ra];
endmodule
