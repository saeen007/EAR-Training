/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef FM1_VERSION_H
#define FM1_VERSION_H

/* EAR TRAINING's version, semantic: MAJOR.MINOR.PATCH.
 *   PATCH for fixes (1.0.1), MINOR for new features (1.1.0), MAJOR for big
 *   changes (2.0.0). Shown on the GLO screen, the boot screen and the website.
 * Each part is 0-9, because the SDK fields below are digits only. */
#define EAR_TRAINING_VERSION "1.0.0"

/* The SDK's own fields, derived from the version above; linux/build.py
 * stops if they don't match. M-VAVE's build and updater need "V" + digits:
 *   FM1_RELEASE_VERSION  "V" + the three digits         1.0.0 -> "V100"
 *   FM1_UPDATE_PRODUCT   "FM-1_871" + the digits + "0"  1.0.0 -> "FM-1_8711000" */
#define FM1_RELEASE_VERSION "V100"
#define FM1_UPDATE_PRODUCT "FM-1_8711000"

#endif
