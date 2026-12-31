// Ton (Meilenstein 6): alle WAV lesen und dekodieren, IMA-ADPCM gegen einen fremden Dekoder, Mischer ohne Gerät,
// Streaming gegen ganz dekodierte Töne, Tontabelle aus sound/sfxdefs.sct, Musik- und Sprachdateien.
// Stand der Zahlen: docs/module-ton.md.
#include "platform/os.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "assets/dialog.h"
#include "assets/game_data.h"
#include "assets/script.h"
#include "audio/audio_device.h"
#include "audio/mixer.h"
#include "audio/sound_table.h"
#include "audio/wave.h"
#include "check.h"
#include "core/file.h"
#include "game/settings.h"
#include "platform/args.h"
#include "platform/clock.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

std::string rel_of(const GameData& data, const std::string& full) {
    std::string base = data.path("") + "/";
    std::string rel = full.substr(base.size());
    for (char& c : rel) c = c == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(c)));
    return rel;
}

uint32_t fnv1a(const int16_t* s, size_t count) {
    uint32_t h = 0x811c9dc5u;
    const uint8_t* b = reinterpret_cast<const uint8_t*>(s);
    for (size_t i = 0; i < count * 2; ++i) {
        h ^= b[i];
        h *= 0x01000193u;
    }
    return h;
}

std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

std::shared_ptr<const SoundClip> make_clip(uint32_t rate, uint16_t channels, std::vector<int16_t> samples) {
    auto c = std::make_shared<SoundClip>();
    c->rate = rate;
    c->channels = channels;
    c->samples = std::move(samples);
    return c;
}

std::vector<int16_t> render(Mixer& m, size_t frames) {
    std::vector<int16_t> out(frames * 2);
    m.render(out.data(), frames);
    return out;
}

}  // namespace

// Alle 3.231 WAV: lesbar, ganz dekodierbar, Zählung der Formate und Blöcke.
// Russian GOG release: one speech file was written without the two lengths in its header.
SILVER_TEST(audio_wav_unfinished_header) {
    const unsigned char bytes[] = {'R',  'I',  'F', 'F', 0,    0,    0, 0, 'W', 'A', 'V', 'E',  // RIFF length 0
                                   'f',  'm',  't', ' ', 16,   0,    0, 0, 1,   0,   1,   0,    // PCM, mono
                                   0x22, 0x56, 0,   0,   0x44, 0xac, 0, 0, 2,   0,   16,  0,    // 22050 Hz, 16 bit
                                   'd',  'a',  't', 'a', 0,    0,    0, 0,                      // data length 0
                                   1,    0,    2,   0,   3,    0};
    const WaveInfo w = WaveInfo::parse({bytes, sizeof(bytes)});
    check(w.frames == 3 && w.data.size == 6, "samples up to the end of the file");
}

SILVER_TEST_DATA(audio_wav_all) {
    GameData data(game_dir);
    const std::vector<std::string> files = data.find("wav");
    std::map<std::string, size_t> formats, chunk_orders;
    size_t ok = 0, in_sound = 0, in_levels = 0, ima = 0, pcm = 0, fact_less = 0, fact_equal = 0, fact_more = 0,
           no_fact = 0, with_loops = 0, smpl = 0, stream_checked = 0, stream_ok = 0;
    double total = 0, longest = 0, music_total = 0;
    std::string longest_name;
    std::vector<int16_t> pcm_buf, part;
    for (size_t fi = 0; fi < files.size(); ++fi) {
        const std::string rel = rel_of(data, files[fi]);
        try {
            MappedFile mf(files[fi]);
            WaveInfo info = WaveInfo::parse(mf.view());
            const WaveFormat& f = info.format;
            ++formats[fmt("%s %u Bit %s %u Hz", f.codec == WaveCodec::Pcm ? "PCM" : "IMA-ADPCM", f.bits,
                          f.channels == 1 ? "mono" : "stereo", f.rate)];
            std::string order;
            for (const std::string& c : info.chunks) order += (order.empty() ? "" : " ") + c;
            ++chunk_orders[order];
            (f.codec == WaveCodec::Pcm ? pcm : ima)++;
            if (f.codec == WaveCodec::ImaAdpcm) {
                if (!info.has_fact)
                    ++no_fact;
                else if (info.fact_frames < info.block_frames)
                    ++fact_less;
                else if (info.fact_frames == info.block_frames)
                    ++fact_equal;
                else
                    ++fact_more;
            }
            if (std::find(info.chunks.begin(), info.chunks.end(), "smpl") != info.chunks.end()) ++smpl;
            if (!info.loops.empty()) ++with_loops;
            (rel.compare(0, 6, "sound/") == 0 ? in_sound : in_levels)++;

            WaveDecoder dec(info);
            pcm_buf.resize(size_t(dec.frames()) * dec.channels());
            const size_t got = dec.read(pcm_buf.data(), dec.frames());
            if (got != dec.frames()) throw std::runtime_error("weniger dekodiert als angegeben");
            ++ok;
            total += info.seconds();
            if (info.seconds() > longest) {
                longest = info.seconds();
                longest_name = rel;
            }
            if (f.channels == 2 && f.rate == 44100) music_total += info.seconds();

            // Jede 25. Datei und alle großen: in ungeraden Stücken lesen und mit einem Sprung prüfen.
            if (fi % 25 == 0 || info.seconds() > 60) {
                ++stream_checked;
                WaveDecoder s(info);
                part.assign(pcm_buf.size(), 0);
                size_t at = 0, piece = 1;
                while (size_t n = s.read(part.data() + at * s.channels(), (std::min)(piece, s.frames() - at))) {
                    at += n;
                    piece = piece * 3 % 5003 + 1;
                }
                bool same = at == dec.frames() && part == pcm_buf;
                const uint32_t mid = dec.frames() / 3;
                s.seek(mid);
                int16_t one[2] = {};
                if (s.read(one, 1) == 1)
                    for (uint16_t c = 0; c < s.channels(); ++c)
                        same = same && one[c] == pcm_buf[size_t(mid) * s.channels() + c];
                if (same)
                    ++stream_ok;
                else
                    check(false, rel + ": stückweises Lesen weicht ab");
            }
        } catch (const std::exception& e) {
            check(false, rel + ": " + e.what());
        }
    }
    for (const auto& kv : formats) std::printf("     %5zu  %s\n", kv.second, kv.first.c_str());
    for (const auto& kv : chunk_orders) std::printf("     %5zu  Blöcke %s\n", kv.second, kv.first.c_str());
    std::printf("     zusammen %.0f s, davon Stereo 44100 Hz %.0f s; längste %s %.1f s\n", total, music_total,
                longest_name.c_str(), longest);
    std::printf(
        "     IMA: fact kleiner als die Blöcke %zu, gleich %zu, größer %zu, ohne fact %zu; smpl %zu, mit Schleife "
        "%zu\n",
        fact_less, fact_equal, fact_more, no_fact, smpl, with_loops);
    check(files.size() == 3231, fmt("3.231 WAV gefunden (%zu)", files.size()));
    check(in_sound == 1032 && in_levels == 2199,
          fmt("1.032 unter sound/, 2.199 in Raumordnern (%zu, %zu)", in_sound, in_levels));
    check(ok == files.size(), fmt("alle WAV dekodierbar (%zu von %zu)", ok, files.size()));
    check(ima == 3186 && pcm == 45, fmt("3.186 IMA-ADPCM, 45 PCM (%zu, %zu)", ima, pcm));
    check(formats.size() == 8, fmt("8 Formate (%zu)", formats.size()));
    check(fact_more == 0 && no_fact == 0, "jede IMA-Datei hat fact, nie größer als die Blöcke");
    check(stream_checked > 100 && stream_ok == stream_checked,
          fmt("stückweises Lesen und Springen gleich ganzem Dekodieren (%zu von %zu)", stream_ok, stream_checked));
}

// IMA-ADPCM: ein Block von Hand nachgerechnet, dann echte Dateien gegen CPython audioop.adpcm2lin (fremder
// Dekoder, einmalig mit uv run --python 3.12 gerechnet, Werte unten). Prüfsumme FNV-1a über die s16-Proben.
SILVER_TEST_DATA(audio_ima_reference) {
    // Mono, Start 0, Index 0 (Schritt 7). Halbbyte 7: 7>>3 + 7>>2 + 7>>1 + 7 = 11, Index 0+8 = 8 (Schritt 16).
    // Halbbyte 0xf: 16>>3 + 16>>2 + 16>>1 + 16 = 30 abziehen: 11 - 30 = -19, Index 8+8 = 16 (Schritt 34).
    // Halbbyte 0: 34>>3 = 4: -15, Index 15. Halbbyte 8: 31>>3 = 3 abziehen: -18, Index 14.
    const uint8_t block[] = {0, 0, 0, 0, 0xf7, 0x80};
    int16_t out[5] = {};
    const size_t n = decode_ima_block({block, sizeof(block)}, 1, out, 5);
    check(n == 5 && out[0] == 0 && out[1] == 11 && out[2] == -19 && out[3] == -15 && out[4] == -18,
          fmt("IMA von Hand: 0 11 -19 -15 -18 (%d %d %d %d %d)", out[0], out[1], out[2], out[3], out[4]));

    GameData data(game_dir);
    struct Ref {
        const char* rel;
        uint16_t channels;
        uint32_t rate, frames, hash;
    };
    const Ref refs[] = {
        {"sound/hoot.wav", 1, 22050, 21535, 0x965c3a85u},
        {"sound/march.wav", 2, 22050, 44010, 0x5744a598u},
        {"sound/hgull3.wav", 1, 11025, 58234, 0xbb69857du},
        {"levels/gno/entrance/proobv7.wav", 1, 44100, 2094394, 0xbc361829u},
        {"sound/gno.wav", 2, 44100, 3896576, 0x30c3aa9au},
    };
    for (const Ref& r : refs) {
        const std::vector<uint8_t> bytes = read_file(data.path(r.rel));
        auto clip = decode_wave(view(bytes));
        const uint32_t h = fnv1a(clip->samples.data(), clip->samples.size());
        check(clip->channels == r.channels && clip->rate == r.rate && clip->frames() == r.frames && h == r.hash,
              fmt("%s gleich audioop (%u Kanäle, %u Hz, %zu Punkte, 0x%08x)", r.rel, clip->channels, clip->rate,
                  clip->frames(), h));
    }
}

// Aufnahme (app/showcase.cpp): ohne Ausgabe und ohne Faden darf nichts außer dem Aufrufer den Mischer ziehen.
SILVER_TEST_DATA(audio_offline) {
    const GameData data(game_dir);
    AudioDevice device(data, Mixer::kDefaultRate, AudioTarget::Offline);
    const SoundHandle h = device.play("sound/hoot.wav");
    sleep_ms(1500);  // länger als der Ton
    std::vector<int16_t> out(2 * 44100);
    const bool still = device.playing(h);
    device.mixer().render(out.data(), out.size() / 2);
    check(still && std::any_of(out.begin(), out.end(), [](int16_t s) { return s != 0; }),
          "offline: der Ton wartet auf den Aufrufer und beginnt dann");
}

// Background run: no device, but the sounds still run at the pace of the clock and end.
SILVER_TEST_DATA(audio_background_is_silent) {
    const GameData data(game_dir);
    set_process_env("SILVER_BACKGROUND", "1");
    AudioDevice device(data);
    check(!device.has_output() && device.latency_seconds() == 0.0, "background: no output, no latency");
    const SoundHandle h = device.play("sound/hoot.wav");
    check(device.playing(h), "background: the sound starts");
    const double end = now_seconds() + 5.0;
    while (device.playing(h) && now_seconds() < end) sleep_ms(20);
    check(!device.playing(h), "background: the sound ends by itself");
}

// -showcase-nomusic (re-playbook 42): Musik stumm, Effekte bleiben.
SILVER_TEST_DATA(audio_showcase_nomusic) {
    const GameData data(game_dir);
    for (const bool music : {false, true}) {
        AudioDevice device(data, Mixer::kDefaultRate, AudioTarget::Offline);
        game::apply_showcase_audio(device, music);
        std::vector<int16_t> out(2 * 44100);
        auto audible = [&]() {
            device.mixer().render(out.data(), out.size() / 2);
            return std::any_of(out.begin(), out.end(), [](int16_t s) { return s != 0; });
        };
        check(device.play_music("verdante") != 0, "Musik läuft als Stimme (der Ablauf bleibt derselbe)");
        check(audible() == music, music ? "mit Musik hörbar" : "ohne Musik still");
        device.play("sound/hoot.wav");
        check(audible(), "Effekt hörbar");
    }
}

// Aufnahme über 1x: derselbe Effekt beginnt je Videobild nur einmal, Schleifen und Sprache bleiben unberührt.
SILVER_TEST(audio_once_per_frame) {
    Mixer m(44100);
    m.set_once_per_frame(true);
    const auto clip = make_clip(44100, 1, {1000, 1000});
    SoundParams speech;
    speech.category = SoundCategory::Speech;
    check(m.play(clip) != 0 && m.play(clip) == 0, "zweimal im selben Bild: einmal");
    check(m.play(clip, speech) != 0 && m.play(clip, speech) != 0, "Sprache immer");
    m.next_frame();
    check(m.play(clip) != 0, "im nächsten Bild wieder");
}

// Mischer ohne Gerät: Summe, Begrenzung, Schleife, Ende, Panorama, Kategorien, Umrechnung der Abtastrate.
SILVER_TEST(audio_mixer) {
    {
        // Anhalten (die Spiellogik steht): Effekte und Sprache bleiben an ihrer Stelle, Musik spielt weiter.
        Mixer m(44100);
        SoundParams music;
        music.category = SoundCategory::Music;
        m.play(make_clip(44100, 1, {1000, 2000}));
        m.play(make_clip(44100, 1, {10, 20}), music);
        m.set_hold(true);
        const std::vector<int16_t> held = render(m, 1);
        m.set_hold(false);
        const std::vector<int16_t> on = render(m, 2);
        check(held[0] == 10 && on[0] == 1020 && on[2] == 2000,
              "angehalten: nur Musik, danach Effekt vom Anfang weiter");
    }
    {
        Mixer m(44100);
        auto a = make_clip(44100, 1, {1000, 2000, 3000, 4000});
        auto b = make_clip(44100, 2, {100, -100, 200, -200, 300, -300, 400, -400});
        m.play(a);
        m.play(b);
        const std::vector<int16_t> out = render(m, 6);
        const std::vector<int16_t> want = {1100, 900, 2200, 1800, 3300, 2700, 4400, 3600, 0, 0, 0, 0};
        check(out == want, "zwei Töne mono und stereo: Ausgabe ist die Summe, danach Stille");
        check(m.voice_count() == 0, "ausgespielte Töne sind entfernt (Ende)");
    }
    {
        Mixer m(44100);
        auto loud = make_clip(44100, 1, {30000, -30000, 30000});
        m.play(loud);
        m.play(loud);
        const std::vector<int16_t> out = render(m, 3);
        check(out[0] == 32767 && out[1] == 32767 && out[2] == -32768 && out[4] == 32767 && m.clipped() == 6,
              fmt("Begrenzung auf 16 Bit, 6 Werte gezählt (%llu)", static_cast<unsigned long long>(m.clipped())));
    }
    {
        Mixer m(44100);
        SoundParams p;
        p.loop = true;
        const SoundHandle h = m.play(make_clip(44100, 1, {1, 2, 3}), p);
        const std::vector<int16_t> out = render(m, 7);
        bool seamless = true;
        for (size_t i = 0; i < 7; ++i) seamless = seamless && out[i * 2] == int16_t(1 + i % 3);
        check(seamless && m.playing(h), "Schleife läuft nahtlos weiter");
        m.stop(h);
        check(!m.playing(h) && m.voice_count() == 0, "stop beendet die Schleife");
    }
    {
        Mixer m(44100);
        SoundParams p;
        p.pan = -1.0f;
        m.play(make_clip(44100, 1, {1000}), p);
        p.pan = 0.5f;
        p.volume = 0.5f;
        m.play(make_clip(44100, 1, {0, 1000}), p);
        const std::vector<int16_t> out = render(m, 2);
        check(out[0] == 1000 && out[1] == 0 && out[2] == 250 && out[3] == 500,
              fmt("Panorama links und halb rechts, Lautstärke (%d %d %d %d)", out[0], out[1], out[2], out[3]));
    }
    {
        Mixer m(44100);
        SoundParams speech;
        speech.category = SoundCategory::Speech;
        SoundParams music;
        music.category = SoundCategory::Music;
        m.play(make_clip(44100, 1, {1000, 1000, 1000}));
        m.play(make_clip(44100, 1, {2000, 2000, 2000}), speech);
        m.play(make_clip(44100, 1, {4000, 4000, 4000}), music);
        m.set_category_volume(SoundCategory::Music, 0.25f);
        m.set_category_volume(SoundCategory::Speech, 0.0f);
        std::vector<int16_t> out = render(m, 1);
        check(out[0] == 2000, fmt("Kategorien: Musik 0,25, Sprache stumm (%d)", out[0]));
        m.set_master_volume(0.5f);
        out = render(m, 1);
        check(out[0] == 1000, fmt("Gesamtlautstärke 0,5 (%d)", out[0]));
        m.stop_category(SoundCategory::Music);
        check(m.voice_count() == 2, "stop_category beendet nur die Musik");
    }
    {
        // 22050 Hz in 44100 Hz: doppelt so lang, Zwischenwerte linear.
        Mixer m(44100);
        m.play(make_clip(22050, 1, {0, 1000, 2000}));
        const std::vector<int16_t> out = render(m, 8);
        check(out[0] == 0 && out[2] == 500 && out[4] == 1000 && out[6] == 1500 && out[8] == 2000 && out[10] == 2000 &&
                  out[12] == 0 && m.voice_count() == 0,
              "22050 Hz: doppelte Länge, lineare Zwischenwerte, danach Ende");
    }
    {
        // Vorspann einmal, dann zweiter Teil in Schleife, unter derselben Kennung (Musik pt1, pt2).
        const int16_t intro[] = {1, 2, 3};
        const int16_t loop[] = {7, 8};
        Mixer m(44100);
        SoundParams p;
        p.category = SoundCategory::Music;
        p.loop = true;
        const SoundHandle h = m.play(std::unique_ptr<WaveStream>(new WaveStream(encode_wav(intro, 3, 1, 44100))),
                                     std::unique_ptr<WaveStream>(new WaveStream(encode_wav(loop, 2, 1, 44100))), p);
        std::vector<int16_t> out = render(m, 4);
        const std::vector<int16_t> rest = render(m, 4);
        out.insert(out.end(), rest.begin(), rest.end());
        const int16_t want[] = {1, 2, 3, 7, 8, 7, 8, 7};
        bool same = true;
        for (size_t i = 0; i < 8; ++i) same = same && out[i * 2] == want[i];
        check(same && m.playing(h), "Vorspann 1 2 3, dann Schleife 7 8 über die Grenze zweier Aufrufe");
    }
    {
        Mixer m(44100);
        for (size_t i = 0; i < Mixer::kMaxVoices + 5; ++i) m.play(make_clip(44100, 1, std::vector<int16_t>(100, 1)));
        check(m.voice_count() == Mixer::kMaxVoices, fmt("höchstens %zu Stimmen", Mixer::kMaxVoices));
    }
}

// Streaming gegen ganz dekodierte Töne: dieselbe Datei einmal als SoundClip, einmal als WaveStream gemischt,
// mit Umrechnung der Abtastrate und Schleife über mehrere Durchläufe; Ausgabe muss gleich sein.
SILVER_TEST_DATA(audio_stream_vs_clip) {
    GameData data(game_dir);
    const char* files[] = {"sound/march.wav", "sound/hgull3.wav", "sound/hoot.wav", "sound/tback1.wav",
                           "levels/gno/entrance/proobv7.wav"};
    for (const char* rel : files) {
        const std::vector<uint8_t> bytes = read_file(data.path(rel));
        auto clip = decode_wave(view(bytes));
        // Schleife nur bei kurzen Tönen, damit mehrere Durchläufe in die Prüfung passen.
        const bool loop = clip->seconds() < 3;
        const size_t frames = size_t(44100 * (loop ? 3 * clip->seconds() + 0.5 : 2.0));
        SoundParams p;
        p.loop = loop;
        Mixer a(44100), b(44100);
        a.play(clip, p);
        b.play(std::unique_ptr<WaveStream>(new WaveStream(bytes)), p);
        std::vector<int16_t> out_a(frames * 2), out_b(frames * 2);
        // In unregelmäßigen Stücken mischen wie der Gerätefaden.
        for (size_t at = 0, piece = 333; at < frames; at += piece, piece = piece * 7 % 4999 + 17) {
            const size_t n = (std::min)(piece, frames - at);
            a.render(out_a.data() + at * 2, n);
            b.render(out_b.data() + at * 2, n);
        }
        check(out_a == out_b,
              fmt("%s: Stream gleich Clip über %zu Punkte%s", rel, frames, loop ? " mit Schleife" : ""));
    }
    // Musik streamt aus der eingeblendeten Datei.
    auto file = std::make_shared<const MappedFile>(data.path("sound/verdante.wav"));
    Mixer m(44100);
    SoundParams music;
    music.category = SoundCategory::Music;
    music.loop = true;
    const SoundHandle h = m.play(std::unique_ptr<WaveStream>(new WaveStream(file)), music);
    std::vector<int16_t> out(44100 * 2);
    long long energy = 0;
    for (int s = 0; s < 5; ++s) {
        m.render(out.data(), 44100);
        for (int16_t v : out) energy += std::abs(int(v));
    }
    check(m.playing(h) && energy > 0, "sound/verdante.wav streamt 5 s mit Ton");
}

// Tontabelle aus sound/sfxdefs.sct, Aufrufe in allen Skripten, Musik und Sprache.
SILVER_TEST_DATA(audio_sound_table) {
    GameData data(game_dir);
    const SoundTable table = load_sound_table(data);
    size_t entries = 0, variants = 0, random = 0, repeats = 0, repeat_all = 0, missing = 0, control_groups = 0,
           empty_other = 0;
    std::string odd_field2;
    std::set<std::string> names, missing_names;
    std::map<int32_t, size_t> frames_neg, volumes, modes, field2, field5;
    auto count = [&](const SoundEntry& e) {
        ++entries;
        if (e.random) ++random;
        if (e.repeat) {
            ++repeats;
            if (e.repeat == int32_t(e.variants.size())) ++repeat_all;
        }
        for (const SoundVariant& v : e.variants) {
            ++variants;
            if (v.name.empty()) {
                // Steuergruppe mit leerem Namen; belegt nur mit Bild -5.
                if (v.frame == -5)
                    ++control_groups;
                else
                    ++empty_other;
            } else {
                names.insert(sound_file(v.name));
            }
            if (v.field2 != 0) odd_field2 += v.name + " ";
            if (v.frame < 0) ++frames_neg[v.frame];
            ++volumes[v.volume];
            ++modes[v.mode];
            ++field2[v.field2];
            ++field5[v.field5];
        }
    };
    for (const SoundSet& s : table.sets)
        for (const SoundEntry& e : s.entries) count(e);
    size_t override_pairs = 0, override_bad = 0;
    for (const std::vector<SoundOverride>& list : table.overrides)
        for (const SoundOverride& o : list) {
            ++override_pairs;
            if (o.event < 0 || o.event >= table.general_events) ++override_bad;
            count(o.entry);
        }
    for (const std::string& n : names)
        if (!file_exists(data.path(n))) {
            ++missing;
            missing_names.insert(n);
        }
    auto list_of = [](const std::map<int32_t, size_t>& m) {
        std::string out;
        for (const auto& kv : m) out += fmt(" %d:%zu", kv.first, kv.second);
        return out;
    };
    std::string miss_list;
    for (const std::string& n : missing_names) miss_list += " " + n;
    std::printf(
        "     %zu Sätze, Satz 0 mit %zu Einträgen, Ersetzungslisten %zu mit %zu Paaren, Zahl %d, Spielvariablen %u %u "
        "%u\n",
        table.sets.size(), table.sets[0].entries.size(), table.overrides.size(), override_pairs, table.general_events,
        table.set_list_var, table.general_events_var, table.override_list_var);
    std::printf(
        "     zusammen %zu Einträge (%zu zufällig, %zu mit -7, davon %zu über alle Gruppen), %zu Gruppen, %zu "
        "Dateien\n",
        entries, random, repeats, repeat_all, variants, names.size());
    std::printf("     Bild negativ:%s\n     Wort 2:%s\n     Wort 3:%s\n     Wort 4:%s\n     Wort 5:%s\n",
                list_of(frames_neg).c_str(), list_of(field2).c_str(), list_of(volumes).c_str(), list_of(modes).c_str(),
                list_of(field5).c_str());
    if (!miss_list.empty()) std::printf("     fehlen:%s\n", miss_list.c_str());
    check(table.sets.size() == 85, fmt("85 Tonsätze (%zu)", table.sets.size()));
    check(table.sets[1].entries.size() == 3 && table.entry(1, 1) && table.entry(1, 1)->variants[0].name == "Dooropn2",
          "Satz 1 Ton 1 ist Dooropn2");
    check(table.entry(84, 2) && table.entry(84, 2)->variants[0].name == "telestop" && !table.entry(84, 3),
          "Satz 84: Ton 2 telestop, danach nichts");
    check(repeats == repeat_all, "-7 -n: n ist immer die Zahl der Gruppen");
    check(odd_field2 == "frogs ", "Wort 2 immer 0, nur bei frogs -1 (" + odd_field2 + ")");
    check(control_groups == 5 && empty_other == 0 && frames_neg.size() == 2 && frames_neg[-2] == 12,
          fmt("Bild -2 bei 12 Gruppen, -5 nur bei 5 Steuergruppen ohne Namen (%zu, %zu)", control_groups, empty_other));
    check(table.sets[0].entries.size() == 251 && table.general_events == 252,
          fmt("Satz 0 mit 251 Einträgen, Zahl 252 (%zu)", table.sets[0].entries.size()));
    check(override_bad == 0,
          fmt("Ersetzungen nennen Ereignisse unter %d (%zu außerhalb)", table.general_events, override_bad));
    check(missing == 0, fmt("alle %zu Tonnamen finden sound/<name>.wav (%zu fehlen)", names.size(), missing));

    // Alle Skripte: load_sound_set (189), play_loaded_sound (162), play_bgm (200) mit festen Werten.
    std::map<std::string, size_t> bgm;
    size_t loads = 0, plays = 0, plays_const = 0, bad_set = 0, bad_number = 0, bgm_calls = 0;
    std::string bad_list;
    for (const std::string& path : data.find("sct")) {
        ScriptFile sf;
        try {
            const std::vector<uint8_t> bytes = read_file(path);
            sf = parse_script(view(bytes));
        } catch (const std::exception&) {
            continue;  // test_script prüft das Lesen
        }
        const std::string rel = rel_of(data, path);
        struct Walker {
            const ScriptFile& sf;
            const SoundTable& t;
            const std::string& rel;
            std::map<std::string, size_t>& bgm;
            size_t &loads, &plays, &plays_const, &bad_set, &bad_number, &bgm_calls;
            std::string& bad_list;
            static bool constant(const ScriptExpr& e, int32_t& v) {
                if (e.items.size() != 1 || e.items[0].kind != ScriptItemKind::Int) return false;
                v = e.items[0].value;
                return true;
            }
            void operand(const ScriptOperand& o) {
                if (o.kind == ScriptOperandKind::Call) {
                    int32_t set = 0, num = 0;
                    if (o.value == 189 && o.args.size() == 1) {
                        ++loads;
                        if (constant(o.args[0], set) && (set < 0 || size_t(set) >= t.sets.size())) {
                            ++bad_set;
                            bad_list += fmt(" %s:load(%d)", rel.c_str(), set);
                        }
                    }
                    if (o.value == 162 && o.args.size() == 4) {
                        ++plays;
                        if (constant(o.args[0], num) && constant(o.args[2], set)) {
                            ++plays_const;
                            if (set < 0 || size_t(set) >= t.sets.size()) {
                                ++bad_set;
                                bad_list += fmt(" %s:play(%d,%d)", rel.c_str(), num, set);
                            } else if (!t.entry(set, num)) {
                                ++bad_number;
                                bad_list += fmt(" %s:play(%d,%d)", rel.c_str(), num, set);
                            }
                        }
                    }
                    if (o.value == 200 && o.args.size() == 1 && o.args[0].items.size() == 1 &&
                        o.args[0].items[0].kind == ScriptItemKind::Operand &&
                        o.args[0].items[0].operand.kind == ScriptOperandKind::AddrOf) {
                        ++bgm_calls;
                        ++bgm[music_file(sf.data_string(o.args[0].items[0].operand.value))];
                    }
                }
                for (const ScriptExpr& a : o.args) expr(a);
            }
            void expr(const ScriptExpr& e) {
                for (const ScriptExprItem& it : e.items) {
                    if (it.kind == ScriptItemKind::Operand) operand(it.operand);
                    for (const ScriptExpr& r : it.rhs) expr(r);
                }
            }
            void stmts(const std::vector<ScriptStmt>& body) {
                for (const ScriptStmt& s : body) {
                    operand(s.target);
                    expr(s.expr);
                    stmts(s.body);
                }
            }
        } w{sf, table, rel, bgm, loads, plays, plays_const, bad_set, bad_number, bgm_calls, bad_list};
        for (const Script& s : sf.scripts)
            if (s.parent < 0) w.stmts(s.body);
    }
    // Musik: je Name Länge und Schleife (smpl), dazu der zweite Teil, wenn es ihn gibt.
    std::string bgm_missing;
    size_t two_part = 0;
    auto describe = [&](const std::string& rel) {
        const std::vector<uint8_t> bytes = read_file(data.path(rel));
        const WaveInfo info = WaveInfo::parse(view(bytes));
        return fmt("%s %.0f s%s", rel.substr(6, rel.size() - 10).c_str(), info.seconds(),
                   info.loops.empty() ? "" : " (smpl-Schleife)");
    };
    std::printf("     load_sound_set %zu, play_loaded_sound %zu (%zu mit festen Werten), play_bgm %zu mit %zu Namen\n",
                loads, plays, plays_const, bgm_calls, bgm.size());
    for (const auto& kv : bgm) {
        if (!file_exists(data.path(kv.first))) {
            bgm_missing += kv.first + " ";
            continue;
        }
        std::string line = describe(kv.first);
        const std::string second = music_loop_file(kv.first.substr(6));
        if (!second.empty() && file_exists(data.path(second))) {
            line += ", dann " + describe(second);
            ++two_part;
        }
        std::printf("       %3zu x %s\n", kv.second, line.c_str());
    }
    if (!bad_list.empty()) std::printf("     außerhalb:%s\n", bad_list.c_str());
    check(bad_set == 0, fmt("alle festen Satznummern liegen in der Tabelle (%zu außerhalb)", bad_set));
    check(bad_number == 0, fmt("alle festen Tonnummern (ab 1) liegen im Satz (%zu außerhalb)", bad_number));
    check(bgm_calls > 100 && bgm.size() == 27 && bgm_missing == "sound/havenpt1.wav ",
          fmt("27 Musiknamen finden sound/<name>.wav, nur havenpt1 nicht (Schreibfehler im Original, %zu Namen, "
              "fehlen: %s)",
              bgm.size(), bgm_missing.c_str()));
    check(two_part == 10, fmt("10 Musiknamen haben einen zweiten Teil ...2 (%zu)", two_part));
    check(music_loop_file("RAINPT1") == "sound/rainpt2.wav" && music_loop_file("verdante").empty(), "music_loop_file");

    // Sprache: Antwortnamen der Dialoge gegen WAV im Raumordner.
    size_t replies = 0, spoken = 0;
    for (const std::string& path : data.find("eng")) {
        const std::string rel = rel_of(data, path);  // levels/<gebiet>/<raum>/<raum>.eng
        const std::string room = rel.substr(7, rel.find_last_of('/') - 7);
        const std::vector<uint8_t> bytes = read_file(path);
        const Dialog d = parse_dialog(view(bytes));
        for (const DialogReply& r : d.replies) {
            ++replies;
            if (file_exists(data.path(speech_file(room, r.name)))) ++spoken;
        }
    }
    check(speech_file("gno/entrance", "?PROOBV7") == "levels/gno/entrance/proobv7.wav",
          "speech_file ohne Vorzeichen, klein");
    check(replies == 2483 && spoken == 2031,
          fmt("2.031 von 2.483 Antworten haben Sprache im Raumordner (%zu von %zu)", spoken, replies));
}
