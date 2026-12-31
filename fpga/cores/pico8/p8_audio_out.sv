// PICO-8's sound for the board, on hclk (16.777 MHz): mono, signed 16-bit in and out, no multipliers.
// - Half level: a PICO-8 game uses the whole 16-bit range (Celeste reaches both ends), the Game Boy and Game Gear cores about
//   half of it. At full level the speaker is overdriven (heard on the Chromatic, 2026-12-31; the NES core had the same), and
//   -32768 cannot be negated by aud_system_top, which plays it as a pop.
// - Two one-pole low-passes (alpha 1/8 at hclk/32 = 524 kHz, ~7 kHz together), as in the other cores.
// - A high-pass: ~160 Hz on the speaker (bass_cut), which buzzes on bass lines, as for the Master System; ~5 Hz in headphones.
module p8_audio_out(
    input  wire        clk,
    input  wire        reset,
    input  wire        bass_cut,
    input  wire [15:0] din,
    output reg  [15:0] dout
);
    // 8 fractional bits; the 26-bit signed state covers +-2^23 with headroom
    reg [4:0] div;
    reg signed [25:0] a1, a2, dc;
    wire signed [25:0] x  = {{3{din[15]}}, din, 7'd0};
    wire signed [25:0] d1 = x  - a1;
    wire signed [25:0] d2 = a1 - a2;
    wire signed [25:0] y  = a2 - dc;
    wire signed [17:0] y16 = y[25:8];
    always @(posedge clk or posedge reset) begin
        if (reset) begin
            div <= 5'd0; a1 <= 26'sd0; a2 <= 26'sd0; dc <= 26'sd0; dout <= 16'd0;
        end else begin
            div <= div + 1'd1;
            if (div == 5'd0) begin
                a1 <= a1 + (d1 >>> 3);
                a2 <= a2 + (d2 >>> 3);
                dc <= dc + (bass_cut ? (y >>> 9) : (y >>> 14));
                dout <= (y16 >  18'sd32767) ? 16'h7fff :
                        (y16 < -18'sd32767) ? 16'h8001 : y16[15:0];
            end
        end
    end
endmodule
