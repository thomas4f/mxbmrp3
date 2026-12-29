/* ============================================================================
 * sdk/mxbmrp3_outside_riders.h - MXBMRP3 outside riders, format v1 (MIT)
 *
 * How another plugin shows riders it invents (an offline race against computed
 * riders, say) in MXBMRP3's HUDs. MX Bikes only for now. Read
 * docs/outside-riders.md first: it holds the rules this header cannot.
 *
 * THE IDEA: you publish the same PiBoSo structs the game sends plugins about
 * other riders (SPluginsRaceAddEntry_t, SPluginsRaceClassificationEntry_t,
 * SPluginsRaceTrackPosition_t, SPluginsRaceVehicleData_t, SPluginsRaceLap_t,
 * SPluginsRaceSplit_t, SPluginsRaceCommunication_t from PiBoSo's mxb_api.h,
 * default alignment), in one named shared memory block that you create.
 * MXBMRP3 opens it read only, copies it, checks it like game data, and joins
 * your riders to the game's field. It never writes to the block or calls you.
 *
 * Entries and classification are required: a classification with count 0
 * (or without any of your riders) means no race on. Track positions, vehicle
 * data and the ring are optional: count 0 (or no ring) is "not sent".
 *
 * Plain C, fixed-width types, no padding (every member is 4 or 8 bytes and
 * the 8-byte ones sit on 8). This header includes nothing from PiBoSo; the
 * sizes below are what MXBMRP3 checks your element sizes against.
 * ========================================================================== */
#ifndef MXBMRP3_OUTSIDE_RIDERS_H
#define MXBMRP3_OUTSIDE_RIDERS_H

#include <stdint.h>

/* Block name: printf this with GetCurrentProcessId() (the game's process,
 * which is yours too), so two games on one PC never share a block. Create it
 * with CreateFileMappingA(INVALID_HANDLE_VALUE, ...) at the size you lay out,
 * at least sizeof(MRP3_OutsideHeader). One writer per game: the first to
 * create it owns it, so if CreateFileMappingA reports ERROR_ALREADY_EXISTS,
 * close it and don't write. Create it ONCE and keep it until your Shutdown():
 * MXBMRP3 holds it open, so a block you close and create again already
 * exists. Lay out offsets and capacities once; between races, write count 0
 * and a new generation. */
#define MRP3_OUTSIDE_NAME_FMT "Local\\MXBMRP3_Outside_v1_%lu"

#define MRP3_OUTSIDE_MAGIC   0x3350524Du   /* "MRP3" */
#define MRP3_OUTSIDE_VERSION 1u

/* Limits MXBMRP3 reads within. A section holds at most 50 elements, so the
 * classification holds the player and at most 49 of yours; the ring at most
 * 1024 records; the block at most 64 KB. Past a limit the part is ignored
 * and the log says so once. */
#define MRP3_OUTSIDE_MAX_ELEMENTS 50u
#define MRP3_OUTSIDE_MAX_RING     1024u
#define MRP3_OUTSIDE_MAX_BLOCK    65536u

#define MRP3_GAME_MXBIKES 1u
/* GetInterfaceVersion() of the game whose structs you publish (MX Bikes: 9) */
#define MRP3_MXBIKES_INTERFACE 9u

/* Sections. Each holds an array of one PiBoSo struct. */
enum {
    MRP3_SECTION_ENTRIES         = 0, /* SPluginsRaceAddEntry_t (0x1a0): your riders */
    MRP3_SECTION_CLASSIFICATION  = 1, /* SPluginsRaceClassificationEntry_t (0x24): the
                                         WHOLE field, you included, in the game's
                                         order for the session: a race by laps,
                                         else by best lap (gap to the fastest) */
    MRP3_SECTION_TRACK_POSITIONS = 2, /* SPluginsRaceTrackPosition_t (0x1c): your riders */
    MRP3_SECTION_VEHICLE_DATA    = 3, /* SPluginsRaceVehicleData_t (0x20): your riders */
    MRP3_SECTION_COUNT           = 4
};

/* Event ring records: things that happen once and must not be missed. */
enum {
    MRP3_RECORD_LAP           = 1, /* SPluginsRaceLap_t (0x20) */
    MRP3_RECORD_SPLIT         = 2, /* SPluginsRaceSplit_t (0x14) */
    MRP3_RECORD_COMMUNICATION = 3  /* SPluginsRaceCommunication_t (0x28) */
};

typedef struct {
    uint32_t offset;    /* bytes from the start of the block */
    uint32_t elemSize;  /* sizeof the PiBoSo struct; must equal ours exactly */
    uint32_t capacity;  /* elements room for (at most 50) */
    uint32_t count;     /* elements in use: written inside its seqlock */
} MRP3_OutsideSection;

typedef struct {
    uint32_t type;      /* MRP3_RECORD_* */
    uint32_t size;      /* payload bytes in use */
    uint64_t number;    /* this record's number: written LAST, after payload */
    uint8_t payload[40];
} MRP3_OutsideRecord;   /* 56 bytes */

typedef struct {
    uint32_t magic;            /* MRP3_OUTSIDE_MAGIC */
    uint32_t version;          /* MRP3_OUTSIDE_VERSION */
    uint32_t headerSize;       /* sizeof(MRP3_OutsideHeader) */
    uint32_t blockSize;        /* bytes you mapped */
    uint32_t game;             /* MRP3_GAME_* */
    uint32_t interfaceVersion; /* MRP3_MXBIKES_INTERFACE */
    char writerName[32];       /* your plugin's name, for MXBMRP3's log */
    uint32_t generation;       /* new value each time you (re)start publishing */
    uint32_t heartbeat;        /* +1 at least every 500 ms while you publish */
    uint32_t fieldSeq;         /* seqlock over ENTRIES + CLASSIFICATION: odd while writing */
    uint32_t motionSeq;        /* seqlock over TRACK_POSITIONS + VEHICLE_DATA */
    MRP3_OutsideSection sections[MRP3_SECTION_COUNT];
    uint32_t ringOffset;       /* MRP3_OutsideRecord[ringCapacity] at this offset */
    uint32_t ringCapacity;     /* 0 = no ring */
    uint64_t ringWritten;      /* records written so far; record n lives in slot n % ringCapacity */
    uint32_t reserved[10];     /* zero. Version 1 grows only at the END of the
                                  header: write headerSize as the size you
                                  publish; readers skip what they don't know,
                                  and ignore record types they don't know */
} MRP3_OutsideHeader;          /* 192 bytes */

#if defined(__cplusplus)
static_assert(sizeof(MRP3_OutsideSection) == 16, "MRP3_OutsideSection layout");
static_assert(sizeof(MRP3_OutsideRecord) == 56, "MRP3_OutsideRecord layout");
static_assert(sizeof(MRP3_OutsideHeader) == 192, "MRP3_OutsideHeader layout");
#endif

/* Writing, in short (docs/outside-riders.md has the rules):
 *   field:  ++fieldSeq (odd), barrier, write entries + classification + counts,
 *           barrier, ++fieldSeq (even). Same with motionSeq for positions.
 *   record: fill slot (n % ringCapacity) type/size/payload, barrier,
 *           slot.number = n, barrier, ringWritten = n + 1.
 *   always: ++heartbeat at least every 500 ms.
 *   rate:   positions as often as you can (RunTelemetry at 100 Hz: Startup
 *           returns 0). MXBMRP3 reads them with every frame's position batch,
 *           the rest ten times a second.
 * Race numbers 1..999, never the player's. The player's own row in the
 * classification carries the player's real race number; MXBMRP3 takes the
 * player's laps, best lap and state from the game, your gap and order.
 * Numbers as the game sends them: a lap record's m_iLapNum counts the laps
 * done (1 = the first lap just finished), a split's m_iLapNum is the lap in
 * progress from 0; every record carries the game's current m_iSession (from
 * RaceSession). Times in milliseconds, but a penalty's m_iTime in seconds.
 * Text is Windows-1252 (one byte a letter, "é" = 0xE9), as the game's own
 * names: MXBMRP3's fonts and web overlay read it so. Not UTF-8. */

#endif /* MXBMRP3_OUTSIDE_RIDERS_H */
