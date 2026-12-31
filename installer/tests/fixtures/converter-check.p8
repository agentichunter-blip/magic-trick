pico-8 cartridge // http://www.pico-8.com
version 42
__lua__
-- magic trick: a tiny game to check the pico-8 converter with
x=64 y=64
function _update60()
 if (btn(0)) x-=1
 if (btn(1)) x+=1
 if (btn(2)) y-=1
 if (btn(3)) y+=1
 if (btnp(4)) sfx(0)
end
function _draw()
 cls(1)
 print("magic trick",42,8,7)
 circfill(x,y,6,btn(5) and 8 or 12)
end
__sfx__
000100001c0501f05023050000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
