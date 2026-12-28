// Issue #23 test build only: finds where picture pixels go missing.
// Everything here only watches; nothing feeds back into the picture path.
`timescale 1ns/1ps
`default_nettype none

// Counts pixels per line, timed like the panel's buffer (a line ends 15 clocks
// after mode bit 1 falls), and lines per frame.
module diag23_meter (
    input  wire       clk,
    input  wire       valid,
    input  wire       hsync,
    input  wire       vsync,
    input  wire       window,       // one-clock pulse, about once a second
    output reg        bad_line,     // line not 160 pixels (and not empty)
    output reg        empty_line,   // line with no pixels
    output reg        bad_frame,    // frame without exactly 144 lines
    output reg  [7:0] min_px        // shortest line in the last window
);
    reg h1 = 1'b0, vs1 = 1'b0, vs2 = 1'b0;
    reg [4:0] wait_end = 5'd0;
    reg [7:0] n = 8'd0, ln = 8'd0, mn = 8'hff;
    wire line_end  = wait_end == 5'd1;
    wire frame_end = vs1 & ~vs2;
    initial begin min_px = 0; bad_line = 0; empty_line = 0; bad_frame = 0; end
    always @(posedge clk) begin
        h1  <= hsync;
        vs1 <= vsync;
        vs2 <= vs1;
        if (h1 & ~hsync) wait_end <= 5'd15;
        else if (wait_end != 5'd0) wait_end <= wait_end - 5'd1;
        bad_line   <= line_end && n != 8'd0 && n != 8'd160;
        empty_line <= line_end && n == 8'd0;
        bad_frame  <= frame_end && ln != 8'd144;
        if (line_end || frame_end) n <= {7'd0, valid};
        else if (valid && n != 8'hff) n <= n + 8'd1;
        if (frame_end) ln <= 8'd0;
        else if (line_end && ln != 8'hff) ln <= ln + 8'd1;
        if (window) begin min_px <= mn; mn <= 8'hff; end
        else if (line_end && n != 8'd0 && n < mn) mn <= n;
    end
endmodule

module diag23 #(parameter WIN = 24) (
    input  wire        hclk,
    input  wire        gclk,
    input  wire        a_valid, a_hsync, a_vsync,   // Game Boy core output
    input  wire        c_valid, c_hsync, c_vsync,   // at the panel's line buffer
    input  wire        mux_selected, maint_active, attempt_reset, state_hold,
    input  wire        core_reset, cart_ready, core_pause, lcd_on,
    input  wire        read_unstable_g,             // gclk pulse
    input  wire        version_det, display_id,
    output wire [47:0] diag                         // changes once a second
);
    reg [WIN-1:0] win = '0;
    reg window = 1'b0;
    always @(posedge hclk) begin win <= win + 1'd1; window <= &win; end

    wire a_bad, c_bad, c_empty, c_frame;
    wire [7:0] a_min, c_min;
    diag23_meter ma (.clk(hclk), .valid(a_valid), .hsync(a_hsync), .vsync(a_vsync), .window(window),
        .bad_line(a_bad), .empty_line(), .bad_frame(), .min_px(a_min));
    diag23_meter mc (.clk(hclk), .valid(c_valid), .hsync(c_hsync), .vsync(c_vsync), .window(window),
        .bad_line(c_bad), .empty_line(c_empty), .bad_frame(c_frame), .min_px(c_min));

    // Clock check: 512 gclk periods must last 1024 hclk periods.
    reg [9:0] gcnt = 10'd0;
    always @(posedge gclk) gcnt <= gcnt + 10'd1;
    reg g1 = 0, g2 = 0, g3 = 0, clk_bad = 0, clk_armed = 0;
    reg [10:0] hcnt = 11'd0;
    always @(posedge hclk) begin
        g1 <= gcnt[9]; g2 <= g1; g3 <= g2;
        clk_bad <= 1'b0;
        if (g2 != g3) begin
            hcnt <= 11'd1; clk_armed <= 1'b1;
            clk_bad <= clk_armed && (hcnt < 11'd1022 || hcnt > 11'd1026);
        end else if (!(&hcnt)) hcnt <= hcnt + 11'd1;
    end

    // gclk pulse -> level toggle -> hclk pulse
    reg rt = 0, r1 = 0, r2 = 0, r3 = 0;
    always @(posedge gclk) if (read_unstable_g) rt <= ~rt;
    always @(posedge hclk) begin r1 <= rt; r2 <= r1; r3 <= r2; end

    wire [15:0] raw = {~display_id, ~version_det, r2 ^ r3, clk_bad,
                       ~lcd_on, core_pause, ~cart_ready, core_reset,
                       state_hold, attempt_reset, maint_active, mux_selected,
                       c_frame, c_empty, c_bad, a_bad};
    reg [15:0] cur = 16'd0, now = 16'd0, ever = 16'd0;
    reg [3:0] age = 4'd0;       // "ever" starts 8 s after power-on
    always @(posedge hclk)
        if (window) begin
            now <= cur; cur <= raw;
            if (!age[3]) age <= age + 4'd1; else ever <= ever | cur;
        end else cur <= cur | raw;
    // Bit 0 = leftmost box. Numbers read left to right, high bit first.
    assign diag = {c_min[0], c_min[1], c_min[2], c_min[3], c_min[4], c_min[5], c_min[6], c_min[7],
                   a_min[0], a_min[1], a_min[2], a_min[3], a_min[4], a_min[5], a_min[6], a_min[7],
                   ever, now};
endmodule
`default_nettype wire
