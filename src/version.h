// Cookie Trainer - version information. Bump these for every build you hand out, and add a CHANGELOG.md entry.
// src/CookieTrainer.rc includes this file too (0.12.0): the version info Windows shows for CookieTrainer.asi comes from here.
#ifndef RC_INVOKED  // the resource compiler reads only the #defines
#pragma once
#endif

#define COOKIETRAINER_NAME           "Cookie Trainer"
#define COOKIETRAINER_VERSION_MAJOR  1
#define COOKIETRAINER_VERSION_MINOR  6
#define COOKIETRAINER_VERSION_PATCH  0
#define COOKIETRAINER_VERSION_TAG    "alpha"          // "alpha", "beta", "rc1", "" for a release
#define COOKIETRAINER_VERSION_STRING "1.6.0-alpha"
#define COOKIETRAINER_BASED_ON       "Kerosene 0.14.0"  // the Kerosene release (ACDevkit, MIT) this is built from

// The one game build every address-free native id in this plugin was checked against.
#define COOKIETRAINER_GAME_BUILD     1794606036u      // Xbox Series 1.0.2.1 (game_scarlett_master.exe PE timestamp)
#define COOKIETRAINER_GAME_BUILD_STR "Xbox Series 1.0.2.1"

// The Kerosene release whose addon API (include/kerosene_addon.h) this build carries. Addons are told this as
// kerosene_version, so one written for Kerosene sees the version it checks for. Update it with COOKIETRAINER_BASED_ON.
#define KEROSENE_COMPAT_MAJOR        0
#define KEROSENE_COMPAT_MINOR        14
#define KEROSENE_COMPAT_PATCH        0
#define KEROSENE_COMPAT_STRING       "0.14.0-alpha"
