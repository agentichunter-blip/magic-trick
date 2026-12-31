`timescale 1ps/1ps
// Save states over the real QSPI receiver (esp32t qspi_slave.v) into p8_save, on unrelated clocks. The MCU side does what
// cart_bulk.c and virtual_cart.c do: status reads, blocks read twice, answers (sometimes left out, sometimes sent twice).
module tb;
reg clk = 0; always #7452 clk = !clk; reg sck = 0, cs = 1; reg [3:0] mo = 0; reg quad = 0; wire [3:0] io; assign io[0] = quad ? 1'bz : mo[0];
integer seed = 1; reg mrst = 1; reg [1:0] blk = 0; reg tog = 0; reg [15:0] seq = 0; wire rdy; wire [15:0] rseq; wire [10:0] qa; wire [7:0] qd;
QSPI_Slave q (.QSPI_CLK(sck), .QSPI_CS(cs), .QSPI_MOSI(io[0]), .QSPI_MISO(io[1]), .QSPI_WP(io[2]), .QSPI_HD(io[3]), .cartBlockReady(2'b0), .cartBlockSequence(16'd0),
	.cartBlockCRC32(64'd0), .qCartReadData(8'd0), .qCartReadAddress(qa), .virtualBlockReady(rdy), .virtualBlockSequence(rseq), .qVirtualReadData(qd), .qUploadBusy(1'b0), .qUploadCompletionSequence(8'd0));
reg aw = 0, lw = 0, hw = 0, rw = 0; reg [31:0] wd = 0; wire busy, sv, ld, off, fetch; reg fetched = 0, ldw = 0; reg [8:0] lda = 0; reg [15:0] ldd = 0; wire [63:0] sd;
p8_save s (.clk(clk), .mrst(mrst), .ld_we(ldw), .ld_a(lda), .ld_ss(fetch), .ld_d(ldd), .ssa_wr(aw), .sslo_wr(lw), .sshi_wr(hw), .ssrd_wr(rw), .ss_busy(busy), .ssd(sd), .ss_sv(sv), .ss_ld(ld), .ss_off(off),
	.ss_fetch(fetch), .ss_fetched(fetched), .snap_blk(blk), .ctrl_wr(1'b0), .lba_wr(1'b0), .addr_wr(1'b0), .data_wr(1'b0), .wdata(wd), .snap_t(tog), .snap_seq(seq), .snap_ready(rdy), .snap_ready_seq(rseq), .qclk(sck), .qaddr(qa), .qdata(qd));
// ---- the MCU: one transaction at 40 MHz, sampled at the end of the bit as the ESP32 does
reg [7:0] rx [0:1035]; integer i, k;
task bits(input [31:0] v, input integer n); for (i = n - 1; i >= 0; i = i - 1) begin mo[0] = v[i]; #12500 sck = 1; #12500 sck = 0; end endtask
task read(input [31:0] a, input integer n); begin quad = 0; cs = 0; #75000; bits(11'h155, 11); bits(a, 32); quad = 1; for (i = 0; i < 3; i = i + 1) begin #12500 sck = 1; #12500 sck = 0; end
	for (k = 0; k < n; k = k + 1) begin #12500 rx[k][7:4] = io; sck = 1; #12500 sck = 0; #12500 rx[k][3:0] = io; sck = 1; #12500 sck = 0; end #75000 cs = 1; quad = 0; #(500000 + $urandom % 2000000); end endtask
localparam [31:0] V = 32'h43421000; wire good = rx[0] == 8'h43 && rx[1] == 8'h42 && rx[2] == 8'h01 && rx[3] == 8'h01 && rx[6] == 8'h00 && rx[7] == 8'h04; wire [15:0] got = {rx[5], rx[4]};
integer again = 0, polls = 0, twice = 0;
task next(input [15:0] last, output [15:0] id); begin id = last; while (id == last) begin read(V, 12); polls = polls + 1; if (good && got[14]) begin if (got == last) begin again = again + 1; read(V | 32'h600 | last[8:0], 12); end else id = got; end end end endtask
task answer(input [15:0] id); begin if ($urandom % 6 != 0) read(V | 32'h600 | id[8:0], 12); if ($urandom % 6 == 0) begin twice = twice + 1; read(V | 32'h600 | id[8:0], 12); end end endtask
task command(input [1:0] b); begin @(posedge clk) #1 blk = b; seq = seq + 1; tog = !tog; #2000000; end endtask
// ---- the BIOS: N blocks less a few beats, from beat 4, then 1, 2, 3, 0
parameter N = 515; reg svl = 0, ldl = 0; always @(posedge clk) begin if (sv) svl = 1; if (ld) ldl = 1; end
 reg [63:0] state [0:N*128-1], back [0:N*128-1]; reg [7:0] file [0:N*1024-1]; reg [7:0] info [0:1023]; integer b, w, errors = 0; reg started = 0, stop = 0;
task idle; begin @(posedge clk); while (busy) @(posedge clk); #1; end endtask
task addr(input integer n); begin idle; wd = n; aw = 1; @(posedge clk) #1 aw = 0; end endtask
task put(input [63:0] v); begin idle; wd = v[31:0]; lw = 1; @(posedge clk) #1 lw = 0; wd = v[63:32]; hw = 1; @(posedge clk) #1 hw = 0; end endtask
task get(output [63:0] v); begin idle; rw = 1; @(posedge clk) #1 rw = 0; idle; v = sd; end endtask
localparam LAST = N*128 - 7;
task save; begin wait (svl); svl = 0; addr(4); for (b = 4; b < LAST; b = b + 1) put(state[b]); addr(1); put(state[1]); put(state[2]); put(state[3]); addr(0); put(state[0]); end endtask
task load; begin wait (ldl); ldl = 0; addr(0); for (b = 0; b < LAST; b = b + 1) get(back[b]); end endtask
always @(posedge clk) begin fetched <= 0; if (fetch && !fetched) begin for (w = 0; w < 512; w = w + 1) begin #1 ldw = 1; lda = w; ldd = {info[2*w+1], info[2*w]}; @(posedge clk); end #1 ldw = 0; fetched = 1; @(posedge clk) #1 fetched = 0; @(posedge clk); end end
reg [15:0] id; reg [7:0] one [0:1023]; integer n, m; reg fin;
initial begin void'($value$plusargs("seed=%d", seed)); n = $urandom(seed); for (n = 0; n < N*128; n = n + 1) state[n] = {$urandom, $urandom}; for (n = 0; n < N*1024; n = n + 1) file[n] = 0; #1000000 mrst = 0; #1000000;
	// the BIOS never waits before a request
	addr(500); put(64'd1); put(64'd2); addr(0); get(back[0]); if (back[0] !== 0) begin $display("not zero without a request"); errors = errors + 1; end
	command(3); command(1); command(1);
	fork save; begin id = 0; n = 0; fin = 0; while (!fin) begin next(id, id); if (id[15] || (id[13:0] != n && !(n == N && id[13:0] == 0))) begin $display("block %h, not %h", id, n); $fatal; end
		read(V, 1036); for (m = 0; m < 1024; m = m + 1) one[m] = rx[12+m]; if (!good || got != id) $fatal; read(V, 1036); for (m = 0; m < 1024; m = m + 1) if (one[m] !== rx[12+m]) $fatal;
		fin = n == N; for (m = 0; m < (fin ? 32 : 1024); m = m + 1) file[id[13:0]*1024+m] = one[m]; n = n + 1; answer(id); end repeat (3) begin read(V, 12); if (good && got[14] && got != id) $fatal; if (good) read(V | 32'h600 | id[8:0], 12); end end join
	for (n = 0; n < LAST * 8; n = n + 1) if (file[n] !== state[n/8][8*(n%8) +: 8]) errors = errors + 1; $display("saved, %0d wrong bytes", errors);
	command(3); command(2);
	fork load; begin id = 0; for (n = 0; n < N; n = n + 1) begin next(id, id); if (!id[15] || id[13:0] != n) begin $display("wants %h, not %h", id, n); $fatal; end for (m = 0; m < 1024; m = m + 1) info[m] = file[n*1024+m]; answer(id); end
		repeat (3) begin read(V, 12); if (good && got[14]) read(V | 32'h600 | id[8:0], 12); end end join
	for (n = 0; n < LAST; n = n + 1) if (back[n] !== state[n]) errors = errors + 1; $display("loaded, %0d errors; %0d polls, %0d answers repeated after a loss, %0d sent twice", errors, polls, again, twice);
	// given up in the middle: the BIOS gets through on its own
	command(3); command(1); fork save; begin next(0, id); read(V, 1036); answer(id); next(id, id); command(3); end join
	command(3); command(2); fork load; begin next(0, id); command(3); end join for (n = 0; n < LAST; n = n + 1) if (back[n] !== 0) errors = errors + 1;
	if (errors) $display("FAIL"); else $display("PASS"); $finish; end
initial begin #400000000000 $display("timeout"); $fatal; end
endmodule
