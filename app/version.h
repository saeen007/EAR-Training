/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef FM1_VERSION_H
#define FM1_VERSION_H

/* EAR TRAINING's version, semantic: MAJOR.MINOR.PATCH.
 *   PATCH for fixes (1.0.1), MINOR for new features (1.1.0), MAJOR for big
 *   changes (2.0.0). Shown on the GLO screen, the boot screen and the website.
 * Each part is 0-9, because the SDK fields below are digits only. */
#define EAR_TRAINING_VERSION "1.0.0"

/* M-VAVE's build and updater need FM1_RELEASE_VERSION as "V" + digits, so it
 * is derived from the version above: 1.2.3 -> "V123" (linux/build.py checks).
 * FM1_UPDATE_PRODUCT is EAR TRAINING's identity on the FM-1 and on The
 * Firmware Hub. It stays the same for every version: never change it. */
#define FM1_RELEASE_VERSION "V100"
#define FM1_UPDATE_PRODUCT "FM-1_8710021"

#endif
