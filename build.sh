#!/bin/sh
# Recompila o Pak Man MC-1000 nas duas versoes de video:
#   CG6 128x192 (pak / pak-basic)
#   GR  128x64  (pak-gr / pak-gr-basic, -DGR_MODE)
# cada uma em versao TLOAD (modo de jogo) e BASIC LOAD+RUN.
# Usa o z88dk local do projeto do Freeway se existir, senao o
# do PATH.
set -e
cd "$(dirname "$0")"
for cand in \
    "$HOME/workspace/projects/freeway-mc1000/tools/z88dk" \
    "../../../../projects/freeway-mc1000/tools/z88dk" \
    "../freeway-mc1000/tools/z88dk"; do
    if [ -x "$cand/bin/zcc" ]; then
        Z88DK_HOME=$(cd "$cand" && pwd)
        PATH="$Z88DK_HOME/bin:$PATH"
        ZCCCFG="$Z88DK_HOME/lib/config"
        export Z88DK_HOME PATH ZCCCFG
        break
    fi
done
FLAGS="-create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast"
zcc +mc1000 -subtype=gaming $FLAGS -o pak src/pak.c
cp pak pak.bin
zcc +mc1000 $FLAGS -o pak-basic src/pak.c
cp pak-basic pak-basic.bin
zcc +mc1000 -subtype=gaming -DGR_MODE $FLAGS -o pak-gr src/pak.c
cp pak-gr pak-gr.bin
zcc +mc1000 -DGR_MODE $FLAGS -o pak-gr-basic src/pak.c
cp pak-gr-basic pak-gr-basic.bin
ls -lh pak.bin pak.cas pak.wav \
       pak-basic.bin pak-basic.cas pak-basic.wav \
       pak-gr.bin pak-gr.cas pak-gr.wav \
       pak-gr-basic.bin pak-gr-basic.cas pak-gr-basic.wav
