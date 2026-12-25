// CHIP-8 / SUPER-CHIP machine for the Chromatic mini core.
//
// Original, single clock (the board's 67.108864 MHz clock; as a clock enable
// after scan insertion). Behaviour follows Octo, the reference most current
// CHIP-8 and SUPER-CHIP programs (for example the CHIP-8 Archive) are written
// for: `ipf` instructions run at the start of each 60 Hz frame, and the
// per-program quirk settings come in as inputs.
//
// Memory: one 8 KiB RAM. 0x0000-0x0FFF is the machine's memory (fonts at
// 0x000 and 0x050, programs at 0x200, loaded through the load port while in
// reset); 0x1000-0x100F are V0-VF, 0x1010-0x102F the return stack, 0x1030-
// 0x103F the SUPER-CHIP flag registers (the loader also clears 0x1000-0x102F). The display is 128x64 (low resolution
// pixels are 2x2), 512 words of 16 bits in a dual-port RAM whose second port
// is read by the board's video bridge (word = {row[5:0], column[6:4]}, bit 15
// the leftmost pixel).
module c8_sys #(parameter [20:0] FRAME_TICKS = 21'd1118481) (   // 2^26 / 60
    input clk, input reset,
    input [15:0] keys,               // 1 = pressed, bit n = key n
    input [15:0] ipf,                // instructions per frame (0 = 1)
    input q_shift,                   // 8XY6/8XYE shift VX in place (ignore VY)
    input q_loadstore,               // FX55/FX65 leave I unchanged
    input q_jump,                    // BXNN jumps to XNN + VX
    input q_logic,                   // 8XY1/2/3 clear VF
    input q_clip,                    // sprites clip at the screen edges (else wrap)
    input q_vblank,                  // DXYN waits for the next frame
    input load_we, input [12:0] load_addr, input [7:0] load_data,
    input [8:0] vid_addr, output [15:0] vid_data,
    output hires, output beep, output halted, output frame_tick);

    localparam [12:0] VBASE = 13'h1000, SBASE = 13'h1010, RBASE = 13'h1030;

    // ---- memories (write-through: the GW5A block RAM has no read-before-write
    // mode; the machine never uses the read data of a write cycle)
    reg [12:0] m_addr; reg m_we; reg [7:0] m_wd; wire [7:0] m_rd;
    c8_spram #(13, 8) mem(.clock(clk), .address(m_addr), .data(m_wd), .wren(m_we), .q(m_rd));
    reg [8:0] f_addr; reg f_we; reg [15:0] f_wd; wire [15:0] f_rd; wire [15:0] v_rd;
    c8_dpram #(9, 16) fb(.clock(clk), .address_a(f_addr), .data_a(f_wd), .wren_a(f_we), .q_a(f_rd),
                         .address_b(vid_addr), .q_b(v_rd));
    assign vid_data = v_rd;

    // ---- machine registers
    reg [11:0] pc; reg [15:0] ir; reg [11:0] ri; reg [3:0] sp;
    reg [7:0] vx, vy, dt, st; reg hi_res, halt;
    reg [20:0] frame_cnt; reg [15:0] budget; reg frame_wait;
    reg [15:0] lfsr;
    assign hires = hi_res; assign beep = st != 0; assign halted = halt;
    assign frame_tick = frame_cnt == 0;

    // random numbers: one step per instruction (and per frame while a key is down)
    wire [15:0] lfsr_next = {lfsr[14:0], lfsr[15] ^ lfsr[13] ^ lfsr[12] ^ lfsr[10]};
    wire [3:0] x = ir[11:8], y = ir[7:4], n = ir[3:0];
    wire [7:0] nn = ir[7:0];
    wire [11:0] nnn = ir[11:0];

    // ---- state machine
    localparam [5:0]
        S_IDLE = 0, S_F0 = 1, S_F1 = 2, S_F2 = 3, S_F3 = 4, S_F4 = 5, S_EXEC = 6, S_WRV = 7, S_WRF = 8,
        S_NEXT = 9, S_RET1 = 10, S_RET2 = 11, S_RET3 = 12, S_CALL1 = 13, S_JV0 = 14, S_JV1 = 15,
        S_CLS = 16, S_D0 = 17, S_D1 = 18, S_D2 = 19, S_D3 = 20, S_DW0 = 21, S_DW1 = 22, S_DW2 = 23, S_DEND = 24,
        S_BCD = 25, S_LS0 = 26, S_LS1 = 27, S_LS2 = 28, S_WK0 = 29, S_WK1 = 30,
        S_SV0 = 31, S_SV1 = 32, S_SV2 = 33, S_SH0 = 34, S_SH1 = 35, S_SH2 = 36, S_CALL2 = 37,
        S_DWW = 38, S_SVW = 39, S_SHW = 40, S_BCD0 = 41;
    reg [5:0] s;
    reg [7:0] res, flag; reg wr_flag;        // result for VX, then VF (after VX, as on the real thing)
    reg [4:0] cnt; reg [1:0] sub;
    reg [31:0] rowbits; reg [6:0] hy; reg [6:0] hx; reg [1:0] wk; reg rep; reg cf;
    reg [3:0] key_id;
    reg [5:0] srow; reg [2:0] scol; reg [15:0] carry; reg [1:0] sdir; reg [5:0] sn;

    // sprite position and size
    wire big = n == 4'd0;
    wire [4:0] rows = big ? 5'd16 : {1'b0, n};
    wire [47:0] window = {rowbits, 16'd0} >> hx[3:0];
    wire [15:0] wmask = wk == 2'd0 ? window[47:32] : wk == 2'd1 ? window[31:16] : window[15:0];
    wire [3:0] wcol = {1'b0, hx[6:4]} + {2'b0, wk};
    // keys
    wire key_hit = keys[vx[3:0]];
    reg [3:0] first_key;
    integer k;
    always @* begin first_key = 4'd0; for (k = 15; k >= 0; k = k - 1) if (keys[k]) first_key = k[3:0]; end
    // BCD of vx
    // FX33 digits, in two register stages: the divides are too deep for one 67 MHz clock.
    // VX is steady from FX33's decode on, so the hundreds are ready in S_BCD0 and the
    // tens and ones one clock later, in S_BCD.
    wire [7:0] hund = vx >= 8'd200 ? 8'd2 : vx >= 8'd100 ? 8'd1 : 8'd0;
    reg [7:0] bcd_h, bcd_r, bcd_t, bcd_o;
    wire [7:0] tens = bcd_r / 8'd10;
    always @(posedge clk) begin
        bcd_h <= hund; bcd_r <= vx - (hund == 8'd2 ? 8'd200 : hund == 8'd1 ? 8'd100 : 8'd0);
        bcd_t <= tens; bcd_o <= bcd_r - tens * 8'd10;
    end
    // shifts for the scroll instructions (hires 4 / lores 8 pixels)
    wire [4:0] hshift = hi_res ? 5'd4 : 5'd8;

    always @(posedge clk) begin
        m_we <= 1'b0; f_we <= 1'b0;
        // frame timer
        if (frame_cnt == FRAME_TICKS - 1) frame_cnt <= 0; else frame_cnt <= frame_cnt + 1'd1;
        if (frame_cnt == 0) begin
            if (dt != 0) dt <= dt - 1'd1;
            if (st != 0) st <= st - 1'd1;
            budget <= ipf == 0 ? 16'd1 : ipf;
            frame_wait <= 1'b0;
            if (keys != 0) lfsr <= lfsr_next;   // the player's timing stirs the random numbers
        end

        case (s)
        S_IDLE: if (!halt && !frame_wait && budget != 0 && frame_cnt != 0) begin m_addr <= {1'b0, pc}; s <= S_F1; end
        S_F1: begin m_addr <= {1'b0, pc + 12'd1}; s <= S_F2; end
        S_F2: begin ir[15:8] <= m_rd; m_addr <= VBASE + m_rd[3:0]; s <= S_F3; end
        S_F3: begin ir[7:0] <= m_rd; m_addr <= VBASE + m_rd[7:4]; pc <= pc + 12'd2; s <= S_F4; end
        S_F4: begin vx <= m_rd; s <= S_F0; end
        S_F0: begin vy <= m_rd; s <= S_EXEC; end      // (vx arrived in S_F4, vy now)
        S_EXEC: begin
            wr_flag <= 1'b0;
            s <= S_NEXT;
            case (ir[15:12])
            4'h0: begin
                if (ir == 16'h00E0) begin cnt <= 0; f_addr <= 0; srow <= 0; scol <= 0; s <= S_CLS; end
                else if (ir == 16'h00EE) begin sp <= sp - 1'd1; m_addr <= SBASE + {sp - 4'd1, 1'b0}; s <= S_RET1; end
                else if (ir[15:4] == 12'h00C || ir[15:4] == 12'h00D) begin   // scroll down / up N rows
                    sdir <= ir[4] ? 2'd1 : 2'd0;
                    sn <= hi_res ? {2'b0, n} : {1'b0, n, 1'b0};
                    srow <= ir[4] ? 6'd0 : 6'd63; scol <= 0; s <= S_SV0;
                end
                else if (ir == 16'h00FB || ir == 16'h00FC) begin              // scroll right / left
                    sdir <= ir[0] ? 2'd2 : 2'd3; srow <= 0; scol <= ir[0] ? 3'd0 : 3'd7; carry <= 0; s <= S_SH0;
                end
                else if (ir == 16'h00FD) halt <= 1'b1;
                else if (ir == 16'h00FE || ir == 16'h00FF) begin
                    hi_res <= ir[0]; cnt <= 0; f_addr <= 0; srow <= 0; scol <= 0; s <= S_CLS;
                end
            end
            4'h1: pc <= nnn;
            4'h2: begin m_addr <= SBASE + {sp, 1'b0}; m_wd <= {4'd0, pc[11:8]}; m_we <= 1'b1; s <= S_CALL1; end
            4'h3: if (vx == nn) pc <= pc + 12'd2;
            4'h4: if (vx != nn) pc <= pc + 12'd2;
            4'h5: if (n == 0 && vx == vy) pc <= pc + 12'd2;
            4'h9: if (n == 0 && vx != vy) pc <= pc + 12'd2;
            4'h6: begin res <= nn; s <= S_WRV; end
            4'h7: begin res <= vx + nn; s <= S_WRV; end
            4'h8: begin
                s <= S_WRV;
                case (n)
                4'h0: res <= vy;
                4'h1: begin res <= vx | vy; if (q_logic) begin flag <= 0; wr_flag <= 1; end end
                4'h2: begin res <= vx & vy; if (q_logic) begin flag <= 0; wr_flag <= 1; end end
                4'h3: begin res <= vx ^ vy; if (q_logic) begin flag <= 0; wr_flag <= 1; end end
                4'h4: begin {flag[0], res} <= {1'b0, vx} + {1'b0, vy}; flag[7:1] <= 0; wr_flag <= 1; end
                4'h5: begin res <= vx - vy; flag <= {7'd0, vx >= vy}; wr_flag <= 1; end
                4'h7: begin res <= vy - vx; flag <= {7'd0, vy >= vx}; wr_flag <= 1; end
                4'h6: begin res <= (q_shift ? vx : vy) >> 1; flag <= {7'd0, q_shift ? vx[0] : vy[0]}; wr_flag <= 1; end
                4'hE: begin res <= (q_shift ? vx : vy) << 1; flag <= {7'd0, q_shift ? vx[7] : vy[7]}; wr_flag <= 1; end
                default: s <= S_NEXT;
                endcase
            end
            4'hA: ri <= nnn;
            4'hB: if (q_jump) pc <= nnn + {4'd0, vx}; else begin m_addr <= VBASE; s <= S_JV0; end
            4'hC: begin res <= lfsr[7:0] & nn; s <= S_WRV; end
            4'hD: begin
                cnt <= 0; cf <= 0; sub <= 0;
                hx <= hi_res ? vx[6:0] : {vx[5:0], 1'b0};
                hy <= hi_res ? {1'b0, vy[5:0]} : {1'b0, vy[4:0], 1'b0};
                s <= S_D0;
            end
            4'hE: if (nn == 8'h9E) begin if (key_hit) pc <= pc + 12'd2; end
                  else if (nn == 8'hA1) begin if (!key_hit) pc <= pc + 12'd2; end
            4'hF: case (nn)
                8'h07: begin res <= dt; s <= S_WRV; end
                8'h0A: s <= S_WK0;
                8'h15: dt <= vx;
                8'h18: st <= vx;
                8'h1E: ri <= ri + {4'd0, vx};
                8'h29: ri <= {6'd0, vx[3:0], 2'b0} + {8'd0, vx[3:0]};                // 5 bytes per digit at 0x000
                8'h30: ri <= 12'h050 + {5'd0, vx[3:0], 3'b0} + {7'd0, vx[3:0], 1'b0};  // 10 bytes per digit at 0x050
                8'h33: s <= S_BCD0;
                8'h55: begin cnt <= 0; sub <= 0; s <= S_LS0; end
                8'h65: begin cnt <= 0; sub <= 1; s <= S_LS0; end
                8'h75: begin cnt <= 0; sub <= 2; s <= S_LS0; end
                8'h85: begin cnt <= 0; sub <= 3; s <= S_LS0; end
                default: ;
                endcase
            default: ;
            endcase
        end
        S_WRV: begin m_addr <= VBASE + x; m_wd <= res; m_we <= 1'b1; s <= wr_flag ? S_WRF : S_NEXT; end
        S_WRF: begin m_addr <= VBASE + 13'd15; m_wd <= flag; m_we <= 1'b1; s <= S_NEXT; end
        S_NEXT: begin lfsr <= lfsr_next; budget <= (frame_cnt == 0 ? (ipf == 0 ? 16'd1 : ipf) : budget) - 1'd1; s <= S_IDLE; end
        // return: stack holds {pc[11:8]} then pc[7:0]
        S_RET1: begin m_addr <= SBASE + {sp, 1'b1}; s <= S_RET2; end
        S_RET2: begin pc[11:8] <= m_rd[3:0]; s <= S_RET3; end
        S_RET3: begin pc[7:0] <= m_rd; s <= S_NEXT; end
        S_CALL1: begin m_addr <= SBASE + {sp, 1'b1}; m_wd <= pc[7:0]; m_we <= 1'b1; s <= S_CALL2; end
        S_CALL2: begin sp <= sp + 1'd1; pc <= nnn; s <= S_NEXT; end
        S_JV0: s <= S_JV1;
        S_JV1: begin pc <= nnn + {4'd0, m_rd}; s <= S_NEXT; end
        S_CLS: begin f_addr <= {srow, scol}; f_wd <= 0; f_we <= 1'b1; {srow, scol} <= {srow, scol} + 1'd1;
                     if ({srow, scol} == 9'd511) s <= S_NEXT; end
        // ---- draw: cnt = sprite row, sub = byte within a 16-pixel row
        S_D0: begin m_addr <= {1'b0, ri + (big ? {6'd0, cnt, 1'b0} : {7'd0, cnt})}; s <= S_D1; end
        S_D1: begin m_addr <= {1'b0, ri + (big ? {6'd0, cnt, 1'b1} : {7'd0, cnt})}; s <= S_D2; end
        S_D2: begin rowbits[31:24] <= m_rd; s <= S_D3; end
        S_D3: begin
            // m_rd = second byte (16-wide sprites); low resolution doubles every pixel
            if (hi_res) rowbits <= {rowbits[31:24], big ? m_rd : 8'd0, 16'd0};
            else rowbits <= dbl({rowbits[31:24], big ? m_rd : 8'd0});
            wk <= 0; rep <= 0; s <= S_DW0;
        end
        S_DW0: begin
            // word wk of this row (row hy, or hy+1 for the second copy of a low resolution row)
            if (wmask == 0 || (q_clip && wcol[3]) || (q_clip && hy + {6'd0, rep} > 7'd63)) s <= S_DW2;
            else begin f_addr <= {hy[5:0] + {5'd0, rep}, wcol[2:0]}; s <= S_DWW; end
        end
        S_DW2: begin
            if (wk != 2'd2) begin wk <= wk + 1'd1; s <= S_DW0; end
            else if (!hi_res && !rep) begin rep <= 1; wk <= 0; s <= S_DW0; end
            else begin
                cnt <= cnt + 1'd1;
                hy <= hy + (hi_res ? 7'd1 : 7'd2);
                if (cnt + 1'd1 == rows) s <= S_DEND;
                else s <= S_D0;
            end
        end
        S_DEND: begin res <= {7'd0, cf}; flag <= {7'd0, cf}; m_addr <= VBASE + 13'd15; m_wd <= {7'd0, cf};
                      m_we <= 1'b1; if (q_vblank) frame_wait <= 1'b1; s <= S_NEXT; end
        S_BCD0: begin m_addr <= {1'b0, ri}; m_wd <= bcd_h; m_we <= 1'b1; cnt <= 1; s <= S_BCD; end
        S_BCD: begin
            m_addr <= {1'b0, ri + {10'd0, cnt[1:0]}}; m_wd <= cnt == 1 ? bcd_t : bcd_o; m_we <= 1'b1;
            if (cnt == 2) s <= S_NEXT; cnt <= cnt + 1'd1;
        end
        // ---- FX55 (sub 0), FX65 (1), FX75 (2), FX85 (3): cnt = register
        S_LS0: begin
            m_addr <= sub == 0 || sub == 2 ? VBASE + cnt[3:0] : sub == 1 ? {1'b0, ri + {8'd0, cnt[3:0]}} : RBASE + cnt[3:0];
            s <= S_LS1;
        end
        S_LS1: s <= S_LS2;
        S_LS2: begin
            m_addr <= sub == 0 ? {1'b0, ri + {8'd0, cnt[3:0]}} : sub == 2 ? RBASE + cnt[3:0] : VBASE + cnt[3:0];
            m_wd <= m_rd; m_we <= 1'b1;
            if (cnt[3:0] == x) begin
                if (sub < 2 && !q_loadstore) ri <= ri + {8'd0, x} + 12'd1;
                s <= S_NEXT;
            end else begin cnt <= cnt + 1'd1; s <= S_LS0; end
        end
        // ---- FX0A: wait for a key to be pressed and released
        S_WK0: if (keys != 0) begin key_id <= first_key; s <= S_WK1; end
        S_WK1: if (!keys[key_id]) begin res <= {4'd0, key_id}; s <= S_WRV; end
        // ---- vertical scroll: sdir 0 = down (rows from 63 to 0), 1 = up (0 to 63)
        S_SV0: begin
            if (sdir == 0 ? srow >= sn : {1'b0, srow} + sn <= 7'd63) begin
                f_addr <= {sdir == 0 ? srow - sn : srow + sn, scol}; s <= S_SVW;
            end else begin f_addr <= {srow, scol}; f_wd <= 0; f_we <= 1'b1; s <= S_SV2; end
        end
        S_SV2: begin
            scol <= scol + 1'd1;
            if (scol == 3'd7) begin
                if (srow == (sdir == 0 ? 6'd0 : 6'd63)) s <= S_NEXT;
                else begin srow <= sdir == 0 ? srow - 1'd1 : srow + 1'd1; s <= S_SV0; end
            end else s <= S_SV0;
        end
        // ---- horizontal scroll: sdir 2 = right (columns 0..7), 3 = left (7..0)
        S_SH0: begin f_addr <= {srow, scol}; s <= S_SHW; end
        S_DWW: s <= S_DW1;
        S_SVW: s <= S_SV1;
        S_SHW: s <= S_SH1;
        S_SH2: begin
            if (sdir == 2 ? scol == 3'd7 : scol == 3'd0) begin
                carry <= 0;
                if (srow == 6'd63) s <= S_NEXT; else begin srow <= srow + 1'd1; scol <= sdir == 2 ? 3'd0 : 3'd7; s <= S_SH0; end
            end else begin scol <= sdir == 2 ? scol + 1'd1 : scol - 1'd1; s <= S_SH0; end
        end
        S_DW1, S_SV1, S_SH1: ;   // framebuffer read-modify-write: below
        default: s <= S_IDLE;
        endcase

        // ---- read-modify-write steps that need the framebuffer read data (one cycle after f_addr)
        if (s == S_DW1) begin
            f_wd <= f_rd ^ wmask; f_we <= 1'b1;            // f_addr unchanged: write back
            if ((f_rd & wmask) != 0) cf <= 1'b1;
            s <= S_DW2;
        end
        if (s == S_SV1) begin f_addr <= {srow, scol}; f_wd <= f_rd; f_we <= 1'b1; s <= S_SV2; end
        if (s == S_SH1) begin
            f_we <= 1'b1;   // f_addr unchanged
            // carry = the previous word of the row (left neighbour when scrolling right, right neighbour when left)
            if (sdir == 2) f_wd <= (f_rd >> hshift) | (carry << (5'd16 - hshift));
            else f_wd <= (f_rd << hshift) | (carry >> (5'd16 - hshift));
            carry <= f_rd;
            s <= S_SH2;
        end

        if (load_we) begin m_addr <= load_addr; m_wd <= load_data; m_we <= 1'b1; end
        if (reset) begin
            s <= S_IDLE; pc <= 12'h200; ri <= 0; sp <= 0; dt <= 0; st <= 0; hi_res <= 0; halt <= 0;
            budget <= 0; frame_wait <= 0; frame_cnt <= 21'd1; lfsr <= 16'hACE1; cf <= 0;
        end
    end

    // low resolution: every sprite pixel becomes two
    function [31:0] dbl(input [15:0] b);
        integer j;
        begin for (j = 0; j < 16; j = j + 1) begin dbl[2 * j] = b[j]; dbl[2 * j + 1] = b[j]; end end
    endfunction
endmodule

module c8_spram #(parameter addr_width = 8, parameter data_width = 8) (
    input clock, input [addr_width-1:0] address, input [data_width-1:0] data, input wren,
    output reg [data_width-1:0] q);
    reg [data_width-1:0] mem [0:(1 << addr_width) - 1];
    always @(posedge clock)
        if (wren) begin mem[address] <= data; q <= data; end
        else q <= mem[address];
endmodule

module c8_dpram #(parameter addr_width = 8, parameter data_width = 8) (
    input clock,
    input [addr_width-1:0] address_a, input [data_width-1:0] data_a, input wren_a, output reg [data_width-1:0] q_a,
    input [addr_width-1:0] address_b, output reg [data_width-1:0] q_b);
    reg [data_width-1:0] mem [0:(1 << addr_width) - 1];
    always @(posedge clock)
        if (wren_a) begin mem[address_a] <= data_a; q_a <= data_a; end
        else q_a <= mem[address_a];
    always @(posedge clock) q_b <= mem[address_b];
endmodule
