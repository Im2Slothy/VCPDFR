/*
 * The VCPDFR SDK (C). Plugins walk into the station and talk to a desk:
 *
 *   station->shift       are you on duty, where, as whom
 *   station->radio       dispatch says it, a notice, a card, more units
 *   station->people      stop, arrest, let go; what their papers say
 *   station->cars        what the plate says; your light bar and siren
 *   station->chase       start one, end one
 *   station->calls       calls of your own, and the one you're on
 *   station->evidence    bag it, and what's bagged against somebody
 *   station->career      your rank and today's goal (to read, never to write)
 *   station->city        make people and cars, and the hurricane
 *   station->menu        your row in the police menu, keys that are shared
 *   station->wire        hear what happens
 *
 * A plugin is a DLL in mods\vcpdfr\plugins. It exports VcpdfrPluginStart, and gets the station there:
 *
 *   VC_EXPORT int VcpdfrPluginStart(const VcStation* station, HMODULE self)
 *   {
 *     station->radio->notice("Morning, officer.");
 *     return 1;
 *   }
 *
 * In C++, vcpdfr.hpp is much less typing. docs/SDK.md is the guide.
 *
 * WHEN TO CALL     From your script, a key handler, or something VCPDFR calls: all of it is the game's script thread.
 *                  Never from a thread of your own.
 * WHAT TAKES TIME  Only city->person and city->car wait (a few frames, while the model loads). What changes the world is
 *                  done the same frame on VCPDFR's own script.
 * TIDYING UP       When the player turns your plugin off, or reloads (Insert), VCPDFR takes away your rows, calls, scripts
 *                  and everything you listen to, and removes the people and cars you made.
 * CRASHES          If something VCPDFR calls in your plugin crashes, your plugin is turned off and the shift goes on.
 * VERSIONS         Desks only ever grow at the end. VC_HAS(station->cars, take) says whether the running VCPDFR has it.
 *                  Structs of yours start with size: set it to sizeof.
 *
 * Part of VCPDFR (GPL-3.0). This file and vcpdfr.hpp may also be used under the MIT licence, so a plugin can have any
 * licence it likes. Who came before us: docs/wiki/Credits.md.
 */
#ifndef VCPDFR_H
#define VCPDFR_H

#include <stddef.h>
#include <stdint.h>
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VC_SDK_VERSION 1

/* Somebody or something in the world: 16 bytes, the same as ViceHook's Entity, Ped and Vehicle. All zero: nobody. */
typedef struct VcEntity
{
  uint64_t a, b;
} VcEntity;

typedef struct VcPoint
{
  float x, y, z;
} VcPoint;

/* Texts you ask for: written to buf (cut to fit, always ended). The return is the whole length, 0 for none. */

/* ---- What you're doing ---- */
enum VcStatus
{
  VC_OFF_DUTY = 0,
  VC_PATROL = 1,       /* 10-8 */
  VC_BUSY = 2,         /* 10-6: dispatch holds your calls */
  VC_OFFERED = 3,      /* dispatch has a call for you */
  VC_EN_ROUTE = 4,
  VC_ON_SCENE = 5,
  VC_TRAFFIC_STOP = 6, /* 10-11 */
  VC_FELONY_STOP = 7,
  VC_FOOT_STOP = 8,    /* someone stopped on foot */
  VC_PRISONER = 9,     /* 10-15 */
  VC_CHASE = 10,
  VC_SHOTS_FIRED = 11  /* 10-99, until you're 10-8 again */
};

enum VcJob
{
  VC_JOB_PATROL = 0,
  VC_JOB_DETECTIVE = 1,
  VC_JOB_AIR = 2
};

typedef struct VcShiftDesk
{
  uint32_t size;
  int (*onDuty)(void);
  int (*status)(void);                         /* VcStatus */
  int (*freeForCalls)(void);                   /* 10-8 with your hands empty: what dispatch waits for */
  int (*job)(void);                            /* VcJob, chosen for this shift */
  int (*callsign)(char* buf, int cap);         /* "1-Robert-27" */
  int (*department)(char* buf, int cap);       /* "Vice City Police Department" */
  int (*departmentKey)(char* buf, int cap);    /* the same for code: never translated */
  int (*district)(VcPoint at, char* buf, int cap); /* "Little Havana" */
  VcEntity (*car)(void);                       /* your patrol car */
  VcEntity (*partner)(void);
} VcShiftDesk;

/* ---- The radio, and what comes up on screen ---- */
enum VcUnit
{
  VC_UNIT_CODE2 = 0,
  VC_UNIT_CODE3 = 1,
  VC_UNIT_SWAT = 2,
  VC_UNIT_AIR = 3,
  VC_UNIT_EMS = 4,
  VC_UNIT_TRANSPORT = 5,
  VC_UNIT_K9 = 6,
  VC_UNIT_TOW = 7 /* for the car the player looks at */
};

typedef struct VcRadioDesk
{
  uint32_t size;
  void (*say)(const char* text);    /* dispatch says it: spoken with voices on, and written */
  void (*notice)(const char* text); /* a line on the right */
  void (*card)(const char* title, const char* lines, uint32_t colour); /* lines parted by \n, up to 8. 0xRRGGBBAA, 0: ours */
  void (*send)(int unit);           /* VcUnit */
  int (*unitsHere)(void);           /* police units with you; an ambulance isn't one */
} VcRadioDesk;

/* ---- People ---- */
enum VcMood { VC_CALM = 0, VC_NERVOUS = 1, VC_HOSTILE = 2 };
enum VcLicence { VC_LICENCE_VALID = 0, VC_LICENCE_SUSPENDED = 1, VC_LICENCE_EXPIRED = 2, VC_LICENCE_NONE = 3 };

/* What you find when you run somebody. What you leave alone (NULL, or -1) is up to VCPDFR. */
typedef struct VcPapers
{
  uint32_t size;       /* sizeof(VcPapers) */
  const char* first;
  const char* last;
  const char* warrant; /* "Parole violation"; "" makes sure there is none */
  float alcohol;       /* 0.08 is over the limit */
  int gun;             /* 1: a pat-down finds one */
  int mood;            /* VcMood */
  int licence;         /* VcLicence */
} VcPapers;

typedef struct VcPeopleDesk
{
  uint32_t size;
  int (*stopped)(VcEntity person);
  int (*inCuffs)(VcEntity person);
  int (*suspect)(VcEntity person);
  void (*stop)(VcEntity person);                 /* on foot, or pulls the car over */
  void (*arrest)(VcEntity person);
  void (*letGo)(VcEntity person, int ticket);    /* 1: with a ticket */
  void (*treatAsSuspect)(VcEntity person, int yes); /* what other officers make of them */
  void (*setPapers)(VcEntity person, const VcPapers* papers);
  void (*charge)(VcEntity person, const char* with);
  int (*name)(VcEntity person, char* buf, int cap); /* whether the player knows it yet or not */
} VcPeopleDesk;

/* ---- Cars, and the light bar on yours ---- */
enum VcLights
{
  VC_LIGHTS_OFF = 0,
  VC_LIGHTS_ONLY = 1,
  VC_LIGHTS_AND_SIREN = 2
};

typedef struct VcCarsDesk
{
  uint32_t size;
  void (*setPapers)(VcEntity car, int stolen, int contraband); /* what the plate and a search turn up */
  int (*lights)(VcEntity* car); /* VcLights of the car you drive, which goes in car (or NULL). -1: no light bar */
  int (*setLights)(int lights); /* 0: you drive nothing with a light bar */
  void (*takeSiren)(HMODULE self, int take); /* 1: you make the siren's sound, the game's stays quiet. 0: give it back */
} VcCarsDesk;

/* ---- Chases ---- */
typedef struct VcChaseDesk
{
  uint32_t size;
  void (*start)(VcEntity person, const char* why); /* during a chase: one more to chase */
  int (*on)(void);
  int (*chased)(VcEntity person);
  void (*end)(const char* how);
} VcChaseDesk;

/* ---- Calls ---- */
enum VcCallStage
{
  VC_CALL_NONE = 0,
  VC_CALL_OFFERED = 1,
  VC_CALL_EN_ROUTE = 2,
  VC_CALL_ON_SCENE = 3
};

/* The call you're on. The texts are good until you return, or until you ask again. */
typedef struct VcCallInfo
{
  uint32_t size; /* sizeof(VcCallInfo) */
  const char* id;
  const char* title;
  const char* details;
  int stage;     /* VcCallStage */
  int code;      /* 2 or 3 */
  VcPoint scene;
  float heading; /* of the road there */
  int suspects;
  int suspectsLeft; /* nobody has dealt with them yet */
} VcCallInfo;

/* A call of your own. Dispatch, the way there, the blip and closing it are VCPDFR's work. The scene is yours. Only id and
 * title have to be there. */
typedef struct VcCall
{
  uint32_t size;       /* sizeof(VcCall) */
  const char* id;      /* one of a kind: "boats_seller" */
  const char* title;   /* "Boat for sale|Suspicious sale": one of them each time */
  const char* details; /* what the caller said. {district} {place} {direction} {distance} {callsign} are filled in */
  const char* arrival; /* what comes up when you get there */
  int code;            /* 2, or 3 for lights and siren */
  int often;           /* against the others: ours are 2 to 12. 0: only when you offer it */
  int endsItself;      /* 1: over once every suspect is dealt with */
  void* ctx;           /* yours, back in every call below */

  int (*possible)(void* ctx);                                /* 0: not now */
  int (*place)(VcPoint* at, float* heading, void* ctx);      /* 1: here. 0: VCPDFR finds a street */
  void (*offered)(const VcCallInfo* call, void* ctx);
  void (*accepted)(const VcCallInfo* call, void* ctx);
  int (*setup)(const VcCallInfo* call, void* ctx);           /* you're 170 m off: make the scene. 0: nothing there */
  void (*arrived)(const VcCallInfo* call, void* ctx);
  void (*frame)(const VcCallInfo* call, void* ctx);          /* every frame from setup till it's over */
  void (*over)(const VcCallInfo* call, const char* how, void* ctx); /* always the last one, declined calls too */
} VcCall;

typedef struct VcCallsDesk
{
  uint32_t size;
  int (*add)(HMODULE self, const VcCall* call);           /* 1: it's on the board. The same id again replaces it */
  int (*addText)(HMODULE self, const char* text, const char* from); /* the callouts.ini way (docs/CALLOUTS.md): how many */
  void (*remove)(const char* id);
  int (*offer)(const char* id, char* whyNot, int cap);    /* now. From your own script it's always 1: the wire says how it went */
  int (*current)(VcCallInfo* out);                        /* 0: none */
  int (*addSuspect)(VcEntity person);                     /* to the call you're on, one of ours as well */
  void (*end)(const char* how);
} VcCallsDesk;

/* ---- Evidence ---- */
typedef struct VcEvidenceDesk
{
  uint32_t size;
  void (*bag)(VcEntity from, const char* what, const char* where); /* "a bag of pills", "under the seat" */
  int (*against)(VcEntity person); /* bags that stand behind a case against them */
  int (*labNews)(void);            /* results the player hasn't looked at */
} VcEvidenceDesk;

/* ---- The career: read only. Points are earned on the street. ---- */
typedef struct VcCareerDesk
{
  uint32_t size;
  int (*on)(void);                                /* career mode, chosen for this shift */
  int (*rank)(char* buf, int cap);                /* "Officer" */
  int (*next)(char* buf, int cap, float* part);   /* "120 of 300 points to Senior Officer", and 0..1 of the way (or NULL) */
  int (*goal)(char* buf, int cap, int* have, int* need); /* today's; 0 when there's none */
} VcCareerDesk;

/* ---- The city ---- */
enum VcStorm
{
  VC_STORM_NONE = 0,
  VC_STORM_COMING = 1,
  VC_STORM_OVERHEAD = 2,
  VC_STORM_GONE = 3 /* and what it left behind */
};

typedef struct VcCityDesk
{
  uint32_t size;
  uint64_t (*model)(const char* name); /* "a_m_y_beach_01" */
  uint64_t (*localLook)(void);         /* the model of somebody nearby, 0: nobody is */
  uint64_t (*localCar)(void);
  /* These two wait a few frames: from your script, or when VCPDFR calls you for a call. Not from the wire. */
  VcEntity (*person)(HMODULE self, uint64_t model, VcPoint at, float heading);
  VcEntity (*car)(HMODULE self, uint64_t model, VcPoint at, float heading);
  void (*adopt)(HMODULE self, VcEntity what);  /* you made it some other way: tidied up with the rest */
  void (*handBack)(VcEntity what);             /* not yours any more: it wanders off when nobody looks */
  void (*remove)(VcEntity what);               /* gone, now. Only what is yours */
  int (*storm)(void);                          /* VcStorm */
  int (*stormLine)(char* buf, int cap);        /* "Hurricane Agnes: overhead" */
} VcCityDesk;

/* ---- The police menu and the keys ---- */
typedef struct VcRow
{
  uint32_t size; /* sizeof(VcRow) */
  const char* label;
  const char* about;
  void* ctx;
  void (*press)(void* ctx);
  int (*value)(char* buf, int cap, void* ctx); /* on the right: "ON". Optional */
  int (*shown)(void* ctx);                     /* 0 hides it. Optional */
} VcRow;

#define VC_TAP 0.25 /* seconds: see share */

typedef struct VcMenuDesk
{
  uint32_t size;
  int (*add)(HMODULE self, const VcRow* row); /* its number, over 0 */
  void (*remove)(int number);
  int (*open)(void);
  void (*close)(void);
  int (*typing)(void);    /* a name is being typed on the MDT: leave the keys alone */
  int (*promptKey)(void); /* the key that answers what's on screen now, 0: nothing is */
  /* A key the player holds for you (a horn). What VCPDFR has on it then takes a tap shorter than VC_TAP. 0: done. */
  void (*share)(HMODULE self, int key);
} VcMenuDesk;

/* ---- The wire: everything that happens, as it happens ---- */
typedef void (*VcHeard)(const char* what, const char* json, void* ctx);

typedef struct VcWireDesk
{
  uint32_t size;
  /* "vcpdfr.person.arrested", or "vcpdfr.person.*" for all of those. Heard at the start of the next frame. docs/SDK.md has
   * the list. Its number, over 0. */
  int (*listen)(HMODULE self, const char* what, VcHeard heard, void* ctx);
  void (*stop)(int number);
} VcWireDesk;

/* ---- The station ---- */
typedef struct VcStation
{
  uint32_t size;
  uint32_t version;                                /* VC_SDK_VERSION */
  const char* (*modVersion)(void);
  void (*log)(HMODULE self, const char* text);     /* a line in vcpdfr.log, with your file's name */
  int (*folder)(char* buf, int cap);               /* mods\vcpdfr\plugins\ : keep your settings there, not beside your DLL */
  const VcShiftDesk* shift;
  const VcRadioDesk* radio;
  const VcPeopleDesk* people;
  const VcCarsDesk* cars;
  const VcChaseDesk* chase;
  const VcCallsDesk* calls;
  const VcEvidenceDesk* evidence;
  const VcCareerDesk* career;
  const VcCityDesk* city;
  const VcMenuDesk* menu;
  const VcWireDesk* wire;
} VcStation;

/* The desk is there, and has it. */
#define VC_HAS(desk, what) ((desk) && (desk)->size >= VC_END_(desk, what) && (desk)->what)
#define VC_END_(desk, what) ((size_t)((const char*)(&(desk)->what + 1) - (const char*)(desk)))

/* ---- What a plugin exports ---- */
#ifdef __cplusplus
#define VC_EXPORT extern "C" __declspec(dllexport)
#else
#define VC_EXPORT __declspec(dllexport)
#endif

/* What Settings > Plugins shows about it. */
typedef struct VcBadge
{
  uint32_t size; /* filled in for you */
  const char* name;
  const char* version;
  const char* author;
  const char* about;
} VcBadge;

/* VcpdfrPluginStart: has to be there. 1: you're on. 0: you can't be (your reason is best told with station->log). */
typedef int (*VcPluginStart)(const VcStation* station, HMODULE self);
/* VcpdfrPluginBadge and VcpdfrPluginStop: if you like. Stop is for what VCPDFR can't undo: key handlers, your threads. */
typedef void (*VcPluginBadge)(VcBadge* out);
typedef void (*VcPluginStop)(void);

/* ---- From outside: an .asi in the mods folder ---- */
typedef const VcStation* (*VcFindStation)(uint32_t version);

/* The station, or NULL while there is none (or it's older than this header). Ask every time you need it: a reload builds
 * a new one. "vcpdfr.ready" on ViceHook's event bus says when it opens. */
static inline const VcStation* vcStation(void)
{
  HMODULE mod = GetModuleHandleW(L"VCPDFR.asi");
  VcFindStation find = mod ? (VcFindStation)(void*)GetProcAddress(mod, "VcpdfrStation") : NULL;
  return find ? find(VC_SDK_VERSION) : NULL;
}

static inline int vcSomebody(VcEntity e)
{
  return e.a != 0 || e.b != 0;
}

/* "1A2B:3C4D", as people and cars are written on the wire: 0 if it isn't one. */
static inline int vcReadEntity(const char* text, VcEntity* out)
{
  uint64_t half[2] = {0, 0};
  int digits[2] = {0, 0}, at = 0;
  for (; text && *text; ++text)
  {
    const char c = *text;
    if (c == ':')
    {
      if (at++)
        return 0;
      continue;
    }
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f')) || ++digits[at] > 16)
      return 0;
    half[at] = half[at] * 16 + (uint64_t)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
  }
  if (!digits[0] || !digits[1])
    return 0;
  out->a = half[0], out->b = half[1];
  return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* VCPDFR_H */
