// Gowin replacements for the Intel altsyncram RAMs of the Supervision core
// (bram.vhd): unregistered outputs, new data on read-during-write, the ports
// supervision.sv uses.
module spram #(parameter addr_width = 8, parameter data_width = 8) (
    input clock, input [addr_width-1:0] address, input [data_width-1:0] data, input wren,
    output reg [data_width-1:0] q);
    reg [data_width-1:0] mem [0:(1 << addr_width) - 1];
    always @(posedge clock)
        if (wren) begin mem[address] <= data; q <= data; end
        else q <= mem[address];
endmodule

module dpram #(parameter addr_width = 8, parameter data_width = 8) (
    input clock,
    input [addr_width-1:0] address_a, input [data_width-1:0] data_a, input wren_a, output reg [data_width-1:0] q_a,
    input [addr_width-1:0] address_b, output reg [data_width-1:0] q_b);
    reg [data_width-1:0] mem [0:(1 << addr_width) - 1];
    always @(posedge clock)
        if (wren_a) begin mem[address_a] <= data_a; q_a <= data_a; end
        else q_a <= mem[address_a];
    always @(posedge clock) q_b <= mem[address_b];
endmodule
