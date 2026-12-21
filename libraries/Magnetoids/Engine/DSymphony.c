/**
 * DSymphony.c
 *
 * This file is part of "Magnetoids in C".
 *
 * The embedded music player, DSymphonyPlayer 1.00 by BASS (1991/92,
 * freeware), at &49E70 in Proggy.
 *
 * The original game was written by Frank Föhl, with music by Thomas Mohr,
 * and published by Oregan Developments in 1994.
 * The recreated version is copyright (c) 2026 David Thomas.
 */

/* Notes
 *
 * The player is a RISC OS sound module that the game carries inside
 * Proggy. The game calls it through its SWI handler (dsym_call). The
 * sound system calls its fill routine (&4EBD4) each time the DMA buffer
 * needs more samples. The fill steps the song and the effects, then mixes
 * each voice into its own 8-bit lane of the buffer, in the VIDC's
 * logarithmic sample format.
 *
 * As in Main.c, the player's workspace stays at its original addresses in
 * state->ram, and the routines keep their names from the disassembly.
 * Most of the workspace sits at fixed offsets from r12 = &4FCC0; the
 * comment on each address gives that offset.
 *
 * The original changes its own code at run time to set the voice count,
 * the track count and the VU gravity. The C reads those values from the
 * words that set_rate stores at &4E5D0 and &4E5D4, and from &51B44.
 *
 * Conv: the port has no sound interrupt. Os.c calls dsym_pump at each
 * vertical sync, and dsym_pump runs the fill until the host has enough
 * sound queued. The mixer writes the voices into 16-bit stereo in place of
 * the VIDC's lanes: it converts each log sample to linear and pans it with
 * the voice's stereo position. The original's unrolled mixing loops become
 * one loop a sample.
 */

#include <stddef.h>
#include <stdint.h>

#include "C99/Types.h"

#include "Internal.h"
#include "Memory.h"
#include "State.h"

/* ----------------------------------------------------------------------- */

/* The player's addresses, in the demo. In the full game the player and the
 * song are DS_SHIFT bytes further on. */
#define DS_SHIFT (state->layout->dsym_shift)


#define DS_UPCALL_STUB   (0x4A208u + DS_SHIFT) /* MOVS pc,lr */
#define DS_INIT_FLAG     (0x4A25Cu + DS_SHIFT) /* byte: not 0 once samples are converted */
#define DS_SAMPLES       (0x4A480u + DS_SHIFT) /* address of the sample data */
#define DS_MASTER_VOLUME (0x4A4A0u + DS_SHIFT) /* DSym_Vol's volume, 0 to &40 */
#define DS_STEREO_CLASS  (0x4E530u + DS_SHIFT) /* bytes: default position of each voice */
#define DS_STEREO_TABLE  (0x4E534u + DS_SHIFT) /* words: the positions, by class */
#define DS_CONFIGURED    (0x4E5A8u + DS_SHIFT) /* > 0 once Configure has run */
#define DS_TRACKS        (0x4E5D0u + DS_SHIFT) /* tracks in the song */
#define DS_VOICES        (0x4E5D4u + DS_SHIFT) /* voices mixed: 1, 2, 4 or 8 */
#define DS_VOICE_TABLE   (0x4EA4Bu + DS_SHIFT) /* bytes: voice count for 1 to 8 */
#define DS_FX_COUNTER    (0x4EAA8u + DS_SHIFT) /* VU tick counter */
#define DS_FX_STEP       (0x4EAACu + DS_SHIFT) /* ... less this each buffer */
#define DS_FX_RELOAD     (0x4EAB0u + DS_SHIFT) /* ... plus this each tick */
#define DS_SONG_COUNTER  (0x4EAB4u + DS_SHIFT) /* song tick counter */
#define DS_SONG_STEP     (0x4EAB8u + DS_SHIFT) /* ... less this each buffer */
#define DS_SONG_RELOAD   (0x4EABCu + DS_SHIFT) /* ... plus this each tick */
#define DS_CLOCK_TICKS   (0x4EB90u + DS_SHIFT) /* tick length for the 24 MHz clock */
#define DS_FROZEN        (0x4EDECu + DS_SHIFT) /* byte: 0 if the output is frozen */
#define DS_PERIODS       (0x4EFECu + DS_SHIFT) /* period table: &94 bytes a fine-tune */
#define DS_INVERT_SPEEDS (0x4F930u + DS_SHIFT) /* bytes: invert loop speeds */
#define DS_SINE          (0x4F940u + DS_SHIFT) /* bytes: vibrato and tremolo sine */
#define DS_LOGTAB        (0x4F960u + DS_SHIFT) /* bytes: log attenuation of volume */

/* Per-voice words, r12 - n + 4v. */
#define DS_PERIOD        (0x4F9A4u + DS_SHIFT) /* r12-&31C: Amiga period */
#define DS_OFFSET        (0x4F9C4u + DS_SHIFT) /* r12-&2FC: sample start offset */
#define DS_LENGTH        (0x4F9E4u + DS_SHIFT) /* r12-&2DC: sample length */
#define DS_FINETUNE      (0x4FA04u + DS_SHIFT) /* r12-&2BC: fine-tune, 0 to 15 */
#define DS_PORTA_DIR     (0x4FA24u + DS_SHIFT) /* r12-&29C: 0 = up the periods */
#define DS_PORTA_SPEED   (0x4FA44u + DS_SHIFT) /* r12-&27C */
#define DS_PORTA_TARGET  (0x4FA64u + DS_SHIFT) /* r12-&25C: 0 = none */
#define DS_VIB           (0x4FA84u + DS_SHIFT) /* r12-&23C: speed and depth nibbles */
#define DS_VIB_POS       (0x4FAA4u + DS_SHIFT) /* r12-&21C */
#define DS_VIB_WAVE      (0x4FAC4u + DS_SHIFT) /* r12-&1FC */
#define DS_TREM          (0x4FAE4u + DS_SHIFT) /* r12-&1DC: speed and depth nibbles */
#define DS_TREM_POS      (0x4FB04u + DS_SHIFT) /* r12-&1BC */
#define DS_TREM_WAVE     (0x4FB24u + DS_SHIFT) /* r12-&19C */
#define DS_GLISS         (0x4FB44u + DS_SHIFT) /* r12-&17C: glissando, invert speed */
#define DS_LAST_OFFSET   (0x4FB64u + DS_SHIFT) /* r12-&15C */
#define DS_LOOP_ROW      (0x4FB84u + DS_SHIFT) /* r12-&13C: pattern loop start */
#define DS_LOOP_COUNT    (0x4FBA4u + DS_SHIFT) /* r12-&11C */
#define DS_INV_COUNT     (0x4FBC4u + DS_SHIFT) /* r12-&FC */
#define DS_INV_POS       (0x4FBE4u + DS_SHIFT) /* r12-&DC */

/* Per-voice bytes, r12 - n + v. */
#define DS_VOLUME        (0x4FC04u + DS_SHIFT) /* r12-&BC: volume, 0 to 64 */
#define DS_VOLUME_NOW    (0x4FC0Cu + DS_SHIFT) /* r12-&B4: volume after tremolo */
#define DS_ARP_COUNT     (0x4FC38u + DS_SHIFT) /* r12-&88 */
#define DS_VU            (0x4FC40u + DS_SHIFT) /* r12-&80: VU bar heights */
#define DS_VU_FOLLOW     (0x4FC48u + DS_SHIFT) /* r12-&78: VU follows the volume */

#define DS_ATTEN         (0x4FC14u + DS_SHIFT) /* r12-&AC: master attenuation */
#define DS_POS           (0x4FC18u + DS_SHIFT) /* r12-&A8: song position */
#define DS_ROW           (0x4FC1Cu + DS_SHIFT) /* r12-&A4: row, 0 to 63 */
#define DS_PATTERNS      (0x4FC20u + DS_SHIFT) /* r12-&A0: address of the patterns */
#define DS_TICK          (0x4FC24u + DS_SHIFT) /* r12-&9C */
#define DS_SPEED         (0x4FC28u + DS_SHIFT) /* r12-&98: ticks a row */
#define DS_SEQ           (0x4FC2Cu + DS_SHIFT) /* r12-&94: address of the sequence */
#define DS_TEMPO         (0x4FC30u + DS_SHIFT) /* r12-&90 */
#define DS_TICK_LENGTH   (0x4FC34u + DS_SHIFT) /* r12-&8C */
#define DS_EFFECT        (0x4FC50u + DS_SHIFT) /* r12-&70: per voice: current effect */
#define DS_POS_COPY      (0x4FC70u + DS_SHIFT) /* r12-&50: position of the row read */
#define DS_ROW_COPY      (0x4FC74u + DS_SHIFT) /* r12-&4C: the row read */
#define DS_COUNTER       (0x4FC78u + DS_SHIFT) /* r12-&48: per voice: effect counter */
#define DS_RETRIG        (0x4FC98u + DS_SHIFT) /* r12-&28: per voice: retrigger note */
#define DS_INSTR         (0x4FCC0u + DS_SHIFT) /* r12: per voice byte: instrument */
#define DS_STEREO        (0x4FCC8u + DS_SHIFT) /* r12+8: per voice: stereo position */
#define DS_PLAYING       (0x4FCE8u + DS_SHIFT) /* r12+&28 byte */
#define DS_OUTPUT        (0x4FCE9u + DS_SHIFT) /* r12+&29 byte: 0 = silent buffers */
#define DS_ROW_READ      (0x4FCEAu + DS_SHIFT) /* r12+&2A byte: a row has been read */
#define DS_SINGLE        (0x4FCECu + DS_SHIFT) /* r12+&2C: one pattern, or -1 */
#define DS_FROM          (0x4FCF0u + DS_SHIFT) /* r12+&30: first position, or -1 */
#define DS_TO            (0x4FCF4u + DS_SHIFT) /* r12+&34: last position */
#define DS_ONCE          (0x4FCF8u + DS_SHIFT) /* r12+&38: -1 = play once */
#define DS_JUMP_POS      (0x4FCFCu + DS_SHIFT) /* r12+&3C: pending jump, or -1 */
#define DS_JUMP_ROW      (0x4FD00u + DS_SHIFT) /* r12+&40 */
#define DS_ENDED         (0x4FD04u + DS_SHIFT) /* r12+&44: not 0 once the song ends */
#define DS_SONG_LENGTH   (0x4FD08u + DS_SHIFT) /* r12+&48: positions in the song */
#define DS_NPATTERNS     (0x4FD0Cu + DS_SHIFT) /* r12+&4C */
#define DS_DELAY_START   (0x4FD10u + DS_SHIFT) /* r12+&50: pattern delay to start */
#define DS_DELAY         (0x4FD14u + DS_SHIFT) /* r12+&54: pattern delay count */
#define DS_NOTE          (0x4FD18u + DS_SHIFT) /* r12+&58: per voice: note word */
#define DS_FLAGS         (0x4FD38u + DS_SHIFT) /* r12+&78: per voice byte */
#define DS_TIMER         (0x4FD40u + DS_SHIFT) /* r12+&80: per voice: game sound time */
#define DS_VOICE         (0x4FD60u + DS_SHIFT) /* r12+&A0: voice records, 32 bytes */

/* The instrument tables, r12+&1A0: one word an instrument in each. */
#define DS_INS_OFFSET    (0x4FE60u + DS_SHIFT) /* from the sequence start */
#define DS_INS_LENGTH    (0x4FF60u + DS_SHIFT)
#define DS_INS_VOLUME    (0x50060u + DS_SHIFT)
#define DS_INS_LOOP      (0x50160u + DS_SHIFT) /* loop start */
#define DS_INS_LOOP_LEN  (0x50260u + DS_SHIFT)
#define DS_INS_FINETUNE  (0x50360u + DS_SHIFT)

#define DS_UPCALL        (0x519C0u + DS_SHIFT) /* up-call vector */
#define DS_LOOP          (0x51B40u + DS_SHIFT) /* 0 = stop at the song's end */
#define DS_GRAVITY       (0x51B44u + DS_SHIFT) /* byte: VU fall a tick */
#define DS_SHIFT_TABLE   (0x51CABu + DS_SHIFT) /* bytes: log2 of 1 to 8 voices */
#define DS_PERIOD_US     (0x52070u + DS_SHIFT) /* sample period, microseconds */
#define DS_PITCH_SCALE   (0x5207Cu + DS_SHIFT)
#define DS_LOG_SOURCE    (0x521D8u + DS_SHIFT) /* 65 bytes: the master volume table */
#define DS_DELTA_TABLE   (0x5221Cu + DS_SHIFT) /* 256 bytes: delta to log samples */
#define DS_PITCHES       (0x5231Cu + DS_SHIFT) /* words: step for each period */
#define DS_SAMPLE_BYTES  (0x53538u + DS_SHIFT)
#define DS_SEQUENCE      (0x5353Cu + DS_SHIFT) /* the song */

/* Fields of a voice record. */
#define VO_POS    0x00u /* position in the sample, 20.12 fixed point */
#define VO_STEP   0x04u
#define VO_LOOP   0x08u /* loop start, or -1 for none */
#define VO_END    0x0Cu
#define VO_SAMPLE 0x10u /* sample address; bit 31 set = stopped */
#define VO_ATTEN  0x14u
#define VO_MASK   0x18u /* bit 0: muted */

#define BIT30 0x40000000u
#define BIT31 0x80000000u
#define NONE  0xFFFFFFFFu

/** Samples a voice mixes a buffer. */
#define BUFFER_FRAMES 208

/* Per-voice accessors: v must be in scope. */
#define LDV(base)     ldr(state, (base) + 4u * (u32) v)
#define STV(base, x)  str(state, (base) + 4u * (u32) v, (u32) (x))
#define LDBV(base)    ldrb(state, (base) + (u32) v)
#define STBV(base, x) strb(state, (base) + (u32) v, (u8) (x))
#define VREC          (DS_VOICE + 32u * (u32) v)
#define INSTR(table)  ldr(state, (table) + 4u * ldrb(state, DS_INSTR + (u32) v))

/* ----------------------------------------------------------------------- */

/** Two bytes, little-endian: a sequence entry. */
static u32 ldrh(magstate_t *state, u32 addr)
{
  return ldrb(state, addr) | ((u32) ldrb(state, addr + 1) << 8);
}

/** The pitch step for a period: 0 if the period is off the table. */
static u32 pitch_of(magstate_t *state, u32 period)
{
  return period < 0x400 ? ldr(state, DS_PITCHES + 4 * period) : 0;
}

/** Set the voice's step from its period. */
static void set_pitch(magstate_t *state, int v)
{
  str(state, VREC + VO_STEP, pitch_of(state, LDV(DS_PERIOD)));
}

/** The voice's attenuation from a volume, with the master attenuation. */
static void set_atten(magstate_t *state, int v, u32 volume)
{
  str(state,
      VREC + VO_ATTEN,
      ldrb(state, DS_LOGTAB + volume) + ldr(state, DS_ATTEN));
}

/* ----------------------------------------------------------------------- */

/**
 * $4E4F4: Give each voice its default stereo position.
 *
 * Conv: the original passes each one to Sound_Stereo. The port's mixer
 * reads the table.
 */
static void ds_stereo_defaults(magstate_t *state)
{
  int v;

  for (v = 0; v < 8; v++)
    STV(DS_STEREO, ldr(state, DS_STEREO_TABLE +
                       4u * ldrb(state, DS_STEREO_CLASS + (u32) v)));
}

/** $4E77C: Clear the song and effect state. */
static void ds_clear_song_state(magstate_t *state)
{
  u32 a;
  int v;

  for (a = DS_PERIOD; a < DS_ATTEN; a += 4)
    str(state, a, 0);
  for (a = DS_VU; a < DS_POS_COPY; a += 4)
    str(state, a, 0);
  str(state, DS_INSTR, 0);
  str(state, DS_INSTR + 4, 0);
  str(state, DS_DELAY, 0);
  for (v = (int) ldr(state, DS_TRACKS) - 1; v >= 0; v--)
    str(state, VREC + VO_SAMPLE, NONE);
  str(state, DS_SPEED, 6);
  ds_stereo_defaults(state);
  str(state, DS_TEMPO, 1000);
  str(state, DS_SONG_STEP, ldr(state, DS_TICK_LENGTH) * 1000);
}

/** $4E710: DSym_ResetParams */
static void ds_reset_params(magstate_t *state)
{
  int v;

  ds_clear_song_state(state);
  for (v = (int) ldr(state, DS_VOICES) - 1; v >= 0; v--)
    str(state, VREC + VO_SAMPLE, NONE);
  for (v = 0; v < 8; v++)
    STV(DS_TIMER, 0);
  str(state, DS_TICK, 5);
}

/** $4E6D0: DSym_FlushOutput: stop every voice. */
static void ds_flush_output(magstate_t *state)
{
  int v;

  for (v = 0; v < 8; v++)
    str(state, VREC + VO_SAMPLE, NONE);
}

/** $4E848: DSym_RestartSong */
static void ds_restart_song(magstate_t *state)
{
  ds_reset_params(state);
  strb(state, DS_ROW_READ, 0);
  str(state, DS_ENDED, 0);
  str(state, DS_POS, 0);
  str(state, DS_ROW, 0);
  str(state, DS_POS_COPY, 0);
  str(state, DS_ROW_COPY, 0);
  strb(state, DS_PLAYING, 1);
}

/** $4A4A4: DSym_Vol: set the master volume, 0 to &40, or -1 to read it. */
static void ds_vol(magstate_t *state, u32 r0_volume)
{
  u32 atten;
  int v;
  u32 volume;

  if (r0_volume == NONE)
    return; /* only reads */

  if (r0_volume > 0x40)
    r0_volume = 0x40;
  str(state, DS_MASTER_VOLUME, r0_volume);
  atten = ldrb(state, DS_LOG_SOURCE + r0_volume);
  str(state, DS_ATTEN, atten);
  for (v = 7; v >= 0; v--)
  {
    volume = LDBV(DS_VOLUME_NOW);
    if (LDBV(DS_VU_FOLLOW) != 0)
      STBV(DS_VU, volume);
    str(state, VREC + VO_ATTEN, ldrb(state, DS_LOGTAB + volume) + atten);
  }
}

/**
 * $4EF98: DSym_PlaySingle: r0 = -1 plays pattern r1 on all tracks, else
 * positions r0 to r1. r2 = -1 plays them once.
 */
static void ds_play_single(magstate_t *state, u32 r0, u32 r1, u32 r2)
{
  str(state, DS_ROW, 0);
  str(state, DS_ROW_COPY, 0);
  str(state, DS_ENDED, 0);
  strb(state, DS_ROW_READ, 0);
  str(state, DS_ONCE, r2);
  strb(state, DS_PLAYING, 0xFF);
  str(state, DS_SINGLE, NONE);
  str(state, DS_FROM, NONE);
  if (r0 == NONE)
  {
    str(state, DS_SINGLE, r1);
  }
  else
  {
    str(state, DS_FROM, r0);
    str(state, DS_TO, r1);
    str(state, DS_POS, r0);
    str(state, DS_POS_COPY, r0);
  }
}

/* ----------------------------------------------------------------------- */

/**
 * $52084: Build the table of pitch steps (20.12 fixed point) for each
 * period at a sample period of p microseconds, then copy the volume
 * table.
 *
 * Conv: the original works in 48-bit sums with the VIDC clock in both the
 * numerator and the divisor, and spreads the work over several buffer
 * fills. The clock cancels, so the C divides directly, all at once.
 */
static void ds_build_pitch_table(magstate_t *state, u32 p)
{
  u32 scale;
  int i;

  scale = p * 0xB26FB0u;
  str(state, DS_PITCH_SCALE, scale);
  for (i = 0x3FF; i >= 0; i--)
    str(state, DS_PITCHES + 4u * (u32) i,
        (u32) ((uint64_t) scale / (800u * (u32) (i + 1))));
  for (i = 0; i <= 0x40; i++)
    strb(state, DS_LOGTAB + (u32) i, ldrb(state, DS_LOG_SOURCE + (u32) i));
}

/**
 * $51CB4: Fit the sample period to the voice count, and set the tick
 * lengths and the pitch table.
 *
 * Conv: the original also patches its own code for the voice count, and
 * works out tick lengths for each of the three VIDC clocks. The port
 * takes the first (24 MHz) only.
 */
static void ds_set_rate(magstate_t *state, u32 r0_tracks, u32 r1_voices)
{
  u32 shift;
  u32 p;
  int again;
  u32 tick_rate;
  u32 ticks;

  shift = ldrb(state, DS_SHIFT_TABLE + r1_voices);
  p     = ldr(state, DS_PERIOD_US);
  do
  {
    p >>= shift;
    if ((s32) p < 3)
      p = 3;
    p <<= shift;
    again = (s32) (p << shift) >= 0x100;
    if (again)
      p -= r1_voices;
  }
  while (again);
  str(state, DS_PERIOD_US, p);
  str(state, DS_TRACKS, r0_tracks);
  str(state, DS_VOICES, r1_voices);

  tick_rate = (((20000u << shift) / p) >> 4) * 1000;
  ticks     = 13u << shift;
  str(state, DS_CLOCK_TICKS, ticks);
  str(state, DS_TICK_LENGTH, ticks);
  str(state, DS_SONG_STEP, ticks * ldr(state, DS_TEMPO));
  str(state, DS_SONG_RELOAD, tick_rate);
  str(state, DS_FX_STEP, ticks * 1000);
  str(state, DS_FX_RELOAD, tick_rate);

  ds_build_pitch_table(state, p);
}

/**
 * $51B6C: DSym_Configure: r0 = -1 puts the old sound configuration back;
 * anything else sets up the sound system for the player.
 *
 * Conv: there is no sound system to save, set or put back. The first
 * configuration marks the player as configured, which lets dsym_pump run.
 * The original also waits for the sound system to take the new buffers;
 * the port does not.
 */
static void ds_configure(magstate_t *state, u32 r0)
{
  if (r0 == NONE)
    return;

  if ((s32) ldr(state, DS_CONFIGURED) <= 0)
    str(state, DS_CONFIGURED, 1);
  ds_set_rate(state, ldr(state, DS_TRACKS), ldr(state, DS_VOICES));
  ds_stereo_defaults(state);
  ds_reset_params(state);
}

/**
 * $5331C: Turn the delta-coded samples into VIDC log samples, in place.
 *
 * Conv: the original lowers each sample by (127 - Sound_Volume) x 2. The
 * port takes the full volume, 127, so that is 0.
 */
static void ds_convert_samples(magstate_t *state, u32 r0_addr, u32 r1_count)
{
  u32 quieter;
  u32 sum;
  s32 out;

  quieter = 0;
  sum     = 0;
  for (; r1_count != 0; r1_count--, r0_addr++)
  {
    sum = (sum + ldrb(state, r0_addr)) & 0xFF;
    out = (s32) ldrb(state, DS_DELTA_TABLE + sum) - (s32) quieter;
    if (out < 0)
      out = 0;
    strb(state, r0_addr, (u8) out);
  }
}

/* ----------------------------------------------------------------------- */

/* The effect subroutines. Each works on voice v. */

/** Volume up by x, to at most 64. */
static void vol_up(magstate_t *state, int v, u32 x)
{
  s32 volume;

  volume = (s32) (LDBV(DS_VOLUME) + x);
  if (volume > 64)
    volume = 64;
  STBV(DS_VOLUME, volume);
  STBV(DS_VOLUME_NOW, volume);
  if (x != 0)
    STBV(DS_VU, volume);
  set_atten(state, v, (u32) volume);
}

/** Volume down by x, to at least 0. */
static void vol_down(magstate_t *state, int v, u32 x)
{
  s32 volume;

  volume = (s32) LDBV(DS_VOLUME) - (s32) x;
  if (volume < 0)
    volume = 0;
  STBV(DS_VOLUME, volume);
  STBV(DS_VOLUME_NOW, volume);
  if (x != 0)
    STBV(DS_VU, volume);
  set_atten(state, v, (u32) volume);
}

/** Portamento up: the period down by x, to at least &71. */
static void porta_up(magstate_t *state, int v, u32 x)
{
  s32 period;

  period = (s32) (LDV(DS_PERIOD) - x);
  if (period < 0x71)
    period = 0x71;
  STV(DS_PERIOD, period);
  set_pitch(state, v);
}

/** Portamento down: the period up by x, to at most &358. */
static void porta_down(magstate_t *state, int v, u32 x)
{
  u32 period;

  period = LDV(DS_PERIOD) + x;
  if (period > 0x358)
    period = 0x358;
  STV(DS_PERIOD, period);
  set_pitch(state, v);
}

/**
 * Search the voice's row of the period table (36 notes, falling) for the
 * first period at or under p. Gives the entry, or the last one if none,
 * and in *left the notes from the entry to the end (0 if none).
 */
static u32 snap_period(magstate_t *state, int v, u32 p, int *left)
{
  u32 row;
  int n;
  u32 entry;

  row   = DS_PERIODS + 4 + LDV(DS_FINETUNE) * 0x94;
  entry = 0;
  for (n = 36; n > 0; n--)
  {
    entry = ldr(state, row);
    row += 4;
    if (p >= entry)
    {
      *left = n;
      return entry;
    }
  }
  *left = 0;
  return entry;
}

/** $508EC: Arpeggio: cycle the note, the note + x and the note + y. */
static void arpeggio(magstate_t *state, int v, u32 r8)
{
  u32 x;
  u32 k;
  u32 s;
  u32 p;
  int left;

  x = r8 & 0xFF;
  if (x == 0)
  {
    set_pitch(state, v);
    return;
  }

  if (r8 & BIT30)
  {
    k = ldr(state, DS_TICK) % 3;
  }
  else
  {
    k = LDBV(DS_ARP_COUNT) + 1;
    if (k == 3)
      k = 0;
    STBV(DS_ARP_COUNT, k);
  }
  if (k == 0)
  {
    set_pitch(state, v);
    return;
  }
  s = k == 1 ? x >> 4 : x & 0xF;

  p = snap_period(state, v, LDV(DS_PERIOD), &left);
  if (left != 0)
  {
    if ((s32) ((u32) left - s) > 0) /* s notes up from the entry */
      p = ldr(state, DS_PERIODS + 4 + LDV(DS_FINETUNE) * 0x94 +
              4u * (36u - (u32) left + s));
    else
      p = ldr(state, DS_PERIODS + 0x90); /* the top note of fine-tune 0 */
  }
  str(state, VREC + VO_STEP, pitch_of(state, p));
}

/** Tone portamento: slide the period to the target. */
static void tone_porta(magstate_t *state, int v)
{
  s32 target;
  s32 period;
  u32 p;
  int left;

  target = (s32) LDV(DS_PORTA_TARGET);
  if (target == 0)
    return;
  period = (s32) LDV(DS_PERIOD);
  if (LDV(DS_PORTA_DIR) == 0)
  {
    period += (s32) LDV(DS_PORTA_SPEED);
    if (target <= period)
    {
      period = target;
      STV(DS_PORTA_TARGET, 0);
    }
  }
  else
  {
    period -= (s32) LDV(DS_PORTA_SPEED);
    if (target >= period)
    {
      period = target;
      STV(DS_PORTA_TARGET, 0);
    }
  }
  STV(DS_PERIOD, period);

  p = (u32) period;
  if (LDV(DS_GLISS) & 0xF)
    p = snap_period(state, v, p, &left); /* glissando: whole notes */
  str(state, VREC + VO_STEP, pitch_of(state, p));
}

/**
 * The vibrato or tremolo wave at a position: 0 = sine, 1 = ramp (its
 * direction from bit 7 of ramp_pos), else square.
 */
static u32 wave(magstate_t *state, u32 form, u32 pos, u32 ramp_pos)
{
  u32 idx;

  idx = (pos >> 2) & 31;
  if (form == 0)
    return ldrb(state, DS_SINE + idx);
  if (form == 1)
    return (ramp_pos & 0x80) ? 255 - (idx << 3) : idx << 3;
  return 255;
}

/** Vibrato. */
static void vibrato(magstate_t *state, int v)
{
  u32 pos;
  u32 depth;
  u32 p;

  pos   = LDBV(DS_VIB_POS);
  depth = ((LDBV(DS_VIB) & 0xF) *
           wave(state, LDV(DS_VIB_WAVE) & 3, pos, pos)) >> 7;
  p     = LDV(DS_PERIOD);
  p     = (pos & 0x80) ? p - depth : p + depth;
  str(state, VREC + VO_STEP, pitch_of(state, p));
  STBV(DS_VIB_POS, LDV(DS_VIB_POS) + ((LDV(DS_VIB) >> 2) & 0x3C));
}

/**
 * Tremolo.
 *
 * The ramp wave takes its direction from the vibrato position, as in the
 * original.
 */
static void tremolo(magstate_t *state, int v)
{
  u32 pos;
  u32 depth;
  s32 volume;

  pos    = LDBV(DS_TREM_POS);
  depth  = ((LDBV(DS_TREM) & 0xF) *
            wave(state, LDV(DS_TREM_WAVE) & 3, pos, LDBV(DS_VIB_POS))) >> 6;
  volume = (s32) LDBV(DS_VOLUME);
  volume = (pos & 0x80) ? volume - (s32) depth : volume + (s32) depth;
  if (volume < 0)
    volume = 0;
  if (volume > 64)
    volume = 64;
  STBV(DS_VOLUME_NOW, volume);
  STBV(DS_VU, volume);
  set_atten(state, v, (u32) volume);
  STV(DS_TREM_POS, pos + ((LDBV(DS_TREM) >> 2) & 0x3C));
}

/** $51050: Invert loop: flip the sign of one loop sample now and then. */
static void invert_loop(magstate_t *state, int v)
{
  u32 speed;
  u32 count;
  u32 start;
  u32 pos;

  speed = LDV(DS_GLISS) >> 4;
  if (speed == 0)
    return;
  count = LDV(DS_INV_COUNT) + ldrb(state, DS_INVERT_SPEEDS + speed);
  STV(DS_INV_COUNT, (count & 0x80) ? 0 : count);
  if (!(count & 0x80))
    return;

  start = INSTR(DS_INS_LOOP);
  pos   = LDV(DS_INV_POS) + 1;
  if (pos >= start + INSTR(DS_INS_LOOP_LEN))
    pos = start;
  STV(DS_INV_POS, pos);
  if (INSTR(DS_INS_LOOP_LEN) != 0)
  {
    pos += ldr(state, DS_SEQ) + INSTR(DS_INS_OFFSET);
    strb(state, pos, ldrb(state, pos) ^ 1); /* bit 0 is the sign */
  }
}

/** Start the voice's sample from its offset. */
static void trigger(magstate_t *state, int v)
{
  u32 len;
  u32 start;
  u32 end;
  u32 pos;

  str(state, VREC + VO_SAMPLE, ldr(state, DS_SEQ) + INSTR(DS_INS_OFFSET));
  len = INSTR(DS_INS_LOOP_LEN);
  if ((s32) len > 2)
  {
    start = INSTR(DS_INS_LOOP);
    end   = start + len;
    pos   = LDV(DS_OFFSET);
    if (pos >= end)
      pos = start;
    str(state, VREC + VO_LOOP, start);
    str(state, VREC + VO_END, end);
    str(state, VREC + VO_POS, pos << 12);
  }
  else
  {
    end = INSTR(DS_INS_LENGTH);
    if ((s32) (end - LDV(DS_OFFSET)) <= 2)
    {
      str(state, VREC + VO_SAMPLE, NONE);
    }
    else
    {
      str(state, VREC + VO_LOOP, NONE);
      str(state, VREC + VO_END, end);
      str(state, VREC + VO_POS, LDV(DS_OFFSET) << 12);
    }
  }
}

/** Note cut: silence the voice. */
static void cut(magstate_t *state, int v)
{
  STBV(DS_VOLUME, 0);
  STBV(DS_VOLUME_NOW, 0);
  if (LDBV(DS_VU_FOLLOW) != 0)
    STBV(DS_VU, 0);
  str(state, VREC + VO_ATTEN, 0xFF);
}

/** Set the tone portamento target from the note in w. */
static void porta_target(magstate_t *state, int v, u32 w)
{
  u32 note;
  s32 target;

  note = w & 0x3F;
  if (note == 0)
    return;
  if (note > 36)
    note = 36;
  target = (s32) ldr(state, DS_PERIODS + LDV(DS_FINETUNE) * 0x94 + note * 4);
  if ((u32) target == LDV(DS_PERIOD))
    target = 0;
  STV(DS_PORTA_TARGET, target);
  STV(DS_PORTA_DIR, target >= (s32) LDV(DS_PERIOD) ? 0 : 1);
}

/** $5157C: Sample offset: start the sample later by the parameter. */
static void sample_offset(magstate_t *state, int v, u32 w)
{
  u32 offset;
  s32 length;

  offset = (w >> 20) << 7;
  if (offset != 0)
    STV(DS_LAST_OFFSET, offset);
  else
    offset = LDV(DS_LAST_OFFSET);
  length = (s32) (LDV(DS_LENGTH) - offset);
  STV(DS_LENGTH, length > 0 ? length : 0);
  if (length > 0)
    STV(DS_OFFSET, LDV(DS_OFFSET) + offset);
}

/**
 * Pattern loop: param 0 marks the loop's start row; else count the loops.
 * Returns whether to jump back.
 */
static int pattern_loop(magstate_t *state, int v, u32 param)
{
  s32 count;

  if (param == 0)
  {
    STV(DS_LOOP_ROW, ldr(state, DS_ROW_COPY));
    return 0;
  }
  count = (s32) LDV(DS_LOOP_COUNT) - 1;
  if (count == 0)
  {
    STV(DS_LOOP_COUNT, 0);
    return 0;
  }
  STV(DS_LOOP_COUNT, count > 0 ? (u32) count : param);
  return 1;
}

/** The position to jump to: the pending one, or the current one. */
static u32 jump_pos(magstate_t *state)
{
  u32 pos;

  pos = ldr(state, DS_JUMP_POS);
  if (pos == NONE)
    pos = ldr(state, DS_POS_COPY);
  return pos;
}

/**
 * Count a delayed effect down. With bit 30 set, it fires on the tick
 * named; else when the voice's counter reaches 0. Returns whether it
 * fires now.
 */
static int countdown(magstate_t *state, int v, u32 w)
{
  s32 count;

  if (w & BIT30)
    return (w & ~BIT30) == ldr(state, DS_TICK);
  count = (s32) LDV(DS_COUNTER) - 1;
  if (count >= 0)
    STV(DS_COUNTER, count);
  return count == 0;
}

/* ----------------------------------------------------------------------- */

/**
 * $5114C: Start the notes that the song or the game queued, and set up
 * the effects for the row.
 *
 * A note word holds the note (bits 0-5), the instrument (bits 6-11), the
 * effect (bits 14-19) and its parameter (bits 20-31). Flag bit 1 queues
 * the note; bit 0 says it came from the song, not from the game.
 */
static void ds_start_notes(magstate_t *state)
{
  u32 voices;
  int v;
  u32 w;
  u32 flags;
  u32 instr;
  u32 x;
  u32 start;
  u32 note;
  u32 effect;
  u32 r3;
  u32 eff;
  u32 bit0;
  int full; /* store the effect word (A20), else "no effect" (A1C) */
  u32 p;

  voices = ldr(state, DS_VOICES);
  for (v = 0; (u32) v < voices; v++)
  {
    w     = LDV(DS_NOTE);
    flags = LDBV(DS_FLAGS);
    if ((flags >> 1) == 0)
      continue;

    if ((w & ~0x2000u) == 0)
      set_pitch(state, v);

    instr = (w & 0x1FC0) >= 0x1000 ? 0 : (w & 0x1FC0) >> 6;
    if (instr != 0)
    {
      STBV(DS_INSTR, instr);
      STV(DS_FINETUNE, INSTR(DS_INS_FINETUNE) & 0xF);
      x = INSTR(DS_INS_VOLUME);
      STBV(DS_VOLUME, x);
      STBV(DS_VOLUME_NOW, x);
      STBV(DS_VU, x);
      STBV(DS_VU_FOLLOW, x);
      set_atten(state, v, x);
      STV(DS_OFFSET, 0);
      start = INSTR(DS_INS_LOOP);
      STV(DS_INV_POS, start);
      STV(DS_LENGTH, start ? start + INSTR(DS_INS_LOOP_LEN)
                           : INSTR(DS_INS_LENGTH));
    }

    note = w & 0x3F;
    if (note > 36)
      note = 36;
    effect = w & 0xFC000;
    /* A note with tone portamento (3 and 5) slides, so does not start. */
    if (note != 0 && effect != 0xC000 && effect != 0x14000)
    {
      if (effect == 0x54000)
        STV(DS_FINETUNE, (w >> 20) & 0xF); /* set fine-tune */
      else if (effect == 0x24000)
        sample_offset(state, v, w);
      STV(DS_PERIOD, ldr(state, DS_PERIODS + LDV(DS_FINETUNE) * 0x94 +
                         note * 4));
      if (effect != 0x74000) /* a note delay starts the note later */
      {
        if (!(LDV(DS_VIB_WAVE) & 4))
          STBV(DS_VIB_POS, 0);
        if (!(LDV(DS_TREM_WAVE) & 4))
          STBV(DS_TREM_POS, 0);
        set_pitch(state, v);
        trigger(state, v);
      }
    }

    /* L_51310: the row's effect. */
    invert_loop(state, v);
    r3   = w >> 20;
    eff  = (w >> 14) & 0x3F;
    bit0 = flags & 1;
    full = 0;
    switch (eff)
    {
    case 0x00:
    case 0x20: /* arpeggio */
      if (bit0)
        r3 |= BIT30;
      r3 |= eff << 16;
      STBV(DS_ARP_COUNT, 0);
      set_pitch(state, v);
      full = 1;
      break;

    case 0x01:
    case 0x02:
    case 0x04:
    case 0x06:
    case 0x07:
    case 0x21:
    case 0x22:
      r3 |= eff << 16;
      set_pitch(state, v);
      full = 1;
      break;

    case 0x03:
    case 0x05: /* tone portamento */
      r3 = (r3 & 0xFF) | eff << 16;
      set_pitch(state, v);
      if (w & 0x3F)
        porta_target(state, v, w);
      full = 1;
      break;

    case 0x09: /* sample offset, a second time, as in the original */
      sample_offset(state, v, w);
      break;

    case 0x0A:
      porta_up(state, v, r3 >> 8);
      r3   = (r3 & 0xFF) | 0xA0000;
      full = 1;
      break;

    case 0x0B: /* position jump */
      str(state, DS_JUMP_POS, r3);
      str(state, DS_JUMP_ROW, 0);
      break;

    case 0x0C: /* set volume */
      x = r3 & 0xFF;
      if (x > 64)
        x = 64;
      STBV(DS_VOLUME, x);
      STBV(DS_VOLUME_NOW, x);
      if (LDBV(DS_VU_FOLLOW) != 0)
        STBV(DS_VU, x);
      set_atten(state, v, x);
      break;

    case 0x0D:
    case 0x2B: /* pattern break: D goes on to the next position */
      x = r3 & 0xFF;
      if (x >= 64)
        x = 0;
      p = ldr(state, DS_JUMP_POS);
      if (p == NONE)
        p = ldr(state, DS_POS_COPY) + (eff == 0x0D);
      str(state, DS_JUMP_POS, p);
      str(state, DS_JUMP_ROW, x);
      break;

    case 0x0F: /* set speed */
      if (r3 != 0)
        str(state, DS_SPEED, r3);
      break;

    case 0x11:
    case 0x12: /* fine slides with a volume rise */
      if (eff == 0x11)
        porta_up(state, v, r3 & 0xFF);
      else
        porta_down(state, v, r3 & 0xFF);
      vol_up(state, v, r3 >> 8);
      if (bit0)
      {
        r3  |= eff << 16;
        full = 1;
      }
      break;

    case 0x13: /* glissando */
      STV(DS_GLISS, (LDV(DS_GLISS) & 0xF0) | (r3 & 0xF));
      break;

    case 0x14: /* vibrato waveform */
      STV(DS_VIB_WAVE, r3 & 0xF);
      r3   = (r3 & 0xF) | 0x140000;
      full = 1;
      break;

    case 0x15: /* fine-tune */
      STV(DS_FINETUNE, r3 & 0xF);
      break;

    case 0x16: /* pattern loop */
      if (pattern_loop(state, v, r3))
      {
        str(state, DS_JUMP_POS, jump_pos(state));
        str(state, DS_JUMP_ROW, LDV(DS_LOOP_ROW));
      }
      r3  |= 0x160000;
      full = 1;
      break;

    case 0x17: /* tremolo waveform */
      STV(DS_TREM_WAVE, r3 & 0xF);
      r3   = (r3 & 0xF) | 0x170000;
      full = 1;
      break;

    case 0x19: /* retrigger */
      if (r3 == 0)
        break;
      if (bit0)
      {
        r3 |= BIT30;
        STV(DS_RETRIG, note);
        if (note == 0)
          trigger(state, v);
      }
      else
      {
        STV(DS_COUNTER, r3);
      }
      r3  |= 0x190000;
      full = 1;
      break;

    case 0x1A:
    case 0x1B: /* fine slides with a volume fall */
      if (r3 & 0xFF)
      {
        if (eff == 0x1A)
          porta_up(state, v, r3 & 0xFF);
        else
          porta_down(state, v, r3 & 0xFF);
      }
      vol_down(state, v, r3 >> 8);
      if (bit0)
      {
        r3  |= eff << 16;
        full = 1;
      }
      break;

    case 0x1C: /* note cut */
    case 0x1D: /* note delay */
      if (eff == 0x1D && note == 0)
        break;
      if (!bit0)
        STV(DS_COUNTER, r3);
      else
        r3 |= BIT30;
      x   = r3 & ~BIT30;
      r3 |= eff << 16;
      if (x == 0)
      {
        if (eff == 0x1C)
        {
          cut(state, v);
        }
        else
        {
          set_pitch(state, v);
          trigger(state, v);
        }
      }
      full = 1;
      break;

    case 0x1E: /* pattern delay */
      r3 |= 0x1E0000;
      if (ldr(state, DS_DELAY) == 0)
        str(state, DS_DELAY_START, (r3 & ~0xFF0000u) + 1);
      full = 1;
      break;

    case 0x1F: /* invert loop speed */
      r3 &= 0xF;
      STV(DS_GLISS, (LDV(DS_GLISS) & 0xF) | r3 << 4);
      r3  |= 0x1F0000;
      full = bit0 != 0;
      break;

    case 0x2A:
      porta_down(state, v, r3 >> 8);
      r3   = (r3 & 0xFF) | 0x2A0000;
      full = 1;
      break;

    case 0x2F: /* set tempo */
      if (r3 != 0)
      {
        str(state, DS_TEMPO, r3);
        str(state, DS_SONG_STEP, r3 * ldr(state, DS_TICK_LENGTH));
      }
      break;

    case 0x30: /* stereo position: a class, or a position + &80 */
      if (r3 & 7)
      {
        STV(DS_STEREO, ldr(state, DS_STEREO_TABLE + (r3 & 7) * 4));
      }
      else
      {
        x = r3 >> 4;
        if (x != 0x80)
          STV(DS_STEREO, x > 0x80 ? 0x80 - x : x);
      }
      break;

    case 0x10:
    case 0x18:
    case 0x31: /* up-call; Conv: the port has no up-calls */
      break;

    case 0x32: /* leave the sample's loop */
      x = INSTR(DS_INS_LENGTH);
      if ((s32) (ldr(state, VREC + VO_POS) >> 12) < (s32) x && (s32) x > 2)
      {
        str(state, VREC + VO_LOOP, NONE);
        str(state, VREC + VO_END, x);
      }
      else
      {
        str(state, VREC + VO_SAMPLE, NONE);
      }
      break;

    default: /* 8, E, &23-&29, &2C-&2E, &33-&3F */
      set_pitch(state, v);
      break;
    }

    /* A1C: "no effect" is &400000, whose effect field (&40 & &3F) runs as
     * an arpeggio of 0, which only sets the pitch. A20: bit 31 skips the
     * effect on the row's first tick. */
    if (!full)
      r3 = 0x400000;
    STV(DS_EFFECT, r3 | BIT31);
    STBV(DS_FLAGS, 0);
  }
}

/** Set each nonzero nibble of w in the low byte at addr. */
static void set_nibbles(magstate_t *state, u32 addr, u32 w)
{
  u32 b;

  b = ldrb(state, addr);
  if (w & 0xF)
    b = (b & 0xF0) | (w & 0xF);
  if (w & 0xF0)
    b = (b & 0x0F) | (w & 0xF0);
  str(state, addr, b);
}

/** A volume slide: up by the high nibble, else down by the low one. */
static void vol_slide(magstate_t *state, int v, u32 w)
{
  if (w >> 4)
    vol_up(state, v, w >> 4);
  else
    vol_down(state, v, w & 0xF);
}

/** $5077C: Run each voice's effect for one tick. */
static void ds_effects_tick(magstate_t *state)
{
  u32 tick;
  int v;
  u32 w;
  u32 eff;
  s32 count;
  u32 pos;
  s32 delay;

  ds_start_notes(state);
  tick = ldr(state, DS_TICK);
  for (v = (int) ldr(state, DS_VOICES) - 1; v >= 0; v--)
  {
    w = LDV(DS_EFFECT);
    if (w & BIT31)
    {
      STV(DS_EFFECT, w & ~BIT31);
      continue;
    }
    invert_loop(state, v);
    eff = (w >> 16) & 0x3F;
    w  &= ~0xFF0000u;
    switch (eff)
    {
    case 0x00:
    case 0x20: /* arpeggio, then a volume step */
      arpeggio(state, v, w & ~0xF00u);
      if ((w & 0xF00) >> 8)
      {
        if (eff == 0x00)
          vol_up(state, v, (w & 0xF00) >> 8);
        else
          vol_down(state, v, (w & 0xF00) >> 8);
      }
      break;

    case 0x01:
    case 0x02:
    case 0x21:
    case 0x22: /* portamento, then a volume step */
      if (eff == 0x01 || eff == 0x21)
        porta_up(state, v, w & 0xFF);
      else
        porta_down(state, v, w & 0xFF);
      if (w >> 8)
      {
        if (eff < 0x20)
          vol_up(state, v, w >> 8);
        else
          vol_down(state, v, w >> 8);
      }
      break;

    case 0x03: /* tone portamento */
      if (w & 0xFF)
      {
        STV(DS_PORTA_SPEED, w & 0xFF);
        STV(DS_EFFECT, 0x30000);
      }
      tone_porta(state, v);
      break;

    case 0x04: /* vibrato */
      set_nibbles(state, DS_VIB + 4u * (u32) v, w);
      vibrato(state, v);
      break;

    case 0x05: /* tone portamento and volume slide */
      tone_porta(state, v);
      vol_slide(state, v, w & 0xFF);
      break;

    case 0x06: /* vibrato and volume slide */
      vibrato(state, v);
      vol_slide(state, v, w & 0xFF);
      break;

    case 0x07: /* tremolo */
      set_nibbles(state, DS_TREM + 4u * (u32) v, w);
      tremolo(state, v);
      break;

    case 0x0A:
    case 0x2A: /* volume slide */
      vol_slide(state, v, w);
      break;

    case 0x11:
    case 0x12: /* fine slides */
      if (tick == 0)
      {
        if (eff == 0x11)
          porta_up(state, v, w & 0xFF);
        else
          porta_down(state, v, w & 0xFF);
        vol_up(state, v, w >> 8);
      }
      break;

    case 0x14:
      STV(DS_VIB_WAVE, w & 0xF);
      break;

    case 0x16: /* pattern loop */
      if (tick == 0 && pattern_loop(state, v, w))
      {
        /* A bug in the original: it stores the jump through the parameter
         * as an address, not at +&3C. The C keeps it. */
        str(state, w & ~3u, jump_pos(state));
        str(state, (w & ~3u) + 4, LDV(DS_LOOP_ROW));
      }
      break;

    case 0x17:
      STV(DS_TREM_WAVE, w & 0xF);
      break;

    case 0x19: /* retrigger */
      if (w & BIT30)
      {
        if (tick == 0)
        {
          if (LDV(DS_RETRIG) == 0)
            trigger(state, v);
        }
        else if (tick % (w & 0x1FFFFF) == 0)
        {
          trigger(state, v);
        }
      }
      else
      {
        count = (s32) LDV(DS_COUNTER) - 1;
        if (count != 0)
        {
          STV(DS_COUNTER, count);
        }
        else
        {
          STV(DS_COUNTER, w);
          trigger(state, v);
        }
      }
      break;

    case 0x1A:
    case 0x1B: /* fine slides with a volume fall */
      if (tick == 0)
      {
        if (eff == 0x1A)
          porta_up(state, v, w & 0xFF);
        else
          porta_down(state, v, w & 0xFF);
        vol_down(state, v, w >> 8);
      }
      break;

    case 0x1C: /* note cut */
      if (countdown(state, v, w))
        cut(state, v);
      break;

    case 0x1D: /* note delay */
      if (countdown(state, v, w))
      {
        set_pitch(state, v);
        trigger(state, v);
      }
      break;

    case 0x1E: /* pattern delay */
      if (tick == 0 && ldr(state, DS_DELAY) == 0)
        str(state, DS_DELAY_START, w + 1);
      break;

    case 0x1F: /* invert loop speed */
      if (tick == 0)
        STV(DS_GLISS, (LDV(DS_GLISS) & 0xF) | (w & 0xF) << 4);
      break;

    default:
      break;
    }
  }

  /* A pending jump or break. */
  if (ldr(state, DS_JUMP_POS) != NONE)
  {
    pos = ldr(state, DS_JUMP_POS);
    if (ldr(state, DS_SONG_LENGTH) <= pos)
      pos = 0;
    str(state, DS_POS, pos);
    str(state, DS_ROW, ldr(state, DS_JUMP_ROW));
    str(state, DS_JUMP_POS, NONE);
  }

  /* A pattern delay plays the row again. */
  if (tick == 0)
  {
    delay = (s32) ldr(state, DS_DELAY_START);
    if (delay != 0)
    {
      str(state, DS_DELAY, (u32) delay);
      str(state, DS_DELAY_START, 0);
    }
    else
    {
      delay = (s32) ldr(state, DS_DELAY);
    }
    delay--;
    if (delay >= 0)
      str(state, DS_DELAY, (u32) delay);
    if (delay > 0)
    {
      str(state, DS_POS, ldr(state, DS_POS_COPY));
      str(state, DS_ROW, ldr(state, DS_ROW_COPY));
    }
  }
}

/**
 * Read a row's notes into the note words. The sequence gives a pattern
 * for each track at each position; a pattern is 64 rows of note words. A
 * voice still busy with a game sound (its timer is not 0) keeps it.
 *
 * \param[in] pattern The pattern for all tracks, or -1 to look each one
 *                    up in the sequence at pos.
 */
static void read_row(magstate_t *state, u32 pos, u32 row, u32 pattern)
{
  u32 tracks;
  u32 seq;
  int v;
  u32 note;
  u32 hw;

  tracks = ldr(state, DS_TRACKS);
  seq    = ldr(state, DS_SEQ) + pos * tracks * 2;
  strb(state, DS_ROW_READ, 1);
  for (v = (int) tracks - 1; v >= 0; v--)
  {
    if (LDV(DS_TIMER) != 0)
      continue;
    STBV(DS_FLAGS, 3);
    note = 0;
    hw   = pattern;
    if (hw == NONE)
    {
      hw = 0x1000; /* past the end: no pattern */
      if (ldr(state, DS_SONG_LENGTH) > pos)
        hw = ldrh(state, seq + 2u * (u32) v) & 0x1FFF;
    }
    if (!(hw & 0x1000) && ldr(state, DS_NPATTERNS) > hw)
      note = ldr(state, ldr(state, DS_PATTERNS) + hw * 256 + row * 4);
    STV(DS_NOTE, note);
  }
}

/** $50460: Step the song: on a row's first tick, read the row. */
static void ds_song_tick(magstate_t *state)
{
  u32 tick;
  u32 pos;
  u32 row;
  u32 single;
  u32 from;
  int v;

  if (ldrb(state, DS_PLAYING) == 0)
    return;
  tick = ldr(state, DS_TICK) + 1;
  if (tick >= ldr(state, DS_SPEED))
    tick = 0;
  str(state, DS_TICK, tick);
  if (tick != 0)
    return;

  pos    = ldr(state, DS_POS);
  row    = ldr(state, DS_ROW);
  single = ldr(state, DS_SINGLE);
  from   = ldr(state, DS_FROM);

  if (ldr(state, DS_DELAY) == 0 && single != NONE)
  {
    /* One pattern on all tracks. */
    if (ldrb(state, DS_ROW_READ) != 0 && row == 0)
    {
      str(state, DS_ENDED, NONE);
      if (ldr(state, DS_ONCE) == NONE)
      {
        str(state, DS_SINGLE, NONE);
        strb(state, DS_PLAYING, 0);
        return;
      }
    }
    read_row(state, 0, row, single);
    str(state, DS_ROW, (row + 1) & 63);
    return;
  }

  if (ldr(state, DS_DELAY) == 0 && from != NONE)
  {
    /* A range of positions. */
    if ((s32) pos < (s32) from || (s32) pos > (s32) ldr(state, DS_TO))
      pos = from;
    str(state, DS_POS, pos);
    str(state, DS_POS_COPY, pos);
    str(state, DS_ROW_COPY, row);
    if (pos == from && row == 0 && ldrb(state, DS_ROW_READ) != 0)
    {
      str(state, DS_ENDED, NONE);
      if (ldr(state, DS_ONCE) == NONE)
      {
        strb(state, DS_PLAYING, 0);
        str(state, DS_FROM, 0);
        return;
      }
    }
    read_row(state, pos, row, NONE);
    if (++row >= 64)
    {
      row = 0;
      if (++pos > ldr(state, DS_TO))
        pos = from;
    }
    str(state, DS_POS, pos);
    str(state, DS_ROW, row);
    return;
  }

  if (ldr(state, DS_DELAY) == 0)
  {
    /* The whole song. */
    str(state, DS_POS_COPY, pos);
    str(state, DS_ROW_COPY, row);
    if (pos == 0 && row == 0 && ldrb(state, DS_ROW_READ) != 0)
    {
      for (v = 0; v < 8; v++)
        if (LDV(DS_LOOP_COUNT) != 0)
          break;
      if (v == 8) /* back at the start, not in a loop: the song ended */
      {
        ds_clear_song_state(state);
        if (ldr(state, DS_LOOP) == 0)
          strb(state, DS_PLAYING, 0);
        str(state, DS_ENDED, 1); /* Conv: the original stores sp */
        if (ldr(state, DS_LOOP) == 0)
          return;
      }
    }
    read_row(state, pos, row, NONE);
  }

  if (++row < 64)
  {
    str(state, DS_ROW, row);
    return;
  }
  if (ldr(state, DS_SONG_LENGTH) <= ++pos)
    pos = 0;
  str(state, DS_POS, pos);
  str(state, DS_ROW, 0);
}

/** $51A40: Let the VU bars fall and count down the game sounds' timers. */
static void ds_vu_fall(magstate_t *state)
{
  u32 gravity;
  int voices;
  int v;
  s32 vu;

  gravity = ldrb(state, DS_GRAVITY);
  voices  = ldr(state, DS_VOICES) > 4 ? 8 : 4;
  for (v = 0; v < voices; v++)
  {
    if (LDV(DS_TIMER) != 0)
      STV(DS_TIMER, LDV(DS_TIMER) - 1);
    STBV(DS_VU_FOLLOW, 0);
    vu = (s32) LDBV(DS_VU) - (s32) gravity;
    STBV(DS_VU, vu > 0 ? vu : 0);
  }
}

/* ----------------------------------------------------------------------- */

/**
 * A VIDC log sample to linear: the sign in bit 0, then a 3-bit chord and a
 * 4-bit point.
 */
static s32 vidc_linear(u32 b)
{
  u32 point;
  u32 chord;
  s32 mag;

  point = (b >> 1) & 15;
  chord = b >> 5;
  mag   = (s32) ((1u << (chord + 4)) - 16 + (point << chord));
  return (b & 1) ? -mag : mag;
}

/** Clamp to 16 bits. */
static s16 clamp16(s32 m)
{
  return (s16) (m > 32767 ? 32767 : m < -32768 ? -32768 : m);
}

/**
 * The mixer: each voice's samples for one buffer, panned into stereo.
 *
 * A stopped voice gives nothing. A muted or silent one (attenuation &FE
 * or more) keeps its place in the sample but gives nothing. At the end of
 * the sample a looped voice goes back by the loop length; any other
 * stops.
 *
 * Conv: the original mixes each voice into its own lane of the VIDC
 * buffer in a choice of unrolled loops. The VIDC plays the lanes in turn,
 * each at its stereo position. The C does all that sample by sample.
 */
static void ds_mix(magstate_t *state, s16 *out)
{
  s32 left[BUFFER_FRAMES];
  s32 right[BUFFER_FRAMES];
  int i;
  u32 voices;
  int v;
  u32 pos;
  u32 step;
  u32 start;
  u32 end;
  u32 sample;
  u32 atten;
  int audible;
  s32 pan;
  s32 gain_l;
  s32 gain_r;
  s32 b;
  s32 m;

  for (i = 0; i < BUFFER_FRAMES; i++)
    left[i] = right[i] = 0;

  voices = ldr(state, DS_VOICES);
  for (v = 0; (u32) v < voices; v++)
  {
    pos    = ldr(state, VREC + VO_POS);
    step   = ldr(state, VREC + VO_STEP);
    start  = ldr(state, VREC + VO_LOOP);
    end    = ldr(state, VREC + VO_END);
    sample = ldr(state, VREC + VO_SAMPLE);
    atten  = ldr(state, VREC + VO_ATTEN);
    if (sample & BIT31)
      continue;
    audible = !(ldr(state, VREC + VO_MASK) & 1) && atten < 0xFE;

    pan    = (s32) LDV(DS_STEREO);
    gain_l = 127 - pan;
    gain_r = 127 + pan;
    gain_l = gain_l < 0 ? 0 : gain_l > 127 ? 127 : gain_l;
    gain_r = gain_r < 0 ? 0 : gain_r > 127 ? 127 : gain_r;

    for (i = 0; i < BUFFER_FRAMES; i++)
    {
      if ((pos >> 12) >= end)
      {
        if (end <= start) /* unsigned, so -1 is no loop */
        {
          sample = NONE;
          break;
        }
        while ((pos >> 12) >= end)
          pos -= (end - start) << 12;
      }
      if (audible)
      {
        b = (s32) ldrb(state, sample + (pos >> 12)) - (s32) atten;
        m = vidc_linear(b > 0 ? (u32) b : 0);
        left[i]  += m * gain_l;
        right[i] += m * gain_r;
      }
      pos += step;
    }
    str(state, VREC + VO_POS, pos);
    str(state, VREC + VO_SAMPLE, sample);
  }

  for (i = 0; i < BUFFER_FRAMES; i++)
  {
    out[2 * i]     = clamp16(left[i] / 127);
    out[2 * i + 1] = clamp16(right[i] / 127);
  }
}

/**
 * $4EBD4: Fill one buffer: run the ticks due, then mix.
 *
 * Two counters fall by a step each buffer; when one goes below 0 it runs
 * its tick and rises by its reload. One drives the VU bars, the other the
 * song at its tempo.
 *
 * Conv: the original also times its buffers to find the VIDC clock. The
 * port takes the 24 MHz clock.
 */
static void ds_fill(magstate_t *state, s16 *out)
{
  s32 counter;
  int i;

  if (ldrb(state, DS_FROZEN) != 0)
  {
    counter = (s32) (ldr(state, DS_FX_COUNTER) - ldr(state, DS_FX_STEP));
    if (counter < 0)
    {
      ds_vu_fall(state);
      while ((counter += (s32) ldr(state, DS_FX_RELOAD)) < 0)
        ds_vu_fall(state);
    }
    str(state, DS_FX_COUNTER, (u32) counter);
    ds_start_notes(state);

    counter = (s32) (ldr(state, DS_SONG_COUNTER) -
                     ldr(state, DS_SONG_STEP));
    if (counter < 0)
    {
      ds_song_tick(state);
      ds_effects_tick(state);
      while ((counter += (s32) ldr(state, DS_SONG_RELOAD)) < 0)
      {
        ds_song_tick(state);
        ds_effects_tick(state);
      }
    }
    str(state, DS_SONG_COUNTER, (u32) counter);

    if (ldrb(state, DS_OUTPUT) != 0)
    {
      ds_mix(state, out);
      return;
    }
  }

  for (i = 0; i < 2 * BUFFER_FRAMES; i++)
    out[i] = 0;
}

/* ----------------------------------------------------------------------- */

void dsym_init(magstate_t *state)
{
  u32 patterns;
  u32 samples;

  str(state, DS_SEQ, DS_SEQUENCE);
  patterns = (DS_SEQUENCE +
              ldr(state, DS_SONG_LENGTH) * 2 * ldr(state, DS_TRACKS) + 3) &
             ~3u;
  str(state, DS_PATTERNS, patterns);
  samples = patterns + (ldr(state, DS_NPATTERNS) << 8);
  str(state, DS_SAMPLES, samples);
  if (ldrb(state, DS_INIT_FLAG) == 0)
  {
    strb(state, DS_INIT_FLAG, 1);
    ds_convert_samples(state, samples, ldr(state, DS_SAMPLE_BYTES));
  }
  str(state, DS_UPCALL, DS_UPCALL_STUB);
  ds_configure(state, 0);
}

void dsym_final(magstate_t *state)
{
  ds_configure(state, NONE);
}

void dsym_call(magstate_t *state, int r11_swi, u32 r0, u32 r1, u32 r2)
{
  u32 mask;

  /* Conv: the game uses none of the SWIs' results, so the SWIs that only
   * read (Load, UpCallVector, Wait, IntState, NoteInfo, VuBar,
   * BufferAddress, Params and TuneInfo) do nothing here. Nor does an
   * unknown SWI, which returns an error. PlayInstr takes more registers
   * than dsym_call passes, and the game does not call it. */
  switch (r11_swi)
  {
  case DSym_RestartSong:
    ds_restart_song(state);
    break;

  case DSym_Vol:
    ds_vol(state, r0);
    break;

  case DSym_Stereo: /* $4E4A8: r1 = -128 only reads */
    if (r1 != 0xFFFFFF80u)
      str(state, DS_STEREO + 4 * r0, r1);
    break;

  case 0x04: /* $4E5DC: DSym_CutNote */
    if (r1 != NONE)
      str(state, DS_VOICE + 32 * r0 + VO_SAMPLE, NONE);
    break;

  case 0x07: /* $4E710: DSym_ResetParams */
    ds_reset_params(state);
    break;

  case DSym_FlushOutput:
    ds_flush_output(state);
    break;

  case 0x09: /* $4EA88: DSym_FreezeOutput: 0 freezes */
    if (r0 != NONE)
      strb(state, DS_FROZEN, (u8) r0);
    break;

  case 0x0B: /* $4E97C: DSym_MaskVoice: r1 = 0 mutes */
    if (r1 != NONE)
    {
      mask = ldr(state, DS_VOICE + 32 * r0 + VO_MASK) & ~1u;
      str(state, DS_VOICE + 32 * r0 + VO_MASK, mask | (r1 == 0));
    }
    break;

  case 0x0C: /* $4E9B8: DSym_SongPos */
    if (r0 != NONE)
    {
      str(state, DS_POS, r0);
      str(state, DS_POS_COPY, r0);
    }
    if (r1 != NONE)
    {
      str(state, DS_ROW, r1);
      str(state, DS_ROW_COPY, r1);
      str(state, DS_TICK, ldr(state, DS_SPEED) - 1);
    }
    break;

  case DSym_TuneControl: /* $4EA00 */
    if (r0 != NONE)
      strb(state, DS_PLAYING, (u8) r0);
    break;

  case DSym_Pause: /* $4EA54 */
    strb(state, DS_PLAYING, 0);
    ds_flush_output(state);
    break;

  case DSym_Voices: /* $4EA20 */
    if (r0 != NONE)
      str(state, DS_VOICES, ldrb(state, DS_VOICE_TABLE + r0));
    break;

  case 0x14: /* $4E8C8: DSym_Loop */
    if (r0 != NONE)
      str(state, DS_LOOP, r0 == 0);
    break;

  case 0x16: /* $4E928: DSym_VuGravity */
    if (r0 != NONE)
      strb(state, DS_GRAVITY, (u8) r0);
    break;

  case DSym_SampleRate: /* $4E948 */
    if (r0 != NONE)
      strb(state, DS_PERIOD_US, (u8) (r0 > 0x63 ? 0x63 : r0));
    break;

  case DSym_Configure:
    ds_configure(state, r0);
    break;

  case DSym_PlaySingle:
    ds_play_single(state, r0, r1, r2);
    break;

  case 0x1C: /* $4E4D4: DSym_DefaultStereo */
    if (r1 != 0)
      strb(state, DS_STEREO_CLASS + r0, (u8) r1);
    break;

  default:
    break;
  }
}

void dsym_play_instr_packed(magstate_t *state,
                            u32         r0_voice,
                            u32         r1_note,
                            u32         r5_param,
                            u32         r6_wait)
{
  /* Conv: with r6 set, the original waits for the sound interrupt to start
   * the voice's last note. The port starts it now. */
  if (r6_wait && (ldrb(state, DS_FLAGS + r0_voice) & 2))
    ds_start_notes(state);
  str(state, DS_NOTE + 4 * r0_voice, r1_note);
  strb(state, DS_FLAGS + r0_voice, 2);
  str(state, DS_TIMER + 4 * r0_voice, r5_param);
}

void dsym_pump(magstate_t *state)
{
  s16 buffer[2 * BUFFER_FRAMES];
  int rate;

  if (state->host.sound_play == NULL || (s32) ldr(state, DS_CONFIGURED) <= 0)
    return;

  /* Keep about 80 ms queued: the vertical syncs come each 20 ms. */
  rate = (int) (1000000u / ldr(state, DS_PERIOD_US));
  while (state->host.sound_queued(state->host.opaque) < rate / 12)
  {
    ds_fill(state, buffer);
    state->host.sound_play(state->host.opaque, buffer, BUFFER_FRAMES, rate);
  }
}
