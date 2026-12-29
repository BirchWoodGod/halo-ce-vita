"""Sound came back only after a restart when the game started with no
output device, or when the output in use was unplugged: the stream was
opened once, and audio.device's change (audio_device_update) returned early
with none open. The game's thread now looks at the output every two seconds
(audio_device_watch, from DirectSoundDoWork): with no stream it opens one;
on audio.device's own output it moves to the system's default once that
output is unplugged, and back once it's plugged in again. The device's
callback and the silent clock's thread never mix at once (mix_running).

Read from port/linux/src/dsound_sdl.c."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOUND = (ROOT / "port/linux/src/dsound_sdl.c").read_text(encoding="utf-8")


def body(start):
    at = SOUND.index(start)
    return SOUND[at:SOUND.index("\n}\n", at)]


def test_one_mixer_at_a_time():
    mix = body("static void mix(float *output, unsigned long frames)\n{")
    assert mix.index("pthread_mutex_lock(&mix_running);") < mix.index("pthread_mutex_lock(&mixer_lock);")
    assert mix.rindex("mix_cost_add(started, frames);") < mix.rindex("pthread_mutex_unlock(&mix_running);")
    # (no way out of it that keeps the lock)
    assert "return" not in mix
    # (both mixers go through it)
    assert "mix(buffer, frames);" in body("static void SDLCALL audio_callback(")
    assert "mix(buffer, 240);" in body("static void *silent_clock_thread(")


def test_the_watch_opens_a_missing_stream_and_follows_the_named_output():
    watch = body("static void audio_device_watch(void)")
    assert "now - checked_at < AUDIO_DEVICE_WATCH_MILLISECONDS" in watch
    missing = watch[watch.index("if (!audio_stream)"):]
    assert missing.index("audio_stream_open()") < missing.index("return;")
    assert "wanted = audio_device_listed(audio_device_name);" in watch
    assert watch.index("SDL_DestroyAudioStream(audio_stream);") < watch.index("audio_stream = NULL;") < \
        watch.rindex("audio_stream_open()")
    # (an output that refused to open isn't asked again every two seconds)
    assert "wanted == audio_device || wanted == audio_device_refused" in watch
    assert "AUDIO_DEVICE_WATCH_MILLISECONDS = 2000" in SOUND


def test_the_watch_runs_on_the_games_thread_for_sdls_output_only():
    assert "audio_device_watch();" in body("VOID WINAPI DirectSoundDoWork(void)")
    start = body("static void audio_start(void)")
    # (the SDL output, opened or not; not the console's own output)
    assert start.count("audio_sdl_output = TRUE;") == 2
    console = start[start.index("#ifdef HALO_CONSOLE_AUDIO_OUTPUT"):]
    assert console.index("return;") < console.index("audio_sdl_output = TRUE;")
    # (a stream opened later plays the stereo the silent clock mixed)
    assert "audio_spec.channels = (int)output_channels;\n\t\taudio_sdl_output = TRUE;" in start


def test_the_lookup_the_watch_uses_says_nothing():
    listed = body("static SDL_AudioDeviceID audio_device_listed(char const *name)\n{")
    assert "platform_log" not in listed
    assert "platform_log" in body("static SDL_AudioDeviceID audio_device_named(char const *name)\n{")
