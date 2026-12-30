// The console's clock enables. Same sequence as NGPC_MiSTer's ngp_clocks, without save states: `hold` freezes the dividers.
module ngp_clocks (
	input  wire clk, reset, hold, input wire [2:0] gear,
	output reg  ce_6m144, ce_3m072, ce_cpu, ce_t900, ce_32k768
);
	reg [3:0] div16; reg [4:0] gc; reg [10:0] div32k;
	wire tick = (div16[2:0] == 3'd7), t32 = (div32k == 11'd1499);
	wire [4:0] sm = (gear == 3'd0) ? 5'd1 : (gear == 3'd1) ? 5'd3 : (gear == 3'd2) ? 5'd7 : (gear == 3'd3) ? 5'd15 : 5'd31;
	always @(posedge clk) begin
		if (!hold) begin
			div16 <= div16 + 4'd1; if (tick) gc <= gc + 5'd1; div32k <= t32 ? 11'd0 : div32k + 11'd1;
		end
		ce_6m144  <= !hold && tick;
		ce_3m072  <= !hold && (div16 == 4'd15);
		ce_cpu    <= !hold && tick && ((gc[3:0] & sm[4:1]) == 4'd0);
		ce_t900   <= !hold && tick && ((gc & sm) == 5'd0);
		ce_32k768 <= !hold && t32;
		if (reset) begin div16 <= 4'd0; gc <= 5'd0; div32k <= 11'd0; {ce_6m144, ce_3m072, ce_cpu, ce_t900, ce_32k768} <= 5'd0; end
	end
endmodule
