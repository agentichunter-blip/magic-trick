// SSD1306 display controller as the Arduboy drives it, for the mini core.
// Written from the SSD1306 datasheet: it follows the SPI bus (sampled on the
// system clock, like every other signal in a scanned system), decodes the
// commands that move the RAM pointer or change what is shown, and reports
// every display RAM write (oled_we) instead of keeping a display RAM: the
// board writes the eight pixels into the panel frame buffer.
//   oled_x       screen column 0-127 (segment remap applied)
//   oled_page    RAM page 0-7, oled_byte bit 0 is its top row
//   oled_flip_y  COM scan not remapped: rows run bottom to top
//   oled_frame   the write is at the start of the address window (a new frame)
// Scrolling, display start line/offset and contrast are not shown.
module ab_oled(
    input clk,
    input rst,
    input cs_n, dc, sck, mosi,
    output reg oled_we,
    output reg oled_frame,
    output reg [6:0] oled_x,
    output reg [2:0] oled_page,
    output reg [7:0] oled_byte,
    output oled_flip_y,
    output reg oled_on,
    output reg oled_inv,
    output reg oled_allon
    );
reg sck_d;
reg [2:0] bits;
reg [6:0] shift;
reg [1:0] mode;                     // 0 horizontal, 1 vertical, 2 page addressing
reg [6:0] col, col_start, col_end;
reg [2:0] page, page_start, page_end;
reg remap, comrev;
reg [7:0] cmd;                      // command waiting for arguments
reg [2:0] args;                     // arguments still to come
reg [2:0] argn;                     // arguments taken so far
assign oled_flip_y = ~comrev;
wire [7:0] b = {shift, mosi};
wire last_col = col == col_end, last_page = page == page_end;
always @(posedge clk) begin
    oled_we <= 1'b0;
    sck_d <= sck;
    if (rst) begin
        sck_d <= 1'b0; bits <= 3'd0; shift <= 7'd0;
        mode <= 2'd2; col <= 7'd0; col_start <= 7'd0; col_end <= 7'd127;
        page <= 3'd0; page_start <= 3'd0; page_end <= 3'd7;
        remap <= 1'b0; comrev <= 1'b0; cmd <= 8'd0; args <= 3'd0; argn <= 3'd0;
        oled_on <= 1'b0; oled_inv <= 1'b0; oled_allon <= 1'b0;
        oled_frame <= 1'b0; oled_x <= 7'd0; oled_page <= 3'd0; oled_byte <= 8'd0;
    end else if (cs_n) begin
        bits <= 3'd0;
    end else if (sck && !sck_d) begin
        shift <= b[6:0];
        bits <= bits + 3'd1;
        if (bits == 3'd7) begin
            if (dc) begin
                // display RAM write, then the pointer moves on
                oled_we <= 1'b1;
                oled_frame <= mode == 2'd2 ? (col == 7'd0 && page == 3'd0) : (col == col_start && page == page_start);
                oled_x <= remap ? col : 7'd127 - col;
                oled_page <= page;
                oled_byte <= b;
                case (mode)
                2'd0: begin
                    col <= last_col ? col_start : col + 7'd1;
                    if (last_col) page <= last_page ? page_start : page + 3'd1;
                end
                2'd1: begin
                    page <= last_page ? page_start : page + 3'd1;
                    if (last_page) col <= last_col ? col_start : col + 7'd1;
                end
                default: col <= col + 7'd1;
                endcase
            end else if (args != 3'd0) begin
                // an argument of cmd
                args <= args - 3'd1;
                argn <= argn + 3'd1;
                case (cmd)
                8'h20: mode <= b[1:0] == 2'd3 ? 2'd2 : b[1:0];
                8'h21: if (argn == 3'd0) begin col_start <= b[6:0]; col <= b[6:0]; end else col_end <= b[6:0];
                8'h22: if (argn == 3'd0) begin page_start <= b[2:0]; page <= b[2:0]; end else page_end <= b[2:0];
                default: ;
                endcase
            end else begin
                cmd <= b; argn <= 3'd0;
                casez (b)
                8'b0000_????: col[3:0] <= b[3:0];                 // lower column (page mode)
                8'b0001_????: col[6:4] <= b[2:0];                 // higher column (page mode)
                8'h20, 8'h81, 8'h8D, 8'hA8, 8'hD3, 8'hD5, 8'hD9, 8'hDA, 8'hDB: args <= 3'd1;
                8'h21, 8'h22, 8'hA3: args <= 3'd2;
                8'h26, 8'h27: args <= 3'd6;
                8'h29, 8'h2A: args <= 3'd5;
                8'hA0, 8'hA1: remap <= b[0];
                8'hA4, 8'hA5: oled_allon <= b[0];
                8'hA6, 8'hA7: oled_inv <= b[0];
                8'hAE, 8'hAF: oled_on <= b[0];
                8'b1011_0???: page <= b[2:0];                     // page start (page mode)
                8'b1100_????: comrev <= b[3];
                default: ;
                endcase
            end
        end
    end
end
endmodule
