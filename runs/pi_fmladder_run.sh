#!/bin/sh
# On minstrel (~/QRQ-Delta-bench/fmladder): the frozen FM ladders (f55, f108; fm-stream). Build the FM
# qrq-delta-bench-rx, then: listening on noise with the FM engine's bands (120 s), and every burst
# streamed (pool 2, DD budget 1 s, best of 3), with and without decoding while it arrives.
# Bursts: runs/pi_gen_fmladder.sh (FM simulator, a station's fixed level, tx_path by radio).
cd "$HOME/QRQ-Delta-bench/fmladder"
cmake -S src/native -B build-fm -G Ninja -DQRQDELTA_PROFILE=fm -DQRQDELTA_BUILD_HOST=OFF -DQRQDELTA_BUILD_GUI=OFF \
  -DQRQDELTA_BUILD_RIG=OFF -DQRQDELTA_BUILD_TESTS=OFF -DQRQDELTA_BUILD_PYMODULE=OFF > cmake-fm.log 2>&1 &&
  ninja -C build-fm -j3 qrq-delta-bench-rx > ninja-fm.log 2>&1
echo "built fm $?"
echo "== listen, FM engine bands, 120 s"
build-fm/qrq-delta-bench-rx --threads 2 --listen 120 --engine
for mode in "" --no-early; do
  echo "== stream $mode"
  build-fm/qrq-delta-bench-rx --threads 2 --reps 3 --stream $mode bursts/*.d2gb
done
echo finished
