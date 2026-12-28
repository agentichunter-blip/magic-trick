-- Atari 5200 for the Magic Trick Atari core: Mark Watson's atari5200core
-- (Atari800_MiSTer rtl/common/a8core, see vendor/Atari800_MiSTer/COPYRIGHT_NOTICE)
-- behind one clock and a byte-wide read port, so tools/scanify.py can give it
-- save states.
--
-- clk runs at the 5200's 28.636 MHz rate (cycle_length 16 x 1.79 MHz; the board
-- gives it a clock enable). The console's 16 KB of RAM is inside (internal_ram);
-- the cartridge and the BIOS are outside, read through mem_*:
--   mem_req pulses for one clock with mem_addr; the board answers mem_ack for
--   one clock with mem_data, on any later clock (it holds this clock until it
--   has the byte, so the console never sees a slow read).
--   mem_addr(24 downto 20) = "00111" is the BIOS window (2 KB, mem_addr(10:0));
--   anything else in that megabyte reads $FF. Below it, mem_addr(19 downto 0)
--   is the cartridge as the 5200 sees it: $4000-$BFFF, with the bank bits of
--   the bank-switched types in (19 downto 16) and (15 downto 12).
-- The 5200 never writes the cartridge, so there is no write port.
--
-- joy is player 1 in MiSTer's order, 1 = pressed: 0 right, 1 left, 2 down,
-- 3 up, 4 top fire, 5 bottom fire, 6 *, 7 #, 8 start, 9 pause, 10 reset,
-- 11 0, 12-20 1-9.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity a52_sys is
	port (
		clk         : in  std_logic;
		reset_n     : in  std_logic;
		cart_select : in  std_logic_vector(7 downto 0);

		mem_req     : out std_logic;
		mem_addr    : out std_logic_vector(24 downto 0);
		mem_ack     : in  std_logic;
		mem_data    : in  std_logic_vector(7 downto 0);

		joy         : in  std_logic_vector(20 downto 0);

		colour      : out std_logic_vector(7 downto 0);   -- GTIA colour code
		pix         : out std_logic;                      -- one per hi-res colour clock
		hsync       : out std_logic;
		vsync       : out std_logic;
		hblank      : out std_logic;
		vblank      : out std_logic;
		audio_l     : out std_logic_vector(15 downto 0);
		audio_r     : out std_logic_vector(15 downto 0)
	);
end a52_sys;

architecture rtl of a52_sys is
	signal keyboard_scan     : std_logic_vector(5 downto 0);
	signal keyboard_response : std_logic_vector(1 downto 0);
	signal controller_select : std_logic_vector(1 downto 0);
	signal joy1              : std_logic_vector(20 downto 0);
	signal sdram_do          : std_logic_vector(31 downto 0);
	signal joy1_n            : std_logic_vector(4 downto 0);
	signal zero21            : std_logic_vector(20 downto 0);
	signal zero5             : std_logic_vector(4 downto 0);
begin
	joy1     <= joy;
	zero21   <= (others => '0');
	zero5    <= (others => '0');
	joy1_n   <= not (joy(4) & joy(0) & joy(1) & joy(2) & joy(3));   -- FRLDU
	sdram_do <= x"FFFFFF" & mem_data;

	keypad : entity work.ps2_to_atari5200
	generic map (ps2_enable => 0, direct_enable => 1)
	port map (
		CLK               => clk,
		RESET_N           => reset_n,
		PS2_CLK           => '1',
		PS2_DAT           => '1',
		JOY1              => joy1,
		JOY2              => zero21,
		JOY3              => zero21,
		JOY4              => zero21,
		INPUT             => (others => '0'),
		INPUT2            => zero5,
		KEYBOARD_SCAN     => keyboard_scan,
		KEYBOARD_RESPONSE => keyboard_response,
		CONTROLLER_SELECT => controller_select,
		FKEYS             => open,
		FREEZER_ACTIVATE  => open,
		PS2_KEYS          => open,
		PS2_KEYS_NEXT_OUT => open
	);

	core : entity work.atari5200core_simplesdram
	generic map (
		cycle_length => 16,
		video_bits   => 8,
		palette      => 0,
		internal_rom => 0,
		internal_ram => 16384
	)
	port map (
		CLK                      => clk,
		RESET_N                  => reset_n,
		VIDEO_VS                 => vsync,
		VIDEO_HS                 => hsync,
		VIDEO_CS                 => open,
		VIDEO_B                  => colour,
		VIDEO_G                  => open,
		VIDEO_R                  => open,
		VIDEO_BLANK              => open,
		VIDEO_PIXCE              => pix,
		VIDEO_BURST              => open,
		VIDEO_START_OF_FIELD     => open,
		VIDEO_ODD_LINE           => open,
		HBLANK                   => hblank,
		VBLANK                   => vblank,
		CLIP_SIDES               => '0',
		AUDIO_L                  => audio_l,
		AUDIO_R                  => audio_r,
		SDRAM_REQUEST            => mem_req,
		SDRAM_REQUEST_COMPLETE   => mem_ack,
		SDRAM_READ_ENABLE        => open,
		SDRAM_WRITE_ENABLE       => open,
		SDRAM_ADDR               => mem_addr,
		SDRAM_DO                 => sdram_do,
		SDRAM_DI                 => open,
		SDRAM_32BIT_WRITE_ENABLE => open,
		SDRAM_16BIT_WRITE_ENABLE => open,
		SDRAM_8BIT_WRITE_ENABLE  => open,
		SDRAM_REFRESH            => open,
		DMA_FETCH                => '0',
		DMA_READ_ENABLE          => '0',
		DMA_32BIT_WRITE_ENABLE   => '0',
		DMA_16BIT_WRITE_ENABLE   => '0',
		DMA_8BIT_WRITE_ENABLE    => '0',
		DMA_ADDR                 => (others => '0'),
		DMA_WRITE_DATA           => (others => '0'),
		MEMORY_READY_DMA         => open,
		DMA_MEMORY_DATA          => open,
		HALT                     => '0',
		THROTTLE_COUNT_6502      => "001111",
		EMULATED_CARTRIDGE_SELECT => cart_select,
		JOY1_X                   => (others => '0'),
		JOY1_Y                   => (others => '0'),
		JOY2_X                   => (others => '0'),
		JOY2_Y                   => (others => '0'),
		JOY3_X                   => (others => '0'),
		JOY3_Y                   => (others => '0'),
		JOY4_X                   => (others => '0'),
		JOY4_Y                   => (others => '0'),
		JOY1_N                   => joy1_n,
		JOY2_N                   => "11111",
		JOY3_N                   => "11111",
		JOY4_N                   => "11111",
		KEYBOARD_RESPONSE        => keyboard_response,
		KEYBOARD_SCAN            => keyboard_scan,
		CONTROLLER_SELECT        => controller_select
	);
end rtl;
