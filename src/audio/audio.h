#pragma once

#include "../core/types.h"
#include "../platform/platform.h"

constexpr u32 AUDIO_MAX_SFX = 24;
constexpr u32 AUDIO_MAX_INSTRUMENTS = 16;
constexpr u32 AUDIO_MAX_TRACKS = 8;
constexpr u32 AUDIO_MAX_TRACK_CHANNELS = 4;
constexpr u32 AUDIO_MAX_NOTES_PER_CHANNEL = 128;
constexpr u32 AUDIO_MAX_VOICES = 24;
constexpr i32 AUDIO_SAMPLE_RATE = 44100;

enum WaveType : u8 {
    WAVE_SINE = 0,
    WAVE_TRIANGLE,
    WAVE_SQUARE,
    WAVE_SAW,
    WAVE_NOISE
};

struct SfxPreset {
    char name[32]{};
    WaveType wave = WAVE_SINE;
    f32 freq_start = 220.0f;
    f32 freq_end = 220.0f;
    f32 noise_mix = 0.0f;
    f32 filter_cutoff = 4000.0f;
    f32 vibrato_rate = 0.0f;
    f32 vibrato_depth = 0.0f;
    f32 attack = 0.005f;
    f32 decay = 0.08f;
    f32 sustain = 0.0f;
    f32 release = 0.04f;
    f32 gain = 0.25f;
};

struct SynthInstrument {
    char name[32]{};
    WaveType wave = WAVE_TRIANGLE;
    f32 filter_cutoff = 2500.0f;
    f32 attack = 0.02f;
    f32 decay = 0.12f;
    f32 sustain = 0.55f;
    f32 release = 0.15f;
    f32 gain = 0.16f;
};

struct MusicNote {
    f32 freq = 0.0f;     // 0.0 = pausa ("-" ou "R")
    f32 duration = 1.0f; // Em batidas (beats)
};

struct MusicChannel {
    i32 instrument_idx = 0;
    MusicNote notes[AUDIO_MAX_NOTES_PER_CHANNEL]{};
    u32 note_count = 0;
};

struct MusicTrack {
    char name[32]{};
    f32 tempo_bpm = 96.0f;
    bool loop = true;
    MusicChannel channels[AUDIO_MAX_TRACK_CHANNELS]{};
    u32 channel_count = 0;
};

enum EnvStage : u8 {
    ENV_OFF = 0,
    ENV_ATTACK,
    ENV_DECAY,
    ENV_SUSTAIN,
    ENV_RELEASE
};

struct SynthVoice {
    bool active = false;
    bool is_music = false;
    WaveType wave = WAVE_SINE;
    f32 phase = 0.0f;
    f32 freq_start = 220.0f;
    f32 freq_end = 220.0f;
    f32 noise_mix = 0.0f;
    f32 filter_cutoff = 4000.0f;
    f32 filter_state = 0.0f;
    f32 vibrato_rate = 0.0f;
    f32 vibrato_depth = 0.0f;
    f32 pan = 0.0f; // -1.0 esquerda .. +1.0 direita

    f32 attack = 0.01f;
    f32 decay = 0.08f;
    f32 sustain = 0.0f;
    f32 release = 0.04f;
    f32 gain = 0.25f;

    EnvStage stage = ENV_OFF;
    f32 env_level = 0.0f;
    f32 elapsed = 0.0f;
    f32 total_duration = 0.15f;
    u32 rng_state = 0x12345678u;
};

struct AudioStats {
    u32 active_sfx_voices = 0;
    u32 active_music_voices = 0;
    f32 peak_level = 0.0f;
    u64 samples_mixed_total = 0;
    i32 current_measure = 1;
    f32 current_beat = 0.0f;
};

struct AudioSystem {
    bool initialized = false;
    bool muted = false;
    f32 master_volume = 0.85f;
    i32 sample_rate = AUDIO_SAMPLE_RATE;

    SfxPreset sfx_presets[AUDIO_MAX_SFX]{};
    u32 sfx_count = 0;

    SynthInstrument instruments[AUDIO_MAX_INSTRUMENTS]{};
    u32 instrument_count = 0;

    MusicTrack tracks[AUDIO_MAX_TRACKS]{};
    u32 track_count = 0;

    // Estado do sequenciador de musica
    i32 active_track = -1;
    bool music_playing = false;
    f32 beat_accum = 0.0f;
    u32 ch_note_idx[AUDIO_MAX_TRACK_CHANNELS]{};
    f32 ch_note_rem_beats[AUDIO_MAX_TRACK_CHANNELS]{};
    i32 ch_voice_idx[AUDIO_MAX_TRACK_CHANNELS]{};

    SynthVoice voices[AUDIO_MAX_VOICES]{};
    u32 rng_seed = 0x9E3779B9u;

    PlatformAudio* device = nullptr;
    AudioStats stats{};
};

bool audio_init(Arena* arena, AudioSystem* audio, bool open_device = true);
void audio_shutdown(AudioSystem* audio);

bool audio_load_from_str(AudioSystem* audio, Str source);
bool audio_load_from_file(Arena* scratch, AudioSystem* audio, const char* path);

f32  audio_note_to_freq(Str note_name);
i32  audio_find_sfx(const AudioSystem* audio, const char* name);
i32  audio_find_track(const AudioSystem* audio, const char* name);

bool audio_play_sfx(AudioSystem* audio, const char* name, f32 volume_scale = 1.0f, f32 pitch_scale = 1.0f, f32 pan = 0.0f);
bool audio_play_music(AudioSystem* audio, const char* track_name);
void audio_stop_music(AudioSystem* audio);

// Sintetiza um bloco de amostras estereo (interleaved L/R 16-bit) deterministico
void audio_mix_stereo_i16(AudioSystem* audio, i16* dst, i32 frames);
void audio_update(AudioSystem* audio, f32 dt);

const char* audio_active_track_name(const AudioSystem* audio);
bool audio_save_wav(const char* path, const i16* stereo_samples, i32 frames, i32 sample_rate = AUDIO_SAMPLE_RATE);
