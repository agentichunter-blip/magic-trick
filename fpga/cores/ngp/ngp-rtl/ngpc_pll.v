// Console clock: 33.554432 MHz x 41 / 28 = 49.133 MHz (the original's 49.152 MHz less 0.04%, so frames stay just under 60 per second).
module ngpc_pll (input wire clkin, output wire clkout, lock);
	wire z = 1'b0;
	PLLA #(.FCLKIN("33.554"), .IDIV_SEL(1), .FBDIV_SEL(1), .MDIV_SEL(41), .MDIV_FRAC_SEL(0), .ODIV0_SEL(28), .ODIV0_FRAC_SEL(0),
	       .CLKOUT0_EN("TRUE"), .CLKOUT1_EN("FALSE"), .CLKOUT2_EN("FALSE"), .CLKOUT3_EN("FALSE"), .CLKOUT4_EN("FALSE"), .CLKOUT5_EN("FALSE"), .CLKOUT6_EN("FALSE"),
	       .CLKFB_SEL("INTERNAL"), .CLKOUT0_DT_DIR(1'b1), .CLKOUT0_DT_STEP(0), .DYN_DPA_EN("FALSE"), .RESET_I_EN("FALSE"), .RESET_O_EN("FALSE"),
	       .ICP_SEL(6'bXXXXXX), .LPF_RES(3'bXXX), .LPF_CAP(2'b00), .SSC_EN("FALSE"))
	PLLA_inst (.LOCK(lock), .CLKOUT0(clkout), .CLKOUT1(), .CLKOUT2(), .CLKOUT3(), .CLKOUT4(), .CLKOUT5(), .CLKOUT6(), .CLKFBOUT(), .MDRDO(),
	       .CLKIN(clkin), .CLKFB(z), .RESET(z), .PLLPWD(z), .RESET_I(z), .RESET_O(z), .PSSEL({3{z}}), .PSDIR(z), .PSPULSE(z), .SSCPOL(z), .SSCON(z),
	       .SSCMDSEL({7{z}}), .SSCMDSEL_FRAC({3{z}}), .MDCLK(z), .MDOPC({2{z}}), .MDAINC(z), .MDWDI({8{z}}));
endmodule
