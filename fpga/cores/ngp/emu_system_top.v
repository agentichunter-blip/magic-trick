// The shell's core slot, filled with the Neo Geo Pocket Color. Ports are the shell's (cores/lynx/emu_system_top.v) plus the console clock.

module emu_system_top #(parameter LINES = 9)   // memory cache: 2^LINES lines of 32 bytes
(
    input [128:0] gg_code_x,
    input gg_clear_x,
    input               cclk, clock_ok,   // 49.133 MHz console clock
    input               hclk,
    input               pclk,
    input               xclk,
    input               reset_n,
    input               xreset,
    input               POWER_GOOD,
    input               maintenance_reset_h,
    input               virtual_attempt_reset_h,
    input               virtual_quiesce_h,
    output              virtual_quiesced_h,
    output              virtual_core_reset_h,
    
    input               customPaletteEna,
    input [63:0]        paletteBGIn,
    input [63:0]        paletteOBJ0In,
    input [63:0]        paletteOBJ1In,
    input               paletteOff,
    input               lynxStretch,    // settings bit 15: fill the panel (see lynx_video_bridge.sv)
    output              gbc_mode,
    output [63:0]       gpd,
    
    input               BTN_NODIAGONAL,
    input               BTN_A,
    input               BTN_B,
    input               BTN_DPAD_DOWN,
    input               BTN_DPAD_LEFT,
    input               BTN_DPAD_RIGHT,
    input               BTN_DPAD_UP,
    input               BTN_MENU,
    input               BTN_SEL,
    input               BTN_START,
    input               MENU_CLOSED,
    output              boot_rom_enabled,
    output  [15:0]      CART_A,
    output              CART_CLK,
    output              CART_CS,
    input   [7:0]       CART_D_IN,
    output  [7:0]       CART_D_OUT,
    output              CART_D_OE,
    output              CART_RD,
    input               CART_RST,   // unused; cartridge_interface owns the pin
    output              CART_WR,

    input               virtual_enable,
    input   [2:0]       virtual_mapper_select,
    input               virtual_mbc1m,
    input               virtual_mbc30,
    input   [7:0]       virtual_cart_type,
    input               virtual_has_ram,
    input   [3:0]       virtual_ram_mask,
    input   [8:0]       virtual_rom_mask,
    input  [32:0]       virtual_rtc_time,
    input               virtual_rtc_restore_write,
    input   [2:0]       virtual_rtc_restore_address,
    input  [15:0]       virtual_rtc_restore_data,
    output [28:0]       virtual_rtc_state,
    output              virtual_initialized,
    output              virtual_save_dirty,
    output              virtual_xrequest,
    output              virtual_xread,
    output [22:0]       virtual_xaddress,
    output [15:0]       virtual_xwritedata,
    output [10:0]       virtual_xlength,
    input               virtual_xwrite_next,
    input               virtual_xdone,
    input               virtual_xread_valid,
    input  [15:0]       virtual_xreaddata,
    input               virtual_snapshot_request_toggle,
    input   [6:0]       virtual_snapshot_block,
    input   [15:0]      virtual_snapshot_sequence,
    output              virtual_snapshot_ready,
    output  [15:0]      virtual_snapshot_ready_sequence,
    input               virtual_state_freeze_toggle,
    input               virtual_state_release_toggle,
    input               virtual_state_load_toggle,
    input               virtual_cart_import,     // level, set before start
    output  [5:0]       virtual_state_status,    // imported, cart dirty, loaded, fault, frozen, busy (xclk)
    output  [31:0]      virtual_cart_written,    // 1 KiB cartridge RAM blocks written (xclk)
    output  [31:0]      virtual_cart_snapshot,   // ... before the current copy
    input               virtual_snapshot_qclk,
    input   [9:0]       virtual_snapshot_qaddress,
    output  [7:0]       virtual_snapshot_qdata,

    input               IR_RX,
    output              IR_LED,

    inout               LINK_CLK,
    input               LINK_IN,
    output              LINK_OUT,

    output [15:0]       left,
    output [15:0]       right,

    output lcd_on_int,
    output lcd_off_overwrite,
    
    input               LCD_INIT_DONE,
    output              gb_lcd_clkena,
    output [14:0]       gb_lcd_data,
    output              gb_lcd_repeat,     // show the framebuffer's previous pixel
    output [1:0]        gb_lcd_mode,
    output              gb_lcd_on,
    output              gb_lcd_vsync
    
);

    // ---- resets: stop_h is the shell's; the console and the memory bridge each get their own copy
    wire stop_h = !reset_n || !POWER_GOOD || maintenance_reset_h || virtual_attempt_reset_h || !virtual_enable || !LCD_INIT_DONE;
    wire stop_a = stop_h || !clock_ok;
    (* ASYNC_REG="TRUE" *) reg [1:0] stop_x = 2'b11, stop_c = 2'b11, stop_s = 2'b11; reg [7:0] go = 8'd0;
    always @(posedge xclk or posedge stop_a) if (stop_a) stop_x <= 2'b11; else stop_x <= {stop_x[0], 1'b0};
    always @(posedge cclk or posedge stop_a) if (stop_a) stop_c <= 2'b11; else stop_c <= {stop_c[0], 1'b0};
    always @(posedge hclk or posedge stop_a) if (stop_a) stop_s <= 2'b11; else stop_s <= {stop_s[0], 1'b0};
    reg creset = 1'b1; always @(posedge cclk) begin go <= stop_c[1] ? 8'd0 : go + {7'd0, !(&go)}; creset <= !(&go); end      // after the cache has been emptied
    // ---- inputs. Select is the console's Option button
    wire play_h = MENU_CLOSED && !BTN_MENU;
    (* ASYNC_REG="TRUE" *) reg [6:0] b0 = 7'd0, b1 = 7'd0; (* ASYNC_REG="TRUE" *) reg [1:0] quiet_c = 2'd0;
    always @(posedge cclk) begin
        b0 <= {BTN_SEL || BTN_START, BTN_B, BTN_A, BTN_DPAD_RIGHT, BTN_DPAD_LEFT, BTN_DPAD_DOWN, BTN_DPAD_UP} & {7{play_h}}; b1 <= b0;
        quiet_c <= {quiet_c[0], virtual_quiesce_h};
    end
    // ---- console
    wire bios_rd, bios_ok, c_req, c_we, c_done, l_rd, l_done, px, de, sp, hold, resume_ok, paused, bad_image, crop, mem_idle, video_overflow;
    wire [14:0] bios_a, l_a; wire [15:0] bios_q, c_wdata, c_rdata, l_q, al, ar, al_h, ar_h; wire [21:0] c_addr; wire [1:0] c_be; wire [11:0] rgb; wire [63:0] dirty;
    ngpc_board board (.clk(cclk), .reset(creset), .quiet(quiet_c[1]), .btn(b1), .bios_rd(bios_rd), .bios_a(bios_a), .bios_q(bios_q), .bios_ok(bios_ok),
        .c_req(c_req), .c_we(c_we), .c_addr(c_addr), .c_wdata(c_wdata), .c_be(c_be), .c_rdata(c_rdata), .c_done(c_done),
        .l_rd(l_rd), .l_a(l_a), .l_q(l_q), .l_done(l_done), .px(px), .de(de), .sp(sp), .rgb(rgb), .audio_l(al), .audio_r(ar),
        .hold(hold), .resume_ok(resume_ok), .paused(paused), .bad_image(bad_image), .crop(crop));
    ngpc_mem #(.LINES(LINES)) mem (.clk(cclk), .bios_rd(bios_rd), .bios_a(bios_a), .bios_q(bios_q), .bios_ok(bios_ok),
        .c_req(c_req), .c_we(c_we), .c_addr(c_addr), .c_wdata(c_wdata), .c_be(c_be), .c_rdata(c_rdata), .c_done(c_done),
        .l_rd(l_rd), .l_a(l_a), .l_q(l_q), .l_done(l_done), .xclk(xclk), .xreset(xreset), .flush(stop_x[1]), .idle(mem_idle),
        .x_req(virtual_xrequest), .x_rd(virtual_xread), .x_addr(virtual_xaddress), .x_wdata(virtual_xwritedata), .x_len(virtual_xlength),
        .x_done(virtual_xdone), .x_valid(virtual_xread_valid), .x_rdata(virtual_xreaddata),
        .snap_t(virtual_snapshot_request_toggle), .snap_block(virtual_snapshot_block), .snap_seq(virtual_snapshot_sequence),
        .snap_ready(virtual_snapshot_ready), .snap_ready_seq(virtual_snapshot_ready_sequence),
        .qclk(virtual_snapshot_qclk), .qaddr(virtual_snapshot_qaddress), .qdata(virtual_snapshot_qdata), .dirty(dirty));
    ngpc_video_bridge video_cdc (.clk(cclk), .reset(creset), .crop(crop), .px(px), .de(de), .sp(sp), .rgb(rgb), .hold(hold), .resume_ok(resume_ok),
        .hclk(hclk), .hreset(stop_s[1]), .overflow(video_overflow), .lcd_pixel(gb_lcd_clkena), .lcd_data(gb_lcd_data), .lcd_repeat(gb_lcd_repeat),
        .lcd_mode(gb_lcd_mode), .lcd_on(gb_lcd_on), .lcd_vsync(gb_lcd_vsync));
    gg_audio_bridge audio_cdc (.xclk(cclk), .xreset(creset), .stereo({al, ar}), .hclk(hclk), .hreset(stop_s[1]), .sample({al_h, ar_h}));
    lynx_audio_lpf u_audio_lpf (.clk(hclk), .reset(stop_s[1]), .in_l(al_h), .in_r(ar_h), .out_l(left), .out_r(right));
    // ---- status for the shell and the MCU
    (* ASYNC_REG="TRUE" *) reg [1:0] idle_h = 2'd0, init_h = 2'd0, drained_h = 2'd0, dirty_h = 2'd0; reg any = 1'b0;
    always @(posedge xclk) any <= |dirty;
    always @(posedge hclk or negedge reset_n)
        if (!reset_n) begin idle_h <= 2'd0; init_h <= 2'd0; drained_h <= 2'd0; dirty_h <= 2'd0; end
        else begin idle_h <= {idle_h[0], paused && mem_idle}; init_h <= {init_h[0], !xreset && !bad_image}; drained_h <= {drained_h[0], stop_x[1] && mem_idle}; dirty_h <= {dirty_h[0], any}; end
    assign virtual_quiesced_h = idle_h[1]; assign virtual_core_reset_h = drained_h[1]; assign virtual_initialized = init_h[1];
    assign virtual_save_dirty = dirty_h[1]; assign virtual_cart_written = dirty[31:0]; assign virtual_cart_snapshot = dirty[63:32];   // 64 KiB blocks written
    assign virtual_state_status = {1'b0, any, 4'd0}; assign virtual_rtc_state = 0;
    assign gbc_mode=1;
    assign gpd=0;
    assign boot_rom_enabled=0;
    assign lcd_on_int=gb_lcd_on;
    assign lcd_off_overwrite=0;
    assign CART_A=16'hffff;
    assign CART_CLK=0;
    assign CART_CS=1;
    assign CART_RD=1;
    assign CART_WR=1;
    assign CART_D_OUT=0;
    assign CART_D_OE=0;
    assign LINK_CLK=1'bz;
    assign LINK_OUT=1;
    assign IR_LED=0;

endmodule
