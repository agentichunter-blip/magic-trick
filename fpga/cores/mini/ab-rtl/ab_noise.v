// Arduboy ADC for the mini core (replaces upstream's unstable_counters.v).
// The Arduboy reads an unconnected ADC pin to seed its random numbers; here
// ADCL (0x78) returns noise from the board (a free-running counter there) and
// ADCH (0x79) the value an idle analogue input gives on MiSTer.
module ab_noise(
    input clk,
    input rst,
    input rd,
    input [7:0] addr,
    input [7:0] joystick_analog,
    input status,
    input [7:0] noise,
    output [7:0] dat
    );
assign dat = (rd && addr == 8'h78) ? (status ? {joystick_analog[5:0], 2'b00} : noise) :
             (rd && addr == 8'h79) ? {6'b000000, ~joystick_analog[7], joystick_analog[6]} : 8'd0;
endmodule
