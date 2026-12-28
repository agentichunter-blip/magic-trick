"""Patch gowin/pot_from_signed.vhdl: a held d-pad direction reads 0-3 counts
(about 0-2 lines) off its stop, a different amount on each POTGO, as a real 5200 stick
wobbles at its stops. Galaxian learns the stick's range only from even
readings (it tests the reading's low bit to pick the player), so a d-pad that
reads the same odd value every frame never calibrates and the ship drifts
(2026-12-28). The centre is left steady."""
import sys
p = sys.argv[1]; s = open(p).read()
def sub(old, new):
    global s
    assert s.count(old) == 1, old
    s = s.replace(old, new)
sub("\tsignal pot_out_next : std_logic;\n",
    "\tsignal pot_out_next : std_logic;\n\n\tsignal wob_reg : unsigned(1 downto 0);\n\tsignal pot_reset_reg : std_logic;\n")
sub("\t\t\tpot_out_reg <= '0';\n\t\telsif (clk'event and clk='1') then\n",
    "\t\t\tpot_out_reg <= '0';\n\t\t\twob_reg <= \"00\";\n\t\t\tpot_reset_reg <= '0';\n\t\telsif (clk'event and clk='1') then\n"
    "\t\t\tpot_reset_reg <= pot_reset;\n\t\t\tif (pot_reset = '1' and pot_reset_reg = '0') then\n\t\t\t\twob_reg <= wob_reg + 1;\n\t\t\tend if;\n")
sub("process(count_reg,pot_reset,count_enable,pot_out_next,enabled,pos,force_low,force_high)\n\t\tvariable pos2 : signed(7 downto 0);\n",
    "process(count_reg,pot_reset,count_enable,pot_out_next,enabled,pos,force_low,force_high,wob_reg)\n\t\tvariable pos2 : signed(7 downto 0);\n\t\tvariable wob : integer range 0 to 3;\n")
sub("\t\tpos2 := pos;\n", "\t\tpos2 := pos;\n\t\twob := 0;\n")
sub("\t\t\tpos2 := -force_to;\n", "\t\t\tpos2 := -force_to;\n\t\t\twob := to_integer(wob_reg);\n")
sub("\t\t\tpos2 := force_to;\n", "\t\t\tpos2 := force_to;\n\t\t\twob := to_integer(wob_reg);\n")
sub("to_unsigned(-to_integer(pos2)+127+(line_length*min_lines/count_cycles),10)",
    "to_unsigned(-to_integer(pos2)+127+wob+(line_length*min_lines/count_cycles),10)")
sub("to_unsigned(to_integer(pos2)+128+(line_length*min_lines/count_cycles),10)",
    "to_unsigned(to_integer(pos2)+128+wob+(line_length*min_lines/count_cycles),10)")
open(p, 'w').write(s)
