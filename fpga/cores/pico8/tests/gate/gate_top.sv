module p8_board (input clk, input mrst, input reset, input pause, input stretch, input [8:0] buttons, input hclk, input hreset,
 output x_request, output x_read, output [22:0] x_address, output [15:0] x_wdata, output [10:0] x_length,
 input x_write_next, input x_done, input x_valid, input [15:0] x_rdata, output idle, output [15:0] audio, output running, output bad,
 input [1:0] snap_blk, input snap_t, input [15:0] snap_seq, output snap_ready, output [15:0] snap_ready_seq, output save_dirty, input qclk, input [10:0] qaddr, output [7:0] qdata,
 output lcd_pixel, output [14:0] lcd_data, output [1:0] lcd_mode, output lcd_on, output lcd_vsync);
GSR GSR(.GSRI(1'b1));
assign x_address[2:0]=0, x_length[2:0]=0, x_length[9:8]=0, idle=0, running=0, lcd_mode[0]=0;
p8_board_gate g(.xClk(clk),.memrst(mrst),.BIST_finished(1'b1),
 // the memory controller's answers for this port, as this build named them: LUTs of its state, lastIndex == 0, and done /
 // dout_valid / writeNext
 .lastIndex(3'd0),.state_1_12(x_done),.n559_11(x_valid),.n5_4(x_write_next),
 .hClk(hclk),.buttons_x(buttons[6:0]),.stop_x(reset),.quiet_x(pause),.stretch_x(stretch),.virtual_xreaddata(x_rdata),.reset_h_sync(hreset),
 .QSPI_CLK_d(qclk),.virtual_snapshot_request_toggle_g(snap_t),.virtual_snapshot_block_g(snap_blk),.virtual_snapshot_sequence_g(snap_seq),.qspi_cart_read_address(qaddr),
 .virtual_snapshot_ready_x(snap_ready),.virtual_snapshot_ready_sequence_x(snap_ready_seq),.virtual_state_status_x(save_dirty),.ob(qdata),
 .preset_q(),.virtual_xrequest(x_request),.bad_image(bad),.virtual_xread(x_read),.rq(),.xb(),.n1628_41(),.h_1_15(),.n1630_84(),
 .core_gb_lcd_clkena(lcd_pixel),.core_gb_lcd_on(lcd_on),.core_gb_lcd_vsync(lcd_vsync),.audio_x(audio),.virtual_xaddress(x_address[22:3]),
 .virtual_xlength_3(x_length[3]),.virtual_xlength_4(x_length[4]),.virtual_xlength_5(x_length[5]),.virtual_xlength_6(x_length[6]),
 .virtual_xlength_7(x_length[7]),.virtual_xlength_10(x_length[10]),.w(x_wdata),.core_gb_lcd_mode(lcd_mode[1]),.core_gb_lcd_data(lcd_data));
endmodule
