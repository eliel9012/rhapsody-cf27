#!/bin/sh
# Play the rate and channel matrix, then two system sounds.  Record the
# emulator meanwhile and check with analyze.py.  Run in this folder.
for r in 8000 11025 16000 22050 32000 44100 48000; do
	echo "== $r stereo 440/660"; ./tone $r 2 2000 440 660; sleep 1
	echo "== $r mono 1000"; ./tone $r 1 1000 1000; sleep 1
done 2>&1 | grep -v 'tone\['
