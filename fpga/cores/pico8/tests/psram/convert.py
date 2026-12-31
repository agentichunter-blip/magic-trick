"""The board's PSRAM arbiter and controller (VHDL, unchanged but for one move) as Verilog for the simulation: ghdl refuses the
clocked process that stands inside the per-bit generate (eight equal drivers), so it goes behind the generate."""
import re, sys, subprocess, pathlib
bsp = pathlib.Path(sys.argv[1]); s = (bsp / 'PSRAMController.vhd').read_text()
a = re.search(r'process \(clk_sys\)\s+begin\s+if rising_edge\(clk_sys\) then\s+(?:--.*\s+)?if \(rst = .1.\) then\s+receiving_data', s).start(); e = 'end process;'; b = s.index(e, a) + len(e)
p = s[a:b]; s = s[:a] + s[b:]; g = s.index('end generate;') + len('end generate;'); s = s[:g] + '\n' + p + '\n' + s[g:]
pathlib.Path('obj/PSRAMController.vhd').write_text(s)
o = ['--std=08', '-frelaxed', '--workdir=obj']
subprocess.run(['ghdl', '-a', *o, 'obj/PSRAMController.vhd', str(bsp / 'MultiPortRamCtrl.vhd')], check=True)
v = subprocess.run(['ghdl', '--synth', *o, '--out=verilog', 'MultiPortRamCtrl'], check=True, stdout=subprocess.PIPE, text=True).stdout
# registers without a start value begin at 0 on the FPGA
pathlib.Path('obj/ctrl.v').write_text(re.sub(r'(?m)^(\s*reg (?:\[[^]]*\] )?\w+);', r'\1 = 0;', v))
