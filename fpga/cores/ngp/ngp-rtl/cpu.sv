// CPU: engine plus NGPC_MiSTer's bus unit (t900_biu, with d_active exposed: generated/t9m_biu.sv).
module t9m_cpu #(parameter SPLIT = 0, REQ2 = 1) (
	input  wire clk, ce, reset,
	output wire bus_req, bus_we, output wire [23:0] bus_addr, output wire [1:0] bus_be, output wire [15:0] bus_wdata,
	input  wire [15:0] bus_rdata, input wire bus_rdy, bus_width8, output wire [23:0] plan_addr,
	output wire trace_valid, output wire [23:0] trace_pc, output wire [15:0] trace_sr, output wire halted,
	input  wire int_req, input wire [2:0] int_level, input wire [7:0] int_vector, input wire [4:0] int_id, output wire int_ack, output wire [4:0] int_ack_id,
	input  wire halt_release, input wire [3:0] dma_req, output wire [3:0] dma_ack, dma_end, input wire bus_wait_gfx,
	input  wire ld_u, ld_t, input wire [9:0] ld_a, input wire [53:0] ld_d
);
	wire dreq, dwe, ddone, d_act, d_bus_t1, q_flush, q_redirect, q_pop, ph, chh;
	wire [23:0] daddr, q_new_pc; wire [2:0] dbytes, q_count; wire [31:0] dwdata, drdata; wire [7:0] q_byte;
	t9m_engine #(.REQ2(REQ2)) u_eng (.clk(clk), .ce(ce), .reset(reset), .dreq(dreq), .dwe(dwe), .daddr(daddr), .dbytes(dbytes), .dwdata(dwdata),
		.drdata(drdata), .ddone(ddone), .d_act(d_act), .d_bus_t1(d_bus_t1), .q_flush(q_flush), .q_redirect(q_redirect), .q_pop(q_pop), .q_new_pc(q_new_pc),
		.prefetch_hold(ph), .chain_hold(chh), .q_byte(q_byte), .q_count(q_count),
		.trace_valid(trace_valid), .trace_pc(trace_pc), .trace_sr(trace_sr), .halted(halted),
		.int_req(int_req), .int_level(int_level), .int_vector(int_vector), .int_ack(int_ack), .halt_release(halt_release),
		.dma_req(dma_req), .dma_ack(dma_ack), .dma_end(dma_end), .wait_gfx(bus_wait_gfx), .ld_u(ld_u), .ld_t(ld_t), .ld_a(ld_a), .ld_d(ld_d));
	// the acknowledge names the source that was sampled, as in the reference core
	reg c0; reg [4:0] id; always @(posedge clk) begin c0 <= ce; if (c0) id <= int_id; end
	assign int_ack_id = id;
	t9m_biu #(.SPLIT_BUS_OUT(SPLIT)) u_biu (.clk(clk), .ce(ce), .reset(reset), .dreq(dreq), .dwe(dwe), .daddr(daddr), .dbytes(dbytes),
		.dwdata(dwdata), .drdata(drdata), .ddone(ddone), .d_act(d_act), .q_flush(q_flush), .q_new_pc(q_new_pc), .q_redirect(q_redirect),
		.q_pop(q_pop), .prefetch_hold(ph), .prefetch_chain_hold(chh), .q_byte(q_byte), .q_count(q_count), .plan_addr(plan_addr),
		.bus_width8(bus_width8), .bus_req(bus_req), .bus_we(bus_we), .bus_addr(bus_addr), .bus_be(bus_be), .bus_wdata(bus_wdata),
		.bus_rdata(bus_rdata), .bus_rdy(bus_rdy), .d_bus_t1(d_bus_t1));
endmodule
