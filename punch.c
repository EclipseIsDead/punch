#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <unistd.h>
#include <termios.h>
#include <pthread.h>
#include <string.h>

#define SAMPLE_RATE 44100
#define NUM_STEPS 16
#define BPM 120

int sequence[NUM_STEPS] = {0};
int current_step = 0;
int cursor_pos = 0;
int playing = 1;
int running = 1;

// Synthesizer DSP functions
float gen_kick(int t) {
    float env = exp(-t * 0.001f);
    float freq = 150.0f * exp(-t * 0.005f) + 40.0f;
    return sin(2.0f * M_PI * freq * t / SAMPLE_RATE) * env;
}

float gen_snare(int t) {
    float noise = ((float)rand() / RAND_MAX) * 2.0f - 1.0f;
    float noise_env = exp(-t * 0.0005f);
    float tone = sin(2.0f * M_PI * 180.0f * t / SAMPLE_RATE) * exp(-t * 0.002f);
    return (noise * noise_env * 0.5f) + (tone * 0.5f); // NASTY btw
}

float gen_hihat(int t) {
    float noise = ((float)rand() / RAND_MAX) * 2.0f - 1.0f;
    float env = exp(-t * 0.005f); // fast decay
    return noise * env * 0.3f;
}

float gen_tom(int t) {
    float env = exp(-t * 0.0008f);
    float freq = 200.0f * exp(-t * 0.002f) + 60.0f;
    return sin(2.0f * M_PI * freq * t / SAMPLE_RATE) * env;
}

void* audio_loop(void* arg) {
    // mac only audio pipe
    FILE *audio_pipe = popen("play -t raw -r 44100 -b 16 -c 1 -e signed - 2>/dev/null", "w");

    int samples_per_step = (SAMPLE_RATE * 60) / (BPM * 4);
    int t_note = 999999;
    int active_sound = 0;

    while (running) {
        if (playing) {
            if (t_note >= samples_per_step) {
                t_note = 0;
                active_sound = sequence[current_step];
                current_step = (current_step + 1) % NUM_STEPS;
            }
        } else {
            t_note = 999999;
        }

        float out = 0.0f;
        if (active_sound == 1) out = gen_kick(t_note);
        else if (active_sound == 2) out = gen_snare(t_note);
        else if (active_sound == 3) out = gen_hihat(t_note);
        else if (active_sound == 4) out = gen_tom(t_note);

        // 16-bit PCM
        int16_t sample = (int16_t)(out * 30000.0f);
        fwrite(&sample, sizeof(int16_t), 1, audio_pipe);

        t_note++;
    }

    pclose(audio_pipe);
    return NULL;
}

struct termios orig_termios;
void reset_terminal() { tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios); }
void set_raw_terminal() {
    tcgetattr(STDIN_FILENO, &orig_termios);
    atexit(reset_terminal);
    struct termios raw = orig_termios;
    raw.c_lflag &= ~(ECHO | ICANON);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 1;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
}

void draw_ui() {
    printf("\r\033[K");
    printf("PUNCH | Play/Pause: [l] | Clear: [;] | Nav: [j/k] | Sounds: [a/s/d/f] | Quit: [q]\n\r");

    for (int i = 0; i < NUM_STEPS; i++) {
        char symbol = '-';
        if (sequence[i] == 1) symbol = 'K';
        if (sequence[i] == 2) symbol = 'S';
        if (sequence[i] == 3) symbol = 'H';
        if (sequence[i] == 4) symbol = 'T';

        if (i == cursor_pos) {
            printf("[%c]", symbol);
        } else if (i == current_step && playing) {
            printf("*%c*", symbol);
        } else {
            printf(" %c ", symbol);
        }
    }
    printf("\033[A\r");
    fflush(stdout);
}

int main() {
    set_raw_terminal();

    sequence[0] = 1; sequence[4] = 3; sequence[8] = 2; sequence[12] = 3;

    pthread_t audio_thread;
    pthread_create(&audio_thread, NULL, audio_loop, NULL);

    while (running) {
        draw_ui();

        char c;
        if (read(STDIN_FILENO, &c, 1) > 0) {
            switch(c) {
                case 'j': cursor_pos = (cursor_pos - 1 + NUM_STEPS) % NUM_STEPS; break; // Back
                case 'k': cursor_pos = (cursor_pos + 1) % NUM_STEPS; break;             // Forward
                case 'a': sequence[cursor_pos] = 1; cursor_pos = (cursor_pos + 1) % NUM_STEPS; break; // Kick
                case 's': sequence[cursor_pos] = 2; cursor_pos = (cursor_pos + 1) % NUM_STEPS; break; // Snare
                case 'd': sequence[cursor_pos] = 3; cursor_pos = (cursor_pos + 1) % NUM_STEPS; break; // Hi-hat
                case 'f': sequence[cursor_pos] = 4; cursor_pos = (cursor_pos + 1) % NUM_STEPS; break; // Tom
                case 'l': playing = !playing; break;                                    // Play/Pause
                case ';': sequence[cursor_pos] = 0; break;                              // Clear step
                case 'q': running = 0; break;                                           // Quit
            }
        }
        usleep(30000);
    }

    pthread_join(audio_thread, NULL);
    printf("\n\rExiting PUNCH.\n\r");
    return 0;
}
