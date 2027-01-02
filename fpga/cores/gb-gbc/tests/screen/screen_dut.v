// The signals vid_system_top.v's blending uses; run.sh appends the module's own lines.
module screen_dut #(parameter DMG_EFFECTS = 1)
(
    input         gClk, uart_rx_val,        // the firmware's messages, byte by byte
    input  [7:0]  uart_rx_data,
    input         hClk, hVsync, hHsync, gb_lcd_clkena,
    input  [14:0] gb_lcd_data_in,
    input  [2:0]  colorTempLevel,
    input  [15:0] hWrBurstQ,
    input  [1:0]  deadLines,
    input  [14:0] deadShade, deadInk,
    input         crosstalkOff, grainOff, dmgLook, colorTempApply, frameBlendEnable, frameBlendStrong,
    output [15:0] hGBData,
    output [17:0] shown
);
    wire [6:0]  rx_address;
    wire [79:0] rx_data;
    wire        rx_data_val, dead_line_write;
    wire [8:0]  dead_line_address;
    wire [31:0] dead_line_cells;
    reg         reset = 1'b1;
    always @(posedge gClk) reset <= 1'b0;
    uart_packet_wrapper_rx u_rx(.clk(gClk), .reset(reset), .uart_rx_data(uart_rx_data), .uart_rx_val(uart_rx_val), .uartDisabled(1'b0),
        .rx_address(rx_address), .rx_data(rx_data), .rx_data_val(rx_data_val));
    reg hHsync_r1 = 0, hVsync_r1 = 0;
    reg [7:0] screenX, screenY;
    always @(posedge hClk) begin
        hHsync_r1 <= hHsync;
        hVsync_r1 <= hVsync;
        if (hHsync & ~hHsync_r1) begin screenX <= 8'd0; screenY <= screenY + 1'd1; end
        else if (gb_lcd_clkena) screenX <= screenX + 1'd1;
        if (hVsync & ~hVsync_r1) screenY <= 8'd0;
    end
// BODY
