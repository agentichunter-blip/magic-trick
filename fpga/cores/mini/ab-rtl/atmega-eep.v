/*
 * This IP is the ATMEGA EEPROM implementation.
 *
 * Copyright (C) 2020  Iulian Gheorghiu (morgoth@devboard.tech)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

`timescale 1ns / 1ps

module atmega_eep # (
    parameter BUS_ADDR_DATA_LEN = 8,
    parameter EEARH_ADDR = 'h20,
    parameter EEARL_ADDR = 'h21,
    parameter EEDR_ADDR = 'h22,
    parameter EECR_ADDR = 'h23,
    parameter EEP_SIZE = 512,
    // Programming time. Table 5-3: an EEPROM write takes 26,368 calibrated-RC
    // cycles (3.3 ms). The instantiating chip top expresses that in core clocks,
    // since only it knows its own clock. 1 keeps the previous instant write.
    parameter EEP_WRITE_CYCLES = 1,
    parameter EEP_WRITE_CNT_WIDTH = 1
)(
    input rst,
    input clk,

    input [BUS_ADDR_DATA_LEN-1:0]addr_dat,
    input wr_dat,
    input rd_dat,
    input [7:0]bus_dat_in,
    output reg [7:0]bus_dat_out,

    output int_out,
    input int_rst,

    input [16:0]ext_eep_addr,
    input [7:0]ext_eep_data_in,
    input ext_eep_data_wr,
    output [7:0]ext_eep_data_out,
    input ext_eep_data_rd,
    input ext_eep_data_en
    );

// Magic Trick: the EEPROM array is a Gowin SP block below (1 KiB, all 0xFF
// at power-up: Arduboy2 reads its boot-logo and audio-on defaults from it,
// eepromSysFlags/eepromAudioOnOff, as erased real EEPROM reads 0xFF).

reg [7:0]EEARH;
reg [7:0]EEARL;
reg [7:0]EEDR_WRITE;
reg [7:0]EEDR_READ;
reg [7:0]EECR;

reg[2:0]eempe_timeout_cnt;
reg eep_wr;
reg [7:0]dat_to_write;
reg [7:0]read_tmp;

reg int_p;
reg int_n;

reg [EEP_WRITE_CNT_WIDTH-1:0] wr_busy_cnt;

always @ *
begin
    bus_dat_out = 8'h00;
    if(rd_dat)
    begin
        case(addr_dat)
            EEARH_ADDR: bus_dat_out = EEARH;
            EEARL_ADDR: bus_dat_out = EEARL;
            // 5.3.4, "Bit 0 - EERE": the requested data is available immediately.
            // EEDR_READ follows the byte at EEAR every cycle (below), so it is right
            // however many instructions come between sbi EECR,EERE and in Rd,EEDR:
            // avr-libc's eeprom_read_byte has one (eor), eeprom_read_block one (adiw).
            // Taking it only while EERE was set gave the byte a game read before, so
            // a game's saves read back shifted and it started them afresh.
            EEDR_ADDR: bus_dat_out = EEDR_READ;
            EECR_ADDR: bus_dat_out = EECR;
        endcase
    end
end

always @ (posedge clk)
begin
    if(rst)
    begin
        EEARH <= 8'h00;
        EEARL <= 8'h00;
        EEDR_READ <= 8'h00;
        EEDR_WRITE <= 8'h00;
        EECR <= 8'h00;
        //content_modifyed <= 1'b0;
        eempe_timeout_cnt <= 3'h0;
        int_p <= 1'b0;
        int_n <= 1'b0;
        dat_to_write <= 1'b0;
        eep_wr <= 1'b0;
        wr_busy_cnt <= 'h0;
    end
    else
    begin
        eep_wr <= 1'b0;
        if(eempe_timeout_cnt)
        begin
            eempe_timeout_cnt <= eempe_timeout_cnt - 1;
        end
        if(wr_dat)
        begin
            case(addr_dat)
                EEARH_ADDR: EEARH <= bus_dat_in;
                EEARL_ADDR: EEARL <= bus_dat_in;
                EEDR_ADDR: EEDR_WRITE <= bus_dat_in;
                EECR_ADDR:
                begin
                    EECR <= bus_dat_in;
                    if(EECR[2] | bus_dat_in[1])
                    begin
                        eempe_timeout_cnt <= 3'h4;
                    end
                end
            endcase
        end
        if(|wr_busy_cnt)
        begin
            // Programming in progress. EEPE stays set so a polling loop spins,
            // and hardware clears it when the time has elapsed (5.3.4).
            wr_busy_cnt <= wr_busy_cnt - 1'b1;
            if(wr_busy_cnt == 1)
            begin
                EECR[1] <= 1'b0;
                if(int_p == int_n)
                begin
                    int_p <= ~int_p;
                end
            end
        end
        else if(&EECR[2:1])
        begin
            if(|eempe_timeout_cnt)
            begin
                case(EECR[5:4])
                    2'h0, 2'h2:
                    begin
                        dat_to_write <= EEDR_WRITE;
                        eep_wr <= 1'b1;
                    end
                    2'h1:
                    begin
                        dat_to_write <= 8'hFF;
                        eep_wr <= 1'b1;
                    end
                endcase
                wr_busy_cnt <= EEP_WRITE_CYCLES[EEP_WRITE_CNT_WIDTH-1:0];
            end
            EECR[2] <= 1'b0;
            if(~|eempe_timeout_cnt)
            begin
                // Arming window expired: no write, EEPE retires immediately.
                EECR[1] <= 1'b0;
                if(int_p == int_n)
                begin
                    int_p <= ~int_p;
                end
            end
        end
        EEDR_READ <= read_tmp;
        if(EECR[0])
        begin
            EECR[0] <= 1'b0;
        end
        if(int_rst)
        begin
            int_n <= int_p;
        end
        //if(eep_wr)
        //begin
            //content_modifyed <= content_modifyed | 1'b1;
        //end
    end
end

// Magic Trick: a Gowin SP primitive in write-through mode (the written byte
// is also read back). Inferred, synthesis picks read-before-write, which the
// GW5A's block RAM refuses.
wire [9:0] eep_a = ext_eep_data_en ? ext_eep_addr[9:0] : {EEARH[1:0], EEARL};
wire [7:0] eep_wr_dat = ext_eep_data_en ? ext_eep_data_in : dat_to_write;
wire [31:0] eep_do;
SP #(.READ_MODE(1'b0), .WRITE_MODE(2'b01), .BIT_WIDTH(8), .BLK_SEL(3'b000), .RESET_MODE("SYNC"),
     .INIT_RAM_00({256{1'b1}}), .INIT_RAM_01({256{1'b1}}), .INIT_RAM_02({256{1'b1}}), .INIT_RAM_03({256{1'b1}}),
     .INIT_RAM_04({256{1'b1}}), .INIT_RAM_05({256{1'b1}}), .INIT_RAM_06({256{1'b1}}), .INIT_RAM_07({256{1'b1}}),
     .INIT_RAM_08({256{1'b1}}), .INIT_RAM_09({256{1'b1}}), .INIT_RAM_0A({256{1'b1}}), .INIT_RAM_0B({256{1'b1}}),
     .INIT_RAM_0C({256{1'b1}}), .INIT_RAM_0D({256{1'b1}}), .INIT_RAM_0E({256{1'b1}}), .INIT_RAM_0F({256{1'b1}}),
     .INIT_RAM_10({256{1'b1}}), .INIT_RAM_11({256{1'b1}}), .INIT_RAM_12({256{1'b1}}), .INIT_RAM_13({256{1'b1}}),
     .INIT_RAM_14({256{1'b1}}), .INIT_RAM_15({256{1'b1}}), .INIT_RAM_16({256{1'b1}}), .INIT_RAM_17({256{1'b1}}),
     .INIT_RAM_18({256{1'b1}}), .INIT_RAM_19({256{1'b1}}), .INIT_RAM_1A({256{1'b1}}), .INIT_RAM_1B({256{1'b1}}),
     .INIT_RAM_1C({256{1'b1}}), .INIT_RAM_1D({256{1'b1}}), .INIT_RAM_1E({256{1'b1}}), .INIT_RAM_1F({256{1'b1}}))
eep(.DO(eep_do), .DI({24'd0, eep_wr_dat}), .AD({1'b0, eep_a, 3'b000}), .WRE(eep_wr), .CLK(clk), .CE(1'b1),
    .OCE(1'b1), .RESET(1'b0), .BLKSEL(3'b000));
always @* read_tmp = eep_do[7:0];

assign ext_eep_data_out = (ext_eep_data_rd & ext_eep_data_en) ? read_tmp : 8'h00;
assign int_out = EECR[3] ? (int_p ^ int_n) : 1'b0;

endmodule
