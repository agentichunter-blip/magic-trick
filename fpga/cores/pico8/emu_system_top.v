// emu_system_top.v

module emu_system_top
(
    input [128:0] gg_code_x,
    input gg_clear_x,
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
    input               hHeadphones,    // hclk: headphones plugged in (speaker otherwise)
    input               lynxStretch,    // settings bit 15 (SCREEN FIT): 144x144 instead of 128x128 (p8_panel.sv)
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
    input   [10:0]      virtual_snapshot_qaddress,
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

    // All game logic runs on existing xclk. Never change the board PLL here.
    wire stop_h=!reset_n || !POWER_GOOD || maintenance_reset_h ||
        virtual_attempt_reset_h || !virtual_enable || !LCD_INIT_DONE;
    (* ASYNC_REG="TRUE" *) reg [1:0] stop_x=2'b11;
    (* ASYNC_REG="TRUE" *) reg [1:0] quiet_x=0;
    (* ASYNC_REG="TRUE" *) reg [8:0] buttons_meta=0,buttons_x=0;
    // A = O, B = X, Start = PICO-8's pause menu.
    wire play_h=MENU_CLOSED && !BTN_MENU;
    wire [8:0] keys_h={MENU_CLOSED && BTN_MENU && BTN_B,
        BTN_SEL && play_h, BTN_START && play_h,
        {BTN_B,BTN_A,BTN_DPAD_RIGHT,BTN_DPAD_LEFT,BTN_DPAD_DOWN,BTN_DPAD_UP} & {6{play_h}}};
    always @(posedge xclk or posedge stop_h) begin
        if(stop_h) begin stop_x<=2'b11;buttons_meta<=0;buttons_x<=0;end
        else begin stop_x<={stop_x[0],1'b0};buttons_meta<=keys_h;buttons_x<=buttons_meta;end
    end
    always @(posedge xclk or posedge xreset) begin
        if(xreset) quiet_x<=0;else quiet_x<={quiet_x[0],virtual_quiesce_h};
    end
    (* ASYNC_REG="TRUE" *) reg [1:0] stretch_x=0;
    always @(posedge xclk) stretch_x<={stretch_x[0],lynxStretch};
    wire rom_ready,rom_idle,rom_fault,video_overflow;
    reg fault_latched=0;
    always @(posedge xclk or posedge xreset) begin
        if(xreset) fault_latched<=0;
        else if(stop_x[1] && rom_idle) fault_latched<=0;
        else if(rom_fault || video_overflow) fault_latched<=1;
    end
    wire core_reset_x=stop_x[1] || fault_latched;
    (* ASYNC_REG="TRUE" *) reg [1:0] reset_h_sync=2'b11;
    always @(posedge hclk or posedge core_reset_x) begin
        if(core_reset_x) reset_h_sync<=2'b11;
        else reset_h_sync<={reset_h_sync[0],1'b0};
    end
    wire running; wire bad_image; wire save_dirty_x;
    wire [15:0] audio_x,audio_h;
    wire [15:0] unused_h;
    assign rom_ready=1; assign rom_fault=0; assign video_overflow=0;
    p8_board core(.clk(xclk),.mrst(xreset),.reset(core_reset_x),.pause(quiet_x[1]),.stretch(stretch_x[1]),.buttons(buttons_x),.hclk(hclk),.hreset(reset_h_sync[1]),
        .x_request(virtual_xrequest),.x_read(virtual_xread),.x_address(virtual_xaddress),.x_wdata(virtual_xwritedata),.x_length(virtual_xlength),
        .x_write_next(virtual_xwrite_next),.x_done(virtual_xdone),.x_valid(virtual_xread_valid),.x_rdata(virtual_xreaddata),.idle(rom_idle),
        .snap_blk(virtual_snapshot_block[1:0]),.snap_t(virtual_snapshot_request_toggle),.snap_seq(virtual_snapshot_sequence),.snap_ready(virtual_snapshot_ready),
        .snap_ready_seq(virtual_snapshot_ready_sequence),.save_dirty(save_dirty_x),.qclk(virtual_snapshot_qclk),.qaddr(virtual_snapshot_qaddress),.qdata(virtual_snapshot_qdata),
        .audio(audio_x),.running(running),.bad(bad_image),.lcd_pixel(gb_lcd_clkena),.lcd_data(gb_lcd_data),.lcd_mode(gb_lcd_mode),.lcd_on(gb_lcd_on),.lcd_vsync(gb_lcd_vsync));
    assign gb_lcd_repeat=0;
    assign virtual_state_status={1'b1,save_dirty_x,4'd0};   // bit 5: this core has the save state port (p8_save.sv)
    gg_audio_bridge audio_cdc(.xclk(xclk),.xreset(core_reset_x),
        .stereo({16'd0,audio_x}),.hclk(hclk),.hreset(reset_h_sync[1]),
        .sample({unused_h,audio_h}));
    // Mono; half level and less bass for the speaker (p8_audio_out.sv).
    p8_audio_out u_audio_out(
        .clk(hclk),.reset(reset_h_sync[1]),.bass_cut(!hHeadphones),
        .din(audio_h),.dout(left));
    assign right=left;
    (* ASYNC_REG="TRUE" *) reg [1:0] idle_h=0,initialized_h=0,reset_drained_h=0,dirty_h=0;
    always @(posedge hclk or negedge reset_n) begin
        if(!reset_n) begin dirty_h<=0;idle_h<=0;initialized_h<=0;reset_drained_h<=0;end
        else begin
            dirty_h<={dirty_h[0],save_dirty_x};
            idle_h<={idle_h[0],quiet_x[1] && rom_idle};
            reset_drained_h<={reset_drained_h[0],core_reset_x && rom_idle && !rom_fault};
            initialized_h<={initialized_h[0],!xreset && !rom_fault && !bad_image};
        end
    end
    assign virtual_quiesced_h=idle_h[1];
    assign virtual_core_reset_h=reset_drained_h[1];
    assign virtual_initialized=initialized_h[1];
    // The save (PICO-8 cartdata) is one block: save_dirty says it all (p8_save.sv).
    assign virtual_cart_written=0;
    assign virtual_cart_snapshot=0;
    assign virtual_save_dirty=dirty_h[1];
    assign virtual_rtc_state=0;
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
