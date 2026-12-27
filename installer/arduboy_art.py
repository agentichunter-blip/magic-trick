"""Pictures for Arduboy games: Erwin's Arduboy Collection (https://github.com/eried/ArduboyCollection, BSD-3-Clause)
keeps a banner or screenshot next to most games. This index works like a MiSTer Artwork Pack index.tsv (game
name, CRC-32 and size of the .hex file, picture), so the installer's GET COVERS finds them the same way. The
pictures come from one fixed commit of the collection. Rows cover the collection's own .hex files and the No-Intro
Arduboy set's copies of them (the same programs, some with other line endings).

Regenerate with:  python arduboy_art.py path/to/ArduboyCollection path/to/NoIntroArduboy.zip > rows.tsv
"""
import hashlib
import io
import os
import sys
import zipfile
import zlib

GROUP = 'eried-arduboy-collection'
COMMIT = '42baf168715119bb450591e0e5739665f50e8b58'
URL = 'https://raw.githubusercontent.com/eried/ArduboyCollection/' + COMMIT + '/{file}'
CREDIT = "Arduboy pictures: Erwin's Arduboy Collection."

# name <TAB> crc32 <TAB> size <TAB> picture (path in the collection)
INDEX = """\
ArduIndy	9972060a	73820	Action/ArduIndy/banner.png
Bangi	2db7f657	70796	Action/Bangi/banner.png
Beam Em Up	0a4370e9	46560	Action/Beam Em Up/screenshot.png
Cascade Path	8c1cc8f7	73780	Action/Cascade Path/Capture.PNG
Catacombs of the damned	cefcd22c	78460	Action/Catacombs of the damned/ArduboyCapture.png
Choplifter	6748c5f7	77692	Action/Choplifter/screenshot02.png
Crabator	e1306446	64088	Action/Crabator/374-12 11-00-00.png
Epic Mini Games!	47563c06	78288	Action/Epic Mini Games!/49 09-49-55-7703.png
Fire	0e8ca785	73376	Action/Fire/banner.png
Glove	0a3e8c0c	72348	Action/Glove/Capture.PNG
Helii	e7610f79	50860	Action/Helii/Capture.PNG
Hopper	7711d781	69824	Action/Hopper/image.png
Jet Pac	35f31f3c	73908	Action/Jet Pac/JETPACBANNER.png
JunoFirst	72694f22	75904	Action/JunoFirst/JunoFirst_01.png
Karateka	a464fb41	70524	Action/Karateka/9209415eea3ac327693d3c179534da82574ad05d_1_276x154.jpg
Mazogs	c5751763	65499	Action/Mazogs/banner.png
Poitto	49c308fd	64224	Action/Poitto/Capture.PNG
Pyoro!	1dc9eae1	37472	Action/Pyoro!/game.png
Quadrastic	a54c00a3	69012	Action/Quadrastic/37c40341b63d9daa9061eb1ccf836ac89ec2bff4_1_690x189.png
Rayne the Rogue	71cbb8aa	59288	Action/Rayne the Rogue/game_1.png
Rooftop Rescue	18d75127	69514	Action/Rooftop Rescue/rooftop.png
SanSan	c70dbb84	64716	Action/SanSan/Sansan.png
Siege	60bcf3a4	73168	Action/Siege/game_5.png
Tiny Depth	4dd7ce93	48780	Action/Tiny Depth/5d86d29c4506644d3676c48ea4f36321d23c675b.png
To	4e43ba8e	61004	Action/To/Capture.PNG
Trench Run	3a5d6c90	78384	Action/Trench Run/screenshot.png
Zoo at Midnight	d9879358	58584	Action/Zoo at Midnight/zoo_banner.png
ZooEscape	01c1f61b	59516	Action/ZooEscape/3f007a0814e9292984e749b96b088d6db8686eb2.png
ABAsm DP1	87e46b25	56956	Application/ABAsm DP1/Capture.PNG
Abshell	2f088d5d	67676	Application/Abshell/Capture.PNG
Ardu-EZ Button	3a3d07f9	38740	Application/Ardu-EZ Button/ardu-ez_button_repo_banner_512x512.png
ArduBrain	cfa4bd66	72056	Application/ArduBrain/ArduboyCapture.png
ArduCC	7456939e	36100	Application/ArduCC/ArduboyCapture.png
ArduMetronome	4a855aea	26620	Application/ArduMetronome/8c95f1a0d83f3aa55f00c1cae3c2416a45c5210b.png
ArduRemote	032bc05f	39860	Application/ArduRemote/banner.png
ArduSaver	75063add	36760	Application/ArduSaver/7570948d45fd01c65327872818271c32590fd849.png
ArduTosh	6f5375fc	77620	Application/ArduTosh/ArduboyCapture.png
Arduboy Assistant	d170bf39	46083	Application/Arduboy Assistant/banner.png
Arduboy Calendar	b1567b72	43804	Application/Arduboy Calendar/ArduboyCapture.png
Arduboy Gamepad	9b4afb9e	38284	Application/Arduboy Gamepad/banner.PNG
Arduboy Sprite Editor	62ca3e99	43556	Application/Arduboy Sprite Editor/38d89d6467a067cd6e2a9e51a350040a8c1b4072.jpg
Book Reader	9387ca73	36240	Application/Book Reader/e07e824267473ba325313b75601778c83fb1d12c.png
Brainfuck	a872e304	32328	Application/Brainfuck/2cd1cc84562858e1770f367111f2d5607c24cccd.png
Chirp	8ef5eb18	23800	Application/Chirp/59984552d6eb8a6ac4e0798d996d245983af8c94_2_1000x1000.jpg
Coder's Toolbox	9300315e	61624	Application/Coder's Toolbox/3aa2126435186c5997527a93a169307b07ba662f.png
Egg Master Pro 2020	bbb45daf	53164	Application/Egg Master Pro 2020/screenshot.png
ElsieBoy4	42f85720	39380	Application/ElsieBoy4/elsieboy4.png
Graph 2	3bce0d98	58324	Application/Graph 2/ArduboyCapture.png
Graph	9d8c29fe	45536	Application/Graph/20b56d0667fb4761f993d4b233b3d3eb5051e3f7.png
HP35boy	d8fdcc3a	42884	Application/HP35boy/screen.PNG
Light Meter	294847ed	32712	Application/Light Meter/main.png
Love Tester	9bed7f09	33468	Application/Love Tester/ArduboyCapture.png
Magic 8 Arduball	2fbfd41c	68928	Application/Magic 8 Arduball/1dd76c5600053cae8f3eb56df3de257689965ac0.png
Metalog	ff929441	40940	Application/Metalog/1499898955-metalogogogo.png
Musicgen Pocket	8a3a5312	41440	Application/Musicgen Pocket/Capture.PNG
OktaArduToken	05cf7ea5	51596	Application/OktaArduToken/screenshot.png
PI 24k	adcbde86	75864	Application/PI 24k/ArduboyCapture.png
Pocket PDA	3be05a25	77884	Application/Pocket PDA/menu1.png
Self Destruct Message	ad21f6d7	25684	Application/Self Destruct Message/Capture.PNG
SetSystemEEPROM	b71d918c	36572	Application/SetSystemEEPROM/2017-05-04_15-42-05.png
Sketch-A-Sketch	ea0cc31b	28536	Application/Sketch-A-Sketch/image.png
TV Tuner	89776585	24404	Application/TV Tuner/instructions.png
Toyoshiki Tiny Basic	172fa530	42407	Application/Toyoshiki Tiny Basic/image.png
VT220 Serial Terminal Emulator	ed6b17ae	62564	Application/VT220 Serial Terminal Emulator/Capture.PNG
Virtual Gamepad	5faf7bdd	41516	Application/Virtual Gamepad/Capture.PNG
1943	5a04e17c	78564	Arcade/1943/a91ffeebd4d5acbc6ff4546c4e027a1c6f6a09dd.png
1944	b007f753	78620	Arcade/1944/banner.png
2PlayersPack	583fd256	55716	Arcade/2PlayersPack/2PP.png
3in1A	9209a70b	78179	Arcade/3in1A/3in1a.png
3in1B	5f5c3154	77107	Arcade/3in1B/3in1B.png
3in1C	b4411984	80425	Arcade/3in1C/3in1C.png
3in1D	e18a9f3e	80146	Arcade/3in1D/3in1D.png
3in1E	229d7c9c	77888	Arcade/3in1E/3in1E_thumbnail.png
3in1F	0e6a4573	80645	Arcade/3in1F/3in1F.png
APara	63cc8bfd	37476	Arcade/APara/c04144d3cbfa92a4e65c4e6648b5350b5d9114fc_1_690x388.jpg
ARtillery	3fbb3cf0	59604	Arcade/ARtillery/Banner.png
ASTEROIDS	1d66d8b6	70996	Arcade/ASTEROIDS/ASTEROIDS.png
Ardu Buggy	db7484c6	52704	Arcade/Ardu Buggy/Capture.PNG
Ardu-Whack	c548788c	39144	Arcade/Ardu-Whack/c289c79b65ad8481da8374d686f73631f84d0396.png
Ardu-man	676203ca	64412	Arcade/Ardu-man/Capture.PNG
ArduBOYNG	02a6b4b8	54500	Arcade/ArduBOYNG/ee5fc34e3967341692f4138fa857da0d548e9bf9_1_375x500.jpg
ArduBall	689e3805	47276	Arcade/ArduBall/screenshot01.png
Ardumania	56b3877b	79901	Arcade/Ardumania/Ardumania.png
Armageddon	9119f267	56988	Arcade/Armageddon/armageddon_screenshot.png
Back to the Jungle	e00c5031	77360	Arcade/Back to the Jungle/menu.png
Bang! Bang!	e5afb2a8	48216	Arcade/Bang! Bang!/89 04-38-06-2346.png
BiriBiriBeat	f5e1248a	78256	Arcade/BiriBiriBeat/biribiribeat_repo_banner_512x512.png
Boris goes skiing	e902e565	43616	Arcade/Boris goes skiing/boris_banner.png
Bounce	fb66e918	48928	Arcade/Bounce/banner.png
Breakout-V	8b894e1c	36947	Arcade/Breakout-V/image.png
BurgardTime	e04809c6	66151	Arcade/BurgardTime/image.png
Chicken Launcher	0b2f6a64	51312	Arcade/Chicken Launcher/banner.png
Chri-Bocchi Cat	7a8d7d6c	61068	Arcade/Chri-Bocchi Cat/screenshoot.png
Chrome Dino - Halloween	5c7a6127	37628	Arcade/Chrome Dino - Halloween/Capture.PNG
Chrome Dino	1609b014	35728	Arcade/Chrome Dino/Capture.PNG
ClassicSnake	f976a33e	39580	Arcade/ClassicSnake/SNAKE.png
Crate Confusion	0a3df57c	39224	Arcade/Crate Confusion/screenshot.png
Crates 3D	76ad2971	56255	Arcade/Crates 3D/image.png
Cursed Mansion 1300	b29a653a	69669	Arcade/Cursed Mansion 1300/cursedMansion1300.png
Cutie E	ee3a5ca2	36116	Arcade/Cutie E/Capture.PNG
DIGMAN	ec564ebc	36574	Arcade/DIGMAN/digman.png
DanceRow	e6fd9666	49804	Arcade/DanceRow/banner.PNG
Defenduino	c9d3a8a9	78420	Arcade/Defenduino/Defenduino.png
Diamonds	5d751132	75564	Arcade/Diamonds/banner.png
Evade	5c61a9b2	78796	Arcade/Evade/evade_announcement_arduboy_00-800.png
Evade2	4febf41f	78568	Arcade/Evade2/evade2.png
Fanboat	e367cef2	53827	Arcade/Fanboat/image.png
Fatsche	c5f47bf5	77420	Arcade/Fatsche/Capture.PNG
Flappy Ball	99951359	36120	Arcade/Flappy Ball/Capture.PNG
Flappy_Bird	94364a5b	42352	Arcade/Flappy_Bird/9e3b82241fd01be38587821b1a248ef164e4f358.png
Harambe's Revenge	dd9797df	73960	Arcade/Harambe's Revenge/1dc7f2a342e8e130258434058dc022617606f83d.png
Hollow Seeker	3d11b7d4	63316	Arcade/Hollow Seeker/banner.png
Invaders	ae609526	51140	Arcade/Invaders/gamebuino-invaders.png
Jezzball	4c417e20	54428	Arcade/Jezzball/screen 0.png
Joustish	ccb6dd5d	49947	Arcade/Joustish/joustish.png
JumpBoy	45f76b7d	48908	Arcade/JumpBoy/d73eeb0953c104a701528552361a0beae057a451.png
KeyKat - I.T	d0d2b950	37372	Arcade/KeyKat - I.T/aa8938213441536ea3835ff7e7993d8170b76f9c.png
Kong-II	daf07dca	78828	Arcade/Kong-II/KongII_Banner.png
Kong	b0b7e5c1	76512	Arcade/Kong/a23b10e339fab11f6746af6f8afd843f39d1d2ef.png
Kung Fu Escape	50309618	73608	Arcade/Kung Fu Escape/36a25a703524c86a85aaf7c420ab69de0818bcbe.png
Lasers	37615dc9	67275	Arcade/Lasers/ArduboyCapture.png
Leanna the Lion	6d40839f	56536	Arcade/Leanna the Lion/c48725aa65bb3a72d28d338d7b900f049404d8bb.png
Lion Tamer	0c09c07a	60612	Arcade/Lion Tamer/LionTamer.png
LoveRush	3cf95ea7	70365	Arcade/LoveRush/LoveRush_Title.png
MicroCity	e1df2dff	65376	Arcade/MicroCity/Capture.PNG
MicroTank	69be3e29	73944	Arcade/MicroTank/Capture.PNG
Millipe	5279264b	34544	Arcade/Millipe/Millipe.png
Miss Snake	723aaa82	40544	Arcade/Miss Snake/MissSnake.png
Oh, You're Gunna Die	c864c106	61487	Arcade/Oh, You're Gunna Die/image.png
OhMummy	95d93ce5	48925	Arcade/OhMummy/banner.png
Oil Panic	f81db874	78656	Arcade/Oil Panic/OilPanic_Banner.png
Orbs	1a2579cf	48500	Arcade/Orbs/orbs.png
PAC-Tastic	ef49c153	46644	Arcade/PAC-Tastic/banner.png
Paqman	0c6316ba	61192	Arcade/Paqman/gamebuino-paqman.png
Picovaders	340bec69	48000	Arcade/Picovaders/5e39fae8802e70ce55a8c3e65ebcd2dd0e9a59f1.png
Pocket Fighter	11292dd6	48060	Arcade/Pocket Fighter/ff1d2ac27e2d58aa5e532a69b9447f97f3a770c1.png
Pong	c20a5492	29156	Arcade/Pong/2eab7b415749b97b12760ea0db77379159726292.png
Poop Panic!	b38440fe	41572	Arcade/Poop Panic!/poop-panic.png
Ravine Despoiler	26e2c0c1	42084	Arcade/Ravine Despoiler/RavineDespoiler.png
RoboDodge	35ed62c1	51152	Arcade/RoboDodge/Capture.PNG
Roo Run	c8a59219	51684	Arcade/Roo Run/Capture.PNG
SFCave	fa2f6605	33600	Arcade/SFCave/Capture.PNG
SameGame	8548f5ef	67216	Arcade/SameGame/862012e97260e55ebb21333efefe53ad1dd822b7.png
Snake	9ae3775d	42036	Arcade/Snake/4c80605b915cc161cd9534cd8a223f2b1ea17cd2.png
Space Cab	e62501f3	77376	Arcade/Space Cab/SpaceCabBanner.png
SpaceInvaders	a63b8016	47588	Arcade/SpaceInvaders/a0091f79dcd6379a858142767945cdb52869e0a1.png
Square Nose	0e27668d	55036	Arcade/Square Nose/game.PNG
Squid Jump	685c06bb	66908	Arcade/Squid Jump/Banner.png
TackleBox	ed997e00	78824	Arcade/TackleBox/5dd7d4ba898c7b7ef38e631a09311a2b18b19b73.png
Techno Monkey	1271966b	59416	Arcade/Techno Monkey/2c3d056e468ae615fb74bd53a3858733269f9376.png
The Social Distance Game	a37ad6da	35128	Arcade/The Social Distance Game/Capture.PNG
Tiny-Bert	ebed80bb	38550	Arcade/Tiny-Bert/TINYBERT.png
Tiny-DDug	245ffb61	39667	Arcade/Tiny-DDug/Tiny-DDug.png
Tiny-Missile	38a6433f	39008	Arcade/Tiny-Missile/tiny-missile screen.png
Tiny-SQuest	1b5de578	38337	Arcade/Tiny-SQuest/TINY_SQUEST.png
TinyPipe	56ed9a43	36967	Arcade/TinyPipe/TINY_PIPE.png
Train Dodge	c146e99d	56088	Arcade/Train Dodge/banner.png
TurtleBridge	7416a1f1	70916	Arcade/TurtleBridge/banner.png
Twotris	9b9a1629	53020	Arcade/Twotris/Twotris.png
Umeroose	ec6669e6	39272	Arcade/Umeroose/17bb3f21-s.jpg
Unicorn Dash	7b55f6d8	40016	Arcade/Unicorn Dash/icGV7X.png
WHG	402efa69	60508	Arcade/WHG/489-1 11-08-01.png
YouWontSurvive	e9c1d8f8	38828	Arcade/YouWontSurvive/Capture.PNG
snELk	f93cb0b8	42912	Arcade/snELk/Capture.PNG
Biddy Watering	6d04fc77	35609	Demo/Biddy Watering/2022-10-19_23.22.46.png
Boids	9809e9fe	50180	Demo/Boids/Capture.PNG
Cistercia	955fb137	30123	Demo/Cistercia/cistercia.png
Fidget Spinner	1ea97c92	31904	Demo/Fidget Spinner/e94b19623c925e0169f31533311a34112a83abc5.png
Game of Life	a1b9f05d	29924	Demo/Game of Life/Capture.PNG
Little Rook Chess	7ef9e213	51148	Demo/Little Rook Chess/Capture.PNG
Wire Screensaver	d4d4ff5d	37103	Demo/Wire Screensaver/Capture.PNG
ArduboyLife	dd28ac94	30792	Misc/ArduboyLife/banner.png
Arduloop	68b9a55f	47180	Misc/Arduloop/Capture.PNG
Deep Dish Nine	edce7b03	68712	Misc/Deep Dish Nine/DD9_BANNER.PNG
Is-this-loss	269add99	35608	Misc/Is-this-loss/banner.png
MultiplicationTable	17bc4027	42312	Misc/MultiplicationTable/screenshot.png
Nanoseq	bee7fa36	31500	Misc/Nanoseq/Capture.PNG
Petitseq	0535eff3	37116	Misc/Petitseq/home.png
Tamaguino-AB	9b0a562f	69680	Misc/Tamaguino-AB/screenshot.png
The guy who never complains	00bcd045	54172	Misc/The guy who never complains/THE GUY WHO NEVER COMPLAINS.png
TiMiNoo	5343d941	78436	Misc/TiMiNoo/timinoo.png
abSynth FM	c37d71b4	60544	Misc/abSynth FM/Capture.PNG
BigBlackBox	7202525e	76496	Platformer/BigBlackBox/screen 292.png
CastleBoy	7dc38d6e	77932	Platformer/CastleBoy/Capture.PNG
Gilbert in the Downland	053a6451	61078	Platformer/Gilbert in the Downland/Gilbert in the Downland.png
Ninja Fuzzgrawth	5f134180	76676	Platformer/Ninja Fuzzgrawth/compilation.png
Nohzdyve	349f5b8a	69956	Platformer/Nohzdyve/Nohzdyve.png
Not Just a Hat Rack	73816add	70904	Platformer/Not Just a Hat Rack/njahr_banner.png
Omega Horizon	39a6de4a	78584	Platformer/Omega Horizon/562076abd2a645b2c1b92c879d0a4bc2cb05a4cc_1_350x96.png
Squario	287013d4	72784	Platformer/Squario/Capture.PNG
Super Soldiers	428295a0	77884	Platformer/Super Soldiers/d74b171b79df2dcbda2c693e0b086772187c4c62.jpg
Super-Crate-Buino	46d8909c	72681	Platformer/Super-Crate-Buino/game.png
The Bounce	4d2e13fc	76016	Platformer/The Bounce/Capture.PNG
TheQuestForTruth	0f814dee	80649	Platformer/TheQuestForTruth/TheQuestForTruth.png
TinyLander	ee7e735d	34161	Platformer/TinyLander/tiny lander.png
1010	212643eb	37300	Puzzle/1010/screenshot00.png
2048	d8941ee3	61892	Puzzle/2048/87e5410b07dba6ff7867f136318f1fe8d5e60163.png
ARDecipher	d791c000	31292	Puzzle/ARDecipher/screenshot.png
ArduLO	6dae2ed7	38320	Puzzle/ArduLO/ArduLO.png
Arduboy Says	c3dd619d	37084	Puzzle/Arduboy Says/Capture.PNG
Arducross	2de9ed99	29236	Puzzle/Arducross/Capture.PNG
Ardulem	3667db1b	77512	Puzzle/Ardulem/Capture.PNG
Arduslide	44a23766	40332	Puzzle/Arduslide/Capture.PNG
Ardusweeper	805f0c80	58252	Puzzle/Ardusweeper/f4890e3e771ddc7d7e3b6515279805155008ca6c_1_666x500.jpg
Atomic Puzzle Pack	09ef4ed9	72496	Puzzle/Atomic Puzzle Pack/Capture.PNG
Blocks	c241718d	42140	Puzzle/Blocks/64594191f7603e765d366df9add1000a176356ab.jpg
Bombzzle	ae1e88f7	47236	Puzzle/Bombzzle/85fc1f1b0e43151a2195b9acb7e75a738e531843.png
Box Stacker	eba5ef2b	36220	Puzzle/Box Stacker/053767fd46164249919eec2fe152115f7c5bf1d2.png
Chie Magari Ita	14f841ef	64600	Puzzle/Chie Magari Ita/capture.png
Cribbage	1a5ef5fe	78384	Puzzle/Cribbage/Banner.png
Cripple Mr Onion!	76f5e3f8	73072	Puzzle/Cripple Mr Onion!/cecb30438e51e99846299197b54f8db131981d09_1_690x189.png
CyberHack	23999d37	78784	Puzzle/CyberHack/Banner.png
Digger	84841d4e	78724	Puzzle/Digger/0 05-18-39-9274.png
Dominoes 'All Fives'	20cc48e6	78208	Puzzle/Dominoes 'All Fives'/banner.png
Farkle	8c8bfb69	78800	Puzzle/Farkle/banner.png
Flood fill	864b9152	34008	Puzzle/Flood fill/f94f795f43129dd58fc0b63ea31ce5772e30b902.jpg
GamesNGoblins	857c79e2	40207	Puzzle/GamesNGoblins/GamesNGoblins.png
GermanWhist	e9dfc6eb	57740	Puzzle/GermanWhist/Banner.png
Hangman	e7152571	46568	Puzzle/Hangman/title.png
IDOUDO	0f0504d5	51804	Puzzle/IDOUDO/screenshot.png
Knight Move	25c00011	70900	Puzzle/Knight Move/Capture.PNG
Kooky Kookies	2df85be4	62588	Puzzle/Kooky Kookies/index.png
LATE	66a1b5e5	77952	Puzzle/LATE/Screens.png
Lite Out	9d7a735f	28916	Puzzle/Lite Out/Capture.PNG
MazezaM	a7903983	65452	Puzzle/MazezaM/16a9b2bad7e713f10a10241c03d45e0514915548.png
MicroCheckers	9bc7ff24	35228	Puzzle/MicroCheckers/Capture.PNG
MicroTD	daf50810	70040	Puzzle/MicroTD/386 05-59-08-3515.png
Minesweeper	c011be39	60919	Puzzle/Minesweeper/Banner.png
Nomis	53d64109	37344	Puzzle/Nomis/Capture.PNG
NumberMind	c1c3f8ee	34468	Puzzle/NumberMind/7cf8495aaa50209619028acb8ebe49ee360be939_1_326x500.png
PiCross	54e9b9eb	77384	Puzzle/PiCross/banner.png
PipeBoy	9a63558d	73244	Puzzle/PipeBoy/pipeboy_thumbnail.png
Pipes	4d0b0b94	71180	Puzzle/Pipes/Pipes_01.png
Pocket Othello	58a6c03d	43780	Puzzle/Pocket Othello/screenshot00.png
PongHauKi	71990214	31096	Puzzle/PongHauKi/screenshot.png
Quarto!	47a0873b	71348	Puzzle/Quarto!/f456d26f19c02a99b75d80892d1f0b77e61fe576.png
Reversi	0f4371b8	69896	Puzzle/Reversi/6180b9e28025ed4bcf4c6418834fe2c3b90efb25.png
Ring Puzzle	3ec90ad7	45788	Puzzle/Ring Puzzle/gameplay.png
Roshambo	02eb0dee	38435	Puzzle/Roshambo/Roshambo.png
RowFarm	58424081	47108	Puzzle/RowFarm/title_screen.png
SantasHappyLittlePacker	274ec791	64228	Puzzle/SantasHappyLittlePacker/Capture.PNG
Sensitive	be30c525	63132	Puzzle/Sensitive/banner.PNG
Solitaire	f6b396dc	61372	Puzzle/Solitaire/304 11-22-00-9094.png
Space Quarth	7410d333	70172	Puzzle/Space Quarth/title.png
Stairs Sweep	e6cd6995	67716	Puzzle/Stairs Sweep/4bd6a0941c20b8a5069982307191458e8a7296e7.png
Sudoku-NBP	503963c1	75296	Puzzle/Sudoku-NBP/94dfbb350d91060e8b0e95988fc23c013ebcf736_1_250x250.jpg
Tetris	1d17d125	43444	Puzzle/Tetris/0e556c5f159342edbedef489d07a61ff22672663.png
Tetroi	3ff66edb	59577	Puzzle/Tetroi/Tetroi.png
The-Curse-Of-AstaroK	bb4fa382	78644	Puzzle/The-Curse-Of-AstaroK/Banner.png
TicTacCurly	93503856	43184	Puzzle/TicTacCurly/09a134d118827792e6e98ba0ae61e9f13819ac1b.png
Tiny NS-Tower	b10c23a0	44276	Puzzle/Tiny NS-Tower/Capture.PNG
Tiny Sokoban	5ee22bff	54904	Puzzle/Tiny Sokoban/capture.PNG
TinyDoc	b93ef0b9	40665	Puzzle/TinyDoc/TinyDoc.png
TinyMorpion	dae130d9	38681	Puzzle/TinyMorpion/tiny morpion.png
Tres	801a557d	69152	Puzzle/Tres/tres.png
Tris	137c148e	59544	Puzzle/Tris/Capture.PNG
Waternet	380eaa6f	63272	Puzzle/Waternet/Waternet.png
Yatzy	4b033db3	51796	Puzzle/Yatzy/banner.png
Zoo	aa577739	58680	Puzzle/Zoo/Game.png
tinytris	2ac8a427	37323	Puzzle/tinytris/tinytris.png
Arduminer	24ef05f8	71572	RPG/Arduminer/Banner.png
Ardynia	fe92277b	78616	RPG/Ardynia/dd484268e1bc9d50cd9583e7f7c7f7078097058e.png
Dark And Under	1f001323	74759	RPG/Dark And Under/banner.png
Hello, Commander	33425c58	73256	RPG/Hello, Commander/Capture.PNG
Kunenhrayenhnenh	74debe93	76016	RPG/Kunenhrayenhnenh/banner.png
MayQ	fbd6ad1a	70316	RPG/MayQ/44ba8e6a-s.png
Mini Rogue	2a760ce7	78208	RPG/Mini Rogue/SplashScreen.png
Rick and Morty Game	5ef32dc0	27920	RPG/Rick and Morty Game/game title screen.png
Rogue	d9a54374	80572	RPG/Rogue/Rogue.png
Shattered Lands	fad8ab34	78824	RPG/Shattered Lands/7e7d49f5520ca664b405e143cc9b89010283c8d0.png
Star Honor	c3728b10	78735	RPG/Star Honor/image.png
The Quest for Truth	71a371fe	78856	RPG/The Quest for Truth/Capture.PNG
TinyDungeon	d4258bc8	48876	RPG/TinyDungeon/TinyDungeon.png
Ard-Drivin	b2369ffd	53132	Racing/Ard-Drivin/banner.png
Ardu-Racer	c61450ed	78852	Racing/Ardu-Racer/ArduRacer.png
CrazyKart	71fabc63	45084	Racing/CrazyKart/Capture.PNG
Randocity	5000896b	71776	Racing/Randocity/screenshot-title.png
RoadTrip	f0018ff5	78336	Racing/RoadTrip/RoadTrip_Banner.png
Ufo-Race	b3dfc413	59084	Racing/Ufo-Race/386-103 11-05-36.png
tiny-bike	601f06bf	39483	Racing/tiny-bike/Tiny-bike ardu.png
101 Starships	b201b7bb	78428	Shooter/101 Starships/screen 374.png
1nvader	afdb1a88	71668	Shooter/1nvader/1nvader_Banner.jpg
ARDUBULLETs	03d567bf	73896	Shooter/ARDUBULLETs/Capture.PNG
Arcodia	7b2edee0	70952	Shooter/Arcodia/9062f250c491861721f0b030834ac4fd3e4ebfea_1_690x189.png
Battle For Zuthsrah	f0f6897c	47356	Shooter/Battle For Zuthsrah/Capture.PNG
CosmicPods	b1f82b23	41916	Shooter/CosmicPods/687474703a2f2f696d672e796f75747562652e636f6d2f76692f6d356c74766b34523239632f302e6a7067.jpg
CowBro	6356a750	41283	Shooter/CowBro/image.png
Do You Remember Love	a202e70d	75172	Shooter/Do You Remember Love/e4532a2b09a2423714a86acc6fb1e9704ea06772.jpg
Galaxion	083fab5c	71448	Shooter/Galaxion/ss_gameplay.png
Humanity Revenge DC	27e7ea7e	78628	Shooter/Humanity Revenge DC/34d5d27a89c0aad5d9c8e4764751261dedfd41d3.png
Kemono Patrol	5b5f0eb7	43956	Shooter/Kemono Patrol/hqdefault.jpg
Night Raid	3aa86c05	49312	Shooter/Night Raid/e718c04a797717630eae3d776e206a8f322e9720_1_375x500.jpg
Omega Chase	8a516591	67894	Shooter/Omega Chase/omega-chase-banner.png
Petit of the dead	3c663adb	69012	Shooter/Petit of the dead/fbb8c0f1.jpg
SFZ	528c2e53	67168	Shooter/SFZ/9e80d0e4-s.jpg
Space Fighter	bb9596c3	60892	Shooter/Space Fighter/6f7b08e705624c1b70f0ed15eba042f7427997e3.jpg
Space Knife	4875a1d1	44448	Shooter/Space Knife/73eeccc8f8b0b0b5df57fccb050c0a195b2cf984.jpg
Starduino	9d4f111b	79156	Shooter/Starduino/Starduino.png
StarduinoTurbo	ea1945e5	79549	Shooter/StarduinoTurbo/StarduinoTurbo.png
Stellar Impact	26a21950	71236	Shooter/Stellar Impact/image.png
Tiny Asteroids	273aba28	44724	Shooter/Tiny Asteroids/Capture.PNG
Tiny Digital Invader	477cfac2	37184	Shooter/Tiny Digital Invader/Capture.PNG
TinyPlaque	e866b9b7	39728	Shooter/TinyPlaque/TinyPlaque.png
l4arduboy	8fb1cbf6	74208	Shooter/l4arduboy/Capture.PNG
Ardletics	1a4b9529	78704	Sports/Ardletics/Capture.PNG
Ardu Turf Masters	775817a7	52840	Sports/Ardu Turf Masters/image.png
Electronic Quarterback	6c9b4834	33764	Sports/Electronic Quarterback/Capture.PNG
SkateArdDie!	7b3c1385	73599	Sports/SkateArdDie!/image.png
Tiny-Trick	b2ba1bcd	39401	Sports/Tiny-Trick/tiny-trick_pic.png
ArduBall (World) (v1.0)	b38d02c1	48352	Arcade/ArduBall/screenshot01.png
ArduboyLife (World) (v2.0)	5830b2bd	31493	Misc/ArduboyLife/banner.png
ArduLO (World) (v1.0)	88c1b79c	39192	Puzzle/ArduLO/ArduLO.png
Ardu-Racer (World) (v1.3)	77547079	80645	Racing/Ardu-Racer/ArduRacer.png
Arduminer (World) (v1.0)	21591858	73200	RPG/Arduminer/Banner.png
Ardulem (World) (v1.0)	9ab3eab9	79275	Puzzle/Ardulem/Capture.PNG
ArduCC (World) (v1.0) (Program)	bed036b5	36922	Application/ArduCC/ArduboyCapture.png
Chirp (World) (Program)	e4ec6142	24342	Application/Chirp/59984552d6eb8a6ac4e0798d996d245983af8c94_2_1000x1000.jpg
Ardynia (World)	879a1255	80404	RPG/Ardynia/dd484268e1bc9d50cd9583e7f7c7f7078097058e.png
Crates 3D (World) (v1.0)	8928358a	57536	Arcade/Crates 3D/image.png
ARDUBULLETs (World) (v0.11) (Alt)	d2eebc5c	75577	Shooter/ARDUBULLETs/Capture.PNG
ArduMetronome (World) (v1.1.0) (Program)	c0b41904	27226	Application/ArduMetronome/8c95f1a0d83f3aa55f00c1cae3c2416a45c5210b.png
ArduIndy (World) (v2.50)	338a8384	75499	Action/ArduIndy/banner.png
Stairs Sweep (World) (v0.10) (Alt)	54c40217	69256	Puzzle/Stairs Sweep/4bd6a0941c20b8a5069982307191458e8a7296e7.png
Arduboy Sprite Editor (World) (v0.3) (Program)	8cc9a6ae	44547	Application/Arduboy Sprite Editor/38d89d6467a067cd6e2a9e51a350040a8c1b4072.jpg
Book Reader - The Pig and the Box (World) (Program)	4b99fc58	37065	Application/Book Reader/e07e824267473ba325313b75601778c83fb1d12c.png
Ardu-EZ Button (World) (v1.0) (Program)	bbb528e8	39622	Application/Ardu-EZ Button/ardu-ez_button_repo_banner_512x512.png
1010 (World) (v0.96)	3bc6d5a1	38149	Puzzle/1010/screenshot00.png
Lasers (World) (v0.11)	d0581dda	67276	Arcade/Lasers/ArduboyCapture.png
BurgardTime (World)	4030291f	66152	Arcade/BurgardTime/image.png
Boris Goes Skiing (World) (v1.0)	20018b99	44609	Arcade/Boris goes skiing/boris_banner.png
CowBro (World)	153b1c71	42224	Shooter/CowBro/image.png
2048 (World) (v0.5)	ad13b603	63300	Puzzle/2048/87e5410b07dba6ff7867f136318f1fe8d5e60163.png
Quarto! (World) (v0.10) (Alt)	70c74253	72971	Puzzle/Quarto!/f456d26f19c02a99b75d80892d1f0b77e61fe576.png
Breakout-V (World)	e1d97e30	37789	Arcade/Breakout-V/image.png
ArduSaver (World) (Program)	99de8ac0	37597	Application/ArduSaver/7570948d45fd01c65327872818271c32590fd849.png
Crate Confusion (World)	10ca575e	40117	Arcade/Crate Confusion/screenshot.png
Karateka (World) (v0.9)	91ffbe0e	72128	Action/Karateka/9209415eea3ac327693d3c179534da82574ad05d_1_276x154.jpg
Ardu-Whack (World) (v1.1)	e56eac45	40035	Arcade/Ardu-Whack/c289c79b65ad8481da8374d686f73631f84d0396.png
Arduboy Assistant (World) (v2.0) (Program)	3053dd9f	47133	Application/Arduboy Assistant/banner.png
Defenduino (World) (v1.2)	579fe4b1	80203	Arcade/Defenduino/Defenduino.png
ArduTosh (World) (v1.0.2) (Program)	3a0a1a55	79386	Application/ArduTosh/ArduboyCapture.png
Knight Move (World) (v0.11) (Alt)	8373105d	72513	Puzzle/Knight Move/Capture.PNG
SameGame (World) (v0.10) (Alt)	49f24f59	68745	Arcade/SameGame/862012e97260e55ebb21333efefe53ad1dd822b7.png
PI 24k (World) (v0.03) (Program) (Alt)	2d5d3c0c	77590	Application/PI 24k/ArduboyCapture.png
ARtillery (World) (v1)	424feafb	60960	Arcade/ARtillery/Banner.png
Cripple Mr Onion (World) (v1.0)	fa28cbf5	74734	Puzzle/Cripple Mr Onion!/cecb30438e51e99846299197b54f8db131981d09_1_690x189.png
Arduboy Says (World) (Update 2)	6ee88b31	37928	Puzzle/Arduboy Says/Capture.PNG
Chicken Launcher (World) (v1.1)	5d4e65ee	52479	Arcade/Chicken Launcher/banner.png
Arcodia (World) (v1.0)	fa3bd8e0	72566	Shooter/Arcodia/9062f250c491861721f0b030834ac4fd3e4ebfea_1_690x189.png
ArduBrain (World) (Program)	d7618b46	73695	Application/ArduBrain/ArduboyCapture.png
1944 (World) (v1.0.3)	4e46deaf	80408	Arcade/1944/banner.png
Catacombs of the Damned (World) (v1.0)	691c4c6f	80244	Action/Catacombs of the damned/ArduboyCapture.png
ArduRemote (World) (v0.1) (Program)	0bf20cb3	40767	Application/ArduRemote/banner.png
Lasers (World) (v0.11) (Alt)	26699b14	68804	Arcade/Lasers/ArduboyCapture.png
"""


def _picture(folder):
    """A game folder's banner if it has one, else its first picture."""
    files = sorted(f for f in os.listdir(folder) if f.lower().endswith(('.png', '.jpg', '.gif')))
    return ([f for f in files if 'banner' in f.lower()] or files or [None])[0]


def generate(collection, no_intro_zip):
    """INDEX rows from a checkout of the collection (at COMMIT) and the No-Intro Arduboy set (a zip of zips)."""
    def same(data):   # the program, whatever its line endings
        return hashlib.sha1(data.replace(b'\r\n', b'\n').strip()).hexdigest()
    rows, pictures = [], {}
    for folder, _, files in sorted(os.walk(collection)):
        for name in sorted(f for f in files if f.lower().endswith('.hex')):
            picture = _picture(folder)
            if picture:
                with open(os.path.join(folder, name), 'rb') as f:
                    data = f.read()
                key = os.path.relpath(os.path.join(folder, picture), collection).replace(os.sep, '/')
                pictures[same(data)] = key
                rows.append((os.path.basename(folder), data, key))
    with zipfile.ZipFile(no_intro_zip) as outer:
        for info in outer.infolist():
            with zipfile.ZipFile(io.BytesIO(outer.read(info))) as inner:
                for item in inner.infolist():
                    if item.filename.lower().endswith('.hex'):
                        data = inner.read(item)
                        if same(data) in pictures:
                            rows.append((os.path.splitext(item.filename)[0], data, pictures[same(data)]))
    out, seen = [], set()
    for name, data, key in rows:
        crc = zlib.crc32(data) & 0xffffffff
        if (crc, len(data)) not in seen:
            seen.add((crc, len(data)))
            out.append('%s\t%08x\t%d\t%s' % (name, crc, len(data), key))
    return out


if __name__ == '__main__':
    print('\n'.join(generate(sys.argv[1], sys.argv[2])))
