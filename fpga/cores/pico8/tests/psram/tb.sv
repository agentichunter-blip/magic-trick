`timescale 1ps/1ps
// p8_pager on the board's real PSRAM arbiter and controller (MultiPortRamCtrl.vhd, PSRAMController.vhd, translated by
// convert.py), with a model of the memory chip on its pins: random reads and writes against a copy, the shell's picture
// traffic on the other ports, and resets in the middle of everything.
`define T 14904
module IODELAY #(parameter C_STATIC_DLY = 0) (input DI, SDTAP, input [7:0] DLYSTEP, input VALUE, output DO, DF); assign DO = DI; assign DF = 1'b0; endmodule
module OSER4 #(parameter HWL = "false", TXCLK_POL = 0) (input PCLK, FCLK, RESET, TX0, TX1, D0, D1, D2, D3, output reg Q0, output reg Q1);
always @(posedge PCLK) begin Q0 <= #1 D0; Q0 <= #(`T/4) D1; Q0 <= #(`T/2) D2; Q0 <= #(3*`T/4) D3; Q1 <= #1 TX0; Q1 <= #(`T/2) TX1; end
endmodule
module IDES4 (input D, FCLK, PCLK, CALIB, RESET, output reg Q0, Q1, Q2, Q3);
reg a, b, c, d;
always @(posedge PCLK) begin Q0 <= a; Q1 <= b; Q2 <= c; Q3 <= d; #(`T/8) a = D; #(`T/4) b = D; #(`T/4) c = D; #(`T/4) d = D; end
endmodule
// APS6408-like: command byte (twice), four address bytes, data after the latency; data strobes from the chip on a read,
// masks from the controller on a write. 9.45 ns from the clock edge to the pins and back: the phase the controller is tuned to
module chip (input ck, input cs, inout rwds, inout [7:0] dq);
reg [7:0] m [0:8388607]; reg [7:0] cmd; reg [31:0] ad; integer n, extra, first = -1; reg oe = 1'b0; reg q = 1'b0; reg [7:0] d;
assign rwds = oe ? q : 1'bz; assign dq = oe && n > 5 ? d : 8'hzz;
always @(negedge cs) begin n = 0; extra = ($urandom & 15) == 0 ? 10 : 0; ad = 32'd0; cmd = 8'd0; end
always @(posedge cs) begin oe <= #9450 1'b0; q <= #9450 1'b0; end
always @(ck) if (!cs && ck !== 1'bx) begin
	if (n == 0) cmd = dq; else if (n >= 2 && n < 6) ad = {ad[23:0], dq};
	if (n == 5 && (cmd == 8'h20 || cmd == 8'h40)) oe <= #9450 1'b1;
	if (cmd == 8'hA0 && n >= 14) begin if (rwds !== 1'b0) begin $display("MASKED or undriven write byte at %h, n %0d", ad, n); $fatal; end m[ad[22:0]] = dq; ad = ad + 1; end
	if (cmd == 8'hA0 && first < 0 && rwds === 1'b0) begin first = n; $display("first written byte: clock edge %0d", n); if (n != 14) $fatal; end
	if ((cmd == 8'h20 || cmd == 8'h40) && n >= 14 + extra) begin q <= #9450 ck; d <= #9450 cmd == 8'h40 ? 8'h0d : m[ad[22:0]]; ad = ad + 1; end
	n = n + 1;
end
endmodule
module tb;
reg clk = 1'b0, f = 1'b0; always begin clk = 1'b1; f = 1'b1; #(`T/4) f = 1'b0; #(`T/4) clk = 1'b0; f = 1'b1; #(`T/4) f = 1'b0; #(`T/4); end
reg rst = 1'b1, reset = 1'b1; wire [7:0] dq; wire rwds, ck, cs; chip c (ck, cs, rwds, dq);
// ports: index 0 is the leftmost element
reg [1:4] sreq = 4'd0, srnw = 4'd0; reg [22:0] sa [1:4]; reg [10:0] sl [1:4]; wire [0:4] wn, dn, vl; wire rr; wire [15:0] rd16;
wire xreq, xrd; wire [22:0] xa; wire [15:0] xw; wire [10:0] xl; reg [15:0] sd [1:4];
MultiPortRamCtrl ctl (.clk_sys(clk), .clk_fsys(f), .rst(rst), .rst_fsys(rst), .RAMIn_request({xreq, sreq}), .RAMIn_RnW({xrd, srnw}),
	.RAMIn_addr({xa, sa[1], sa[2], sa[3], sa[4]}), .RAMIn_din({xw, sd[1], sd[2], sd[3], sd[4]}), .RAMIn_burst_length({xl, sl[1], sl[2], sl[3], sl[4]}),
	.RAMOut_writeNext(wn), .RAMOut_done(dn), .RAMOut_dout_valid(vl), .ram_ready(rr), .ram_dout(rd16), .psram_clk(ck), .psram_cs_n(cs), .psram_rwds(rwds), .psram_dq(dq));
// the shell: ports 1 and 3 write, 2 and 4 read, below 0xfc00 or in the panel picture
integer p; reg [4:1] act = 4'd0; integer shell = 0;
always @(posedge clk) if (!rst) for (p = 1; p < 5; p = p + 1) begin
	sreq[p] <= 1'b0; if (wn[p]) sd[p] <= $urandom; if (dn[p]) begin act[p] <= 1'b0; shell = shell + 1; end
	if (!act[p] && ($urandom & 511) == 0) begin act[p] <= 1'b1; sreq[p] <= 1'b1; srnw[p] <= !p[0]; sa[p] <= ($urandom & 1) ? 23'h10000 + ($urandom & 23'h7f80) : $urandom & 23'h7f80; sl[p] <= 11'd128; sd[p] <= $urandom; end
end
// the game side
reg [21:0] a; reg [7:0] bc; reg rd = 1'b0, we = 1'b0; reg [63:0] din; wire busy, dv, ready, full, idle, bad; wire [63:0] dout; wire [22:0] fsize; reg drop = 1'b0;
wire sv_we; wire [8:0] sv_a; wire [15:0] sv_d; reg fetch = 1'b0; wire fetched;
p8_pager pager (.clk(clk), .mrst(rst), .reset(reset), .drop(drop), .ready(ready), .full(full), .idle(idle), .file_size(fsize), .bad(bad), .a(a), .bc(bc), .rd(rd), .we(we), .din(din), .be(8'hff), .busy(busy), .dout(dout), .dv(dv),
	.x_request(xreq), .x_read(xrd), .x_address(xa), .x_wdata(xw), .x_length(xl), .x_write_next(wn[0]), .x_done(dn[0]), .x_valid(vl[0]), .x_rdata(rd16), .sv_we(sv_we), .sv_a(sv_a), .sv_d(sv_d), .ss_fetch(fetch), .ss_fetched(fetched));
reg [15:0] sv [0:511]; integer svn = 0, si; always @(posedge clk) if (sv_we) begin sv[sv_a] <= sv_d; svn <= svn + 1; end   // the save file on its way to p8_save
// ten of the core's pages: BIOS, file, and six nobody has yet
reg [10:0] pages [0:9]; reg [63:0] copy [0:20479]; integer i, k, r, slot, word, len, errors = 0, reads = 0, writes = 0, cut = 0; reg [31:0] size;
function [63:0] at(input [22:0] x); at = {c.m[x+7], c.m[x+6], c.m[x+5], c.m[x+4], c.m[x+3], c.m[x+2], c.m[x+1], c.m[x]}; endfunction
task start; begin                     // as the MCU leaves it: BIOS and file in place, the info at 0xfff0
	for (i = 0; i < 10; i = i + 1) for (k = 0; k < 2048; k = k + 1)
		copy[i*2048+k] = i < 2 ? at({pages[i][8:0] + 9'd8, k[10:0], 3'd0}) : i < 4 ? at({pages[i][8:0] + 9'd114, k[10:0], 3'd0}) : 64'd0;
	{c.m[23'hfff3], c.m[23'hfff2], c.m[23'hfff1], c.m[23'hfff0]} = 32'h314d3850; {c.m[23'hfff7], c.m[23'hfff6], c.m[23'hfff5], c.m[23'hfff4]} = size;
	for (si = 0; si < 512; si = si + 1) c.m[23'hfc00 + si] = $random; svn = 0;
	@(posedge clk) #1 reset = 1'b0; wait (ready); for (si = 0; si < 256; si = si + 1) if (svn != 256 || sv[si] !== {c.m[23'hfc01 + 2*si], c.m[23'hfc00 + 2*si]}) begin $display("save word %0d of %0d", si, svn); $fatal; end
	if (bad || fsize != size[22:0]) begin $display("info %b %h", bad, fsize); $fatal; end end endtask
task op; begin
	slot = $unsigned($urandom) % 10; len = 1 + $unsigned($urandom) % 8; word = $unsigned($urandom) % (2049 - len);
	a = {pages[slot], word[10:0]}; bc = len;
	if ($urandom & 1) begin rd = 1'b1; @(posedge clk); while (busy) @(posedge clk); #1 rd = 1'b0; k = 0;
		while (k < len) begin @(posedge clk); if (dv) begin if (dout !== copy[slot*2048+word+k]) begin errors = errors + 1; if (errors < 6) $display("read page %0d word %0d beat %0d: %h, not %h", pages[slot], word, k, dout, copy[slot*2048+word+k]); end k = k + 1; end end #1 reads = reads + 1; end
	else begin for (k = 0; k < len; k = k + 1) begin din = ($urandom & 3) == 0 ? 64'd0 : {$urandom, $urandom}; we = 1'b1; @(posedge clk); while (busy) @(posedge clk); copy[slot*2048+word+k] = din; #1; end we = 1'b0; writes = writes + 1; end
	repeat ($unsigned($urandom) % 5) @(posedge clk); #1;
end endtask
// blocks of a save state, brought from the info block while the game side goes on (the CPU still reads its program)
integer blocks = 0, bi; reg bstop = 1'b0;
task block; begin
	for (bi = 0; bi < 1024; bi = bi + 1) c.m[23'hfc00 + bi] = $urandom; svn = 0; @(posedge clk) #1 fetch = 1'b1; @(posedge clk); while (!fetched) @(posedge clk); #1 fetch = 1'b0;
	@(posedge clk) #1; for (bi = 0; bi < 512; bi = bi + 1) if (svn != 512 || sv[bi] !== {c.m[23'hfc01 + 2*bi], c.m[23'hfc00 + 2*bi]}) begin $display("state word %0d of %0d", bi, svn); $fatal; end
	blocks = blocks + 1; repeat ($unsigned($urandom) % 3000) @(posedge clk); #1; end endtask
integer round, seed = 1;
initial begin void'($value$plusargs("seed=%d", seed)); r = $urandom(seed);
	pages[0] = 11'd0; pages[1] = 11'd105; pages[2] = 11'd1024; pages[3] = 11'd1415; pages[4] = 11'd200; pages[5] = 11'd333; pages[6] = 11'd1023; pages[7] = 11'd2047; pages[8] = 11'd1500; pages[9] = 11'd106;
	size = (505 - 113) * 16384 - 5; for (i = 0; i < 8388608; i = i + 1) c.m[i] = $urandom;
	repeat (100) @(posedge clk); #1 rst = 1'b0; wait (rr); $display("controller ready");
	for (round = 0; round < 3; round = round + 1) begin
		start; bstop = 1'b0; fork begin for (r = 0; r < 700; r = r + 1) op; bstop = 1'b1; end while (!bstop) block; join
		// stop in the middle of a transfer
		fork begin : traffic forever op; end begin repeat (200 + $unsigned($urandom) % 400) @(posedge clk); if (round[0]) wait (pager.st == 4'd8 || pager.st == 4'd6 || xreq); #1 reset = 1'b1; end join_any disable traffic; rd = 1'b0; we = 1'b0;
		if (!cs) cut = cut + 1; k = 0; repeat (3) @(posedge clk); while (!idle) begin @(posedge clk); k = k + 1; if (k > 5000) begin $display("never idle"); $fatal; end end
		repeat (300) begin @(posedge clk); if (xreq) begin $display("request after idle"); $fatal; end end
		$display("round %0d: %0d reads, %0d writes, %0d wrong words, %0d shell bursts, %0d stops inside a transfer, %0d state blocks", round, reads, writes, errors, shell, cut, blocks);
	end
	if (errors) $display("FAIL"); else $display("PASS"); $finish;
end
initial begin #(64'd900000 * `T) $display("timeout"); $fatal; end
endmodule
