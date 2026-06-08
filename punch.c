#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <unistd.h>
#include <termios.h>
#include <pthread.h>
#include <string.h>
#include <stdatomic.h>

#define SAMPLE_RATE 44100
#define NUM_STEPS 16
#define NUM_TRACKS 4
#define BPM 120

enum {
    TRACK_KICK = 0,
    TRACK_SNARE,
    TRACK_HIHAT,
    TRACK_TOM
};

int sequence[NUM_TRACKS][NUM_STEPS] = {0};
int play_step = 0;
int cursor_pos = 0;
int cursor_track = 0;
atomic_int playing = 1;
atomic_int running = 1;
pthread_mutex_t sequencer_lock = PTHREAD_MUTEX_INITIALIZER;

const char *track_names[NUM_TRACKS] = {"KICK ", "SNARE", "HIHAT", "TOM  "};
const char track_symbols[NUM_TRACKS] = {'K', 'S', 'H', 'T'};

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
    (void)arg;

    // mac only audio pipe
    FILE *audio_pipe = popen("play -t raw -r 44100 -b 16 -c 1 -e signed - 2>/dev/null", "w");
    if (!audio_pipe) {
        atomic_store(&running, 0);
        return NULL;
    }
    setvbuf(audio_pipe, NULL, _IONBF, 0);

    int samples_per_step = (SAMPLE_RATE * 60) / (BPM * 4);
    int t_note = 999999;
    int step = 0;
    int active[NUM_TRACKS] = {0};

    while (atomic_load(&running)) {
        if (atomic_load(&playing)) {
            if (t_note >= samples_per_step) {
                t_note = 0;
                pthread_mutex_lock(&sequencer_lock);
                for (int track = 0; track < NUM_TRACKS; track++) {
                    active[track] = sequence[track][step];
                }
                play_step = step;
                pthread_mutex_unlock(&sequencer_lock);
                step = (step + 1) % NUM_STEPS;
            }
        } else {
            t_note = 999999;
            for (int track = 0; track < NUM_TRACKS; track++) {
                active[track] = 0;
            }
        }

        float out = 0.0f;
        if (active[TRACK_KICK]) out += gen_kick(t_note);
        if (active[TRACK_SNARE]) out += gen_snare(t_note);
        if (active[TRACK_HIHAT]) out += gen_hihat(t_note);
        if (active[TRACK_TOM]) out += gen_tom(t_note);
        if (out > 1.0f) out = 1.0f;
        if (out < -1.0f) out = -1.0f;

        // 16-bit PCM
        int16_t sample = (int16_t)(out * 30000.0f);
        fwrite(&sample, sizeof(int16_t), 1, audio_pipe);

        t_note++;
    }

    pclose(audio_pipe);
    return NULL;
}

struct termios orig_termios;
void reset_terminal(void) {
    printf("\033[?25h");
    fflush(stdout);
    tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
}
void set_raw_terminal(void) {
    tcgetattr(STDIN_FILENO, &orig_termios);
    atexit(reset_terminal);
    struct termios raw = orig_termios;
    raw.c_lflag &= ~(ECHO | ICANON);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 1;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
}

void draw_ui(void) {
    int local_sequence[NUM_TRACKS][NUM_STEPS];
    int local_play_step;
    int local_playing = atomic_load(&playing);

    pthread_mutex_lock(&sequencer_lock);
    memcpy(local_sequence, sequence, sizeof(sequence));
    local_play_step = play_step;
    pthread_mutex_unlock(&sequencer_lock);

    printf("\033[H\033[J");
    printf("PUNCH | Play/Pause: [l] | Step: [j/k] | Track: [i/m] | Toggle: [space] | K/S/H/T: [a/s/d/f] | Clear: [;] | Quit: [q]\n\r");
    printf("      ");
    for (int i = 0; i < NUM_STEPS; i++) {
        printf(" %02d", i + 1);
    }
    printf("\n\r");

    for (int track = 0; track < NUM_TRACKS; track++) {
        printf("%s ", track_names[track]);
        for (int i = 0; i < NUM_STEPS; i++) {
            char symbol = local_sequence[track][i] ? track_symbols[track] : '-';
            int is_cursor = (track == cursor_track && i == cursor_pos);
            int is_playing_step = (i == local_play_step && local_playing);

            if (is_cursor) {
                printf("[%c]", symbol);
            } else if (is_playing_step) {
                printf("*%c*", symbol);
            } else {
                printf(" %c ", symbol);
            }
        }
        printf("\n\r");
    }
    fflush(stdout);
}

void toggle_track_step(int track, int step) {
    pthread_mutex_lock(&sequencer_lock);
    sequence[track][step] = !sequence[track][step];
    pthread_mutex_unlock(&sequencer_lock);
}

void clear_track_step(int track, int step) {
    pthread_mutex_lock(&sequencer_lock);
    sequence[track][step] = 0;
    pthread_mutex_unlock(&sequencer_lock);
}

int main(void) {
    set_raw_terminal();

    printf("\033[?25l");

    sequence[TRACK_KICK][0] = 1;
    sequence[TRACK_HIHAT][4] = 1;
    sequence[TRACK_SNARE][8] = 1;
    sequence[TRACK_HIHAT][12] = 1;

    pthread_t audio_thread;
    pthread_create(&audio_thread, NULL, audio_loop, NULL);

    while (atomic_load(&running)) {
        draw_ui();

        char c;
        if (read(STDIN_FILENO, &c, 1) > 0) {
            switch(c) {
                case 'j': cursor_pos = (cursor_pos - 1 + NUM_STEPS) % NUM_STEPS; break; // Back
                case 'k': cursor_pos = (cursor_pos + 1) % NUM_STEPS; break;             // Forward
                case 'i': cursor_track = (cursor_track - 1 + NUM_TRACKS) % NUM_TRACKS; break; // Track up
                case 'm': cursor_track = (cursor_track + 1) % NUM_TRACKS; break;              // Track down
                case ' ': toggle_track_step(cursor_track, cursor_pos); break;
                case 'a': toggle_track_step(TRACK_KICK, cursor_pos); break;
                case 's': toggle_track_step(TRACK_SNARE, cursor_pos); break;
                case 'd': toggle_track_step(TRACK_HIHAT, cursor_pos); break;
                case 'f': toggle_track_step(TRACK_TOM, cursor_pos); break;
                case 'l': atomic_store(&playing, !atomic_load(&playing)); break;         // Play/Pause
                case ';': clear_track_step(cursor_track, cursor_pos); break;            // Clear cell
                case 'q': atomic_store(&running, 0); break;                             // Quit
            }
        }
        usleep(30000);
    }

    pthread_join(audio_thread, NULL);
    printf("\n\rExiting PUNCH.\n\r");
    return 0;
}
