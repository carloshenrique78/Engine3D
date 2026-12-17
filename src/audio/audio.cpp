#include "audio.h"
#include "../core/parser.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>

constexpr f32 AUDIO_PI = 3.14159265358979323846f;

static void copy_name_buf(char* dst, size_t dst_sz, Str s) {
    size_t n = s.len < dst_sz - 1 ? s.len : dst_sz - 1;
    if (n > 0 && s.data) std::memcpy(dst, s.data, n);
    dst[n] = '\0';
}

static f32 clamp_audio(f32 v, f32 lo, f32 hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static WaveType parse_wave_type(Str s) {
    if (str_eq_lit(s, "sine"))     return WAVE_SINE;
    if (str_eq_lit(s, "triangle")) return WAVE_TRIANGLE;
    if (str_eq_lit(s, "square"))   return WAVE_SQUARE;
    if (str_eq_lit(s, "saw"))      return WAVE_SAW;
    if (str_eq_lit(s, "noise"))    return WAVE_NOISE;
    return WAVE_SINE;
}

f32 audio_note_to_freq(Str note_name) {
    if (!note_name.data || note_name.len == 0) return 0.0f;
    if (note_name.data[0] == '-' || note_name.data[0] == 'R' || note_name.data[0] == 'r') {
        return 0.0f;
    }

    char c = note_name.data[0];
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));

    i32 semitone = 0;
    switch (c) {
        case 'C': semitone = 0; break;
        case 'D': semitone = 2; break;
        case 'E': semitone = 4; break;
        case 'F': semitone = 5; break;
        case 'G': semitone = 7; break;
        case 'A': semitone = 9; break;
        case 'B': semitone = 11; break;
        default:  return 0.0f;
    }

    size_t idx = 1;
    if (idx < note_name.len) {
        if (note_name.data[idx] == '#') {
            semitone += 1;
            idx++;
        } else if (note_name.data[idx] == 'b' || note_name.data[idx] == 'B') {
            semitone -= 1;
            idx++;
        }
    }

    i32 octave = 4;
    if (idx < note_name.len && note_name.data[idx] >= '0' && note_name.data[idx] <= '8') {
        octave = note_name.data[idx] - '0';
    }

    i32 midi = (octave + 1) * 12 + semitone;
    return 440.0f * std::pow(2.0f, static_cast<f32>(midi - 69) / 12.0f);
}

static i32 find_instrument_idx(const AudioSystem* audio, Str name) {
    for (u32 i = 0; i < audio->instrument_count; ++i) {
        if (str_eq_lit(name, audio->instruments[i].name)) return static_cast<i32>(i);
    }
    return 0;
}

i32 audio_find_sfx(const AudioSystem* audio, const char* name) {
    if (!audio || !name) return -1;
    for (u32 i = 0; i < audio->sfx_count; ++i) {
        if (std::strcmp(audio->sfx_presets[i].name, name) == 0) return static_cast<i32>(i);
    }
    return -1;
}

i32 audio_find_track(const AudioSystem* audio, const char* name) {
    if (!audio || !name) return -1;
    for (u32 i = 0; i < audio->track_count; ++i) {
        if (std::strcmp(audio->tracks[i].name, name) == 0) return static_cast<i32>(i);
    }
    return -1;
}

bool audio_init(Arena* arena, AudioSystem* audio, bool open_device) {
    if (!audio) return false;
    *audio = AudioSystem{};
    audio->initialized = true;
    audio->sample_rate = AUDIO_SAMPLE_RATE;

    // Instrumento padrao de seguranca
    SynthInstrument def{};
    std::strcpy(def.name, "default");
    audio->instruments[0] = def;
    audio->instrument_count = 1;

    for (u32 c = 0; c < AUDIO_MAX_TRACK_CHANNELS; ++c) {
        audio->ch_voice_idx[c] = -1;
    }

    if (open_device && arena) {
        // 4 buffers de 1024 frames estereo (~93ms total a 44100Hz)
        audio->device = platform_audio_open(arena, AUDIO_SAMPLE_RATE, 2, 1024, 4);
    }
    return true;
}

void audio_shutdown(AudioSystem* audio) {
    if (!audio) return;
    if (audio->device) {
        platform_audio_close(audio->device);
        audio->device = nullptr;
    }
    audio->initialized = false;
}

static bool parse_sfx_block(Lexer* lex, SfxPreset* out_sfx) {
    Str name{};
    if (!lexer_read_str(lex, &name)) return false;
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;

    SfxPreset sfx{};
    copy_name_buf(sfx.name, sizeof(sfx.name), name);

    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "wave")) {
            Token w = lexer_next(lex);
            sfx.wave = parse_wave_type(w.text);
        } else if (str_eq_lit(k.text, "freq_start"))    lexer_read_f32(lex, &sfx.freq_start);
        else if (str_eq_lit(k.text, "freq_end"))      lexer_read_f32(lex, &sfx.freq_end);
        else if (str_eq_lit(k.text, "noise_mix"))     lexer_read_f32(lex, &sfx.noise_mix);
        else if (str_eq_lit(k.text, "filter_cutoff")) lexer_read_f32(lex, &sfx.filter_cutoff);
        else if (str_eq_lit(k.text, "vibrato_rate"))  lexer_read_f32(lex, &sfx.vibrato_rate);
        else if (str_eq_lit(k.text, "vibrato_depth")) lexer_read_f32(lex, &sfx.vibrato_depth);
        else if (str_eq_lit(k.text, "attack"))        lexer_read_f32(lex, &sfx.attack);
        else if (str_eq_lit(k.text, "decay"))         lexer_read_f32(lex, &sfx.decay);
        else if (str_eq_lit(k.text, "sustain"))       lexer_read_f32(lex, &sfx.sustain);
        else if (str_eq_lit(k.text, "release"))       lexer_read_f32(lex, &sfx.release);
        else if (str_eq_lit(k.text, "gain"))          lexer_read_f32(lex, &sfx.gain);
    }

    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out_sfx = sfx;
    return true;
}

static bool parse_instrument_block(Lexer* lex, SynthInstrument* out_inst) {
    Str name{};
    if (!lexer_read_str(lex, &name)) return false;
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;

    SynthInstrument inst{};
    copy_name_buf(inst.name, sizeof(inst.name), name);

    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "wave")) {
            Token w = lexer_next(lex);
            inst.wave = parse_wave_type(w.text);
        } else if (str_eq_lit(k.text, "filter_cutoff")) lexer_read_f32(lex, &inst.filter_cutoff);
        else if (str_eq_lit(k.text, "attack"))        lexer_read_f32(lex, &inst.attack);
        else if (str_eq_lit(k.text, "decay"))         lexer_read_f32(lex, &inst.decay);
        else if (str_eq_lit(k.text, "sustain"))       lexer_read_f32(lex, &inst.sustain);
        else if (str_eq_lit(k.text, "release"))       lexer_read_f32(lex, &inst.release);
        else if (str_eq_lit(k.text, "gain"))          lexer_read_f32(lex, &inst.gain);
    }

    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out_inst = inst;
    return true;
}

static bool parse_track_block(AudioSystem* audio, Lexer* lex, MusicTrack* out_track) {
    Str name{};
    if (!lexer_read_str(lex, &name)) return false;
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;

    MusicTrack tr{};
    copy_name_buf(tr.name, sizeof(tr.name), name);

    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "tempo")) {
            lexer_read_f32(lex, &tr.tempo_bpm);
        } else if (str_eq_lit(k.text, "loop")) {
            i32 lp = 1;
            if (lexer_read_i32(lex, &lp)) tr.loop = (lp != 0);
        } else if (str_eq_lit(k.text, "channel")) {
            if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;
            MusicChannel ch{};
            while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
                Token ck = lexer_next(lex);
                if (str_eq_lit(ck.text, "instrument")) {
                    Str iname{};
                    if (!lexer_read_str(lex, &iname)) return false;
                    ch.instrument_idx = find_instrument_idx(audio, iname);
                } else if (str_eq_lit(ck.text, "notes")) {
                    if (!lexer_expect_kind(lex, TOK_LBRACKET)) return false;
                    while (lexer_peek(lex).kind != TOK_RBRACKET && lexer_peek(lex).kind != TOK_EOF) {
                        Str note_str{};
                        f32 dur = 1.0f;
                        if (!lexer_read_str(lex, &note_str)) return false;
                        if (!lexer_read_f32(lex, &dur)) return false;
                        if (ch.note_count < AUDIO_MAX_NOTES_PER_CHANNEL) {
                            ch.notes[ch.note_count++] = MusicNote{ audio_note_to_freq(note_str), dur };
                        }
                    }
                    if (!lexer_expect_kind(lex, TOK_RBRACKET)) return false;
                }
            }
            if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
            if (tr.channel_count < AUDIO_MAX_TRACK_CHANNELS) {
                tr.channels[tr.channel_count++] = ch;
            }
        } else {
            if (lexer_peek(lex).kind == TOK_LBRACE) lexer_skip_block(lex);
        }
    }

    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out_track = tr;
    return true;
}

bool audio_load_from_str(AudioSystem* audio, Str source) {
    if (!audio || !source.data) return false;

    Lexer lex = lexer_init(source);
    while (lexer_peek(&lex).kind != TOK_EOF) {
        Token top = lexer_next(&lex);
        if (top.kind != TOK_IDENT) return false;

        if (str_eq_lit(top.text, "sfx")) {
            SfxPreset sfx{};
            if (!parse_sfx_block(&lex, &sfx)) return false;
            i32 existing = audio_find_sfx(audio, sfx.name);
            if (existing >= 0) {
                audio->sfx_presets[existing] = sfx;
            } else if (audio->sfx_count < AUDIO_MAX_SFX) {
                audio->sfx_presets[audio->sfx_count++] = sfx;
            }
        } else if (str_eq_lit(top.text, "instrument")) {
            SynthInstrument inst{};
            if (!parse_instrument_block(&lex, &inst)) return false;
            i32 existing = find_instrument_idx(audio, str_lit(inst.name));
            if (existing > 0) {
                audio->instruments[existing] = inst;
            } else if (audio->instrument_count < AUDIO_MAX_INSTRUMENTS) {
                audio->instruments[audio->instrument_count++] = inst;
            }
        } else if (str_eq_lit(top.text, "track")) {
            MusicTrack tr{};
            if (!parse_track_block(audio, &lex, &tr)) return false;
            i32 existing = audio_find_track(audio, tr.name);
            if (existing >= 0) {
                audio->tracks[existing] = tr;
            } else if (audio->track_count < AUDIO_MAX_TRACKS) {
                audio->tracks[audio->track_count++] = tr;
            }
        } else {
            if (!lexer_skip_block(&lex)) return false;
        }
    }
    return true;
}

bool audio_load_from_file(Arena* scratch, AudioSystem* audio, const char* path) {
    if (!scratch || !audio || !path) return false;
    Str src = file_read_all(scratch, path);
    if (!src.data) return false;
    return audio_load_from_str(audio, src);
}

static i32 allocate_voice(AudioSystem* audio) {
    for (u32 i = 0; i < AUDIO_MAX_VOICES; ++i) {
        if (!audio->voices[i].active) return static_cast<i32>(i);
    }
    // Reutiliza a voz de SFX mais antiga se todas estiverem ocupadas
    i32 best = 0;
    f32 max_elapsed = -1.0f;
    for (u32 i = 0; i < AUDIO_MAX_VOICES; ++i) {
        if (!audio->voices[i].is_music && audio->voices[i].elapsed > max_elapsed) {
            max_elapsed = audio->voices[i].elapsed;
            best = static_cast<i32>(i);
        }
    }
    return best;
}

bool audio_play_sfx(AudioSystem* audio, const char* name, f32 volume_scale, f32 pitch_scale, f32 pan) {
    if (!audio || !audio->initialized || !name) return false;
    i32 idx = audio_find_sfx(audio, name);
    if (idx < 0) return false;

    const SfxPreset& sfx = audio->sfx_presets[idx];
    i32 vi = allocate_voice(audio);
    if (vi < 0) return false;

    SynthVoice& v = audio->voices[vi];
    v = SynthVoice{};
    v.active = true;
    v.is_music = false;
    v.wave = sfx.wave;
    v.freq_start = sfx.freq_start * pitch_scale;
    v.freq_end = sfx.freq_end * pitch_scale;
    v.noise_mix = clamp_audio(sfx.noise_mix, 0.0f, 1.0f);
    v.filter_cutoff = sfx.filter_cutoff;
    v.vibrato_rate = sfx.vibrato_rate;
    v.vibrato_depth = sfx.vibrato_depth;
    v.pan = clamp_audio(pan, -1.0f, 1.0f);
    v.attack = std::max(0.001f, sfx.attack);
    v.decay = std::max(0.001f, sfx.decay);
    v.sustain = clamp_audio(sfx.sustain, 0.0f, 1.0f);
    v.release = std::max(0.005f, sfx.release);
    v.gain = sfx.gain * volume_scale;
    v.stage = ENV_ATTACK;
    v.total_duration = v.attack + v.decay + 0.03f;
    audio->rng_seed = audio->rng_seed * 1664525u + 1013904223u;
    v.rng_state = audio->rng_seed | 1u;
    return true;
}

static void trigger_music_channel_note(AudioSystem* audio, const MusicTrack& tr, u32 ch_idx) {
    const MusicChannel& ch = tr.channels[ch_idx];
    if (ch.note_count == 0) return;

    u32 ni = audio->ch_note_idx[ch_idx] % ch.note_count;
    const MusicNote& note = ch.notes[ni];
    f32 sec_per_beat = 60.0f / std::max(20.0f, tr.tempo_bpm);
    audio->ch_note_rem_beats[ch_idx] = std::max(0.05f, note.duration);

    // Libera voz anterior do canal se ainda estiver tocando
    i32 prev_vi = audio->ch_voice_idx[ch_idx];
    if (prev_vi >= 0 && prev_vi < static_cast<i32>(AUDIO_MAX_VOICES) && audio->voices[prev_vi].active) {
        audio->voices[prev_vi].stage = ENV_RELEASE;
    }

    if (note.freq <= 1.0f) {
        audio->ch_voice_idx[ch_idx] = -1;
        return;
    }

    const SynthInstrument& inst = audio->instruments[
        (ch.instrument_idx >= 0 && ch.instrument_idx < static_cast<i32>(audio->instrument_count))
            ? ch.instrument_idx : 0
    ];

    i32 vi = allocate_voice(audio);
    if (vi < 0) return;

    SynthVoice& v = audio->voices[vi];
    v = SynthVoice{};
    v.active = true;
    v.is_music = true;
    v.wave = inst.wave;
    v.freq_start = note.freq;
    v.freq_end = note.freq;
    v.filter_cutoff = inst.filter_cutoff;
    v.attack = std::max(0.002f, inst.attack);
    v.decay = std::max(0.005f, inst.decay);
    v.sustain = clamp_audio(inst.sustain, 0.0f, 1.0f);
    v.release = std::max(0.010f, inst.release);
    v.gain = inst.gain;
    v.stage = ENV_ATTACK;
    v.total_duration = std::max(0.04f, note.duration * sec_per_beat * 0.88f);
    v.pan = (ch_idx == 1) ? -0.18f : ((ch_idx == 2) ? 0.18f : 0.0f);
    audio->ch_voice_idx[ch_idx] = vi;
}

bool audio_play_music(AudioSystem* audio, const char* track_name) {
    if (!audio || !audio->initialized || !track_name) return false;
    i32 idx = audio_find_track(audio, track_name);
    if (idx < 0) return false;

    if (audio->active_track == idx && audio->music_playing) return true;

    audio_stop_music(audio);
    audio->active_track = idx;
    audio->music_playing = true;
    audio->beat_accum = 0.0f;

    const MusicTrack& tr = audio->tracks[idx];
    for (u32 c = 0; c < tr.channel_count && c < AUDIO_MAX_TRACK_CHANNELS; ++c) {
        audio->ch_note_idx[c] = 0;
        trigger_music_channel_note(audio, tr, c);
    }
    return true;
}

void audio_stop_music(AudioSystem* audio) {
    if (!audio) return;
    audio->music_playing = false;
    for (u32 i = 0; i < AUDIO_MAX_VOICES; ++i) {
        if (audio->voices[i].active && audio->voices[i].is_music) {
            audio->voices[i].stage = ENV_RELEASE;
        }
    }
    for (u32 c = 0; c < AUDIO_MAX_TRACK_CHANNELS; ++c) {
        audio->ch_voice_idx[c] = -1;
    }
}

static f32 sample_oscillator(WaveType wave, f32 phase) {
    f32 p = phase - std::floor(phase);
    switch (wave) {
        case WAVE_SINE:
            return std::sin(p * AUDIO_PI * 2.0f);
        case WAVE_TRIANGLE:
            return 1.0f - 4.0f * std::fabs(p - 0.5f);
        case WAVE_SQUARE:
            return (p < 0.5f) ? 0.85f : -0.85f;
        case WAVE_SAW:
            return 2.0f * p - 1.0f;
        default:
            return 0.0f;
    }
}

static f32 next_white_noise(u32* state) {
    u32 x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return (static_cast<f32>(x & 0xFFFFu) / 32767.5f) - 1.0f;
}

void audio_mix_stereo_i16(AudioSystem* audio, i16* dst, i32 frames) {
    if (!dst || frames <= 0) return;
    if (!audio || !audio->initialized) {
        std::memset(dst, 0, static_cast<size_t>(frames) * 2 * sizeof(i16));
        return;
    }

    f32 sr = static_cast<f32>(std::max(8000, audio->sample_rate));
    f32 dt = 1.0f / sr;
    f32 peak = 0.0f;

    for (i32 f = 0; f < frames; ++f) {
        // Avanca sequenciador de partitura em texto
        if (audio->music_playing && audio->active_track >= 0 &&
            audio->active_track < static_cast<i32>(audio->track_count)) {
            const MusicTrack& tr = audio->tracks[audio->active_track];
            f32 beats_per_sec = std::max(20.0f, tr.tempo_bpm) / 60.0f;
            f32 d_beats = beats_per_sec * dt;
            audio->beat_accum += d_beats;

            bool any_channel_active = false;
            for (u32 c = 0; c < tr.channel_count && c < AUDIO_MAX_TRACK_CHANNELS; ++c) {
                const MusicChannel& ch = tr.channels[c];
                if (ch.note_count == 0) continue;
                audio->ch_note_rem_beats[c] -= d_beats;
                if (audio->ch_note_rem_beats[c] <= 0.0f) {
                    audio->ch_note_idx[c]++;
                    if (audio->ch_note_idx[c] >= ch.note_count) {
                        if (tr.loop) {
                            audio->ch_note_idx[c] = 0;
                            trigger_music_channel_note(audio, tr, c);
                            any_channel_active = true;
                        }
                    } else {
                        trigger_music_channel_note(audio, tr, c);
                        any_channel_active = true;
                    }
                } else {
                    any_channel_active = true;
                }
            }
            if (!any_channel_active && !tr.loop) {
                audio->music_playing = false;
            }
        }

        f32 mix_l = 0.0f;
        f32 mix_r = 0.0f;

        for (u32 vi = 0; vi < AUDIO_MAX_VOICES; ++vi) {
            SynthVoice& v = audio->voices[vi];
            if (!v.active) continue;

            v.elapsed += dt;

            // Envoltorio ADSR
            switch (v.stage) {
                case ENV_ATTACK:
                    v.env_level += dt / v.attack;
                    if (v.env_level >= 1.0f) {
                        v.env_level = 1.0f;
                        v.stage = ENV_DECAY;
                    }
                    break;
                case ENV_DECAY:
                    v.env_level -= (1.0f - v.sustain) * (dt / v.decay);
                    if (v.env_level <= v.sustain) {
                        v.env_level = v.sustain;
                        v.stage = ENV_SUSTAIN;
                    }
                    break;
                case ENV_SUSTAIN:
                    if (v.elapsed >= v.total_duration) {
                        v.stage = ENV_RELEASE;
                    }
                    break;
                case ENV_RELEASE:
                    v.env_level -= dt / v.release;
                    if (v.env_level <= 0.0001f) {
                        v.env_level = 0.0f;
                        v.active = false;
                        continue;
                    }
                    break;
                default:
                    v.active = false;
                    continue;
            }

            f32 t_norm = clamp_audio(v.elapsed / std::max(0.001f, v.total_duration), 0.0f, 1.0f);
            f32 freq = v.freq_start + (v.freq_end - v.freq_start) * t_norm;
            if (v.vibrato_rate > 0.0f && v.vibrato_depth > 0.0f) {
                freq += std::sin(v.elapsed * v.vibrato_rate * AUDIO_PI * 2.0f) * v.vibrato_depth;
            }
            if (freq < 10.0f) freq = 10.0f;

            v.phase += freq * dt;
            if (v.phase >= 1000.0f) v.phase -= std::floor(v.phase);

            f32 osc = (v.wave == WAVE_NOISE) ? next_white_noise(&v.rng_state) : sample_oscillator(v.wave, v.phase);
            if (v.noise_mix > 0.0f && v.wave != WAVE_NOISE) {
                f32 nz = next_white_noise(&v.rng_state);
                osc = osc * (1.0f - v.noise_mix) + nz * v.noise_mix;
            }

            // Filtro passa-baixa de 1 polo para suavizar harmonicos
            f32 rc = 1.0f / (2.0f * AUDIO_PI * std::max(60.0f, v.filter_cutoff));
            f32 alpha = dt / (rc + dt);
            v.filter_state += alpha * (osc - v.filter_state);

            f32 amp = v.filter_state * v.env_level * v.gain;
            f32 gain_l = 0.5f * (1.0f - v.pan);
            f32 gain_r = 0.5f * (1.0f + v.pan);
            mix_l += amp * gain_l * 1.4f;
            mix_r += amp * gain_r * 1.4f;
        }

        if (audio->muted) {
            mix_l = 0.0f;
            mix_r = 0.0f;
        } else {
            mix_l *= audio->master_volume;
            mix_r *= audio->master_volume;
        }

        // Soft-clipping suave para evitar distorcao digital
        mix_l = std::tanh(mix_l);
        mix_r = std::tanh(mix_r);

        f32 abs_max = std::max(std::fabs(mix_l), std::fabs(mix_r));
        if (abs_max > peak) peak = abs_max;

        dst[f * 2 + 0] = static_cast<i16>(clamp_audio(mix_l, -1.0f, 1.0f) * 32760.0f);
        dst[f * 2 + 1] = static_cast<i16>(clamp_audio(mix_r, -1.0f, 1.0f) * 32760.0f);
    }

    u32 sfx_v = 0, mus_v = 0;
    for (u32 i = 0; i < AUDIO_MAX_VOICES; ++i) {
        if (audio->voices[i].active) {
            if (audio->voices[i].is_music) mus_v++;
            else sfx_v++;
        }
    }
    audio->stats.active_sfx_voices = sfx_v;
    audio->stats.active_music_voices = mus_v;
    audio->stats.peak_level = peak;
    audio->stats.samples_mixed_total += static_cast<u64>(frames);
    audio->stats.current_measure = static_cast<i32>(audio->beat_accum / 4.0f) + 1;
    audio->stats.current_beat = std::fmod(audio->beat_accum, 4.0f) + 1.0f;
}

static void win32_audio_fill_cb(i16* dst, i32 frames, void* user) {
    audio_mix_stereo_i16(static_cast<AudioSystem*>(user), dst, frames);
}

void audio_update(AudioSystem* audio, f32 dt) {
    (void)dt;
    if (!audio || !audio->initialized) return;
    if (audio->device) {
        platform_audio_pump(audio->device, win32_audio_fill_cb, audio);
    }
}

const char* audio_active_track_name(const AudioSystem* audio) {
    if (!audio || !audio->music_playing || audio->active_track < 0 ||
        audio->active_track >= static_cast<i32>(audio->track_count)) {
        return "NENHUMA";
    }
    return audio->tracks[audio->active_track].name;
}

bool audio_save_wav(const char* path, const i16* stereo_samples, i32 frames, i32 sample_rate) {
    if (!path || !stereo_samples || frames <= 0 || sample_rate <= 0) return false;
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;

    u32 data_bytes = static_cast<u32>(frames) * 2u * sizeof(i16);
    u32 riff_size = 36u + data_bytes;
    u16 audio_fmt = 1; // PCM
    u16 num_channels = 2;
    u32 sr = static_cast<u32>(sample_rate);
    u32 byte_rate = sr * 4u;
    u16 block_align = 4;
    u16 bits_per_sample = 16;
    u32 fmt_chunk_size = 16;

    std::fwrite("RIFF", 1, 4, f);
    std::fwrite(&riff_size, 4, 1, f);
    std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f);
    std::fwrite(&fmt_chunk_size, 4, 1, f);
    std::fwrite(&audio_fmt, 2, 1, f);
    std::fwrite(&num_channels, 2, 1, f);
    std::fwrite(&sr, 4, 1, f);
    std::fwrite(&byte_rate, 4, 1, f);
    std::fwrite(&block_align, 2, 1, f);
    std::fwrite(&bits_per_sample, 2, 1, f);
    std::fwrite("data", 1, 4, f);
    std::fwrite(&data_bytes, 4, 1, f);
    std::fwrite(stereo_samples, sizeof(i16), static_cast<size_t>(frames) * 2, f);

    std::fclose(f);
    return true;
}
