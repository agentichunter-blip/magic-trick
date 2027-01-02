// vid_system_top.v

// DMG_EFFECTS=1 (Game Boy core): dmgLook, sent with the palette, turns trails on for
// original Game Boy games in place of the FRAME BLEND setting; deadLines (0-3) imitates
// a worn screen in those games
module vid_system_top #(parameter ISSIMU=0, parameter DMG_EFFECTS=0)
(
    input               appear_off,   // power switch off on USB power: black, backlight off
    input               gClk,
    input               hClk,
    input               pClk,
    input               reset,

    input               BTN_MENU,
    output reg          slideOutActive,

    output [5:0]        LCD_DB,
    output              LCD_ENABLE_UVC,
    output [17:0]       LCD_DB_UVC,
    output              LCD_DOTCLK,
    output              LCD_ENABLE,
    output              LCD_HSYNC,
    output              LCD_RESET,
    output              LCD_SPI_CSX,
    output              LCD_SPI_SCLK,
    output              LCD_SPI_SDA,
    input               LCD_TE,
    input               LCD_EN,
    output              LCD_GENLOCK,
    output              LCD_VSYNC,

    input               frameBlendEnable,
    input               frameBlendStrong,   // with frameBlendEnable: 1:1 instead of 3:1; without it: trails
    input               colorCorrectionEnableLCD,
    input               colorCorrectionEnableUVC,
    // Color temperature 0 (neutral) to 5 (warmest), as in ModRetro's stock
    // firmware v4.6 (oss-chromatic-console-fpga video.v, GPL-3.0). Applied to
    // the game picture only when colorTempApply is high, and always with
    // DMG_EFFECTS (that core picks the level: color and original games have their own).
    input       [2:0]   colorTempLevel,
    input               colorTempApply,
    input       [1:0]   deadLines,          // DMG_EFFECTS only
    input       [14:0]  deadShade,          // the palette's lightest color
    input       [14:0]  deadInk,            // and its darkest
    input               dead_line_write,        // gClk: the lines' memory
    input   [8:0]       dead_line_address,
    input   [31:0]      dead_line_cells,
    input               dmgLook,            // DMG_EFFECTS only
    input               crosstalkOff,       // DMG_EFFECTS only: dmgLook without the crosstalk
    input               grainOff,           // and without the paper grain
    input               voltageLow,
    input [1:0]         lowBattDispMode,
    input               showTimer,
    input               runTimer,
    input               resetTimer,
    input               gSecondEna,
    input               gPercentEna,
    input [31:0]        debug_system,
    input               debug_system_on,

    output              hGBNewLine,
    output reg [22:0]   hGBAddress,
    output              hGBWrite,
    output  [15:0]      hGBData,

    output              hValid,
    output              hHsync,
    output              hVsync,
    input [15:0]        hWrBurstQ,
    input [15:0]        hWrBurstQ2,
    output  reg         hDrawOSD,

    output              LCD_INIT_DONE,
    input               gb_lcd_clkena,
    input [14:0]        gb_lcd_data_in,
    input [1:0]         gb_lcd_mode,
    input               gb_lcd_on,
    input               gb_lcd_vsync

);

    ODDR u_ODDR(
        .Q0(LCD_DOTCLK),
        .Q1(),
        .D0(1'd1),
        .D1(1'd0),
        .TX(1'd1),
        .CLK(gClk)
    );


    ST7785_init #(ISSIMU)
    u_ST7785_init(
        .clk(pClk),
        .reset(reset),
        .LCD_CS(LCD_SPI_CSX),
        .LCD_SCK(LCD_SPI_SCLK),
        .LCD_SDA_SDI(LCD_SPI_SDA),
        .LCD_RST(LCD_RESET),
        .LCD_INIT_DONE(LCD_INIT_DONE)
    );

    wire [14:0] hColorPixel;
    assign hHsync = gb_lcd_mode[1];
    assign hVsync = gb_lcd_vsync;


    reg hHsync_r1;
    reg hVsync_r1;
    always@(posedge hClk)
    begin
        hHsync_r1 <= hHsync;
        hVsync_r1 <= hVsync;
    end

    reg hGBFrameBufferNum;
    always@(posedge hClk)
    begin
        if(hVsync&~hVsync_r1)
        begin
           hGBAddress        <= 23'h10000;
        end
        else
            // Never past the 144th row (0x10000 + 143*320): a stream that misses
            // its VSYNC must not write into PSRAM beyond the framebuffer (the
            // game ROM starts at 0x20000).
            if(hGBNewLine&~hVsync && hGBAddress < 23'h1B2C0)
                hGBAddress <= hGBAddress + 'd320;
    end

    assign  hGBWrite    = gb_lcd_clkena;
    assign  hGBNewLine  = ~hHsync&hHsync_r1;
    // Color temperature, ModRetro's math unchanged: bright pixels (all three
    // channels in the upper half) get red +level, green +level/2, blue -level;
    // pixels with two channels in the upper half get half that; others none.
    function [4:0] sat_add5;
        input [4:0] val;
        input [2:0] delta;
        reg [5:0] sum;
        begin
            sum = {1'b0, val} + {3'b0, delta};
            sat_add5 = sum[5] ? 5'd31 : sum[4:0];
        end
    endfunction
    function [4:0] sat_sub5;
        input [4:0] val;
        input [2:0] delta;
        begin
            sat_sub5 = (val < {2'b0, delta}) ? 5'd0 : (val - {2'b0, delta});
        end
    endfunction
    wire [2:0] color_temp_level = (colorTempLevel > 3'd5) ? 3'd5 : colorTempLevel;
    function [14:0] warmer;
        input [14:0] c;
        input [2:0]  level;
        reg   [2:0]  delta;
        begin
            delta = (c[4] & c[9] & c[14]) ? level :
                    ((c[4] & c[9]) | (c[4] & c[14]) | (c[9] & c[14])) ? {1'b0, level[2:1]} : 3'd0;
            warmer = {sat_sub5(c[14:10], delta), sat_add5(c[9:5], {1'b0, delta[2:1]}), sat_add5(c[4:0], delta)};
        end
    endfunction
    wire [14:0] gb_lcd_data = (colorTempApply || DMG_EFFECTS != 0) ? warmer(gb_lcd_data_in, color_temp_level) : gb_lcd_data_in;


    reg [7:0] screenX;
    reg [7:0] screenY;
    always@(posedge hClk) begin
        if (hHsync&~hHsync_r1) begin
            screenX <= 8'd0;
            screenY <= screenY + 1'd1;
        end else if (gb_lcd_clkena) begin
            screenX <= screenX + 1'd1;
        end

        if(hVsync&~hVsync_r1) begin
            hDrawOSD <= ~BTN_MENU;
            screenY  <= 8'd0;
        end
    end
        
    // Frame blending, 5-bit channels in, 6 bits shown. {strong, enable}:
    //   00 off:    the new pixel twice
    //   01 light:  new + half of (new + previous), that is 3/4 new + 1/4 previous
    //   11 strong: new + previous, that is 1/2 + 1/2; what a game shows every
    //              other frame becomes a steady shade
    //   10 trails: the framebuffer keeps a slowly following picture instead of
    //              the new pixel: it moves 3/4 of the way per frame, and the
    //              kept pictures before and after are shown 1:1. Steady like
    //              strong, and moving things fade out over a few frames. A 60 fps
    //              video of an original Game Boy gave 1/2 when scrolling starts and
    //              1/5 when it stops, but 3/8 and then 1/2 looked too blurry on the
    //              device, so this is a little sharper than the original.
    // The step rounds toward the new pixel, so a trail always fades out completely.
    wire look      = (DMG_EFFECTS != 0) && !colorTempApply && dmgLook;
    reg  blendOn   = 1'b0, trails = 1'b0;      // they only change from the menu
    always@(posedge hClk) begin
        blendOn <= ~look && frameBlendEnable;
        trails  <= look || (frameBlendStrong & ~frameBlendEnable);
    end
    function [10:0] blend6;     // {kept, shown}
        input [4:0] cur;
        input [4:0] prev;
        input       blend_on;
        input       blend_half;
        input       blend_keep;
        reg   [5:0] sum;
        reg   [5:0] diff;
        reg   [6:0] near;
        reg   [4:0] kept;
        begin
            sum  = {1'b0, cur} + {1'b0, prev};
            diff = {1'b0, cur} - {1'b0, prev};
            near = {1'b0, cur, ~diff[5]} + {1'b0, sum} + {6'd0, ~diff[5]};     // 3 cur + prev, and 2 to round up
            kept = blend_keep ? near[6:2] : cur;
            blend6 = {kept, {1'b0, (blend_keep | (blend_on & blend_half)) ? prev : cur}
                          + {1'b0, blend_keep ? kept : (blend_on & ~blend_half) ? sum[5:1] : cur}};
        end
    endfunction
    wire [5:0]  game_r, game_g, game_b;
    wire [4:0]  keep_r, keep_g, keep_b;
    assign {keep_r, game_r} = blend6(gb_lcd_data[4:0],   hWrBurstQ[4:0],   blendOn, frameBlendStrong, trails);
    assign {keep_g, game_g} = blend6(gb_lcd_data[9:5],   hWrBurstQ[9:5],   blendOn, frameBlendStrong, trails);
    assign {keep_b, game_b} = blend6(gb_lcd_data[14:10], hWrBurstQ[14:10], blendOn, frameBlendStrong, trails);
    assign  hGBData     = {1'd0, keep_b, keep_g, keep_r};

    // Crosstalk: dark dots also pull down the rest of their column. Every column keeps a running
    // total of the darkness above, which loses 1/16 per row; the picture gets up to 4 steps (of
    // 63) darker, about 10%. Downward only, and only with the 1989 / POCKET look. The idea and
    // the strength follow brickboy-dmg-fpgacore by kathoc (CREDITS.md); the circuit is ours.
    wire [17:0] game;
    generate if (DMG_EFFECTS != 0) begin : g_crosstalk
        wire [10:0] above;                  // 0 in the first row and without the look or with crosstalkOff
        reg         firstRow = 1'b0;
        reg  [4:0]  dark;                   // 16 x (darkness of the dot, black = 1) squared
        reg  [3:0]  pull = 4'd0;            // steps darker, -1 (the grain alone) to 5
        // Paper grain: the reflector behind an old screen is uneven. About one light dot in four
        // is a step lighter or darker, always the same ones, and more often in some patches than
        // in others. The patches are a 16 x 8 grid of four levels, 4 dots apart and repeating;
        // random dots move the place that is looked up, which blurs the grid, and decide with the
        // level. Pattern and strength follow brickboy-dmg-fpgacore's sheet; the circuit is ours.
        localparam [255:0] PAPER = 256'h06bfe55b10ae546f619f990b95ab995bea5829fdfea90567fad4016bed40106a;
        reg  [22:0] noise = 23'd0;          // the same bits every frame
        reg  [1:0]  paper = 2'd0;
        wire [2:0]  blurX = {1'b0, screenX[1:0]} + {1'b0, noise[1:0]};
        wire [2:0]  blurY = {1'b0, screenY[1:0]} + {1'b0, noise[3:2]};
        wire [3:0]  paperX = screenX[5:2] + {3'd0, blurX[2]};
        wire [2:0]  paperY = screenY[4:2] + {2'd0, blurY[2]};
        reg  [4:0]  odds;                   // of 32, for a changed dot in this patch
        always@(*) case (paper)
            2'd0, 2'd3: odds = 5'd12;
            default:    odds = 5'd4;
        endcase
        wire grain   = look & ~grainOff & keep_g[4];            // dark dots hide the paper
        wire darker  = grain & (paper[1] ? noise[8:4] == 5'd0 & ~paper[0] : noise[8:4] < odds);
        wire lighter1 = grain & (paper[1] ? ~noise[8:4] < odds : &noise[8:4] & paper[0]);
        wire [4:0]  steps = {1'b0, above[10:7]} + {{3{lighter1}}, lighter1 | darker, screenY[0]};
        always@(*) begin
            case (keep_g)                   // the look's greens: 24 or 23 is light, 12 is black
                5'd21:             dark = 5'd1;
                5'd20:             dark = 5'd2;
                5'd19:             dark = 5'd3;
                5'd18:             dark = 5'd4;
                5'd17:             dark = 5'd5;
                5'd16:             dark = 5'd7;
                5'd15:             dark = 5'd9;
                5'd14:             dark = 5'd11;
                5'd13:             dark = 5'd13;
                default:           dark = (keep_g > 5'd21) ? 5'd0 : 5'd16;
            endcase
        end
        crosstalk_ram u_crosstalk_ram(
            .clk(hClk), .clear(firstRow | ~look | crosstalkOff), .we(gb_lcd_clkena), .column(screenX),
            .d(above + {{4{1'b0}}, dark, 2'd0} + {4'd15, ~above[10:4]} + 11'd1), .q(above)
        );
        always@(posedge hClk) begin
            if (hVsync)                     firstRow <= 1'b1;
            else if (~hHsync & hHsync_r1)   firstRow <= 1'b0;
            pull <= steps[4:1];             // crosstalk in half steps: every other row
            if (hVsync)                     noise <= 23'h2A5F31;
            else if (gb_lcd_clkena)         noise <= {noise[13:0], noise[22:14] ^ noise[17:9]};
            paper <= PAPER[{paperY, paperX, 1'b0} +: 2];
        end
        assign game = {game_b - {{3{pull[3]}}, pull[3:1]}, game_g - {{2{pull[3]}}, pull}, game_r - {{2{pull[3]}}, pull}};
    end else begin : g_no_crosstalk
        assign game = {game_b, game_g, game_r};
    end endgenerate

    // Dead lines: columns and rows whose ribbon contact failed. An undriven line is a little
    // lighter than the lightest shade, so it shows on a blank screen too. The firmware draws
    // the pattern into this memory: one 4-bit cell for every 16 rows of a column (cells 0-9),
    // and cell 15 of column y for the whole row y. Drawn on the way to the screen only: frame
    // blending never sees it. Our own logic; how worn screens behave was learned from photos
    // and from brickboy-dmg-fpgacore by kathoc (CREDITS.md).
    //   0-8  light, eighths of the dead line shown       9, 10  light, a loose contact: half a
    //   12-15 dark, 2, 4, 6 or 8 eighths                       second in every four it nearly works
    wire [17:0] psel;
    generate if (DMG_EFFECTS != 0) begin : g_dead
        wire [3:0] deadCell;
        reg  [3:0] deadRow = 4'd0;
        reg  [3:0] deadLevel;               // eighths
        reg  [2:0] deadMix = 3'd0;          // quarters of the dead line shown, 0-4
        reg [17:0] deadColor;
        reg  [7:0] deadFrame = 8'd0;
        wire [3:0] deadNow = (deadCell != 4'd0) ? deadCell : deadRow;
        dead_line_ram u_dead_line_ram(
            .wclk(gClk), .we(dead_line_write), .waddr(dead_line_address), .wdata(dead_line_cells),
            // between two lines screenY is already the number of the coming row
            .rclk(hClk), .raddr(hHsync ? {screenX, screenY[7:4]} : {screenY, 4'd15}), .rdata(deadCell)
        );
        always@(*) begin
            if (deadNow[3:2] == 2'b11)                   deadLevel = {{1'b0, deadNow[1:0]} + 3'd1, 1'b0};
            else if (deadNow[3] && deadNow[1:0] != 2'd0) deadLevel = (deadFrame[7:5] == {1'b0, deadNow[1], 1'b0}) ? 4'd2 : 4'd8;
            else                                         deadLevel = deadNow;
        end
        function [5:0] lighter;             // a quarter of the way to white
            input [4:0] c;
            lighter = {c, 1'b0} + {2'd0, ~c[4:1]};
        endfunction
        function [5:0] mix;
            input [5:0] pix;
            input [5:0] line;
            input [2:0] q;
            reg   [6:0] avg, two;
            begin
                avg = {1'b0, pix} + {1'b0, line};
                two = {1'b0, avg[6:1]} + {1'b0, q[1] ? line : pix};
                mix = q[2] ? line : q == 3'd2 ? avg[6:1] : q == 3'd0 ? pix : two[6:1];
            end
        endfunction
        wire        deadDark = (deadNow[3:2] == 2'b11);
        wire [14:0] deadBase = warmer(deadDark ? deadInk : deadShade, color_temp_level);   // as the picture
        always@(posedge hClk) begin
            if (hVsync & ~hVsync_r1) deadFrame <= deadFrame + 1'd1;
            if (~hHsync_r1) deadRow <= deadCell;
            // odd rows round up: eighths from quarters
            deadMix   <= (~colorTempApply && deadLines != 2'd0) ? (deadLevel + {3'd0, screenY[0]}) >> 1 : 3'd0;
            deadColor <= deadDark ? {deadBase[14:10], 1'b0, deadBase[9:5], 1'b0, deadBase[4:0], 1'b0} :
                         {lighter(deadBase[14:10]), lighter(deadBase[9:5]), lighter(deadBase[4:0])};
        end
        assign psel = {mix(game[17:12], deadColor[17:12], deadMix), mix(game[11:6], deadColor[11:6], deadMix), mix(game[5:0], deadColor[5:0], deadMix)};
    end else begin : g_no_dead
        assign psel = game;
    end endgenerate

    // OSD and overlay
    reg [17:0] overlayColor;
    reg overlayActive;
    reg overlayCrush;
    
    wire overlayActive_batteryFront;
    wire overlayActive_batteryBack;
    wire overlayActive_TimerFront;
    wire overlayActive_TimerBack;
    wire overlayActive_TimerNumber;
    wire overlayActive_debug;
    
    overlayBatteryFront u_overlayBatteryFront
    (
       .screenX       (screenX),
       .screenY       (screenY),
       .overlayActive (overlayActive_batteryFront)
    );     
    
    overlayBatteryBack u_overlayBatteryBack
    (
       .screenX       (screenX),
       .screenY       (screenY),
       .overlayActive (overlayActive_batteryBack)
    ); 
    
    overlayTimerFront u_overlayTimerFront
    (
       .screenX       (screenX),
       .screenY       (screenY),
       .overlayActive (overlayActive_TimerFront)
    );     
    
    overlayTimerBack u_overlayTimerBack
    (
       .screenX       (screenX),
       .screenY       (screenY),
       .overlayActive (overlayActive_TimerBack)
    ); 
    
    reg [3:0] timePL = 4'd0;
    reg [3:0] timePH = 4'd0;
    reg [3:0] timeSL = 4'd0;
    reg [3:0] timeSH = 4'd0;
    reg [3:0] timeML = 4'd0;
    reg [3:0] timeMH = 4'd0;
    reg [3:0] timeHL = 4'd0;
    
    // Flash the low battery indicator when configured
    localparam LB_VIS_SHOW  = 2'b00;
    localparam LB_VIS_BLINK = 2'b01;
    localparam LB_VIS_HIDE  = 2'b10;
    localparam LB_VIS_RSVD  = 2'b11;

    typedef enum reg {
        LBB_HIDE = 1'b0,
        LBB_SHOW = 1'b1
    } low_batt_blink_state_t;

    low_batt_blink_state_t LBBState = LBB_HIDE;
    reg showLowBatt = 0;

    always@(posedge gClk) begin
        if (runTimer && gPercentEna) begin
            if (timePL == 4'd9) begin
               timePH <= timePH + 1'd1;
               timePL <= 4'd0;
            end else begin
               timePL <= timePL + 1'd1;
            end
        end
        
        if (runTimer && gSecondEna) begin
            timePL <= 4'd0;
            timePH <= 4'd0;
            if (timeSL == 4'd9) begin
               timeSL <= 4'd0;
               if (timeSH == 4'd5) begin
                  timeSH <= 4'd0;
                  if (timeML == 4'd9) begin
                     timeML <= 4'd0;
                     if (timeMH == 4'd5) begin
                        timeMH <= 4'd0;
                        if (timeHL == 4'd9) begin
                           timePL <= 4'd9;
                           timePH <= 4'd9;
                           timeSL <= 4'd9;
                           timeSH <= 4'd5;
                           timeML <= 4'd9;
                           timeMH <= 4'd5;
                           timeHL <= 4'd9;
                        end else begin
                           timeHL <= timeHL + 1'd1;
                        end
                     end else begin
                        timeMH <= timeMH + 1'd1;
                     end
                  end else begin
                     timeML <= timeML + 1'd1;
                  end
               end else begin
                  timeSH <= timeSH + 1'd1;
               end
            end else begin
               timeSL <= timeSL + 1'd1;
            end
        end
        
        if (resetTimer) begin
            timePL <= 4'd0;
            timePH <= 4'd0;
            timeSL <= 4'd0;
            timeSH <= 4'd0;
            timeML <= 4'd0;
            timeMH <= 4'd0;
            timeHL <= 4'd0;
        end

        if ( lowBattDispMode == LB_VIS_BLINK ) begin
            if (gSecondEna == 1) begin
                case (LBBState)
                    LBB_HIDE: begin
                        LBBState <= LBB_SHOW;
                    end

                    LBB_SHOW: begin
                        LBBState <= LBB_HIDE;
                    end
                endcase
            end

            showLowBatt <= (LBBState == LBB_SHOW);
        end else if ( lowBattDispMode == LB_VIS_HIDE ) begin
            LBBState <= LBB_HIDE;
            showLowBatt <= 0;
        end else begin
            LBBState <= LBB_HIDE;
            showLowBatt <= ((lowBattDispMode == LB_VIS_SHOW) || (lowBattDispMode == LB_VIS_RSVD));
        end


    end
    
    wire [1:0] screenXNumber = (screenX >=  4 && screenX <=  6) ? (screenX -  4) :
                               (screenX >=  8 && screenX <=  8) ? (screenX -  8) :
                               (screenX >= 10 && screenX <= 13) ? (screenX - 10) :
                               (screenX >= 14 && screenX <= 17) ? (screenX - 14) :
                               (screenX >= 18 && screenX <= 18) ? (screenX - 18) :
                               (screenX >= 20 && screenX <= 23) ? (screenX - 20) :
                               (screenX >= 24 && screenX <= 27) ? (screenX - 24) :
                               (screenX >= 28 && screenX <= 28) ? (screenX - 28) :
                               (screenX >= 30 && screenX <= 33) ? (screenX - 30) :
                               (screenX >= 34 && screenX <= 37) ? (screenX - 34) :
                               2'd3;

    wire [2:0] screenYNumber = (screenY >= 8 && screenY <= 12) ? (screenY - 8) :
                               3'd7;
   
    wire [3:0] screenNumber =  (screenX >=  4 && screenX <=  6) ? timeHL :
                               (screenX >=  8 && screenX <=  8) ? 4'd10 :
                               (screenX >= 10 && screenX <= 13) ? timeMH :
                               (screenX >= 14 && screenX <= 17) ? timeML :
                               (screenX >= 18 && screenX <= 18) ? 4'd10 :
                               (screenX >= 20 && screenX <= 23) ? timeSH :
                               (screenX >= 24 && screenX <= 27) ? timeSL :
                               (screenX >= 28 && screenX <= 28) ? 4'd11 :
                               (screenX >= 30 && screenX <= 33) ? timePH :
                               (screenX >= 34 && screenX <= 37) ? timePL :
                               4'd15;
   
    overlayTimerNumber u_overlayTimerNumber
    (
       .screenX       (screenXNumber),
       .screenY       (screenYNumber),
       .number        (screenNumber),
       .overlayActive (overlayActive_TimerNumber)
    ); 
    
    
    
   wire [1:0] debugXNumber = (screenX >=  0 && screenX <=  3) ? (screenX -  0) :
                             (screenX >=  4 && screenX <=  7) ? (screenX -  4) :
                             (screenX >=  8 && screenX <= 11) ? (screenX -  8) :
                             (screenX >= 12 && screenX <= 15) ? (screenX - 12) :
                             (screenX >= 16 && screenX <= 19) ? (screenX - 16) :
                             (screenX >= 20 && screenX <= 23) ? (screenX - 20) :
                             (screenX >= 24 && screenX <= 27) ? (screenX - 24) :
                             (screenX >= 28 && screenX <= 31) ? (screenX - 28) :
                             2'd3;

    wire [2:0] debugYNumber = (screenY >= 136) ? (screenY - 136) :
                               3'd7;
   
    wire [3:0] debugNumber =  (screenX >=  0 && screenX <=  3) ? debug_system[31:28] :
                              (screenX >=  4 && screenX <=  7) ? debug_system[27:24] :
                              (screenX >=  8 && screenX <= 11) ? debug_system[23:20] :
                              (screenX >= 12 && screenX <= 15) ? debug_system[19:16] :
                              (screenX >= 16 && screenX <= 19) ? debug_system[15:12] :
                              (screenX >= 20 && screenX <= 23) ? debug_system[11: 8] :
                              (screenX >= 24 && screenX <= 27) ? debug_system[ 7: 4] :
                              (screenX >= 28 && screenX <= 31) ? debug_system[ 3: 0] :
                              4'd15;
   
    overlayDebug u_overlayDebug
    (
       .screenX       (debugXNumber),
       .screenY       (debugYNumber),
       .number        (debugNumber),
       .overlayActive (overlayActive_debug)
    ); 
    
    
    wire osdTransparent = (hWrBurstQ2 == 16'hF81F) ? 1'd1 : 1'd0;

    always@(posedge hClk)
    begin
        overlayColor  <= {hWrBurstQ2[4:0],hWrBurstQ2[0],hWrBurstQ2[10:6],hWrBurstQ2[6],hWrBurstQ2[15:11],hWrBurstQ2[11]};
        overlayActive <= hDrawOSD & ~osdTransparent;  
        overlayCrush  <= hDrawOSD & osdTransparent;
        
        if (~hDrawOSD) begin
            if (debug_system_on && overlayActive_debug) begin
               overlayColor  <= {6'h00, 6'h00, 6'h00}; // black
               overlayActive <= 1'b1;
            end else if (debug_system_on && screenX <= 31 && screenY >= 136) begin
               overlayColor  <= {6'h3F, 6'h3F, 6'h3F}; // white
               overlayActive <= 1'b1;            
            end else if (voltageLow && showLowBatt && overlayActive_batteryFront) begin
               overlayColor  <= {6'h00, 6'h00, 6'h3F}; // red
               overlayActive <= 1'b1;
            end else if (showTimer && (overlayActive_TimerFront || overlayActive_TimerNumber)) begin
               overlayColor  <= {6'h3F, 6'h3F, 6'h3F}; // white
               overlayActive <= 1'b1;
            end else if ((voltageLow && showLowBatt && overlayActive_batteryBack) || (showTimer && overlayActive_TimerBack)) begin
               overlayCrush  <= 1'b1;
            end
        end
    end

    // High = Blue
    // Mid = Green
    // LSBs == Red

    wire hValidCorrected;
    wire hHsyncCorrected;
    wire hVsyncCorrected;
    wire [17:0] hColorPixelCorrected;
    wire [17:0] hColorPixelUVCCorrected;

    color_correction u_color_correction(
        .hClk(hClk),
        .hValid(gb_lcd_clkena),
        .hHsync(gb_lcd_mode[1]),
        .hVsync(gb_lcd_vsync),
        .hCorrectLCD(colorCorrectionEnableLCD),
        .hCorrectUVC(colorCorrectionEnableUVC),
        .hColorPixel(psel),
        .hValidCorrected(hValidCorrected),
        .hHsyncCorrected(hHsyncCorrected),
        .hVsyncCorrected(hVsyncCorrected),
        .hColorPixelCorrected(hColorPixelCorrected),
        .hColorPixelUVCCorrected(hColorPixelUVCCorrected)
    );
    
    wire [17:0] hColorPixelLCD = overlayCrush ? {2'd0,hColorPixelCorrected[17:14],2'd0,hColorPixelCorrected[11:8],2'd0,hColorPixelCorrected[5:2]} : 
                                 overlayActive ? overlayColor : hColorPixelCorrected;
                                 
    wire [17:0] hColorPixelUVC = overlayCrush ? {2'd0,hColorPixelUVCCorrected[17:14],2'd0,hColorPixelUVCCorrected[11:8],2'd0,hColorPixelUVCCorrected[5:2]} : 
                                 overlayActive ? overlayColor : hColorPixelUVCCorrected;

    ST7785_panel_master u_ST7785_panel_master(
        .appear_off(appear_off),
        .gClk(gClk),
        .nRST(LCD_INIT_DONE),
        .hClk(hClk),
        .hValid(hValidCorrected),
        .hHsync(hHsyncCorrected),
        .hVsync(hVsyncCorrected),
        .hColorPixel(hColorPixelLCD),
        .hColorPixelUVC(hColorPixelUVC),

        .lcd_on(gb_lcd_on),
        .LCD_EN(LCD_EN),
        .LCD_DE(LCD_ENABLE),
        .LCD_HSYNC(LCD_HSYNC),
        .LCD_VSYNC(LCD_VSYNC),
        .LCD_GENLOCK(LCD_GENLOCK),
        .LCD_DB(LCD_DB),
        .LCD_ENABLE_UVC(LCD_ENABLE_UVC),
        .LCD_DB_UVC(LCD_DB_UVC)
    );

endmodule

// 160 columns of 16 cells, written eight cells at a time.
module dead_line_ram(
    input         wclk, we,
    input  [8:0]  waddr,
    input  [31:0] wdata,
    input         rclk,
    input  [11:0] raddr,
    output [3:0]  rdata
);
    wire [27:0] unused;
    SDPB #(.READ_MODE(1'b0), .BIT_WIDTH_0(32), .BIT_WIDTH_1(4), .BLK_SEL_0(3'b000), .BLK_SEL_1(3'b000), .RESET_MODE("SYNC")) u_ram(
        .DO({unused, rdata}), .DI(wdata), .BLKSELA(3'b000), .BLKSELB(3'b000),
        .ADA({waddr, 1'b0, 4'b1111}), .ADB({raddr, 2'b00}),
        .CLKA(wclk), .CLKB(rclk), .CEA(we), .CEB(1'b1), .OCE(1'b1), .RESET(1'b0)
    );
endmodule

// One running total per column of the screen.
module crosstalk_ram(
    input         clk, clear, we,
    input  [7:0]  column,
    input  [10:0] d,
    output [10:0] q
);
    wire [20:0] unused;
    SDPB #(.READ_MODE(1'b0), .BIT_WIDTH_0(16), .BIT_WIDTH_1(16), .BLK_SEL_0(3'b000), .BLK_SEL_1(3'b000), .RESET_MODE("SYNC")) u_ram(
        .DO({unused, q}), .DI({21'd0, d}), .BLKSELA(3'b000), .BLKSELB(3'b000),
        .ADA({2'd0, column, 4'b0011}), .ADB({2'd0, column, 4'b0000}),
        .CLKA(clk), .CLKB(clk), .CEA(we), .CEB(1'b1), .OCE(1'b1), .RESET(clear)
    );
endmodule

module color_correction(
    input                     hClk,

    input                     hCorrectLCD,
    input                     hCorrectUVC,

    input                     hValid,
    input                     hHsync,
    input                     hVsync,
    input       [17:0]        hColorPixel,

    output  reg               hValidCorrected,
    output  reg               hHsyncCorrected,
    output  reg               hVsyncCorrected,
    output  reg [17:0]        hColorPixelCorrected,
    output  reg [17:0]        hColorPixelUVCCorrected
);

    wire [5:0] red = hColorPixel[5:0];
    wire [5:0] green = hColorPixel[11:6];
    wire [5:0] blue = hColorPixel[17:12];

    wire [9:0] r10 = (red * 'd13) + (green * 'd2) + blue; // 999
    wire [7:0] g8 = (green * 'd3) + blue; // 252
    wire [9:0] b10 = (red * 'd3) + (green * 'd2) + (blue * 'd11); // 1008

    wire [15:0] rlcd1 = red[5:1]  * 'd216  + green[5:1] * 'd30;
    wire [15:0] rlcd2 = blue[5:1] * 'd25;
    wire [15:0] rlcd3 = ( rlcd1 < rlcd2 ) ? 'd0 : rlcd1 - rlcd2;
    wire [15:0] glcd = red[5:1] * 'd39  + green[5:1] * 'd137 +  blue[5:1] * 'd24;//620 + 1054 + 217 = 1891
    wire [15:0] blcd = red[5:1] * 'd21  + green[5:1] * 'd24 +  blue[5:1] * 'd125;//620 + 1054 + 217 = 1891

    wire [5:0] blcdc = blcd[13] ? 6'h3F : blcd[12:7];
    wire [5:0] glcdc = glcd[13] ? 6'h3F : glcd[12:7];
    wire [5:0] rlcdc = rlcd3[13] ? 6'h3F : rlcd3[12:7];

    always@(posedge hClk)
    begin
        hValidCorrected <= hValid;
        hHsyncCorrected <= hHsync;
        hVsyncCorrected <= hVsync;
        hColorPixelCorrected    <= ~hCorrectLCD ? {blue, green, red} : {blcdc, glcdc, rlcdc};
        hColorPixelUVCCorrected <= ~hCorrectUVC ? {blue, green, red} : {b10[9:4], g8[7:2], r10[9:4]};
    end

endmodule