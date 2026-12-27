-- Atari 2600 system for the Chromatic mini core: A2601top with the
-- Chromatic's controls (one joystick, console switches), no paddles. One
-- clock (the 3.579545 MHz colour clock, as a clock enable after scan
-- insertion). Video is the TIA colour index; the board looks the colours up
-- (VGAColorTable.vhd's NTSC/PAL tables, in mini_colors.vh).
library ieee;
use ieee.std_logic_1164.all;

entity a26_sys is
	port (
		clk       : in std_logic;
		reset     : in std_logic;
		joy_n     : in std_logic_vector(4 downto 0); -- fire, up, down, left, right (0 = pressed)
		p_start   : in std_logic;                    -- 0 = pressed (Game Reset)
		p_select  : in std_logic;                    -- 0 = pressed (Game Select)
		p_color   : in std_logic;                    -- 1 = colour
		p_dif     : in std_logic_vector(1 downto 0); -- difficulty (0 = B)
		pal       : in std_logic;
		sc        : in std_logic;
		force_bs  : in std_logic_vector(3 downto 0);
		rom_size  : in std_logic_vector(16 downto 0);
		rom_a     : out std_logic_vector(15 downto 0);
		rom_do    : in std_logic_vector(7 downto 0);
		aud0      : out std_logic_vector(3 downto 0);
		aud1      : out std_logic_vector(3 downto 0);
		vsync     : out std_logic;
		hsync     : out std_logic;
		hblank    : out std_logic;
		vblank    : out std_logic;
		colu      : out std_logic_vector(6 downto 0)  -- hue 6:3, luminance 2:0 (VGAColorTable.vhd)
	);
end a26_sys;

architecture rtl of a26_sys is
begin
	core: entity work.A2601top port map (
		reset => reset, clk => clk, vid_clk => clk,
		aud0 => aud0, aud1 => aud1,
		O_VSYNC => vsync, O_HSYNC => hsync, O_HBLANK => hblank, O_VBLANK => vblank,
		O_COLU => colu, O_VIDEO_R => open, O_VIDEO_G => open, O_VIDEO_B => open,
		p1_l => joy_n(1), p1_r => joy_n(0), p1_u => joy_n(3), p1_d => joy_n(2), p1_f => joy_n(4), p1_f2 => '1',
		p2_l => '1', p2_r => '1', p2_u => '1', p2_d => '1', p2_f => '1', p2_f2 => '1',
		p_1 => '1', paddle_1 => (others => '0'), p_2 => '1', paddle_2 => (others => '0'),
		p_3 => '1', paddle_3 => (others => '0'), p_4 => '1', paddle_4 => (others => '0'),
		p_type => "00",
		p_start => p_start, p_select => p_select, p_color => p_color,
		sc => sc, force_bs => force_bs, rom_a => rom_a, rom_do => rom_do, rom_size => rom_size,
		pause => '0', pal => pal, p_dif => p_dif, decomb => '1');   -- hide the HMOVE comb (what every release so far showed: the synthesis bug tied it to Game Reset, off only while held)
end rtl;
