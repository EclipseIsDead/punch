## How To Run

On mac, you need to `brew install sox` then just `./punch` the build I included. For linux users, you will need to change the audio pipe:

`FILE *audio_pipe = popen("aplay -r 44100 -f S16_LE -c 1 -q 2>/dev/null", "w");`

then recompile:

`gcc punch.c -o punch -lm -lpthread`

Windows users can figure it out.

## Instructions

Play/Pause: [l] | Clear: [;] | Nav: [j/k] | Sounds: [a/s/d/f] | Quit: [q]

These are vimlike bindings, when I add multiple tracks this will switch so you go up and down between tracks via k/j.


## Demo

https://github.com/user-attachments/assets/f18aacf2-ca9d-4d63-83d6-7879a22b0391
