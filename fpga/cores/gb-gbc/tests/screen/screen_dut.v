// The signals vid_system_top.v's blending uses; run.sh appends the module's own lines.
module screen_dut #(parameter DMG_EFFECTS = 1)
(
    input         hClk, hVsync, hHsync, gb_lcd_clkena,
    input  [14:0] gb_lcd_data,
    input  [15:0] hWrBurstQ,
    input  [1:0]  deadLines,
    input  [14:0] deadShade, deadInk,
    input         dmgLook, colorTempApply, frameBlendEnable, frameBlendStrong,
    output [15:0] hGBData,
    output [17:0] shown
);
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
