#!/bin/zsh
# runs.sh FIRST SECONDS SECOND NAME  two games one after the other (GAMES = folder with boot.rom and p8c/<game>.p8c; none are included)
cd ${0:a:h}; nice -n 5 obj/sim ${GAMES:?}/boot.rom $GAMES/p8c/$1.p8c $2 out/$4 1 $GAMES/p8c/$3.p8c > out/$4.txt 2>&1; echo done >> out/$4.txt
