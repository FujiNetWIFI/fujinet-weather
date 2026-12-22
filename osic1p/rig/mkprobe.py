#!/usr/bin/env python3
"""mkprobe.py OSI_TREE OUT -- Weather's C1P rig runner (fujinet-rss-ticker's
emu/osic1p/mkprobe.py, after fujinet-fujiblast's tools/osirig/mkprobe.py): FujiNet Go OSI's
headless runner (core/tests/osi_headless.c, built from that tree's build-gnome)
with a few more steps, built as OUT.

    hold NAME          hold a C1P key ("W", "SPACE", "SHIFT LOCK") or a
                       joystick 1 contact (JOY UP, JOY DOWN, JOY LEFT,
                       JOY RIGHT, JOY FIRE) until released
    release [NAME]     let go of it (no NAME: of everything)
    peek ADDR N        print N bytes from ADDR (hex) as the 6502 sees them
    rate ADDR SECONDS LABEL
                       a 16-bit count at ADDR over SECONDS: prints
                       "RATE LABEL n/s" (and the frames the machine ran)
    poke ADDR VALUE    a debugger write (RAM)
    keymode N          the host keyboard's mode (0 typing, 1 positional)
    hostkey SYM [SECONDS]
                       a host key (X keysym, hex) held as the app's keyboard
                       does
    recstart FILE      record the sound (16-bit mono WAV, 48 kHz) until
    recstop            this

The desktop's own runner stays unchanged; this is a copy, patched when
built.
"""
import os
import subprocess
import sys

VERBS = r'''
        if (!strncmp(p, "hold", 4) || !strncmp(p, "release", 7))
        {
            int down = p[0] == 'h';
            const char *a = p + (down ? 4 : 7);
            arg_text_ex(a, text, sizeof text, 1);
            if (!down && !text[0])
            {
                osisession_release_all(s_sess);
                continue;
            }
            int target = probe_target(text);
            if (target < 0)
            {
                fprintf(s_out, "FAIL line %d: no key \"%s\"\n", lineno, text);
                return 1;
            }
            osisession_press(s_sess, target, down);
        }
        else if (!strncmp(p, "peek", 4))
        {
            unsigned addr = 0, count = 1;
            uint8_t buf[256];
            sscanf(p + 4, "%x %u", &addr, &count);
            if (count > sizeof buf)
                count = sizeof buf;
            osidebug_read(osidebug_get(s_sess), OSI_SPACE_CPU, addr, buf, (int)count);
            fprintf(s_out, "PEEK %04X:", addr);
            for (unsigned idx = 0; idx < count; idx++)
                fprintf(s_out, " %02X", buf[idx]);
            fprintf(s_out, "\n");
            fflush(s_out);
        }
        else if (!strncmp(p, "poke", 4))
        {
            unsigned addr = 0, v = 0;
            sscanf(p + 4, "%x %x", &addr, &v);
            osidebug_write(osidebug_get(s_sess), OSI_SPACE_CPU, addr, (uint8_t)v);
        }
        else if (!strncmp(p, "keymode", 7))
            osisession_set_key_mode(s_sess, atoi(p + 7));
        else if (!strncmp(p, "hostkey", 7))
        {
            unsigned sym = 0;
            double secs = 0.15;
            sscanf(p + 7, "%x %lf", &sym, &secs);
            osisession_key_event(s_sess, sym, 0, 1, 0, 0);
            sleep_ms((int)(secs * 1000));
            osisession_key_event(s_sess, sym, 0, 0, 0, 0);
            sleep_ms(100);
        }
        else if (!strncmp(p, "recstart", 8))
        {
            arg_text(p + 8, text, sizeof text);
            if (rec_start(text) != 0)
            {
                fprintf(s_out, "FAIL line %d: can't record to %s\n", lineno, text);
                return 1;
            }
        }
        else if (!strncmp(p, "recstop", 7))
            rec_stop();
        else if (!strncmp(p, "rate", 4))
        {
            unsigned addr = 0;
            double secs = 1;
            char label[64] = "";
            uint8_t before[2], after[2];
            sscanf(p + 4, "%x %lf %63s", &addr, &secs, label);
            osidebug *dbg = osidebug_get(s_sess);
            uint64_t frames0 = osisession_frame_count(s_sess);
            osidebug_read(dbg, OSI_SPACE_CPU, addr, before, 2);
            sleep_ms((int)(secs * 1000));
            osidebug_read(dbg, OSI_SPACE_CPU, addr, after, 2);
            uint64_t frames1 = osisession_frame_count(s_sess);
            unsigned count = (unsigned)((after[0] | after[1] << 8) - (before[0] | before[1] << 8)) & 0xFFFF;
            fprintf(s_out, "RATE %s %.2f/s (%u in %.1f s, %llu frames)\n", label, count / secs, count,
                    secs, (unsigned long long)(frames1 - frames0));
            fflush(s_out);
        }
        else'''

TARGET = r'''
/* The recorder: a thread pulling the session's sound as the audio device
 * would (10 ms at a time), into a 16-bit mono WAV. */
#include <pthread.h>
static FILE *s_rec;
static volatile int s_rec_on;
static pthread_t s_rec_thread;
static long s_rec_frames;

static void *rec_run(void *arg)
{
    (void)arg;
    static float buf[2 * 480];
    while (s_rec_on)
    {
        osisession_render_audio(s_sess, buf, 480);
        for (int idx = 0; idx < 480; idx++)
        {
            float level = (buf[2 * idx] + buf[2 * idx + 1]) * 0.5f;
            int sample = (int)(level * 32767.0f);
            short word = (short)(sample > 32767 ? 32767 : sample < -32768 ? -32768 : sample);
            fwrite(&word, 2, 1, s_rec);
        }
        s_rec_frames += 480;
        sleep_ms(10);
    }
    return NULL;
}

static void wav_header(FILE *f, long frames)
{
    unsigned data = (unsigned)frames * 2, rate = 48000, byterate = 96000;
    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, f);
    unsigned riff = 36 + data;
    fwrite(&riff, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    unsigned fmtlen = 16;
    unsigned short pcm = 1, ch = 1, align = 2, bits = 16;
    fwrite(&fmtlen, 4, 1, f);
    fwrite(&pcm, 2, 1, f);
    fwrite(&ch, 2, 1, f);
    fwrite(&rate, 4, 1, f);
    fwrite(&byterate, 4, 1, f);
    fwrite(&align, 2, 1, f);
    fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f);
    fwrite(&data, 4, 1, f);
}

static int rec_start(const char *path)
{
    if (s_rec_on || !(s_rec = fopen(path, "wb")))
        return -1;
    wav_header(s_rec, 0);
    s_rec_frames = 0;
    s_rec_on = 1;
    return pthread_create(&s_rec_thread, NULL, rec_run, NULL);
}

static void rec_stop(void)
{
    if (!s_rec_on)
        return;
    s_rec_on = 0;
    pthread_join(s_rec_thread, NULL);
    wav_header(s_rec, s_rec_frames);
    fclose(s_rec);
    s_rec = NULL;
}

/* the probe's names: a key's, or JOY UP / DOWN / LEFT / RIGHT / FIRE */
static int probe_target(const char *name)
{
    static const char *const joy[] = {"JOY UP", "JOY DOWN", "JOY LEFT", "JOY RIGHT", "JOY FIRE"};
    for (int idx = 0; idx < 5; idx++)
        if (!strcmp(name, joy[idx]))
            return OSI_TARGET_JOY(0, idx);
    return key_target(name);
}

static int run_steps(void)'''


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    tree, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    src = open(os.path.join(tree, "core", "tests", "osi_headless.c")).read()
    src = src.replace('#include "osisession.h"', '#include "osisession.h"\n#include "osidebug.h"', 1)
    if "static int run_steps(void)" not in src or '        if (!strncmp(p, "wait", 4))' not in src:
        sys.exit("mkprobe: osi_headless.c isn't the one this knows")
    src = src.replace("static int run_steps(void)", TARGET.strip("\n"), 1)
    src = src.replace('        if (!strncmp(p, "wait", 4))', VERBS.strip("\n") + ' if (!strncmp(p, "wait", 4))', 1)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    csrc = out + ".%d.c" % os.getpid()
    open(csrc, "w").write(src)
    core = os.path.join(tree, "core")
    build = os.path.join(tree, "build-gnome", "core")
    cmd = ["cc", "-O2", "-std=gnu11", "-D_DEFAULT_SOURCE", "-D_GNU_SOURCE",
           "-I" + os.path.join(core, "src"), "-I" + os.path.join(core, "debugger"),
           "-I" + os.path.join(core, "include"), "-I" + os.path.join(core, "osi"),
           "-I" + os.path.join(core, "osi", "fuji-generated"), csrc,
           os.path.join(build, "libosi_session.a"), os.path.join(build, "libosi_core.a"),
           "-lm", "-lSDL3", "-ldl", "-lpthread", "-o", out + ".new"]
    subprocess.run(cmd, check=True)
    os.replace(out + ".new", out)       # (whole, for a run that starts meanwhile)
    os.remove(csrc)


if __name__ == "__main__":
    main()
