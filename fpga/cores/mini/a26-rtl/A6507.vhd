-- A6500 - 6502 CPU and variants
-- Copyright 2006, 2010 Retromaster
--
--  This file is part of A2601.
--
--  A2601 is free software: you can redistribute it and/or modify
--  it under the terms of the GNU General Public License as published by
--  the Free Software Foundation, either version 3 of the License,
--  or any later version.
--
--  A2601 is distributed in the hope that it will be useful,
--  but WITHOUT ANY WARRANTY; without even the implied warranty of
--  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
--  GNU General Public License for more details.
--
--  You should have received a copy of the GNU General Public License
--  along with A2601.  If not, see <http://www.gnu.org/licenses/>.

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.ALL;    

--use work.types.all;

entity A6507 is 
    port(clk: in std_logic;       
         clk_en: in std_logic;
         rst: in std_logic;
         rdy: in std_logic;
         di: in std_logic_vector(7 downto 0);   -- Chromatic: bus split (no internal tri-states)
         do: out std_logic_vector(7 downto 0);
         ad: out std_logic_vector(12 downto 0);
         r: out std_logic);
end A6507;

architecture arch of A6507 is

    signal ad_full: unsigned(23 downto 0);
    signal cpuDi: std_logic_vector(7 downto 0);
    signal cpuDo: unsigned(7 downto 0);
    signal cpuWe: std_logic;
	signal cpuWe_n: std_logic;
	signal res_n: std_logic;   -- Chromatic: no expressions as port actuals (GowinSynthesis)

begin

    ad <= std_logic_vector(ad_full(12 downto 0));
    r <= not cpuWe;
    res_n <= not rst;
	cpuWe <= not cpuWe_n;
    
    cpuDi <= di when cpuWe = '0' else std_logic_vector(cpuDo);
    do <= std_logic_vector(cpuDo);

	cpu: entity work.t65
	port map (
		Mode => "00",
		BCD_en => '1',
		Res_n => res_n,
		Enable => clk_en,-- and (rdy or cpuWe),
		Clk => clk,
		Rdy => rdy,--'1',
		Abort_n => '1',
		IRQ_n => '1',
		NMI_n => '1',
		SO_n => '1',
		R_W_n => cpuWe_n,
		unsigned(A) => ad_full,
		DI => cpuDi,
		unsigned(DO) => cpuDo
	);

end arch;
