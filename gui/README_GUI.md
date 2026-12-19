# TISA-16 Learning Lab (GUI)

One HTML file that replays a recorded run of the simulator. No install, no internet.

Open: double-click `gui/viewer.html`.

Rebuild after changing code:
    make            # builds asm, sim and bench_symbols
    python3 gui/build_gui.py

Make a trace of your own program:
    ./asm myprog.asm
    ./sim --trace myprog.json myprog.hex

Then open the viewer and press "Open trace file...".
